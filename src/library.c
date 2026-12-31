#define _GNU_SOURCE
#include "library.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/openat2.h>
#include <pthread.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

static atomic_bool scanning, scan_error;
static int roots[2];
static const char *database = "/state/dim.db";

static sqlite3 *connect_db(void) {
    sqlite3 *db;
    if (sqlite3_open(database, &db) != SQLITE_OK) {
        fprintf(stderr, "Cannot open %s: %s\n", database, sqlite3_errmsg(db));
        exit(1);
    }
    sqlite3_busy_timeout(db, 5000);
    return db;
}
static sqlite3_stmt *prepare(sqlite3 *db, const char *sql) {
    sqlite3_stmt *s;
    if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) {
        fprintf(stderr, "Database error: %s\n", sqlite3_errmsg(db));
        exit(1);
    }
    return s;
}
#define bindstr(s, n, str) sqlite3_bind_text(s, n, str, -1, SQLITE_TRANSIENT)
#define col(s, n) ((const char *)sqlite3_column_text(s, n))

// Resolve even nested paths inside their mount, including when a file is
// replaced between a scan and a request. Only regular files can be streamed.
static int media_fd(int sample, const char *file) {
    struct open_how how = {.flags = O_RDONLY | O_CLOEXEC | O_NONBLOCK,
                           .resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS};
    int fd = syscall(SYS_openat2, roots[sample], file, &how, sizeof how);
    struct stat st;
    if (fd >= 0 && (fstat(fd, &st) || !S_ISREG(st.st_mode))) {
        close(fd);
        return -1;
    }
    return fd;
}

static const char *mime_for(const char *path) {
    static const char *types[][2] = {{".mp4", "video/mp4"},
                                     {".m4v", "video/mp4"},
                                     {".mov", "video/quicktime"},
                                     {".mkv", "video/x-matroska"},
                                     {".webm", "video/webm"},
                                     {".avi", "video/x-msvideo"},
                                     {".ogv", "video/ogg"},
                                     {".mpeg", "video/mpeg"},
                                     {".mpg", "video/mpeg"},
                                     {".ts", "video/mp2t"},
                                     {".m2ts", "video/mp2t"},
                                     {".wmv", "video/x-ms-wmv"},
                                     {NULL, NULL}};
    const char *ext = strrchr(path, '.');
    for (int i = 0; ext && types[i][0]; i++)
        if (!strcasecmp(ext, types[i][0])) return types[i][1];
    return NULL;
}

