#pragma once
/* D2.2: Disc/ISO/data path resolution for XDK lane (C/C++03). */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Resolve a logical port path to an XDK filesystem path.
 * Examples:
 *   "port/pal/level_00/terrain.glb" -> "game:\port\pal\level_00\terrain.glb"
 *   "game:\\foo" / "hdd:\foo" pass through (normalized).
 * Returns 1 on success, 0 on failure/truncation.
 */
int xdk_disc_resolve(const char* logical_path, char* out, size_t out_size);

/* Convenience: open/read-at/close using resolved path (wraps openrac_file_*). */
int  xdk_disc_open(const char* logical_path, void** handle);
int  xdk_disc_read_at(void* handle, unsigned long long offset, void* buffer, unsigned size);
void xdk_disc_close(void* handle);

#ifdef __cplusplus
}
#endif
