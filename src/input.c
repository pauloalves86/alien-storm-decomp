#include "alien_storm.h"
#include "alien_storm_funcs.h"

/*
 * Decompiled Controller I/O Subsystem (0x001D28..0x001DCA).
 */

/* 0x001D28: Configure Mega Drive Controller Port 1 & 2 TH direction output */
void as_input_init(md_system_t *sys) {
    md_write8(sys, 0xA10009u, 0x40u);
    md_write8(sys, 0xA1000Bu, 0x40u);
}

static void poll_single_port(md_system_t *sys, uint32_t io_addr, uint32_t dst_addr, uint8_t bit_idx) {
    as_z80_bus_request(sys);
    md_write8(sys, io_addr, 0x40u);
    uint8_t hi = md_read8(sys, io_addr); /* 0 1 C B R L D U */
    md_write8(sys, io_addr, 0x00u);
    uint8_t lo = md_read8(sys, io_addr); /* 0 0 S A 0 0 D U */
    as_z80_bus_release(sys);

    if ((lo & 0x0Cu) != 0u) {
        md_write8(sys, AS_RAM_CTRL_DETECT, md_read8(sys, AS_RAM_CTRL_DETECT) | (uint8_t)(1u << bit_idx));
    }

    uint16_t d1 = (uint16_t)(lo << 2);
    if ((d1 & 0x30u) != 0u) {
        d1 = 0x00FFu;
    }
    uint8_t raw = (uint8_t)(~((hi & 0x3Fu) | (d1 & 0xC0u)));

    /* Button remapping table pointed to by 0xFFFFFF02 (default ROM 0x000DF7) */
    uint32_t remap_addr = (uint32_t)(int32_t)(int16_t)md_read16(sys, AS_RAM_BTN_REMAP_PTR);
    uint8_t mapped = raw & 0x8Fu;
    if (raw & 0x40u) mapped |= md_read8(sys, remap_addr + 0u);
    if (raw & 0x10u) mapped |= md_read8(sys, remap_addr + 1u);
    if (raw & 0x20u) mapped |= md_read8(sys, remap_addr + 2u);

    uint8_t prev = md_read8(sys, dst_addr);
    uint8_t changed = prev ^ mapped;
    md_write8(sys, dst_addr, mapped);
    md_write8(sys, dst_addr + 1u, (uint8_t)(changed & mapped));
}

/* 0x001D38: Poll both Mega Drive joypad ports into 0xFFFFF330..0xFFFFF333 */
void as_input_poll(md_system_t *sys) {
    md_write8(sys, AS_RAM_CTRL_DETECT, 0u);
    poll_single_port(sys, 0xA10003u, AS_RAM_INPUT_P1_HELD, 0u);
    poll_single_port(sys, 0xA10005u, AS_RAM_INPUT_P2_HELD, 1u);
}
