#version 410 core
/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * The 360 replay's direct fragment shader, written for the Xenos compiler's subset (xsc, the
 * vulkan4xenon path): one exit per helper, no ternary (glslang turns one with an expression in
 * an arm into an if/else, which the xsc refuses beside the alpha test's discard), no store into
 * part of a local, no dynamic index into one, and the discard as the shader's only branch.
 * Selections are mix() and step(). It grows by feature; the port's direct.frag is the full one,
 * for the PC's GL.
 */

uniform sampler2D tex_T0;
uniform sampler2D tex_T1;
uniform vec2 tex_T0_size;      /* tex_T0's size */
uniform int textured;         /* 0: no texture (the placeholder is bound) */
uniform int tcc;              /* take alpha from the texture */
uniform int tfx;              /* 0 modulate, 1 decal, 2 highlight, 3 highlight2 */
uniform float tex_alpha_scale;
uniform int fog_enable;
uniform vec3 fog_colour;      /* 0..255 */
uniform int alpha_test;       /* 0 off, else TEST.ATST */
uniform float alpha_ref;      /* TEST.AREF */
uniform int alpha_keep_failing;
uniform int distance_field;
uniform int sharp_scale;
uniform int sharpen_alpha;
uniform int source_scale;
uniform float source_fix;

in vec3 v_stq;
in vec4 v_colour;
in float v_colour_w;
in float v_fog;

layout(location = 0) out vec4 out_colour;

/* The chip's alpha test (TEST.ATST), as a float that is 1 when the pixel passes. */
float alpha_passes(float a) {
    float value = floor(a + 0.5);
    const float mode = float(alpha_test);
    float passing = 1.0;
    passing = mix(passing, float(value < alpha_ref), step(1.5, mode));
    passing = mix(passing, float(value <= alpha_ref), step(2.5, mode));
    passing = mix(passing, float(value == alpha_ref), step(3.5, mode));
    passing = mix(passing, float(value >= alpha_ref), step(4.5, mode));
    passing = mix(passing, float(value > alpha_ref), step(5.5, mode));
    passing = mix(passing, float(value != alpha_ref), step(6.5, mode));
    return passing;
}

/* A picture drawn larger than it is: Catmull-Rom through five bilinear taps. */
vec4 sample_scaled_picture(vec2 uv) {
    vec2 size = tex_T0_size;
    vec2 texel = uv * size;
    vec2 centre = floor(texel - 0.5) + 0.5;
    vec2 f = texel - centre;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 near = (centre + w2 / w12) / size;
    vec2 before = (centre - 1.0) / size;
    vec2 after = (centre + 2.0) / size;
    vec4 sum = texture(tex_T0, vec2(near.x, before.y)) * (w12.x * w0.y)
             + texture(tex_T0, vec2(before.x, near.y)) * (w0.x * w12.y)
             + texture(tex_T0, near) * (w12.x * w12.y)
             + texture(tex_T0, vec2(after.x, near.y)) * (w3.x * w12.y)
             + texture(tex_T0, vec2(near.x, after.y)) * (w12.x * w3.y);
    float weight = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    float magnified = float(max(length(dFdx(texel)), length(dFdy(texel))) >= 1.0);
    vec4 plain = texture(tex_T0, uv);
    vec4 cubic = clamp(sum / weight, 0.0, 1.0);
    return mix(cubic, plain, magnified);
}

void main() {
    const vec4 c = v_colour / v_colour_w;
    const vec2 uv = v_stq.xy / v_stq.z;

    /* The texture: the cubic sum where the picture is drawn larger, the plain tap otherwise.
       Every sample is unconditional (a sample in a branch is what the xsc cannot lower). */
    const vec4 plain = texture(tex_T0, uv);
    const vec4 cubic = sample_scaled_picture(uv);
    const vec4 sampled = mix(plain, cubic, clamp(float(sharp_scale), 0.0, 1.0)) * 255.0;

    /* The distance field's edge, or the plain alpha; then a pack's soft font made crisp. */
    const vec4 f = texture(tex_T1, uv);
    const float field_w = max(fwidth(f.a) * 0.75, 1e-4);
    const float field_alpha = smoothstep(0.5 - field_w, 0.5 + field_w, f.a) * f.r * 128.0;
    const float plain_alpha = sampled.a * tex_alpha_scale;
    const float fielded = mix(plain_alpha, field_alpha, clamp(float(distance_field), 0.0, 1.0));
    const float soft = fielded * (1.0 / 128.0);
    const float sharpen = float(sharpen_alpha == 2);
    const float sharp_w = max(fwidth(soft) * 0.75, 1e-4) * mix(1.0, 0.35, sharpen);
    const float sharp_edge = mix(0.5, 0.44, sharpen);
    const float sharp_alpha = smoothstep(sharp_edge - sharp_w, sharp_edge + sharp_w, soft) * 128.0;
    const float alpha = mix(fielded, sharp_alpha, clamp(float(sharpen_alpha), 0.0, 1.0));

    /* The chip's functions, in its units (0x80 = 1.0): each picked by step() and mix(). */
    const float tfx_f = float(tfx);
    const float takes_alpha = float(tcc != 0);
    const vec3 modulated = c.rgb * sampled.rgb / 128.0;
    const vec3 highlighted = modulated + c.a;
    const vec3 rgb01 = mix(modulated, sampled.rgb, step(0.5, tfx_f));
    const vec3 chip_rgb = mix(rgb01, highlighted, step(1.5, tfx_f));
    const float modulate_alpha = floor(floor(c.a + 0.01) * floor(alpha + 0.05) / 128.0);
    const float decal_alpha = mix(c.a, alpha, takes_alpha);
    const float highlight_alpha = mix(c.a, c.a + alpha, takes_alpha);
    const float at_zero = float(tfx == 0);
    const float at_one = float(tfx == 1);
    const float at_two = float(tfx == 2);
    const float at_three = float(tfx == 3);
    const float chip_alpha = modulate_alpha * at_zero + decal_alpha * at_one
        + highlight_alpha * at_two + decal_alpha * at_three;

    /* Untextured: the vertex's colour and alpha as they are. */
    const float textured_weight = clamp(float(textured), 0.0, 1.0);
    vec3 colour = mix(c.rgb, chip_rgb, textured_weight);
    float out_alpha = mix(c.a, chip_alpha, textured_weight);

    /* COLCLAMP, then the fog mix. */
    colour = clamp(colour, 0.0, 255.0);
    out_alpha = clamp(out_alpha, 0.0, 255.0);
    colour = mix(colour, mix(fog_colour, colour, v_fog), clamp(float(fog_enable), 0.0, 1.0));

    /* The alpha test: the shader's only branch, ended by the discard. */
    const float fails = float(alpha_passes(out_alpha) != float(alpha_keep_failing != 0));
    const bool failed = clamp(float(alpha_test), 0.0, 1.0) * fails != 0.0;
    if (failed) {
        discard;
    }

    /* The weight the blend cannot apply, cut as the chip cuts it: a step/mix chain. */
    const float scale = float(source_scale);
    vec3 rgb_s = colour;
    rgb_s = mix(rgb_s, min(floor(colour * floor(out_alpha + 0.01) / 128.0 + 0.001), 255.0), step(0.5, scale));
    rgb_s = mix(rgb_s, min(floor(colour * source_fix + 0.001), 255.0), step(1.5, scale));
    rgb_s = mix(rgb_s, vec3(min(out_alpha / 128.0, 1.0) * 255.0), step(2.5, scale));
    rgb_s = mix(rgb_s, vec3(min(source_fix, 1.0) * 255.0), step(3.5, scale));
    const vec3 chip_weighted = max(colour * min(out_alpha, 128.0) / 128.0 - 0.498, 0.0);
    colour = mix(rgb_s, chip_weighted, step(4.5, scale));

    /* Alpha 0x80 is 1.0 for blending. */
    out_colour = vec4(colour / 255.0, out_alpha / 128.0);
}
