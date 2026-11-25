#include "alien_storm.h"
#include "md_z80.h"

#include <string.h>

/* Z80 Flag bits */
#define ZF_C  0x01u
#define ZF_N  0x02u
#define ZF_PV 0x04u
#define ZF_H  0x10u
#define ZF_Z  0x40u
#define ZF_S  0x80u

static uint8_t s_parity[256];
static bool    s_parity_init = false;

static void init_parity(void) {
    if (s_parity_init) return;
    for (int i = 0; i < 256; ++i) {
        int bits = 0;
        for (int b = 0; b < 8; ++b) bits += (i >> b) & 1;
        s_parity[i] = (bits & 1) ? 0u : ZF_PV;
    }
    s_parity_init = true;
}

void md_z80_reset(md_z80_t *z) {
    init_parity();
    memset(z, 0, sizeof(*z));
    z->sp = 0xFFFFu;
}

void md_z80_irq(md_z80_t *z) {
    z->irq_pending = true;
}

static uint8_t z_read8(md_system_t *sys, uint16_t addr) {
    if (addr < 0x4000u) {
        return sys->audio.z80_ram[addr & 0x1FFFu];
    }
    if (addr < 0x6000u) {
        return md_audio_ym_read(&sys->audio, addr);
    }
    if (addr >= 0x8000u) {
        uint32_t bus_addr = ((sys->audio.z80.bank & 0x1FFu) << 15) | (uint32_t)(addr & 0x7FFFu);
        if (bus_addr < AS_EXPECTED_ROM_SIZE) {
            return sys->rom[bus_addr];
        }
        return 0xFFu;
    }
    return 0xFFu;
}

static void z_write8(md_system_t *sys, uint16_t addr, uint8_t val) {
    if (addr < 0x4000u) {
        sys->audio.z80_ram[addr & 0x1FFFu] = val;
        return;
    }
    if (addr < 0x6000u) {
        md_audio_ym_write(&sys->audio, addr, val);
        return;
    }
    if (addr >= 0x6000u && addr < 0x6100u) {
        /* 9-bit serial shift register for Z80 -> 68k ROM bank window */
        sys->audio.z80.bank = ((sys->audio.z80.bank >> 1) | (((uint32_t)(val & 1u)) << 8)) & 0x1FFu;
        return;
    }
    if (addr == 0x7F11u || addr == 0x7F13u || addr == 0x7F15u || addr == 0x7F17u) {
        md_audio_psg_write(&sys->audio, val);
        return;
    }
}

static inline uint16_t z_read16(md_system_t *sys, uint16_t addr) {
    uint16_t lo = z_read8(sys, addr);
    uint16_t hi = z_read8(sys, (uint16_t)(addr + 1u));
    return (uint16_t)(lo | (hi << 8));
}

static inline void z_write16(md_system_t *sys, uint16_t addr, uint16_t val) {
    z_write8(sys, addr, (uint8_t)(val & 0xFFu));
    z_write8(sys, (uint16_t)(addr + 1u), (uint8_t)(val >> 8));
}

static inline uint8_t z_fetch8(md_system_t *sys) {
    return z_read8(sys, sys->audio.z80.pc++);
}

static inline uint16_t z_fetch16(md_system_t *sys) {
    uint16_t lo = z_fetch8(sys);
    uint16_t hi = z_fetch8(sys);
    return (uint16_t)(lo | (hi << 8));
}

static inline void z_push16(md_system_t *sys, uint16_t val) {
    sys->audio.z80.sp -= 2u;
    z_write16(sys, sys->audio.z80.sp, val);
}

static inline uint16_t z_pop16(md_system_t *sys) {
    uint16_t v = z_read16(sys, sys->audio.z80.sp);
    sys->audio.z80.sp += 2u;
    return v;
}

