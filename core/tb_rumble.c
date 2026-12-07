/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
#include "tb_rumble.h"

/* hall line lengths at 44.1 kHz and SIZE 1: primes, 23..65 ms, spread so that no two share a low common multiple
 * (sum: TB_FDN_SUM) */
static const int32_t FDN_BASE[TB_FDN_N] = {1031, 1327, 1523, 1801, 2053, 2311, 2591, 2861};
/* the input diffusers (Dattorro's 142/107/379/277 at 29.8 kHz, here at 44.1 kHz) and their gains */
static const int32_t AP_BASE[TB_AP_N] = {210, 159, 562, 410};
static const float AP_G[TB_AP_N] = {0.75f, 0.75f, 0.625f, 0.625f};
#define DLY_SCALE 8192.0f
static float dly_read(const struct tb_rumble_s *r, float d);
#define RV_OUT 0.77f
/* the Rumble machines' return levels: their default sound about as loud as the hall's (measured, 2026-12-07) */
#define RO_OUT 5.4f
#define RS_OUT 1.4f
#define TP_OUT 1.45f
#define GR_OUT 2.0f /* the hall's return level (set against the 4-line hall it replaced: the same loudness) */

/* (word-wise where it can: a machine change clears ~130 KB inside one render block) */
static void r_zero(void *p, uint32_t n)
{
    char *b = (char *)p;
    if (!((uintptr_t)b & 3u)) {
        uint32_t *w = (uint32_t *)p;
        for (; n >= 4u; n -= 4u)
            *w++ = 0u;
        b = (char *)w;
    }
    while (n--)
        *b++ = 0;
}

void tb_rumble_clear(tb_rumble_t *r)
{
    r_zero(r->pre, sizeof r->pre);
    r_zero(r->ap, sizeof r->ap);
    r_zero(r->fdn, sizeof r->fdn);
    r_zero(r->dly, sizeof r->dly);
    r_zero(r->fdn_lp, sizeof r->fdn_lp);
    r->fb_lp.y = 0.0f;
    r->hp.ic1 = r->hp.ic2 = r->lp.ic1 = r->lp.ic2 = r->plp.ic1 = r->plp.ic2 = 0.0f;
    r->lp2.ic1 = r->lp2.ic2 = r->s_hp.ic1 = r->s_hp.ic2 = r->s_lp.ic1 = r->s_lp.ic2 = 0.0f;
    r->s_hp2.ic1 = r->s_hp2.ic2 = 0.0f;
    r_zero(r->mb_f, sizeof r->mb_f);
    r->rv_b = r->side = 0.0f;
    r->body.ic1 = r->body.ic2 = 0.0f;
    r->band_f.ic1 = r->band_f.ic2 = 0.0f;
    r->dc_in.x1 = r->dc_in.y1 = r->dc_ret.x1 = r->dc_ret.y1 = 0.0f;
    r->split.y = 0.0f;
    r->ro_duck = r->ro_sus = r->ro_amp = 0.0f;
    r_zero(r->rs_lp, sizeof r->rs_lp);
    r->tp_hp = r->gr_y = 0.0f;
}

void tb_rumble_init(tb_rumble_t *r, float sr)
{
    int i;
    r_zero(r, sizeof *r);
    if (sr > (float)TB_SR_MAX)
        sr = (float)TB_SR_MAX;
    r->sr = sr;
    r->inv_sr = 1.0f / sr;
    {
        int32_t off = 0;
        for (i = 0; i < TB_AP_N; i++) {
            r->ap_off[i] = off;
            r->ap_len[i] = (int32_t)((float)AP_BASE[i] * sr / 44100.0f);
            r->ap_g[i] = AP_G[i];
            off += r->ap_len[i] + 1;
        }
        off = 0;
        for (i = 0; i < TB_FDN_N; i++) { /* each line's room: its longest (SIZE 1) plus the sway, at this rate */
            r->fdn_off[i] = off;
            r->fdn_cap[i] = (int32_t)((float)(FDN_BASE[i] + TB_FDN_MOD + 4) * sr / 44100.0f) + 4;
            off += r->fdn_cap[i];
            r->fdn_len[i] = r->fdn_len_now[i] = (float)FDN_BASE[i];
            r->fdn_g[i] = r->fdn_g_now[i] = 0.5f;
        }
    }
    /* the four sways: 0.61, 0.83, 0.97 and 1.13 Hz, apart so that they never line up; each moves one line up and,
     * frozen, its partner down */
    r->lfo_inc[0] = 0.61f / sr;
    r->lfo_inc[1] = 0.83f / sr;
    r->lfo_inc[2] = 0.97f / sr;
    r->lfo_inc[3] = 1.13f / sr;
    r->lfo_ph[1] = 0.25f;
    r->lfo_ph[2] = 0.6f;
    r->lfo_ph[3] = 0.85f;
    for (i = 0; i < TB_AP_N; i++)
        r->ap_g_now[i] = r->ap_g[i];
    r->ret_key.type = -1;
    r->dc_r = 1.0f - 110.0f / sr; /* ~17 Hz */
    r->feed_a = tb_smooth_coef(3.0f, sr);
    r->ret_a = tb_smooth_coef(4.0f, sr);
    r->feed = r->feed_target = 1.0f;
    r->ret = r->ret_target = 1.0f;
    r->band = r->band_target = 0.0f;
    r->cutg = r->cut_target = 1.0f;
    r->cut_down = tb_smooth_coef(2.0f, sr);
    r->cut_up = tb_smooth_coef(25.0f, sr);
    r->dly_t = r->dly_t_target = 0.3f * sr;
    for (i = 0; i < 3; i++)
        r->mb_t[i] = r->mb_t_target[i] = 0.3f * sr;
    /* the bands: the sub and the boom below ~110 Hz, the body around 220, the growl above 450 */
    tb_svf_set(&r->mb_c[0], 110.0f, 0.707f, sr);
    tb_svf_set(&r->mb_c[1], 220.0f, 0.8f, sr);
    tb_svf_set(&r->mb_c[2], 450.0f, 0.707f, sr);
    tb_svf_set(&r->body_c, 140.0f, 0.6f, sr);
    tb_svf_set(&r->band_c, 900.0f, 1.4f, sr);
    tb_svf_set(&r->s_hp_c, 160.0f, 0.707f, sr);
    tb_drive_set(&r->drv_in, DRV_OFF, 0.0f, 0.0f);
    tb_drive_set(&r->drv_fb, DRV_OFF, 0.0f, 0.0f);
    tb_drive_set(&r->drv_ret, DRV_OFF, 0.0f, 0.0f);
}

