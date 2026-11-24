#include "alien_storm.h"
#include "alien_storm_funcs.h"

/*
 * Decompiled VDP & DMA Utilities (0x000D78..0x000E5E).
 */

/* 0x000D78: Load default VDP registers from ROM table 0x000DCC and clear planes */
void as_vdp_init_regs(md_system_t *sys) {
    uint32_t tbl = 0x000DCCu;
    for (int i = 0; i < 14; ++i) {
        md_write16(sys, 0xC00004u, md_read16(sys, tbl));
        tbl += 2u;
    }
    if (md_read8(sys, AS_RAM_SPLIT_MODE) != 0u) {
        tbl += 6u;
    }
    md_write32(sys, 0xC00004u, md_read32(sys, tbl));
    md_write16(sys, 0xC00004u, md_read16(sys, tbl + 4u));

    /* Copy shadow VDP registers to 0xFFFFF302..0xFFFFF307 */
    md_write32(sys, AS_RAM_VDP_SHADOW, md_read32(sys, 0x000DCCu));
    md_write16(sys, AS_RAM_VDP_SHADOW + 4u, md_read16(sys, 0x000DD0u));

    /* Clear background palette entry 0 to black */
    md_write32(sys, 0xC00004u, 0xC0000000u);
    md_write16(sys, 0xC00000u, 0x0000u);

    as_vdp_display_off(sys);
    as_vdp_clear_scroll_ram(sys);
    as_vdp_clear_sprites(sys);
    as_vdp_clear_nametables(sys);
}

/*
 * 0x000E4C: Copy 0x81 longwords (516 bytes) of the VDP DMA execution trampoline
 * from ROM 0x000E60 into Work RAM 0xFFFFC900.
 */
void as_dma_trampoline_install(md_system_t *sys) {
    for (uint32_t i = 0; i <= 0x80u; ++i) {
        uint32_t val = md_read32(sys, 0x000E60u + i * 4u);
        md_write32(sys, AS_RAM_DMA_TRAMPOLINE + i * 4u, val);
    }
}
