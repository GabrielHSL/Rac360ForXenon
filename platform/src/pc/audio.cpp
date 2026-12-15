// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Audio on the PC: a queue of frames, for tests. Nothing is played.

#include "rac/platform/audio.h"

#include <deque>
#include <vector>

namespace rac::platform {

struct AudioOutput::State {
    std::deque<std::int16_t> samples;  // interleaved stereo
};

AudioOutput::AudioOutput() : m_state(std::make_unique<State>()) {}

std::unique_ptr<AudioOutput> AudioOutput::open(int frames_ahead, std::string& error) {
    (void)frames_ahead;
    (void)error;
    return std::unique_ptr<AudioOutput>(new AudioOutput());
}

AudioOutput::~AudioOutput() = default;

int AudioOutput::queue(const std::int16_t* frames, int frame_count) {
    for (int frame = 0; frame < frame_count; frame++) {
        for (int channel = 0; channel < kAudioChannels; channel++) {
            m_state->samples.push_back(frames[frame * kAudioChannels + channel]);
        }
    }
    return frame_count;
}

int AudioOutput::queued_frames() const {
    return static_cast<int>(m_state->samples.size() / kAudioChannels);
}

}  // namespace rac::platform
