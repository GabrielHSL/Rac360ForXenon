// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Input on the PC: no controller, so every port reads disconnected. The PC's
// keyboard and mouse come with the game's own frontend, not the platform.

#include "rac/platform/input.h"

namespace rac::platform {

PadState read_pad(int port) {
    (void)port;
    return PadState{};
}

}  // namespace rac::platform
