/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
#include "tb_voice.h"

/* ---------------------------------------------------------------- helpers --- */
static void res_set(tb_res_t *r, float hz, float t60, float sr)
{
    float w = tb_clampf(hz, 10.0f, 0.45f * sr) / sr, rr = tb_t60_coef(t60, sr);
    r->a1 = 2.0f * rr * tb_sin_turns(w + 0.25f);
    r->a2 = -rr * rr;
    r->g = tb_sin_turns(w);
}
static inline float res_tick(tb_res_t *r, float x)
{
    float y = r->a1 * r->y1 + r->a2 * r->y2 + r->g * x;
    r->y2 = r->y1;
    r->y1 = y;
    return y;
}
static inline float blep(float t, float dt) /* polyBLEP residual */
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
static inline float saw(float *ph, float inc)
{
    float t, y;
    inc = tb_minf(inc, 0.45f); /* never past Nyquist (a high note, TUNE up, a wide voicing): the BLEP holds */
    t = *ph;
    y = 2.0f * t - 1.0f - blep(t, inc);
    t += inc;
    if (t >= 1.0f)
        t -= 1.0f;
    *ph = t;
    return y;
}
/* DRIVE: soft clip with level compensation; the first 15 % of the knob fade it in, so leaving 0 does not jump */
static inline float drive(float x, float d)
{
    float w;
    if (d < 0.001f)
        return x;
    w = tb_softclip(x * (1.0f + d * 6.0f)) * (1.0f + d * 0.5f) / (1.0f + d * 2.2f);
    return d < 0.15f ? x + (w - x) * (d * 6.6666667f) : w;
}
/* a saturation inside a feedback loop: never more gain than 1 (the loop cannot run away) */
static inline float lsat(float x, float d)
{
    float g = 1.0f + d * 3.0f;
    return tb_softclip(x * g) / g;
}
/* a band-limited square (polyBLEP at both edges), then the phase advanced */
static inline float sq(float *ph, float inc)
{
    float t = *ph, u = t + 0.5f, y;
    if (u >= 1.0f)
        u -= 1.0f;
    y = (t < 0.5f ? 1.0f : -1.0f) + blep(t, inc) - blep(u, inc);
    t += inc;
    t -= (float)tb_floori(t);
    *ph = t;
    return y;
}
static inline float powr(float x, float e) { return tb_exp2f(e * tb_log2f(tb_maxf(x, 1e-6f))); }
static inline float adv(float *ph, float inc)
{
    float t = *ph;
    t += inc;
    t -= (float)tb_floori(t);
    *ph = t;
    return t;
}
static float dcoef(const tb_voice_t *v, float ms) { return tb_t60_coef(ms * 0.001f, v->sr); }
/* a band-limited pulse of width w (0..1), then the phase advanced */
static inline float pulse(float *ph, float inc, float w)
{
    float t = *ph, y;
    inc = tb_minf(inc, 0.45f);
    y = (t < w ? 1.0f : -1.0f) + blep(t, inc) - blep(t - w + (t < w ? 1.0f : 0.0f), inc);
    t += inc;
    t -= (float)tb_floori(t);
    *ph = t;
    return y;
}

/* ------------------------------------------------------------ the sounds --- */
/* Since 1.0 a machine of tracks 3..8 has four sounds (A..D, 0..1) and TUNE / PITCH, DECAY, GLIDE, AMOUNT (tb_params.c).
 * Here they become the machine's inner values (v->p, as each machine had them before): a sound moves what belongs
 * together, over a range kept where the machine sounds good; what no sound moves stays where it sounded best. */
static float ex(float a, float b, float x) { return a * powr(b / a, tb_clampf(x, 0.0f, 1.0f)); }
/* each sound's level, kept: tb_sweet.h has, for each machine and sound, what its level does over the knob (11 points,
 * quarter dB, measured by make sweep: tools/machine_sweep.c --gen), most of it taken back here */
