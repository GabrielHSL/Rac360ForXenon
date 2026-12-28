// SPDX-License-Identifier: GPL-3.0-or-later
// XDK D3D9 smoke: load a real level GLB from game: and render one frame.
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

static void append_log(const char* msg) {
#ifdef _XBOX
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_gl_worldframe.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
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

static void draw_mesh(const gltf360::Mesh& m) {
    using namespace openrac::gl;
    if (m.verts.empty() || m.indices.empty()) return;
    /* compute bounds */
    float minx=1e9f,miny=1e9f,minz=1e9f,maxx=-1e9f,maxy=-1e9f,maxz=-1e9f;
    for (size_t i=0;i<m.verts.size();i++) {
        const gltf360::Vertex& v = m.verts[i];
        if(v.x<minx)minx=v.x; if(v.y<miny)miny=v.y; if(v.z<minz)minz=v.z;
        if(v.x>maxx)maxx=v.x; if(v.y>maxy)maxy=v.y; if(v.z>maxz)maxz=v.z;
    }
    float cx=(minx+maxx)*0.5f, cy=(miny+maxy)*0.5f, cz=(minz+maxz)*0.5f;
    float ext=maxx-minx; if(maxy-miny>ext)ext=maxy-miny; if(maxz-minz>ext)ext=maxz-minz;
    if(ext < 1e-3f) ext = 1.0f;
    float scale = 1.6f / ext;

    size_t vcount = m.verts.size();
    if (vcount > 16000) vcount = 16000;
    float* tmp = new float[vcount * 10];
    for (size_t i=0;i<vcount;i++) {
        const gltf360::Vertex& v = m.verts[i];
        float* d = tmp + i*10;
        d[0] = (v.x - cx) * scale;
        d[1] = (v.y - cy) * scale;
        d[2] = (v.z - cz) * scale + 0.5f;
        d[3] = v.u; d[4] = v.v; d[5] = v.w;
        d[6] = v.r; d[7] = v.g; d[8] = v.b; d[9] = v.a;
    }
    size_t icount = m.indices.size();
    GLuint vbo=0,ebo=0; glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(vcount*10*sizeof(float)),tmp,GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(icount*sizeof(unsigned short)),&m.indices[0],GL_STATIC_DRAW);
    const GLsizei stride = 10*sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glUniform1f(glGetUniformLocation(0,"textured"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tcc"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
    glDrawElements(GL_TRIANGLES,(GLsizei)icount,GL_UNSIGNED_SHORT,(const void*)0);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
    delete[] tmp;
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

    const char* paths[] = {
        "game:\\port\\pal\\level_00\\terrain.glb",
        "game:\\level_00\\terrain.glb",
        "game:\\port\\pal\\level_00\\shrubs\\shrub_569.glb",
        "game:\\port\\pal\\level_00\\shrubs\\shrub_500.glb",
    };
    int drawn = 0;
    for (int i=0;i<4;i++) {
        gltf360::Mesh m;
        char err[256]; err[0]=0;
        bool ok = gltf360::load_first_mesh(paths[i], m, err, sizeof(err));
        char msg[320];
        sprintf(msg, "worldframe: %s => %s (%u verts, %u idx)", paths[i], ok?"ok":"FAIL", (unsigned)m.verts.size(), (unsigned)m.indices.size());
        append_log(msg);
        if (err[0]) { sprintf(msg, "worldframe: detail: %s", err); append_log(msg); }
        if (ok && !m.verts.empty()) {
            draw_mesh(m);
            drawn++;
            break; /* draw first successful one */
        }
    }
    glFinish();

    uint8_t px[4]={0,0,0,0}; int nonbg=0;
    int pts[5][2]={{W/2,H/2},{W/2-200,H/2},{W/2+200,H/2},{W/2,H/2-150},{W/2,H/2+150}};
    for(int i=0;i<5;i++){ glReadPixels(pts[i][0],pts[i][1],1,1,GL_RGBA,GL_UNSIGNED_BYTE,px); if(!(px[0]==26&&px[1]==31&&px[2]==51)) nonbg++; }
    uint8_t center[4]={0,0,0,0}; glReadPixels(W/2,H/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,center);
    char msg[160]; sprintf(msg,"d3d9_gl_worldframe: center rgba=(%u,%u,%u,%u) nonbg=%d/5 drawn=%d",(unsigned)center[0],(unsigned)center[1],(unsigned)center[2],(unsigned)center[3],nonbg,drawn);
    append_log(msg);
    append_log((drawn>0 && nonbg>0) ? "d3d9_gl_worldframe: PASS" : "d3d9_gl_worldframe: FAIL");
    append_log("d3d9_gl_worldframe: done");
    openrac::d3d9_gl::present();
#ifdef _XBOX
    for(int i=0;i<600;i++){ Sleep(16); }
#endif
    return (drawn>0 && nonbg>0)?0:1;
}
