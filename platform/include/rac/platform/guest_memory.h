// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The PS2's memory, read and written with its order made explicit (ADR-006):
// the guest is little-endian, the host may be either (the PC is little, the
// Xenon big). Every access to the game's memory goes through these, never a
// memcpy of a PS2 struct or a cast of a pointer.
//
// The EE allows unaligned accesses, so these do too: they read and write byte
// by byte, which the compiler turns into a single load where it can. The
// helpers inline, so a hot read costs what a direct one does.

#pragma once

#include <bit>
#include <cstdint>
#include <cstring>

namespace rac::guest {

// The host's order, known at compile time.
[[nodiscard]] constexpr bool host_is_big_endian() {
    return std::endian::native == std::endian::big;
}

// The guest's order: the PS2's EE is little-endian.
[[nodiscard]] constexpr bool guest_is_little_endian() {
    return true;
}

inline std::uint16_t load_u16(const void* address) {
    const auto* bytes = static_cast<const std::uint8_t*>(address);
    return static_cast<std::uint16_t>(bytes[0] | bytes[1] << 8);
}

inline std::uint32_t load_u32(const void* address) {
    const auto* bytes = static_cast<const std::uint8_t*>(address);
    return static_cast<std::uint32_t>(bytes[0]) | static_cast<std::uint32_t>(bytes[1]) << 8 |
           static_cast<std::uint32_t>(bytes[2]) << 16 | static_cast<std::uint32_t>(bytes[3]) << 24;
}

inline std::uint64_t load_u64(const void* address) {
    const auto* bytes = static_cast<const std::uint8_t*>(address);
    std::uint64_t value = 0;
    for (int index = 7; index >= 0; index--) {
        value = value << 8 | bytes[index];
    }
    return value;
}

// Signed loads, sign-extended from their width.
inline std::int16_t load_s16(const void* address) {
    return static_cast<std::int16_t>(load_u16(address));
}

inline std::int32_t load_s32(const void* address) {
    return static_cast<std::int32_t>(load_u32(address));
}

// Floats and doubles, from the guest's bit pattern.
inline float load_f32(const void* address) {
    return std::bit_cast<float>(load_u32(address));
}

inline double load_f64(const void* address) {
    return std::bit_cast<double>(load_u64(address));
}

inline void store_u16(void* address, std::uint16_t value) {
    auto* bytes = static_cast<std::uint8_t*>(address);
    bytes[0] = static_cast<std::uint8_t>(value);
    bytes[1] = static_cast<std::uint8_t>(value >> 8);
}

inline void store_u32(void* address, std::uint32_t value) {
    auto* bytes = static_cast<std::uint8_t*>(address);
    bytes[0] = static_cast<std::uint8_t>(value);
    bytes[1] = static_cast<std::uint8_t>(value >> 8);
    bytes[2] = static_cast<std::uint8_t>(value >> 16);
    bytes[3] = static_cast<std::uint8_t>(value >> 24);
}

inline void store_u64(void* address, std::uint64_t value) {
    auto* bytes = static_cast<std::uint8_t*>(address);
    for (int index = 0; index < 8; index++) {
        bytes[index] = static_cast<std::uint8_t>(value >> (index * 8));
    }
}

inline void store_f32(void* address, float value) {
    store_u32(address, std::bit_cast<std::uint32_t>(value));
}

inline void store_f64(void* address, double value) {
    store_u64(address, std::bit_cast<std::uint64_t>(value));
}

// The halves of a 32-bit guest word: the low half is the first two bytes in
// memory, which is what the PS2's code calls the low half (bt3xbx's PS2_LOW).
[[nodiscard]] constexpr std::uint16_t low16(std::uint32_t word) {
    return static_cast<std::uint16_t>(word);
}

[[nodiscard]] constexpr std::uint16_t high16(std::uint32_t word) {
    return static_cast<std::uint16_t>(word >> 16);
}

// The low 32 bits of a 64-bit guest word (PS2_LD64's partner).
[[nodiscard]] constexpr std::uint32_t low32(std::uint64_t word) {
    return static_cast<std::uint32_t>(word);
}

// A bitfield of a guest word, as the PS2's compiler laid it out: bit 0 is the
// least significant bit, which is the first bit of the first byte in memory.
// No C bitfield is used, so the host compiler's layout never matters.
[[nodiscard]] constexpr std::uint32_t bits(std::uint32_t word, unsigned offset, unsigned width) {
    const std::uint32_t mask = width >= 32 ? 0xFFFFFFFFu : (1u << width) - 1;
    return (word >> offset) & mask;
}

// Puts `field` into those bits, keeping the others.
constexpr void set_bits(std::uint32_t& word, unsigned offset, unsigned width, std::uint32_t field) {
    const std::uint32_t mask = width >= 32 ? 0xFFFFFFFFu : (1u << width) - 1;
    word = (word & ~(mask << offset)) | ((field & mask) << offset);
}

// A signed bitfield, sign-extended from its width.
[[nodiscard]] constexpr std::int32_t signed_bits(std::uint32_t word, unsigned offset, unsigned width) {
    const std::uint32_t field = bits(word, offset, width);
    const std::uint32_t sign = 1u << (width - 1);
    return static_cast<std::int32_t>((field ^ sign) - sign);
}

}  // namespace rac::guest