float tb_sync_beats(int s)
{
    static const float B[12] = {0.0f, 0.125f, 0.16666667f, 0.25f, 0.33333333f, 0.375f, 0.5f, 0.66666667f, 0.75f, 1.0f, 1.5f, 2.0f};
    return (s > 0 && s < 12) ? B[s] : 0.0f;
}

float tb_psync_beats(int s)
{
    static const float B[6] = {0.0f, 0.0625f, 0.08333333f, 0.125f, 0.16666667f, 0.25f};
    return (s > 0 && s < 6) ? B[s] : 0.0f;
}

/* CHARACTER: the line lengths, the diffusers, the damping and the sway, against the HALL (the 0.3 sound, 1 / AP_G) */
static const struct { float len, ap, damp, mod; } HCH[3] = {
    {0.55f, 0.92f, 0.7f, 1.0f},  /* ROOM: short lines, a little thinner at the start, darker walls (swaying as much as the
                                  * hall: its few short lines would ring) */
    {0.8f, 1.1f, 1.8f, 1.6f},    /* PLATE: dense at once, bright, a livelier sway */
    {1.0f, 1.0f, 1.0f, 1.0f},    /* HALL */
};

static const uint8_t IN_TYPES[4] = {DRV_OFF, DRV_SOFT, DRV_ASYM, DRV_FOLD};
static const uint8_t FB_TYPES[4] = {DRV_OFF, DRV_SOFT, DRV_HARD, DRV_CRUSH};
static const uint8_t RET_TYPES[4] = {DRV_OFF, DRV_SOFT, DRV_ASYM, DRV_HARD};

/* the RETURN drive (GRIT): the hall's tail is quiet (peaks ~0.3), so the slot gets RET_HEAD dB more drive than its
 * knob says (it saturates for real, as the tutorials' amps and fuzz do), and its output is matched in level to its
 * input at that level (a sine of peak RET_REF, 32 points): GRIT changes the density and the growl, not the loudness */
#define RET_HEAD 9.0f
#define RET_REF 0.3f
static void ret_drive_set(tb_drive_t *d, int type, float drive_db, float trim_db)
{
    float si = 0.0f, so = 0.0f;
    int k;
    tb_drive_set(d, type, drive_db + RET_HEAD, 0.0f);
    if (type == DRV_OFF || type == DRV_CRUSH) {
        d->post *= tb_db(trim_db);
        return;
    }
    d->post = 1.0f;
    for (k = 0; k < 32; k++) {
        float s = RET_REF * tb_sin_turns(((float)k + 0.5f) * (1.0f / 32.0f)), y = tb_drive(d, s);
        si += s * s;
        so += y * y;
    }
    d->post = tb_db(trim_db) * tb_exp2f(0.5f * tb_log2f(si / tb_maxf(so, 1e-12f)));
}

