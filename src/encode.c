#define _GNU_SOURCE
#include "library.h"
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DEVICE "/dev/dri/renderD128"
#define FFMPEG "ffmpeg", "-loglevel", "error", "-nostdin", "-y"
#define INPUT                                                                                      \
    "-threads", "2", "-protocol_whitelist", "file", "-format_whitelist",                           \
        "mov,matroska,webm,avi,ogg,mpeg,mpegts,asf", "-i", "/proc/self/fd/9"

static atomic_bool gpu;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int current, failed;
static bool stale;
void init_encoder(void) {
    const char *mode = getenv("DIM_ENCODER");
    if (mode && !strcmp(mode, "software")) return;
    if (!access(DEVICE, R_OK | W_OK)) {
        int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
        char *args[] = {"timeout",
                        "15",
                        FFMPEG,
                        "-vaapi_device",
                        DEVICE,
                        "-f",
                        "lavfi",
                        "-i",
                        "testsrc2=s=320x240",
                        "-frames:v",
                        "4",
                        "-vf",
                        "format=nv12,hwupload",
                        "-c:v",
                        "h264_vaapi",
                        "-f",
                        "null",
                        "-",
                        NULL};
        gpu = run(fd, args, NULL, 0);
        if (fd >= 0) close(fd);
    }
    fprintf(stderr, "H.264 encoder: %s\n", encoder_name());
}
const char *encoder_name(void) { return gpu ? "VA-API" : "Software"; }
static int source(int id) {
    const char *mime = NULL;
    return open_asset(id, "original", &mime);
}
char *tracks(int id) {
    int fd = source(id);
    if (fd < 0) return NULL;
    char *argv[] = {"timeout",
                    "15",
                    "ffprobe",
                    "-v",
                    "error",
                    "-protocol_whitelist",
                    "file",
                    "-format_whitelist",
                    "mov,matroska,webm,avi,ogg,mpeg,mpegts,asf",
                    "-i",
                    "/proc/self/fd/9",
                    "-select_streams",
                    "a",
                    "-show_entries",
                    "stream=codec_name:stream_tags=language,title:format=duration",
                    "-of",
                    "json",
                    NULL};
    char buf[65536] = {0};
    bool ok = run(fd, argv, buf, sizeof buf);
    close(fd);
    if (!ok) return NULL;
    sqlite3 *db = connect_db();
    sqlite3_stmt *s =
        prepare(db, "SELECT json_object('duration',CAST(?1->'format'->>'duration' AS REAL),"
                    "'audio',json_group_array(json_object('language',value->'tags'->>'language','"
                    "title',value->'tags'->>'title','codec',value->>'codec_name'))) "
                    "FROM json_each(?1,'$.streams')");
    sqlite3_bind_text(s, 1, buf, -1, SQLITE_STATIC);
    char *out = NULL;
    if (sqlite3_step(s) == SQLITE_ROW) out = sqlite3_mprintf("%s", sqlite3_column_text(s, 0));
    sqlite3_finalize(s);
    sqlite3_close(db);
    return out;
}
static void remove_dash(int id) {
    char name[96];
    snprintf(name, sizeof name, "/tmp/dash-%d", id);
    DIR *d = opendir(name);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)))
        if (e->d_name[0] != '.') unlinkat(dirfd(d), e->d_name, 0);
    closedir(d);
    rmdir(name);
}
void invalidate(int id) {
    pthread_mutex_lock(&lock);
    if (current == id || current == -id)
        stale = true;
    else
        remove_dash(id);
    pthread_mutex_unlock(&lock);
}
static bool encode(int id, bool dash, bool hardware) {
    int fd = source(id);
    if (fd < 0) return false;
    char folder[80], output[128], filter[2][192], rates[2][24], sets[2048] = "id=0,streams=v";
    snprintf(folder, sizeof folder, "/tmp/dash-%d", id);
    if (dash) {
        remove_dash(id);
        if (mkdir(folder, 0700)) {
            close(fd);
            return false;
        }
        snprintf(output, sizeof output, "%s/manifest.mpd", folder);
    } else
        strcpy(output, "/tmp/encoding.mp4");
    sqlite3 *db = connect_db();
    sqlite3_stmt *s = prepare(db, "SELECT height FROM media WHERE id=?");
    sqlite3_bind_int(s, 1, id);
    sqlite3_step(s);
    int h = sqlite3_column_int(s, 0);
    sqlite3_finalize(s);
    sqlite3_close(db);
    int hi = h > 0 && h < 1080 ? h : 1080;
    hi -= hi % 2;
    int low = hi >= 720 ? 480 : hi / 4 * 2;
    if (low < 120) low = 120;
    snprintf(rates[0], 24, "%dk", low >= 360 ? 800 : 380);
    snprintf(rates[1], 24, "%dk", hi >= 900 ? 4500 : hi >= 600 ? 2500 : 1150);
    char *args[128] = {"timeout", "14400", FFMPEG, NULL};
    int n = 0;
    while (args[n])
        n++;
#define ADD(...)                                                                                   \
    do {                                                                                           \
        char *group[] = {__VA_ARGS__, NULL};                                                       \
        for (int g = 0; group[g]; g++)                                                             \
            args[n++] = group[g];                                                                  \
    } while (0)
    if (hardware) ADD("-vaapi_device", DEVICE);
    ADD(INPUT, "-map", "0:v:0");
    if (dash)
        ADD("-map", "0:v:0", "-map", "0:a?");
    else
        ADD("-map", "0:a:0?");
    ADD("-c:v", hardware ? "h264_vaapi" : "libx264", "-threads", "3", "-filter_threads", "2");
    if (!hardware) ADD("-preset", "veryfast");
    if (dash) {
        // Identical 24 fps clocks and closed 96-frame GOPs keep the two
        // representations aligned for a switch at every four-second boundary.
        for (int i = 0; i < 2; i++) {
            snprintf(filter[i], sizeof filter[i], "fps=24,scale=-2:%d,format=%s",
                     i ? hi : low, hardware ? "nv12,hwupload" : "yuv420p");
            ADD(i ? "-filter:v:1" : "-filter:v:0", filter[i], i ? "-b:v:1" : "-b:v:0", rates[i]);
        }
        ADD("-g", "96", "-bf", "0", "-force_key_frames", "expr:gte(t,n_forced*4)");
        if (!hardware) ADD("-sc_threshold", "0");
    } else {
        snprintf(filter[0], sizeof filter[0],
                 "scale='min(iw,1920)':-2:force_original_aspect_ratio=decrease:force_divisible_by="
                 "2,format=%s",
                 hardware ? "nv12,hwupload" : "yuv420p");
        ADD("-vf", filter[0]);
        if (hardware)
            ADD("-b:v", "4500k");
        else
            ADD("-crf", "23");
    }
    ADD("-c:a", "aac", "-b:a", "128k", "-ar", "48000", "-ac", "2");
    if (dash) {
        char *info = tracks(id);
        // Keep languages in separate adaptation sets for external DASH clients.
        sqlite3 *metadata = connect_db();
        sqlite3_stmt *query = prepare(metadata, "SELECT json_array_length(?, '$.audio')");
        sqlite3_bind_text(query, 1, info, -1, SQLITE_STATIC);
        int count = sqlite3_step(query) == SQLITE_ROW ? sqlite3_column_int(query, 0) : 0;
        sqlite3_finalize(query);
        sqlite3_close(metadata);
        sqlite3_free(info);
        for (int i = 0; i < count; i++) {
            size_t used = strlen(sets);
            if (used + 48 >= sizeof sets) {
                close(fd);
                return false;
            }
            snprintf(sets + used, sizeof sets - used, " id=%d,streams=%d", i + 1, i + 2);
        }
        ADD("-f", "dash", "-seg_duration", "4", "-use_template", "1", "-use_timeline", "0",
            "-init_seg_name", "init-$RepresentationID$.mp4", "-media_seg_name",
            "chunk-$RepresentationID$-$Number$.m4s", "-adaptation_sets", sets);
    } else
        ADD("-movflags", "+faststart");
    args[n++] = output;
    args[n] = NULL;
    bool result = run(fd, args, NULL, 0);
    close(fd);
    return result;
}
static void *worker(void *unused) {
    (void)unused;
    int job = current, id = abs(job);
    bool hw = gpu, ok = encode(id, job < 0, hw);
    if (!ok && hw) {
        fprintf(stderr, "VA-API encode failed for %d. Retrying in software.\n", id);
        ok = encode(id, job < 0, false);
        if (ok) gpu = false;
    }
    pthread_mutex_lock(&lock);
    char name[128];
    if (stale) ok = false;
    if (job > 0) {
        snprintf(name, sizeof name, "/tmp/dim-%d.mp4", id);
        if (!ok || rename("/tmp/encoding.mp4", name)) {
            unlink("/tmp/encoding.mp4");
            ok = false;
        }
    } else if (ok) {
        snprintf(name, sizeof name, "/tmp/dash-%d/complete", id);
        int fd = open(name, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
        if (fd >= 0)
            close(fd);
        else
            ok = false;
    }
    if (!ok && job < 0) remove_dash(id);
    failed = ok ? 0 : job;
    current = 0;
    pthread_mutex_unlock(&lock);
    return NULL;
}
static const char *job_status(int job, bool start) {
    int id = abs(job);
    int fd = source(id);
    if (fd < 0) return "missing";
    close(fd);
    char name[128];
    snprintf(name, sizeof name, job > 0 ? "/tmp/dim-%d.mp4" : "/tmp/dash-%d/complete", id);
    if (!access(name, R_OK)) return "ready";
    if (current == job) {
        snprintf(name, sizeof name, "/tmp/dash-%d/manifest.mpd", id);
        if (job < 0 && !stale && !access(name, R_OK)) return "streaming";
        return "working";
    }
    if (!start) return failed == job ? "failed" : "idle";
    if (current) return "busy";
    current = job;
    stale = false;
    failed = 0;
    pthread_t t;
    if (pthread_create(&t, NULL, worker, NULL)) {
        current = 0;
        return "failed";
    }
    pthread_detach(t);
    return "working";
}
static const char *status(int job, bool start) {
    pthread_mutex_lock(&lock);
    const char *r = job_status(job, start);
    pthread_mutex_unlock(&lock);
    return r;
}
const char *convert_video(int id, bool start) { return status(id, start); }
const char *dash_video(int id, bool start) { return status(-id, start); }
int dash_file(int id, const char *file, const char **type) {
    int a, b, n = 0;
    if (!strcmp(file, "manifest.mpd"))
        *type = "application/dash+xml";
    else if (sscanf(file, "init-%5d.mp4%n", &a, &n) == 1 && n > 0 && !file[n])
        *type = a < 2 ? "video/mp4" : "audio/mp4";
    else if (sscanf(file, "chunk-%5d-%8d.m4s%n", &a, &b, &n) == 2 && n > 0 && !file[n])
        *type = a < 2 ? "video/iso.segment" : "audio/iso.segment";
    else
        return -1;
    const char *r = dash_video(id, false);
    if (strcmp(r, "ready") && strcmp(r, "streaming")) return -1;
    char name[160];
    snprintf(name, sizeof name, "/tmp/dash-%d/%s", id, file);
    return open(name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
}
