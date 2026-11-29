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
 * Only on normal stages: the running sections ($F35E != 0) are left as they
 * are and show their extra on the left instead (as_wide_frame_begin).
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
/* Special attack's screen effect (0x007AA8): nonzero while it runs. It fills
 * plane B's columns 24..63, which its scroll lines up with the 320-pixel
 * screen; the side areas would show plane B's other columns. */
#define AS_RAM_SPECIAL_FX   0xFFFFF35Au

static int16_t wide_camera(md_system_t *sys) {
    return (int16_t)(md_read16(sys, AS_RAM_CAMERA_X) + AS_WIDE_AHEAD);
}

/* Sprite pieces are kept while they touch the shown view, in sprite
 * coordinates (screen + 128). Sprites are built a frame before they are
 * shown, so the wide view gets AS_WIDE_SPRITE_SLACK extra in case it moves.
 * Without a wide frame these are the original 0x1C0 and 0x80. */
#define AS_WIDE_SPRITE_SLACK 16

/* How much further out enemies are spawned: the view can reach 80 pixels past
 * either original edge (40 extra plus up to 40 of shift at a level's ends). */
#define AS_WIDE_SPAWN (2 * MD_VDP_WIDE_EXTRA)

static uint16_t wide_sprite_right(md_system_t *sys) {
    const md_vdp_t *vdp = &sys->vdp;
    if (!vdp->wide_frame) return 0x1C0u;
    return (uint16_t)(0x80 + MD_VDP_WIDTH + MD_VDP_WIDE_EXTRA + vdp->wide_shift + AS_WIDE_SPRITE_SLACK);
}

static uint16_t wide_sprite_left(md_system_t *sys) {
    const md_vdp_t *vdp = &sys->vdp;
    if (!vdp->wide_frame) return 0x80u;
    /* at most 0x80 - 96 = 0x20: pieces are at most 32 wide, so x stays >= 0 */
    return (uint16_t)(0x80 - MD_VDP_WIDE_EXTRA + vdp->wide_shift - AS_WIDE_SPRITE_SLACK);
}

/* How far the wide view is moved inward at a level's start or end, for a
 * camera at level x cam (screen left edge, without the +0x1000 base). */
static int wide_shift_at(md_system_t *sys, int cam) {
    int level_end = (int16_t)md_read16(sys, AS_RAM_STREAM_END) - 0x1000 + MD_VDP_WIDTH;
    int view_left = cam - MD_VDP_WIDE_EXTRA;
    int view_right = cam + MD_VDP_WIDTH + MD_VDP_WIDE_EXTRA;
    int shift = 0;
    if (view_left < 0) {
        shift = -view_left;             /* level start: move right */
    } else if (view_right > level_end) {
        shift = level_end - view_right; /* level end: move left */
    }
    if (shift > MD_VDP_WIDE_EXTRA) shift = MD_VDP_WIDE_EXTRA;
    if (shift < -MD_VDP_WIDE_EXTRA) shift = -MD_VDP_WIDE_EXTRA;
    return shift;
}

/* The section being played: the dispatcher (0x0035FA) runs the per-frame
 * handler of entry $FF20 of its table at 0x0084FE and keeps it in $FF18.
 * The first-person rail shooter's handler is 0x01020E; there
 * $F386 is the camera's speed (0x010388), not the level streamer's flag. */
#define AS_RAM_SECTION_FRAME 0xFFFFFF18u

static uint32_t wide_section(md_system_t *sys) {
    return md_read32(sys, AS_RAM_SECTION_FRAME) & 0xFFFFFFu;
}

static bool wide_rail_section(md_system_t *sys) {
    uint32_t handler = wide_section(sys);
    return handler == 0x01020Eu;
}

/* The auto-running sections (table entries 9 and 10). Their scenery is drawn
 * by the same streamer, but with $F35E != 0 and a looping position that is not
 * the screen's: drawing ahead there overwrites tiles still on screen. */
static bool wide_running_section(md_system_t *sys) {
    uint32_t handler = wide_section(sys);
    return handler == 0x006DCCu || handler == 0x006DFCu;
}

