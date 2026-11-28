#include "alien_storm.h"
#include "alien_storm_funcs.h"

#include <stdio.h>
#include <string.h>

/*
 * Complete Motorola 68000 C11 execution engine for Alien Storm (Mega Drive).
 * Supports all 68000 instructions used by the ROM and dispatches to
 * hand-decompiled C11 subsystem functions when enabled.
 */

static inline uint32_t mask_sz(int sz) {
    return (sz == 0) ? 0xFFu : (sz == 1) ? 0xFFFFu : 0xFFFFFFFFu;
}

static inline uint32_t msb_sz(int sz) {
    return (sz == 0) ? 0x80u : (sz == 1) ? 0x8000u : 0x80000000u;
}

static inline int32_t sext_sz(uint32_t v, int sz) {
    if (sz == 0) return (int32_t)(int8_t)(v & 0xFFu);
    if (sz == 1) return (int32_t)(int16_t)(v & 0xFFFFu);
    return (int32_t)v;
}

static inline int byte_size(int sz) {
    return (sz == 0) ? 1 : (sz == 1) ? 2 : 4;
}

static inline uint16_t fetch16(md_system_t *sys) {
    uint16_t v = md_read16(sys, sys->cpu.pc);
    sys->cpu.pc += 2u;
    return v;
}

static inline uint32_t fetch32(md_system_t *sys) {
    uint32_t v = md_read32(sys, sys->cpu.pc);
    sys->cpu.pc += 4u;
    return v;
}

void md_cpu_push16(md_system_t *sys, uint16_t val) {
    sys->cpu.a[7] -= 2u;
    md_write16(sys, sys->cpu.a[7], val);
}

void md_cpu_push32(md_system_t *sys, uint32_t val) {
    sys->cpu.a[7] -= 4u;
    md_write32(sys, sys->cpu.a[7], val);
}

uint16_t md_cpu_pop16(md_system_t *sys) {
    uint16_t v = md_read16(sys, sys->cpu.a[7]);
    sys->cpu.a[7] += 2u;
    return v;
}

uint32_t md_cpu_pop32(md_system_t *sys) {
    uint32_t v = md_read32(sys, sys->cpu.a[7]);
    sys->cpu.a[7] += 4u;
    return v;
}

void md_cpu_set_sr(md_system_t *sys, uint16_t new_sr) {
    bool old_s = (sys->cpu.sr & M68K_SR_S) != 0;
    bool new_s = (new_sr & M68K_SR_S) != 0;
    if (old_s != new_s) {
        if (old_s) {
            sys->cpu.ssp = sys->cpu.a[7];
            sys->cpu.a[7] = sys->cpu.usp;
        } else {
            sys->cpu.usp = sys->cpu.a[7];
            sys->cpu.a[7] = sys->cpu.ssp;
        }
    }
    sys->cpu.sr = new_sr & 0xA71Fu;
}

void md_cpu_reset(md_system_t *sys) {
    memset(&sys->cpu, 0, sizeof(sys->cpu));
    sys->cpu.sr = M68K_SR_S | 0x0700u; /* Supervisor, IPL=7 */
    sys->cpu.a[7] = md_read32(sys, 0x000000u);
    sys->cpu.ssp = sys->cpu.a[7];
    sys->cpu.pc = md_read32(sys, 0x000004u);
}

static inline void set_nz(md_cpu_t *cpu, uint32_t res, int sz) {
    uint32_t m = mask_sz(sz);
    res &= m;
    cpu->sr &= ~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
    if (res == 0u) cpu->sr |= M68K_SR_Z;
    if (res & msb_sz(sz)) cpu->sr |= M68K_SR_N;
}

static inline bool eval_cc(const md_cpu_t *cpu, int cc) {
    bool C = (cpu->sr & M68K_SR_C) != 0;
    bool V = (cpu->sr & M68K_SR_V) != 0;
    bool Z = (cpu->sr & M68K_SR_Z) != 0;
    bool N = (cpu->sr & M68K_SR_N) != 0;
    switch (cc & 15) {
        case 0x0: return true;              /* T */
        case 0x1: return false;             /* F */
        case 0x2: return !C && !Z;          /* HI */
        case 0x3: return C || Z;            /* LS */
        case 0x4: return !C;                /* CC / HS */
        case 0x5: return C;                 /* CS / LO */
        case 0x6: return !Z;                /* NE */
        case 0x7: return Z;                 /* EQ */
        case 0x8: return !V;                /* VC */
        case 0x9: return V;                 /* VS */
        case 0xA: return !N;                /* PL */
        case 0xB: return N;                 /* MI */
        case 0xC: return N == V;            /* GE */
        case 0xD: return N != V;            /* LT */
        case 0xE: return !Z && (N == V);    /* GT */
        case 0xF: return Z || (N != V);     /* LE */
    }
    return false;
}

static uint32_t mem_read_sz(md_system_t *sys, uint32_t addr, int sz) {
    if (sz == 0) return md_read8(sys, addr);
    if (sz == 1) return md_read16(sys, addr);
    return md_read32(sys, addr);
}

static void mem_write_sz(md_system_t *sys, uint32_t addr, int sz, uint32_t val) {
    if (sz == 0) md_write8(sys, addr, (uint8_t)val);
    else if (sz == 1) md_write16(sys, addr, (uint16_t)val);
    else md_write32(sys, addr, val);
}

static uint32_t calc_index_ext(md_system_t *sys, uint32_t base_pc_or_reg) {
    uint16_t ext = fetch16(sys);
    int8_t disp = (int8_t)(ext & 0xFFu);
    int reg = (ext >> 12) & 7;
    uint32_t idx = (ext & 0x8000u) ? sys->cpu.a[reg] : sys->cpu.d[reg];
    if ((ext & 0x0800u) == 0u) {
        idx = (uint32_t)(int32_t)(int16_t)(idx & 0xFFFFu);
    }
    return base_pc_or_reg + (uint32_t)(int32_t)disp + idx;
}

typedef struct {
    int mode;
    int reg;
    uint32_t addr;
    uint32_t imm;
    bool is_mem;
} ea_t;

