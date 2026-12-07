/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
#include "tb_kick.h"

void tb_kick_init(tb_kick_t *k, float sr, uint32_t seed)
{
    int i;
    char *b = (char *)k;
    for (i = 0; i < (int)sizeof *k; i++)
        b[i] = 0;
    k->sr = sr;
    k->inv_sr = 1.0f / sr;
    k->v[0].rng.s = seed | 1u;
    k->v[1].rng.s = (seed * 2654435761u) | 1u;
    k->v[2].rng.s = (seed * 2246822519u) | 1u;
    k->v[3].rng.s = (seed * 3266489917u) | 1u;
    tb_kick_set_machine(k, M_K909);
}

void tb_kick_set_machine(tb_kick_t *k, int machine)
{
    const tb_machine_desc_t *d = tb_machine_desc(machine);
    int i;
    k->machine = d->kind == MK_KICK ? machine : M_K909;
    for (i = 0; i < TB_NMP; i++)
        k->p[i] = tb_machine_desc(k->machine)->p[i].def;
    tb_kick_params(k, k->p);
}

void tb_kick_params(tb_kick_t *k, const float *mp)
{
    int i;
    float sr = k->sr;
    for (i = 0; i < TB_NMP; i++)
        k->p[i] = mp[i];
    k->amp_c = tb_t60_coef(k->p[2] * 0.001f, sr);
    k->fade_c = tb_expf(-1.0f / (0.003f * sr)); /* 3 ms de-click fade */
    k->fast_c = tb_expf(-125.0f / sr);           /* PUNCH's ~8 ms lift */
    k->swp2_c = 1.0f;
    k->fm_c = 1.0f;
    switch (k->machine) {
    case M_KWARE:
        k->swp_c = tb_expf(-1.0f / (0.0032f * sr));          /* stage 1: steep */
        k->swp2_c = tb_expf(-1.0f / (k->p[4] * 0.001f * sr)); /* stage 2: slow approach (SWEEP) */
        tb_svf_set(&k->clk_c, 2500.0f, 0.7f, sr);
        break;
    case M_KHAMMER:
        k->swp_c = tb_expf(-1.0f / (0.007f * sr));
        k->fm_c = tb_expf(-1.0f / (k->p[6] * 0.001f * sr));
        tb_svf_set(&k->clk_c, 3500.0f, 0.7f, sr);
        break;
    case M_KTAIL:
        k->swp_c = tb_expf(-1.0f / (0.010f * sr));
        tb_svf_set(&k->clk_c, 3000.0f, 0.8f, sr);
        k->tone_c = tb_onepole_coef(60.0f * tb_exp2f(k->p[7] * 5.0f), sr); /* 60 Hz .. 1.9 kHz: where the tail's overtones are */
        break;
    case M_KBOOM:
        k->swp_c = tb_expf(-1.0f / (k->p[5] * 0.001f * sr));
        k->hold_t = k->p[6] * k->p[2] * 0.0004f;             /* up to 40 % of the decay held near the top */
        tb_svf_set(&k->clk_c, 2000.0f, 0.7f, sr);
        break;
    case M_KDIST:
        k->swp_c = tb_expf(-1.0f / (k->p[6] * 0.001f * sr));
        k->tone_c = tb_onepole_coef(150.0f * tb_exp2f(k->p[7] * 5.5f), sr); /* 150 Hz .. 6.8 kHz over the clip */
        break;
    case M_KFM:
        k->swp_c = tb_expf(-1.0f / (0.009f * sr));
        k->fm_c = tb_expf(-1.0f / (k->p[6] * 0.001f * sr));
        break;
    case M_KLOFI:
        k->swp_c = tb_expf(-1.0f / (0.011f * sr));
        tb_svf_set(&k->clk_c, 1800.0f, 0.7f, sr);
        k->bits_q = tb_exp2f(-(12.0f - 9.0f * k->p[4]));      /* 12 .. 3 bits */
        k->rate_n = 1u + (uint32_t)(k->p[5] * k->p[5] * 15.0f); /* 1 .. 16 samples a value */
        break;
    case M_KDRIFT:
        k->swp_c = tb_expf(-1.0f / (k->p[6] * 0.001f * sr));
        tb_svf_set(&k->clk_c, 2400.0f, 0.7f, sr);
        break;
    default: /* 909 PUNCH */
        k->swp_c = tb_expf(-1.0f / (k->p[6] * 0.001f * sr));
        tb_svf_set(&k->clk_c, 1200.0f * tb_exp2f(k->p[7] * 2.5f), 0.7f, sr);
        break;
    }
}

