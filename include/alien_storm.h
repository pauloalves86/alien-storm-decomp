#ifndef ALIEN_STORM_H
#define ALIEN_STORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "md_vdp.h"
#include "md_z80.h"
#include "as_config.h"

#define AS_EXPECTED_ROM_SIZE   524288u
#define AS_EXPECTED_CHECKSUM   0xAAB5u
#define AS_EXPECTED_SHA256     "d96bec6f16889a9cc313a1eb9e31e12022547ff6c9cceb2129db9f4adf38357e"
#define AS_DEFAULT_ROM_PATH    "game/Alien Storm (World).md"

/* Process exit codes (also listed in recomplauncher.json "exit_codes") */
#define AS_EXIT_OK             0
#define AS_EXIT_USAGE          1  /* unknown or malformed command-line option */
#define AS_EXIT_ROM_NOT_FOUND  2  /* the ROM file could not be opened */
#define AS_EXIT_ROM_INVALID    3  /* the file is not a 512 KB Mega Drive ROM */
#define AS_EXIT_VIDEO          4  /* SDL could not open the window or renderer */
#define AS_EXIT_NO_MEMORY      5
#define AS_EXIT_SCREENSHOT     6  /* --screenshot could not be written */

/* Motorola 68000 Status Register bits */
#define M68K_SR_C        0x0001u
#define M68K_SR_V        0x0002u
#define M68K_SR_Z        0x0004u
#define M68K_SR_N        0x0008u
#define M68K_SR_X        0x0010u
#define M68K_SR_IPL_MASK 0x0700u
#define M68K_SR_S        0x2000u

/* Mega Drive 3-button Joypad logical bitmasks (1 = pressed) */
#define MD_BTN_UP        (1u << 0)
#define MD_BTN_DOWN      (1u << 1)
#define MD_BTN_LEFT      (1u << 2)
#define MD_BTN_RIGHT     (1u << 3)
#define MD_BTN_B         (1u << 4)
#define MD_BTN_C         (1u << 5)
#define MD_BTN_A         (1u << 6)
#define MD_BTN_START     (1u << 7)

/* Alien Storm Work RAM (0xFFFF0000..0xFFFFFFFF) named addresses */
#define AS_RAM_CLEAR_BASE       0xFFFFC800u
#define AS_RAM_DMA_TRAMPOLINE   0xFFFFC900u
#define AS_RAM_NEMESIS_TABLE    0xFFFFCA00u
#define AS_RAM_P1_ENTITY        0xFFFFCE00u
#define AS_RAM_P2_ENTITY        0xFFFFCE80u
#define AS_RAM_VRAM_TILE_BASE   0xFFFFF300u
#define AS_RAM_VDP_SHADOW       0xFFFFF302u
#define AS_RAM_SPLIT_MODE       0xFFFFF30Bu
#define AS_RAM_MAIN_STATE       0xFFFFF30Cu
#define AS_RAM_HSCROLL_MODE     0xFFFFF30Eu
#define AS_RAM_INPUT_P1_HELD    0xFFFFF330u
#define AS_RAM_INPUT_P1_PRESSED 0xFFFFF331u
#define AS_RAM_INPUT_P2_HELD    0xFFFFF332u
#define AS_RAM_INPUT_P2_PRESSED 0xFFFFF333u
#define AS_RAM_VBLANK_FLAG      0xFFFFF334u
#define AS_RAM_VBLANK_SKIP      0xFFFFF335u
#define AS_RAM_FRAME_TIMER      0xFFFFF336u
#define AS_RAM_HSCROLL_BASE     0xFFFFF33Cu
#define AS_RAM_VSCROLL_PACKED   0xFFFFF340u
#define AS_RAM_PLC_BUFFER       0xFFFFF4E0u
#define AS_RAM_PLC_QUEUE        0xFFFFF500u
#define AS_RAM_SPRITE_BUF       0xFFFFF5A0u
#define AS_RAM_HSCROLL_BUF      0xFFFFFA00u
#define AS_RAM_HW_VERSION       0xFFFFFF00u
#define AS_RAM_BTN_REMAP_PTR    0xFFFFFF02u
#define AS_RAM_CTRL_DETECT      0xFFFFFF2Bu

typedef struct md_cpu {
    uint32_t d[8];
    uint32_t a[8];
    uint32_t pc;
    uint32_t usp;
    uint32_t ssp;
    uint16_t sr;
    uint64_t cycles;
    bool     stopped;
    bool     halted;
} md_cpu_t;

typedef struct md_io {
    uint8_t data[3];
    uint8_t ctrl[3];
    uint8_t pad[2]; /* MD_BTN_* bitmask for Player 1 & Player 2 */
} md_io_t;

typedef struct ym_op {
    uint8_t  dt;
    uint8_t  mul;
    uint8_t  tl;
    uint8_t  ksr;
    uint8_t  ar;
    uint8_t  am;
    uint8_t  d1r;
    uint8_t  d2r;
    uint8_t  rr;
    uint8_t  sl;
    uint32_t phase;      /* 20-bit YM2612 phase counter */
    uint16_t eg_att;     /* 10-bit YM2612 attenuation: 0 (max vol) .. 1023 (silent) */
    int      eg_state;   /* 0=off, 1=attack, 2=decay1, 3=decay2, 4=release */
    int32_t  prev_out[2];/* 14-bit signed YM2612 operator outputs */
} ym_op_t;

typedef struct ym_ch {
    uint16_t fnum;
    uint8_t  block;
    uint8_t  fnum_hi_latch;
    uint8_t  kc;         /* 5-bit key code */
    uint8_t  alg;
    uint8_t  fb;
    bool     pan_l;
    bool     pan_r;
    ym_op_t  op[4];
} ym_ch_t;

