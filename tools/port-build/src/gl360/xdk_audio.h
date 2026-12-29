#pragma once
#include <stddef.h>
#include <stdint.h>
namespace xdkaudio {
bool init();
void shutdown();
void pump(); /* per-frame */
void set_master_volume(float v);
int push_pcm16(const int16_t* samples, int frame_count);
int queued_frames();
}
