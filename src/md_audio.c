#include "alien_storm.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/*
 * Hardware-accurate fixed-point Yamaha YM2612 (OPN2) + SN76489 PSG synthesizer.
 * Clocks the YM2612 at its native 53,267.04 Hz rate (7670454 / 144) per scanline
 * so Z80 register writes, FM envelopes, and DAC drum samples are time-aligned.
 */

static const double s_ym_rate   = 7670454.0 / 144.0; /* 53267.0417 Hz */
static const double s_out_rate  = 44100.0;
static const double s_psg_clock = 3579545.0 / 32.0;

/* Yamaha OPN2 quarter-wave log-sin table (256 entries, 12-bit 4.8 fixed-point dB) */
static uint16_t s_log_sin[256];
/* Yamaha OPN2 exp table (256 entries -> 12-bit mantissa) */
static uint16_t s_exp_tab[256];
static bool     s_tables_init = false;

/* Yamaha OPN2 Detune table [DT 0..3][KeyCode 0..31] */
static const uint8_t s_dt_tab[4][32] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2,
      2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6, 7, 7, 7, 7 },
    { 1, 1, 1, 1, 2, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5,
      5, 6, 6, 7, 8, 8, 9,10,11,12,13,14,16,16,16,16 },
    { 2, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6, 7,
      8, 8, 9,10,11,12,13,14,16,17,19,20,22,22,22,22 }
};

/* Yamaha OPN2 F-Number top 4 bits -> Key Code low 2 bits */
static const uint8_t s_fnum_kc[16] = {
    0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 3, 3, 3, 3, 3, 3
};

/* Yamaha OPN2 Envelope Generator increment pattern [row 0..15][cycle 0..7] */
static const uint8_t s_eg_inc[16][8] = {
    { 0, 0, 0, 0, 0, 0, 0, 0 }, /* 0: rate 0..3 (stopped) */
    { 0, 1, 0, 1, 0, 1, 0, 1 }, /* 1: 4/8 */
    { 0, 1, 0, 1, 1, 1, 0, 1 }, /* 2: 5/8 */
    { 0, 1, 1, 1, 0, 1, 1, 1 }, /* 3: 6/8 */
    { 0, 1, 1, 1, 1, 1, 1, 1 }, /* 4: 7/8 */
    { 1, 1, 1, 1, 1, 1, 1, 1 }, /* 5: 8/8 (rate 48) */
    { 1, 1, 1, 2, 1, 1, 1, 2 }, /* 6: 10/8 */
    { 1, 2, 1, 2, 1, 2, 1, 2 }, /* 7: 12/8 */
    { 1, 2, 2, 2, 1, 2, 2, 2 }, /* 8: 14/8 */
    { 2, 2, 2, 2, 2, 2, 2, 2 }, /* 9: 16/8 */
    { 2, 2, 2, 4, 2, 2, 2, 4 }, /* 10: 20/8 */
    { 2, 4, 2, 4, 2, 4, 2, 4 }, /* 11: 24/8 */
    { 2, 4, 4, 4, 2, 4, 4, 4 }, /* 12: 28/8 */
    { 4, 4, 4, 4, 4, 4, 4, 4 }, /* 13: 32/8 */
    { 4, 4, 4, 8, 4, 4, 4, 8 }, /* 14: 40/8 */
    { 8, 8, 8, 8, 8, 8, 8, 8 }, /* 15: 64/8 (max) */
};

/* Map YM2612 operator register slot (0,1,2,3 -> OP1, OP3, OP2, OP4) */
static const int s_op_map[4] = { 0, 2, 1, 3 };

static void init_ym_tables(void) {
    if (s_tables_init) return;
    for (int i = 0; i < 256; ++i) {
        double s = sin(((double)i + 0.5) * (M_PI * 0.5) / 256.0);
        double att = -log2(s) * 256.0;
        s_log_sin[i] = (uint16_t)(att + 0.5);

        double p = pow(2.0, -((double)(i + 1)) / 256.0) * 2048.0;
        s_exp_tab[i] = (uint16_t)(p + 0.5);
    }
    s_tables_init = true;
}

