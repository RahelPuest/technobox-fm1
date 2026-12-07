/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The Rumble Machine: the kick is its only source.
 *   kick send -> IN drive -> reverb / delay (6 routings, all wet) -> HP -> RETURN drive (GRIT) -> LP 24 dB (TONE,
 *   RESO) -> post LP -> Volume Shaper -> return level / mute -> mix; the hall's stereo side above ~150 Hz (WIDTH)
 * The order follows the rumble tutorials (reverb, then distortion, then a steep low-pass): the drive's harmonics are
 * filtered, so it can be pushed for density and growl without fizz.
 * The delay's feedback runs through its own low-pass and the FB drive slot. Send Cut closes the feed and lets the
 * tail ring out; Freeze closes the feed and holds the hall (lossless feedback) or the delay (feedback 1, its drive
 * bypassed), filters and shaper stay live.
 * All buffers are static (no allocation); the sizes cover sample rates up to 48 kHz.
 * Since 0.6 the Rumble is a choice of machines (R_MACH), each in place of the hall / delay stage, the rest (IN drive,
 * HP, GRIT, TONE, shaper, return) the same: HALL (the routings as before), ROLLER (a bass tone on the kick's pitch
 * that each hit ducks and lets swell back: the roll without a hall), RESONATOR (three tuned combs rung by the kick:
 * root, fifth, octave), DUB TAPE (an echo with wow, saturation and repeats that darken), SMEAR (grains of the send,
 * fed back into a standing carpet). They share the hall's and the delay's buffers: one runs at a time. */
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
#define TB_FDN_MOD 48                                /* the modulated lines' sway, samples at 44.1 kHz */
#define TB_FDN_MAX ((TB_FDN_SUM + TB_FDN_N * (TB_FDN_MOD + 4)) * (TB_SR_MAX / 100) / 441 + TB_FDN_N * 8)
#define TB_AP_N 4
#define TB_AP_MAX ((210 + 159 + 562 + 410) * (TB_SR_MAX / 100) / 441 + TB_AP_N * 8)
#define TB_DLY_MAX (TB_SR_MAX + 64)               /* 1 s (int16): D TIME's whole range, 1/2 down to 120 BPM */

enum { RT_REVERB = 0, RT_DELAY, RT_DLY_REV, RT_REV_DLY, RT_PARALLEL /* hall and delay side by side */,
       RT_MULTI /* the hall plus its echoes in three bands, each at its own time (low the delay time, mid a third,
                 * high a half: 1/8, 1/16T, 1/16 at D SYNC 1/8): a rolling tail with a groove of its own */ };
/* the Rumble machines (R_MACH) */
enum { RM_HALL = 0, RM_ROLLER, RM_RESON, RM_TAPE, RM_SMEAR, RM_N };
/* the hall's character */
enum { HC_ROOM = 0, HC_PLATE, HC_HALL };

