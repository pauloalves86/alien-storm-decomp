#include "alien_storm.h"
#include "md_vdp.h"

#include <stdio.h>
#include <string.h>

static uint32_t cram_to_argb(uint16_t cram_val) {
    /* Mega Drive CRAM: 0000 BBB0 GGG0 RRR0 */
    uint32_t r = ((cram_val >> 1) & 7u) * 255u / 7u;
    uint32_t g = ((cram_val >> 5) & 7u) * 255u / 7u;
    uint32_t b = ((cram_val >> 9) & 7u) * 255u / 7u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void md_vdp_reset(md_vdp_t *vdp) {
    bool wide = vdp->wide_enabled; /* a setting, not hardware state */
    memset(vdp, 0, sizeof(*vdp));
    vdp->wide_enabled = wide;
    vdp->reg[15] = 2u; /* Default auto-increment = 2 */
    for (int i = 0; i < 64; ++i) {
        vdp->palette_argb[i] = 0xFF000000u;
    }
}

uint16_t md_vdp_read_ctrl(md_vdp_t *vdp) {
    vdp->cmd_pending = false;
    uint16_t status = 0x3400u; /* FIFO empty, NTSC */
    if (vdp->vblank_active) status |= 0x0008u;
    if (vdp->hblank_active) status |= 0x0004u;
    if (vdp->dma_busy)      status |= 0x0002u;
    if (vdp->vint_pending)  status |= 0x0080u;
    return status;
}

uint16_t md_vdp_read_hv(const md_vdp_t *vdp) {
    uint8_t v = (uint8_t)(vdp->scanline & 0xFFu);
    uint8_t h = (uint8_t)((vdp->scanline * 13u) & 0xFFu);
    return (uint16_t)(((uint16_t)v << 8) | h);
}

uint16_t md_vdp_read_data(md_vdp_t *vdp) {
    vdp->cmd_pending = false;
    uint16_t val = 0;
    uint8_t target = vdp->cd & 0x0Fu;
    if (target == 0x00u) {
        uint16_t a = vdp->addr & 0xFFFEu;
        val = (uint16_t)(((uint16_t)vdp->vram[a] << 8) | vdp->vram[a + 1]);
    } else if (target == 0x08u) {
        val = vdp->cram[(vdp->addr >> 1) & 63u];
    } else if (target == 0x04u) {
        uint16_t idx = (vdp->addr >> 1) & 63u;
        val = (idx < 40u) ? vdp->vsram[idx] : 0u;
    }
    vdp->addr = (uint16_t)(vdp->addr + vdp->reg[15]);
    return val;
}

static void vdp_write_mem_word(md_vdp_t *vdp, uint16_t val) {
    uint8_t target = vdp->cd & 0x0Fu;
    if (target == 0x01u) { /* VRAM write */
        uint16_t a = vdp->addr;
        if (a & 1u) {
            vdp->vram[a & 0xFFFEu] = (uint8_t)(val & 0xFFu);
            vdp->vram[(a & 0xFFFEu) + 1u] = (uint8_t)(val >> 8);
        } else {
            vdp->vram[a] = (uint8_t)(val >> 8);
            vdp->vram[(uint16_t)(a + 1u)] = (uint8_t)(val & 0xFFu);
        }
    } else if (target == 0x03u) { /* CRAM write */
        uint16_t idx = (vdp->addr >> 1) & 63u;
        vdp->cram[idx] = val & 0x0EEEu;
        vdp->palette_argb[idx] = cram_to_argb(vdp->cram[idx]);
    } else if (target == 0x05u) { /* VSRAM write */
        uint16_t idx = (vdp->addr >> 1) & 63u;
        if (idx < 40u) {
            vdp->vsram[idx] = val & 0x07FFu;
        }
    }
    vdp->addr = (uint16_t)(vdp->addr + vdp->reg[15]);
}

static void vdp_execute_dma(md_system_t *sys) {
    md_vdp_t *vdp = &sys->vdp;
    if ((vdp->reg[1] & 0x10u) == 0u) {
        return; /* DMA disabled */
    }
    uint8_t mode = (vdp->reg[23] >> 6) & 3u;
    uint32_t len = (uint32_t)vdp->reg[19] | ((uint32_t)vdp->reg[20] << 8);
    if (len == 0u) {
        len = 0x10000u;
    }

    if (mode == 2u) {
        /* VRAM Fill: triggers on next data port write */
        vdp->dma_fill_pending = true;
        return;
    }

    vdp->dma_count++;
    if (mode == 3u) {
        /* VRAM Copy */
        uint16_t src = (uint16_t)((uint16_t)vdp->reg[21] | ((uint16_t)vdp->reg[22] << 8));
        for (uint32_t i = 0; i < len; ++i) {
            vdp->vram[vdp->addr] = vdp->vram[src++];
            vdp->addr = (uint16_t)(vdp->addr + vdp->reg[15]);
        }
    } else {
        /* 68k Memory -> VRAM / CRAM / VSRAM */
        uint32_t src_hi = (uint32_t)(vdp->reg[23] & 0x7Fu) << 17;
        uint32_t src_lo = ((uint32_t)vdp->reg[21] << 1) | ((uint32_t)vdp->reg[22] << 9);
        for (uint32_t i = 0; i < len; ++i) {
            uint32_t bus_addr = src_hi | (src_lo & 0x1FFFFu);
            uint16_t word = md_read16(sys, bus_addr);
            vdp_write_mem_word(vdp, word);
            src_lo = (src_lo + 2u) & 0x1FFFFu;
        }
    }
    vdp->reg[19] = 0;
    vdp->reg[20] = 0;
}

void md_vdp_write_ctrl(md_system_t *sys, uint16_t val) {
    md_vdp_t *vdp = &sys->vdp;
    if (!vdp->cmd_pending) {
        if ((val & 0xC000u) == 0x8000u) {
            uint8_t reg_idx = (val >> 8) & 0x1Fu;
            if (reg_idx < 24u) {
                vdp->reg[reg_idx] = (uint8_t)(val & 0xFFu);
            }
            vdp->cd &= ~0x03u;
            return;
        }
        vdp->cmd_latch = (uint32_t)val << 16;
        vdp->addr = (uint16_t)((vdp->addr & 0xC000u) | (val & 0x3FFFu));
        vdp->cd = (uint8_t)((vdp->cd & 0x3Cu) | ((val >> 14) & 0x03u));
        vdp->cmd_pending = true;
    } else {
        vdp->cmd_latch |= val;
        vdp->addr = (uint16_t)((vdp->addr & 0x3FFFu) | ((val & 0x0003u) << 14));
        vdp->cd = (uint8_t)((vdp->cd & 0x03u) | ((val >> 2) & 0x3Cu));
        vdp->cmd_pending = false;
        if (vdp->cd & 0x20u) {
            vdp_execute_dma(sys);
        }
    }
}

void md_vdp_write_data(md_vdp_t *vdp, uint16_t val) {
    vdp->cmd_pending = false;
    if (vdp->dma_fill_pending) {
        vdp->dma_fill_pending = false;
        vdp->dma_count++;
        uint32_t len = (uint32_t)vdp->reg[19] | ((uint32_t)vdp->reg[20] << 8);
        if (len == 0u) len = 0x10000u;
        uint8_t fill_hi = (uint8_t)(val >> 8);
        /* Hardware VDP DMA fill: first writes the full 16-bit word, then fills len bytes using fill_hi */
        vdp_write_mem_word(vdp, val);
        for (uint32_t i = 0; i < len; ++i) {
            vdp->vram[vdp->addr ^ 1u] = fill_hi;
            vdp->addr = (uint16_t)(vdp->addr + vdp->reg[15]);
        }
        vdp->reg[19] = 0;
        vdp->reg[20] = 0;
        return;
    }
    vdp_write_mem_word(vdp, val);
}

static bool is_window_pixel(const md_vdp_t *vdp, int x, int line) {
    bool down = (vdp->reg[18] & 0x80u) != 0;
    int vp = (vdp->reg[18] & 0x1Fu) * 8;
    if (down ? (line >= vp) : (line < vp)) {
        return true;
    }
    bool right = (vdp->reg[17] & 0x80u) != 0;
    int hp = (vdp->reg[17] & 0x1Fu) * 16;
    if (right) {
        return x >= hp;
    }
    /* hp == 0 means no left window; the check matters for widescreen's x < 0 */
    return hp > 0 && x < hp;
}

/* Layer renderers fill line_color/line_prio[0..width); index x shows screen
 * column x + x0 (x0 is negative in widescreen, where the line starts left of
 * the original screen). */
#define AS_LINE_BLACK 0xFFu /* line_color value: plain black, not a palette entry */

static void render_window_line(const md_vdp_t *vdp, int line, int width, int x0,
                               uint8_t *line_color, uint8_t *line_prio) {
    bool h40 = (vdp->reg[12] & 1u) != 0;
    uint16_t win_base = (uint16_t)((vdp->reg[3] & (h40 ? 0x3Cu : 0x3Eu)) << 10);
    int win_w = h40 ? 64 : 32;
    int cell_y = line >> 3;

    for (int x = 0; x < width; ++x) {
        int scr_x = x + x0;
        if (!is_window_pixel(vdp, scr_x, line)) {
            continue;
        }
        if (scr_x < 0 || scr_x >= MD_VDP_WIDTH) {
            /* Widescreen: the window (the status bar) has nothing past the
             * original screen. Black it out, above planes and sprites. */
            line_color[x] = AS_LINE_BLACK;
            line_prio[x] = 7u;
            continue;
        }
        int cell_x = scr_x >> 3;
        uint16_t entry_addr = (uint16_t)((win_base + (cell_y * win_w + cell_x) * 2) & 0xFFFEu);
        uint16_t entry = (uint16_t)(((uint16_t)vdp->vram[entry_addr] << 8) | vdp->vram[entry_addr + 1]);

        uint8_t prio = (entry >> 15) & 1u;
        uint8_t pal = (entry >> 13) & 3u;
        bool vflip = (entry & 0x1000u) != 0;
        bool hflip = (entry & 0x0800u) != 0;
        uint16_t tile = entry & 0x07FFu;

        int px = hflip ? (7 - (scr_x & 7)) : (scr_x & 7);
        int py = vflip ? (7 - (line & 7)) : (line & 7);

        uint16_t tile_addr = (uint16_t)((tile * 32u + (uint16_t)py * 4u + (uint16_t)(px >> 1)) & 0xFFFFu);
        uint8_t byte = vdp->vram[tile_addr];
        uint8_t pix = (px & 1) ? (byte & 0x0Fu) : (byte >> 4);
        if (pix != 0u) {
            uint8_t new_prio = (uint8_t)(prio ? 5u : 2u);
            if (new_prio >= line_prio[x]) {
                line_color[x] = (uint8_t)((pal << 4) | pix);
                line_prio[x] = new_prio;
            }
        }
    }
}

static void render_plane_line(const md_vdp_t *vdp, int line, int width, int x0,
                              uint16_t nt_base, int plane_idx, bool repeat_edges,
                              uint8_t *line_color, uint8_t *line_prio) {
    static const int size_lut[4] = { 32, 64, 32, 128 };
    int plane_w = size_lut[vdp->reg[16] & 3u];
    int plane_h = size_lut[(vdp->reg[16] >> 4) & 3u];
    if (plane_w == 64 && plane_h == 128) plane_h = 64;
    if (plane_w == 128) plane_h = 32;

    uint16_t hscroll_base = (uint16_t)((vdp->reg[13] & 0x3Fu) << 10);
    uint8_t hmode = vdp->reg[11] & 3u;
    uint16_t h_off = 0;
    if (hmode == 2u) h_off = (uint16_t)((line & ~7) * 4);
    else if (hmode == 3u) h_off = (uint16_t)(line * 4);
    uint16_t hs_addr = (uint16_t)((hscroll_base + h_off + plane_idx * 2) & 0xFFFEu);
    int hscroll = (int)(((uint16_t)vdp->vram[hs_addr] << 8) | vdp->vram[hs_addr + 1]) & 0x3FF;

    bool vscroll_2cell = (vdp->reg[11] & 4u) != 0;

    for (int x = 0; x < width; ++x) {
        int scr_x = x + x0;
        if (plane_idx == 0 && is_window_pixel(vdp, scr_x, line)) {
            continue; /* Window Plane replaces Plane A in the window region */
        }
        if (repeat_edges) {
            /* Repeat the 8-pixel column at the screen's edge. */
            if (scr_x < 0) scr_x &= 7;
            else if (scr_x >= MD_VDP_WIDTH) scr_x = MD_VDP_WIDTH - 8 + (scr_x & 7);
        }
        /* Past the original screen, reuse the nearest column's scroll. */
        int vs_x = scr_x < 0 ? 0 : (scr_x >= MD_VDP_WIDTH ? MD_VDP_WIDTH - 1 : scr_x);
        int col_pair = vscroll_2cell ? (vs_x >> 4) : 0;
        int vs_idx = col_pair * 2 + plane_idx;
        int vscroll = (vs_idx < 40) ? (vdp->vsram[vs_idx] & 0x3FF) : 0;

        int sx = (scr_x - hscroll) & (plane_w * 8 - 1);
        int sy = (line + vscroll) & (plane_h * 8 - 1);

        int cell_x = sx >> 3;
        int cell_y = sy >> 3;
        uint16_t entry_addr = (uint16_t)((nt_base + (cell_y * plane_w + cell_x) * 2) & 0xFFFEu);
        uint16_t entry = (uint16_t)(((uint16_t)vdp->vram[entry_addr] << 8) | vdp->vram[entry_addr + 1]);

        uint8_t prio = (entry >> 15) & 1u;
        uint8_t pal = (entry >> 13) & 3u;
        bool vflip = (entry & 0x1000u) != 0;
        bool hflip = (entry & 0x0800u) != 0;
        uint16_t tile = entry & 0x07FFu;

        int px = hflip ? (7 - (sx & 7)) : (sx & 7);
        int py = vflip ? (7 - (sy & 7)) : (sy & 7);

        uint16_t tile_addr = (uint16_t)((tile * 32u + (uint16_t)py * 4u + (uint16_t)(px >> 1)) & 0xFFFFu);
        uint8_t byte = vdp->vram[tile_addr];
        uint8_t pix = (px & 1) ? (byte & 0x0Fu) : (byte >> 4);
        if (pix != 0u) {
            uint8_t new_prio = (uint8_t)(prio ? (plane_idx == 0 ? 5 : 4) : (plane_idx == 0 ? 2 : 1));
            if (new_prio >= line_prio[x]) {
                line_color[x] = (uint8_t)((pal << 4) | pix);
                line_prio[x] = new_prio;
            }
        }
    }
}

static void render_sprites_line(const md_vdp_t *vdp, int line, int width, int x0,
                                uint8_t *line_color, uint8_t *line_prio) {
    bool h40 = (vdp->reg[12] & 1u) != 0;
    uint16_t sat_base = (uint16_t)((vdp->reg[5] & (h40 ? 0x7Eu : 0x7Fu)) << 9);
    int max_sprites = h40 ? 80 : 64;
    int drawn_on_line = 0;
    int idx = 0;

    for (int count = 0; count < max_sprites; ++count) {
        uint16_t a = (uint16_t)((sat_base + idx * 8) & 0xFFF8u);
        int sy = (int)((((uint16_t)vdp->vram[a] << 8) | vdp->vram[a + 1]) & 0x3FFu) - 128;
        uint8_t size_byte = vdp->vram[a + 2];
        uint8_t link = vdp->vram[a + 3] & 0x7Fu;
        uint16_t attr = (uint16_t)(((uint16_t)vdp->vram[a + 4] << 8) | vdp->vram[a + 5]);
        int sx = (int)((((uint16_t)vdp->vram[a + 6] << 8) | vdp->vram[a + 7]) & 0x3FFu) - 128;

        int w_cells = ((size_byte >> 2) & 3) + 1;
        int h_cells = (size_byte & 3) + 1;
        int spr_w = w_cells * 8;
        int spr_h = h_cells * 8;

        if (line >= sy && line < sy + spr_h) {
            if (++drawn_on_line > 20) break;
            if (sx == -128 && drawn_on_line > 1) break; /* Sprite mask */

            uint8_t prio = (attr >> 15) & 1u;
            uint8_t pal = (attr >> 13) & 3u;
            bool vflip = (attr & 0x1000u) != 0;
            bool hflip = (attr & 0x0800u) != 0;
            uint16_t base_tile = attr & 0x07FFu;

            int local_y = vflip ? (spr_h - 1 - (line - sy)) : (line - sy);
            int ty = local_y >> 3;
            int py = local_y & 7;

            for (int dx = 0; dx < spr_w; ++dx) {
                int screen_x = sx + dx - x0; /* index into the line */
                if (screen_x < 0 || screen_x >= width) continue;
                int local_x = hflip ? (spr_w - 1 - dx) : dx;
                int tx = local_x >> 3;
                int px = local_x & 7;

                /* Mega Drive sprites are stored column-major */
                uint16_t tile = (uint16_t)((base_tile + tx * h_cells + ty) & 0x07FFu);
                uint16_t tile_addr = (uint16_t)((tile * 32u + (uint16_t)py * 4u + (uint16_t)(px >> 1)) & 0xFFFFu);
                uint8_t byte = vdp->vram[tile_addr];
                uint8_t pix = (px & 1) ? (byte & 0x0Fu) : (byte >> 4);
                if (pix != 0u) {
                    uint8_t spr_prio = prio ? 6u : 3u;
                    if (spr_prio > line_prio[screen_x]) {
                        line_color[screen_x] = (uint8_t)((pal << 4) | pix);
                        line_prio[screen_x] = spr_prio;
                    }
                }
            }
        }
        if (link == 0 || link >= max_sprites) break;
        idx = link;
    }
}

/* Widescreen only suits screens built like a stage: 40 columns wide (H40)
 * with the status bar in the window plane along the bottom. Other screens
 * (title, menus, rank) are 320-pixel artwork and are pillarboxed instead.
 * Decided once per frame, at line 0, so a frame never mixes both. */
static bool frame_suits_widescreen(const md_vdp_t *vdp) {
    bool h40 = (vdp->reg[12] & 1u) != 0;
    bool window_at_bottom = (vdp->reg[18] & 0x80u) != 0 &&
                            (vdp->reg[18] & 0x1Fu) > 0u &&
                            (vdp->reg[18] & 0x1Fu) * 8 < MD_VDP_HEIGHT;
    bool no_side_window = (vdp->reg[17] & 0x1Fu) == 0u;
    return h40 && window_at_bottom && no_side_window;
}

void md_vdp_render_scanline(md_vdp_t *vdp, int line) {
    if (line < 0 || line >= MD_VDP_HEIGHT) {
        return;
    }
    if (line == 0) {
        vdp->wide_frame = vdp->wide_enabled && !vdp->wide_blocked && frame_suits_widescreen(vdp);
    }
    uint32_t *dst = &vdp->framebuffer[line * MD_VDP_WIDTH];
    uint32_t *wide_dst = &vdp->framebuffer_wide[line * MD_VDP_WIDE_WIDTH];
    uint8_t bg_idx = vdp->reg[7] & 0x3Fu;
    uint32_t bg_color = vdp->palette_argb[bg_idx];

    if ((vdp->reg[1] & 0x40u) == 0u) {
        /* Display disabled: fill with backdrop color */
        for (int x = 0; x < MD_VDP_WIDTH; ++x) {
            dst[x] = bg_color;
        }
        if (vdp->wide_enabled) {
            uint32_t side = vdp->wide_frame ? bg_color : 0xFF000000u;
            for (int x = 0; x < MD_VDP_WIDE_WIDTH; ++x) {
                bool center = x >= MD_VDP_WIDE_EXTRA && x < MD_VDP_WIDE_EXTRA + MD_VDP_WIDTH;
                wide_dst[x] = center ? bg_color : side;
            }
        }
        return;
    }

    /* The line covers screen columns x0 .. x0 + width - 1. */
    int width = (vdp->reg[12] & 1u) ? 320 : 256;
    int x0 = 0;
    bool repeat_b = false;
    if (vdp->wide_frame) {
        width = MD_VDP_WIDE_WIDTH;
        x0 = -MD_VDP_WIDE_EXTRA;
        /* Status-bar rows stay centered; the playfield may be moved to stay inside the level. */
        bool down = (vdp->reg[18] & 0x80u) != 0;
        int vp = (vdp->reg[18] & 0x1Fu) * 8;
        bool status_row = down ? (line >= vp) : (line < vp);
        if (!status_row) {
            int shift = vdp->wide_shift;
            if (shift > MD_VDP_WIDE_EXTRA) shift = MD_VDP_WIDE_EXTRA;
            if (shift < -MD_VDP_WIDE_EXTRA) shift = -MD_VDP_WIDE_EXTRA;
            x0 += shift;
            repeat_b = vdp->wide_repeat_b;
        }
    }
    uint8_t line_color[MD_VDP_WIDE_WIDTH];
    uint8_t line_prio[MD_VDP_WIDE_WIDTH];
    memset(line_color, bg_idx, sizeof(line_color));
    memset(line_prio, 0, sizeof(line_prio));

    uint16_t plane_a_base = (uint16_t)((vdp->reg[2] & 0x38u) << 10);
    uint16_t plane_b_base = (uint16_t)((vdp->reg[4] & 0x07u) << 13);

    render_plane_line(vdp, line, width, x0, plane_b_base, 1, repeat_b, line_color, line_prio);
    render_plane_line(vdp, line, width, x0, plane_a_base, 0, false, line_color, line_prio);
    render_window_line(vdp, line, width, x0, line_color, line_prio);
    render_sprites_line(vdp, line, width, x0, line_color, line_prio);

    if (vdp->wide_frame) {
        for (int x = 0; x < MD_VDP_WIDE_WIDTH; ++x) {
            wide_dst[x] = (line_color[x] == AS_LINE_BLACK)
                              ? 0xFF000000u
                              : vdp->palette_argb[line_color[x] & 63u];
        }
        memcpy(dst, wide_dst + MD_VDP_WIDE_EXTRA, MD_VDP_WIDTH * sizeof(uint32_t));
        return;
    }

    int x_offset = (MD_VDP_WIDTH - width) / 2;
    for (int x = 0; x < x_offset; ++x) {
        dst[x] = bg_color;
    }
    for (int x = 0; x < width; ++x) {
        dst[x_offset + x] = vdp->palette_argb[line_color[x] & 63u];
    }
    for (int x = x_offset + width; x < MD_VDP_WIDTH; ++x) {
        dst[x] = bg_color;
    }
    if (vdp->wide_enabled) {
        /* Widescreen on, but this screen is 320-pixel artwork: pillarbox it. */
        for (int x = 0; x < MD_VDP_WIDE_EXTRA; ++x) {
            wide_dst[x] = 0xFF000000u;
            wide_dst[MD_VDP_WIDE_EXTRA + MD_VDP_WIDTH + x] = 0xFF000000u;
        }
        memcpy(wide_dst + MD_VDP_WIDE_EXTRA, dst, MD_VDP_WIDTH * sizeof(uint32_t));
    }
}

int md_vdp_output_width(const md_vdp_t *vdp) {
    return vdp->wide_enabled ? MD_VDP_WIDE_WIDTH : MD_VDP_WIDTH;
}

const uint32_t *md_vdp_output_pixels(const md_vdp_t *vdp) {
    return vdp->wide_enabled ? vdp->framebuffer_wide : vdp->framebuffer;
}

void md_vdp_render_frame(md_vdp_t *vdp) {
    for (int line = 0; line < MD_VDP_HEIGHT; ++line) {
        md_vdp_render_scanline(vdp, line);
    }
    vdp->frames_rendered++;
}

bool md_vdp_save_bmp(const md_vdp_t *vdp, const char *path) {
    if (!vdp || !path) return false;
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;

    const uint32_t w = (uint32_t)md_vdp_output_width(vdp); /* 320 or 400: rows need no padding */
    const uint32_t h = MD_VDP_HEIGHT;
    const uint32_t *pixels = md_vdp_output_pixels(vdp);
    const uint32_t img_size = w * h * 3u;
    const uint32_t file_size = 54u + img_size;
    uint8_t hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size); hdr[3] = (uint8_t)(file_size >> 8);
    hdr[4] = (uint8_t)(file_size >> 16); hdr[5] = (uint8_t)(file_size >> 24);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (uint8_t)(w); hdr[19] = (uint8_t)(w >> 8);
    hdr[22] = (uint8_t)(h); hdr[23] = (uint8_t)(h >> 8);
    hdr[26] = 1;
    hdr[28] = 24;
    fwrite(hdr, 1, sizeof(hdr), fp);

    for (int y = (int)h - 1; y >= 0; --y) {
        for (int x = 0; x < (int)w; ++x) {
            uint32_t px = pixels[y * (int)w + x];
            uint8_t bgr[3] = {
                (uint8_t)(px & 0xFFu),
                (uint8_t)((px >> 8) & 0xFFu),
                (uint8_t)((px >> 16) & 0xFFu)
            };
            fwrite(bgr, 1, 3, fp);
        }
    }
    fclose(fp);
    return true;
}
