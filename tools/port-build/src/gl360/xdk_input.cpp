#include "xdk_input.h"
#include <string.h>
#ifdef _XBOX
#include <xtl.h>
#include <xinputdefs.h>
#endif

namespace xdkinput {

void init() {}

void poll(int port, PadState& out) {
    out = PadState();
#ifdef _XBOX
    XINPUT_STATE st;
    memset(&st, 0, sizeof(st));
    DWORD r = XInputGetState((DWORD)port, &st);
    if (r == ERROR_SUCCESS) {
        out.connected = true;
        out.lx = (float)st.Gamepad.sThumbLX / 32767.0f;
        out.ly = (float)st.Gamepad.sThumbLY / 32767.0f;
        out.rx = (float)st.Gamepad.sThumbRX / 32767.0f;
        out.ry = (float)st.Gamepad.sThumbRY / 32767.0f;
        out.lt = (float)st.Gamepad.bLeftTrigger / 255.0f;
        out.rt = (float)st.Gamepad.bRightTrigger / 255.0f;
        out.buttons = (uint16_t)st.Gamepad.wButtons;
        if (out.lx > -0.2f && out.lx < 0.2f) out.lx = 0;
        if (out.ly > -0.2f && out.ly < 0.2f) out.ly = 0;
        if (out.rx > -0.2f && out.rx < 0.2f) out.rx = 0;
        if (out.ry > -0.2f && out.ry < 0.2f) out.ry = 0;
    }
#else
    (void)port;
#endif
}

bool pressed(const PadState& now, const PadState& prev, uint16_t button) {
    return (now.buttons & button) != 0 && (prev.buttons & button) == 0;
}

} // namespace xdkinput
