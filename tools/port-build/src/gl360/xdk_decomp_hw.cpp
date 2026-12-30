#include "xdk_decomp_hw.h"
#include "xdk_input.h"
#include "xdk_log.h"

void hw_stub_vsync(void) { /* real vsync handled by D3D9 present */ }
void hw_stub_cd_sync(void) { /* disc IO is synchronous in XDK path */ }
void hw_stub_sound_stop_all(void) { /* TODO: wire to xdk_audio */ }
void hw_stub_music_stop(void) { /* TODO: wire to xdk_audio */ }
void hw_stub_fade_to_black(int /*frames*/) { /* TODO: render fade */ }

int hw_stub_pad_pressed_start_or_a(void) {
    xdkinput::PadState pad;
    xdkinput::poll(0, pad);
    if (!pad.connected) return 0;
    return (pad.buttons & (xdkinput::PAD_A | xdkinput::PAD_START)) ? 1 : 0;
}
