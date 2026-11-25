#include "alien_storm.h"
#include "alien_storm_funcs.h"

#include <string.h>

void md_system_init(md_system_t *sys) {
    memset(sys, 0, sizeof(*sys));
    sys->use_hand_decompiled = true;
    md_vdp_reset(&sys->vdp);
    md_audio_reset(&sys->audio);
}

void md_system_reset(md_system_t *sys) {
    memset(sys->wram, 0, sizeof(sys->wram));
    md_vdp_reset(&sys->vdp);
    md_audio_reset(&sys->audio);
    memset(&sys->io, 0, sizeof(sys->io));
    sys->tmss_unlocked = false;
    sys->frame_count = 0;
    sys->vblank_count = 0;
    sys->hand_calls = 0;
    md_cpu_reset(sys);
}

static uint8_t io_read_pad_port(const md_io_t *io, int port) {
    uint8_t th = io->data[port] & 0x40u;
    uint8_t pad = io->pad[port];
    uint8_t out = th;
    /* Active-low Mega Drive 3-button protocol */
    if (th) {
        /* TH = 1: 0 1 C B R L D U */
        uint8_t lo = 0x3Fu;
        if (pad & MD_BTN_UP)    lo &= ~0x01u;
        if (pad & MD_BTN_DOWN)  lo &= ~0x02u;
        if (pad & MD_BTN_LEFT)  lo &= ~0x04u;
        if (pad & MD_BTN_RIGHT) lo &= ~0x08u;
        if (pad & MD_BTN_B)     lo &= ~0x10u;
        if (pad & MD_BTN_C)     lo &= ~0x20u;
        out |= lo;
    } else {
        /* TH = 0: 0 0 S A 0 0 D U */
        uint8_t lo = 0x33u;
        if (pad & MD_BTN_UP)    lo &= ~0x01u;
        if (pad & MD_BTN_DOWN)  lo &= ~0x02u;
        if (pad & MD_BTN_A)     lo &= ~0x10u;
        if (pad & MD_BTN_START) lo &= ~0x20u;
        out |= lo;
    }
    return out;
}

uint8_t md_read8(md_system_t *sys, uint32_t addr) {
    addr &= 0x00FFFFFFu;

    /* Cartridge ROM (0x000000..0x3FFFFF) */
    if (addr < 0x400000u) {
        if (addr < AS_EXPECTED_ROM_SIZE) {
            return sys->rom[addr];
        }
        return 0xFFu;
    }

    /* Z80 Address Space (0xA00000..0xA0FFFF) */
    if (addr >= 0xA00000u && addr < 0xA10000u) {
        uint16_t zaddr = (uint16_t)(addr & 0xFFFFu);
        if (zaddr < 0x4000u) {
            return sys->audio.z80_ram[zaddr & 0x1FFFu];
        }
        if (zaddr >= 0x4000u && zaddr < 0x6000u) {
            return md_audio_ym_read(&sys->audio, zaddr);
        }
        return 0xFFu;
    }

    /* System I/O & Control (0xA10000..0xA1FFFF) */
    if (addr >= 0xA10000u && addr < 0xA20000u) {
        if (addr <= 0xA1001Fu) {
            uint32_t reg = (addr >> 1) & 0x0Fu;
            switch (reg) {
                case 0: return 0xA0u; /* Overseas NTSC, Mega Drive rev 0 */
                case 1: return io_read_pad_port(&sys->io, 0);
                case 2: return io_read_pad_port(&sys->io, 1);
                case 3: return 0x7Fu; /* Expansion port */
                case 4: return sys->io.ctrl[0];
                case 5: return sys->io.ctrl[1];
                case 6: return sys->io.ctrl[2];
                default: return 0x00u;
            }
        }
        if (addr == 0xA11100u) {
            /* Z80 BUSREQ status: bit 0 = 0 when bus granted */
            return (sys->audio.z80_busreq && !sys->audio.z80_reset) ? 0x00u : 0x01u;
        }
        if (addr == 0xA11101u) {
            return 0x00u;
        }
        return 0x00u;
    }

    /* VDP (0xC00000..0xDFFFFF) */
    if (addr >= 0xC00000u && addr < 0xE00000u) {
        uint32_t port = addr & 0x1Fu;
        if (port < 4u) {
            uint16_t v = md_vdp_read_data(&sys->vdp);
            return (addr & 1u) ? (uint8_t)(v & 0xFFu) : (uint8_t)(v >> 8);
        }
        if (port < 8u) {
            uint16_t v = md_vdp_read_ctrl(&sys->vdp);
            return (addr & 1u) ? (uint8_t)(v & 0xFFu) : (uint8_t)(v >> 8);
        }
        if (port < 16u) {
            uint16_t v = md_vdp_read_hv(&sys->vdp);
            return (addr & 1u) ? (uint8_t)(v & 0xFFu) : (uint8_t)(v >> 8);
        }
        return 0xFFu;
    }

    /* Work RAM (0xE00000..0xFFFFFF mirrored every 64 KB) */
    if (addr >= 0xE00000u) {
        return sys->wram[addr & 0xFFFFu];
    }

    return 0xFFu;
}

