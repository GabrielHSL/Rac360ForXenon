// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Files: a round trip through a temporary file.

#include <array>
#include <cstdio>
#include <filesystem>
#include <string>

#include "check.h"
#include "rac/platform/file.h"

using namespace rac::platform;

void test_file() {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "rac_platform_file_test.bin";
    std::error_code ignored;
    std::filesystem::remove(path, ignored);

    std::string error;
    auto written = File::open(path.string(), OpenMode::Write, error);
    CHECK(written != nullptr);
    const std::string contents = "hello, platform";
    CHECK_EQ(written->write(contents.data(), contents.size()), contents.size());
    CHECK_EQ(written->size(), contents.size());
    written.reset();

    CHECK(file_exists(path.string()));

    auto read = File::open(path.string(), OpenMode::Read, error);
    CHECK(read != nullptr);
    std::array<char, 64> buffer{};
    CHECK_EQ(read->read(buffer.data(), 5), std::size_t{5});
    CHECK_EQ(std::string(buffer.data(), 5), std::string("hello"));
    CHECK_EQ(read->position(), std::uint64_t{5});
    CHECK(read->seek(2, SeekWhence::Begin));
    CHECK_EQ(read->read(buffer.data(), buffer.size()), std::size_t{contents.size() - 2});
    CHECK_EQ(std::string(buffer.data(), contents.size() - 2), contents.substr(2));
    read.reset();

    // Opening a file that is not there fails, and says why.
    error.clear();
    auto missing = File::open(path.string() + ".missing", OpenMode::Read, error);
    CHECK(missing == nullptr);
    CHECK(!error.empty());

    std::filesystem::remove(path, ignored);
}
