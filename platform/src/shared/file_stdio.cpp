// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Files through stdio, which the PC and the Xbox 360's newlib both give: the
// difference between them is the path ("game:\\..." on the console, the
// host's on the PC), which the caller writes.

#include "rac/platform/file.h"

#include <cstdio>
#include <sys/stat.h>

namespace rac::platform {

struct File::State {
    std::FILE* stream = nullptr;
};

File::File() : m_state(std::make_unique<State>()) {}

std::unique_ptr<File> File::open(std::string_view path, OpenMode mode, std::string& error) {
    const char* modes = "rb";
    switch (mode) {
        case OpenMode::Read:
            modes = "rb";
            break;
        case OpenMode::Write:
            modes = "wb";
            break;
        case OpenMode::ReadWrite:
            modes = "r+b";
            break;
    }
    const std::string name(path);
    std::FILE* stream = std::fopen(name.c_str(), modes);
    if (stream == nullptr && mode == OpenMode::ReadWrite) {
        stream = std::fopen(name.c_str(), "w+b");  // created when missing
    }
    if (stream == nullptr) {
        error = "cannot open " + name;
        return nullptr;
    }
    auto file = std::unique_ptr<File>(new File());
    file->m_state->stream = stream;
    return file;
}

File::~File() {
    if (m_state->stream != nullptr) {
        std::fclose(m_state->stream);
    }
}

std::size_t File::read(void* buffer, std::size_t bytes) {
    return std::fread(buffer, 1, bytes, m_state->stream);
}

std::size_t File::write(const void* buffer, std::size_t bytes) {
    return std::fwrite(buffer, 1, bytes, m_state->stream);
}

bool File::seek(std::int64_t offset, SeekWhence whence) {
    int origin = SEEK_SET;
    switch (whence) {
        case SeekWhence::Begin:
            origin = SEEK_SET;
            break;
        case SeekWhence::Current:
            origin = SEEK_CUR;
            break;
        case SeekWhence::End:
            origin = SEEK_END;
            break;
    }
    return std::fseek(m_state->stream, static_cast<long>(offset), origin) == 0;
}

std::uint64_t File::size() const {
    const long end = std::ftell(m_state->stream);
    if (end < 0 || std::fseek(m_state->stream, 0, SEEK_END) != 0) {
        return 0;
    }
    const long bytes = std::ftell(m_state->stream);
    (void)std::fseek(m_state->stream, end, SEEK_SET);
    return bytes < 0 ? 0 : static_cast<std::uint64_t>(bytes);
}

std::uint64_t File::position() const {
    const long at = std::ftell(m_state->stream);
    return at < 0 ? 0 : static_cast<std::uint64_t>(at);
}

bool file_exists(std::string_view path) {
    struct stat info {};
    const std::string name(path);
    if (::stat(name.c_str(), &info) != 0) {
        return false;
    }
    return S_ISREG(info.st_mode);
}

}  // namespace rac::platform
