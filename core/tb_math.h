/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* Deterministic single-precision math for the TECHNOBOX engine.
 * Every function here is plain C arithmetic (no libm), so the native build, the FM-1 build (single-precision FPU,
 * no double) and the WASM build compute the same numbers. Compile with -ffp-contract=off for bit-equal results. */
#pragma once
#include <stdint.h>

#define TB_PI 3.14159265f
#define TB_TWOPI 6.28318531f

static inline float tb_clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float tb_absf(float x) { return x < 0.0f ? -x : x; }
static inline float tb_minf(float a, float b) { return a < b ? a : b; }
static inline float tb_maxf(float a, float b) { return a > b ? a : b; }
static inline int32_t tb_floori(float x)
{
    int32_t i = (int32_t)x;
    return (x < (float)i) ? i - 1 : i;
}

/* sine of a phase in turns (0..1 is one cycle); 7th-order odd polynomial on a folded quarter, |err| < 2e-4 */
static inline float tb_sin_turns(float ph)
{
    float x, x2;
    ph -= (float)tb_floori(ph);              /* 0..1 */
    if (ph > 0.5f)
        return -tb_sin_turns(ph - 0.5f);
    x = ph > 0.25f ? 0.5f - ph : ph;         /* 0..0.25 */
    x *= TB_TWOPI;                           /* 0..pi/2 */
    x2 = x * x;
    return x * (1.0f + x2 * (-0.16666667f + x2 * (0.0083333310f + x2 * -0.00019840874f)));
}

/* 2^x for x in about -40..40: integer part by exponent bits, fraction by a 5th-order polynomial (|rel err| < 3e-6) */
static inline float tb_exp2f(float x)
{
    union { float f; uint32_t u; } v;
    int32_t i;
    float f, p;
    if (x < -126.0f)
        return 0.0f;
    if (x > 126.0f)
        x = 126.0f;
    i = tb_floori(x);
    f = x - (float)i;
    p = 1.0f + f * (0.69314718f + f * (0.24022650f + f * (0.055504109f + f * (0.0096181291f + f * 0.0013333558f))));
    v.u = (uint32_t)(i + 127) << 23;
    return p * v.f;
}
static inline float tb_expf(float x) { return tb_exp2f(x * 1.44269504f); }
/* MIDI note to Hz */
static inline float tb_mtof(float note) { return 440.0f * tb_exp2f((note - 69.0f) * (1.0f / 12.0f)); }
/* log2 for x > 0 (polynomial on the mantissa, about 1e-4); x <= 0: -100 */
static inline float tb_log2f(float x)
{
    union { float f; uint32_t i; } u;
    float m;
    int ex;
    if (!(x > 0.0f))
        return -100.0f;
    u.f = x;
    ex = (int)((u.i >> 23) & 255u) - 127;
    u.i = (u.i & 0x7FFFFFu) | 0x3F800000u;
    m = u.f;
    return (float)ex + (-1.7417939f + (2.8212026f + (-1.4699568f + (0.44717955f - 0.056570851f * m) * m) * m) * m);
}
static inline float tb_db(float db) { return tb_exp2f(db * 0.16609640f); }   /* dB to gain */

/* tanh-like soft clip, smooth and exactly bounded to +-1 */
static inline float tb_softclip(float x)
{
    float x2;
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
static inline float tb_hardclip(float x) { return tb_clampf(x, -1.0f, 1.0f); }
/* asymmetric clip: the positive half saturates softly at +1, the negative half harder at -0.6 (even harmonics) */
static inline float tb_asymclip(float x)
{
    if (x >= 0.0f)
        return tb_softclip(x);
    return 0.6f * tb_softclip(x * 1.6667f);
}
/* foldback: the signal reflected back at +-1, then bounded */
static inline float tb_fold(float x)
{
    int32_t n;
    x = tb_clampf(x, -16.0f, 16.0f);
    /* triangle fold: map to period 4 */
    x = (x + 1.0f) * 0.25f;
    n = tb_floori(x);
    x -= (float)n;                           /* 0..1 */
    x = x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x;
    return x;
}

/* a 32-bit xorshift noise source: deterministic per seed */
typedef struct { uint32_t s; } tb_rng_t;
static inline float tb_noise(tb_rng_t *r)
{
    uint32_t x = r->s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->s = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}

/* one-pole coefficient for a cutoff in Hz at a sample rate (exp(-2 pi fc / sr), by tb_expf) */
static inline float tb_onepole_coef(float hz, float sr) { return tb_expf(-TB_TWOPI * hz / sr); }
/* per-sample smoothing coefficient for a time constant in ms */
static inline float tb_smooth_coef(float ms, float sr) { return 1.0f - tb_expf(-1000.0f / (ms * sr)); }
/* a release/decay coefficient: the level falls by 60 dB in t seconds */
static inline float tb_t60_coef(float sec, float sr)
{
    if (sec < 0.0005f)
        sec = 0.0005f;
    return tb_exp2f(-9.9657843f / (sec * sr));
}
