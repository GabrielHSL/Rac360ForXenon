// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The 360's sound output: the port mixes on its own thread (openrac_sound_render) and queues the
// frames to the console's audio device through the platform contract (rac/platform/audio.h, 48 kHz
// stereo signed 16-bit, the PS2's SPU2 mix). On the PC the port's SDL audio does this; the console
// has no SDL, so this is the same pull loop over the xsdk's audio. The movie player hands its own
// frames to the same device (openrac_xsdk_audio_push), between the mixer's.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "openrac/sound_engine.h"
#include "rac/platform/audio.h"

namespace {

// One mix's frames; the device keeps a few of them ahead.
constexpr int kFrames = 512;

// The frames queued and not played yet below which the loop mixes more: two mixes.
constexpr int kLowWater = 2 * kFrames;

// How long the loop sleeps when the device is full enough.
constexpr std::chrono::milliseconds kIdle{5};

// The console's one device, once open, and the lock its queue takes: the mixer thread and the
// movie player both hand it frames, and its queue and counts are not thread-safe themselves.
std::mutex g_device_lock;
std::atomic<rac::platform::AudioOutput*> g_device{nullptr};

}  // namespace

// Starts the console's sound output, once; nothing happens when there is no device.
extern "C" void openrac_xsdk_audio_start(void) {
    static bool started = false;

    if (started) {
        return;
    }
    started = true;

    std::string error;
    std::unique_ptr<rac::platform::AudioOutput> output =
        rac::platform::AudioOutput::open(0, error);

    // No device on this console: the game runs silent.
    if (output == nullptr) {
        return;
    }

    // The movie player reaches the device by this pointer; the thread keeps it alive.
    g_device.store(output.get());

    // The device outlives the thread (detached, for the program's life), so it is moved in.
    std::thread([output = std::move(output)]() mutable {
        std::vector<std::int16_t> frames(2 * kFrames);

        for (;;) {
            int queued = 0;
            {
                const std::lock_guard hold(g_device_lock);
                queued = output->queued_frames();
            }

            // Mix while the device has room; otherwise wait for it to play.
            if (queued < kLowWater) {
                openrac_sound_render(frames.data(), kFrames);

                int at = 0;
                while (at < kFrames) {
                    int took = 0;
                    {
                        const std::lock_guard hold(g_device_lock);
                        took = output->queue(frames.data() + 2 * at, kFrames - at);
                    }
                    if (took <= 0) {
                        break;
                    }
                    at += took;
                }
            } else {
                std::this_thread::sleep_for(kIdle);
            }
        }
    }).detach();
}

// Queues the movie player's frames into the console's device; returns how many it took (0 when
// there is no device or no room). Called from the game's thread while the mixer thread runs.
extern "C" int openrac_xsdk_audio_push(const std::int16_t* frames, int frame_count) {
    rac::platform::AudioOutput* const device = g_device.load();

    if (device == nullptr) {
        return 0;
    }

    const std::lock_guard hold(g_device_lock);

    return device->queue(frames, frame_count);
}

// The frames handed to the device and not played yet: the movie player's clock.
extern "C" int openrac_xsdk_audio_queued(void) {
    rac::platform::AudioOutput* const device = g_device.load();

    if (device == nullptr) {
        return 0;
    }

    const std::lock_guard hold(g_device_lock);

    return device->queued_frames();
}
