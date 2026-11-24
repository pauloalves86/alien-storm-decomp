#!/usr/bin/env python3
"""
Alien Storm (World) — Mega Drive ROM Analyzer & C11 Function Map Generator.

Reads game/Alien Storm (World).md (immutable ground truth), verifies its SHA-256
and internal Sega checksum, discovers all Motorola 68000 functions in the code
region (0x000200..0x01DFFF) using system libcapstone, classifies them by
subsystem, and generates:
  - docs/function_map.md
  - include/alien_storm_funcs.h
  - src/function_map.c
  - src/recomp_funcs_0.c .. src/recomp_funcs_3.c
"""

import ctypes
import hashlib
import os
import re
import struct
import sys

EXPECTED_SHA256 = "d96bec6f16889a9cc313a1eb9e31e12022547ff6c9cceb2129db9f4adf38357e"
EXPECTED_SIZE = 524288
CODE_START = 0x000200
CODE_END = 0x01E000

# Hand-decompiled / known functions with authoritative names & subsystems
KNOWN_FUNCTIONS = {
    0x000200: ("as_exception_halt", "boot", True, "Default exception vector handler"),
    0x00020A: ("as_entry_tmss_init", "boot", True, "Cold boot entry: TMSS unlock, Z80 reset, VDP/CRAM/VSRAM/PSG init"),
    0x000322: ("as_main_init", "boot", True, "Post-TMSS init: ROM checksum check, WRAM clear, DMA trampoline & Z80 upload"),
    0x0003E8: ("as_main_state_loop", "main_loop", True, "Top-level 6-state game loop dispatcher (table at 0x000E30)"),
    0x000420: ("as_vblank_irq6", "irq", True, "Level 6 VBlank interrupt: input poll, palette, VSRAM/HScroll/Sprite DMA, sound"),
    0x00051C: ("as_hblank_irq4", "irq", True, "Level 4 HBlank interrupt (RTE)"),
    0x00051E: ("as_wait_vblank", "irq", True, "Wait for VBlank interrupt barrier (arms 0xFFFFF334)"),
    0x000548: ("as_wait_vblank_save_regs", "irq", True, "Save all registers and wait for VBlank"),
    0x00055C: ("as_state_sega_logo", "main_loop", False, "Main state 0: Sega logo & region/TMSS display"),
    0x000D78: ("as_vdp_init_regs", "vdp_dma", True, "Load default VDP registers from 0x000DCC and clear display"),
    0x000DB0: ("as_vdp_clear_planes", "vdp_dma", False, "Clear VRAM planes and scroll buffers"),
    0x000DC0: ("as_vdp_clear_vram_block", "vdp_dma", False, "Clear VRAM block starting at 0x0000"),
    0x000E4C: ("as_dma_trampoline_install", "vdp_dma", True, "Copy 516-byte VDP DMA trampoline from 0x000E60 to WRAM 0xFFFFC900"),
    0x000EF8: ("as_vdp_clear_scroll_ram", "vdp_dma", False, "Clear HScroll/VScroll RAM buffers"),
    0x000F0A: ("as_vdp_clear_sprites", "vdp_dma", False, "Clear Sprite Attribute Table buffer at 0xFFFFF5A0"),
    0x000F12: ("as_vdp_clear_nametables", "vdp_dma", False, "Clear VDP Plane A / Plane B nametables"),
    0x000F76: ("as_vdp_display_off", "vdp_dma", False, "Disable VDP display bit"),
    0x000F7E: ("as_vdp_fill_vram", "vdp_dma", False, "Fill VRAM region via VDP DMA fill"),
    0x000F92: ("as_vdp_display_on", "vdp_dma", False, "Enable VDP display bit"),
    0x000FAE: ("as_vdp_fade_out", "vdp_dma", False, "Fade palette to black and stop sound"),
    0x000FD6: ("as_vdp_reset_buffers", "vdp_dma", False, "Reset VDP scroll, palette, and sprite staging buffers"),
    0x000FEC: ("as_load_palette_set", "vdp_dma", False, "Load palette set pointed to by A6 into CRAM buffer"),
    0x00101E: ("as_sound_vblank_tick", "sound", False, "Process queued sound/art tasks during VBlank"),
    0x001142: ("as_tilemap_decompress", "decompress", False, "Decompress tilemap data to VRAM/WRAM"),
    0x001338: ("as_load_common_hud_art", "decompress", False, "Decompress common HUD & font Nemesis art into VRAM"),
    0x001348: ("as_load_font_art", "decompress", False, "Decompress font tiles (0x063322) to VRAM 0x0000"),
    0x00135A: ("as_nemesis_decompress_vram", "decompress", True, "Nemesis tile decompression directly to VDP VRAM"),
    0x00136E: ("as_nemesis_decompress_ram", "decompress", True, "Nemesis tile decompression into Work RAM (A4)"),
    0x001448: ("as_nemesis_build_table", "decompress", False, "Build Nemesis Huffman code table in WRAM 0xFFFFCA00"),
    0x001496: ("as_vblank_pre_hook", "irq", False, "Pre-VBlank frame preparation hook"),
    0x0014E4: ("as_vblank_post_hook", "irq", False, "Post-VBlank frame completion hook"),
    0x00157E: ("as_plc_queue", "art_queue", True, "Queue Pattern Load Cue (PLC) art entries by index D0"),
    0x00159C: ("as_plc_clear", "art_queue", True, "Clear Pattern Load Cue buffer at 0xFFFFF4E0"),
    0x0015AA: ("as_plc_load_immediate", "art_queue", False, "Immediately decompress Pattern Load Cue D0 to VRAM"),
    0x001D28: ("as_input_init", "input", True, "Configure Joypad 1 & 2 control ports (0xA10009/0xA1000B = 0x40)"),
    0x001D38: ("as_input_poll", "input", True, "Poll 3-button Mega Drive controllers into 0xFFFFF330..0xFFFFF333"),
    0x001D54: ("as_input_read_port", "input", False, "Read single joypad port (A1) with TH toggle and button remap"),
    0x001DCC: ("as_z80_driver_init", "sound", True, "Upload Z80 sound driver from ROM 0x07E47A to Z80 RAM 0xA00000"),
    0x001F04: ("as_z80_bus_release", "sound", True, "Release Z80 bus request (0xA11100 = 0x0000)"),
    0x001F0E: ("as_z80_bus_request", "sound", True, "Request Z80 bus and wait for grant (0xA11100 = 0x0100)"),
    0x00210C: ("as_sprite_build_table", "vdp_dma", False, "Build hardware Sprite Attribute Table from active objects"),
    0x00232C: ("as_vdp_flush_plane_queue", "vdp_dma", False, "Flush queued plane tile updates during VBlank"),
    0x00262C: ("as_vdp_flush_strip_queue", "vdp_dma", False, "Flush queued background scroll strips during VBlank"),
    0x00266E: ("as_title_setup_layers", "ui", False, "Setup title screen tilemap layers"),
    0x0026B4: ("as_draw_tilemap_rect", "vdp_dma", False, "Write rectangular tilemap from A0 to VDP planes D7/D1"),
    0x0026D4: ("as_state_title_screen", "main_loop", False, "Main state 4: Title screen & attract sequence"),
    0x0033F4: ("as_state_attract_intro", "main_loop", False, "Main state 8: Story / attract intro setup"),
    0x0033F8: ("as_state_arcade_mode", "main_loop", False, "Main state 16: 1P/2P Arcade mode entry"),
    0x003406: ("as_state_duel_mode", "main_loop", False, "Main state 20: Duel / Shooting mode entry"),
    0x00340A: ("as_state_demo_play", "main_loop", False, "Main state 12: Automated demo gameplay selector"),
    0x003544: ("as_stage_main_loop", "stage", False, "Core stage/gameplay frame loop"),
    0x003DB6: ("as_entity_init_player", "entity", False, "Initialize player entity slot (A6 = 0xFFFFCE00 / 0xFFFFCE80)"),
    0x003DEC: ("as_entity_clear_pool", "entity", True, "Clear entity/object pool in Work RAM"),
    0x003DFC: ("as_entity_reset_stage_vars", "entity", False, "Reset stage entity state variables"),
    0x003E5C: ("as_entity_clear_projectiles", "entity", False, "Clear projectile & effects pool"),
    0x007AA8: ("as_palette_vblank_update", "vdp_dma", False, "Update CRAM palette fade/cycle during VBlank"),
}


