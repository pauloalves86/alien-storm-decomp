#include "alien_storm.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void md_audio_reset(md_audio_t *audio) {
    memset(audio, 0, sizeof(*audio));
    audio->z80_reset = true;
    for (int i = 0; i < 4; ++i) {
        audio->psg_vol[i] = 0x0Fu; /* silent */
        audio->psg_tone[i] = 1u;
    }
}

void md_audio_psg_write(md_audio_t *audio, uint8_t val) {
    if (val & 0x80u) {
        audio->psg_latch = val;
        int ch = (val >> 5) & 3;
        if (val & 0x10u) {
            audio->psg_vol[ch] = val & 0x0Fu;
        } else {
            audio->psg_tone[ch] = (uint16_t)((audio->psg_tone[ch] & 0x3F0u) | (val & 0x0Fu));
        }
    } else {
        int ch = (audio->psg_latch >> 5) & 3;
        if (audio->psg_latch & 0x10u) {
            audio->psg_vol[ch] = val & 0x0Fu;
        } else {
            audio->psg_tone[ch] = (uint16_t)((audio->psg_tone[ch] & 0x00Fu) | ((uint16_t)(val & 0x3Fu) << 4));
        }
    }
}

void md_audio_ym_write(md_audio_t *audio, uint32_t addr, uint8_t val) {
    int port = (addr & 2u) ? 1 : 0;
    if ((addr & 1u) == 0u) {
        audio->ym_addr[port] = val;
    } else {
        audio->ym_regs[port][audio->ym_addr[port]] = val;
    }
}

uint8_t md_audio_ym_read(const md_audio_t *audio, uint32_t addr) {
    (void)audio;
    (void)addr;
    return 0x00u; /* YM2612 ready (not busy) */
}

void md_audio_generate_samples(md_audio_t *audio, int16_t *out_stereo, size_t frames, int sample_rate) {
    if (!audio || !out_stereo || frames == 0 || sample_rate <= 0) {
        return;
    }
    const double psg_clock = 3579545.0 / 32.0;
    for (size_t i = 0; i < frames; ++i) {
        double mix = 0.0;
        for (int ch = 0; ch < 3; ++ch) {
            uint8_t att = audio->psg_vol[ch] & 0x0Fu;
            if (att < 0x0Fu && audio->psg_tone[ch] > 0) {
                double amp = pow(10.0, -(double)att * 0.1) * 0.18;
                double freq = psg_clock / (double)audio->psg_tone[ch];
                audio->phase[ch] += freq / (double)sample_rate;
                if (audio->phase[ch] >= 1.0) {
                    audio->phase[ch] -= floor(audio->phase[ch]);
                }
                mix += (audio->phase[ch] < 0.5 ? amp : -amp);
            }
        }
        int32_t sample = (int32_t)(mix * 16000.0);
        if (sample > 32767) sample = 32767;
        if (sample < -32768) sample = -32768;
        out_stereo[i * 2] = (int16_t)sample;
        out_stereo[i * 2 + 1] = (int16_t)sample;
    }
}
