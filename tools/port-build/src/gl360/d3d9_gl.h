// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// D3D9 backend of openrac::gl for the Xbox 360 XDK lane (ADR-014).
// Same role as vk_gl.cpp/soft_gl.cpp: the GL the port's direct renderer calls,
// carried out with real D3D9 (XDK) so the Xenos draws through the official API.
//
// This is the "DirectX renderer" path: it bypasses the libxenon/vulkan4xenon
// limitation by compiling against the official XDK D3D9 headers/libs.
// Only the subset the direct renderer needs is implemented; unimplemented entry
// points are no-ops with a debug log (never silently wrong pixels).

#pragma once

#include <stdint.h>

namespace openrac { namespace d3d9_gl {

// The surface glReadPixels/glViewport/glScissor and the default framebuffer use, in pixels.
void set_screen(int width, int height);

// Present the backbuffer (for smoke tests / direct display).
void present();

// Destroys the D3D9 device and every object; the next GL call recreates it.
void shutdown();

} } // namespace openrac::d3d9_gl
