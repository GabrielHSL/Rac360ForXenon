// SPDX-License-Identifier: GPL-3.0-or-later
#include "gs_state_360.h"
#include "renderer/gl/gl.h"

namespace gs360 {
using namespace openrac::gl;

void apply_blend(const Blend& b) {
    if (b.mode == 0) { glDisable(GL_BLEND); return; }
    glEnable(GL_BLEND);
    if (b.mode == 1) {
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    } else { /* additive */
        glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    }
}

void apply_alpha_test(const AlphaTest& at) {
    /* The direct renderer encodes alpha test via uniforms (alpha_test/alpha_ref/alpha_keep_failing).
       Shader handles the discard; here we just set uniforms. */
    glUniform1f(glGetUniformLocation(0, "alpha_test"), at.enable ? (float)at.method : 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_ref"), at.ref * 255.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_keep_failing"), at.keep_fail ? 1.0f : 0.0f);
}

void apply_depth(const Depth& d) {
    if (d.enable) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    glDepthMask(d.write ? GL_TRUE : GL_FALSE);
}

void apply_scissor(const Scissor& s) {
    if (s.enable) { glEnable(GL_SCISSOR_TEST); glScissor(s.x,s.y,s.w,s.h); }
    else { glDisable(GL_SCISSOR_TEST); }
}

void apply_texture(bool textured, int tcc, int tfx, float tex_alpha_scale) {
    glUniform1f(glGetUniformLocation(0, "textured"), textured ? 1.0f : 0.0f);
    glUniform1f(glGetUniformLocation(0, "tcc"), (float)tcc);
    glUniform1f(glGetUniformLocation(0, "tfx"), (float)tfx);
    glUniform1f(glGetUniformLocation(0, "tex_alpha_scale"), tex_alpha_scale);
    glUniform1i(glGetUniformLocation(0, "tex_T0"), 0);
}

} // namespace gs360
