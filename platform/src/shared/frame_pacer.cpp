// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The frame pacer, which is the same on every platform: it only reads the
// clock and sleeps through the functions the platform gives.

#include "rac/platform/time.h"

#include <algorithm>
#include <cstdint>

namespace rac::platform {
namespace {

// The length of one field at `rate`, in nanoseconds (rounded). The rates are
// small fractions (50/1, 60000/1001), so the 64-bit product does not overflow;
// the console's PowerPC has no 128-bit integer to reach for anyway.
Nanoseconds field_ns(Rate rate) {
    return rate.denominator * 1000000000ull / rate.numerator;
}

}  // namespace

Rate field_rate(VideoStandard standard) {
    switch (standard) {
        case VideoStandard::Pal:
            return Rate{50, 1};
        case VideoStandard::Ntsc:
            return Rate{60000, 1001};
    }
    return Rate{50, 1};
}

FramePacer::Clock FramePacer::system_clock() {
    return Clock{
        [] { return now_ns(); },
        [](Nanoseconds duration) { sleep_ns(duration); },
    };
}

FramePacer::FramePacer(Rate rate, Clock clock) : m_rate(rate), m_clock(std::move(clock)), m_start(m_clock.now()) {}

Nanoseconds FramePacer::deadline(std::uint64_t index) const {
    // index is the fields since the start (some hours of play at most), so the
    // product stays well inside 64 bits.
    return m_start + index * field_ns(m_rate);
}

int FramePacer::wait() {
    const Nanoseconds now = m_clock.now();
    const Nanoseconds last = deadline(m_index);
    const Nanoseconds period = field_ns(m_rate);

    // How many fields went by since the last one returned: one, or more when
    // the frame ran long.
    std::uint64_t fields = 1;
    if (now > last) {
        fields = static_cast<std::uint64_t>((now - last) / period) + 1;
    }

    if (fields > kResyncFields) {
        // Far behind (a load, a paused debugger): start the schedule again
        // rather than race to catch up.
        const int elapsed = static_cast<int>(fields);
        reset();
        return elapsed;
    }

    m_index += fields;
    const Nanoseconds target = deadline(m_index);
    if (target > now) {
        m_clock.sleep(target - now);
    }
    return static_cast<int>(fields);
}

void FramePacer::reset() {
    m_start = m_clock.now();
    m_index = 0;
}

}  // namespace rac::platform
