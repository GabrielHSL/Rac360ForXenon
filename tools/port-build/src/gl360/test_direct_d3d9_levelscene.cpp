// SPDX-License-Identifier: GPL-3.0-or-later
// XDK D3D9 P34b: draw a larger level_00 subset using xdk_scene_draw + gs_state_360.
// Uses common terrain frame (same transform as level00frame PASS).
#include "renderer/gl/gl.h"
#include "d3d9_gl.h"
#include "gltf_load_360.h"
#include "xdk_scene_draw.h"
#include "gs_state_360.h"
#include "xdk_file_360.h"
#include "xdk_texture.h"

#ifdef _XBOX
#include <xtl.h>
#else
#include <cstdio>
#include <unistd.h>
#endif
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <vector>
#include <string>

static void append_log(const char* msg) {
#ifdef _XBOX
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_gl_levelscene.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        SetFilePointer(f, 0, NULL, FILE_END);
        DWORD w = 0; WriteFile(f, msg, (DWORD)strlen(msg), &w, NULL);
        WriteFile(f, "\r\n", 2, &w, NULL); CloseHandle(f);
    }
#else
    std::printf("%s\n", msg);
#endif
}

struct Built { std::vector<float> vbo; std::vector<unsigned short> ibo; openrac::gl::GLuint tex; bool alpha; Built():tex(0),alpha(false){} };

static void build_in_terrain_frame(const gltf360::Mesh& m, float tcx,float tcy,float tcz,float tsc, Built& out) {
    out.vbo.resize(m.verts.size()*10);
    float ca=0.866f, sa=0.5f;
    for(size_t i=0;i<m.verts.size();i++){ const gltf360::Vertex& v=m.verts[i]; float* d=&out.vbo[i*10];
        float x=(v.x-tcx)*tsc, y=(v.y-tcy)*tsc, z=(v.z-tcz)*tsc;
        d[0]=x*ca + z*sa; d[1]=y*0.7f - z*0.2f; d[2]=(-x*sa + z*ca)*0.3f+0.5f;
        d[3]=v.u; d[4]=v.v; d[5]=v.w; d[6]=v.r; d[7]=v.g; d[8]=v.b; d[9]=v.a; }
    out.ibo = m.indices;
    out.alpha = m.alpha_blend;
    if (!m.texture_uri.empty()) out.tex = xdktex::load_png_rgba(m.texture_uri.c_str(), 0, 0);
}

static void draw_built(const Built& b) {
    if (b.vbo.empty() || b.ibo.empty()) return;
    if (b.tex) { openrac::gl::glBindTexture(openrac::gl::GL_TEXTURE_2D, b.tex); }
    xdkdraw::Mesh m; m.verts=&b.vbo[0]; m.vcount=(int)(b.vbo.size()/10); m.idx=&b.ibo[0]; m.icount=(int)b.ibo.size();
    gs360::Blend bl; bl.mode = b.alpha ? 1 : 0;
    gs360::AlphaTest at; at.enable=false; at.method=0; at.ref=0; at.keep_fail=false;
    xdkdraw::draw_mesh(m, b.tex != 0, bl, at);
}

