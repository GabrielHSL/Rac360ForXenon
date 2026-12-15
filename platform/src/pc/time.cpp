// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Time on the PC: the standard library's steady clock and sleep.

#include "rac/platform/time.h"

#include <chrono>
#include <thread>

namespace rac::platform {

Nanoseconds now_ns() {
    const auto since_epoch = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<Nanoseconds>(std::chrono::duration_cast<std::chrono::nanoseconds>(since_epoch).count());
}

void sleep_ns(Nanoseconds duration) {
    std::this_thread::sleep_for(std::chrono::nanoseconds(duration));
}

}  // namespace rac::platform
