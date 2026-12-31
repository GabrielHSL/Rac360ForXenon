#pragma once
#include <stdint.h>
namespace xdktextdb {
void init(const char* all_text_path);
const char* lookup(unsigned short text_id, const char* fallback);
}