void md_audio_reset(md_audio_t *audio) {
    init_ym_tables();
    memset(audio, 0, sizeof(*audio));
    md_z80_reset(&audio->z80);
    audio->z80_reset = true;
    audio->psg_lfsr = 0x8000u;
    audio->dac_sample = 0x80u;
    for (int i = 0; i < 4; ++i) {
        audio->psg_vol[i] = 0x0Fu; /* silent */
        audio->psg_tone[i] = 1u;
    }
    for (int ch = 0; ch < 6; ++ch) {
        audio->ym_ch[ch].pan_l = true;
        audio->ym_ch[ch].pan_r = true;
        for (int op = 0; op < 4; ++op) {
            audio->ym_ch[ch].op[op].tl = 127u;
            audio->ym_ch[ch].op[op].eg_att = 1023u;
            audio->ym_ch[ch].op[op].eg_state = 0;
        }
    }
}

void md_audio_z80_tick(md_audio_t *audio) {
    (void)audio;
}

void md_audio_psg_write(md_audio_t *audio, uint8_t val) {
    audio->psg_write_count++;
    if (val & 0x80u) {
        audio->psg_latch = val;
        int ch = (val >> 5) & 3;
        if (val & 0x10u) {
            audio->psg_vol[ch] = val & 0x0Fu;
        } else if (ch == 3) {
            audio->psg_noise_ctrl = val & 0x07u;
            audio->psg_lfsr = 0x8000u;
        } else {
            audio->psg_tone[ch] = (uint16_t)((audio->psg_tone[ch] & 0x3F0u) | (val & 0x0Fu));
        }
    } else {
        int ch = (audio->psg_latch >> 5) & 3;
        if (audio->psg_latch & 0x10u) {
            audio->psg_vol[ch] = val & 0x0Fu;
        } else if (ch == 3) {
            audio->psg_noise_ctrl = val & 0x07u;
            audio->psg_lfsr = 0x8000u;
        } else {
            audio->psg_tone[ch] = (uint16_t)((audio->psg_tone[ch] & 0x00Fu) | ((uint16_t)(val & 0x3Fu) << 4));
        }
    }
}

static inline uint8_t calc_eff_rate(uint8_t base_rate, uint8_t ksr, uint8_t kc) {
    if (base_rate == 0u) return 0u;
    uint32_t r = (uint32_t)base_rate * 2u + (uint32_t)(kc >> (3u - (ksr & 3u)));
    return (r > 63u) ? 63u : (uint8_t)r;
}

