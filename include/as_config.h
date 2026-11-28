#ifndef AS_CONFIG_H
#define AS_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

typedef struct as_config {
    char rom_path[512];
    char mods_dir[512];
    int  scale;        /* 2..5 (default 3 -> 960x672) */
    bool fullscreen;
    bool widescreen;   /* experimental 400x224 picture during stages */
    bool enable_mods;
} as_config_t;

void as_config_defaults(as_config_t *cfg);
/* Keep config.ini in <dir> instead of ~/.config/alien-storm (from --data). */
void as_config_set_data_dir(const char *dir);
/* Creates one folder level (no error if it exists). */
void as_make_dir(const char *path);
/* Folder holding config.ini and logs/ (created if missing; empty if unknown). */
void as_config_get_dir(char *out_dir, size_t out_size);
void as_config_get_path(char *out_path, size_t out_size);
bool as_config_load(as_config_t *cfg, const char *path);
bool as_config_save(const as_config_t *cfg, const char *path);

/* Opens the interactive SDL3 launcher window. Returns true if user clicked Play. */
bool as_launcher_run(as_config_t *cfg);

#endif /* AS_CONFIG_H */