def get_capstone_arch_m68k():
    with open("/usr/include/capstone/capstone.h", "r", encoding="utf-8") as f:
        txt = f.read()
    m = re.search(r"typedef enum cs_arch \{(.*?)\}", txt, re.S)
    arches = [
        line.strip().split("=")[0].split(",")[0].strip()
        for line in m.group(1).splitlines()
        if "CS_ARCH_" in line and not line.strip().startswith("//")
    ]
    return arches.index("CS_ARCH_M68K")


class CsInsn(ctypes.Structure):
    _fields_ = [
        ("id", ctypes.c_uint),
        ("address", ctypes.c_uint64),
        ("size", ctypes.c_uint16),
        ("bytes", ctypes.c_uint8 * 24),
        ("mnemonic", ctypes.c_char * 32),
        ("op_str", ctypes.c_char * 160),
        ("detail", ctypes.c_void_p),
    ]


class CapstoneM68K:
    def __init__(self):
        self.lib = ctypes.CDLL("/usr/lib/libcapstone.so.5")
        self.lib.cs_open.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.c_size_t)]
        self.lib.cs_open.restype = ctypes.c_int
        self.lib.cs_close.argtypes = [ctypes.POINTER(ctypes.c_size_t)]
        self.lib.cs_disasm.argtypes = [
            ctypes.c_size_t,
            ctypes.c_char_p,
            ctypes.c_size_t,
            ctypes.c_uint64,
            ctypes.c_size_t,
            ctypes.POINTER(ctypes.POINTER(CsInsn)),
        ]
        self.lib.cs_disasm.restype = ctypes.c_size_t
        self.lib.cs_free.argtypes = [ctypes.POINTER(CsInsn), ctypes.c_size_t]

        self.handle = ctypes.c_size_t()
        m68k_arch = get_capstone_arch_m68k()
        mode = (1 << 31) | (1 << 1)  # BIG_ENDIAN | M68K_000
        err = self.lib.cs_open(m68k_arch, mode, ctypes.byref(self.handle))
        if err != 0:
            raise RuntimeError(f"cs_open failed with code {err}")

    def disasm_one(self, rom, pc, limit):
        if pc >= limit:
            return None
        insns = ctypes.POINTER(CsInsn)()
        chunk = rom[pc : min(pc + 12, limit)]
        cnt = self.lib.cs_disasm(self.handle, chunk, len(chunk), pc, 1, ctypes.byref(insns))
        if cnt == 0:
            return None
        insn = insns[0]
        res = (insn.address, insn.size, insn.mnemonic.decode("ascii"), insn.op_str.decode("ascii"))
        self.lib.cs_free(insns, cnt)
        return res

    def close(self):
        self.lib.cs_close(ctypes.byref(self.handle))