void md_audio_ym_write(md_audio_t *audio, uint32_t addr, uint8_t val) {
    int port = (addr & 2u) ? 1 : 0;
    if ((addr & 1u) == 0u) {
        audio->ym_addr[port] = val;
        return;
    }

    audio->ym_write_count++;
    uint8_t reg = audio->ym_addr[port];
    audio->ym_regs[port][reg] = val;

    if (port == 0) {
        if (reg == 0x24u) {
            audio->ym_timer_a_latch = (uint16_t)((audio->ym_timer_a_latch & 0x0003u) | ((uint16_t)val << 2));
            return;
        }
        if (reg == 0x25u) {
            audio->ym_timer_a_latch = (uint16_t)((audio->ym_timer_a_latch & 0x03FCu) | (val & 0x03u));
            return;
        }
        if (reg == 0x26u) {
            audio->ym_timer_b_latch = val;
            return;
        }
        if (reg == 0x27u) {
            bool prev_a = (audio->ym_timer_ctrl & 0x01u) != 0;
            bool prev_b = (audio->ym_timer_ctrl & 0x02u) != 0;
            if (val & 0x10u) audio->ym_status &= ~0x01u;
            if (val & 0x20u) audio->ym_status &= ~0x02u;
            if ((val & 0x01u) && !prev_a) {
                audio->ym_timer_a_cnt = (double)(1024u - (audio->ym_timer_a_latch & 0x3FFu)) * 67.15;
            }
            if ((val & 0x02u) && !prev_b) {
                audio->ym_timer_b_cnt = (double)(256u - audio->ym_timer_b_latch) * 1074.4;
            }
            audio->ym_timer_ctrl = val;
            return;
        }
        if (reg == 0x2Au) {
            audio->dac_sample = val;
            audio->dac_wr++;
            return;
        }
        if (reg == 0x2Bu) {
            audio->dac_enable = (val & 0x80u) != 0;
            return;
        }
        if (reg == 0x28u) {
            int ch_raw = val & 7;
            int ch = (ch_raw >= 4) ? (ch_raw - 1) : ch_raw;
            if (ch < 6) {
                ym_ch_t *c = &audio->ym_ch[ch];
                for (int op = 0; op < 4; ++op) {
                    bool key_on = (val & (0x10u << op)) != 0;
                    ym_op_t *o = &c->op[op];
                    if (key_on) {
                        if (o->eg_state == 0 || o->eg_state == 4) {
                            o->phase = 0u;
                            uint8_t eff_ar = calc_eff_rate(o->ar, o->ksr, c->kc);
                            if (eff_ar >= 62u) {
                                o->eg_att = 0u;
                                o->eg_state = 2; /* Instant attack -> Decay 1 */
                            } else {
                                o->eg_state = 1; /* Attack */
                            }
                        }
                    } else {
                        if (o->eg_state != 0) {
                            o->eg_state = 4; /* Release */
                        }
                    }
                }
            }
            return;
        }
    }

    int ch_low = reg & 3;
    if (ch_low == 3) return;
    int ch = port * 3 + ch_low;

    if (reg >= 0x30u && reg < 0xA0u) {
        int op = s_op_map[(reg >> 2) & 3];
        ym_op_t *o = &audio->ym_ch[ch].op[op];
        switch (reg & 0xF0u) {
            case 0x30u: o->dt  = (val >> 4) & 7u; o->mul = val & 15u; break;
            case 0x40u: o->tl  = val & 0x7Fu; break;
            case 0x50u: o->ksr = (val >> 6) & 3u; o->ar = val & 0x1Fu; break;
            case 0x60u: o->am  = (val >> 7) & 1u; o->d1r = val & 0x1Fu; break;
            case 0x70u: o->d2r = val & 0x1Fu; break;
            case 0x80u: o->sl  = (val >> 4) & 0x0Fu; o->rr = val & 0x0Fu; break;
            default: break;
        }
    } else if (reg >= 0xA4u && reg <= 0xA6u) {
        audio->ym_ch[ch].fnum_hi_latch = val;
    } else if (reg >= 0xA0u && reg <= 0xA2u) {
        uint8_t hi = audio->ym_ch[ch].fnum_hi_latch;
        uint16_t fnum = (uint16_t)(((uint16_t)(hi & 7u) << 8) | val);
        uint8_t block = (hi >> 3) & 7u;
        audio->ym_ch[ch].fnum = fnum;
        audio->ym_ch[ch].block = block;
        audio->ym_ch[ch].kc = (uint8_t)((block << 2) | s_fnum_kc[(fnum >> 7) & 15u]);
    } else if (reg >= 0xB0u && reg <= 0xB2u) {
        audio->ym_ch[ch].alg = val & 7u;
        audio->ym_ch[ch].fb = (val >> 3) & 7u;
    } else if (reg >= 0xB4u && reg <= 0xB6u) {
        audio->ym_ch[ch].pan_l = (val & 0x80u) != 0;
        audio->ym_ch[ch].pan_r = (val & 0x40u) != 0;
    }
}

uint8_t md_audio_ym_read(const md_audio_t *audio, uint32_t addr) {
    (void)addr;
    return audio->ym_status;
}

