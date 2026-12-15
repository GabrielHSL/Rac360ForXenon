// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Input: the neutral pad's buttons, and the PC reading no controller.

#include <cstdint>

#include "check.h"
#include "rac/platform/input.h"

using namespace rac::platform;

void test_input() {
    for (int port = 0; port < kPadPorts; port++) {
        const PadState pad = read_pad(port);
        CHECK(!pad.connected);  // the PC has no controller
    }

    PadState pad;
    pad.buttons = static_cast<std::uint16_t>(PadButton::A) | static_cast<std::uint16_t>(PadButton::Start);
    CHECK(pad.held(PadButton::A));
    CHECK(pad.held(PadButton::Start));
    CHECK(!pad.held(PadButton::B));
    CHECK_EQ(pad.left_x, std::int16_t{0});
}
