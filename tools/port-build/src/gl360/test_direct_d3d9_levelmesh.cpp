// SPDX-License-Identifier: GPL-3.0-or-later
// XDK smoke: renders real level_00 shrub meshes (embedded) via d3d9_gl direct contract.
#include "renderer/gl/gl.h"
#include "d3d9_gl.h"
#include "level00_meshes.h"

#ifdef _XBOX
#include <xtl.h>
#else
#include <cstdio>
#endif
#include <stdint.h>
#include <string.h>

static void append_log(const char* msg) {
#ifdef _XBOX
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_gl_levelmesh.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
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

static void draw(const float* verts,int vcount,const unsigned short* idx,int icount,float ox,float oy,float oz,float scale,float rot){
    using namespace openrac::gl;
    float tmp[10*128];
    if(vcount>128) vcount=128;
    float cr = 1.0f, sr = 0.0f;
    /* simple Y rotation */
    /* rot in radians small */ 
    /* cheap approx not needed; just use cos/sin from math.h */
    cr = (float)cos((double)rot); sr = (float)sin((double)rot);
    for(int i=0;i<vcount;i++){
        const float* s=verts+i*10; float* d=tmp+i*10;
        float x=s[0]*scale, y=s[1]*scale, z=s[2]*scale;
        float rx = x*cr + z*sr;
        float rz = -x*sr + z*cr;
        d[0]=rx+ox; d[1]=y+oy; d[2]=rz+oz;
        d[3]=s[3]; d[4]=s[4]; d[5]=s[5]; d[6]=s[6]; d[7]=s[7]; d[8]=s[8]; d[9]=s[9];
    }
    GLuint vbo=0,ebo=0; glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER,vbo); glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(vcount*10*sizeof(float)),tmp,GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo); glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(icount*sizeof(unsigned short)),idx,GL_STATIC_DRAW);
    const GLsizei stride=10*sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glUniform1f(glGetUniformLocation(0,"textured"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tcc"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
    glDrawElements(GL_TRIANGLES,icount,GL_UNSIGNED_SHORT,(const void*)0);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
}

int main(){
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

    draw(mesh0_verts,mesh0_vcount,mesh0_idx,mesh0_icount, -0.45f,-0.1f,0.3f, 0.9f, 0.4f);
    draw(mesh1_verts,mesh1_vcount,mesh1_idx,mesh1_icount,  0.10f,-0.1f,0.4f, 0.9f,-0.2f);
    draw(mesh2_verts,mesh2_vcount,mesh2_idx,mesh2_icount,  0.55f,-0.1f,0.5f, 0.9f, 0.8f);
    /* extra centered copy to make pass/fail deterministic */
    draw(mesh2_verts,mesh2_vcount,mesh2_idx,mesh2_icount,  0.0f, 0.0f,0.2f, 1.4f, 0.3f);
    glFinish();

    /* sample a few points */
    uint8_t px[4]={0,0,0,0}; int nonbg=0;
    int pts[5][2]={{W/2,H/2},{W/2-100,H/2},{W/2+100,H/2},{W/2,H/2-80},{W/2,H/2+80}};
    for(int i=0;i<5;i++){
        glReadPixels(pts[i][0],pts[i][1],1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
        if(!(px[0]==26 && px[1]==31 && px[2]==51)) nonbg++;
    }
    uint8_t center[4]={0,0,0,0}; glReadPixels(W/2,H/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,center);
    char msg[160]; sprintf(msg,"d3d9_gl_levelmesh: center rgba=(%u,%u,%u,%u) nonbg=%d/5",(unsigned)center[0],(unsigned)center[1],(unsigned)center[2],(unsigned)center[3],nonbg);
    append_log(msg);
    bool ok = nonbg > 0;
    append_log(ok?"d3d9_gl_levelmesh: PASS":"d3d9_gl_levelmesh: FAIL");
    append_log("d3d9_gl_levelmesh: done");
    openrac::d3d9_gl::present();
#ifdef _XBOX
    for(int i=0;i<300;i++){ Sleep(16); }
#endif
    return ok?0:1;
}
