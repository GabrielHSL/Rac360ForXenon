// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Memory on the Xbox 360: 512 MB unified, of which the game keeps its 32 MB
// EE budget (PIPELINE.md, "[C] Camada de jogo / port").

#include "rac/platform/memory.h"

namespace rac::platform {
namespace {

// The console's memory, GPU and CPU sharing it.
constexpr std::size_t kConsoleMemoryBytes = 512u * 1024u * 1024u;

}  // namespace

MemoryInfo memory_info() {
    MemoryInfo info;
    info.physical_bytes = kConsoleMemoryBytes;
    return info;
}

}  // namespace rac::platform
