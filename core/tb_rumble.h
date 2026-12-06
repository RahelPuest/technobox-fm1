/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The Rumble Machine: the kick is its only source.
 *   kick send -> IN drive -> reverb / delay (4 routings, all wet) -> HP / LP -> RETURN drive -> post LP
 *   -> Volume Shaper -> return level / mute -> mix
 * The delay's feedback runs through its own low-pass and the FB drive slot. Send Cut closes the feed and lets the
 * tail ring out; Freeze closes the feed and holds the hall (lossless feedback) or the delay (feedback 1, its drive
 * bypassed), filters and shaper stay live.
 * All buffers are static (no allocation); the sizes cover sample rates up to 48 kHz. */
#pragma once
#include "tb_dsp.h"
#include "tb_shaper.h"

/* every buffer is sized for the highest rate the build runs at: 48 kHz in the browser and the tests, the FM-1's
 * 44,118 Hz on the device (fm1.toml cflags), which saves ~8 % of the pool */
#ifndef TB_SR_MAX
#define TB_SR_MAX 48000
#endif
#define TB_PRE_MAX (TB_SR_MAX / 5 + 64)          /* 200 ms (int16) */
#define TB_FDN_N 8
#define TB_FDN_SUM 15498                             /* the 8 hall lines' lengths at 44.1 kHz and SIZE 1, summed */
#define TB_FDN_MOD 24                                /* the modulated lines' sway, samples at 44.1 kHz */
#define TB_FDN_MAX ((TB_FDN_SUM + TB_FDN_N * (TB_FDN_MOD + 4)) * (TB_SR_MAX / 100) / 441 + TB_FDN_N * 8)
#define TB_AP_N 4
#define TB_AP_MAX ((210 + 159 + 562 + 410) * (TB_SR_MAX / 100) / 441 + TB_AP_N * 8)
#define TB_DLY_MAX (TB_SR_MAX + 64)               /* 1 s (int16): D TIME's whole range, 1/2 down to 120 BPM */

enum { RT_REVERB = 0, RT_DELAY, RT_DLY_REV, RT_REV_DLY };

typedef struct {
    float sr, inv_sr;
    /* pre-delay */
    int16_t pre[TB_PRE_MAX];     /* scale 1/8192 */
    int32_t pre_w;
    float pre_len;
    /* the hall: four input allpasses, an 8-line feedback delay network with a Hadamard mix, two of its lines swaying
     * slowly (no fixed comb: the ringing of a small network is what sounds metallic); lines in int16, scale 1/8192 */
    float ap[TB_AP_MAX];
    int32_t ap_off[TB_AP_N], ap_len[TB_AP_N], ap_w[TB_AP_N];
    int16_t fdn[TB_FDN_MAX];
    int32_t fdn_off[TB_FDN_N], fdn_cap[TB_FDN_N], fdn_w[TB_FDN_N];
    float fdn_len[TB_FDN_N];
    float lfo_ph[2], lfo_inc[2], mod_depth;
    float fdn_g[TB_FDN_N], fdn_g_now[TB_FDN_N];
    float fdn_lp[TB_FDN_N], damp_c, damp_now;
    /* the delay (int16 storage, scale 1/8192: +-4 range) */
    int16_t dly[TB_DLY_MAX];
    int32_t dly_w;
    float dly_t, dly_t_target; /* samples, slewed */
    float fb;
    tb_op_t fb_lp;
    float fb_lp_c;
    tb_drive_t drv_in, drv_fb, drv_ret;
    tb_dc_t dc_in, dc_ret;
    float dc_r;
    /* filters */
    tb_svf_t hp, lp, plp;
    tb_svf_coef_t hp_c, lp_c, plp_c;
    uint8_t plp_on, route, frozen;
    /* tap filter (BODY) */
    tb_svf_t body;
    tb_svf_coef_t body_c;
    /* gates (smoothed 0..1) */
    float feed, feed_target, ret, ret_target, feed_a, ret_a;
    /* the split shaper's crossover */
    tb_op_t split;
    float split_c;
    uint8_t split_on;
    /* punch-in hooks: a band-pass on the return (BAND CUT), an extra return gain (RUMBLE CUT) */
    float band, band_target;
    float cutg, cut_target, cut_down, cut_up; /* RUMBLE CUT: closes in 2 ms, comes back over 25 ms */
    tb_svf_t band_f;
    tb_svf_coef_t band_c;
    /* meters (written by the audio, read by the UI) */
    float meter_in, meter_out;
} tb_rumble_t;

typedef struct {
    /* the parameters the Rumble reads, in real units (from the engine's globals and the kick track's locks) */
    float predelay_ms, decay_s, size, damp_hz;
    float dtime_ms;
    int dsync;
    float fb, fblp_hz;
    int in_type, fb_type, ret_type;
    float in_drive, in_trim, fb_drive, fb_trim, ret_drive, ret_trim;
    float hp_hz, lp_hz, postlp_hz, lp_res;
    float level;
    int mute, sendcut, freeze;
    int route;
    float split_hz;
    float tempo;
    float cut;     /* 0..1: RUMBLE CUT punch-in (1 = return closed) */
    float bandcut; /* 0..1: BAND CUT punch-in */
} tb_rumble_par_t;

void tb_rumble_init(tb_rumble_t *r, float sr);
void tb_rumble_clear(tb_rumble_t *r);
void tb_rumble_params(tb_rumble_t *r, const tb_rumble_par_t *p);
/* the tap: from the kick's pre/post signals and tail weight, by TAP (0 FULL, 1 BODY, 2 TAIL) */
float tb_rumble_tap(tb_rumble_t *r, float pre, float post, float tailw, int tap, int post_drive);
/* one sample: x is the send (tap * send amount); g_lo/g_hi the shaper's gains */
float tb_rumble_tick(tb_rumble_t *r, float x, float g_lo, float g_hi);
/* beats of a D SYNC division (0 = off) */
float tb_sync_beats(int dsync);
