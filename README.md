# Alien Storm (Sega Mega Drive) — C11 Decompilation & Native Port

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

Decompilation and native C11 port of **Alien Storm (World)** for the Sega Mega Drive / Genesis, built with **CMake**, **Ninja**, and **SDL3**.

## Supported ROM Dump

Place your legal dump of the game inside the `game/` directory. The ROM can also be zipped (`.zip`): the game reads the ROM inside it. The project verifies the ROM against the following canonical metadata:

| Property | Value |
| --- | --- |
| **File Path** | `game/Alien Storm (World).md` |
| **Size** | `524,288` bytes (512 KiB) |
| **SHA-256** | `d96bec6f16889a9cc313a1eb9e31e12022547ff6c9cceb2129db9f4adf38357e` |
| **Internal Checksum** | `0xAAB5` (header `0x00018E`) |
| **Header Console** | `SEGA MEGA DRIVE` |
| **Copyright / Serial** | `(C)SEGA 1991.JUN` / `MK 00001121-00` (Regions `JUE`) |

> **Note:** The original ROM in `game/` is treated as immutable ground truth and is never modified by the build or tools.

## Project Structure

- `game/` — Original Mega Drive ROM dump (`Alien Storm (World).md`).
- `include/` — Public C11 headers (`alien_storm.h`, `md_vdp.h`, `alien_storm_funcs.h`).
- `src/` — Pure C11 decompiled game modules, complete 405-function registry, Mega Drive hardware/VDP/audio runtime, and SDL3 frontend:
  - `boot.c` — TMSS unlock (`0x00020A`), ROM checksum check, WRAM/hardware init (`0x000322`).
  - `interrupts.c` — VBlank (`0x000420`), HBlank (`0x00051C`), and frame sync (`0x00051E`).
  - `main_loop.c` — Top-level 6-state dispatcher (`0x0003E8`, state table `0x000E30`).
  - `vdp_dma.c` — VDP register initialization (`0x000D78`) and RAM DMA trampoline installer (`0x000E4C` -> `0xFFFFC900`).
  - `decompress.c` — Nemesis tile decompression (`0x00135A`, `0x00136E`) and Pattern Load Cue queue (`0x00157E`, `0x00159C`).
  - `input.c` — 3-button Mega Drive controller polling & button remap (`0x001D28`, `0x001D38`).
  - `sound.c` — Z80 sound driver upload (`0x001DCC` from `0x07E47A`) and Z80 bus control (`0x001F04`, `0x001F0E`).
  - `entities.c` — Entity/object pool management (`0x003DEC`).
  - `function_map.c` & `recomp_funcs_0..3.c` — Complete registry and C11 entry points for all 405 mapped 68000 functions (`0x000200–0x01DFFF`).
  - `md_bus.c`, `md_vdp.c`, `md_audio.c`, `m68k_exec.c`, `rom.c`, `platform_sdl.c`, `main.c` — Native runtime & SDL3 desktop host.
- `tools/decompile_rom.py` — Capstone-based Motorola 68000 analyzer & C11 function map generator.
- `docs/function_map.md` — Complete function inventory, subsystem breakdown, and Work RAM map.
- `tests/test_alien_storm.c` — Automated CTest verification suite.

## Prerequisites

- **C11 compiler**: GCC or Clang
- **CMake** (>= 3.21)
- **Ninja**
- **SDL3** (3.2 or newer) development libraries (`SDL3`)
- **Python 3** + system `libcapstone` (only needed if regenerating the function map via `tools/decompile_rom.py`)

## Steps to Compile & Run (CMake + Ninja)

1. **(Optional) Regenerate the function map and C11 stubs from the ROM:**
   ```bash
   python3 tools/decompile_rom.py
   ```

2. **Configure the build with CMake and Ninja:**
   ```bash
   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   ```

3. **Compile:**
   ```bash
   cmake --build build
   ```

4. **Run the automated verification tests:**
   ```bash
   ctest --test-dir build --output-on-failure
   ```

5. **Run the playable native desktop build (opens the interactive Launcher):**
   ```bash
   ./build/alien_storm
   ```
   The launcher lets you type/paste/drag-and-drop a ROM path or open the native system file selector (`kdialog` / `zenity`), verifies the ROM's SHA-256 and checksum live, lets you choose window resolution (`2x–5x`) or fullscreen, toggle the mods/texture-pack slot, and saves your settings to `~/.config/alien-storm/config.ini`.

### Useful CLI Options

