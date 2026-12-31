#pragma once
#include <sqlite3.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    int id, admin;
    char name[33], hash[65];
} Viewer;

sqlite3 *connect_db(void);
sqlite3_stmt *prepare(sqlite3 *db, const char *sql);
void init_library(void);
bool scan(void);
unsigned revision(void);
void changed_library(void);
char *catalog(int user);
bool update(int user, int id, bool saved, int value);
int open_asset(int id, const char *kind, const char **mime);
bool run(int fd, char *argv[], char *out, size_t size);
void init_accounts(void);
Viewer identify(const char *key, size_t length);
bool need_setup(void);
int account_request(Viewer v, const char *action, char *body, char token[65]);
char *users(void);
void start_watcher(void);
void watch_dir(int dir);
void init_matcher(void);
char *find_matches(int id, const char *title);
bool set_match(int id, const char *external);
void auto_matches(void);
const char *convert_video(int id, bool start);
const char *dash_video(int id, bool start);
int dash_file(int id, const char *file, const char **type);
char *tracks(int id);
void init_encoder(void);
const char *encoder_name(void);
void invalidate(int id);
