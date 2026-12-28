// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The world drawn by the replay's Vulkan backend (world_draw.h): the level's export read once,
// its scene kept between frames, and each frame's layers drawn into the current framebuffer.

#include "world_draw.h"

#include <string>

#include "common/log.h"
#include "renderer/gl/gl.h"
#include "renderer/renderer.h"
#include "scene/level.h"
#include "scene/level_renderer.h"

namespace openrac::world {
namespace {

// The level loaded, the scene that draws it and the textures it reads.
struct Loaded {
    int number = -1;
    int failed_number = -2;
    scene::LevelData data;
    renderer::TexturePool textures;
    scene::LevelScene scene;
};

Loaded& loaded() {
    static Loaded one;
    return one;
}

}  // namespace

bool draw(
    int number,
    const float eye[3],
    const float target[3],
    int width,
    int height,
    const char** error
) {
    static std::string message;
    Loaded& one = loaded();

    // A new level is read and uploaded once.
    if (one.number != number) {
        if (one.failed_number == number) {
            *error = message.c_str();
            return false;
        }
        release();
        one.failed_number = -2;
        const std::string suffix = std::string("/level_") + (number < 10 ? "0" : "") + std::to_string(number);
        const char* bases[] = {kLevelFolder, "port/pal", "port/ntsc", "pal", "ntsc"};
        bool loaded = false;
        for (int bi = 0; bi < 5 && !loaded; ++bi) {
            const std::string folder = std::string(bases[bi]) + suffix;
            openrac::log::info("world: trying level {} from {}", number, folder);
            if (scene::load_level(folder, one.data, message)) {
                loaded = true;
                openrac::log::info("world: level {} loaded from {}, uploading scene", number, folder);
            } else {
                openrac::log::warn("world: load_level failed for {}: {}", folder, message);
            }
        }
        if (!loaded) {
            one.failed_number = number;
            *error = message.c_str();
            return false;
        }
        if (!one.scene.upload(one.data, one.textures, message)) {
            openrac::log::warn("world: scene upload failed: {}", message);
            one.failed_number = number;
            *error = message.c_str();
            release();
            return false;
        }
        one.number = number;
        one.failed_number = -2;
        openrac::log::info("world: level {} ready", number);
    }

    // The camera the frame is drawn from.
    renderer::Camera camera;
    camera.position = renderer::Vec3{eye[0], eye[1], eye[2]};
    const renderer::Vec3 forward = renderer::normalize(
        renderer::Vec3{target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]}
    );
    camera.view = renderer::look_along(camera.position, forward, renderer::Vec3{0.0f, 1.0f, 0.0f});
    camera.projection = renderer::perspective_reversed(
        60.0f, static_cast<float>(width) / static_cast<float>(height), 1.0f, 500.0f
    );
    one.scene.choose_scenery(1.0f, camera.position, camera.projection);

    renderer::RenderState state{one.textures, renderer::RenderTarget{0, width, height}, {}};
    renderer::FrameInput input;
    input.camera = camera;
    // Baseline state (2D replay may have left dirty GL state).
    openrac::gl::glViewport(0, 0, width, height);
    openrac::gl::glEnable(openrac::gl::GL_DEPTH_TEST);
    openrac::gl::glDepthMask(openrac::gl::GL_TRUE);
    openrac::gl::glDisable(openrac::gl::GL_BLEND);
    openrac::gl::glDisable(openrac::gl::GL_SCISSOR_TEST);
    openrac::gl::glColorMask(openrac::gl::GL_TRUE, openrac::gl::GL_TRUE, openrac::gl::GL_TRUE, openrac::gl::GL_TRUE);
    // The static layers; the mobys need the game's poses, a later step.
    for (int layer = 0; layer < static_cast<int>(scene::Layer::Mobys); ++layer) {
        one.scene.draw_layer(static_cast<scene::Layer>(layer), input, state);
    }
    return true;
}

void release() {
    Loaded& one = loaded();
    one.scene.release();
    one.scene.release_textures(one.textures);
    one.data = scene::LevelData{};
    one.number = -1;
}

}  // namespace openrac::world
