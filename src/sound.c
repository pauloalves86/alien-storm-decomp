#include "alien_storm.h"
#include "alien_storm_funcs.h"

/*
 * Decompiled Z80 Sound Driver Upload & Bus Control (0x001DCC..0x001F18).
 */

/* 0x001DCC: Upload Z80 sound driver from ROM 0x07E47A (0xEFC bytes) into Z80 RAM 0xA00000 */
void as_z80_driver_init(md_system_t *sys) {
    md_cpu_call_subroutine(sys, 0x001DCCu);
}

/* 0x001F04: Release Z80 bus request */
void as_z80_bus_release(md_system_t *sys) {
    md_write16(sys, 0xA11100u, 0x0000u);
}

/* 0x001F0E: Mask interrupts, request Z80 bus, and spin until granted */
void as_z80_bus_request(md_system_t *sys) {
    md_cpu_set_sr(sys, (uint16_t)(sys->cpu.sr | 0x0700u));
    md_write16(sys, 0xA11100u, 0x0100u);
    while ((md_read8(sys, 0xA11100u) & 0x01u) != 0u) {
        /* wait for Z80 bus grant */
        if (sys->audio.z80_reset) {
            break;
        }
    }
}
