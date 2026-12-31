#pragma once
#include <sqlite3.h>
#include <stdbool.h>

void init_library(void);
bool scan(void);
char *catalog(void);
bool update(int id, bool saved, int value);
int open_asset(int id, const char *kind, const char **mime);
const char *convert_video(int id, bool start);
