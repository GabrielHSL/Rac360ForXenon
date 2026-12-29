#include "xdk_audio.h"
#ifdef _XBOX
#include <xtl.h>
#endif

namespace xdkaudio {

static bool g_inited = false;

bool init() {
    /* TODO: XAudio2 init on XDK. Stub keeps runtime boundary stable. */
    g_inited = true;
    return true;
}

void shutdown() {
    g_inited = false;
}

void pump() {
    (void)g_inited;
}

void set_master_volume(float) {}

} // namespace xdkaudio
