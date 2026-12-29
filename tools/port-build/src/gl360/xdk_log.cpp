#include "xdk_log.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#ifdef _XBOX
#include <xtl.h>
#endif

namespace xdklog {

static char g_path[260] = "game:\\openrac_d3d9.log";

void set_file(const char* path) {
    if (!path || !*path) return;
    strncpy(g_path, path, sizeof(g_path)-1);
    g_path[sizeof(g_path)-1] = 0;
}

void write(const char* msg) {
    if (!msg) return;
#ifdef _XBOX
    OutputDebugStringA(msg);
    OutputDebugStringA("\n");
    HANDLE f = CreateFileA(g_path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        SetFilePointer(f, 0, NULL, FILE_END);
        DWORD w = 0; WriteFile(f, msg, (DWORD)strlen(msg), &w, NULL);
        WriteFile(f, "\r\n", 2, &w, NULL);
        CloseHandle(f);
    }
#else
    printf("%s\n", msg);
    FILE* f = fopen(g_path, "ab");
    if (!f) f = fopen("/tmp/openrac_d3d9.log", "ab");
    if (f) { fputs(msg, f); fputs("\n", f); fclose(f); }
#endif
}

void writef(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
#ifdef _MSC_VER
    _vsnprintf(buf, sizeof(buf)-1, fmt, ap);
#else
    vsnprintf(buf, sizeof(buf)-1, fmt, ap);
#endif
    va_end(ap);
    buf[sizeof(buf)-1] = 0;
    write(buf);
}

} // namespace xdklog