#include "tb_sweet.h"
int tb_sweet_off; /* (the measurement: none) */
static float sweet_db(int m, int k, float x)
{
    float f;
    int i;
    x = tb_clampf(x, 0.0f, 1.0f) * 10.0f;
    i = tb_floori(x);
    i = i > 9 ? 9 : i;
    f = x - (float)i;
    return 0.25f * ((float)SWEET[m][k][i] + ((float)SWEET[m][k][i + 1] - (float)SWEET[m][k][i]) * f);
}
static void sounds(tb_voice_t *v)
{
    const float *m = v->mp;
    float *L = v->p, a = tb_clampf(m[0], 0.0f, 1.0f), b = tb_clampf(m[1], 0.0f, 1.0f), c = tb_clampf(m[2], 0.0f, 1.0f),
          d = tb_clampf(m[3], 0.0f, 1.0f), tn = m[TB_MP_TUNE], dec = m[TB_MP_DEC];
    int i;
    for (i = 0; i < TB_NMP; i++)
        L[i] = 0.0f;
    v->mgain = 1.0f;
    if (!tb_sweet_off && v->machine > M_NONE && v->machine < M_COUNT) {
        float db = 0.0f;
        for (i = 0; i < 4; i++)
            db += sweet_db(v->machine, i, tb_tparam_to_knob(v->machine, TP_M0 + i, m[i]));
        v->mgain = tb_db(-db);
    }
    v->glide_ms = tb_maxf(m[TB_MP_GLIDE], 1.0f);
    switch (v->machine) {
    case M_RIM: /* TONE: the click's high-pass; SPREAD; CLICK; DIRT */
        L[0] = tn; L[1] = b; L[2] = dec; L[3] = d * 0.8f; L[4] = c; L[5] = ex(100.0f, 2000.0f, a);
        break;
    case M_SCRAPE: /* SWEEP; DIRECT: falling .. rising; Q; RATE */
        L[0] = tn; L[1] = a * 4.0f; L[2] = b; L[3] = 0.6f; L[4] = dec; L[5] = ex(0.5f, 10.0f, c); L[6] = 0.1f;
        L[7] = ex(10.0f, 600.0f, d);
        break;
    case M_SKIN: /* TENSION, STRIKE, NOISE, BEND */
        L[0] = tn; L[1] = a; L[2] = b; L[3] = dec; L[4] = c; L[5] = 0.15f; L[6] = d;
        break;
    case M_WIRE: /* DAMP, BURST, TONE, DIRT */
        L[0] = tn; L[1] = a; L[2] = ex(1.0f, 30.0f, b); L[3] = c; L[4] = d; L[5] = dec;
        break;
    case M_BURST: /* COUNT, SPACING, Q, TAIL */
        L[0] = m[0]; L[1] = ex(2.0f, 60.0f, b); L[2] = tn; L[3] = ex(0.5f, 8.0f, c); L[4] = 2.0f; L[5] = dec; L[6] = 0.2f;
        L[7] = ex(10.0f, 500.0f, d);
        break;
    case M_HATS: /* METAL: noise .. the square cluster; OPEN: the open hat's length; RING; DIRT */
        L[0] = a; L[1] = tn; L[2] = dec; L[3] = ex(80.0f, 2000.0f, b); L[4] = d; L[5] = c;
        break;
    case M_RIDE: /* BELL, TONE, SPREAD, STICK */
        L[0] = tn; L[1] = a; L[2] = dec; L[3] = ex(2000.0f, 12000.0f, b); L[4] = c; L[5] = d; L[7] = 0.15f;
        break;
    case M_SNARE: /* SNAPPY: body .. snares; TONE; SPREAD: the two heads apart; BEND */
        L[0] = tn; L[1] = 1.2f + 1.4f * c; L[2] = dec * 0.765f; L[3] = a; L[4] = dec; L[5] = b; L[6] = d * 2.0f; L[7] = 0.25f;
        break;
    case M_METAL: /* RATIO, INDEX, RING, TONE */
        L[0] = tn; L[1] = 1.0f + 11.0f * a; L[2] = 12.0f * b * b; L[3] = 25.0f; L[4] = dec; L[5] = c; L[6] = ex(30.0f, 1500.0f, d);
        L[7] = 0.3f;
        break;
    case M_MODAL: /* MATERIAL: wood .. metal; STRIKE; POSITION; NOISE */
        L[0] = tn; L[1] = a; L[2] = dec; L[3] = b; L[4] = c; L[6] = d; L[7] = 0.1f;
        break;
    case M_COWBELL: /* RATIO, TONE, HIT, LO-FI */
        L[0] = tn; L[1] = 1.2f + 0.8f * a; L[2] = dec; L[3] = ex(800.0f, 6000.0f, b); L[4] = c; L[5] = 1.5f; L[6] = d; L[7] = 0.2f;
        break;
    case M_CLAP: /* SPREAD: the hands apart; COUNT; FOCUS: the band's Q; SNAP */
        L[0] = tn; L[1] = ex(0.5f, 6.0f, c); L[2] = ex(3.0f, 30.0f, a); L[3] = m[1]; L[4] = dec; L[5] = 0.7f; L[6] = d; L[7] = 0.2f;
        break;
    case M_TOM: /* BEND (deeper, longer), NOISE, TONE, STICK */
        L[0] = tn; L[1] = 2.0f * a; L[2] = 30.0f + 50.0f * a; L[3] = dec; L[4] = 2.0f * b; L[5] = ex(500.0f, 8000.0f, c); L[6] = d;
        L[7] = 0.15f;
        break;
    case M_IMPULSE: /* BALANCE, RATIO, HOLLOW, DRIVE */
        L[0] = tn; L[1] = dec; L[2] = a; L[3] = 1.5f + 4.5f * b; L[4] = ex(3.0f, 200.0f, c); L[5] = d; L[6] = 1200.0f;
        break;
    case M_RESPAIR: /* RATIO, BEND, MOVE, DRIVE */
        L[0] = tn; L[1] = dec; L[2] = -1.0f + 2.0f * b; L[3] = 1.0f + 2.0f * a; L[4] = ex(5.0f, 800.0f, c); L[5] = d; L[6] = 900.0f;
        break;
    case M_FILTVOICE: /* VOWEL: the formant; SPREAD; LEAK; DRIVE */
        L[0] = tn; L[1] = ex(100.0f, 6000.0f, a); L[2] = 1.0f + 3.0f * b; L[3] = 10.0f; L[4] = dec; L[5] = d; L[6] = 0.3f * c;
        break;
    case M_FBSTAB: /* COUPLING, INTERVAL, EXCITE, TONE */
        L[0] = tn; L[1] = a; L[2] = tb_mparam_step_value(M_FBSTAB, 1, m[1]); L[3] = tb_clampf(dec, 0.0f, 1.0f); L[4] = d;
        L[5] = 0.2f; L[6] = ex(0.5f, 20.0f, c);
        break;
    case M_PULSE: /* WIDTH: square .. thin; PWM; SUB; DRIVE (the filter: the track's) */
        L[0] = tn; L[1] = 0.5f - 0.45f * a; L[4] = dec; L[6] = d;
        v->crat[0] = b;
        v->crat[1] = c;
        break;
    case M_FMBASS: /* RATIO, INDEX, BITE, FEEDBK */
        L[0] = tn; L[1] = tb_mparam_step_value(M_FMBASS, 0, m[0]); L[2] = 10.0f * b * b; L[3] = ex(3.0f, 400.0f, c); L[4] = dec;
        L[5] = 0.4f * d; L[6] = 0.2f; /* (above 0.4 the feedback is noise) */
        break;
    case M_RESBASS: /* TONE, NOISE, SUB, PUNCH */
        L[0] = tn; L[1] = dec; L[2] = ex(100.0f, 8000.0f, a); L[3] = b; L[4] = 0.3f; L[5] = c; L[6] = d;
        break;
    case M_CHORD: /* TYPE, DETUNE, SPREAD (close, open, wide), DRIVE (the filter: the track's) */
        L[0] = tn; L[1] = m[0]; L[4] = dec; L[5] = 30.0f * b; L[7] = d;
        break;
    case M_FMHOOK: /* RATIO, INDEX, IDX DEC, FEEDBK */
        L[0] = tn; L[1] = tb_mparam_step_value(M_FMHOOK, 0, m[0]); L[2] = 0.005f; L[3] = 10.0f * b * b; L[4] = ex(5.0f, 2000.0f, c);
        L[5] = dec; L[6] = 0.4f * d; L[7] = 0.1f;
        break;
    case M_SYNC: /* SWEEP, SWP DEC, RATIO, DRIVE (the filter: the track's) */
        L[0] = tn; L[1] = 4.0f * a; L[2] = ex(5.0f, 1500.0f, b); L[3] = 1.0f + 3.0f * c; L[4] = dec; L[6] = d;
        break;
    case M_DRONE: /* SPREAD, SWELL: the attack, Q, BODY */
        L[0] = tn; L[1] = 12.0f * a; L[2] = 0.15f; L[3] = ex(5.0f, 80.0f, c); L[4] = ex(5.0f, 3000.0f, b); L[5] = dec;
        L[6] = ex(200.0f, 8000.0f, d);
        break;
    case M_REESE: /* DETUNE, MOTION, SUB, GRIT (the filter: the track's) */
        L[0] = tn; L[1] = 50.0f * a; L[3] = ex(0.02f, 4.0f, b); L[5] = dec; L[6] = d;
        v->crat[2] = 0.7f * c;
        break;
    case M_SUBBOOM: /* P ENV (deeper, longer), HARMON, CLICK, DRIVE */
        L[0] = tn; L[1] = dec; L[2] = 24.0f * a; L[3] = 20.0f + 40.0f * a; L[4] = d; L[5] = b; L[6] = c;
        break;
    case M_HOOVER: /* WIDTH, BEND, CHORUS, DRIVE (the filter: the track's) */
        L[0] = tn; L[1] = a; L[2] = 12.0f * b; L[3] = 120.0f; L[4] = c; L[6] = dec; L[7] = d;
        break;
    case M_TB303: /* WAVE, ACCENT, DIST, DELAY (the engine's send); its CUTOFF, RESO, ENV MOD, DECAY: the track filter's */
        L[0] = tn; L[1] = tb_clampf(tb_cut_hz(m[TB_VP_CUT]), 60.0f, 5000.0f); L[2] = tb_clampf(m[TB_VP_RES], 0.0f, 1.0f);
        L[3] = tb_clampf(m[TB_MP_FAMT], 0.0f, 1.0f); L[4] = tb_clampf(m[TB_VP_FDEC], 200.0f, 2500.0f); L[5] = b; L[6] = c;
        L[7] = d;
        v->crat[1] = a;
        break;
    default:
        break;
    }
}

/* each machine's output trim: its default sound at about the same loudness as its kind's (tools: the sweep in the
 * audit 2026-11-27); a machine change keeps the mix */
static const float NORM[M_COUNT] = {
    [M_RIM] = 1.175f, [M_SCRAPE] = 2.371f, [M_SKIN] = 0.631f, [M_WIRE] = 3.936f, [M_BURST] = 1.514f, [M_HATS] = 2.951f,
    [M_RIDE] = 0.776f, [M_SNARE] = 0.861f, [M_METAL] = 0.495f, [M_IMPULSE] = 1.758f, [M_RESPAIR] = 0.61f, [M_FILTVOICE] = 3.055f, [M_FBSTAB] = 4.074f,
    [M_PULSE] = 0.871f, [M_FMBASS] = 1.047f, [M_RESBASS] = 1.035f, [M_CHORD] = 1.479f, [M_FMHOOK] = 0.724f,
    [M_SYNC] = 1.189f, [M_DRONE] = 4.955f, [M_MODAL] = 0.30f, [M_COWBELL] = 1.9f,
    [M_CLAP] = 2.2f, [M_TOM] = 0.39f, [M_REESE] = 0.76f, [M_SUBBOOM] = 0.6f, [M_HOOVER] = 0.44f, [M_TB303] = 0.82f};
static const float HAT_F[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
/* MODAL's mode ratios: a tuned wooden bar (marimba) and a metal one, MATERIAL blends them */
static const float MODE_WOOD[4] = {1.0f, 3.99f, 9.87f, 17.3f};
static const float MODE_METAL[4] = {1.0f, 2.32f, 4.25f, 6.63f};
static const int8_t VOICING[5][3] = {{0, 7, 12}, {0, 2, 7}, {3, 7, 10}, {0, 5, 7}, {3, 10, 14}};

void tb_voice_init(tb_voice_t *v, float sr, uint32_t seed)
{
    uint32_t i;
    char *b = (char *)v;
    for (i = 0; i < sizeof *v; i++)
        b[i] = 0;
    v->sr = sr;
    v->inv_sr = 1.0f / sr;
    v->rng.s = seed | 1u;
    v->hz = v->hz_target = 65.4f;
    v->kgain = 1.0f;
    v->dc_r = 1.0f - TB_TWOPI * 8.0f / sr;     /* ~8 Hz */
    v->pk_c = tb_t60_coef(0.25f, sr);          /* the peak follower: 60 dB in 250 ms */
    v->accd = 1.0f;
    tb_voice_set_machine(v, M_NONE);
}

/* the filter, resonator and line states silent (a machine change, a NaN): no state of one machine is another's,
 * and FB STAB's write point stays inside its half of the line (WIRE runs it over all of it) */
static void v_zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}
static void voice_state_clear(tb_voice_t *v)
{
    v_zero(v->z, sizeof v->z);
    v_zero(v->res, sizeof v->res);
    v_zero(v->f, sizeof v->f);
    v_zero(v->lad, sizeof v->lad);
    v_zero(&v->dc, sizeof v->dc);
    v_zero(v->ldc, sizeof v->ldc);
    v_zero(v->line, sizeof v->line);
    v->lw = 0;
    v->pk = 0.0f;
}

