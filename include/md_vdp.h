#ifndef MD_VDP_H
#define MD_VDP_H

#include <stdbool.h>
#include <stdint.h>

#define MD_VDP_WIDTH  320
#define MD_VDP_HEIGHT 224

struct md_system;

typedef struct md_vdp {
    uint8_t  reg[24];
    uint8_t  vram[0x10000];
    uint16_t cram[64];
    uint16_t vsram[40];

    uint32_t cmd_latch;
    bool     cmd_pending;
    uint8_t  cd;
    uint16_t addr;
    bool     dma_fill_pending;
    bool     dma_busy;

    uint16_t scanline;
    bool     vblank_active;
    bool     hblank_active;
    bool     vint_pending;
    bool     hint_pending;
    int16_t  hint_counter;

    uint32_t palette_argb[64];
    uint32_t framebuffer[MD_VDP_WIDTH * MD_VDP_HEIGHT];
    uint32_t dma_count;
    uint32_t frames_rendered;
} md_vdp_t;

void     md_vdp_reset(md_vdp_t *vdp);
uint16_t md_vdp_read_ctrl(md_vdp_t *vdp);
uint16_t md_vdp_read_data(md_vdp_t *vdp);
uint16_t md_vdp_read_hv(const md_vdp_t *vdp);
void     md_vdp_write_ctrl(struct md_system *sys, uint16_t val);
void     md_vdp_write_data(md_vdp_t *vdp, uint16_t val);
void     md_vdp_render_scanline(md_vdp_t *vdp, int line);
void     md_vdp_render_frame(md_vdp_t *vdp);
bool     md_vdp_save_bmp(const md_vdp_t *vdp, const char *path);

#endif /* MD_VDP_H */
