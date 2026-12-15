// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Audio on the Xbox 360: the xsdk's audio, which plays 256-sample frames of six
// float channels. Our stereo frames go in the front pair, the other four
// channels silent; a frame is filled as soon as one is free, so queue() takes
// what fits now and says how much.

#include "rac/platform/audio.h"

#include <algorithm>

#include "xsdk/audio.h"
#include "xsdk/kernel.h"

namespace rac::platform {

struct AudioOutput::State {
    std::uint32_t submitted = 0;  // frames queued into the xsdk
    bool open = false;
};

AudioOutput::AudioOutput() : m_state(std::make_unique<State>()) {}

std::unique_ptr<AudioOutput> AudioOutput::open(int frames_ahead, std::string& error) {
    const NTSTATUS status = xsdk_audio_open(frames_ahead > 0 ? static_cast<std::uint32_t>(frames_ahead) : 0);
    if (!NT_SUCCESS(status)) {
        error = "xsdk_audio_open failed";
        return nullptr;
    }
    auto output = std::unique_ptr<AudioOutput>(new AudioOutput());
    output->m_state->open = true;
    return output;
}

AudioOutput::~AudioOutput() {
    if (m_state->open) {
        xsdk_audio_close();
    }
}

int AudioOutput::queue(const std::int16_t* frames, int frame_count) {
    int written = 0;
    while (written < frame_count) {
        float* frame = nullptr;
        if (!NT_SUCCESS(xsdk_audio_next_frame(0, &frame)) || frame == nullptr) {
            break;  // no slot free now
        }
        // The xsdk's channel indices are separate anonymous enums, so name
        // them as ints before doing arithmetic.
        constexpr int kLeft = XSDK_AUDIO_FRONT_LEFT;
        constexpr int kRight = XSDK_AUDIO_FRONT_RIGHT;
        for (int sample = 0; sample < XSDK_AUDIO_FRAME_SAMPLES; sample++) {
            for (int channel = 0; channel < XSDK_AUDIO_CHANNELS; channel++) {
                frame[channel * XSDK_AUDIO_FRAME_SAMPLES + sample] = 0.0f;
            }
            if (written + sample < frame_count) {
                const std::int16_t* source = frames + (written + sample) * kAudioChannels;
                frame[kLeft * XSDK_AUDIO_FRAME_SAMPLES + sample] = source[0] / 32768.0f;
                frame[kRight * XSDK_AUDIO_FRAME_SAMPLES + sample] = source[1] / 32768.0f;
            }
        }
        xsdk_audio_queue_frame();
        written += std::min<int>(XSDK_AUDIO_FRAME_SAMPLES, frame_count - written);
    }
    m_state->submitted += static_cast<std::uint32_t>(written);
    return written;
}

int AudioOutput::queued_frames() const {
    XsdkAudioStats stats {};
    xsdk_audio_stats(&stats);
    return static_cast<int>(m_state->submitted - std::min(m_state->submitted, stats.played));
}

}  // namespace rac::platform
