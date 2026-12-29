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
    float model[16]; /* column-major */
    DrawItem() { texture=0; 
        model[0]=1;model[1]=0;model[2]=0;model[3]=0;
        model[4]=0;model[5]=1;model[6]=0;model[7]=0;
        model[8]=0;model[9]=0;model[10]=1;model[11]=0;
        model[12]=0;model[13]=0;model[14]=0;model[15]=1;
    }
};

struct Scene {
    std::vector<DrawItem> items;
    float center[3];
    float extent;
    float frame[16]; /* terrain-frame transform applied as base */
};

struct Camera {
    float pos[3];
    float target[3];
    float up[3];
    float fov_y_deg;
    float aspect;
    float znear;
    float zfar;
    Camera() { pos[0]=0;pos[1]=0;pos[2]=-3; target[0]=0;target[1]=0;target[2]=0; up[0]=0;up[1]=1;up[2]=0; fov_y_deg=60.0f; aspect=16.0f/9.0f; znear=0.1f; zfar=1000.0f; }
};

struct LoadLimits {
    size_t max_tfrags;
    size_t max_ties;
    size_t max_shrubs;
    size_t max_mobys;
    size_t max_total_items;
    LoadLimits() : max_tfrags(40), max_ties(30), max_shrubs(20), max_mobys(10), max_total_items(120) {}
};

bool load_level(const char* region_dir, int level_index, Scene& out, char* err, int errsz);
bool load_level_ex(const char* region_dir, int level_index, Scene& out, const LoadLimits& limits, char* err, int errsz);
void render_scene(const Scene& scene, int fb_w, int fb_h);
void render_scene(const Scene& scene, const Camera& cam, int fb_w, int fb_h);
void unload_scene(Scene& scene);

} // namespace xdklevel
