#version 410 core
/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * The 360 replay shader of the direct renderer (approach 2b, RENDERER-360.md): the chip's texture
 * function for the first states (modulate, decal, highlight), in the chip's units. Ints arrive as
 * floats and no helper has control flow: what the Xenos compiler takes.
 */
in vec4 v_colour;

/* The texture comes with the port's gl layer binding one; until then the probe draws untextured. */
#ifdef OPENRAC_TEXTURED
uniform sampler2D tex_T0;
#endif
uniform float textured; /* 0: no texture */
uniform float tcc;      /* 1: alpha from the texture */
uniform float tfx;      /* 0 modulate, 1 decal, 2 highlight, 3 highlight2 */
uniform float fog_enable;
uniform vec3 fog_colour; /* 0..255 */
uniform float alpha_test; /* 0 off */
uniform float alpha_ref;

out vec4 out_colour;

void main() {
#ifdef OPENRAC_TEXTURED
    vec4 t = textured != 0.0 ? texture(tex_T0, v_stq.xy / v_stq.z) * 255.0 : vec4(128.0);
#else
    vec4 t = vec4(128.0);
#endif
    vec4 c = v_colour;

    /* The chip's functions, in its units (0x80 = 1.0). */
    vec4 modulate = vec4(c.rgb * t.rgb / 128.0, tcc != 0.0 ? floor(c.a * t.a / 128.0) : c.a);
    vec4 decal = vec4(t.rgb, tcc != 0.0 ? t.a : c.a);
    vec4 highlight = vec4(c.rgb * t.rgb / 128.0 + c.a, tcc != 0.0 ? c.a + t.a : c.a);
    vec4 drawn = tfx == 0.0 ? modulate : tfx == 1.0 ? decal : highlight;

    /* COLCLAMP, then the fog mix, then the alpha test as a written alpha of 0. */
    drawn = clamp(drawn, 0.0, 255.0);
    drawn.rgb = fog_enable != 0.0 ? mix(fog_colour, drawn.rgb, 0.0) : drawn.rgb;
    drawn.a = alpha_test != 0.0 && !(drawn.a >= alpha_ref) ? 0.0 : drawn.a;
    /* Diagnostic: one channel, so a wrong source shows as a wrong gradient. */
    out_colour = vec4(v_colour.r / 255.0, 0.0, 0.0, 1.0);
}
