#pragma once
#include <stddef.h>

namespace xdklog {

void set_file(const char* path); /* e.g. "game:\\openrac_d3d9.log" */
void write(const char* msg);
void writef(const char* fmt, ...);

} // namespace xdklog