void md_audio_ym_step_timers(md_audio_t *audio, int z80_cycles) {
    if (audio->ym_timer_ctrl & 0x01u) {
        audio->ym_timer_a_cnt -= (double)z80_cycles;
        if (audio->ym_timer_a_cnt <= 0.0) {
            double period = (double)(1024u - (audio->ym_timer_a_latch & 0x3FFu)) * 67.15;
            if (period < 67.15) period = 67.15;
            audio->ym_timer_a_cnt += period;
            if (audio->ym_timer_ctrl & 0x04u) {
                audio->ym_status |= 0x01u;
            }
        }
    }
    if (audio->ym_timer_ctrl & 0x02u) {
        audio->ym_timer_b_cnt -= (double)z80_cycles;
        if (audio->ym_timer_b_cnt <= 0.0) {
            double period = (double)(256u - audio->ym_timer_b_latch) * 1074.4;
            if (period < 1074.4) period = 1074.4;
            audio->ym_timer_b_cnt += period;
            if (audio->ym_timer_ctrl & 0x08u) {
                audio->ym_status |= 0x02u;
            }
        }
    }
}

static inline uint8_t eg_get_inc(uint8_t rate, uint32_t eg_cnt) {
    if (rate < 4u) return 0u;
    if (rate >= 60u) return 8u;
    int shift = (rate < 48u) ? (11 - ((rate - 4) >> 2)) : 0;
    if (shift > 0 && (eg_cnt & ((1u << shift) - 1u)) != 0u) {
        return 0u;
    }
    int row;
    if (rate < 48u) {
        row = 1 + (rate & 3);
    } else {
        row = 5 + (rate - 48);
        if (row > 15) row = 15;
    }
    return s_eg_inc[row][(eg_cnt >> shift) & 7u];
}

static void ym_clock_eg(md_audio_t *audio) {
    audio->ym_eg_cnt++;
    for (int c = 0; c < 6; ++c) {
        ym_ch_t *ch = &audio->ym_ch[c];
        for (int op = 0; op < 4; ++op) {
            ym_op_t *o = &ch->op[op];
            if (o->eg_state == 0) continue;

            if (o->eg_state == 1) { /* Attack */
                uint8_t rate = calc_eff_rate(o->ar, o->ksr, ch->kc);
                uint8_t inc = eg_get_inc(rate, audio->ym_eg_cnt);
                if (inc > 0u) {
                    int32_t next = (int32_t)o->eg_att + (((~((int32_t)o->eg_att)) * (int32_t)inc) >> 4);
                    if (next <= 0) {
                        o->eg_att = 0u;
                        o->eg_state = 2;
                    } else {
                        o->eg_att = (uint16_t)next;
                    }
                }
            } else if (o->eg_state == 2) { /* Decay 1 -> Sustain Level */
                uint16_t sl_att = (o->sl == 15u) ? 992u : (uint16_t)(o->sl << 5);
                if (o->eg_att >= sl_att) {
                    o->eg_state = 3;
                } else {
                    uint8_t rate = calc_eff_rate(o->d1r, o->ksr, ch->kc);
                    uint8_t inc = eg_get_inc(rate, audio->ym_eg_cnt);
                    uint32_t next = (uint32_t)o->eg_att + inc;
                    if (next >= 1023u) { o->eg_att = 1023u; o->eg_state = 0; }
                    else { o->eg_att = (uint16_t)next; }
                    if (o->eg_att >= sl_att && o->eg_state == 2) o->eg_state = 3;
                }
            } else if (o->eg_state == 3) { /* Decay 2 (Sustain) */
                uint8_t rate = calc_eff_rate(o->d2r, o->ksr, ch->kc);
                uint8_t inc = eg_get_inc(rate, audio->ym_eg_cnt);
                uint32_t next = (uint32_t)o->eg_att + inc;
                if (next >= 1023u) { o->eg_att = 1023u; o->eg_state = 0; }
                else { o->eg_att = (uint16_t)next; }
            } else if (o->eg_state == 4) { /* Release */
                uint8_t base_rr = (uint8_t)(o->rr * 2u + 1u);
                uint8_t rate = calc_eff_rate(base_rr, o->ksr, ch->kc);
                uint8_t inc = eg_get_inc(rate, audio->ym_eg_cnt);
                uint32_t next = (uint32_t)o->eg_att + inc;
                if (next >= 1023u) { o->eg_att = 1023u; o->eg_state = 0; }
                else { o->eg_att = (uint16_t)next; }
            }
        }
    }
}

