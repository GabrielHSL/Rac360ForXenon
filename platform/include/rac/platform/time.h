// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Time: a monotonic clock, a sleep, and the frame pacer that holds the game
// loop to its field rate. The game runs at the PS2's field rate (PAL 50 Hz,
// NTSC 60000/1001 Hz); the pacer keeps a frame from finishing early or late.
//
// The contract is the same on the PC (for tests) and on the Xbox 360 (the
// xsdk runtime, newlib's clock_gettime over the kernel's clock).

#pragma once

#include <cstdint>
#include <functional>

namespace rac::platform {

using Nanoseconds = std::uint64_t;

// Nanoseconds since some fixed point; never goes back.
Nanoseconds now_ns();

// Sleeps for about this long.
void sleep_ns(Nanoseconds duration);

// The TV standard a game was made for, which sets its field rate.
enum class VideoStandard {
    Pal,  // 50 fields a second
    Ntsc  // 60000/1001 fields a second
};

// A rate as an exact fraction, so a long run does not drift.
struct Rate {
    std::uint64_t numerator = 50;    // Fields counted over `denominator` seconds.
    std::uint64_t denominator = 1;   // Seconds the numerator is counted over.

    // The rate in fields a second, for display and logs.
    [[nodiscard]] double hz() const {
        return static_cast<double>(numerator) / static_cast<double>(denominator);
    }

    friend bool operator==(const Rate&, const Rate&) = default;
};

// The field rate of a TV standard.
Rate field_rate(VideoStandard standard);

// Holds a loop to a fixed rate: each wait() sleeps to the next field's deadline,
// counted from the start of the schedule so small delays do not add up.
class FramePacer {
public:
    // The clock the pacer reads and sleeps on; tests pass a fake one.
    struct Clock {
        std::function<Nanoseconds()> now;               // The time now.
        std::function<void(Nanoseconds)> sleep;         // Sleeps for about this long.
    };

    // The real clock: now_ns() and sleep_ns().
    static Clock system_clock();

    // A pacer at `rate` whose schedule starts now.
    explicit FramePacer(Rate rate, Clock clock = system_clock());

    // Waits until the next field is due, then returns how many fields have
    // passed since the previous call: 1 when the frame was on time, more when
    // it ran long. A frame late by more than kResyncFields starts the schedule
    // again from now rather than racing to catch up.
    int wait();

    // Starts the schedule again from now (after a load or a pause).
    void reset();

    // The rate the pacer holds to.
    [[nodiscard]] Rate rate() const { return m_rate; }

    // The deadline of field `index` after the start of the schedule.
    [[nodiscard]] Nanoseconds deadline(std::uint64_t index) const;

    // How many fields late a frame may be before the schedule starts again.
    static constexpr std::uint64_t kResyncFields = 8;

private:
    Rate m_rate;                // The rate it holds to.
    Clock m_clock;              // The clock it reads and sleeps on.
    Nanoseconds m_start = 0;    // When the schedule started.
    std::uint64_t m_index = 0;   // Fields since m_start.
};

}  // namespace rac::platform
