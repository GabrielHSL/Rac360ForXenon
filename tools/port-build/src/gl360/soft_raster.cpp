// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software rasterizer (soft_raster.h): triangles filled with perspective-correct
// interpolation, the depth test, and the fragment stage the replay gives it - the direct
// shader's texture function, alpha test and fog, and GL's blend.

#include "soft_raster.h"

#include "soft_gl.h"
#include "soft_vmx.h"

#include <algorithm>
#include <array>
#include <cmath>

// The vector kernels compute the same float expressions as the scalar ones, in the same order:
// no fused multiply-add may round them differently.
#pragma GCC optimize("-ffp-contract=off")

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

// Whether the stencil test `func` passes, `reference` against `stored` (both already masked).
bool stencil_passes(unsigned func, unsigned reference, unsigned stored) {
    // The GL stencil function enums (gl.h).
    switch (func) {
        case 0x0200:  // GL_NEVER
            return false;
        case 0x0201:  // GL_LESS
            return reference < stored;
        case 0x0202:  // GL_EQUAL
            return reference == stored;
        case 0x0203:  // GL_LEQUAL
            return reference <= stored;
        case 0x0204:  // GL_GREATER
            return reference > stored;
        case 0x0205:  // GL_NOTEQUAL
            return reference != stored;
        case 0x0206:  // GL_GEQUAL
            return reference >= stored;
        default:      // GL_ALWAYS
            return true;
    }
}

