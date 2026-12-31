#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>
#include <string>

namespace xdkfs {

bool read_all(const char* path, std::vector<unsigned char>& out);
bool write_all(const char* path, const void* data, size_t size);
bool exists(const char* path);
std::vector<std::string> list_files(const char* dir, const char* ext /* e.g. ".glb" or NULL */);
std::string join(const std::string& a, const std::string& b);
/* Normalize to Xbox-friendly backslashes when path starts with game:\ / hdd:\ */
std::string normalize(const char* path);

} // namespace xdkfs
