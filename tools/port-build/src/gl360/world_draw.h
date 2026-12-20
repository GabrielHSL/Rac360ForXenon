// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The 3D world of the game drawn by the replay's Vulkan backend (docs/10-arquitetura/
// RENDERER-360.md, the GPU path): a level's exported folder loaded into the scene's renderer and
// its layers drawn through vk_gl, into the frame the replay is drawing. The game calls it where
// its world view begins (openrac_game_world_view); the host's test calls it for a picture.

#pragma once

namespace openrac::world {

// Where the exported levels are, under the game's folder (the extractor's port output).
inline constexpr const char* kLevelFolder = "port/pal";

// Draws level `number`'s world from `eye` looking at `target`, into a `width` x `height` frame.
// The level is loaded and uploaded once, and kept until another level is asked for. Returns
// false, with `error` set, when the level cannot be read or drawn.
bool draw(
    int number,
    const float eye[3],
    const float target[3],
    int width,
    int height,
    const char** error
);

// Frees the level's scene and its textures.
void release();

}  // namespace openrac::world
