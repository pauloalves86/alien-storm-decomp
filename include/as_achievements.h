#ifndef AS_ACHIEVEMENTS_H
#define AS_ACHIEVEMENTS_H

/* Recomp Achievements (src/achievements.c). Every call does nothing unless the
 * game was started by RecompLauncher with achievements on (RL_SESSION set). */
struct md_system;
void as_ach_start(struct md_system *sys); /* after md_system_reset */
void as_ach_frame(void);                  /* once per emulated frame */
void as_ach_stop(void);

#endif /* AS_ACHIEVEMENTS_H */
