#pragma once
/* D2.4: compat helpers for MSVC/VS2010 XDK builds. */
#include <stdint.h>

#ifdef _MSC_VER
#include <stdlib.h>
#ifndef __builtin_bswap16
static __inline unsigned short __builtin_bswap16(unsigned short x) { return (unsigned short)_byteswap_ushort(x); }
#endif
#ifndef __builtin_bswap32
static __inline unsigned long __builtin_bswap32(unsigned long x) { return (unsigned long)_byteswap_ulong(x); }
#endif
#ifndef __builtin_bswap64
static __inline unsigned __int64 __builtin_bswap64(unsigned __int64 x) { return (unsigned __int64)_byteswap_uint64(x); }
#endif
#ifndef __builtin_isinf
#include <float.h>
#define __builtin_isinf(x) (!_finite((double)(x)) && !_isnan((double)(x)))
#endif
#endif
