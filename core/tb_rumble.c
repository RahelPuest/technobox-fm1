/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
#include "tb_rumble.h"

/* hall line lengths at 44.1 kHz and SIZE 1 (mutually prime-ish, 38..65 ms) */
static const int32_t FDN_BASE[TB_FDN_N] = {1693, 1979, 2311, 2861};
#define AP1_BASE 241
#define AP2_BASE 587
#define DLY_SCALE 8192.0f

static void r_zero(void *p, uint32_t n)
{
    char *b = (char *)p;
    while (n--)
        *b++ = 0;
}

void tb_rumble_clear(tb_rumble_t *r)
{
    r_zero(r->pre, sizeof r->pre);
    r_zero(r->ap1, sizeof r->ap1);
    r_zero(r->ap2, sizeof r->ap2);
    r_zero(r->fdn, sizeof r->fdn);
    r_zero(r->dly, sizeof r->dly);
    r_zero(r->fdn_lp, sizeof r->fdn_lp);
    r->fb_lp.y = 0.0f;
    r->hp.ic1 = r->hp.ic2 = r->lp.ic1 = r->lp.ic2 = r->plp.ic1 = r->plp.ic2 = 0.0f;
    r->body.ic1 = r->body.ic2 = 0.0f;
    r->band_f.ic1 = r->band_f.ic2 = 0.0f;
    r->dc_in.x1 = r->dc_in.y1 = r->dc_ret.x1 = r->dc_ret.y1 = 0.0f;
    r->split.y = 0.0f;
}

void tb_rumble_init(tb_rumble_t *r, float sr)
{
    int i;
    r_zero(r, sizeof *r);
    if (sr > (float)TB_SR_MAX)
        sr = (float)TB_SR_MAX;
    r->sr = sr;
    r->inv_sr = 1.0f / sr;
    r->ap1_len = (int32_t)((float)AP1_BASE * sr / 44100.0f);
    r->ap2_len = (int32_t)((float)AP2_BASE * sr / 44100.0f);
    for (i = 0; i < TB_FDN_N; i++) {
        r->fdn_len[i] = FDN_BASE[i];
        r->fdn_g[i] = r->fdn_g_now[i] = 0.5f;
    }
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
    tb_svf_set(&r->body_c, 140.0f, 0.6f, sr);
    tb_svf_set(&r->band_c, 900.0f, 1.4f, sr);
    tb_drive_set(&r->drv_in, DRV_OFF, 0.0f, 0.0f);
    tb_drive_set(&r->drv_fb, DRV_OFF, 0.0f, 0.0f);
    tb_drive_set(&r->drv_ret, DRV_OFF, 0.0f, 0.0f);
}

float tb_sync_beats(int s)
{
    static const float B[12] = {0.0f, 0.125f, 0.16666667f, 0.25f, 0.33333333f, 0.375f, 0.5f, 0.66666667f, 0.75f, 1.0f, 1.5f, 2.0f};
    return (s > 0 && s < 12) ? B[s] : 0.0f;
}

static const uint8_t IN_TYPES[4] = {DRV_OFF, DRV_SOFT, DRV_ASYM, DRV_FOLD};
static const uint8_t FB_TYPES[4] = {DRV_OFF, DRV_SOFT, DRV_HARD, DRV_CRUSH};
static const uint8_t RET_TYPES[4] = {DRV_OFF, DRV_SOFT, DRV_ASYM, DRV_HARD};

