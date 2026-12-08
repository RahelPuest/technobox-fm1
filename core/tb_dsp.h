/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* Small DSP building blocks: state-variable filter (topology-preserving transform, after Zavalishin, "The Art of
 * VA Filter Design"), one-pole filters, a DC blocker, parameter smoothing and the drive slots. Header-only, no
 * allocation, no libm. */
#pragma once
#include "tb_math.h"

/* ------------------------------------------------------------ smoothing --- */
typedef struct { float y, a; } tb_smooth_t;
static inline void tb_smooth_init(tb_smooth_t *s, float v, float ms, float sr) { s->y = v; s->a = tb_smooth_coef(ms, sr); }
static inline float tb_smooth(tb_smooth_t *s, float target) { s->y += (target - s->y) * s->a; return s->y; }

/* --------------------------------------------------------------- one-pole --- */
typedef struct { float y; } tb_op_t;
static inline float tb_op_lp(tb_op_t *f, float x, float c) { f->y = x + (f->y - x) * c; return f->y; }  /* c = tb_onepole_coef */

/* DC blocker: y = x - x1 + r*y1, r ~ 0.9975 at 44.1 kHz (~17 Hz) */
typedef struct { float x1, y1; } tb_dc_t;
static inline float tb_dc(tb_dc_t *d, float x, float r)
{
    float y = x - d->x1 + r * d->y1;
    d->x1 = x;
    d->y1 = y;
    return y;
}

/* ---------------------------------------------------------------- the SVF --- */
typedef struct { float ic1, ic2; } tb_svf_t;
typedef struct { float g, k, a1, a2, a3; } tb_svf_coef_t;
static inline void tb_svf_set(tb_svf_coef_t *c, float hz, float q, float sr)
{
    float w = tb_clampf(hz, 10.0f, 0.45f * sr) / (2.0f * sr); /* in turns: pi*fc/sr radians */
    float g = tb_sin_turns(w) / tb_sin_turns(w + 0.25f);     /* tan */
    c->g = g;
    c->k = 1.0f / tb_maxf(q, 0.1f);
    c->a1 = 1.0f / (1.0f + g * (g + c->k));
    c->a2 = g * c->a1;
    c->a3 = g * c->a2;
}
/* one step: low, band, high out */
static inline void tb_svf_run(tb_svf_t *s, const tb_svf_coef_t *c, float x, float *lp, float *bp, float *hp)
{
    float v3 = x - s->ic2;
    float v1 = c->a1 * s->ic1 + c->a2 * v3;
    float v2 = s->ic2 + c->a2 * s->ic1 + c->a3 * v3;
    s->ic1 = 2.0f * v1 - s->ic1;
    s->ic2 = 2.0f * v2 - s->ic2;
    *lp = v2;
    *bp = v1;
    *hp = x - c->k * v1 - v2;
}
static inline float tb_svf_lp(tb_svf_t *s, const tb_svf_coef_t *c, float x)
{
    float l, b, h;
    tb_svf_run(s, c, x, &l, &b, &h);
    return l;
}
static inline float tb_svf_hp(tb_svf_t *s, const tb_svf_coef_t *c, float x)
{
    float l, b, h;
    tb_svf_run(s, c, x, &l, &b, &h);
    return h;
}
static inline float tb_svf_bp(tb_svf_t *s, const tb_svf_coef_t *c, float x)
{
    float l, b, h;
    tb_svf_run(s, c, x, &l, &b, &h);
    return b * c->k; /* unity gain at the centre */
}
/* the same filter, its band-pass state saturated softly: a resonant sweep growls and stays bounded instead of
 * jumping into the limiter (as the DJ mixers' analog filters do); linear for normal levels */
static inline void tb_svf_run_sat(tb_svf_t *s, const tb_svf_coef_t *c, float x, float *lp, float *bp, float *hp)
{
    tb_svf_run(s, c, x, lp, bp, hp);
    s->ic1 = 4.0f * tb_softclip(s->ic1 * 0.25f);
}
/* a coefficient set gliding toward a target (call every few samples): a knob or a lock moves the cutoff without
 * a step in the filter */
static inline void tb_svf_glide(tb_svf_coef_t *now, const tb_svf_coef_t *to, float a)
{
    now->g += (to->g - now->g) * a;
    now->k += (to->k - now->k) * a;
    now->a1 = 1.0f / (1.0f + now->g * (now->g + now->k));
    now->a2 = now->g * now->a1;
    now->a3 = now->g * now->a2;
}
/* flush denormal-range state (the FM-1's FPU and WASM both handle them, but slowly on some hosts) */
static inline void tb_svf_flush(tb_svf_t *s)
{
    if (tb_absf(s->ic1) < 1e-20f)
        s->ic1 = 0.0f;
    if (tb_absf(s->ic2) < 1e-20f)
        s->ic2 = 0.0f;
}

/* ----------------------------------------------------------- drive slots --- */
/* the types, shared by the three Rumble slots: each slot offers a subset (tb_params.c lists them) */
enum { DRV_OFF = 0, DRV_SOFT, DRV_ASYM, DRV_FOLD, DRV_HARD, DRV_CRUSH };
typedef struct {
    float pre, post;  /* drive gain in, trim * compensation out */
    uint8_t type;
    float crush_q;    /* bitcrush step */
} tb_drive_t;
/* drive dB 0..36, trim dB; the output is compensated so that a loud input stays at about the same level */
static inline void tb_drive_set(tb_drive_t *d, int type, float drive_db, float trim_db)
{
    float g = tb_db(drive_db);
    d->type = (uint8_t)type;
    d->pre = g;
    /* compensation: a soft clip of a full-scale sine at gain g has roughly 1/sqrt(g) of its RMS growth;
     * we keep makeup simple and bounded: 1/(1 + 0.5*(g-1))^0.5 approximated */
    /* above ~18 dB the clip is saturated: more compensation would only turn the sound down (audit 2026-11-27) */
    d->post = tb_db(trim_db) * (1.0f / (1.0f + 0.18f * (tb_minf(g, 8.0f) - 1.0f)));
    if (type == DRV_CRUSH) {
        /* drive sets the bit depth: 0 dB -> 12 bits, 36 dB -> 3 bits */
        float bits = 12.0f - drive_db * 0.25f;
        d->crush_q = tb_exp2f(1.0f - bits);
        d->pre = 1.0f;
        d->post = tb_db(trim_db);
    }
    if (type == DRV_OFF) {
        d->pre = 1.0f;
        d->post = 1.0f;
    }
}
static inline float tb_drive(const tb_drive_t *d, float x)
{
    float y;
    switch (d->type) {
    case DRV_SOFT: y = tb_softclip(x * d->pre); break;
    case DRV_ASYM: y = tb_asymclip(x * d->pre); break;
    case DRV_FOLD: y = tb_fold(x * d->pre); break;
    case DRV_HARD: y = tb_hardclip(x * d->pre); break;
    case DRV_CRUSH: {
        float q = d->crush_q;
        x = tb_clampf(x, -1.0f, 1.0f);
        y = (float)tb_floori(x / q + 0.5f) * q;
        break;
    }
    default: return x;
    }
    return y * d->post;
}

/* ----------------------------------------------------- 2x oversampling --- */
/* a soft clip run at twice the rate: a 23-tap half-band (images and aliases about -39 dB, flat to 0.2 of the rate)
 * up, the clip, the same filter down. The input is pushed every sample (tb_os_push), whether the stage runs or not;
 * the result and tb_os_dry are TB_OS_LAT samples late, so a stage that fades in and out never shifts the time. */
#define TB_OS_K 6
#define TB_OS_LAT (2 * TB_OS_K - 1)
typedef struct { float x[16], q0[16], q1[16]; uint32_t w; } tb_os_t;
static const float TB_HB[TB_OS_K] = {0.318453196f, -0.097518418f, 0.04913963f, -0.02656832f, 0.01376597f, -0.007272059f};
static inline void tb_os_push(tb_os_t *o, float x)
{
    o->w = (o->w + 1u) & 15u;
    o->x[o->w] = x;
}
static inline float tb_os_dry(const tb_os_t *o) { return o->x[(o->w - TB_OS_LAT) & 15u]; }
/* a clip with a knee: straight up to k, then bent softly towards c (k < c): the body stays clean, the peaks round */
static inline float tb_knee(float x, float k, float c)
{
    float a = x < 0.0f ? -x : x;
    if (a <= k)
        return x;
    a = k + (c - k) * tb_softclip((a - k) / (c - k));
    return x < 0.0f ? -a : a;
}
/* tb_knee at twice the rate, for the sample last pushed */
static inline float tb_os_knee(tb_os_t *o, float k, float c)
{
    uint32_t w = o->w;
    float mid = 0.0f, y;
    int j;
    for (j = 1; j <= TB_OS_K; j++)
        mid += TB_HB[j - 1] * (o->x[(w - (uint32_t)(TB_OS_K + j - 1)) & 15u] + o->x[(w - (uint32_t)(TB_OS_K - j)) & 15u]);
    o->q0[w] = tb_knee(o->x[(w - TB_OS_K) & 15u], k, c);
    o->q1[w] = tb_knee(mid * 2.0f, k, c);
    y = 0.5f * o->q0[(w - (TB_OS_K - 1)) & 15u];
    for (j = 1; j <= TB_OS_K; j++)
        y += TB_HB[j - 1] * (o->q1[(w - (uint32_t)(TB_OS_K - j)) & 15u] + o->q1[(w - (uint32_t)(TB_OS_K - 1 + j)) & 15u]);
    return y;
}
/* softclip(x * g) * m at twice the rate, for the sample last pushed */
static inline float tb_os_clip(tb_os_t *o, float g, float m)
{
    uint32_t w = o->w;
    float mid = 0.0f, y;
    int k;
    for (k = 1; k <= TB_OS_K; k++)
        mid += TB_HB[k - 1] * (o->x[(w - (uint32_t)(TB_OS_K + k - 1)) & 15u] + o->x[(w - (uint32_t)(TB_OS_K - k)) & 15u]);
    o->q0[w] = tb_softclip(o->x[(w - TB_OS_K) & 15u] * g) * m;
    o->q1[w] = tb_softclip(mid * 2.0f * g) * m;
    y = 0.5f * o->q0[(w - (TB_OS_K - 1)) & 15u];
    for (k = 1; k <= TB_OS_K; k++)
        y += TB_HB[k - 1] * (o->q1[(w - (uint32_t)(TB_OS_K - k)) & 15u] + o->q1[(w - (uint32_t)(TB_OS_K - 1 + k)) & 15u]);
    return y;
}
