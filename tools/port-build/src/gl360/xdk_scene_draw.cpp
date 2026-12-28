// SPDX-License-Identifier: GPL-3.0-or-later
#include "xdk_scene_draw.h"
#include "d3d9_gl.h"
#include <string.h>

namespace xdkdraw {
using namespace openrac::gl;

static GLuint g_tex = 0;

void begin_frame(int w, int h, float r, float g, float b, float a) {
    openrac::d3d9_gl::set_screen(w,h);
    glViewport(0,0,w,h);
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
    glClearColor(r,g,b,a); glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
}

void set_texture_rgba(uint32_t, const uint8_t* rgba, int w, int h) {
    if(g_tex==0) glGenTextures(1,&g_tex);
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

void draw_mesh(const Mesh& m, float ox, float oy, float oz, float scale) {
    if(!m.verts || !m.idx || m.vcount<=0 || m.icount<=0) return;
    int vcount = m.vcount; if(vcount>4096) vcount=4096;
    float* tmp = new float[vcount*10];
    for(int i=0;i<vcount;++i){
        const float* s=m.verts+i*10; float* d=tmp+i*10;
        d[0]=s[0]*scale+ox; d[1]=s[1]*scale+oy; d[2]=s[2]*scale+oz;
        d[3]=s[3]; d[4]=s[4]; d[5]=s[5]; d[6]=s[6]; d[7]=s[7]; d[8]=s[8]; d[9]=s[9];
    }
    GLuint vbo=0,ebo=0; glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(vcount*10*sizeof(float)),tmp,GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(m.icount*sizeof(unsigned short)),m.idx,GL_STATIC_DRAW);
    const GLsizei stride = 10*sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glUniform1f(glGetUniformLocation(0,"textured"), m.textured?1.0f:0.0f);
    glUniform1f(glGetUniformLocation(0,"tcc"), m.textured?1.0f:0.0f);
    glUniform1f(glGetUniformLocation(0,"tfx"), m.textured?1.0f:0.0f);
    glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
    glDrawElements(GL_TRIANGLES,m.icount,GL_UNSIGNED_SHORT,(const void*)0);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
    delete[] tmp;
}

void end_frame_present() { glFinish(); openrac::d3d9_gl::present(); }

} // namespace xdkdraw