void tb_rumble_params(tb_rumble_t *r, const tb_rumble_par_t *p)
{
    float sr = r->sr, size = tb_clampf(p->size, 0.0f, 1.0f), scale = (0.35f + 0.65f * size) * sr / 44100.0f, t60;
    int i;
    r->pre_len = tb_clampf(p->predelay_ms * 0.001f * sr, 1.0f, (float)(TB_PRE_MAX - 4));
    r->frozen = (uint8_t)(p->freeze != 0);
    t60 = tb_clampf(p->decay_s, 0.1f, 30.0f);
    for (i = 0; i < TB_FDN_N; i++) {
        int32_t len = (int32_t)((float)FDN_BASE[i] * scale);
        if (len > TB_FDN_MAX - 1)
            len = TB_FDN_MAX - 1;
        if (len < 64)
            len = 64;
        r->fdn_len[i] = len;
        /* per-line gain for the T60: 10^(-3 len / (T60 sr)); Freeze holds it at 1 (lossless) */
        r->fdn_g[i] = r->frozen ? 1.0f : tb_exp2f(-9.9657843f * (float)len / (t60 * sr));
    }
    r->damp_c = r->frozen ? 0.0f : tb_onepole_coef(tb_clampf(p->damp_hz, 200.0f, 0.45f * sr), sr);
    /* delay time: synced to the tempo or free, in samples; slewed in the tick */
    {
        float beats = tb_sync_beats(p->dsync), ms = p->dtime_ms;
        if (beats > 0.0f) {
            ms = beats * 60000.0f / tb_clampf(p->tempo, 20.0f, 400.0f);
            while (ms * 0.001f * sr > (float)(TB_DLY_MAX - 4)) /* too long (1/2 below 120 BPM): half, still in time */
                ms *= 0.5f;
        }
        r->dly_t_target = tb_clampf(ms * 0.001f * sr, 2.0f, (float)(TB_DLY_MAX - 4));
    }
    r->fb = r->frozen ? 1.0f : tb_clampf(p->fb, 0.0f, 0.98f); /* Freeze holds the delay too */
    r->fb_lp_c = tb_onepole_coef(tb_clampf(p->fblp_hz, 100.0f, 0.45f * sr), sr);
    tb_drive_set(&r->drv_in, IN_TYPES[p->in_type & 3], p->in_drive, p->in_trim);
    tb_drive_set(&r->drv_fb, FB_TYPES[p->fb_type & 3], p->fb_drive, p->fb_trim);
    tb_drive_set(&r->drv_ret, RET_TYPES[p->ret_type & 3], p->ret_drive, p->ret_trim);
    tb_svf_set(&r->hp_c, p->hp_hz, 0.707f, sr);
    tb_svf_set(&r->lp_c, p->lp_hz, 0.707f + tb_clampf(p->lp_res, 0.0f, 1.0f) * tb_clampf(p->lp_res, 0.0f, 1.0f) * 5.3f, sr);
    r->plp_on = (uint8_t)(p->postlp_hz < 19999.0f);
    tb_svf_set(&r->plp_c, p->postlp_hz, 0.6f, sr);
    r->route = (uint8_t)(p->route & 3);
    r->feed_target = (p->sendcut || p->freeze) ? 0.0f : 1.0f;
    r->ret_target = p->mute ? 0.0f : tb_clampf(p->level, 0.0f, 1.5f);
    r->cut_target = 1.0f - tb_clampf(p->cut, 0.0f, 1.0f);
    r->band_target = tb_clampf(p->bandcut, 0.0f, 1.0f);
    r->split_on = (uint8_t)(p->split_hz >= 1.0f);
    r->split_c = tb_onepole_coef(tb_clampf(p->split_hz, 20.0f, 2000.0f), sr);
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

static float reverb(tb_rumble_t *r, float x)
{
    float o[TB_FDN_N], s, y, d;
    int i;
    int32_t w = r->fdn_w;
    /* pre-delay (fractional read not needed: the length changes only between blocks) */
    {
        int32_t rd = r->pre_w - (int32_t)r->pre_len;
        if (rd < 0)
            rd += TB_PRE_MAX;
        r->pre[r->pre_w] = (int16_t)(tb_clampf(x, -3.99f, 3.99f) * DLY_SCALE);
        x = (float)r->pre[rd] * (1.0f / DLY_SCALE);
        if (++r->pre_w >= TB_PRE_MAX)
            r->pre_w = 0;
    }
    /* two input allpasses (g 0.6): the hit smeared before it enters the network */
    {
        int32_t rd = r->ap1_w - r->ap1_len;
        float z;
        if (rd < 0)
            rd += TB_AP1_MAX;
        z = r->ap1[rd];
        y = -0.6f * x + z;
        r->ap1[r->ap1_w] = x + 0.6f * y;
        if (++r->ap1_w >= TB_AP1_MAX)
            r->ap1_w = 0;
        x = y;
        rd = r->ap2_w - r->ap2_len;
        if (rd < 0)
            rd += TB_AP2_MAX;
        z = r->ap2[rd];
        y = -0.6f * x + z;
        r->ap2[r->ap2_w] = x + 0.6f * y;
        if (++r->ap2_w >= TB_AP2_MAX)
            r->ap2_w = 0;
        x = y;
    }
    /* the network: read, damp, mix (Householder: o_i - 0.5 * sum), write back with the input */
    r->damp_now += (r->damp_c - r->damp_now) * 0.002f;
    s = 0.0f;
    for (i = 0; i < TB_FDN_N; i++) {
        int32_t rd = w - r->fdn_len[i];
        if (rd < 0)
            rd += TB_FDN_MAX;
        r->fdn_g_now[i] += (r->fdn_g[i] - r->fdn_g_now[i]) * 0.002f;
        d = r->fdn[i][rd];
        r->fdn_lp[i] = d + (r->fdn_lp[i] - d) * r->damp_now;
        o[i] = r->fdn_lp[i] * r->fdn_g_now[i];
        s += o[i];
    }
    s *= 0.5f;
    y = 0.0f;
    for (i = 0; i < TB_FDN_N; i++) {
        float v = o[i] - s + x * 0.5f;
        /* a safety bound far above any musical level: never an unbounded rise */
        r->fdn[i][w] = tb_clampf(v, -8.0f, 8.0f);
        y += (i & 1) ? -o[i] : o[i];
    }
    if (++w >= TB_FDN_MAX)
        w = 0;
    r->fdn_w = w;
    return y * 0.7f;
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
    switch (r->route) {
    case RT_DELAY: y = delay(r, x); break;
    case RT_DLY_REV: y = reverb(r, delay(r, x)); break;
    case RT_REV_DLY: y = delay(r, reverb(r, x)); break;
    default: y = reverb(r, x); break;
    }
    /* HP / LP, then the RETURN drive, then the optional post low-pass that darkens what the drive added */
    y = tb_svf_hp(&r->hp, &r->hp_c, y);
    y = tb_svf_lp(&r->lp, &r->lp_c, y);
    if (r->drv_ret.type != DRV_OFF) {
        y = tb_drive(&r->drv_ret, y);
        if (r->drv_ret.type == DRV_ASYM)
            y = tb_dc(&r->dc_ret, y, r->dc_r);
    }
    if (r->plp_on)
        y = tb_svf_lp(&r->plp, &r->plp_c, y);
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
    } else {
        y *= g_lo;
    }
    r->cutg += (r->cut_target - r->cutg) * (r->cut_target < r->cutg ? r->cut_down : r->cut_up);
    y *= r->ret * r->cutg;
    if (!(y == y)) /* never a NaN out of the Rumble */
        y = 0.0f;
    r->meter_out = tb_maxf(r->meter_out * 0.9995f, tb_absf(y));
    return y;
}
