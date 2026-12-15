// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Input on the Xbox 360: XAM's controller state (XamInputGetState), its
// buttons, sticks and triggers mapped to the neutral pad.

#include "rac/platform/input.h"

#include "xsdk/kernel.h"

namespace rac::platform {
namespace {

struct ButtonMapping {
    std::uint16_t xbox;  // INPUT_GAMEPAD_*
    PadButton pad;
};

constexpr ButtonMapping kButtonMappings[] = {
    {INPUT_GAMEPAD_DPAD_UP, PadButton::DpadUp},
    {INPUT_GAMEPAD_DPAD_DOWN, PadButton::DpadDown},
    {INPUT_GAMEPAD_DPAD_LEFT, PadButton::DpadLeft},
    {INPUT_GAMEPAD_DPAD_RIGHT, PadButton::DpadRight},
    {INPUT_GAMEPAD_START, PadButton::Start},
    {INPUT_GAMEPAD_BACK, PadButton::Back},
    {INPUT_GAMEPAD_LEFT_THUMB, PadButton::LeftThumb},
    {INPUT_GAMEPAD_RIGHT_THUMB, PadButton::RightThumb},
    {INPUT_GAMEPAD_LEFT_SHOULDER, PadButton::LeftShoulder},
    {INPUT_GAMEPAD_RIGHT_SHOULDER, PadButton::RightShoulder},
    {INPUT_GAMEPAD_GUIDE, PadButton::Guide},
    {INPUT_GAMEPAD_A, PadButton::A},
    {INPUT_GAMEPAD_B, PadButton::B},
    {INPUT_GAMEPAD_X, PadButton::X},
    {INPUT_GAMEPAD_Y, PadButton::Y},
};

}  // namespace

PadState read_pad(int port) {
    PadState pad;
    if (port < 0 || port >= kPadPorts) {
        return pad;
    }
    INPUT_STATE state {};
    if (XamInputGetState(static_cast<std::uint32_t>(port), 0, &state) != ERROR_SUCCESS) {
        return pad;  // no controller on this port
    }
    pad.connected = true;
    const INPUT_GAMEPAD& gamepad = state.gamepad;
    for (const ButtonMapping& mapping : kButtonMappings) {
        if ((gamepad.buttons & mapping.xbox) != 0) {
            pad.buttons |= static_cast<std::uint16_t>(mapping.pad);
        }
    }
    pad.left_x = gamepad.thumb_lx;
    pad.left_y = gamepad.thumb_ly;
    pad.right_x = gamepad.thumb_rx;
    pad.right_y = gamepad.thumb_ry;
    pad.left_trigger = gamepad.left_trigger;
    pad.right_trigger = gamepad.right_trigger;
    return pad;
}

}  // namespace rac::platform