void tb_voice_set_machine(tb_voice_t *v, int m)
{
    int i;
    const tb_machine_desc_t *d = tb_machine_desc(m);
    const tb_voicing_t *vc;
    v->machine = (d->kind == MK_PERC || d->kind == MK_BASS || d->kind == MK_SYNTH) ? m : M_NONE;
    vc = tb_machine_voicing(v->machine);
    v->on = 0;
    voice_state_clear(v);
    for (i = 0; i < TB_NMP; i++)
        v->mp[i] = d->p[i].def;
    v->mp[TB_VP_CUT] = vc ? vc->cut : 1.0f;
    v->mp[TB_VP_RES] = vc ? vc->res : 0.0f;
    v->mp[TB_VP_FDEC] = vc ? vc->dec : 300.0f;
    tb_voice_params(v, v->mp);
}

/* an accent's value: a when accented (at full ACCENT depth exactly a, as before), b when not; between them by the
 * track's ACCENT depth */
static float accv(const tb_voice_t *v, float a, float b)
{
    if (!(v->acc > 0.5f))
        return b;
    return v->accd >= 1.0f ? a : b + (a - b) * v->accd;
}

static int tonal(int m) { return tb_machine_desc(m)->kind == MK_BASS || tb_machine_desc(m)->kind == MK_SYNTH; }

void tb_voice_params(tb_voice_t *v, const float *mp)
{
    int i;
    const float *p = v->p;
    float sr = v->sr;
    if (mp != v->mp)
        for (i = 0; i < TB_VNP; i++)
            v->mp[i] = mp[i];
    sounds(v);
    if (tonal(v->machine)) {
        v->glide_c = 1.0f - tb_expf(-1.0f / (v->glide_ms * 0.001f * sr));
        if (v->on) { /* TUNE moved while the note sounds (an LFO, the ENV): the pitch goes with it */
            float h = tb_mtof(v->note + p[0] + v->detune);
            if (v->hz_target > 0.0f && h != v->hz_target) {
                v->hz *= h / v->hz_target;
                v->hz_target = h;
            }
        }
    }
    switch (v->machine) {
    case M_RIM: {
        float dmp = p[2] * (accv(v, 2.0f, 1.0f)) * 0.001f;
        res_set(&v->res[0], p[0], dmp, sr);
        res_set(&v->res[1], p[0] * (1.0f + p[1] * 1.3f), dmp * 0.8f, sr);
        tb_svf_set(&v->fc[0], p[5], 0.7f, sr);
        v->ec[1] = dcoef(v, 2.0f);
        break;
    }
    case M_SCRAPE:
        v->ec[3] = powr(p[5] / 3.0f, 0.4f) * powr(p[0] / 2200.0f, -0.3f); /* Q and FREQ keep the level */
        v->ec[0] = dcoef(v, 35.0f);
        v->ec[1] = dcoef(v, p[4]);
        v->ec[2] = tb_expf(-1.0f / (p[7] * 0.001f * sr));
        break;
    case M_SKIN:
        v->ec[0] = dcoef(v, 8.0f);
        v->ec[2] = tb_expf(-1.0f / (0.012f * sr));
        break;
    case M_WIRE:
        v->ec[0] = dcoef(v, p[2]);
        break;
    case M_BURST:
        break;
    case M_HATS: {
        float dec = (v->open ? p[3] : p[2]) * (accv(v, 1.3f, 1.0f)), s = p[1] / 7000.0f;
        v->ec[0] = dcoef(v, dec);
        v->ec[1] = dcoef(v, dec * 0.6f); /* the noise band dies first (as the 808's bands) */
        tb_svf_set(&v->fc[0], p[1], 0.7f, sr);
        tb_svf_set(&v->fc[1], p[1] * 1.2f, 3.0f + p[5] * 15.0f, sr);
        tb_svf_set(&v->fc[2], 3440.0f * s, 3.0f, sr); /* the 808's two band-passes on the square cluster */
        tb_svf_set(&v->fc[3], 7100.0f * s, 3.0f, sr);
        break;
    }
    case M_SNARE:
        v->ec[0] = dcoef(v, p[2]);
        v->ec[1] = dcoef(v, p[2] * 0.7f);
        v->ec[2] = dcoef(v, p[4] * (accv(v, 1.3f, 1.0f)));
        v->ec[3] = dcoef(v, p[4] * 0.35f);
        tb_svf_set(&v->fc[0], 3000.0f + p[5] * 9000.0f, 0.6f, sr);      /* the noise's top */
        tb_svf_set(&v->fc[1], 900.0f + p[5] * 1600.0f, 0.7f, sr);       /* the snappy path's high-pass */
        break;
    case M_METAL:
        v->ec[0] = dcoef(v, p[4]);
        v->ec[1] = dcoef(v, p[3]);
        tb_svf_set(&v->fc[0], p[6], 0.7f, sr);
        break;
    case M_RIDE: {
        float dec = p[2] * (accv(v, 1.3f, 1.0f));
        v->ec[0] = dcoef(v, dec);                     /* the low wash */
        v->ec[1] = dcoef(v, dec * 0.45f);             /* the high sizzle dies first */
        v->ec[2] = dcoef(v, 4.0f + p[5] * 8.0f);      /* the stick */
        v->ec[3] = dcoef(v, dec * 0.6f);              /* the bell */
        tb_svf_set(&v->fc[0], p[3] * 0.5f, 3.0f, sr); /* the cluster's two bands, TONE sets them */
        tb_svf_set(&v->fc[1], p[3], 3.0f, sr);
        tb_svf_set(&v->fc[2], 5000.0f, 0.7f, sr);     /* the stick's noise */
        tb_svf_set(&v->fc[3], p[3] * 0.3f, 0.6f, sr); /* nothing low */
        break;
    }
    case M_MODAL: { /* the modes' tunings, decays and weights (in ph[0..3]: MODAL has no oscillators) */
        float mat = p[1], ex = 1.0f - 0.7f * mat, pos = 0.1f + 0.4f * p[4];
        int k;
        for (k = 0; k < 4; k++) {
            float r = MODE_WOOD[k] + (MODE_METAL[k] - MODE_WOOD[k]) * mat, hz;
            r *= 1.0f + p[5] * 0.09f * (float)k * ((k & 1) ? 1.0f : -0.6f); /* SPREAD: the modes pulled out of tune */
            hz = p[0] * r;
            res_set(&v->res[k], hz, p[2] * 0.001f * powr(r, -ex), sr);
            v->ph[k] = hz < 0.4f * sr ? (0.3f + 0.7f * tb_absf(tb_sin_turns(0.5f * (float)(k + 1) * pos))) / (1.0f + (float)k * 0.5f) : 0.0f;
        }
        v->ec[1] = dcoef(v, 3.0f + 5.0f * (1.0f - p[3]));                            /* the mallet's noise */
        v->ec[2] = tb_onepole_coef(300.0f * tb_exp2f((p[3] + (accv(v, 0.2f, 0.0f))) * 6.0f), sr);
        break;
    }
    case M_COWBELL:
        v->ec[0] = dcoef(v, 18.0f);                                   /* the hit */
        v->ec[1] = dcoef(v, p[2] * (accv(v, 1.25f, 1.0f)));   /* the ring */
        tb_svf_set(&v->fc[0], p[3], p[5], sr);
        tb_svf_set(&v->fc[1], 250.0f, 0.7f, sr);
        break;
    case M_IMPULSE:
        v->ec[0] = dcoef(v, p[1]);
        tb_svf_set(&v->fc[0], p[6] * (accv(v, 2.0f, 1.0f)), 0.8f, sr);
        break;
    case M_RESPAIR:
        v->ec[1] = tb_expf(-1.0f / (p[4] * 0.001f * sr));
        tb_svf_set(&v->fc[0], p[6], 1.4f, sr); /* a resonant top: FILTER is a formant on the pair */
        break;
    case M_FILTVOICE:
        v->ec[0] = dcoef(v, p[4]);
        v->ec[1] = dcoef(v, 40.0f);
        /* FILTER and Q keep the level (measured: within ~2 dB over FILTER 100 Hz..6 kHz and Q 1..30) */
        v->ec[3] = powr(p[1] / 600.0f, 0.5f) * powr(p[3] / 10.0f, 0.57f) * (1.0f + p[1] * (1.0f / 12000.0f)) * 0.95238f;
        break;
    case M_FBSTAB:
        v->ec[0] = dcoef(v, p[6]);
        v->ec[3] = powr(p[6] / 3.0f, -0.5f); /* EXCITE: a longer burst, not a louder stab */
        v->z[2] = tb_onepole_coef(400.0f * tb_exp2f(p[4] * 5.0f), sr);
        break;
    case M_PULSE:
        v->ec[0] = dcoef(v, p[4]);
        v->ec[1] = dcoef(v, p[4] * (accv(v, 0.35f, 0.6f))); /* accent: the filter envelope snaps shorter */
        v->ec[2] = dcoef(v, 25.0f);
        break;
    case M_CHORD: {
        int vi = tb_floori(p[1] + 0.5f), k;
        vi = vi < 0 ? 0 : (vi > 4 ? 4 : vi);
        for (k = 0; k < 3; k++) { /* SPREAD: close, open (the root an octave down), wide (and the top an octave up) */
            float o = (k == 0 && v->mp[2] > 0.333f) ? -12.0f : ((k == 2 && v->mp[2] > 0.667f) ? 12.0f : 0.0f);
            v->crat[k] = tb_exp2f(((float)VOICING[vi][k] + o + (float)(k - 1) * p[5] * 0.01f) * (1.0f / 12.0f));
        }
    }
        v->ec[0] = dcoef(v, p[4]);
        v->ec[1] = dcoef(v, p[4] * 0.6f);
        v->ec[2] = dcoef(v, 25.0f);
        break;
    case M_FMBASS:
        v->ec[0] = dcoef(v, p[4]);
        v->ec[1] = dcoef(v, p[3]);
        v->ec[2] = dcoef(v, 25.0f);
        break;
    case M_RESBASS:
        v->ec[0] = dcoef(v, p[1]);
        v->ec[1] = dcoef(v, 3.0f);
        v->ec[2] = tb_expf(-1.0f / (0.012f * sr));
        tb_svf_set(&v->fc[0], p[2], 0.7f, sr);
        break;
    case M_FMHOOK:
        v->ec[0] = dcoef(v, p[5]);
        v->ec[1] = dcoef(v, p[4]);
        break;
    case M_SYNC:
        v->ec[0] = dcoef(v, p[4]);
        v->ec[1] = dcoef(v, p[2]);
        v->ec[2] = dcoef(v, 30.0f);
        break;
    case M_DRONE:
        v->ec[0] = 1.0f - tb_expf(-1.0f / (p[4] * 0.001f * sr)); /* attack (linear-ish approach) */
        v->ec[1] = dcoef(v, p[5]);
        tb_svf_set(&v->fc[2], p[6], 0.6f, sr);
        break;
    case M_CLAP:
        v->ec[0] = dcoef(v, 7.0f);                                     /* each burst */
        v->ec[1] = dcoef(v, p[4] * (accv(v, 1.3f, 1.0f)));     /* the tail */
        tb_svf_set(&v->fc[0], p[0], p[1], sr);
        tb_svf_set(&v->fc[1], tb_minf(p[0] * 2.5f, 0.4f * sr), 0.7f, sr); /* SNAP: the noise's top */
        v->ec[3] = powr(p[1] / 1.3f, 0.5f);                            /* Q keeps the level */
        break;
    case M_TOM:
        v->ec[0] = dcoef(v, p[3] * (accv(v, 1.25f, 1.0f)));
        v->ec[1] = tb_expf(-1.0f / (p[2] * 0.001f * sr));              /* the bend */
        v->ec[2] = dcoef(v, p[3] * 0.3f);                              /* the head's noise */
        v->ec[3] = dcoef(v, 3.0f);                                     /* the stick */
        tb_svf_set(&v->fc[0], p[5], 0.7f, sr);
        tb_svf_set(&v->fc[1], 3000.0f, 0.7f, sr);
        break;
    case M_REESE:
        v->ec[0] = dcoef(v, p[5]);
        v->ec[2] = dcoef(v, 30.0f);
        break;
    case M_SUBBOOM:
        v->ec[0] = dcoef(v, p[1]);
        v->ec[1] = tb_expf(-1.0f / (p[3] * 0.001f * sr));
        v->ec[2] = dcoef(v, 40.0f);
        v->ec[3] = dcoef(v, 2.0f);
        tb_svf_set(&v->fc[0], 3500.0f, 0.7f, sr);
        break;
    case M_TB303:
        v->ec[0] = dcoef(v, tb_maxf(v->mp[TB_MP_DEC], 50.0f));        /* the VCA: DECAY (3 s: long while the gate holds) */
        v->ec[1] = dcoef(v, accv(v, 200.0f, p[4]));                    /* an accent: the short decay, as the original */
        v->ec[2] = dcoef(v, 8.0f);                                     /* the gate's end */
        break;
    case M_HOOVER:
        v->ec[0] = dcoef(v, p[6]);
        v->ec[1] = tb_expf(-1.0f / (p[3] * 0.001f * sr));
        v->ec[2] = dcoef(v, 60.0f);
        break;
    default:
        break;
    }
}

