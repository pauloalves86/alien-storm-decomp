#ifndef MD_Z80_H
#define MD_Z80_H

#include <stdbool.h>
#include <stdint.h>

struct md_system;

typedef struct md_z80 {
    uint8_t  a, f, b, c, d, e, h, l;
    uint8_t  a2, f2, b2, c2, d2, e2, h2, l2;
    uint16_t ix, iy, sp, pc;
    uint8_t  i, r, im;
    bool     iff1, iff2, ei_delay, halted, irq_pending;
    uint32_t bank; /* 9-bit Mega Drive ROM bank register (bits 15..23 of 68k addr) */
    uint64_t cycles;
} md_z80_t;

void md_z80_reset(md_z80_t *z);
void md_z80_irq(md_z80_t *z);
int  md_z80_step(struct md_system *sys);

#endif /* MD_Z80_H */
