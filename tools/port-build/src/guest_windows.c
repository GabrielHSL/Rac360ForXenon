/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * The guest's address space in windows, for a 32-bit host: the port on the PC
 * reserves 4 GB so that any guest address is base + address (guest.h), which
 * the Xenon's 32-bit address space cannot hold. Each region the game uses is a
 * window onto host memory here, and an address outside them is refused.
 *
 * The same model as rac::guest::GuestWindow (platform/), in C because guest.h
 * is C. The windows share host memory for the PS2's cached/uncached aliases.
 */

#include <stdio.h>

#include "openrac/guest.h"

#define OPENRAC_MAX_WINDOWS 16

typedef struct {
    uint32_t base;   /* The first guest address. */
    uint32_t size;   /* Its size in bytes. */
    uint8_t *host;   /* Where it lives in the host's memory. */
} OpenracWindow;

static OpenracWindow g_windows[OPENRAC_MAX_WINDOWS];
static int g_window_count;

/* Main RAM's host bytes, for the inlined fast path in guest.h (its size is
 * the runtime's openrac_guest_ram_size). */
uint8_t *openrac_guest_ram;

/* Maps `size` bytes of guest addresses from `base` onto `host`. Returns 0 (and
 * maps nothing) when the range is empty, wraps, overlaps another window, or
 * the table is full. Two windows may share `host` (the RAM aliases). */
int openrac_guest_map(uint32_t base, uint32_t size, void *host)
{
    if (size == 0 || host == NULL || g_window_count == OPENRAC_MAX_WINDOWS)
        return 0;
    /* The range must not wrap around the 32-bit space. */
    if (size - 1 > 0xFFFFFFFFu - base)
        return 0;
    const uint64_t end = (uint64_t)base + size;
    for (int i = 0; i < g_window_count; i++) {
        const uint64_t window_end = (uint64_t)g_windows[i].base + g_windows[i].size;
        if (base < window_end && g_windows[i].base < end)
            return 0; /* overlaps a window already there */
    }
    g_windows[g_window_count] = (OpenracWindow){base, size, (uint8_t *)host};
    g_window_count++;
    if (base == 0)
        openrac_guest_ram = (uint8_t *)host;
    return 1;
}

/* The host address of a guest address outside main RAM, or NULL where nothing
 * is mapped. guest.h inlines main RAM's own translation. */
void *openrac_guest_translate_slow(gaddr address)
{
    for (int i = 0; i < g_window_count; i++) {
        const OpenracWindow *w = &g_windows[i];
        /* Unsigned arithmetic: in the window exactly when the difference is
         * smaller than its size, no overflow test needed. */
        if (address - w->base < w->size)
            return w->host + (address - w->base);
    }
    /* A refused address is why a game pointer went bad: say which one, a few
     * times, with the windows as they are (a level load or a movie may have
     * changed them). */
    {
        static int refused = 0;
        if (refused < 8) {
            refused++;
            fprintf(stderr, "guest address %08x is in no window (%d mapped):", address, g_window_count);
            for (int i = 0; i < g_window_count; i++)
                fprintf(stderr, " [%08x+%08x]", g_windows[i].base, g_windows[i].size);
            fprintf(stderr, "\n");
        }
    }
    return NULL;
}

/* The guest address of a host pointer in the windows, or 0 when there is
 * none. An address seen through an alias gives the first window's address
 * (the cached one, as the map lists it first). */
gaddr openrac_guest_address(const void *pointer)
{
    const uint8_t *p = (const uint8_t *)pointer;
    for (int i = 0; i < g_window_count; i++) {
        const OpenracWindow *w = &g_windows[i];
        if (p >= w->host && p < w->host + w->size)
            return w->base + (gaddr)(p - w->host);
    }
    return 0;
}

/* Unmaps every window. */
void openrac_guest_unmap_all(void)
{
    g_window_count = 0;
    openrac_guest_ram = NULL;
}
