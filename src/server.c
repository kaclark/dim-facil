#define _GNU_SOURCE
#define FIO_HTTP
#include "fio-stl.h"
#include "library.h"
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>

typedef fio_http_s Http;
static void header(Http *h, char *key, const char *value) {
    fio_http_response_header_set(h, FIO_STR_INFO1(key), FIO_STR_INFO1((char *)value));
}
static void reply(Http *h, int status, const char *text) {
    fio_http_status_set(h, status);
    header(h, "content-type", "text/plain; charset=utf-8");
    fio_http_write(h, .buf = text, .len = strlen(text), .copy = 1, .finish = 1);
}
static bool number(const char *s, long long *out) {
    if (!*s || strspn(s, "0123456789") != strlen(s)) return false;
    errno = 0;
    *out = strtoll(s, NULL, 10);
    return !errno;
}
static bool get_range(fio_str_info_s range, long long size, long long *first, long long *last) {
    char value[96];
    if (range.len < 8 || range.len >= sizeof value || memcmp(range.buf, "bytes=", 6)) return false;
    memcpy(value, range.buf, range.len);
    value[range.len] = 0;
    char *start = value + 6, *end = strchr(start, '-');
    if (!end) return false;
    *end++ = 0;
    if (!*start) {
        long long suffix;
        if (!number(end, &suffix) || !suffix) return false;
        *first = suffix >= size ? 0 : size - suffix;
    } else {
        if (!number(start, first) || (*end && !number(end, last))) return false;
        if (*last >= size) *last = size - 1;
    }
    return *first <= *last;
}
static void send_asset(Http *h, int id, const char *kind) {
    const char *type = NULL;
    int fd = open_asset(id, kind, &type);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || st.st_size <= 0) {
        if (fd >= 0) close(fd);
        return reply(h, 404, "File unavailable");
    }
    long long size = st.st_size, start = 0, end = size - 1;
    fio_str_info_s range = fio_http_request_header(h, FIO_STR_INFO1("range"), 0);
    header(h, "accept-ranges", "bytes");
    if (range.len) {
        char value[96];
        if (!get_range(range, size, &start, &end)) {
            close(fd);
            snprintf(value, sizeof value, "bytes */%lld", size);
            header(h, "content-range", value);
            return reply(h, 416, "Invalid range");
        }
        snprintf(value, sizeof value, "bytes %lld-%lld/%lld", start, end, size);
        header(h, "content-range", value);
        fio_http_status_set(h, 206);
    }
    header(h, "content-type", type);
    fio_http_write(h, .fd = fd, .offset = start, .len = end - start + 1, .finish = 1);
}
static bool equals(fio_str_info_s a, const char *b) {
    return a.len == strlen(b) && !memcmp(a.buf, b, a.len);
}
static void request(Http *h) {
    fio_str_info_s method = fio_http_method(h), path = fio_http_path(h);
    bool post = equals(method, "POST");
    header(h, "cache-control", "no-store");
    header(h, "x-content-type-options", "nosniff");
    header(h, "cross-origin-resource-policy", "same-origin");
    if (!post && !equals(method, "GET") && !equals(method, "HEAD"))
        return reply(h, 405, "Method not allowed");
    if (post && !equals(fio_http_request_header(h, FIO_STR_INFO1("x-dim"), 0), "1"))
        return reply(h, 403, "Missing client header");
    if (!post && equals(path, "/health")) return reply(h, 200, "ok");
    if (!post && equals(path, "/api/catalog")) {
        char *data = catalog();
        if (!data) return reply(h, 500, "Database error");
        header(h, "content-type", "text/tab-separated-values; charset=utf-8");
        fio_http_write(h, .buf = data, .len = strlen(data), .dealloc = sqlite3_free, .finish = 1);
        return;
    }
    if (post && equals(path, "/api/scan")) return reply(h, scan() ? 202 : 503, "scan");
    char route[96] = {0}, kind[24] = {0}, key[12] = {0}, val[12] = {0};
    if (path.len >= sizeof route) return reply(h, 404, "Not found");
    memcpy(route, path.buf, path.len);
    int n = 0;
    sscanf(route, "/api/%23[a-z]/%10[0-9]%n", kind, key, &n);
    long long id, v;
    if (!n || !number(key, &id) || !id || id > INT_MAX) return reply(h, 404, "Not found");
    if (!route[n]) {
        if (!strcmp(kind, "convert")) return reply(h, 200, convert_video(id, post));
        if (!post) return send_asset(h, id, kind);
    }
    if (post && route[n] == '/' && strlen(route + n + 1) < sizeof val) {
        strcpy(val, route + n + 1);
        bool save = !strcmp(kind, "save");
        if ((save || !strcmp(kind, "progress")) && number(val, &v) && v <= (save ? 1 : INT_MAX)) {
            if (!update(id, save, v)) return reply(h, 409, "Unable to save");
            return reply(h, 200, "ok");
        }
    }
    reply(h, 404, "Not found");
}
int main(void) {
    init_library();
    static fio_io_async_s queue;
    fio_io_async_attach(&queue, 4);
    fio_http_mimetype_register("wasm", 4, FIO_STR_INFO1("application/wasm"));
    fio_http_mimetype_register("vtt", 3, FIO_STR_INFO1("text/vtt; charset=utf-8"));
    fio_http_mimetype_register("typ", 3, FIO_STR_INFO1("text/plain; charset=utf-8"));
    if (!fio_http_listen("tcp://0.0.0.0:8000", .on_http = request, .queue = &queue,
                         .public_folder = FIO_STR_INFO1("web"), .max_body_size = 4096,
                         .max_age = 0))
        return 1;
    fio_io_start(0);
    return 0;
}
