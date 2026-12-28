// SPDX-License-Identifier: GPL-3.0-or-later
// XDK D3D9: render a real level_00 frame (terrain + some ties/shrubs) from game:\port\pal.
#include "renderer/gl/gl.h"
#include "d3d9_gl.h"
#include "gltf_load_360.h"

#ifdef _XBOX
#include <xtl.h>
#else
#include <cstdio>
#endif
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <vector>

static void append_log(const char* msg) {
#ifdef _XBOX
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_gl_level00.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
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

struct DrawItem { std::vector<float> vbo; std::vector<unsigned short> ibo; };

static bool build_item(const gltf360::Mesh& m, float ox, float oy, float oz, float scale, DrawItem& it) {
    if (m.verts.empty() || m.indices.empty()) return false;
    float minx=1e9f,miny=1e9f,minz=1e9f,maxx=-1e9f,maxy=-1e9f,maxz=-1e9f;
    for (size_t i=0;i<m.verts.size();i++) {
        const gltf360::Vertex& v = m.verts[i];
        if(v.x<minx)minx=v.x; if(v.y<miny)miny=v.y; if(v.z<minz)minz=v.z;
        if(v.x>maxx)maxx=v.x; if(v.y>maxy)maxy=v.y; if(v.z>maxz)maxz=v.z;
    }
    float cx=(minx+maxx)*0.5f, cy=(miny+maxy)*0.5f, cz=(minz+maxz)*0.5f;
    float ext=maxx-minx; if(maxy-miny>ext)ext=maxy-miny; if(maxz-minz>ext)ext=maxz-minz;
    if(ext < 1e-3f) ext = 1.0f;
    float sc = scale / ext;
    it.vbo.resize(m.verts.size()*10);
    for (size_t i=0;i<m.verts.size();i++) {
        const gltf360::Vertex& v = m.verts[i];
        float* d = &it.vbo[i*10];
        d[0] = (v.x - cx) * sc + ox;
        d[1] = (v.y - cy) * sc + oy;
        d[2] = (v.z - cz) * sc + oz;
        d[3]=v.u; d[4]=v.v; d[5]=v.w;
        d[6]=v.r; d[7]=v.g; d[8]=v.b; d[9]=v.a;
    }
    it.ibo = m.indices;
    return true;
}

static void draw_item(const DrawItem& it) {
    using namespace openrac::gl;
    if (it.vbo.empty() || it.ibo.empty()) return;
    GLuint vbo=0,ebo=0; glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(it.vbo.size()*sizeof(float)),&it.vbo[0],GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(it.ibo.size()*sizeof(unsigned short)),&it.ibo[0],GL_STATIC_DRAW);
    const GLsizei stride = 10*sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glUniform1f(glGetUniformLocation(0,"textured"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tcc"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
    glDrawElements(GL_TRIANGLES,(GLsizei)it.ibo.size(),GL_UNSIGNED_SHORT,(const void*)0);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
}

int main() {
    const int W=1280,H=720;
    openrac::d3d9_gl::set_screen(W,H);
    using namespace openrac::gl;
    glViewport(0,0,W,H);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glUniform2f(glGetUniformLocation(0,"pixel_offset"),0.0f,0.0f);
    glUniform1f(glGetUniformLocation(0,"fog_enable"),0.0f);
    glUniform3f(glGetUniformLocation(0,"fog_colour"),0.0f,0.0f,0.0f);
    glUniform1f(glGetUniformLocation(0,"alpha_test"),0.0f);
    glUniform1f(glGetUniformLocation(0,"alpha_ref"),0.0f);
    glUniform1f(glGetUniformLocation(0,"alpha_keep_failing"),0.0f);
    glUniform1i(glGetUniformLocation(0,"tex_T0"),0);
    glClearColor(0.10f,0.12f,0.20f,1.0f); glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);

    const char* files[] = {
        "game:\\port\\pal\\level_00\\terrain.glb",
        "game:\\port\\pal\\level_00\\sky.glb",
        "game:\\port\\pal\\level_00\\ties\\tie_2020.glb",
        "game:\\port\\pal\\level_00\\ties\\tie_2021.glb",
        "game:\\port\\pal\\level_00\\ties\\tie_2022.glb",
        "game:\\port\\pal\\level_00\\ties\\tie_2024.glb",
        "game:\\port\\pal\\level_00\\ties\\tie_2026.glb",
        "game:\\port\\pal\\level_00\\shrubs\\shrub_569.glb",
        "game:\\port\\pal\\level_00\\shrubs\\shrub_500.glb",
        "game:\\port\\pal\\level_00\\shrubs\\shrub_504.glb",
    };
    const int nfiles = 10;
    int drawn = 0;
    /* Pass 1: load terrain and compute its bounds for shared frame */
    gltf360::Mesh terrain; char terrErr[256]; terrErr[0]=0;
    bool hasTerrain = gltf360::load_first_mesh(files[0], terrain, terrErr, sizeof(terrErr));
    char msg[320]; sprintf(msg, "level00: %s => %s (%u v, %u i)", files[0], hasTerrain?"ok":"FAIL", (unsigned)terrain.verts.size(), (unsigned)terrain.indices.size());
    append_log(msg);
    if (terrErr[0]) { sprintf(msg, "level00: %s", terrErr); append_log(msg); }

    float tcx=0,tcy=0,tcz=0,tsc=1.0f;
    if (hasTerrain && !terrain.verts.empty()) {
        float minx=1e9f,miny=1e9f,minz=1e9f,maxx=-1e9f,maxy=-1e9f,maxz=-1e9f;
        for (size_t i=0;i<terrain.verts.size();i++){ const gltf360::Vertex& v=terrain.verts[i];
            if(v.x<minx)minx=v.x; if(v.y<miny)miny=v.y; if(v.z<minz)minz=v.z;
            if(v.x>maxx)maxx=v.x; if(v.y>maxy)maxy=v.y; if(v.z>maxz)maxz=v.z; }
        tcx=(minx+maxx)*0.5f; tcy=(miny+maxy)*0.5f; tcz=(minz+maxz)*0.5f;
        float ext=maxx-minx; if(maxy-miny>ext)ext=maxy-miny; if(maxz-minz>ext)ext=maxz-minz;
        if(ext<1e-3f) ext=1.0f; tsc = 1.8f/ext;
        /* draw terrain */
        DrawItem it; it.vbo.resize(terrain.verts.size()*10);
        float ca=0.866f, sa=0.5f; /* ~30deg Y rotation */
        for(size_t i=0;i<terrain.verts.size();i++){ const gltf360::Vertex& v=terrain.verts[i]; float* d=&it.vbo[i*10];
            float x=(v.x-tcx)*tsc, y=(v.y-tcy)*tsc, z=(v.z-tcz)*tsc;
            d[0]=x*ca + z*sa; d[1]=y*0.7f - z*0.2f; d[2]=(-x*sa + z*ca)*0.3f+0.5f; d[3]=v.u; d[4]=v.v; d[5]=v.w; d[6]=v.r; d[7]=v.g; d[8]=v.b; d[9]=v.a; }
        it.ibo = terrain.indices; draw_item(it); drawn++;
    }

    /* Pass 2: load other meshes and place them in same terrain space */
    for (int i=1;i<nfiles;i++) {
        gltf360::Mesh m; char err[256]; err[0]=0;
        bool ok = gltf360::load_first_mesh(files[i], m, err, sizeof(err));
        sprintf(msg, "level00: %s => %s (%u v, %u i)", files[i], ok?"ok":"FAIL", (unsigned)m.verts.size(), (unsigned)m.indices.size());
        append_log(msg);
        if (ok && !m.verts.empty()) {
            DrawItem it; it.vbo.resize(m.verts.size()*10);
            float ca=0.866f, sa=0.5f;
            for(size_t j=0;j<m.verts.size();j++){ const gltf360::Vertex& v=m.verts[j]; float* d=&it.vbo[j*10];
                float x=(v.x-tcx)*tsc, y=(v.y-tcy)*tsc, z=(v.z-tcz)*tsc;
                d[0]=x*ca + z*sa; d[1]=y*0.7f - z*0.2f; d[2]=(-x*sa + z*ca)*0.3f+0.5f; d[3]=v.u; d[4]=v.v; d[5]=v.w; d[6]=v.r; d[7]=v.g; d[8]=v.b; d[9]=v.a; }
            it.ibo = m.indices; draw_item(it); drawn++;
        }
    }
    glFinish();

    uint8_t px[4]={0,0,0,0}; int nonbg=0;
    int pts[5][2]={{W/2,H/2},{W/2-200,H/2},{W/2+200,H/2},{W/2,H/2-150},{W/2,H/2+150}};
    for(int i=0;i<5;i++){ glReadPixels(pts[i][0],pts[i][1],1,1,GL_RGBA,GL_UNSIGNED_BYTE,px); if(!(px[0]==26&&px[1]==31&&px[2]==51)) nonbg++; }
    uint8_t center[4]={0,0,0,0}; glReadPixels(W/2,H/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,center);
    sprintf(msg,"d3d9_gl_level00: center rgba=(%u,%u,%u,%u) nonbg=%d/5 drawn=%d",(unsigned)center[0],(unsigned)center[1],(unsigned)center[2],(unsigned)center[3],nonbg,drawn);
    append_log(msg);
    append_log((drawn>0 && nonbg>0) ? "d3d9_gl_level00: PASS" : "d3d9_gl_level00: FAIL");
    append_log("d3d9_gl_level00: done");
    openrac::d3d9_gl::present();
#ifdef _XBOX
    for(int i=0;i<600;i++){ Sleep(16); }
#endif
    return (drawn>0 && nonbg>0)?0:1;
}
