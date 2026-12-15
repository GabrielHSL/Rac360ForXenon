// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The checks the platform tests use: CHECK and CHECK_EQ count what passed and
// what failed, and the test binary exits non-zero when anything failed.

#pragma once

#include <cstdio>
#include <sstream>
#include <string>

namespace rac::test {

extern int g_checks;
extern int g_failures;

// The message a failed check leaves: file:line, what was checked.
inline void failed(const char* file, int line, const std::string& what) {
    std::fprintf(stderr, "%s:%d: check failed: %s\n", file, line, what.c_str());
}

template <typename A, typename B>
std::string unequal(const A& left, const B& right) {
    std::ostringstream line;
    line << left << " != " << right;
    return line.str();
}

}  // namespace rac::test

#define CHECK(condition)                                                          \
    do {                                                                          \
        ::rac::test::g_checks++;                                                  \
        if (!(condition)) {                                                       \
            ::rac::test::g_failures++;                                            \
            ::rac::test::failed(__FILE__, __LINE__, #condition);                   \
        }                                                                         \
    } while (0)

#define CHECK_EQ(left, right)                                                     \
    do {                                                                          \
        ::rac::test::g_checks++;                                                  \
        const auto& check_left = (left);                                           \
        const auto& check_right = (right);                                         \
        if (!(check_left == check_right)) {                                        \
            ::rac::test::g_failures++;                                            \
            ::rac::test::failed(__FILE__, __LINE__, ::rac::test::unequal(check_left, check_right)); \
        }                                                                         \
    } while (0)
