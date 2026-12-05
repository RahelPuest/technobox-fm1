/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
#include "tb_shaper.h"

float tb_curve_eval(const tb_curve_t *c, float u)
{
    int i, n = c->n;
    if (n <= 0)
        return 1.0f;
    if (u <= c->pt[0].t)
        return c->pt[0].lvl;
    for (i = 1; i < n; i++) {
        const tb_shpt_t *a = &c->pt[i - 1], *b = &c->pt[i];
        if (u < b->t) {
            float span = b->t - a->t, x;
            if (span <= 1e-6f || b->seg == SEG_HOLD)
                return a->lvl;
            x = (u - a->t) / span;
            if (b->seg == SEG_SMOOTH)
                x = x * x * (3.0f - 2.0f * x);
            return a->lvl + (b->lvl - a->lvl) * x;
        }
    }
    return c->pt[n - 1].lvl;
}

int tb_curve_fix(tb_curve_t *c)
{
    int ok = 1, i, j;
    if (c->n < 1 || c->n > TB_SH_NPT) {
        ok = 0;
        c->n = c->n < 1 ? 1 : TB_SH_NPT;
        if (c->n == 1 && !(c->pt[0].lvl == c->pt[0].lvl)) {
            c->pt[0].t = 0.0f;
            c->pt[0].lvl = 1.0f;
        }
    }
    for (i = 0; i < c->n; i++) {
        tb_shpt_t *p = &c->pt[i];
        if (!(p->t == p->t) || !(p->lvl == p->lvl) || p->t < 0.0f || p->t > 1.0f || p->lvl < 0.0f || p->lvl > 1.0f ||
            p->seg > SEG_HOLD)
            ok = 0;
        p->t = (p->t == p->t) ? tb_clampf(p->t, 0.0f, 1.0f) : 0.0f;
        p->lvl = (p->lvl == p->lvl) ? tb_clampf(p->lvl, 0.0f, 1.0f) : 1.0f;
        if (p->seg > SEG_HOLD)
            p->seg = SEG_LIN;
    }
    for (i = 1; i < c->n; i++) /* insertion sort by time */
        for (j = i; j > 0 && c->pt[j].t < c->pt[j - 1].t; j--) {
            tb_shpt_t t = c->pt[j];
            c->pt[j] = c->pt[j - 1];
            c->pt[j - 1] = t;
            ok = 0;
        }
    return ok;
}

static void pt(tb_curve_t *c, float t, float l, int seg)
{
    if (c->n < TB_SH_NPT) {
        c->pt[c->n].t = t;
        c->pt[c->n].lvl = l;
        c->pt[c->n].seg = (uint8_t)seg;
        c->n++;
    }
}

static const char *const PRESET_NAME[SHP_COUNT] = {"DUCK", "SWELL", "DOUBLE", "GATE", "GAPS", "SLICE", "FLAT"};
const char *tb_curve_preset_name(int p) { return (p >= 0 && p < SHP_COUNT) ? PRESET_NAME[p] : "?"; }

