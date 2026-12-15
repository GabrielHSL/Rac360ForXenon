// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Audio: the game's sound out, 48 kHz stereo signed 16-bit, which is what the
// PS2's SPU2 mixes to. On the Xbox 360 the xsdk's audio takes 256-sample frames
// of six float channels; this contract is interleaved stereo, and the 360 side
// puts it in the front pair. The game's mixing (989snd) stays the game's.

#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace rac::platform {

// The game's sound format.
inline constexpr int kAudioRate = 48000;
inline constexpr int kAudioChannels = 2;

// One playback device.
class AudioOutput {
public:
    // Opens the default device, keeping `frames_ahead` frames ready (0: the
    // platform's default). Returns null with the reason in `error`.
    static std::unique_ptr<AudioOutput> open(int frames_ahead, std::string& error);

    // Closes the device.
    ~AudioOutput();
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;

    // Queues interleaved stereo frames; returns how many were taken (fewer
    // when the device is full).
    int queue(const std::int16_t* frames, int frame_count);

    // The frames queued and not played yet.
    [[nodiscard]] int queued_frames() const;

private:
    AudioOutput();
    struct State;
    std::unique_ptr<State> m_state;
};

}  // namespace rac::platform
