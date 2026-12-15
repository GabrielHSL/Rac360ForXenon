// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The 32-bit runtime probe, run on the console: the guest's address space in
// windows, main RAM's aliases sharing memory, an address outside them refused,
// Memory's byte views, and a snapshot taken and put back. It writes PASS/FAIL
// lines to the xsdk log, like the xsdk's own checks.

#include <cstdio>
#include <cstring>
#include <ctime>
#include <span>

#include "common/crash.h"
#include "common/env.h"
#include "openrac/guest.h"
#include "openrac/memory.h"

// The probe links only the parts of the runtime it tests. These stand in for
// the rest: the environment and the crash report (common/env.cpp,
// common/crash.cpp). The guest's state comes from the real guest.cpp.
namespace openrac::env {

std::optional<std::string_view> value(Var var) {
    (void)var;
    return std::nullopt;
}

std::optional<std::string> system_variable(const char* name) {
    (void)name;
    return std::nullopt;
}

bool flag(Var var) {
    (void)var;
    return false;
}

}  // namespace openrac::env

// The backtrace the crash report asks for: declared by the shim, not there.
extern "C" int backtrace(void** buffer, int size) {
    (void)buffer;
    (void)size;
    return 0;
}

extern "C" void backtrace_symbols_fd(void* const* buffer, int size, int fd) {
    (void)buffer;
    (void)size;
    (void)fd;
}

extern "C" char** backtrace_symbols(void* const* buffer, int size) {
    (void)buffer;
    (void)size;
    return nullptr;
}

namespace openrac::runtime {

const SoftFault* soft_fault_at(unsigned index) {
    (void)index;
    return nullptr;
}

}  // namespace openrac::runtime

namespace openrac::crash {

const char* report(const char* reason, Kind kind) {
    (void)kind;
    return reason;
}

}  // namespace openrac::crash

namespace {

int g_passed;
int g_failed;

// Nanoseconds now, from the monotonic clock the runtime gives.
unsigned long long now_ns() {
    timespec stamp{};
    clock_gettime(CLOCK_MONOTONIC, &stamp);
    return static_cast<unsigned long long>(stamp.tv_sec) * 1000000000ull
        + static_cast<unsigned long long>(stamp.tv_nsec);
}

void check(const char* name, bool passed) {
    std::printf("%s: %s\n", passed ? "PASS" : "FAIL", name);
    g_passed += passed ? 1 : 0;
    g_failed += passed ? 0 : 1;
}

}  // namespace

int main() {
    auto& memory = openrac::runtime::Memory::create();

    // The windows the 32-bit map makes: main RAM and both of its views.
    auto* ram = static_cast<unsigned char*>(G(GUEST_RAM));
    auto* uncached = static_cast<unsigned char*>(G(GUEST_RAM_UNCACHED));
    auto* accelerated = static_cast<unsigned char*>(G(GUEST_RAM_UNCACHED_ACCEL));
    check("main RAM is mapped", ram != nullptr);
    check("the cached and uncached views are one memory", ram == uncached && ram == accelerated);

    // A write through one view reads through the others.
    ram[0x1234] = 0x5A;
    check("a write through the cached view reads through the uncached one", uncached[0x1234] == 0x5A);

    // The scratchpad and the port's region are windows of their own.
    check("the scratchpad is mapped", G(GUEST_SCRATCHPAD) != nullptr);
    check("the port's region is mapped", G(GUEST_PORT) != nullptr);
    check("the last byte of a window is mapped", G(GUEST_SCRATCHPAD + GUEST_SCRATCHPAD_SIZE - 1) != nullptr);
    check("an address outside the windows is refused", G(0x40000000u) == nullptr);

    // Memory's byte views and its reverse lookup.
    auto bytes = memory.bytes(GUEST_RAM, 16);
    check("Memory::bytes gives the window's memory", bytes.data() == ram);
    gaddr address = 0;
    check("Memory::contains finds a host address back", memory.contains(ram + 0x10, &address) && address == 0x10);

    // A snapshot: change memory, take it, change it again, put it back.
    check("a snapshot has a size", openrac::runtime::Memory::snapshot_size() > 0);
    ram[0] = 1;
    ram[1] = 2;
    openrac_guest_allocation_state allocations{};
    openrac_guest_get_allocation_state(&allocations);
    std::size_t size = openrac::runtime::Memory::snapshot_size();
    std::span<std::uint8_t> saved(new std::uint8_t[size](), size);
    check("a snapshot is taken", memory.save_snapshot(saved));
    ram[0] = 9;
    ram[1] = 9;
    check("a snapshot is put back", memory.restore_snapshot(saved, allocations));
    check("the snapshot's bytes came back", ram[0] == 1 && ram[1] == 2);
    delete[] saved.data();

    // clear() zeroes main RAM.
    memory.clear();
    check("clear zeroes main RAM", ram[0] == 0 && ram[0x1234] == 0);

    // What a checked G() costs: the same reads through it and directly.
    // RAM is the first window (one compare); the port's region the fifth.
    {
        constexpr int kIterations = 1 << 20;
        volatile unsigned char sink = 0;
        auto* ram_view = static_cast<unsigned char*>(G(GUEST_RAM));

        unsigned long long start = now_ns();
        for (int i = 0; i < kIterations; i++) {
            sink = *static_cast<volatile unsigned char*>(G(static_cast<gaddr>(i) & 0x1FFFFFFu));
        }
        const unsigned long long translated = now_ns() - start;

        start = now_ns();
        for (int i = 0; i < kIterations; i++) {
            sink = ram_view[i & 0x1FFFFFF];
        }
        const unsigned long long direct = now_ns() - start;

        start = now_ns();
        for (int i = 0; i < kIterations; i++) {
            sink = *static_cast<volatile unsigned char*>(G(GUEST_PORT + (static_cast<gaddr>(i) & 0xFFFu)));
        }
        const unsigned long long late_window = now_ns() - start;

        std::printf("timing: %d reads, G() RAM %llu ns, direct %llu ns, G() last window %llu ns (sink %d)\n",
            kIterations, translated, direct, late_window, sink);
    }

    std::printf("checks: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
