#include "alien_storm.h"

/*
 * Widescreen patches to the original 68000 code (active only with widescreen
 * on). The game was written for a 320-pixel view; these make it prepare the
 * extra MD_VDP_WIDE_EXTRA pixels on each side as well.
 *
 * Level column streamer (0x0055DC, shared by all side-scrolling stages):
 *   $F388  camera x (+0x1000; plane A hscroll is -($F388 - 0x1000))
 *   $F346  streamer position: while $F346 <= camera, it draws the 16-pixel
 *          column at $F346 + 320 (the one entering at the right edge),
 *          then adds 16 to $F346 and 4 to the VRAM column $F392.
 *   $F348  streamer end: no columns are drawn once $F346 reaches it, so the
 *          level's last column ends at $F348 + 320.
 *   $F35E  0 on normal stages (positions carry the +0x1000 above)
 *   $F386  0 while the streamer is off on normal stages
 *   Stages start with $F346 = -320, so the first pass fills the whole screen.
 * Comparing against camera + AS_WIDE_AHEAD instead makes it draw that much
 * further right, including on the first pass, with $F346/$F392 unchanged.
 *
 * At the level's ends the wide view is moved inward (vdp.wide_shift) so it
 * never shows past the first or last column. The view therefore reaches up to
 * camera + 320 + 2 * MD_VDP_WIDE_EXTRA, which is what AS_WIDE_AHEAD covers.
 * The 512-pixel plane still has room: columns are drawn at most 416 pixels
 * ahead, reusing plane memory 96 pixels behind the camera, while the view
 * reaches at most 80 pixels behind it.
 */
#define AS_WIDE_AHEAD ((2 * MD_VDP_WIDE_EXTRA + 15) & ~15) /* whole 16-pixel columns */

#define AS_RAM_STREAM_END   0xFFFFF348u
#define AS_RAM_STREAM_ON    0xFFFFF386u
#define AS_RAM_CAMERA_X     0xFFFFF388u
#define AS_RAM_STREAM_MODE  0xFFFFF35Eu

static int16_t wide_camera(md_system_t *sys) {
    return (int16_t)(md_read16(sys, AS_RAM_CAMERA_X) + AS_WIDE_AHEAD);
}

int as_wide_patch(md_system_t *sys, uint32_t pc) {
    md_cpu_t *cpu = &sys->cpu;
    switch (pc) {
        case 0x005600u: {
            /* 005600: cmp.w $f388.w, d0 ; 005604: ble.b $5620 (draw) else $5606 (done)
             * Neither target reads the flags, so only the branch is reproduced. */
            int16_t pos = (int16_t)cpu->d[0];
            cpu->pc = (pos <= wide_camera(sys)) ? 0x005620u : 0x005606u;
            return 22;
        }
        case 0x005616u: {
            /* 005616: cmp.w $f388.w, d0 ; 00561A: bgt.b $5606 (done) else $561C (draw) */
            int16_t pos = (int16_t)cpu->d[0];
            cpu->pc = (pos > wide_camera(sys)) ? 0x005606u : 0x00561Cu;
            return 22;
        }
        default:
            return 0;
    }
}

void as_wide_frame_begin(md_system_t *sys) {
    md_vdp_t *vdp = &sys->vdp;
    vdp->wide_shift = 0;
    if (md_read8(sys, AS_RAM_STREAM_MODE) != 0u || md_read16(sys, AS_RAM_STREAM_ON) == 0u) {
        return; /* not a normal scrolling stage */
    }
    /* The camera as this frame will show it: plane A's scroll in VRAM (the RAM
     * copy can already be a frame ahead). level x of the screen's left edge. */
    uint16_t hs_addr = (uint16_t)((vdp->reg[13] & 0x3Fu) << 10);
    int16_t hscroll = (int16_t)(((uint16_t)vdp->vram[hs_addr] << 8) | vdp->vram[hs_addr + 1u]);
    int cam = -(int)hscroll;
    int level_end = (int16_t)md_read16(sys, AS_RAM_STREAM_END) - 0x1000 + MD_VDP_WIDTH;

    int view_left = cam - MD_VDP_WIDE_EXTRA;
    int view_right = cam + MD_VDP_WIDTH + MD_VDP_WIDE_EXTRA;
    if (view_left < 0) {
        vdp->wide_shift = -view_left;             /* level start: move right */
    } else if (view_right > level_end) {
        vdp->wide_shift = level_end - view_right; /* level end: move left */
    }
    if (vdp->wide_shift > MD_VDP_WIDE_EXTRA) vdp->wide_shift = MD_VDP_WIDE_EXTRA;
    if (vdp->wide_shift < -MD_VDP_WIDE_EXTRA) vdp->wide_shift = -MD_VDP_WIDE_EXTRA;
}
