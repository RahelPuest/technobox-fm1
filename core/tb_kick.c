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
    default: /* 909 PUNCH */
        k->swp_c = tb_expf(-1.0f / (k->p[6] * 0.001f * sr));
        tb_svf_set(&k->clk_c, 1200.0f * tb_exp2f(k->p[7] * 2.5f), 0.7f, sr);
        break;
    }
}

static void hit(tb_kvoice_t *o, tb_kvoice_t *v, float vel, float accent, float ratio)
{
    if (o->on && o->fade > 0.5f)
        o->fade = 0.999f; /* the old voice fades out over 3 ms */
    v->t = 0.0f;
    v->ph = 0.0f;
    v->fm_ph = 0.0f;
    v->fm_ph2 = 0.0f;
    v->amp = 1.0f;
    v->fade = 1.0f;
    v->vel = tb_clampf(vel, 0.0f, 1.0f) * (1.0f + 0.55f * tb_clampf(accent, 0.0f, 1.0f));
    v->ratio = ratio;
    v->on = 1;
    v->clk.ic1 = v->clk.ic2 = 0.0f;
    v->tone.y = 0.0f;
}

void tb_kick_trigger(tb_kick_t *k, float vel, float accent)
{
    tb_kvoice_t *o = &k->v[k->cur];
    k->cur ^= 1u;
    hit(o, &k->v[k->cur], vel, accent, 1.0f);
}

void tb_kick_ghost(tb_kick_t *k, float vel, float accent, float ratio)
{
    tb_kvoice_t *o = &k->v[2 + k->gcur];
    k->gcur ^= 1u;
    hit(o, &k->v[2 + k->gcur], vel, accent, tb_clampf(ratio, 0.25f, 4.0f));
}

void tb_kick_panic(tb_kick_t *k)
{
    k->v[0].on = k->v[1].on = k->v[2].on = k->v[3].on = 0;
}

static float voice_tick(tb_kick_t *k, tb_kvoice_t *v, float *tailw)
{
    const float *p = k->p;
    float f0 = p[0], punch = p[1], s, freq, e_p, body, click = 0.0f, t = v->t;
    float env_fast = tb_expf(-t * 125.0f); /* ~8 ms */
    switch (k->machine) {
    case M_KWARE: {
        /* two stage pitch envelope: steep fall, then a slow approach to the fundamental */
        e_p = tb_expf(-t / 0.0032f);
        {
            float e2 = tb_expf(-t / (p[4] * 0.001f));
            freq = f0 * tb_exp2f(p[5] * (0.5f + 0.5f * punch) * e_p + p[6] * (1.0f / 12.0f) * e2);
        }
        if (t < 0.004f) {
            float n = tb_noise(&v->rng);
            click = tb_svf_hp(&v->clk, &k->clk_c, n) * (1.0f - t * 250.0f) * p[7] * 0.6f;
        }
        break;
    }
    case M_KHAMMER: {
        float efm = tb_expf(-t / (p[6] * 0.001f));
        e_p = tb_expf(-t / 0.007f);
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
        e_p = tb_expf(-t / 0.010f);
        freq = f0 * tb_exp2f(p[6] * (0.5f + 0.5f * punch) * e_p);
        if (t < 0.006f) {
            float n = tb_noise(&v->rng);
            click = tb_svf_hp(&v->clk, &k->clk_c, n) * (1.0f - t * 166.0f) * p[5] * 0.7f;
            if (t < 0.0004f)
                click += p[5] * 0.6f;
        }
        break;
    }
    default: { /* 909 PUNCH: a deep sine body, a short pitch sweep, a separate click */
        e_p = tb_expf(-t / (p[6] * 0.001f));
        freq = f0 * tb_exp2f(p[5] * (0.35f + 0.65f * punch) * e_p);
        if (t < 0.003f) {
            float n = tb_noise(&v->rng) * 0.5f + (t < 0.0003f ? 1.0f : 0.0f);
            click = tb_svf_hp(&v->clk, &k->clk_c, n) * (1.0f - t * 333.0f) * p[4] * 0.8f;
        }
        break;
    }
    }
    freq *= v->ratio;
    body = tb_sin_turns(v->ph);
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
    }
    v->amp *= k->amp_c;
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
