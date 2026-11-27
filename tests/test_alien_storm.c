#include "alien_storm.h"
#include "alien_storm_funcs.h"
#include "miniz.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        return 1; \
    } \
} while (0)

static int test_rom_identity(md_system_t *sys, const char *rom_path) {
    CHECK(as_rom_load(sys, rom_path), "ROM loads cleanly");
    CHECK(sys->rom_info.size == AS_EXPECTED_ROM_SIZE, "ROM size is 524288 bytes");
    CHECK(sys->rom_info.sha256_matches, "ROM SHA-256 matches canonical Alien Storm (World).md");
    CHECK(sys->rom_info.checksum_matches, "Internal 16-bit Sega ROM checksum matches header");
    CHECK(sys->rom_info.computed_checksum == AS_EXPECTED_CHECKSUM, "Checksum equals 0xAAB5");
    printf("[PASS] test_rom_identity (SHA-256=%s, checksum=0x%04X)\n",
           sys->rom_info.sha256_hex, sys->rom_info.computed_checksum);
    return 0;
}

static int test_function_map(void) {
    CHECK(g_as_function_map_count >= 300u, "At least 300 ROM functions mapped");
    uint32_t prev = 0;
    for (size_t i = 0; i < g_as_function_map_count; ++i) {
        const as_function_entry_t *e = &g_as_function_map[i];
        CHECK(e->rom_addr >= 0x000200u && e->rom_addr < 0x01E000u, "Function address in 68k code range");
        CHECK(e->rom_addr > prev, "Function map strictly sorted");
        CHECK(e->name != NULL && e->fn != NULL, "Function has symbol name and C pointer");
        CHECK(as_lookup_function(e->rom_addr) == e, "Binary search lookup matches entry");
        prev = e->rom_addr;
    }
    CHECK(as_lookup_function(0x00020Au) != NULL, "Cold boot entry 0x00020A mapped");
    CHECK(as_lookup_function(0x000322u) != NULL, "Main init 0x000322 mapped");
    CHECK(as_lookup_function(0x000420u) != NULL, "VBlank IRQ6 0x000420 mapped");
    CHECK(as_lookup_function(0x00051Cu) != NULL, "HBlank IRQ4 0x00051C mapped");
    CHECK(as_lookup_function(0x0026D4u) != NULL, "Title screen state 0x0026D4 mapped");
    printf("[PASS] test_function_map (%zu mapped functions verified)\n", g_as_function_map_count);
    return 0;
}

static int test_boot_and_render(md_system_t *sys) {
    md_system_reset(sys);

    /* Run 800 frames through boot -> Sega logo -> Title screen -> Press Start menu */
    int16_t pcm_buf[735 * 2];
    int32_t peak_audio = 0;
    for (int f = 0; f < 800; ++f) {
        md_system_run_frame(sys);
        if (f >= 400) {
            md_audio_generate_samples(&sys->audio, pcm_buf, 735u, 44100);
            for (int s = 0; s < 735 * 2; ++s) {
                int32_t a = pcm_buf[s] < 0 ? -pcm_buf[s] : pcm_buf[s];
                if (a > peak_audio) peak_audio = a;
            }
        }
    }

    CHECK(!sys->cpu.halted, "CPU did not halt during boot/checksum/render");
    CHECK(sys->vblank_count > 500u, "VBlank interrupts firing regularly (no Z80 queue hang)");
    CHECK(sys->hand_calls > 100u, "Hand-decompiled C11 subsystem hooks invoked");
    CHECK(sys->vdp.dma_count > 100u, "VDP DMA transfers executed");
    CHECK(sys->audio.z80.cycles > 1000000u, "Z80 sound driver CPU executed");
    CHECK(sys->audio.ym_write_count > 100u, "Z80 sound driver drove YM2612 FM synthesizer");
    CHECK(peak_audio > 500, "Synthesized stereo PCM audio is audible (non-silent)");

    /* Press Start and advance 60 frames to verify title menu opens without hanging */
    uint64_t vbl_before_start = sys->vblank_count;
    for (int f = 0; f < 60; ++f) {
        sys->io.pad[0] = (f < 4) ? MD_BTN_START : 0u;
        md_system_run_frame(sys);
    }
    CHECK(sys->vblank_count >= vbl_before_start + 50u, "Game continues running smoothly after pressing Start");

    /* Verify RAM-resident DMA trampoline was installed at 0xFFFFC900 */
    uint32_t tramp0 = md_read32(sys, AS_RAM_DMA_TRAMPOLINE);
    uint32_t rom_tramp0 = md_read32(sys, 0x000E60u);
    CHECK(tramp0 == rom_tramp0, "RAM DMA trampoline at 0xFFFFC900 matches ROM 0x000E60");

    /* Verify Z80 sound driver bytes were uploaded to Z80 RAM */
    CHECK(sys->audio.z80_ram[0] == sys->rom[0x07E47Au] &&
          sys->audio.z80_ram[1] == sys->rom[0x07E47Bu],
          "Z80 sound driver uploaded from ROM 0x07E47A");

    /* Verify CRAM palette and VRAM tiles are populated and framebuffer has multiple colors */
    int non_zero_vram = 0;
    for (size_t i = 0; i < sizeof(sys->vdp.vram); ++i) {
        if (sys->vdp.vram[i] != 0u) non_zero_vram++;
    }
    CHECK(non_zero_vram > 1024, "VRAM contains decompressed tile/nametable data");

    uint32_t first_px = sys->vdp.framebuffer[0];
    int diff_pixels = 0;
    for (int i = 0; i < MD_VDP_WIDTH * MD_VDP_HEIGHT; ++i) {
        if (sys->vdp.framebuffer[i] != first_px) diff_pixels++;
    }
    CHECK(diff_pixels > 500, "Rendered 320x224 framebuffer contains visible graphics");

    printf("[PASS] test_boot_and_render (vblanks=%llu, dmas=%u, ym_writes=%u, psg_writes=%u, peak_pcm=%d, visible_px=%d)\n",
           (unsigned long long)sys->vblank_count, sys->vdp.dma_count,
           sys->audio.ym_write_count, sys->audio.psg_write_count,
           (int)peak_audio, diff_pixels);
    return 0;
}

