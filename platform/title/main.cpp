// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The platform's smoke title: exercises each service the contract gives and
// writes what it did to the log (the xsdk's on the console, stderr on the PC).
// Built for the Xbox 360 and packed into a .xex; boot it on an RGH/JTAG console
// or in Xenia and read the log.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "rac/platform/audio.h"
#include "rac/platform/file.h"
#include "rac/platform/guest_memory.h"
#include "rac/platform/guest_window.h"
#include "rac/platform/input.h"
#include "rac/platform/log.h"
#include "rac/platform/ps2float.h"
#include "rac/platform/memory.h"
#include "rac/platform/thread.h"
#include "rac/platform/time.h"
#include "rac/platform/video.h"

using namespace rac::platform;
namespace guest = rac::guest;
namespace ps2float = rac::ps2float;

// Generated on every build (cmake/build_stamp.cmake): the commit and time.
extern const char rac_build_stamp[];

int main() {
    logf(LogLevel::Info, "platform: Rac360 platform (title 0x52433630), build %s", rac_build_stamp);

    const MemoryInfo memory = memory_info();
    logf(LogLevel::Info, "platform: the game's %u MB, the machine's %u MB",
        static_cast<unsigned>(memory.game_bytes >> 20), static_cast<unsigned>(memory.physical_bytes >> 20));

    const Rate pal = field_rate(VideoStandard::Pal);
    logf(LogLevel::Info, "platform: PAL is %.3f fields a second", pal.hz());
    FramePacer pacer(pal);
    for (int field = 0; field < 10; field++) {
        pacer.wait();
    }
    log(LogLevel::Info, "platform: ten fields paced");

    void* block = allocate(4096, 64);
    logf(LogLevel::Info, "platform: 4096 bytes at %p, %s", block, block != nullptr ? "aligned" : "failed");
    deallocate(block);

    std::atomic<int> ran{0};
    std::string error;
    auto thread = Thread::start([&ran] {
        ran = 1;
        log(LogLevel::Info, "platform: the worker ran");
    }, ThreadOptions{}, &error);
    if (thread != nullptr) {
        thread->join();
        logf(LogLevel::Info, "platform: the worker ran on hardware thread %d", thread->hardware_thread());
    } else {
        logf(LogLevel::Error, "platform: no thread: %s", error.c_str());
    }
    logf(LogLevel::Info, "platform: the worker's flag is %d", ran.load());

    auto written = File::open("platform_test.bin", OpenMode::Write, error);
    if (written != nullptr) {
        const char text[] = "platform";
        written->write(text, sizeof text - 1);
        written.reset();
        auto read = File::open("platform_test.bin", OpenMode::Read, error);
        char buffer[16] = {};
        const std::size_t bytes = read != nullptr ? read->read(buffer, sizeof buffer) : 0;
        logf(LogLevel::Info, "platform: read back %u bytes: %s", static_cast<unsigned>(bytes), buffer);
    } else {
        logf(LogLevel::Warning, "platform: no writable file here: %s", error.c_str());
    }

    std::string display_error;
    auto display = Display::open(display_error);
    if (display != nullptr) {
        logf(LogLevel::Info, "platform: display %dx%d", display->width(), display->height());
        for (int index = 0; index < 60; index++) {
            Frame frame = display->begin(1000);
            if (!frame.valid()) {
                log(LogLevel::Warning, "platform: no front buffer");
                break;
            }
            const std::uint32_t red = static_cast<std::uint32_t>(index * 4);
            frame.clear(0xFF000000u | (red << 16) | ((255 - red) << 8));
            display->present();
            const PadState pad = read_pad(0);
            if (pad.connected && pad.held(PadButton::Back)) {
                log(LogLevel::Info, "platform: Back, leaving");
                break;
            }
            pacer.wait();
        }
        logf(LogLevel::Info, "platform: %llu frames shown",
            static_cast<unsigned long long>(display->frames_presented()));
    } else {
        logf(LogLevel::Warning, "platform: no display: %s", display_error.c_str());
    }

    std::string audio_error;
    auto audio = AudioOutput::open(0, audio_error);
    if (audio != nullptr) {
        constexpr int kToneFrames = kAudioRate / 2;  // half a second
        std::vector<std::int16_t> tone(static_cast<std::size_t>(kToneFrames) * kAudioChannels);
        for (int frame = 0; frame < kToneFrames; frame++) {
            const std::int16_t value = static_cast<std::int16_t>((frame / 100) % 2 == 0 ? 6000 : -6000);
            tone[static_cast<std::size_t>(frame) * kAudioChannels] = value;
            tone[static_cast<std::size_t>(frame) * kAudioChannels + 1] = value;
        }
        const int queued = audio->queue(tone.data(), kToneFrames);
        logf(LogLevel::Info, "platform: queued %d tone frames, %d waiting", queued, audio->queued_frames());
        sleep_ns(500000000);  // let it play
    } else {
        logf(LogLevel::Warning, "platform: no audio: %s", audio_error.c_str());
    }

    // The guest memory helpers on this host: the same bytes give the same values.
    {
        const std::uint8_t bytes[4] = {0x78, 0x56, 0x34, 0x12};
        float one = 0.0f;
        guest::store_f32(&one, 1.0f);
        logf(LogLevel::Info, "platform: guest word %08X (want 12345678), 1.0f as %08X (want 3F800000)",
            guest::load_u32(bytes), guest::load_u32(&one));
    }

    // The PS2 float layer on this host: the same vectors as the PC tests.
    {
        const float tie = ps2float::add(ps2float::from_bits(0x3F800000u), ps2float::from_bits(0x33800000u));
        const float overflow = ps2float::mul(ps2float::from_bits(0x7F61B1E6u), ps2float::from_bits(0x41200000u));
        logf(LogLevel::Info, "platform: ps2float tie %08X (want 3F800000), overflow %08X (want 7F800000)",
            ps2float::to_bits(tie), ps2float::to_bits(overflow));
    }

    // The guest's windows in a 32-bit host: the map, an alias, a stray address.
    {
        static std::uint8_t ram[64 * 1024];
        static std::uint8_t port[4096];
        guest::GuestWindow space;
        const bool mapped = space.add(0x00000000u, sizeof ram, ram) && space.add(0x20000000u, sizeof ram, ram)
            && space.add(0xE0000000u, sizeof port, port);
        ram[0x10] = 0x5A;
        auto* alias = static_cast<std::uint8_t*>(space.translate(0x20000010u));
        logf(LogLevel::Info, "platform: windows %s, alias %s, stray %s",
            mapped ? "mapped" : "failed", alias != nullptr && *alias == 0x5A ? "shares" : "differs",
            space.translate(0x40000000u) == nullptr ? "refused" : "mapped");
    }

    log(LogLevel::Info, "platform: done");
    return 0;
}