static inline uint16_t get_bc(const md_z80_t *z) { return (uint16_t)((z->b << 8) | z->c); }
static inline uint16_t get_de(const md_z80_t *z) { return (uint16_t)((z->d << 8) | z->e); }
static inline uint16_t get_hl(const md_z80_t *z) { return (uint16_t)((z->h << 8) | z->l); }
static inline uint16_t get_af(const md_z80_t *z) { return (uint16_t)((z->a << 8) | z->f); }
static inline void set_bc(md_z80_t *z, uint16_t v) { z->b = (uint8_t)(v >> 8); z->c = (uint8_t)v; }
static inline void set_de(md_z80_t *z, uint16_t v) { z->d = (uint8_t)(v >> 8); z->e = (uint8_t)v; }
static inline void set_hl(md_z80_t *z, uint16_t v) { z->h = (uint8_t)(v >> 8); z->l = (uint8_t)v; }
static inline void set_af(md_z80_t *z, uint16_t v) { z->a = (uint8_t)(v >> 8); z->f = (uint8_t)v; }

static uint16_t get_rp(const md_z80_t *z, int rp, int idx_mode) {
    switch (rp) {
        case 0: return get_bc(z);
        case 1: return get_de(z);
        case 2: return (idx_mode == 1) ? z->ix : (idx_mode == 2) ? z->iy : get_hl(z);
        default: return z->sp;
    }
}

static void set_rp(md_z80_t *z, int rp, uint16_t v, int idx_mode) {
    switch (rp) {
        case 0: set_bc(z, v); break;
        case 1: set_de(z, v); break;
        case 2:
            if (idx_mode == 1) z->ix = v;
            else if (idx_mode == 2) z->iy = v;
            else set_hl(z, v);
            break;
        default: z->sp = v; break;
    }
}

static uint8_t get_r8(md_system_t *sys, int r, int idx_mode, uint16_t idx_addr, bool allow_idx_hl) {
    md_z80_t *z = &sys->audio.z80;
    switch (r) {
        case 0: return z->b;
        case 1: return z->c;
        case 2: return z->d;
        case 3: return z->e;
        case 4:
            if (allow_idx_hl && idx_mode == 1) return (uint8_t)(z->ix >> 8);
            if (allow_idx_hl && idx_mode == 2) return (uint8_t)(z->iy >> 8);
            return z->h;
        case 5:
            if (allow_idx_hl && idx_mode == 1) return (uint8_t)(z->ix & 0xFFu);
            if (allow_idx_hl && idx_mode == 2) return (uint8_t)(z->iy & 0xFFu);
            return z->l;
        case 6: return z_read8(sys, idx_mode ? idx_addr : get_hl(z));
        default: return z->a;
    }
}

static void set_r8(md_system_t *sys, int r, uint8_t v, int idx_mode, uint16_t idx_addr, bool allow_idx_hl) {
    md_z80_t *z = &sys->audio.z80;
    switch (r) {
        case 0: z->b = v; break;
        case 1: z->c = v; break;
        case 2: z->d = v; break;
        case 3: z->e = v; break;
        case 4:
            if (allow_idx_hl && idx_mode == 1) z->ix = (uint16_t)((z->ix & 0x00FFu) | ((uint16_t)v << 8));
            else if (allow_idx_hl && idx_mode == 2) z->iy = (uint16_t)((z->iy & 0x00FFu) | ((uint16_t)v << 8));
            else z->h = v;
            break;
        case 5:
            if (allow_idx_hl && idx_mode == 1) z->ix = (uint16_t)((z->ix & 0xFF00u) | v);
            else if (allow_idx_hl && idx_mode == 2) z->iy = (uint16_t)((z->iy & 0xFF00u) | v);
            else z->l = v;
            break;
        case 6: z_write8(sys, idx_mode ? idx_addr : get_hl(z), v); break;
        default: z->a = v; break;
    }
}

static inline uint8_t szp_flags(uint8_t v) {
    return (v & ZF_S) | (v == 0 ? ZF_Z : 0u) | s_parity[v];
}

