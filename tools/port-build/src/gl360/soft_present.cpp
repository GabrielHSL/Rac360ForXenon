// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The 360 replay's feed (soft_present.h): guest memory read as a DMA source chain, the VIF codes
// filtered down to the DIRECT data the 2D path sends, the port's DirectRenderer over the
// software GL, and the frame scaled into the display.

#include "soft_present.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "common/log.h"
#include "openrac/guest.h"
#include "renderer/direct/direct.h"
#include "renderer/renderer.h"
#include "soft_gl.h"
#include "soft_scale.h"
#include "soft_vmx.h"
#include "soft_vif.h"
#if defined(OPENRAC_GPU_PRESENT)
#include "vk_present.h"
#endif
#if defined(OPENRAC_VK_GL)
#include "renderer/gl/gl.h"
#include "vk_gl.h"
#endif

namespace openrac::replay {
namespace {

// The game's picture, as the direct renderer's config gives it (512 x 448 for PAL), and the
// surface the replay draws it on. The display scales anyway, so the picture is drawn at three
// quarters of the chip's resolution: 1.8 times fewer fragments for the same look on a TV.
constexpr int kChipWidth = 512;
constexpr int kChipHeight = 448;
constexpr int kScale = 3;
constexpr int kScaleOf = 4;
constexpr int kWidth = kChipWidth * kScale / kScaleOf;
constexpr int kHeight = kChipHeight * kScale / kScaleOf;

// A picture the game's code asked for, decoded now and drawn after the frame's GS draws (they are
// executed at the flush, after the picture was recorded).
struct PendingPicture {
    std::vector<std::uint32_t> pixels;  // 0xAARRGGBB, the picture's rows
    int width = 0;
    int height = 0;
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    std::uint32_t rgba = 0x80808080u;
    int blend = 0;
};

// What the replay keeps between frames: the texture pool, the direct renderer and its frame.
struct Replay {
    renderer::TexturePool textures;
    std::unique_ptr<renderer::DirectRenderer> direct;
    // One vector of slack: the Altivec kernels read a group of four with unaligned loads that
    // may touch bytes after it (soft_vmx.h), and the frame ends on a page boundary.
    std::vector<std::uint32_t> frame = std::vector<std::uint32_t>(kWidth * kHeight + 16);
    std::vector<float> depth = std::vector<float>(kWidth * kHeight + 16);
    bool started = false;
    bool failed = false;
    std::uint64_t frames = 0;
    std::uint64_t submitted = 0;
    std::uint64_t last_picture_hash = 0;  // the last picture logged
    int pictures_failed_logged = 0;       // pictures not in memory, logged
    std::vector<PendingPicture> pictures;  // drawn after the next flush
    // This tick's DIRECT stream, held until the tick ends.
    std::vector<std::uint8_t> pending;
    // The draws and vertices the frame last rasterised: an identical list draws nothing again
    // (menus and titles look static for many ticks, even when their packets differ).
    std::vector<renderer::DirectDraw> last_draws;
    std::vector<renderer::DirectVertex> last_vertices;
    bool has_last = false;
    // The last scaled picture, in the display's tiled layout, to show again without scaling.
    std::vector<std::uint32_t> display;
    int display_width = 0;
    int display_height = 0;
    int display_pitch = 0;
    // The picture's shape (width / height): 16:9, the console's television, until a run sets
    // another (OPENRAC_SOFT_ASPECT).
    float picture_aspect = 16.0f / 9.0f;
    unsigned surfaces = 0;  // a display change makes the next tick new
};

Replay& replay() {
    static Replay r;
    return r;
}

// A word of guest memory, in the host's order (the console's memory is little-endian).
std::uint32_t word(std::uint32_t at) {
    return openrac_ld_u32(G(at));
}

// Appends `bytes` of game memory at `at` to `out`.
void append(std::vector<std::uint8_t>& out, std::uint32_t at, std::uint32_t bytes) {
    at = openrac_guest_ram_address_for_size(at, openrac_guest_ram_size);

    // Data past the end of the game's memory is not read.
    if (at + bytes > openrac_guest_ram_size) {
        return;
    }

    const auto* const data = static_cast<const std::uint8_t*>(G(at));
    out.insert(out.end(), data, data + bytes);
}

// Appends `bytes` of the scratchpad (16 KB at 0x70000000) at `at`.
void append_scratchpad(std::vector<std::uint8_t>& out, std::uint32_t at, std::uint32_t bytes) {
    at &= 0x3FF0;

    // Data past the 16 KB scratchpad is not read.
    if (at + bytes > 0x4000u) {
        return;
    }

    const auto* const data = static_cast<const std::uint8_t*>(G(0x70000000u));
    out.insert(out.end(), data + at, data + at + bytes);
}

// Walks the DMA source chain at `root` into one VIF stream, as the DMA controller follows it.
std::vector<std::uint8_t> capture(std::uint32_t root) {
    std::vector<std::uint8_t> stream;
    std::uint32_t stack[2] = {0, 0};
    int depth = 0;
    std::uint32_t tag_at = openrac_guest_ram_address_for_size(root, openrac_guest_ram_size) & ~0xFu;

    // Each tag of the chain until it ends; 20000 tags at most, which no list reaches.
    for (int steps = 0; tag_at != 0 && steps < 20000; ++steps) {
        // The address as RAM: a NEXT or CALL may name the console's cached alias.
        tag_at = openrac_guest_ram_address_for_size(tag_at, openrac_guest_ram_size);
        const std::uint32_t lo = word(tag_at);
        const std::uint32_t hi = word(tag_at + 4);
        const bool from_scratchpad = (hi & 0x80000000u) != 0;
        const std::uint32_t address = hi & 0x7FFFFFF0u;
        const std::uint32_t qwc = lo & 0xFFFFu;
        const std::uint32_t id = (lo >> 28) & 7u;
        const std::uint32_t after = tag_at + 16;

        // The tag's two VIF codes.
        append(stream, tag_at + 8, 8);

        // The chain going on in the scratchpad is not followed.
        if (from_scratchpad && (id == 2 || id == 5)) {
            break;
        }

        // The tag's payload, and where the chain goes (the DMAC's source chain, documented).
        std::uint32_t next = 0;
        switch (id) {
            case 0:  // refe
                from_scratchpad ? append_scratchpad(stream, address, qwc * 16)
                                : append(stream, address, qwc * 16);
                break;
            case 1:  // cnt
                append(stream, after, qwc * 16);
                next = after + qwc * 16;
                break;
            case 2:  // next
                append(stream, after, qwc * 16);
                next = address;
                break;
            case 3:  // ref
            case 4:  // refs
                from_scratchpad ? append_scratchpad(stream, address, qwc * 16)
                                : append(stream, address, qwc * 16);
                next = after;
                break;
            case 5:  // call
                append(stream, after, qwc * 16);
                if (depth < 2) {
                    stack[depth++] = after + qwc * 16;
                }
                next = address;
                break;
            case 6:  // ret
                append(stream, after, qwc * 16);
                next = depth > 0 ? stack[--depth] : 0;
                break;
            default:  // end
                append(stream, after, qwc * 16);
                break;
        }

        tag_at = next;
    }

    return stream;
}

// Makes the replay's renderer and frame, once. False when it could not.
bool start() {
    Replay& r = replay();

    if (r.started) {
        return !r.failed;
    }

    r.started = true;
    // The off-screen panels at the chip's resolution, not the GPU's sharper double.
    renderer::g_offscreen_least_scale = 1;
#if defined(OPENRAC_VK_GL)
    // The Vulkan raster draws into its own images; the picture comes back to the host for the
    // display copy (present).
    vk_gl::set_screen(kWidth, kHeight);
#else
    // The vector kernels' switch (soft_vmx.h): OPENRAC_VMX=0 draws the scalar path too, so the
    // two frames can be compared by the checksum the report logs.
    if (const char* const vmx_env = std::getenv("OPENRAC_VMX")) {
        soft::vmx::set_use_vmx(std::atoi(vmx_env) != 0);
    }
    soft::set_screen(
        {r.frame.data(), r.depth.data(), kWidth, kHeight, kWidth}
    );
    // The chip clears depth to its far value 0, tested with GEQUAL.
    std::fill(r.depth.begin(), r.depth.end(), 0.0f);
#endif

    r.direct = std::make_unique<renderer::DirectRenderer>(
        "hud",
        renderer::Bucket::Hud,
        renderer::DirectConfig{kChipWidth, kChipHeight, 0},
        renderer::DirectRenderer::Input::Vif
    );
    renderer::RenderState state{
        r.textures, renderer::RenderTarget{0, kWidth, kHeight}, {}
    };
    std::string error;
    if (!r.direct->init(state, error)) {
        log::warn("replay: {}", error);
        r.failed = true;
    }

    return !r.failed;
}

}  // namespace

bool scripted_pad(std::uint64_t frame, std::uint16_t* buttons, std::uint8_t analog[4]) {
    // The script is read once: "first-last:button[+button],first-last:...", frame numbers.
    struct Run {
        std::uint64_t first;
        std::uint64_t last;
        std::uint16_t buttons;
    };
    static const std::vector<Run> runs = [] {
        std::vector<Run> parsed;
        const char* const script = std::getenv("OPENRAC_SOFT_PAD");
        if (script == nullptr) {
            return parsed;
        }

        // The DualShock's button bits (active low in the report, so a run's are the ones pressed).
        const std::pair<const char*, unsigned> names[] = {
            {"start", 3}, {"select", 0}, {"up", 4}, {"right", 5}, {"down", 6}, {"left", 7},
            {"l1", 10}, {"r1", 11}, {"triangle", 12}, {"circle", 13}, {"cross", 14}, {"square", 15},
        };

        std::string text(script);
        std::size_t at = 0;
        while (at < text.size()) {
            const std::size_t comma = text.find(',', at);
            const std::string entry = text.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
            at = comma == std::string::npos ? text.size() : comma + 1;

            const std::size_t colon = entry.find(':');
            const std::size_t dash = entry.find('-');
            if (colon == std::string::npos || dash == std::string::npos || dash > colon) {
                continue;
            }

            Run run{};
            run.first = std::strtoull(entry.substr(0, dash).c_str(), nullptr, 10);
            run.last = std::strtoull(entry.substr(dash + 1, colon - dash - 1).c_str(), nullptr, 10);

            std::size_t name_at = colon + 1;
            while (name_at <= entry.size()) {
                const std::size_t plus = entry.find('+', name_at);
                const std::string name = entry.substr(
                    name_at, plus == std::string::npos ? std::string::npos : plus - name_at
                );
                for (const auto& [known, bit] : names) {
                    if (name == known) {
                        run.buttons |= static_cast<std::uint16_t>(1u << bit);
                    }
                }
                name_at = plus == std::string::npos ? entry.size() + 1 : plus + 1;
            }

            parsed.push_back(run);
        }

        return parsed;
    }();

    // No script: the game reads its own pad.
    if (runs.empty() || buttons == nullptr) {
        return false;
    }

    // The bits held this tick, as the report gives them: active low.
    std::uint16_t held = 0;
    for (const Run& run : runs) {
        if (frame >= run.first && frame <= run.last) {
            held |= run.buttons;
        }
    }

    if (frame % 60 == 0) {
        log::info("scripted pad at {} held {:04x}", frame, held);
    }
    *buttons = static_cast<std::uint16_t>(~held);
    std::memset(analog, 0x80, 4);
    return true;
}

void set_draw_buffer(std::uint32_t block, int lines) {
    renderer::set_draw_buffer_block(block, lines);
    ++replay().surfaces;
}

void set_picture_aspect(float aspect) {
    Replay& r = replay();
    const float wanted = aspect > 0.0f ? aspect : 4.0f / 3.0f;

    // A new shape scales again even when the frame did not change: the kept picture was scaled
    // for the old one.
    if (wanted != r.picture_aspect) {
        r.picture_aspect = wanted;
        r.display.clear();
    }
}

float picture_aspect() {
    return replay().picture_aspect;
}

void picture_image(
    const openrac_game_ui_image* image, const float* rect, std::uint32_t rgba, int blend
) {
    // A picture with no description or no shape draws nothing.
    if (image == nullptr || image->width == 0 || image->height == 0) {
        return;
    }

    Replay& r = replay();

    // The game's memory, read only.
    const std::span<const std::uint8_t> ram{
        static_cast<const std::uint8_t*>(G(0)), openrac_guest_ram_size};

    // A description this cannot hold draws nothing.
    if (image->bits != 4 && image->bits != 8 && image->bits != 32) {
        return;
    }

    const std::size_t pixel_bytes =
        (static_cast<std::size_t>(image->width) * image->height * image->bits + 7) / 8;
    const std::size_t palette_bytes = image->bits == 32 ? 0 : (image->bits == 4 ? 16u : 256u) * 4;
    const std::uint32_t pixel_at = openrac_guest_ram_address_for_size(image->pixels, openrac_guest_ram_size);
    const std::uint32_t palette_at = openrac_guest_ram_address_for_size(image->palette, openrac_guest_ram_size);

    // Pixels or palette not all in memory: nothing to draw.
    if (pixel_at >= ram.size() || ram.size() - pixel_at < pixel_bytes
        || (palette_bytes != 0
            && (palette_at >= ram.size() || ram.size() - palette_at < palette_bytes))) {
        if (r.pictures_failed_logged < 8) {
            ++r.pictures_failed_logged;
            log::info(
                "replay: picture {}x{} bits {} at {:x} not in memory, not drawn",
                image->width,
                image->height,
                image->bits,
                image->pixels
            );
        }
        return;
    }

    const std::uint8_t* const pixels = ram.data() + pixel_at;
    const std::uint8_t* const palette = palette_bytes != 0 ? ram.data() + palette_at : nullptr;

    // Each new picture, in the log: the same content again is not.
    const auto hash_pixels = [](const std::vector<std::uint32_t>& pixels) {
        std::uint64_t hash = 0xCBF29CE484222325ull;
        for (const std::uint32_t pixel : pixels) {
            hash = (hash ^ pixel) * 0x100000001B3ull;
        }
        return hash;
    };

    // Where it goes: the rectangle, or the picture's own area, in the frame's pixels.
    PendingPicture picture;
    picture.left = rect != nullptr ? static_cast<int>(rect[0]) : 0;
    picture.top = rect != nullptr ? static_cast<int>(rect[1]) : 0;
    picture.right = rect != nullptr ? static_cast<int>(rect[2]) : image->width;
    picture.bottom = rect != nullptr ? static_cast<int>(rect[3]) : image->height;
    picture.rgba = rgba;
    picture.blend = blend;
    picture.width = image->width;
    picture.height = image->height;
    picture.pixels.resize(static_cast<std::size_t>(image->width) * image->height);

    // The game's stored order of a 256-colour palette to its colour order: within each 32 entries,
    // entries 8 to 15 and 16 to 23 trade places (bits 3 and 4 of the index) (ui_images.cpp).
    const auto stored_entry = [](std::uint32_t index) {
        return ((index >> 3) & 1) != ((index >> 4) & 1) ? index ^ 0x18u : index;
    };

    for (int y = 0; y < image->height; ++y) {
        for (int x = 0; x < image->width; ++x) {
            const std::size_t index = static_cast<std::size_t>(y) * image->width + x;
            std::uint8_t red = 0;
            std::uint8_t green = 0;
            std::uint8_t blue = 0;
            std::uint8_t alpha = 0x80;

            // A 32-bit texel is RGBA bytes; a smaller one is a palette index.
            if (image->bits == 32) {
                const std::uint8_t* const texel = pixels + index * 4;
                red = texel[0];
                green = texel[1];
                blue = texel[2];
                alpha = texel[3];
            } else {
                std::uint32_t entry = 0;
                if (image->bits == 8) {
                    entry = pixels[index];
                    if (image->swizzled != 0) {
                        entry = stored_entry(entry);
                    }
                } else {
                    const std::uint8_t pair = pixels[index / 2];
                    entry = (index & 1) != 0 ? pair >> 4 : pair & 0xFu;
                }
                const std::uint8_t* const colour = palette + entry * 4;
                red = colour[0];
                green = colour[1];
                blue = colour[2];
                alpha = colour[3];
            }

            // Kept as the frame's pixel: 0xAARRGGBB.
            picture.pixels[index] = static_cast<std::uint32_t>(alpha) << 24
                | static_cast<std::uint32_t>(red) << 16 | static_cast<std::uint32_t>(green) << 8
                | blue;
        }
    }

    // The content as it last came is logged once.
    const std::uint64_t hash = hash_pixels(picture.pixels);
    if (hash != r.last_picture_hash) {
        r.last_picture_hash = hash;
        log::info(
            "replay: picture {}x{} bits {} at {:x}, rect {},{}..{},{} drawn",
            image->width,
            image->height,
            image->bits,
            image->pixels,
            picture.left,
            picture.top,
            picture.right,
            picture.bottom
        );
    }

    // Sixteen pictures a frame at most; a longer list drops the rest.
    if (r.pictures.size() < 16) {
        r.pictures.push_back(std::move(picture));
    }
}

namespace {

// Draws the queued pictures into the frame, after the GS draws they were recorded after.
void draw_pictures(Replay& r) {
    for (const PendingPicture& picture : r.pictures) {
        const std::uint32_t modulation_r = (picture.rgba >> 0) & 0xFFu;
        const std::uint32_t modulation_g = (picture.rgba >> 8) & 0xFFu;
        const std::uint32_t modulation_b = (picture.rgba >> 16) & 0xFFu;
        const std::uint32_t modulation_a = (picture.rgba >> 24) & 0xFFu;
        const bool opaque = picture.blend == 0;  // OPENRAC_BLEND_OPAQUE

        for (int y = std::max(picture.top, 0); y < std::min(picture.bottom, kHeight); ++y) {
            const int source_y = std::clamp(
                (y - picture.top) * picture.height / std::max(picture.bottom - picture.top, 1),
                0,
                picture.height - 1
            );
            for (int x = std::max(picture.left, 0); x < std::min(picture.right, kWidth); ++x) {
                const int source_x = std::clamp(
                    (x - picture.left) * picture.width / std::max(picture.right - picture.left, 1),
                    0,
                    picture.width - 1
                );
                const std::uint32_t texel =
                    picture.pixels[static_cast<std::size_t>(source_y) * picture.width + source_x];

                // The colour, modulated by rgba (0x80 is 1.0), blended over the frame unless opaque.
                const auto modulate = [](std::uint32_t value, std::uint32_t by) {
                    return std::min<std::uint32_t>(value * by / 0x80u, 0xFFu);
                };
                const std::uint32_t source_r = modulate((texel >> 16) & 0xFFu, modulation_r);
                const std::uint32_t source_g = modulate((texel >> 8) & 0xFFu, modulation_g);
                const std::uint32_t source_b = modulate(texel & 0xFFu, modulation_b);
                const std::uint32_t source_a = modulate(texel >> 24, modulation_a);

                std::uint32_t& target = r.frame[static_cast<std::size_t>(y) * kWidth + x];
                if (opaque || source_a >= 0x80) {
                    target = source_a << 24 | source_r << 16 | source_g << 8 | source_b;
                } else {
                    const std::uint32_t weight = source_a;
                    const auto mix = [weight](std::uint32_t src, std::uint32_t dst, unsigned shift) {
                        const std::uint32_t s = (src >> shift) & 0xFFu;
                        const std::uint32_t d = (dst >> shift) & 0xFFu;
                        return std::min((s * weight + d * (0x80u - weight)) / 0x80u, 0xFFu);
                    };
                    target = mix(source_a << 24, target, 24) << 24
                        | mix(source_r << 16, target, 16) << 16
                        | mix(source_g << 8, target, 8) << 8 | mix(source_b, target, 0);
                }
            }
        }
    }

    r.pictures.clear();
}

}  // namespace

void submit(std::uint32_t chain) {
    if (!start() || chain == 0) {
        return;
    }

    Replay& r = replay();
    const std::vector<std::uint8_t> stream = capture(chain);
    const std::vector<std::uint8_t> packets = soft::direct_only(stream);

    // A list with no DIRECT data draws nothing.
    if (packets.empty()) {
        return;
    }

    ++r.submitted;

    // The tick's stream is held for the end of the tick (draw_into_frame), where an identical
    // list to the last tick's is skipped whole.
    r.pending.insert(r.pending.end(), packets.begin(), packets.end());

    // The first lists' heads, to see what the chain and the filter gave.
    if (r.submitted <= 4) {
        const auto word_at = [](const std::vector<std::uint8_t>& bytes, std::size_t at) {
            return at + 4 <= bytes.size() ? openrac_ld_u32(bytes.data() + at) : 0u;
        };
        log::info(
            "replay: list {} of {} bytes ({} DIRECT): vif {:08x} {:08x} {:08x} {:08x} -> {:08x} {:08x}",
            r.submitted,
            stream.size(),
            packets.size(),
            word_at(stream, 0),
            word_at(stream, 4),
            word_at(stream, 8),
            word_at(stream, 12),
            word_at(packets, 0),
            word_at(packets, 4)
        );
    }


}

namespace {

#if defined(OPENRAC_VK_GL)
// The Vulkan raster's picture, read back to the host's frame: GL reads bottom-up, the frame is
// top-down, and a colour texel is R, G, B, A in memory whatever the host's byte order.
void read_back(Replay& r) {
    static std::vector<std::uint8_t> bytes;
    bytes.resize(static_cast<std::size_t>(kWidth) * kHeight * 4);
    openrac::gl::glReadPixels(
        0, 0, kWidth, kHeight, openrac::gl::GL_RGBA, openrac::gl::GL_UNSIGNED_BYTE, bytes.data()
    );
    for (int y = 0; y < kHeight; ++y) {
        const int source = kHeight - 1 - y;
        for (int x = 0; x < kWidth; ++x) {
            const std::uint8_t* const texel =
                &bytes[(static_cast<std::size_t>(source) * kWidth + x) * 4];
            r.frame[static_cast<std::size_t>(y) * kWidth + x] =
                static_cast<std::uint32_t>(texel[3]) << 24 | static_cast<std::uint32_t>(texel[0]) << 16
                | static_cast<std::uint32_t>(texel[1]) << 8 | texel[2];
        }
    }
}
#endif

// Draws the frame: what the lists left, then the pictures, with the time it took. Returns false
// when the tick was the same as the last and nothing was drawn again. Logs the drawing time, the
// frame's numbers, its colour map and the first draws, every 120 frames.
bool draw_into_frame(Replay& r, bool read_back_frame = true) {
    renderer::RenderState state{r.textures, renderer::RenderTarget{0, kWidth, kHeight}, {}};

    // What the list left for this frame, before the flush draws it.
    const std::size_t queued_draws = r.direct->interpreter().draws().size();
    const std::size_t queued_vertices = r.direct->interpreter().vertices().size();
    const bool report = (r.frames + 1) % 120 == 1;

    // The report's draws, before the flush clears them.
    std::string described;
    if (report && queued_draws != 0) {
        const auto& draws = r.direct->interpreter().draws();
        const auto& vertices = r.direct->interpreter().vertices();
        for (std::size_t i = 0; i < draws.size() && i < 16; ++i) {
            const renderer::DirectDraw& d = draws[i];
            float min_x = 1e9f;
            float max_x = -1e9f;
            float min_y = 1e9f;
            float max_y = -1e9f;
            for (std::uint32_t at = d.first; at < d.first + d.count && at < vertices.size(); ++at) {
                min_x = std::min(min_x, vertices[at].x);
                max_x = std::max(max_x, vertices[at].x);
                min_y = std::min(min_y, vertices[at].y);
                max_y = std::max(max_y, vertices[at].y);
            }
            const std::uint8_t* const colour =
                d.count != 0 && d.first < vertices.size() ? vertices[d.first].rgba : nullptr;
            described += std::format(
                "\nreplay: draw {} target {} textured {} count {} rgba {} at {}..{} {}..{}",
                i,
                d.state.target,
                d.state.textured,
                d.count,
                colour != nullptr
                    ? std::format("{:02x}{:02x}{:02x}{:02x}", colour[0], colour[1], colour[2], colour[3])
                    : std::string("--"),
                min_x,
                max_x,
                min_y,
                max_y
            );
        }
    }

    const auto began = std::chrono::steady_clock::now();
#if !defined(OPENRAC_VK_GL)
    soft::reset_raster_timer();
#endif

    // Decode the tick's stream.
    if (!r.pending.empty() && !r.direct->submit(r.pending)) {
        // The interpreter logs its own error once.
    }
    r.pending.clear();

    // The same draws as the last tick, with no picture to put over them: the frame is what it
    // was, and the pixels are not made again.
    const auto& draws = r.direct->interpreter().draws();
    const auto& vertices = r.direct->interpreter().vertices();
    const bool same = r.has_last && r.pictures.empty() && draws.size() == r.last_draws.size()
        && vertices.size() == r.last_vertices.size()
        && (vertices.empty()
            || std::memcmp(vertices.data(), r.last_vertices.data(), vertices.size() * sizeof(vertices[0])) == 0)
        && std::equal(draws.begin(), draws.end(), r.last_draws.begin(), [](const renderer::DirectDraw& a, const renderer::DirectDraw& b) {
               return a.state == b.state && a.first == b.first && a.count == b.count
                   && a.mobys == b.mobys && a.snapshot == b.snapshot;
           });

    if (!same) {
        // The frame keeps the list it drew, for the next tick's comparison (flush clears these).
        r.last_draws.assign(draws.begin(), draws.end());
        r.last_vertices.assign(vertices.begin(), vertices.end());
        r.has_last = true;
        r.direct->flush(state);
        draw_pictures(r);
    }

#if defined(OPENRAC_VK_GL)
    // The picture the Vulkan raster made, for the report and the display copy - not when the
    // GPU present shows the raster's own image.
    if (read_back_frame) {
        read_back(r);
    }
    const double raster = 0.0;
    const double fragments = 0.0;
#else
    const double raster = soft::raster_seconds();
    const double fragments = soft::raster_fragments();
#endif
    const auto ended = std::chrono::steady_clock::now();
    ++r.frames;

    // The report: the time, the numbers, the colour map and the draws.
    if (report) {
        std::uint32_t lit = 0;
        for (std::size_t i = 0; i < static_cast<std::size_t>(kWidth) * kHeight; ++i) {
            lit += (r.frame[i] & 0x00FFFFFFu) != 0 ? 1u : 0u;
        }

        // The frame's checksum: the same run with OPENRAC_VMX=0 must give the same hash.
        std::uint64_t frame_hash = 0xCBF29CE484222325ull;
        for (std::size_t i = 0; i < static_cast<std::size_t>(kWidth) * kHeight; ++i) {
            frame_hash = (frame_hash ^ r.frame[i]) * 0x100000001B3ull;
        }
        log::info(
            "replay: frame {} checksum {:016x} (vmx {})",
            r.frames,
            frame_hash,
#if defined(OPENRAC_VK_GL)
            0
#else
            soft::vmx::use_vmx() ? 1 : 0
#endif
        );
#if !defined(OPENRAC_VK_GL)
        log::info(
            "replay: general-path fragments: blend {} alpha {} scale {} filter {} wrap {} tfx {} "
            "persp {} other {} noconst {} fog {} w {} atest {} sscale {}",
            static_cast<long long>(soft::g_raster_reason_fragments[1]),
            static_cast<long long>(soft::g_raster_reason_fragments[2]),
            static_cast<long long>(soft::g_raster_reason_fragments[3]),
            static_cast<long long>(soft::g_raster_reason_fragments[4]),
            static_cast<long long>(soft::g_raster_reason_fragments[5]),
            static_cast<long long>(soft::g_raster_reason_fragments[6]),
            static_cast<long long>(soft::g_raster_reason_fragments[7]),
            static_cast<long long>(soft::g_raster_reason_fragments[8]),
            static_cast<long long>(soft::g_raster_reason_fragments[9]),
            static_cast<long long>(soft::g_raster_reason_fragments[10]),
            static_cast<long long>(soft::g_raster_reason_fragments[11]),
            static_cast<long long>(soft::g_raster_reason_fragments[12]),
            static_cast<long long>(soft::g_raster_reason_fragments[13])
        );
        if (soft::g_raster_blend_seen[3] != 0) {
            log::info(
                "replay: a non-standard blend: src {:#x} dst {:#x} equation {:#x}",
                soft::g_raster_blend_seen[0],
                soft::g_raster_blend_seen[1],
                soft::g_raster_blend_seen[2]
            );
        }
#endif
        log::info(
            "replay: {} us drawing ({} us rasterising {} fragments, {} fast, {} us the rest)",
            std::chrono::duration_cast<std::chrono::microseconds>(ended - began).count(),
            static_cast<long long>(raster * 1000000.0),
            static_cast<long long>(fragments),
#if defined(OPENRAC_VK_GL)
            0,
#else
            static_cast<long long>(soft::g_raster_fragments_fast),
#endif
            std::chrono::duration_cast<std::chrono::microseconds>(ended - began).count()
                - static_cast<long long>(raster * 1000000.0)
        );
#if defined(OPENRAC_VK_GL)
        vk_gl::HeldBytes held;
        if (vk_gl::held_bytes(&held)) {
            log::info(
                "replay: gpu memory: {} KB textures, {} KB buffers, {} KB host",
                held.textures / 1024,
                held.buffers / 1024,
                held.host / 1024
            );
        }
#endif
        log::info(
            "replay: frame {} ({} lists, {} draws, {} vertices, {} lit)",
            r.frames,
            r.submitted,
            queued_draws,
            queued_vertices,
            lit
        );

        // A 48 x 14 colour map: R/G/B for the dominant channel of each cell, a space when dark,
        // a capital when bright.
        constexpr int kMapWidth = 48;
        constexpr int kMapHeight = 14;
        for (int row = 0; row < kMapHeight; ++row) {
            std::string line;
            for (int column = 0; column < kMapWidth; ++column) {
                const int x0 = column * kWidth / kMapWidth;
                const int x1 = std::max((column + 1) * kWidth / kMapWidth, x0 + 1);
                const int y0 = row * kHeight / kMapHeight;
                const int y1 = std::max((row + 1) * kHeight / kMapHeight, y0 + 1);
                std::uint32_t red = 0;
                std::uint32_t green = 0;
                std::uint32_t blue = 0;
                for (int y = y0; y < y1; ++y) {
                    for (int x = x0; x < x1; ++x) {
                        const std::uint32_t pixel =
                            r.frame[static_cast<std::size_t>(y) * kWidth + x];
                        red += (pixel >> 16) & 0xFF;
                        green += (pixel >> 8) & 0xFF;
                        blue += pixel & 0xFF;
                    }
                }
                const auto cells = static_cast<std::uint32_t>((x1 - x0) * (y1 - y0));
                red /= cells;
                green /= cells;
                blue /= cells;
                const std::uint32_t most = std::max({red, green, blue});
                if (most < 8) {
                    line += ' ';
                } else if (most < 64) {
                    line += red == most ? 'r' : green == most ? 'g' : blue == most ? 'b' : 'w';
                } else {
                    line += red == most ? 'R' : green == most ? 'G' : blue == most ? 'B' : 'W';
                }
            }
            log::info("replay: |{}|", line);
        }

        if (!described.empty()) {
            log::info("{}", described);
        }
    }

    return !same;
}

}  // namespace

void draw_frame() {
    if (start()) {
        (void)draw_into_frame(replay());
    }
}

namespace {

// Copies a picture into the display's write-combined memory (xsdk_gpu_alloc): one sequential pass
// of the 32-bit stores it wants, since scattered stores there are what it takes worst.
void copy_to_display(std::uint32_t* pixels, const std::uint32_t* from, std::size_t words) {
    auto* const to = reinterpret_cast<volatile std::uint32_t*>(pixels);
    for (std::size_t i = 0; i < words; ++i) {
        to[i] = from[i];
    }
}

// The words of a tiled 32-bit surface: the height rounded up to whole macro tiles, as the GPU's
// own allocation of it rounds (xsdk_gpu_resolve_bytes). A buffer of exactly pitch * height is
// written past its end by the tiles' padding.
std::size_t tiled_words(int pitch, int height) {
    return static_cast<std::size_t>(pitch) * static_cast<std::size_t>((height + 31) & ~31);
}

// The movie's RGBA bytes as the frame's 0xAARRGGBB, kept for the next frame of the same size.
const std::vector<std::uint32_t>& movie_picture(const std::uint8_t* rgba, int width, int height) {
    static std::vector<std::uint32_t> picture;
    picture.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (std::size_t i = 0; i < picture.size(); ++i) {
        picture[i] = static_cast<std::uint32_t>(rgba[i * 4 + 3]) << 24
            | static_cast<std::uint32_t>(rgba[i * 4 + 0]) << 16
            | static_cast<std::uint32_t>(rgba[i * 4 + 1]) << 8
            | static_cast<std::uint32_t>(rgba[i * 4 + 2]);
    }
    return picture;
}

}  // namespace

void show_movie(
    const std::uint8_t* rgba,
    int width,
    int height,
    std::uint32_t* pixels,
    int display_width,
    int display_height,
    int pitch
) {
    if (rgba == nullptr || width <= 0 || height <= 0 || pixels == nullptr) {
        return;
    }

    // The movie's picture, scaled in cached memory, then copied into the display's write-combined
    // one.
    const std::vector<std::uint32_t>& picture = movie_picture(rgba, width, height);
    static std::vector<std::uint32_t> staging;
    staging.resize(tiled_words(pitch, display_height));
    scale_into(picture.data(), width, height, staging.data(), display_width, display_height, pitch, 4.0f / 3.0f);
    copy_to_display(pixels, staging.data(), staging.size());
}

bool write_frame(const char* path) {
    if (path == nullptr) {
        return false;
    }

    std::FILE* const file = std::fopen(path, "wb");
    if (file == nullptr) {
        return false;
    }

    // A binary PPM: RGB bytes, the red in the top byte of each 0xAARRGGBB pixel.
    std::fprintf(file, "P6\n%d %d\n255\n", kWidth, kHeight);
    for (std::size_t i = 0; i < static_cast<std::size_t>(kWidth) * kHeight; ++i) {
        const std::uint32_t pixel = replay().frame[i];
        const std::uint8_t rgb[3] = {
            static_cast<std::uint8_t>((pixel >> 16) & 0xFF),
            static_cast<std::uint8_t>((pixel >> 8) & 0xFF),
            static_cast<std::uint8_t>(pixel & 0xFF)};
        std::fwrite(rgb, 1, sizeof(rgb), file);
    }
    std::fclose(file);
    return true;
}

bool write_display(const char* path, const std::uint32_t* pixels, int width, int height, int pitch) {
    if (path == nullptr || pixels == nullptr || width <= 0 || height <= 0) {
        return false;
    }

    std::FILE* const file = std::fopen(path, "wb");
    if (file == nullptr) {
        return false;
    }

    // The tiled display read back the way it was written, as a binary PPM.
    std::fprintf(file, "P6\n%d %d\n255\n", width, height);
    const auto pitch_texels = static_cast<std::uint32_t>(pitch);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::uint32_t pixel = openrac_ld_u32(
                pixels + tiled_offset(
                             static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), pitch_texels
                         )
            );
            const std::uint8_t rgb[3] = {
                static_cast<std::uint8_t>((pixel >> 16) & 0xFF),
                static_cast<std::uint8_t>((pixel >> 8) & 0xFF),
                static_cast<std::uint8_t>(pixel & 0xFF)};
            std::fwrite(rgb, 1, sizeof(rgb), file);
        }
    }
    std::fclose(file);
    return true;
}

