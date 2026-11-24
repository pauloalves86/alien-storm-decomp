#include "alien_storm.h"
#include "alien_storm_funcs.h"

/*
 * Decompiled Interrupt Handlers & Frame Synchronization (0x000420..0x00055A).
 */

/* 0x000420: Level 6 Vertical Blank Interrupt Handler */
void as_vblank_irq6(md_system_t *sys) {
    if (md_read8(sys, AS_RAM_VBLANK_FLAG) == 0u) {
        return;
    }

    /* Poll controllers (0x001D38) */
    as_input_poll(sys);

    if (md_read8(sys, AS_RAM_VBLANK_SKIP) == 0u) {
        /* Palette update (0x007AA8) */
        as_palette_vblank_update(sys);

        /* Transfer VScroll Plane A / Plane B to VSRAM 0x0000 */
        md_write32(sys, 0xC00004u, 0x40000010u);
        md_write32(sys, 0xC00000u, md_read32(sys, AS_RAM_VSCROLL_PACKED));

        /* HScroll DMA or direct update depending on split-screen mode ($F30B) */
        if (md_read8(sys, AS_RAM_SPLIT_MODE) == 0u) {
            if (md_read8(sys, 0xFFFFFF0Eu) & 0x02u) {
                /* DMA 0xFFFFFA00 -> VRAM 0xF000 (0x1C0 words) */
                sys->cpu.d[0] = 0x940193C0u;
                sys->cpu.d[1] = 0x96FD9500u;
                sys->cpu.d[2] = 0x977Fu;
                sys->cpu.d[3] = 0x70000082u;
                md_cpu_call_subroutine(sys, AS_RAM_DMA_TRAMPOLINE);
            } else {
                md_write32(sys, 0xC00004u, 0x70000002u);
                md_write32(sys, 0xC00000u, md_read32(sys, AS_RAM_HSCROLL_BASE));
            }
        } else if (md_read8(sys, AS_RAM_HSCROLL_MODE) != 0u) {
            md_write32(sys, 0xC00004u, 0x7C000003u);
            md_write32(sys, 0xC00000u, md_read32(sys, AS_RAM_HSCROLL_BASE));
        } else {
            md_write16(sys, 0xC00004u, 0x8F20u);
            md_write32(sys, 0xC00004u, 0x7C000003u);
            for (int i = 0; i < 11; ++i) {
                md_write32(sys, 0xC00000u, md_read32(sys, 0xFFFFF828u + (uint32_t)i * 4u));
            }
            md_write32(sys, 0xC00004u, 0x7C020003u);
            for (int i = 0; i < 11; ++i) {
                md_write32(sys, 0xC00000u, md_read32(sys, 0xFFFFF854u + (uint32_t)i * 4u));
            }
            md_write16(sys, 0xC00004u, 0x8F02u);
        }

        /* Sprite Attribute Table DMA: 0xFFFFF5A0 -> VRAM 0xE800 (0x140 words) */
        sys->cpu.d[0] = 0x94019340u;
        sys->cpu.d[1] = 0x96FA95D0u;
        sys->cpu.d[2] = 0x977Fu;
        sys->cpu.d[3] = 0x68000082u;
        md_cpu_call_subroutine(sys, AS_RAM_DMA_TRAMPOLINE);

        /* Flush queued plane tile updates and tick sound queue */
        as_vdp_flush_plane_queue(sys);
        as_vdp_flush_strip_queue(sys);
        as_sound_vblank_tick(sys);
    }

    /* Clear VBlank barrier flag */
    md_write8(sys, AS_RAM_VBLANK_FLAG, 0u);
}

/* 0x00051C: Level 4 Horizontal Blank Interrupt Handler */
void as_hblank_irq4(md_system_t *sys) {
    (void)sys;
}

/* 0x00051E: Wait for VBlank interrupt barrier */
void as_wait_vblank(md_system_t *sys) {
    md_cpu_call_subroutine(sys, 0x00051Eu);
}

/* 0x000548: Set frame bit 0 at 0xFFFFF308, save registers, and wait for VBlank */
void as_wait_vblank_save_regs(md_system_t *sys) {
    uint8_t flags = md_read8(sys, 0xFFFFF308u);
    md_write8(sys, 0xFFFFF308u, flags | 0x01u);
    as_wait_vblank(sys);
}