static uint8_t z_inc8(md_z80_t *z, uint8_t v) {
    uint8_t r = (uint8_t)(v + 1u);
    uint8_t f = z->f & ZF_C;
    if (r == 0) f |= ZF_Z;
    if (r & 0x80u) f |= ZF_S;
    if ((v & 0x0Fu) == 0x0Fu) f |= ZF_H;
    if (v == 0x7Fu) f |= ZF_PV;
    z->f = f;
    return r;
}

static uint8_t z_dec8(md_z80_t *z, uint8_t v) {
    uint8_t r = (uint8_t)(v - 1u);
    uint8_t f = (z->f & ZF_C) | ZF_N;
    if (r == 0) f |= ZF_Z;
    if (r & 0x80u) f |= ZF_S;
    if ((v & 0x0Fu) == 0x00u) f |= ZF_H;
    if (v == 0x80u) f |= ZF_PV;
    z->f = f;
    return r;
}

static void z_alu8(md_z80_t *z, int op, uint8_t v) {
    uint8_t a = z->a;
    uint8_t c = (z->f & ZF_C) ? 1u : 0u;
    switch (op) {
        case 0: case 1: { /* ADD / ADC */
            uint8_t ci = (op == 1) ? c : 0u;
            int sum = a + v + ci;
            uint8_t r = (uint8_t)sum;
            uint8_t f = (r & ZF_S) | (r == 0 ? ZF_Z : 0u);
            if (((a & 0xF) + (v & 0xF) + ci) > 0xF) f |= ZF_H;
            if (((~(a ^ v)) & (a ^ r)) & 0x80u) f |= ZF_PV;
            if (sum > 0xFF) f |= ZF_C;
            z->a = r; z->f = f;
            break;
        }
        case 2: case 3: case 7: { /* SUB / SBC / CP */
            uint8_t ci = (op == 3) ? c : 0u;
            int diff = a - v - ci;
            uint8_t r = (uint8_t)diff;
            uint8_t f = ZF_N | (r & ZF_S) | (r == 0 ? ZF_Z : 0u);
            if (((a & 0xF) - (v & 0xF) - ci) < 0) f |= ZF_H;
            if (((a ^ v) & (a ^ r)) & 0x80u) f |= ZF_PV;
            if (diff < 0) f |= ZF_C;
            if (op != 7) z->a = r;
            z->f = f;
            break;
        }
        case 4: z->a = a & v; z->f = szp_flags(z->a) | ZF_H; break;
        case 5: z->a = a ^ v; z->f = szp_flags(z->a); break;
        case 6: z->a = a | v; z->f = szp_flags(z->a); break;
    }
}

static bool z_cc(const md_z80_t *z, int cc) {
    switch (cc & 7) {
        case 0: return (z->f & ZF_Z) == 0;
        case 1: return (z->f & ZF_Z) != 0;
        case 2: return (z->f & ZF_C) == 0;
        case 3: return (z->f & ZF_C) != 0;
        case 4: return (z->f & ZF_PV) == 0;
        case 5: return (z->f & ZF_PV) != 0;
        case 6: return (z->f & ZF_S) == 0;
        default: return (z->f & ZF_S) != 0;
    }
}