void tb_rumble_params(tb_rumble_t *r, const tb_rumble_par_t *p)
{
    int hc = (p->hall < 0 || p->hall > HC_HALL) ? HC_HALL : p->hall;
    float sr = r->sr, size = tb_clampf(p->size, 0.0f, 1.0f), scale = (0.35f + 0.65f * size) * sr / 44100.0f * HCH[hc].len, t60;
    float pre_ms = p->predelay_ms, pb = tb_psync_beats(p->psync);
    int i;
    if (pb > 0.0f) { /* PRE SYNC: in note values; too long for the line (1/16 below 75 BPM): halved, still in time */
        pre_ms = pb * 60000.0f / tb_clampf(p->tempo, 20.0f, 400.0f);
        while (pre_ms * 0.001f * sr > (float)(TB_PRE_MAX - 4))
            pre_ms *= 0.5f;
    }
    r->pre_len = tb_clampf(pre_ms * 0.001f * sr, 1.0f, (float)(TB_PRE_MAX - 4));
    for (i = 0; i < TB_AP_N; i++)
        r->ap_g[i] = tb_minf(AP_G[i] * HCH[hc].ap, 0.8f);
    r->frozen = (uint8_t)(p->freeze != 0);
    t60 = tb_clampf(p->decay_s, 0.1f, 30.0f);
    if (hc == HC_ROOM && t60 > 2.5f) /* a room's few short lines ring as single modes when they decay longer */
        t60 = 2.5f;
    for (i = 0; i < TB_FDN_N; i++) {
        float len = (float)FDN_BASE[i] * scale;
        if (len < 64.0f)
            len = 64.0f;
        r->fdn_len[i] = len;
        /* per-line gain for the T60: 10^(-3 len / (T60 sr)); Freeze holds it at 1 (lossless) */
        r->fdn_g[i] = r->frozen ? 1.0f : tb_exp2f(-9.9657843f * len / (t60 * sr));
    }
    r->mod_depth = tb_minf((float)TB_FDN_MOD * 0.5f * sr / 44100.0f * (0.4f + 0.6f * size) * HCH[hc].mod,
                           (float)TB_FDN_MOD * 0.5f * sr / 44100.0f); /* never past the lines' room */
    r->damp_c = r->frozen ? 0.0f : tb_onepole_coef(tb_clampf(p->damp_hz * HCH[hc].damp, 200.0f, 0.45f * sr), sr);
    /* delay time: synced to the tempo or free, in samples; slewed in the tick */
    {
        float beats = tb_sync_beats(p->dsync), ms = p->dtime_ms;
        if (beats > 0.0f) {
            ms = beats * 60000.0f / tb_clampf(p->tempo, 20.0f, 400.0f);
            while (ms * 0.001f * sr > (float)(TB_DLY_MAX - 4)) /* too long (1/2 below 120 BPM): half, still in time */
                ms *= 0.5f;
        }
        r->dly_t_target = tb_clampf(ms * 0.001f * sr, 2.0f, (float)(TB_DLY_MAX - 4));
        r->mb_t_target[0] = r->dly_t_target;            /* low: the delay time */
        r->mb_t_target[1] = r->dly_t_target * (1.0f / 3.0f); /* mid: a third (1/16T at 1/8) */
        r->mb_t_target[2] = r->dly_t_target * 0.5f;     /* high: a half (1/16 at 1/8) */
    }
    r->fb = r->frozen ? 1.0f : tb_clampf(p->fb, 0.0f, 0.98f); /* Freeze holds the delay too */
    r->fb_lp_c = tb_onepole_coef(tb_clampf(p->fblp_hz, 100.0f, 0.45f * sr), sr);
    tb_drive_set(&r->drv_in, IN_TYPES[p->in_type & 3], p->in_drive, p->in_trim);
    /* in the loop the drive may shape, never gain: its small-signal gain at most 1 (the trim at most 0 dB), so FEEDBACK
     * 0.98 always decays; loud repeats growl, quiet ones clean up as they fade (as a driven tape echo). The knob's
     * 0..36 dB are 0..12 dB into the clip here: more would squash the first repeat */
    tb_drive_set(&r->drv_fb, FB_TYPES[p->fb_type & 3], p->fb_drive * (1.0f / 3.0f), tb_minf(p->fb_trim, 0.0f));
    if (r->drv_fb.type == DRV_SOFT || r->drv_fb.type == DRV_HARD)
        r->drv_fb.post = tb_db(tb_minf(p->fb_trim, 0.0f)) / r->drv_fb.pre;
    if (r->ret_key.type != p->ret_type || r->ret_key.drive != p->ret_drive || r->ret_key.trim != p->ret_trim) {
        ret_drive_set(&r->drv_ret, RET_TYPES[p->ret_type & 3], p->ret_drive, p->ret_trim);
        r->ret_key.type = p->ret_type;
        r->ret_key.drive = p->ret_drive;
        r->ret_key.trim = p->ret_trim;
    }
    tb_svf_set(&r->hp_c, p->hp_hz, 0.707f, sr);
    /* TONE: two stages, 24 dB (Butterworth Q 0.54 / 1.31); RESO lifts the second */
    tb_svf_set(&r->lp_c, p->lp_hz, 0.54f, sr);
    tb_svf_set(&r->lp2_c, p->lp_hz, 1.31f + tb_clampf(p->lp_res, 0.0f, 1.0f) * tb_clampf(p->lp_res, 0.0f, 1.0f) * 4.7f, sr);
    r->width = tb_clampf(p->width, 0.0f, 1.0f);
    if (!r->c_set) { /* the first time: from where they are set */
        r->hp_cn = r->hp_c;
        r->lp_cn = r->lp_c;
        r->lp2_cn = r->lp2_c;
        r->pre_now = r->pre_len;
        for (i = 0; i < TB_FDN_N; i++)
            r->fdn_len_now[i] = r->fdn_len[i];
        for (i = 0; i < TB_AP_N; i++)
            r->ap_g_now[i] = r->ap_g[i];
        r->c_set = 1;
    }
    r->plp_on = (uint8_t)(p->postlp_hz < 19999.0f);
    tb_svf_set(&r->plp_c, p->postlp_hz, 0.6f, sr);
    { /* another route: a stage that did not run before starts empty (its old tail must not come back) */
        uint8_t rt = (uint8_t)(p->route > RT_MULTI ? RT_REVERB : p->route);
        if (rt != r->route && (p->mach <= RM_HALL || p->mach >= RM_N)) { /* (the other machines use the lines their way) */
            if (r->route == RT_DELAY) { /* the hall did not run */
                r_zero(r->fdn, sizeof r->fdn);
                r_zero(r->ap, sizeof r->ap);
                r_zero(r->pre, sizeof r->pre);
                r_zero(r->fdn_lp, sizeof r->fdn_lp);
            }
            if (r->route == RT_REVERB) { /* the delay did not run */
                r_zero(r->dly, sizeof r->dly);
                r->fb_lp.y = 0.0f;
                r_zero(r->mb_f, sizeof r->mb_f);
            }
        }
        r->route = rt;
    }
    r->feed_target = (p->sendcut || p->freeze) ? 0.0f : 1.0f;
    r->ret_target = p->mute ? 0.0f : tb_clampf(p->level, 0.0f, 1.5f);
    r->cut_target = 1.0f - tb_clampf(p->cut, 0.0f, 1.0f);
    r->band_target = tb_clampf(p->bandcut, 0.0f, 1.0f);
    r->split_on = (uint8_t)(p->split_hz >= 1.0f);
    r->split_c = tb_onepole_coef(tb_clampf(p->split_hz, 20.0f, 2000.0f), sr);
    /* the Rumble machine: a change empties the shared lines (the hall's state is no resonator's) */
    r->mach = (uint8_t)(p->mach < 0 || p->mach >= RM_N ? RM_HALL : p->mach);
    if (r->mach != r->mach_was) {
        r_zero(r->fdn, sizeof r->fdn);
        r_zero(r->dly, sizeof r->dly);
        r_zero(r->fdn_lp, sizeof r->fdn_lp);
        r_zero(r->ap, sizeof r->ap);
        r_zero(r->pre, sizeof r->pre);
        r->ro_duck = r->ro_sus = r->ro_amp = 0.0f;
        r_zero(r->rs_lp, sizeof r->rs_lp);
        r->tp_hp = r->gr_y = r->fb_lp.y = 0.0f;
        for (i = 0; i < 4; i++)
            r->gr_pos[i] = -1.0f - (float)i * 0.25f; /* the grains start staggered */
        r->mach_was = r->mach;
    }
    r->ma = tb_clampf(p->ma, 0.0f, 1.0f);
    r->mb = tb_clampf(p->mb, 0.0f, 1.0f);
    r->root_hz = tb_clampf(p->root_hz, 10.0f, 2000.0f);
    r->ro_wave = tb_clampf(p->ro_wave, 0.0f, 1.0f);
    r->ro_sub = tb_clampf(p->ro_sub, 0.0f, 1.0f);
    r->sm_rev = tb_clampf(p->sm_rev, 0.0f, 1.0f);
    r->tp_flut = tb_clampf(p->tp_flut, 0.0f, 1.0f) * 0.0024f; /* (0.5: 0.0012, as 0.6 had it) */
    switch (r->mach) {
    case RM_ROLLER: /* DUCK 30..480 ms (how long a hit pushes the tone down), DECAY 0.3..9.6 s (how long it rolls) */
        r->ro_duck_c = tb_t60_coef(0.03f * tb_exp2f(r->ma * 4.0f), sr);
        r->ro_sus_c = r->frozen ? 1.0f : tb_t60_coef(0.3f * tb_exp2f(r->mb * 5.0f), sr);
        break;
    case RM_RESON: { /* three combs: root, fifth, octave; DECAY 0.3..8 s; CHORD adds the fifth, then the octave */
        static const float RAT[3] = {1.0f, 1.5f, 2.0f};
        float t60 = 0.3f * tb_exp2f(r->ma * 4.74f);
        int32_t cap = (int32_t)(sr / 14.0f) + 4, off = 0;
        r->rs_cap = cap; /* (the combs' length, read every sample: worked out here) */
        for (i = 0; i < 3; i++) {
            float len = tb_clampf(sr / (r->root_hz * RAT[i]), 8.0f, (float)(cap - 4));
            if (p->rs_detune > 0.0f && i) /* DETUNE: the fifth up, the octave down, up to ~30 cents */
                len = tb_clampf(len * (1.0f + (i == 1 ? -0.018f : 0.018f) * tb_clampf(p->rs_detune, 0.0f, 1.0f)), 8.0f, (float)(cap - 4));
            r->rs_off[i] = off;
            off += cap;
            r->rs_len[i] = len;
            r->rs_g[i] = r->frozen ? 0.9995f : tb_exp2f(-9.9657843f * len / (t60 * sr));
        }
        r->rs_w[0] = 1.0f;
        r->rs_w[1] = tb_clampf(r->mb * 2.0f, 0.0f, 1.0f) * 0.8f;
        r->rs_w[2] = tb_clampf(r->mb * 2.0f - 1.0f, 0.0f, 1.0f) * 0.6f;
        r->rs_lp_c = tb_onepole_coef(tb_clampf(p->damp_hz, 300.0f, 0.4f * sr), sr);
        break;
    }
    case RM_TAPE: /* WEAR: the loop darker and more saturated; the time and feedback are the delay's */
        r->tp_wear = r->mb;
        r->tp_lp_c = tb_onepole_coef(tb_clampf(7000.0f * tb_exp2f(-r->mb * 3.6f), 200.0f, 0.4f * sr), sr);
        r->tp_hp_c = tb_onepole_coef(70.0f, sr);
        break;
    case RM_SMEAR: /* GRAIN 20..250 ms; SMEAR: the spread and the feedback; R_TUNE the grains' pitch */
        r->gr_len = 0.02f * tb_exp2f(r->ma * 3.64f) * sr;
        r->gr_rate = r->root_hz * 0.01f;
        r->gr_spread = r->mb * 0.25f * sr;
        r->gr_fb = r->frozen ? 0.8f : r->mb * 0.8f; /* (four grains in phase sum to 2: x 0.6 x 0.8 stays below 1) */
        break;
    default:
        break;
    }
}

