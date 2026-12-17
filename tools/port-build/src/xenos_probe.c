/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * The first slice of the 360 renderer (path C, docs/10-arquitetura/RENDERER-360.md): one triangle
 * drawn by the Xenos from our own code and shown by the console's display. It proves the shader
 * load, the vertex fetch, the draw and the resolve that the port's renderer backend will use.
 *
 * Adapted from the xsdk's tests/test_triangle.c (MIT, the xsdk contributors), with its shader
 * microcode in xenos_probe_shaders.h.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "shaders/direct360_shaders.h"
#include "xsdk/display.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/shader.h"
#include "xsdk/thread.h"

enum {
	WIDTH = 1280,
	HEIGHT = 720,
	BUFFERS = 2,
	FRAMES = 600,
	FRAME_MS = 16,
	FENCE_TIMEOUT_MS = 1000,
	CLEAR_ARGB = 0xFF202020,
	VERTEX_FLOATS = 12,
	STRIDE_BYTES = VERTEX_FLOATS * 4,
};

/* direct360.vert's inputs: position in clip space, stq, the chip's colour, fog. */
static const float triangle[3][VERTEX_FLOATS] = {
	{ 0.0f, 0.75f, 0.0f, 1.0f, 0.5f, 0.5f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f },
	{ -0.75f, -0.75f, 0.0f, 1.0f, 0.5f, 0.9f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f },
	{ 0.75f, -0.75f, 0.0f, 1.0f, 0.9f, 0.5f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
};

/* The usages xsc gives each location: 0 is POSITION, 1 COLOR, 2 TEXCOORD, then TEXCOORD 1... */
static const XsdkVertexElement layout[] = {
	{ .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 0 },
	{ .usage = XSDK_USAGE_COLOR, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 16 },
	{ .usage = XSDK_USAGE_TEXCOORD, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 32 },
	{ .usage = XSDK_USAGE_TEXCOORD, .usage_index = 1, .format = XSDK_VERTEX_FLOAT1, .offset_bytes = 44 },
};

/* The triangle's vertices in GPU memory, or NULL. */
static volatile uint32_t *upload_triangle(void)
{
	volatile uint32_t *const vertices = xsdk_gpu_alloc(sizeof triangle);
	if (!vertices)
		return NULL;
	uint32_t words[sizeof triangle / 4];
	memcpy(words, triangle, sizeof triangle);
	for (uint32_t i = 0; i < sizeof triangle / 4; i++)
		vertices[i] = words[i];
	__asm__ volatile("sync" ::: "memory");
	xsdk_gpu_invalidate(xsdk_gpu_address(vertices), sizeof triangle);
	return vertices;
}

int main(void)
{
	xsdk_log_write("probe: the Xenos triangle");

	const NTSTATUS status = xsdk_gpu_open();
	if (!NT_SUCCESS(status)) {
		xsdk_log_write("probe: GPU open failed: 0x%08X", (unsigned)status);
		return 1;
	}

	uint32_t width = 0;
	uint32_t height = 0;
	const bool has_display = NT_SUCCESS(xsdk_display_open(XSDK_DISPLAY_720P, &width, &height));
	xsdk_log_write("probe: display %s, %ux%u", has_display ? "open" : "missing", (unsigned)width,
		(unsigned)height);

	XsdkShader vertex = { .microcode = NULL };
	XsdkShader pixel = { .microcode = NULL };
	const bool loaded =
		NT_SUCCESS(xsdk_shader_load(&vertex, direct360_vertex, sizeof direct360_vertex)) &&
		NT_SUCCESS(xsdk_shader_load(&pixel, direct360_pixel, sizeof direct360_pixel));
	const bool patched = loaded &&
		NT_SUCCESS(xsdk_shader_set_vertex_layout(
			&vertex, layout, sizeof layout / sizeof layout[0], (const uint32_t[]){ STRIDE_BYTES }));
	xsdk_log_write("probe: shaders %s", patched ? "loaded and patched" : "not loaded");

	/* The literal constants the shaders read: a register left unwritten holds 0. */
	if (loaded) {
		for (uint32_t i = 0; i < DIRECT360_VERTEX_LITERALS; i++) {
			xsdk_gpu_set_vertex_constants(direct360_vertex_literals[i].reg, direct360_vertex_literals[i].values, 1);
		}
		for (uint32_t i = 0; i < DIRECT360_PIXEL_LITERALS; i++) {
			xsdk_gpu_set_pixel_constants(direct360_pixel_literals[i].reg, direct360_pixel_literals[i].values, 1);
		}
	}
	volatile uint32_t *const vertices = upload_triangle();
	const uint32_t buffer_bytes = xsdk_gpu_resolve_bytes(WIDTH, HEIGHT);
	volatile uint32_t *const buffers[BUFFERS] = { xsdk_gpu_alloc(buffer_bytes), xsdk_gpu_alloc(buffer_bytes) };

	if (patched && vertices && buffers[0] && buffers[1]) {
		bool fences_landed = true;
		for (uint32_t frame = 0; frame < FRAMES && fences_landed; frame++) {
			volatile uint32_t *const buffer = buffers[frame % BUFFERS];
			const uint32_t address = xsdk_gpu_address(buffer);
			xsdk_gpu_set_target(WIDTH, HEIGHT);
			xsdk_gpu_set_shaders(&vertex, &pixel);
			xsdk_gpu_set_vertices(0, xsdk_gpu_address(vertices), sizeof triangle);
			xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, 3);
			xsdk_gpu_resolve(address, WIDTH, HEIGHT, CLEAR_ARGB);
			fences_landed = NT_SUCCESS(xsdk_gpu_wait(xsdk_gpu_fence(), FENCE_TIMEOUT_MS));
			if (has_display)
				(void)xsdk_display_show(address, WIDTH);
			(void)xsdk_thread_sleep(FRAME_MS);
		}
		xsdk_log_write("probe: %u frames, fences %s", (unsigned)FRAMES, fences_landed ? "landed" : "missed");
	}

	xsdk_display_close();
	for (uint32_t i = 0; i < BUFFERS; i++)
		xsdk_gpu_free(buffers[i]);
	xsdk_gpu_free(vertices);
	xsdk_shader_free(&pixel);
	xsdk_shader_free(&vertex);
	(void)xsdk_gpu_close();
	xsdk_log_write("probe: done");
	return 0;
}