static int exec_cb(md_system_t *sys, int idx_mode, uint16_t idx_addr) {
    md_z80_t *z = &sys->audio.z80;
    uint8_t op = z_fetch8(sys);
    int r = op & 7;
    int bit = (op >> 3) & 7;
    uint8_t v = idx_mode ? z_read8(sys, idx_addr) : get_r8(sys, r, 0, 0, false);
    uint8_t res = v;
    bool writeback = true;

    if (op < 0x40u) {
        uint8_t old_c = (z->f & ZF_C) ? 1u : 0u;
        uint8_t new_c = 0u;
        switch (bit) {
            case 0: new_c = v >> 7; res = (uint8_t)((v << 1) | new_c); break;             /* RLC */
            case 1: new_c = v & 1u; res = (uint8_t)((v >> 1) | (new_c << 7)); break;      /* RRC */
            case 2: new_c = v >> 7; res = (uint8_t)((v << 1) | old_c); break;             /* RL */
            case 3: new_c = v & 1u; res = (uint8_t)((v >> 1) | (old_c << 7)); break;      /* RR */
            case 4: new_c = v >> 7; res = (uint8_t)(v << 1); break;                       /* SLA */
            case 5: new_c = v & 1u; res = (uint8_t)((v >> 1) | (v & 0x80u)); break;       /* SRA */
            case 6: new_c = v >> 7; res = (uint8_t)((v << 1) | 1u); break;                /* SLL */
            case 7: new_c = v & 1u; res = (uint8_t)(v >> 1); break;                       /* SRL */
        }
        z->f = szp_flags(res) | (new_c ? ZF_C : 0u);
    } else if (op < 0x80u) {
        /* BIT b, r */
        uint8_t masked = v & (uint8_t)(1u << bit);
        z->f = (z->f & ZF_C) | ZF_H | (masked == 0 ? (ZF_Z | ZF_PV) : 0u) | (masked & ZF_S);
        writeback = false;
    } else if (op < 0xC0u) {
        /* RES b, r */
        res = (uint8_t)(v & ~(1u << bit));
    } else {
        /* SET b, r */
        res = (uint8_t)(v | (1u << bit));
    }

    if (writeback) {
        if (idx_mode) {
            z_write8(sys, idx_addr, res);
            if (r != 6) set_r8(sys, r, res, 0, 0, false);
        } else {
            set_r8(sys, r, res, 0, 0, false);
        }
    }
    return idx_mode ? 23 : (r == 6 ? 15 : 8);
}