static ea_t decode_ea(md_system_t *sys, int mode, int reg, int sz, bool pre_dec_post_inc) {
    ea_t ea = { mode, reg, 0, 0, false };
    int step = (sz == 0 && reg == 7) ? 2 : byte_size(sz);

    switch (mode) {
        case 0: /* Dn */
        case 1: /* An */
            break;
        case 2: /* (An) */
            ea.is_mem = true;
            ea.addr = sys->cpu.a[reg];
            break;
        case 3: /* (An)+ */
            ea.is_mem = true;
            ea.addr = sys->cpu.a[reg];
            if (pre_dec_post_inc) sys->cpu.a[reg] += (uint32_t)step;
            break;
        case 4: /* -(An) */
            ea.is_mem = true;
            if (pre_dec_post_inc) sys->cpu.a[reg] -= (uint32_t)step;
            ea.addr = sys->cpu.a[reg];
            break;
        case 5: { /* d16(An) */
            int16_t d16 = (int16_t)fetch16(sys);
            ea.is_mem = true;
            ea.addr = sys->cpu.a[reg] + (uint32_t)(int32_t)d16;
            break;
        }
        case 6: /* d8(An, Xn) */
            ea.is_mem = true;
            ea.addr = calc_index_ext(sys, sys->cpu.a[reg]);
            break;
        case 7:
            switch (reg) {
                case 0: { /* abs.w */
                    int16_t a16 = (int16_t)fetch16(sys);
                    ea.is_mem = true;
                    ea.addr = (uint32_t)(int32_t)a16;
                    break;
                }
                case 1: /* abs.l */
                    ea.is_mem = true;
                    ea.addr = fetch32(sys);
                    break;
                case 2: { /* d16(PC) */
                    uint32_t pc_base = sys->cpu.pc;
                    int16_t d16 = (int16_t)fetch16(sys);
                    ea.is_mem = true;
                    ea.addr = pc_base + (uint32_t)(int32_t)d16;
                    break;
                }
                case 3: { /* d8(PC, Xn) */
                    uint32_t pc_base = sys->cpu.pc;
                    ea.is_mem = true;
                    ea.addr = calc_index_ext(sys, pc_base);
                    break;
                }
                case 4: /* #imm */
                    if (sz == 0) ea.imm = fetch16(sys) & 0xFFu;
                    else if (sz == 1) ea.imm = fetch16(sys);
                    else ea.imm = fetch32(sys);
                    break;
            }
            break;
    }
    return ea;
}

static uint32_t ea_read(md_system_t *sys, const ea_t *ea, int sz) {
    if (ea->mode == 0) return sys->cpu.d[ea->reg] & mask_sz(sz);
    if (ea->mode == 1) return sys->cpu.a[ea->reg] & mask_sz(sz);
    if (ea->mode == 7 && ea->reg == 4) return ea->imm & mask_sz(sz);
    return mem_read_sz(sys, ea->addr, sz);
}

static void ea_write(md_system_t *sys, const ea_t *ea, int sz, uint32_t val) {
    uint32_t m = mask_sz(sz);
    if (ea->mode == 0) {
        sys->cpu.d[ea->reg] = (sys->cpu.d[ea->reg] & ~m) | (val & m);
    } else if (ea->mode == 1) {
        sys->cpu.a[ea->reg] = (sz == 1) ? (uint32_t)(int32_t)(int16_t)val : val;
    } else if (ea->is_mem) {
        mem_write_sz(sys, ea->addr, sz, val & m);
    }
}

static uint32_t do_add(md_cpu_t *cpu, uint32_t dst, uint32_t src, int sz, bool with_x, bool update_x) {
    uint32_t m = mask_sz(sz);
    uint32_t msb = msb_sz(sz);
    uint64_t x = (with_x && (cpu->sr & M68K_SR_X)) ? 1u : 0u;
    uint64_t d = dst & m;
    uint64_t s = src & m;
    uint64_t r = d + s + x;
    uint32_t res = (uint32_t)(r & m);

    bool carry = (r > m);
    bool ovf = (((~(d ^ s)) & (d ^ res)) & msb) != 0;

    if (with_x) {
        cpu->sr &= ~(M68K_SR_N | M68K_SR_V | M68K_SR_C | M68K_SR_X);
        if (res != 0u) cpu->sr &= ~M68K_SR_Z;
    } else {
        cpu->sr &= ~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
        if (res == 0u) cpu->sr |= M68K_SR_Z;
        if (update_x) cpu->sr &= ~M68K_SR_X;
    }
    if (res & msb) cpu->sr |= M68K_SR_N;
    if (ovf) cpu->sr |= M68K_SR_V;
    if (carry) {
        cpu->sr |= M68K_SR_C;
        if (update_x) cpu->sr |= M68K_SR_X;
    }
    return res;
}

static uint32_t do_sub(md_cpu_t *cpu, uint32_t dst, uint32_t src, int sz, bool with_x, bool update_x) {
    uint32_t m = mask_sz(sz);
    uint32_t msb = msb_sz(sz);
    uint64_t x = (with_x && (cpu->sr & M68K_SR_X)) ? 1u : 0u;
    uint64_t d = dst & m;
    uint64_t s = src & m;
    uint64_t r = d - s - x;
    uint32_t res = (uint32_t)(r & m);

    bool borrow = (d < s + x);
    bool ovf = (((d ^ s) & (d ^ res)) & msb) != 0;

    if (with_x) {
        cpu->sr &= ~(M68K_SR_N | M68K_SR_V | M68K_SR_C | M68K_SR_X);
        if (res != 0u) cpu->sr &= ~M68K_SR_Z;
    } else {
        cpu->sr &= ~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
        if (res == 0u) cpu->sr |= M68K_SR_Z;
        if (update_x) cpu->sr &= ~M68K_SR_X;
    }
    if (res & msb) cpu->sr |= M68K_SR_N;
    if (ovf) cpu->sr |= M68K_SR_V;
    if (borrow) {
        cpu->sr |= M68K_SR_C;
        if (update_x) cpu->sr |= M68K_SR_X;
    }
    return res;
}