void tb_rumble_hit(tb_rumble_t *r, float amt)
{
    if (r->mach != RM_ROLLER || amt <= 0.0f || r->feed_target < 0.5f) /* (SEND CUT, FREEZE: no new hit) */
        return;
    r->ro_duck = 1.0f;
    r->ro_sus = 1.0f;
    r->ro_amp = tb_clampf(amt, 0.0f, 1.5f);
}

/* the machines in place of the hall / delay (x: the send after the IN drive) */
static float roller(tb_rumble_t *r)
{
    float inc = r->root_hz * r->inv_sr, t = r->ro_ph, s, d = r->ro_duck;
    /* a saw (band-limited at its edge) over a sine: TONE shapes it from there */
    s = 2.0f * t - 1.0f;
    if (t < inc)
        s -= (t / inc) * 2.0f - (t / inc) * (t / inc) - 1.0f;
    else if (t > 1.0f - inc) {
        float u = (t - 1.0f) / inc;
        s -= u * u + 2.0f * u + 1.0f;
    }
    s = s * r->ro_wave + tb_sin_turns(t) * 0.6f; /* (WAVE 0.5) half a saw over the sine: round, enough on top for GRIT */
    if (r->ro_sub > 0.0f) { /* SUB: a sine an octave below */
        s += tb_sin_turns(r->ro_ph2) * 0.8f * r->ro_sub;
        r->ro_ph2 += inc * 0.5f;
        if (r->ro_ph2 >= 1.0f)
            r->ro_ph2 -= 1.0f;
    }
    t += inc;
    if (t >= 1.0f)
        t -= 1.0f;
    r->ro_ph = t;
    r->ro_duck *= r->ro_duck_c;
    r->ro_sus *= r->ro_sus_c;
    return s * (1.0f - d) * (1.0f - d) * r->ro_sus * r->ro_amp * RO_OUT;
}
static float comb_read(const tb_rumble_t *r, int i)
{
    float rp = (float)r->rs_wp[i] - r->rs_len[i], fr, a, b;
    int32_t cap = r->rs_cap, i0, i1;
    if (rp < 0.0f)
        rp += (float)cap;
    i0 = (int32_t)rp;
    fr = rp - (float)i0;
    if (i0 >= cap)
        i0 -= cap;
    i1 = i0 + 1 >= cap ? 0 : i0 + 1;
    a = (float)r->fdn[r->rs_off[i] + i0];
    b = (float)r->fdn[r->rs_off[i] + i1];
    return (a + (b - a) * fr) * (1.0f / DLY_SCALE);
}
static float resonator(tb_rumble_t *r, float x)
{
    float y = 0.0f;
    int32_t cap = r->rs_cap;
    int i;
    for (i = 0; i < 3; i++) {
        float o = comb_read(r, i), w;
        r->rs_lp[i] += (o - r->rs_lp[i]) * (1.0f - r->rs_lp_c); /* the loop's damping (DAMP) */
        w = tb_clampf(x * 0.25f + r->rs_lp[i] * r->rs_g[i], -3.99f, 3.99f);
        r->fdn[r->rs_off[i] + r->rs_wp[i]] = (int16_t)(w * DLY_SCALE);
        if (++r->rs_wp[i] >= cap)
            r->rs_wp[i] = 0;
        y += o * r->rs_w[i];
    }
    return y * RS_OUT;
}
static float tape(tb_rumble_t *r, float x)
{
    float d, y, fbk;
    r->dly_t += (r->dly_t_target - r->dly_t) * 0.0002f; /* a tape's time changes slowly: a pitch bend */
    /* WOW (0.5 Hz) and flutter (6.3 Hz): the read point sways (WOW 0: none) */
    r->tp_ph[0] += 0.5f * r->inv_sr;
    r->tp_ph[1] += 6.3f * r->inv_sr;
    if (r->tp_ph[0] >= 1.0f)
        r->tp_ph[0] -= 1.0f;
    if (r->tp_ph[1] >= 1.0f)
        r->tp_ph[1] -= 1.0f;
    d = r->dly_t * (1.0f + r->ma * (0.006f * tb_sin_turns(r->tp_ph[0]) + r->tp_flut * tb_sin_turns(r->tp_ph[1])));
    y = dly_read(r, tb_clampf(d, 2.0f, (float)(TB_DLY_MAX - 4)));
    /* the loop: darker each time round (WEAR), no mud below 70 Hz, saturated (gain never above 1) */
    fbk = tb_op_lp(&r->fb_lp, y, r->tp_lp_c);
    r->tp_hp = fbk + (r->tp_hp - fbk) * r->tp_hp_c;
    fbk -= r->tp_hp;
    if (!r->frozen) {
        float g = 1.0f + r->tp_wear * 3.0f;
        fbk = tb_softclip(fbk * g) / g;
    }
    fbk *= r->fb;
    r->dly[r->dly_w] = (int16_t)(tb_clampf(x + fbk, -3.99f, 3.99f) * DLY_SCALE);
    if (++r->dly_w >= TB_DLY_MAX)
        r->dly_w = 0;
    return y * TP_OUT;
}
static float smear(tb_rumble_t *r, float x)
{
    float y = 0.0f, len = r->gr_len, inv = 1.0f / len;
    int i;
    for (i = 0; i < 4; i++) {
        float g = r->gr_pos[i];
        if (g < 0.0f) { /* waiting to start (staggered), or a new grain: where it reads from */
            g += inv;
            if (g >= 0.0f)
                g = 0.0f;
            r->gr_pos[i] = g;
            if (g < 0.0f)
                continue;
        }
        {
            float w = tb_sin_turns(g * 0.5f), back;
            if (g == 0.0f) { /* a new grain: its start back in the line (behind the write, the spread at random) */
                r->gr_seed = r->gr_seed * 1664525u + 1013904223u;
                r->gr_back[i] = len * tb_maxf(r->gr_rate, 1.0f) + 64.0f +
                                  r->gr_spread * (float)(r->gr_seed >> 8) * (1.0f / 16777216.0f);
                r->gr_dir &= (uint8_t)~(1u << i);
                if (r->sm_rev > 0.0f) { /* REVERSE: this grain backwards (from near the write, away from it) */
                    uint32_t q = r->gr_seed * 2654435761u;
                    if ((float)(q >> 8) * (1.0f / 16777216.0f) < r->sm_rev) {
                        r->gr_dir |= (uint8_t)(1u << i);
                        r->gr_back[i] -= len * tb_maxf(r->gr_rate, 1.0f);
                    }
                }
            }
            if (r->gr_dir >> i & 1u)
                back = r->gr_back[i] + g * len * (r->gr_rate + 1.0f);
            else
                back = r->gr_back[i] - g * len * (r->gr_rate - 1.0f);
            y += dly_read(r, tb_clampf(back, 2.0f, (float)(TB_DLY_MAX - 4))) * w * w;
            g += inv;
            r->gr_pos[i] = g >= 1.0f ? 0.0f : g;
        }
    }
    r->gr_y = y * 0.6f;
    y *= 0.6f * GR_OUT;
    r->dly[r->dly_w] = (int16_t)(tb_clampf(x + r->gr_y * r->gr_fb, -3.99f, 3.99f) * DLY_SCALE);
    if (++r->dly_w >= TB_DLY_MAX)
        r->dly_w = 0;
    return y;
}