static int test_config_roundtrip(void) {
    const char *tmp_cfg = "/tmp/alien_storm_test_cfg.ini";
    as_config_t a, b;
    as_config_defaults(&a);
    snprintf(a.rom_path, sizeof(a.rom_path), "/custom/path/Alien Storm.md");
    snprintf(a.mods_dir, sizeof(a.mods_dir), "/custom/mods");
    a.scale = 4;
    a.fullscreen = true;
    a.enable_mods = true;

    CHECK(as_config_save(&a, tmp_cfg), "Config saves cleanly");
    as_config_defaults(&b);
    CHECK(as_config_load(&b, tmp_cfg), "Config loads cleanly");
    CHECK(strcmp(a.rom_path, b.rom_path) == 0, "rom_path round-trips");
    CHECK(strcmp(a.mods_dir, b.mods_dir) == 0, "mods_dir round-trips");
    CHECK(b.scale == 4 && b.fullscreen && b.enable_mods, "Display & mods flags round-trip");
    remove(tmp_cfg);
    printf("[PASS] test_config_roundtrip\n");
    return 0;
}

/* A zipped copy of the ROM (written here with miniz) loads to the same bytes. */
static int test_zipped_rom(md_system_t *sys, const char *rom_path) {
    CHECK(as_rom_load(sys, rom_path), "Raw ROM loads for the zip test");
    char want[65];
    snprintf(want, sizeof(want), "%s", sys->rom_info.sha256_hex);

    const char *tmp_zip = "test_alien_storm_rom.zip";
    remove(tmp_zip);
    CHECK(mz_zip_add_mem_to_archive_file_in_place(tmp_zip, "readme.txt", "hi", 2, NULL, 0,
                                                  MZ_DEFAULT_COMPRESSION), "Zip written");
    CHECK(mz_zip_add_mem_to_archive_file_in_place(tmp_zip, "Alien Storm (World).md", sys->rom,
                                                  AS_EXPECTED_ROM_SIZE, NULL, 0,
                                                  MZ_DEFAULT_COMPRESSION), "ROM added to zip");
    memset(sys->rom, 0, sizeof(sys->rom));
    CHECK(as_rom_load(sys, tmp_zip), "Zipped ROM loads");
    CHECK(strcmp(sys->rom_info.sha256_hex, want) == 0, "Zipped ROM has the same SHA-256");
    remove(tmp_zip);
    printf("[PASS] test_zipped_rom\n");
    return 0;
}

int main(int argc, char **argv) {
    const char *rom_path = (argc > 1) ? argv[1] : AS_DEFAULT_ROM_PATH;
    md_system_t *sys = calloc(1, sizeof(md_system_t));
    if (!sys) {
        fprintf(stderr, "Out of memory\n");
        return 1;
    }
    md_system_init(sys);

    int rc = 0;
    rc |= test_config_roundtrip();
    rc |= test_rom_identity(sys, rom_path);
    rc |= test_function_map();
    rc |= test_zipped_rom(sys, rom_path);
    rc |= test_rom_identity(sys, rom_path); /* reload the raw ROM for the boot test */
    if (rc == 0) {
        rc |= test_boot_and_render(sys);
    }

    free(sys);
    return rc;
}