int main() {
    const int W=1280,H=720;
    xdkdraw::begin_frame(W,H, 0.10f,0.12f,0.20f,1.0f);

    std::vector<std::string> files;
    files.push_back("game:\\port\\pal\\level_00\\terrain.glb");
    files.push_back("game:\\port\\pal\\level_00\\sky.glb");
    {
        std::vector<std::string> ties = xdk360::list_files("game:\\port\\pal\\level_00\\ties", ".glb");
        for (size_t i=0;i<ties.size() && i<20;i++) files.push_back(ties[i]);
        std::vector<std::string> shrubs = xdk360::list_files("game:\\port\\pal\\level_00\\shrubs", ".glb");
        for (size_t i=0;i<shrubs.size() && i<10;i++) files.push_back(shrubs[i]);
        std::vector<std::string> tfrags = xdk360::list_files("game:\\port\\pal\\level_00\\tfrags", ".glb");
        for (size_t i=0;i<tfrags.size() && i<30;i++) files.push_back(tfrags[i]);
    }

    gltf360::Mesh terrain; char err[256]; err[0]=0;
    bool hasTerrain = gltf360::load_first_mesh(files[0].c_str(), terrain, err, sizeof(err));
    char msg[320]; sprintf(msg, "levelscene: terrain => %s (%u v %u i)", hasTerrain?"ok":"FAIL", (unsigned)terrain.verts.size(), (unsigned)terrain.indices.size());
    append_log(msg);
    if (!hasTerrain) { append_log("levelscene: FAIL no terrain"); return 1; }

    float minx=1e9f,miny=1e9f,minz=1e9f,maxx=-1e9f,maxy=-1e9f,maxz=-1e9f;
    for (size_t i=0;i<terrain.verts.size();i++){ const gltf360::Vertex& v=terrain.verts[i];
        if(v.x<minx)minx=v.x; if(v.y<miny)miny=v.y; if(v.z<minz)minz=v.z;
        if(v.x>maxx)maxx=v.x; if(v.y>maxy)maxy=v.y; if(v.z>maxz)maxz=v.z; }
    float tcx=(minx+maxx)*0.5f, tcy=(miny+maxy)*0.5f, tcz=(minz+maxz)*0.5f;
    float ext=maxx-minx; if(maxy-miny>ext)ext=maxy-miny; if(maxz-minz>ext)ext=maxz-minz;
    if(ext<1e-3f) ext=1.0f; float tsc = 1.8f/ext;

    int drawn = 0;
    {
        Built b; build_in_terrain_frame(terrain, tcx,tcy,tcz,tsc, b); draw_built(b); drawn++;
    }

    for (size_t i=1;i<files.size();i++) {
        gltf360::Mesh gm; err[0]=0;
        bool ok = gltf360::load_first_mesh(files[i].c_str(), gm, err, sizeof(err));
        if (!ok || gm.verts.empty() || gm.indices.empty()) continue;
        Built b; build_in_terrain_frame(gm, tcx,tcy,tcz,tsc, b); draw_built(b); drawn++;
        if (drawn==2 || (drawn%10)==0) { sprintf(msg,"levelscene: drawn=%d last=%s", drawn, files[i].c_str()); append_log(msg); }
    }
    openrac::gl::glFinish();

    uint8_t px[4]={0,0,0,0}; int nonbg=0;
    int pts[5][2]={{W/2,H/2},{W/2-200,H/2},{W/2+200,H/2},{W/2,H/2-150},{W/2,H/2+150}};
    for(int i=0;i<5;i++){ openrac::gl::glReadPixels(pts[i][0],pts[i][1],1,1,openrac::gl::GL_RGBA,openrac::gl::GL_UNSIGNED_BYTE,px); if(!(px[0]==26&&px[1]==31&&px[2]==51)) nonbg++; }
    uint8_t center[4]={0,0,0,0}; openrac::gl::glReadPixels(W/2,H/2,1,1,openrac::gl::GL_RGBA,openrac::gl::GL_UNSIGNED_BYTE,center);
    sprintf(msg,"d3d9_gl_levelscene: center rgba=(%u,%u,%u,%u) nonbg=%d/5 drawn=%d",(unsigned)center[0],(unsigned)center[1],(unsigned)center[2],(unsigned)center[3],nonbg,drawn);
    append_log(msg);
    append_log((drawn>0 && nonbg>0) ? "d3d9_gl_levelscene: PASS" : "d3d9_gl_levelscene: FAIL");
    openrac::d3d9_gl::present();
#ifdef _XBOX
    for(int i=0;i<300;i++){ Sleep(16); }
#endif
    return (drawn>0 && nonbg>0)?0:1;
}
