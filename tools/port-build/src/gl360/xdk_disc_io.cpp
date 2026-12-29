#include "xdk_disc_io.h"
#include <string.h>
#include <stdio.h>

extern "C" int openrac_file_open(const char* path, void** handle);
extern "C" int openrac_file_read_at(void* handle, unsigned long long offset, void* buffer, unsigned size);
extern "C" void openrac_file_close(void* handle);

static int starts_with(const char* s, const char* pfx) {
    while (*pfx) { if (*s++ != *pfx++) return 0; }
    return 1;
}

int xdk_disc_resolve(const char* logical_path, char* out, size_t out_size) {
    if (!logical_path || !out || out_size < 8) return 0;
    out[0] = 0;
    const char* src = logical_path;
    char tmp[512];
    size_t n = 0;

    /* Pass through device paths */
    if (starts_with(src, "game:") || starts_with(src, "hdd:") || starts_with(src, "dvd:")) {
        /* normalize slashes */
    } else {
        /* default to game:\ */
        const char* prefix = "game:\\";
        while (*prefix && n + 1 < sizeof(tmp)) tmp[n++] = *prefix++;
        /* skip leading ./ or / */
        while (*src == '/' || (*src == '.' && (src[1] == '/' || src[1] == '\\'))) {
            if (*src == '.') src++;
            src++;
        }
        while (*src && n + 1 < sizeof(tmp)) {
            char c = *src++;
            if (c == '/') c = '\\';
            tmp[n++] = c;
        }
        tmp[n] = 0;
        if (n + 1 > out_size) return 0;
        memcpy(out, tmp, n + 1);
        return 1;
    }

    /* normalize pass-through */
    while (*src && n + 1 < sizeof(tmp)) {
        char c = *src++;
        if (c == '/') c = '\\';
        tmp[n++] = c;
    }
    tmp[n] = 0;
    if (n + 1 > out_size) return 0;
    memcpy(out, tmp, n + 1);
    return 1;
}

int xdk_disc_open(const char* logical_path, void** handle) {
    char resolved[512];
    if (!xdk_disc_resolve(logical_path, resolved, sizeof(resolved))) return -1;
    return openrac_file_open(resolved, handle);
}

int xdk_disc_read_at(void* handle, unsigned long long offset, void* buffer, unsigned size) {
    return openrac_file_read_at(handle, offset, buffer, size);
}

void xdk_disc_close(void* handle) {
    openrac_file_close(handle);
}
