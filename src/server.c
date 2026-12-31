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
    int fd =
        !strncmp(kind, "dash/", 5) ? dash_file(id, kind + 5, &type) : open_asset(id, kind, &type);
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
static void json(Http *h, char *data) {
    if (!data) return reply(h, 502, "Could not retrieve metadata");
    header(h, "content-type", "application/json");
    fio_http_write(h, .buf = data, .len = strlen(data), .dealloc = sqlite3_free, .finish = 1);
}
static bool body_text(Http *h, char *dest, size_t cap) {
    fio_str_info_s value = fio_http_body_read(h, cap);
    if (value.len >= cap || (value.len && memchr(value.buf, 0, value.len))) return false;
    if (value.len) memcpy(dest, value.buf, value.len);
    dest[value.len] = 0;
    return true;
}
static bool guests_enabled(void) {
    const char *setting = getenv("DIM_GUESTS");
    return !need_setup() && setting && !strcmp(setting, "1");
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
    fio_str_info_s cookie = fio_http_cookie(h, "dim_sid", 7);
    Viewer v = identify(cookie.buf, cookie.len);
    if (!post && equals(path, "/api/session")) {
        return json(h, sqlite3_mprintf("{\"setup\":%d,\"user\":\"%s\",\"admin\":%d,\"guests\":%d,"
                                       "\"revision\":%u,\"encoder\":\"%s\"}",
                                       need_setup(), v.name, v.admin, guests_enabled(), revision(),
                                       encoder_name()));
    }
    if (post) {
        const char *actions[] = {"setup",    "login", "logout", "users",
                                 "password", "reset", "toggle", NULL};
        for (int i = 0; actions[i]; i++) {
            char url[64];
            snprintf(url, sizeof url, "/api/%s", actions[i]);
            if (!equals(path, url)) continue;
            if (i > 1 && !v.id) return reply(h, 401, "Sign in");
            char body[1024], token[65] = {0};
            if (!body_text(h, body, sizeof body)) return reply(h, 400, "Invalid request");
            int status = account_request(v, actions[i], body, token);
            explicit_bzero(body, sizeof body);
            if (status == 200 && (*token || i == 2)) {
                bool secure =
                    (getenv("DIM_SECURE_COOKIE") && !strcmp(getenv("DIM_SECURE_COOKIE"), "1")) ||
                    equals(fio_http_request_header(h, FIO_STR_INFO1("x-forwarded-proto"), 0),
                           "https");
                fio_http_cookie_set(
                    h, .name = FIO_STR_INFO1("dim_sid"), .value = FIO_STR_INFO1(token),
                    .path = FIO_STR_INFO1("/"), .http_only = 1, .secure = secure,
                    .max_age = *token ? 604800 : -1, .same_site = FIO_HTTP_COOKIE_SAME_SITE_STRICT);
            }
            return reply(h, status, status == 200 ? "ok" : "Account request failed");
        }
    }
    if (!v.id && !guests_enabled()) return reply(h, 401, "Sign in");
    if (!v.id && (equals(path, "/api/users") || equals(path, "/api/scan")))
        return reply(h, 401, "Sign in");
    if (!post && equals(path, "/api/users")) {
        if (!v.admin) return reply(h, 403, "Administrator required");
        return json(h, users());
    }
    if (post && equals(path, "/api/scan") && !v.admin)
        return reply(h, 403, "Administrator required");
    if (!post && equals(path, "/api/catalog")) {
        char *data = catalog(v.id);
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
    long long id, value;
    if (!n || !number(key, &id) || !id || id > INT_MAX) return reply(h, 404, "Not found");
    // Guests may read playback assets and request the shared, single-slot encoder.
    // Deny all other routes by default, including every per-viewer mutation.
    if (!v.id) {
        bool encode = (!strcmp(kind, "dash") || !strcmp(kind, "convert")) && !route[n];
        bool playback = !post && (!strcmp(kind, "stream") || !strcmp(kind, "art") ||
                                  !strcmp(kind, "captions") || !strcmp(kind, "tracks") ||
                                  !strcmp(kind, "compatible") || !strcmp(kind, "dash"));
        if (!encode && !playback) return reply(h, 401, "Sign in");
    }
    if (!post && route[n] == '/' && !strcmp(kind, "dash")) {
        char asset[110];
        snprintf(asset, sizeof asset, "dash/%s", route + n + 1);
        return send_asset(h, id, asset);
    }
    if (!route[n]) {
        if (!strcmp(kind, "dash")) return reply(h, 200, dash_video(id, post));
        if (!post && !strcmp(kind, "tracks")) return json(h, tracks(id));
        if (post && (!strcmp(kind, "find") || !strcmp(kind, "match"))) {
            if (!v.admin) return reply(h, 403, "Administrator required");
            char text[256];
            if (!body_text(h, text, sizeof text) || !*text) return reply(h, 400, "Enter a title");
            if (!strcmp(kind, "find")) return json(h, find_matches(id, text));
            if (!set_match(id, text)) return reply(h, 422, "Could not apply match");
            return reply(h, 200, "ok");
        }
        if (!strcmp(kind, "convert")) return reply(h, 200, convert_video(id, post));
        if (!post) return send_asset(h, id, kind);
    }
    if (post && route[n] == '/' && strlen(route + n + 1) < sizeof val) {
        strcpy(val, route + n + 1);
        bool save = !strcmp(kind, "save");
        if ((save || !strcmp(kind, "progress")) && number(val, &value) &&
            value <= (save ? 1 : INT_MAX)) {
            if (!update(v.id, id, save, value)) return reply(h, 409, "Unable to save");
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
