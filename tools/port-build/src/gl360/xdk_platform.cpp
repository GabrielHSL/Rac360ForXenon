#include "xdk_platform.h"
#ifdef _XBOX
#include <xtl.h>
#endif

namespace xdkplat {

bool init(const PlatformConfig& cfg) {
    if (cfg.log_path) xdklog::set_file(cfg.log_path);
    xdklog::write("xdkplat: init");
    xdkvideo::init(cfg.width > 0 ? cfg.width : 1280, cfg.height > 0 ? cfg.height : 720);
    xdkinput::init();
    if (!xdkaudio::init()) {
        xdklog::write("xdkplat: audio init failed (continuing)");
    }
    return true;
}

void shutdown() {
    xdkaudio::shutdown();
    xdklog::write("xdkplat: shutdown");
}

void pump() {
    xdkinput::PadState pad;
    xdkinput::poll(0, pad);
    xdkaudio::pump();
}

} // namespace xdkplat
