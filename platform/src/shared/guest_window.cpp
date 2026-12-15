// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The guest's windows: a linear scan of a handful of ranges.

#include "rac/platform/guest_window.h"

#include <cstddef>

namespace rac::guest {

bool GuestWindow::add(std::uint32_t guest_base, std::uint32_t size, void* host) {
    if (size == 0 || host == nullptr || m_count == kMaxWindows) {
        return false;
    }
    // The range must not wrap around the 32-bit space.
    if (size - 1 > 0xFFFFFFFFu - guest_base) {
        return false;
    }
    const std::uint64_t end = static_cast<std::uint64_t>(guest_base) + size;
    for (int index = 0; index < m_count; index++) {
        const Window& window = m_windows[index];
        const std::uint64_t window_end = static_cast<std::uint64_t>(window.base) + window.size;
        if (guest_base < window_end && window.base < end) {
            return false;  // overlaps a window already there
        }
    }
    m_windows[m_count] = Window{guest_base, size, static_cast<std::uint8_t*>(host)};
    m_count++;
    return true;
}

void* GuestWindow::translate(std::uint32_t address) const {
    for (int index = 0; index < m_count; index++) {
        const Window& window = m_windows[index];
        // Unsigned arithmetic: in the window exactly when the difference is
        // smaller than its size, no overflow test needed.
        if (address - window.base < window.size) {
            return window.host + (address - window.base);
        }
    }
    return nullptr;
}

}  // namespace rac::guest
