#define _GNU_SOURCE
#include "library.h"
#include <curl/curl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define bind(s, n, t) sqlite3_bind_text(s, n, t, -1, SQLITE_TRANSIENT)
#define text(s, n) ((const char *)sqlite3_column_text(s, n))
#define PROVIDER "https://v3-cinemeta.strem.io/"
struct response {
    char *body;
    size_t length;
};
static size_t receive(char *p, size_t size, size_t n, void *opaque) {
    struct response *r = opaque;
    size_t bytes = size * n;
    if (bytes > 4194304 - r->length) return 0;
    char *buf = realloc(r->body, r->length + bytes + 1);
    if (!buf) return 0;
    memcpy(buf + r->length, p, bytes);
    r->body = buf;
    r->length += bytes;
    buf[r->length] = 0;
    return bytes;
}
static char *fetch(const char *type, const char *value, bool search) {
    CURL *c = curl_easy_init();
    if (!c) return NULL;
    struct response r = {0};
    char *q = curl_easy_escape(c, value, 0);
    char url[2048];
    if (!q) {
        curl_easy_cleanup(c);
        return NULL;
    }
    snprintf(url, sizeof url,
             search ? PROVIDER "catalog/%s/top/search=%s.json" : PROVIDER "meta/%s/%s.json", type,
             q);
    curl_free(q);
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "DimLocal/1.0");
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 12L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &r);
    CURLcode rc = curl_easy_perform(c);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK) {
        free(r.body);
        return NULL;
    }
    return r.body;
}
void init_matcher(void) {
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) exit(1);
    sqlite3 *db = connect_db();
    if (sqlite3_exec(db,
                     "CREATE TABLE IF NOT EXISTS matches(mid INT PRIMARY KEY,external TEXT,title "
                     "TEXT,year TEXT,genre TEXT,description TEXT);"
                     "CREATE TABLE IF NOT EXISTS attempts(mid INT PRIMARY KEY,stamp INT);",
                     0, 0, 0))
        exit(1);
    sqlite3_close(db);
}
static const char *kind(sqlite3 *db, int id) {
    sqlite3_stmt *s =
        prepare(db, "SELECT episode FROM media WHERE id=? AND sample=0 AND present=1");
    sqlite3_bind_int(s, 1, id);
    const char *type =
        sqlite3_step(s) == SQLITE_ROW ? (sqlite3_column_int(s, 0) ? "series" : "movie") : NULL;
    sqlite3_finalize(s);
    return type;
}
char *find_matches(int id, const char *title) {
    if (!title || !*title || strlen(title) > 250) return NULL;
    sqlite3 *db = connect_db();
    const char *type = kind(db, id);
    char *data = type ? fetch(type, title, true) : NULL, *out = NULL;
    if (data) {
        sqlite3_stmt *s = prepare(db, "SELECT "
                                      "json_group_array(json_object('id',value->>'id','title',"
                                      "value->>'name','year',value->>'releaseInfo')) "
                                      "FROM json_each(?,'$.metas') WHERE value->>'id' LIKE 'tt%'");
        bind(s, 1, data);
        if (sqlite3_step(s) == SQLITE_ROW) out = sqlite3_mprintf("%s", text(s, 0));
        sqlite3_finalize(s);
        free(data);
    }
    sqlite3_close(db);
    return out;
}
bool set_match(int id, const char *external) {
    if (!external) return false;
    bool clear = !strcmp(external, "clear");
    if (!clear && (strncmp(external, "tt", 2) || strlen(external) < 5 || strlen(external) > 14 ||
                   strspn(external + 2, "0123456789") != strlen(external) - 2))
        return false;
    sqlite3 *db = connect_db();
    const char *type = kind(db, id);
    char *data = type && !clear ? fetch(type, external, false) : NULL;
    bool ok = false;
    if (type && (data || clear)) {
        sqlite3_stmt *s = prepare(db, clear ? "DELETE FROM matches WHERE mid=?1"
                                            : "INSERT OR REPLACE INTO matches SELECT "
                                              "?1,?2,j->>'name',substr(j->>'releaseInfo',1,4),"
                                              "(SELECT group_concat(value,' • ') FROM "
                                              "json_each(j,'$.genres')),j->>'description' "
                                              "FROM (SELECT json_extract(?3,'$.meta') j) WHERE "
                                              "j->>'id'=?2 AND length(j->>'name')>0");
        sqlite3_bind_int(s, 1, id);
        if (data) {
            bind(s, 2, external);
            bind(s, 3, data);
        }
        ok = sqlite3_step(s) == SQLITE_DONE && sqlite3_changes(db);
        sqlite3_finalize(s);
        if (ok && clear) {
            s = prepare(db, "INSERT OR REPLACE INTO attempts VALUES(?,253402300799)");
            sqlite3_bind_int(s, 1, id);
            sqlite3_step(s);
            sqlite3_finalize(s);
        }
        if (ok) changed_library();
    }
    free(data);
    sqlite3_close(db);
    return ok;
}
static atomic_bool running;
void auto_matches(void) {
    if (!getenv("DIM_AUTO_MATCH") || strcmp(getenv("DIM_AUTO_MATCH"), "1") ||
        atomic_exchange(&running, true))
        return;
    sqlite3 *db = connect_db();
    for (int i = 0; i < 50; i++) {
        sqlite3_stmt *s =
            prepare(db, "SELECT id,title,year FROM media WHERE present=1 AND sample=0 "
                        "AND id NOT IN(SELECT mid FROM matches) AND id NOT IN(SELECT mid FROM "
                        "attempts WHERE stamp>unixepoch()-86400) LIMIT 1");
        if (sqlite3_step(s) != SQLITE_ROW) {
            sqlite3_finalize(s);
            break;
        }
        int id = sqlite3_column_int(s, 0);
        char *name = strdup(text(s, 1)), *year = strdup(text(s, 2));
        sqlite3_finalize(s);
        s = prepare(db, "INSERT OR REPLACE INTO attempts VALUES(?,unixepoch())");
        sqlite3_bind_int(s, 1, id);
        sqlite3_step(s);
        sqlite3_finalize(s);
        char *result = find_matches(id, name);
        if (result) {
            s = prepare(db, "SELECT min(value->>'id') FROM json_each(?1) WHERE "
                            "(value->>'title')=?2 COLLATE NOCASE "
                            "AND (?3='' OR substr(value->>'year',1,4)=?3) HAVING count(*)=1");
            bind(s, 1, result);
            bind(s, 2, name);
            bind(s, 3, year);
            char *candidate =
                sqlite3_step(s) == SQLITE_ROW && text(s, 0) ? strdup(text(s, 0)) : NULL;
            sqlite3_finalize(s);
            if (candidate) {
                set_match(id, candidate);
                free(candidate);
            }
            sqlite3_free(result);
        }
        free(name);
        free(year);
        sleep(1);
    }
    sqlite3_close(db);
    running = false;
}
