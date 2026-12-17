// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The VIF filter's test (soft_vif.cpp): a stream of every code kind the game sends - NOP,
// STCYCL, UNPACK of each width, MPG, MSCAL and DIRECT - is cut down to its DIRECT data, each
// payload kept whole and in order, whatever runs before it.
//
//   g++ -std=c++20 -O2 -I tools/port-build/src/gl360 \
//     tools/port-build/src/gl360/soft_vif.cpp tools/port-build/src/gl360/test_soft_vif.cpp \
//     -o /tmp/test_soft_vif && /tmp/test_soft_vif

#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "soft_vif.h"

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

// The console's little-endian word, whatever the host's order.
void put(std::vector<std::uint8_t>& out, std::uint32_t value) {
    if constexpr (std::endian::native == std::endian::big) {
        value = __builtin_bswap32(value);
    }
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&value);
    out.insert(out.end(), bytes, bytes + 4);
}

// Appends `count` words, each `word`.
void fill(std::vector<std::uint8_t>& out, std::size_t count, std::uint32_t word) {
    for (std::size_t i = 0; i < count; ++i) {
        put(out, word);
    }
}

// A VIF code: command in the top byte, imm in the low 16 bits, num in bits 16-23.
std::uint32_t code(std::uint32_t command, std::uint32_t num, std::uint32_t imm) {
    return command << 24 | (num & 0xFFu) << 16 | (imm & 0xFFFFu);
}

}  // namespace

int main() {
    // A stream: NOP, STCYCL, UNPACK V2-32 of 3 vectors, MPG of 2 double words, MSCAL,
    // DIRECT of 2 qwords, UNPACK V4-8 of 2 vectors, DIRECT of 1 qword, FLUSH.
    std::vector<std::uint8_t> stream;
    put(stream, code(0x00, 0, 0));  // NOP
    put(stream, code(0x01, 0, 0x404));  // STCYCL
    put(stream, code(0x64, 3, 0x10));  // UNPACK V2-32, 3 vectors
    fill(stream, 3 * 2, 0x11111111);  // 3 vectors, 2 fields, 32 bits: 6 words
    put(stream, code(0x4A, 2, 0));  // MPG, 2 double words
    fill(stream, 4, 0x22222222);  // 2 double words: 4 words
    put(stream, code(0x14, 0, 0));  // MSCAL
    put(stream, code(0x50, 0, 2));  // DIRECT: the qword count is the immediate
    fill(stream, 8, 0x33333333);
    put(stream, code(0x6E, 2, 0x20));  // UNPACK V4-8, 2 vectors
    fill(stream, 2 * 1, 0x44444444);  // 2 vectors, 4 fields, 8 bits: 2 words
    put(stream, code(0x50, 0, 1));  // DIRECT, 1 qword
    fill(stream, 4, 0x55555555);
    put(stream, code(0x11, 0, 0));  // FLUSH

    const std::vector<std::uint8_t> filtered = openrac::soft::direct_only(stream);

    // The two DIRECT codes with their payloads, nothing else: 2 + 1 qwords and their codes.
    check(filtered.size() == (2 + 1) * 16 + 2 * 4, "only the DIRECT codes and payloads remain");

    // The first DIRECT code and its first payload word.
    std::uint32_t first = 0;
    std::uint32_t first_data = 0;
    std::memcpy(&first, filtered.data(), 4);
    std::memcpy(&first_data, filtered.data() + 4, 4);
    check(first == code(0x50, 0, 2), "the first kept code is the first DIRECT");
    check(first_data == 0x33333333, "the first DIRECT payload is kept in order");

    // The last DIRECT code and its payload.
    std::uint32_t last = 0;
    std::uint32_t last_data = 0;
    std::memcpy(&last, filtered.data() + filtered.size() - 20, 4);
    std::memcpy(&last_data, filtered.data() + filtered.size() - 16, 4);
    check(last == code(0x50, 0, 1), "the last kept code is the last DIRECT");
    check(last_data == 0x55555555, "the last DIRECT payload is kept");

    // An empty stream is an empty result.
    check(openrac::soft::direct_only({}).empty(), "an empty stream keeps nothing");

    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