void present(std::uint32_t* pixels, int width, int height, int pitch) {
    if (!start() || pixels == nullptr || width <= 0 || height <= 0) {
        return;
    }

    // The picture's shape from the run, once: OPENRAC_SOFT_ASPECT=16:9 (or a ratio like 1.7778)
    // over the 16:9 default.
    static const float wanted_aspect = [] {
        const char* const text = std::getenv("OPENRAC_SOFT_ASPECT");
        if (text == nullptr) {
            return 0.0f;
        }
        float across = 0.0f;
        float down = 0.0f;
        if (std::sscanf(text, "%f:%f", &across, &down) == 2 && down > 0.0f) {
            return across / down;
        }
        const float ratio = std::strtof(text, nullptr);
        return ratio > 0.0f ? ratio : 0.0f;
    }();
    if (wanted_aspect > 0.0f) {
        set_picture_aspect(wanted_aspect);
    }

    Replay& r = replay();
    const bool drawn = draw_into_frame(r);
    const std::size_t pitch_words = tiled_words(pitch, height);

    // The display's memory is write-combined (xsdk_gpu_alloc): scattered stores there are what it
    // takes worst, while a sequential pass runs at gigabytes a second. So the picture is kept in
    // the host's cached memory and copied over whole, with the 32-bit stores it wants.
    const auto show = [&] { copy_to_display(pixels, r.display.data(), pitch_words); };

    // Nothing changed and the display is the same: the picture scaled before is shown again.
    if (!drawn && r.display_width == width && r.display_height == height && r.display_pitch == pitch
        && r.display.size() == pitch_words) {
        const auto began = std::chrono::steady_clock::now();
        show();
        const auto ended = std::chrono::steady_clock::now();
        if (r.frames % 120 == 1) {
            log::info(
                "replay: {} us showing the kept picture",
                std::chrono::duration_cast<std::chrono::microseconds>(ended - began).count()
            );
        }
        return;
    }

    // The picture keeps its shape in the display's middle, the sides black.
    const auto began = std::chrono::steady_clock::now();
    r.display.resize(pitch_words);
    scale_into(
        r.frame.data(), kWidth, kHeight, r.display.data(), width, height, pitch, r.picture_aspect
    );
    const Shown shown = shown_rect(width, height, r.picture_aspect);
    const auto scaled = std::chrono::steady_clock::now();
    show();

    // The picture kept for the next frame that shows the same.
    r.display_width = width;
    r.display_height = height;
    r.display_pitch = pitch;

    const auto ended = std::chrono::steady_clock::now();
    if (r.frames % 120 == 1) {
        log::info(
            "replay: {} us scaling to {}x{} ({} us into the display)",
            std::chrono::duration_cast<std::chrono::microseconds>(scaled - began).count(),
            shown.width,
            shown.height,
            std::chrono::duration_cast<std::chrono::microseconds>(ended - scaled).count()
        );
    }
}

