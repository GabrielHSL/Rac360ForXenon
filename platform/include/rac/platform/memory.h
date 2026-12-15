// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Memory: aligned allocation and the memory the platform has. The game was
// written for the EE's 32 MB; the port keeps that as its budget while the
// console has 512 MB unified, so the game's own map and allocator behave as on
// the PS2 (ADR-006 and PIPELINE.md, "[C] Camada de jogo / port").

#pragma once

#include <cstddef>

namespace rac::platform {

// The memory the game may map: what the PS2's EE saw.
inline constexpr std::size_t kGameMemoryBytes = 32u * 1024u * 1024u;

// What the platform has.
struct MemoryInfo {
    std::size_t game_bytes = kGameMemoryBytes;  // The game's budget (the EE's 32 MB).
    std::size_t physical_bytes = 0;              // The machine's memory, 0 when unknown.
};

// The memory of this platform.
MemoryInfo memory_info();

// Allocates `bytes` at `alignment` (a power of two, at least
// alignof(std::max_align_t)); null when it cannot.
void* allocate(std::size_t bytes, std::size_t alignment = 16);

// Frees what allocate() returned; null is ignored.
void deallocate(void* memory);

// The bytes allocated now and the most ever at once, for the log and tests.
struct AllocationStats {
    std::size_t current_bytes = 0;
    std::size_t peak_bytes = 0;
};
AllocationStats allocation_stats();

}  // namespace rac::platform
