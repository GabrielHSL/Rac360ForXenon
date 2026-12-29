#pragma once
/* D2.1: XDK guest memory backend (32-bit window model, no mmap/POSIX).
 * Model A: bytes are stored in guest LE layout; accessors swap on BE host when needed.
 */
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t xdk_gaddr;

typedef struct {
    xdk_gaddr base;
    uint32_t size;
    uint8_t* host;
} XdkGuestWindow;

enum { XDK_GUEST_MAX_WINDOWS = 24 };

int  xdk_guest_map(xdk_gaddr base, uint32_t size, void* host);
void xdk_guest_unmap_all(void);
void* xdk_guest_translate(xdk_gaddr address);
xdk_gaddr xdk_guest_address(const void* pointer);

/* Guest RAM backing (32MB typical). Returns host pointer or NULL. */
void* xdk_guest_alloc_ram(uint32_t size_bytes);
void  xdk_guest_free_ram(void* p);

/* BE-safe accessors (swap on big-endian host). */
uint8_t  xdk_guest_load_u8(xdk_gaddr a);
uint16_t xdk_guest_load_u16(xdk_gaddr a);
uint32_t xdk_guest_load_u32(xdk_gaddr a);
void     xdk_guest_store_u8(xdk_gaddr a, uint8_t v);
void     xdk_guest_store_u16(xdk_gaddr a, uint16_t v);
void     xdk_guest_store_u32(xdk_gaddr a, uint32_t v);

#ifdef __cplusplus
}
#endif
