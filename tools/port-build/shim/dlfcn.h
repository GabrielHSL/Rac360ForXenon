/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * A shim for the Xbox 360 build: the console has no dynamic loading
 * (dlfcn), so the port's crash handler gets stubs. It is only on the include
 * path of the 360 build (tools/port-build/README.md); the PC build uses the
 * system's.
 */
#ifndef RAC_SHIM_DLFCN_H
#define RAC_SHIM_DLFCN_H

#ifdef __cplusplus
extern "C" {
#endif

#define RTLD_LAZY 0
#define RTLD_NOW 0
#define RTLD_LOCAL 0

typedef struct {
    const char *dli_fname;
    void *dli_fbase;
    const char *dli_sname;
    void *dli_saddr;
} Dl_info;

static inline void *dlopen(const char *file, int mode) {
    (void)file;
    (void)mode;
    return 0;
}

static inline void *dlsym(void *handle, const char *name) {
    (void)handle;
    (void)name;
    return 0;
}

static inline int dlclose(void *handle) {
    (void)handle;
    return 0;
}

static inline char *dlerror(void) {
    return (char *)"no dynamic loading on the console";
}

/* No loaded library to name: the crash report says so. */
static inline int dladdr(const void *address, Dl_info *info) {
    (void)address;
    (void)info;
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif
