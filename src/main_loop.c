#include "alien_storm.h"
#include "alien_storm_funcs.h"

/*
 * Decompiled Top-Level Main State Machine (0x0003E8..0x00041E).
 * State dispatch table at ROM 0x000E30:
 *   0  -> 0x00055C (as_state_sega_logo)
 *   4  -> 0x0026D4 (as_state_title_screen)
 *   8  -> 0x0033F4 (as_state_attract_intro)
 *   12 -> 0x00340A (as_state_demo_play)
 *   16 -> 0x0033F8 (as_state_arcade_mode)
 *   20 -> 0x003406 (as_state_duel_mode)
 */

void as_main_state_loop(md_system_t *sys) {
    /* Reset stack pointer to 0xFFFFFF00 */
    sys->cpu.a[7] = 0xFFFFFF00u;

    as_z80_driver_init(sys);
    as_plc_clear(sys);

    md_write32(sys, AS_RAM_INPUT_P1_HELD, 0x80008000u);
    md_write16(sys, 0xFFFFF33Au, 0u);

    uint8_t state_idx = md_read8(sys, AS_RAM_MAIN_STATE);
    int16_t hi = (int16_t)md_read16(sys, 0x000E30u + state_idx);
    if (hi < 0) {
        md_write8(sys, AS_RAM_MAIN_STATE, 0u);
        state_idx = 0u;
    }

    uint32_t handler_addr = md_read32(sys, 0x000E30u + state_idx);
    as_dispatch_function(sys, handler_addr);
    as_vdp_fade_out(sys);
    md_write8(sys, AS_RAM_MAIN_STATE, (uint8_t)(md_read8(sys, AS_RAM_MAIN_STATE) + 4u));
}