float tb_rumble_tap(tb_rumble_t *r, float pre, float post, float tailw, int tap, int post_drive)
{
    float x = post_drive ? post : pre;
    float body = tb_svf_lp(&r->body, &r->body_c, x); /* always run: switching the tap does not click */
    if (tap == 1)
        return body;
    if (tap == 2)
        return x * tailw;
    return x;
}

/* a line's read, d samples back (fractional, linear) */
static float fdn_read(const tb_rumble_t *r, int i, float d)
{
    float rp = (float)r->fdn_w[i] - d, fr, a, b;
    int32_t i0, i1, cap = r->fdn_cap[i];
    if (rp < 0.0f)
        rp += (float)cap;
    i0 = (int32_t)rp;
    fr = rp - (float)i0;
    if (i0 >= cap)
        i0 -= cap;
    i1 = i0 + 1 >= cap ? 0 : i0 + 1;
    a = (float)r->fdn[r->fdn_off[i] + i0];
    b = (float)r->fdn[r->fdn_off[i] + i1];
    return (a + (b - a) * fr) * (1.0f / DLY_SCALE);
}

static float reverb(tb_rumble_t *r, float x)
{
    float o[TB_FDN_N], y, d;
    int i;
    /* pre-delay: its length glides (~30 ms) and is read between samples: a change bends, never clicks */
    {
        float rp, fr;
        int32_t i0, i1;
        r->pre_now += (r->pre_len - r->pre_now) * 0.0008f;
        r->pre[r->pre_w] = (int16_t)(tb_clampf(x, -3.99f, 3.99f) * DLY_SCALE);
        rp = (float)r->pre_w - r->pre_now;
        if (rp < 0.0f)
            rp += (float)TB_PRE_MAX;
        i0 = (int32_t)rp;
        fr = rp - (float)i0;
        if (i0 >= TB_PRE_MAX)
            i0 -= TB_PRE_MAX;
        i1 = i0 + 1 >= TB_PRE_MAX ? 0 : i0 + 1;
        x = ((float)r->pre[i0] + ((float)r->pre[i1] - (float)r->pre[i0]) * fr) * (1.0f / DLY_SCALE);
        if (++r->pre_w >= TB_PRE_MAX)
            r->pre_w = 0;
    }
    /* four input allpasses: the hit smeared into a dense wash before it enters the network */
    for (i = 0; i < TB_AP_N; i++) {
        float *buf = r->ap + r->ap_off[i], z;
        int32_t w = r->ap_w[i], rd = w - r->ap_len[i];
        if (rd < 0)
            rd += r->ap_len[i] + 1;
        z = buf[rd];
        r->ap_g_now[i] += (r->ap_g[i] - r->ap_g_now[i]) * 0.002f;
        y = -r->ap_g_now[i] * x + z;
        buf[w] = x + r->ap_g_now[i] * y;
        if (++w > r->ap_len[i])
            w = 0;
        r->ap_w[i] = w;
        x = y;
    }
    /* the network: read (half the lines sway, frozen all of them: a held tail must not stand still and ring), damp,
     * apply the decay */
    r->damp_now += (r->damp_c - r->damp_now) * 0.002f;
    {
        static const int8_t LFO_OF[TB_FDN_N] = {2, 4, 0, 5, 7, 1, 6, 3}; /* lfo k on line k's index; +4: its partner */
        float sw[4];
        for (i = 0; i < 4; i++) {
            r->lfo_ph[i] += r->lfo_inc[i];
            if (r->lfo_ph[i] >= 1.0f)
                r->lfo_ph[i] -= 1.0f;
            if (!r->eco || (r->cnt & 15u) == 0u)
                r->lfo_sw[i] = tb_sin_turns(r->lfo_ph[i]);
            sw[i] = r->lfo_sw[i];
        }
        for (i = 0; i < TB_FDN_N; i++) {
            int k = LFO_OF[i];
            r->fdn_len_now[i] += (r->fdn_len[i] - r->fdn_len_now[i]) * 0.0008f;
            o[i] = r->fdn_len_now[i];
            if (k < 4)
                o[i] += r->mod_depth * (1.0f + sw[k]);
            else if (r->frozen)
                o[i] += r->mod_depth * (1.0f - sw[k - 4]);
        }
    }
    for (i = 0; i < TB_FDN_N; i++) {
        float len = o[i];
        r->fdn_g_now[i] += (r->fdn_g[i] - r->fdn_g_now[i]) * 0.002f;
        d = fdn_read(r, i, len);
        r->fdn_lp[i] = d + (r->fdn_lp[i] - d) * r->damp_now;
        o[i] = r->fdn_lp[i] * r->fdn_g_now[i];
    }
    /* the outputs: every line, signs alternating (taken before the mix: decorrelated); the second one (the stereo
     * side) with another pattern, orthogonal to the first */
    y = o[0] - o[1] + o[2] - o[3] + o[4] - o[5] + o[6] - o[7];
    r->rv_b = (o[0] + o[1] - o[2] - o[3] + o[4] + o[5] - o[6] - o[7]) * RV_OUT;
    /* the mix: an 8-point Hadamard transform, scaled by 1/sqrt(8) (energy kept: lossless at gain 1) */
    {
        int h, j;
        for (h = 1; h < TB_FDN_N; h <<= 1)
            for (i = 0; i < TB_FDN_N; i += h << 1)
                for (j = i; j < i + h; j++) {
                    float a = o[j], b = o[j + h];
                    o[j] = a + b;
                    o[j + h] = a - b;
                }
    }
    for (i = 0; i < TB_FDN_N; i++) {
        /* the input into every line with its own sign; a safety bound far above any musical level */
        float v = o[i] * 0.35355339f + ((0x96 >> i) & 1 ? -x : x) * 0.35f;
        int16_t *buf = r->fdn + r->fdn_off[i];
        v = tb_clampf(v, -3.99f, 3.99f) * DLY_SCALE;
        buf[r->fdn_w[i]] = (int16_t)(v + (v < 0.0f ? -0.5f : 0.5f)); /* rounded: a cut toward 0 eats the tail */
        if (++r->fdn_w[i] >= r->fdn_cap[i])
            r->fdn_w[i] = 0;
    }
    return y * RV_OUT;
}

