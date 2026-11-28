#include "as_config.h"
#include "alien_storm.h"
#include "as_log.h"

#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Compact 5x7 uppercase/ASCII bitmap font for self-contained SDL launcher UI */
static void get_glyph_5x7(char ch, uint8_t rows[7]) {
    memset(rows, 0, 7);
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    switch (ch) {
        case 'A': { static const uint8_t g[7]={0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}; memcpy(rows,g,7); break; }
        case 'B': { static const uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}; memcpy(rows,g,7); break; }
        case 'C': { static const uint8_t g[7]={0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}; memcpy(rows,g,7); break; }
        case 'D': { static const uint8_t g[7]={0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}; memcpy(rows,g,7); break; }
        case 'E': { static const uint8_t g[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}; memcpy(rows,g,7); break; }
        case 'F': { static const uint8_t g[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}; memcpy(rows,g,7); break; }
        case 'G': { static const uint8_t g[7]={0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}; memcpy(rows,g,7); break; }
        case 'H': { static const uint8_t g[7]={0x11,0x11,0x11,0x1F,0x11,0x11,0x11}; memcpy(rows,g,7); break; }
        case 'I': { static const uint8_t g[7]={0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}; memcpy(rows,g,7); break; }
        case 'J': { static const uint8_t g[7]={0x07,0x02,0x02,0x02,0x12,0x12,0x0C}; memcpy(rows,g,7); break; }
        case 'K': { static const uint8_t g[7]={0x11,0x12,0x14,0x18,0x14,0x12,0x11}; memcpy(rows,g,7); break; }
        case 'L': { static const uint8_t g[7]={0x10,0x10,0x10,0x10,0x10,0x10,0x1F}; memcpy(rows,g,7); break; }
        case 'M': { static const uint8_t g[7]={0x11,0x1B,0x15,0x15,0x11,0x11,0x11}; memcpy(rows,g,7); break; }
        case 'N': { static const uint8_t g[7]={0x11,0x19,0x15,0x13,0x11,0x11,0x11}; memcpy(rows,g,7); break; }
        case 'O': { static const uint8_t g[7]={0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}; memcpy(rows,g,7); break; }
        case 'P': { static const uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}; memcpy(rows,g,7); break; }
        case 'Q': { static const uint8_t g[7]={0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}; memcpy(rows,g,7); break; }
        case 'R': { static const uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}; memcpy(rows,g,7); break; }
        case 'S': { static const uint8_t g[7]={0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}; memcpy(rows,g,7); break; }
        case 'T': { static const uint8_t g[7]={0x1F,0x04,0x04,0x04,0x04,0x04,0x04}; memcpy(rows,g,7); break; }
        case 'U': { static const uint8_t g[7]={0x11,0x11,0x11,0x11,0x11,0x11,0x0E}; memcpy(rows,g,7); break; }
        case 'V': { static const uint8_t g[7]={0x11,0x11,0x11,0x11,0x11,0x0A,0x04}; memcpy(rows,g,7); break; }
        case 'W': { static const uint8_t g[7]={0x11,0x11,0x11,0x15,0x15,0x1B,0x11}; memcpy(rows,g,7); break; }
        case 'X': { static const uint8_t g[7]={0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}; memcpy(rows,g,7); break; }
        case 'Y': { static const uint8_t g[7]={0x11,0x11,0x0A,0x04,0x04,0x04,0x04}; memcpy(rows,g,7); break; }
        case 'Z': { static const uint8_t g[7]={0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}; memcpy(rows,g,7); break; }
        case '0': { static const uint8_t g[7]={0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}; memcpy(rows,g,7); break; }
        case '1': { static const uint8_t g[7]={0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}; memcpy(rows,g,7); break; }
        case '2': { static const uint8_t g[7]={0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}; memcpy(rows,g,7); break; }
        case '3': { static const uint8_t g[7]={0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}; memcpy(rows,g,7); break; }
        case '4': { static const uint8_t g[7]={0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}; memcpy(rows,g,7); break; }
        case '5': { static const uint8_t g[7]={0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}; memcpy(rows,g,7); break; }
        case '6': { static const uint8_t g[7]={0x0E,0x10,0x1E,0x11,0x11,0x11,0x0E}; memcpy(rows,g,7); break; }
        case '7': { static const uint8_t g[7]={0x1F,0x01,0x02,0x04,0x08,0x08,0x08}; memcpy(rows,g,7); break; }
        case '8': { static const uint8_t g[7]={0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}; memcpy(rows,g,7); break; }
        case '9': { static const uint8_t g[7]={0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}; memcpy(rows,g,7); break; }
        case '.': { static const uint8_t g[7]={0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}; memcpy(rows,g,7); break; }
        case ',': { static const uint8_t g[7]={0x00,0x00,0x00,0x00,0x04,0x04,0x08}; memcpy(rows,g,7); break; }
        case ':': { static const uint8_t g[7]={0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}; memcpy(rows,g,7); break; }
        case '-': { static const uint8_t g[7]={0x00,0x00,0x00,0x1F,0x00,0x00,0x00}; memcpy(rows,g,7); break; }
        case '_': { static const uint8_t g[7]={0x00,0x00,0x00,0x00,0x00,0x00,0x1F}; memcpy(rows,g,7); break; }
        case '/': { static const uint8_t g[7]={0x01,0x01,0x02,0x04,0x08,0x10,0x10}; memcpy(rows,g,7); break; }
        case '\\':{ static const uint8_t g[7]={0x10,0x10,0x08,0x04,0x02,0x01,0x01}; memcpy(rows,g,7); break; }
        case '(': { static const uint8_t g[7]={0x02,0x04,0x08,0x08,0x08,0x04,0x02}; memcpy(rows,g,7); break; }
        case ')': { static const uint8_t g[7]={0x08,0x04,0x02,0x02,0x02,0x04,0x08}; memcpy(rows,g,7); break; }
        case '[': { static const uint8_t g[7]={0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}; memcpy(rows,g,7); break; }
        case ']': { static const uint8_t g[7]={0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}; memcpy(rows,g,7); break; }
        case '!': { static const uint8_t g[7]={0x04,0x04,0x04,0x04,0x04,0x00,0x04}; memcpy(rows,g,7); break; }
        case '+': { static const uint8_t g[7]={0x00,0x04,0x04,0x1F,0x04,0x04,0x00}; memcpy(rows,g,7); break; }
        case '=': { static const uint8_t g[7]={0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}; memcpy(rows,g,7); break; }
        case '~': { static const uint8_t g[7]={0x00,0x00,0x0D,0x12,0x00,0x00,0x00}; memcpy(rows,g,7); break; }
        default: break;
    }
}