static inline int32_t ym_eval_op(const ym_ch_t *ch, ym_op_t *o, int32_t phase_mod) {
    /* Advance 20-bit phase generator */
    uint32_t base_inc = ((uint32_t)ch->fnum << ch->block) >> 1;
    int32_t dt_val = (int32_t)s_dt_tab[o->dt & 3u][ch->kc & 31u];
    if (o->dt & 4u) dt_val = -dt_val;
    int32_t detuned = (int32_t)base_inc + dt_val;
    uint32_t inc = (uint32_t)(detuned & 0x1FFFF);
    if (o->mul == 0u) inc >>= 1;
    else inc *= o->mul;
    o->phase = (o->phase + inc) & 0xFFFFFu;

    /* Total 10-bit attenuation = eg_att + (TL << 3) */
    uint32_t total_att = (uint32_t)o->eg_att + ((uint32_t)o->tl << 3);
    if (total_att >= 1023u) {
        return 0;
    }

    /* 10-bit phase lookup into quarter-wave log-sin table */
    uint32_t p10 = ((o->phase >> 10) + (uint32_t)phase_mod) & 0x3FFu;
    bool neg = (p10 & 0x200u) != 0;
    uint32_t idx = (p10 & 0x100u) ? (0xFFu - (p10 & 0xFFu)) : (p10 & 0xFFu);

    uint32_t env_log = (uint32_t)s_log_sin[idx] + (total_att << 2);
    uint32_t shift = env_log >> 8;
    if (shift >= 13u) {
        return 0;
    }
    int32_t out = (int32_t)((s_exp_tab[env_log & 0xFFu] << 1) >> shift);
    return neg ? -out : out;
}

static void ym_step_sample(md_audio_t *audio) {
    /* Clock Envelope Generator at YM2612 native rate / 3 */
    if (++audio->ym_eg_timer >= 3u) {
        audio->ym_eg_timer = 0u;
        ym_clock_eg(audio);
    }

    int32_t acc_l = 0;
    int32_t acc_r = 0;

    for (int c = 0; c < 6; ++c) {
        ym_ch_t *ch = &audio->ym_ch[c];
        int32_t sample = 0;

        if (c == 5 && audio->dac_enable) {
            /* Channel 6 8-bit unsigned DAC centered around 0x80 -> 14-bit signed scale */
            sample = ((int32_t)audio->dac_sample - 128) << 6;
        } else {
            /* Operator 1 with exact YM2612 2-sample feedback */
            int32_t fb_mod = 0;
            if (ch->fb > 0u) {
                fb_mod = (ch->op[0].prev_out[0] + ch->op[0].prev_out[1]) >> (10u - ch->fb);
            }
            int32_t o1 = ym_eval_op(ch, &ch->op[0], fb_mod);
            ch->op[0].prev_out[1] = ch->op[0].prev_out[0];
            ch->op[0].prev_out[0] = o1;

            int32_t o2, o3, o4;
            switch (ch->alg & 7u) {
                case 0:
                    o2 = ym_eval_op(ch, &ch->op[1], o1 >> 1);
                    o3 = ym_eval_op(ch, &ch->op[2], o2 >> 1);
                    o4 = ym_eval_op(ch, &ch->op[3], o3 >> 1);
                    sample = o4;
                    break;
                case 1:
                    o2 = ym_eval_op(ch, &ch->op[1], 0);
                    o3 = ym_eval_op(ch, &ch->op[2], (o1 + o2) >> 1);
                    o4 = ym_eval_op(ch, &ch->op[3], o3 >> 1);
                    sample = o4;
                    break;
                case 2:
                    o2 = ym_eval_op(ch, &ch->op[1], 0);
                    o3 = ym_eval_op(ch, &ch->op[2], o2 >> 1);
                    o4 = ym_eval_op(ch, &ch->op[3], (o1 + o3) >> 1);
                    sample = o4;
                    break;
                case 3:
                    o2 = ym_eval_op(ch, &ch->op[1], o1 >> 1);
                    o3 = ym_eval_op(ch, &ch->op[2], 0);
                    o4 = ym_eval_op(ch, &ch->op[3], (o2 + o3) >> 1);
                    sample = o4;
                    break;
                case 4:
                    o2 = ym_eval_op(ch, &ch->op[1], o1 >> 1);
                    o3 = ym_eval_op(ch, &ch->op[2], 0);
                    o4 = ym_eval_op(ch, &ch->op[3], o3 >> 1);
                    sample = o2 + o4;
                    break;
                case 5:
                    o2 = ym_eval_op(ch, &ch->op[1], o1 >> 1);
                    o3 = ym_eval_op(ch, &ch->op[2], o1 >> 1);
                    o4 = ym_eval_op(ch, &ch->op[3], o1 >> 1);
                    sample = o2 + o3 + o4;
                    break;
                case 6:
                    o2 = ym_eval_op(ch, &ch->op[1], o1 >> 1);
                    o3 = ym_eval_op(ch, &ch->op[2], 0);
                    o4 = ym_eval_op(ch, &ch->op[3], 0);
                    sample = o2 + o3 + o4;
                    break;
                default: /* 7 */
                    o2 = ym_eval_op(ch, &ch->op[1], 0);
                    o3 = ym_eval_op(ch, &ch->op[2], 0);
                    o4 = ym_eval_op(ch, &ch->op[3], 0);
                    sample = o1 + o2 + o3 + o4;
                    break;
            }
        }

        /* Clamp single channel to 14-bit signed YM2612 DAC range */
        if (sample >  8191) sample =  8191;
        if (sample < -8192) sample = -8192;

        if (ch->pan_l) acc_l += sample;
        if (ch->pan_r) acc_r += sample;
    }

    audio->ym_last_l = acc_l;
    audio->ym_last_r = acc_r;
}

