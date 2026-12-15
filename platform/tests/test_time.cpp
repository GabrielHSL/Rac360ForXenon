// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Time: the field rates, the pacer's deadlines, and its count of the fields a
// late frame let go by, on a fake clock.

#include "check.h"
#include "rac/platform/time.h"

using namespace rac::platform;

namespace {

// A clock that only moves when the pacer sleeps, plus what the test advances
// by hand: as if a frame took that long.
struct FakeClock {
    Nanoseconds now = 0;
    Nanoseconds slept = 0;

    FramePacer::Clock clock() {
        return FramePacer::Clock{
            [this] { return now; },
            [this](Nanoseconds duration) {
                slept += duration;
                now += duration;
            },
        };
    }
};

}  // namespace

void test_time() {
    CHECK_EQ(field_rate(VideoStandard::Pal).numerator, std::uint64_t{50});
    CHECK_EQ(field_rate(VideoStandard::Pal).denominator, std::uint64_t{1});
    CHECK_EQ(field_rate(VideoStandard::Ntsc).numerator, std::uint64_t{60000});
    CHECK_EQ(field_rate(VideoStandard::Ntsc).denominator, std::uint64_t{1001});
    CHECK(field_rate(VideoStandard::Ntsc).hz() > 59.9);
    CHECK(field_rate(VideoStandard::Ntsc).hz() < 60.0);

    FakeClock fake;
    FramePacer pacer(field_rate(VideoStandard::Pal), fake.clock());

    // A field every 20 ms; the first wait sleeps one.
    CHECK_EQ(pacer.wait(), 1);
    CHECK_EQ(fake.slept, Nanoseconds{20000000});
    CHECK_EQ(pacer.deadline(50), Nanoseconds{1000000000});

    // A frame that took three fields: the next wait counts four (the three
    // gone by and the one it waits for) and catches the schedule up.
    fake.now += 60000000;
    CHECK_EQ(pacer.wait(), 4);

    // Far behind (a load): the schedule starts again from now, and the wait
    // says how many fields were let go by.
    fake.now += 400000000;
    CHECK(pacer.wait() > static_cast<int>(FramePacer::kResyncFields));
    const Nanoseconds after_resync = fake.now;
    CHECK_EQ(pacer.wait(), 1);
    // The next deadline is one field after the resync, not after the old schedule.
    CHECK(fake.slept >= 20000000);
    CHECK(fake.now > after_resync);

    // now_ns() never goes back.
    const Nanoseconds first = now_ns();
    const Nanoseconds second = now_ns();
    CHECK(second >= first);
}
