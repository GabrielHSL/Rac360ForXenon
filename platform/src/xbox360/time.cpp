// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Time on the Xbox 360: newlib's clock_gettime, which the xsdk runtime answers
// from the kernel's clock, and nanosleep.

#include "rac/platform/time.h"

#include <time.h>

namespace rac::platform {

Nanoseconds now_ns() {
    timespec stamp {};
    clock_gettime(CLOCK_MONOTONIC, &stamp);
    return static_cast<Nanoseconds>(stamp.tv_sec) * 1000000000u + static_cast<Nanoseconds>(stamp.tv_nsec);
}

void sleep_ns(Nanoseconds duration) {
    timespec request {};
    request.tv_sec = static_cast<time_t>(duration / 1000000000u);
    request.tv_nsec = static_cast<long>(duration % 1000000000u);
    nanosleep(&request, nullptr);
}

}  // namespace rac::platform