static SDL_FRect frect(SDL_Rect r) {
    SDL_FRect f = { (float)r.x, (float)r.y, (float)r.w, (float)r.h };
    return f;
}

static void fill_rect(SDL_Renderer *ren, SDL_Rect r) {
    SDL_FRect f = frect(r);
    SDL_RenderFillRect(ren, &f);
}

static void outline_rect(SDL_Renderer *ren, SDL_Rect r) {
    SDL_FRect f = frect(r);
    SDL_RenderRect(ren, &f);
}

static void draw_text(SDL_Renderer *ren, int x, int y, int scale, const char *text,
                      uint8_t r, uint8_t g, uint8_t b) {
    SDL_SetRenderDrawColor(ren, r, g, b, 255);
    int cx = x;
    for (const char *p = text; *p; ++p) {
        uint8_t rows[7];
        get_glyph_5x7(*p, rows);
        for (int row = 0; row < 7; ++row) {
            uint8_t bits = rows[row];
            for (int col = 0; col < 5; ++col) {
                if (bits & (1u << (4 - col))) {
                    SDL_Rect px = { cx + col * scale, y + row * scale, scale, scale };
                    fill_rect(ren, px);
                }
            }
        }
        cx += 6 * scale;
    }
}

static bool pt_in_rect(int mx, int my, SDL_Rect r) {
    return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h;
}

