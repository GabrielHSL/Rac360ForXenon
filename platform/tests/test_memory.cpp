// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Memory: aligned allocation, the statistics, and the game's budget.

#include <cstdint>

#include "check.h"
#include "rac/platform/memory.h"

using namespace rac::platform;

void test_memory() {
    const MemoryInfo info = memory_info();
    CHECK_EQ(info.game_bytes, kGameMemoryBytes);
    CHECK_EQ(info.game_bytes, std::size_t{32u * 1024u * 1024u});

    const AllocationStats before = allocation_stats();
    void* block = allocate(1000, 64);
    CHECK(block != nullptr);
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(block) % 64, std::uintptr_t{0});
    CHECK(allocation_stats().current_bytes >= before.current_bytes + 1000);

    void* other = allocate(64);
    CHECK(other != nullptr);
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(other) % 16, std::uintptr_t{0});

    deallocate(block);
    deallocate(other);
    deallocate(nullptr);
    CHECK_EQ(allocation_stats().current_bytes, before.current_bytes);
    CHECK(allocation_stats().peak_bytes >= before.peak_bytes + 1064);
}