static uint32_t do_shift(md_cpu_t *cpu, uint32_t val, int sz, int cnt, int dir, int type) {
    /* dir: 0=right, 1=left; type: 0=AS, 1=LS, 2=ROX, 3=RO */
    uint32_t m = mask_sz(sz);
    uint32_t msb = msb_sz(sz);
    val &= m;
    bool c = false;
    bool v = false;
    bool x = (cpu->sr & M68K_SR_X) != 0;

    if (cnt == 0) {
        c = (type == 2) ? x : false;
    } else {
        for (int i = 0; i < cnt; ++i) {
            if (dir == 1) { /* left */
                bool out = (val & msb) != 0;
                uint32_t prev_msb = val & msb;
                val = (val << 1) & m;
                if (type == 2) { if (x) val |= 1u; x = out; }
                else if (type == 3) { if (out) val |= 1u; }
                else { x = out; }
                if (type == 0 && ((val & msb) != prev_msb)) v = true;
                c = out;
            } else { /* right */
                bool out = (val & 1u) != 0;
                uint32_t sign = (type == 0) ? (val & msb) : 0u;
                val >>= 1;
                if (type == 0) { val |= sign; x = out; }
                else if (type == 1) { x = out; }
                else if (type == 2) { if (x) val |= msb; x = out; }
                else if (type == 3) { if (out) val |= msb; }
                c = out;
            }
        }
    }

    cpu->sr &= ~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
    if (type != 3 && cnt > 0) {
        cpu->sr &= ~M68K_SR_X;
        if (x) cpu->sr |= M68K_SR_X;
    }
    if (val == 0u) cpu->sr |= M68K_SR_Z;
    if (val & msb) cpu->sr |= M68K_SR_N;
    if (v) cpu->sr |= M68K_SR_V;
    if (c) cpu->sr |= M68K_SR_C;
    return val;
}

void md_cpu_trigger_irq(md_system_t *sys, int level) {
    int ipl = (sys->cpu.sr >> 8) & 7;
    if (level <= ipl && level != 7) {
        return;
    }
    uint16_t old_sr = sys->cpu.sr;
    uint32_t old_pc = sys->cpu.pc;
    sys->cpu.stopped = false;
    md_cpu_set_sr(sys, (uint16_t)((old_sr & ~M68K_SR_IPL_MASK) | M68K_SR_S | ((level & 7) << 8)));
    md_cpu_push32(sys, old_pc);
    md_cpu_push16(sys, old_sr);
    uint32_t vec_addr = (uint32_t)(24 + level) * 4u;
    sys->cpu.pc = md_read32(sys, vec_addr);
    if (level == 6) {
        sys->vblank_count++;
    }
}

static bool try_hand_decompiled_hook(md_system_t *sys, uint32_t pc) {
    if (!sys->use_hand_decompiled) {
        return false;
    }
    switch (pc) {
        case 0x000E4Cu: as_dma_trampoline_install(sys); sys->hand_calls++; return true;
        case 0x00159Cu: as_plc_clear(sys);              sys->hand_calls++; return true;
        case 0x001D28u: as_input_init(sys);             sys->hand_calls++; return true;
        case 0x001D38u: as_input_poll(sys);             sys->hand_calls++; return true;
        case 0x001F04u: as_z80_bus_release(sys);        sys->hand_calls++; return true;
        case 0x001F0Eu: as_z80_bus_request(sys);        sys->hand_calls++; return true;
        default: return false;
    }
}