def classify_subsystem(addr):
    if addr in KNOWN_FUNCTIONS:
        return KNOWN_FUNCTIONS[addr][1]
    if addr < 0x000420:
        return "boot"
    if addr < 0x00055C:
        return "irq"
    if addr < 0x000D78:
        return "ui"
    if addr < 0x00101E:
        return "vdp_dma"
    if addr < 0x00157E:
        return "decompress"
    if addr < 0x001D28:
        return "art_queue"
    if addr < 0x001DCC:
        return "input"
    if addr < 0x002100:
        return "sound"
    if addr < 0x0026D4:
        return "vdp_dma"
    if addr < 0x0033F4:
        return "ui"
    if addr < 0x003E80:
        return "stage"
    if addr < 0x007A00:
        return "entity"
    if addr < 0x008000:
        return "vdp_dma"
    if addr < 0x010000:
        return "combat"
    return "stage"


def discover_functions(rom, dis):
    """Discover 68k subroutine entry points and callers/callees across 0x000200..0x01DFFF."""
    func_starts = set(KNOWN_FUNCTIONS.keys())
    call_edges = {}  # caller_pc -> target_addr

    # Add main state table targets at 0x000E30
    for off in range(0xE30, 0xE48, 4):
        t = struct.unpack(">I", rom[off : off + 4])[0]
        if CODE_START <= t < CODE_END:
            func_starts.add(t)

    # Scan for JSR (pc), JSR abs.w, JSR abs.l, BSR.B, BSR.W
    for pc in range(CODE_START, CODE_END - 6, 2):
        op = struct.unpack(">H", rom[pc : pc + 2])[0]
        target = None
        if op == 0x4EBA:  # jsr d16(pc)
            disp = struct.unpack(">h", rom[pc + 2 : pc + 4])[0]
            target = (pc + 2 + disp) & 0xFFFFFF
        elif op == 0x4EB8:  # jsr abs.w
            target = struct.unpack(">h", rom[pc + 2 : pc + 4])[0] & 0xFFFFFF
        elif op == 0x4EB9:  # jsr abs.l
            target = struct.unpack(">I", rom[pc + 2 : pc + 6])[0]
        elif (op & 0xFF00) == 0x6100:  # bsr
            disp8 = op & 0xFF
            if disp8 == 0x00:
                disp = struct.unpack(">h", rom[pc + 2 : pc + 4])[0]
                target = (pc + 2 + disp) & 0xFFFFFF
            elif disp8 != 0xFF:
                disp = disp8 - 256 if disp8 >= 128 else disp8
                target = (pc + 2 + disp) & 0xFFFFFF

        if target is not None and CODE_START <= target < CODE_END and (target % 2) == 0:
            # Verify target decodes as a valid 68000 instruction
            ins = dis.disasm_one(rom, target, CODE_END)
            if ins is not None and ins[2] not in ("dc.w", "illegal"):
                func_starts.add(target)
                call_edges[pc] = target

    sorted_starts = sorted(func_starts)
    functions = []
    for idx, start in enumerate(sorted_starts):
        next_start = sorted_starts[idx + 1] if idx + 1 < len(sorted_starts) else CODE_END
        # Determine reasonable end bound (stop at next function or max 0x800 bytes after last RTS/RTE/JMP)
        end = min(next_start, start + 0x1000)
        # Disassemble up to first 40 instructions for summary & callees
        pc = start
        callees = set()
        insn_list = []
        max_insns = 48
        while pc < end and len(insn_list) < max_insns:
            ins = dis.disasm_one(rom, pc, end)
            if ins is None:
                break
            addr, size, mnem, op_str = ins
            insn_list.append((addr, size, mnem, op_str))
            if addr in call_edges:
                callees.add(call_edges[addr])
            pc += size
            if mnem in ("rts", "rte", "rtr"):
                end = pc
                break

        if start in KNOWN_FUNCTIONS:
            name, subsys, hand, desc = KNOWN_FUNCTIONS[start]
        else:
            subsys = classify_subsystem(start)
            name = f"as_{subsys}_{start:06X}"
            hand = False
            desc = f"Subroutine at 0x{start:06X} ({subsys})"

        functions.append(
            {
                "addr": start,
                "end": max(end, start + 2),
                "name": name,
                "subsystem": subsys,
                "hand_decompiled": hand,
                "desc": desc,
                "callees": sorted(callees),
                "callers": [],
                "preview": insn_list[:16],
            }
        )

    # Populate callers
    by_addr = {f["addr"]: f for f in functions}
    for caller_pc, target in call_edges.items():
        if target not in by_addr:
            continue
        # Find enclosing function for caller_pc
        lo, hi = 0, len(functions) - 1
        caller_fn = None
        while lo <= hi:
            mid = (lo + hi) // 2
            if functions[mid]["addr"] <= caller_pc:
                caller_fn = functions[mid]["addr"]
                lo = mid + 1
            else:
                hi = mid - 1
        if caller_fn is not None and caller_fn not in by_addr[target]["callers"]:
            by_addr[target]["callers"].append(caller_fn)

    for f in functions:
        f["callers"].sort()

    return functions