static int exec_ed(md_system_t *sys) {
    md_z80_t *z = &sys->audio.z80;
    uint8_t op = z_fetch8(sys);
    switch (op) {
        case 0x42: case 0x52: case 0x62: case 0x72: { /* SBC HL, rp */
            uint16_t hl = get_hl(z);
            uint16_t v = get_rp(z, (op >> 4) & 3, 0);
            uint16_t ci = (z->f & ZF_C) ? 1u : 0u;
            int32_t diff = (int32_t)hl - (int32_t)v - (int32_t)ci;
            uint16_t r = (uint16_t)diff;
            uint8_t f = ZF_N | ((r >> 8) & ZF_S) | (r == 0 ? ZF_Z : 0u);
            if (((int32_t)(hl & 0x0FFFu) - (int32_t)(v & 0x0FFFu) - (int32_t)ci) < 0) f |= ZF_H;
            if (((hl ^ v) & (hl ^ r)) & 0x8000u) f |= ZF_PV;
            if (diff < 0) f |= ZF_C;
            set_hl(z, r); z->f = f;
            return 15;
        }
        case 0x4A: case 0x5A: case 0x6A: case 0x7A: { /* ADC HL, rp */
            uint16_t hl = get_hl(z);
            uint16_t v = get_rp(z, (op >> 4) & 3, 0);
            uint16_t ci = (z->f & ZF_C) ? 1u : 0u;
            uint32_t sum = (uint32_t)hl + (uint32_t)v + (uint32_t)ci;
            uint16_t r = (uint16_t)sum;
            uint8_t f = ((r >> 8) & ZF_S) | (r == 0 ? ZF_Z : 0u);
            if (((hl & 0x0FFFu) + (v & 0x0FFFu) + ci) > 0x0FFFu) f |= ZF_H;
            if (((~(hl ^ v)) & (hl ^ r)) & 0x8000u) f |= ZF_PV;
            if (sum > 0xFFFFu) f |= ZF_C;
            set_hl(z, r); z->f = f;
            return 15;
        }
        case 0x43: case 0x53: case 0x63: case 0x73: { /* LD (nn), rp */
            uint16_t a = z_fetch16(sys);
            z_write16(sys, a, get_rp(z, (op >> 4) & 3, 0));
            return 20;
        }
        case 0x4B: case 0x5B: case 0x6B: case 0x7B: { /* LD rp, (nn) */
            uint16_t a = z_fetch16(sys);
            set_rp(z, (op >> 4) & 3, z_read16(sys, a), 0);
            return 20;
        }
        case 0x44: case 0x4C: case 0x54: case 0x5C:
        case 0x64: case 0x6C: case 0x74: case 0x7C: { /* NEG */
            uint8_t a = z->a;
            z->a = 0;
            z_alu8(z, 2, a);
            return 8;
        }
        case 0x45: case 0x4D: case 0x55: case 0x5D:
        case 0x65: case 0x6D: case 0x75: case 0x7D: /* RETN / RETI */
            z->iff1 = z->iff2;
            z->pc = z_pop16(sys);
            return 14;
        case 0x46: case 0x66: z->im = 0; return 8;
        case 0x56: case 0x76: z->im = 1; return 8;
        case 0x5E: case 0x7E: z->im = 2; return 8;
        case 0x47: z->i = z->a; return 9;
        case 0x4F: z->r = z->a; return 9;
        case 0x57: z->a = z->i; z->f = (z->f & ZF_C) | (z->a & ZF_S) | (z->a == 0 ? ZF_Z : 0u) | (z->iff2 ? ZF_PV : 0u); return 9;
        case 0x5F: z->a = z->r; z->f = (z->f & ZF_C) | (z->a & ZF_S) | (z->a == 0 ? ZF_Z : 0u) | (z->iff2 ? ZF_PV : 0u); return 9;
        case 0x67: { /* RRD */
            uint16_t hl = get_hl(z);
            uint8_t m = z_read8(sys, hl);
            z_write8(sys, hl, (uint8_t)((m >> 4) | (z->a << 4)));
            z->a = (uint8_t)((z->a & 0xF0u) | (m & 0x0Fu));
            z->f = (z->f & ZF_C) | szp_flags(z->a);
            return 18;
        }
        case 0x6F: { /* RLD */
            uint16_t hl = get_hl(z);
            uint8_t m = z_read8(sys, hl);
            z_write8(sys, hl, (uint8_t)((m << 4) | (z->a & 0x0Fu)));
            z->a = (uint8_t)((z->a & 0xF0u) | (m >> 4));
            z->f = (z->f & ZF_C) | szp_flags(z->a);
            return 18;
        }
        case 0xA0: case 0xA8: case 0xB0: case 0xB8: { /* LDI / LDD / LDIR / LDDR */
            uint16_t hl = get_hl(z), de = get_de(z), bc = get_bc(z);
            int step = (op & 0x08u) ? -1 : 1;
            z_write8(sys, de, z_read8(sys, hl));
            hl = (uint16_t)(hl + step);
            de = (uint16_t)(de + step);
            bc--;
            set_hl(z, hl); set_de(z, de); set_bc(z, bc);
            z->f = (z->f & (ZF_S | ZF_Z | ZF_C)) | (bc != 0 ? ZF_PV : 0u);
            if ((op & 0x10u) && bc != 0) {
                z->pc -= 2u;
                return 21;
            }
            return 16;
        }
        case 0xA1: case 0xA9: case 0xB1: case 0xB9: { /* CPI / CPD / CPIR / CPDR */
            uint16_t hl = get_hl(z), bc = get_bc(z);
            int step = (op & 0x08u) ? -1 : 1;
            uint8_t v = z_read8(sys, hl);
            uint8_t r = (uint8_t)(z->a - v);
            hl = (uint16_t)(hl + step);
            bc--;
            set_hl(z, hl); set_bc(z, bc);
            uint8_t f = (z->f & ZF_C) | ZF_N | (r & ZF_S) | (r == 0 ? ZF_Z : 0u) | (bc != 0 ? ZF_PV : 0u);
            if ((z->a & 0xF) < (v & 0xF)) f |= ZF_H;
            z->f = f;
            if ((op & 0x10u) && bc != 0 && r != 0) {
                z->pc -= 2u;
                return 21;
            }
            return 16;
        }
        default:
            return 8;
    }
}

