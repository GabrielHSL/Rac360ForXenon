// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The console's stand-in for SDL's header: the few names the port's shared headers use. Nothing on
// the 360 goes through SDL - the pad and the display are the xsdk's, through rac::platform - so
// these exist only so the world driver's headers compile. The window build uses the real SDL.
#pragma once

typedef int SDL_Scancode;
typedef int SDL_GamepadButton;
typedef int SDL_GamepadAxis;

enum { SDL_GAMEPAD_BUTTON_COUNT = 32, SDL_GAMEPAD_AXIS_COUNT = 8 };

typedef union SDL_Event {
    unsigned type;
    unsigned char padding[56];
} SDL_Event;

typedef struct SDL_Haptic SDL_Haptic;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;

// No keyboard on the console: every key reads up.
static inline const unsigned char* SDL_GetKeyboardState(int* count) {
    static unsigned char keys[512] = {0};
    if (count != 0) {
        *count = 512;
    }
    return keys;
}

static inline int SDL_IsMainThread(void) {
    return 1;
}