void tb_voice_trigger(tb_voice_t *v, int note, float vel, float acc, int legato)
{
    float hz, keep;
    int i;
    if (v->machine == M_NONE)
        return;
    v->vel = tb_clampf(vel, 0.0f, 1.0f);
    v->acc = acc;
    v->open = (uint8_t)(v->machine == M_HATS && note == 46);
    v->note = (float)note;
    v->detune = tonal(v->machine) ? tb_noise(&v->rng) * v->life * 0.06f : 0.0f;
    hz = tonal(v->machine) ? tb_mtof((float)note + v->p[0] + v->detune) : v->hz;
    { /* resonators ring louder up high: a key-follow trim keeps a bassline even (1 at the default note) */
        float kf = v->machine == M_DRONE ? 0.55f : v->machine == M_IMPULSE ? 0.48f : v->machine == M_FILTVOICE ? 0.49f :
                   v->machine == M_RESBASS ? 0.36f : 0.0f;
        float ref = tb_machine_desc(v->machine)->kind == MK_SYNTH ? 130.81f : 65.41f;
        v->kgain = kf > 0.0f ? powr(hz / ref, -kf) : 1.0f;
    }
    v->hz_target = hz;
    v->gate = 1;
    if (legato && v->on && tonal(v->machine)) {
        tb_voice_params(v, v->mp);
        return; /* a slide: the pitch glides, the envelopes run on */
    }
    keep = v->on ? v->env[0] : 0.0f;
    v->pk = 1.0f;
    v->hz = hz;
    v->t = 0.0f;
    v->cnt = 0;
    v->on = 1;
    for (i = 0; i < 4; i++)
        v->env[i] = 1.0f;
    v->z[0] = v->z[1] = v->z[3] = v->z[4] = 0.0f;
    tb_voice_params(v, v->mp); /* accent- and open-dependent coefficients */
    switch (v->machine) {
    case M_RIM:
    case M_IMPULSE:
    case M_SKIN:
    case M_RESPAIR:
    case M_MODAL:
        v->z[0] = 1.0f; /* the impulse on the first sample */
        break;
    case M_SCRAPE:
        v->env[3] = 0.0f; /* the friction's rise */
        break;
    case M_CLAP:
        v->env[0] = v->env[1] = 0.0f; /* the bursts start on the first sample, the tail after the last */
        break;
    case M_SUBBOOM:
        v->ph[0] = 0.0f; /* from zero: no step */
        break;
    case M_RESBASS:
        v->z[0] = 1.0f;
        v->ph[0] = 0.0f; /* the sub against the strike, the string from rest: the same each hit (the tail before it,
                          * a few dB down by then, cut: no comb of two notes) */
        v->res[0].y1 = v->res[0].y2 = 0.0f;
        v->rng.s = 0x2545F491u; /* the strike's noise the same each hit: a low string rings what the noise gives it */
        break;
    case M_TB303:
        v->env[3] = 0.0f; /* (the accent capacitor, crat[0], carries over: accents in a row climb) */
        break;
    case M_REESE:
    case M_HOOVER:
        v->env[3] = 0.0f;
        break;
    case M_DRONE:
        v->env[0] = keep; /* the swell goes on from where it is */
        break;
    case M_PULSE:
        v->z[5] = accv(v, tb_minf(1.5f, v->z[5] * 0.6f + 1.0f), v->z[5] * 0.5f); /* the accent sweep */
        v->env[3] = 0.0f;
        break;
    case M_SYNC:
        v->z[5] = 0.0f;
        /* fall through */
    case M_CHORD:
    case M_FMBASS:
    case M_FMHOOK:
        v->env[3] = 0.0f; /* the 2 ms attack ramp */
        break;
    default:
        break;
    }
}

void tb_voice_release(tb_voice_t *v) { v->gate = 0; }
void tb_voice_panic(tb_voice_t *v)
{
    v->on = 0;
    voice_state_clear(v); /* (after a NaN every state, not only the line) */
}

