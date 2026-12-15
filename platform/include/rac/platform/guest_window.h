// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The guest's address space in windows, for a 32-bit host. The port on the PC
// reserves 4 GB so that any guest address is base + address with no check
// (port/runtime/memory.cpp); the Xenon has no 4 GB of address space, so each
// region the game uses is a window here and an address outside them is
// refused. gaddr is already 32-bit (port/runtime/include/openrac/guest.h), and
// the translation is the one point the G() macro would call.
//
// This is the prototype ADR-009 asks for before any larger commitment: a few
// windows, a few compares, and a null for a stray address.

#pragma once

#include <cstdint>

namespace rac::guest {

// Windows of the guest's address space, each backed by host memory.
class GuestWindow {
public:
    // The windows a title needs (the memory map has about ten regions).
    static constexpr int kMaxWindows = 16;

    // Maps `size` bytes of guest addresses from `guest_base` onto `host`.
    // False when the range is empty, wraps, overlaps another window, or the
    // table is full. Two windows may share `host` (the PS2's uncached aliases
    // of main RAM).
    bool add(std::uint32_t guest_base, std::uint32_t size, void* host);

    // The host address of a guest address, or null where nothing is mapped.
    [[nodiscard]] void* translate(std::uint32_t address) const;

    // The windows mapped now.
    [[nodiscard]] int count() const { return m_count; }

    // Unmaps them all.
    void clear() { m_count = 0; }

private:
    struct Window {
        std::uint32_t base = 0;
        std::uint32_t size = 0;
        std::uint8_t* host = nullptr;
    };

    Window m_windows[kMaxWindows]{};
    int m_count = 0;
};

}  // namespace rac::guest
