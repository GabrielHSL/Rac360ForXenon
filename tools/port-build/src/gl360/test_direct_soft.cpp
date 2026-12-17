// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The direct renderer over the software GL (docs/10-arquitetura/RENDERER-360.md): a 2D display
// list of the port's own GIF packets, submitted and flushed, checked a pixel at a time. This is
// the 360's draw path run on the PC, where it can be compared with the OpenGL build.
//
// Built with the port's renderer sources beside the software ones (see the handoff in
// docs/40-status/STATUS.md), with the PC build's generated shader header and common libraries:
//
//   g++ -std=c++20 -O1 -I port -I port/runtime/include -I port/game/common/include -I sdk/include \
//     -I <pc-build>/generated -I port/tests -I <xxhash-src> -I tools/port-build/src/gl360 \
//     port/renderer/direct/direct.cpp port/renderer/textures/{texture,texture_pool,interface_run,
//     masked_pictures,pcsx2_pack,pcsx2_dds,texture_pack}.cpp port/renderer/frame/{raster_pass,
//     colour_graph,colour_transfer,surface_chain}.cpp port/renderer/gl/framebuffer.cpp \
//     tools/port-build/src/gl360/{soft_gl,soft_shader,soft_raster,soft_support,test_direct_soft}.cpp \
//     <pc-build>/libopenrac_renderer_shader_text.a <pc-build>/libopenrac_common.a \
//     <pc-build>/libopenrac_renderer_graph.a <pc-build>/libopenrac_sharp_cells.a -lpthread

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

#include "renderer/direct/direct.h"
#include "renderer/gl/gl.h"
#include "renderer/renderer.h"
#include "renderer_gif_builder.h"
#include "soft_gl.h"
#include "soft_vif.h"

int main(int argc, char** argv) {
    using namespace openrac::renderer;
    namespace gs = openrac::renderer::gs;
    namespace test = openrac::test;

    constexpr int kWidth = 512;
    constexpr int kHeight = 448;
    std::vector<std::uint32_t> pixels(kWidth * kHeight);
    std::vector<float> depth(kWidth * kHeight);
    openrac::soft::set_screen({pixels.data(), depth.data(), kWidth, kHeight, kWidth});
    // The chip clears depth to its far value 0.
    std::fill(depth.begin(), depth.end(), 0.0f);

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

    // A VIF dump on the command line (OPENRAC_DUMP_VIF of a PC run): the real display lists,
    // filtered as the console's replay does and drawn here.
    if (argc > 1) {
        std::ifstream file(argv[1], std::ios::binary);
        const std::vector<std::uint8_t> stream{
            std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        const std::vector<std::uint8_t> packets = openrac::soft::direct_only(stream);
        std::printf("vif dump: %zu bytes -> %zu DIRECT bytes\n", stream.size(), packets.size());
        if (!direct.submit(packets)) {
            std::printf("FAIL: the filtered stream was not read: %s\n",
                        direct.interpreter().error().c_str());
            return 1;
        }

        // What the interpreter made of it.
        std::size_t on_screen = 0;
        std::size_t textured = 0;
        for (const DirectDraw& d : direct.interpreter().draws()) {
            if (d.state.target == 0) {
                ++on_screen;
            }
            textured += d.state.textured ? 1 : 0;
        }
        std::printf(
            "draws %zu (%zu on screen, %zu textured), vertices %zu\n",
            direct.interpreter().draws().size(),
            on_screen,
            textured,
            direct.interpreter().vertices().size()
        );

        // Two flushes: the list is one long stream, and a draw can span the split.
        direct.flush(state);
        direct.flush(state);

        std::uint32_t lit = 0;
        for (const std::uint32_t pixel : pixels) {
            lit += (pixel & 0x00FFFFFFu) != 0 ? 1u : 0u;
        }
        std::printf("%s: %u lit pixel(s) of %d\n", lit != 0 ? "PASS" : "FAIL", lit, kWidth * kHeight);
        return lit != 0 ? 0 : 1;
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
