// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Files: the game's reads of its disc and memory card, as one handle on a
// path. On the Xbox 360 the path is the xsdk's ("game:\\DATA\\...", "hdd:",
// "usb0:"); on the PC it is the host's. The semantics are stdio's: a read or
// write moves the position, seek moves it, size asks the file's length.

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace rac::platform {

enum class OpenMode {
    Read,       // must exist
    Write,      // created or truncated
    ReadWrite,  // created, not truncated
};

enum class SeekWhence {
    Begin,
    Current,
    End,
};

// One open file. Not copied; open() returns it owned.
class File {
public:
    // Opens `path`. Returns null with the reason in `error` when it cannot.
    static std::unique_ptr<File> open(std::string_view path, OpenMode mode, std::string& error);

    // Closes the file.
    ~File();
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    // Reads up to `bytes` into `buffer`; returns how many were read (0 at the end).
    std::size_t read(void* buffer, std::size_t bytes);

    // Writes `bytes` from `buffer`; returns how many were written.
    std::size_t write(const void* buffer, std::size_t bytes);

    // Moves the position. False when out of range or not seekable.
    bool seek(std::int64_t offset, SeekWhence whence);

    // The file's length in bytes, 0 when unknown.
    [[nodiscard]] std::uint64_t size() const;

    // Where the next read or write goes.
    [[nodiscard]] std::uint64_t position() const;

private:
    File();
    struct State;
    std::unique_ptr<State> m_state;
};

// Whether `path` exists and is a file.
bool file_exists(std::string_view path);

}  // namespace rac::platform