// The stencil value GL's operation `op` makes of `value` (the reference for GL_REPLACE).
unsigned stencil_result(unsigned op, unsigned value, unsigned reference) {
    // The GL stencil operation enums (gl.h).
    switch (op) {
        case 0x0000:  // GL_ZERO
            return 0;
        case 0x1E01:  // GL_REPLACE
            return reference;
        case 0x1E02:  // GL_INCR
            return std::min(value + 1, 255u);
        case 0x1E03:  // GL_DECR
            return value > 0 ? value - 1 : 0;
        case 0x150A:  // GL_INVERT
            return (~value) & 0xFFu;
        case 0x8507:  // GL_INCR_WRAP
            return (value + 1) & 0xFFu;
        case 0x8508:  // GL_DECR_WRAP
            return (value - 1) & 0xFFu;
        default:  // GL_KEEP
            return value;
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

// Why a draw stayed on the general path instead of a fast one: the first condition that fails
// (soft_gl.h's kRasterReasonCount). 0: a fast path draws it.
int kernel_reason(const DrawState& state, const Vertex (&v)[3], bool texture_valid) {
    if (!state.gl_state) {
        return 8;
    }

    // GL's blend is the standard one or the premultiplied one (source + target x (1 - alpha)).
    if (state.blend && !(state.blend_src == 0x0302 && state.blend_dst == 0x0303
                         && state.blend_equation == 0x8006)
        && !(state.blend_src == 0x1 && state.blend_dst == 0x303
             && state.blend_equation == 0x8006)) {
        if (g_raster_blend_seen[3] == 0) {
            g_raster_blend_seen[0] = state.blend_src;
            g_raster_blend_seen[1] = state.blend_dst;
            g_raster_blend_seen[2] = state.blend_equation;
            g_raster_blend_seen[3] = 1;
        }
        return 1;
    }

    // The stencil test and its operations are the general path's alone.
    if (state.stencil_test) {
        return 12;
    }

    // The kernel covers the untextured draws (any colour, fog, alpha test, source scale).
    if (!state.textured) {
        if (v[0].w != 1.0f || v[1].w != 1.0f || v[2].w != 1.0f) {
            return 11;
        }
        return 0;
    }

    if (!texture_valid) {
        return 8;
    }
    if (state.combine != TextureFunction::Modulate || state.distance_field != 0
        || state.sharpen_alpha != 0) {
        return 6;
    }
    if (v[0].w != 1.0f || v[1].w != 1.0f || v[2].w != 1.0f || v[0].q != 1.0f || v[1].q != 1.0f
        || v[2].q != 1.0f) {
        return 7;
    }
    return 0;
}

// Adds a triangle's fragments to its reason's count when it is done.
struct ReasonCount {
    double before;
    int reason;

    ~ReasonCount() { g_raster_reason_fragments[reason] += g_raster_fragments - before; }
};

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

void triangle(
    Target target, DepthBuffer depth, const Vertex (&v)[3], const DrawState& state,
    StencilBuffer stencil, bool front_facing
) {
    if (!target.valid() || !depth.valid()) {
        return;
    }

    // The signed area, twice: its sign says which winding this is (the chip draws both).
    const float area = edge(v[0], v[1], v[2].x, v[2].y);

    // A degenerate triangle covers no pixel.
    if (area == 0.0f) {
        return;
    }

    // Why this draw's fragments stay on the general path, counted for the log.
    const ReasonCount reason_count{
        g_raster_fragments, kernel_reason(state, v, state.textured && state.texture.valid())
    };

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
    // and each pixel is a depth test and a byte blend. The scalar and the vector kernels walk the
    // pixels in groups of four with the same lane values (base + i*step, the base stepped by
    // 4*step), so their outputs compare bit for bit (soft_vmx.h).
    const bool constant =
        v[0].r == v[1].r && v[0].r == v[2].r && v[0].g == v[1].g && v[0].g == v[2].g
        && v[0].b == v[1].b && v[0].b == v[2].b && v[0].a == v[1].a && v[0].a == v[2].a;
    const bool standard_blend = state.blend_src == 0x0302 && state.blend_dst == 0x0303
        && state.blend_equation == 0x8006;
    // GL_ONE, GL_ONE_MINUS_SRC_ALPHA: the alpha-premultiplied source over the target.
    const bool premultiplied_blend = state.blend_src == 0x1 && state.blend_dst == 0x303
        && state.blend_equation == 0x8006;
    if (state.gl_state && !state.textured && constant && !state.fog && v[0].w == 1.0f
        && v[1].w == 1.0f && v[2].w == 1.0f && state.alpha_test_compare == 0
        && state.source_scale == 0 && !state.stencil_test
        && (!state.blend || standard_blend || premultiplied_blend)) {
        // The fragment's colour, as bytes: the chip's units clamped to 0..255.
        const auto byte = [](float value) {
            return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 255.0f));
        };
        const std::uint32_t fragment_r = byte(v[0].r);
        const std::uint32_t fragment_g = byte(v[0].g);
        const std::uint32_t fragment_b = byte(v[0].b);
        const std::uint32_t fragment_a = byte(v[0].a);
        // The blend's source weight, a byte: alpha over 128, held at 1 (the usual blend); the
        // premultiplied one takes the source whole and fades the target by 1 - alpha.
        const std::uint32_t weight = premultiplied_blend
            ? 255u
            : std::min<std::uint32_t>(static_cast<std::uint32_t>(fragment_a * 255u / 128u), 255u);
        const std::uint32_t inverse = premultiplied_blend ? 255u - fragment_a : 255u - weight;
        const bool blended = state.blend && weight != 255u;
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

        // The four lanes of a group: base + i*step, with i*step as the scalar chain builds it.
        const float offs0[4] = {0.0f, step0_x, step0_x + step0_x, (step0_x + step0_x) + step0_x};
        const float offs1[4] = {0.0f, step1_x, step1_x + step1_x, (step1_x + step1_x) + step1_x};
        const float offs2[4] = {0.0f, step2_x, step2_x + step2_x, (step2_x + step2_x) + step2_x};
        const float inc0 = step0_x + step0_x + (step0_x + step0_x);
        const float inc1 = step1_x + step1_x + (step1_x + step1_x);
        const float inc2 = step2_x + step2_x + (step2_x + step2_x);

        // One pixel, as the first pass drew it (the scalar tail and the mixed groups).
        const auto shade = [&](std::uint32_t* pixel_row, float* depth_row, int x, float z) {
            if (depth_tested && !depth_passes(depth_func, z, depth_row[x])) {
                return;
            }
            std::uint32_t& pixel = pixel_row[x];
            std::uint32_t drawn = opaque_word;
            if (blended) {
                // The 16-bit lane wrap of the vector kernel, kept here too so both paths
                // agree to the last bit (the usual blend's sum never wraps).
                const auto mix = [this_weight = weight, this_inverse = inverse](
                                     std::uint32_t source, std::uint32_t target) {
                    const std::uint32_t sum =
                        (source * this_weight + target * this_inverse + 128u) & 0xFFFFu;
                    return ((sum + (sum >> 8)) >> 8) & 0xFFu;
                };
                drawn = mix(fragment_a, pixel >> 24) << 24
                    | mix(fragment_r, (pixel >> 16) & 0xFFu) << 16
                    | mix(fragment_g, (pixel >> 8) & 0xFFu) << 8
                    | mix(fragment_b, pixel & 0xFFu);
            }
            pixel = (pixel & ~mask_word) | (drawn & mask_word);
            if (depth_written) {
                depth_row[x] = z;
            }
        };

        // The vector kernel's constants.
        using namespace vmx;
        const V4f scale_v = splat4f(scale_fast);
        const V4f z0_v = splat4f(v[0].z);
        const V4f z1_v = splat4f(v[1].z);
        const V4f z2_v = splat4f(v[2].z);
        const V4f zero_f = splat4f(0.0f);
        const V4f offsets0_v = {offs0[0], offs0[1], offs0[2], offs0[3]};
        const V4f offsets1_v = {offs1[0], offs1[1], offs1[2], offs1[3]};
        const V4f offsets2_v = {offs2[0], offs2[1], offs2[2], offs2[3]};
        const V4i all_v = splat4i(-1);
        const V4i one_v = splat4i(1);
        const V4u mask_v = splat4u(mask_word);
        const V4u source_v = {opaque_word, opaque_word, opaque_word, opaque_word};
        const V8u16 weight_v = splat8u16(static_cast<unsigned short>(weight));
        const V8u16 inverse_v = splat8u16(static_cast<unsigned short>(inverse));
        const V8u16 round_v = splat8u16(128);
        const V16u8 zero_bytes = reinterpret_cast<V16u8>(splat4u(0));
        const V8u16 source_lo = mergeh(zero_bytes, reinterpret_cast<V16u8>(source_v));
        const V8u16 source_hi = mergel(zero_bytes, reinterpret_cast<V16u8>(source_v));
        V4i fragments_v = splat4i(0);

        // The blend of four pixels, a byte at a time: (source*weight + target*inverse + 128),
        // then (sum + sum>>8) >> 8. The sum's 17th bit can overflow a 16-bit lane and is dropped;
        // the byte read is bits 8..15, which the overflow never touches (sum < 2^17).
        const auto blend4 = [&](V4u target) {
            const V16u8 dst = reinterpret_cast<V16u8>(target);
            const auto half = [&](V8u16 d, V8u16 s) {
                const V8u16 sum = mladd16(s, weight_v, mladd16(d, inverse_v, round_v));
                return sr16(add16(sum, sr16(sum, 8)), 8);
            };
            return reinterpret_cast<V4u>(pack(
                half(mergeh(zero_bytes, dst), source_lo), half(mergel(zero_bytes, dst), source_hi)
            ));
        };

        for (int y = y0; y <= y1; ++y) {
            float e0 = row0;
            float e1 = row1;
            float e2 = row2;
            std::uint32_t* const pixel_row =
                target.pixels + static_cast<std::ptrdiff_t>(y) * target.pitch_pixels;
            float* const depth_row = depth.depth + static_cast<std::ptrdiff_t>(y) * depth.width;

            int x = x0;
            if (use_vmx()) {
                const int limit = std::min(x1, std::min(target.width, depth.width) - 4);
                for (; x + 3 <= limit; x += 4) {
                    const V4f l0 = add(splat4f(e0), offsets0_v);
                    const V4f l1 = add(splat4f(e1), offsets1_v);
                    const V4f l2 = add(splat4f(e2), offsets2_v);
                    const V4i inside = and4(
                        and4(not4(cmpgt(zero_f, l0)), not4(cmpgt(zero_f, l1))),
                        not4(cmpgt(zero_f, l2))
                    );
                    fragments_v = add4i(fragments_v, and4(inside, one_v));

                    // The depth, as the scalar expression computes it, in the same order.
                    const V4f z = add(
                        add(
                            mul(mul(l0, scale_v), z0_v), mul(mul(l1, scale_v), z1_v)
                        ),
                        mul(mul(l2, scale_v), z2_v)
                    );

                    V4i pass = all_v;
                    if (depth_tested) {
                        const V4f stored = load4f(depth_row + x);
                        switch (depth_func) {
                            case 0x0200:  // GL_NEVER
                                pass = not4(all_v);
                                break;
                            case 0x0201:  // GL_LESS
                                pass = cmpgt(stored, z);
                                break;
                            case 0x0202:  // GL_EQUAL
                                pass = cmpeq(z, stored);
                                break;
                            case 0x0203:  // GL_LEQUAL
                                pass = not4(cmpgt(z, stored));
                                break;
                            case 0x0204:  // GL_GREATER
                                pass = cmpgt(z, stored);
                                break;
                            case 0x0205:  // GL_NOTEQUAL
                                pass = not4(cmpeq(z, stored));
                                break;
                            case 0x0206:  // GL_GEQUAL
                                pass = not4(cmpgt(stored, z));
                                break;
                            default:  // GL_ALWAYS
                                break;
                        }
                    }

                    const V4i keep = and4(inside, pass);
                    if (!any4(keep)) {
                        e0 += inc0;
                        e1 += inc1;
                        e2 += inc2;
                        continue;
                    }

                    if (!all4(keep)) {
                        // A group on an edge: the kept lanes, one at a time.
                        for (int lane = 0; lane < 4; ++lane) {
                            if (extract_i(keep, lane) != 0) {
                                shade(pixel_row, depth_row, x + lane, extract_f(z, lane));
                            }
                        }
                        e0 += inc0;
                        e1 += inc1;
                        e2 += inc2;
                        continue;
                    }

                    const V4u target_pixels = load4u(pixel_row + x);
                    const V4u drawn = blended ? blend4(target_pixels) : source_v;
                    store4u(pixel_row + x, select4u(reinterpret_cast<V4i>(mask_v), drawn, target_pixels));
                    if (depth_written) {
                        store4f(depth_row + x, z);
                    }

                    e0 += inc0;
                    e1 += inc1;
                    e2 += inc2;
                }

                {
                    alignas(16) int lanes[4];
                    store4u(reinterpret_cast<std::uint32_t*>(lanes), reinterpret_cast<V4u>(fragments_v));
                    g_raster_fragments += lanes[0] + lanes[1] + lanes[2] + lanes[3];
                    g_raster_fragments_fast += lanes[0] + lanes[1] + lanes[2] + lanes[3];
                    fragments_v = splat4i(0);
                }
            }

            const int base_x = x;
            for (; x <= x1; ++x) {
                // The lane of the group, as the vector kernel numbers it.
                const int i = (x - base_x) & 3;
                if (i == 0 && x != base_x) {
                    e0 += inc0;
                    e1 += inc1;
                    e2 += inc2;
                }
                const float l0 = e0 + offs0[i];
                const float l1 = e1 + offs1[i];
                const float l2 = e2 + offs2[i];
                if (l0 >= 0.0f && l1 >= 0.0f && l2 >= 0.0f) {
                    g_raster_fragments += 1.0;
                    g_raster_fragments_fast += 1.0;
                    const float z = (l0 * scale_fast) * v[0].z + (l1 * scale_fast) * v[1].z
                        + (l2 * scale_fast) * v[2].z;
                    shade(pixel_row, depth_row, x, z);
                }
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

    // The stencil test of this triangle: the face's operations, the reference as GL compares
    // it. Nothing runs without a stencil buffer, as on a framebuffer without one.
    const bool stencil_active = state.stencil_test && stencil.valid();
    const int stencil_face = front_facing ? 0 : 1;
    const unsigned stencil_ref = static_cast<unsigned>(state.stencil_ref) & 0xFFu;
    const unsigned stencil_mask = state.stencil_value_mask;
    const unsigned stencil_write = state.stencil_write_mask;
    const unsigned stencil_sfail = state.stencil_sfail[stencil_face];
    const unsigned stencil_dpfail = state.stencil_dpfail[stencil_face];
    const unsigned stencil_dppass = state.stencil_dppass[stencil_face];

    // The textured replay draw four pixels at a time (soft_vmx.h): nearest sampling with clamped
    // coordinates, modulate, the usual alpha blend, no perspective, no q divisor, no alpha test,
    // no source scale, no distance field. Everything else keeps the scalar path below.
    // The vector kernel draws textured modulate draws (any filter or wrap) and untextured ones,
    // with the alpha test, the shader's source scale, no perspective, no q divisor and the usual
    // or the premultiplied blend.
    const bool vmx_texture_ok = !textured
        || (state.combine == TextureFunction::Modulate && state.distance_field == 0
            && state.sharpen_alpha == 0);
    const bool vmx_textured = vmx::use_vmx() && gl && vmx_texture_ok
        && (!state.blend || standard_blend || premultiplied_blend) && !state.stencil_test
        && v[0].w == 1.0f && v[1].w == 1.0f && v[2].w == 1.0f
        && v[0].q == 1.0f && v[1].q == 1.0f && v[2].q == 1.0f;

    // The vector kernel's constants, set up once for the triangle.
    using namespace vmx;
    const V4f scale_v = splat4f(scale);
    const V4f z0_v = splat4f(z0);
    const V4f z1_v = splat4f(z1);
    const V4f z2_v = splat4f(z2);
    const V4f zero_f = splat4f(0.0f);
    const V4f c255_f = splat4f(255.0f);
    const V4f half_f = splat4f(0.5f);
    const V4f inv128_f = splat4f(1.0f / 128.0f);
    const V4f c001_f = splat4f(0.01f);
    const V4f c0001_f = splat4f(0.001f);
    const V4f one_f = splat4f(1.0f);
    const V4f c128_f = splat4f(128.0f);
    const V4f c005_f = splat4f(0.05f);
    const V4f a255_f = splat4f(255.0f / 128.0f);
    const V4u c255_u = splat4u(255);
    const V4i all_v = splat4i(-1);
    const V4u mask_v = splat4u(
        (state.colour_mask[3] ? 0xFF000000u : 0u) | (state.colour_mask[0] ? 0x00FF0000u : 0u)
        | (state.colour_mask[1] ? 0x0000FF00u : 0u) | (state.colour_mask[2] ? 0x000000FFu : 0u)
    );
    const V4u red_mask = splat4u(0x00FF0000u);
    const V4u green_mask = splat4u(0x0000FF00u);
    const V4u blue_mask = splat4u(0x000000FFu);
    const V4u alpha_mask = splat4u(0xFF000000u);
    const V16u8 zero_bytes = reinterpret_cast<V16u8>(splat4u(0));
    const V8u16 c255_16 = splat8u16(255);
    const V8u16 c128_16 = splat8u16(128);
    const V16u8 weight_lo_index = {0, 1, 0, 1, 0, 1, 0, 1, 2, 3, 2, 3, 2, 3, 2, 3};
    const V16u8 weight_hi_index = {4, 5, 4, 5, 4, 5, 4, 5, 6, 7, 6, 7, 6, 7, 6, 7};

    // The attributes, interpolated as the scalar path interpolates them.
    const V4f r0_v = splat4f(v[0].r), r1_v = splat4f(v[1].r), r2_v = splat4f(v[2].r);
    const V4f g0_v = splat4f(v[0].g), g1_v = splat4f(v[1].g), g2_v = splat4f(v[2].g);
    const V4f b0_v = splat4f(v[0].b), b1_v = splat4f(v[1].b), b2_v = splat4f(v[2].b);
    const V4f a0_v = splat4f(v[0].a), a1_v = splat4f(v[1].a), a2_v = splat4f(v[2].a);
    const V4f s0_v = splat4f(v[0].u), s1_v = splat4f(v[1].u), s2_v = splat4f(v[2].u);
    const V4f t0_v = splat4f(v[0].v), t1_v = splat4f(v[1].v), t2_v = splat4f(v[2].v);

    // One group of four pixels: the attributes, the texel of each, modulate, clamp, fog, the
    // bytes and the blend. Lanes `keep` does not hold are written back unchanged.
    const auto textured_quad = [&](int x, V4f l0, V4f l1, V4f l2, V4i keep, V4f z,
                                   std::uint32_t* pixel_row, float* depth_row) {
        const V4f k0 = mul(l0, scale_v);
        const V4f k1 = mul(l1, scale_v);
        const V4f k2 = mul(l2, scale_v);
        const auto lerp = [&](V4f c0, V4f c1, V4f c2) {
            return add(add(mul(k0, c0), mul(k1, c1)), mul(k2, c2));
        };

        V4f r = same_rgba ? r0_v : lerp(r0_v, r1_v, r2_v);
        V4f g = same_rgba ? g0_v : lerp(g0_v, g1_v, g2_v);
        V4f b = same_rgba ? b0_v : lerp(b0_v, b1_v, b2_v);
        V4f a = same_rgba ? a0_v : lerp(a0_v, a1_v, a2_v);
        const V4f s = same_st ? s0_v : lerp(s0_v, s1_v, s2_v);
        const V4f t = same_st ? t0_v : lerp(t0_v, t1_v, t2_v);

        // The texels, when there is a texture: the gather stays one load a pixel. Without one
        // the fragment is the interpolated vertex colour, as the scalar path has it.
        if (textured) {
            alignas(16) float us[4];
            alignas(16) float vts[4];
            store4f(us, s);
            store4f(vts, t);
            const V4u texels = {
                sample(state.texture, us[0], vts[0]), sample(state.texture, us[1], vts[1]),
                sample(state.texture, us[2], vts[2]), sample(state.texture, us[3], vts[3])
            };

            // The texel's channels as floats, then modulate: (colour * texel) / 128.
            const auto channel = [&](V4u mask, unsigned shift) {
                const V4i masked = and4(reinterpret_cast<V4i>(texels), reinterpret_cast<V4i>(mask));
                return itof(reinterpret_cast<V4i>(sr32(reinterpret_cast<V4u>(masked), shift)));
            };
            const V4f tr = channel(red_mask, 16);
            const V4f tg = channel(green_mask, 8);
            const V4f tb = channel(blue_mask, 0);
            const V4f ta = channel(alpha_mask, 24);
            r = mul(mul(r, tr), inv128_f);
            g = mul(mul(g, tg), inv128_f);
            b = mul(mul(b, tb), inv128_f);
            if (state.tcc) {
                a = mul(mul(itof(ftoi(add(a, c001_f))), itof(ftoi(add(ta, c005_f)))), inv128_f);
            }
        }

        // COLCLAMP.
        r = min4(max4(r, zero_f), c255_f);
        g = min4(max4(g, zero_f), c255_f);
        b = min4(max4(b, zero_f), c255_f);
        a = min4(max4(a, zero_f), c255_f);

        // Fog, when on: mix toward the colour with the interpolated term.
        if (fogged) {
            const V4f fog = same_fog ? splat4f(v[0].fog)
                                     : lerp(splat4f(v[0].fog), splat4f(v[1].fog), splat4f(v[2].fog));
            const V4f fr = splat4f(state.fog_colour[0]);
            const V4f fg = splat4f(state.fog_colour[1]);
            const V4f fb = splat4f(state.fog_colour[2]);
            r = add(fr, mul(sub(r, fr), fog));
            g = add(fg, mul(sub(g, fg), fog));
            b = add(fb, mul(sub(b, fb), fog));
        }

        // The alpha test: a pixel failing it is not drawn (the second pass keeps the failures).
        // The scalar path's int(value + 0.5) compared with the reference is, for an integer
        // reference, the same as comparing value + 0.5 in floats (exact on both sides).
        if (state.alpha_test_compare != 0) {
            const V4f reference = splat4f(state.alpha_ref);
            const V4f value = add(a, half_f);
            V4i passes = all_v;
            switch (state.alpha_test_compare) {
                case 2:  // GL_LESS: trunc < R is x < R
                    passes = cmpgt(reference, value);
                    break;
                case 3:  // GL_LEQUAL: <= R is x < R + 1
                    passes = cmpgt(add(reference, one_f), value);
                    break;
                case 4:  // GL_EQUAL: == R is R <= x < R + 1
                    passes = and4(
                        not4(cmpgt(reference, value)),
                        cmpgt(add(reference, one_f), value)
                    );
                    break;
                case 5:  // GL_GEQUAL: >= R is x >= R
                    passes = not4(cmpgt(reference, value));
                    break;
                case 6:  // GL_GREATER: > R is x >= R + 1
                    passes = not4(cmpgt(add(reference, one_f), value));
                    break;
                case 7:  // GL_NOTEQUAL
                    passes = or4(cmpgt(reference, value), not4(cmpgt(add(reference, one_f), value)));
                    break;
                default:
                    break;
            }
            if (state.alpha_keep_failing) {
                passes = not4(passes);
            }
            keep = and4(keep, passes);
        }

        // The shader's source scale, with the scalar path's expressions.
        switch (state.source_scale) {
            case 1: {
                const V4f factor = itof(ftoi(add(a, c001_f)));
                const auto scaled = [&](V4f value) {
                    return min4(
                        itof(ftoi(add(mul(mul(value, factor), inv128_f), c0001_f))), c255_f
                    );
                };
                r = scaled(r);
                g = scaled(g);
                b = scaled(b);
                break;
            }
            case 2: {
                const V4f factor = splat4f(state.source_fix);
                const auto scaled = [&](V4f value) {
                    return min4(itof(ftoi(add(mul(value, factor), c0001_f))), c255_f);
                };
                r = scaled(r);
                g = scaled(g);
                b = scaled(b);
                break;
            }
            case 3: {
                const V4f weight = mul(min4(mul(a, inv128_f), one_f), c255_f);
                r = weight;
                g = weight;
                b = weight;
                break;
            }
            case 4: {
                const V4f weight = mul(min4(splat4f(state.source_fix), one_f), c255_f);
                r = weight;
                g = weight;
                b = weight;
                break;
            }
            case 5: {
                const auto scaled = [&](V4f value) {
                    return max4(
                        sub(mul(mul(value, min4(a, c128_f)), inv128_f), splat4f(0.498f)), zero_f
                    );
                };
                r = scaled(r);
                g = scaled(g);
                b = scaled(b);
                break;
            }
            default:
                break;
        }

        // The bytes out: the shader's alpha is 0..1 of 0x80, the colours 0..255.
        const V4u fa = min4u(reinterpret_cast<V4u>(ftoi(add(mul(a, a255_f), half_f))), c255_u);
        const V4u rb = min4u(reinterpret_cast<V4u>(ftoi(add(r, half_f))), c255_u);
        const V4u gb = min4u(reinterpret_cast<V4u>(ftoi(add(g, half_f))), c255_u);
        const V4u bb = min4u(reinterpret_cast<V4u>(ftoi(add(b, half_f))), c255_u);
        const V4u source_word = reinterpret_cast<V4u>(or4(
            or4(reinterpret_cast<V4i>(sl32(fa, 24)), reinterpret_cast<V4i>(sl32(rb, 16))),
            or4(reinterpret_cast<V4i>(sl32(gb, 8)), reinterpret_cast<V4i>(bb))
        ));

        const V4u target_pixels = load4u(pixel_row + x);
        V4u drawn = source_word;
        if (state.blend && standard_blend) {
            // The usual blend in 16-bit lanes: weight alpha, target (1 - alpha).
            const V8u16 alphas = pack32(fa, fa);
            const V8u16 inverses = sub16(c255_16, alphas);
            const V16u8 dst = reinterpret_cast<V16u8>(target_pixels);
            const V16u8 src = reinterpret_cast<V16u8>(source_word);
            const auto half_blend = [&](V8u16 d, V8u16 ss, V8u16 w, V8u16 inv) {
                const V8u16 sum = mladd16(ss, w, mladd16(d, inv, c128_16));
                return sr16(add16(sum, sr16(sum, 8)), 8);
            };
            drawn = reinterpret_cast<V4u>(pack(
                half_blend(mergeh(zero_bytes, dst), mergeh(zero_bytes, src),
                           perm16(alphas, alphas, weight_lo_index),
                           perm16(inverses, inverses, weight_lo_index)),
                half_blend(mergel(zero_bytes, dst), mergel(zero_bytes, src),
                           perm16(alphas, alphas, weight_hi_index),
                           perm16(inverses, inverses, weight_hi_index))
            ));
        } else if (state.blend) {
            // ONE, ONE_MINUS_SRC_ALPHA: source + target x (1 - alpha), as the scalar branch.
            const V4f keep_v = sub(one_f, min4(mul(a, inv128_f), one_f));
            const auto mix = [&](V4f source, V4u target_channel) {
                const V4f value =
                    add(source, mul(itof(reinterpret_cast<V4i>(target_channel)), keep_v));
                return ftoi(add(min4(max4(value, zero_f), c255_f), half_f));
            };
            drawn = reinterpret_cast<V4u>(or4(
                or4(reinterpret_cast<V4i>(sl32(reinterpret_cast<V4u>(mix(a, sr32(target_pixels, 24))), 24)),
                     reinterpret_cast<V4i>(sl32(reinterpret_cast<V4u>(mix(r, sr32(and4u(target_pixels, red_mask), 16))), 16))),
                or4(reinterpret_cast<V4i>(sl32(reinterpret_cast<V4u>(mix(g, sr32(and4u(target_pixels, green_mask), 8))), 8)),
                     reinterpret_cast<V4i>(mix(b, and4u(target_pixels, blue_mask))))
            ));
        }

        const V4u masked = select4u(reinterpret_cast<V4i>(mask_v), drawn, target_pixels);
        store4u(pixel_row + x, select4u(keep, masked, target_pixels));
        if (state.depth_mask) {
            store4f(depth_row + x, select4(keep, z, load4f(depth_row + x)));
        }
    };

    // Each row of the target, then each pixel's centre.
    for (int y = y0; y <= y1; ++y) {
        float e0 = row0;
        float e1 = row1;
        float e2 = row2;
        std::uint32_t* const pixel_row = target.pixels + static_cast<std::ptrdiff_t>(y) * target.pitch_pixels;
        float* const depth_row = depth.depth + static_cast<std::ptrdiff_t>(y) * depth.width;
        std::uint8_t* const stencil_row =
            stencil_active
            ? stencil.stencil + static_cast<std::ptrdiff_t>(y) * stencil.width
            : nullptr;

        int x = x0;
        if (vmx_textured) {
            const int limit = std::min(x1, std::min(target.width, depth.width) - 4);
            const V4f offs0_v = {0.0f, step0_x, step0_x + step0_x, (step0_x + step0_x) + step0_x};
            const V4f offs1_v = {0.0f, step1_x, step1_x + step1_x, (step1_x + step1_x) + step1_x};
            const V4f offs2_v = {0.0f, step2_x, step2_x + step2_x, (step2_x + step2_x) + step2_x};
            const float inc0 = step0_x + step0_x + (step0_x + step0_x);
            const float inc1 = step1_x + step1_x + (step1_x + step1_x);
            const float inc2 = step2_x + step2_x + (step2_x + step2_x);
            V4i fragments_v = splat4i(0);
            for (; x + 3 <= limit; x += 4) {
                const V4f l0 = add(splat4f(e0), offs0_v);
                const V4f l1 = add(splat4f(e1), offs1_v);
                const V4f l2 = add(splat4f(e2), offs2_v);
                const V4i inside = and4(
                    and4(not4(cmpgt(zero_f, l0)), not4(cmpgt(zero_f, l1))),
                    not4(cmpgt(zero_f, l2))
                );
                fragments_v = add4i(fragments_v, and4(inside, splat4i(1)));
                const V4f z = add(
                    add(mul(mul(l0, scale_v), z0_v), mul(mul(l1, scale_v), z1_v)),
                    mul(mul(l2, scale_v), z2_v)
                );

                V4i pass = all_v;
                if (state.depth_test) {
                    const V4f stored = load4f(depth_row + x);
                    switch (state.depth_func) {
                        case 0x0200:  // GL_NEVER
                            pass = not4(all_v);
                            break;
                        case 0x0201:  // GL_LESS
                            pass = cmpgt(stored, z);
                            break;
                        case 0x0202:  // GL_EQUAL
                            pass = cmpeq(z, stored);
                            break;
                        case 0x0203:  // GL_LEQUAL
                            pass = not4(cmpgt(z, stored));
                            break;
                        case 0x0204:  // GL_GREATER
                            pass = cmpgt(z, stored);
                            break;
                        case 0x0205:  // GL_NOTEQUAL
                            pass = not4(cmpeq(z, stored));
                            break;
                        case 0x0206:  // GL_GEQUAL
                            pass = not4(cmpgt(stored, z));
                            break;
                        default:  // GL_ALWAYS
                            break;
                    }
                }

                const V4i keep = and4(inside, pass);
                if (any4(keep)) {
                    textured_quad(x, l0, l1, l2, keep, z, pixel_row, depth_row);
                }
                e0 += inc0;
                e1 += inc1;
                e2 += inc2;
            }

            alignas(16) int lanes[4];
            store4u(reinterpret_cast<std::uint32_t*>(lanes), reinterpret_cast<V4u>(fragments_v));
            g_raster_fragments += lanes[0] + lanes[1] + lanes[2] + lanes[3];
            g_raster_fragments_fast += lanes[0] + lanes[1] + lanes[2] + lanes[3];
        }

        for (; x <= x1; ++x) {
            // A pixel with no weight negative is inside.
            if (e0 >= 0.0f && e1 >= 0.0f && e2 >= 0.0f) {
                g_raster_fragments += 1.0;
                const float w0 = e0 * scale;
                const float w1 = e1 * scale;
                const float w2 = e2 * scale;

                const float z = w0 * z0 + w1 * z1 + w2 * z2;

                // The chip's test (first pass: a smaller z is nearer, equal keeps the first) or
                // GL's, after GL's stencil test: a fragment the stencil rejects applies its
                // face's stencil operation and is not drawn, and one the depth test rejects
                // applies the depth-fail operation.
                bool tested = gl ? (!state.depth_test || depth_passes(state.depth_func, z, depth_row[x]))
                                 : z < depth_row[x];
                int stencil_op = -1;  // 2: both tests passed, the operation applies after shading
                if (stencil_active) {
                    std::uint8_t& stored = stencil_row[x];
                    const unsigned value = static_cast<unsigned>(stored);
                    const auto apply = [&](unsigned op) {
                        stored = static_cast<std::uint8_t>(
                            (stencil_result(op, value, stencil_ref) & stencil_write)
                            | (value & ~stencil_write)
                        );
                    };
                    if (!stencil_passes(
                            state.stencil_func, stencil_ref & stencil_mask, value & stencil_mask
                        )) {
                        apply(stencil_sfail);
                        tested = false;
                    } else if (!tested) {
                        apply(stencil_dpfail);
                    } else {
                        stencil_op = 2;
                    }
                }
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

                    // An effect's colour went out times the clip w (effect.vert) so the GS's
                    // screen-linear shading is kept: divided back here.
                    if (state.effect) {
                        const float colour_w =
                            k0 * v[0].colour_w + k1 * v[1].colour_w + k2 * v[2].colour_w;
                        if (colour_w != 0.0f) {
                            r /= colour_w;
                            g /= colour_w;
                            b /= colour_w;
                            a /= colour_w;
                        }
                    }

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

                    // The scene mesh's attributes: the normal and the fog pair smooth, the
                    // lit/glow flags flat from the provoking (last) vertex.
                    const bool mesh = state.program >= 2;
                    float nx = 0;
                    float ny = 0;
                    float nz = 0;
                    float fog_w0 = 0;
                    float fog_w1 = 1;
                    if (mesh) {
                        nx = k0 * v[0].nx + k1 * v[1].nx + k2 * v[2].nx;
                        ny = k0 * v[0].ny + k1 * v[1].ny + k2 * v[2].ny;
                        nz = k0 * v[0].nz + k1 * v[1].nz + k2 * v[2].nz;
                        fog_w0 = k0 * v[0].fog_w0 + k1 * v[1].fog_w0 + k2 * v[2].fog_w0;
                        fog_w1 = k0 * v[0].fog_w1 + k1 * v[1].fog_w1 + k2 * v[2].fog_w1;
                    }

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

                            if (state.program >= 2) {
                                // The scene mesh's fragment (mesh.frag, static colour): the
                                // texel times the vertex colour times the material, cut out
                                // and split by pass, lit by the fixed sun, fogged.
                                const float tr = static_cast<float>((texel_word >> 16) & 0xFFu) / 255.0f;
                                const float tg = static_cast<float>((texel_word >> 8) & 0xFFu) / 255.0f;
                                const float tb = static_cast<float>(texel_word & 0xFFu) / 255.0f;
                                const float ta = static_cast<float>(texel_word >> 24) / 255.0f;
                                const float cr = tr * r * state.mesh.material_colour[0];
                                const float cg = tg * g * state.mesh.material_colour[1];
                                const float cb = tb * b * state.mesh.material_colour[2];
                                const float ca = ta * a * state.mesh.material_colour[3];

                                // The alpha variant's discards, as the GS's splits draw them.
                                if (state.program == 3) {
                                    if (state.mesh.opacity_split != 0
                                        && (ca >= 1.0f) != (state.mesh.opacity_split > 0)) {
                                        drawn = false;
                                    }
                                    if (drawn && state.mesh.effect_pass == 0) {
                                        if (state.mesh.glow_pass != 0 && state.mesh.glow_split != 0
                                            && (ca >= 96.0f / 128.0f)
                                                   != (state.mesh.glow_split == 1)) {
                                            drawn = false;
                                        }
                                        if (drawn && state.mesh.cutout != 0
                                            && state.mesh.translucent_pass == 0
                                            && state.mesh.glow_pass == 0 && ca < 0.99f) {
                                            drawn = false;
                                        }
                                        if (drawn && state.mesh.translucent_pass != 0
                                            && (state.mesh.cutout == 0 || ca >= 0.99f
                                                || ca < 0.02f)) {
                                            drawn = false;
                                        }
                                    }
                                } else if (state.program == 4) {
                                    // A live moby in the opaque pass: the glow vertices are
                                    // another pass, and a cut-out texel below 0.99 is discarded.
                                    if (v[2].glow != 0.0f) {
                                        drawn = false;
                                    }
                                    if (drawn && state.mesh.cutout != 0 && ca < 0.99f) {
                                        drawn = false;
                                    }
                                } else if (state.program == 7) {
                                    // The depth prepass: the discards the colour pass would have,
                                    // so depth is written exactly where the picture is.
                                    if (state.mesh.effect_pass == 0
                                        && v[2].glow
                                            != static_cast<float>(state.mesh.glow_pass)) {
                                        drawn = false;
                                    }
                                    if (drawn
                                        && (state.mesh.opacity_split > 0
                                            || state.mesh.cutout != 0)
                                        && ca
                                               < (state.mesh.opacity_split > 0 ? 1.0f : 0.99f)) {
                                        drawn = false;
                                    }
                                } else if (state.program == 6) {
                                    // The general mesh: the passes as mesh.frag splits them.
                                    if (state.mesh.effect_pass == 0
                                        && v[2].glow
                                            != static_cast<float>(state.mesh.glow_pass)) {
                                        drawn = false;
                                    }
                                    if (drawn && state.mesh.opacity_split != 0
                                        && (ca >= 1.0f) != (state.mesh.opacity_split > 0)) {
                                        drawn = false;
                                    }
                                    if (drawn && state.mesh.effect_pass == 0) {
                                        if (state.mesh.glow_pass != 0 && state.mesh.glow_split != 0
                                            && (ca >= 96.0f / 128.0f)
                                                   != (state.mesh.glow_split == 1)) {
                                            drawn = false;
                                        }
                                        if (drawn && state.mesh.cutout != 0
                                            && state.mesh.translucent_pass == 0
                                            && state.mesh.glow_pass == 0 && ca < 0.99f) {
                                            drawn = false;
                                        }
                                        if (drawn && state.mesh.translucent_pass != 0
                                            && (state.mesh.cutout == 0 || ca >= 0.99f
                                                || ca < 0.02f)) {
                                            drawn = false;
                                        }
                                    }
                                }

                                // An added effect keeps the texel's colour, not the sun's.
                                const bool effect_active =
                                    state.program == 6 && state.mesh.effect_pass != 0;

                                // The fixed sun, when the level's lighting did not colour it.
                                float light = 1.0f;
                                if (!effect_active && state.mesh.lighting != 0 && v[2].lit == 0.0f) {
                                    const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
                                    const float cosine = length > 0.0f
                                        ? (nx * 0.36f + ny * 0.48f + nz * 0.80f) / length
                                        : 0.0f;
                                    light = 0.55f + 0.45f * std::abs(cosine);
                                }

                                float rr = std::min(cr * light, 1.0f);
                                float gg = std::min(cg * light, 1.0f);
                                float bb = std::min(cb * light, 1.0f);
                                const float mesh_fog = fog_w1 != 0.0f ? fog_w0 / fog_w1 : 0.0f;
                                if (state.mesh.fog_colour[3] > 0.5f) {
                                    rr = state.mesh.fog_colour[0]
                                        + (rr - state.mesh.fog_colour[0]) * mesh_fog;
                                    gg = state.mesh.fog_colour[1]
                                        + (gg - state.mesh.fog_colour[1]) * mesh_fog;
                                    bb = state.mesh.fog_colour[2]
                                        + (bb - state.mesh.fog_colour[2]) * mesh_fog;
                                }

                                // The alpha the shader writes: the texel's for the alpha passes
                                // (a glow or translucent one, an added effect), 1 otherwise.
                                const bool alpha_at_source =
                                    state.program == 3 || state.program == 6;
                                const bool keeps_alpha = v[2].glow != 0.0f
                                    || state.mesh.translucent_pass != 0 || effect_active;

                                // An added effect caps its colour by its alpha and writes no
                                // alpha.
                                if (effect_active && state.mesh.effect_additive != 0) {
                                    const float weight = std::clamp(ca, 0.0f, 255.0f / 128.0f);
                                    rr = std::min(rr * weight, 1.0f);
                                    gg = std::min(gg * weight, 1.0f);
                                    bb = std::min(bb * weight, 1.0f);
                                }

                                r = rr * 255.0f;
                                g = gg * 255.0f;
                                b = bb * 255.0f;
                                a = (alpha_at_source && keeps_alpha
                                         ? std::clamp(ca, 0.0f, 1.0f)
                                         : 1.0f)
                                    * 128.0f;
                                if (effect_active && state.mesh.effect_additive != 0) {
                                    a = 0.0f;
                                }
                            } else if (state.program == 1) {
                                // The sky's fragment (viewer/shaders/sky.frag): the texel times
                                // the vertex colour times the tint, alpha texel * colour. The
                                // colours stay in bytes and the alpha in the chip's units
                                // (128 = 1), so the output conversion below writes the shader's
                                // value: tr*vc*tint and ta*vc.a*255.
                                r = tr * (r / 255.0f) * state.sky_tint[0];
                                g = tg * (g / 255.0f) * state.sky_tint[1];
                                b = tb * (b / 255.0f) * state.sky_tint[2];
                                a = 128.0f * (ta / 255.0f) * (a / 255.0f);
                            } else switch (state.combine) {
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

                        // The alpha test: a pixel failing it is discarded. The value with a
                        // half added, compared in floats: for an integer reference this is the
                        // same as the chip's int(value + 0.5) (soft_vmx.h compares the same).
                        if (state.alpha_test_compare != 0) {
                            const float value = a + 0.5f;
                            const float reference = state.alpha_ref;
                            bool passes = true;
                            switch (state.alpha_test_compare) {
                                case 2:  // GL_LESS
                                    passes = value < reference;
                                    break;
                                case 3:  // GL_LEQUAL
                                    passes = value < reference + 1.0f;
                                    break;
                                case 4:  // GL_EQUAL
                                    passes = value >= reference && value < reference + 1.0f;
                                    break;
                                case 5:  // GL_GEQUAL
                                    passes = value >= reference;
                                    break;
                                case 6:  // GL_GREATER
                                    passes = value >= reference + 1.0f;
                                    break;
                                case 7:  // GL_NOTEQUAL
                                    passes = value < reference || value >= reference + 1.0f;
                                    break;
                                default:
                                    break;
                            }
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
                        // Both tests passed and the fragment survived: the face's operation.
                        if (stencil_op == 2) {
                            std::uint8_t& stored = stencil_row[x];
                            const unsigned value = static_cast<unsigned>(stored);
                            stored = static_cast<std::uint8_t>(
                                (stencil_result(stencil_dppass, value, stencil_ref) & stencil_write)
                                | (value & ~stencil_write)
                            );
                        }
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
                            // path; every other blend stays in floats (the premultiplied one
                            // included: the vector kernel would have to match its floats).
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
                            } else if (state.blend && state.blend_src == 0x1
                                       && state.blend_dst == 0x303
                                       && state.blend_equation == 0x8006) {
                                // ONE, ONE_MINUS_SRC_ALPHA in bytes: source + target x (1 - alpha).
                                // The vector kernel computes the same expression (soft_vmx.h).
                                const float keep = 1.0f - std::min(a * (1.0f / 128.0f), 1.0f);
                                const auto mix = [keep](float source, std::uint32_t target) {
                                    const float value = std::clamp(
                                        source + static_cast<float>(target) * keep, 0.0f, 255.0f
                                    );
                                    return static_cast<std::uint32_t>(value + 0.5f);
                                };
                                red = mix(r, (pixel >> 16) & 0xFFu);
                                green = mix(g, (pixel >> 8) & 0xFFu);
                                blue = mix(b, pixel & 0xFFu);
                                alpha = mix(a, pixel >> 24);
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
