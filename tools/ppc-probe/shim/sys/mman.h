/* A shim for the 32-bit probe: the host mapping calls the 360 runtime would replace. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define PROT_NONE 0
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FIXED 0x10
#define MAP_ANONYMOUS 0x20
#define MAP_FAILED ((void *)-1)
void *mmap(void *addr, size_t length, int prot, int flags, int fd, long offset);
int munmap(void *addr, size_t length);
int mprotect(void *addr, size_t length, int prot);
int memfd_create(const char *name, unsigned int flags);
#define MAP_NORESERVE 0x4000
int shm_open(const char *name, int oflag, unsigned int mode);
int shm_unlink(const char *name);
