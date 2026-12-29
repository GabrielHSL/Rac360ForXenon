// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Adapted from ReRAC (https://github.com/re-rac/rerac), crates/rc-video/src/idct.rs:
// ISC License, Copyright (c) 2026 ReRAC contributors.
//
// The inverse DCT (idct.h).
//
// The transform is separable: each row of coefficients is transformed, then each column, both
// against one table of cosines computed on first use. A block is 8 by 8, so the 8 and 64 below
// are its side and its sample count. Rows and columns that are all zero are skipped, which is
// most of them in a typical block. Skipping adds nothing, so the result is the same.

#include "idct.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include "movie360_compat.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace openrac { namespace media {

namespace {

struct Basis { float v[8][8]; };

static void build_basis(Basis& t) {
    const double sqrt2 = 1.4142135623730951;
    for (int k = 0; k < 8; ++k) {
        const double c = k == 0 ? 1.0 / sqrt2 : 1.0;
        for (int n = 0; n < 8; ++n) {
            t.v[k][n] = (float)(c / 2.0 * cos((2 * n + 1) * k * M_PI / 16.0));
        }
    }
}

static const Basis& basis() {
    static Basis b;
    static bool inited = false;
    if (!inited) { build_basis(b); inited = true; }
    return b;
}

}  // namespace

void inverse_dct(int32_t block[64]) {
    const Basis& b = basis();
    float tmp[64];
    for (int i = 0; i < 64; ++i) tmp[i] = 0.0f;

    // Rows: tmp[v][x] = sum over u of F[v][u] * B[u][x]; all-zero rows stay zero.
    for (int v = 0; v < 8; ++v) {
        float* out = &tmp[(size_t)v * 8];
        for (int u = 0; u < 8; ++u) {
            const int32_t c = block[v * 8 + u];
            if (c == 0) continue;
            const float cf = (float)c;
            for (int x = 0; x < 8; ++x) out[x] += cf * b.v[u][x];
        }
    }

    // Columns: f[y][x] = sum over v of tmp[v][x] * B[v][y].
    float outm[64];
    for (int i = 0; i < 64; ++i) outm[i] = 0.0f;
    for (int v = 0; v < 8; ++v) {
        const float* t = &tmp[(size_t)v * 8];
        bool zero = true;
        for (int x = 0; x < 8; ++x) { if (t[x] != 0.0f) { zero = false; break; } }
        if (zero) continue;
        for (int y = 0; y < 8; ++y) {
            const float w = b.v[v][y];
            float* o = &outm[(size_t)y * 8];
            for (int x = 0; x < 8; ++x) o[x] += t[x] * w;
        }
    }

    for (int k = 0; k < 64; ++k) {
        block[k] = (int32_t)floor(outm[k] + 0.5f);
    }
}

} } // namespace openrac::media
