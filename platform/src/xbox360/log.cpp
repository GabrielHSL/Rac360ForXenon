// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The log on the Xbox 360: the xsdk's log, which the runtime opens at start-up
// (src/start.c calls xsdk_log_open) and which is read over FTP or in the
// emulator's log.

#include "rac/platform/log.h"

#include <cstdarg>
#include <cstdio>

#include "xsdk/log.h"

namespace rac::platform {
namespace {

const char* level_name(LogLevel level) {
    switch (level) {
        case LogLevel::Debug:
            return "debug";
        case LogLevel::Info:
            return "info";
        case LogLevel::Warning:
            return "warning";
        case LogLevel::Error:
            return "error";
    }
    return "?";
}

}  // namespace

void log(LogLevel level, std::string_view message) {
    // The message goes as %s, so a % in it is not a format.
    xsdk_log_write("[%s] %.*s", level_name(level), static_cast<int>(message.size()), message.data());
}

void logf(LogLevel level, const char* format, ...) {
    char line[1024];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof line, format, arguments);
    va_end(arguments);
    log(level, line);
}

}  // namespace rac::platform