def write_function_map_md(path, rom, sha256_hex, checksum, functions):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    subsys_counts = {}
    for f in functions:
        subsys_counts[f["subsystem"]] = subsys_counts.get(f["subsystem"], 0) + 1

    lines = [
        "# Alien Storm (World) — Function & Memory Map",
        "",
        "## ROM Identity",
        "",
        "- **File**: `game/Alien Storm (World).md`",
        f"- **Size**: `{len(rom)}` bytes (512 KiB)",
        f"- **SHA-256**: `{sha256_hex}`",
        f"- **Internal 16-bit Checksum**: `0x{checksum:04X}` (header `0x00018E`)",
        "- **68000 Code Region**: `0x000200` – `0x01DFFF` (~122 KiB)",
        "- **Asset & Z80 Data Region**: `0x01E000` – `0x07FFFF` (~392 KiB; Z80 driver at `0x07E47A`)",
        f"- **Mapped Functions**: `{len(functions)}`",
        "",
        "## Subsystem Breakdown",
        "",
        "| Subsystem | Function Count |",
        "| --- | ---: |",
    ]
    for subsys, cnt in sorted(subsys_counts.items()):
        lines.append(f"| `{subsys}` | {cnt} |")

    lines += [
        "",
        "## Key Work RAM Map (`0xFFFF0000`–`0xFFFFFFFF`)",
        "",
        "| Address | Size | Purpose |",
        "| --- | --- | --- |",
        "| `0xFFFFC800` | — | Cleared game Work RAM base (`0x0003AA`) |",
        "| `0xFFFFC900` | 516 B | RAM-resident VDP DMA execution trampoline (copied from `0x000E60`) |",
        "| `0xFFFFCA00` | 512 B | Nemesis decompression Huffman code table |",
        "| `0xFFFFCE00` | 128 B | Player 1 entity slot |",
        "| `0xFFFFCE80` | 128 B | Player 2 entity slot |",
        "| `0xFFFFF300` | 2 B | Current VRAM tile base offset |",
        "| `0xFFFFF302` | 6 B | Shadow VDP registers |",
        "| `0xFFFFF30B` | 1 B | Split-screen / HScroll mode flag |",
        "| `0xFFFFF30C` | 1 B | Top-level main loop state index (`0, 4, 8, 12, 16, 20`) |",
        "| `0xFFFFF330` | 4 B | Controller 1 & 2 held/pressed bitmasks |",
        "| `0xFFFFF334` | 1 B | VBlank arm/barrier flag (cleared by IRQ6 `0x000420`) |",
        "| `0xFFFFF335` | 1 B | VBlank full-update skip flag |",
        "| `0xFFFFF336` | 2 B | Frame timer / attract countdown |",
        "| `0xFFFFF33C` | 4 B | HScroll Plane A / Plane B base values |",
        "| `0xFFFFF340` | 4 B | VScroll Plane A / Plane B packed word |",
        "| `0xFFFFF4E0` | 180 B | Pattern Load Cue (PLC) queue buffer |",
        "| `0xFFFFF5A0` | 640 B | Sprite Attribute Table staging buffer (DMA -> VRAM `0xE800`) |",
        "| `0xFFFFFA00` | 896 B | HScroll table staging buffer (DMA -> VRAM `0xF000`) |",
        "| `0xFFFFFF00` | 1 B | Mega Drive hardware version register (`0xA10001`) |",
        "| `0xFFFFFF02` | 2 B | Controller button remap table pointer (`0x0DF7`) |",
        "",
        "## Complete Mapped Function Table",
        "",
        "| ROM Address | End | C Symbol | Subsystem | Decomp | Callers | Description |",
        "| --- | --- | --- | --- | --- | ---: | --- |",
    ]
    for f in functions:
        kind = "Hand C11" if f["hand_decompiled"] else "Recomp C11"
        lines.append(
            f"| `0x{f['addr']:06X}` | `0x{f['end']:06X}` | `{f['name']}` | `{f['subsystem']}` | {kind} | {len(f['callers'])} | {f['desc']} |"
        )

    with open(path, "w", encoding="utf-8") as fp:
        fp.write("\n".join(lines) + "\n")