int md_z80_step(md_system_t *sys) {
    md_z80_t *z = &sys->audio.z80;

    if (z->irq_pending && z->iff1 && !z->ei_delay) {
        z->irq_pending = false;
        z->halted = false;
        z->iff1 = false;
        z->iff2 = false;
        z_push16(sys, z->pc);
        z->pc = 0x0038u; /* Mega Drive uses IM 1 */
        z->cycles += 13;
        return 13;
    }
    z->ei_delay = false;

    if (z->halted) {
        z->cycles += 4;
        return 4;
    }

    int idx_mode = 0;
    uint8_t op = z_fetch8(sys);
    while (op == 0xDDu || op == 0xFDu) {
        idx_mode = (op == 0xDDu) ? 1 : 2;
        op = z_fetch8(sys);
    }

    int cycles = 4;
    uint16_t idx_addr = 0;

    if (op == 0xCBu) {
        if (idx_mode) {
            int8_t d = (int8_t)z_fetch8(sys);
            idx_addr = (uint16_t)(((idx_mode == 1) ? z->ix : z->iy) + d);
        }
        cycles = exec_cb(sys, idx_mode, idx_addr);
        z->cycles += (uint64_t)cycles;
        return cycles;
    }
    if (op == 0xEDu) {
        cycles = exec_ed(sys);
        z->cycles += (uint64_t)cycles;
        return cycles;
    }

    /* Decode displacement for (IX+d)/(IY+d) when needed */
    bool uses_mem_hl = false;
    if (idx_mode) {
        int x = op >> 6, y = (op >> 3) & 7, zz = op & 7;
        if (x == 1 && (y == 6 || zz == 6) && op != 0x76u) uses_mem_hl = true;
        else if (x == 2 && zz == 6) uses_mem_hl = true;
        else if (x == 0 && (zz == 4 || zz == 5 || zz == 6) && y == 6) uses_mem_hl = true;
    }
    if (uses_mem_hl) {
        int8_t d = (int8_t)z_fetch8(sys);
        idx_addr = (uint16_t)(((idx_mode == 1) ? z->ix : z->iy) + d);
    }

    int x = op >> 6;
    int y = (op >> 3) & 7;
    int q = y & 1;
    int p = y >> 1;
    int zz = op & 7;

    if (x == 0) {
        switch (zz) {
            case 0:
                if (y == 0) { cycles = 4; } /* NOP */
                else if (y == 1) { /* EX AF, AF' */
                    uint8_t ta = z->a, tf = z->f;
                    z->a = z->a2; z->f = z->f2;
                    z->a2 = ta; z->f2 = tf;
                } else if (y == 2) { /* DJNZ */
                    int8_t d = (int8_t)z_fetch8(sys);
                    z->b--;
                    if (z->b != 0) { z->pc = (uint16_t)(z->pc + d); cycles = 13; }
                    else cycles = 8;
                } else if (y == 3) { /* JR d */
                    int8_t d = (int8_t)z_fetch8(sys);
                    z->pc = (uint16_t)(z->pc + d);
                    cycles = 12;
                } else { /* JR cc, d */
                    int8_t d = (int8_t)z_fetch8(sys);
                    if (z_cc(z, y - 4)) { z->pc = (uint16_t)(z->pc + d); cycles = 12; }
                    else cycles = 7;
                }
                break;
            case 1:
                if (q == 0) { /* LD rp, nn */
                    set_rp(z, p, z_fetch16(sys), idx_mode);
                    cycles = 10;
                } else { /* ADD HL/IX/IY, rp */
                    uint16_t hl = get_rp(z, 2, idx_mode);
                    uint16_t v = get_rp(z, p, idx_mode);
                    uint32_t sum = (uint32_t)hl + (uint32_t)v;
                    uint8_t f = z->f & (ZF_S | ZF_Z | ZF_PV);
                    if (((hl & 0x0FFFu) + (v & 0x0FFFu)) > 0x0FFFu) f |= ZF_H;
                    if (sum > 0xFFFFu) f |= ZF_C;
                    set_rp(z, 2, (uint16_t)sum, idx_mode);
                    z->f = f;
                    cycles = 11;
                }
                break;
            case 2:
                if (q == 0) {
                    if (p == 0) z_write8(sys, get_bc(z), z->a);
                    else if (p == 1) z_write8(sys, get_de(z), z->a);
                    else if (p == 2) z_write16(sys, z_fetch16(sys), get_rp(z, 2, idx_mode));
                    else z_write8(sys, z_fetch16(sys), z->a);
                } else {
                    if (p == 0) z->a = z_read8(sys, get_bc(z));
                    else if (p == 1) z->a = z_read8(sys, get_de(z));
                    else if (p == 2) set_rp(z, 2, z_read16(sys, z_fetch16(sys)), idx_mode);
                    else z->a = z_read8(sys, z_fetch16(sys));
                }
                cycles = 10;
                break;
            case 3:
                if (q == 0) set_rp(z, p, (uint16_t)(get_rp(z, p, idx_mode) + 1u), idx_mode);
                else set_rp(z, p, (uint16_t)(get_rp(z, p, idx_mode) - 1u), idx_mode);
                cycles = 6;
                break;
            case 4: {
                uint8_t v = z_inc8(z, get_r8(sys, y, idx_mode, idx_addr, true));
                set_r8(sys, y, v, idx_mode, idx_addr, true);
                cycles = (y == 6) ? 11 : 4;
                break;
            }
            case 5: {
                uint8_t v = z_dec8(z, get_r8(sys, y, idx_mode, idx_addr, true));
                set_r8(sys, y, v, idx_mode, idx_addr, true);
                cycles = (y == 6) ? 11 : 4;
                break;
            }
            case 6: {
                uint8_t imm = z_fetch8(sys);
                set_r8(sys, y, imm, idx_mode, idx_addr, true);
                cycles = (y == 6) ? 10 : 7;
                break;
            }
            case 7:
                switch (y) {
                    case 0: { uint8_t c = z->a >> 7; z->a = (uint8_t)((z->a << 1) | c); z->f = (z->f & (ZF_S | ZF_Z | ZF_PV)) | c; break; } /* RLCA */
                    case 1: { uint8_t c = z->a & 1u; z->a = (uint8_t)((z->a >> 1) | (c << 7)); z->f = (z->f & (ZF_S | ZF_Z | ZF_PV)) | c; break; } /* RRCA */
                    case 2: { uint8_t c = z->a >> 7; z->a = (uint8_t)((z->a << 1) | (z->f & ZF_C)); z->f = (z->f & (ZF_S | ZF_Z | ZF_PV)) | c; break; } /* RLA */
                    case 3: { uint8_t c = z->a & 1u; z->a = (uint8_t)((z->a >> 1) | ((z->f & ZF_C) << 7)); z->f = (z->f & (ZF_S | ZF_Z | ZF_PV)) | c; break; } /* RRA */
                    case 4: { /* DAA */
                        uint8_t a = z->a, corr = 0;
                        bool c = (z->f & ZF_C) != 0;
                        if ((z->f & ZF_H) || (a & 0xF) > 9) corr |= 0x06u;
                        if (c || a > 0x99u) { corr |= 0x60u; c = true; }
                        z->a = (z->f & ZF_N) ? (uint8_t)(a - corr) : (uint8_t)(a + corr);
                        z->f = (z->f & ZF_N) | szp_flags(z->a) | (c ? ZF_C : 0u);
                        break;
                    }
                    case 5: z->a = (uint8_t)(~z->a); z->f |= (ZF_H | ZF_N); break; /* CPL */
                    case 6: z->f = (z->f & (ZF_S | ZF_Z | ZF_PV)) | ZF_C; break;   /* SCF */
                    case 7: z->f = (z->f & (ZF_S | ZF_Z | ZF_PV)) | ((z->f & ZF_C) ? ZF_H : ZF_C); break; /* CCF */
                }
                cycles = 4;
                break;
        }
    } else if (x == 1) {
        if (op == 0x76u) {
            z->halted = true;
        } else {
            bool allow_hl = (y != 6 && zz != 6);
            uint8_t v = get_r8(sys, zz, idx_mode, idx_addr, allow_hl);
            set_r8(sys, y, v, idx_mode, idx_addr, allow_hl);
            cycles = (y == 6 || zz == 6) ? 7 : 4;
        }
    } else if (x == 2) {
        uint8_t v = get_r8(sys, zz, idx_mode, idx_addr, true);
        z_alu8(z, y, v);
        cycles = (zz == 6) ? 7 : 4;
    } else { /* x == 3 */
        switch (zz) {
            case 0: /* RET cc */
                if (z_cc(z, y)) { z->pc = z_pop16(sys); cycles = 11; }
                else cycles = 5;
                break;
            case 1:
                if (q == 0) { /* POP rp2 */
                    uint16_t v = z_pop16(sys);
                    if (p == 3) set_af(z, v);
                    else set_rp(z, p, v, idx_mode);
                    cycles = 10;
                } else {
                    if (p == 0) { z->pc = z_pop16(sys); cycles = 10; } /* RET */
                    else if (p == 1) { /* EXX */
                        uint8_t t;
                        t = z->b; z->b = z->b2; z->b2 = t;
                        t = z->c; z->c = z->c2; z->c2 = t;
                        t = z->d; z->d = z->d2; z->d2 = t;
                        t = z->e; z->e = z->e2; z->e2 = t;
                        t = z->h; z->h = z->h2; z->h2 = t;
                        t = z->l; z->l = z->l2; z->l2 = t;
                    } else if (p == 2) { z->pc = get_rp(z, 2, idx_mode); } /* JP (HL/IX/IY) */
                    else { z->sp = get_rp(z, 2, idx_mode); cycles = 6; }   /* LD SP, HL/IX/IY */
                }
                break;
            case 2: { /* JP cc, nn */
                uint16_t a = z_fetch16(sys);
                if (z_cc(z, y)) z->pc = a;
                cycles = 10;
                break;
            }
            case 3:
                if (y == 0) { z->pc = z_fetch16(sys); cycles = 10; } /* JP nn */
                else if (y == 2) { (void)z_fetch8(sys); cycles = 11; } /* OUT (n), A */
                else if (y == 3) { (void)z_fetch8(sys); z->a = 0xFFu; cycles = 11; } /* IN A, (n) */
                else if (y == 4) { /* EX (SP), HL/IX/IY */
                    uint16_t v = z_read16(sys, z->sp);
                    z_write16(sys, z->sp, get_rp(z, 2, idx_mode));
                    set_rp(z, 2, v, idx_mode);
                    cycles = 19;
                } else if (y == 5) { /* EX DE, HL */
                    uint16_t de = get_de(z);
                    set_de(z, get_hl(z));
                    set_hl(z, de);
                } else if (y == 6) { z->iff1 = z->iff2 = false; } /* DI */
                else if (y == 7) { z->iff1 = z->iff2 = true; z->ei_delay = true; } /* EI */
                break;
            case 4: { /* CALL cc, nn */
                uint16_t a = z_fetch16(sys);
                if (z_cc(z, y)) { z_push16(sys, z->pc); z->pc = a; cycles = 17; }
                else cycles = 10;
                break;
            }
            case 5:
                if (q == 0) { /* PUSH rp2 */
                    uint16_t v = (p == 3) ? get_af(z) : get_rp(z, p, idx_mode);
                    z_push16(sys, v);
                    cycles = 11;
                } else if (p == 0) { /* CALL nn */
                    uint16_t a = z_fetch16(sys);
                    z_push16(sys, z->pc);
                    z->pc = a;
                    cycles = 17;
                }
                break;
            case 6: { /* ALU A, n */
                z_alu8(z, y, z_fetch8(sys));
                cycles = 7;
                break;
            }
            case 7: /* RST y*8 */
                z_push16(sys, z->pc);
                z->pc = (uint16_t)(y * 8);
                cycles = 11;
                break;
        }
    }

    z->cycles += (uint64_t)cycles;
    return cycles;
}
