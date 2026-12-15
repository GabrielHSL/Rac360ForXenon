// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Threads: a thread runs its entry, is joined once, and reports where it ran.

#include <atomic>

#include "check.h"
#include "rac/platform/thread.h"

using namespace rac::platform;

void test_thread() {
    std::atomic<int> ran{0};
    std::atomic<int> hardware{-2};

    std::string error;
    auto thread = Thread::start(
        [&] {
            ran++;
            hardware = -1;  // the PC does not place threads; the console fills this in
        },
        ThreadOptions{}, &error);
    CHECK(thread != nullptr);
    CHECK(thread->joinable());
    thread->join();
    CHECK(!thread->joinable());
    CHECK_EQ(ran.load(), 1);
    CHECK(hardware != -2);

    // Joining again is harmless.
    thread->join();
}
