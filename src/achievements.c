#include "alien_storm.h"
#include "as_achievements.h"
#include "as_log.h"

#include <rl_achievements.h>
#include <string.h>

/* Recomp Achievements memory rules read the Mega Drive's 64 KB work RAM.
 * List addresses are offsets into it: 0x0000-0xFFFF = 68000 address
 * 0xFF0000-0xFFFFFF, in the console's own (big-endian) byte order. */
static uint32_t read_work_ram(uint32_t address, uint8_t *buffer, uint32_t num_bytes, void *ud) {
    const md_system_t *sys = (const md_system_t *)ud;
    if (address >= sizeof(sys->wram) || num_bytes > sizeof(sys->wram) - address) {
        return 0; /* an address the console doesn't have */
    }
    memcpy(buffer, &sys->wram[address], num_bytes);
    return num_bytes;
}

void as_ach_start(md_system_t *sys) {
    rl_ach_set_info(NULL, AS_VERSION_STRING);
    if (rl_ach_init("md", read_work_ram, sys)) {
        as_log_info("Recomp Achievements: connected to RecompLauncher\n");
    }
}

void as_ach_frame(void) {
    rl_ach_frame();
}

void as_ach_stop(void) {
    rl_ach_shutdown();
}
