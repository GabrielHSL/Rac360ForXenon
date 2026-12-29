#include "xdk_guest_mem.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static XdkGuestWindow g_windows[XDK_GUEST_MAX_WINDOWS];
static int g_window_count = 0;
static uint8_t* g_guest_ram = NULL;

static int is_be_host(void) {
    union { uint32_t i; unsigned char c[4]; } u; u.i = 1; return u.c[0] == 0;
}
static uint16_t bswap16v(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }
static uint32_t bswap32v(uint32_t v) {
    return ((v & 0xFF000000u) >> 24) | ((v & 0x00FF0000u) >> 8) |
           ((v & 0x0000FF00u) << 8)  | ((v & 0x000000FFu) << 24);
}

int xdk_guest_map(xdk_gaddr base, uint32_t size, void* host) {
    if (size == 0 || host == NULL || g_window_count == XDK_GUEST_MAX_WINDOWS) return 0;
    if (size - 1 > 0xFFFFFFFFu - base) return 0;
    uint64_t end = (uint64_t)base + size;
    for (int i = 0; i < g_window_count; i++) {
        uint64_t we = (uint64_t)g_windows[i].base + g_windows[i].size;
        if (base < we && g_windows[i].base < end) return 0;
    }
    g_windows[g_window_count].base = base;
    g_windows[g_window_count].size = size;
    g_windows[g_window_count].host = (uint8_t*)host;
    g_window_count++;
    if (base == 0) g_guest_ram = (uint8_t*)host;
    return 1;
}

void xdk_guest_unmap_all(void) {
    g_window_count = 0;
    g_guest_ram = NULL;
}

void* xdk_guest_translate(xdk_gaddr address) {
    /* fast path RAM */
    /* no fixed ram size known here; windows handle it */
    for (int i = 0; i < g_window_count; i++) {
        XdkGuestWindow* w = &g_windows[i];
        if (address - w->base < w->size) return w->host + (address - w->base);
    }
    return NULL;
}

xdk_gaddr xdk_guest_address(const void* pointer) {
    const uint8_t* p = (const uint8_t*)pointer;
    for (int i = 0; i < g_window_count; i++) {
        XdkGuestWindow* w = &g_windows[i];
        if (p >= w->host && p < w->host + w->size) return w->base + (xdk_gaddr)(p - w->host);
    }
    return 0;
}

void* xdk_guest_alloc_ram(uint32_t size_bytes) {
    if (size_bytes == 0) return NULL;
#ifdef _XBOX
    void* p = malloc(size_bytes);
#else
    void* p = malloc(size_bytes);
#endif
    if (p) memset(p, 0, size_bytes);
    return p;
}

void xdk_guest_free_ram(void* p) {
    if (p) free(p);
}

uint8_t xdk_guest_load_u8(xdk_gaddr a) {
    uint8_t* p = (uint8_t*)xdk_guest_translate(a);
    return p ? *p : 0;
}
uint16_t xdk_guest_load_u16(xdk_gaddr a) {
    uint8_t* p = (uint8_t*)xdk_guest_translate(a);
    if (!p) return 0;
    uint16_t v; memcpy(&v, p, 2);
    return is_be_host() ? bswap16v(v) : v;
}
uint32_t xdk_guest_load_u32(xdk_gaddr a) {
    uint8_t* p = (uint8_t*)xdk_guest_translate(a);
    if (!p) return 0;
    uint32_t v; memcpy(&v, p, 4);
    return is_be_host() ? bswap32v(v) : v;
}
void xdk_guest_store_u8(xdk_gaddr a, uint8_t v) {
    uint8_t* p = (uint8_t*)xdk_guest_translate(a); if (p) *p = v;
}
void xdk_guest_store_u16(xdk_gaddr a, uint16_t v) {
    uint8_t* p = (uint8_t*)xdk_guest_translate(a); if (!p) return;
    uint16_t s = is_be_host() ? bswap16v(v) : v; memcpy(p, &s, 2);
}
void xdk_guest_store_u32(xdk_gaddr a, uint32_t v) {
    uint8_t* p = (uint8_t*)xdk_guest_translate(a); if (!p) return;
    uint32_t s = is_be_host() ? bswap32v(v) : v; memcpy(p, &s, 4);
}