static void hit(const tb_kick_t *k, tb_kvoice_t *o, tb_kvoice_t *v, float vel, float accent, float ratio)
{
    float dr = k->machine == M_KDRIFT ? k->p[4] : 0.0f;
    if (o->on && o->fade > 0.5f)
        o->fade = 0.999f; /* the old voice fades out over 3 ms */
    v->t = 0.0f;
    v->ph = 0.0f;
    v->fm_ph = 0.0f;
    v->fm_ph2 = 0.0f;
    v->amp = 1.0f;
    v->fade = 1.0f;
    v->e_fast = v->e_p = v->e_2 = v->e_fm = 1.0f;
    v->vel = tb_clampf(vel, 0.0f, 1.0f) * (1.0f + 0.55f * tb_clampf(accent, 0.0f, 1.0f));
    v->ratio = ratio;
    v->on = 1;
    v->clk.ic1 = v->clk.ic2 = 0.0f;
    v->tone.y = 0.0f;
    v->hold = 0.0f;
    v->hcnt = 0;
    /* ANALOG DRIFT: up to +-25 cents, +-20 % sweep, +-25 % decay per hit (its own noise: the ghosts drift too) */
    v->dr_p = v->dr_s = v->dr_d = 1.0f;
    if (k->machine == M_KDRIFT) { /* (only here: the other kicks' noise stays as it was) */
        v->dr_p = tb_exp2f(dr * tb_noise(&v->rng) * (25.0f / 1200.0f));
        v->dr_s = 1.0f + dr * 0.2f * tb_noise(&v->rng);
        v->dr_d = 1.0f + dr * 0.25f * tb_noise(&v->rng);
    }
}

void tb_kick_trigger(tb_kick_t *k, float vel, float accent)
{
    tb_kvoice_t *o = &k->v[k->cur];
    k->cur ^= 1u;
    hit(k, o, &k->v[k->cur], vel, accent, 1.0f);
}

void tb_kick_ghost(tb_kick_t *k, float vel, float accent, float ratio)
{
    tb_kvoice_t *o = &k->v[2 + k->gcur];
    k->gcur ^= 1u;
    hit(k, o, &k->v[2 + k->gcur], vel, accent, tb_clampf(ratio, 0.25f, 4.0f));
}

void tb_kick_panic(tb_kick_t *k)
{
    k->v[0].on = k->v[1].on = k->v[2].on = k->v[3].on = 0;
}

