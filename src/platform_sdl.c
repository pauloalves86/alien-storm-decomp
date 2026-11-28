#include "alien_storm.h"
#include "as_log.h"
#include "as_achievements.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

static uint8_t poll_keyboard_p1(const bool *keys) {
    uint8_t pad = 0u;
    if (keys[SDL_SCANCODE_UP]    || keys[SDL_SCANCODE_W]) pad |= MD_BTN_UP;
    if (keys[SDL_SCANCODE_DOWN]  || keys[SDL_SCANCODE_S]) pad |= MD_BTN_DOWN;
    if (keys[SDL_SCANCODE_LEFT]  || keys[SDL_SCANCODE_A]) pad |= MD_BTN_LEFT;
    if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) pad |= MD_BTN_RIGHT;
    if (keys[SDL_SCANCODE_Z]     || keys[SDL_SCANCODE_J]) pad |= MD_BTN_A;
    if (keys[SDL_SCANCODE_X]     || keys[SDL_SCANCODE_K]) pad |= MD_BTN_B;
    if (keys[SDL_SCANCODE_C]     || keys[SDL_SCANCODE_L]) pad |= MD_BTN_C;
    if (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_SPACE]) pad |= MD_BTN_START;
    return pad;
}

/* Face buttons by position: West (Xbox X) -> A, South (Xbox A) -> B, East (Xbox B) -> C. */
static uint8_t poll_gamepad(SDL_Gamepad *pad_dev) {
    if (!pad_dev) return 0u;
    uint8_t pad = 0u;
    if (SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_DPAD_UP))    pad |= MD_BTN_UP;
    if (SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_DPAD_DOWN))  pad |= MD_BTN_DOWN;
    if (SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_DPAD_LEFT))  pad |= MD_BTN_LEFT;
    if (SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) pad |= MD_BTN_RIGHT;
    if (SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_WEST))       pad |= MD_BTN_A;
    if (SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_SOUTH))      pad |= MD_BTN_B;
    if (SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_EAST))       pad |= MD_BTN_C;
    if (SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_START))      pad |= MD_BTN_START;

    Sint16 lx = SDL_GetGamepadAxis(pad_dev, SDL_GAMEPAD_AXIS_LEFTX);
    Sint16 ly = SDL_GetGamepadAxis(pad_dev, SDL_GAMEPAD_AXIS_LEFTY);
    if (lx < -12000) pad |= MD_BTN_LEFT;
    if (lx >  12000) pad |= MD_BTN_RIGHT;
    if (ly < -12000) pad |= MD_BTN_UP;
    if (ly >  12000) pad |= MD_BTN_DOWN;
    return pad;
}

/* Back + Start together quits, so a controller player never needs a keyboard. */
static bool quit_combo_held(SDL_Gamepad *pad_dev) {
    return pad_dev &&
           SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_BACK) &&
           SDL_GetGamepadButton(pad_dev, SDL_GAMEPAD_BUTTON_START);
}

