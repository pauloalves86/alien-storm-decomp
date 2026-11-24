#include "alien_storm.h"
#include "alien_storm_funcs.h"

/*
 * Decompiled Nemesis Tile Decompression & Pattern Load Cue (PLC) Queue
 * (0x00135A..0x0015AA).
 */

/* 0x00135A: Nemesis tile decompression directly to VDP VRAM (A0 = src, D0 = VDP cmd) */
void as_nemesis_decompress_vram(md_system_t *sys) {
    md_cpu_call_subroutine(sys, 0x00135Au);
}

/* 0x00136E: Nemesis tile decompression to Work RAM (A0 = src, A4 = dst) */
void as_nemesis_decompress_ram(md_system_t *sys) {
    md_cpu_call_subroutine(sys, 0x00136Eu);
}

/* 0x00157E: Queue Pattern Load Cue (PLC) art entries by index D0 */
void as_plc_queue(md_system_t *sys) {
    as_plc_clear(sys);
    uint16_t idx = (uint16_t)(sys->cpu.d[0] & 0xFFFFu);
    uint32_t table_entry = 0x0015DAu + (uint32_t)idx * 2u;
    int16_t rel = (int16_t)md_read16(sys, table_entry);
    uint32_t src = table_entry + (uint32_t)(int32_t)rel;

    int16_t count = (int16_t)md_read16(sys, src);
    src += 2u;
    if (count < 0) {
        return;
    }
    uint32_t dst = AS_RAM_PLC_QUEUE;
    for (int i = 0; i <= count; ++i) {
        md_write32(sys, dst, md_read32(sys, src));
        md_write16(sys, dst + 4u, md_read16(sys, src + 4u));
        src += 6u;
        dst += 6u;
    }
}

/* 0x00159C: Clear Pattern Load Cue (PLC) buffer at 0xFFFFF4E0 (45 longwords) */
void as_plc_clear(md_system_t *sys) {
    for (uint32_t i = 0; i <= 0x2Cu; ++i) {
        md_write32(sys, AS_RAM_PLC_BUFFER + i * 4u, 0u);
    }
}
