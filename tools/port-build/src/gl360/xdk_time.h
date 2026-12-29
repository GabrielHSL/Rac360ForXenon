#pragma once
#include <stdint.h>
namespace xdktime {
void init();
uint32_t ticks_ms();
float frame_dt_ms(uint32_t prev, uint32_t now);
void sleep_ms(uint32_t ms);
}
