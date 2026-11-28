#include "alien_storm.h"
#include "alien_storm_funcs.h"
#include "as_config.h"
#include "as_log.h"
#include "as_achievements.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(const char *prog) {
    printf("Usage: %s [options]\n", prog);
    printf("  --data <dir>          Keep config.ini in <dir> instead of ~/.config/alien-storm\n");
    printf("  --rom <path>          Path to Alien Storm (World).md (default: %s)\n", AS_DEFAULT_ROM_PATH);
    printf("  --launcher            Open the graphical launcher window (default when not headless)\n");
    printf("  --no-launcher         Skip the launcher and boot directly into the game\n");
    printf("  --scale <2..5>        Window resolution multiplier (default: 3 -> 960x672)\n");
    printf("  --fullscreen          Start in borderless fullscreen mode\n");
    printf("  --widescreen          Experimental: show 400x224 (about 16:9) during stages\n");
    printf("  --no-widescreen       Show the original 320x224 picture (default)\n");
    printf("  --headless            Run without opening a window\n");
    printf("  --frames <N>          Stop after N frames (default: unlimited in SDL, 300 in headless)\n");
    printf("  --screenshot <path>   Save final VDP framebuffer as 24-bit BMP\n");
    printf("  --dump-funcs          Print all mapped functions and exit\n");
    printf("  --help                Show this help message\n");
}

