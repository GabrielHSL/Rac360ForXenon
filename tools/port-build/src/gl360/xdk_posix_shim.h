#pragma once
/* D2.3: minimal POSIX shim/notes for XDK builds (VS2010, no POSIX).
 * This does NOT make the full port runtime compile on XDK; it documents and
 * provides small compatibility defs for isolated C++03 units.
 */
#ifdef _XBOX
#ifndef _WIN32
#define _WIN32 1
#endif
#include <xtl.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#ifndef ssize_t
typedef long ssize_t;
#endif
#ifndef MAP_FAILED
#define MAP_FAILED ((void*)-1)
#endif
#else
#include <stdint.h>
#include <stddef.h>
#endif