static void render_one_output_sample(md_audio_t *audio, int16_t *out_l, int16_t *out_r) {
    /* Advance YM2612 native 53,267 Hz clock to match one 44,100 Hz output sample */
    audio->ym_sample_acc += s_ym_rate / s_out_rate;
    int ym_steps = (int)audio->ym_sample_acc;
    audio->ym_sample_acc -= (double)ym_steps;

    double ym_l = 0.0, ym_r = 0.0;
    if (ym_steps > 0) {
        for (int k = 0; k < ym_steps; ++k) {
            ym_step_sample(audio);
            ym_l += (double)audio->ym_last_l;
            ym_r += (double)audio->ym_last_r;
        }
        ym_l /= (double)ym_steps;
        ym_r /= (double)ym_steps;
    } else {
        ym_l = (double)audio->ym_last_l;
        ym_r = (double)audio->ym_last_r;
    }

    /* Normalize 6-channel YM2612 sum */
    double mix_l = ym_l / 16384.0;
    double mix_r = ym_r / 16384.0;

    /* SN76489 PSG (3 square + 1 LFSR noise channel) */
    const double inv_sr = 1.0 / s_out_rate;
    double psg_mix = 0.0;
    for (int ch = 0; ch < 3; ++ch) {
        uint8_t att = audio->psg_vol[ch] & 0x0Fu;
        if (att < 0x0Fu && audio->psg_tone[ch] > 1u) {
            double amp = pow(10.0, -(double)att * 0.1) * 0.12;
            double freq = s_psg_clock / (double)audio->psg_tone[ch];
            audio->phase[ch] += freq * inv_sr;
            if (audio->phase[ch] >= 1.0) {
                audio->phase[ch] -= floor(audio->phase[ch]);
            }
            psg_mix += (audio->phase[ch] < 0.5 ? amp : -amp);
        }
    }
    uint8_t n_att = audio->psg_vol[3] & 0x0Fu;
    if (n_att < 0x0Fu) {
        double amp = pow(10.0, -(double)n_att * 0.1) * 0.09;
        uint16_t div = 16u << (audio->psg_noise_ctrl & 3u);
        if ((audio->psg_noise_ctrl & 3u) == 3u) {
            div = (audio->psg_tone[2] > 0u) ? audio->psg_tone[2] : 16u;
        }
        audio->phase[3] += (s_psg_clock / (double)div) * inv_sr;
        if (audio->phase[3] >= 1.0) {
            audio->phase[3] -= floor(audio->phase[3]);
            uint16_t fb = (audio->psg_noise_ctrl & 4u)
                ? ((audio->psg_lfsr ^ (audio->psg_lfsr >> 3)) & 1u)
                : (audio->psg_lfsr & 1u);
            audio->psg_lfsr = (uint16_t)((audio->psg_lfsr >> 1) | (fb << 15));
        }
        psg_mix += (audio->psg_lfsr & 1u) ? amp : -amp;
    }

    mix_l += psg_mix;
    mix_r += psg_mix;

    /* DC-blocking filter (~15 Hz) */
    double dcl = mix_l - audio->dc_prev_in_l + 0.996 * audio->dc_prev_out_l;
    audio->dc_prev_in_l = mix_l;
    audio->dc_prev_out_l = dcl;

    double dcr = mix_r - audio->dc_prev_in_r + 0.996 * audio->dc_prev_out_r;
    audio->dc_prev_in_r = mix_r;
    audio->dc_prev_out_r = dcr;

    /* Mega Drive analog low-pass filter (~7.5 kHz) */
    const double lpf_alpha = 0.50;
    audio->lpf_l1 += lpf_alpha * (dcl - audio->lpf_l1);
    audio->lpf_r1 += lpf_alpha * (dcr - audio->lpf_r1);

    int32_t sl = (int32_t)(audio->lpf_l1 * 28000.0);
    int32_t sr = (int32_t)(audio->lpf_r1 * 28000.0);
    if (sl >  32767) sl =  32767;
    if (sl < -32768) sl = -32768;
    if (sr >  32767) sr =  32767;
    if (sr < -32768) sr = -32768;
    *out_l = (int16_t)sl;
    *out_r = (int16_t)sr;
}

