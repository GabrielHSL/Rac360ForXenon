/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * A shim for the Xbox 360 build: no backtrace (execinfo), so the port's crash
 * handler gets stubs. Only on the 360 build's include path
 * (tools/port-build/README.md).
 */
#ifndef RAC_SHIM_EXECINFO_H
#define RAC_SHIM_EXECINFO_H

#ifdef __cplusplus
extern "C" {
#endif

static inline int backtrace(void **buffer, int size) {
    (void)buffer;
    (void)size;
    return 0;
}

static inline char **backtrace_symbols(void *const *buffer, int size) {
    (void)buffer;
    (void)size;
    return 0;
}

static inline void backtrace_symbols_fd(void *const *buffer, int size, int fd) {
    (void)buffer;
    (void)size;
    (void)fd;
}

#ifdef __cplusplus
}
#endif

#endif
