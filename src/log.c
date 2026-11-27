#include "as_log.h"
#include "as_config.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static FILE *s_log;

void as_log_open(const char *dir) {
    if (s_log || !dir || dir[0] == '\0') return;

    char logs[512];
    snprintf(logs, sizeof(logs), "%s/logs", dir);
    as_make_dir(logs);

    /* Rotate: .3 -> .4, .2 -> .3, .1 -> .2, current -> .1 */
    char from[600], to[600];
    for (int i = AS_LOG_KEEP - 2; i >= 0; --i) {
        if (i == 0) {
            snprintf(from, sizeof(from), "%s/alien_storm.log", logs);
        } else {
            snprintf(from, sizeof(from), "%s/alien_storm.%d.log", logs, i);
        }
        snprintf(to, sizeof(to), "%s/alien_storm.%d.log", logs, i + 1);
        remove(to);
        rename(from, to);
    }

    snprintf(from, sizeof(from), "%s/alien_storm.log", logs);
    s_log = fopen(from, "w");
    if (s_log) {
        time_t now = time(NULL);
        char stamp[64];
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", localtime(&now));
        fprintf(s_log, "Alien Storm run started %s\n", stamp);
        fflush(s_log);
    }
}

void as_log_close(void) {
    if (s_log) {
        fclose(s_log);
        s_log = NULL;
    }
}

static void log_v(FILE *console, const char *fmt, va_list ap) {
    va_list copy;
    va_copy(copy, ap);
    vfprintf(console, fmt, ap);
    if (s_log) {
        vfprintf(s_log, fmt, copy);
        fflush(s_log); /* keep the log complete if the game crashes */
    }
    va_end(copy);
}

void as_log_info(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_v(stdout, fmt, ap);
    va_end(ap);
}

void as_log_error(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_v(stderr, fmt, ap);
    va_end(ap);
}
