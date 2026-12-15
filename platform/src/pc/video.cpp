// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Video on the PC: a memory front buffer, so the contract is tested without a
// display or a graphics library. Nothing is shown; present() counts frames.

#include "rac/platform/video.h"

#include <vector>

namespace rac::platform {
namespace {

constexpr int kWidth = 640;
constexpr int kHeight = 480;

}  // namespace

struct Display::State {
    std::vector<std::uint32_t> pixels = std::vector<std::uint32_t>(static_cast<std::size_t>(kWidth) * kHeight);
    std::uint64_t presented = 0;
    bool in_frame = false;
};

Display::Display() : m_state(std::make_unique<State>()) {}

std::unique_ptr<Display> Display::open(std::string& error) {
    (void)error;
    return std::unique_ptr<Display>(new Display());
}

Display::~Display() = default;

Frame Display::begin(std::uint32_t timeout_ms) {
    (void)timeout_ms;
    m_state->in_frame = true;
    return Frame{m_state->pixels.data(), kWidth, kHeight, kWidth};
}

void Display::present() {
    if (m_state->in_frame) {
        m_state->presented++;
        m_state->in_frame = false;
    }
}

int Display::width() const {
    return kWidth;
}

int Display::height() const {
    return kHeight;
}

std::uint64_t Display::frames_presented() const {
    return m_state->presented;
}

}  // namespace rac::platform