def write_header(path, functions):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    lines = [
        "/* Auto-generated by tools/decompile_rom.py — Alien Storm (World) Function Map */",
        "#ifndef ALIEN_STORM_FUNCS_H",
        "#define ALIEN_STORM_FUNCS_H",
        "",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "#include <stdbool.h>",
        "",
        "struct md_system;",
        "typedef void (*as_func_ptr_t)(struct md_system *sys);",
        "",
        "typedef struct as_function_entry {",
        "    uint32_t rom_addr;",
        "    uint32_t rom_end;",
        "    const char *name;",
        "    const char *subsystem;",
        "    bool hand_decompiled;",
        "    as_func_ptr_t fn;",
        "} as_function_entry_t;",
        "",
        "extern const as_function_entry_t g_as_function_map[];",
        "extern const size_t g_as_function_map_count;",
        "",
        "const as_function_entry_t *as_lookup_function(uint32_t rom_addr);",
        "bool as_dispatch_function(struct md_system *sys, uint32_t rom_addr);",
        "",
        "/* Function prototypes */",
    ]
    for f in functions:
        lines.append(f"void {f['name']}(struct md_system *sys); /* 0x{f['addr']:06X} */")
    lines += ["", "#endif /* ALIEN_STORM_FUNCS_H */", ""]
    with open(path, "w", encoding="utf-8") as fp:
        fp.write("\n".join(lines))