// No shell interpolation. Pass only the already-open input to the decoder.
extern char **environ;
static bool run(int fd, char *argv[], char *out, size_t size) {
    int p[2];
    if (fd < 0 || pipe2(p, O_CLOEXEC)) return false;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, p[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, fd, 9);
    pid_t pid;
    int rc = posix_spawnp(&pid, argv[0], &actions, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(p[1]);
    char buf[2048];
    ssize_t n;
    while ((n = read(p[0], buf, sizeof buf)) > 0) {
        if (size > 1) {
            size_t take = (size_t)n < size ? (size_t)n : size - 1;
            memcpy(out, buf, take);
            out += take;
            *out = 0;
            size -= take;
        }
    }
    close(p[0]);
    if (rc) return false;
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return false;
    return WIFEXITED(status) && !WEXITSTATUS(status);
}
#define INPUT                                                                                      \
    "-protocol_whitelist", "file", "-format_whitelist",                                            \
        "mov,matroska,webm,avi,ogg,mpeg,mpegts,asf", "-i", "/proc/self/fd/9"
#define FFMPEG "ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-threads", "2"
static int probe(int fd, int *height) {
    char data[256] = {0};
    char *argv[] = {"timeout",
                    "25",
                    "ffprobe",
                    "-v",
                    "error",
                    INPUT,
                    "-select_streams",
                    "v:0",
                    "-show_entries",
                    "stream=height:format=duration",
                    "-of",
                    "default=nw=1",
                    NULL};
    if (!run(fd, argv, data, sizeof data)) return 0;
    char *h = strstr(data, "height="), *d = strstr(data, "duration=");
    *height = h ? atoi(h + 7) : 0;
    double seconds = d ? atof(d + 9) : 0;
    return seconds > 0 && seconds < INT_MAX - 1 ? (int)(seconds + 0.5) : 0;
}
static void thumbnail(int fd, int id, int duration) {
    char file[80], tmp[80], at[32];
    snprintf(file, sizeof file, "/state/%d.jpg", id);
    snprintf(tmp, sizeof tmp, "/state/%d.tmp.jpg", id);
    snprintf(at, sizeof at, "%d", duration / 4);
    char *argv[] = {"timeout", "40",        FFMPEG, "-ss", at,
                    INPUT,     "-frames:v", "1",    "-vf", "scale='min(iw,1280)':-2",
                    "-q:v",    "3",         tmp,    NULL};
    if (run(fd, argv, NULL, 0) && !rename(tmp, file)) return;
    unlink(tmp);
    unlink(file);
}

struct sample {
    char *key, *title, *year, *genre, *description;
};
static const struct sample films[] = {
    {"spring", "Spring", "2019", "Fantasy • Adventure",
     "A shepherd girl and her dog venture into a frozen valley to awaken the ancient spirits of "
     "spring."},
    {"tears-of-steel", "Tears of Steel", "2012", "Sci-Fi • Action",
     "In a ruined Amsterdam, a crew of scientists stages a reunion between lost lovers to save the "
     "world from robots."},
    {"sprite-fright", "Sprite Fright", "2021", "Horror • Comedy",
     "A group of rowdy campers discovers the little creatures guarding a quiet English forest."},
    {"wing-it", "Wing It!", "2023", "Comedy • Adventure",
     "A cat wants a quiet afternoon. His dog has other plans involving a homemade rocket."},
    {"big-buck-bunny", "Big Buck Bunny", "2008", "Comedy • Family",
     "A gentle giant turns the tables on three troublemakers who have taken over his meadow."},
    {"hero", "Hero", "2018", "Action • Fantasy",
     "A lone rider faces an unexpected test of courage in a world of hand-drawn machines."},
    {"coffee-run", "Coffee Run", "2020", "Comedy • Romance",
     "A cup of coffee sends a young woman racing through memories of an old relationship."},
    {"singularity", "Singularity", "2026", "Sci-Fi • Adventure",
     "When a cosmic storm swallows his icy home, a tiny creature finds shelter among strangers."},
    {"glass-half", "Glass Half", "2015", "Comedy • Animation",
     "Two opinionated critics meet in an art gallery and struggle to agree on what they see."},
    {"charge", "Charge", "2022", "Sci-Fi • Action",
     "In a world starved of power, a man breaks into a battery factory and comes face to face with "
     "its robotic guardian."}};
static void parse_name(char *title, char year[8], int *season, int *ep) {
    for (char *p = title; *p; p++) {
        if (*p == '.' || *p == '_') *p = ' ';
        int a, b;
        if ((*p == 's' || *p == 'S') && sscanf(p + 1, "%3d%*[Ee]%4d", &a, &b) == 2 && a >= 0 &&
            b > 0) {
            *season = a;
            *ep = b;
            *p = 0;
            break;
        }
    }
    for (char *p = title + (*title != 0); *p; p++) {
        if (!isdigit((unsigned char)p[-1]) && strspn(p, "0123456789") == 4 && atoi(p) >= 1888 &&
            atoi(p) <= 2100) {
            memcpy(year, p, 4);
            *p = 0;
            break;
        }
    }
    size_t n = strlen(title);
    while (n && strchr(" -([", title[n - 1]))
        title[--n] = 0;
}
static int sidecar(const char *path, const char *ext) {
    char file[PATH_MAX];
    int n = snprintf(file, sizeof file, "%.*s%s", (int)(strrchr(path, '.') - path), path, ext);
    return n > 0 && n < PATH_MAX ? media_fd(0, file) : -1;
}

// Convert SubRip files to a browser-readable track, using a temporary
// file so concurrent players never see a partially written track.
static bool subtitle(int input, int id) {
    char file[80], tmp[80];
    snprintf(file, sizeof file, "/state/%d.vtt", id);
    snprintf(tmp, sizeof tmp, "/state/%d.tmp.vtt", id);
    struct stat source, cached;
    if (!fstat(input, &source) && !stat(file, &cached) && cached.st_mtime == source.st_mtime)
        return true;
    char *cmd[] = {"timeout", "15",  FFMPEG, "-protocol_whitelist", "file",
                   "-f",      "srt", "-i",   "/proc/self/fd/9",     tmp,
                   NULL};
    if (run(input, cmd, NULL, 0) && !rename(tmp, file)) {
        if (!fstat(input, &source)) {
            struct timespec t[2] = {source.st_atim, source.st_mtim};
            utimensat(AT_FDCWD, file, t, 0);
        }
        return true;
    }
    unlink(tmp);
    return false;
}

static void index_video(sqlite3 *db, int sample, const char *path) {
    int fd = media_fd(sample, path);
    struct stat st;
    if (fd < 0) {
        perror(path);
        scan_error = true;
        return;
    }
    if (fstat(fd, &st) || !st.st_size) {
        close(fd);
        return;
    }
    char name[NAME_MAX + 1], year[8] = {0}, json[16385] = {0};
    const char *base = strrchr(path, '/');
    const char *filename = base ? base + 1 : path;
    if (strlen(filename) >= sizeof name) {
        close(fd);
        return;
    }
    strcpy(name, filename);
    *strrchr(name, '.') = 0;
    int ep = 0, season = 0, rank = 0, sub = 0;
    const char *title = name, *genre = "Movie", *description = "", *key = "";
    if (sample) {
        for (size_t i = 0; i < sizeof films / sizeof films[0]; i++) {
            const struct sample *m = films + i;
            if (strcmp(name, m->key)) continue;
            rank = i + 1;
            key = m->key;
            title = m->title;
            genre = m->genre;
            description = m->description;
            strcpy(year, m->year);
        }
        if (!rank) {
            close(fd);
            return;
        }
    } else {
        parse_name(name, year, &season, &ep);
        if (ep) genre = "TV Show";
        if (!*name) title = base ? base + 1 : path;
        int f = sidecar(path, ".json");
        if (f >= 0) {
            read(f, json, sizeof json - 1);
            close(f);
        }
        f = sidecar(path, ".vtt");
        if (f >= 0) {
            sub = 1;
            close(f);
        }
    }
    sqlite3_stmt *s =
        prepare(db, "SELECT id,duration,height,size,mtime FROM media WHERE sample=? AND path=?");
    sqlite3_bind_int(s, 1, sample);
    bindstr(s, 2, path);
    bool found = sqlite3_step(s) == SQLITE_ROW;
    int id = sqlite3_column_int(s, 0), duration = sqlite3_column_int(s, 1),
        height = sqlite3_column_int(s, 2);
    bool changed = !found || st.st_size != sqlite3_column_int64(s, 3) ||
                   st.st_mtime != sqlite3_column_int64(s, 4);
    sqlite3_finalize(s);
    if (changed) {
        duration = probe(fd, &height);
        if (found) {
            char old[80];
            snprintf(old, sizeof old, "/tmp/dim-%d.mp4", id);
            unlink(old);
        }
    }
    int srt = (!sample && !sub) ? sidecar(path, ".srt") : -1;
    if (srt >= 0) sub = 2;
    s = prepare(
        db,
        "WITH meta(j) AS (SELECT CASE WHEN json_valid(?1) THEN ?1 ELSE '{}' END) "
        "INSERT INTO "
        "media(sample,path,title,year,genre,description,season,episode,sub,duration,height,size,"
        "mtime,art,rank) "
        "SELECT ?2,?3,coalesce(j->>'title',?4),coalesce(j->>'year',?5),coalesce(j->>'genre',?6),"
        "coalesce(j->>'description',?7),?8,?9,?10,?11,?12,?13,?14,?15,?16 FROM meta WHERE 1 "
        "ON CONFLICT(sample,path) DO UPDATE SET "
        "title=excluded.title,year=excluded.year,genre=excluded.genre,"
        "description=excluded.description,season=excluded.season,episode=excluded.episode,sub="
        "excluded.sub,"
        "duration=excluded.duration,height=excluded.height,size=excluded.size,mtime=excluded.mtime,"
        "present=1,art=excluded.art,rank=excluded.rank RETURNING id");
    bindstr(s, 1, json);
    sqlite3_bind_int(s, 2, sample);
    bindstr(s, 3, path);
    bindstr(s, 4, title);
    bindstr(s, 5, year);
    bindstr(s, 6, genre);
    bindstr(s, 7, description);
    sqlite3_bind_int(s, 8, season);
    sqlite3_bind_int(s, 9, ep);
    sqlite3_bind_int(s, 10, sub);
    sqlite3_bind_int(s, 11, duration);
    sqlite3_bind_int(s, 12, height);
    sqlite3_bind_int64(s, 13, st.st_size);
    sqlite3_bind_int64(s, 14, st.st_mtime);
    bindstr(s, 15, key);
    sqlite3_bind_int(s, 16, rank);
    if (sqlite3_step(s) == SQLITE_ROW)
        id = sqlite3_column_int(s, 0);
    else {
        fprintf(stderr, "Scan error: %s\n", sqlite3_errmsg(db));
        scan_error = true;
    }
    if (sqlite3_finalize(s) != SQLITE_OK) scan_error = true;
    s = prepare(db, "INSERT OR IGNORE INTO seen VALUES(?)");
    sqlite3_bind_int(s, 1, id);
    sqlite3_step(s);
    sqlite3_finalize(s);
    if (srt >= 0) {
        if (id && !subtitle(srt, id)) {
            s = prepare(db, "UPDATE media SET sub=0 WHERE id=?");
            sqlite3_bind_int(s, 1, id);
            sqlite3_step(s);
            sqlite3_finalize(s);
        }
        close(srt);
    }
    if (!sample && id && changed) thumbnail(fd, id, duration);
    close(fd);
}
static void walk(sqlite3 *db, int sample, int dir, const char *prefix, int depth) {
    DIR *d = dir >= 0 ? fdopendir(dir) : NULL;
    if (!d) {
        if (dir >= 0) close(dir);
        scan_error = true;
        return;
    }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char path[PATH_MAX];
        if (snprintf(path, sizeof path, "%s%s%s", prefix, *prefix ? "/" : "", de->d_name) >=
            PATH_MAX)
            continue;
        struct stat st;
        if (fstatat(dir, de->d_name, &st, AT_SYMLINK_NOFOLLOW)) continue;
        if (S_ISDIR(st.st_mode) && depth < 40 && !sample)
            walk(db, sample, openat(dir, de->d_name, O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC), path,
                 depth + 1);
        else if (S_ISREG(st.st_mode) && mime_for(path))
            index_video(db, sample, path);
    }
    closedir(d);
}
static void *scan_worker(void *unused) {
    (void)unused;
    sqlite3 *db = connect_db();
    sqlite3_exec(db, "CREATE TEMP TABLE seen(id INTEGER PRIMARY KEY)", 0, 0, 0);
    for (int i = 0; i < 2; i++)
        if (roots[i] >= 0)
            walk(db, i, openat(roots[i], ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC), "", 0);
    if (!scan_error &&
        sqlite3_exec(
            db, "UPDATE media SET present=0 WHERE present=1 AND id NOT IN (SELECT id FROM seen)", 0,
            0, 0))
        scan_error = true;
    sqlite3_close(db);
    scanning = false;
    return NULL;
}
bool scan(void) {
    if (atomic_exchange(&scanning, true)) return true;
    scan_error = false;
    pthread_t thread;
    if (pthread_create(&thread, NULL, scan_worker, NULL)) {
        scanning = false;
        return false;
    }
    pthread_detach(thread);
    return true;
}
void init_library(void) {
    roots[0] = open("/library", O_DIRECTORY | O_CLOEXEC);
    roots[1] = getenv("DIM_SAMPLES") && !strcmp(getenv("DIM_SAMPLES"), "0")
                   ? -1
                   : open("/samples", O_DIRECTORY | O_CLOEXEC);
    if (roots[0] < 0) {
        perror("/library");
        exit(1);
    }
    sqlite3 *db = connect_db();
    if (sqlite3_exec(
            db,
            "CREATE TABLE IF NOT EXISTS media(id INTEGER PRIMARY KEY, sample INT,path TEXT,"
            "title TEXT,year TEXT,genre TEXT,description TEXT,season INT,episode INT,sub "
            "INT,duration INT,"
            "height INT,size INT,mtime INT,art TEXT,rank INT,present INT DEFAULT 1,"
            "saved INT DEFAULT 0,delta INT DEFAULT 0,watched INT DEFAULT 0, UNIQUE(sample,path))",
            0, 0, 0)) {
        fprintf(stderr, "Cannot initialize library: %s\n", sqlite3_errmsg(db));
        exit(1);
    }
    sqlite3_close(db);
    scan();
}

