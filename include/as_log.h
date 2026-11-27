#ifndef AS_LOG_H
#define AS_LOG_H

/* Run log: everything printed through these goes to the terminal and to
 * <config dir>/logs/alien_storm.log. The last AS_LOG_KEEP runs are kept as
 * alien_storm.log, alien_storm.1.log, ... alien_storm.<KEEP-1>.log. */
#define AS_LOG_KEEP 5

void as_log_open(const char *dir);
void as_log_close(void);
void as_log_info(const char *fmt, ...);   /* stdout + log */
void as_log_error(const char *fmt, ...);  /* stderr + log */

#endif /* AS_LOG_H */
