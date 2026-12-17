// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The VIF filter of the 360 replay: a VIF1 stream as the game sends it, cut down to the DIRECT
// data the GS interpreter reads (the 2D path), dropping what feeds VU1 (UNPACK, MPG, MSCAL) by
// the sizes the VIF codes give. Pure bytes, so the PC tests can run it over a real dump.

#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace openrac::soft {

// Returns `stream` with only the DIRECT and DIRECTHL codes and their payloads kept.
std::vector<std::uint8_t> direct_only(std::span<const std::uint8_t> stream);

}  // namespace openrac::soft