bool present_gpu() {
#if defined(OPENRAC_GPU_PRESENT) && defined(OPENRAC_VK_GL)
    // The Vulkan raster makes the device before anything else, and the present draws on it:
    // once the raster is up, the platform display must never open the GPU too
    // (xsdk_gpu_open asserts it), so the GPU path is taken even if the present failed.
    vk_gl::Vulkan vulkan;
    if (!vk_gl::vulkan(&vulkan)) {
        return false;
    }
    (void)gpu_present_start(
        vulkan.instance, vulkan.physical, vulkan.device, vulkan.queue, vulkan.queue_family
    );
    if (!start()) {
        return true;
    }

    Replay& r = replay();
    // The display's quad samples the raster's image: no readback of the frame to the CPU.
    (void)draw_into_frame(r, false);
    if (!vk_gl::screen_sample(true)) {
        return true;
    }
    unsigned long long image = 0;
    unsigned long long view = 0;
    int layout = 0;
    int width = 0;
    int height = 0;
    if (vk_gl::screen_picture(&image, &view, &layout, &width, &height)) {
        (void)gpu_present_image(image, view, layout, width, height, r.picture_aspect);
    }
    (void)vk_gl::screen_sample(false);
    return true;
#else
    return false;
#endif
}

bool show_movie_gpu(const std::uint8_t* rgba, int width, int height) {
#if defined(OPENRAC_GPU_PRESENT) && defined(OPENRAC_VK_GL)
    vk_gl::Vulkan vulkan;
    if (!vk_gl::vulkan(&vulkan)) {
        return false;
    }
    if (!gpu_present_start(
            vulkan.instance, vulkan.physical, vulkan.device, vulkan.queue, vulkan.queue_family
        )) {
        return true;
    }

    // An empty picture leaves the display as it is; the GPU present still owns it.
    if (rgba != nullptr && width > 0 && height > 0) {
        const std::vector<std::uint32_t>& picture = movie_picture(rgba, width, height);
        (void)gpu_present_picture(picture.data(), width, height, 4.0f / 3.0f);
    }
    return true;
#else
    (void)rgba;
    (void)width;
    (void)height;
    return false;
#endif
}

void shutdown() {
    Replay& r = replay();
    r.direct.reset();
    r.started = false;
    r.failed = false;
    r.frames = 0;
    r.submitted = 0;
}

}  // namespace openrac::replay
