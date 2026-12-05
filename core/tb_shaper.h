/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The Volume Shaper on the Rumble's return: two editable curves A and B of up to eight time-sorted points
 * (time 0..1 of the curve, level 0..1), each point reached by a LINEAR, SMOOTH or HOLD segment. Ducking, swell,
 * double pulse, gate and bar gaps are presets of it.
 *   KICK   the curve starts at each kick hit (microtiming included; ratchets: every retrigger or the first)
 *   CLOCK  the curve loops over a beat, a bar or two bars in sync, through the kick's pauses
 *   STEP   the RUMBLE lane's own trigs start it
 * Outside the curve (before a start, after its end) the last level stays. The gain is
 *   g = 1 - depth * (1 - level), slewed over ~1.5 ms so a jump does not click. */
#pragma once
#include "tb_dsp.h"

#define TB_SH_NPT 8
enum { SEG_LIN = 0, SEG_SMOOTH = 1, SEG_HOLD = 2 };
enum { SHM_OFF = 0, SHM_KICK, SHM_CLOCK, SHM_STEP };
enum { SHP_DUCK = 0, SHP_SWELL, SHP_DOUBLE, SHP_GATE, SHP_GAPS, SHP_SLICE, SHP_FLAT, SHP_COUNT };

typedef struct { float t, lvl; uint8_t seg; } tb_shpt_t;
typedef struct { uint8_t n; tb_shpt_t pt[TB_SH_NPT]; } tb_curve_t;

typedef struct {
    float pos;        /* seconds since the start (KICK, STEP) */
    float level;      /* the curve's level now (held outside the curve) */
    float g_lo, g_hi; /* slewed gains */
    float slew;
    uint8_t running;
} tb_shaper_t;

/* the curve's level at u (0..1); before the first point its level, after the last the last */
float tb_curve_eval(const tb_curve_t *c, float u);
/* sort by time, clamp, keep 1..8 points; returns 1 if the curve was valid as given */
int tb_curve_fix(tb_curve_t *c);
/* a preset into c: a, b, c are its controls (DUCK: amount, hold, release as fractions; others ignore them) */
void tb_curve_preset(tb_curve_t *c, int preset, float a, float b, float cc);
const char *tb_curve_preset_name(int preset);

void tb_shaper_init(tb_shaper_t *s, float sr);
void tb_shaper_start(tb_shaper_t *s);
/* one sample: mode, the curve, its length in seconds (KICK/STEP), the loop phase 0..1 (CLOCK), shift, depths */
void tb_shaper_tick(tb_shaper_t *s, const tb_curve_t *c, int mode, float len_s, float inv_sr, float loop_phase,
                    float shift, float depth, float hidepth);