static float delay(tb_rumble_t *r, float x)
{
    float rp, frac, a, b, y, fbk;
    int32_t i0, i1;
    r->dly_t += (r->dly_t_target - r->dly_t) * 0.0008f; /* ~30 ms glide: time changes bend, not click */
    rp = (float)r->dly_w - r->dly_t;
    if (rp < 0.0f)
        rp += (float)TB_DLY_MAX;
    i0 = (int32_t)rp;
    frac = rp - (float)i0;
    i1 = i0 + 1;
    if (i1 >= TB_DLY_MAX)
        i1 = 0;
    a = (float)r->dly[i0] * (1.0f / DLY_SCALE);
    b = (float)r->dly[i1] * (1.0f / DLY_SCALE);
    y = a + (b - a) * frac;
    /* feedback: low-pass, then the FB drive slot, bounded */
    fbk = tb_op_lp(&r->fb_lp, y, r->fb_lp_c);
    if (!r->frozen)
        fbk = tb_drive(&r->drv_fb, fbk);
    fbk *= r->fb;
    {
        float wv = tb_clampf(x + fbk, -3.99f, 3.99f);
        r->dly[r->dly_w] = (int16_t)(wv * DLY_SCALE);
    }
    if (++r->dly_w >= TB_DLY_MAX)
        r->dly_w = 0;
    return y;
}

