#include "xdk_level_scene.h"
#include "gltf_load_360.h"
#include "xdk_fs.h"
#include "xdk_texture.h"
#include "xdk_log.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace xdklevel {
using namespace openrac::gl;

static void set_err(char* err, int errsz, const char* msg) { if (err && errsz>0) { strncpy(err,msg,errsz-1); err[errsz-1]=0; } }

static void build_item(const gltf360::Mesh& m,
                       float tcx,float tcy,float tcz,float tsc,
                       DrawItem& out) {
    out.verts.clear(); out.indices.clear(); out.texture = 0;
    out.verts.resize(m.verts.size());
    float ca=0.866f, sa=0.5f;
    for(size_t i=0;i<m.verts.size();i++) {
        const gltf360::Vertex& v = m.verts[i];
        xdkdrawbridge::Vertex dv;
        float x=(v.x-tcx)*tsc, y=(v.y-tcy)*tsc, z=(v.z-tcz)*tsc;
        dv.x = x*ca + z*sa;
        dv.y = y*0.7f - z*0.2f;
        dv.z = (-x*sa + z*ca)*0.3f + 0.5f;
        dv.s=v.u; dv.t=v.v; dv.q=v.w;
        dv.r=v.r; dv.g=v.g; dv.b=v.b; dv.a=v.a;
        out.verts[i] = dv;
    }
    out.indices = m.indices;
    if (!m.texture_uri.empty()) out.texture = xdktex::load_png_rgba(m.texture_uri.c_str(), 0, 0);
    out.state = gs360::DrawState360();
    out.state.tex.enabled = (out.texture != 0);
    out.state.tex.tcc = out.texture ? 1 : 0;
    out.state.tex.tfx = 0;
    out.state.tex.alpha_scale = 1.0f;
    out.state.blend.mode = m.alpha_blend ? gs360::BLEND_MIX : gs360::BLEND_OPAQUE;
    out.state.depth.enable = true;
    out.state.depth.write = !m.alpha_blend;
    out.state.depth.func = openrac::gl::GL_LEQUAL;
}

static bool load_one(const std::string& path, float tcx,float tcy,float tcz,float tsc, Scene& scene) {
    gltf360::Mesh m; char err[256]; err[0]=0;
    if (!gltf360::load_first_mesh(path.c_str(), m, err, sizeof(err))) return false;
    if (m.verts.empty() || m.indices.empty()) return false;
    DrawItem it;
    build_item(m, tcx,tcy,tcz,tsc, it);
    if (!it.verts.empty() && !it.indices.empty()) scene.items.push_back(it);
    return true;
}

static void append_dir_glbs(const std::string& dir, size_t limit, std::vector<std::string>& out) {
    std::vector<std::string> files = xdkfs::list_files(dir.c_str(), ".glb");
    for (size_t i=0;i<files.size() && i<limit;i++) out.push_back(files[i]);
}

bool load_level_ex(const char* region_dir, int level_index, Scene& out, const LoadLimits& limits, char* err, int errsz) {
    out.items.clear(); out.center[0]=out.center[1]=out.center[2]=0; out.extent=1;
    char levelName[64]; sprintf(levelName, "level_%02d", level_index);
    std::string base = std::string(region_dir);
    if (!base.empty()) { char c=base[base.size()-1]; if(c!='\\' && c!='/') base += "\\"; }
    std::string ldir = base + levelName;

    gltf360::Mesh terrain; char terrErr[256]; terrErr[0]=0;
    std::string terrainPath = ldir + "\\terrain.glb";
    if (!gltf360::load_first_mesh(terrainPath.c_str(), terrain, terrErr, sizeof(terrErr))) {
        set_err(err,errsz,terrErr[0]?terrErr:"terrain load failed");
        return false;
    }
    float minx=1e9f,miny=1e9f,minz=1e9f,maxx=-1e9f,maxy=-1e9f,maxz=-1e9f;
    for(size_t i=0;i<terrain.verts.size();i++){ const gltf360::Vertex& v=terrain.verts[i];
        if(v.x<minx)minx=v.x; if(v.y<miny)miny=v.y; if(v.z<minz)minz=v.z;
        if(v.x>maxx)maxx=v.x; if(v.y>maxy)maxy=v.y; if(v.z>maxz)maxz=v.z; }
    float tcx=(minx+maxx)*0.5f, tcy=(miny+maxy)*0.5f, tcz=(minz+maxz)*0.5f;
    float ext=maxx-minx; if(maxy-miny>ext)ext=maxy-miny; if(maxz-minz>ext)ext=maxz-minz;
    if(ext<1e-3f) ext=1.0f; float tsc = 1.8f/ext;
    out.center[0]=tcx; out.center[1]=tcy; out.center[2]=tcz; out.extent=ext;

    load_one(terrainPath, tcx,tcy,tcz,tsc, out);
    load_one(ldir + "\\sky.glb", tcx,tcy,tcz,tsc, out);

    std::vector<std::string> files;
    append_dir_glbs(ldir + "\\tfrags", limits.max_tfrags, files);
    append_dir_glbs(ldir + "\\ties", limits.max_ties, files);
    append_dir_glbs(ldir + "\\shrubs", limits.max_shrubs, files);
    append_dir_glbs(ldir + "\\mobys", limits.max_mobys, files);
    for(size_t i=0;i<files.size() && out.items.size() < limits.max_total_items;i++) load_one(files[i], tcx,tcy,tcz,tsc, out);

    char msg[256]; sprintf(msg, "xdklevel: loaded %s items=%u (limits t=%u ti=%u s=%u m=%u max=%u)", levelName, (unsigned)out.items.size(),
        (unsigned)limits.max_tfrags,(unsigned)limits.max_ties,(unsigned)limits.max_shrubs,(unsigned)limits.max_mobys,(unsigned)limits.max_total_items);
    xdklog::write(msg);
    return !out.items.empty();
}

bool load_level(const char* region_dir, int level_index, Scene& out, char* err, int errsz) {
    LoadLimits lim;
    return load_level_ex(region_dir, level_index, out, lim, err, errsz);
}

void render_scene(const Scene& scene, int fb_w, int fb_h) {
    glViewport(0,0,fb_w,fb_h);
    glClearColor(0.10f,0.12f,0.20f,1.0f); glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    for(size_t i=0;i<scene.items.size();i++) {
        const DrawItem& it = scene.items[i];
        if (it.texture) glBindTexture(GL_TEXTURE_2D, it.texture);
        glUniformMatrix4fv(glGetUniformLocation(0,"world_matrix"), 1, GL_FALSE, it.model);
        xdkdrawbridge::apply_state(it.state);
        xdkdrawbridge::draw_indexed_triangles(&it.verts[0], (int)it.verts.size(), &it.indices[0], (int)it.indices.size());
    }
}

void unload_scene(Scene& scene) {
    for(size_t i=0;i<scene.items.size();i++) {
        if (scene.items[i].texture) { openrac::gl::GLuint t=scene.items[i].texture; glDeleteTextures(1,&t); scene.items[i].texture=0; }
    }
    scene.items.clear();
}

} // namespace xdklevel
