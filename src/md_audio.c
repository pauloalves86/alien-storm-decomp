#include "alien_storm.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const double s_two_pi = 6.28318530717958647692;
static const double s_ym_clock = 7670454.0;
static const double s_psg_clock = 3579545.0 / 32.0;

/* YM2612 operator feedback scale (applied to 0.5 * (prev0 + prev1)) */
static const double s_fb_table[8] = {
    0.0, 0.12, 0.24, 0.45, 0.85, 1.40, 2.00, 2.65
};

/* Approximate YM2612 detune offsets in Hz */
static const double s_dt_table[8] = {
    0.0, 0.35, 0.70, 1.15, 0.0, -0.35, -0.70, -1.15
};

void md_audio_reset(md_audio_t *audio) {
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
        }
    }
}

/* Kept for compatibility; when Z80 is running, the real SMPS driver handles the mailbox */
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

/* Map YM2612 operator register slot (0,1,2,3 -> OP1, OP3, OP2, OP4) */
static const int s_op_map[4] = { 0, 2, 1, 3 };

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
            if (val & 0x10u) audio->ym_status &= ~0x01u; /* Reset Timer A flag */
            if (val & 0x20u) audio->ym_status &= ~0x02u; /* Reset Timer B flag */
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
            audio->dac_ring[audio->dac_wr & 2047u] = val;
            audio->dac_wr++;
            return;
        }
        if (reg == 0x2Bu) {
            audio->dac_enable = (val & 0x80u) != 0;
            return;
        }
        if (reg == 0x28u) {
            /* Key On / Off: bits 0..2 select channel (0,1,2, 4,5,6 -> 0..5) */
            int ch_raw = val & 7;
            int ch = (ch_raw >= 4) ? (ch_raw - 1) : ch_raw;
            if (ch < 6) {
                for (int op = 0; op < 4; ++op) {
                    bool key_on = (val & (0x10u << op)) != 0;
                    ym_op_t *o = &audio->ym_ch[ch].op[op];
                    if (key_on) {
                        if (o->env_state == 0 || o->env_state == 4) {
                            o->env_state = 1; /* Attack */
                            o->phase = 0.0;
                            o->prev_out[0] = 0.0;
                            o->prev_out[1] = 0.0;
                            if (o->ar >= 30u) {
                                o->env = 1.0;
                                o->env_state = 2;
                            } else if (o->env_state == 0) {
                                o->env = 0.0;
                            }
                        }
                    } else {
                        if (o->env_state != 0) {
                            o->env_state = 4; /* Release */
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
            case 0x30u: o->dt = (val >> 4) & 7u; o->mul = val & 15u; break;
            case 0x40u: o->tl = val & 0x7Fu; break;
            case 0x50u: o->ar = val & 0x1Fu; break;
            case 0x60u: o->d1r = val & 0x1Fu; break;
            case 0x70u: o->d2r = val & 0x1Fu; break;
            case 0x80u: o->sl = (val >> 4) & 0x0Fu; o->rr = val & 0x0Fu; break;
            default: break;
        }
    } else if (reg >= 0xA4u && reg <= 0xA6u) {
        audio->ym_ch[ch].fnum_hi_latch = val;
    } else if (reg >= 0xA0u && reg <= 0xA2u) {
        uint8_t hi = audio->ym_ch[ch].fnum_hi_latch;
        audio->ym_ch[ch].fnum = (uint16_t)(((uint16_t)(hi & 7u) << 8) | val);
        audio->ym_ch[ch].block = (hi >> 3) & 7u;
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

static inline double step_ym_op(ym_op_t *o, double base_freq, double mod, double fb_scale, double inv_sr) {
    if (o->env_state == 0) {
        return 0.0;
    }

    /* Envelope step (exponential Mega Drive ADSR rates) */
    if (o->env_state == 1) { /* Attack */
        if (o->ar > 0) {
            double rate = pow(2.0, (double)o->ar * 0.35) * inv_sr * 1.6;
            o->env += rate;
            if (o->env >= 1.0) {
                o->env = 1.0;
                o->env_state = 2;
            }
        }
    } else if (o->env_state == 2) { /* Decay 1 -> Sustain Level */
        double sl_level = (o->sl == 15u) ? 0.0 : pow(10.0, -(double)o->sl * 0.15);
        if (o->d1r > 0) {
            double rate = pow(2.0, (double)o->d1r * 0.25) * inv_sr * 0.25;
            o->env -= rate * (o->env + 0.015);
        }
        if (o->env <= sl_level) {
            o->env = sl_level;
            o->env_state = 3;
        }
    } else if (o->env_state == 3) { /* Sustain / Decay 2 */
        if (o->d2r > 0) {
            double rate = pow(2.0, (double)o->d2r * 0.22) * inv_sr * 0.12;
            o->env -= rate * (o->env + 0.01);
            if (o->env <= 0.0005) {
                o->env = 0.0;
                o->env_state = 0;
                return 0.0;
            }
        }
    } else if (o->env_state == 4) { /* Release */
        double rate = pow(2.0, (double)(o->rr * 2 + 1) * 0.28) * inv_sr * 0.45;
        o->env -= rate * (o->env + 0.015);
        if (o->env <= 0.0005) {
            o->env = 0.0;
            o->env_state = 0;
            return 0.0;
        }
    }

    double mult = (o->mul == 0u) ? 0.5 : (double)o->mul;
    double freq = base_freq * mult + s_dt_table[o->dt & 7u];
    if (freq < 0.0) freq = 0.0;
    o->phase += freq * inv_sr;
    if (o->phase >= 1.0) {
        o->phase -= floor(o->phase);
    }

    /* 2-sample average feedback (matches YM2612 hardware anti-oscillation) */
    double fb = (fb_scale > 0.0) ? (0.5 * (o->prev_out[0] + o->prev_out[1]) * fb_scale) : 0.0;
    double tl_amp = (o->tl >= 127u) ? 0.0 : pow(10.0, -(double)o->tl * 0.0375);
    double out = sin(s_two_pi * o->phase + mod + fb) * o->env * tl_amp;

    o->prev_out[1] = o->prev_out[0];
    o->prev_out[0] = out;
    return out;
}

static void render_ym_channel(ym_ch_t *ch, double inv_sr, double *out_l, double *out_r) {
    if (ch->fnum == 0u) return;
    /* YM2612 frequency: F = (Fnum * clock) / (144 * 2^(21 - block)) */
    double base_freq = ((double)ch->fnum * s_ym_clock) / (144.0 * (double)(1u << (21u - ch->block)));
    double fb_scale = s_fb_table[ch->fb & 7u];

    double o1 = step_ym_op(&ch->op[0], base_freq, 0.0, fb_scale, inv_sr);
    double o2, o3, o4, sample = 0.0;
    const double mod_idx = 2.6;

    switch (ch->alg & 7u) {
        case 0:
            o2 = step_ym_op(&ch->op[1], base_freq, o1 * mod_idx, 0.0, inv_sr);
            o3 = step_ym_op(&ch->op[2], base_freq, o2 * mod_idx, 0.0, inv_sr);
            o4 = step_ym_op(&ch->op[3], base_freq, o3 * mod_idx, 0.0, inv_sr);
            sample = o4;
            break;
        case 1:
            o2 = step_ym_op(&ch->op[1], base_freq, 0.0, 0.0, inv_sr);
            o3 = step_ym_op(&ch->op[2], base_freq, (o1 + o2) * mod_idx, 0.0, inv_sr);
            o4 = step_ym_op(&ch->op[3], base_freq, o3 * mod_idx, 0.0, inv_sr);
            sample = o4;
            break;
        case 2:
            o2 = step_ym_op(&ch->op[1], base_freq, 0.0, 0.0, inv_sr);
            o3 = step_ym_op(&ch->op[2], base_freq, o2 * mod_idx, 0.0, inv_sr);
            o4 = step_ym_op(&ch->op[3], base_freq, (o1 + o3) * mod_idx, 0.0, inv_sr);
            sample = o4;
            break;
        case 3:
            o2 = step_ym_op(&ch->op[1], base_freq, o1 * mod_idx, 0.0, inv_sr);
            o3 = step_ym_op(&ch->op[2], base_freq, 0.0, 0.0, inv_sr);
            o4 = step_ym_op(&ch->op[3], base_freq, (o2 + o3) * mod_idx, 0.0, inv_sr);
            sample = o4;
            break;
        case 4:
            o2 = step_ym_op(&ch->op[1], base_freq, o1 * mod_idx, 0.0, inv_sr);
            o3 = step_ym_op(&ch->op[2], base_freq, 0.0, 0.0, inv_sr);
            o4 = step_ym_op(&ch->op[3], base_freq, o3 * mod_idx, 0.0, inv_sr);
            sample = (o2 + o4) * 0.5;
            break;
        case 5:
            o2 = step_ym_op(&ch->op[1], base_freq, o1 * mod_idx, 0.0, inv_sr);
            o3 = step_ym_op(&ch->op[2], base_freq, o1 * mod_idx, 0.0, inv_sr);
            o4 = step_ym_op(&ch->op[3], base_freq, o1 * mod_idx, 0.0, inv_sr);
            sample = (o2 + o3 + o4) * 0.35;
            break;
        case 6:
            o2 = step_ym_op(&ch->op[1], base_freq, o1 * mod_idx, 0.0, inv_sr);
            o3 = step_ym_op(&ch->op[2], base_freq, 0.0, 0.0, inv_sr);
            o4 = step_ym_op(&ch->op[3], base_freq, 0.0, 0.0, inv_sr);
            sample = (o2 + o3 + o4) * 0.35;
            break;
        default: /* 7 */
            o2 = step_ym_op(&ch->op[1], base_freq, 0.0, 0.0, inv_sr);
            o3 = step_ym_op(&ch->op[2], base_freq, 0.0, 0.0, inv_sr);
            o4 = step_ym_op(&ch->op[3], base_freq, 0.0, 0.0, inv_sr);
            sample = (o1 + o2 + o3 + o4) * 0.25;
            break;
    }

    if (ch->pan_l) *out_l += sample * 0.30;
    if (ch->pan_r) *out_r += sample * 0.30;
}

void md_audio_generate_samples(md_audio_t *audio, int16_t *out_stereo, size_t frames, int sample_rate) {
    if (!audio || !out_stereo || frames == 0 || sample_rate <= 0) {
        return;
    }
    const double inv_sr = 1.0 / (double)sample_rate;

    /* Mega Drive analog 2-stage low-pass filter (~6.5 kHz cutoff) */
    const double lpf_alpha = 0.42;

    /* Linearly interpolate buffered Z80 DAC samples across this frame */
    uint32_t dac_avail = audio->dac_wr - audio->dac_rd;
    if (dac_avail > 2048u) {
        audio->dac_rd = audio->dac_wr - 1024u;
        dac_avail = 1024u;
    }
    double dac_pos = (double)audio->dac_rd;
    double dac_step = (dac_avail > 1u) ? ((double)(dac_avail - 1u) / (double)frames) : 0.0;

    for (size_t i = 0; i < frames; ++i) {
        double mix_l = 0.0;
        double mix_r = 0.0;

        /* 1. YM2612 6 FM channels (channel 5 replaced by linearly interpolated DAC when enabled) */
        for (int ch = 0; ch < 6; ++ch) {
            if (ch == 5 && audio->dac_enable) {
                double s_val = (double)audio->dac_sample;
                if (dac_avail > 1u) {
                    uint32_t idx0 = (uint32_t)dac_pos;
                    double frac = dac_pos - (double)idx0;
                    uint8_t s0 = audio->dac_ring[idx0 & 2047u];
                    uint8_t s1 = audio->dac_ring[(idx0 + 1u) & 2047u];
                    s_val = (double)s0 + ((double)s1 - (double)s0) * frac;
                    dac_pos += dac_step;
                }
                double dac_v = (s_val - 128.0) / 128.0 * 0.30;
                if (audio->ym_ch[5].pan_l) mix_l += dac_v;
                if (audio->ym_ch[5].pan_r) mix_r += dac_v;
            } else {
                render_ym_channel(&audio->ym_ch[ch], inv_sr, &mix_l, &mix_r);
            }
        }

        /* 2. SN76489 PSG (3 square channels + 1 noise channel) */
        double psg_mix = 0.0;
        for (int ch = 0; ch < 3; ++ch) {
            uint8_t att = audio->psg_vol[ch] & 0x0Fu;
            if (att < 0x0Fu && audio->psg_tone[ch] > 1u) {
                double amp = pow(10.0, -(double)att * 0.1) * 0.10;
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
            double amp = pow(10.0, -(double)n_att * 0.1) * 0.07;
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

        /* 3. DC-blocking filter (~15 Hz high-pass) to eliminate DAC/envelope DC offsets */
        double dcl = mix_l - audio->dc_prev_in_l + 0.996 * audio->dc_prev_out_l;
        audio->dc_prev_in_l = mix_l;
        audio->dc_prev_out_l = dcl;

        double dcr = mix_r - audio->dc_prev_in_r + 0.996 * audio->dc_prev_out_r;
        audio->dc_prev_in_r = mix_r;
        audio->dc_prev_out_r = dcr;

        /* 4. 2-pole Mega Drive analog low-pass filter (~6.5 kHz) to tame FM/DAC aliasing */
        audio->lpf_l1 += lpf_alpha * (dcl - audio->lpf_l1);
        audio->lpf_l2 += lpf_alpha * (audio->lpf_l1 - audio->lpf_l2);
        audio->lpf_r1 += lpf_alpha * (dcr - audio->lpf_r1);
        audio->lpf_r2 += lpf_alpha * (audio->lpf_r1 - audio->lpf_r2);

        int32_t sl = (int32_t)(audio->lpf_l2 * 24000.0);
        int32_t sr = (int32_t)(audio->lpf_r2 * 24000.0);
        if (sl > 32767) sl = 32767;
        if (sl < -32768) sl = -32768;
        if (sr > 32767) sr = 32767;
        if (sr < -32768) sr = -32768;
        out_stereo[i * 2]     = (int16_t)sl;
        out_stereo[i * 2 + 1] = (int16_t)sr;
    }

    if (dac_avail > 0u) {
        audio->dac_rd = audio->dac_wr;
    }
}
