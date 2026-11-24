# Alien Storm (World) — Function & Memory Map

## ROM Identity

- **File**: `game/Alien Storm (World).md`
- **Size**: `524288` bytes (512 KiB)
- **SHA-256**: `d96bec6f16889a9cc313a1eb9e31e12022547ff6c9cceb2129db9f4adf38357e`
- **Internal 16-bit Checksum**: `0xAAB5` (header `0x00018E`)
- **68000 Code Region**: `0x000200` – `0x01DFFF` (~122 KiB)
- **Asset & Z80 Data Region**: `0x01E000` – `0x07FFFF` (~392 KiB; Z80 driver at `0x07E47A`)
- **Mapped Functions**: `405`

## Subsystem Breakdown

| Subsystem | Function Count |
| --- | ---: |
| `art_queue` | 3 |
| `boot` | 3 |
| `combat` | 48 |
| `decompress` | 19 |
| `entity` | 121 |
| `input` | 3 |
| `irq` | 7 |
| `main_loop` | 7 |
| `sound` | 15 |
| `stage` | 101 |
| `ui` | 25 |
| `vdp_dma` | 53 |

## Key Work RAM Map (`0xFFFF0000`–`0xFFFFFFFF`)

| Address | Size | Purpose |
| --- | --- | --- |
| `0xFFFFC800` | — | Cleared game Work RAM base (`0x0003AA`) |
| `0xFFFFC900` | 516 B | RAM-resident VDP DMA execution trampoline (copied from `0x000E60`) |
| `0xFFFFCA00` | 512 B | Nemesis decompression Huffman code table |
| `0xFFFFCE00` | 128 B | Player 1 entity slot |
| `0xFFFFCE80` | 128 B | Player 2 entity slot |
| `0xFFFFF300` | 2 B | Current VRAM tile base offset |
| `0xFFFFF302` | 6 B | Shadow VDP registers |
| `0xFFFFF30B` | 1 B | Split-screen / HScroll mode flag |
| `0xFFFFF30C` | 1 B | Top-level main loop state index (`0, 4, 8, 12, 16, 20`) |
| `0xFFFFF330` | 4 B | Controller 1 & 2 held/pressed bitmasks |
| `0xFFFFF334` | 1 B | VBlank arm/barrier flag (cleared by IRQ6 `0x000420`) |
| `0xFFFFF335` | 1 B | VBlank full-update skip flag |
| `0xFFFFF336` | 2 B | Frame timer / attract countdown |
| `0xFFFFF33C` | 4 B | HScroll Plane A / Plane B base values |
| `0xFFFFF340` | 4 B | VScroll Plane A / Plane B packed word |
| `0xFFFFF4E0` | 180 B | Pattern Load Cue (PLC) queue buffer |
| `0xFFFFF5A0` | 640 B | Sprite Attribute Table staging buffer (DMA -> VRAM `0xE800`) |
| `0xFFFFFA00` | 896 B | HScroll table staging buffer (DMA -> VRAM `0xF000`) |
| `0xFFFFFF00` | 1 B | Mega Drive hardware version register (`0xA10001`) |
| `0xFFFFFF02` | 2 B | Controller button remap table pointer (`0x0DF7`) |

## Complete Mapped Function Table