static void draw_button(SDL_Renderer *ren, SDL_Rect r, const char *label,
                        bool hovered, bool primary, bool disabled) {
    if (disabled) {
        SDL_SetRenderDrawColor(ren, 40, 44, 52, 255);
    } else if (primary) {
        SDL_SetRenderDrawColor(ren, hovered ? 45 : 30, hovered ? 185 : 145, hovered ? 75 : 55, 255);
    } else {
        SDL_SetRenderDrawColor(ren, hovered ? 68 : 48, hovered ? 76 : 54, hovered ? 92 : 68, 255);
    }
    fill_rect(ren, r);

    if (disabled) {
        SDL_SetRenderDrawColor(ren, 75, 80, 90, 255);
    } else if (primary) {
        SDL_SetRenderDrawColor(ren, 90, 255, 110, 255);
    } else {
        SDL_SetRenderDrawColor(ren, 120, 135, 160, 255);
    }
    outline_rect(ren, r);

    int text_w = (int)strlen(label) * 12;
    int tx = r.x + (r.w - text_w) / 2;
    int ty = r.y + (r.h - 14) / 2;
    uint8_t tr = disabled ? 120 : 240;
    uint8_t tg = disabled ? 125 : 245;
    uint8_t tb = disabled ? 135 : 250;
    draw_text(ren, tx, ty, 2, label, tr, tg, tb);
}

/* System file picker (SDL3: Windows/macOS native, xdg portal or zenity on Linux).
 * The answer arrives in a callback, possibly on another thread; the launcher
 * loop picks it up from here once `state` says it is ready. */
typedef struct {
    SDL_AtomicInt state;  /* 0 idle, 1 open, 2 picked, 3 cancelled */
    char path[512];
} file_pick_t;

static void SDLCALL on_file_picked(void *userdata, const char * const *filelist, int filter) {
    (void)filter;
    file_pick_t *pick = (file_pick_t *)userdata;
    if (filelist && filelist[0]) {
        snprintf(pick->path, sizeof(pick->path), "%s", filelist[0]);
        SDL_SetAtomicInt(&pick->state, 2);
    } else {
        if (!filelist) as_log_error("File dialog failed: %s\n", SDL_GetError());
        SDL_SetAtomicInt(&pick->state, 3);
    }
}

static void open_system_file_dialog(SDL_Window *win, file_pick_t *pick) {
    static const SDL_DialogFileFilter filters[] = {
        { "Mega Drive ROMs", "md;bin;gen;zip" },
        { "All files", "*" },
    };
    if (SDL_GetAtomicInt(&pick->state) == 1) return; /* already open */
    SDL_SetAtomicInt(&pick->state, 1);
    SDL_ShowOpenFileDialog(on_file_picked, pick, win, filters, 2, NULL, false);
}

typedef struct {
    bool valid;
    bool sha_match;
    char status_text[128];
} rom_check_t;

static void check_rom_path(const char *path, rom_check_t *out) {
    memset(out, 0, sizeof(*out));
    if (!path || path[0] == '\0') {
        snprintf(out->status_text, sizeof(out->status_text), "NO ROM SELECTED");
        return;
    }
    md_system_t *tmp = calloc(1, sizeof(md_system_t));
    if (!tmp) {
        snprintf(out->status_text, sizeof(out->status_text), "OUT OF MEMORY");
        return;
    }
    if (!as_rom_load(tmp, path)) {
        snprintf(out->status_text, sizeof(out->status_text), "ROM NOT FOUND OR INVALID SIZE (NEED 512 KB .MD/.BIN/.ZIP)");
        free(tmp);
        return;
    }
    out->valid = true;
    out->sha_match = tmp->rom_info.sha256_matches;
    if (out->sha_match) {
        snprintf(out->status_text, sizeof(out->status_text),
                 "VERIFIED: ALIEN STORM (WORLD) [SHA-256 MATCH]");
    } else {
        snprintf(out->status_text, sizeof(out->status_text),
                 "ROM LOADED (CHECKSUM 0x%04X, NON-CANONICAL SHA-256)",
                 tmp->rom_info.computed_checksum);
    }
    free(tmp);
}

