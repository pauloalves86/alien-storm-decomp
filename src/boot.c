#include "alien_storm.h"
#include "alien_storm_funcs.h"

/*
 * Decompiled Boot, TMSS, and ROM Checksum subsystem (0x000200..0x0003E8).
 */

/* 0x000200: Default exception vector handler */
void as_exception_halt(md_system_t *sys) {
    sys->cpu.halted = true;
}

/*
 * 0x00020A: Cold boot entry point (TMSS unlock, Z80 init, VDP/CRAM/VSRAM/PSG clear).
 * Mirrors the standard Sega Mega Drive TMSS initialization sequence at 0x00020A..0x0002BC.
 */
void as_entry_tmss_init(md_system_t *sys) {
    /* Soft-reset check: tst.l $A10008 / tst.w $A1000C */
    if (md_read32(sys, 0xA10008u) != 0u || md_read16(sys, 0xA1000Cu) != 0u) {
        as_main_init(sys);
        return;
    }

    /* Check hardware version bits 0..3 at 0xA10001; write "SEGA" to 0xA14000 if non-zero */
    uint8_t ver = md_read8(sys, 0xA10001u) & 0x0Fu;
    if (ver != 0u) {
        md_write32(sys, 0xA14000u, 0x53454741u); /* 'SEGA' */
    }

    /* Read VDP control port to clear latch */
    (void)md_read16(sys, 0xC00004u);

    /* Load 24 initial VDP registers from ROM table at 0x0002DC */
    for (uint16_t i = 0; i < 24u; ++i) {
        uint8_t reg_val = md_read8(sys, 0x0002DCu + i);
        md_write16(sys, 0xC00004u, (uint16_t)(0x8000u | (i << 8) | reg_val));
    }

    /* Request Z80 bus and lift reset, upload 40-byte Z80 silence stub from 0x0002F4 */
    md_write16(sys, 0xA11100u, 0x0100u);
    md_write16(sys, 0xA11200u, 0x0100u);
    for (uint32_t i = 0; i < 40u; ++i) {
        md_write8(sys, 0xA00000u + i, md_read8(sys, 0x0002F4u + i));
    }
    md_write16(sys, 0xA11200u, 0x0000u);
    md_write16(sys, 0xA11100u, 0x0000u);
    md_write16(sys, 0xA11200u, 0x0100u);

    /* Clear 64 KB Work RAM */
    for (uint32_t addr = 0xFF0000u; addr < 0x1000000u; addr += 4u) {
        md_write32(sys, addr, 0u);
    }

    /* Clear CRAM (64 words = 32 longwords) and VSRAM (40 words = 20 longwords) */
    md_write32(sys, 0xC00004u, 0x81048F02u);
    md_write32(sys, 0xC00004u, 0xC0000000u);
    for (int i = 0; i < 32; ++i) {
        md_write32(sys, 0xC00000u, 0u);
    }
    md_write32(sys, 0xC00004u, 0x40000010u);
    for (int i = 0; i < 20; ++i) {
        md_write32(sys, 0xC00000u, 0u);
    }

    /* Silence all 4 PSG channels using bytes at 0x00031C..0x00031F */
    for (uint32_t i = 0; i < 4u; ++i) {
        md_write8(sys, 0xC00011u, md_read8(sys, 0x00031Cu + i));
    }

    md_cpu_set_sr(sys, 0x2700u);
    as_main_init(sys);
}

/*
 * 0x000322: Post-TMSS main initialization.
 * Validates the 16-bit ROM checksum against header word 0x00018E, initializes
 * Work RAM variables, installs the RAM-resident DMA trampoline at 0xFFFFC900,
 * uploads the Z80 sound driver, and configures VDP & joypad ports.
 */
void as_main_init(md_system_t *sys) {
    /* 0x00032C..0x000352: Verify 16-bit ROM checksum (0x000200..ROM_END) */
    uint32_t rom_end = md_read32(sys, 0x0001A4u) + 1u;
    uint16_t sum = 0u;
    for (uint32_t a = 0x000200u; a < rom_end; a += 2u) {
        sum = (uint16_t)(sum + md_read16(sys, a));
    }
    uint16_t expected = md_read16(sys, 0x00018Eu);
    if (sum != expected) {
        /* Original hardware behavior: fill CRAM with red (0x000E) and halt */
        as_vdp_init_regs(sys);
        md_write32(sys, 0xC00004u, 0xC0000000u);
        for (int i = 0; i < 64; ++i) {
            md_write16(sys, 0xC00000u, 0x000Eu);
        }
        sys->cpu.halted = true;
        return;
    }

    /* 0x000386..0x0003A4: Hardware version & default game option registers */
    md_write8(sys, AS_RAM_HW_VERSION, md_read8(sys, 0xA10001u));
    md_write8(sys, 0xFFFFFF04u, 1u);
    md_write8(sys, 0xFFFFFF05u, 1u);
    md_write16(sys, AS_RAM_BTN_REMAP_PTR, 0x0DF7u);
    md_write8(sys, 0xFFFFFF0Fu, 4u);
    md_write8(sys, 0xFFFFFF27u, 3u);

    /* 0x0003AA..0x0003B4: Clear Work RAM 0xFFFFC800..0xFFFFFEFF (0xDC0 longwords) */
    for (uint32_t i = 0; i < 0xDC0u; ++i) {
        md_write32(sys, AS_RAM_CLEAR_BASE + i * 4u, 0u);
    }

    /* 0x0003B8..0x0003E4: Install DMA trampoline, upload Z80 driver, init VDP & I/O */
    as_dma_trampoline_install(sys);
    as_z80_driver_init(sys);
    as_vdp_init_regs(sys);
    as_input_init(sys);

    md_write8(sys, AS_RAM_VBLANK_SKIP, 0u);
    md_write8(sys, 0xFFFFFF29u, 0u);
    md_write8(sys, 0xFFFFFF26u, 0u);
    as_vdp_clear_vram_block(sys);

    md_write8(sys, 0xFFFFFF0Eu, 1u);
    md_write8(sys, 0xFFFFFF24u, 0x12u);
    md_write8(sys, AS_RAM_MAIN_STATE, 0u);
}
