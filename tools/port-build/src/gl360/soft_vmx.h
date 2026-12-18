// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The vector helpers of the software rasteriser's hot loops (soft_raster.cpp): a small subset of
// Altivec, written once and compiled two ways. On the 360 (__ALTIVEC__) they are the chip's own
// instructions; on the host they are an element-wise emulation over GCC vector types, so the
// same kernel source runs on both and the host can check the vector path against the scalar one.
// g_use_vmx chooses at run time (on in the 360 build, off on the host unless a test turns it on).

#pragma once

#include <cstdint>

#if defined(__ALTIVEC__)
#include <altivec.h>
#endif

namespace openrac::soft::vmx {

#if defined(__ALTIVEC__)

using V4f = __vector float;
using V4i = __vector int;
using V4u = __vector unsigned int;
using V8i16 = __vector short;
using V8u16 = __vector unsigned short;
using V16u8 = __vector unsigned char;

inline V4f load4f(const float* p) {
    return vec_perm(vec_ld(0, p), vec_ld(16, p), vec_lvsl(0, p));
}

inline void store4f(float* p, V4f v) {
    const V16u8 shift = vec_lvsr(0, p);
    const V16u8 before = vec_ld(0, reinterpret_cast<const V16u8*>(p));
    const V16u8 after = vec_ld(16, reinterpret_cast<const V16u8*>(p));
    vec_st(vec_perm(before, reinterpret_cast<V16u8>(v), shift), 0, reinterpret_cast<V16u8*>(p));
    vec_st(vec_perm(reinterpret_cast<V16u8>(v), after, shift), 16, reinterpret_cast<V16u8*>(p));
}

inline V4u load4u(const std::uint32_t* p) {
    return reinterpret_cast<V4u>(vec_perm(vec_ld(0, p), vec_ld(16, p), vec_lvsl(0, p)));
}

inline void store4u(std::uint32_t* p, V4u v) {
    const V16u8 shift = vec_lvsr(0, p);
    const V16u8 before = vec_ld(0, reinterpret_cast<const V16u8*>(p));
    const V16u8 after = vec_ld(16, reinterpret_cast<const V16u8*>(p));
    vec_st(vec_perm(before, reinterpret_cast<V16u8>(v), shift), 0, reinterpret_cast<V16u8*>(p));
    vec_st(vec_perm(reinterpret_cast<V16u8>(v), after, shift), 16, reinterpret_cast<V16u8*>(p));
}

inline V4f splat4f(float x) { return vec_splats(x); }
inline V4i splat4i(int x) { return vec_splats(x); }
inline V4u splat4u(unsigned x) { return reinterpret_cast<V4u>(vec_splats(static_cast<int>(x))); }
inline V8u16 splat8u16(unsigned short x) { return vec_splats(x); }

inline V4f add(V4f a, V4f b) { return vec_add(a, b); }
inline V4f sub(V4f a, V4f b) { return vec_sub(a, b); }
// A plain multiply: the fused multiply-add with zero is one rounding, as the scalar product is.
inline V4f mul(V4f a, V4f b) { return vec_madd(a, b, vec_splats(0.0f)); }
inline V4f min4(V4f a, V4f b) { return vec_min(a, b); }
inline V4f max4(V4f a, V4f b) { return vec_max(a, b); }
inline V4u min4u(V4u a, V4u b) { return vec_min(a, b); }
inline V4u and4u(V4u a, V4u b) { return vec_and(a, b); }
inline V4u add4u(V4u a, V4u b) { return vec_add(a, b); }
inline V4u sub4u(V4u a, V4u b) { return vec_sub(a, b); }
inline V4u sl32(V4u a, unsigned n) { return vec_sl(a, vec_splats(n)); }
// The C cast: truncation toward zero (vec_trunc first: the hardware's convert
// is then exact whatever its rounding), and the reverse.
inline V4i ftoi(V4f a) { return vec_cts(vec_trunc(a), 0); }
inline V4f itof(V4i a) { return vec_ctf(a, 0); }
inline V4i cmpgt(V4f a, V4f b) { return reinterpret_cast<V4i>(vec_cmpgt(a, b)); }
inline V4i cmpeq(V4f a, V4f b) { return reinterpret_cast<V4i>(vec_cmpeq(a, b)); }
inline V4i and4(V4i a, V4i b) { return vec_and(a, b); }
inline V4i or4(V4i a, V4i b) { return vec_or(a, b); }
inline V4i add4i(V4i a, V4i b) { return vec_add(a, b); }
inline V4i not4(V4i a) { return vec_nor(a, a); }
inline V4f select4(V4i mask, V4f a, V4f b) { return vec_sel(b, a, reinterpret_cast<V4u>(mask)); }
inline V4u select4u(V4i mask, V4u a, V4u b) { return vec_sel(b, a, reinterpret_cast<V4u>(mask)); }
inline bool any4(V4i a) { return vec_any_ne(a, vec_splats(0)) != 0; }
inline bool all4(V4i a) { return vec_all_ne(a, vec_splats(0)) != 0; }
// Bytes interleaved into 16-bit lanes, `a` the high byte of each and `b` the low (big-endian):
// expand a byte vector with mergeh(zero, bytes).
inline V8u16 mergeh(V16u8 a, V16u8 b) { return reinterpret_cast<V8u16>(vec_mergeh(a, b)); }
inline V8u16 mergel(V16u8 a, V16u8 b) { return reinterpret_cast<V8u16>(vec_mergel(a, b)); }
inline V8u16 add16(V8u16 a, V8u16 b) { return vec_add(a, b); }
inline V8u16 sub16(V8u16 a, V8u16 b) { return vec_sub(a, b); }
inline V8u16 min16(V8u16 a, V8u16 b) { return vec_min(a, b); }
inline V16u8 pack(V8u16 a, V8u16 b) { return vec_pack(a, b); }
inline V8u16 sr16(V8u16 a, unsigned n) { return vec_sr(a, vec_splats(static_cast<unsigned short>(n))); }
inline V4u sr32(V4u a, unsigned n) { return vec_sr(a, vec_splats(n)); }
inline V4u mule(V8u16 a, V8u16 b) { return vec_mule(a, b); }
inline V4u mulo(V8u16 a, V8u16 b) { return vec_mulo(a, b); }
// a*b + c in 16-bit lanes, modulo 65536 (the chip's vmladduhm).
inline V8u16 mladd16(V8u16 a, V8u16 b, V8u16 c) { return vec_mladd(a, b, c); }
inline int extract_i(V4i v, int i) {
    int lanes[4];
    vec_st(v, 0, lanes);
    return lanes[i];
}
inline float extract_f(V4f v, int i) {
    float lanes[4];
    vec_st(v, 0, lanes);
    return lanes[i];
}
inline V8u16 pack32(V4u a, V4u b) {
    return reinterpret_cast<V8u16>(vec_pack(reinterpret_cast<V4i>(a), reinterpret_cast<V4i>(b)));
}
inline V16u8 perm(V16u8 a, V16u8 b, V16u8 index) { return vec_perm(a, b, index); }
inline V8u16 perm16(V8u16 a, V8u16 b, V16u8 index) {
    return reinterpret_cast<V8u16>(
        vec_perm(reinterpret_cast<V16u8>(a), reinterpret_cast<V16u8>(b), index)
    );
}


#else  // the host: the same operations, one element at a time

using V4f = float __attribute__((vector_size(16)));
using V4i = int __attribute__((vector_size(16)));
using V4u = unsigned int __attribute__((vector_size(16)));
using V8i16 = short __attribute__((vector_size(16)));
using V8u16 = unsigned short __attribute__((vector_size(16)));
using V16u8 = unsigned char __attribute__((vector_size(16)));

inline V4f load4f(const float* p) {
    V4f v;
    for (int i = 0; i < 4; ++i) v[i] = p[i];
    return v;
}

inline void store4f(float* p, V4f v) {
    for (int i = 0; i < 4; ++i) p[i] = v[i];
}

inline V4u load4u(const std::uint32_t* p) {
    V4u v;
    for (int i = 0; i < 4; ++i) v[i] = p[i];
    return v;
}

inline void store4u(std::uint32_t* p, V4u v) {
    for (int i = 0; i < 4; ++i) p[i] = v[i];
}

inline V4f splat4f(float x) { return V4f{x, x, x, x}; }
inline V4i splat4i(int x) { return V4i{x, x, x, x}; }
inline V4u splat4u(unsigned x) { return V4u{x, x, x, x}; }
inline V8u16 splat8u16(unsigned short x) { return V8u16{x, x, x, x, x, x, x, x}; }

inline V4f add(V4f a, V4f b) { return a + b; }
inline V4f sub(V4f a, V4f b) { return a - b; }
inline V4f mul(V4f a, V4f b) { return a * b; }
inline V4f min4(V4f a, V4f b) {
    V4f out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] < b[i] ? a[i] : b[i];
    return out;
}
inline V4f max4(V4f a, V4f b) {
    V4f out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] > b[i] ? a[i] : b[i];
    return out;
}
inline V4u min4u(V4u a, V4u b) {
    V4u out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] < b[i] ? a[i] : b[i];
    return out;
}
inline V4u and4u(V4u a, V4u b) {
    V4u out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] & b[i];
    return out;
}
inline V4u add4u(V4u a, V4u b) {
    V4u out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] + b[i];
    return out;
}
inline V4u sub4u(V4u a, V4u b) {
    V4u out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] - b[i];
    return out;
}
inline V4u sl32(V4u a, unsigned n) {
    V4u out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] << n;
    return out;
}
inline V4i ftoi(V4f a) {
    V4i out;
    for (int i = 0; i < 4; ++i) out[i] = static_cast<int>(a[i]);  // truncates, as the C cast
    return out;
}
inline V4f itof(V4i a) {
    V4f out;
    for (int i = 0; i < 4; ++i) out[i] = static_cast<float>(a[i]);
    return out;
}
inline V4i cmpgt(V4f a, V4f b) { return a > b; }
inline V4i cmpeq(V4f a, V4f b) { return a == b; }
inline V4i and4(V4i a, V4i b) { return a & b; }
inline V4i or4(V4i a, V4i b) { return a | b; }
inline V4i add4i(V4i a, V4i b) { return a + b; }
inline V4i not4(V4i a) { return ~a; }
inline V4f select4(V4i mask, V4f a, V4f b) {
    return reinterpret_cast<V4f>((reinterpret_cast<V4i>(a) & mask) | (reinterpret_cast<V4i>(b) & ~mask));
}
inline V4u select4u(V4i mask, V4u a, V4u b) {
    return reinterpret_cast<V4u>((reinterpret_cast<V4i>(a) & mask) | (reinterpret_cast<V4i>(b) & ~mask));
}
inline bool any4(V4i a) {
    for (int i = 0; i < 4; ++i) if (a[i] != 0) return true;
    return false;
}
inline bool all4(V4i a) {
    for (int i = 0; i < 4; ++i) if (a[i] == 0) return false;
    return true;
}

