// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The pieces of the port's renderer the direct renderer calls but the 360 replay does not draw
// with: the framebuffer readback, the colour recording entry point, a frame view's validity, and
// the screen effects (a post pass the replay leaves out for now). Each is the smallest definition
// that keeps the direct renderer's draws correct; the rest of the renderer is not built.

#include <algorithm>
#include <cmath>

#include "renderer/effects/screen_effect.h"
#include "renderer/frame/frame_record.h"
#include "renderer/gl/gl.h"
#include "renderer/renderer.h"

namespace openrac::renderer {

using namespace openrac::gl;

// The framebuffer to read `target` from, as the port's renderer.cpp has it: the target itself, or
// its resolve framebuffer (the software renderer has one sample a pixel, so the target itself).
unsigned readable(const RenderTarget& target) {
    // A target with no resolve framebuffer is read where it was drawn.
    if (target.resolve_framebuffer == 0) {
        return target.framebuffer;
    }

    // A target that resolves itself already holds the result in its resolve framebuffer.
    if (target.resolves_itself) {
        return target.resolve_framebuffer;
    }

    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target.framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target.resolve_framebuffer);
    glBlitFramebuffer(
        0,
        0,
        target.width,
        target.height,
        0,
        0,
        target.width,
        target.height,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST
    );

    return target.resolve_framebuffer;
}

// The colour recording entry point: the direct renderer does not use the deferred colour chain,
// so nothing is recorded (the port's world_colour.cpp has the real one).
Result<void> BucketRenderer::record_colour(const FrameInput&, RenderState&) {
    return {};
}

// Whether a frame view is well formed (frame_record.h; the port's frame_record.cpp has the real
// one).
bool FrameView::valid() const {
    return view < kFrameViews && std::isfinite(screen_width) && std::isfinite(screen_height)
        && screen_width >= 1.0f && screen_height >= 1.0f
        && std::all_of(
            rect.begin(), rect.end(), [](float edge) { return std::isfinite(edge); }
        )
        && rect[2] > rect[0] && rect[3] > rect[1];
}

// The screen effects: a post pass over the target; the replay draws without it for now.
ScreenEffects::~ScreenEffects() = default;

void ScreenEffects::apply(const ScreenEffect&, const RenderTarget&, unsigned) {}

void ScreenEffects::release() {}

}  // namespace openrac::renderer
