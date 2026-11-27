#include "alien_storm.h"
#include "as_log.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

static uint8_t poll_keyboard_p1(const uint8_t *keys) {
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

static uint8_t poll_gamepad(SDL_GameController *ctrl) {
    if (!ctrl) return 0u;
    uint8_t pad = 0u;
    if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_UP))    pad |= MD_BTN_UP;
    if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_DOWN))  pad |= MD_BTN_DOWN;
    if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  pad |= MD_BTN_LEFT;
    if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) pad |= MD_BTN_RIGHT;
    if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_X))          pad |= MD_BTN_A;
    if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_A))          pad |= MD_BTN_B;
    if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_B))          pad |= MD_BTN_C;
    if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_START))      pad |= MD_BTN_START;

    Sint16 lx = SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_LEFTX);
    Sint16 ly = SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_LEFTY);
    if (lx < -12000) pad |= MD_BTN_LEFT;
    if (lx >  12000) pad |= MD_BTN_RIGHT;
    if (ly < -12000) pad |= MD_BTN_UP;
    if (ly >  12000) pad |= MD_BTN_DOWN;
    return pad;
}

/* Back + Start together quits, so a controller player never needs a keyboard. */
static bool quit_combo_held(SDL_GameController *ctrl) {
    return ctrl &&
           SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_BACK) &&
           SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_START);
}

int as_platform_run_sdl(md_system_t *sys, const as_config_t *cfg,
                        int max_frames, const char *screenshot_path) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        as_log_error("SDL_Init failed: %s\n", SDL_GetError());
        return AS_EXIT_VIDEO;
    }

    int scale = (cfg && cfg->scale >= 2 && cfg->scale <= 5) ? cfg->scale : 3;
    Uint32 win_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN;
    if (cfg && cfg->fullscreen) {
        win_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }

    SDL_Window *window = SDL_CreateWindow(
        "Alien Storm (Mega Drive — C11 Decompilation)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        MD_VDP_WIDTH * scale, MD_VDP_HEIGHT * scale,
        win_flags
    );
    if (!window) {
        as_log_error("SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return AS_EXIT_VIDEO;
    }

    SDL_Renderer *renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        as_log_error("SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return AS_EXIT_VIDEO;
    }
    SDL_RenderSetLogicalSize(renderer, MD_VDP_WIDTH, MD_VDP_HEIGHT);

    SDL_Texture *texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        MD_VDP_WIDTH, MD_VDP_HEIGHT
    );

    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    SDL_AudioDeviceID audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (audio_dev != 0) {
        SDL_PauseAudioDevice(audio_dev, 0);
    }

    /* Pads present at start arrive as SDL_CONTROLLERDEVICEADDED events too. */
    SDL_GameController *controllers[2] = { NULL, NULL };

    int16_t audio_buf[800 * 2];
    bool running = true;
    const double perf_freq = (double)SDL_GetPerformanceFrequency();
    const double target_frame_sec = 1.0 / 60.0;
    uint64_t next_frame_ticks = SDL_GetPerformanceCounter();

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) {
                running = false;
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED) {
                /* A pad plugged in after start takes the first free player slot. */
                SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(ev.cdevice.which);
                bool already_open = false;
                for (int i = 0; i < 2; ++i) {
                    if (controllers[i] &&
                        SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controllers[i])) == id) {
                        already_open = true;
                    }
                }
                for (int i = 0; i < 2 && !already_open; ++i) {
                    if (!controllers[i]) {
                        controllers[i] = SDL_GameControllerOpen(ev.cdevice.which);
                        break;
                    }
                }
            } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                for (int i = 0; i < 2; ++i) {
                    if (controllers[i] &&
                        SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controllers[i])) == ev.cdevice.which) {
                        SDL_GameControllerClose(controllers[i]);
                        controllers[i] = NULL;
                    }
                }
            }
        }

        if (quit_combo_held(controllers[0]) || quit_combo_held(controllers[1])) {
            running = false;
        }

        const uint8_t *keys = SDL_GetKeyboardState(NULL);
        sys->io.pad[0] = poll_keyboard_p1(keys) | poll_gamepad(controllers[0]);
        sys->io.pad[1] = poll_gamepad(controllers[1]);

        md_system_run_frame(sys);

        SDL_UpdateTexture(texture, NULL, sys->vdp.framebuffer, MD_VDP_WIDTH * (int)sizeof(uint32_t));
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        SDL_RenderPresent(renderer);

        if (audio_dev != 0) {
            /* Keep ~25-45 ms queued; adapt sample count smoothly instead of dropping frames */
            uint32_t queued = SDL_GetQueuedAudioSize(audio_dev);
            size_t samples = 735u;
            if (queued > 44100u * 4u / 16u) {
                samples = 720u;
            } else if (queued < 44100u * 4u / 45u) {
                samples = 750u;
            }
            md_audio_generate_samples(&sys->audio, audio_buf, samples, 44100);
            SDL_QueueAudio(audio_dev, audio_buf, (Uint32)(samples * 2u * sizeof(int16_t)));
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
        if (controllers[i]) SDL_GameControllerClose(controllers[i]);
    }
    if (audio_dev != 0) SDL_CloseAudioDevice(audio_dev);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return rc;
}
