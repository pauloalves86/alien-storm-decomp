#include "alien_storm.h"
#include "alien_storm_funcs.h"

/*
 * Decompiled Entity & Actor Pool Manager (0x003DEC).
 */

/* 0x003DEC: Clear main entity pool in Work RAM */
void as_entity_clear_pool(md_system_t *sys) {
    md_cpu_call_subroutine(sys, 0x003DECu);
}
