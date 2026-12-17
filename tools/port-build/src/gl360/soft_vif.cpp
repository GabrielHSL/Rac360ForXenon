// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The VIF filter of the 360 replay (soft_vif.h).

#include "soft_vif.h"

#include <bit>
#include <cstring>

namespace openrac::soft {
namespace {

// A little-endian word of `stream` at `at`, in the host's order (the console's memory is
// little-endian, the host's may not be).
std::uint32_t word(const std::span<const std::uint8_t> stream, std::size_t at) {
    std::uint32_t value = 0;

    if (at + 4 <= stream.size()) {
        std::memcpy(&value, stream.data() + at, 4);
        if constexpr (std::endian::native == std::endian::big) {
            value = __builtin_bswap32(value);
        }
    }

    return value;
}

// The bits of one UNPACK field of width `vl`: 32, 16 or 8, and 16 for V4-5.
std::uint32_t unpack_bits(std::uint32_t vl) {
    switch (vl) {
        case 0:
            return 32;
        case 1:
            return 16;
        case 2:
            return 8;
        default:
            return 16;
    }
}

}  // namespace

std::vector<std::uint8_t> direct_only(const std::span<const std::uint8_t> stream) {
    std::vector<std::uint8_t> out;
    std::size_t at = 0;

    // Each VIF code, with the data it carries (VIF codes: documented).
    while (at + 4 <= stream.size()) {
        const std::uint32_t code = word(stream, at);
        const std::uint32_t command = (code >> 24) & 0x7Fu;
        const std::uint32_t immediate = code & 0xFFFFu;
        at += 4;

        // Codes with no data.
        if (command <= 0x07 || command == 0x10 || command == 0x11 || command == 0x13
            || command == 0x14 || command == 0x15 || command == 0x17) {
            continue;
        }

        // STMASK: one word.
        if (command == 0x20) {
            at += 4;
            continue;
        }

        // STROW and STCOL: four words.
        if (command == 0x30 || command == 0x31) {
            at += 16;
            continue;
        }

        // DIRECT and DIRECTHL: the GIF data the 2D path sends, kept whole.
        if (command == 0x50 || command == 0x51) {
            const std::size_t size = std::size_t{immediate == 0 ? 65536u : immediate} * 16;
            const std::size_t kept = std::min(size, stream.size() > at ? stream.size() - at : 0);
            out.insert(
                out.end(),
                stream.begin() + static_cast<std::ptrdiff_t>(at) - 4,
                stream.begin() + static_cast<std::ptrdiff_t>(at + kept)
            );
            at += kept;
            continue;
        }

        // UNPACK: NUM vectors of VN+1 components of VL's width. NUM is the code's bits 16-23 (the
        // low 16 bits are the VU address the data goes to).
        if (command >= 0x60) {
            const std::uint32_t vn = (command >> 2) & 3u;
            const std::uint32_t vl = command & 3u;
            const std::uint32_t num = (code >> 16) & 0xFFu;
            const std::uint32_t count = num == 0 ? 256u : num;
            const std::uint32_t components = vl == 3 ? 1u : vn + 1;
            const std::size_t size =
                ((static_cast<std::size_t>(count) * components * unpack_bits(vl) + 31) / 32) * 4;
            at += size;
            continue;
        }

        // MPG: a program of NUM double words, NUM the code's bits 16-23 too.
        if (command == 0x4A) {
            const std::uint32_t num = (code >> 16) & 0xFFu;
            at += std::size_t{num == 0 ? 256u : num} * 8;
            continue;
        }

        // Any other code carries nothing the replay reads.
    }

    return out;
}

}  // namespace openrac::soft
