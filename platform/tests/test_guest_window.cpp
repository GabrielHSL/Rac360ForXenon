// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The guest's windows: the PS2's map in a 32-bit host, aliases sharing memory,
// stray addresses refused, overlapping and wrapping ranges rejected.

#include <cstdint>
#include <vector>

#include "check.h"
#include "rac/platform/guest_window.h"

using namespace rac::guest;

void test_guest_window() {
    std::vector<std::uint8_t> ram(32u * 1024u * 1024u, 0);
    std::vector<std::uint8_t> ee_regs(0x10000, 0);
    std::vector<std::uint8_t> scratchpad(0x4000, 0);
    std::vector<std::uint8_t> port(0x800000, 0);

    GuestWindow space;
    CHECK_EQ(space.count(), 0);
    CHECK(space.add(0x00000000u, 0x02000000u, ram.data()));          // main RAM
    CHECK(space.add(0x20000000u, 0x02000000u, ram.data()));          // its uncached alias
    CHECK(space.add(0x10000000u, 0x00010000u, ee_regs.data()));      // EE registers
    CHECK(space.add(0x70000000u, 0x00004000u, scratchpad.data()));   // scratchpad
    CHECK(space.add(0xE0000000u, 0x00800000u, port.data()));         // the port's region
    CHECK_EQ(space.count(), 5);

    // Inside a window.
    CHECK(space.translate(0x00000100) == ram.data() + 0x100);
    CHECK(space.translate(0x10000010) == ee_regs.data() + 0x10);
    CHECK(space.translate(0xE0000000) == port.data());

    // An alias is another window onto the same memory.
    ram[0x100] = 0x5A;
    auto* alias = static_cast<std::uint8_t*>(space.translate(0x20000100));
    CHECK(alias == ram.data() + 0x100);
    CHECK_EQ(*alias, std::uint8_t{0x5A});

    // The last byte of a window, and the first outside it.
    CHECK(space.translate(0x01FFFFFF) != nullptr);
    CHECK(space.translate(0x02000000) == nullptr);
    CHECK(space.translate(0x7FFFFFFF) == nullptr);
    CHECK(space.translate(0xFFFFFFFF) == nullptr);

    // Overlapping and wrapping ranges are refused.
    CHECK(!space.add(0x01000000u, 0x1000u, ram.data()));
    CHECK(!space.add(0xFFFFFFFFu, 2u, ram.data()));
    CHECK(!space.add(0x30000000u, 0u, ram.data()));
    CHECK(!space.add(0x30000000u, 0x1000u, nullptr));
    CHECK_EQ(space.count(), 5);

    // A full table refuses more.
    GuestWindow full;
    std::vector<std::uint8_t> page(0x1000, 0);
    for (int index = 0; index < GuestWindow::kMaxWindows; index++) {
        CHECK(full.add(static_cast<std::uint32_t>(index) * 0x10000u, 0x1000u, page.data()));
    }
    CHECK(!full.add(0x1000000u, 0x1000u, page.data()));
    CHECK_EQ(full.count(), GuestWindow::kMaxWindows);

    space.clear();
    CHECK_EQ(space.count(), 0);
    CHECK(space.translate(0x00000100) == nullptr);
}