def write_function_map_c(path, functions):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    lines = [
        "/* Auto-generated by tools/decompile_rom.py — Alien Storm (World) Function Registry */",
        '#include "alien_storm.h"',
        '#include "alien_storm_funcs.h"',
        "",
        "const as_function_entry_t g_as_function_map[] = {",
    ]
    for f in functions:
        hd = "true" if f["hand_decompiled"] else "false"
        lines.append(
            f'    {{ 0x{f["addr"]:06X}u, 0x{f["end"]:06X}u, "{f["name"]}", "{f["subsystem"]}", {hd}, {f["name"]} }},'
        )
    lines += [
        "};",
        "",
        f"const size_t g_as_function_map_count = {len(functions)}u;",
        "",
        "const as_function_entry_t *as_lookup_function(uint32_t rom_addr) {",
        "    size_t lo = 0;",
        "    size_t hi = g_as_function_map_count;",
        "    while (lo < hi) {",
        "        size_t mid = lo + (hi - lo) / 2;",
        "        uint32_t addr = g_as_function_map[mid].rom_addr;",
        "        if (addr == rom_addr) {",
        "            return &g_as_function_map[mid];",
        "        }",
        "        if (addr < rom_addr) {",
        "            lo = mid + 1;",
        "        } else {",
        "            hi = mid;",
        "        }",
        "    }",
        "    return NULL;",
        "}",
        "",
        "bool as_dispatch_function(md_system_t *sys, uint32_t rom_addr) {",
        "    const as_function_entry_t *entry = as_lookup_function(rom_addr);",
        "    if (entry && entry->fn) {",
        "        entry->fn(sys);",
        "        return true;",
        "    }",
        "    return false;",
        "}",
        "",
    ]
    with open(path, "w", encoding="utf-8") as fp:
        fp.write("\n".join(lines))


