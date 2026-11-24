#include "alien_storm.h"
#include "alien_storm_funcs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(const char *prog) {
    printf("Usage: %s [options]\n", prog);
    printf("  --rom <path>          Path to Alien Storm (World).md (default: %s)\n", AS_DEFAULT_ROM_PATH);
    printf("  --headless            Run without opening an SDL2 window\n");
    printf("  --frames <N>          Stop after N frames (default: unlimited in SDL, 300 in headless)\n");
    printf("  --screenshot <path>   Save final VDP framebuffer as 24-bit BMP\n");
    printf("  --dump-funcs          Print all mapped functions and exit\n");
    printf("  --help                Show this help message\n");
}

int main(int argc, char **argv) {
    const char *rom_path = AS_DEFAULT_ROM_PATH;
    const char *screenshot_path = NULL;
    bool headless = false;
    bool dump_funcs = false;
    int max_frames = -1;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            rom_path = argv[++i];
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
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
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

    md_system_t *sys = calloc(1, sizeof(md_system_t));
    if (!sys) {
        fprintf(stderr, "Out of memory\n");
        return 1;
    }
    md_system_init(sys);

    if (!as_rom_load(sys, rom_path)) {
        fprintf(stderr, "ERROR: Failed to load ROM '%s' (expected %u bytes)\n",
                rom_path, AS_EXPECTED_ROM_SIZE);
        free(sys);
        return 1;
    }

    printf("Alien Storm (Mega Drive) — C11 Decompilation\n");
    printf("  ROM:      %s (%zu bytes)\n", sys->rom_info.path, sys->rom_info.size);
    printf("  Console:  %s | %s | %s\n",
           sys->rom_info.console_name, sys->rom_info.copyright, sys->rom_info.serial);
    printf("  SHA-256:  %s (%s)\n",
           sys->rom_info.sha256_hex, sys->rom_info.sha256_matches ? "MATCH" : "MISMATCH");
    printf("  Checksum: 0x%04X (header 0x%04X: %s)\n",
           sys->rom_info.computed_checksum, sys->rom_info.header_checksum,
           sys->rom_info.checksum_matches ? "OK" : "FAIL");
    printf("  Mapped:   %zu C11 functions\n", g_as_function_map_count);

    md_system_reset(sys);

    int rc = 0;
    if (headless) {
        int frames = (max_frames > 0) ? max_frames : 300;
        for (int f = 0; f < frames; ++f) {
            md_system_run_frame(sys);
        }
        printf("Headless run complete: %llu frames, %llu VBlanks, %u DMAs, %llu hand-C calls, state=%u\n",
               (unsigned long long)sys->frame_count,
               (unsigned long long)sys->vblank_count,
               sys->vdp.dma_count,
               (unsigned long long)sys->hand_calls,
               (unsigned)md_read8(sys, AS_RAM_MAIN_STATE));
        if (screenshot_path) {
            if (md_vdp_save_bmp(&sys->vdp, screenshot_path)) {
                printf("Saved screenshot to %s\n", screenshot_path);
            } else {
                fprintf(stderr, "Failed to save screenshot to %s\n", screenshot_path);
                rc = 1;
            }
        }
    } else {
        rc = as_platform_run_sdl(sys, max_frames, screenshot_path);
    }

    free(sys);
    return rc;
}