int md_cpu_step(md_system_t *sys) {
    md_cpu_t *cpu = &sys->cpu;
    if (cpu->halted || cpu->stopped) {
        cpu->cycles += 4;
        return 4;
    }

    uint32_t pc0 = cpu->pc & 0x00FFFFFFu;
    if (try_hand_decompiled_hook(sys, pc0)) {
        cpu->pc = md_cpu_pop32(sys);
        cpu->cycles += 16;
        return 16;
    }
    if (sys->vdp.wide_enabled) {
        int wide_cycles = as_wide_patch(sys, pc0);
        if (wide_cycles > 0) {
            cpu->cycles += (uint64_t)wide_cycles;
            return wide_cycles;
        }
    }

    uint16_t op = fetch16(sys);
    int top = (op >> 12) & 0xF;
    int cycles = 8;

    switch (top) {
        case 0x0: { /* Bit ops, MOVEP, Immediate ops (ORI/ANDI/SUBI/ADDI/EORI/CMPI) */
            if ((op & 0x0138u) == 0x0108u) {
                /* MOVEP */
                int dreg = (op >> 9) & 7;
                int areg = op & 7;
                int16_t disp = (int16_t)fetch16(sys);
                uint32_t addr = cpu->a[areg] + (uint32_t)(int32_t)disp;
                int mode = (op >> 6) & 3;
                if (mode == 0) { /* mem->reg.w */
                    uint16_t v = (uint16_t)(((uint16_t)md_read8(sys, addr) << 8) | md_read8(sys, addr + 2u));
                    cpu->d[dreg] = (cpu->d[dreg] & 0xFFFF0000u) | v;
                } else if (mode == 1) { /* mem->reg.l */
                    uint32_t v = ((uint32_t)md_read8(sys, addr) << 24) | ((uint32_t)md_read8(sys, addr + 2u) << 16) |
                                 ((uint32_t)md_read8(sys, addr + 4u) << 8) | md_read8(sys, addr + 6u);
                    cpu->d[dreg] = v;
                } else if (mode == 2) { /* reg->mem.w */
                    md_write8(sys, addr, (uint8_t)(cpu->d[dreg] >> 8));
                    md_write8(sys, addr + 2u, (uint8_t)(cpu->d[dreg] & 0xFFu));
                } else { /* reg->mem.l */
                    md_write8(sys, addr, (uint8_t)(cpu->d[dreg] >> 24));
                    md_write8(sys, addr + 2u, (uint8_t)(cpu->d[dreg] >> 16));
                    md_write8(sys, addr + 4u, (uint8_t)(cpu->d[dreg] >> 8));
                    md_write8(sys, addr + 6u, (uint8_t)(cpu->d[dreg] & 0xFFu));
                }
                cycles = 16;
                break;
            }
            if ((op & 0x0100u) || ((op & 0x0F00u) == 0x0800u)) {
                /* Dynamic or static BTST / BCHG / BCLR / BSET */
                uint32_t bit = (op & 0x0100u) ? cpu->d[(op >> 9) & 7] : (fetch16(sys) & 0xFFu);
                int btype = (op >> 6) & 3;
                int emode = (op >> 3) & 7;
                int ereg = op & 7;
                int sz = (emode == 0) ? 2 : 0;
                uint32_t mod = (emode == 0) ? 31u : 7u;
                ea_t ea = decode_ea(sys, emode, ereg, sz, true);
                uint32_t val = ea_read(sys, &ea, sz);
                uint32_t bmask = 1u << (bit & mod);
                if (val & bmask) cpu->sr &= ~M68K_SR_Z;
                else cpu->sr |= M68K_SR_Z;
                if (btype == 1) ea_write(sys, &ea, sz, val ^ bmask);
                else if (btype == 2) ea_write(sys, &ea, sz, val & ~bmask);
                else if (btype == 3) ea_write(sys, &ea, sz, val | bmask);
                cycles = 8;
                break;
            }
            /* Immediate arithmetic/logic: ORI, ANDI, SUBI, ADDI, EORI, CMPI */
            int iop = (op >> 9) & 7;
            int sz = (op >> 6) & 3;
            if ((op & 0xFFu) == 0x3Cu && (iop == 0 || iop == 1 || iop == 5)) {
                uint16_t imm = fetch16(sys) & 0x1Fu;
                uint16_t ccr = cpu->sr & 0x1Fu;
                if (iop == 0) ccr |= imm;
                else if (iop == 1) ccr &= imm;
                else ccr ^= imm;
                cpu->sr = (cpu->sr & 0xFFE0u) | (ccr & 0x1Fu);
                break;
            }
            if ((op & 0xFFu) == 0x7Cu && (iop == 0 || iop == 1 || iop == 5)) {
                uint16_t imm = fetch16(sys);
                uint16_t nsr = cpu->sr;
                if (iop == 0) nsr |= imm;
                else if (iop == 1) nsr &= imm;
                else nsr ^= imm;
                md_cpu_set_sr(sys, nsr);
                break;
            }
            uint32_t imm = (sz == 2) ? fetch32(sys) : (fetch16(sys) & mask_sz(sz));
            ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
            uint32_t dst = ea_read(sys, &ea, sz);
            uint32_t res = dst;
            if (iop == 0) { res = dst | imm; set_nz(cpu, res, sz); ea_write(sys, &ea, sz, res); }
            else if (iop == 1) { res = dst & imm; set_nz(cpu, res, sz); ea_write(sys, &ea, sz, res); }
            else if (iop == 2) { res = do_sub(cpu, dst, imm, sz, false, true); ea_write(sys, &ea, sz, res); }
            else if (iop == 3) { res = do_add(cpu, dst, imm, sz, false, true); ea_write(sys, &ea, sz, res); }
            else if (iop == 5) { res = dst ^ imm; set_nz(cpu, res, sz); ea_write(sys, &ea, sz, res); }
            else if (iop == 6) { (void)do_sub(cpu, dst, imm, sz, false, false); }
            break;
        }

        case 0x1: case 0x2: case 0x3: { /* MOVE / MOVEA */
            int sz = (top == 1) ? 0 : (top == 3) ? 1 : 2;
            ea_t src_ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
            uint32_t val = ea_read(sys, &src_ea, sz);
            int dmode = (op >> 6) & 7;
            int dreg = (op >> 9) & 7;
            if (dmode == 1) { /* MOVEA */
                cpu->a[dreg] = (sz == 1) ? (uint32_t)(int32_t)(int16_t)val : val;
            } else {
                ea_t dst_ea = decode_ea(sys, dmode, dreg, sz, true);
                ea_write(sys, &dst_ea, sz, val);
                set_nz(cpu, val, sz);
            }
            cycles = 6;
            break;
        }

        case 0x4: { /* Misc group */
            if ((op & 0x01C0u) == 0x01C0u) { /* LEA */
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 2, false);
                cpu->a[(op >> 9) & 7] = ea.addr;
                break;
            }
            if ((op & 0x01C0u) == 0x0180u) { /* CHK */
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 1, true);
                int16_t bound = (int16_t)ea_read(sys, &ea, 1);
                int16_t d = (int16_t)(cpu->d[(op >> 9) & 7] & 0xFFFFu);
                if (d < 0) cpu->sr |= M68K_SR_N;
                else if (d > bound) cpu->sr &= ~M68K_SR_N;
                break;
            }
            if ((op & 0xFF00u) == 0x4000u) { /* NEGX / MOVE from SR */
                int sz = (op >> 6) & 3;
                if (sz == 3) {
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 1, true);
                    ea_write(sys, &ea, 1, cpu->sr);
                } else {
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                    uint32_t v = ea_read(sys, &ea, sz);
                    ea_write(sys, &ea, sz, do_sub(cpu, 0, v, sz, true, true));
                }
                break;
            }
            if ((op & 0xFF00u) == 0x4200u) { /* CLR */
                int sz = (op >> 6) & 3;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                ea_write(sys, &ea, sz, 0);
                cpu->sr = (cpu->sr & ~(M68K_SR_N | M68K_SR_V | M68K_SR_C)) | M68K_SR_Z;
                break;
            }
            if ((op & 0xFF00u) == 0x4400u) { /* NEG / MOVE to CCR */
                int sz = (op >> 6) & 3;
                if (sz == 3) {
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 1, true);
                    uint16_t v = (uint16_t)ea_read(sys, &ea, 1);
                    cpu->sr = (cpu->sr & 0xFFE0u) | (v & 0x1Fu);
                } else {
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                    uint32_t v = ea_read(sys, &ea, sz);
                    ea_write(sys, &ea, sz, do_sub(cpu, 0, v, sz, false, true));
                }
                break;
            }
            if ((op & 0xFF00u) == 0x4600u) { /* NOT / MOVE to SR */
                int sz = (op >> 6) & 3;
                if (sz == 3) {
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 1, true);
                    md_cpu_set_sr(sys, (uint16_t)ea_read(sys, &ea, 1));
                } else {
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                    uint32_t r = (~ea_read(sys, &ea, sz)) & mask_sz(sz);
                    ea_write(sys, &ea, sz, r);
                    set_nz(cpu, r, sz);
                }
                break;
            }
            if ((op & 0xFFC0u) == 0x4800u) { /* NBCD */
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 0, true);
                uint8_t v = (uint8_t)ea_read(sys, &ea, 0);
                int x = (cpu->sr & M68K_SR_X) ? 1 : 0;
                int lo = 0 - (v & 0xF) - x;
                int borrow = 0;
                if (lo < 0) { lo += 10; borrow = 1; }
                int hi = 0 - (v >> 4) - borrow;
                bool c = false;
                if (hi < 0) { hi += 10; c = true; }
                uint8_t res = (uint8_t)(((hi & 0xF) << 4) | (lo & 0xF));
                ea_write(sys, &ea, 0, res);
                if (res != 0) cpu->sr &= ~M68K_SR_Z;
                if (c) cpu->sr |= (M68K_SR_C | M68K_SR_X);
                else cpu->sr &= ~(M68K_SR_C | M68K_SR_X);
                break;
            }
            if ((op & 0xFFF8u) == 0x4840u) { /* SWAP */
                int r = op & 7;
                cpu->d[r] = (cpu->d[r] << 16) | (cpu->d[r] >> 16);
                set_nz(cpu, cpu->d[r], 2);
                break;
            }
            if ((op & 0xFFC0u) == 0x4840u) { /* PEA */
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 2, false);
                md_cpu_push32(sys, ea.addr);
                break;
            }
            if ((op & 0xFFB8u) == 0x4880u) { /* EXT.W / EXT.L */
                int r = op & 7;
                if (op & 0x40u) {
                    cpu->d[r] = (uint32_t)(int32_t)(int16_t)(cpu->d[r] & 0xFFFFu);
                    set_nz(cpu, cpu->d[r], 2);
                } else {
                    uint16_t v = (uint16_t)(int16_t)(int8_t)(cpu->d[r] & 0xFFu);
                    cpu->d[r] = (cpu->d[r] & 0xFFFF0000u) | v;
                    set_nz(cpu, v, 1);
                }
                break;
            }
            if ((op & 0xFB80u) == 0x4880u) { /* MOVEM */
                uint16_t mask = fetch16(sys);
                int dir = (op >> 10) & 1; /* 0=reg->mem, 1=mem->reg */
                int sz = (op & 0x40u) ? 2 : 1;
                int emode = (op >> 3) & 7;
                int ereg = op & 7;
                int step = byte_size(sz);
                if (dir == 0) { /* reg -> mem */
                    if (emode == 4) { /* -(An) reversed mask order */
                        uint32_t addr = cpu->a[ereg];
                        for (int i = 0; i < 16; ++i) {
                            if (mask & (1u << i)) {
                                int r = 15 - i;
                                uint32_t v = (r >= 8) ? cpu->a[r - 8] : cpu->d[r];
                                addr -= (uint32_t)step;
                                mem_write_sz(sys, addr, sz, v);
                            }
                        }
                        cpu->a[ereg] = addr;
                    } else {
                        ea_t ea = decode_ea(sys, emode, ereg, sz, false);
                        uint32_t addr = ea.addr;
                        for (int i = 0; i < 16; ++i) {
                            if (mask & (1u << i)) {
                                uint32_t v = (i >= 8) ? cpu->a[i - 8] : cpu->d[i];
                                mem_write_sz(sys, addr, sz, v);
                                addr += (uint32_t)step;
                            }
                        }
                    }
                } else { /* mem -> reg */
                    ea_t ea = decode_ea(sys, emode, ereg, sz, false);
                    uint32_t addr = ea.addr;
                    for (int i = 0; i < 16; ++i) {
                        if (mask & (1u << i)) {
                            uint32_t v = mem_read_sz(sys, addr, sz);
                            if (sz == 1) v = (uint32_t)(int32_t)(int16_t)v;
                            if (i >= 8) cpu->a[i - 8] = v;
                            else cpu->d[i] = v;
                            addr += (uint32_t)step;
                        }
                    }
                    if (emode == 3) cpu->a[ereg] = addr;
                }
                cycles = 24;
                break;
            }
            if ((op & 0xFF00u) == 0x4A00u) { /* TST / TAS */
                int sz = (op >> 6) & 3;
                if (sz == 3) {
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 0, true);
                    uint8_t v = (uint8_t)ea_read(sys, &ea, 0);
                    set_nz(cpu, v, 0);
                    ea_write(sys, &ea, 0, v | 0x80u);
                } else {
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                    uint32_t v = ea_read(sys, &ea, sz);
                    set_nz(cpu, v, sz);
                }
                break;
            }
            if ((op & 0xFFF0u) == 0x4E40u) { /* TRAP #n */
                int vec = 32 + (op & 15);
                uint16_t old_sr = cpu->sr;
                md_cpu_set_sr(sys, old_sr | M68K_SR_S);
                md_cpu_push32(sys, cpu->pc);
                md_cpu_push16(sys, old_sr);
                cpu->pc = md_read32(sys, (uint32_t)vec * 4u);
                break;
            }
            if ((op & 0xFFF8u) == 0x4E50u) { /* LINK */
                int r = op & 7;
                int16_t disp = (int16_t)fetch16(sys);
                md_cpu_push32(sys, cpu->a[r]);
                cpu->a[r] = cpu->a[7];
                cpu->a[7] += (uint32_t)(int32_t)disp;
                break;
            }
            if ((op & 0xFFF8u) == 0x4E58u) { /* UNLK */
                int r = op & 7;
                cpu->a[7] = cpu->a[r];
                cpu->a[r] = md_cpu_pop32(sys);
                break;
            }
            if ((op & 0xFFF8u) == 0x4E60u) { /* MOVE An, USP */
                cpu->usp = cpu->a[op & 7];
                break;
            }
            if ((op & 0xFFF8u) == 0x4E68u) { /* MOVE USP, An */
                cpu->a[op & 7] = cpu->usp;
                break;
            }
            if (op == 0x4E70u) { /* RESET */
                break;
            }
            if (op == 0x4E71u) { /* NOP */
                cycles = 4;
                break;
            }
            if (op == 0x4E72u) { /* STOP #imm */
                md_cpu_set_sr(sys, fetch16(sys));
                cpu->stopped = true;
                break;
            }
            if (op == 0x4E73u) { /* RTE */
                uint16_t nsr = md_cpu_pop16(sys);
                uint32_t npc = md_cpu_pop32(sys);
                md_cpu_set_sr(sys, nsr);
                cpu->pc = npc;
                cycles = 20;
                break;
            }
            if (op == 0x4E75u) { /* RTS */
                cpu->pc = md_cpu_pop32(sys);
                cycles = 16;
                break;
            }
            if (op == 0x4E76u) { /* TRAPV */
                break;
            }
            if (op == 0x4E77u) { /* RTR */
                uint16_t ccr = md_cpu_pop16(sys);
                cpu->sr = (cpu->sr & 0xFFE0u) | (ccr & 0x1Fu);
                cpu->pc = md_cpu_pop32(sys);
                break;
            }
            if ((op & 0xFFC0u) == 0x4E80u) { /* JSR */
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 2, false);
                md_cpu_push32(sys, cpu->pc);
                cpu->pc = ea.addr;
                cycles = 16;
                break;
            }
            if ((op & 0xFFC0u) == 0x4EC0u) { /* JMP */
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 2, false);
                cpu->pc = ea.addr;
                cycles = 8;
                break;
            }
            break;
        }

        case 0x5: { /* ADDQ / SUBQ / Scc / DBcc */
            int sz = (op >> 6) & 3;
            if (sz == 3) {
                int cc = (op >> 8) & 15;
                if (((op >> 3) & 7) == 1) { /* DBcc */
                    uint32_t pc_base = cpu->pc;
                    int16_t disp = (int16_t)fetch16(sys);
                    if (!eval_cc(cpu, cc)) {
                        int r = op & 7;
                        uint16_t cnt = (uint16_t)((cpu->d[r] & 0xFFFFu) - 1u);
                        cpu->d[r] = (cpu->d[r] & 0xFFFF0000u) | cnt;
                        if (cnt != 0xFFFFu) {
                            cpu->pc = pc_base + (uint32_t)(int32_t)disp;
                        }
                    }
                    cycles = 10;
                } else { /* Scc */
                    ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 0, true);
                    ea_write(sys, &ea, 0, eval_cc(cpu, cc) ? 0xFFu : 0x00u);
                }
            } else {
                uint32_t q = (op >> 9) & 7;
                if (q == 0u) q = 8u;
                int emode = (op >> 3) & 7;
                int ereg = op & 7;
                if (emode == 1) { /* ADDQ/SUBQ to An does not affect flags */
                    if (op & 0x0100u) cpu->a[ereg] -= q;
                    else cpu->a[ereg] += q;
                } else {
                    ea_t ea = decode_ea(sys, emode, ereg, sz, true);
                    uint32_t v = ea_read(sys, &ea, sz);
                    uint32_t r = (op & 0x0100u) ? do_sub(cpu, v, q, sz, false, true)
                                                : do_add(cpu, v, q, sz, false, true);
                    ea_write(sys, &ea, sz, r);
                }
            }
            break;
        }

        case 0x6: { /* BRA / BSR / Bcc */
            int cc = (op >> 8) & 15;
            uint32_t pc_base = cpu->pc;
            int32_t disp = (int8_t)(op & 0xFFu);
            if (disp == 0) disp = (int16_t)fetch16(sys);
            if (cc == 0) { /* BRA */
                cpu->pc = pc_base + (uint32_t)disp;
            } else if (cc == 1) { /* BSR */
                md_cpu_push32(sys, cpu->pc);
                cpu->pc = pc_base + (uint32_t)disp;
                cycles = 18;
            } else if (eval_cc(cpu, cc)) {
                cpu->pc = pc_base + (uint32_t)disp;
                cycles = 10;
            }
            break;
        }

        case 0x7: { /* MOVEQ */
            int r = (op >> 9) & 7;
            uint32_t v = (uint32_t)(int32_t)(int8_t)(op & 0xFFu);
            cpu->d[r] = v;
            set_nz(cpu, v, 2);
            cycles = 4;
            break;
        }

        case 0x8: { /* OR / DIVU / DIVS / SBCD */
            int reg = (op >> 9) & 7;
            int opmode = (op >> 6) & 7;
            if (opmode == 3 || opmode == 7) { /* DIVU / DIVS */
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 1, true);
                uint16_t div_u = (uint16_t)ea_read(sys, &ea, 1);
                if (div_u == 0u) {
                    break;
                }
                cpu->sr &= ~(M68K_SR_C | M68K_SR_V);
                if (opmode == 3) {
                    uint32_t num = cpu->d[reg];
                    uint32_t q = num / div_u;
                    uint32_t rem = num % div_u;
                    if (q > 0xFFFFu) {
                        cpu->sr |= M68K_SR_V;
                    } else {
                        cpu->d[reg] = (rem << 16) | (q & 0xFFFFu);
                        set_nz(cpu, q, 1);
                    }
                } else {
                    int32_t num = (int32_t)cpu->d[reg];
                    int16_t div_s = (int16_t)div_u;
                    int32_t q = num / div_s;
                    int32_t rem = num % div_s;
                    if (q < -32768 || q > 32767) {
                        cpu->sr |= M68K_SR_V;
                    } else {
                        cpu->d[reg] = (((uint32_t)(uint16_t)rem) << 16) | ((uint16_t)q);
                        set_nz(cpu, (uint32_t)q, 1);
                    }
                }
                cycles = 80;
            } else if ((op & 0x01F0u) == 0x0100u) { /* SBCD */
                int rx = reg, ry = op & 7;
                bool mem = (op & 8u) != 0;
                uint8_t s = mem ? md_read8(sys, --cpu->a[ry]) : (uint8_t)(cpu->d[ry] & 0xFFu);
                uint8_t d = mem ? md_read8(sys, --cpu->a[rx]) : (uint8_t)(cpu->d[rx] & 0xFFu);
                int x = (cpu->sr & M68K_SR_X) ? 1 : 0;
                int lo = (d & 0xF) - (s & 0xF) - x;
                int b = 0;
                if (lo < 0) { lo += 10; b = 1; }
                int hi = (d >> 4) - (s >> 4) - b;
                bool c = false;
                if (hi < 0) { hi += 10; c = true; }
                uint8_t res = (uint8_t)(((hi & 0xF) << 4) | (lo & 0xF));
                if (mem) md_write8(sys, cpu->a[rx], res);
                else cpu->d[rx] = (cpu->d[rx] & 0xFFFFFF00u) | res;
                if (res != 0) cpu->sr &= ~M68K_SR_Z;
                if (c) cpu->sr |= (M68K_SR_C | M68K_SR_X);
                else cpu->sr &= ~(M68K_SR_C | M68K_SR_X);
            } else { /* OR */
                int sz = opmode & 3;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                uint32_t v = ea_read(sys, &ea, sz);
                uint32_t res = (cpu->d[reg] | v) & mask_sz(sz);
                if (opmode < 4) cpu->d[reg] = (cpu->d[reg] & ~mask_sz(sz)) | res;
                else ea_write(sys, &ea, sz, res);
                set_nz(cpu, res, sz);
            }
            break;
        }

        case 0x9: case 0xD: { /* SUB / SUBA / SUBX and ADD / ADDA / ADDX */
            bool is_add = (top == 0xD);
            int reg = (op >> 9) & 7;
            int opmode = (op >> 6) & 7;
            if (opmode == 3 || opmode == 7) { /* ADDA / SUBA */
                int sz = (opmode == 3) ? 1 : 2;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                uint32_t v = (uint32_t)sext_sz(ea_read(sys, &ea, sz), sz);
                if (is_add) cpu->a[reg] += v;
                else cpu->a[reg] -= v;
            } else if ((op & 0x0130u) == 0x0100u && (opmode >= 4)) { /* ADDX / SUBX */
                int sz = opmode & 3;
                int ry = op & 7;
                int step = (sz == 0 && (ry == 7 || reg == 7)) ? 2 : byte_size(sz);
                if (op & 8u) {
                    cpu->a[ry] -= (uint32_t)step;
                    uint32_t s = mem_read_sz(sys, cpu->a[ry], sz);
                    cpu->a[reg] -= (uint32_t)step;
                    uint32_t d = mem_read_sz(sys, cpu->a[reg], sz);
                    uint32_t r = is_add ? do_add(cpu, d, s, sz, true, true) : do_sub(cpu, d, s, sz, true, true);
                    mem_write_sz(sys, cpu->a[reg], sz, r);
                } else {
                    uint32_t r = is_add ? do_add(cpu, cpu->d[reg], cpu->d[ry], sz, true, true)
                                        : do_sub(cpu, cpu->d[reg], cpu->d[ry], sz, true, true);
                    cpu->d[reg] = (cpu->d[reg] & ~mask_sz(sz)) | (r & mask_sz(sz));
                }
            } else { /* ADD / SUB */
                int sz = opmode & 3;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                uint32_t v = ea_read(sys, &ea, sz);
                if (opmode < 4) {
                    uint32_t r = is_add ? do_add(cpu, cpu->d[reg], v, sz, false, true)
                                        : do_sub(cpu, cpu->d[reg], v, sz, false, true);
                    cpu->d[reg] = (cpu->d[reg] & ~mask_sz(sz)) | (r & mask_sz(sz));
                } else {
                    uint32_t r = is_add ? do_add(cpu, v, cpu->d[reg], sz, false, true)
                                        : do_sub(cpu, v, cpu->d[reg], sz, false, true);
                    ea_write(sys, &ea, sz, r);
                }
            }
            break;
        }

        case 0xB: { /* CMP / CMPA / CMPM / EOR */
            int reg = (op >> 9) & 7;
            int opmode = (op >> 6) & 7;
            if (opmode == 3 || opmode == 7) { /* CMPA */
                int sz = (opmode == 3) ? 1 : 2;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                uint32_t v = (uint32_t)sext_sz(ea_read(sys, &ea, sz), sz);
                (void)do_sub(cpu, cpu->a[reg], v, 2, false, false);
            } else if (opmode < 3) { /* CMP */
                int sz = opmode;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                uint32_t v = ea_read(sys, &ea, sz);
                (void)do_sub(cpu, cpu->d[reg], v, sz, false, false);
            } else if (((op >> 3) & 7) == 1) { /* CMPM */
                int sz = opmode & 3;
                int ay = op & 7;
                int step = byte_size(sz);
                uint32_t s = mem_read_sz(sys, cpu->a[ay], sz); cpu->a[ay] += (uint32_t)step;
                uint32_t d = mem_read_sz(sys, cpu->a[reg], sz); cpu->a[reg] += (uint32_t)step;
                (void)do_sub(cpu, d, s, sz, false, false);
            } else { /* EOR */
                int sz = opmode & 3;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                uint32_t r = (ea_read(sys, &ea, sz) ^ cpu->d[reg]) & mask_sz(sz);
                ea_write(sys, &ea, sz, r);
                set_nz(cpu, r, sz);
            }
            break;
        }

        case 0xC: { /* AND / MULU / MULS / ABCD / EXG */
            int reg = (op >> 9) & 7;
            int opmode = (op >> 6) & 7;
            if (opmode == 3 || opmode == 7) { /* MULU / MULS */
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 1, true);
                uint16_t src = (uint16_t)ea_read(sys, &ea, 1);
                if (opmode == 3) {
                    cpu->d[reg] = (uint32_t)(cpu->d[reg] & 0xFFFFu) * (uint32_t)src;
                } else {
                    cpu->d[reg] = (uint32_t)((int32_t)(int16_t)(cpu->d[reg] & 0xFFFFu) * (int32_t)(int16_t)src);
                }
                set_nz(cpu, cpu->d[reg], 2);
                cycles = 54;
            } else if ((op & 0x01F0u) == 0x0100u) { /* ABCD */
                int rx = reg, ry = op & 7;
                bool mem = (op & 8u) != 0;
                uint8_t s = mem ? md_read8(sys, --cpu->a[ry]) : (uint8_t)(cpu->d[ry] & 0xFFu);
                uint8_t d = mem ? md_read8(sys, --cpu->a[rx]) : (uint8_t)(cpu->d[rx] & 0xFFu);
                int x = (cpu->sr & M68K_SR_X) ? 1 : 0;
                int lo = (d & 0xF) + (s & 0xF) + x;
                int c1 = 0;
                if (lo > 9) { lo -= 10; c1 = 1; }
                int hi = (d >> 4) + (s >> 4) + c1;
                bool c = false;
                if (hi > 9) { hi -= 10; c = true; }
                uint8_t res = (uint8_t)(((hi & 0xF) << 4) | (lo & 0xF));
                if (mem) md_write8(sys, cpu->a[rx], res);
                else cpu->d[rx] = (cpu->d[rx] & 0xFFFFFF00u) | res;
                if (res != 0) cpu->sr &= ~M68K_SR_Z;
                if (c) cpu->sr |= (M68K_SR_C | M68K_SR_X);
                else cpu->sr &= ~(M68K_SR_C | M68K_SR_X);
            } else if ((op & 0x0130u) == 0x0100u && opmode >= 5) { /* EXG */
                int ry = op & 7;
                int em = (op >> 3) & 0x1F;
                if (em == 0x08) { uint32_t t = cpu->d[reg]; cpu->d[reg] = cpu->d[ry]; cpu->d[ry] = t; }
                else if (em == 0x09) { uint32_t t = cpu->a[reg]; cpu->a[reg] = cpu->a[ry]; cpu->a[ry] = t; }
                else if (em == 0x11) { uint32_t t = cpu->d[reg]; cpu->d[reg] = cpu->a[ry]; cpu->a[ry] = t; }
            } else { /* AND */
                int sz = opmode & 3;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, sz, true);
                uint32_t v = ea_read(sys, &ea, sz);
                uint32_t res = (cpu->d[reg] & v) & mask_sz(sz);
                if (opmode < 4) cpu->d[reg] = (cpu->d[reg] & ~mask_sz(sz)) | res;
                else ea_write(sys, &ea, sz, res);
                set_nz(cpu, res, sz);
            }
            break;
        }

        case 0xE: { /* Shift / Rotate */
            int sz = (op >> 6) & 3;
            int dir = (op >> 8) & 1;
            if (sz == 3) { /* Memory shift by 1 */
                int type = (op >> 9) & 3;
                ea_t ea = decode_ea(sys, (op >> 3) & 7, op & 7, 1, true);
                uint32_t v = ea_read(sys, &ea, 1);
                ea_write(sys, &ea, 1, do_shift(cpu, v, 1, 1, dir, type));
            } else {
                int type = (op >> 3) & 3;
                int r = op & 7;
                int cnt = (op & 0x20u) ? (int)(cpu->d[(op >> 9) & 7] & 63u)
                                       : (((op >> 9) & 7) ? ((op >> 9) & 7) : 8);
                uint32_t rval = do_shift(cpu, cpu->d[r], sz, cnt, dir, type);
                cpu->d[r] = (cpu->d[r] & ~mask_sz(sz)) | (rval & mask_sz(sz));
            }
            break;
        }

        default: /* Line-A / Line-F unimplemented traps */
            break;
    }

    cpu->cycles += (uint64_t)cycles;
    return cycles;
}

