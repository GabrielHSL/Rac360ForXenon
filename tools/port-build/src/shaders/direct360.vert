#version 410 core
/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * The 360 replay shader of the direct renderer (approach 2b, RENDERER-360.md): the interface is the
 * port's direct.vert (vertices in device coordinates, the chip's colour bytes), written to stay
 * inside what the Xenos compiler takes.
 */
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 stq;
layout(location = 2) in vec4 colour; /* the chip's bytes, 0..255 */
layout(location = 3) in float fog;

out vec3 v_stq;
out vec4 v_colour;
out float v_fog;

/* A quarter of a pixel of the target, in device units (x on, y down). */
uniform vec2 pixel_offset;

void main() {
    gl_Position = vec4(position.xy + pixel_offset, position.z, 1.0);
    v_stq = stq;
    v_colour = colour * 255.0;
    v_fog = fog;
}
