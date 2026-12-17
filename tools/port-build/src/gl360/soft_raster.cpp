// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software rasterizer (soft_raster.h): triangles filled with perspective-correct
// interpolation, the depth test, and the fragment stage the replay gives it - the direct
// shader's texture function, alpha test and fog, and GL's blend.

#include "soft_raster.h"

#include "soft_gl.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace openrac::soft {
namespace {

// The edge function of the half-plane from a to b: positive on one side of the line.
float edge(const Vertex& a, const Vertex& b, float x, float y) {
    return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
}

// The byte of a channel, clamped and rounded as the chip's rasteriser writes it.
std::uint32_t channel_of_byte(float value) {
    return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 255.0f));
}

// A channel of the chip's units as a byte, clamped and rounded (GL's conversion to 8 bits).
std::uint32_t byte_of(float value) {
    return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
}

// The greatest integer not above `value`, without a library call (on the 360 std::floor of a
// float is a call to floorf, one a pixel).
inline int floor_int(float value) {
    int whole = static_cast<int>(value);
    return static_cast<float>(whole) > value ? whole - 1 : whole;
}

// One channel of an 0xAARRGGBB pixel.
float pixel_channel(std::uint32_t pixel, unsigned shift) {
    return static_cast<float>((pixel >> shift) & 0xFFu);
}

// The texel at (x, y), the texture's coordinates wrapped or clamped as its state says.
std::uint32_t texel(const Texture& texture, int x, int y) {
    // Across: repeat unless clamped. In range is the usual case, and takes no division.
    if (texture.clamp_s) {
        x = std::clamp(x, 0, texture.width - 1);
    } else if (x < 0 || x >= texture.width) {
        x %= texture.width;
        if (x < 0) {
            x += texture.width;
        }
    }

    // Down: repeat unless clamped.
    if (texture.clamp_t) {
        y = std::clamp(y, 0, texture.height - 1);
    } else if (y < 0 || y >= texture.height) {
        y %= texture.height;
        if (y < 0) {
            y += texture.height;
        }
    }

    return texture.pixels[static_cast<std::ptrdiff_t>(y) * texture.width + x];
}

// Mixes two 0xAARRGGBB pixels, `weight` of `a`.
std::uint32_t mix_pixels(std::uint32_t a, std::uint32_t b, float weight) {
    std::uint32_t out = 0;

    for (unsigned shift = 0; shift < 32; shift += 8) {
        const float value =
            pixel_channel(a, shift) * weight + pixel_channel(b, shift) * (1.0f - weight);
        out |= static_cast<std::uint32_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f) << shift;
    }

    return out;
}

// Samples the texture at (u, v): nearest, or bilinear when it is linear.
std::uint32_t sample(const Texture& texture, float u, float v) {
    // A texture with no pixels samples nothing.
    if (!texture.valid()) {
        return 0;
    }

    const float fx = u * static_cast<float>(texture.width);
    const float fy = v * static_cast<float>(texture.height);

    // Nearest: the texel the coordinate is in.
    if (!texture.linear) {
        return texel(texture, floor_int(fx), floor_int(fy));
    }

    // Linear: the four texels around the coordinate's centre, weighted.
    const float px = fx - 0.5f;
    const float py = fy - 0.5f;
    const int x = floor_int(px);
    const int y = floor_int(py);
    const float tx = px - static_cast<float>(x);
    const float ty = py - static_cast<float>(y);
    const std::uint32_t top = mix_pixels(texel(texture, x, y), texel(texture, x + 1, y), 1.0f - tx);
    const std::uint32_t bottom =
        mix_pixels(texel(texture, x, y + 1), texel(texture, x + 1, y + 1), 1.0f - tx);

    return mix_pixels(top, bottom, 1.0f - ty);
}

