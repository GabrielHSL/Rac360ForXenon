#pragma once
// D1 platform adapter (XDK/D3D9 lane, C++03).
// Maps port/XDK runtime needs to xdk_* modules. No SDL/xsdk.

#include "xdk_fs.h"
#include "xdk_log.h"
#include "xdk_time.h"
#include "xdk_input.h"
#include "xdk_audio.h"
#include "xdk_video.h"

namespace xdkplat {

struct PlatformConfig {
    const char* log_path;   /* e.g. "game:\\openrac_d3d9.log" */
    int width;
    int height;
};

bool init(const PlatformConfig& cfg);
void shutdown();
void pump(); /* per-frame platform pump (input/audio maintenance) */

} // namespace xdkplat