// Bytes interleaved into 16-bit lanes, `a` the high byte of each and `b` the low (big-endian).
inline V8u16 mergeh(V16u8 a, V16u8 b) {
    V8u16 out = {};
    for (int i = 0; i < 8; ++i) out[i] = static_cast<unsigned short>((static_cast<unsigned>(a[i]) << 8) | b[i]);
    return out;
}
inline V8u16 mergel(V16u8 a, V16u8 b) {
    V8u16 out = {};
    for (int i = 0; i < 8; ++i) out[i] = static_cast<unsigned short>((static_cast<unsigned>(a[i + 8]) << 8) | b[i + 8]);
    return out;
}
// 16-bit lanes saturated back to bytes, the low half from `a`, the high from `b`.
inline V16u8 pack(V8u16 a, V8u16 b) {
    V16u8 out;
    for (int i = 0; i < 8; ++i) out[i] = a[i] > 255 ? 255 : static_cast<unsigned char>(a[i]);
    for (int i = 0; i < 8; ++i) out[i + 8] = b[i] > 255 ? 255 : static_cast<unsigned char>(b[i]);
    return out;
}
inline V8u16 add16(V8u16 a, V8u16 b) {
    V8u16 out = {};
    for (int i = 0; i < 8; ++i) out[i] = static_cast<unsigned short>(a[i] + b[i]);
    return out;
}
inline V8u16 sub16(V8u16 a, V8u16 b) {
    V8u16 out = {};
    for (int i = 0; i < 8; ++i) out[i] = static_cast<unsigned short>(a[i] - b[i]);
    return out;
}
inline V8u16 min16(V8u16 a, V8u16 b) {
    V8u16 out = {};
    for (int i = 0; i < 8; ++i) out[i] = a[i] < b[i] ? a[i] : b[i];
    return out;
}
inline V8u16 sr16(V8u16 a, unsigned n) {
    V8u16 out = {};
    for (int i = 0; i < 8; ++i) out[i] = static_cast<unsigned short>(a[i] >> n);
    return out;
}
inline V4u sr32(V4u a, unsigned n) {
    V4u out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] >> n;
    return out;
}
inline V4u mule(V8u16 a, V8u16 b) {
    V4u out;
    for (int i = 0; i < 4; ++i) out[i] = static_cast<unsigned>(a[2 * i]) * b[2 * i];
    return out;
}
inline V4u mulo(V8u16 a, V8u16 b) {
    V4u out;
    for (int i = 0; i < 4; ++i) out[i] = static_cast<unsigned>(a[2 * i + 1]) * b[2 * i + 1];
    return out;
}
inline V8u16 mladd16(V8u16 a, V8u16 b, V8u16 c) {
    V8u16 out = {};
    for (int i = 0; i < 8; ++i) {
        out[i] = static_cast<unsigned short>((static_cast<unsigned>(a[i]) * b[i] + c[i]) & 0xFFFFu);
    }
    return out;
}
inline int extract_i(V4i v, int i) { return v[i]; }
inline float extract_f(V4f v, int i) { return v[i]; }
inline V8u16 pack32(V4u a, V4u b) {
    V8u16 out = {};
    for (int i = 0; i < 4; ++i) {
        out[i] = a[i] > 65535u ? 65535 : static_cast<unsigned short>(a[i]);
        out[i + 4] = b[i] > 65535u ? 65535 : static_cast<unsigned short>(b[i]);
    }
    return out;
}
inline V16u8 perm(V16u8 a, V16u8 b, V16u8 index) {
    V16u8 out;
    for (int i = 0; i < 16; ++i) {
        const unsigned j = index[i] & 31u;
        out[i] = j < 16 ? a[j] : b[j - 16];
    }
    return out;
}
inline V8u16 perm16(V8u16 a, V8u16 b, V16u8 index) {
    return reinterpret_cast<V8u16>(
        perm(reinterpret_cast<V16u8>(a), reinterpret_cast<V16u8>(b), index)
    );
}


#endif

// The run-time switch: the vector kernels when the build has them and the caller left them on.
// On by default where the chip has the vectors, off on the host (a test turns it on to compare).
inline bool g_use_vmx =
#if defined(__ALTIVEC__)
    true;
#else
    false;
#endif
inline bool use_vmx() { return g_use_vmx; }
inline void set_use_vmx(bool on) { g_use_vmx = on; }

}  // namespace openrac::soft::vmx