// Whether `value` passes the GL depth test `func` against `stored`.
bool depth_passes(unsigned func, float value, float stored) {
    // The GL depth function enums (gl.h).
    switch (func) {
        case 0x0200:  // GL_NEVER
            return false;
        case 0x0201:  // GL_LESS
            return value < stored;
        case 0x0202:  // GL_EQUAL
            return value == stored;
        case 0x0203:  // GL_LEQUAL
            return value <= stored;
        case 0x0204:  // GL_GREATER
            return value > stored;
        case 0x0205:  // GL_NOTEQUAL
            return value != stored;
        case 0x0206:  // GL_GEQUAL
            return value >= stored;
        default:      // GL_ALWAYS
            return true;
    }
}

// The direct shader's alpha test: whether `value` passes the GL compare `compare`.
bool alpha_passes(int compare, float value, float reference) {
    switch (compare) {
        case 2:  // GL_LESS
            return value < reference;
        case 3:  // GL_LEQUAL
            return value <= reference;
        case 4:  // GL_EQUAL
            return value == reference;
        case 5:  // GL_GEQUAL
            return value >= reference;
        case 6:  // GL_GREATER
            return value > reference;
        case 7:  // GL_NOTEQUAL
            return value != reference;
        default:
            return true;
    }
}

// smoothstep, as GLSL computes it.
float smoothstep(float low, float high, float x) {
    const float t = std::clamp((x - low) / std::max(high - low, 1e-6f), 0.0f, 1.0f);

    return t * t * (3.0f - 2.0f * t);
}

// One GL blend factor of source `s`, destination `d`, source alpha `sa`, destination alpha `da`,
// constant colour `cr` and constant alpha `ca`, for a channel whose source is `s` and
// destination `d`.
float blend_factor(unsigned factor, float s, float d, float sa, float da, float cr, float ca) {
    switch (factor) {
        case 0:      // GL_ZERO
            return 0.0f;
        case 1:      // GL_ONE
            return 1.0f;
        case 0x0300:  // GL_SRC_COLOR
            return s;
        case 0x0301:  // GL_ONE_MINUS_SRC_COLOR
            return 1.0f - s;
        case 0x0302:  // GL_SRC_ALPHA
            return sa;
        case 0x0303:  // GL_ONE_MINUS_SRC_ALPHA
            return 1.0f - sa;
        case 0x0304:  // GL_DST_ALPHA
            return da;
        case 0x0305:  // GL_ONE_MINUS_DST_ALPHA
            return 1.0f - da;
        case 0x0306:  // GL_DST_COLOR
            return d;
        case 0x0307:  // GL_ONE_MINUS_DST_COLOR
            return 1.0f - d;
        case 0x8001:  // GL_CONSTANT_COLOR
            return cr;
        case 0x8002:  // GL_ONE_MINUS_CONSTANT_COLOR
            return 1.0f - cr;
        case 0x8003:  // GL_CONSTANT_ALPHA
            return ca;
        case 0x8004:  // GL_ONE_MINUS_CONSTANT_ALPHA
            return 1.0f - ca;
        default:
            return 1.0f;
    }
}

// One channel of a GL blend: the equation applied to the weighted source and destination.
float blend_channel(
    unsigned equation, float s, float d, float fs, float fd
) {
    switch (equation) {
        case 0x800A:  // GL_FUNC_SUBTRACT
            return s * fs - d * fd;
        case 0x800B:  // GL_FUNC_REVERSE_SUBTRACT
            return d * fd - s * fs;
        default:  // GL_FUNC_ADD
            return s * fs + d * fd;
    }
}

}  // namespace

void clear(Target target, std::uint32_t argb) {
    if (!target.valid()) {
        return;
    }

    for (int y = 0; y < target.height; ++y) {
        std::fill_n(target.pixels + static_cast<std::ptrdiff_t>(y) * target.pitch_pixels, target.width, argb);
    }
}

