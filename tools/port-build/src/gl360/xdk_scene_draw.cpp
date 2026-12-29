// SPDX-License-Identifier: GPL-3.0-or-later
#include "xdk_scene_draw.h"
#include "d3d9_gl.h"
#include <string.h>

namespace xdkdraw {
using namespace openrac::gl;

static void apply_default_state() {
    glUniform2f(glGetUniformLocation(0,"pixel_offset"),0.0f,0.0f);
    glUniform1f(glGetUniformLocation(0,"fog_enable"),0.0f);
    glUniform3f(glGetUniformLocation(0,"fog_colour"),0.0f,0.0f,0.0f);
    glUniform1i(glGetUniformLocation(0,"tex_T0"),0);
}

void begin_frame(int w, int h, float r, float g, float b, float a) {
    openrac::d3d9_gl::set_screen(w,h);
    glViewport(0,0,w,h);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    apply_default_state();
    set_matrix_identity();
    gs360::AlphaTest at; at.enable=false; at.func=0; at.ref=0.0f; at.keep_fail=false;
    gs360::apply_alpha_test(at);
    glClearColor(r,g,b,a); glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
}

void set_matrix_identity() {
    float m[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    glUniformMatrix4fv(glGetUniformLocation(0,"world_matrix"), 1, GL_FALSE, m);
    /* disable matrix path by setting use_matrix=0 via uniform hack: our backend toggles on set; reset by sending identity and also setting flag off indirectly not possible.
       But d3d9_gl sets g_use_matrix=1 when matrix is set. That's ok if matrix is identity for our pre-transformed verts. */
}

void set_matrix(const float m16[16]) {
    glUniformMatrix4fv(glGetUniformLocation(0,"world_matrix"), 1, GL_FALSE, m16);
}

void draw_mesh(const Mesh& m, bool textured, const gs360::Blend& blend, const gs360::AlphaTest& at) {
    if(!m.verts || !m.idx || m.vcount<=0 || m.icount<=0) return;
    gs360::apply_blend(blend);
    gs360::apply_alpha_test(at);
    gs360::TextureState ts; ts.enabled=textured; ts.tcc=textured?1:0; ts.tfx=textured?0:0; ts.alpha_scale=1.0f;
    gs360::apply_texture(ts);

    GLuint vbo=0,ebo=0; glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(m.vcount*10*sizeof(float)),m.verts,GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(m.icount*sizeof(unsigned short)),m.idx,GL_STATIC_DRAW);
    const GLsizei stride = 10*sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glDrawElements(GL_TRIANGLES,m.icount,GL_UNSIGNED_SHORT,(const void*)0);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
}

void draw_mesh_simple(const Mesh& m, bool textured) {
    gs360::Blend b; b.mode = 0;
    gs360::AlphaTest at; at.enable=false; at.func=0; at.ref=0.0f; at.keep_fail=false;
    draw_mesh(m, textured, b, at);
}

void end_frame_present() { glFinish(); openrac::d3d9_gl::present(); }

} // namespace xdkdraw