typedef struct tb_rumble_s {
    int32_t rs_cap;              /* RESONATOR: each comb's line length (sr/14 + 4) */
    float sr, inv_sr;
    /* pre-delay */
    int16_t pre[TB_PRE_MAX];     /* scale 1/8192 */
    int32_t pre_w;
    float pre_len, pre_now;      /* the pre-delay's length: target and now (it glides, read between samples) */
    /* the hall: four input allpasses, an 8-line feedback delay network with a Hadamard mix, two of its lines swaying
     * slowly (no fixed comb: the ringing of a small network is what sounds metallic); lines in int16, scale 1/8192 */
    float ap[TB_AP_MAX];
    int32_t ap_off[TB_AP_N], ap_len[TB_AP_N], ap_w[TB_AP_N];
    float ap_g[TB_AP_N], ap_g_now[TB_AP_N]; /* the diffusers' gains: CHARACTER (a plate is dense from the start) */
    int16_t fdn[TB_FDN_MAX];
    int32_t fdn_off[TB_FDN_N], fdn_cap[TB_FDN_N], fdn_w[TB_FDN_N];
    float fdn_len[TB_FDN_N], fdn_len_now[TB_FDN_N]; /* SIZE and CHARACTER glide: no click, a short bend */
    float lfo_ph[4], lfo_inc[4], mod_depth;
    float fdn_g[TB_FDN_N], fdn_g_now[TB_FDN_N];
    float fdn_lp[TB_FDN_N], damp_c, damp_now;
    /* the delay (int16 storage, scale 1/8192: +-4 range) */
    int16_t dly[TB_DLY_MAX];
    int32_t dly_w;
    float dly_t, dly_t_target; /* samples, slewed */
    float fb;
    tb_op_t fb_lp;
    float fb_lp_c;
    /* the multiband echoes (RT_MULTI): three reads of the delay line, each through its band */
    float mb_t[3], mb_t_target[3];
    tb_svf_t mb_f[3];
    tb_svf_coef_t mb_c[3];
    tb_drive_t drv_in, drv_fb, drv_ret;
    tb_dc_t dc_in, dc_ret;
    float dc_r;
    /* filters */
    tb_svf_t hp, lp, lp2, plp;
    tb_svf_coef_t hp_c, lp_c, lp2_c, plp_c;
    tb_svf_coef_t hp_cn, lp_cn, lp2_cn;  /* HP and TONE now: they glide to their targets every 16 samples */
    uint32_t cnt;
    uint8_t c_set;
    uint8_t eco;         /* the CPU guard: the sway worked out every 16 samples */
    float lfo_sw[4];
    struct { int type; float drive, trim; } ret_key; /* the GRIT stage as last set (its level match is not redone) */
    /* the stereo side: the hall's second (decorrelated) output, above ~150 Hz, through the same low-pass */
    float rv_b, width, side;
    tb_svf_t s_hp, s_hp2, s_lp;
    tb_svf_coef_t s_hp_c;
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
    /* the Rumble machine (RM_*) and its state */
    uint8_t mach, mach_was;
    float ma, mb, root_hz;
    float ro_ph, ro_duck, ro_sus, ro_amp, ro_duck_c, ro_sus_c; /* ROLLER */
    float ro_wave, ro_sub, ro_ph2;                             /* ROLLER: the saw's share, the sub octave and its phase */
    float tp_flut;                                             /* DUB TAPE: the flutter's depth */
    float sm_rev;                                              /* SMEAR: the share of reversed grains */
    uint8_t gr_dir;                                            /* SMEAR: bit i: grain i plays backwards */
    float rs_len[3], rs_g[3], rs_w[3], rs_lp[3], rs_lp_c;       /* RESONATOR (lines in fdn[]) */
    int32_t rs_off[3], rs_wp[3];
    float tp_ph[2], tp_lp_c, tp_hp, tp_hp_c, tp_wear;          /* DUB TAPE (line in dly[]) */
    float gr_pos[4], gr_back[4], gr_len, gr_rate, gr_spread, gr_fb, gr_y;  /* SMEAR (line in dly[]) */
    uint32_t gr_seed;
    /* meters (written by the audio, read by the UI) */
    float meter_in, meter_out;
} tb_rumble_t;

typedef struct {
    /* the parameters the Rumble reads, in real units (from the engine's globals and the kick track's locks) */
    float predelay_ms, decay_s, size, damp_hz;
    int hall, psync;   /* CHARACTER (HC_*); the pre-delay in note values (0: predelay_ms) */
    float dtime_ms;
    int dsync;
    float fb, fblp_hz;
    int in_type, fb_type, ret_type;
    float in_drive, in_trim, fb_drive, fb_trim, ret_drive, ret_trim;
    float hp_hz, lp_hz, postlp_hz, lp_res, width;
    float level;
    int mute, sendcut, freeze;
    int route;
    float split_hz;
    float tempo;
    float cut;     /* 0..1: RUMBLE CUT punch-in (1 = return closed) */
    float bandcut; /* 0..1: BAND CUT punch-in */
    int mach;      /* RM_*: the Rumble machine */
    float ma, mb;  /* its two controls, 0..1 */
    float ro_wave, ro_sub, rs_detune, tp_flut, sm_rev; /* each machine's own (0.7) */
    float root_hz; /* ROLLER, RESONATOR: the pitch (the kick's PITCH, R_TUNE and TRANSPOSE on it); SMEAR: the grains'
                    * rate as a ratio x 100 Hz */
} tb_rumble_par_t;

void tb_rumble_init(tb_rumble_t *r, float sr);
void tb_rumble_clear(tb_rumble_t *r);
void tb_rumble_params(tb_rumble_t *r, const tb_rumble_par_t *p);
/* the tap: from the kick's pre/post signals and tail weight, by TAP (0 FULL, 1 BODY, 2 TAIL) */
float tb_rumble_tap(tb_rumble_t *r, float pre, float post, float tailw, int tap, int post_drive);
/* one sample: x is the send (tap * send amount); g_lo/g_hi the shaper's gains */
float tb_rumble_tick(tb_rumble_t *r, float x, float g_lo, float g_hi);
/* a kick hit (amt: its velocity x the send): ROLLER ducks and swells from it */
void tb_rumble_hit(tb_rumble_t *r, float amt);
/* beats of a D SYNC division (0 = off) */
float tb_sync_beats(int dsync);
/* beats of a PRE SYNC division (0 = off) */
float tb_psync_beats(int psync);