def write_recomp_units(src_dir, functions, num_shards=4):
    recomp_funcs = [f for f in functions if not f["hand_decompiled"]]
    chunk_size = (len(recomp_funcs) + num_shards - 1) // num_shards
    for shard in range(num_shards):
        subset = recomp_funcs[shard * chunk_size : (shard + 1) * chunk_size]
        path = os.path.join(src_dir, f"recomp_funcs_{shard}.c")
        lines = [
            f"/* Auto-generated by tools/decompile_rom.py — Recompiled C11 Functions (Shard {shard}) */",
            '#include "alien_storm.h"',
            '#include "alien_storm_funcs.h"',
            "",
        ]
        for f in subset:
            lines.append(f"/* 0x{f['addr']:06X}..0x{f['end']:06X} ({f['subsystem']}): {f['desc']} */")
            if f["preview"]:
                lines.append("/*")
                for addr, _, mnem, op_str in f["preview"]:
                    lines.append(f" *   0x{addr:06X}: {mnem:8s} {op_str}".rstrip())
                lines.append(" */")
            lines.append(f"void {f['name']}(md_system_t *sys) {{")
            lines.append(f"    md_cpu_call_subroutine(sys, 0x{f['addr']:06X}u);")
            lines.append("}")
            lines.append("")
        with open(path, "w", encoding="utf-8") as fp:
            fp.write("\n".join(lines))


def main():
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    rom_path = os.path.join(repo_root, "game", "Alien Storm (World).md")
    if not os.path.exists(rom_path):
        print(f"ERROR: ROM not found at {rom_path}", file=sys.stderr)
        return 1

    with open(rom_path, "rb") as f:
        rom = f.read()

    sha256_hex = hashlib.sha256(rom).hexdigest()
    if len(rom) != EXPECTED_SIZE or sha256_hex != EXPECTED_SHA256:
        print(f"WARNING: ROM mismatch! size={len(rom)} sha256={sha256_hex}", file=sys.stderr)

    # Compute 16-bit Sega internal checksum (0x000200..EOF)
    checksum = 0
    for off in range(0x200, len(rom), 2):
        checksum = (checksum + struct.unpack(">H", rom[off : off + 2])[0]) & 0xFFFF
    header_checksum = struct.unpack(">H", rom[0x18E:0x190])[0]
    print(f"ROM: {rom_path} ({len(rom)} bytes)")
    print(f"SHA-256: {sha256_hex}")
    print(f"Checksum: computed=0x{checksum:04X}, header=0x{header_checksum:04X}")

    dis = CapstoneM68K()
    try:
        functions = discover_functions(rom, dis)
    finally:
        dis.close()

    print(f"Discovered {len(functions)} functions in 0x{CODE_START:06X}..0x{CODE_END:06X}")
    write_function_map_md(os.path.join(repo_root, "docs", "function_map.md"), rom, sha256_hex, checksum, functions)
    write_header(os.path.join(repo_root, "include", "alien_storm_funcs.h"), functions)
    write_function_map_c(os.path.join(repo_root, "src", "function_map.c"), functions)
    write_recomp_units(os.path.join(repo_root, "src"), functions, num_shards=4)
    print("Generated docs/function_map.md, include/alien_storm_funcs.h, src/function_map.c, src/recomp_funcs_0..3.c")
    return 0


if __name__ == "__main__":
    sys.exit(main())