int main(int argc, char **argv) {
    as_config_t cfg;
    as_config_defaults(&cfg);

    for (int i = 1; i + 1 < argc; ++i) {
        if (strcmp(argv[i], "--data") == 0) {
            as_config_set_data_dir(argv[i + 1]);
        }
    }

    char cfg_path[512];
    as_config_get_path(cfg_path, sizeof(cfg_path));
    (void)as_config_load(&cfg, cfg_path);

    const char *screenshot_path = NULL;
    bool headless = false;
    bool dump_funcs = false;
    bool force_launcher = false;
    bool skip_launcher = false;
    int max_frames = -1;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--data") == 0 && i + 1 < argc) {
            ++i; /* handled before the config is loaded */
        } else if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            snprintf(cfg.rom_path, sizeof(cfg.rom_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--launcher") == 0) {
            force_launcher = true;
        } else if (strcmp(argv[i], "--no-launcher") == 0) {
            skip_launcher = true;
        } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            int s = atoi(argv[++i]);
            if (s >= 2 && s <= 5) cfg.scale = s;
        } else if (strcmp(argv[i], "--fullscreen") == 0) {
            cfg.fullscreen = true;
        } else if (strcmp(argv[i], "--widescreen") == 0) {
            cfg.widescreen = true;
        } else if (strcmp(argv[i], "--no-widescreen") == 0) {
            cfg.widescreen = false;
        } else if (strcmp(argv[i], "--headless") == 0) {
            headless = true;
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshot_path = argv[++i];
        } else if (strcmp(argv[i], "--dump-funcs") == 0) {
            dump_funcs = true;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            as_log_error("Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return AS_EXIT_USAGE;
        }
    }

    if (dump_funcs) {
        printf("Mapped Alien Storm functions: %zu\n", g_as_function_map_count);
        for (size_t i = 0; i < g_as_function_map_count; ++i) {
            const as_function_entry_t *e = &g_as_function_map[i];
            printf("0x%06X..0x%06X  %-10s  %-10s  %s\n",
                   e->rom_addr, e->rom_end, e->subsystem,
                   e->hand_decompiled ? "[hand-C]" : "[recomp]",
                   e->name);
        }
        return 0;
    }

    char log_dir[512];
    as_config_get_dir(log_dir, sizeof(log_dir));
    as_log_open(log_dir);
    atexit(as_log_close);
    const char *rl_version = getenv("RECOMPLAUNCHER_VERSION");
    if (rl_version) {
        as_log_info("Started by RecompLauncher %s (%s mode)\n", rl_version,
                    getenv("RECOMPLAUNCHER_MODE") ? getenv("RECOMPLAUNCHER_MODE") : "desktop");
    }

    bool use_launcher = !headless && (force_launcher || !skip_launcher);
    if (use_launcher) {
        if (!as_launcher_run(&cfg)) {
            return 0; /* User closed launcher */
        }
    }

    /* Big Picture mode in RecompLauncher: play full screen (not saved to config). */
    const char *rl_mode = getenv("RECOMPLAUNCHER_MODE");
    if (rl_mode && strcmp(rl_mode, "bigpicture") == 0) {
        cfg.fullscreen = true;
    }

    md_system_t *sys = calloc(1, sizeof(md_system_t));
    if (!sys) {
        as_log_error("Out of memory\n");
        return AS_EXIT_NO_MEMORY;
    }
    md_system_init(sys);
    sys->vdp.wide_enabled = cfg.widescreen;

    if (!as_rom_load(sys, cfg.rom_path)) {
        FILE *probe = fopen(cfg.rom_path, "rb");
        int code = probe ? AS_EXIT_ROM_INVALID : AS_EXIT_ROM_NOT_FOUND;
        if (probe) fclose(probe);
        if (code == AS_EXIT_ROM_NOT_FOUND) {
            as_log_error("ERROR: Can't open the ROM '%s'.\n", cfg.rom_path);
        } else {
            as_log_error("ERROR: '%s' isn't the Alien Storm ROM: it must be the %u-byte "
                    "(512 KB) Mega Drive dump (.md/.bin, or a .zip holding it).\n",
                    cfg.rom_path, AS_EXPECTED_ROM_SIZE);
        }
        free(sys);
        return code;
    }

    as_log_info("Alien Storm (Mega Drive) — C11 Decompilation\n");
    as_log_info("  ROM:      %s (%zu bytes)\n", sys->rom_info.path, sys->rom_info.size);
    as_log_info("  Console:  %s | %s | %s\n",
           sys->rom_info.console_name, sys->rom_info.copyright, sys->rom_info.serial);
    as_log_info("  SHA-256:  %s (%s)\n",
           sys->rom_info.sha256_hex, sys->rom_info.sha256_matches ? "MATCH" : "MISMATCH");
    as_log_info("  Checksum: 0x%04X (header 0x%04X: %s)\n",
           sys->rom_info.computed_checksum, sys->rom_info.header_checksum,
           sys->rom_info.checksum_matches ? "OK" : "FAIL");
    as_log_info("  Display:  %dx%d (%s%s)\n",
           md_vdp_output_width(&sys->vdp) * cfg.scale, MD_VDP_HEIGHT * cfg.scale,
           cfg.fullscreen ? "fullscreen" : "windowed",
           cfg.widescreen ? ", widescreen" : "");
    as_log_info("  Mapped:   %zu C11 functions\n", g_as_function_map_count);

    md_system_reset(sys);
    as_ach_start(sys);

    int rc = AS_EXIT_OK;
    if (headless) {
        int frames = (max_frames > 0) ? max_frames : 300;
        for (int f = 0; f < frames; ++f) {
            md_system_run_frame(sys);
            as_ach_frame();
        }
        as_log_info("Headless run complete: %llu frames, %llu VBlanks, %u DMAs, %llu hand-C calls, state=%u\n",
               (unsigned long long)sys->frame_count,
               (unsigned long long)sys->vblank_count,
               sys->vdp.dma_count,
               (unsigned long long)sys->hand_calls,
               (unsigned)md_read8(sys, AS_RAM_MAIN_STATE));
        if (screenshot_path) {
            if (md_vdp_save_bmp(&sys->vdp, screenshot_path)) {
                as_log_info("Saved screenshot to %s\n", screenshot_path);
            } else {
                as_log_error("Failed to save screenshot to %s\n", screenshot_path);
                rc = AS_EXIT_SCREENSHOT;
            }
        }
    } else {
        rc = as_platform_run_sdl(sys, &cfg, max_frames, screenshot_path);
    }

    as_ach_stop();
    free(sys);
    as_log_info("Exited with code %d\n", rc);
    return rc;
}
