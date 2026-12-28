#pragma once
#include <stdint.h>
#include "renderer/gl/gl.h"
namespace xdktex {
openrac::gl::GLuint load_png_rgba(const char* path, int* out_w, int* out_h);
}
