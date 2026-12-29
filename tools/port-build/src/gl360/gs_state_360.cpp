#include "gs_state_360.h"
#include "renderer/gl/gl.h"

namespace gs360 {
using namespace openrac::gl;

void apply_blend(const Blend& b) {
    if (b.mode == BLEND_OPAQUE) { glDisable(GL_BLEND); return; }
    glEnable(GL_BLEND);
    if (b.mode == BLEND_MIX) {
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    } else if (b.mode == BLEND_ADD) {
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
    } else if (b.mode == BLEND_SUBTRACT) {
        glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
    } else if (b.mode == BLEND_MULTIPLY) {
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    } else if (b.mode == BLEND_DESTINATION) {
        glDisable(GL_BLEND);
    } else {
        glDisable(GL_BLEND);
    }
}

static GLenum map_alpha_func(unsigned method) {
    switch (method) {
        case 0: return GL_NEVER;
        case 1: return GL_ALWAYS;
        case 2: return GL_LESS;
        case 3: return GL_LEQUAL;
        case 4: return GL_EQUAL;
        case 5: return GL_GEQUAL;
        case 6: return GL_GREATER;
        case 7: return GL_NOTEQUAL;
        default: return GL_ALWAYS;
    }
}

void apply_alpha_test(const AlphaTest& at) {
    if (!at.enable) {
        glUniform1f(glGetUniformLocation(0,"use_alpha_test"), 0.0f);
        glUniform1f(glGetUniformLocation(0,"discard_alpha_on_fail"), 0.0f);
        return;
    }
    glUniform1f(glGetUniformLocation(0,"use_alpha_test"), 1.0f);
    glUniform1f(glGetUniformLocation(0,"discard_alpha_on_fail"), at.keep_fail ? 0.0f : 1.0f);
    glUniform1i(glGetUniformLocation(0,"alpha_test_method"), (GLint)(at.func ? at.func : GL_ALWAYS));
    glUniform1f(glGetUniformLocation(0,"alpha_test_ref"), at.ref);
}

void apply_depth(const Depth& d) {
    if (d.enable) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    glDepthMask(d.write ? GL_TRUE : GL_FALSE);
    GLenum fn = d.func ? (GLenum)d.func : GL_LEQUAL;
    glDepthFunc(fn);
}

void apply_scissor(const Scissor& s) {
    if (s.enable) { glEnable(GL_SCISSOR_TEST); glScissor(s.x, s.y, s.w, s.h); }
    else { glDisable(GL_SCISSOR_TEST); }
}

void apply_color_mask(const ColorMask& m) {
    glColorMask(m.r?GL_TRUE:GL_FALSE, m.g?GL_TRUE:GL_FALSE, m.b?GL_TRUE:GL_FALSE, m.a?GL_TRUE:GL_FALSE);
}

void apply_texture(const TextureState& t) {
    glUniform1i(glGetUniformLocation(0,"use_texture"), t.enabled ? 1 : 0);
    glUniform1i(glGetUniformLocation(0,"texture_tcc"), t.tcc);
    glUniform1i(glGetUniformLocation(0,"texture_tfx"), t.tfx);
    glUniform1f(glGetUniformLocation(0,"alpha_scale"), t.alpha_scale);
}

void apply_draw_state(const DrawState360& s) {
    apply_blend(s.blend);
    apply_alpha_test(s.alpha);
    apply_depth(s.depth);
    apply_scissor(s.scissor);
    apply_color_mask(s.color_mask);
    apply_texture(s.tex);
    glUniform1f(glGetUniformLocation(0,"fog_enable"), s.fog_enable ? 1.0f : 0.0f);
}

Blend blend_from_mode(unsigned mode) {
    Blend b; b.mode = mode; return b;
}

AlphaTest alpha_test_from_gs(bool enable, unsigned method, unsigned ref_0_255, bool keep_fail) {
    AlphaTest at;
    at.enable = enable;
    at.func = map_alpha_func(method);
    at.ref = (float)ref_0_255 / 255.0f;
    at.keep_fail = keep_fail;
    return at;
}

} // namespace gs360
