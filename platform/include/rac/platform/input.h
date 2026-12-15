// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Input: the console's controllers as one neutral pad state. What the game reads
// (the DualShock 2 model of the PS2 pad library) is the game layer's mapping of
// this; the platform does not decide which button is Cross.

#pragma once

#include <cstdint>

namespace rac::platform {

// The controllers the console takes.
inline constexpr int kPadPorts = 4;

// One pad's buttons, a bit each.
enum class PadButton : std::uint16_t {
    DpadUp = 1u << 0,
    DpadDown = 1u << 1,
    DpadLeft = 1u << 2,
    DpadRight = 1u << 3,
    Start = 1u << 4,
    Back = 1u << 5,
    LeftThumb = 1u << 6,
    RightThumb = 1u << 7,
    LeftShoulder = 1u << 8,
    RightShoulder = 1u << 9,
    Guide = 1u << 10,
    A = 1u << 11,
    B = 1u << 12,
    X = 1u << 13,
    Y = 1u << 14,
};

// One controller now.
struct PadState {
    bool connected = false;           // a controller is on this port
    std::uint16_t buttons = 0;         // PadButton bits, set while held
    std::int16_t left_x = 0;           // -32768 left .. 32767 right
    std::int16_t left_y = 0;           // -32768 up .. 32767 down
    std::int16_t right_x = 0;
    std::int16_t right_y = 0;
    std::uint8_t left_trigger = 0;     // 0 released .. 255 fully pressed
    std::uint8_t right_trigger = 0;

    // Whether `button` is held.
    [[nodiscard]] bool held(PadButton button) const {
        return (buttons & static_cast<std::uint16_t>(button)) != 0;
    }
};

// Reads controller `port` (0 to kPadPorts - 1) now. The PC has none, so it
// reads disconnected; on the console it is XAM's XamInputGetState.
PadState read_pad(int port);

}  // namespace rac::platform