/* a read of the delay line, d samples back (fractional, linear) */
static float dly_read(const tb_rumble_t *r, float d)
{
    float rp = (float)r->dly_w - d, frac, a, b;
    int32_t i0, i1;
    if (rp < 0.0f)
        rp += (float)TB_DLY_MAX;
    i0 = (int32_t)rp;
    frac = rp - (float)i0;
    if (i0 >= TB_DLY_MAX)
        i0 -= TB_DLY_MAX;
    i1 = i0 + 1 >= TB_DLY_MAX ? 0 : i0 + 1;
    a = (float)r->dly[i0] * (1.0f / DLY_SCALE);
    b = (float)r->dly[i1] * (1.0f / DLY_SCALE);
    return a + (b - a) * frac;
}

/* the multiband echoes: one line, three reads, each through its band; each band's repeats return at its own time
 * (the low band's repeat is read where the low band was written, and so on: what leaks across the bands is small) */
static float mb_delay(tb_rumble_t *r, float x)
{
    float lo, mid, hi, y, fbk;
    int i;
    for (i = 0; i < 3; i++)
        r->mb_t[i] += (r->mb_t_target[i] - r->mb_t[i]) * 0.0008f;
    lo = tb_svf_lp(&r->mb_f[0], &r->mb_c[0], dly_read(r, r->mb_t[0]));
    mid = tb_svf_bp(&r->mb_f[1], &r->mb_c[1], dly_read(r, r->mb_t[1]));
    hi = tb_svf_hp(&r->mb_f[2], &r->mb_c[2], dly_read(r, r->mb_t[2]));
    y = lo + mid * 1.3f + hi;
    /* the bands overlap: their gains sum to ~1.47 at worst, so the loop gets 0.68 (FEEDBACK 1 never runs away) */
    fbk = tb_op_lp(&r->fb_lp, (lo + mid + hi) * 0.68f, r->fb_lp_c);
    if (!r->frozen)
        fbk = tb_drive(&r->drv_fb, fbk);
    fbk *= r->fb;
    r->dly[r->dly_w] = (int16_t)(tb_clampf(x + fbk, -3.99f, 3.99f) * DLY_SCALE);
    if (++r->dly_w >= TB_DLY_MAX)
        r->dly_w = 0;
    return y;
}