bool as_launcher_run(as_config_t *cfg) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        as_log_error("Launcher SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    const int W = 740;
    const int H = 440;
    SDL_Window *win = SDL_CreateWindow("Alien Storm — Launcher", W, H, 0);
    if (!win) {
        SDL_Quit();
        return false;
    }
    SDL_Renderer *ren = SDL_CreateRenderer(win, NULL);
    if (!ren) {
        ren = SDL_CreateRenderer(win, SDL_SOFTWARE_RENDERER);
    }
    if (!ren) {
        as_log_error("Launcher SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return false;
    }
    SDL_SetRenderVSync(ren, 1);

    SDL_StartTextInput(win);

    rom_check_t rom_status;
    check_rom_path(cfg->rom_path, &rom_status);

    SDL_Rect rom_box      = { 32, 118, 530, 38 };
    SDL_Rect browse_btn   = { 574, 118, 134, 38 };
    SDL_Rect res_btn      = { 32, 232, 326, 38 };
    SDL_Rect full_btn     = { 382, 232, 326, 38 };
    SDL_Rect mods_btn     = { 32, 304, 326, 34 };
    SDL_Rect wide_btn     = { 382, 304, 326, 34 };
    SDL_Rect play_btn     = { 32, 368, 480, 48 };
    SDL_Rect quit_btn     = { 528, 368, 180, 48 };

    /* static: a dialog still open when the launcher closes may answer later */
    static file_pick_t file_pick;
    SDL_SetAtomicInt(&file_pick.state, 0);

    bool input_focused = true;
    bool running = true;
    bool launch_game = false;
    int mx = 0, my = 0;

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                mx = (int)ev.motion.x;
                my = (int)ev.motion.y;
            } else if (ev.type == SDL_EVENT_DROP_FILE) {
                if (ev.drop.data) {
                    snprintf(cfg->rom_path, sizeof(cfg->rom_path), "%s", ev.drop.data);
                    check_rom_path(cfg->rom_path, &rom_status);
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) {
                mx = (int)ev.button.x;
                my = (int)ev.button.y;
                input_focused = pt_in_rect(mx, my, rom_box);
                if (pt_in_rect(mx, my, browse_btn)) {
                    open_system_file_dialog(win, &file_pick);
                } else if (pt_in_rect(mx, my, res_btn)) {
                    cfg->scale = (cfg->scale >= 5) ? 2 : (cfg->scale + 1);
                } else if (pt_in_rect(mx, my, full_btn)) {
                    cfg->fullscreen = !cfg->fullscreen;
                } else if (pt_in_rect(mx, my, wide_btn)) {
                    cfg->widescreen = !cfg->widescreen;
                } else if (pt_in_rect(mx, my, mods_btn)) {
                    cfg->enable_mods = !cfg->enable_mods;
                } else if (pt_in_rect(mx, my, play_btn) && rom_status.valid) {
                    launch_game = true;
                    running = false;
                } else if (pt_in_rect(mx, my, quit_btn)) {
                    running = false;
                }
            } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                SDL_Keycode sym = ev.key.key;
                SDL_Keymod mod = SDL_GetModState();
                if (sym == SDLK_ESCAPE) {
                    running = false;
                } else if ((sym == SDLK_RETURN || sym == SDLK_KP_ENTER) && rom_status.valid) {
                    launch_game = true;
                    running = false;
                } else if (input_focused && sym == SDLK_BACKSPACE) {
                    size_t len = strlen(cfg->rom_path);
                    if (len > 0) {
                        cfg->rom_path[len - 1] = '\0';
                        check_rom_path(cfg->rom_path, &rom_status);
                    }
                } else if (input_focused && (mod & SDL_KMOD_CTRL) && sym == SDLK_V) {
                    char *clip = SDL_GetClipboardText();
                    if (clip) {
                        size_t cur = strlen(cfg->rom_path);
                        snprintf(cfg->rom_path + cur, sizeof(cfg->rom_path) - cur, "%s", clip);
                        SDL_free(clip);
                        check_rom_path(cfg->rom_path, &rom_status);
                    }
                } else if (input_focused && (mod & SDL_KMOD_CTRL) && sym == SDLK_U) {
                    cfg->rom_path[0] = '\0';
                    check_rom_path(cfg->rom_path, &rom_status);
                }
            } else if (ev.type == SDL_EVENT_TEXT_INPUT && input_focused) {
                size_t cur = strlen(cfg->rom_path);
                if (cur + strlen(ev.text.text) < sizeof(cfg->rom_path) - 1) {
                    strcat(cfg->rom_path, ev.text.text);
                    check_rom_path(cfg->rom_path, &rom_status);
                }
            }
        }

        if (SDL_GetAtomicInt(&file_pick.state) == 2) {
            snprintf(cfg->rom_path, sizeof(cfg->rom_path), "%s", file_pick.path);
            check_rom_path(cfg->rom_path, &rom_status);
            SDL_SetAtomicInt(&file_pick.state, 0);
        } else if (SDL_GetAtomicInt(&file_pick.state) == 3) {
            SDL_SetAtomicInt(&file_pick.state, 0);
        }

        /* Background */
        SDL_SetRenderDrawColor(ren, 16, 20, 28, 255);
        SDL_RenderClear(ren);

        /* Top Alien Storm accent bar */
        SDL_Rect banner = { 0, 0, W, 68 };
        SDL_SetRenderDrawColor(ren, 22, 30, 42, 255);
        fill_rect(ren, banner);
        SDL_SetRenderDrawColor(ren, 55, 220, 80, 255);
        SDL_Rect accent = { 0, 66, W, 3 };
        fill_rect(ren, accent);

        draw_text(ren, 32, 16, 3, "ALIEN STORM", 75, 245, 95);
        draw_text(ren, 260, 24, 2, "MEGA DRIVE C11 LAUNCHER", 180, 200, 220);

        /* ROM Selection Section */
        draw_text(ren, 32, 92, 2, "ROM FILE (TYPE, PASTE, DRAG-DROP, OR BROWSE):", 185, 195, 210);
        SDL_SetRenderDrawColor(ren, 28, 34, 46, 255);
        fill_rect(ren, rom_box);
        if (input_focused) {
            SDL_SetRenderDrawColor(ren, 75, 245, 95, 255);
        } else {
            SDL_SetRenderDrawColor(ren, 90, 100, 120, 255);
        }
        outline_rect(ren, rom_box);

        /* Show tail of path if longer than box width */
        const char *disp_path = cfg->rom_path;
        size_t plen = strlen(disp_path);
        const size_t max_chars = 41;
        if (plen > max_chars) {
            disp_path += (plen - max_chars);
        }
        draw_text(ren, rom_box.x + 10, rom_box.y + 12, 2, disp_path, 235, 240, 248);
        if (input_focused && ((SDL_GetTicks() / 450u) & 1u) == 0u) {
            int cx = rom_box.x + 10 + (int)strlen(disp_path) * 12;
            SDL_Rect caret = { cx + 1, rom_box.y + 9, 2, 20 };
            SDL_SetRenderDrawColor(ren, 75, 245, 95, 255);
            fill_rect(ren, caret);
        }

        draw_button(ren, browse_btn, "BROWSE", pt_in_rect(mx, my, browse_btn), false, false);

        /* Live ROM Status */
        uint8_t sr = rom_status.sha_match ? 80 : (rom_status.valid ? 245 : 240);
        uint8_t sg = rom_status.sha_match ? 235 : (rom_status.valid ? 195 : 85);
        uint8_t sb = rom_status.sha_match ? 110 : (rom_status.valid ? 75 : 85);
        draw_text(ren, 34, 168, 2, rom_status.status_text, sr, sg, sb);

        /* Display & Extensible Options Section */
        draw_text(ren, 32, 206, 2, "DISPLAY & OPTIONS:", 185, 195, 210);
        char res_label[64];
        snprintf(res_label, sizeof(res_label), "RES: %dX (%dX%d)",
                 cfg->scale, (cfg->widescreen ? MD_VDP_WIDE_WIDTH : MD_VDP_WIDTH) * cfg->scale,
                 MD_VDP_HEIGHT * cfg->scale);
        draw_button(ren, res_btn, res_label, pt_in_rect(mx, my, res_btn), false, false);
        draw_button(ren, full_btn, cfg->fullscreen ? "WINDOW: FULLSCREEN" : "WINDOW: WINDOWED",
                    pt_in_rect(mx, my, full_btn), false, false);

        char mods_label[96];
        snprintf(mods_label, sizeof(mods_label), "MODS: %s",
                 cfg->enable_mods ? "ENABLED" : "OFF");
        draw_button(ren, mods_btn, mods_label, pt_in_rect(mx, my, mods_btn), false, false);
        draw_button(ren, wide_btn, cfg->widescreen ? "WIDESCREEN: ON (BETA)" : "WIDESCREEN: OFF",
                    pt_in_rect(mx, my, wide_btn), false, false);

        /* Action Buttons */
        draw_button(ren, play_btn, "PLAY ALIEN STORM",
                    pt_in_rect(mx, my, play_btn), true, !rom_status.valid);
        draw_button(ren, quit_btn, "QUIT", pt_in_rect(mx, my, quit_btn), false, false);

        SDL_RenderPresent(ren);
        SDL_Delay(16);
    }

    SDL_StopTextInput(win);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();

    if (launch_game) {
        char cfg_path[512];
        as_config_get_path(cfg_path, sizeof(cfg_path));
        as_config_save(cfg, cfg_path);
    }
    return launch_game;
}
