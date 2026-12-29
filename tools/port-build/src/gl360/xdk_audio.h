#pragma once
namespace xdkaudio {
bool init();
void shutdown();
void pump(); /* per-frame */
void set_master_volume(float v);
}
