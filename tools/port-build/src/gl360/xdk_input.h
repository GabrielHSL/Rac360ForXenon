#pragma once
#include <stdint.h>

namespace xdkinput {

struct PadState {
    float lx, ly, rx, ry;
    float lt, rt;
    uint16_t buttons;
    bool connected;
    PadState() : lx(0),ly(0),rx(0),ry(0),lt(0),rt(0),buttons(0),connected(false) {}
};

enum PadButton {
    PAD_A = 0x1000,
    PAD_B = 0x2000,
    PAD_X = 0x4000,
    PAD_Y = 0x8000,
    PAD_START = 0x0010,
    PAD_BACK = 0x0020,
    PAD_DPAD_UP = 0x0001,
    PAD_DPAD_DOWN = 0x0002,
    PAD_DPAD_LEFT = 0x0004,
    PAD_DPAD_RIGHT = 0x0008,
    PAD_LSHOULDER = 0x0100,
    PAD_RSHOULDER = 0x0200
};

void init();
void poll(int port, PadState& out);
bool pressed(const PadState& now, const PadState& prev, uint16_t button);

} // namespace xdkinput
