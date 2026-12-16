/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * A shim for the Xbox 360 build: the console's C library has no <endian.h>,
 * which Luau includes on a big-endian host. The 360's PowerPC is big-endian,
 * so a conversion to little endian swaps the bytes and one to big endian keeps
 * them. It is only on the include path of the 360 build
 * (tools/port-build/README.md); the PC build uses the system's.
 */
#ifndef RAC_SHIM_ENDIAN_H
#define RAC_SHIM_ENDIAN_H

#include <stdint.h>

#define htobe16(x) ((uint16_t)(x))
#define htobe32(x) ((uint32_t)(x))
#define htobe64(x) ((uint64_t)(x))

#define htole16(x) ((uint16_t)__builtin_bswap16((uint16_t)(x)))
#define htole32(x) ((uint32_t)__builtin_bswap32((uint32_t)(x)))
#define htole64(x) ((uint64_t)__builtin_bswap64((uint64_t)(x)))

#define be16toh(x) ((uint16_t)(x))
#define be32toh(x) ((uint32_t)(x))
#define be64toh(x) ((uint64_t)(x))

#define le16toh(x) ((uint16_t)__builtin_bswap16((uint16_t)(x)))
#define le32toh(x) ((uint32_t)__builtin_bswap32((uint32_t)(x)))
#define le64toh(x) ((uint64_t)__builtin_bswap64((uint64_t)(x)))

#endif
