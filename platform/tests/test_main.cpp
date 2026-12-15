// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The platform tests' main: runs each test file's checks and says how many
// passed.

#include <cstdio>

#include "check.h"

namespace rac::test {
int g_checks = 0;
int g_failures = 0;
}  // namespace rac::test

void test_time();
void test_memory();
void test_file();
void test_thread();
void test_log();
void test_video();
void test_input();
void test_audio();
void test_guest_memory();
void test_ps2float();
void test_guest_window();

int main() {
    test_time();
    test_memory();
    test_file();
    test_thread();
    test_log();
    test_video();
    test_input();
    test_audio();
    test_guest_memory();
    test_ps2float();
    test_guest_window();

    std::printf("%d checks, %d failed\n", rac::test::g_checks, rac::test::g_failures);
    return rac::test::g_failures == 0 ? 0 : 1;
}