```bash
# Skip the launcher and boot directly into the game at 4x scale
./build/alien_storm --no-launcher --scale 4

# Keep config.ini in a folder of your choice instead of ~/.config/alien-storm
./build/alien_storm --data ./recompdata

# List all 405 mapped functions
./build/alien_storm --dump-funcs

# Run headless for 600 frames and capture a 320x224 BMP screenshot
./build/alien_storm --headless --frames 600 --screenshot build/title.bmp

# Experimental widescreen (400x224, about 16:9)
./build/alien_storm --widescreen
```

### Widescreen (experimental, off by default)

`--widescreen` (or `widescreen=1` in `config.ini`, or the launcher's WIDESCREEN button) draws
stages 40 pixels wider on each side. Title, menus and other 320-pixel screens stay 4:3 with
black bars. The level streamer is patched to draw scenery further ahead, and at the start
and end of a level the view slides inward instead of showing past its edge
(`src/widescreen.c`). Sprites are drawn across the whole wide view, and enemies that enter
from off screen are placed 80 pixels further out so they walk in rather than appear in the
side areas. Players can walk up to 32 pixels from the wide view's edges, the same margin
the original keeps. In the first-person rail shooter the view stays centered (no sliding)
and the crosshair can aim across the whole wide view. The auto-running sections show the
extra width behind the player (on the left), where the scenery is already drawn. Mission
presentations stay 4:3, as they are framed for 320 pixels. The special attack's screen
flash is drawn for 320 pixels too: the side areas repeat its edge columns, so they change together with the screen edges. The status bar stays centered. Enemy behaviour is unchanged: enemies still
start attacking at the same distance from the original screen edges.

Settings live in `config.ini` in the game's config folder: `~/.config/alien-storm` on Linux,
`%APPDATA%\alien-storm` on Windows, `~/Library/Application Support/alien-storm` on macOS, or
the folder given with `--data <dir>`. Each run writes a log to `logs/alien_storm.log` there. The last 5 runs are kept as `alien_storm.1.log` … `alien_storm.4.log`.

When started from RecompLauncher's Big Picture mode (`RECOMPLAUNCHER_MODE=bigpicture`), the
game opens full screen; your saved window setting is left as it is.

### Release packages

Pushing a tag like `v1.0.0` runs `.github/workflows/build.yml`, which builds on Linux (in
Ubuntu 22.04, for an old glibc), Windows and macOS, and publishes a GitHub release with:

- `alien-storm-v1.0.0-Linux-x86_64.tar.gz` and `alien-storm-v1.0.0-Linux-x86_64.AppImage`
  (the same folder, packed both ways)
- `alien-storm-v1.0.0-Windows-x64.zip`
- `alien-storm-v1.0.0-macOS-arm64.zip`

Each has the game, its SDL3 library and `recomplauncher.json` at the top, as
[RecompLauncher](https://recomplauncher.com) expects. No game files are packaged. A tag with a
`-` in it (`v1.1.0-beta.1`) is published as a pre-release. Every push and pull request runs the
same builds without publishing.

To package locally:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DAS_BUNDLE_SDL3=ON -DAS_RELEASE_VERSION=v1.0.0
cmake --build build --target package
```

## Recomp Achievements

The game supports [Recomp Achievements](https://github.com/elripalda/RecompAchievements)
(SDK vendored in `third_party/rl-achievements`, free for games under its own license). When
RecompLauncher starts it with achievements on, it connects and checks the list's memory rules
every frame; otherwise it does nothing.

For list authors: the console is `md`, and rule addresses are offsets into the Mega Drive's 64 KB
work RAM, `0x0000`–`0xFFFF` = 68000 address `0xFF0000`–`0xFFFFFF`, in the console's own big-endian
byte order (so use `0xI`/`0xG` for 16/32-bit values). For example, `0xIC900=h4EB9` is true once
the game has installed its DMA trampoline at `0xFFFFC900`. Named RAM addresses are in
`include/alien_storm.h` and `docs/function_map.md`.

## Controls (Player 1)

| Mega Drive Input | Keyboard | Gamepad |
| --- | --- | --- |
| **D-Pad** | Arrow Keys or `W/A/S/D` | D-Pad / Left Stick |
| **A** | `Z` or `J` | `X` |
| **B** | `X` or `K` | `A` |
| **C** | `C` or `L` | `B` |
| **Start** | `Enter` or `Space` | `Start` |
| **Quit** | `Esc` | `Back` + `Start` together |