void clear_depth(DepthBuffer depth) {
    if (!depth.valid()) {
        return;
    }

    std::fill_n(depth.depth, static_cast<std::size_t>(depth.width) * depth.height, 1.0f);
}

void triangle(Target target, DepthBuffer depth, const Vertex (&v)[3], const DrawState& state) {
    if (!target.valid() || !depth.valid()) {
        return;
    }

    // The signed area, twice: its sign says which winding this is (the chip draws both).
    const float area = edge(v[0], v[1], v[2].x, v[2].y);

    // A degenerate triangle covers no pixel.
    if (area == 0.0f) {
        return;
    }

    // The box the triangle covers, cut to the target.
    const float min_x = std::min({v[0].x, v[1].x, v[2].x});
    const float max_x = std::max({v[0].x, v[1].x, v[2].x});
    const float min_y = std::min({v[0].y, v[1].y, v[2].y});
    const float max_y = std::max({v[0].y, v[1].y, v[2].y});
    const int x0 = std::max(0, static_cast<int>(std::floor(min_x)));
    const int x1 = std::min(target.width - 1, static_cast<int>(std::ceil(max_x)));
    const int y0 = std::max(0, static_cast<int>(std::floor(min_y)));
    const int y1 = std::min(target.height - 1, static_cast<int>(std::ceil(max_y)));

    // Outside the target: no pixel.
    if (x1 < x0 || y1 < y0) {
        return;
    }

    // The common full-screen fade or fill: no texture, the same colour at every corner, no fog,
    // no perspective, GL's usual alpha blend or none. Its fragment is one colour, worked out once,
    // and each pixel is a depth test and a byte blend.
    const bool constant =
        v[0].r == v[1].r && v[0].r == v[2].r && v[0].g == v[1].g && v[0].g == v[2].g
        && v[0].b == v[1].b && v[0].b == v[2].b && v[0].a == v[1].a && v[0].a == v[2].a;
    const bool standard_blend = state.blend_src == 0x0302 && state.blend_dst == 0x0303
        && state.blend_equation == 0x8006;
    if (state.gl_state && !state.textured && constant && !state.fog && v[0].w == 1.0f
        && v[1].w == 1.0f && v[2].w == 1.0f && state.alpha_test_compare == 0
        && state.source_scale == 0 && (!state.blend || standard_blend)) {
        // The fragment's colour, as bytes: the chip's units clamped to 0..255.
        const auto byte = [](float value) {
            return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 255.0f));
        };
        const std::uint32_t fragment_r = byte(v[0].r);
        const std::uint32_t fragment_g = byte(v[0].g);
        const std::uint32_t fragment_b = byte(v[0].b);
        const std::uint32_t fragment_a = byte(v[0].a);
        // The blend's source weight, a byte: alpha over 128, held at 1.
        const std::uint32_t weight =
            std::min<std::uint32_t>(static_cast<std::uint32_t>(fragment_a * 255u / 128u), 255u);
        const std::uint32_t inverse = 255u - weight;
        const bool blended = state.blend;
        const bool depth_tested = state.depth_test;
        const bool depth_written = state.depth_mask;
        const unsigned depth_func = state.depth_func;
        const std::uint32_t mask_word = (state.colour_mask[3] ? 0xFF000000u : 0u)
            | (state.colour_mask[0] ? 0x00FF0000u : 0u)
            | (state.colour_mask[1] ? 0x0000FF00u : 0u)
            | (state.colour_mask[2] ? 0x000000FFu : 0u);
        const std::uint32_t opaque_word =
            fragment_a << 24 | fragment_r << 16 | fragment_g << 8 | fragment_b;
        const float sign_fast = area < 0.0f ? -1.0f : 1.0f;
        const float scale_fast = 1.0f / std::abs(area);
        const float step0_x = (v[2].y - v[1].y) * sign_fast;
        const float step1_x = (v[0].y - v[2].y) * sign_fast;
        const float step2_x = (v[1].y - v[0].y) * sign_fast;
        const float step0_y = (v[1].x - v[2].x) * sign_fast;
        const float step1_y = (v[2].x - v[0].x) * sign_fast;
        const float step2_y = (v[0].x - v[1].x) * sign_fast;
        const float px = static_cast<float>(x0) + 0.5f;
        const float py = static_cast<float>(y0) + 0.5f;
        float row0 = edge(v[1], v[2], px, py) * sign_fast;
        float row1 = edge(v[2], v[0], px, py) * sign_fast;
        float row2 = edge(v[0], v[1], px, py) * sign_fast;

        // One channel of the blend, a byte at a time: (source * weight + target * inverse) / 255,
        // with the division by 255 as the multiply and shift GL's rounding gives.
        const auto mix = [weight, inverse](std::uint32_t source, std::uint32_t target) {
            const std::uint32_t sum = source * weight + target * inverse + 128u;
            return (sum + (sum >> 8)) >> 8;
        };

        for (int y = y0; y <= y1; ++y) {
            float e0 = row0;
            float e1 = row1;
            float e2 = row2;
            std::uint32_t* const pixel_row =
                target.pixels + static_cast<std::ptrdiff_t>(y) * target.pitch_pixels;
            float* const depth_row = depth.depth + static_cast<std::ptrdiff_t>(y) * depth.width;

            for (int x = x0; x <= x1; ++x) {
                if (e0 >= 0.0f && e1 >= 0.0f && e2 >= 0.0f) {
                    g_raster_fragments += 1.0;
                    const float z = (e0 * scale_fast) * v[0].z + (e1 * scale_fast) * v[1].z
                        + (e2 * scale_fast) * v[2].z;
                    if (!depth_tested || depth_passes(depth_func, z, depth_row[x])) {
                        std::uint32_t& pixel = pixel_row[x];
                        std::uint32_t drawn = opaque_word;
                        if (blended) {
                            drawn = mix(fragment_a, pixel >> 24) << 24
                                | mix(fragment_r, (pixel >> 16) & 0xFFu) << 16
                                | mix(fragment_g, (pixel >> 8) & 0xFFu) << 8
                                | mix(fragment_b, pixel & 0xFFu);
                        }

                        pixel = (pixel & ~mask_word) | (drawn & mask_word);
                        if (depth_written) {
                            depth_row[x] = z;
                        }
                    }
                }
                e0 += step0_x;
                e1 += step1_x;
                e2 += step2_x;
            }

            row0 += step0_y;
            row1 += step1_y;
            row2 += step2_y;
        }

        return;
    }

    // The edge functions, made positive inside by the area's sign, stepped a pixel at a time:
    // edge(a, b, x + 1, y) - edge(a, b, x, y) is b.y - a.y, and the next row -b.x + a.x.
    const float sign = area < 0.0f ? -1.0f : 1.0f;
    const float px = static_cast<float>(x0) + 0.5f;
    const float py = static_cast<float>(y0) + 0.5f;
    float row0 = edge(v[1], v[2], px, py) * sign;
    float row1 = edge(v[2], v[0], px, py) * sign;
    float row2 = edge(v[0], v[1], px, py) * sign;
    const float step0_x = (v[2].y - v[1].y) * sign;
    const float step1_x = (v[0].y - v[2].y) * sign;
    const float step2_x = (v[1].y - v[0].y) * sign;
    const float step0_y = (v[1].x - v[2].x) * sign;
    const float step1_y = (v[2].x - v[0].x) * sign;
    const float step2_y = (v[0].x - v[1].x) * sign;
    const float scale = 1.0f / std::abs(area);

    // What the whole triangle shares: read once, not a pixel.
    const bool gl = state.gl_state;
    const bool textured = state.textured && state.texture.valid();
    const bool field = textured && state.field.valid();
    const bool fogged = state.fog;
    const bool perspective =
        v[0].w != 1.0f || v[1].w != 1.0f || v[2].w != 1.0f;
    const bool divide_q = v[0].q != 1.0f || v[1].q != 1.0f || v[2].q != 1.0f;
    // What is the same at every corner needs no interpolation.
    const bool same_rgba =
        v[0].r == v[1].r && v[0].r == v[2].r && v[0].g == v[1].g && v[0].g == v[2].g
        && v[0].b == v[1].b && v[0].b == v[2].b && v[0].a == v[1].a && v[0].a == v[2].a;
    const bool same_st = v[0].u == v[1].u && v[0].u == v[2].u && v[0].v == v[1].v
        && v[0].v == v[2].v;
    const bool same_fog = v[0].fog == v[1].fog && v[0].fog == v[2].fog;
    const float w0v = v[0].w;
    const float w1v = v[1].w;
    const float w2v = v[2].w;
    const float z0 = v[0].z;
    const float z1 = v[1].z;
    const float z2 = v[2].z;

    // Each row of the target, then each pixel's centre.
    for (int y = y0; y <= y1; ++y) {
        float e0 = row0;
        float e1 = row1;
        float e2 = row2;
        std::uint32_t* const pixel_row = target.pixels + static_cast<std::ptrdiff_t>(y) * target.pitch_pixels;
        float* const depth_row = depth.depth + static_cast<std::ptrdiff_t>(y) * depth.width;

        for (int x = x0; x <= x1; ++x) {
            // A pixel with no weight negative is inside.
            if (e0 >= 0.0f && e1 >= 0.0f && e2 >= 0.0f) {
                g_raster_fragments += 1.0;
                const float w0 = e0 * scale;
                const float w1 = e1 * scale;
                const float w2 = e2 * scale;

                const float z = w0 * z0 + w1 * z1 + w2 * z2;

                // The chip's test (first pass: a smaller z is nearer, equal keeps the first) or
                // GL's.
                const bool tested = gl ? (!state.depth_test || depth_passes(state.depth_func, z, depth_row[x]))
                                       : z < depth_row[x];
                if (tested) {
                    // Perspective-correct: the weights over 1/w, then divided by their sum.
                    float k0 = w0;
                    float k1 = w1;
                    float k2 = w2;
                    if (perspective) {
                        const float inv_w = w0 / w0v + w1 / w1v + w2 / w2v;
                        const float inv = inv_w != 0.0f ? 1.0f / inv_w : 0.0f;
                        k0 = w0 / w0v * inv;
                        k1 = w1 / w1v * inv;
                        k2 = w2 / w2v * inv;
                    }

                    float r = same_rgba ? v[0].r : k0 * v[0].r + k1 * v[1].r + k2 * v[2].r;
                    float g = same_rgba ? v[0].g : k0 * v[0].g + k1 * v[1].g + k2 * v[2].g;
                    float b = same_rgba ? v[0].b : k0 * v[0].b + k1 * v[1].b + k2 * v[2].b;
                    float a = same_rgba ? v[0].a : k0 * v[0].a + k1 * v[1].a + k2 * v[2].a;

                    // The texture coordinates and their divisor, only when a texture is read;
                    // the fog term, only when fog is applied.
                    const float s = textured && !same_st ? k0 * v[0].u + k1 * v[1].u + k2 * v[2].u
                                                         : v[0].u;
                    const float t = textured && !same_st ? k0 * v[0].v + k1 * v[1].v + k2 * v[2].v
                                                         : v[0].v;
                    const float q = divide_q ? k0 * v[0].q + k1 * v[1].q + k2 * v[2].q : 1.0f;
                    const float fog = fogged && !same_fog
                        ? k0 * v[0].fog + k1 * v[1].fog + k2 * v[2].fog
                        : v[0].fog;

                    // The chip's texture function: modulate, 0x80 a unit (the first pass).
                    bool drawn = true;
                    if (!gl) {
                        if (textured) {
                            const std::uint32_t texel_word = sample(state.texture, s, t);
                            r = r * pixel_channel(texel_word, 16) / 128.0f;
                            g = g * pixel_channel(texel_word, 8) / 128.0f;
                            b = b * pixel_channel(texel_word, 0) / 128.0f;
                            a = a * pixel_channel(texel_word, 24) / 128.0f;
                        }

                        // The alpha test: a pixel failing it writes nothing.
                        if (state.alpha_test != 0.0f && !(a >= state.alpha_test)) {
                            drawn = false;
                        }
                    } else {
                        // The direct shader's fragment stage, in the chip's units.
                        if (textured) {
                            const float divisor = divide_q && q != 0.0f ? q : 1.0f;
                            const float u = s / divisor;
                            const float vv = t / divisor;
                            const std::uint32_t texel_word = sample(state.texture, u, vv);
                            float tr = pixel_channel(texel_word, 16);
                            float tg = pixel_channel(texel_word, 8);
                            float tb = pixel_channel(texel_word, 0);
                            float ta = pixel_channel(texel_word, 24);

                            // A distance field: the glyph's edge from it, about a pixel wide.
                            if (state.distance_field != 0 && field) {
                                const std::uint32_t f = sample(state.field, u, vv);
                                const float fa = pixel_channel(f, 24) / 255.0f;
                                const float fr = pixel_channel(f, 16) / 255.0f;
                                const float w = 0.02f;
                                ta = smoothstep(0.5f - w, 0.5f + w, fa) * fr * 128.0f;
                            } else {
                                ta *= state.tex_alpha_scale;
                            }

                            // A pack's soft font over the 2D layer: the edge made crisp.
                            if (state.sharpen_alpha != 0) {
                                const float an = ta / 128.0f;
                                const float w = state.sharpen_alpha == 2 ? 0.03f : 0.1f;
                                const float edge = state.sharpen_alpha == 2 ? 0.44f : 0.5f;
                                ta = smoothstep(edge - w, edge + w, an) * 128.0f;
                            }

                            switch (state.combine) {
                                case TextureFunction::Modulate:
                                    r = r * tr / 128.0f;
                                    g = g * tg / 128.0f;
                                    b = b * tb / 128.0f;
                                    a = state.tcc ? static_cast<float>(static_cast<int>(a + 0.01f)) * static_cast<float>(static_cast<int>(ta + 0.05f)) / 128.0f : a;
                                    break;
                                case TextureFunction::Decal:
                                    r = tr;
                                    g = tg;
                                    b = tb;
                                    a = state.tcc ? ta : a;
                                    break;
                                case TextureFunction::Highlight:
                                    r = r * tr / 128.0f + a;
                                    g = g * tg / 128.0f + a;
                                    b = b * tb / 128.0f + a;
                                    a = state.tcc ? a + ta : a;
                                    break;
                                case TextureFunction::Highlight2:
                                    r = r * tr / 128.0f + a;
                                    g = g * tg / 128.0f + a;
                                    b = b * tb / 128.0f + a;
                                    a = state.tcc ? ta : a;
                                    break;
                            }
                        }

                        // COLCLAMP.
                        r = std::clamp(r, 0.0f, 255.0f);
                        g = std::clamp(g, 0.0f, 255.0f);
                        b = std::clamp(b, 0.0f, 255.0f);
                        a = std::clamp(a, 0.0f, 255.0f);

                        // Fog mixes toward the fog colour.
                        if (fogged) {
                            r = state.fog_colour[0] + (r - state.fog_colour[0]) * fog;
                            g = state.fog_colour[1] + (g - state.fog_colour[1]) * fog;
                            b = state.fog_colour[2] + (b - state.fog_colour[2]) * fog;
                        }

                        // The alpha test: a pixel failing it is discarded.
                        if (state.alpha_test_compare != 0) {
                            const float value = static_cast<float>(static_cast<int>(a + 0.5f));
                            const bool passes = alpha_passes(state.alpha_test_compare, value, state.alpha_ref);
                            if (passes == state.alpha_keep_failing) {
                                drawn = false;
                            }
                        }

                        // The blend's weight of the source, applied by the shader.
                        if (drawn) {
                            switch (state.source_scale) {
                                case 1:
                                    r = std::min(std::floor(r * std::floor(a + 0.01f) / 128.0f + 0.001f), 255.0f);
                                    g = std::min(std::floor(g * std::floor(a + 0.01f) / 128.0f + 0.001f), 255.0f);
                                    b = std::min(std::floor(b * std::floor(a + 0.01f) / 128.0f + 0.001f), 255.0f);
                                    break;
                                case 2:
                                    r = std::min(std::floor(r * state.source_fix + 0.001f), 255.0f);
                                    g = std::min(std::floor(g * state.source_fix + 0.001f), 255.0f);
                                    b = std::min(std::floor(b * state.source_fix + 0.001f), 255.0f);
                                    break;
                                case 3: {
                                    const float weight = std::min(a / 128.0f, 1.0f) * 255.0f;
                                    r = weight;
                                    g = weight;
                                    b = weight;
                                    break;
                                }
                                case 4: {
                                    const float weight = std::min(state.source_fix, 1.0f) * 255.0f;
                                    r = weight;
                                    g = weight;
                                    b = weight;
                                    break;
                                }
                                case 5:
                                    r = std::max(r * std::min(a, 128.0f) / 128.0f - 0.498f, 0.0f);
                                    g = std::max(g * std::min(a, 128.0f) / 128.0f - 0.498f, 0.0f);
                                    b = std::max(b * std::min(a, 128.0f) / 128.0f - 0.498f, 0.0f);
                                    break;
                                default:
                                    break;
                            }
                        }
                    }

                    // A pixel the alpha test failed writes nothing.
                    if (drawn) {
                        std::uint32_t& pixel = pixel_row[x];

                        if (!gl) {
                            // The first pass's blend: source alpha over the target.
                            const std::uint32_t source = static_cast<std::uint32_t>(channel_of_byte(a)) << 24
                                | static_cast<std::uint32_t>(channel_of_byte(r)) << 16
                                | static_cast<std::uint32_t>(channel_of_byte(g)) << 8
                                | channel_of_byte(b);
                            if (state.blend) {
                                const std::uint32_t alpha = channel_of_byte(a);
                                const auto mix = [alpha](std::uint32_t src, std::uint32_t dst, unsigned shift) {
                                    const std::uint32_t sp = (src >> shift) & 0xFFu;
                                    const std::uint32_t dp = (dst >> shift) & 0xFFu;
                                    return std::min((sp * alpha + dp * (255u - alpha)) / 255u, 255u);
                                };
                                pixel = mix(source, pixel, 24) << 24 | mix(source, pixel, 16) << 16
                                    | mix(source, pixel, 8) << 8 | mix(source, pixel, 0);
                            } else {
                                pixel = source;
                            }

                            // The first pass writes depth when it survives.
                            depth_row[x] = z;
                        } else {
                            // GL's fragment output, in bytes: the shader's colour is 0..255, its
                            // alpha 0..1 of 0x80.
                            std::uint32_t& pixel = pixel_row[x];
                            const std::uint32_t fragment_alpha = std::min<std::uint32_t>(
                                static_cast<std::uint32_t>(a * (255.0f / 128.0f) + 0.5f), 255u
                            );
                            std::uint32_t red = 0;
                            std::uint32_t green = 0;
                            std::uint32_t blue = 0;
                            std::uint32_t alpha = 0;

                            // The usual alpha blend in bytes, the same integer mix as the fast
                            // path; every other blend stays in floats.
                            if (state.blend && state.blend_src == 0x0302 && state.blend_dst == 0x0303
                                && state.blend_equation == 0x8006) {
                                const std::uint32_t inverse = 255u - fragment_alpha;
                                const auto mix = [&](std::uint32_t source, std::uint32_t target) {
                                    const std::uint32_t sum =
                                        source * fragment_alpha + target * inverse + 128u;
                                    return (sum + (sum >> 8)) >> 8;
                                };
                                red = mix(byte_of(r), (pixel >> 16) & 0xFFu);
                                green = mix(byte_of(g), (pixel >> 8) & 0xFFu);
                                blue = mix(byte_of(b), pixel & 0xFFu);
                                alpha = mix(fragment_alpha, pixel >> 24);
                            } else if (state.blend) {
                                const float sr = std::clamp(r / 255.0f, 0.0f, 1.0f);
                                const float sg = std::clamp(g / 255.0f, 0.0f, 1.0f);
                                const float sb = std::clamp(b / 255.0f, 0.0f, 1.0f);
                                const float sa = std::min(a / 128.0f, 1.0f);
                                float dr = static_cast<float>((pixel >> 16) & 0xFFu) / 255.0f;
                                float dg = static_cast<float>((pixel >> 8) & 0xFFu) / 255.0f;
                                float db = static_cast<float>(pixel & 0xFFu) / 255.0f;
                                float da = static_cast<float>(pixel >> 24) / 255.0f;
                                const float cr = state.blend_colour[0];
                                const float cg = state.blend_colour[1];
                                const float cb = state.blend_colour[2];
                                const float ca = state.blend_colour[3];
                                const float fsr = blend_factor(state.blend_src, sr, dr, sa, da, cr, ca);
                                const float fsg = blend_factor(state.blend_src, sg, dg, sa, da, cg, ca);
                                const float fsb = blend_factor(state.blend_src, sb, db, sa, da, cb, ca);
                                const float fdr = blend_factor(state.blend_dst, sr, dr, sa, da, cr, ca);
                                const float fdg = blend_factor(state.blend_dst, sg, dg, sa, da, cg, ca);
                                const float fdb = blend_factor(state.blend_dst, sb, db, sa, da, cb, ca);
                                const float fsa = blend_factor(state.blend_src_alpha, sr, dr, sa, da, cr, ca);
                                const float fda = blend_factor(state.blend_dst_alpha, sr, dr, sa, da, cr, ca);
                                dr = blend_channel(state.blend_equation, sr, dr, fsr, fdr);
                                dg = blend_channel(state.blend_equation, sg, dg, fsg, fdg);
                                db = blend_channel(state.blend_equation, sb, db, fsb, fdb);
                                da = blend_channel(state.blend_equation, sa, da, fsa, fda);
                                const auto to_byte = [](float value) {
                                    return static_cast<std::uint32_t>(
                                        std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f
                                    );
                                };
                                red = to_byte(dr);
                                green = to_byte(dg);
                                blue = to_byte(db);
                                alpha = to_byte(da);
                            } else {
                                red = byte_of(r);
                                green = byte_of(g);
                                blue = byte_of(b);
                                alpha = fragment_alpha;
                            }

                            const bool* const mask = state.colour_mask;
                            pixel = (mask[3] ? alpha : pixel >> 24) << 24
                                | (mask[0] ? red : (pixel >> 16) & 0xFFu) << 16
                                | (mask[1] ? green : (pixel >> 8) & 0xFFu) << 8
                                | (mask[2] ? blue : pixel & 0xFFu);

                            // GL writes depth only when the test is on and the mask allows it.
                            if (state.depth_mask) {
                                depth_row[x] = z;
                            }
                        }
                    }
                }
            }

            e0 += step0_x;
            e1 += step1_x;
            e2 += step2_x;
        }

        row0 += step0_y;
        row1 += step1_y;
        row2 += step2_y;
    }
}

}  // namespace openrac::soft
