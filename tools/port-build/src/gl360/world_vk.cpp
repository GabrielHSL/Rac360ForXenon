// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The 3D world drawn by the replay's Vulkan backend (docs/10-arquitetura/RENDERER-360.md, the GPU
// path): a level's exported folder loaded into the scene's renderer, its static layers drawn
// through vk_gl, and the picture read back to a PPM. This is the console's world entry point
// developed where it can run - the host's Vulkan driver - and the 360's with vulkan4xenon.
//
//   world_vk <level dir> <picture.ppm>
//
// The level dir is one of the game package's port exports, e.g.
// "port/pal/level_00" (scene/level.h's load_level).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "renderer/gl/gl.h"
#include "renderer/renderer.h"
#include "scene/level.h"
#include "scene/level_renderer.h"
#include "vk_gl.h"
#include "vk_gl_glslang.h"

namespace {

constexpr int kWidth = 512;
constexpr int kHeight = 448;

// The screen's pixels read back, RGBA, GL's order (first row at the bottom).
std::vector<std::uint8_t> read_screen() {
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kWidth) * kHeight * 4);
    openrac::gl::glReadPixels(
        0, 0, kWidth, kHeight, openrac::gl::GL_RGBA, openrac::gl::GL_UNSIGNED_BYTE, pixels.data()
    );
    return pixels;
}

// The screen as a binary PPM, its first row on top (GL reads bottom-up).
bool write_picture(const char* path, const std::vector<std::uint8_t>& pixels) {
    std::FILE* const file = std::fopen(path, "wb");
    if (file == nullptr) {
        return false;
    }
    std::fprintf(file, "P6\n%d %d\n255\n", kWidth, kHeight);
    for (int y = kHeight - 1; y >= 0; --y) {
        for (int x = 0; x < kWidth; ++x) {
            const std::uint8_t* const texel = &pixels[(static_cast<std::size_t>(y) * kWidth + x) * 4];
            std::fwrite(texel, 1, 3, file);
        }
    }
    std::fclose(file);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: %s <level dir> <picture.ppm>\n", argv[0]);
        return 2;
    }

    openrac::vk_gl::set_screen(kWidth, kHeight);
#if defined(OPENRAC_VK_GL_GLSLANG)
    openrac::vk_gl::use_glslang();
#else
    std::printf("world_vk: no GLSL compiler in this build\n");
    return 77;
#endif

    using namespace openrac;

    // The level's export, as the game's package has it.
    scene::LevelData level;
    std::string error;
    if (!scene::load_level(argv[1], level, error)) {
        std::printf("FAIL: level: %s\n", error.c_str());
        return 1;
    }

    renderer::TexturePool textures;
    scene::LevelScene scene;
    if (!scene.upload(level, textures, error)) {
        std::printf("FAIL: upload: %s\n", error.c_str());
        return 1;
    }

    // A camera over the level's low corner, looking at its middle (Vec3 is xyz floats).
    renderer::Camera camera;
    const renderer::Vec3& low = level.bounds_min;
    const renderer::Vec3& high = level.bounds_max;
    const renderer::Vec3 middle{
        (low[0] + high[0]) * 0.5f, (low[1] + high[1]) * 0.5f, (low[2] + high[2]) * 0.5f
    };
    camera.position = renderer::Vec3{low[0], low[1] + 40.0f, low[2]};
    const renderer::Vec3 forward = renderer::normalize(renderer::Vec3{
        middle[0] - camera.position[0], middle[1] - camera.position[1],
        middle[2] - camera.position[2]
    });
    camera.view = renderer::look_along(camera.position, forward, renderer::Vec3{0.0f, 1.0f, 0.0f});
    camera.projection = renderer::perspective_reversed(
        60.0f, static_cast<float>(kWidth) / static_cast<float>(kHeight), 1.0f, 500.0f
    );
    scene.choose_scenery(1.0f, camera.position, camera.projection);

    renderer::RenderState state{textures, renderer::RenderTarget{0, kWidth, kHeight}, {}};
    renderer::FrameInput input;
    input.camera = camera;

    openrac::gl::glViewport(0, 0, kWidth, kHeight);
    openrac::gl::glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    openrac::gl::glClearDepth(0.0);
    openrac::gl::glClear(openrac::gl::GL_COLOR_BUFFER_BIT | openrac::gl::GL_DEPTH_BUFFER_BIT);

    for (int layer = 0; layer < static_cast<int>(scene::Layer::Mobys); ++layer) {
        scene.draw_layer(static_cast<scene::Layer>(layer), input, state);
    }
    openrac::gl::glFinish();

    const std::vector<std::uint8_t> pixels = read_screen();
    std::uint32_t lit = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        lit += (pixels[i] | pixels[i + 1] | pixels[i + 2]) != 0 ? 1u : 0u;
    }
    std::printf("%s: %u lit pixel(s) of %d\n", lit != 0 ? "PASS" : "FAIL", lit, kWidth * kHeight);
    return write_picture(argv[2], pixels) && lit != 0 ? 0 : 1;
}