int as_platform_run_sdl(md_system_t *sys, const as_config_t *cfg,
                        int max_frames, const char *screenshot_path) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        as_log_error("SDL_Init failed: %s\n", SDL_GetError());
        return AS_EXIT_VIDEO;
    }

    int scale = (cfg && cfg->scale >= 2 && cfg->scale <= 5) ? cfg->scale : 3;
    /* 400 wide with widescreen on (stages wide, other screens pillarboxed), else 320. */
    const int out_w = md_vdp_output_width(&sys->vdp);
    SDL_WindowFlags win_flags = SDL_WINDOW_RESIZABLE;
    if (cfg && cfg->fullscreen) {
        win_flags |= SDL_WINDOW_FULLSCREEN; /* borderless desktop fullscreen */
    }

    SDL_Window *window = SDL_CreateWindow(
        "Alien Storm (Mega Drive — C11 Decompilation)",
        out_w * scale, MD_VDP_HEIGHT * scale,
        win_flags
    );
    if (!window) {
        as_log_error("SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return AS_EXIT_VIDEO;
    }

    SDL_Renderer *renderer = SDL_CreateRenderer(window, NULL);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER);
    }
    if (!renderer) {
        as_log_error("SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return AS_EXIT_VIDEO;
    }
    SDL_SetRenderVSync(renderer, 1);
    SDL_SetRenderLogicalPresentation(renderer, out_w, MD_VDP_HEIGHT,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);

    SDL_Texture *texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        out_w, MD_VDP_HEIGHT
    );
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, 44100 };
    SDL_AudioStream *audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                                       &spec, NULL, NULL);
    if (audio) {
        SDL_ResumeAudioStreamDevice(audio);
    } else {
        as_log_error("No audio: %s\n", SDL_GetError());
    }

    /* Pads present at start arrive as SDL_EVENT_GAMEPAD_ADDED events too. */
    SDL_Gamepad *controllers[2] = { NULL, NULL };

    int16_t audio_buf[800 * 2];
    bool running = true;
    const double perf_freq = (double)SDL_GetPerformanceFrequency();
    const double target_frame_sec = 1.0 / 60.0;
    uint64_t next_frame_ticks = SDL_GetPerformanceCounter();

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) {
                running = false;
            } else if (ev.type == SDL_EVENT_GAMEPAD_ADDED) {
                /* A pad plugged in after start takes the first free player slot. */
                if (SDL_GetGamepadFromID(ev.gdevice.which) == NULL) {
                    for (int i = 0; i < 2; ++i) {
                        if (!controllers[i]) {
                            controllers[i] = SDL_OpenGamepad(ev.gdevice.which);
                            break;
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
                for (int i = 0; i < 2; ++i) {
                    if (controllers[i] && SDL_GetGamepadID(controllers[i]) == ev.gdevice.which) {
                        SDL_CloseGamepad(controllers[i]);
                        controllers[i] = NULL;
                    }
                }
            }
        }

        if (quit_combo_held(controllers[0]) || quit_combo_held(controllers[1])) {
            running = false;
        }

        const bool *keys = SDL_GetKeyboardState(NULL);
        sys->io.pad[0] = poll_keyboard_p1(keys) | poll_gamepad(controllers[0]);
        sys->io.pad[1] = poll_gamepad(controllers[1]);

        md_system_run_frame(sys);
        as_ach_frame();

        SDL_UpdateTexture(texture, NULL, md_vdp_output_pixels(&sys->vdp), out_w * (int)sizeof(uint32_t));
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        SDL_RenderTexture(renderer, texture, NULL, NULL);
        SDL_RenderPresent(renderer);

        if (audio) {
            /* Keep ~25-45 ms queued; adapt sample count smoothly instead of dropping frames */
            int queued = SDL_GetAudioStreamQueued(audio);
            size_t samples = 735u;
            if (queued > (int)(44100u * 4u / 16u)) {
                samples = 720u;
            } else if (queued >= 0 && queued < (int)(44100u * 4u / 45u)) {
                samples = 750u;
            }
            md_audio_generate_samples(&sys->audio, audio_buf, samples, 44100);
            SDL_PutAudioStreamData(audio, audio_buf, (int)(samples * 2u * sizeof(int16_t)));
        }

        if (max_frames > 0 && (int)sys->frame_count >= max_frames) {
            running = false;
        }

        next_frame_ticks += (uint64_t)(target_frame_sec * perf_freq);
        uint64_t now = SDL_GetPerformanceCounter();
        if (next_frame_ticks > now) {
            double rem_ms = ((double)(next_frame_ticks - now) / perf_freq) * 1000.0;
            if (rem_ms >= 1.0) {
                SDL_Delay((Uint32)rem_ms);
            }
        } else {
            next_frame_ticks = now;
        }
    }

    int rc = AS_EXIT_OK;
    if (screenshot_path && screenshot_path[0] != '\0' &&
        !md_vdp_save_bmp(&sys->vdp, screenshot_path)) {
        as_log_error("Failed to save screenshot to %s\n", screenshot_path);
        rc = AS_EXIT_SCREENSHOT;
    }

    for (int i = 0; i < 2; ++i) {
        if (controllers[i]) SDL_CloseGamepad(controllers[i]);
    }
    if (audio) SDL_DestroyAudioStream(audio);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return rc;
}