| ROM Address | End | C Symbol | Subsystem | Decomp | Callers | Description |
| --- | --- | --- | --- | --- | ---: | --- |
| `0x000200` | `0x00020A` | `as_exception_halt` | `boot` | Hand C11 | 0 | Default exception vector handler |
| `0x00020A` | `0x000322` | `as_entry_tmss_init` | `boot` | Hand C11 | 0 | Cold boot entry: TMSS unlock, Z80 reset, VDP/CRAM/VSRAM/PSG init |
| `0x000322` | `0x0003E8` | `as_main_init` | `boot` | Hand C11 | 0 | Post-TMSS init: ROM checksum check, WRAM clear, DMA trampoline & Z80 upload |
| `0x0003E8` | `0x000420` | `as_main_state_loop` | `main_loop` | Hand C11 | 0 | Top-level 6-state game loop dispatcher (table at 0x000E30) |
| `0x000420` | `0x00051C` | `as_vblank_irq6` | `irq` | Hand C11 | 0 | Level 6 VBlank interrupt: input poll, palette, VSRAM/HScroll/Sprite DMA, sound |
| `0x00051C` | `0x00051E` | `as_hblank_irq4` | `irq` | Hand C11 | 0 | Level 4 HBlank interrupt (RTE) |
| `0x00051E` | `0x000524` | `as_wait_vblank` | `irq` | Hand C11 | 12 | Wait for VBlank interrupt barrier (arms 0xFFFFF334) |
| `0x000524` | `0x000548` | `as_irq_000524` | `irq` | Recomp C11 | 3 | Subroutine at 0x000524 (irq) |
| `0x000548` | `0x00055C` | `as_wait_vblank_save_regs` | `irq` | Hand C11 | 1 | Save all registers and wait for VBlank |
| `0x00055C` | `0x000772` | `as_state_sega_logo` | `main_loop` | Recomp C11 | 0 | Main state 0: Sega logo & region/TMSS display |
| `0x000772` | `0x00078C` | `as_ui_000772` | `ui` | Recomp C11 | 1 | Subroutine at 0x000772 (ui) |
| `0x00078C` | `0x0007BC` | `as_ui_00078C` | `ui` | Recomp C11 | 1 | Subroutine at 0x00078C (ui) |
| `0x000862` | `0x0008A0` | `as_ui_000862` | `ui` | Recomp C11 | 1 | Subroutine at 0x000862 (ui) |
| `0x0008A0` | `0x0008B0` | `as_ui_0008A0` | `ui` | Recomp C11 | 1 | Subroutine at 0x0008A0 (ui) |
| `0x0008C0` | `0x0008CC` | `as_ui_0008C0` | `ui` | Recomp C11 | 1 | Subroutine at 0x0008C0 (ui) |
| `0x000D78` | `0x000DB0` | `as_vdp_init_regs` | `vdp_dma` | Hand C11 | 7 | Load default VDP registers from 0x000DCC and clear display |
| `0x000DB0` | `0x000DC0` | `as_vdp_clear_planes` | `vdp_dma` | Recomp C11 | 3 | Clear VRAM planes and scroll buffers |
| `0x000DC0` | `0x000E4C` | `as_vdp_clear_vram_block` | `vdp_dma` | Recomp C11 | 1 | Clear VRAM block starting at 0x0000 |
| `0x000E4C` | `0x000E60` | `as_dma_trampoline_install` | `vdp_dma` | Hand C11 | 1 | Copy 516-byte VDP DMA trampoline from 0x000E60 to WRAM 0xFFFFC900 |
| `0x000EF8` | `0x000F0A` | `as_vdp_clear_scroll_ram` | `vdp_dma` | Recomp C11 | 1 | Clear HScroll/VScroll RAM buffers |
| `0x000F0A` | `0x000F12` | `as_vdp_clear_sprites` | `vdp_dma` | Recomp C11 | 3 | Clear Sprite Attribute Table buffer at 0xFFFFF5A0 |
| `0x000F12` | `0x000F2A` | `as_vdp_clear_nametables` | `vdp_dma` | Recomp C11 | 1 | Clear VDP Plane A / Plane B nametables |
| `0x000F2A` | `0x000F64` | `as_vdp_dma_000F2A` | `vdp_dma` | Recomp C11 | 6 | Subroutine at 0x000F2A (vdp_dma) |
| `0x000F76` | `0x000F7E` | `as_vdp_display_off` | `vdp_dma` | Recomp C11 | 1 | Disable VDP display bit |
| `0x000F7E` | `0x000F92` | `as_vdp_fill_vram` | `vdp_dma` | Recomp C11 | 1 | Fill VRAM region via VDP DMA fill |
| `0x000F92` | `0x000FA8` | `as_vdp_display_on` | `vdp_dma` | Recomp C11 | 2 | Enable VDP display bit |
| `0x000FA8` | `0x000FAE` | `as_vdp_dma_000FA8` | `vdp_dma` | Recomp C11 | 4 | Subroutine at 0x000FA8 (vdp_dma) |
| `0x000FAE` | `0x000FC8` | `as_vdp_fade_out` | `vdp_dma` | Recomp C11 | 8 | Fade palette to black and stop sound |
| `0x000FC8` | `0x000FD6` | `as_vdp_dma_000FC8` | `vdp_dma` | Recomp C11 | 6 | Subroutine at 0x000FC8 (vdp_dma) |
| `0x000FD6` | `0x000FEC` | `as_vdp_reset_buffers` | `vdp_dma` | Recomp C11 | 3 | Reset VDP scroll, palette, and sprite staging buffers |
| `0x000FEC` | `0x000FFA` | `as_load_palette_set` | `vdp_dma` | Recomp C11 | 3 | Load palette set pointed to by A6 into CRAM buffer |
| `0x000FFA` | `0x001010` | `as_vdp_dma_000FFA` | `vdp_dma` | Recomp C11 | 9 | Subroutine at 0x000FFA (vdp_dma) |
| `0x001010` | `0x00101E` | `as_vdp_dma_001010` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x001010 (vdp_dma) |
| `0x00101E` | `0x001054` | `as_sound_vblank_tick` | `sound` | Recomp C11 | 1 | Process queued sound/art tasks during VBlank |
| `0x001054` | `0x00107A` | `as_decompress_001054` | `decompress` | Recomp C11 | 12 | Subroutine at 0x001054 (decompress) |
| `0x001082` | `0x001098` | `as_decompress_001082` | `decompress` | Recomp C11 | 3 | Subroutine at 0x001082 (decompress) |
| `0x001098` | `0x0010A8` | `as_decompress_001098` | `decompress` | Recomp C11 | 1 | Subroutine at 0x001098 (decompress) |
| `0x0010A8` | `0x0010DA` | `as_decompress_0010A8` | `decompress` | Recomp C11 | 2 | Subroutine at 0x0010A8 (decompress) |
| `0x0010DA` | `0x001142` | `as_decompress_0010DA` | `decompress` | Recomp C11 | 1 | Subroutine at 0x0010DA (decompress) |
| `0x001142` | `0x001170` | `as_tilemap_decompress` | `decompress` | Recomp C11 | 1 | Decompress tilemap data to VRAM/WRAM |
| `0x001170` | `0x0011AC` | `as_decompress_001170` | `decompress` | Recomp C11 | 1 | Subroutine at 0x001170 (decompress) |
| `0x0011AC` | `0x00126A` | `as_decompress_0011AC` | `decompress` | Recomp C11 | 12 | Subroutine at 0x0011AC (decompress) |
| `0x00126A` | `0x00131A` | `as_decompress_00126A` | `decompress` | Recomp C11 | 1 | Subroutine at 0x00126A (decompress) |
| `0x00131A` | `0x00132A` | `as_decompress_00131A` | `decompress` | Recomp C11 | 1 | Subroutine at 0x00131A (decompress) |
| `0x00132A` | `0x001338` | `as_decompress_00132A` | `decompress` | Recomp C11 | 2 | Subroutine at 0x00132A (decompress) |
| `0x001338` | `0x001348` | `as_load_common_hud_art` | `decompress` | Recomp C11 | 5 | Decompress common HUD & font Nemesis art into VRAM |
| `0x001348` | `0x00135A` | `as_load_font_art` | `decompress` | Recomp C11 | 4 | Decompress font tiles (0x063322) to VRAM 0x0000 |
| `0x00135A` | `0x00136E` | `as_nemesis_decompress_vram` | `decompress` | Hand C11 | 12 | Nemesis tile decompression directly to VDP VRAM |
| `0x00136E` | `0x0013A4` | `as_nemesis_decompress_ram` | `decompress` | Hand C11 | 3 | Nemesis tile decompression into Work RAM (A4) |
| `0x0013A4` | `0x0013E6` | `as_decompress_0013A4` | `decompress` | Recomp C11 | 1 | Subroutine at 0x0013A4 (decompress) |
| `0x0013E6` | `0x001426` | `as_decompress_0013E6` | `decompress` | Recomp C11 | 1 | Subroutine at 0x0013E6 (decompress) |
| `0x001448` | `0x001452` | `as_nemesis_build_table` | `decompress` | Recomp C11 | 2 | Build Nemesis Huffman code table in WRAM 0xFFFFCA00 |
| `0x001496` | `0x0014E4` | `as_vblank_pre_hook` | `irq` | Recomp C11 | 1 | Pre-VBlank frame preparation hook |
| `0x0014E4` | `0x00154A` | `as_vblank_post_hook` | `irq` | Recomp C11 | 0 | Post-VBlank frame completion hook |
| `0x00155A` | `0x00157E` | `as_decompress_00155A` | `decompress` | Recomp C11 | 3 | Subroutine at 0x00155A (decompress) |
| `0x00157E` | `0x00159C` | `as_plc_queue` | `art_queue` | Hand C11 | 2 | Queue Pattern Load Cue (PLC) art entries by index D0 |
| `0x00159C` | `0x0015AA` | `as_plc_clear` | `art_queue` | Hand C11 | 3 | Clear Pattern Load Cue buffer at 0xFFFFF4E0 |
| `0x0015AA` | `0x0015DA` | `as_plc_load_immediate` | `art_queue` | Recomp C11 | 6 | Immediately decompress Pattern Load Cue D0 to VRAM |
| `0x001D28` | `0x001D38` | `as_input_init` | `input` | Hand C11 | 1 | Configure Joypad 1 & 2 control ports (0xA10009/0xA1000B = 0x40) |
| `0x001D38` | `0x001D54` | `as_input_poll` | `input` | Hand C11 | 1 | Poll 3-button Mega Drive controllers into 0xFFFFF330..0xFFFFF333 |
| `0x001D54` | `0x001DCC` | `as_input_read_port` | `input` | Recomp C11 | 1 | Read single joypad port (A1) with TH toggle and button remap |
| `0x001DCC` | `0x001E8E` | `as_z80_driver_init` | `sound` | Hand C11 | 2 | Upload Z80 sound driver from ROM 0x07E47A to Z80 RAM 0xA00000 |
| `0x001E8E` | `0x001EA8` | `as_sound_001E8E` | `sound` | Recomp C11 | 1 | Subroutine at 0x001E8E (sound) |
| `0x001EB4` | `0x001EC8` | `as_sound_001EB4` | `sound` | Recomp C11 | 1 | Subroutine at 0x001EB4 (sound) |
| `0x001EC8` | `0x001EFC` | `as_sound_001EC8` | `sound` | Recomp C11 | 53 | Subroutine at 0x001EC8 (sound) |
| `0x001EFC` | `0x001F04` | `as_sound_001EFC` | `sound` | Recomp C11 | 1 | Subroutine at 0x001EFC (sound) |
| `0x001F04` | `0x001F0E` | `as_z80_bus_release` | `sound` | Hand C11 | 4 | Release Z80 bus request (0xA11100 = 0x0000) |
| `0x001F0E` | `0x001F1A` | `as_z80_bus_request` | `sound` | Hand C11 | 5 | Request Z80 bus and wait for grant (0xA11100 = 0x0100) |
| `0x001F1A` | `0x001F26` | `as_sound_001F1A` | `sound` | Recomp C11 | 1 | Subroutine at 0x001F1A (sound) |
| `0x001F26` | `0x001F54` | `as_sound_001F26` | `sound` | Recomp C11 | 1 | Subroutine at 0x001F26 (sound) |
| `0x001FAC` | `0x001FBC` | `as_sound_001FAC` | `sound` | Recomp C11 | 2 | Subroutine at 0x001FAC (sound) |
| `0x001FD6` | `0x001FF4` | `as_sound_001FD6` | `sound` | Recomp C11 | 1 | Subroutine at 0x001FD6 (sound) |
| `0x001FF4` | `0x002002` | `as_sound_001FF4` | `sound` | Recomp C11 | 1 | Subroutine at 0x001FF4 (sound) |
| `0x00206C` | `0x00208E` | `as_sound_00206C` | `sound` | Recomp C11 | 1 | Subroutine at 0x00206C (sound) |
| `0x0020E2` | `0x00210C` | `as_sound_0020E2` | `sound` | Recomp C11 | 1 | Subroutine at 0x0020E2 (sound) |
| `0x00210C` | `0x002130` | `as_sprite_build_table` | `vdp_dma` | Recomp C11 | 15 | Build hardware Sprite Attribute Table from active objects |
| `0x002130` | `0x0021CE` | `as_vdp_dma_002130` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x002130 (vdp_dma) |
| `0x0021CE` | `0x0021D0` | `as_vdp_dma_0021CE` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x0021CE (vdp_dma) |
| `0x0021D0` | `0x0021EE` | `as_vdp_dma_0021D0` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x0021D0 (vdp_dma) |
| `0x0021EE` | `0x0022C4` | `as_vdp_dma_0021EE` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x0021EE (vdp_dma) |
| `0x0022C4` | `0x002310` | `as_vdp_dma_0022C4` | `vdp_dma` | Recomp C11 | 12 | Subroutine at 0x0022C4 (vdp_dma) |
| `0x00232C` | `0x00234C` | `as_vdp_flush_plane_queue` | `vdp_dma` | Recomp C11 | 1 | Flush queued plane tile updates during VBlank |
| `0x002362` | `0x00239C` | `as_vdp_dma_002362` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x002362 (vdp_dma) |
| `0x00239C` | `0x0023CA` | `as_vdp_dma_00239C` | `vdp_dma` | Recomp C11 | 3 | Subroutine at 0x00239C (vdp_dma) |
| `0x0023CA` | `0x0023CE` | `as_vdp_dma_0023CA` | `vdp_dma` | Recomp C11 | 29 | Subroutine at 0x0023CA (vdp_dma) |
| `0x0023CE` | `0x0023DC` | `as_vdp_dma_0023CE` | `vdp_dma` | Recomp C11 | 11 | Subroutine at 0x0023CE (vdp_dma) |
| `0x0023DC` | `0x0023EA` | `as_vdp_dma_0023DC` | `vdp_dma` | Recomp C11 | 11 | Subroutine at 0x0023DC (vdp_dma) |
| `0x0023EA` | `0x0023F8` | `as_vdp_dma_0023EA` | `vdp_dma` | Recomp C11 | 5 | Subroutine at 0x0023EA (vdp_dma) |
| `0x0023FC` | `0x002410` | `as_vdp_dma_0023FC` | `vdp_dma` | Recomp C11 | 8 | Subroutine at 0x0023FC (vdp_dma) |
| `0x002410` | `0x002424` | `as_vdp_dma_002410` | `vdp_dma` | Recomp C11 | 18 | Subroutine at 0x002410 (vdp_dma) |
| `0x002424` | `0x002438` | `as_vdp_dma_002424` | `vdp_dma` | Recomp C11 | 14 | Subroutine at 0x002424 (vdp_dma) |
| `0x002438` | `0x00245E` | `as_vdp_dma_002438` | `vdp_dma` | Recomp C11 | 3 | Subroutine at 0x002438 (vdp_dma) |
| `0x002468` | `0x002472` | `as_vdp_dma_002468` | `vdp_dma` | Recomp C11 | 9 | Subroutine at 0x002468 (vdp_dma) |
| `0x002472` | `0x00248C` | `as_vdp_dma_002472` | `vdp_dma` | Recomp C11 | 14 | Subroutine at 0x002472 (vdp_dma) |
| `0x0024A6` | `0x0024D0` | `as_vdp_dma_0024A6` | `vdp_dma` | Recomp C11 | 3 | Subroutine at 0x0024A6 (vdp_dma) |
| `0x0024D0` | `0x0024E4` | `as_vdp_dma_0024D0` | `vdp_dma` | Recomp C11 | 8 | Subroutine at 0x0024D0 (vdp_dma) |
| `0x0024E4` | `0x0024FA` | `as_vdp_dma_0024E4` | `vdp_dma` | Recomp C11 | 7 | Subroutine at 0x0024E4 (vdp_dma) |
| `0x0024FA` | `0x002582` | `as_vdp_dma_0024FA` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x0024FA (vdp_dma) |
| `0x002596` | `0x00262C` | `as_vdp_dma_002596` | `vdp_dma` | Recomp C11 | 5 | Subroutine at 0x002596 (vdp_dma) |
| `0x00262C` | `0x00264C` | `as_vdp_flush_strip_queue` | `vdp_dma` | Recomp C11 | 1 | Flush queued background scroll strips during VBlank |
| `0x00264C` | `0x002656` | `as_vdp_dma_00264C` | `vdp_dma` | Recomp C11 | 2 | Subroutine at 0x00264C (vdp_dma) |
| `0x002656` | `0x00265C` | `as_vdp_dma_002656` | `vdp_dma` | Recomp C11 | 3 | Subroutine at 0x002656 (vdp_dma) |
| `0x00265C` | `0x00266E` | `as_vdp_dma_00265C` | `vdp_dma` | Recomp C11 | 3 | Subroutine at 0x00265C (vdp_dma) |
| `0x00266E` | `0x002674` | `as_title_setup_layers` | `ui` | Recomp C11 | 1 | Setup title screen tilemap layers |
| `0x002674` | `0x0026B4` | `as_vdp_dma_002674` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x002674 (vdp_dma) |
| `0x0026B4` | `0x0026D4` | `as_draw_tilemap_rect` | `vdp_dma` | Recomp C11 | 1 | Write rectangular tilemap from A0 to VDP planes D7/D1 |
| `0x0026D4` | `0x0027A4` | `as_state_title_screen` | `main_loop` | Recomp C11 | 0 | Main state 4: Title screen & attract sequence |
| `0x002912` | `0x00291C` | `as_ui_002912` | `ui` | Recomp C11 | 1 | Subroutine at 0x002912 (ui) |
| `0x00291C` | `0x002974` | `as_ui_00291C` | `ui` | Recomp C11 | 1 | Subroutine at 0x00291C (ui) |
| `0x002990` | `0x0029BE` | `as_ui_002990` | `ui` | Recomp C11 | 3 | Subroutine at 0x002990 (ui) |
| `0x0029E8` | `0x0029F8` | `as_ui_0029E8` | `ui` | Recomp C11 | 1 | Subroutine at 0x0029E8 (ui) |
| `0x002C1A` | `0x002CA6` | `as_ui_002C1A` | `ui` | Recomp C11 | 1 | Subroutine at 0x002C1A (ui) |
| `0x002CA6` | `0x002EA2` | `as_ui_002CA6` | `ui` | Recomp C11 | 2 | Subroutine at 0x002CA6 (ui) |
| `0x002EA2` | `0x002ED8` | `as_ui_002EA2` | `ui` | Recomp C11 | 1 | Subroutine at 0x002EA2 (ui) |
| `0x002ED8` | `0x002EEA` | `as_ui_002ED8` | `ui` | Recomp C11 | 1 | Subroutine at 0x002ED8 (ui) |
| `0x002EEA` | `0x002F28` | `as_ui_002EEA` | `ui` | Recomp C11 | 2 | Subroutine at 0x002EEA (ui) |
| `0x002F28` | `0x002F86` | `as_ui_002F28` | `ui` | Recomp C11 | 2 | Subroutine at 0x002F28 (ui) |
| `0x002F86` | `0x002FB2` | `as_ui_002F86` | `ui` | Recomp C11 | 2 | Subroutine at 0x002F86 (ui) |
| `0x002FB2` | `0x002FBE` | `as_ui_002FB2` | `ui` | Recomp C11 | 1 | Subroutine at 0x002FB2 (ui) |
| `0x002FBE` | `0x002FDA` | `as_ui_002FBE` | `ui` | Recomp C11 | 4 | Subroutine at 0x002FBE (ui) |
| `0x0032A8` | `0x00331E` | `as_ui_0032A8` | `ui` | Recomp C11 | 1 | Subroutine at 0x0032A8 (ui) |
| `0x00331E` | `0x003328` | `as_ui_00331E` | `ui` | Recomp C11 | 1 | Subroutine at 0x00331E (ui) |
| `0x003328` | `0x003336` | `as_ui_003328` | `ui` | Recomp C11 | 1 | Subroutine at 0x003328 (ui) |
| `0x003336` | `0x003342` | `as_ui_003336` | `ui` | Recomp C11 | 1 | Subroutine at 0x003336 (ui) |
| `0x003350` | `0x00339E` | `as_ui_003350` | `ui` | Recomp C11 | 1 | Subroutine at 0x003350 (ui) |
| `0x00339E` | `0x0033F4` | `as_ui_00339E` | `ui` | Recomp C11 | 5 | Subroutine at 0x00339E (ui) |
| `0x0033F4` | `0x0033F8` | `as_state_attract_intro` | `main_loop` | Recomp C11 | 0 | Main state 8: Story / attract intro setup |
| `0x0033F8` | `0x003406` | `as_state_arcade_mode` | `main_loop` | Recomp C11 | 0 | Main state 16: 1P/2P Arcade mode entry |
| `0x003406` | `0x00340A` | `as_state_duel_mode` | `main_loop` | Recomp C11 | 0 | Main state 20: Duel / Shooting mode entry |
| `0x00340A` | `0x003544` | `as_state_demo_play` | `main_loop` | Recomp C11 | 0 | Main state 12: Automated demo gameplay selector |
| `0x003544` | `0x0035D8` | `as_stage_main_loop` | `stage` | Recomp C11 | 0 | Core stage/gameplay frame loop |
| `0x0035D8` | `0x0035EE` | `as_stage_0035D8` | `stage` | Recomp C11 | 1 | Subroutine at 0x0035D8 (stage) |
| `0x003846` | `0x0038BE` | `as_stage_003846` | `stage` | Recomp C11 | 1 | Subroutine at 0x003846 (stage) |
| `0x0038BE` | `0x003926` | `as_stage_0038BE` | `stage` | Recomp C11 | 1 | Subroutine at 0x0038BE (stage) |
| `0x003926` | `0x003944` | `as_stage_003926` | `stage` | Recomp C11 | 1 | Subroutine at 0x003926 (stage) |
| `0x003AE0` | `0x003AE8` | `as_stage_003AE0` | `stage` | Recomp C11 | 2 | Subroutine at 0x003AE0 (stage) |
| `0x003B28` | `0x003B58` | `as_stage_003B28` | `stage` | Recomp C11 | 1 | Subroutine at 0x003B28 (stage) |
| `0x003B58` | `0x003BEE` | `as_stage_003B58` | `stage` | Recomp C11 | 2 | Subroutine at 0x003B58 (stage) |
| `0x003BEE` | `0x003BFE` | `as_stage_003BEE` | `stage` | Recomp C11 | 2 | Subroutine at 0x003BEE (stage) |
| `0x003BFE` | `0x003C10` | `as_stage_003BFE` | `stage` | Recomp C11 | 1 | Subroutine at 0x003BFE (stage) |
| `0x003C10` | `0x003C64` | `as_stage_003C10` | `stage` | Recomp C11 | 1 | Subroutine at 0x003C10 (stage) |
| `0x003C98` | `0x003CA6` | `as_stage_003C98` | `stage` | Recomp C11 | 1 | Subroutine at 0x003C98 (stage) |
| `0x003CA6` | `0x003CB2` | `as_stage_003CA6` | `stage` | Recomp C11 | 1 | Subroutine at 0x003CA6 (stage) |
| `0x003CB2` | `0x003CD0` | `as_stage_003CB2` | `stage` | Recomp C11 | 2 | Subroutine at 0x003CB2 (stage) |
| `0x003CD0` | `0x003D38` | `as_stage_003CD0` | `stage` | Recomp C11 | 1 | Subroutine at 0x003CD0 (stage) |
| `0x003D38` | `0x003DA2` | `as_stage_003D38` | `stage` | Recomp C11 | 1 | Subroutine at 0x003D38 (stage) |
| `0x003DA2` | `0x003DB6` | `as_stage_003DA2` | `stage` | Recomp C11 | 1 | Subroutine at 0x003DA2 (stage) |
| `0x003DB6` | `0x003DC2` | `as_entity_init_player` | `entity` | Recomp C11 | 1 | Initialize player entity slot (A6 = 0xFFFFCE00 / 0xFFFFCE80) |
| `0x003DC2` | `0x003DEC` | `as_stage_003DC2` | `stage` | Recomp C11 | 1 | Subroutine at 0x003DC2 (stage) |
| `0x003DEC` | `0x003DF4` | `as_entity_clear_pool` | `entity` | Hand C11 | 5 | Clear entity/object pool in Work RAM |
| `0x003DF4` | `0x003DFC` | `as_stage_003DF4` | `stage` | Recomp C11 | 1 | Subroutine at 0x003DF4 (stage) |
| `0x003DFC` | `0x003E42` | `as_entity_reset_stage_vars` | `entity` | Recomp C11 | 2 | Reset stage entity state variables |
| `0x003E42` | `0x003E5C` | `as_stage_003E42` | `stage` | Recomp C11 | 1 | Subroutine at 0x003E42 (stage) |
| `0x003E5C` | `0x003E78` | `as_entity_clear_projectiles` | `entity` | Recomp C11 | 7 | Clear projectile & effects pool |
| `0x003E78` | `0x003E80` | `as_stage_003E78` | `stage` | Recomp C11 | 1 | Subroutine at 0x003E78 (stage) |
| `0x003E80` | `0x003E94` | `as_entity_003E80` | `entity` | Recomp C11 | 6 | Subroutine at 0x003E80 (entity) |
| `0x003E94` | `0x003F3A` | `as_entity_003E94` | `entity` | Recomp C11 | 2 | Subroutine at 0x003E94 (entity) |
| `0x003F3A` | `0x003F98` | `as_entity_003F3A` | `entity` | Recomp C11 | 1 | Subroutine at 0x003F3A (entity) |
| `0x003FC2` | `0x0041C6` | `as_entity_003FC2` | `entity` | Recomp C11 | 1 | Subroutine at 0x003FC2 (entity) |
| `0x0041C6` | `0x0041E0` | `as_entity_0041C6` | `entity` | Recomp C11 | 1 | Subroutine at 0x0041C6 (entity) |
| `0x0041E0` | `0x0042AE` | `as_entity_0041E0` | `entity` | Recomp C11 | 1 | Subroutine at 0x0041E0 (entity) |
| `0x0042AE` | `0x00443C` | `as_entity_0042AE` | `entity` | Recomp C11 | 1 | Subroutine at 0x0042AE (entity) |
| `0x00443C` | `0x00446C` | `as_entity_00443C` | `entity` | Recomp C11 | 1 | Subroutine at 0x00443C (entity) |
| `0x004516` | `0x004538` | `as_entity_004516` | `entity` | Recomp C11 | 1 | Subroutine at 0x004516 (entity) |
| `0x004584` | `0x0045A0` | `as_entity_004584` | `entity` | Recomp C11 | 1 | Subroutine at 0x004584 (entity) |
| `0x0045A0` | `0x0045BE` | `as_entity_0045A0` | `entity` | Recomp C11 | 1 | Subroutine at 0x0045A0 (entity) |
| `0x0045BE` | `0x0045F4` | `as_entity_0045BE` | `entity` | Recomp C11 | 1 | Subroutine at 0x0045BE (entity) |
| `0x0045F6` | `0x004656` | `as_entity_0045F6` | `entity` | Recomp C11 | 1 | Subroutine at 0x0045F6 (entity) |
| `0x004656` | `0x004670` | `as_entity_004656` | `entity` | Recomp C11 | 1 | Subroutine at 0x004656 (entity) |
| `0x004670` | `0x004682` | `as_entity_004670` | `entity` | Recomp C11 | 1 | Subroutine at 0x004670 (entity) |
| `0x00471A` | `0x004738` | `as_entity_00471A` | `entity` | Recomp C11 | 1 | Subroutine at 0x00471A (entity) |
| `0x004D44` | `0x004D52` | `as_entity_004D44` | `entity` | Recomp C11 | 1 | Subroutine at 0x004D44 (entity) |
| `0x004E14` | `0x004F40` | `as_entity_004E14` | `entity` | Recomp C11 | 1 | Subroutine at 0x004E14 (entity) |
| `0x004F40` | `0x004F5A` | `as_entity_004F40` | `entity` | Recomp C11 | 1 | Subroutine at 0x004F40 (entity) |
| `0x004F64` | `0x004FB4` | `as_entity_004F64` | `entity` | Recomp C11 | 1 | Subroutine at 0x004F64 (entity) |
| `0x004FB4` | `0x004FEC` | `as_entity_004FB4` | `entity` | Recomp C11 | 1 | Subroutine at 0x004FB4 (entity) |
| `0x004FEC` | `0x005068` | `as_entity_004FEC` | `entity` | Recomp C11 | 1 | Subroutine at 0x004FEC (entity) |
| `0x005090` | `0x0050BE` | `as_entity_005090` | `entity` | Recomp C11 | 1 | Subroutine at 0x005090 (entity) |
| `0x0050BE` | `0x0050F6` | `as_entity_0050BE` | `entity` | Recomp C11 | 1 | Subroutine at 0x0050BE (entity) |
| `0x00518E` | `0x0051DE` | `as_entity_00518E` | `entity` | Recomp C11 | 1 | Subroutine at 0x00518E (entity) |
| `0x0052B2` | `0x0052F8` | `as_entity_0052B2` | `entity` | Recomp C11 | 1 | Subroutine at 0x0052B2 (entity) |
| `0x0052F8` | `0x005310` | `as_entity_0052F8` | `entity` | Recomp C11 | 1 | Subroutine at 0x0052F8 (entity) |
| `0x005310` | `0x005340` | `as_entity_005310` | `entity` | Recomp C11 | 1 | Subroutine at 0x005310 (entity) |
| `0x00537A` | `0x0055A4` | `as_entity_00537A` | `entity` | Recomp C11 | 1 | Subroutine at 0x00537A (entity) |
| `0x0055A4` | `0x0055D0` | `as_entity_0055A4` | `entity` | Recomp C11 | 3 | Subroutine at 0x0055A4 (entity) |
| `0x0055D0` | `0x0055DC` | `as_entity_0055D0` | `entity` | Recomp C11 | 4 | Subroutine at 0x0055D0 (entity) |
| `0x0055DC` | `0x005610` | `as_entity_0055DC` | `entity` | Recomp C11 | 3 | Subroutine at 0x0055DC (entity) |
| `0x0056A0` | `0x0056DE` | `as_entity_0056A0` | `entity` | Recomp C11 | 1 | Subroutine at 0x0056A0 (entity) |
| `0x0056DE` | `0x00573C` | `as_entity_0056DE` | `entity` | Recomp C11 | 1 | Subroutine at 0x0056DE (entity) |
| `0x0057AC` | `0x0057FA` | `as_entity_0057AC` | `entity` | Recomp C11 | 5 | Subroutine at 0x0057AC (entity) |
| `0x0057FA` | `0x005806` | `as_entity_0057FA` | `entity` | Recomp C11 | 2 | Subroutine at 0x0057FA (entity) |
| `0x005806` | `0x005824` | `as_entity_005806` | `entity` | Recomp C11 | 1 | Subroutine at 0x005806 (entity) |
| `0x005854` | `0x00585C` | `as_entity_005854` | `entity` | Recomp C11 | 1 | Subroutine at 0x005854 (entity) |
| `0x00585C` | `0x005888` | `as_entity_00585C` | `entity` | Recomp C11 | 1 | Subroutine at 0x00585C (entity) |
| `0x00588C` | `0x0058B4` | `as_entity_00588C` | `entity` | Recomp C11 | 1 | Subroutine at 0x00588C (entity) |
| `0x0058B4` | `0x0058C6` | `as_entity_0058B4` | `entity` | Recomp C11 | 1 | Subroutine at 0x0058B4 (entity) |
| `0x0058C6` | `0x0058D8` | `as_entity_0058C6` | `entity` | Recomp C11 | 1 | Subroutine at 0x0058C6 (entity) |
| `0x0059C8` | `0x005A24` | `as_entity_0059C8` | `entity` | Recomp C11 | 2 | Subroutine at 0x0059C8 (entity) |
| `0x005A24` | `0x005A42` | `as_entity_005A24` | `entity` | Recomp C11 | 1 | Subroutine at 0x005A24 (entity) |
| `0x005C14` | `0x005D3C` | `as_entity_005C14` | `entity` | Recomp C11 | 1 | Subroutine at 0x005C14 (entity) |
| `0x005D3C` | `0x005D78` | `as_entity_005D3C` | `entity` | Recomp C11 | 1 | Subroutine at 0x005D3C (entity) |
| `0x005D78` | `0x005DC6` | `as_entity_005D78` | `entity` | Recomp C11 | 1 | Subroutine at 0x005D78 (entity) |
| `0x005DEE` | `0x005E1E` | `as_entity_005DEE` | `entity` | Recomp C11 | 1 | Subroutine at 0x005DEE (entity) |
| `0x005E70` | `0x005E78` | `as_entity_005E70` | `entity` | Recomp C11 | 1 | Subroutine at 0x005E70 (entity) |
| `0x005E78` | `0x005F46` | `as_entity_005E78` | `entity` | Recomp C11 | 1 | Subroutine at 0x005E78 (entity) |
| `0x005F46` | `0x005FFC` | `as_entity_005F46` | `entity` | Recomp C11 | 1 | Subroutine at 0x005F46 (entity) |
| `0x005FFC` | `0x006194` | `as_entity_005FFC` | `entity` | Recomp C11 | 1 | Subroutine at 0x005FFC (entity) |
| `0x006194` | `0x0061C8` | `as_entity_006194` | `entity` | Recomp C11 | 1 | Subroutine at 0x006194 (entity) |
| `0x0061C8` | `0x0061DE` | `as_entity_0061C8` | `entity` | Recomp C11 | 1 | Subroutine at 0x0061C8 (entity) |
| `0x0061DE` | `0x006216` | `as_entity_0061DE` | `entity` | Recomp C11 | 4 | Subroutine at 0x0061DE (entity) |
| `0x006216` | `0x00627C` | `as_entity_006216` | `entity` | Recomp C11 | 4 | Subroutine at 0x006216 (entity) |
| `0x00627C` | `0x006294` | `as_entity_00627C` | `entity` | Recomp C11 | 2 | Subroutine at 0x00627C (entity) |
| `0x006294` | `0x0062DC` | `as_entity_006294` | `entity` | Recomp C11 | 2 | Subroutine at 0x006294 (entity) |
| `0x0062DC` | `0x006304` | `as_entity_0062DC` | `entity` | Recomp C11 | 2 | Subroutine at 0x0062DC (entity) |
| `0x006304` | `0x006324` | `as_entity_006304` | `entity` | Recomp C11 | 2 | Subroutine at 0x006304 (entity) |
| `0x00635C` | `0x0063AE` | `as_entity_00635C` | `entity` | Recomp C11 | 3 | Subroutine at 0x00635C (entity) |
| `0x0063AE` | `0x0063BE` | `as_entity_0063AE` | `entity` | Recomp C11 | 1 | Subroutine at 0x0063AE (entity) |
| `0x0063BE` | `0x0063D4` | `as_entity_0063BE` | `entity` | Recomp C11 | 10 | Subroutine at 0x0063BE (entity) |
| `0x0063D4` | `0x0063DE` | `as_entity_0063D4` | `entity` | Recomp C11 | 5 | Subroutine at 0x0063D4 (entity) |
| `0x0063DE` | `0x006400` | `as_entity_0063DE` | `entity` | Recomp C11 | 2 | Subroutine at 0x0063DE (entity) |
| `0x006400` | `0x006442` | `as_entity_006400` | `entity` | Recomp C11 | 3 | Subroutine at 0x006400 (entity) |
| `0x006442` | `0x00644C` | `as_entity_006442` | `entity` | Recomp C11 | 2 | Subroutine at 0x006442 (entity) |
| `0x00649E` | `0x0064DA` | `as_entity_00649E` | `entity` | Recomp C11 | 1 | Subroutine at 0x00649E (entity) |
| `0x0064DA` | `0x00654A` | `as_entity_0064DA` | `entity` | Recomp C11 | 1 | Subroutine at 0x0064DA (entity) |
| `0x00654E` | `0x0065A2` | `as_entity_00654E` | `entity` | Recomp C11 | 2 | Subroutine at 0x00654E (entity) |
| `0x0065A2` | `0x0065FE` | `as_entity_0065A2` | `entity` | Recomp C11 | 9 | Subroutine at 0x0065A2 (entity) |
| `0x00660A` | `0x006676` | `as_entity_00660A` | `entity` | Recomp C11 | 3 | Subroutine at 0x00660A (entity) |
| `0x006676` | `0x00667E` | `as_entity_006676` | `entity` | Recomp C11 | 1 | Subroutine at 0x006676 (entity) |
| `0x00667E` | `0x0066DE` | `as_entity_00667E` | `entity` | Recomp C11 | 1 | Subroutine at 0x00667E (entity) |
| `0x0066E2` | `0x006708` | `as_entity_0066E2` | `entity` | Recomp C11 | 39 | Subroutine at 0x0066E2 (entity) |
| `0x006708` | `0x0067AE` | `as_entity_006708` | `entity` | Recomp C11 | 23 | Subroutine at 0x006708 (entity) |
| `0x0067AE` | `0x0067B2` | `as_entity_0067AE` | `entity` | Recomp C11 | 3 | Subroutine at 0x0067AE (entity) |
| `0x0067B2` | `0x0067C0` | `as_entity_0067B2` | `entity` | Recomp C11 | 1 | Subroutine at 0x0067B2 (entity) |
| `0x0067C0` | `0x00684A` | `as_entity_0067C0` | `entity` | Recomp C11 | 18 | Subroutine at 0x0067C0 (entity) |
| `0x00684A` | `0x006854` | `as_entity_00684A` | `entity` | Recomp C11 | 1 | Subroutine at 0x00684A (entity) |
| `0x006854` | `0x00686A` | `as_entity_006854` | `entity` | Recomp C11 | 3 | Subroutine at 0x006854 (entity) |
| `0x00686A` | `0x0068E0` | `as_entity_00686A` | `entity` | Recomp C11 | 2 | Subroutine at 0x00686A (entity) |
| `0x0068E0` | `0x006978` | `as_entity_0068E0` | `entity` | Recomp C11 | 9 | Subroutine at 0x0068E0 (entity) |
| `0x006978` | `0x0069FC` | `as_entity_006978` | `entity` | Recomp C11 | 4 | Subroutine at 0x006978 (entity) |
| `0x006A3A` | `0x006A72` | `as_entity_006A3A` | `entity` | Recomp C11 | 11 | Subroutine at 0x006A3A (entity) |
| `0x006A72` | `0x006A9C` | `as_entity_006A72` | `entity` | Recomp C11 | 21 | Subroutine at 0x006A72 (entity) |
| `0x006A9C` | `0x006B58` | `as_entity_006A9C` | `entity` | Recomp C11 | 2 | Subroutine at 0x006A9C (entity) |
| `0x006B58` | `0x006B60` | `as_entity_006B58` | `entity` | Recomp C11 | 1 | Subroutine at 0x006B58 (entity) |
| `0x006B60` | `0x006B88` | `as_entity_006B60` | `entity` | Recomp C11 | 9 | Subroutine at 0x006B60 (entity) |
| `0x006B88` | `0x006BA0` | `as_entity_006B88` | `entity` | Recomp C11 | 6 | Subroutine at 0x006B88 (entity) |
| `0x006CEE` | `0x006DD6` | `as_entity_006CEE` | `entity` | Recomp C11 | 1 | Subroutine at 0x006CEE (entity) |
| `0x006DD6` | `0x006E06` | `as_entity_006DD6` | `entity` | Recomp C11 | 1 | Subroutine at 0x006DD6 (entity) |
| `0x006E06` | `0x006E2C` | `as_entity_006E06` | `entity` | Recomp C11 | 1 | Subroutine at 0x006E06 (entity) |
| `0x006E2C` | `0x006E80` | `as_entity_006E2C` | `entity` | Recomp C11 | 2 | Subroutine at 0x006E2C (entity) |
| `0x006E88` | `0x006F18` | `as_entity_006E88` | `entity` | Recomp C11 | 2 | Subroutine at 0x006E88 (entity) |
| `0x006F18` | `0x006F2E` | `as_entity_006F18` | `entity` | Recomp C11 | 3 | Subroutine at 0x006F18 (entity) |
| `0x006F2E` | `0x006FD4` | `as_entity_006F2E` | `entity` | Recomp C11 | 3 | Subroutine at 0x006F2E (entity) |
| `0x006FD4` | `0x006FE0` | `as_entity_006FD4` | `entity` | Recomp C11 | 1 | Subroutine at 0x006FD4 (entity) |
| `0x006FE0` | `0x007026` | `as_entity_006FE0` | `entity` | Recomp C11 | 3 | Subroutine at 0x006FE0 (entity) |
| `0x007026` | `0x007066` | `as_entity_007026` | `entity` | Recomp C11 | 1 | Subroutine at 0x007026 (entity) |
| `0x00719E` | `0x0071B2` | `as_entity_00719E` | `entity` | Recomp C11 | 8 | Subroutine at 0x00719E (entity) |
| `0x007270` | `0x00729E` | `as_entity_007270` | `entity` | Recomp C11 | 1 | Subroutine at 0x007270 (entity) |
| `0x00729E` | `0x0072B4` | `as_entity_00729E` | `entity` | Recomp C11 | 4 | Subroutine at 0x00729E (entity) |
| `0x0072B4` | `0x0072F8` | `as_entity_0072B4` | `entity` | Recomp C11 | 3 | Subroutine at 0x0072B4 (entity) |
| `0x0072F8` | `0x007350` | `as_entity_0072F8` | `entity` | Recomp C11 | 3 | Subroutine at 0x0072F8 (entity) |
| `0x0073F6` | `0x007400` | `as_entity_0073F6` | `entity` | Recomp C11 | 6 | Subroutine at 0x0073F6 (entity) |
| `0x007400` | `0x00742A` | `as_entity_007400` | `entity` | Recomp C11 | 6 | Subroutine at 0x007400 (entity) |
| `0x007468` | `0x00748E` | `as_entity_007468` | `entity` | Recomp C11 | 4 | Subroutine at 0x007468 (entity) |
| `0x0074B8` | `0x0074E4` | `as_entity_0074B8` | `entity` | Recomp C11 | 7 | Subroutine at 0x0074B8 (entity) |
| `0x0074E4` | `0x007516` | `as_entity_0074E4` | `entity` | Recomp C11 | 11 | Subroutine at 0x0074E4 (entity) |
| `0x007540` | `0x0075BA` | `as_entity_007540` | `entity` | Recomp C11 | 6 | Subroutine at 0x007540 (entity) |
| `0x0075BE` | `0x0075D8` | `as_entity_0075BE` | `entity` | Recomp C11 | 1 | Subroutine at 0x0075BE (entity) |
| `0x0075D8` | `0x007628` | `as_entity_0075D8` | `entity` | Recomp C11 | 1 | Subroutine at 0x0075D8 (entity) |
| `0x007636` | `0x00763A` | `as_entity_007636` | `entity` | Recomp C11 | 1 | Subroutine at 0x007636 (entity) |
| `0x00763A` | `0x00766E` | `as_entity_00763A` | `entity` | Recomp C11 | 6 | Subroutine at 0x00763A (entity) |
| `0x007680` | `0x007754` | `as_entity_007680` | `entity` | Recomp C11 | 7 | Subroutine at 0x007680 (entity) |
| `0x007754` | `0x007788` | `as_entity_007754` | `entity` | Recomp C11 | 7 | Subroutine at 0x007754 (entity) |
| `0x007AA8` | `0x007B18` | `as_palette_vblank_update` | `vdp_dma` | Recomp C11 | 1 | Update CRAM palette fade/cycle during VBlank |
| `0x007B18` | `0x007B88` | `as_vdp_dma_007B18` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x007B18 (vdp_dma) |
| `0x007C00` | `0x007C0A` | `as_vdp_dma_007C00` | `vdp_dma` | Recomp C11 | 4 | Subroutine at 0x007C00 (vdp_dma) |
| `0x007C0A` | `0x007C38` | `as_vdp_dma_007C0A` | `vdp_dma` | Recomp C11 | 1 | Subroutine at 0x007C0A (vdp_dma) |
| `0x007CAA` | `0x007CD4` | `as_vdp_dma_007CAA` | `vdp_dma` | Recomp C11 | 2 | Subroutine at 0x007CAA (vdp_dma) |
| `0x0080FE` | `0x008130` | `as_combat_0080FE` | `combat` | Recomp C11 | 2 | Subroutine at 0x0080FE (combat) |
| `0x008172` | `0x008258` | `as_combat_008172` | `combat` | Recomp C11 | 2 | Subroutine at 0x008172 (combat) |
| `0x008258` | `0x0084EE` | `as_combat_008258` | `combat` | Recomp C11 | 4 | Subroutine at 0x008258 (combat) |
| `0x0084EE` | `0x0084FE` | `as_combat_0084EE` | `combat` | Recomp C11 | 1 | Subroutine at 0x0084EE (combat) |
| `0x0084FE` | `0x008516` | `as_combat_0084FE` | `combat` | Recomp C11 | 1 | Subroutine at 0x0084FE (combat) |
| `0x008516` | `0x00851E` | `as_combat_008516` | `combat` | Recomp C11 | 1 | Subroutine at 0x008516 (combat) |
| `0x00851E` | `0x008520` | `as_combat_00851E` | `combat` | Recomp C11 | 1 | Subroutine at 0x00851E (combat) |
| `0x008520` | `0x008528` | `as_combat_008520` | `combat` | Recomp C11 | 1 | Subroutine at 0x008520 (combat) |
| `0x008528` | `0x008530` | `as_combat_008528` | `combat` | Recomp C11 | 1 | Subroutine at 0x008528 (combat) |
| `0x008530` | `0x008538` | `as_combat_008530` | `combat` | Recomp C11 | 1 | Subroutine at 0x008530 (combat) |
| `0x008538` | `0x008540` | `as_combat_008538` | `combat` | Recomp C11 | 1 | Subroutine at 0x008538 (combat) |
| `0x008540` | `0x0085A6` | `as_combat_008540` | `combat` | Recomp C11 | 1 | Subroutine at 0x008540 (combat) |
| `0x0085A6` | `0x0085AE` | `as_combat_0085A6` | `combat` | Recomp C11 | 1 | Subroutine at 0x0085A6 (combat) |
| `0x0085AE` | `0x0085B6` | `as_combat_0085AE` | `combat` | Recomp C11 | 2 | Subroutine at 0x0085AE (combat) |
| `0x0085B6` | `0x0085C0` | `as_combat_0085B6` | `combat` | Recomp C11 | 1 | Subroutine at 0x0085B6 (combat) |
| `0x0085C0` | `0x0085C6` | `as_combat_0085C0` | `combat` | Recomp C11 | 1 | Subroutine at 0x0085C0 (combat) |
| `0x0085C6` | `0x0085CE` | `as_combat_0085C6` | `combat` | Recomp C11 | 1 | Subroutine at 0x0085C6 (combat) |
| `0x0085CE` | `0x0085D6` | `as_combat_0085CE` | `combat` | Recomp C11 | 1 | Subroutine at 0x0085CE (combat) |
| `0x0085D6` | `0x0085D8` | `as_combat_0085D6` | `combat` | Recomp C11 | 1 | Subroutine at 0x0085D6 (combat) |
| `0x0085D8` | `0x0085EA` | `as_combat_0085D8` | `combat` | Recomp C11 | 1 | Subroutine at 0x0085D8 (combat) |
| `0x0085EA` | `0x008612` | `as_combat_0085EA` | `combat` | Recomp C11 | 1 | Subroutine at 0x0085EA (combat) |
| `0x008612` | `0x0089C4` | `as_combat_008612` | `combat` | Recomp C11 | 1 | Subroutine at 0x008612 (combat) |
| `0x0089C4` | `0x008A04` | `as_combat_0089C4` | `combat` | Recomp C11 | 1 | Subroutine at 0x0089C4 (combat) |
| `0x008A04` | `0x008A66` | `as_combat_008A04` | `combat` | Recomp C11 | 1 | Subroutine at 0x008A04 (combat) |
| `0x008ADE` | `0x008B4A` | `as_combat_008ADE` | `combat` | Recomp C11 | 2 | Subroutine at 0x008ADE (combat) |
| `0x008F12` | `0x008F1C` | `as_combat_008F12` | `combat` | Recomp C11 | 1 | Subroutine at 0x008F12 (combat) |
| `0x008F32` | `0x008F56` | `as_combat_008F32` | `combat` | Recomp C11 | 1 | Subroutine at 0x008F32 (combat) |
| `0x008FB0` | `0x009036` | `as_combat_008FB0` | `combat` | Recomp C11 | 1 | Subroutine at 0x008FB0 (combat) |
| `0x0094C8` | `0x0094FE` | `as_combat_0094C8` | `combat` | Recomp C11 | 1 | Subroutine at 0x0094C8 (combat) |
| `0x0094FE` | `0x00952A` | `as_combat_0094FE` | `combat` | Recomp C11 | 1 | Subroutine at 0x0094FE (combat) |
| `0x00952A` | `0x009554` | `as_combat_00952A` | `combat` | Recomp C11 | 1 | Subroutine at 0x00952A (combat) |
| `0x00A5F6` | `0x00A604` | `as_combat_00A5F6` | `combat` | Recomp C11 | 1 | Subroutine at 0x00A5F6 (combat) |
| `0x00A604` | `0x00A678` | `as_combat_00A604` | `combat` | Recomp C11 | 1 | Subroutine at 0x00A604 (combat) |
| `0x00A67C` | `0x00B67C` | `as_combat_00A67C` | `combat` | Recomp C11 | 1 | Subroutine at 0x00A67C (combat) |
| `0x00C01E` | `0x00C03A` | `as_combat_00C01E` | `combat` | Recomp C11 | 3 | Subroutine at 0x00C01E (combat) |
| `0x00C142` | `0x00C174` | `as_combat_00C142` | `combat` | Recomp C11 | 3 | Subroutine at 0x00C142 (combat) |
| `0x00C33C` | `0x00C34C` | `as_combat_00C33C` | `combat` | Recomp C11 | 1 | Subroutine at 0x00C33C (combat) |
| `0x00C34C` | `0x00C35C` | `as_combat_00C34C` | `combat` | Recomp C11 | 1 | Subroutine at 0x00C34C (combat) |
| `0x00C35C` | `0x00C7CA` | `as_combat_00C35C` | `combat` | Recomp C11 | 1 | Subroutine at 0x00C35C (combat) |
| `0x00C7CA` | `0x00C7DA` | `as_combat_00C7CA` | `combat` | Recomp C11 | 5 | Subroutine at 0x00C7CA (combat) |
| `0x00DCCE` | `0x00DCDE` | `as_combat_00DCCE` | `combat` | Recomp C11 | 1 | Subroutine at 0x00DCCE (combat) |
| `0x00DCDE` | `0x00DCEE` | `as_combat_00DCDE` | `combat` | Recomp C11 | 1 | Subroutine at 0x00DCDE (combat) |
| `0x00DCEE` | `0x00DCFE` | `as_combat_00DCEE` | `combat` | Recomp C11 | 1 | Subroutine at 0x00DCEE (combat) |
| `0x00DCFE` | `0x00ECFE` | `as_combat_00DCFE` | `combat` | Recomp C11 | 1 | Subroutine at 0x00DCFE (combat) |
| `0x00F810` | `0x00F846` | `as_combat_00F810` | `combat` | Recomp C11 | 1 | Subroutine at 0x00F810 (combat) |
| `0x00F96C` | `0x00F996` | `as_combat_00F96C` | `combat` | Recomp C11 | 1 | Subroutine at 0x00F96C (combat) |
| `0x00F996` | `0x00F9CE` | `as_combat_00F996` | `combat` | Recomp C11 | 2 | Subroutine at 0x00F996 (combat) |
| `0x00FCCC` | `0x00FCF0` | `as_combat_00FCCC` | `combat` | Recomp C11 | 1 | Subroutine at 0x00FCCC (combat) |
| `0x010240` | `0x010382` | `as_stage_010240` | `stage` | Recomp C11 | 1 | Subroutine at 0x010240 (stage) |
| `0x010382` | `0x010398` | `as_stage_010382` | `stage` | Recomp C11 | 1 | Subroutine at 0x010382 (stage) |
| `0x010398` | `0x0103FE` | `as_stage_010398` | `stage` | Recomp C11 | 1 | Subroutine at 0x010398 (stage) |
| `0x0103FE` | `0x010406` | `as_stage_0103FE` | `stage` | Recomp C11 | 2 | Subroutine at 0x0103FE (stage) |
| `0x010406` | `0x010426` | `as_stage_010406` | `stage` | Recomp C11 | 1 | Subroutine at 0x010406 (stage) |
| `0x010426` | `0x010478` | `as_stage_010426` | `stage` | Recomp C11 | 1 | Subroutine at 0x010426 (stage) |
| `0x010478` | `0x0104A6` | `as_stage_010478` | `stage` | Recomp C11 | 1 | Subroutine at 0x010478 (stage) |
| `0x010536` | `0x01056C` | `as_stage_010536` | `stage` | Recomp C11 | 1 | Subroutine at 0x010536 (stage) |
| `0x01056C` | `0x010584` | `as_stage_01056C` | `stage` | Recomp C11 | 1 | Subroutine at 0x01056C (stage) |
| `0x010706` | `0x010730` | `as_stage_010706` | `stage` | Recomp C11 | 1 | Subroutine at 0x010706 (stage) |
| `0x010738` | `0x010A30` | `as_stage_010738` | `stage` | Recomp C11 | 1 | Subroutine at 0x010738 (stage) |
| `0x010A30` | `0x010A54` | `as_stage_010A30` | `stage` | Recomp C11 | 3 | Subroutine at 0x010A30 (stage) |
| `0x010E82` | `0x010EC4` | `as_stage_010E82` | `stage` | Recomp C11 | 1 | Subroutine at 0x010E82 (stage) |
| `0x010EC4` | `0x010EFA` | `as_stage_010EC4` | `stage` | Recomp C11 | 1 | Subroutine at 0x010EC4 (stage) |
| `0x011142` | `0x011176` | `as_stage_011142` | `stage` | Recomp C11 | 1 | Subroutine at 0x011142 (stage) |
| `0x011176` | `0x01118E` | `as_stage_011176` | `stage` | Recomp C11 | 1 | Subroutine at 0x011176 (stage) |
| `0x0111AC` | `0x011224` | `as_stage_0111AC` | `stage` | Recomp C11 | 1 | Subroutine at 0x0111AC (stage) |
| `0x011224` | `0x01123C` | `as_stage_011224` | `stage` | Recomp C11 | 1 | Subroutine at 0x011224 (stage) |
| `0x011246` | `0x0112B8` | `as_stage_011246` | `stage` | Recomp C11 | 1 | Subroutine at 0x011246 (stage) |
| `0x0114DE` | `0x011570` | `as_stage_0114DE` | `stage` | Recomp C11 | 1 | Subroutine at 0x0114DE (stage) |
| `0x0116FC` | `0x011804` | `as_stage_0116FC` | `stage` | Recomp C11 | 1 | Subroutine at 0x0116FC (stage) |
| `0x011804` | `0x01181E` | `as_stage_011804` | `stage` | Recomp C11 | 3 | Subroutine at 0x011804 (stage) |
| `0x01181E` | `0x011828` | `as_stage_01181E` | `stage` | Recomp C11 | 1 | Subroutine at 0x01181E (stage) |
| `0x011828` | `0x011842` | `as_stage_011828` | `stage` | Recomp C11 | 1 | Subroutine at 0x011828 (stage) |
| `0x011884` | `0x0118B2` | `as_stage_011884` | `stage` | Recomp C11 | 2 | Subroutine at 0x011884 (stage) |
| `0x0118B2` | `0x0118C8` | `as_stage_0118B2` | `stage` | Recomp C11 | 1 | Subroutine at 0x0118B2 (stage) |
| `0x011908` | `0x01190E` | `as_stage_011908` | `stage` | Recomp C11 | 1 | Subroutine at 0x011908 (stage) |
| `0x01190E` | `0x011936` | `as_stage_01190E` | `stage` | Recomp C11 | 2 | Subroutine at 0x01190E (stage) |
| `0x01194A` | `0x0119DC` | `as_stage_01194A` | `stage` | Recomp C11 | 2 | Subroutine at 0x01194A (stage) |
| `0x0119DC` | `0x011A72` | `as_stage_0119DC` | `stage` | Recomp C11 | 4 | Subroutine at 0x0119DC (stage) |
| `0x011B0C` | `0x011B56` | `as_stage_011B0C` | `stage` | Recomp C11 | 1 | Subroutine at 0x011B0C (stage) |
| `0x011B56` | `0x011B68` | `as_stage_011B56` | `stage` | Recomp C11 | 3 | Subroutine at 0x011B56 (stage) |
| `0x011B68` | `0x011B86` | `as_stage_011B68` | `stage` | Recomp C11 | 6 | Subroutine at 0x011B68 (stage) |
| `0x011B86` | `0x011BA2` | `as_stage_011B86` | `stage` | Recomp C11 | 1 | Subroutine at 0x011B86 (stage) |
| `0x011BB2` | `0x011C4C` | `as_stage_011BB2` | `stage` | Recomp C11 | 8 | Subroutine at 0x011BB2 (stage) |
| `0x011C4C` | `0x011C78` | `as_stage_011C4C` | `stage` | Recomp C11 | 6 | Subroutine at 0x011C4C (stage) |
| `0x011C78` | `0x011CA6` | `as_stage_011C78` | `stage` | Recomp C11 | 2 | Subroutine at 0x011C78 (stage) |
| `0x0132CE` | `0x0132DC` | `as_stage_0132CE` | `stage` | Recomp C11 | 1 | Subroutine at 0x0132CE (stage) |
| `0x013870` | `0x01387E` | `as_stage_013870` | `stage` | Recomp C11 | 2 | Subroutine at 0x013870 (stage) |
| `0x013FA8` | `0x013FAE` | `as_stage_013FA8` | `stage` | Recomp C11 | 1 | Subroutine at 0x013FA8 (stage) |
| `0x013FAE` | `0x01400A` | `as_stage_013FAE` | `stage` | Recomp C11 | 5 | Subroutine at 0x013FAE (stage) |
| `0x014464` | `0x01446C` | `as_stage_014464` | `stage` | Recomp C11 | 1 | Subroutine at 0x014464 (stage) |
| `0x01476A` | `0x0147D4` | `as_stage_01476A` | `stage` | Recomp C11 | 1 | Subroutine at 0x01476A (stage) |
| `0x014818` | `0x014842` | `as_stage_014818` | `stage` | Recomp C11 | 1 | Subroutine at 0x014818 (stage) |
| `0x014842` | `0x014890` | `as_stage_014842` | `stage` | Recomp C11 | 1 | Subroutine at 0x014842 (stage) |
| `0x014890` | `0x0148AC` | `as_stage_014890` | `stage` | Recomp C11 | 1 | Subroutine at 0x014890 (stage) |
| `0x014A24` | `0x014A3E` | `as_stage_014A24` | `stage` | Recomp C11 | 1 | Subroutine at 0x014A24 (stage) |
| `0x014AA2` | `0x014AD8` | `as_stage_014AA2` | `stage` | Recomp C11 | 1 | Subroutine at 0x014AA2 (stage) |
| `0x014C96` | `0x014CB4` | `as_stage_014C96` | `stage` | Recomp C11 | 1 | Subroutine at 0x014C96 (stage) |
| `0x014CB4` | `0x014F2A` | `as_stage_014CB4` | `stage` | Recomp C11 | 1 | Subroutine at 0x014CB4 (stage) |
| `0x014F2A` | `0x014F6A` | `as_stage_014F2A` | `stage` | Recomp C11 | 1 | Subroutine at 0x014F2A (stage) |
| `0x015092` | `0x01510A` | `as_stage_015092` | `stage` | Recomp C11 | 1 | Subroutine at 0x015092 (stage) |
| `0x01514C` | `0x015164` | `as_stage_01514C` | `stage` | Recomp C11 | 2 | Subroutine at 0x01514C (stage) |
| `0x01522E` | `0x01524C` | `as_stage_01522E` | `stage` | Recomp C11 | 1 | Subroutine at 0x01522E (stage) |
| `0x01555C` | `0x0155E6` | `as_stage_01555C` | `stage` | Recomp C11 | 1 | Subroutine at 0x01555C (stage) |
| `0x015E1E` | `0x015EAE` | `as_stage_015E1E` | `stage` | Recomp C11 | 1 | Subroutine at 0x015E1E (stage) |
| `0x01631C` | `0x016344` | `as_stage_01631C` | `stage` | Recomp C11 | 2 | Subroutine at 0x01631C (stage) |
| `0x016344` | `0x016394` | `as_stage_016344` | `stage` | Recomp C11 | 2 | Subroutine at 0x016344 (stage) |
| `0x01686A` | `0x016878` | `as_stage_01686A` | `stage` | Recomp C11 | 1 | Subroutine at 0x01686A (stage) |
| `0x016878` | `0x016A88` | `as_stage_016878` | `stage` | Recomp C11 | 1 | Subroutine at 0x016878 (stage) |
| `0x016A88` | `0x016AC0` | `as_stage_016A88` | `stage` | Recomp C11 | 1 | Subroutine at 0x016A88 (stage) |
| `0x016AC0` | `0x016ADC` | `as_stage_016AC0` | `stage` | Recomp C11 | 1 | Subroutine at 0x016AC0 (stage) |
| `0x01701C` | `0x01704C` | `as_stage_01701C` | `stage` | Recomp C11 | 1 | Subroutine at 0x01701C (stage) |
| `0x01704C` | `0x01706C` | `as_stage_01704C` | `stage` | Recomp C11 | 1 | Subroutine at 0x01704C (stage) |
| `0x0170EC` | `0x017138` | `as_stage_0170EC` | `stage` | Recomp C11 | 1 | Subroutine at 0x0170EC (stage) |
| `0x017138` | `0x0171B4` | `as_stage_017138` | `stage` | Recomp C11 | 1 | Subroutine at 0x017138 (stage) |
| `0x017A20` | `0x017A3E` | `as_stage_017A20` | `stage` | Recomp C11 | 5 | Subroutine at 0x017A20 (stage) |
| `0x017A60` | `0x017ABA` | `as_stage_017A60` | `stage` | Recomp C11 | 1 | Subroutine at 0x017A60 (stage) |
| `0x017ABA` | `0x017B50` | `as_stage_017ABA` | `stage` | Recomp C11 | 1 | Subroutine at 0x017ABA (stage) |
| `0x017B74` | `0x017E22` | `as_stage_017B74` | `stage` | Recomp C11 | 1 | Subroutine at 0x017B74 (stage) |
| `0x017E22` | `0x017E56` | `as_stage_017E22` | `stage` | Recomp C11 | 1 | Subroutine at 0x017E22 (stage) |
| `0x018D9A` | `0x018D9E` | `as_stage_018D9A` | `stage` | Recomp C11 | 1 | Subroutine at 0x018D9A (stage) |
| `0x018D9E` | `0x018E22` | `as_stage_018D9E` | `stage` | Recomp C11 | 1 | Subroutine at 0x018D9E (stage) |
| `0x019604` | `0x019610` | `as_stage_019604` | `stage` | Recomp C11 | 1 | Subroutine at 0x019604 (stage) |
| `0x019610` | `0x019626` | `as_stage_019610` | `stage` | Recomp C11 | 1 | Subroutine at 0x019610 (stage) |
| `0x01ADB0` | `0x01ADCA` | `as_stage_01ADB0` | `stage` | Recomp C11 | 2 | Subroutine at 0x01ADB0 (stage) |
| `0x01ADCA` | `0x01ADE0` | `as_stage_01ADCA` | `stage` | Recomp C11 | 1 | Subroutine at 0x01ADCA (stage) |
| `0x01ADE0` | `0x01AE9A` | `as_stage_01ADE0` | `stage` | Recomp C11 | 1 | Subroutine at 0x01ADE0 (stage) |
| `0x01CA32` | `0x01CACC` | `as_stage_01CA32` | `stage` | Recomp C11 | 1 | Subroutine at 0x01CA32 (stage) |
| `0x01D34E` | `0x01D36C` | `as_stage_01D34E` | `stage` | Recomp C11 | 1 | Subroutine at 0x01D34E (stage) |
