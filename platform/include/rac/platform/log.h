// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The log: the port's messages. On the console they go through the xsdk's log
// (xsdk_log_write, read over FTP or in the emulator's log); on the PC to
// stderr. The game's own log stays the game's; this is the platform's.

#pragma once

#include <string_view>

namespace rac::platform {

enum class LogLevel {
    Debug,
    Info,
    Warning,
    Error,
};

// Writes one line at `level`.
void log(LogLevel level, std::string_view message);

// Writes one line at `level`, formatted as printf does.
void logf(LogLevel level, const char* format, ...) __attribute__((format(printf, 2, 3)));

}  // namespace rac::platform
