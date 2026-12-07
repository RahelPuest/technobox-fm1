/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The kick machines: 909 PUNCH, WAREHOUSE, INDUSTRIAL HAMMER, HARD TAIL; since 0.6 BOOM, DISTORTED, FM KICK, LOFI,
 * ANALOG DRIFT. Original synthesis, no samples.
 * Common controls (M0..M3): PITCH, PUNCH, DECAY, DRIVE; M4..M7 per machine (tb_params.c).
 * The kick gives three signals per sample: before its drive (pre), after it (post), and a tail weight (0 at the
 * hit, rising to 1 in the later decay) that the Rumble's TAIL tap uses, and the ghost hits (send-only, own voices). */
#pragma once
#include "tb_dsp.h"
#include "tb_params.h"

typedef struct {
    float t;                 /* seconds since the hit */
    float ph, fm_ph, fm_ph2; /* oscillator phases in turns */
    float amp;               /* body envelope */
    float fade;              /* 1 while playing; falls to 0 when retriggered (de-click) */
    float vel;               /* 0..1, accent included */
    float ratio;             /* pitch factor (1 for the kick's own hits; a ghost hit's note) */
    float e_fast, e_p, e_2, e_fm; /* the envelopes (exp(-t/tau)), stepped by multiplying: no exp per sample */
    uint8_t on;
    tb_rng_t rng;
    tb_svf_t clk;            /* click high-pass */
    tb_op_t tone;            /* tail tone (HARD TAIL, DISTORTED) */
    float dr_p, dr_s, dr_d;  /* ANALOG DRIFT: this hit's pitch, sweep and decay factors */
    float hold;              /* LOFI: the held sample */
    uint32_t hcnt;           /* LOFI: samples since it was taken */
} tb_kvoice_t;

typedef struct {
    float sr, inv_sr;
    int machine;
    tb_kvoice_t v[4];        /* 0, 1 the kick (alternating); 2, 3 the ghost hits that only feed the Rumble */
    uint8_t cur, gcur;
    float p[TB_NMP];         /* machine parameters in real units (this block's) */
    /* per-block derived */
    float amp_c, swp_c, swp2_c, fm_c, fade_c, fast_c;
    tb_svf_coef_t clk_c;
    float tone_c;
    float hold_t;            /* BOOM: the decay's hold (the tail stays up longer, then falls) */
    float bits_q;            /* LOFI: the step of its bits */
    uint32_t rate_n;         /* LOFI: samples per held value */
} tb_kick_t;

typedef struct { float pre, post, tailw, ghost; } tb_kick_out_t;

void tb_kick_init(tb_kick_t *k, float sr, uint32_t seed);
void tb_kick_set_machine(tb_kick_t *k, int machine);
/* this block's machine parameters (real units, locks already applied): derives the coefficients */
void tb_kick_params(tb_kick_t *k, const float *mp);
/* a hit: vel 0..1, accent 0..1 */
void tb_kick_trigger(tb_kick_t *k, float vel, float accent);
/* a ghost hit: the same machine, pitched by ratio, into the Rumble only (o.ghost); never cuts the kick's own voices */
void tb_kick_ghost(tb_kick_t *k, float vel, float accent, float ratio);
tb_kick_out_t tb_kick_tick(tb_kick_t *k);
void tb_kick_panic(tb_kick_t *k);
