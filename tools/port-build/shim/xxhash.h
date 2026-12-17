// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// A stand-in for xxHash on the 360 build: the port's PCSX2 texture-pack path hashes its pictures
// with XXH3 (pcsx2_pack.cpp, XXH_INLINE_ALL), but the 360 build does not fetch the dependency.
// The 360 game package has no PCSX2 texture pack, so these keys only have to be stable and
// collision-resistant within a run, not the same values as xxHash's: a 64-bit FNV-1a is.
//
// The real header, from the port's dependency, is used on every other build.

#pragma once

#include <cstddef>
#include <cstdint>

using XXH3_state_t = struct XXH3_state {
    std::uint64_t hash;
};

inline std::uint64_t XXH3_64bits(const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint64_t hash = 0xCBF29CE484222325ull;
    for (std::size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 0x100000001B3ull;
    }
    return hash;
}

inline void XXH3_64bits_reset(XXH3_state_t* state) {
    state->hash = 0xCBF29CE484222325ull;
}

inline void XXH3_64bits_update(XXH3_state_t* state, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) {
        state->hash ^= bytes[i];
        state->hash *= 0x100000001B3ull;
    }
}

inline std::uint64_t XXH3_64bits_digest(XXH3_state_t* state) {
    return state->hash;
}
