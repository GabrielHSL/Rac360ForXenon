// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The PS2 float layer: the same known vectors on the PC (x86) and on the
// console (PPC), so the two builds agree bit for bit, plus the host's own
// arithmetic as a reference where the host rounds as IEEE does.

#include <cstdint>

#include "check.h"
#include "rac/platform/guest_memory.h"
#include "rac/platform/ps2float.h"

using namespace rac::ps2float;

namespace {

// One worked result: the operation's operands and the bits IEEE 754 binary32
// gives (round to nearest, ties to even), worked out independently.
struct Vector {
    const char* name;
    std::uint32_t a;
    std::uint32_t b;
    std::uint32_t sum;
    std::uint32_t product;
};

constexpr Vector kVectors[] = {
    // name, a, b, a + b, a * b
    {"tie", 0x3F800000u, 0x33800000u, 0x3F800000u, 0x33800000u},
    {"below tie", 0x3F800000u, 0x33000000u, 0x3F800000u, 0x33000000u},
    {"above tie", 0x3F800000u, 0x33C00000u, 0x3F800001u, 0x33C00000u},
    {"cancel", 0x3F800001u, 0xBF800000u, 0x34000000u, 0xBF800001u},
    {"overflow", 0x7F61B1E6u, 0x41200000u, 0x7F61B1E6u, 0x7F800000u},
    {"underflow", 0x000116C2u, 0x3DCCCCCDu, 0x3DCCCCCDu, 0x00001BE0u},
    {"denormal product", 0x00000002u, 0x3F000000u, 0x3F000000u, 0x00000001u},
    {"half the smallest normal", 0x00800000u, 0x3F000000u, 0x3F000000u, 0x00400000u},
};

}  // namespace

void test_ps2float() {
    // Rounding: known doubles to their nearest float.
    CHECK_EQ(to_bits(round_f32(1.0)), std::uint32_t{0x3F800000u});
    CHECK_EQ(to_bits(round_f32(1.0 + 0x1p-24)), std::uint32_t{0x3F800000u});  // tie, kept even
    CHECK_EQ(to_bits(round_f32(1.0 + 3 * 0x1p-25)), std::uint32_t{0x3F800001u});
    CHECK_EQ(to_bits(round_f32(0x1p-150)), std::uint32_t{0x00000000u});  // below the smallest denormal
    CHECK_EQ(to_bits(round_f32(0x1p-149)), std::uint32_t{0x00000001u});  // the smallest denormal
    CHECK_EQ(to_bits(round_f32(0x1p-126 - 0x1p-150)), std::uint32_t{0x00800000u});
    CHECK_EQ(to_bits(round_f32(3.4028236e38)), std::uint32_t{0x7F800000u});  // overflow
    CHECK_EQ(to_bits(round_f32(0x1p-149, Denormals::FlushToZero)), std::uint32_t{0x00000000u});
    CHECK_EQ(to_bits(round_f32(-0.0)), std::uint32_t{0x80000000u});  // the sign of zero is kept

    // Every float is its own double, so it rounds back to itself.
    for (const std::uint32_t bits : {0x00000001u, 0x00800000u, 0x3F800000u, 0x7F7FFFFFu, 0x80000001u}) {
        CHECK_EQ(to_bits(round_f32(static_cast<double>(from_bits(bits)))), bits);
    }

    // The vectors: the same on x86 and on PPC.
    for (const Vector& vector : kVectors) {
        const f32 a = from_bits(vector.a);
        const f32 b = from_bits(vector.b);
        CHECK_EQ(to_bits(add(a, b)), vector.sum);
        CHECK_EQ(to_bits(mul(a, b)), vector.product);
    }

    // The host's own arithmetic as a reference: only on a host that rounds as
    // IEEE does (not the Xenon, which rounds toward zero).
    if (!rac::guest::host_is_big_endian()) {
        for (const Vector& vector : kVectors) {
            const f32 a = from_bits(vector.a);
            const f32 b = from_bits(vector.b);
            if (!is_nan(a + b) && !is_inf(a + b)) {
                CHECK_EQ(to_bits(add(a, b)), to_bits(a + b));
            }
            if (!is_nan(a * b) && !is_inf(a * b)) {
                CHECK_EQ(to_bits(mul(a, b)), to_bits(a * b));
            }
        }
    }

    // Sign and special values.
    CHECK_EQ(to_bits(sub(from_bits(0x3F800000u), from_bits(0x3F800000u))), std::uint32_t{0x00000000u});
    CHECK_EQ(to_bits(sub(from_bits(0x00000000u), from_bits(0x3F800000u))), std::uint32_t{0xBF800000u});
    CHECK(is_nan(div(from_bits(0x00000000u), from_bits(0x00000000u))));
    CHECK(is_inf(div(from_bits(0x3F800000u), from_bits(0x00000000u))));
    CHECK_EQ(to_bits(sqrt(from_bits(0x40800000u))), std::uint32_t{0x40000000u});  // sqrt(4) = 2
    CHECK(is_denormal(from_bits(0x00000001u)));
    CHECK(!is_denormal(from_bits(0x00800000u)));
}