uint16_t md_read16(md_system_t *sys, uint32_t addr) {
    addr &= 0x00FFFFFFu;

    if (addr < AS_EXPECTED_ROM_SIZE - 1u) {
        return (uint16_t)(((uint16_t)sys->rom[addr] << 8) | sys->rom[addr + 1u]);
    }
    if (addr >= 0xE00000u) {
        uint16_t a = (uint16_t)(addr & 0xFFFFu);
        return (uint16_t)(((uint16_t)sys->wram[a] << 8) | sys->wram[(uint16_t)(a + 1u)]);
    }
    if (addr >= 0xC00000u && addr < 0xE00000u) {
        uint32_t port = addr & 0x1Eu;
        if (port < 4u)  return md_vdp_read_data(&sys->vdp);
        if (port < 8u)  return md_vdp_read_ctrl(&sys->vdp);
        if (port < 16u) return md_vdp_read_hv(&sys->vdp);
        return 0xFFFFu;
    }
    if (addr == 0xA11100u) {
        return (sys->audio.z80_busreq && !sys->audio.z80_reset) ? 0x0000u : 0x0100u;
    }
    return (uint16_t)(((uint16_t)md_read8(sys, addr) << 8) | md_read8(sys, addr + 1u));
}

uint32_t md_read32(md_system_t *sys, uint32_t addr) {
    uint32_t hi = md_read16(sys, addr);
    uint32_t lo = md_read16(sys, addr + 2u);
    return (hi << 16) | lo;
}

void md_write8(md_system_t *sys, uint32_t addr, uint8_t val) {
    addr &= 0x00FFFFFFu;

    /* Work RAM */
    if (addr >= 0xE00000u) {
        sys->wram[addr & 0xFFFFu] = val;
        return;
    }

    /* Z80 Space */
    if (addr >= 0xA00000u && addr < 0xA10000u) {
        uint16_t zaddr = (uint16_t)(addr & 0xFFFFu);
        if (zaddr < 0x4000u) {
            sys->audio.z80_ram[zaddr & 0x1FFFu] = val;
            if (zaddr >= 0x1C00u && zaddr <= 0x1C10u && val != 0u) {
                sys->audio.last_sound_cmd = val;
                sys->audio.sound_cmd_count++;
            }
        } else if (zaddr >= 0x4000u && zaddr < 0x6000u) {
            md_audio_ym_write(&sys->audio, zaddr, val);
        }
        return;
    }

    /* System I/O */
    if (addr >= 0xA10000u && addr < 0xA20000u) {
        if (addr <= 0xA1001Fu) {
            uint32_t reg = (addr >> 1) & 0x0Fu;
            if (reg >= 1u && reg <= 3u) sys->io.data[reg - 1u] = val;
            else if (reg >= 4u && reg <= 6u) sys->io.ctrl[reg - 4u] = val;
            return;
        }
        if (addr == 0xA11100u) {
            sys->audio.z80_busreq = (val & 1u) != 0;
            if (!sys->audio.z80_busreq) {
                md_audio_z80_tick(&sys->audio);
            }
            return;
        }
        if (addr == 0xA11200u) {
            bool new_reset = (val & 1u) == 0;
            if (sys->audio.z80_reset && !new_reset) {
                md_z80_reset(&sys->audio.z80);
            }
            sys->audio.z80_reset = new_reset;
            return;
        }
        if (addr >= 0xA14000u && addr < 0xA14004u) {
            sys->tmss_unlocked = true;
            return;
        }
        return;
    }

    /* VDP & PSG */
    if (addr >= 0xC00000u && addr < 0xE00000u) {
        uint32_t port = addr & 0x1Fu;
        if (port < 4u) {
            md_vdp_write_data(&sys->vdp, (uint16_t)(((uint16_t)val << 8) | val));
        } else if (port < 8u) {
            md_vdp_write_ctrl(sys, (uint16_t)(((uint16_t)val << 8) | val));
        } else if (port == 0x11u || port == 0x13u || port == 0x15u || port == 0x17u) {
            md_audio_psg_write(&sys->audio, val);
        }
        return;
    }
}

void md_write16(md_system_t *sys, uint32_t addr, uint16_t val) {
    addr &= 0x00FFFFFFu;

    if (addr >= 0xE00000u) {
        uint16_t a = (uint16_t)(addr & 0xFFFFu);
        sys->wram[a] = (uint8_t)(val >> 8);
        sys->wram[(uint16_t)(a + 1u)] = (uint8_t)(val & 0xFFu);
        return;
    }
    if (addr >= 0xC00000u && addr < 0xE00000u) {
        uint32_t port = addr & 0x1Eu;
        if (port < 4u) {
            md_vdp_write_data(&sys->vdp, val);
            return;
        }
        if (port < 8u) {
            md_vdp_write_ctrl(sys, val);
            return;
        }
        if (port == 0x10u || port == 0x12u || port == 0x14u || port == 0x16u) {
            md_audio_psg_write(&sys->audio, (uint8_t)(val & 0xFFu));
            return;
        }
        return;
    }
    if (addr == 0xA11100u) {
        sys->audio.z80_busreq = (val & 0x0100u) != 0;
        if (!sys->audio.z80_busreq) {
            md_audio_z80_tick(&sys->audio);
        }
        return;
    }
    if (addr == 0xA11200u) {
        bool new_reset = (val & 0x0100u) == 0;
        if (sys->audio.z80_reset && !new_reset) {
            md_z80_reset(&sys->audio.z80);
        }
        sys->audio.z80_reset = new_reset;
        return;
    }
    if (addr >= 0xA14000u && addr < 0xA14004u) {
        sys->tmss_unlocked = true;
        return;
    }
    md_write8(sys, addr, (uint8_t)(val >> 8));
    md_write8(sys, addr + 1u, (uint8_t)(val & 0xFFu));
}

void md_write32(md_system_t *sys, uint32_t addr, uint32_t val) {
    md_write16(sys, addr, (uint16_t)(val >> 16));
    md_write16(sys, addr + 2u, (uint16_t)(val & 0xFFFFu));
}