void tb_curve_preset(tb_curve_t *c, int preset, float a, float b, float cc)
{
    c->n = 0;
    switch (preset) {
    case SHP_DUCK: { /* classic ducking: down by AMOUNT at the hit, HOLD, then RELEASE back up */
        float amt = tb_clampf(a, 0.0f, 1.0f), hold = tb_clampf(b, 0.0f, 0.9f), rel = tb_clampf(cc, 0.02f, 1.0f);
        pt(c, 0.0f, 1.0f - amt, SEG_HOLD);
        pt(c, hold, 1.0f - amt, SEG_HOLD);
        pt(c, tb_minf(1.0f, hold + rel), 1.0f, SEG_SMOOTH);
        break;
    }
    case SHP_SWELL:
        pt(c, 0.0f, 0.0f, SEG_LIN);
        pt(c, 0.15f, 0.05f, SEG_SMOOTH);
        pt(c, 0.85f, 1.0f, SEG_SMOOTH);
        pt(c, 1.0f, 1.0f, SEG_HOLD);
        break;
    case SHP_DOUBLE: /* two pulses out of the tail */
        pt(c, 0.0f, 0.0f, SEG_HOLD);
        pt(c, 0.10f, 0.0f, SEG_HOLD);
        pt(c, 0.13f, 1.0f, SEG_LIN);
        pt(c, 0.35f, 0.0f, SEG_SMOOTH);
        pt(c, 0.55f, 0.0f, SEG_HOLD);
        pt(c, 0.58f, 1.0f, SEG_LIN);
        pt(c, 0.85f, 0.0f, SEG_SMOOTH);
        pt(c, 1.0f, 0.0f, SEG_HOLD);
        break;
    case SHP_GATE:
        pt(c, 0.0f, 1.0f, SEG_HOLD);
        pt(c, 0.45f, 1.0f, SEG_HOLD);
        pt(c, 0.48f, 0.0f, SEG_LIN);
        pt(c, 1.0f, 0.0f, SEG_HOLD);
        break;
    case SHP_GAPS: /* for CLOCK over a bar: open, a gap before the next one */
        pt(c, 0.0f, 1.0f, SEG_HOLD);
        pt(c, 0.70f, 1.0f, SEG_HOLD);
        pt(c, 0.72f, 0.0f, SEG_LIN);
        pt(c, 0.97f, 0.0f, SEG_HOLD);
        pt(c, 1.0f, 1.0f, SEG_LIN);
        break;
    case SHP_SLICE: /* over a beat: a short pulse on the 2nd sixteenth, a longer one on the 4th */
        pt(c, 0.0f, 0.0f, SEG_HOLD);
        pt(c, 0.25f, 0.0f, SEG_HOLD);
        pt(c, 0.265f, 1.0f, SEG_LIN);
        pt(c, 0.36f, 1.0f, SEG_HOLD);
        pt(c, 0.40f, 0.0f, SEG_LIN);
        pt(c, 0.75f, 0.0f, SEG_HOLD);
        pt(c, 0.765f, 1.0f, SEG_LIN);
        pt(c, 1.0f, 0.0f, SEG_SMOOTH);
        break;
    default:
        pt(c, 0.0f, 1.0f, SEG_LIN);
        break;
    }
}

void tb_shaper_init(tb_shaper_t *s, float sr)
{
    s->pos = 0.0f;
    s->level = 1.0f;
    s->g_lo = s->g_hi = 1.0f;
    s->slew = tb_smooth_coef(1.5f, sr);
    s->running = 0;
}

void tb_shaper_start(tb_shaper_t *s)
{
    s->pos = 0.0f;
    s->running = 1;
}

void tb_shaper_tick(tb_shaper_t *s, const tb_curve_t *c, int mode, float len_s, float inv_sr, float loop_phase,
                    float shift, float depth, float hidepth)
{
    float glo, ghi;
    if (mode == SHM_OFF) {
        s->level = 1.0f;
    } else if (mode == SHM_CLOCK) {
        float u = loop_phase - shift;
        u -= (float)tb_floori(u);
        s->level = tb_curve_eval(c, u);
    } else if (s->running) {
        /* SHIFT > 0 starts the curve later (the level before it is held), < 0 starts it part-way in */
        float u = s->pos / tb_maxf(len_s, 0.001f) - shift;
        if (u >= 0.0f) {
            if (u >= 1.0f) {
                s->level = tb_curve_eval(c, 1.0f);
                s->running = 0;
            } else {
                s->level = tb_curve_eval(c, u);
            }
        }
        s->pos += inv_sr;
    }
    glo = 1.0f - depth * (1.0f - s->level);
    ghi = 1.0f - hidepth * (1.0f - s->level);
    s->g_lo += (glo - s->g_lo) * s->slew;
    s->g_hi += (ghi - s->g_hi) * s->slew;
}
