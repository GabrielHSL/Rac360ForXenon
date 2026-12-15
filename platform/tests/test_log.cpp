// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The log: every level and the formatting write without crashing (the PC's
// goes to stderr).

#include "check.h"
#include "rac/platform/log.h"

using namespace rac::platform;

void test_log() {
    log(LogLevel::Debug, "platform test: debug");
    log(LogLevel::Info, "platform test: info");
    log(LogLevel::Warning, "platform test: warning");
    log(LogLevel::Error, "platform test: error");
    logf(LogLevel::Info, "platform test: %d formatted %s", 1, "line");
    // A % in the message is not a format.
    log(LogLevel::Info, "platform test: 100% done");
    CHECK(true);
}
