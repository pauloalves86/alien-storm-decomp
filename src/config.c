#include "as_config.h"
#include "alien_storm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

void as_make_dir(const char *path) {
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

void as_config_defaults(as_config_t *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->rom_path, sizeof(cfg->rom_path), "%s", AS_DEFAULT_ROM_PATH);
    snprintf(cfg->mods_dir, sizeof(cfg->mods_dir), "mods");
    cfg->scale = 3;
    cfg->fullscreen = false;
    cfg->widescreen = false;
    cfg->enable_mods = false;
}

static char s_data_dir[512];

void as_config_set_data_dir(const char *dir) {
    snprintf(s_data_dir, sizeof(s_data_dir), "%s", dir ? dir : "");
}

void as_config_get_dir(char *out_dir, size_t out_size) {
    if (s_data_dir[0] != '\0') {
        as_make_dir(s_data_dir);
        snprintf(out_dir, out_size, "%s", s_data_dir);
        return;
    }
#if defined(_WIN32)
    const char *appdata = getenv("APPDATA");
    if (appdata && appdata[0] != '\0') {
        snprintf(out_dir, out_size, "%s/alien-storm", appdata);
        as_make_dir(out_dir);
        return;
    }
#elif defined(__APPLE__)
    const char *mac_home = getenv("HOME");
    if (mac_home && mac_home[0] != '\0') {
        snprintf(out_dir, out_size, "%s/Library/Application Support/alien-storm", mac_home);
        as_make_dir(out_dir);
        return;
    }
#endif
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if (xdg && xdg[0] != '\0') {
        snprintf(out_dir, out_size, "%s/alien-storm", xdg);
        as_make_dir(out_dir);
    } else if (home && home[0] != '\0') {
        char base[512];
        snprintf(base, sizeof(base), "%s/.config", home);
        as_make_dir(base);
        snprintf(out_dir, out_size, "%s/alien-storm", base);
        as_make_dir(out_dir);
    } else {
        out_dir[0] = '\0';
    }
}

void as_config_get_path(char *out_path, size_t out_size) {
    char dir[512];
    as_config_get_dir(dir, sizeof(dir));
    if (dir[0] != '\0') {
        snprintf(out_path, out_size, "%s/config.ini", dir);
    } else {
        snprintf(out_path, out_size, "alien_storm.cfg");
    }
}

static void trim_newline(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[--n] = '\0';
    }
}

static char *trim_spaces(char *s) {
    while (*s == ' ' || *s == '\t') ++s;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
    return s;
}

bool as_config_load(as_config_t *cfg, const char *path) {
    if (!cfg || !path) return false;
    FILE *fp = fopen(path, "r");
    if (!fp) return false;

    char line[640];
    while (fgets(line, sizeof(line), fp)) {
        trim_newline(line);
        if (line[0] == '\0' || line[0] == '#' || line[0] == '[') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = trim_spaces(line);
        const char *v = trim_spaces(eq + 1);

        if (strcmp(k, "rom_path") == 0) {
            snprintf(cfg->rom_path, sizeof(cfg->rom_path), "%s", v);
        } else if (strcmp(k, "mods_dir") == 0) {
            snprintf(cfg->mods_dir, sizeof(cfg->mods_dir), "%s", v);
        } else if (strcmp(k, "scale") == 0) {
            int sc = atoi(v);
            if (sc >= 2 && sc <= 5) cfg->scale = sc;
        } else if (strcmp(k, "fullscreen") == 0) {
            cfg->fullscreen = (strcmp(v, "1") == 0 || strcmp(v, "true") == 0);
        } else if (strcmp(k, "widescreen") == 0) {
            cfg->widescreen = (strcmp(v, "1") == 0 || strcmp(v, "true") == 0);
        } else if (strcmp(k, "enable_mods") == 0) {
            cfg->enable_mods = (strcmp(v, "1") == 0 || strcmp(v, "true") == 0);
        }
    }
    fclose(fp);
    return true;
}

bool as_config_save(const as_config_t *cfg, const char *path) {
    if (!cfg || !path) return false;
    FILE *fp = fopen(path, "w");
    if (!fp) return false;

    fprintf(fp, "# Alien Storm Native C11 Launcher Configuration\n");
    fprintf(fp, "rom_path=%s\n", cfg->rom_path);
    fprintf(fp, "scale=%d\n", cfg->scale);
    fprintf(fp, "fullscreen=%d\n", cfg->fullscreen ? 1 : 0);
    fprintf(fp, "widescreen=%d\n", cfg->widescreen ? 1 : 0);
    fprintf(fp, "mods_dir=%s\n", cfg->mods_dir);
    fprintf(fp, "enable_mods=%d\n", cfg->enable_mods ? 1 : 0);
    fclose(fp);
    return true;
}
