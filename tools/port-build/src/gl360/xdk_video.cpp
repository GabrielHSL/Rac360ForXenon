#include "xdk_video.h"
#include "d3d9_gl.h"

namespace xdkvideo {
static int g_w = 1280;
static int g_h = 720;
void init(int width, int height) { g_w = width; g_h = height; openrac::d3d9_gl::set_screen(width, height); }
void present() { openrac::d3d9_gl::present(); }
void get_size(int& w, int& h) { w = g_w; h = g_h; }
} // namespace xdkvideo
