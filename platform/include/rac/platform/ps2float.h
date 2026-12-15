// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Floating point in single precision as IEEE 754 defines it: round to
// nearest, ties to even, denormals kept or flushed by mode. It is the
// reference the vectors are checked against on both hosts (the Xenon's own
// float unit rounds add and multiply toward zero, so a host cast cannot stand
// in for it).
//
// This is NOT a claim about the EE's FPU: the port's model of the EE
// (port/common/ps2_float.h, from ReRAC, validated against the game's bytes)
// truncates every result toward zero and flushes denormals. The two agree on
// ordinary values and differ at ties, underflow and denormals; which one the
// EE does is P14. Game code uses the port's model; this is for the platform's
// own tests.
//
// Each operation is computed exactly in double (a float's sum or product needs
// at most 48 bits, inside a double's 53) and then rounded to float here, by
// integer bits, never by a cast the host rounds its own way.
//
// TBD, to settle against the console or the emulator (P14): the EE's default
// denormal mode (this keeps them, `Denormals::FlushToZero` is offered), the NaN
// the EE makes of invalid operations and its sign, and division and square
// root, which a double rounds twice.

#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace rac::ps2float {

// The PS2's single-precision float, as the EE's FPU holds it.
using f32 = float;

// What the EE does with denormals: keeps them, or flushes them to zero. TBD
// which is the console's default (P14).
enum class Denormals {
    Keep,
    FlushToZero,
};

// The bits of a float, as the guest memory holds them.
[[nodiscard]] inline std::uint32_t to_bits(f32 value) {
    return std::bit_cast<std::uint32_t>(value);
}

[[nodiscard]] inline f32 from_bits(std::uint32_t bits) {
    return std::bit_cast<f32>(bits);
}

[[nodiscard]] inline bool is_nan(f32 value) {
    return (to_bits(value) & 0x7F800000u) == 0x7F800000u && (to_bits(value) & 0x7FFFFFu) != 0;
}

[[nodiscard]] inline bool is_inf(f32 value) {
    return (to_bits(value) & 0x7FFFFFFFu) == 0x7F800000u;
}

[[nodiscard]] inline bool is_denormal(f32 value) {
    return (to_bits(value) & 0x7F800000u) == 0 && (to_bits(value) & 0x7FFFFFu) != 0;
}

// Rounds to float as IEEE 754 binary32 does: nearest, ties to even, overflow
// to infinity.
[[nodiscard]] inline f32 round_f32(double value, Denormals mode = Denormals::Keep) {
    const std::uint64_t raw = std::bit_cast<std::uint64_t>(value);
    const std::uint32_t sign = (raw >> 63) != 0 ? 0x80000000u : 0u;
    const int exponent = static_cast<int>((raw >> 52) & 0x7FF);
    const std::uint64_t fraction = raw & ((1ull << 52) - 1);

    if (exponent == 0x7FF) {  // infinity, or a NaN made quiet
        if (fraction == 0) {
            return from_bits(sign | 0x7F800000u);
        }
        return from_bits(sign | 0x7FC00000u);
    }
    if (exponent == 0) {
        // Zero, or a double subnormal: far below the smallest float denormal.
        return from_bits(sign);
    }

    std::uint64_t significand = fraction | (1ull << 52);
    int float_exponent = exponent - 1023 + 127;  // the float's field, before rounding

    // 23 bits kept for a normal float; more shifted out when it is subnormal.
    int shift = 29;
    if (float_exponent <= 0) {
        if (mode == Denormals::FlushToZero) {
            return from_bits(sign);
        }
        shift = 29 + (1 - float_exponent);
    }
    if (shift > 63) {
        return from_bits(sign);  // below the smallest denormal
    }

    std::uint64_t kept = significand >> shift;
    const std::uint64_t remainder = significand & ((1ull << shift) - 1);
    const std::uint64_t half = 1ull << (shift - 1);
    if (remainder > half || (remainder == half && (kept & 1) != 0)) {
        kept++;  // nearest, and a tie to even
    }
    if (kept == (1ull << 24)) {  // carried out of the mantissa
        kept >>= 1;
        float_exponent++;
    }
    if (float_exponent >= 255) {
        return from_bits(sign | 0x7F800000u);  // overflow
    }
    if (float_exponent <= 0) {
        return from_bits(sign | static_cast<std::uint32_t>(kept));  // subnormal, or zero
    }
    return from_bits(
        sign | static_cast<std::uint32_t>(float_exponent) << 23 | (static_cast<std::uint32_t>(kept) & 0x7FFFFF));
}

namespace detail {

// A denormal operand is zero when the EE flushes them.
[[nodiscard]] inline double operand(f32 value, Denormals mode) {
    if (mode == Denormals::FlushToZero && is_denormal(value)) {
        return 0.0;
    }
    return static_cast<double>(value);  // exact: every float is a double
}

}  // namespace detail

// The EE's single-precision operations, each rounded once.
[[nodiscard]] inline f32 add(f32 a, f32 b, Denormals mode = Denormals::Keep) {
    return round_f32(detail::operand(a, mode) + detail::operand(b, mode), mode);
}

[[nodiscard]] inline f32 sub(f32 a, f32 b, Denormals mode = Denormals::Keep) {
    return round_f32(detail::operand(a, mode) - detail::operand(b, mode), mode);
}

[[nodiscard]] inline f32 mul(f32 a, f32 b, Denormals mode = Denormals::Keep) {
    return round_f32(detail::operand(a, mode) * detail::operand(b, mode), mode);
}

// Division and square root: the double quotient is rounded here too, but it may
// not be exact, so the result can differ from the EE's in the last bit (TBD, P14).
[[nodiscard]] inline f32 div(f32 a, f32 b, Denormals mode = Denormals::Keep) {
    return round_f32(detail::operand(a, mode) / detail::operand(b, mode), mode);
}

[[nodiscard]] inline f32 sqrt(f32 a, Denormals mode = Denormals::Keep) {
    return round_f32(std::sqrt(detail::operand(a, mode)), mode);
}

}  // namespace rac::ps2float
