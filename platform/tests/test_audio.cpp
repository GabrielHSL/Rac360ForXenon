// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Audio: the stereo format and the queue, on the PC's silent output.

#include <vector>

#include "check.h"
#include "rac/platform/audio.h"

using namespace rac::platform;

void test_audio() {
    CHECK_EQ(kAudioRate, 48000);
    CHECK_EQ(kAudioChannels, 2);

    std::string error;
    auto output = AudioOutput::open(0, error);
    CHECK(output != nullptr);
    CHECK_EQ(output->queued_frames(), 0);

    std::vector<std::int16_t> frames(100 * kAudioChannels, 0);
    for (int frame = 0; frame < 100; frame++) {
        frames[frame * kAudioChannels] = static_cast<std::int16_t>(frame);
        frames[frame * kAudioChannels + 1] = static_cast<std::int16_t>(-frame);
    }
    CHECK_EQ(output->queue(frames.data(), 100), 100);
    CHECK_EQ(output->queued_frames(), 100);
    CHECK_EQ(output->queue(frames.data(), 50), 50);
    CHECK_EQ(output->queued_frames(), 150);
}
