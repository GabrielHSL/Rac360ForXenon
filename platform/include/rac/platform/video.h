// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Video: the game's screen as front buffers, shown at vblank. On the Xbox 360
// this is the xsdk's present (xsdk_present_*, 720p, two to four buffers); on
// the PC a memory buffer, for tests. What the game draws into it (the GS's
// rasteriser) is the renderer's, M10 and after (ADR-007).

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace rac::platform {

// One frame to draw into: 32-bit pixels, 0xAARRGGBB, `pitch_pixels` a row.
// On the console the buffer is the display's tiled front buffer: a solid fill
// is layout-independent, but drawing shapes needs the tiled writes the
// renderer brings (M10). The PC's buffer is linear.
struct Frame {
    std::uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    int pitch_pixels = 0;

    // Whether there is a frame to draw into.
    [[nodiscard]] bool valid() const { return pixels != nullptr; }

    // Fills the whole frame with one colour.
    void clear(std::uint32_t argb) {
        for (int row = 0; row < height; row++) {
            std::uint32_t* line = pixels + static_cast<std::ptrdiff_t>(row) * pitch_pixels;
            for (int x = 0; x < width; x++) {
                line[x] = argb;
            }
        }
    }
};

// The game's screen.
class Display {
public:
    // Opens the display. Returns null with the reason in `error` when there is
    // none (Xenia reports none, as the xsdk says).
    static std::unique_ptr<Display> open(std::string& error);

    // Closes the display, waiting for the frames queued to show.
    ~Display();
    Display(const Display&) = delete;
    Display& operator=(const Display&) = delete;

    // Waits up to `timeout_ms` for a front buffer and gives the frame to draw
    // into; the frame is invalid when none came.
    Frame begin(std::uint32_t timeout_ms);

    // Queues the frame begin() gave, to show at the next vblank.
    void present();

    // The frame's size, as the display gives it.
    [[nodiscard]] int width() const;
    [[nodiscard]] int height() const;

    // The frames presented so far.
    [[nodiscard]] std::uint64_t frames_presented() const;

private:
    Display();
    struct State;
    std::unique_ptr<State> m_state;
};

}  // namespace rac::platform
