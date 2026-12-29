#pragma once
#include "renderer/gl/gl.h"
namespace xdkfont {
void init();
void shutdown();
void draw_text(float x, float y, float scale, float r, float g, float b, float a, const char* text, int screen_w, int screen_h);
}