/* The mission presentations and the ending scene (entries 0x1B..0x22):
 * stills framed for exactly 320 pixels, with nothing drawn left of the camera.
 * Mission 4's (entry 0x1E) runs on the rail shooter's code, from 0x010202. */
static bool wide_presentation_section(md_system_t *sys) {
    uint32_t handler = wide_section(sys);
    return handler == 0x0061C8u || handler == 0x0061C2u || handler == 0x0061B0u || handler == 0x010202u;
}

static bool wide_stage(md_system_t *sys) {
    return md_read8(sys, AS_RAM_STREAM_MODE) == 0u && md_read16(sys, AS_RAM_STREAM_ON) != 0u &&
           !wide_rail_section(sys) && !wide_presentation_section(sys);
}

int as_wide_patch(md_system_t *sys, uint32_t pc) {
    md_cpu_t *cpu = &sys->cpu;
    switch (pc) {
        case 0x01091Eu: {
            /* Rail shooter crosshair limits (each player's aim, in a6): screen
             * x + 0x1000 stays within 0x1010..0x1130, 16 pixels inside the
             * 320-pixel view. d0 = x, d1 = y; the y limits follow at 0x010938.
             * 01091E: cmpi.w #$1010, d0 ; bge.b $1092a ; move.w #$1010, d0 ; bra.b $10934
             * 01092A: cmpi.w #$1130, d0 ; blt.b $10938 ; move.w #$1130, d0
             * 010934: move.w d0, $10(a6)
             * Widescreen: the same margin inside the wide view. */
            if (!sys->vdp.wide_frame || !wide_rail_section(sys)) return 0;
            int16_t x = (int16_t)cpu->d[0];
            int16_t left = (int16_t)(0x1010 - MD_VDP_WIDE_EXTRA);
            int16_t right = (int16_t)(0x1130 + MD_VDP_WIDE_EXTRA);
            if (x < left || x >= right) {
                x = x < left ? left : right;
                cpu->d[0] = (cpu->d[0] & 0xFFFF0000u) | (uint16_t)x;
                md_write16(sys, cpu->a[6] + 0x10u, (uint16_t)x);
            }
            cpu->pc = 0x010938u; /* cmpi.w #$100c, d1 sets the flags again */
            return 28;
        }
        case 0x0069FCu: {
            /* Player walk limits (0x006978, for each player in a6): x stays
             * between camera + 0x20 and camera + 0x120, 32 pixels inside the
             * 320-pixel view, and $5B(a6) records which limit was hit.
             * 0069FC: move.w $f388.w, d0 ; addi.w #$20, d0 ; cmp.w $10(a6), d0
             * 006A08: bcs.b $6a18 ; move.w d0, $10(a6) ; clr.w $40(a6) ; move.b #4, $5b(a6)
             * 006A18: addi.w #$100, d0 ; (tst.b $f35e.w ; beq ; subi.w #$60, d0)
             * 006A26: cmp.w $10(a6), d0 ; bcc.b $6a3a ; move.w d0, $10(a6) ; clr.w $40(a6) ; move.b #8, $5b(a6)
             * Widescreen: the same margins inside the wide view. Only on normal
             * stages ($F35E = 0); the next instruction (tst.b) sets the flags. */
            if (!sys->vdp.wide_frame || !wide_stage(sys)) return 0;
            uint32_t a6 = cpu->a[6];
            uint16_t cam = md_read16(sys, AS_RAM_CAMERA_X);
            int shift = wide_shift_at(sys, (int16_t)cam - 0x1000);
            uint16_t left = (uint16_t)(cam + 0x20 - MD_VDP_WIDE_EXTRA + shift);
            uint16_t right = (uint16_t)(cam + 0x120 + MD_VDP_WIDE_EXTRA + shift);
            if (md_read16(sys, a6 + 0x10u) <= left) {
                md_write16(sys, a6 + 0x10u, left);
                md_write16(sys, a6 + 0x40u, 0);
                md_write8(sys, a6 + 0x5Bu, 4);
            }
            if (md_read16(sys, a6 + 0x10u) > right) {
                md_write16(sys, a6 + 0x10u, right);
                md_write16(sys, a6 + 0x40u, 0);
                md_write8(sys, a6 + 0x5Bu, 8);
            }
            cpu->d[0] = (cpu->d[0] & 0xFFFF0000u) | right;
            cpu->pc = 0x006A3Au;
            return 70;
        }
        /* 005600 (cmp.w $f388.w, d0 with $F35E != 0, the running sections) is
         * left alone: see wide_running_section. */
        case 0x005616u: {
            /* 005616: cmp.w $f388.w, d0 ; 00561A: bgt.b $5606 (done) else $561C (draw) */
            int16_t pos = (int16_t)cpu->d[0];
            cpu->pc = (pos > wide_camera(sys)) ? 0x005606u : 0x00561Cu;
            return 22;
        }
        case 0x002258u: {
            /* Sprite builder (0x0021EE) puts each piece of an object on screen
             * unless it lies outside the 320-pixel view. x is in sprite
             * coordinates (screen + 128).
             * 002258: cmpi.w #$1c0, d4 ; 00225C: bcc.b $22b4 (skip piece)
             * Widescreen: the right edge is the wide view's. */
            uint16_t x = (uint16_t)cpu->d[4];
            cpu->pc = (x >= wide_sprite_right(sys)) ? 0x0022B4u : 0x00225Eu;
            return 18;
        }
        case 0x002260u: {
            /* 002260: cmpi.w #$80, d6 ; 002264: bls.b $22b4 (skip: piece's right end <= 0) */
            uint16_t right_end = (uint16_t)cpu->d[6];
            cpu->pc = (right_end <= wide_sprite_left(sys)) ? 0x0022B4u : 0x002266u;
            return 18;
        }
        case 0x007384u: {
            /* Enemy spawner (0x007300): walks the stage's spawn table; when the
             * camera passes an entry's trigger, it places an enemy at camera +
             * the entry's offset, just off one edge of the 320-pixel view.
             * 007384: add.w (a1)+, d3      (d3 = camera)
             * Widescreen: offsets off the original screen move AS_WIDE_SPAWN
             * further out, so enemies walk into the wide view instead of
             * appearing inside it. Spawns inside the screen are kept. The next
             * instruction (move.w d3, $10(a6)) sets the flags itself. */
            int16_t offset = (int16_t)md_read16(sys, cpu->a[1]);
            cpu->a[1] += 2u;
            if (sys->vdp.wide_frame) {
                /* running sections show nothing extra on the right (see
                 * as_wide_frame_begin) */
                if (offset >= MD_VDP_WIDTH && !wide_running_section(sys)) offset = (int16_t)(offset + AS_WIDE_SPAWN);
                else if (offset < 0) offset = (int16_t)(offset - AS_WIDE_SPAWN);
            }
            cpu->d[3] = (cpu->d[3] & 0xFFFF0000u) | (uint16_t)((uint16_t)cpu->d[3] + (uint16_t)offset);
            cpu->pc = 0x007386u;
            return 8;
        }
        default:
            return 0;
    }
}

void as_wide_frame_begin(md_system_t *sys) {
    md_vdp_t *vdp = &sys->vdp;
    vdp->wide_shift = 0;
    vdp->wide_blocked = wide_presentation_section(sys);
    vdp->wide_mirror_b = !wide_rail_section(sys) && md_read8(sys, AS_RAM_SPECIAL_FX) != 0u;
    if (wide_running_section(sys)) {
        /* Scenery is only drawn up to the original right edge here, while the
         * 512-pixel plane still holds what scrolled past on the left: show
         * the extra on that side. */
        vdp->wide_shift = -MD_VDP_WIDE_EXTRA;
        return;
    }
    if (!wide_stage(sys)) return; /* not a normal scrolling stage */
    /* The camera as this frame will show it: plane A's scroll in VRAM (the RAM
     * copy can already be a frame ahead). level x of the screen's left edge. */
    uint16_t hs_addr = (uint16_t)((vdp->reg[13] & 0x3Fu) << 10);
    int16_t hscroll = (int16_t)(((uint16_t)vdp->vram[hs_addr] << 8) | vdp->vram[hs_addr + 1u]);
    vdp->wide_shift = wide_shift_at(sys, -(int)hscroll);
}