#define MD_AUDIO_FIFO_FRAMES 4096u

typedef struct md_audio {
    uint8_t  z80_ram[0x2000];
    md_z80_t z80;
    bool     z80_busreq;
    bool     z80_reset;
    uint8_t  psg_vol[4];
    uint16_t psg_tone[4];
    uint8_t  psg_noise_ctrl;
    uint16_t psg_lfsr;
    uint8_t  psg_latch;
    uint8_t  ym_addr[2];
    uint8_t  ym_regs[2][256];
    uint8_t  ym_status;
    uint16_t ym_timer_a_latch;
    uint8_t  ym_timer_b_latch;
    uint8_t  ym_timer_ctrl;
    double   ym_timer_a_cnt;
    double   ym_timer_b_cnt;
    uint32_t ym_eg_timer;
    uint32_t ym_eg_cnt;
    double   ym_sample_acc;
    double   out_sample_acc;
    int32_t  ym_last_l;
    int32_t  ym_last_r;
    ym_ch_t  ym_ch[6];
    bool     dac_enable;
    uint8_t  dac_sample;
    uint32_t dac_wr;
    double   phase[4];
    double   lpf_l1, lpf_l2;
    double   lpf_r1, lpf_r2;
    double   dc_prev_in_l, dc_prev_out_l;
    double   dc_prev_in_r, dc_prev_out_r;
    int16_t  fifo[MD_AUDIO_FIFO_FRAMES * 2u];
    uint32_t fifo_wr;
    uint32_t fifo_rd;
    uint32_t last_sound_cmd;
    uint32_t sound_cmd_count;
    uint32_t ym_write_count;
    uint32_t psg_write_count;
} md_audio_t;

typedef struct md_rom_info {
    char     path[512];
    size_t   size;
    char     sha256_hex[65];
    uint16_t header_checksum;
    uint16_t computed_checksum;
    char     console_name[17];
    char     copyright[17];
    char     serial[15];
    bool     sha256_matches;
    bool     checksum_matches;
} md_rom_info_t;

typedef struct md_system {
    uint8_t       rom[AS_EXPECTED_ROM_SIZE];
    uint8_t       wram[0x10000];
    md_rom_info_t rom_info;
    md_cpu_t      cpu;
    md_vdp_t      vdp;
    md_io_t       io;
    md_audio_t    audio;
    bool          tmss_unlocked;
    bool          use_hand_decompiled;
    uint64_t      frame_count;
    uint64_t      vblank_count;
    uint64_t      hand_calls;
} md_system_t;

/* ROM loading & SHA-256 verification (src/rom.c) */
bool     as_rom_load(md_system_t *sys, const char *path);
uint16_t as_rom_compute_checksum(const uint8_t *rom, size_t size);
void     as_sha256_hex(const uint8_t *data, size_t len, char out_hex[65]);

/* Mega Drive Bus & Hardware (src/md_bus.c) */
void     md_system_init(md_system_t *sys);
void     md_system_reset(md_system_t *sys);
uint8_t  md_read8(md_system_t *sys, uint32_t addr);
uint16_t md_read16(md_system_t *sys, uint32_t addr);
uint32_t md_read32(md_system_t *sys, uint32_t addr);
void     md_write8(md_system_t *sys, uint32_t addr, uint8_t val);
void     md_write16(md_system_t *sys, uint32_t addr, uint16_t val);
void     md_write32(md_system_t *sys, uint32_t addr, uint32_t val);

/* Motorola 68000 Execution Engine (src/m68k_exec.c) */
void     md_cpu_reset(md_system_t *sys);
int      md_cpu_step(md_system_t *sys);
void     md_cpu_trigger_irq(md_system_t *sys, int level);
void     md_cpu_call_subroutine(md_system_t *sys, uint32_t target_addr);
void     md_system_run_frame(md_system_t *sys);
void     md_cpu_push16(md_system_t *sys, uint16_t val);
void     md_cpu_push32(md_system_t *sys, uint32_t val);
uint16_t md_cpu_pop16(md_system_t *sys);
uint32_t md_cpu_pop32(md_system_t *sys);
void     md_cpu_set_sr(md_system_t *sys, uint16_t new_sr);

/* Widescreen game patches (src/widescreen.c). Called before each instruction
 * while widescreen is on: if pc is a patched instruction, does it the
 * widescreen way, sets pc to what runs next, and returns its cycle count;
 * otherwise returns 0 and the instruction runs as the original. */
int      as_wide_patch(md_system_t *sys, uint32_t pc);
/* Called before each frame is drawn while widescreen is on: keeps the wide
 * view inside the level (sets vdp.wide_shift). */
void     as_wide_frame_begin(md_system_t *sys);

/* Audio (src/md_audio.c) */
void     md_audio_reset(md_audio_t *audio);
void     md_audio_z80_tick(md_audio_t *audio);
void     md_audio_ym_step_timers(md_audio_t *audio, int z80_cycles);
void     md_audio_step_scanline(md_audio_t *audio);
void     md_audio_psg_write(md_audio_t *audio, uint8_t val);
void     md_audio_ym_write(md_audio_t *audio, uint32_t addr, uint8_t val);
uint8_t  md_audio_ym_read(const md_audio_t *audio, uint32_t addr);
void     md_audio_generate_samples(md_audio_t *audio, int16_t *out_stereo, size_t frames, int sample_rate);

/* SDL3 Platform Frontend (src/platform_sdl.c) */
int      as_platform_run_sdl(md_system_t *sys, const as_config_t *cfg,
                             int max_frames, const char *screenshot_path);

#endif /* ALIEN_STORM_H */
