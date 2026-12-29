#pragma once
// D4.1: C++03 level scene loader/renderer for XDK lane (port data layout).
#include <stdint.h>
#include <vector>
#include <string>
#include "renderer/gl/gl.h"
#include "xdk_draw_bridge.h"

namespace xdklevel {

struct DrawItem {
    std::vector<xdkdrawbridge::Vertex> verts;
    std::vector<uint16_t> indices;
    openrac::gl::GLuint texture; // 0 = none
    gs360::DrawState360 state;
};

struct Scene {
    std::vector<DrawItem> items;
    float center[3];
    float extent;
};

bool load_level(const char* region_dir, int level_index, Scene& out, char* err, int errsz);
void render_scene(const Scene& scene, int fb_w, int fb_h);
void unload_scene(Scene& scene);

} // namespace xdklevel