/* the voice's output; silent and cheap when off */
float tb_voice_tick(tb_voice_t *v)
{
    const float *p = v->p;
    float y = 0.0f, n, t = v->t, sr = v->sr, isr = v->inv_sr;
    int upd;
    if (!v->on) {
        if (v->machine == M_FILTVOICE)
            adv(&v->ph[0], v->hz * isr); /* the oscillator runs on */
        return 0.0f;
    }
    upd = (v->cnt++ & 15u) == 0u; /* coefficient updates every 16 samples */
    if (v->hz != v->hz_target)
        v->hz += (v->hz_target - v->hz) * v->glide_c;
    switch (v->machine) {
    /* ------------------------------------------------------------ percussion */
    case M_RIM: {
        float x = v->z[0] + tb_noise(&v->rng) * v->env[1] * p[4] * 0.6f;
        v->z[0] = 0.0f;
        v->env[1] *= v->ec[1];
        y = res_tick(&v->res[0], x) + 0.7f * res_tick(&v->res[1], x);
        y = tb_svf_hp(&v->f[0], &v->fc[0], y) * 0.9f;
        if (t > p[2] * 0.032f + 0.08f) /* (a safety; it stops when it has died away, below) */
            v->on = 0;
        break;
    }
    case M_SCRAPE: {
        float e = v->env[2], f, q = p[5];
        if (upd) {
            float dir = e + (1.0f - 2.0f * e) * p[2]; /* DIRECT: falling, still, rising: a blend */
            f = p[0] * tb_exp2f(p[1] * dir);
            if (v->acc > 0.5f) {
                f *= 1.5f;
                q *= 0.5f;
            }
            tb_svf_set(&v->fc[0], f, q, sr);
        }
        v->env[2] *= v->ec[2];
        v->env[0] *= v->ec[0];
        v->env[3] += (1.0f - v->env[3]) * 0.003f; /* the friction rises (~7 ms) while it decays (FRICTION) */
        v->env[1] *= v->ec[1];
        n = tb_svf_bp(&v->f[0], &v->fc[0], tb_noise(&v->rng));
        y = n * (p[3] * v->env[0] + v->env[1] * v->env[3] * 0.8f) * 1.6f * v->ec[3];
        if (t > 0.02f && v->env[0] < 0.001f && v->env[1] < 0.001f)
            v->on = 0;
        break;
    }
    case M_SKIN: {
        float x = v->z[0], s = p[2] + (accv(v, 0.3f, 0.0f));
        if (upd) {
            float bend = 1.0f + p[6] * 0.5f * v->env[2], ten = p[1] - 0.5f, dec = p[3] * 0.001f;
            res_set(&v->res[0], p[0] * bend, dec, sr);
            res_set(&v->res[1], p[0] * bend * (1.59f + 0.9f * ten), dec * 0.7f, sr); /* TENSION: from a loose */
            res_set(&v->res[2], p[0] * bend * (2.14f + 1.3f * ten), dec * 0.5f, sr); /* hide to a tight metal */
        }
        v->env[2] *= v->ec[2];
        v->z[0] = 0.0f;
        n = tb_noise(&v->rng) * v->env[0] * p[4] * (accv(v, 1.5f, 1.0f));
        v->env[0] *= v->ec[0];
        x += n * 0.3f;
        y = res_tick(&v->res[0], x * (1.0f - 0.6f * s)) + res_tick(&v->res[1], x * (0.4f + 0.5f * s)) * 0.8f +
            res_tick(&v->res[2], x * (0.2f + 0.7f * s)) * 0.6f + n * 0.25f;
        if (t > p[3] * 0.016f + 0.2f)
            v->on = 0;
        break;
    }
    case M_WIRE: {
        float len = tb_clampf(sr / p[0], 4.0f, (float)(TB_VLINE - 4)), rp, fr, a, b, fb;
        int32_t i0, i1;
        float acw = accv(v, 2.0f, 1.0f); /* accent: a longer, brighter burst */
        float ex = t < p[2] * 0.001f * acw ? tb_noise(&v->rng) * v->env[0] : 0.0f;
        v->env[0] *= v->ec[0];
        v->z[1] += (ex - v->z[1]) * tb_minf(1.0f, (0.1f + 0.85f * p[3]) * acw); /* excitation tone */
        rp = (float)v->lw - len;
        if (rp < 0.0f)
            rp += (float)TB_VLINE;
        i0 = (int32_t)rp;
        fr = rp - (float)i0;
        i1 = i0 + 1 >= TB_VLINE ? 0 : i0 + 1;
        a = v->line[i0];
        b = v->line[i1];
        y = a + (b - a) * fr;
        fb = tb_exp2f(-9.9657843f * len / (p[5] * 0.001f * sr));
        v->z[2] = y + (v->z[2] - y) * (0.05f + 0.9f * p[1]); /* DAMP: the loop's low-pass */
        v->line[v->lw] = tb_clampf(v->z[1] + fb * v->z[2], -2.0f, 2.0f);
        if (++v->lw >= TB_VLINE)
            v->lw = 0;
        y *= 1.2f;
        if (t > p[5] * 0.006f + 0.2f)
            v->on = 0;
        break;
    }
    case M_BURST: {
        int cnt = tb_floori(p[0] + 0.5f) + (v->acc > 0.5f ? 1 : 0), k;
        float sp = p[1] * 0.001f, total = sp * (float)cnt;
        k = tb_floori(t / sp);
        if (upd) {
            float fe = tb_expf(-t / tb_maxf(total + p[7] * 0.001f, 0.005f));
            tb_svf_set(&v->fc[0], p[2] * tb_exp2f((p[4] + (accv(v, 1.0f, 0.0f))) * fe), p[3], sr);
        }
        if (k < cnt) {
            float lt = t - (float)k * sp, dec = (k == cnt - 1) ? p[7] : p[5];
            y = tb_noise(&v->rng) * tb_expf(-lt * 6.9f / (dec * 0.001f));
        }
        y = tb_svf_bp(&v->f[0], &v->fc[0], y) * 1.8f;
        if (t > total + p[7] * 0.003f + 0.02f)
            v->on = 0;
        break;
    }
    case M_HATS: {
        /* the 808 way: six square oscillators (205.3 .. 800 Hz, scaled by TONE) through band-passes at 3.44 and
         * 7.1 kHz, against high-passed noise; COLOR mixes them, RING a resonance on top */
        float m = 0.0f, sc = p[1] / 7000.0f, metal;
        int i;
        for (i = 0; i < 6; i++)
            m += sq(&v->ph[i], HAT_F[i] * sc * isr);
        metal = (tb_svf_bp(&v->f[2], &v->fc[2], m) + tb_svf_bp(&v->f[3], &v->fc[3], m)) * 0.45f;
        n = tb_svf_hp(&v->f[0], &v->fc[0], tb_noise(&v->rng));
        y = n * (1.0f - p[0]) * v->env[1] + metal * p[0] * v->env[0];
        y = y + tb_svf_bp(&v->f[1], &v->fc[1], y) * p[5] * 2.5f;
        y *= 0.8f;
        v->env[0] *= v->ec[0];
        v->env[1] *= v->ec[1];
        if (v->env[0] < 0.0005f)
            v->on = 0;
        break;
    }
    case M_SNARE: {
        float ac = accv(v, 1.0f, 0.0f), bend = tb_exp2f(p[6] * v->env[0] * v->env[0] * v->env[0]), o1, o2, nz, lo;
        o1 = tb_softclip(tb_sin_turns(adv(&v->ph[0], p[0] * bend * isr)) * 1.6f);
        o2 = tb_softclip(tb_sin_turns(adv(&v->ph[1], p[0] * p[1] * bend * isr)) * 1.6f);
        nz = tb_svf_lp(&v->f[0], &v->fc[0], tb_noise(&v->rng));
        lo = nz * v->env[3];
        nz = tb_svf_hp(&v->f[1], &v->fc[1], nz) * v->env[2];
        y = o1 * v->env[0] * 0.55f + o2 * v->env[1] * 0.4f + (nz * 1.1f + lo * 0.5f) * (p[3] + 0.3f * ac);
        v->env[0] *= v->ec[0];
        v->env[1] *= v->ec[1];
        v->env[2] *= v->ec[2];
        v->env[3] *= v->ec[3];
        if (v->env[0] < 0.0003f && v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_METAL: {
        float eh = v->env[1] * (accv(v, 1.4f, 1.0f)), m2, m1;
        m2 = tb_sin_turns(adv(&v->ph[2], p[0] * 13.07f * isr));
        m1 = tb_sin_turns(adv(&v->ph[1], p[0] * p[1] * isr) + p[5] * 0.5f * m2 * eh);
        y = tb_sin_turns(adv(&v->ph[0], p[0] * isr) + p[2] * 0.15915f * (0.25f + eh) * m1);
        y = tb_svf_hp(&v->f[0], &v->fc[0], y) * v->env[0];
        v->env[0] *= v->ec[0];
        v->env[1] *= v->ec[1];
        if (v->env[0] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_RIDE: {
        static const float SPR[6] = {0.0f, 0.13f, -0.07f, 0.21f, -0.11f, 0.29f};
        float sc = p[0] / 400.0f, m = 0.0f, lo, hi, bell, stick, ac = accv(v, 1.0f, 0.0f), bf = p[0] * 2.0f;
        int i;
        for (i = 0; i < 6; i++)
            m += sq(&v->ph[i], HAT_F[i] * sc * (1.0f + p[4] * SPR[i]) * isr);
        lo = tb_svf_bp(&v->f[0], &v->fc[0], m) * v->env[0];
        hi = tb_svf_bp(&v->f[1], &v->fc[1], m) * v->env[1];
        bell = (tb_sin_turns(adv(&v->z[0], bf * isr)) + 0.5f * tb_sin_turns(adv(&v->z[1], bf * 2.76f * isr)) +
                0.25f * tb_sin_turns(adv(&v->z[3], bf * 5.40f * isr))) * v->env[3];
        stick = tb_svf_hp(&v->f[2], &v->fc[2], tb_noise(&v->rng)) * v->env[2];
        y = (lo * 0.6f + hi * (0.5f + 0.3f * ac)) * (1.0f - 0.5f * p[1]) + bell * (p[1] + 0.2f * ac) * 0.3f +
            stick * p[5] * 0.6f;
        y = tb_svf_hp(&v->f[3], &v->fc[3], y);
        if (p[6] > 0.01f) { /* LO-FI: held every 1..8 samples, quantized from 12 down to 5 bits */
            float q = tb_exp2f(-(12.0f - 7.0f * p[6]));
            if ((v->cnt % (1u + (uint32_t)(p[6] * 7.0f))) == 0u)
                v->z[4] = (float)tb_floori(y / q + 0.5f) * q;
            y = v->z[4];
        }
        for (i = 0; i < 4; i++)
            v->env[i] *= v->ec[i];
        if (v->env[0] < 0.0003f && v->env[3] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_MODAL: {
        float x = v->z[0], nz = tb_noise(&v->rng) * v->env[1];
        int k;
        v->z[0] = 0.0f;
        v->env[1] *= v->ec[1];
        x += nz * (0.15f + 0.6f * p[6]);
        v->z[1] = x + (v->z[1] - x) * v->ec[2]; /* STRIKE: the mallet's hardness, a low-pass on the excitation */
        y = 0.0f;
        for (k = 0; k < 4; k++)
            y += res_tick(&v->res[k], v->z[1]) * v->ph[k];
        y = y * 1.6f + nz * p[6] * 0.25f;
        if (t > p[2] * 0.0044f + 0.2f)
            v->on = 0;
        break;
    }
    case M_COWBELL: {
        float a = sq(&v->ph[0], p[0] * isr), b = sq(&v->ph[1], p[0] * p[1] * isr);
        y = tb_svf_bp(&v->f[0], &v->fc[0], (a + b) * 0.5f);
        y = tb_svf_hp(&v->f[1], &v->fc[1], y);
        y *= v->env[0] * p[4] * (accv(v, 1.4f, 1.0f)) + v->env[1] * (0.7f - 0.3f * p[4]);
        if (p[6] > 0.01f) { /* LO-FI as RIDE's */
            float q = tb_exp2f(-(12.0f - 7.0f * p[6]));
            if ((v->cnt % (1u + (uint32_t)(p[6] * 7.0f))) == 0u)
                v->z[4] = (float)tb_floori(y / q + 0.5f) * q;
            y = v->z[4];
        }
        v->env[0] *= v->ec[0];
        v->env[1] *= v->ec[1];
        if (v->env[1] < 0.0003f)
            v->on = 0;
        break;
    }
    /* ------------------------------------------------------------ bass, synth */
    case M_IMPULSE: {
        float x = v->z[0];
        v->z[0] = 0.0f;
        if (upd) {
            res_set(&v->res[0], v->hz, p[1] * 0.001f, sr);
            res_set(&v->res[1], v->hz * p[3], p[4] * 0.001f, sr);
        }
        y = res_tick(&v->res[0], x) * (1.0f - p[2]) + res_tick(&v->res[1], x) * p[2] * 1.5f;
        y = tb_svf_lp(&v->f[0], &v->fc[0], y);
        y = drive(y * 1.2f, tb_minf(1.0f, p[5] + (accv(v, 0.3f, 0.0f)))) * 0.9f;
        if (t > tb_maxf(p[1], p[4]) * 0.016f + 0.2f && !v->gate)
            v->on = 0;
        break;
    }
    case M_RESPAIR: {
        float x = v->z[0] + (t < 0.002f ? tb_noise(&v->rng) * 0.3f : 0.0f), e = v->env[1];
        v->z[0] = 0.0f;
        v->env[1] *= v->ec[1];
        if (upd) {
            float b = p[2] * (accv(v, 1.5f, 1.0f)) * e;
            res_set(&v->res[0], v->hz * tb_exp2f(b), p[1] * 0.001f, sr);
            res_set(&v->res[1], v->hz * p[3] * tb_exp2f(-b), p[1] * 0.001f, sr);
        }
        y = res_tick(&v->res[0], x) + res_tick(&v->res[1], x) * 0.8f;
        y = tb_svf_lp(&v->f[0], &v->fc[0], y) * 0.9f;
        if (t > p[1] * 0.016f + 0.2f)
            v->on = 0;
        break;
    }
    case M_FILTVOICE: {
        float s = saw(&v->ph[0], v->hz * isr), e;
        if (!v->gate)
            v->env[1] *= v->ec[1];
        e = v->env[0] * v->env[1];
        v->env[0] *= v->ec[0];
        if (upd) {
            float f = p[1] * (1.0f + 1.5f * e) * (accv(v, 1.4f, 1.0f));
            tb_svf_set(&v->fc[0], f, p[3], sr);
            tb_svf_set(&v->fc[1], f * p[2], p[3], sr);
        }
        y = (tb_svf_bp(&v->f[0], &v->fc[0], s) + tb_svf_bp(&v->f[1], &v->fc[1], s) * 0.8f) * (e + p[6]) * 2.2f * v->ec[3];
        if (e < 0.0005f && p[6] < 0.0001f)
            v->on = 0;
        break;
    }
    case M_FBSTAB: {
        float l1 = sr / v->hz, l2 = sr / (v->hz * tb_exp2f(p[2] * (1.0f / 12.0f))), c, fb, x, y1, y2, rp;
        int32_t half = TB_VLINE / 2, w = v->lw < TB_VLINE / 2 ? v->lw : 0, i;
        while (l1 > (float)(half - 4))
            l1 *= 0.5f;
        while (l2 > (float)(half - 4))
            l2 *= 0.5f;
        c = p[1] * (accv(v, 1.0f, 0.85f));
        fb = 0.84f + 0.155f * p[3] * (0.6f + 0.4f * c); /* DECAY: the loop's gain, up to 0.995 (lsat keeps it below 1) */
        x = t < p[6] * 0.001f ? (tb_noise(&v->rng) * 0.6f + 0.6f) * v->env[0] * (accv(v, 1.4f, 1.0f)) * v->ec[3] : 0.0f;
        v->env[0] *= v->ec[0];
        rp = (float)w - l1;
        if (rp < 0.0f)
            rp += (float)half;
        i = (int32_t)rp;
        y1 = v->line[i];
        rp = (float)w - l2;
        if (rp < 0.0f)
            rp += (float)half;
        i = (int32_t)rp;
        y2 = v->line[half + i];
        v->z[3] += ((1.0f - c) * y1 + c * y2 - v->z[3]) * (1.0f - v->z[2]);
        v->z[4] += ((1.0f - c) * y2 + c * y1 - v->z[4]) * (1.0f - v->z[2]);
        /* the loop saturates but never gains (no runaway) and passes no DC (the burst's offset does not pile up) */
        v->line[w] = lsat(x + fb * tb_dc(&v->ldc[0], v->z[3], 0.9986f), p[5]);
        v->line[half + w] = lsat(x * 0.7f + fb * tb_dc(&v->ldc[1], v->z[4], 0.9986f), p[5]);
        if (++w >= half)
            w = 0;
        v->lw = w;
        y = (y1 + y2) * 0.6f;
        if (t > 4.0f)
            v->on = 0;
        break;
    }
    case M_PULSE: {
        float inc = tb_minf(v->hz * isr, 0.45f), ph = v->ph[0], w = p[1], s, e;
        if (v->crat[0] > 0.001f) { /* PWM: the width swings (0.7 Hz) */
            if (upd)
                v->crat[2] = tb_sin_turns(adv(&v->ph[3], 0.7f * 16.0f * isr));
            w = tb_clampf(w + v->crat[0] * 0.42f * v->crat[2], 0.05f, 0.95f);
        }
        s = (ph < w ? 1.0f : -1.0f) + blep(ph, inc) - blep(ph - w + (ph < w ? 1.0f : 0.0f), inc);
        adv(&v->ph[0], inc);
        if (v->crat[1] > 0.001f) /* SUB: a sine an octave down */
            s += tb_sin_turns(adv(&v->ph[2], inc * 0.5f)) * 1.1f * v->crat[1];
        v->env[3] = tb_minf(1.0f, v->env[3] + 500.0f * isr);
        if (!v->gate)
            v->env[2] *= v->ec[2];
        (void)e;
        y = s * v->env[0] * v->env[2] * v->env[3]; /* (its filter: the track's, since 1.0) */
        v->env[0] *= v->ec[0];
        y = drive(y * 0.7f, p[6] + (accv(v, 0.2f, 0.0f)));
        if (v->env[0] * v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_FMBASS: {
        float m = tb_sin_turns(v->ph[1] + p[5] * v->z[1]) , idx = p[2] * v->env[1] * (accv(v, 1.5f, 1.0f));
        v->z[1] = 0.5f * (v->z[1] + m);
        adv(&v->ph[1], v->hz * p[1] * isr);
        y = tb_sin_turns(v->ph[0] + idx * m * 0.15915f);
        adv(&v->ph[0], v->hz * isr);
        v->env[1] *= v->ec[1];
        v->env[3] = tb_minf(1.0f, v->env[3] + 500.0f * isr);
        if (!v->gate)
            v->env[2] *= v->ec[2];
        y *= v->env[0] * v->env[2] * v->env[3];
        v->env[0] *= v->ec[0];
        y = drive(y * 0.8f, p[6]);
        if (v->env[0] * v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_RESBASS: {
        float ac = accv(v, 1.0f, 0.0f); /* accent: more noise in the strike, a deeper pitch drop */
        float x = v->z[0] + tb_noise(&v->rng) * v->env[1] * (p[3] + 0.4f * ac), hz = v->hz * tb_exp2f((p[6] + 0.5f * ac) * v->env[2]);
        v->z[0] = 0.0f;
        v->env[1] *= v->ec[1];
        v->env[2] *= v->ec[2];
        if (upd)
            res_set(&v->res[0], hz, p[1] * 0.001f, sr);
        y = res_tick(&v->res[0], x);
        y += tb_sin_turns(adv(&v->ph[0], hz * isr)) * v->env[0] * p[5] * 1.6f;
        v->env[0] *= v->ec[0];
        y = tb_svf_lp(&v->f[0], &v->fc[0], y);
        y = drive(y, p[4]) * 0.9f;
        if (t > p[1] * 0.016f + 0.2f)
            v->on = 0;
        break;
    }
    case M_CHORD: {
        int k;
        float s = 0.0f, e;
        for (k = 0; k < 3; k++)
            s += saw(&v->ph[k], v->hz * v->crat[k] * isr);
        v->env[3] = tb_minf(1.0f, v->env[3] + 500.0f * isr);
        if (!v->gate)
            v->env[2] *= v->ec[2];
        (void)e;
        y = s * 0.3f * v->env[0] * v->env[2] * v->env[3]; /* (its filter: the track's, since 1.0) */
        v->env[0] *= v->ec[0];
        y = drive(y, p[7]);
        if (v->env[0] * v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_FMHOOK: {
        float m = tb_sin_turns(v->ph[1] + p[6] * v->z[1]), idx = p[3] * v->env[1] * (accv(v, 1.5f, 1.0f));
        v->z[1] = 0.5f * (v->z[1] + m);
        adv(&v->ph[1], v->hz * (p[1] + p[2]) * isr);
        y = tb_sin_turns(v->ph[0] + idx * m * 0.15915f);
        adv(&v->ph[0], v->hz * isr);
        v->env[1] *= v->ec[1];
        v->env[3] = tb_minf(1.0f, v->env[3] + 1000.0f * isr);
        y *= v->env[0] * v->env[3] * 0.8f;
        v->env[0] *= v->ec[0];
        y = drive(y, p[7]);
        if (v->env[0] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_SYNC: {
        /* hard sync, band-limited: the slave's own wraps and the master's resets each get a polyBLEP residual on the
         * sample before them (y, this one) and the sample after (z[5], carried to the next) */
        float minc = tb_minf(v->hz * isr, 0.45f), sl = tb_minf(v->hz * p[3] * tb_exp2f((p[1] + (accv(v, 1.0f, 0.0f))) * v->env[1]) * isr, 0.45f); /* accent: +1 oct sweep */
        float raw;
        y = 2.0f * v->ph[1] - 1.0f + v->z[5];
        v->z[5] = 0.0f;
        v->ph[0] += minc;
        raw = v->ph[1] + sl;
        if (v->ph[0] >= 1.0f) {
            float x = (v->ph[0] - 1.0f) / minc, at = raw - sl * x, h; /* x: the time since the reset, in samples */
            v->ph[0] -= 1.0f;
            if (at >= 1.0f) { /* the slave wrapped first */
                float xs = (raw - 1.0f) / sl;
                y -= xs * xs;
                v->z[5] += (1.0f - xs) * (1.0f - xs);
                at -= 1.0f;
            }
            h = -2.0f * at; /* the jump at the reset: from 2 at - 1 down to -1 */
            y += 0.5f * h * x * x;
            v->z[5] -= 0.5f * h * (1.0f - x) * (1.0f - x);
            v->ph[1] = sl * x;
        } else if (raw >= 1.0f) {
            float xs = (raw - 1.0f) / sl;
            y -= xs * xs;
            v->z[5] += (1.0f - xs) * (1.0f - xs);
            v->ph[1] = raw - 1.0f;
        } else {
            v->ph[1] = raw;
        }
        v->env[1] *= v->ec[1];
        v->env[3] = tb_minf(1.0f, v->env[3] + 500.0f * isr);
        if (!v->gate)
            v->env[2] *= v->ec[2];
        y = y * v->env[0] * v->env[2] * v->env[3] * 0.5f; /* (its filter: the track's, since 1.0) */
        v->env[0] *= v->ec[0];
        y = drive(y, p[6]);
        if (v->env[0] * v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_DRONE: {
        float g;
        if (upd) {
            float d1 = tb_sin_turns(adv(&v->ph[0], p[2] * 16.0f * isr)) * 0.3f;
            float d2 = tb_sin_turns(adv(&v->ph[1], p[2] * 16.0f * 1.37f * isr)) * 0.3f;
            tb_svf_set(&v->fc[0], v->hz * tb_exp2f(d1 / 12.0f), p[3], sr);
            tb_svf_set(&v->fc[1], v->hz * tb_exp2f((p[1] + d2) / 12.0f), p[3], sr);
        }
        if (v->gate)
            v->env[0] += (1.0f - v->env[0]) * v->ec[0];
        else
            v->env[0] *= v->ec[1];
        n = tb_noise(&v->rng);
        g = 0.3834f * tb_exp2f(0.5f * tb_log2f(p[3])); /* a band-pass passes noise as sqrt(bandwidth): made up by sqrt(Q) */
        y = (tb_svf_bp(&v->f[0], &v->fc[0], n) + tb_svf_bp(&v->f[1], &v->fc[1], n)) * g;
        y = tb_svf_lp(&v->f[2], &v->fc[2], y) * v->env[0];
        if (!v->gate && v->env[0] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_CLAP: {
        int cnt = tb_floori(p[3] + 0.5f);
        float nz = tb_noise(&v->rng), bp, hi;
        if ((int)v->z[1] < cnt && t >= v->z[0]) { /* the next burst (a little loose, as hands are) */
            v->env[0] = 1.0f;
            v->z[1] += 1.0f;
            v->z[0] += p[2] * 0.001f * (1.0f + 0.12f * tb_noise(&v->rng));
            if ((int)v->z[1] >= cnt)
                v->env[1] = 1.0f;
        }
        bp = tb_svf_bp(&v->f[0], &v->fc[0], nz);
        hi = tb_svf_hp(&v->f[1], &v->fc[1], nz);
        y = (bp * v->ec[3] * (1.0f - 0.5f * p[6]) + hi * p[6] * 0.35f) * (v->env[0] * p[5] * 1.6f + v->env[1] * 0.8f);
        v->env[0] *= v->ec[0];
        v->env[1] *= v->ec[1];
        if ((int)v->z[1] >= cnt && v->env[1] < 0.0003f && v->env[0] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_TOM: {
        float f = p[0] * tb_exp2f(p[1] * v->env[1]), nz = tb_noise(&v->rng);
        y = tb_sin_turns(adv(&v->ph[0], f * isr)) * v->env[0];
        y += tb_svf_lp(&v->f[0], &v->fc[0], nz) * v->env[2] * p[4] * 0.5f;
        y += tb_svf_hp(&v->f[1], &v->fc[1], nz) * v->env[3] * p[6] * 0.8f;
        v->env[0] *= v->ec[0];
        v->env[1] *= v->ec[1];
        v->env[2] *= v->ec[2];
        v->env[3] *= v->ec[3];
        if (t > 0.01f && v->env[0] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_REESE: {
        float inc = v->hz * isr, s;
        if (upd) { /* the detune breathes with MOTION (two saws drift against each other); the filter (24 dB) */
            float lfo = tb_sin_turns(adv(&v->ph[3], p[3] * 16.0f * isr)), d = p[1] * (1.0f + 0.6f * lfo);
            v->crat[0] = tb_exp2f(-d * (1.0f / 2400.0f));
            v->crat[1] = tb_exp2f(d * (1.0f / 2400.0f));
        }
        s = (saw(&v->ph[0], inc * v->crat[0]) + saw(&v->ph[1], inc * v->crat[1])) * 0.5f;
        s += tb_sin_turns(adv(&v->ph[2], inc * 0.5f)) * v->crat[2]; /* SUB: a sine an octave down */
        y = s; /* (its filter: the track's, since 1.0) */
        v->env[3] = tb_minf(1.0f, v->env[3] + 300.0f * isr);
        if (!v->gate)
            v->env[2] *= v->ec[2];
        y *= v->env[0] * v->env[2] * v->env[3];
        v->env[0] *= v->ec[0];
        y = drive(y * 0.8f, p[6]);
        if (v->env[0] * v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_SUBBOOM: {
        float f = v->hz * tb_exp2f(p[2] * (1.0f / 12.0f) * v->env[1]), s = tb_sin_turns(adv(&v->ph[0], f * isr));
        if (p[5] > 0.001f) /* HARMON: the sine rounded toward a square (odd harmonics, audible on small speakers) */
            s += (tb_softclip(s * 3.0f) - s) * p[5];
        s += tb_svf_hp(&v->f[0], &v->fc[0], tb_noise(&v->rng)) * v->env[3] * p[6] * 0.5f;
        if (!v->gate)
            v->env[2] *= v->ec[2];
        y = s * v->env[0] * v->env[2];
        v->env[0] *= v->ec[0];
        v->env[1] *= v->ec[1];
        v->env[3] *= v->ec[3];
        y = drive(y, p[4]);
        if (v->env[0] * v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_TB303: {
        /* the accent: the filter envelope through a capacitor (it builds up over accents in a row), into the cutoff
         * and the level; ACCENT sets how much */
        float inc = v->hz * isr, x, e = v->env[1], k = 0.4f + p[2] * 3.6f, g, am = accv(v, p[5], 0.0f);
        int os;
        x = saw(&v->ph[0], inc);
        if (v->crat[1] > 0.001f) /* WAVE: the saw to a square (the same phase; its level matched) */
            x += (-sq(&v->ph[1], tb_minf(inc, 0.45f)) * 0.62f - x) * v->crat[1]; /* (its fundamental in phase with the saw's) */
        if (upd) {
            float f;
            v->crat[0] += ((am > 0.0f ? e : 0.0f) - v->crat[0]) * (1.0f - tb_expf(-16.0f / (0.06f * sr)));
            f = p[1] * tb_exp2f((0.5f + p[3] * 5.0f) * e + am * 3.2f * v->crat[0] - 0.5f * p[3]);
            f = tb_clampf(f, 20.0f, 0.2f * sr);
            v->z[2] = 1.0f - tb_expf(-TB_TWOPI * f / (2.0f * sr));
        }
        g = v->z[2];
        for (os = 0; os < 2; os++) { /* the ladder at twice the rate; its feedback soft so the bass stays */
            float u = tb_softclip(x * 0.7f - k * (v->lad[3] - 0.25f * x));
            v->lad[0] += g * (u - v->lad[0]);
            v->lad[1] += g * (v->lad[0] - v->lad[1]);
            v->lad[2] += g * (v->lad[1] - v->lad[2]);
            v->lad[3] += g * (v->lad[2] - v->lad[3]);
        }
        v->env[1] *= v->ec[1];
        v->env[3] = tb_minf(1.0f, v->env[3] + 500.0f * isr); /* (a 2 ms attack: no click) */
        if (!v->gate)
            v->env[2] *= v->ec[2];
        y = v->lad[3] * (1.0f + k * 0.3f) * v->env[0] * v->env[2] * v->env[3] * (1.0f + am * 0.9f);
        v->env[0] *= v->ec[0];
        if (p[6] > 0.001f) { /* DIST: a pedal after it: gain, an uneven clip, its fizz taken off */
            float d = p[6], gn = 1.0f + d * d * 30.0f, c = tb_softclip(y * gn + 0.15f * d) - tb_softclip(0.15f * d);
            c /= 1.0f + d * 2.2f;
            v->z[4] += (c - v->z[4]) * (0.55f - 0.25f * d);
            y = v->z[4];
        }
        if (v->env[0] * v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    case M_HOOVER: {
        float b = tb_exp2f(-p[2] * (1.0f / 12.0f) * v->env[1]), inc = v->hz * b * isr, c = p[4] * 0.015f, s;
        if (upd) { /* each pulse's width swings at its own rate */
            v->crat[0] = 0.5f + p[1] * 0.42f * tb_sin_turns(adv(&v->ph[3], 0.9f * 16.0f * isr));
            v->crat[1] = 0.5f + p[1] * 0.42f * tb_sin_turns(adv(&v->ph[4], 1.3f * 16.0f * isr));
            v->crat[2] = 0.5f + p[1] * 0.42f * tb_sin_turns(adv(&v->ph[5], 0.7f * 16.0f * isr));
        }
        s = pulse(&v->ph[0], inc * (1.0f - c), v->crat[0]) + pulse(&v->ph[1], inc * (1.0f + c), v->crat[1]) +
            pulse(&v->ph[2], inc * 0.5f, v->crat[2]) * (0.4f + 0.6f * p[4]);
        y = s * 0.35f; /* (its filter: the track's, since 1.0) */
        v->env[1] *= v->ec[1];
        v->env[3] = tb_minf(1.0f, v->env[3] + 500.0f * isr);
        if (!v->gate)
            v->env[2] *= v->ec[2];
        y *= v->env[0] * v->env[2] * v->env[3];
        v->env[0] *= v->ec[0];
        y = drive(y, p[7]);
        if (v->env[0] * v->env[2] < 0.0003f)
            v->on = 0;
        break;
    }
    default:
        v->on = 0;
        return 0.0f;
    }
    if (v->machine != M_IMPULSE && v->machine != M_PULSE && v->machine != M_FMBASS && v->machine != M_RESBASS &&
        v->machine != M_CHORD && v->machine != M_FMHOOK && v->machine != M_SYNC && v->machine != M_REESE &&
        v->machine != M_SUBBOOM && v->machine != M_HOOVER && v->machine != M_TB303) {
        /* the machines without their own DRIVE stage use their DRIVE parameter here (where they have one) */
        static const int8_t DRV[M_COUNT] = {
            [M_RIM] = 3, [M_SCRAPE] = 6, [M_SKIN] = 5, [M_WIRE] = 4, [M_BURST] = 6, [M_HATS] = 4, [M_RIDE] = 7, [M_SNARE] = 7, [M_METAL] = 7, [M_MODAL] = 7, [M_COWBELL] = 7, [M_CLAP] = 7, [M_TOM] = 7,
            [M_RESPAIR] = 5, [M_FILTVOICE] = 5, [M_FBSTAB] = 5, [M_DRONE] = -1};
        int di = DRV[v->machine];
        if (di > 0)
            y = drive(y, p[di]);
    }
    y *= v->vel * (accv(v, 1.33f, 1.0f)) * NORM[v->machine] * v->kgain * v->mgain; /* accent: louder on every machine */
    y = tb_dc(&v->dc, y, v->dc_r); /* no machine leaves an offset (a pulse's width, a burst's bias) */
    { /* the resonators stop when they have died away (-80 dB of a full hit), not at a fixed time: no tail cut off */
        int m = v->machine;
        v->pk = tb_maxf(tb_absf(y), v->pk * v->pk_c);
        if ((m == M_RIM || m == M_SKIN || m == M_WIRE || m == M_MODAL || m == M_IMPULSE || m == M_RESPAIR || m == M_RESBASS) &&
            t > 0.02f && v->pk < 1e-4f && !v->gate)
            v->on = 0;
    }
    if (!(y == y)) {
        y = 0.0f;
        tb_voice_panic(v);
    }
    v->out_last = y;
    v->t = t + isr;
    return y;
}
