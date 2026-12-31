#define _GNU_SOURCE
#include "library.h"
#include <ctype.h>
#include <fcntl.h>
#include <pthread.h>
#include <sodium.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SETUP "/state/setup-code"
#define bind(s, n, v) sqlite3_bind_text(s, n, v, -1, SQLITE_TRANSIENT)
static char setup_code[33];
static atomic_bool first;
static pthread_mutex_t auth_lock = PTHREAD_MUTEX_INITIALIZER;

static void random_hex(char *dst, int bytes) {
    unsigned char raw[32];
    randombytes_buf(raw, bytes);
    sodium_bin2hex(dst, bytes * 2 + 1, raw, bytes);
    sodium_memzero(raw, sizeof raw);
}
static void digest(char out[65], const char *s) {
    unsigned char hash[32];
    crypto_generichash(hash, sizeof hash, (const unsigned char *)s, 64, NULL, 0);
    sodium_bin2hex(out, 65, hash, sizeof hash);
}
bool need_setup(void) { return first; }

void init_accounts(void) {
    if (sodium_init() < 0) exit(1);
    sqlite3 *db = connect_db();
    if (sqlite3_exec(
            db,
            "CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY,name TEXT UNIQUE COLLATE "
            "NOCASE,pass TEXT NOT NULL,admin INT DEFAULT 0,enabled INT DEFAULT 1);"
            "CREATE TABLE IF NOT EXISTS sessions(hash TEXT PRIMARY KEY,uid INT,expires INT);"
            "CREATE TABLE IF NOT EXISTS history(uid INT,mid INT,saved INT DEFAULT 0,delta INT "
            "DEFAULT 0,watched INT DEFAULT 0,PRIMARY KEY(uid,mid));"
            "DELETE FROM sessions WHERE expires<=unixepoch();",
            0, 0, 0))
        exit(1);
    sqlite3_stmt *s = prepare(db, "SELECT count(*) FROM users");
    if (sqlite3_step(s) != SQLITE_ROW) exit(1);
    first = !sqlite3_column_int(s, 0);
    sqlite3_finalize(s);
    sqlite3_close(db);
    if (first) {
        random_hex(setup_code, 16);
        int fd = open(SETUP, O_WRONLY | O_NOFOLLOW | O_CREAT | O_TRUNC, 0600);
        if (fd < 0 || dprintf(fd, "%s\n", setup_code) != 33 || fsync(fd) || close(fd)) {
            perror(SETUP);
            exit(1);
        }
        fprintf(stderr, "Create the administrator using the one-time code in " SETUP "\n");
    } else
        unlink(SETUP);
}
Viewer identify(const char *key, size_t length) {
    Viewer v = {0};
    if (length != 64 || !key) return v;
    digest(v.hash, key);
    sqlite3 *db = connect_db();
    sqlite3_stmt *s = prepare(db, "SELECT id,name,admin FROM sessions JOIN users ON uid=id WHERE "
                                  "hash=? AND enabled=1 AND expires>unixepoch()");
    bind(s, 1, v.hash);
    if (sqlite3_step(s) == SQLITE_ROW) {
        v.id = sqlite3_column_int(s, 0);
        snprintf(v.name, sizeof v.name, "%s", sqlite3_column_text(s, 1));
        v.admin = sqlite3_column_int(s, 2);
    }
    sqlite3_finalize(s);
    sqlite3_close(db);
    return v;
}
char *users(void) {
    sqlite3 *db = connect_db();
    sqlite3_stmt *s = prepare(
        db, "SELECT json_group_array(json_object('name',name,'admin',admin,'enabled',enabled)) "
            "FROM users");
    char *result = NULL;
    if (sqlite3_step(s) == SQLITE_ROW) result = sqlite3_mprintf("%s", sqlite3_column_text(s, 0));
    sqlite3_finalize(s);
    sqlite3_close(db);
    return result;
}
static bool username(const char *s) {
    if (!s || !*s || strlen(s) > 32) return false;
    for (; *s; s++)
        if (!isalnum((unsigned char)*s) && !strchr("._-", *s)) return false;
    return true;
}
static bool password(const char *s) {
    return s && strlen(s) >= 12 && strlen(s) <= 256 && !strpbrk(s, "\r\n");
}
static int session(sqlite3 *db, int uid, char token[65]) {
    char hash[65];
    random_hex(token, 32);
    digest(hash, token);
    sqlite3_stmt *s = prepare(db, "INSERT INTO sessions VALUES(?,?,unixepoch()+604800)");
    bind(s, 1, hash);
    sqlite3_bind_int(s, 2, uid);
    bool ok = sqlite3_step(s) == SQLITE_DONE;
    sqlite3_finalize(s);
    return ok ? 200 : 500;
}
static int save_password(sqlite3 *db, const char *name, const char *pass, bool create, bool admin) {
    char hash[crypto_pwhash_STRBYTES];
    if (!password(pass)) return 400;
    if (crypto_pwhash_str(hash, pass, strlen(pass), crypto_pwhash_OPSLIMIT_INTERACTIVE,
                          crypto_pwhash_MEMLIMIT_INTERACTIVE))
        return 503;
    sqlite3_stmt *s = prepare(db, create ? "INSERT INTO users(name,pass,admin) VALUES(?,?,?)"
                                         : "UPDATE users SET pass=?2 WHERE name=?1");
    bind(s, 1, name);
    bind(s, 2, hash);
    if (create) sqlite3_bind_int(s, 3, admin);
    int rc = sqlite3_step(s);
    sqlite3_finalize(s);
    return rc == SQLITE_DONE && sqlite3_changes(db) ? 200 : 409;
}
static int verify(sqlite3 *db, const char *name, const char *pass) {
    if (!pass) return 0;
    sqlite3_stmt *s = prepare(db, "SELECT id,pass FROM users WHERE name=? AND enabled=1");
    bind(s, 1, name);
    int uid = 0;
    if (sqlite3_step(s) == SQLITE_ROW &&
        crypto_pwhash_str_verify((const char *)sqlite3_column_text(s, 1), pass, strlen(pass)) == 0)
        uid = sqlite3_column_int(s, 0);
    sqlite3_finalize(s);
    return uid;
}
static int process(sqlite3 *db, Viewer v, const char *action, char *body, char token[65]) {
    char *name = strsep(&body, "\n"), *pass = strsep(&body, "\n"), *code = body;
    if (!strcmp(action, "logout")) {
        sqlite3_stmt *s = prepare(db, "DELETE FROM sessions WHERE hash=?");
        bind(s, 1, v.hash);
        int rc = sqlite3_step(s);
        sqlite3_finalize(s);
        return rc == SQLITE_DONE ? 200 : 500;
    }
    if (!username(name)) return 400;
    if (!strcmp(action, "setup")) {
        if (!first || !code || strlen(code) != 32 || sodium_memcmp(code, setup_code, 32))
            return 403;
        if (sqlite3_exec(db, "BEGIN IMMEDIATE", 0, 0, 0)) return 503;
        int rc = save_password(db, name, pass, true, true);
        if (rc != 200) return rc;
        int uid = sqlite3_last_insert_rowid(db);
        sqlite3_stmt *s =
            prepare(db, "INSERT OR IGNORE INTO history SELECT ?,id,saved,delta,watched FROM media "
                        "WHERE saved OR watched OR delta");
        sqlite3_bind_int(s, 1, uid);
        bool ok = sqlite3_step(s) == SQLITE_DONE;
        sqlite3_finalize(s);
        if (!ok || session(db, uid, token) != 200 || sqlite3_exec(db, "COMMIT", 0, 0, 0))
            return 500;
        first = false;
        sodium_memzero(setup_code, sizeof setup_code);
        unlink(SETUP);
        return 200;
    }
    if (!strcmp(action, "login")) {
        int uid = verify(db, name, pass);
        return uid ? session(db, uid, token) : 401;
    }
    if (!v.id) return 401;
    if (!strcmp(action, "users")) return v.admin ? save_password(db, name, pass, true, false) : 403;
    bool change = !strcmp(action, "password");
    bool reset = !strcmp(action, "reset");
    if (change) {
        if (strcasecmp(name, v.name) || !verify(db, name, pass)) return 403;
        pass = code;
    } else if (!v.admin || !strcasecmp(name, v.name))
        return 403;
    if (sqlite3_exec(db, "BEGIN IMMEDIATE", 0, 0, 0)) return 503;
    if (change || reset) {
        int rc = save_password(db, name, pass, false, false);
        if (rc != 200) return rc;
    } else if (!strcmp(action, "toggle")) {
        sqlite3_stmt *s =
            prepare(db, "UPDATE users SET enabled=1-enabled WHERE name=? AND admin=0");
        bind(s, 1, name);
        bool ok = sqlite3_step(s) == SQLITE_DONE && sqlite3_changes(db);
        sqlite3_finalize(s);
        if (!ok) return 404;
    } else
        return 404;
    sqlite3_stmt *s =
        prepare(db, "DELETE FROM sessions WHERE uid=(SELECT id FROM users WHERE name=?)");
    bind(s, 1, name);
    bool ok = sqlite3_step(s) == SQLITE_DONE;
    sqlite3_finalize(s);
    if (!ok || (change && session(db, v.id, token) != 200) || sqlite3_exec(db, "COMMIT", 0, 0, 0))
        return 500;
    return 200;
}
int account_request(Viewer v, const char *action, char *body, char token[65]) {
    // Serialize password hashing to bound memory. Failed logins share a short cooldown.
    static int failures;
    static time_t start;
    pthread_mutex_lock(&auth_lock);
    time_t now = time(NULL);
    if (now - start >= 60) {
        start = now;
        failures = 0;
    }
    int rc = 429;
    if (v.id || failures < 12) {
        sqlite3 *db = connect_db();
        rc = process(db, v, action, body, token);
        if (!sqlite3_get_autocommit(db)) sqlite3_exec(db, "ROLLBACK", 0, 0, 0);
        sqlite3_close(db);
        if (!v.id && (rc == 401 || rc == 403)) failures++;
    }
    pthread_mutex_unlock(&auth_lock);
    return rc;
}
