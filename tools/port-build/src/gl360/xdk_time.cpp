#include "xdk_time.h"
#ifdef _XBOX
#include <xtl.h>
#else
#include <time.h>
#include <unistd.h>
#endif

namespace xdktime {

void init() {}

uint32_t ticks_ms() {
#ifdef _XBOX
    return (uint32_t)GetTickCount();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
#endif
}

float frame_dt_ms(uint32_t prev, uint32_t now) {
    uint32_t d = now - prev;
    if (d > 1000) d = 1000;
    return (float)d;
}

void sleep_ms(uint32_t ms) {
#ifdef _XBOX
    Sleep(ms);
#else
    usleep(ms * 1000);
#endif
}

} // namespace xdktime
