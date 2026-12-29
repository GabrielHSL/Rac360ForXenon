/* SPDX-License-Identifier: GPL-3.0-or-later
 * XDK file IO adapter: same contract as xsdk_file.c but for XDK lane.
 */
#include <stdint.h>
#include <string.h>
#ifdef _XBOX
#include <xtl.h>
#endif

#define PATH_BYTES 512

static int kernel_path(const char* path, char out[PATH_BYTES])
{
    size_t n = 0;
    size_t root = 0;
    if (strchr(path, ':') == NULL) {
        static const char prefix[] = "game:\\";
        memcpy(out, prefix, sizeof(prefix) - 1);
        n = sizeof(prefix) - 1;
        root = n;
    }
    for (const char* at = path; *at != '\0';) {
        const char* end = at;
        while (*end != '\0' && *end != '/' && *end != '\\') end++;
        const size_t length = (size_t)(end - at);
        if (length == 0 || (length == 1 && at[0] == '.')) {
        } else if (length == 2 && at[0] == '.' && at[1] == '.') {
            while (n > root && out[n - 1] != '\\') n--;
            if (n > root) n--;
        } else {
            if (n > 0 && out[n - 1] != '\\') {
                if (n + 1 >= PATH_BYTES) return -1;
                out[n++] = '\\';
            }
            if (n + length >= PATH_BYTES) return -1;
            memcpy(out + n, at, length);
            n += length;
            if (root == 0) root = n + 1;
        }
        at = (*end != '\0') ? end + 1 : end;
    }
    out[n] = '\0';
    return 0;
}

extern "C" int openrac_file_open(const char* path, void** handle)
{
#ifdef _XBOX
    char resolved[PATH_BYTES];
    if (path == NULL || handle == NULL || kernel_path(path, resolved) != 0) return -1;
    HANDLE f = CreateFileA(resolved, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return -1;
    *handle = (void*)f;
    return 0;
#else
    (void)path; (void)handle; return -1;
#endif
}

extern "C" int openrac_file_read_at(void* handle, unsigned long long offset, void* buffer, unsigned size)
{
#ifdef _XBOX
    if (!handle || !buffer) return -1;
    HANDLE f = (HANDLE)handle;
    LARGE_INTEGER li; li.QuadPart = (LONGLONG)offset;
    LONG hi = li.HighPart;
    DWORD pos = SetFilePointer(f, li.LowPart, &hi, FILE_BEGIN);
    if (pos == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR) return -1;
    DWORD rd = 0;
    BOOL ok = ReadFile(f, buffer, (DWORD)size, &rd, NULL);
    if (!ok) return -1;
    return rd == size ? 0 : -1;
#else
    (void)handle; (void)offset; (void)buffer; (void)size; return -1;
#endif
}

extern "C" void openrac_file_close(void* handle)
{
#ifdef _XBOX
    if (handle) CloseHandle((HANDLE)handle);
#else
    (void)handle;
#endif
}