// Tab-separated fields keep the wire format simple for the freestanding
// WebAssembly reader. The browser bridge passes the bytes through unchanged.
char *catalog(void) {
    sqlite3 *db = connect_db();
    sqlite3_str *out = sqlite3_str_new(db);
    int busy = scanning;
    sqlite3_str_appendf(out, "%d\n", busy ? 1 : scan_error ? 2 : 0);
    sqlite3_stmt *s =
        prepare(db, "SELECT "
                    "id,title,year,genre,description,season,episode,sub,duration,height,art,saved,"
                    "delta,watched,mtime "
                    "FROM media WHERE present=1 AND (sample=0 OR ?1) "
                    "ORDER BY sample, CASE WHEN sample=1 THEN rank ELSE -id END LIMIT ?2");
    sqlite3_bind_int(s, 1, roots[1] >= 0);
    sqlite3_bind_int(s, 2, busy ? 60 : 10000);
    while (sqlite3_step(s) == SQLITE_ROW) {
        for (int i = 0; i < 15; i++) {
            const unsigned char *field = sqlite3_column_text(s, i);
            if (i) sqlite3_str_appendchar(out, 1, '\t');
            for (int j = 0; field && field[j] && j < (i == 4 ? 1024 : 256); j++)
                sqlite3_str_appendchar(out, 1, field[j] < 32 ? ' ' : field[j]);
        }
        sqlite3_str_appendchar(out, 1, '\n');
    }
    sqlite3_finalize(s);
    char *data = sqlite3_str_finish(out);
    sqlite3_close(db);
    return data;
}
bool update(int id, bool saved, int value) {
    sqlite3 *db = connect_db();
    sqlite3_stmt *s = prepare(
        db, saved ? "UPDATE media SET saved=? WHERE id=? AND present=1"
                  : "UPDATE media SET delta=?,watched=unixepoch() WHERE id=? AND present=1");
    sqlite3_bind_int(s, 1, value);
    sqlite3_bind_int(s, 2, id);
    bool ok = sqlite3_step(s) == SQLITE_DONE && sqlite3_changes(db);
    sqlite3_finalize(s);
    sqlite3_close(db);
    return ok;
}
int open_asset(int id, const char *kind, const char **mime) {
    sqlite3 *db = connect_db();
    sqlite3_stmt *s = prepare(
        db, "SELECT sample,path,sub FROM media WHERE id=? AND present=1 AND (sample=0 OR ?)");
    sqlite3_bind_int(s, 1, id);
    sqlite3_bind_int(s, 2, roots[1] >= 0);
    int fd = -1;
    if (sqlite3_step(s) == SQLITE_ROW) {
        int sample = sqlite3_column_int(s, 0);
        const char *path = col(s, 1);
        if (!strcmp(kind, "stream")) {
            if (!sample) {
                char name[128];
                snprintf(name, sizeof name, "/tmp/dim-%d.mp4", id);
                fd = open(name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
            }
            if (fd >= 0) {
                *mime = "video/mp4";
            } else
                *mime = mime_for(path);
            if (fd < 0 && *mime) fd = media_fd(sample, path);
        } else if (!sample && !strcmp(kind, "captions")) {
            *mime = "text/vtt";
            fd = sidecar(path, ".vtt");
            if (fd < 0 && sqlite3_column_int(s, 2) == 2) {
                char name[80];
                snprintf(name, sizeof name, "/state/%d.vtt", id);
                fd = open(name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
            }
        } else if (!sample && !strcmp(kind, "art")) {
            *mime = "image/jpeg";
            fd = sidecar(path, ".jpg");
            if (fd < 0) {
                char name[80];
                snprintf(name, sizeof name, "/state/%d.jpg", id);
                fd = open(name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
            }
        } else if (!strcmp(kind, "compatible")) {
            *mime = "video/mp4";
            char name[128];
            snprintf(name, sizeof name, "/tmp/dim-%d.mp4", id);
            fd = open(name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        }
    }
    sqlite3_finalize(s);
    sqlite3_close(db);
    return fd;
}

// One bounded compatibility encode at a time. A completed MP4 supports
// the same seek and resume path as an original file.
static atomic_int current_job, failed_job;
static void *encode(void *arg) {
    (void)arg;
    int id = current_job;
    const char *type;
    int fd = open_asset(id, "stream", &type);
    char name[128];
    snprintf(name, sizeof name, "/tmp/dim-%d.mp4", id);
    char *cmd[] = {
        "timeout",
        "14400",
        FFMPEG,
        INPUT,
        "-map",
        "0:v:0",
        "-map",
        "0:a:0?",
        "-vf",
        "scale='min(iw,1920)':-2:force_original_aspect_ratio=decrease:force_divisible_by=2",
        "-pix_fmt",
        "yuv420p",
        "-c:v",
        "libx264",
        "-threads",
        "3",
        "-preset",
        "veryfast",
        "-crf",
        "23",
        "-c:a",
        "aac",
        "-ac",
        "2",
        "-movflags",
        "+faststart",
        "/tmp/encoding.mp4",
        NULL};
    if (!run(fd, cmd, NULL, 0) || rename("/tmp/encoding.mp4", name)) {
        unlink("/tmp/encoding.mp4");
        failed_job = id;
    }
    if (fd >= 0) close(fd);
    current_job = 0;
    return NULL;
}
const char *convert_video(int id, bool start) {
    char name[128];
    snprintf(name, sizeof name, "/tmp/dim-%d.mp4", id);
    if (!access(name, R_OK)) return "ready";
    if (current_job == id) return "working";
    if (!start) return failed_job == id ? "failed" : "idle";
    int expected = 0;
    if (!atomic_compare_exchange_strong(&current_job, &expected, id)) return "busy";
    failed_job = 0;
    pthread_t t;
    if (pthread_create(&t, NULL, encode, NULL)) {
        current_job = 0;
        return "failed";
    }
    pthread_detach(t);
    return "working";
}
