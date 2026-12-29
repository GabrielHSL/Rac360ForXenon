// SPDX-License-Identifier: GPL-3.0-or-later
// XDK audio bridge: provides the same C symbols as xsdk_audio.cpp but uses xdkaudio.
#include "xdk_audio.h"
#include <stdint.h>
#ifdef _XBOX
#include <xtl.h>
#endif

extern "C" void openrac_xsdk_audio_start(void) {
    xdkaudio::init();
}

extern "C" int openrac_xsdk_audio_push(const int16_t* frames, int frame_count) {
    return xdkaudio::push_pcm16(frames, frame_count);
}

extern "C" int openrac_xsdk_audio_queued(void) {
    return xdkaudio::queued_frames();
}