float tb_rumble_tick(tb_rumble_t *r, float x, float g_lo, float g_hi)
{
    float y;
    r->feed += (r->feed_target - r->feed) * r->feed_a;
    r->ret += (r->ret_target - r->ret) * r->ret_a;
    x *= r->feed;
    r->meter_in = tb_maxf(r->meter_in * 0.9995f, tb_absf(x));
    /* IN drive (with DC removal after the asymmetric and fold types) */
    if (r->drv_in.type != DRV_OFF) {
        x = tb_drive(&r->drv_in, x);
        if (r->drv_in.type == DRV_ASYM || r->drv_in.type == DRV_FOLD)
            x = tb_dc(&r->dc_in, x, r->dc_r);
    }
    r->rv_b = 0.0f;
    if (r->mach == RM_ROLLER)
        y = roller(r);
    else if (r->mach == RM_RESON)
        y = resonator(r, x);
    else if (r->mach == RM_TAPE)
        y = tape(r, x);
    else if (r->mach == RM_SMEAR)
        y = smear(r, x);
    else
    switch (r->route) {
    case RT_DELAY: y = delay(r, x); break;
    case RT_DLY_REV: y = reverb(r, delay(r, x)); break;
    case RT_REV_DLY: y = delay(r, reverb(r, x)); r->rv_b = 0.0f; break;
    case RT_PARALLEL: y = reverb(r, x) + delay(r, x) * 0.7f; break;
    case RT_MULTI: y = reverb(r, x); y += mb_delay(r, y) * 0.8f; break;
    default: y = reverb(r, x); break;
    }
    /* HP, the RETURN drive (GRIT), then TONE: the drive's harmonics go through the steep low-pass; their coefficients
     * glide (a knob or a lock never steps the filters) */
    if ((r->cnt++ & 15u) == 0u) {
        tb_svf_glide(&r->hp_cn, &r->hp_c, 0.3f);
        tb_svf_glide(&r->lp_cn, &r->lp_c, 0.3f);
        tb_svf_glide(&r->lp2_cn, &r->lp2_c, 0.3f);
    }
    y = tb_svf_hp(&r->hp, &r->hp_cn, y);
    if (r->drv_ret.type != DRV_OFF) {
        y = tb_drive(&r->drv_ret, y);
        if (r->drv_ret.type == DRV_ASYM)
            y = tb_dc(&r->dc_ret, y, r->dc_r);
    }
    y = tb_svf_lp(&r->lp, &r->lp_cn, y);
    y = tb_svf_lp(&r->lp2, &r->lp2_cn, y);
    if (r->plp_on)
        y = tb_svf_lp(&r->plp, &r->plp_c, y);
    /* the side: the hall's second output above 150 Hz, under the same TONE (12 dB), WIDTH deep */
    {
        float s = tb_svf_hp(&r->s_hp, &r->s_hp_c, r->rv_b);
        s = tb_svf_hp(&r->s_hp2, &r->s_hp_c, s); /* 24 dB: below ~120 Hz mono, as the tutorials keep it */
        s = tb_svf_lp(&r->s_lp, &r->lp_cn, s);
        r->side = s * r->width * 2.5f;
    }
    /* BAND CUT punch-in: crossfade to a band-pass (the sub goes, the rough mids stay) */
    r->band += (r->band_target - r->band) * r->ret_a;
    if (r->band > 0.0005f) {
        float bp = tb_svf_bp(&r->band_f, &r->band_c, y);
        y = y + (bp * 1.4f - y) * r->band;
    }
    /* the Volume Shaper: one gain, or split low / high at the crossover (complementary: equal depths sum flat) */
    if (r->split_on) {
        float lo = tb_op_lp(&r->split, y, r->split_c);
        y = lo * g_lo + (y - lo) * g_hi;
        r->side *= g_hi;
    } else {
        y *= g_lo;
        r->side *= g_lo;
    }
    r->cutg += (r->cut_target - r->cutg) * (r->cut_target < r->cutg ? r->cut_down : r->cut_up);
    y *= r->ret * r->cutg;
    r->side *= r->ret * r->cutg; /* (BAND CUT keeps it: it has no sub) */
    if (!(y == y)) /* never a NaN out of the Rumble */
        y = 0.0f;
    if (!(r->side == r->side))
        r->side = 0.0f;
    r->meter_out = tb_maxf(r->meter_out * 0.9995f, tb_absf(y));
    return y;
}