void md_audio_step_scanline(md_audio_t *audio) {
    /* 44100 Hz / (60 Hz * 262 scanlines) = 2.8053435 stereo samples per scanline */
    audio->out_sample_acc += (s_out_rate / (60.0 * 262.0));
    int count = (int)audio->out_sample_acc;
    audio->out_sample_acc -= (double)count;

    for (int i = 0; i < count; ++i) {
        int16_t l = 0, r = 0;
        render_one_output_sample(audio, &l, &r);
        uint32_t idx = audio->fifo_wr & (MD_AUDIO_FIFO_FRAMES - 1u);
        audio->fifo[idx * 2u]     = l;
        audio->fifo[idx * 2u + 1u] = r;
        audio->fifo_wr++;
        if (audio->fifo_wr - audio->fifo_rd > MD_AUDIO_FIFO_FRAMES) {
            audio->fifo_rd = audio->fifo_wr - MD_AUDIO_FIFO_FRAMES;
        }
    }
}

void md_audio_generate_samples(md_audio_t *audio, int16_t *out_stereo, size_t frames, int sample_rate) {
    if (!audio || !out_stereo || frames == 0 || sample_rate <= 0) {
        return;
    }
    for (size_t i = 0; i < frames; ++i) {
        if (audio->fifo_rd != audio->fifo_wr) {
            uint32_t idx = audio->fifo_rd & (MD_AUDIO_FIFO_FRAMES - 1u);
            out_stereo[i * 2u]     = audio->fifo[idx * 2u];
            out_stereo[i * 2u + 1u] = audio->fifo[idx * 2u + 1u];
            audio->fifo_rd++;
        } else {
            render_one_output_sample(audio, &out_stereo[i * 2u], &out_stereo[i * 2u + 1u]);
        }
    }
}
