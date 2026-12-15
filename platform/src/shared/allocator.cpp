// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The aligned allocator, shared by every platform: malloc and free, with the
// block's own header keeping its size for the statistics.

#include "rac/platform/memory.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <algorithm>

namespace rac::platform {
namespace {

// Just before each block the platform hands out: where it came from and how
// big it is.
struct Header {
    void* raw;          // What malloc returned.
    std::size_t bytes;  // The size asked for.
};

std::atomic<std::size_t> g_current{0};
std::atomic<std::size_t> g_peak{0};

}  // namespace

void* allocate(std::size_t bytes, std::size_t alignment) {
    alignment = std::max(alignment, alignof(std::max_align_t));
    const std::size_t total = bytes + alignment + sizeof(Header);
    void* raw = std::malloc(total);
    if (raw == nullptr) {
        return nullptr;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(raw) + sizeof(Header);
    const std::uintptr_t aligned = (base + alignment - 1) & ~static_cast<std::uintptr_t>(alignment - 1);
    auto* header = reinterpret_cast<Header*>(aligned - sizeof(Header));
    header->raw = raw;
    header->bytes = bytes;

    const std::size_t current = g_current.fetch_add(bytes) + bytes;
    std::size_t peak = g_peak.load();
    while (current > peak && !g_peak.compare_exchange_weak(peak, current)) {
    }
    return reinterpret_cast<void*>(aligned);
}

void deallocate(void* memory) {
    if (memory == nullptr) {
        return;
    }
    auto* header = reinterpret_cast<Header*>(reinterpret_cast<std::uintptr_t>(memory) - sizeof(Header));
    g_current.fetch_sub(header->bytes);
    std::free(header->raw);
}

AllocationStats allocation_stats() {
    return AllocationStats{g_current.load(), g_peak.load()};
}

}  // namespace rac::platform
