// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Video: the front buffer round trip, on the PC's memory display.

#include <cstdint>

#include "check.h"
#include "rac/platform/video.h"

using namespace rac::platform;

void test_video() {
    std::string error;
    auto display = Display::open(error);
    CHECK(display != nullptr);
    CHECK(display->width() > 0);
    CHECK(display->height() > 0);

    Frame frame = display->begin(1000);
    CHECK(frame.valid());
    CHECK_EQ(frame.width, display->width());
    CHECK_EQ(frame.height, display->height());
    CHECK_EQ(frame.pitch_pixels, display->width());

    frame.clear(0xFF102030u);
    CHECK_EQ(frame.pixels[0], std::uint32_t{0xFF102030u});
    const int last = (frame.height - 1) * frame.pitch_pixels + frame.width - 1;
    CHECK_EQ(frame.pixels[last], std::uint32_t{0xFF102030u});

    display->present();
    CHECK_EQ(display->frames_presented(), std::uint64_t{1});
    display->present();  // nothing began: not counted
    CHECK_EQ(display->frames_presented(), std::uint64_t{1});
}