void md_cpu_call_subroutine(md_system_t *sys, uint32_t target_addr) {
    /* Push sentinel return address and run until RTS returns to sentinel */
    const uint32_t sentinel = 0x00FFFE00u;
    uint32_t saved_pc = sys->cpu.pc;
    md_cpu_push32(sys, sentinel);
    sys->cpu.pc = target_addr;
    uint32_t guard = 0;
    while (sys->cpu.pc != sentinel && guard < 2000000u && !sys->cpu.halted) {
        md_cpu_step(sys);
        guard++;
    }
    sys->cpu.pc = saved_pc;
}

void md_system_run_frame(md_system_t *sys) {
    /* NTSC Mega Drive: 262 scanlines/frame, ~488 68k cycles & ~228 Z80 cycles per scanline */
    const int cycles_per_line = 488;
    const int z80_cycles_per_line = 228;
    sys->vdp.vblank_active = false;
    sys->vdp.vint_pending = false;

    if (sys->vdp.wide_enabled) {
        as_wide_frame_begin(sys);
    }
    for (int line = 0; line < 262; ++line) {
        sys->vdp.scanline = (uint16_t)line;
        if (line == MD_VDP_HEIGHT) {
            sys->vdp.vblank_active = true;
            sys->vdp.vint_pending = true;
            if (!sys->audio.z80_reset) {
                md_z80_irq(&sys->audio.z80);
            }
        }
        int ran = 0;
        while (ran < cycles_per_line) {
            /* Fire VInt once per frame as soon as CPU enables interrupts (IPL < 6) */
            if (sys->vdp.vint_pending && (sys->vdp.reg[1] & 0x20u)) {
                int ipl = (sys->cpu.sr >> 8) & 7;
                if (ipl < 6) {
                    sys->vdp.vint_pending = false;
                    md_cpu_trigger_irq(sys, 6);
                }
            }
            ran += md_cpu_step(sys);
        }
        if (!sys->audio.z80_reset && !sys->audio.z80_busreq) {
            int zran = 0;
            while (zran < z80_cycles_per_line) {
                zran += md_z80_step(sys);
            }
        }
        md_audio_ym_step_timers(&sys->audio, z80_cycles_per_line);
        md_audio_step_scanline(&sys->audio);
        if (line < MD_VDP_HEIGHT) {
            md_vdp_render_scanline(&sys->vdp, line);
        }
    }
    sys->vdp.frames_rendered++;
    sys->frame_count++;
}
