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
#define RV_OUT 0.77f /* the hall's return level (set against the 4-line hall it replaced: the same loudness) */

static void r_zero(void *p, uint32_t n)
{
    char *b = (char *)p;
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
    {
        int32_t off = 0;
        for (i = 0; i < TB_AP_N; i++) {
            r->ap_off[i] = off;
            r->ap_len[i] = (int32_t)((float)AP_BASE[i] * sr / 44100.0f);
            off += r->ap_len[i] + 1;
        }
        off = 0;
        for (i = 0; i < TB_FDN_N; i++) { /* each line's room: its longest (SIZE 1) plus the sway, at this rate */
            r->fdn_off[i] = off;
            r->fdn_cap[i] = (int32_t)((float)(FDN_BASE[i] + TB_FDN_MOD + 4) * sr / 44100.0f) + 4;
            off += r->fdn_cap[i];
            r->fdn_len[i] = (float)FDN_BASE[i];
            r->fdn_g[i] = r->fdn_g_now[i] = 0.5f;
        }
    }
    /* the two swaying lines: 0.61 and 0.83 Hz, apart so that they never line up */
    r->lfo_inc[0] = 0.61f / sr;
    r->lfo_inc[1] = 0.83f / sr;
    r->lfo_ph[1] = 0.25f;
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
        float len = (float)FDN_BASE[i] * scale;
        if (len < 64.0f)
            len = 64.0f;
        r->fdn_len[i] = len;
        /* per-line gain for the T60: 10^(-3 len / (T60 sr)); Freeze holds it at 1 (lossless) */
        r->fdn_g[i] = r->frozen ? 1.0f : tb_exp2f(-9.9657843f * len / (t60 * sr));
    }
    r->mod_depth = (float)TB_FDN_MOD * 0.5f * sr / 44100.0f * (0.4f + 0.6f * size);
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
    /* four input allpasses: the hit smeared into a dense wash before it enters the network */
    for (i = 0; i < TB_AP_N; i++) {
        float *buf = r->ap + r->ap_off[i], z;
        int32_t w = r->ap_w[i], rd = w - r->ap_len[i];
        if (rd < 0)
            rd += r->ap_len[i] + 1;
        z = buf[rd];
        y = -AP_G[i] * x + z;
        buf[w] = x + AP_G[i] * y;
        if (++w > r->ap_len[i])
            w = 0;
        r->ap_w[i] = w;
        x = y;
    }
    /* the network: read (lines 2 and 5 sway), damp, apply the decay */
    r->damp_now += (r->damp_c - r->damp_now) * 0.002f;
    for (i = 0; i < 2; i++) {
        r->lfo_ph[i] += r->lfo_inc[i];
        if (r->lfo_ph[i] >= 1.0f)
            r->lfo_ph[i] -= 1.0f;
    }
    for (i = 0; i < TB_FDN_N; i++) {
        float len = r->fdn_len[i];
        if (i == 2)
            len += r->mod_depth * (1.0f + tb_sin_turns(r->lfo_ph[0]));
        else if (i == 5)
            len += r->mod_depth * (1.0f + tb_sin_turns(r->lfo_ph[1]));
        r->fdn_g_now[i] += (r->fdn_g[i] - r->fdn_g_now[i]) * 0.002f;
        d = fdn_read(r, i, len);
        r->fdn_lp[i] = d + (r->fdn_lp[i] - d) * r->damp_now;
        o[i] = r->fdn_lp[i] * r->fdn_g_now[i];
    }
    /* the output: every line, signs alternating (taken before the mix: decorrelated) */
    y = o[0] - o[1] + o[2] - o[3] + o[4] - o[5] + o[6] - o[7];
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
