// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Video on the Xbox 360: the xsdk's present, 720p, two front buffers, a frame
// a vblank (xsdk/present.h). The GPU resolves the frame into the front buffer
// the display scans out.

#include "rac/platform/video.h"

#include "xsdk/kernel.h"
#include "xsdk/gpu.h"
#include "xsdk/present.h"

namespace rac::platform {
namespace {

constexpr std::uint32_t kBuffers = 2;
constexpr std::uint32_t kSwapInterval = 1;  // a vblank a frame

}  // namespace

struct Display::State {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t address = 0;
    std::uint32_t* pixels = nullptr;
    std::uint64_t presented = 0;
    bool in_frame = false;
};

Display::Display() : m_state(std::make_unique<State>()) {}

std::unique_ptr<Display> Display::open(std::string& error) {
    auto display = std::unique_ptr<Display>(new Display());
    // The GPU is taken before the display (xsdk/display.h).
    NTSTATUS status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        error = "xsdk_gpu_open failed";
        return nullptr;
    }
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    status = xsdk_present_open(XSDK_DISPLAY_720P, kBuffers, kSwapInterval, &width, &height);
    if (!NT_SUCCESS(status)) {
        (void)xsdk_gpu_close();
        error = "xsdk_present_open failed";
        return nullptr;
    }
    display->m_state->width = width;
    display->m_state->height = height;
    return display;
}

Display::~Display() {
    xsdk_present_close();
}

Frame Display::begin(std::uint32_t timeout_ms) {
    std::uint32_t address = 0;
    const NTSTATUS status = xsdk_present_begin(&address, timeout_ms);
    if (!NT_SUCCESS(status)) {
        m_state->in_frame = false;
        return Frame{};
    }
    m_state->address = address;
    // present_pixels is volatile: the CPU's view of the front buffer.
    m_state->pixels = const_cast<std::uint32_t*>(xsdk_present_pixels(address));
    m_state->in_frame = true;
    return Frame{m_state->pixels, static_cast<int>(m_state->width), static_cast<int>(m_state->height),
        static_cast<int>(m_state->width)};
}

void Display::present() {
    if (m_state->in_frame) {
        xsdk_present_end();
        m_state->presented++;
        m_state->in_frame = false;
    }
}

int Display::width() const {
    return static_cast<int>(m_state->width);
}

int Display::height() const {
    return static_cast<int>(m_state->height);
}

std::uint64_t Display::frames_presented() const {
    return m_state->presented;
}

}  // namespace rac::platform
