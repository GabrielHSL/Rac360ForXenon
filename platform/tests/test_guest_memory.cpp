// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The guest memory helpers: known byte patterns read the same on a little or a
// big host, unaligned reads work, floats keep their bits, and the bitfields
// follow the PS2's least-significant-bit-first layout.

#include <cstdint>
#include <cstring>

#include "check.h"
#include "rac/platform/guest_memory.h"

using namespace rac::guest;

void test_guest_memory() {
    // The PS2's little-endian word: 78 56 34 12 in memory is 0x12345678.
    const std::uint8_t word[4] = {0x78, 0x56, 0x34, 0x12};
    CHECK_EQ(load_u32(word), std::uint32_t{0x12345678});
    CHECK_EQ(load_u16(word), std::uint16_t{0x5678});
    CHECK_EQ(low16(load_u32(word)), std::uint16_t{0x5678});
    CHECK_EQ(high16(load_u32(word)), std::uint16_t{0x1234});

    // Signed, sign-extended.
    const std::uint8_t minus_one[2] = {0xFF, 0xFF};
    CHECK_EQ(load_s16(minus_one), std::int16_t{-1});
    const std::uint8_t minus_two[4] = {0xFE, 0xFF, 0xFF, 0xFF};
    CHECK_EQ(load_s32(minus_two), std::int32_t{-2});

    // Unaligned: the EE allows it, so the helpers do too.
    std::uint8_t buffer[16] = {};
    store_u32(buffer + 1, 0xDEADBEEF);
    CHECK_EQ(load_u32(buffer + 1), std::uint32_t{0xDEADBEEF});
    CHECK_EQ(buffer[1], std::uint8_t{0xEF});  // the low byte first, in memory
    CHECK_EQ(buffer[4], std::uint8_t{0xDE});

    // 64 bits.
    store_u64(buffer, 0x0123456789ABCDEFull);
    CHECK_EQ(load_u64(buffer), std::uint64_t{0x0123456789ABCDEFull});
    CHECK_EQ(low32(load_u64(buffer)), std::uint32_t{0x89ABCDEF});
    CHECK_EQ(buffer[0], std::uint8_t{0xEF});

    // Floats keep their bits: 1.0f is 0x3F800000, so 00 00 80 3F in memory.
    store_f32(buffer, 1.0f);
    CHECK_EQ(buffer[0], std::uint8_t{0x00});
    CHECK_EQ(buffer[3], std::uint8_t{0x3F});
    CHECK_EQ(load_f32(buffer), 1.0f);
    store_f64(buffer, -2.5);
    CHECK_EQ(load_f64(buffer), -2.5);

    // Bitfields: bit 0 is the least significant bit of the guest word.
    const std::uint32_t packed = 0x12345678;
    CHECK_EQ(bits(packed, 0, 4), std::uint32_t{0x8});
    CHECK_EQ(bits(packed, 8, 8), std::uint32_t{0x56});
    std::uint32_t edited = packed;
    set_bits(edited, 8, 8, 0xAB);
    CHECK_EQ(edited, std::uint32_t{0x1234AB78});
    const std::uint32_t signed_word = 0xFFFFFFF0;  // 0xF0 in the low byte is -16, sign-extended
    CHECK_EQ(signed_bits(signed_word, 0, 8), std::int32_t{-16});
}
