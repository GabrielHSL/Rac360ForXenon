// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The direct renderer over the Vulkan backend (vk_gl.cpp, docs/10-arquitetura/RENDERER-360.md):
// the same 2D display lists as test_direct_soft.cpp, submitted and flushed, with the frame read
// back from the GPU and checked a pixel at a time. This is the 360's draw path run on the PC's
// Vulkan driver (lavapipe in CI), where it can be compared with the software GL's frame.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "renderer/direct/direct.h"
#include "renderer/gl/gl.h"
#include "renderer/gl/shader_precision.h"
#include "renderer/renderer.h"
#include "renderer_gif_builder.h"
#include "renderer_shaders.h"
#include "vk_gl.h"
#include "vk_gl_glslang.h"

namespace {

constexpr int kWidth = 512;
constexpr int kHeight = 448;

// The screen's pixels, 0xAARRGGBB, the first row on top: GL reads back bottom-up.
void read_frame(std::vector<std::uint32_t>& pixels) {
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(kWidth) * kHeight * 4);
    openrac::gl::glReadPixels(0, 0, kWidth, kHeight, openrac::gl::GL_RGBA, openrac::gl::GL_UNSIGNED_BYTE, bytes.data());
    for (int y = 0; y < kHeight; ++y) {
        const int source = kHeight - 1 - y;
        for (int x = 0; x < kWidth; ++x) {
            const std::uint8_t* const texel = &bytes[(static_cast<std::size_t>(source) * kWidth + x) * 4];
            pixels[static_cast<std::size_t>(y) * kWidth + x] =
                static_cast<std::uint32_t>(texel[3]) << 24 | static_cast<std::uint32_t>(texel[0]) << 16
                | static_cast<std::uint32_t>(texel[1]) << 8 | texel[2];
        }
    }
}

}  // namespace

int main() {
    using namespace openrac::renderer;
    namespace gs = openrac::renderer::gs;
    namespace test = openrac::test;

    openrac::vk_gl::set_screen(kWidth, kHeight);
#if defined(OPENRAC_VK_GL_GLSLANG)
    openrac::vk_gl::use_glslang();
#else
    // Without a GLSL compiler nothing here can run: the console gets glslang-xenon later.
    std::printf("direct_vk: no GLSL compiler in this build\n");
    return 77;
#endif

    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(kWidth) * kHeight);
    // The screen starts black and far, as the replay clears it each frame.
    openrac::gl::glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    openrac::gl::glClearDepth(0.0);
    openrac::gl::glClear(openrac::gl::GL_COLOR_BUFFER_BIT | openrac::gl::GL_DEPTH_BUFFER_BIT);
    read_frame(pixels);

    TexturePool textures;
    DirectRenderer direct(
        "hud", Bucket::Hud, DirectConfig{kWidth, kHeight, 0}, DirectRenderer::Input::Gif
    );
    RenderState state{textures, RenderTarget{0, kWidth, kHeight}, {}};
    std::string error;
    if (!direct.init(state, error)) {
        std::printf("FAIL: init: %s\n", error.c_str());
        return 1;
    }

    // The draw environment (depth always passing) and a red sprite from (10,10) to (50,50).
    test::GifBuilder p;
    p.ad(
        {{gs::kTest1,
          test::test_reg(
              false, gs::AlphaTest::Always, 0, gs::AlphaFail::Keep, gs::DepthTest::Always
          )},
         {gs::kZbuf1, std::uint64_t{1} << 24},
         {gs::kScissor1, test::scissor(0, 511, 0, 447)}}
    );
    p.ad(
        {{gs::kPrim, test::prim(gs::PrimKind::Sprite, false, false, false)},
         {gs::kRgbaq, test::rgbaq(0xFF, 0, 0, 0x80)},
         {gs::kXyz2, test::xyz2(10, 10, 0)},
         {gs::kXyz2, test::xyz2(50, 50, 0)}}
    );

    int failures = 0;
    const auto check = [&failures](bool condition, const char* what) {
        if (!condition) {
            std::printf("FAIL: %s\n", what);
            ++failures;
        }
    };

    check(direct.submit(p.bytes), "the display list is read");
    direct.flush(state);
    read_frame(pixels);

    // The sprite covers its rectangle in red, and nothing outside it.
    check(pixels[20 * kWidth + 20] == 0xFFFF0000u, "the sprite drew red inside");
    check(pixels[5 * kWidth + 5] == 0x00000000u, "nothing drew outside");

    // A 4 x 4 texture, sent by an IMAGE transfer, drawn 40 x 40 with UV: the chip's modulate.
    std::vector<std::uint8_t> texels;
    for (int i = 0; i < 16; ++i) {
        texels.insert(
            texels.end(),
            {static_cast<std::uint8_t>(i * 16), static_cast<std::uint8_t>(255 - i * 16), 0x30, 0x80}
        );
    }

    test::GifBuilder textured;
    textured.image(0x1000, 1, gs::kPsmct32, 4, 4, texels);
    textured.ad(
        {{gs::kTex0_1, test::tex0(0x1000, 1, gs::kPsmct32, 2, 2, true)},
         {gs::kTex1_1, 0},
         {gs::kPrim, test::prim(gs::PrimKind::Sprite, false, true, false, true)},
         {gs::kRgbaq, test::rgbaq(0x80, 0x80, 0x80, 0x80)},
         {gs::kUv, test::uv(0, 0)},
         {gs::kXyz2, test::xyz2(100, 100, 0)},
         {gs::kUv, test::uv(4, 4)},
         {gs::kXyz2, test::xyz2(140, 140, 0)}}
    );
    check(direct.submit(textured.bytes), "the textured display list is read");
    direct.flush(state);
    read_frame(pixels);

    // The texel at the sprite's corner (100,100) is (0, 255, 0x30) modulated by 0x80: its bytes.
    const std::uint32_t texel = pixels[102 * kWidth + 102];
    check(((texel >> 16) & 0xFF) < 0x20, "the textured sprite's red is the texel's low ramp");
    check(((texel >> 8) & 0xFF) > 0xD0, "the textured sprite's green is the texel's high ramp");

    // A 32-bit picture transferred into the draw buffer (the boot pictures): the interpreter
    // draws it into the frame as well as keeping it as a texture (GifInterpreter::draw_frame_upload).
    test::GifBuilder picture;
    std::vector<std::uint8_t> band;
    for (int i = 0; i < 64 * 32; ++i) {
        band.insert(band.end(), {0x40, 0x80, 0xC0, 0x80});
    }
    picture.image(0x1000, 8, gs::kPsmct32, 64, 32, band);
    check(direct.submit(picture.bytes), "the picture transfer is read");
    const bool drawn = std::any_of(
        direct.interpreter().draws().begin(),
        direct.interpreter().draws().end(),
        [](const DirectDraw& d) { return d.state.textured && d.state.target == 0 && d.count != 0; }
    );
    check(drawn, "a picture transferred into the draw buffer is drawn into the frame");
    direct.flush(state);

    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
