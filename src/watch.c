#define _GNU_SOURCE
#include "library.h"
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/inotify.h>
#include <unistd.h>

static int events = -1;
static atomic_bool fallback;
void watch_dir(int dir) {
    char path[64];
    snprintf(path, sizeof path, "/proc/self/fd/%d", dir);
    if (events < 0 ||
        inotify_add_watch(events, path,
                          IN_ONLYDIR | IN_CLOSE_WRITE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM |
                              IN_CREATE | IN_DELETE_SELF | IN_MOVE_SELF) < 0)
        fallback = true;
}
static void *watch(void *arg) {
    (void)arg;
    struct pollfd p = {.fd = events, .events = POLLIN};
    for (;;) {
        int rc = poll(&p, 1, fallback ? 60000 : 300000);
        if (rc < 0 && errno == EINTR) continue;
        if (rc > 0) {
            // Coalesce related writes, renames and directory moves. Reconcile the entire
            // tree after an overflow as well. A periodic pass covers missed mount events.
            unsigned char buf[16384];
            for (int i = 0; i < 12; i++) {
                while (read(events, buf, sizeof buf) > 0) {
                }
                if (poll(&p, 1, 900) <= 0) break;
            }
        }
        if (rc < 0) {
            sleep(60);
            fallback = true;
        }
        scan();
    }
    return NULL;
}
void start_watcher(void) {
    events = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    if (events < 0) fallback = true;
    pthread_t tid;
    if (!pthread_create(&tid, NULL, watch, NULL))
        pthread_detach(tid);
    else
        perror("watcher");
}
