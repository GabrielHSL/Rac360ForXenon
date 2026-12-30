#pragma once
/* Phase B: PS2 hardware/service stubs for adapted decomp path on XDK. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void hw_stub_vsync(void);
void hw_stub_cd_sync(void);
void hw_stub_sound_stop_all(void);
void hw_stub_music_stop(void);
void hw_stub_fade_to_black(int frames);
int  hw_stub_pad_pressed_start_or_a(void);

#ifdef __cplusplus
}
#endif
