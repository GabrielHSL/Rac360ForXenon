// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Memory on the PC: the machine's own memory, for the log, beside the game's
// 32 MB budget.

#include "rac/platform/memory.h"

#include <unistd.h>

namespace rac::platform {

MemoryInfo memory_info() {
    MemoryInfo info;
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long page_bytes = sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && page_bytes > 0) {
        info.physical_bytes = static_cast<std::size_t>(pages) * static_cast<std::size_t>(page_bytes);
    }
    return info;
}

}  // namespace rac::platform