static float voice_tick(tb_kick_t *k, tb_kvoice_t *v, float *tailw)
{
    const float *p = k->p;
    float f0 = p[0], punch = p[1], s, freq, e_p, body, click = 0.0f, t = v->t;
    float env_fast = v->e_fast; /* ~8 ms */
    e_p = v->e_p;
    v->e_fast *= k->fast_c;
    v->e_p *= k->swp_c;
    switch (k->machine) {
    case M_KWARE: {
        /* two stage pitch envelope: steep fall, then a slow approach to the fundamental */
        {
            float e2 = v->e_2;
            v->e_2 *= k->swp2_c;
            freq = f0 * tb_exp2f(p[5] * (0.5f + 0.5f * punch) * e_p + p[6] * (1.0f / 12.0f) * e2);
        }
        if (t < 0.004f) {
            float n = tb_noise(&v->rng);
            click = tb_svf_hp(&v->clk, &k->clk_c, n) * (1.0f - t * 250.0f) * p[7] * 0.6f;
        }
        break;
    }
    case M_KHAMMER: {
        float efm = v->e_fm;
        v->e_fm *= k->fm_c;
        freq = f0 * tb_exp2f(2.0f * (0.4f + 0.6f * punch) * e_p);
        if (efm > 0.0005f) {
            /* a short metallic FM strike: a carrier at RATIO x 4 x f0, modulated at sqrt(2) above; METAL sets the
             * index and the level */
            float fc = f0 * p[5] * 4.0f, idx = p[4] * 7.0f * efm;
            float m = tb_sin_turns(v->fm_ph2);
            click = tb_sin_turns(v->fm_ph + idx * m * 0.159155f) * efm * (0.25f + 0.55f * p[4]);
            v->fm_ph += fc * k->inv_sr;
            v->fm_ph2 += fc * 1.41421356f * k->inv_sr;
            if (v->fm_ph > 64.0f)
                v->fm_ph -= 64.0f;
            if (v->fm_ph2 > 64.0f)
                v->fm_ph2 -= 64.0f;
            if (t < 0.003f)
                click += tb_svf_hp(&v->clk, &k->clk_c, tb_noise(&v->rng)) * p[7] * 0.5f;
        }
        break;
    }
    case M_KTAIL: {
        freq = f0 * tb_exp2f(p[6] * (0.5f + 0.5f * punch) * e_p);
        if (t < 0.006f) {
            float n = tb_noise(&v->rng);
            click = tb_svf_hp(&v->clk, &k->clk_c, n) * (1.0f - t * 166.0f) * p[5] * 0.7f;
            if (t < 0.0008f) /* the thump: a raised-cosine pulse of 0.8 ms (as much as the old 0.4 ms square, no edges) */
                click += p[5] * 0.6f * (0.5f - 0.5f * tb_sin_turns(t * 1250.0f + 0.25f));
        }
        break;
    }
    case M_KBOOM: /* a soft, long fall into a tuned tail */
        freq = f0 * tb_exp2f(p[4] * (0.5f + 0.5f * punch) * e_p);
        if (t < 0.002f)
            click = tb_svf_hp(&v->clk, &k->clk_c, tb_noise(&v->rng)) * (1.0f - t * 500.0f) * p[7] * 0.7f;
        break;
    case M_KDIST:
        freq = f0 * tb_exp2f(p[5] * (0.4f + 0.6f * punch) * e_p);
        break;
    case M_KFM: {
        float efm = v->e_fm;
        v->e_fm *= k->fm_c;
        freq = f0 * tb_exp2f(p[7] * (0.4f + 0.6f * punch) * e_p);
        if (efm > 0.0003f) { /* the modulator: on the body's own pitch x RATIO; INDEX falls with IDX DEC */
            float m = tb_sin_turns(v->fm_ph);
            v->fm_ph += freq * v->ratio * p[5] * k->inv_sr;
            if (v->fm_ph >= 1.0f)
                v->fm_ph -= (float)tb_floori(v->fm_ph);
            click = m * p[4] * efm * 0.159155f; /* (a phase offset in turns, added to the body below) */
        }
        break;
    }
    case M_KLOFI:
        freq = f0 * tb_exp2f(p[6] * (0.35f + 0.65f * punch) * e_p);
        if (t < 0.003f)
            click = tb_svf_hp(&v->clk, &k->clk_c, tb_noise(&v->rng)) * (1.0f - t * 333.0f) * p[7] * 0.8f;
        break;
    case M_KDRIFT:
        freq = f0 * v->dr_p * tb_exp2f(p[5] * v->dr_s * (0.35f + 0.65f * punch) * e_p);
        if (t < 0.0025f)
            click = tb_svf_hp(&v->clk, &k->clk_c, tb_noise(&v->rng)) * (1.0f - t * 400.0f) * 0.25f;
        break;
    default: { /* 909 PUNCH: a deep sine body, a short pitch sweep, a separate click */
        freq = f0 * tb_exp2f(p[5] * (0.35f + 0.65f * punch) * e_p);
        if (t < 0.003f) {
            float n = tb_noise(&v->rng) * 0.5f + (t < 0.0006f ? 1.0f - tb_sin_turns(t * 1666.67f + 0.25f) : 0.0f) * 0.5f;
            click = tb_svf_hp(&v->clk, &k->clk_c, n) * (1.0f - t * 333.0f) * p[4] * 0.8f;
        }
        break;
    }
    }
    freq *= v->ratio;
    if (k->machine == M_KFM) {
        body = tb_sin_turns(v->ph + click);
        click = 0.0f;
    } else {
        body = tb_sin_turns(v->ph);
    }
    v->ph += freq * k->inv_sr;
    if (v->ph >= 1.0f)
        v->ph -= 1.0f;
    /* attack 0.3 ms, then the decay; PUNCH lifts the first ~8 ms */
    {
        float att = t < 0.0003f ? t * 3333.3f : 1.0f;
        float a = v->amp * att * (1.0f + punch * 0.8f * env_fast);
        body *= a;
    }
    if (k->machine == M_KTAIL) {
        /* HARD TAIL: TAIL DRV saturates the body separately as the tail takes over */
        float tw = tb_clampf((t - 0.025f) * 20.0f, 0.0f, 1.0f);
        float g = 1.0f + p[4] * 20.0f;
        float sat = tb_softclip(body * g) * (1.0f / (1.0f + p[4] * 2.5f)) * (1.0f + p[4] * 1.2f);
        sat = tb_op_lp(&v->tone, sat, k->tone_c);
        body = body * (1.0f - tw) + sat * tw;
    } else if (k->machine == M_KDIST) {
        /* a hard clip (up to 32x), level kept, then TONE: the tail a filtered square on the pitch */
        float g = 1.0f + p[4] * 31.0f, c = tb_clampf(body * g, -1.0f, 1.0f);
        c = tb_op_lp(&v->tone, c, k->tone_c);
        body = body + (c * (0.85f + 0.3f * (1.0f - p[7])) - body) * tb_minf(1.0f, p[4] * 3.0f);
    } else if (k->machine == M_KDRIFT) {
        /* WARMTH: an asymmetric soft clip (a second harmonic), the offset taken out by the engine's DC blockers */
        float w = p[7];
        if (w > 0.001f)
            body = tb_softclip(body * (1.0f + w * 2.5f) + w * 0.18f * body * body) / (1.0f + w * 0.9f);
    } else if (k->machine == M_KLOFI) {
        /* the body and click coarsened together: RATE holds a value for n samples, BITS rounds it */
        float x = body * 0.92f + click;
        if (v->hcnt++ % k->rate_n == 0u)
            v->hold = (float)tb_floori(x / k->bits_q + 0.5f) * k->bits_q;
        body = v->hold * (1.0f / 0.92f);
        click = 0.0f;
    }
    if (k->machine == M_KBOOM && t < k->hold_t) {
        /* HOLD: the decay starts late (as a long gate on an analog kettle) */
    } else if (k->machine == M_KDRIFT) {
        v->amp *= 1.0f - (1.0f - k->amp_c) / v->dr_d; /* this hit's decay (c^(1/d), near 1) */
    } else {
        v->amp *= k->amp_c;
    }
    v->t += k->inv_sr;
    *tailw = tb_clampf((t - 0.035f) * 11.0f, 0.0f, 1.0f);
    s = (body * 0.92f + click) * v->vel * v->fade;
    if (v->fade < 1.0f)
        v->fade *= k->fade_c;
    if (v->amp < 0.00002f || v->fade < 0.0001f)
        v->on = 0;
    return s;
}

tb_kick_out_t tb_kick_tick(tb_kick_t *k)
{
    tb_kick_out_t o = {0.0f, 0.0f, 0.0f, 0.0f};
    float tw = 0.0f, drv;
    int i;
    for (i = 0; i < 2; i++) {
        tb_kvoice_t *v = &k->v[i];
        float w = 0.0f;
        if (!v->on)
            continue;
        o.pre += voice_tick(k, v, &w);
        if ((uint8_t)i == k->cur)
            tw = w;
    }
    o.tailw = tw;
    for (i = 2; i < 4; i++)
        if (k->v[i].on) {
            float w;
            o.ghost += voice_tick(k, &k->v[i], &w);
        }
    /* the common DRIVE: a soft clip with level compensation */
    drv = k->p[3];
    if (drv > 0.001f) {
        float g = 1.0f + drv * 9.0f;
        o.post = tb_softclip(o.pre * g) * (1.0f + drv * 0.4f) / (1.0f + drv * 1.1f);
    } else {
        o.post = o.pre;
    }
    return o;
}
