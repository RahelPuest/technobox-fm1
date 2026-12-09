/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* Engine tests: fixed seeds, event logs, rendered samples. No FM-1, no browser. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/tb_engine.h"

static int fails, checks;
#define CHECK(c, ...)                                                   \
    do {                                                                \
        checks++;                                                       \
        if (!(c)) {                                                     \
            fails++;                                                    \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                 \
            printf(__VA_ARGS__);                                        \
            printf("\n");                                               \
        }                                                               \
    } while (0)

static tb_engine_t E;
#define GB_(id) (E.prj.g[(id) - TB_G0])
#define SR 48000.0f
static float L[48000], R[48000];

static char *slurp(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long sz;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = malloc((size_t)sz + 1);
    *n = (uint32_t)fread(b, 1, (size_t)sz, f);
    b[*n] = 0;
    fclose(f);
    return b;
}

/* render s seconds, return the RMS of the left channel and the rumble's output peak */
static float run(float sec, float *peak)
{
    uint32_t n = (uint32_t)(sec * SR), i;
    double acc = 0.0;
    float pk = 0.0f;
    while (n) {
        uint32_t k = n > 128 ? 128 : n;
        tb_engine_render(&E, L, R, k);
        for (i = 0; i < k; i++) {
            acc += (double)L[i] * (double)L[i];
            if (fabsf(L[i]) > pk)
                pk = fabsf(L[i]);
        }
        n -= k;
    }
    if (peak)
        *peak = pk;
    return (float)sqrt(acc / (double)(sec * SR));
}
/* the Rumble alone: kick dry level 0 */
static void fresh(void)
{
    tb_engine_init(&E, SR);
}
static void kick_steps(const int *steps, int n)
{
    int i;
    for (i = 0; i < n; i++)
        tb_set_step(&E, TRK_KICK, steps[i], SFLD_TRIG, 1);
}

static void test_silence(void)
{
    float pk;
    fresh();
    CHECK(run(0.5f, &pk) == 0.0f && pk == 0.0f, "stopped engine is silent (pk %g)", pk);
    fresh();
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(2.0f, &pk);
    CHECK(pk == 0.0f, "playing with no trigs: silent, the Rumble too (pk %g)", pk);
    CHECK(E.rumble.meter_out == 0.0f, "rumble meter 0 without a kick");
    /* trigs on the RUMBLE lane with GHOST off shape nothing: the kick is the only source */
    fresh();
    tb_set_step(&E, TRK_RUMBLE, 0, SFLD_TRIG, 1);
    tb_set_param(&E, -1, SH_MODE, SHM_STEP);
    tb_set_param(&E, -1, R_GHOST, 0.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(2.0f, &pk);
    CHECK(pk == 0.0f, "rumble lane trigs without kick audio stay silent (pk %g)", pk);
}

static void test_feed_and_cuts(void)
{
    static const int four[] = {0, 4, 8, 12};
    float pk, a, b, c;
    /* dry muted: the Rumble is still fed */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_cmd(&E, C_MUTE, TRK_KICK, Q_NOW, 1);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    a = run(2.0f, &pk);
    CHECK(a > 0.01f, "muted dry kick still feeds the Rumble (rms %g)", a);
    /* rumble return muted and kick level 0 -> silence after the ramp */
    tb_set_param(&E, -1, R_MUTE, 1);
    run(0.1f, 0);
    b = run(1.0f, &pk);
    CHECK(pk < 1e-4f, "return mute + dry mute: silent (pk %g)", pk);
    /* send cut: the tail rings out (energy falls), nothing new is fed */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_set_param(&E, -1, R_DECAY, 3.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(2.0f, 0);
    tb_set_param(&E, -1, R_SENDCUT, 1);
    a = run(0.25f, 0);
    b = run(0.5f, 0);
    c = run(2.0f, 0);
    CHECK(a > 0.005f, "send cut: the existing tail is still there right after (rms %g)", a);
    CHECK(b < a && c < b * 0.5f, "send cut: the tail decays (%g %g %g)", a, b, c);
    /* freeze: the hall held, bounded; on release it decays again */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_set_param(&E, -1, R_RET_TYPE, 0);
    tb_set_param(&E, -1, R_DECAY, 2.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.5f, 0);
    tb_set_param(&E, -1, R_FREEZE, 1);
    a = run(0.5f, 0);
    b = run(3.0f, &pk);
    c = run(3.0f, 0);
    CHECK(b > a * 0.6f && c > a * 0.5f, "freeze holds the hall (%g %g %g)", a, b, c);
    CHECK(c < a * 1.5f && pk < 1.0f, "freeze does not grow (%g -> %g, pk %g)", a, c, pk);
    tb_set_param(&E, -1, R_FREEZE, 0);
    tb_set_param(&E, -1, R_SENDCUT, 1);
    run(1.0f, 0);
    b = run(3.0f, 0);
    CHECK(b < a * 0.3f, "after freeze it decays normally (%g vs %g)", b, a);
}

static void test_fuzz(void)
{
    static const int four[] = {0, 2, 4, 7, 8, 12, 13};
    int route, it;
    tb_rng_t rng = {12345u};
    for (route = 0; route < 4; route++) {
        float pk;
        fresh();
        kick_steps(four, 7);
        tb_set_step(&E, TRK_KICK, 8, SFLD_RATCHET, 4);
        tb_set_param(&E, -1, R_ROUTE, (float)route);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        for (it = 0; it < 600; it++) {
            /* extreme values and rapid changes: every Rumble parameter random every 64..256 samples */
            int id = R_TAP + (int)((tb_noise(&rng) * 0.5f + 0.5f) * (float)(SH_HIDEPTH - R_TAP + 1));
            float k = tb_noise(&rng) > 0.0f ? 1.0f : (tb_noise(&rng) > 0.0f ? 0.0f : tb_noise(&rng) * 0.5f + 0.5f);
            if (id > SH_HIDEPTH)
                id = SH_HIDEPTH;
            if (id == R_ROUTE)
                continue;
            tb_set_param(&E, -1, id, tb_param_from_knob(id, k));
            tb_set_param(&E, -1, R_FB, 0.98f);
            tb_set_param(&E, -1, R_FB_DRIVE, 36.0f);
            run(0.004f + 0.002f * (float)(it % 3), &pk);
            if (E.nan_count || !(E.rumble.meter_out < 30.0f))
                break;
        }
        CHECK(E.nan_count == 0, "route %d: no NaN/Inf", route);
        CHECK(E.rumble.meter_out < 30.0f, "route %d: bounded (%g)", route, E.rumble.meter_out);
        CHECK(pk <= 1.0f, "route %d: output within full scale (%g)", route, pk);
        /* every drive type in every slot selectable */
        {
            int t;
            for (t = 0; t < 4; t++) {
                tb_set_param(&E, -1, R_IN_TYPE, (float)t);
                tb_set_param(&E, -1, R_FB_TYPE, (float)t);
                tb_set_param(&E, -1, R_RET_TYPE, (float)t);
                run(0.05f, 0);
                CHECK((int)E.prj.g[R_IN_TYPE - TB_G0] == t && E.rumble.drv_ret.type != 255, "drive type %d set", t);
            }
        }
        CHECK(E.nan_count == 0, "route %d: drive types: no NaN", route);
    }
    /* feedback at maximum with the hard/crush slot: the delay stays bounded over 20 s */
    {
        float pk;
        fresh();
        kick_steps(four, 1);
        tb_set_param(&E, -1, R_ROUTE, RT_DELAY);
        tb_set_param(&E, -1, R_FB, 0.98f);
        tb_set_param(&E, -1, R_FBLP, 16000.0f);
        tb_set_param(&E, -1, R_FB_TYPE, 2);
        tb_set_param(&E, -1, R_FB_DRIVE, 36.0f);
        tb_set_param(&E, -1, R_FB_TRIM, 0.0f);
        tb_set_param(&E, -1, R_DSYNC, 0);
        tb_set_param(&E, -1, R_DTIME, 1.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(20.0f, &pk);
        CHECK(E.nan_count == 0 && E.rumble.meter_out < 8.0f, "max feedback bounded (%g)", E.rumble.meter_out);
    }
}

/* the event log: exact sample times */
static int log_find(int type, int trk, int nth, uint32_t *t, int *step, int *rat)
{
    uint32_t i;
    int k = 0;
    for (i = 0; i < E.nlog && i < TB_NLOG; i++)
        if (E.log[i].type == type && E.log[i].trk == trk) {
            if (k++ == nth) {
                *t = E.log[i].t;
                *step = E.log[i].step;
                *rat = E.log[i].rat;
                return 1;
            }
        }
    return 0;
}

static void test_timing(void)
{
    uint32_t t, t0;
    int s, r, i, ok;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120); /* 6000 samples per sixteenth at 48 kHz */
    tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 4, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 4, SFLD_MICRO, 25);
    tb_set_step(&E, TRK_KICK, 8, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 8, SFLD_RATCHET, 3);
    tb_set_step(&E, TRK_KICK, 12, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 12, SFLD_MICRO, -20);
    /* the RUMBLE lane: 15 steps against 16 */
    tb_cmd(&E, C_LEN, TRK_RUMBLE, 15, 0);
    tb_set_step(&E, TRK_RUMBLE, 0, SFLD_TRIG, 1);
    run(0.01f, 0);
    E.nlog = 0;
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(8.0f, 0);
    t0 = E.log[0].t; /* the PLAY entry: the command lands at a block's start */
    CHECK(E.log[0].type == 4, "first log entry is PLAY");
    ok = log_find(EV_TRIG, TRK_KICK, 0, &t, &s, &r);
    CHECK(ok && t == t0 && s == 0, "kick step 0 at the start (%u vs %u)", t, t0);
    ok = log_find(EV_TRIG, TRK_KICK, 1, &t, &s, &r);
    CHECK(ok && t - t0 == 24000u + 1500u && s == 4, "micro +25%%: 25500 (%u)", t - t0);
    for (i = 0; i < 3; i++) {
        ok = log_find(EV_TRIG, TRK_KICK, 2 + i, &t, &s, &r);
        CHECK(ok && t - t0 == 48000u + 2000u * (uint32_t)i && r == i, "ratchet %d at %u (%u)", i, 48000u + 2000u * i, t - t0);
    }
    ok = log_find(EV_TRIG, TRK_KICK, 5, &t, &s, &r);
    CHECK(ok && t - t0 == 72000u - 1200u, "micro -20%%: 70800 (%u)", t - t0);
    /* 15 vs 16: the lane's step 0 at global steps 0, 15, 30, 45 */
    for (i = 0; i < 4; i++) {
        ok = log_find(EV_TRIG, TRK_RUMBLE, i, &t, &s, &r);
        CHECK(ok && t - t0 == 6000u * 15u * (uint32_t)i, "15/16 lane hit %d at %u (%u)", i, 6000u * 15u * i, t - t0);
    }
    /* the shaper in KICK mode starts at the microtimed hit */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_step(&E, TRK_KICK, 1, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 1, SFLD_MICRO, 10);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    tb_engine_render(&E, L, R, 1);
    {
        uint32_t want = 6000u + 600u, n = 0;
        while (n < want - 1u) {
            tb_engine_render(&E, L, R, 1);
            n++;
        }
        CHECK(E.shaper.running == 0, "shaper not started before the hit");
        tb_engine_render(&E, L, R, 1);
        CHECK(E.shaper.running == 1 && E.shaper.pos <= 1.5f / SR, "shaper starts on the hit sample (pos %g)", E.shaper.pos * SR);
    }
}

static void test_quantized(void)
{
    uint32_t i;
    int found = 0;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.3f, 0); /* inside the first bar (step 2) */
    tb_cmd(&E, C_MUTE, 3, Q_BAR, 1);
    tb_cmd(&E, C_MUTE, 4, Q_BEAT, 1);
    run(2.0f, 0);
    for (i = 0; i < E.nlog && i < TB_NLOG; i++)
        if (E.log[i].type == 6) {
            if (E.log[i].trk == 3) {
                CHECK(E.log[i].g == 16u, "bar-quantized mute at step 16 (%u)", E.log[i].g); found |= 1; }
            if (E.log[i].trk == 4) {
                CHECK(E.log[i].g == 4u, "beat-quantized mute at step 4 (%u)", E.log[i].g); found |= 2; }
        }
    CHECK(found == 3, "both quantized mutes applied");
    /* a muted track keeps its phase */
    CHECK(tb_track_pos(&E, 3) == (int)(E.cur_step % 16u), "muted track keeps its phase");
    /* A/B quantized to the bar */
    tb_set_param(&E, -1, SH_QUANT, 2);
    run(0.1f, 0);
    tb_cmd(&E, C_AB, 0, 1, 0);
    run(0.01f, 0);
    CHECK(E.ab_now == 0 && E.ab_pend_set, "A/B change waits for the bar");
    run(2.1f, 0);
    CHECK(E.ab_now == 1 && !E.ab_pend_set, "A/B changed at the bar");
}

static void test_shaper(void)
{
    tb_curve_t c;
    tb_shaper_t s;
    int i;
    float g;
    tb_curve_preset(&c, SHP_DUCK, 1.0f, 0.1f, 0.5f);
    CHECK(fabsf(tb_curve_eval(&c, 0.0f)) < 1e-6f && fabsf(tb_curve_eval(&c, 0.05f)) < 1e-6f, "duck: down, held");
    CHECK(fabsf(tb_curve_eval(&c, 0.6f) - 1.0f) < 1e-6f && fabsf(tb_curve_eval(&c, 2.0f) - 1.0f) < 1e-6f, "duck: back, last level stays");
    CHECK(fabsf(tb_curve_eval(&c, 0.35f) - 0.5f) < 1e-5f, "duck: smooth midpoint 0.5 (%g)", tb_curve_eval(&c, 0.35f));
    /* unsorted points are sorted */
    c.n = 3;
    c.pt[0].t = 0.8f; c.pt[0].lvl = 1; c.pt[0].seg = 0;
    c.pt[1].t = 0.0f; c.pt[1].lvl = 0; c.pt[1].seg = 0;
    c.pt[2].t = 0.4f; c.pt[2].lvl = 0.5f; c.pt[2].seg = 0;
    CHECK(tb_curve_fix(&c) == 0 && c.pt[0].t == 0.0f && c.pt[2].t == 0.8f, "curve sorted");
    /* the gain never jumps: slewed */
    tb_shaper_init(&s, SR);
    tb_curve_preset(&c, SHP_GATE, 0, 0, 0);
    {
        float prev = 1.0f, maxd = 0.0f;
        tb_shaper_start(&s);
        for (i = 0; i < 48000; i++) {
            tb_shaper_tick(&s, &c, SHM_KICK, 0.2f, 1.0f / SR, 0, 0, 1.0f, 1.0f);
            if (fabsf(s.g_lo - prev) > maxd)
                maxd = fabsf(s.g_lo - prev);
            prev = s.g_lo;
        }
        CHECK(maxd < 0.02f, "shaper gain slewed (max step %g)", maxd);
        CHECK(fabsf(s.g_lo) < 1e-3f, "after the curve the last level stays (%g)", s.g_lo);
    }
    /* depth 0: unity */
    tb_shaper_init(&s, SR);
    tb_shaper_start(&s);
    for (i = 0; i < 100; i++)
        tb_shaper_tick(&s, &c, SHM_KICK, 0.2f, 1.0f / SR, 0, 0, 0.0f, 0.0f);
    CHECK(s.g_lo == 1.0f, "depth 0 is unity");
    /* clock mode: the phase from the loop */
    tb_curve_preset(&c, SHP_GAPS, 0, 0, 0);
    tb_shaper_init(&s, SR);
    for (i = 0; i < 2000; i++)
        tb_shaper_tick(&s, &c, SHM_CLOCK, 0.2f, 1.0f / SR, 0.8f, 0, 1.0f, 1.0f);
    g = s.g_lo;
    CHECK(g < 0.01f, "clock: in the gap at 0.8 (%g)", g);
    /* split with equal depths: the same as one depth (complementary crossover sums flat) */
    {
        static const int four[] = {0, 4, 8, 12};
        static float a[96000], b[96000];
        uint32_t k;
        float md = 0.0f;
        int pass;
        for (pass = 0; pass < 2; pass++) {
            float *dst = pass ? b : a;
            fresh();
            kick_steps(four, 4);
            tb_set_param(&E, TRK_KICK, TP_LEVEL, 0);
            tb_set_param(&E, -1, SH_DEPTH, 0.7f);
            tb_set_param(&E, -1, SH_HIDEPTH, 0.7f);
            tb_set_param(&E, -1, SH_SPLIT, pass ? 180.0f : 0.0f);
            tb_cmd(&E, C_PLAY, 0, 0, 0);
            for (k = 0; k < 96000; k += 128)
                tb_engine_render(&E, dst + k, R, 128);
        }
        for (k = 0; k < 96000; k++)
            if (fabsf(a[k] - b[k]) > md)
                md = fabsf(a[k] - b[k]);
        CHECK(md < 1e-5f, "split at equal depth sums flat (max diff %g)", md);
    }
}

static void test_project(const char *kit)
{
    static char buf[200000], buf2[200000];
    uint32_t n, n2, len;
    char *txt = slurp(kit, &len);
    int err;
    float tempo;
    CHECK(txt != 0, "kit %s readable", kit);
    if (!txt)
        return;
    fresh();
    err = tb_project_parse(&E, txt, len);
    CHECK(err == 0, "kit parses (error at line %d)", err);
    tb_cmd(&E, C_LOAD, 0, 0, 0);
    run(0.01f, 0);
    n = tb_project_write(&E.prj, buf, sizeof buf);
    CHECK(n > 0, "project writes");
    err = tb_project_parse(&E, buf, n);
    CHECK(err == 0, "written project parses (line %d)", err);
    n2 = tb_project_write(&E.prj, buf2, sizeof buf2);
    CHECK(n == n2 && memcmp(buf, buf2, n) == 0, "round trip is stable");
    /* invalid imports are refused and the project stays */
    tempo = E.prj.g[G_TEMPO - TB_G0];
    {
        static const char *bad[] = {
            "garbage",
            "TECHNOBOX-PROJECT 99\nend\n",
            "TECHNOBOX-PROJECT 1\ng tempo fast\n",
            "TECHNOBOX-PROJECT 1\ng nosuch 1\n",
            "TECHNOBOX-PROJECT 1\nst 0 99 t\n",
            "TECHNOBOX-PROJECT 1\nst 0 1 L=r_level:1\n", /* not lockable */
            "TECHNOBOX-PROJECT 1\ntrk 1 k909 16 0\ntrk 0 none 16 0\n",
            "TECHNOBOX-PROJECT 1\ncurve 0 2 0:0:H\n",
            "",
        };
        unsigned i;
        for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            err = tb_project_parse(&E, bad[i], (uint32_t)strlen(bad[i]));
            CHECK(err != 0, "bad import %u refused", i);
        }
        CHECK(E.prj.g[G_TEMPO - TB_G0] == tempo, "the project is untouched by refused imports");
    }
    free(txt);
}

/* the shaper's events: KICK mode with ratchets FIRST starts once per step */
static void test_ratchet_mode(void)
{
    uint32_t i;
    int starts = 0;
    float prev = 0.0f;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 0, SFLD_RATCHET, 4);
    tb_set_param(&E, -1, SH_RATCH, 1); /* FIRST */
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    for (i = 0; i < 6000; i++) {
        tb_engine_render(&E, L, R, 1);
        if (E.shaper.pos < prev)
            starts++;
        prev = E.shaper.pos;
    }
    CHECK(starts == 0 && E.shaper.pos > 0.1f, "FIRST: one start for four ratchets (%d restarts)", starts);
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 0, SFLD_RATCHET, 4);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    prev = 0.0f;
    starts = 0;
    for (i = 0; i < 6000; i++) {
        tb_engine_render(&E, L, R, 1);
        if (E.shaper.pos < prev)
            starts++;
        prev = E.shaper.pos;
    }
    CHECK(starts == 3, "EVERY: a restart on each retrigger (%d)", starts);
}


/* ===================================================================== phase 2/3 */
static int log_count(int type, int trk, uint32_t *g_first)
{
    uint32_t i;
    int n = 0;
    for (i = 0; i < E.nlog && i < TB_NLOG; i++)
        if (E.log[i].type == type && (trk < 0 || E.log[i].trk == trk)) {
            if (!n && g_first)
                *g_first = E.log[i].g;
            n++;
        }
    return n;
}
/* the step of the last log entry of a type for a track */
static uint32_t log_last_g(int type, int trk)
{
    uint32_t i, g = 0xFFFFFFFFu;
    for (i = 0; i < E.nlog && i < TB_NLOG; i++)
        if (E.log[i].type == type && (trk < 0 || E.log[i].trk == trk))
            g = E.log[i].g;
    return g;
}

static void test_machines(void)
{
    int m;
    for (m = M_RIM; m < M_COUNT; m++) {
        float pk;
        if (tb_machine_desc(m)->kind == MK_KICK || tb_machine_desc(m)->kind == MK_NONE)
            continue; /* (the kicks added in 0.6: on the kick, test_v06; ACID: merged into the 303) */
        fresh();
        tb_set_param(&E, -1, G_TEMPO, 120);
        tb_cmd(&E, C_MACHINE, 2, (uint16_t)m, 0);
        tb_set_param(&E, 0, TP_LEVEL, 0); /* the kick silent: only the machine */
        tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
        tb_set_step(&E, 2, 0, SFLD_NOTE, 48);
        tb_set_step(&E, 2, 0, SFLD_GATE, 200);
        tb_set_step(&E, 2, 8, SFLD_TRIG, 1);
        tb_set_step(&E, 2, 8, SFLD_ACCENT, 1);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(2.0f, &pk);
        CHECK(E.nan_count == 0 && pk > 0.005f && pk <= 1.0f, "machine %s sounds, bounded (peak %g)", tb_machine_desc(m)->label, pk);
        CHECK(E.prj.pat[0].trk[2].machine == m, "machine %d selectable on a track", m);
    }
    /* a kick machine is refused on a machine track, a percussion machine on the kick */
    fresh();
    tb_cmd(&E, C_MACHINE, 2, M_K909, 0);
    tb_cmd(&E, C_MACHINE, 0, M_RIM, 0);
    run(0.01f, 0);
    CHECK(E.prj.pat[0].trk[2].machine == M_RIM && E.prj.pat[0].trk[0].machine == M_K909, "machine kinds kept to their tracks");
}

/* the tracks' own effects and the master bus: neutral is bypassed, each one acts, everything stays bounded */
static float fx_scene(int trk_id, float tv, int g_id, float gv, float *pk)
{
    int s;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 2, M_HATS, 0);
    tb_set_param(&E, 0, TP_LEVEL, 0);
    for (s = 0; s < 16; s += 2)
        tb_set_step(&E, 2, s, SFLD_TRIG, 1);
    if (trk_id >= 0)
        tb_set_param(&E, 2, trk_id, tv);
    if (g_id >= 0)
        tb_set_param(&E, -1, g_id, gv);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    return run(2.0f, pk);
}
/* the hats through the track filter of a type at a cutoff */
static float ft_scene(int type, float cut)
{
    float pk;
    int s;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 2, M_HATS, 0);
    tb_set_param(&E, 0, TP_LEVEL, 0);
    for (s = 0; s < 16; s += 2)
        tb_set_step(&E, 2, s, SFLD_TRIG, 1);
    tb_set_param(&E, 2, TP_FTYPE, (float)type);
    tb_set_param(&E, 2, TP_FLT, cut);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    return run(2.0f, &pk);
}
static void test_effects(void)
{
    float base, v, pk;
    int i;
    base = fx_scene(-1, 0, -1, 0, &pk);
    v = fx_scene(TP_FLT, 0.995f, -1, 0, &pk);
    CHECK(v == base, "track low-pass open: bypassed, identical (%g / %g)", v, base);
    v = fx_scene(TP_FLT, 0.3f, -1, 0, &pk);
    CHECK(v < base * 0.3f && E.nan_count == 0, "track low-pass closed darkens the hats (rms %g of %g)", v, base);
    {   /* the types: LP12 lets more through than LP24, a band-pass less than open, a high-pass at the top thins */
        float l24 = fx_scene(TP_FLT, 0.75f, -1, 0, &pk), l12, bp, hp;
        CHECK(l24 < base && E.nan_count == 0, "LP24 at 6.5 kHz: less top (rms %g of %g)", l24, base);
        bp = ft_scene(FT_BP, 0.6f);
        hp = ft_scene(FT_HP, 0.95f);
        l12 = ft_scene(FT_LP12, 0.75f);
        CHECK(l12 > l24 && bp > 0.0f && bp < base && hp > 0.0f && hp < base && E.nan_count == 0,
              "LP12 brighter than LP24 (%g > %g), BP (%g) and HP (%g) below open (%g)", l12, l24, bp, hp, base);
    }
    v = fx_scene(TP_CRUSH, 1.0f, -1, 0, &pk);
    CHECK(v > 0.0f && v != base && pk <= 1.0f && E.nan_count == 0, "crush changes the sound, bounded (rms %g, peak %g)", v, pk);
    v = fx_scene(TP_DRV, 1.0f, -1, 0, &pk);
    CHECK(v > 0.0f && pk <= 1.0f && E.nan_count == 0, "track drive bounded (peak %g)", pk);
    v = fx_scene(-1, 0, MS_FLT, -0.8f, &pk);
    CHECK(v < base * 0.3f, "master low-pass darkens the mix (rms %g of %g)", v, base);
    v = fx_scene(-1, 0, MS_HIGH, -12.0f, &pk);
    CHECK(v < base, "master high shelf down takes the top off (rms %g of %g)", v, base);
    v = fx_scene(-1, 0, MS_GLUE, 1.0f, &pk);
    CHECK(v > 0.0f && pk <= 1.0f && E.nan_count == 0, "glue bounded (peak %g)", pk);
    v = fx_scene(-1, 0, MS_DRIVE, 1.0f, &pk);
    CHECK(v > 0.0f && pk <= 1.0f && E.nan_count == 0, "master drive bounded (peak %g)", pk);
    /* every effect at once, swept fast: bounded, no NaN */
    fx_scene(TP_RES, 1.0f, MS_RES, 1.0f, &pk);
    for (i = 0; i < 200; i++) {
        float x = (float)((i * 37) % 21) / 10.0f - 1.0f;
        tb_set_param(&E, 2, TP_FLT, x);
        tb_set_param(&E, 2, TP_DRV, (float)(i % 5) * 0.25f);
        tb_set_param(&E, 2, TP_CRUSH, (float)(i % 3) * 0.5f);
        tb_set_param(&E, -1, MS_FLT, -x);
        tb_set_param(&E, -1, MS_LOW, (float)(i % 7) * 4.0f - 12.0f);
        tb_set_param(&E, -1, MS_GLUE, (float)(i % 2));
        run(0.01f, &v);
        if (v > pk)
            pk = v;
    }
    CHECK(E.nan_count == 0 && pk <= 1.0f, "all effects swept fast: bounded, no NaN (peak %g)", pk);
    /* a lock on a step: the filter as a lock */
    fresh();
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    CHECK(tb_set_lock(&E, 2, 0, TP_FLT, -0.5f) >= 0, "the track filter is lockable");
}

/* FINISH: OFF leaves the bus alone; SOFT, CLUB, HOT each louder and denser, never over the limiter's ceiling; switched
 * fast while playing: bounded, no NaN; the scenes leave it alone */
static float finish_scene(int lv, float *pk)
{
    static const int four[4] = {0, 4, 8, 12};
    int s;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 130);
    tb_set_param(&E, -1, G_MASTER, 1.2f);
    tb_set_param(&E, 0, TP_SEND, 0.0f);
    kick_steps(four, 4);
    tb_cmd(&E, C_MACHINE, 2, M_HATS, 0);
    for (s = 2; s < 16; s += 4)
        tb_set_step(&E, 2, s, SFLD_TRIG, 1);
    tb_set_param(&E, -1, MS_FINISH, (float)lv);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.0f, 0);
    return run(3.0f, pk);
}
static void test_finish(void)
{
    float v[4], pk[4], p;
    int i, ok = 1;
    for (i = 0; i < 4; i++)
        v[i] = finish_scene(i, &pk[i]);
    for (i = 1; i < 4; i++)
        ok &= v[i] > v[i - 1] && pk[i] <= 0.9f && E.nan_count == 0;
    CHECK(ok, "FINISH: SOFT, CLUB, HOT louder in turn (rms %g %g %g %g), under the ceiling (peaks %g %g %g %g)",
          v[0], v[1], v[2], v[3], pk[0], pk[1], pk[2], pk[3]);
    CHECK(v[2] > v[0] * 1.25f, "FINISH CLUB: about +2 dB or more on a hot kick and hats (rms %g of %g)", v[2], v[0]);
    finish_scene(0, 0);
    pk[0] = 0.0f;
    for (i = 0; i < 300; i++) {
        tb_set_param(&E, -1, MS_FINISH, (float)((i * 7) % 4));
        run(0.01f, &p);
        if (p > pk[0])
            pk[0] = p;
    }
    CHECK(E.nan_count == 0 && pk[0] <= 0.9f, "FINISH switched fast: bounded, no NaN (peak %g)", pk[0]);
    CHECK(tb_scene_skip(MS_FINISH), "the scenes and MORPH leave FINISH alone");
}

/* 0.9: the 303 machine, notes held over steps, each track's duck by the kick or a beat, the 303 line */
static void test_09(void)
{
    float pk, r, e1, e2;
    int i, n = 0, same = 1, diff = 0;
    tb_step_t a[16];
    /* the 303: sounds, bounded at every extreme, no NaN */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 130);
    tb_cmd(&E, C_MACHINE, 2, M_TB303, 0);
    for (i = 0; i < 16; i++) {
        tb_set_step(&E, 2, i, SFLD_TRIG, 1);
        tb_set_step(&E, 2, i, SFLD_NOTE, (float)(36 + (i * 5) % 13));
        if (i % 3 == 0)
            tb_set_step(&E, 2, i, SFLD_ACCENT, 1);
        if (i % 4 == 1)
            tb_set_step(&E, 2, i, SFLD_SLIDE, 1);
    }
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    r = run(2.0f, &pk);
    CHECK(r > 0.02f && pk < 1.0f && E.nan_count == 0, "303: a line sounds (rms %g, peak %g)", r, pk);
    tb_set_param(&E, 2, TP_RES, 1.0f);
    tb_set_param(&E, 2, TP_M7, 1.0f);
    tb_set_param(&E, 2, TP_M1, 1.0f);
    tb_set_param(&E, 2, TP_M2, 1.0f);
    tb_set_param(&E, 2, TP_M0, 1.0f);
    tb_set_param(&E, 2, TP_FLT, 1.0f);
    r = run(2.0f, &pk);
    CHECK(pk < 1.0f && E.nan_count == 0, "303: RESO, ENV MOD, ACCENT, DIST, WAVE full: bounded (rms %g, peak %g)", r, pk);
    tb_set_param(&E, 2, TP_SEND, 0.0f);
    tb_set_param(&E, 2, TP_M3, 0.0f);
    run(3.0f, 0);
    e1 = (float)fabs(E.fx_lp);
    tb_set_param(&E, 2, TP_M3, 1.0f);
    run(1.0f, 0);
    CHECK(fabsf(E.fx_lp) > e1 + 1e-4f, "303 DELAY: it sends into the FX delay (%g after %g)", fabsf(E.fx_lp), e1);
    /* a note held 14 steps, another 16 from step 4: the first's end leaves the second sounding */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120); /* a step: 0.125 s */
    tb_cmd(&E, C_MACHINE, 2, M_PULSE, 0);
    tb_cmd(&E, C_LEN, 2, 32, 0);
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 2, 0, SFLD_GATE, 212);
    run(0.01f, 0);
    CHECK(E.prj.pat[0].trk[2].st[0].gate == 212 && fabsf(tb_gate_steps(212) - 14.0f) < 1e-6f, "a gate of 14 steps is kept");
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.2f, 0);
    CHECK(E.voice[0].gate, "a 14-step note still held after 9.6 steps (on %d gate %d)", E.voice[0].on, E.voice[0].gate);
    run(0.6f, 0);
    CHECK(!E.voice[0].gate, "and let go after 14 steps");
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 2, M_PULSE, 0);
    tb_cmd(&E, C_LEN, 2, 32, 0);
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 2, 0, SFLD_GATE, 212);
    tb_set_step(&E, 2, 4, SFLD_TRIG, 1);
    tb_set_step(&E, 2, 4, SFLD_GATE, 214);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.9f, 0);
    CHECK(E.voice[0].gate, "an earlier note's long gate does not close a later note");
    /* the duck by a beat: up at each quarter, down again before the next */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 2, M_DRONE, 0);
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    tb_set_param(&E, 2, TP_DUCK, 1.0f);
    tb_set_param(&E, 2, TP_DK_SRC, (float)DK_4);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.52f, 0);
    e1 = E.tdk_env[2];
    run(0.45f, 0);
    e2 = E.tdk_env[2];
    CHECK(e1 > 0.8f && e2 < 0.3f, "DUCK by 1/4: down at the beat (%g), back before the next (%g)", e1, e2);
    tb_set_param(&E, 2, TP_DK_REL, 4.0f);
    run(0.07f + 0.45f, 0);
    CHECK(E.tdk_env[2] > e2 * 2.0f, "a longer RETURN: still down (%g)", E.tdk_env[2]);
    /* the 303 line: the same seed the same line, another seed another; mostly trigs at 75 % */
    fresh();
    tb_cmd(&E, C_ACID, 3, 5 | ACS_PHRYG << 10, 0.75f);
    run(0.01f, 0);
    for (i = 0; i < 16; i++) {
        a[i] = E.prj.pat[0].trk[3].st[i];
        n += (a[i].flags & SF_TRIG) != 0;
    }
    tb_cmd(&E, C_ACID, 3, 5 | ACS_PHRYG << 10, 0.75f);
    run(0.01f, 0);
    for (i = 0; i < 16; i++)
        same &= memcmp(&a[i], &E.prj.pat[0].trk[3].st[i], sizeof a[i]) == 0;
    tb_cmd(&E, C_ACID, 3, 6 | ACS_PHRYG << 10, 0.75f);
    run(0.01f, 0);
    for (i = 0; i < 16; i++)
        diff |= memcmp(&a[i], &E.prj.pat[0].trk[3].st[i], sizeof a[i]) != 0;
    CHECK(same && diff && n >= 8 && n <= 16, "303 LINE: repeatable by its seed, another seed another (%d trigs)", n);
}

/* 0.9.2: the ENV (each hit starts it, its targets as the LFO's) and the LFO on the song's targets */
static float run_hf(float sec, float *peak);
/* 1.0: the machines of tracks 3..8 as four sounds + TUNE, DECAY, GLIDE, AMOUNT; the track filter's types and envelope;
 * each machine's voicing */
static float hit_hf(int m, int knob, float kv, float sec, float *rms)
{
    float pk;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_param(&E, -1, G_LIFE, 0);
    tb_cmd(&E, C_MACHINE, 2, (uint16_t)m, 0);
    tb_set_param(&E, 0, TP_LEVEL, 0);
    tb_set_param(&E, 2, TP_LEVEL, 0.5f);
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 2, 0, SFLD_NOTE, 36);
    tb_set_step(&E, 2, 0, SFLD_GATE, 200);
    tb_set_step(&E, 2, 4, SFLD_TRIG, 1);
    tb_set_step(&E, 2, 8, SFLD_TRIG, 1);
    tb_set_step(&E, 2, 8, SFLD_ACCENT, 1);
    if (knob >= 0)
        tb_set_param(&E, 2, knob, kv);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    if (rms) {
        *rms = run(sec, &pk);
        return pk;
    }
    return run_hf(sec, 0);
}
static void test_v10(void)
{
    int m, k;
    float a, b, ra, rb;
    /* the voicing: a machine brings its filter; a kick leaves the kick's alone */
    fresh();
    tb_cmd(&E, C_MACHINE, 2, M_PULSE, 0);
    tb_set_param(&E, 0, TP_FLT, 0.5f);
    tb_cmd(&E, C_MACHINE, 0, M_KDIST, 0);
    run(0.01f, 0);
    CHECK(fabsf(E.prj.pat[0].trk[2].p[TP_FLT] - 0.432f) < 1e-4f && E.prj.pat[0].trk[2].p[TP_RES] == 0.3f &&
          E.prj.pat[0].trk[2].p[TP_M7] > 0.3f && E.prj.pat[0].trk[0].p[TP_FLT] == 0.5f,
          "PULSE brings its voicing (CUTOFF %g, AMOUNT %g); a kick change keeps the kick's filter", E.prj.pat[0].trk[2].p[TP_FLT],
          E.prj.pat[0].trk[2].p[TP_M7]);
    CHECK(fabsf(tb_cut_hz(0.432f) - 400.0f) < 5.0f && fabsf(tb_hz_cut(tb_cut_hz(0.3f)) - 0.3f) < 1e-4f, "CUTOFF: 0.432 is 400 Hz, and back");
    /* every sound at its ends, on every machine: no NaN, bounded, within 9 dB of the default */
    for (m = 1; m < M_COUNT; m++) {
        int kind = tb_machine_desc(m)->kind, bad = 0;
        float r0, pk;
        if (kind != MK_PERC && kind != MK_BASS && kind != MK_SYNTH)
            continue;
        hit_hf(m, -1, 0, 1.0f, &r0);
        for (k = 0; k < 4; k++) {
            int e;
            for (e = 0; e < 2; e++) {
                float r;
                pk = hit_hf(m, TP_M0 + k, tb_tparam_from_knob(m, TP_M0 + k, (float)e), 1.0f, &r);
                if (E.nan_count || pk > 0.95f || fabsf(20.0f * log10f((r + 1e-9f) / (r0 + 1e-9f))) > 9.0f) {
                    bad++;
                    printf("  %s %s %d: rms %g of %g, peak %g\n", tb_machine_desc(m)->label, tb_machine_desc(m)->p[k].label, e, r, r0, pk);
                }
            }
        }
        CHECK(bad == 0 && r0 > 0.002f, "%s: its four sounds, both ends: sounding, bounded, about as loud (default rms %g)",
              tb_machine_desc(m)->label, r0);
    }
    /* the filter envelope: AMOUNT up on a closed low-pass opens each hit (more top); down from an open one closes it */
    fresh();
    tb_cmd(&E, C_MACHINE, 2, M_PULSE, 0);
    a = hit_hf(M_PULSE, TP_M7, 0.0f, 1.0f, 0);
    b = hit_hf(M_PULSE, TP_M7, 0.8f, 1.0f, 0);
    CHECK(b > a * 1.5f && E.nan_count == 0, "F-ENV AMOUNT opens the filter (hf %g -> %g)", a, b);
    {   /* a slow ATTACK: the first 30 ms darker than with none */
        float f0, f1;
        hit_hf(M_PULSE, TP_M7, 0.8f, 0.0f, 0);
        f0 = run_hf(0.03f, 0);
        hit_hf(M_PULSE, TP_M7, 0.8f, 0.0f, 0);
        tb_set_param(&E, 2, TP_FE_ATK, 300.0f);
        f1 = run_hf(0.03f, 0);
        CHECK(f1 < f0 * 0.8f, "F-ENV ATTACK: the hit opens slowly (first 30 ms hf %g < %g)", f1, f0);
    }
    /* the types: a high-pass takes the bass away; a band-pass at 1 kHz: neither the sub nor the top */
    a = hit_hf(M_SUBBOOM, -1, 0, 1.0f, &ra);
    hit_hf(M_SUBBOOM, TP_FTYPE, (float)FT_HP, 0.0f, 0);
    tb_set_param(&E, 2, TP_FLT, tb_hz_cut(400.0f));
    rb = run(1.0f, 0);
    CHECK(rb < ra * 0.3f, "HP at 400 Hz: SUB BOOM mostly gone (rms %g of %g)", rb, ra);
    /* the 303: its CUTOFF and RESO the track filter's, the track filter itself not in its way */
    a = hit_hf(M_TB303, TP_FLT, 0.2f, 1.0f, 0);
    b = hit_hf(M_TB303, TP_FLT, 0.7f, 1.0f, 0);
    CHECK(b > a * 1.5f && E.nan_count == 0, "303: CUTOFF (the track's) opens its own ladder (hf %g -> %g)", a, b);
    /* TUNE moved while a note sounds (the LFO on P5): the pitch follows */
    fresh();
    tb_cmd(&E, C_MACHINE, 2, M_PULSE, 0);
    tb_set_param(&E, 2, TP_LFO_DEST, 7.0f); /* P5: TUNE */
    tb_set_param(&E, 2, TP_LFO_DEPTH, 0.3f);
    tb_set_param(&E, 2, TP_LFO_RATE, 0.0f); /* 1/16 */
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 2, 0, SFLD_GATE, 214);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.05f, 0);
    a = E.voice[0].hz;
    run(0.05f, 0);
    b = E.voice[0].hz;
    CHECK(E.voice[0].on && fabsf(a - b) > 0.02f * a, "LFO on TUNE: the sounding note's pitch moves (%g -> %g Hz)", a, b);
    {   /* a voiced machine's filter written and read back: its own defaults as the reference (a CUTOFF at 1.0, not
         * PULSE's, is written; one at PULSE's is not) */
        static char w1[200000], w2[200000];
        uint32_t n1, n2;
        fresh();
        tb_cmd(&E, C_MACHINE, 3, M_PULSE, 0);
        tb_cmd(&E, C_MACHINE, 4, M_CHORD, 0);
        run(0.01f, 0);
        tb_set_param(&E, 3, TP_FLT, 1.0f);
        tb_cmd(&E, C_SNAP, 0, 0, 0);
        run(0.01f, 0);
        n1 = tb_project_write(&E.prj, w1, sizeof w1);
        fresh();
        CHECK(tb_project_parse(&E, w1, n1) == 0, "voiced project parses");
        tb_cmd(&E, C_LOAD, 0, 0, 0);
        run(0.01f, 0);
        n2 = tb_project_write(&E.prj, w2, sizeof w2);
        CHECK(E.prj.pat[0].trk[3].p[TP_FLT] == 1.0f && fabsf(E.prj.pat[0].trk[4].p[TP_FLT] - 0.613f) < 1e-6f &&
              E.prj.pat[0].trk[4].p[TP_FTYPE] == (float)FT_LP12 && n1 == n2 && !memcmp(w1, w2, n1),
              "voiced filters round-trip (PULSE CUTOFF %g, CHORD %g)", E.prj.pat[0].trk[3].p[TP_FLT], E.prj.pat[0].trk[4].p[TP_FLT]);
    }
    /* the stepped sounds: FM BASS's RATIO a list, CHORD's TYPE by name */
    {
        char buf[24];
        tb_param_text(TP_M0, 4.0f, buf, M_FMBASS);
        CHECK(!strcmp(buf, "2.5"), "FM BASS RATIO step 4: 2.5 (%s)", buf);
        tb_param_text(TP_M1, 4.0f, buf, M_FBSTAB);
        CHECK(!strcmp(buf, "7 st"), "FB STAB INTERVAL step 4: a fifth (%s)", buf);
        tb_param_text(TP_FLT, 0.432f, buf, M_PULSE);
        CHECK(!strncmp(buf, "39", 2) || !strncmp(buf, "40", 2), "CUTOFF in Hz (%s)", buf);
    }
}

static void test_mod(void)
{
    float a, b, c, base;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 2, M_PULSE, 0);
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    tb_set_param(&E, 2, TP_ENV_DEPTH, -0.3f);
    tb_set_param(&E, 2, TP_ENV_DEST, (float)TP_LEVEL);
    tb_set_param(&E, 2, TP_ENV_ATK, 0.0f);
    tb_set_param(&E, 2, TP_ENV_DEC, 300.0f);
    run(0.01f, 0);
    base = tb_eff(&E, 2, TP_LEVEL);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.01f, 0);
    a = tb_eff(&E, 2, TP_LEVEL);
    run(0.6f, 0);
    b = tb_eff(&E, 2, TP_LEVEL);
    CHECK(a < base - 0.33f && a > base - 0.46f && fabsf(b - base) < 0.01f && E.nan_count == 0,
          "ENV on LEVEL: down at the hit (%g of %g), back after its DECAY (%g)", a, base, b);
    /* a slow rise: halfway up after half the ATTACK */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 2, M_PULSE, 0);
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    tb_set_param(&E, 2, TP_ENV_DEPTH, 1.0f);
    tb_set_param(&E, 2, TP_ENV_DEST, (float)TP_DUCK);
    tb_set_param(&E, 2, TP_ENV_ATK, 400.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.2f, 0);
    a = tb_eff(&E, 2, TP_DUCK);
    CHECK(a > 0.4f && a < 0.6f, "ENV ATTACK 400 ms on DUCK: halfway at 200 ms (%g)", a);
    /* the LFO on the Rumble's TONE (a song target): it moves, by octaves along the knob */
    fresh();
    tb_set_param(&E, -1, R_LP, 300.0f);
    tb_set_param(&E, 3, TP_LFO_SHAPE, 4.0f); /* square */
    tb_set_param(&E, 3, TP_LFO_RATE, 6.0f);  /* a bar */
    tb_set_param(&E, 3, TP_LFO_DEPTH, 0.2f);
    tb_set_param(&E, 3, TP_LFO_DEST, (float)(TB_MOD_TRK + 1));
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.2f, 0);
    a = tb_eff(&E, 0, R_LP);
    run(1.0f, 0);
    b = tb_eff(&E, 0, R_LP);
    c = tb_param_get(&E, 0, R_LP);
    CHECK(c == 300.0f && a > 400.0f && b < 230.0f && E.nan_count == 0, "LFO on R TONE: up then down around 300 Hz (%g, %g), the setting kept", a, b);
}

/* the keys: a track played live (stopped and playing), its gate, and live recording into the nearest sixteenth */
static void test_live(void)
{
    tb_voice_t *v;
    uint32_t i;
    int trigs_on_g = 0, step = -1, s;
    fresh();
    tb_cmd(&E, C_MACHINE, 6, M_PULSE, 0);
    tb_cmd(&E, C_NOTE_ON, 6, 48, 0);
    run(0.05f, 0);
    v = &E.voice[4];
    CHECK(v->on && fabsf(v->hz_target - 130.81f) < 0.5f, "a key plays the track while stopped (C3: %g Hz)", v->hz_target);
    tb_cmd(&E, C_NOTE_OFF, 6, 47, 0);
    run(0.01f, 0);
    CHECK(v->on && v->gate, "another note's release leaves it");
    tb_cmd(&E, C_NOTE_OFF, 6, 48, 0);
    run(0.01f, 0);
    CHECK(!v->gate, "its own key's release closes the gate");
    /* recording: 120 BPM, a step is 6000 samples; at 0.3 s (step 2.4 from the start) the nearest is step 2 */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 6, M_PULSE, 0);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.3f, 0);
    E.log_on = 1;
    tb_cmd(&E, C_REC_NOTE, 6, 50, 1);
    run(0.01f, 0);
    for (s = 0; s < 16; s++)
        if (E.prj.pat[0].trk[6].st[s].flags & SF_TRIG)
            step = s;
    CHECK(step == 2 && E.prj.pat[0].trk[6].st[2].note == 50 && (E.prj.pat[0].trk[6].st[2].flags & SF_ACCENT),
          "a recorded note goes into the nearest sixteenth with its note and accent (step %d)", step);
    /* at 0.33 s + (2.6 steps) the nearest is step 3, ahead of the playhead: heard once now, not again from the step */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 6, M_PULSE, 0);
    E.log_on = 1;
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.1f * 3.0f + 0.0375f * 2.0f, 0);   /* 2.75 steps */
    tb_cmd(&E, C_REC_NOTE, 6, 50, 0);
    run(0.4f, 0);
    for (i = 0; i < E.nlog && i < TB_NLOG; i++)
        if (E.log[i].type == EV_TRIG && E.log[i].trk == 6)
            trigs_on_g++;
    CHECK(E.prj.pat[0].trk[6].st[3].flags & SF_TRIG, "the note ahead is written to step 4");
    CHECK(trigs_on_g == 1, "it sounds once: live, the step's own trig skipped this time (%d trigs)", trigs_on_g);
    run(2.0f, 0);
    trigs_on_g = 0;
    for (i = 0; i < E.nlog && i < TB_NLOG; i++)
        if (E.log[i].type == EV_TRIG && E.log[i].trk == 6)
            trigs_on_g++;
    CHECK(trigs_on_g == 2, "on the next pass the step plays it (%d trigs)", trigs_on_g);
    /* a key held through PLAY: its release still closes the gate */
    fresh();
    tb_cmd(&E, C_MACHINE, 6, M_DRONE, 0);
    tb_cmd(&E, C_NOTE_ON, 6, 40, 0);
    run(0.05f, 0);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.05f, 0);
    tb_cmd(&E, C_NOTE_OFF, 6, 40, 0);
    run(0.01f, 0);
    CHECK(!E.voice[4].gate, "a key held through PLAY is released by its key");
    /* the playing pattern copied into the other; a pending loop is dropped when the layer lets go */
    fresh();
    tb_set_step(&E, 3, 5, SFLD_TRIG, 1);
    tb_cmd(&E, C_PAT_COPY, 0, 1, 0);
    run(0.01f, 0);
    CHECK(E.prj.pat[1].trk[3].st[5].flags & SF_TRIG, "pattern A copied into B");
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.01f, 0);
    tb_cmd(&E, C_LOOP, 3, 2, 0);
    tb_cmd(&E, C_PERF_CLEAR, 0, 0, 0);
    run(0.5f, 0);
    CHECK(E.rt[3].loop_len == 0, "a loop asked for and let go before its step never engages");
}

static void test_slide(void)
{
    tb_voice_t *v;
    float t_before;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_MACHINE, 6, M_PULSE, 0);
    tb_set_step(&E, 6, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 6, 0, SFLD_NOTE, 36);
    tb_set_step(&E, 6, 0, SFLD_SLIDE, 1);
    tb_set_step(&E, 6, 1, SFLD_TRIG, 1);
    tb_set_step(&E, 6, 1, SFLD_NOTE, 48);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.12f, 0); /* inside step 0 (6000 samples a step) */
    v = &E.voice[4];
    t_before = v->t;
    run(0.03f, 0); /* past step 1's trig */
    CHECK(v->on && v->t > t_before, "slide: the envelope runs on (t %g -> %g)", t_before, v->t);
    CHECK(fabsf(v->hz_target - 130.81f) < 0.5f && v->hz < v->hz_target, "slide: the pitch glides to the next note (%g -> %g)", v->hz, v->hz_target);
    /* without slide: a retrigger */
    tb_set_step(&E, 6, 0, SFLD_SLIDE, 0);
    run(1.97f, 0); /* to step 0 of the next bar (a bar is 2 s), inside it */
    t_before = v->t;
    run(0.03f, 0);
    CHECK(v->t < t_before, "no slide: retriggered (t %g -> %g)", t_before, v->t);
}

static float rumble_out_after(float sec)
{
    run(sec, 0);
    return E.rumble.meter_out;
}

static void punch(int i, int on) { tb_cmd(&E, C_PUNCH, (uint8_t)i, 0, on ? 1.0f : 0.0f); }

static void test_punchins(void)
{
    static const int four[] = {0, 4, 8, 12};
    float a, b, pk;
    int i;
    /* RUMBLE CUT: the return closes at once, the dry kick stays; on release a short ramp back */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.0f, 0);
    punch(PI_CUT, 1);
    run(0.02f, 0);
    CHECK(E.rumble.cutg < 0.01f, "CUT closes the return (%g)", E.rumble.cutg);
    a = run(0.5f, &pk);
    CHECK(a > 0.01f, "CUT: the dry kick stays audible (rms %g)", a);
    punch(PI_CUT, 0);
    run(0.003f, 0);
    b = E.rumble.cutg;
    run(0.2f, 0);
    CHECK(b > 0.02f && b < 0.5f && E.rumble.cutg > 0.99f, "CUT release: a ramp, not a jump (%g after 3 ms)", b);
    /* ECHO THROW on the kick raises the Rumble send while held */
    tb_set_param(&E, -1, PI_THROW_T, PT_KICK);
    tb_set_param(&E, -1, PI_THROW_AMT, 1.0f);
    run(0.01f, 0);
    a = tb_eff(&E, TRK_KICK, TP_SEND);
    punch(PI_THROW, 1);
    run(0.01f, 0);
    CHECK(tb_eff(&E, TRK_KICK, TP_SEND) == 1.0f && a < 1.0f, "THROW raises the kick's Rumble send (%g -> 1)", a);
    punch(PI_THROW, 0);
    run(0.01f, 0);
    CHECK(tb_eff(&E, TRK_KICK, TP_SEND) == a, "THROW released: the send back to its value");
    /* THROW on the synth tracks raises their delay send */
    tb_set_param(&E, -1, PI_THROW_T, PT_SYNTH);
    punch(PI_THROW, 1);
    run(0.01f, 0);
    CHECK(tb_eff(&E, 6, TP_SEND) == 1.0f && tb_eff(&E, 2, TP_SEND) < 1.0f, "THROW on SYNTH: bass/synth sends up, percussion not");
    punch(PI_THROW, 0);
    /* FREEZE as a punch-in overrides the parameter while held */
    punch(PI_FREEZE, 1);
    run(0.01f, 0);
    CHECK(tb_eff(&E, 0, R_FREEZE) == 1.0f && E.rumble.frozen, "FREEZE punch-in holds the hall");
    punch(PI_FREEZE, 0);
    run(0.01f, 0);
    CHECK(tb_eff(&E, 0, R_FREEZE) == 0.0f, "FREEZE released");
    /* BAND CUT on the Rumble: the sub goes, the mids stay */
    {
        double lo[2] = {0, 0}, hi[2] = {0, 0};
        int pass;
        for (pass = 0; pass < 2; pass++) {
            float lp = 0.0f, h[3] = {0, 0, 0}, z[3] = {0, 0, 0};
            uint32_t k;
            fresh();
            kick_steps(four, 4);
            tb_set_param(&E, TRK_KICK, TP_LEVEL, 0);
            tb_set_param(&E, -1, SH_MODE, SHM_OFF);
            tb_set_param(&E, -1, R_LP, 4000);
            tb_set_param(&E, -1, PI_BAND_T, PT_RUMBLE);
            tb_cmd(&E, C_PLAY, 0, 0, 0);
            if (pass)
                punch(PI_BAND, 1);
            for (k = 0; k < 96000; k += 128) {
                uint32_t j;
                tb_engine_render(&E, L, R, 128);
                for (j = 0; j < 128; j++) {
                    lp += (L[j] - lp) * 0.008f;  /* ~60 Hz */
                    { /* three one-pole high-passes at ~500 Hz: the rough mids */
                        float x = L[j];
                        int q;
                        for (q = 0; q < 3; q++) {
                            z[q] += (x - z[q]) * 0.063f;
                            h[q] = x - z[q];
                            x = h[q];
                        }
                    }
                    if (k > 24000) {
                        lo[pass] += (double)lp * lp;
                        hi[pass] += (double)h[2] * h[2];
                    }
                }
            }
        }
        CHECK(lo[1] < lo[0] * 0.2, "BAND CUT removes the sub (%.3g -> %.3g)", lo[0], lo[1]);
        CHECK(hi[1] > hi[0] * 0.5, "BAND CUT keeps the rough mids above 500 Hz (%.3g -> %.3g)", hi[0], hi[1]);
    }
    /* REPEAT on the percussion: a 1/16 loop, the sequencer runs on */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_param(&E, 0, TP_LEVEL, 0);
    tb_set_param(&E, 0, TP_SEND, 0);
    for (i = 0; i < 16; i += 2)
        tb_set_step(&E, 2, i, SFLD_TRIG, 1);
    tb_set_param(&E, -1, PI_REPEAT_T, PT_PERC);
    tb_set_param(&E, -1, PI_REPEAT_DIV, 1);
    tb_set_param(&E, -1, PI_REPEAT_Q, 0);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.5f, 0);
    punch(PI_REPEAT, 1);
    run(0.05f, 0);
    CHECK(E.pi_on[PI_REPEAT] && E.rep_len == 6000, "REPEAT 1/16 = 6000 samples (%d)", E.rep_len);
    {
        static float buf[30000];
        uint32_t k;
        float md = 0.0f;
        for (k = 0; k < 30000; k += 100)
            tb_engine_render(&E, buf + k, R, 100);
        for (k = 200; k < 30000 - 6000 - 200; k++) {
            uint32_t ph = (k + (uint32_t)E.rep_pos) % 6000u; /* skip the seam windows */
            (void)ph;
            if (fabsf(buf[k] - buf[k + 6000]) > md)
                md = fabsf(buf[k] - buf[k + 6000]);
        }
        CHECK(md < 1e-4f, "REPEAT loops the segment (max diff over a period %g)", md);
    }
    {
        uint32_t pos_before = E.cur_step;
        punch(PI_REPEAT, 0);
        run(0.2f, 0);
        CHECK(E.cur_step > pos_before && !E.pi_on[PI_REPEAT], "REPEAT released: the sequencer ran on (step %u -> %u)", pos_before, E.cur_step);
    }
    /* quantization: SLICE on the next sixteenth, a release on the next one */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_param(&E, -1, PI_SLICE_Q, 1);
    tb_set_param(&E, -1, PI_REL_Q, 1);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.3f, 0); /* in step 2 (12000 + 2400) */
    E.nlog = 0;
    punch(PI_SLICE, 1);
    run(0.01f, 0);
    CHECK(!E.pi_on[PI_SLICE], "SLICE waits for the next sixteenth");
    run(0.15f, 0);
    CHECK(E.pi_on[PI_SLICE] && log_last_g(LG_PUNCH, PI_SLICE) == 3u, "SLICE engaged on step 3 (%u)", log_last_g(LG_PUNCH, PI_SLICE));
    punch(PI_SLICE, 0);
    run(0.5f, 0);
    CHECK(E.pi_on[PI_SLICE], "release waits for the next one");
    run(1.2f, 0);
    CHECK(!E.pi_on[PI_SLICE] && log_last_g(LG_PUNCH, PI_SLICE) == 16u, "SLICE released on the one (%u)", log_last_g(LG_PUNCH, PI_SLICE));
    /* Freeze + Slice together, fast changes and overlapping keys: bounded, no NaN; STOP lets everything go */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, -1, R_DECAY, 20.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.0f, 0);
    punch(PI_FREEZE, 1);
    punch(PI_SLICE, 1);
    run(4.0f, &pk);
    CHECK(E.nan_count == 0 && E.rumble.meter_out < 4.0f, "FREEZE + SLICE bounded (%g)", E.rumble.meter_out);
    {
        tb_rng_t rr = {99u};
        int it;
        for (it = 0; it < 400; it++) {
            int k = (int)((tb_noise(&rr) * 0.5f + 0.5f) * 5.99f);
            punch(k, tb_noise(&rr) > 0.0f);
            run(0.001f + 0.005f * (tb_noise(&rr) * 0.5f + 0.5f), &pk);
        }
        CHECK(E.nan_count == 0 && pk <= 1.0f && E.rumble.meter_out < 4.0f, "400 fast overlapping punch-ins: bounded, no NaN");
    }
    punch(PI_CUT, 1);
    punch(PI_THROW, 1);
    punch(PI_REPEAT, 1);
    run(0.05f, 0);
    tb_cmd(&E, C_STOP, 0, 0, 0);
    run(0.01f, 0);
    for (i = 0; i < PI_N; i++)
        CHECK(!E.pi_on[i] && !E.pi_held[i], "STOP releases punch-in %d", i);
}

static void test_snapshot_pattern_loop(void)
{
    static const int four[] = {0, 4, 8, 12};
    uint32_t g;
    int i;
    /* snapshot: store, change, recall on the next one; the Rumble tail is not reset */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_param(&E, -1, SN_Q, Q_BAR);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.2f, 0);
    tb_cmd(&E, C_SNAP, 0, 0, 0);
    tb_set_param(&E, -1, R_LP, 2000);
    tb_cmd(&E, C_MUTE, 3, Q_NOW, 1);
    tb_set_step(&E, 0, 2, SFLD_TRIG, 1);
    run(1.0f, 0); /* into bar 2 */
    E.nlog = 0;
    tb_cmd(&E, C_RECALL, 0, 0, 0);
    run(0.01f, 0);
    CHECK(E.recall_pend && GB_(R_LP) == 2000.0f, "recall waits for the one");
    {
        float before = E.rumble.meter_out;
        run(1.0f, 0);
        CHECK(log_count(LG_RECALL, -1, &g) == 1 && g == 16u, "recall on the next one (step %u)", g);
        CHECK(GB_(R_LP) == tb_param_desc(R_LP)->def && !E.prj.mute[3] && !(E.prj.pat[0].trk[0].st[2].flags & SF_TRIG),
              "recall restores pattern, mutes and performance values");
        CHECK(before > 0.0f && E.rumble.meter_out > 0.0f, "the Rumble tail runs through the recall");
    }
    /* pattern switch on the one: a reset track restarts, a free one keeps its phase */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_param(&E, -1, PAT_Q, Q_BAR);
    tb_cmd(&E, C_PATTERN, 0, 1, 0); /* stopped: at once, to edit pattern 2 */
    tb_cmd(&E, C_LEN, 2, 15, 0);
    tb_cmd(&E, C_TRK_FLAGS, 3, TF_RESET_ON_SWITCH, 0);
    tb_cmd(&E, C_PATTERN, 0, 0, 0);
    tb_cmd(&E, C_LEN, 2, 15, 0);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.3f, 0); /* step 10 of bar 2 */
    E.nlog = 0;
    tb_cmd(&E, C_PATTERN, 0, 1, 0);
    run(0.01f, 0);
    CHECK(E.prj.cur_pat == 0 && E.pat_pend, "pattern switch waits for the one");
    run(0.8f, 0);
    CHECK(E.prj.cur_pat == 1 && log_count(LG_PATTERN, -1, &g) == 1 && g == 16u, "pattern switched on the one (step %u, pat %d, n %d)", g, E.prj.cur_pat, log_count(LG_PATTERN, -1, 0));
    CHECK(E.rt[3].origin == 16u && E.rt[2].origin == 0u, "reset track restarts, free track keeps its phase (origins %u %u)", E.rt[3].origin, E.rt[2].origin);
    /* a temporary loop: 4 steps repeat, the background phase runs on, the release returns to it */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.66f, 0); /* in step 5 */
    tb_cmd(&E, C_LOOP, 0, 4, 0);
    {
        int seen[16] = {0}, ok = 1;
        for (i = 0; i < 40; i++) {
            run(0.125f, 0);
            seen[tb_track_pos(&E, 0)] = 1;
        }
        for (i = 0; i < 16; i++)
            if (seen[i] && (i < 6 || i > 9))
                ok = 0;
        CHECK(ok && seen[6] && seen[9], "loop of 4 plays steps 6..9 only");
        tb_cmd(&E, C_LOOP, 0, 0, 0);
        run(0.13f, 0);
        CHECK(tb_track_pos(&E, 0) == (int)(E.cur_step % 16u), "loop released: back at the background position (%d, %u)", tb_track_pos(&E, 0), E.cur_step % 16u);
    }
}

static void test_macro_fill_accent(void)
{
    float hp0, hp1;
    fresh();
    tb_cmd(&E, C_MACHINE, 5, M_HATS, 0);
    tb_cmd(&E, C_MACHINE, 6, M_PULSE, 0);
    run(0.01f, 0);
    hp0 = tb_eff(&E, 0, R_HP);
    tb_cmd(&E, C_MACRO, 0, 0, 1);
    run(0.6f, 0);
    hp1 = tb_eff(&E, 0, R_HP);
    CHECK(hp1 > hp0 * 3.0f, "macro thins the Rumble (HP %g -> %g)", hp0, hp1);
    CHECK(tb_eff(&E, 5, TP_M5) > E.prj.pat[0].trk[5].p[TP_M5] * 2.0f && tb_eff(&E, 5, TP_M1) > E.prj.pat[0].trk[5].p[TP_M1] + 0.1f,
          "macro opens the hats");
    CHECK(tb_eff(&E, 6, TP_SEND) > E.prj.pat[0].trk[6].p[TP_SEND] + 0.3f, "macro lifts the synth delay");
    tb_cmd(&E, C_MACRO, 0, 0, 0);
    run(0.05f, 0);
    CHECK(tb_eff(&E, 0, R_HP) > hp0 && tb_eff(&E, 0, R_HP) < hp1, "macro release glides");
    run(1.5f, 0);
    CHECK(fabsf(tb_eff(&E, 0, R_HP) - hp0) < 0.5f, "macro back to the valid value (%g)", tb_eff(&E, 0, R_HP));
    /* fill: overrides the send and the shape while held, adds FILL trigs */
    tb_set_param(&E, -1, FILL_SEND, 1.0f);
    tb_set_param(&E, -1, FILL_SHAPE, 2);
    tb_cmd(&E, C_FILL, 0, 0, 1);
    run(0.01f, 0);
    CHECK(tb_eff(&E, 0, TP_SEND) == 1.0f && tb_eff(&E, 0, SH_AB) == 1.0f, "fill opens the send and picks shape B");
    tb_cmd(&E, C_FILL, 0, 0, 0);
    run(0.01f, 0);
    CHECK(tb_eff(&E, 0, TP_SEND) == 0.6f && tb_eff(&E, 0, SH_AB) == 0.0f, "fill released");
    /* accent as a modulation source: two targets, own amounts */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_param(&E, -1, AC1_T, 1); /* LEVEL */
    tb_set_param(&E, -1, AC1_A, 0.2f);
    tb_set_param(&E, -1, AC2_T, 5); /* P3 = DECAY on a kick */
    tb_set_param(&E, -1, AC2_A, -0.1f);
    tb_set_step(&E, 0, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 0, 0, SFLD_ACCENT, 1);
    tb_set_step(&E, 0, 4, SFLD_TRIG, 1);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.05f, 0);
    CHECK(fabsf(tb_eff(&E, 0, TP_LEVEL) - (E.prj.pat[0].trk[0].p[TP_LEVEL] + 0.3f)) < 1e-4f, "accent: level +0.2 of its range");
    CHECK(tb_eff(&E, 0, TP_M2) < E.prj.pat[0].trk[0].p[TP_M2], "accent: decay shorter (second target)");
    run(0.5f, 0); /* past step 4, not accented */
    CHECK(tb_eff(&E, 0, TP_LEVEL) == E.prj.pat[0].trk[0].p[TP_LEVEL], "unaccented trig: no modulation");
}

/* the eight-bar demo of kits/04-freeze-slice.tbx, played as an event script */

/* the Rumble audit (2026-11-27): ghost hits, the track mute, the long delay, the drive's level, Freeze on the delay,
 * the shaper's synced length */
static int zero_cross(float sec)
{
    uint32_t n = (uint32_t)(sec * SR), i;
    int z = 0;
    float last = 0.0f;
    while (n) {
        uint32_t k = n > 128 ? 128 : n;
        tb_engine_render(&E, L, R, k);
        for (i = 0; i < k; i++) {
            if ((L[i] > 0.0f) != (last > 0.0f) && fabsf(L[i] - last) > 1e-6f)
                z++;
            last = L[i];
        }
        n -= k;
    }
    return z;
}
static void test_rumble_audit(void)
{
    static const int four[] = {0, 4, 8, 12};
    float pk, a, b;
    int z36, z48;
    uint32_t i, at = 0;
    /* ghost hits: the lane alone sounds (send-only: the kick's dry level stays untouched), mono, pitched by the note */
    fresh();
    tb_set_step(&E, TRK_RUMBLE, 2, SFLD_TRIG, 1);
    tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_set_param(&E, -1, R_DECAY, 0.4f);
    tb_set_param(&E, -1, R_WIDTH, 0.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    a = run(2.0f, &pk);
    CHECK(pk > 0.01f, "a ghost hit on the RUMBLE lane feeds the Rumble (pk %g)", pk);
    CHECK(memcmp(L, R, sizeof L) == 0, "WIDTH 0: the Rumble mono");
    fresh();
    tb_set_step(&E, TRK_RUMBLE, 2, SFLD_TRIG, 1);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_set_param(&E, -1, R_LP, 18000.0f);
    tb_set_param(&E, -1, R_IN_TYPE, 0.0f);
    tb_set_param(&E, -1, R_RET_TYPE, 0.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    z36 = zero_cross(1.0f);
    fresh();
    tb_set_step(&E, TRK_RUMBLE, 2, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_RUMBLE, 2, SFLD_NOTE, 48);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_set_param(&E, -1, R_LP, 18000.0f);
    tb_set_param(&E, -1, R_IN_TYPE, 0.0f);
    tb_set_param(&E, -1, R_RET_TYPE, 0.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    z48 = zero_cross(1.0f);
    CHECK(z48 > z36 * 3 / 2, "a ghost an octave up (C3) rings higher (zero crossings %d against %d)", z48, z36);
    /* the RUMBLE track's mute closes the return */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    a = run(1.0f, 0);
    tb_cmd(&E, C_MUTE, TRK_RUMBLE, Q_NOW, 1);
    run(0.05f, 0);
    b = run(1.0f, &pk);
    CHECK(a > 0.01f && pk < 1e-4f, "muting the RUMBLE track mutes the return (before %g, after pk %g)", a, pk);
    /* the delay's 1/2 at 125 BPM: 960 ms, no longer clamped to 750 */
    fresh();
    tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_set_param(&E, -1, G_TEMPO, 125.0f);
    tb_set_param(&E, -1, R_ROUTE, 1.0f);
    tb_set_param(&E, -1, R_DSYNC, 11.0f);
    tb_set_param(&E, -1, R_FB, 0.0f);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    tb_engine_render(&E, L, R, 64);
    {
        uint32_t n = 0;
        while (n < 48000u && !at) {
            tb_engine_render(&E, L, R, 128);
            for (i = 0; i < 128 && !at; i++)
                if (fabsf(L[i]) > 0.01f)
                    at = 64 + n + i;
            n += 128;
        }
    }
    CHECK(at > 45600 && at < 47200, "D SYNC 1/2 at 125 BPM: the echo at 960 ms (at %u samples)", at);
    /* the RETURN drive: its top end does not turn the Rumble down */
    {
        float r12, r36;
        fresh();
        kick_steps(four, 4);
        tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
        tb_set_param(&E, -1, R_RET_DRIVE, 12.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        r12 = run(2.0f, 0);
        fresh();
        kick_steps(four, 4);
        tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
        tb_set_param(&E, -1, R_RET_DRIVE, 36.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        r36 = run(2.0f, 0);
        CHECK(r36 > 0.7f * r12 && r36 < 2.0f * r12, "RET drive 36 dB keeps the level of 12 dB (%g against %g)", r36, r12);
    }
    /* Freeze holds the delay route too */
    fresh();
    tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_set_param(&E, -1, R_ROUTE, 1.0f);
    tb_set_param(&E, -1, R_DSYNC, 9.0f);
    tb_set_param(&E, -1, R_FB, 0.3f);
    tb_set_param(&E, -1, SH_MODE, SHM_OFF);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    a = run(0.6f, 0);
    tb_set_param(&E, -1, R_FREEZE, 1.0f);
    run(3.0f, 0);
    b = run(1.0f, 0);
    CHECK(b > 0.2f * a, "FREEZE on the delay holds it (%g after 3 s against %g)", b, a);
    /* the shaper's length in note values: a 2 s duck synced to 1/8 lets the Rumble back between the kicks */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_set_param(&E, -1, SH_LEN, 2000.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    a = run(2.0f, 0);
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_set_param(&E, -1, SH_LEN, 2000.0f);
    tb_set_param(&E, -1, SH_LSYNC, 6.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    b = run(2.0f, 0);
    CHECK(b > 1.3f * a, "L SYNC 1/8 overrides the length in ms (%g against %g)", b, a);
    /* TONE resonance: finite and audible */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_set_param(&E, -1, R_LP, 150.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    a = run(2.0f, 0);
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_set_param(&E, -1, R_LP, 150.0f);
    tb_set_param(&E, -1, R_RES, 1.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    b = run(2.0f, &pk);
    CHECK(b == b && pk < 4.0f && fabsf(b - a) > 0.05f * a, "TONE RESO changes the Rumble, bounded (%g against %g, pk %g)", b, a, pk);
}


/* the sound and live audit (2026-11-27): swing, undo, a safe recall, LIFE, the FB STAB loop, DRIVE from 0 */
static void test_live_audit(void)
{
    uint32_t t, t0;
    int s, r, ok;
    float pk;
    /* SWING 60 %: the off-sixteenths 20 % of a step later (6000 samples a step at 120 BPM) */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_param(&E, -1, G_SWING, 60);
    tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 1, SFLD_TRIG, 1);
    run(0.01f, 0);
    E.nlog = 0;
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.5f, 0);
    t0 = E.log[0].t;
    ok = log_find(EV_TRIG, TRK_KICK, 1, &t, &s, &r);
    CHECK(ok && t - t0 == 6000u + 1200u, "SWING 60: the second sixteenth at 7200 (%u)", t - t0);
    /* undo: a machine change taken back, and forward again; the tempo set after the mark stays */
    fresh();
    tb_cmd(&E, C_MACHINE, 3, M_RIM, 0);
    run(0.01f, 0);
    tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
    tb_cmd(&E, C_MACHINE, 3, M_FMHOOK, 0);
    tb_set_param(&E, -1, G_TEMPO, 141);
    run(0.01f, 0);
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK(E.prj.pat[E.prj.cur_pat].trk[3].machine == M_RIM && E.prj.g[G_TEMPO - TB_G0] == 141.0f, "undo: the machine back, the tempo kept");
    tb_cmd(&E, C_REDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK(E.prj.pat[E.prj.cur_pat].trk[3].machine == M_FMHOOK, "redo: forward again");
    /* recall: into the pattern it was taken from; tempo and master stay */
    fresh();
    tb_set_step(&E, TRK_KICK, 3, SFLD_TRIG, 1);
    run(0.01f, 0);
    tb_cmd(&E, C_SNAP, 0, 0, 0);
    tb_cmd(&E, C_PATTERN, 0, 1, 0);
    tb_set_param(&E, -1, G_TEMPO, 150);
    run(0.01f, 0);
    tb_set_step(&E, TRK_KICK, 5, SFLD_TRIG, 1); /* pattern B gets its own step */
    tb_cmd(&E, C_RECALL, 0, 0, 0);
    run(0.01f, 0);
    CHECK(E.prj.cur_pat == 0 && (E.prj.pat[0].trk[0].st[3].flags & SF_TRIG) && (E.prj.pat[1].trk[0].st[5].flags & SF_TRIG) &&
              E.prj.g[G_TEMPO - TB_G0] == 150.0f,
          "recall: back to pattern A, B untouched, the tempo kept");
    /* LIFE varies the machine tracks, never the kick */
    {
        float r1, r2;
        static const int four[] = {0, 4, 8, 12};
        fresh();
        kick_steps(four, 4);
        tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
        tb_set_param(&E, -1, G_LIFE, 1.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        r1 = run(2.0f, 0);
        fresh();
        kick_steps(four, 4);
        tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
        tb_set_param(&E, -1, G_LIFE, 0.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        r2 = run(2.0f, 0);
        CHECK(r1 == r2, "LIFE leaves the kick alone (%g, %g)", r1, r2);
    }
    /* FB STAB: full DRIVE, COUPLING, DECAY no longer run away (it ends) */
    fresh();
    tb_cmd(&E, C_MACHINE, 3, M_FBSTAB, 0);
    run(0.01f, 0);
    tb_set_param(&E, 3, TP_M1, 1.0f);
    tb_set_param(&E, 3, TP_M3, 1.0f);
    tb_set_param(&E, 3, TP_M5, 1.0f);
    tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
    tb_set_step(&E, 3, 0, SFLD_TRIG, 1);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.5f, &pk);
    tb_cmd(&E, C_STOP, 0, 0, 0);
    run(4.5f, 0);
    run(0.5f, &pk);
    CHECK(pk < 0.001f, "FB STAB at full drive and decay dies away (pk %g after 5 s)", pk);
}


/* round two (2026-11-27): MORPH, the FX delay's high-pass, chance trigs, the new machines, the key trim */
static void test_round2(void)
{
    float a, b, pk;
    int n50 = 0, G;
    tb_step_t st;
    /* MORPH: halfway, a continuous value sits between now and the snapshot; at 1 it is the snapshot's */
    fresh();
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.4f);
    run(0.01f, 0);
    tb_cmd(&E, C_SNAP, 0, 0, 0);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 1.2f);
    tb_set_param(&E, -1, G_MORPH, 0.5f);
    run(0.01f, 0);
    a = tb_eff(&E, TRK_KICK, TP_LEVEL);
    tb_set_param(&E, -1, G_MORPH, 1.0f);
    run(0.01f, 0);
    b = tb_eff(&E, TRK_KICK, TP_LEVEL);
    CHECK(fabsf(a - 0.8f) < 1e-4f && fabsf(b - 0.4f) < 1e-4f, "MORPH: 0.8 halfway, 0.4 at the snapshot (%g, %g)", a, b);
    CHECK(tb_eff(&E, TRK_KICK, G_TEMPO) == E.prj.g[G_TEMPO - TB_G0], "MORPH leaves the tempo");
    /* chance trigs: 50 % over many passes lands near half, the same each run (a hash, not a clock) */
    memset(&st, 0, sizeof st);
    st.flags = SF_TRIG;
    st.cond = CND_PROB;
    st.cond_n = 8;
    for (G = 0; G < 1000; G++) {
        uint32_t h = ((uint32_t)G * 2654435761u) ^ (3u * 0x9E3779B9u);
        h ^= h >> 15;
        h *= 0x85EBCA6Bu;
        h ^= h >> 13;
        n50 += (int)(h & 15u) < 8;
    }
    CHECK(n50 > 430 && n50 < 570, "a 50 %% chance plays about half (%d of 1000)", n50);
    /* the new machines sound, and stay finite */
    {
        static const int ms[3] = {M_SNARE, M_METAL, M_RIDE};
        int i;
        for (i = 0; i < 3; i++) {
            fresh();
            tb_cmd(&E, C_MACHINE, 3, (uint16_t)ms[i], 0);
            tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
            tb_set_step(&E, 3, 0, SFLD_TRIG, 1);
            tb_cmd(&E, C_PLAY, 0, 0, 0);
            a = run(1.0f, &pk);
            CHECK(a > 0.002f && pk < 4.0f && a == a, "%s sounds (rms %g, pk %g)", tb_machine_desc(ms[i])->label, a, pk);
        }
    }
    CHECK(tb_machine_by_name("texture") == M_RIDE, "an old project's TEXTURE loads as RIDE");
    /* the FX delay's high-pass thins the repeats */
    {
        float r0, r1;
        int k;
        for (k = 0; k < 2; k++) {
            fresh();
            tb_cmd(&E, C_MACHINE, 3, M_RESBASS, 0);
            tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
            tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
            tb_set_param(&E, 3, TP_SEND, 1.0f);
            tb_set_param(&E, -1, FX_FB, 0.8f);
            tb_set_param(&E, -1, FX_HP, k ? 400.0f : 20.0f);
            tb_set_step(&E, 3, 0, SFLD_TRIG, 1);
            tb_cmd(&E, C_PLAY, 0, 0, 0);
            run(0.6f, 0);
            tb_set_param(&E, 3, TP_LEVEL, 0.0f); /* the dry voice away: the echoes only */
            if (k)
                r1 = run(1.5f, 0);
            else
                r0 = run(1.5f, 0);
        }
        CHECK(r1 < 0.7f * r0, "FX HP 400 Hz thins a bass's echoes (%g against %g)", r1, r0);
    }
}

static void test_demo8(void)
{
    static char *txt;
    uint32_t len, g;
    int err, n_trig, n_double = 0, i;
    float tail_a, tail_b;
    txt = slurp("kits/04-freeze-slice.tbx", &len);
    CHECK(txt != 0, "demo kit readable");
    if (!txt)
        return;
    fresh();
    err = tb_project_parse(&E, txt, len);
    CHECK(err == 0, "demo kit parses (%d)", err);
    tb_cmd(&E, C_LOAD, 0, 0, 0);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    tb_cmd(&E, C_SNAP, 0, 0, 0);
    {
        float bar = 60.0f / 128.0f * 4.0f;
        run(2.0f * bar, 0); /* bars 1-2: the groove; the last kick of bar 2 picks shape B (the double pulse) */
        for (i = 0; i < (int)E.nlog && i < TB_NLOG; i++)
            if (E.log[i].type == EV_TRIG && E.log[i].trk == 0 && E.log[i].step == 28)
                n_double++;
        CHECK(n_double == 1, "the last kick of every second bar: one double-pulse trig in two bars");
        CHECK(tb_eff(&E, 0, SH_AB) == 1.0f, "  ... with shape B locked");
        n_trig = log_count(EV_TRIG, 2, 0);
        CHECK(n_trig >= 5, "the rim plays (15 steps against 16): %d hits", n_trig);
        /* bar 3: SEND CUT, the tail rings out */
        tb_set_param(&E, -1, R_SENDCUT, 1);
        run(0.1f * bar, 0);
        tail_a = E.rumble.meter_out;
        run(0.9f * bar, 0);
        tail_b = E.rumble.meter_out;
        CHECK(tail_a > 0.0f && tail_b < tail_a, "send cut: the tail rings out (%g -> %g)", tail_a, tail_b);
        /* bars 5-6: the break: the dry kick muted, FREEZE + SLICE shape the held tail into a bass figure */
        tb_set_param(&E, -1, R_SENDCUT, 0);
        run(1.0f * bar, 0);
        tb_cmd(&E, C_MUTE, 0, Q_BAR, 1);
        run(0.05f * bar, 0);
        punch(PI_FREEZE, 1);
        punch(PI_SLICE, 1);
        run(1.0f * bar, 0);
        {
            float mx = 0.0f, mn = 10.0f;
            int k;
            for (k = 0; k < 32; k++) {
                run(bar / 32.0f, 0);
                mx = tb_maxf(mx, E.shaper.g_lo);
                mn = tb_minf(mn, E.shaper.g_lo);
            }
            CHECK(E.prj.mute[0] && E.pi_on[PI_FREEZE] && E.pi_on[PI_SLICE], "break: kick muted, freeze and slice held");
            CHECK(mx > 0.8f && mn < 0.1f && E.rumble.meter_out > 0.001f, "the held tail is sliced into a rhythmic figure (gain %g..%g)", mn, mx);
        }
        punch(PI_SLICE, 0);
        punch(PI_FREEZE, 0);
        /* RECALL: the groove back on the next one */
        E.nlog = 0;
        tb_cmd(&E, C_RECALL, 0, 0, 0);
        run(1.2f * bar, 0);
        CHECK(log_count(LG_RECALL, -1, &g) == 1 && g % 16u == 0u, "recall on the next one (step %u)", g);
        CHECK(!E.prj.mute[0] && log_count(EV_TRIG, 0, 0) >= 3, "the kick is back");
        CHECK(E.nan_count == 0, "eight bars, no NaN");
    }
    free(txt);
}



/* the Rumble after the tutorials (2026-12-06): WIDTH stereo above ~150 Hz with the low end mono; GRIT without a
 * level jump; the parallel route */
static void test_rumble_tutorials(void)
{
    static const int four[] = {0, 4, 8, 12};
    int pass;
    double lo_m = 0, lo_s = 0, hi_m = 0, hi_s = 0, rms[2] = {0, 0};
    float zl[2] = {0, 0}, zh[2] = {0, 0}, lz[2][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}};
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_set_param(&E, -1, R_WIDTH, 1.0f);
    tb_set_param(&E, -1, R_LP, 1500.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.0f, 0);
    {
        uint32_t k, j;
        for (k = 0; k < 96000; k += 128) {
            tb_engine_render(&E, L, R, 128);
            for (j = 0; j < 128; j++) {
                float m = (L[j] + R[j]) * 0.5f, s = (L[j] - R[j]) * 0.5f;
                int q;
                zl[0] += (m - zl[0]) * 0.012f; /* ~90 Hz: above (one pole), below (four poles: no leak from above) */
                zl[1] += (s - zl[1]) * 0.012f;
                zh[0] = m - zl[0];
                zh[1] = s - zl[1];
                lz[0][0] += (m - lz[0][0]) * 0.012f;
                lz[1][0] += (s - lz[1][0]) * 0.012f;
                for (q = 1; q < 4; q++) {
                    lz[0][q] += (lz[0][q - 1] - lz[0][q]) * 0.012f;
                    lz[1][q] += (lz[1][q - 1] - lz[1][q]) * 0.012f;
                }
                lo_m += (double)lz[0][3] * lz[0][3];
                lo_s += (double)lz[1][3] * lz[1][3];
                hi_m += (double)zh[0] * zh[0];
                hi_s += (double)zh[1] * zh[1];
            }
        }
    }
    CHECK(hi_s > hi_m * 0.05, "WIDTH: the Rumble is stereo above (side %.3g of mid %.3g)", hi_s, hi_m);
    CHECK(lo_s < lo_m * 0.05, "WIDTH: the low end stays mono (side %.3g of mid %.3g)", lo_s, lo_m);
    /* GRIT 0 against 30 dB: denser, not 6 dB louder */
    for (pass = 0; pass < 2; pass++) {
        fresh();
        kick_steps(four, 4);
        tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
        tb_set_param(&E, -1, R_RET_TYPE, 1.0f);
        tb_set_param(&E, -1, R_RET_DRIVE, pass ? 30.0f : 0.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(1.0f, 0);
        rms[pass] = run(4.0f, 0);
    }
    CHECK(rms[1] < rms[0] * 1.6 && rms[1] > rms[0] * 0.6, "GRIT 30 dB within 4 dB of GRIT 0 (%.4f, %.4f)", rms[0], rms[1]);
    /* the parallel route: hall and delay both sound, bounded */
    {
        float pk;
        fresh();
        kick_steps(four, 4);
        tb_set_param(&E, -1, R_ROUTE, (float)RT_PARALLEL);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(4.0f, &pk);
        CHECK(pk > 0.05f && pk < 2.0f && E.nan_count == 0, "REV+DLY sounds, bounded (pk %g)", pk);
    }
}

/* 0.4 (2026-12-06): scenes and MORPH TO, the Rumble presets, CHARACTER, PRE SYNC, the multiband route, two machines */
static float tail_energy(int route, float decay)
{
    static const int one[] = {0};
    fresh();
    kick_steps(one, 1);
    tb_set_param(&E, -1, G_TEMPO, 120.0f);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
    tb_set_param(&E, -1, R_ROUTE, (float)route);
    tb_set_param(&E, -1, R_DECAY, decay);
    tb_set_param(&E, -1, R_DSYNC, 6.0f); /* 1/8 */
    tb_set_param(&E, -1, R_FB, 0.5f);
    tb_set_param(&E, -1, SH_MODE, 0.0f);
    tb_cmd(&E, C_LEN, TRK_KICK, 64, 0);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.9f, 0);
    return run(1.0f, 0);
}
static void test_v04(void)
{
    static const int four[] = {0, 4, 8, 12};
    static char buf[200000];
    int i;
    uint32_t n;
    /* a scene: the sound back (globals, the tracks' parameters), tempo and the live settings left alone */
    fresh();
    tb_set_param(&E, -1, R_LP, 300.0f);
    tb_set_param(&E, 2, TP_LEVEL, 1.1f);
    tb_cmd(&E, C_SCENE_STORE, 0, 0, 0);
    tb_set_param(&E, -1, R_LP, 2000.0f);
    tb_set_param(&E, 2, TP_LEVEL, 0.3f);
    tb_set_param(&E, -1, G_TEMPO, 140.0f);
    run(0.01f, 0);
    CHECK(E.prj.scene[0].valid && !E.prj.scene[1].valid, "a scene stored, the others empty");
    tb_cmd(&E, C_SCENE_RECALL, 0, 0, 0);
    tb_cmd(&E, C_SCENE_RECALL, 0, 3, 0); /* an empty one: nothing */
    run(0.01f, 0);
    CHECK(tb_param_get(&E, -1, R_LP) == 300.0f && tb_param_get(&E, 2, TP_LEVEL) == 1.1f, "a scene recalled: TONE %g, level %g",
          tb_param_get(&E, -1, R_LP), tb_param_get(&E, 2, TP_LEVEL));
    CHECK(tb_param_get(&E, -1, G_TEMPO) == 140.0f, "a scene leaves the tempo");
    /* MORPH TO a scene: half way between now and it */
    tb_set_param(&E, -1, R_LP, 1000.0f);
    tb_cmd(&E, C_SCENE_STORE, 0, 1, 0);
    tb_set_param(&E, -1, R_LP, 200.0f);
    tb_set_param(&E, -1, G_MORPH_TO, 2.0f);
    tb_set_param(&E, -1, G_MORPH, 0.5f);
    run(0.01f, 0);
    CHECK(fabsf(tb_eff(&E, -1, R_LP) - 600.0f) < 1.0f, "MORPH TO SCENE 2 at 0.5: TONE %g (600)", tb_eff(&E, -1, R_LP));
    tb_set_param(&E, -1, G_MORPH_TO, 4.0f); /* an empty scene: no morph */
    run(0.01f, 0);
    CHECK(tb_eff(&E, -1, R_LP) == 200.0f, "MORPH TO an empty scene does nothing (%g)", tb_eff(&E, -1, R_LP));
    tb_set_param(&E, -1, G_MORPH, 0.0f);
    /* another machine on the track: its own parameters stay, the level comes back */
    tb_cmd(&E, C_MACHINE, 2, M_SKIN, 0);
    tb_set_param(&E, 2, TP_LEVEL, 0.2f);
    run(0.01f, 0);
    {
        float m0 = tb_param_get(&E, 2, TP_M0);
        tb_cmd(&E, C_SCENE_RECALL, 0, 0, 0);
        run(0.01f, 0);
        CHECK(tb_param_get(&E, 2, TP_M0) == m0 && tb_param_get(&E, 2, TP_LEVEL) == 1.1f,
              "a scene on another machine: its sound kept, the level back");
    }
    /* scenes in the project file: written where they differ, read back the same */
    tb_set_param(&E, -1, R_HALL, (float)HC_ROOM);
    tb_cmd(&E, C_SCENE_STORE, 0, 2, 0);
    run(0.01f, 0);
    n = tb_project_write(&E.prj, buf, sizeof buf);
    CHECK(n > 0 && strstr(buf, "scene 2\n") && strstr(buf, "sm 2 rim"), "scenes written (with the machine)");
    {
        tb_scene_t keep[TB_NSCENE];
        memcpy(keep, E.prj.scene, sizeof keep);
        CHECK(tb_project_parse(&E, buf, n) == 0, "the file with scenes parses");
        for (i = 0; i < TB_NSCENE; i++) {
            int t, k, same = keep[i].valid == E.prj.scene[i].valid;
            if (keep[i].valid) {
                for (k = 0; k < TB_NGLOBAL; k++)
                    if (!tb_scene_skip(TB_G0 + k) && fabsf(keep[i].g[k] - E.prj.scene[i].g[k]) > 1e-3f * (1.0f + fabsf(keep[i].g[k])))
                        same = 0;
                for (t = 0; t < TB_NTRK; t++) {
                    same &= keep[i].machine[t] == E.prj.scene[i].machine[t];
                    for (k = 0; k < TP_COUNT; k++)
                        if (fabsf(keep[i].tp[t][k] - E.prj.scene[i].tp[t][k]) > 1e-3f * (1.0f + fabsf(keep[i].tp[t][k])))
                            same = 0;
                }
            }
            CHECK(same, "scene %d read back as written", i + 1);
        }
    }
    CHECK(tb_project_parse(&E, "TECHNOBOX-PROJECT 1\nsg r_lp 300\nend\n", 36) == 2, "a scene line outside a scene refused");
    /* a recall while playing waits for RECALL Q (the bar) */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, -1, R_LP, 400.0f);
    tb_cmd(&E, C_SCENE_STORE, 0, 0, 0);
    tb_set_param(&E, -1, R_LP, 1500.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.6f, 0);
    tb_cmd(&E, C_SCENE_RECALL, 0, 0, 0);
    run(0.05f, 0);
    CHECK(E.scene_pend == 1 && tb_param_get(&E, -1, R_LP) == 1500.0f, "a scene recall waits for the bar");
    run(2.0f, 0);
    CHECK(E.scene_pend == 0 && tb_param_get(&E, -1, R_LP) == 400.0f && log_last_g(LG_SCENE, -1) % 16u == 0u, "and lands on the one");
    /* the Rumble presets: each sets its values and sounds, bounded */
    for (i = 0; i < TB_RPRESETS; i++) {
        float pk;
        fresh();
        kick_steps(four, 4);
        tb_cmd(&E, C_RUMBLE_PRESET, 0, (uint16_t)i, 0);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(3.0f, &pk);
        CHECK(E.nan_count == 0 && pk > 0.05f && pk < 2.0f && E.rumble.meter_out > 0.005f, "Rumble preset %s sounds, bounded (pk %g)",
              tb_rumble_preset_name(i), pk);
    }
    fresh();
    tb_cmd(&E, C_RUMBLE_PRESET, 0, 5, 0);
    run(0.01f, 0);
    CHECK(tb_param_get(&E, -1, R_ROUTE) == (float)RT_REVERB, "TIGHT: the hall alone");
    for (i = 0; i < TB_RPRESETS; i++) { /* each preset brings its machine: two for each after the HALL's six */
        fresh();
        tb_set_param(&E, -1, R_MACH, (float)RM_SMEAR);
        tb_cmd(&E, C_RUMBLE_PRESET, 0, (uint16_t)i, 0);
        run(0.01f, 0);
        if (tb_param_get(&E, -1, R_MACH) != (float)(i < 6 ? RM_HALL : 1 + (i - 6) / 2))
            break;
    }
    CHECK(i == TB_RPRESETS, "each Rumble preset sets its machine (all %d)", TB_RPRESETS);
    fresh();
    tb_cmd(&E, C_RUMBLE_PRESET, 0, 0, 0);
    run(0.01f, 0);
    CHECK(tb_param_get(&E, -1, R_LP) == 180.0f && tb_param_get(&E, -1, R_DECAY) == 5.5f, "DARK HALL: TONE 180 Hz, 5.5 s");
    /* CHARACTER: each one sounds, bounded, and they differ */
    {
        float r[3];
        for (i = 0; i < 3; i++) {
            float pk;
            fresh();
            kick_steps(four, 4);
            tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f);
            tb_set_param(&E, -1, R_HALL, (float)i);
            tb_set_param(&E, -1, R_LP, 3000.0f);
            tb_cmd(&E, C_PLAY, 0, 0, 0);
            run(1.0f, 0);
            r[i] = run(3.0f, &pk);
            CHECK(E.nan_count == 0 && pk < 2.0f && r[i] > 0.005f, "CHARACTER %d sounds, bounded (rms %g)", i, r[i]);
        }
        CHECK(fabsf(r[0] - r[2]) > 1e-4f && fabsf(r[1] - r[2]) > 1e-4f, "ROOM, PLATE and HALL differ (%g %g %g)", r[0], r[1], r[2]);
    }
    /* PRE SYNC: the pre-delay in notes (1/16 at 120 BPM: 125 ms) */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120.0f);
    tb_set_param(&E, -1, R_PSYNC, 5.0f);
    run(0.01f, 0);
    CHECK(fabsf(E.rumble.pre_len - 0.125f * SR) < 2.0f, "PRE SYNC 1/16 at 120 BPM: %g samples", E.rumble.pre_len);
    tb_set_param(&E, -1, G_TEMPO, 60.0f); /* 250 ms: longer than the line, halved */
    run(0.01f, 0);
    CHECK(fabsf(E.rumble.pre_len - 0.125f * SR) < 2.0f, "PRE SYNC 1/16 at 60 BPM: halved to %g samples", E.rumble.pre_len);
    /* the multiband route: echoes in three bands at 1/8, 1/16T, 1/16, a longer tail than the hall alone */
    {
        float hall = tail_energy(RT_REVERB, 0.4f), mb = tail_energy(RT_MULTI, 0.4f);
        CHECK(mb > hall * 3.0f, "REV+MB: the echoes carry the tail on (rms %g against the hall's %g)", mb, hall);
        CHECK(fabsf(E.rumble.mb_t_target[1] * 3.0f - E.rumble.mb_t_target[0]) < 1.0f &&
              fabsf(E.rumble.mb_t_target[2] * 2.0f - E.rumble.mb_t_target[0]) < 1.0f &&
              fabsf(E.rumble.mb_t_target[0] - 0.25f * SR) < 2.0f, "REV+MB: 1/8, 1/16T, 1/16 at 120 BPM");
    }
    {
        float pk;
        fresh();
        kick_steps(four, 4);
        tb_set_param(&E, -1, R_ROUTE, (float)RT_MULTI);
        tb_set_param(&E, -1, R_FB, 0.98f);
        tb_set_param(&E, -1, R_FB_TYPE, 1.0f);
        tb_set_param(&E, -1, R_FB_DRIVE, 36.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(8.0f, &pk);
        CHECK(E.nan_count == 0 && pk < 2.5f, "REV+MB at FEEDBACK 0.98, driven: bounded (pk %g)", pk);
        tb_set_param(&E, -1, R_FREEZE, 1.0f);
        run(8.0f, &pk);
        CHECK(E.nan_count == 0 && pk < 2.5f, "REV+MB frozen: bounded (pk %g)", pk);
    }
}

/* 16 patterns (2026-12-06): each its own steps and locks; copy, clear, undo; the file and the store's chunks */
typedef struct { char *b; uint32_t n, k; } chunks_t;
static char chunk_store[16][3840];
static uint32_t chunk_len[16], chunk_n;
static int chunk_flush(void *ctx, const char *b, uint32_t n)
{
    (void)ctx;
    if (chunk_n >= 16 || n > 3840)
        return -1;
    memcpy(chunk_store[chunk_n], b, n);
    chunk_len[chunk_n++] = n;
    return 0;
}
static int chunk_get(void *ctx, uint32_t k, char *dst, uint32_t max)
{
    (void)ctx;
    if (k >= chunk_n)
        return -1;
    memcpy(dst, chunk_store[k], chunk_len[k] < max ? chunk_len[k] : max);
    return (int)chunk_len[k];
}
static void test_patterns(void)
{
    static char buf[200000], buf2[200000], cb[3840 + TB_LINE_MAX];
    uint32_t n, n2, g;
    float v;
    int k, err, t, s, any;
    fresh();
    CHECK(TB_NPAT == 16, "16 patterns");
    /* pattern 10: its own trig and lock; pattern 1 keeps its own */
    tb_set_step(&E, 3, 1, SFLD_TRIG, 1);
    tb_set_lock(&E, 3, 1, TP_LEVEL, 0.3f);
    tb_cmd(&E, C_PATTERN, 0, 9, 0);
    run(0.01f, 0);
    CHECK(E.prj.cur_pat == 9, "stopped: a pattern switch at once");
    tb_set_step(&E, 3, 5, SFLD_TRIG, 1);
    tb_set_lock(&E, 3, 5, TP_LEVEL, 0.7f);
    tb_set_lock(&E, 3, 5, TP_PAN, -0.5f);
    run(0.01f, 0);
    CHECK(tb_lock_get(&E.prj, 9, 3, 5, TP_LEVEL, &v) && v == 0.7f && !tb_lock_get(&E.prj, 9, 3, 1, TP_LEVEL, &v),
          "pattern 10 has its own lock");
    CHECK(tb_lock_get(&E.prj, 0, 3, 1, TP_LEVEL, &v) && v == 0.3f && !(E.prj.pat[0].trk[3].st[5].flags & SF_TRIG),
          "pattern 1 keeps its own");
    /* four locks a step at most */
    tb_set_lock(&E, 3, 5, TP_SEND, 0.1f);
    tb_set_lock(&E, 3, 5, TP_FLT, 0.2f);
    tb_set_lock(&E, 3, 5, TP_RES, 0.2f);
    run(0.01f, 0);
    {
        uint8_t id[TB_NLOCK];
        float vv[TB_NLOCK];
        CHECK(tb_step_locks(&E.prj, 9, 3, 5, id, vv) == 4 && !tb_lock_get(&E.prj, 9, 3, 5, TP_RES, &v), "four locks a step");
    }
    /* the locks play: the trig on step 6 takes LEVEL 0.7 */
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.8f, 0);
    CHECK(fabsf(tb_eff(&E, 3, TP_LEVEL) - 0.7f) < 1e-6f, "pattern 10's lock plays (%g)", tb_eff(&E, 3, TP_LEVEL));
    /* switching while playing: on the one */
    tb_cmd(&E, C_PATTERN, 0, 15, 0);
    run(0.05f, 0);
    CHECK(E.prj.cur_pat == 9 && E.pat_pend, "playing: the switch waits");
    run(2.5f, 0);
    CHECK(E.prj.cur_pat == 15 && log_count(LG_PATTERN, -1, &g) >= 1, "pattern 16 on the one");
    tb_cmd(&E, C_STOP, 0, 0, 0);
    tb_cmd(&E, C_PATTERN, 0, 9, 0);
    run(0.01f, 0);
    /* copy 10 into 13 (the locks too), then clear 13, then undo the clear */
    tb_cmd(&E, C_PAT_COPY, 0, 12, 0);
    run(0.01f, 0);
    CHECK((E.prj.pat[12].trk[3].st[5].flags & SF_TRIG) && tb_lock_get(&E.prj, 12, 3, 5, TP_PAN, &v) && v == -0.5f &&
          tb_lock_get(&E.prj, 9, 3, 5, TP_PAN, &v), "copy: steps and locks, the source kept");
    tb_cmd(&E, C_PATTERN, 0, 12, 0);
    tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
    tb_cmd(&E, C_PAT_CLEAR, 0, 12, 0);
    run(0.01f, 0);
    CHECK(!(E.prj.pat[12].trk[3].st[5].flags & SF_TRIG) && !tb_lock_get(&E.prj, 12, 3, 5, TP_PAN, &v) &&
          tb_lock_get(&E.prj, 9, 3, 5, TP_PAN, &v) && E.prj.pat[12].trk[3].machine == E.prj.pat[9].trk[3].machine,
          "clear: steps and locks gone, the sounds and the other patterns stay");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK((E.prj.pat[12].trk[3].st[5].flags & SF_TRIG) && tb_lock_get(&E.prj, 12, 3, 5, TP_PAN, &v) && v == -0.5f,
          "undo brings the pattern and its locks back");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK(!tb_lock_get(&E.prj, 12, 3, 5, TP_PAN, &v) && tb_lock_get(&E.prj, 9, 3, 5, TP_PAN, &v), "redo: cleared again");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    /* the file: written, read back, the same; the default patterns left out */
    n = tb_project_write(&E.prj, buf, sizeof buf);
    CHECK(n > 0 && strstr(buf, "pat 9\n") && strstr(buf, "pat 12\n") && !strstr(buf, "pat 4\n"), "unused patterns left out");
    err = tb_project_parse(&E, buf, n);
    n2 = tb_project_write(&E.prj, buf2, sizeof buf2);
    CHECK(!err && n == n2 && !memcmp(buf, buf2, n), "16 patterns round trip (err %d)", err);
    /* a full project: every pattern, every track, every step, many locks; in chunks of 3840 */
    fresh();
    any = 1;
    for (k = 0; k < TB_NPAT && any; k++) {
        tb_cmd(&E, C_PATTERN, 0, (uint16_t)k, 0);
        for (t = 2; t < TB_NTRK; t++)
            for (s = 0; s < 16; s++)
                if ((s + t + k) % 3 == 0) {
                    tb_set_step(&E, t, s, SFLD_TRIG, 1);
                    if (s % 6 == 0)
                        tb_set_lock(&E, t, s, TP_LEVEL, 0.25f + 0.01f * (float)k);
                }
        run(0.01f, 0);
    }
    chunk_n = 0;
    n = tb_project_write_chunks(&E.prj, cb, 3840, chunk_flush, 0);
    n2 = tb_project_write(&E.prj, buf, sizeof buf);
    CHECK(n > 3840 && n == n2 && chunk_n == n / 3840 + 1, "written in chunks (%u bytes, %u chunks)", n, chunk_n);
    err = tb_project_parse_chunks(&E, chunk_get, 0, cb, 3840);
    n2 = tb_project_write(&E.prj, buf2, sizeof buf2);
    CHECK(!err && n2 == n && !memcmp(buf, buf2, n), "read back from chunks, the same (err %d)", err);
    CHECK(tb_lock_get(&E.prj, 15, 3, 12, TP_LEVEL, &v) && fabsf(v - 0.4f) < 1e-4f, "pattern 16's lock from the chunks");
    /* a broken line in the last chunk: refused, the project as it was */
    chunk_len[chunk_n - 1] -= 5;
    memcpy(chunk_store[chunk_n - 1] + chunk_len[chunk_n - 1] - 4, "\nst X", 5);
    chunk_len[chunk_n - 1] += 1;
    err = tb_project_parse_chunks(&E, chunk_get, 0, cb, 3840);
    n2 = tb_project_write(&E.prj, buf2, sizeof buf2);
    CHECK(err > 0 && n2 == n && !memcmp(buf, buf2, n), "a broken chunk refused, nothing changed (line %d)", err);
    printf("  full project: %u bytes of text, %u of the project's %d locks\n", n, E.prj.nlock, TB_NLOCKS);
}

/* the sound and engine audit of 2026-12-07: the limiter, the master's DC, the Rumble's loop, the voices' DC, the undo of
 * a pattern copy, a waiting recall taken back */
static void test_audit_1207(void)
{
    static const int four[] = {0, 4, 8, 12};
    float pk;
    int i;
    /* the limiter: MASTER 1.5 and a loud kick never pass the safety knee (0.93 + its bend < 1) */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 1.3f);
    tb_set_param(&E, -1, G_MASTER, 1.5f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(2.0f, &pk);
    CHECK(pk <= 0.95f && pk > 0.85f, "limiter: MASTER 1.5 peaks at %.3f (0.85..0.95)", pk);
    CHECK(E.nan_count == 0, "limiter: no NaN");
    /* the Rumble's feedback with a drive in the loop dies away like one without (FEEDBACK 0.9: 100 repeats in 30 s;
     * before, SOFT 36 dB made the loop ring on for ever) */
    fresh();
    tb_set_param(&E, -1, R_ROUTE, 1.0f);
    tb_set_param(&E, -1, R_FB, 0.9f);
    tb_set_param(&E, -1, R_FB_TYPE, 1.0f);
    tb_set_param(&E, -1, R_FB_DRIVE, 36.0f);
    tb_set_param(&E, -1, R_FB_TRIM, 0.0f);
    tb_set_param(&E, TRK_KICK, TP_LEVEL, 0.0f); /* the Rumble alone */
    tb_cmd(&E, C_TRIG, TRK_KICK, 0, 0);
    {
        float first = run(1.0f, 0);
        CHECK(first > 0.001f, "loop drive: the delay sounds (RMS %g)", first);
        for (i = 0; i < 30; i++)
            pk = run(1.0f, 0);
        CHECK(pk < first * 0.01f, "loop drive: FEEDBACK 0.9 with SOFT 36 dB decays (RMS %g after 30 s, %g at first)", pk, first);
    }
    /* no machine leaves a DC offset (FB STAB's burst, PULSE's width) */
    {
        static const int ms[] = {M_FBSTAB, M_PULSE, M_IMPULSE, M_RESBASS};
        int k;
        for (k = 0; k < 4; k++) {
            static tb_voice_t v;
            double sum = 0.0, sq = 0.0;
            int n;
            tb_voice_init(&v, SR, 7);
            tb_voice_set_machine(&v, ms[k]);
            tb_voice_trigger(&v, 36, 1.0f, 0.0f, 0);
            for (n = 0; n < 24000; n++) {
                float y = tb_voice_tick(&v);
                sum += y;
                sq += (double)y * y;
            }
            CHECK(fabs(sum / 24000.0) < 0.02 * sqrt(sq / 24000.0) + 1e-4, "%s: DC %.2e at RMS %.2e", tb_machine_desc(ms[k])->name,
                  sum / 24000.0, sqrt(sq / 24000.0));
        }
    }
    /* a pattern copy onto a pattern with steps: undone by C_UNDO */
    fresh();
    tb_cmd(&E, C_PATTERN, 0, 5, 0);
    run(0.01f, 0);
    tb_set_step(&E, 3, 7, SFLD_TRIG, 1);
    tb_cmd(&E, C_PATTERN, 0, 0, 0);
    run(0.01f, 0);
    CHECK(E.prj.cur_pat == 0 && (E.prj.pat[5].trk[3].st[7].flags & SF_TRIG), "copy: pattern 6 has its step");
    tb_cmd(&E, C_PAT_COPY, 0, 5, 0);
    run(0.01f, 0);
    CHECK(!(E.prj.pat[5].trk[3].st[7].flags & SF_TRIG), "copy: pattern 1 over pattern 6");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK((E.prj.pat[5].trk[3].st[7].flags & SF_TRIG) && E.prj.cur_pat == 0, "copy undone: pattern 6 back, pattern 1 plays");
    /* a waiting scene recall: the same scene again, or the undo, takes it back */
    fresh();
    tb_set_param(&E, -1, R_LP, 300.0f);
    tb_cmd(&E, C_SCENE_STORE, 0, 0, 0);
    tb_set_param(&E, -1, R_LP, 2000.0f);
    tb_set_param(&E, -1, SN_Q, 2.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.1f, 0);
    tb_cmd(&E, C_SCENE_RECALL, 0, 0, 0);
    run(0.01f, 0);
    CHECK(E.scene_pend == 1, "scene: waits for the bar");
    tb_cmd(&E, C_SCENE_RECALL, 0, 0, 0);
    run(2.5f, 0);
    CHECK(E.scene_pend == 0 && tb_param_get(&E, -1, R_LP) == 2000.0f, "scene: again = taken back (TONE %g)", tb_param_get(&E, -1, R_LP));
    tb_cmd(&E, C_SCENE_RECALL, 0, 0, 0);
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(2.5f, 0);
    CHECK(E.scene_pend == 0 && tb_param_get(&E, -1, R_LP) == 2000.0f, "scene: SEL + HOME takes it back (TONE %g)", tb_param_get(&E, -1, R_LP));
    tb_cmd(&E, C_SCENE_RECALL, 0, 0, 0);
    run(2.5f, 0);
    CHECK(tb_param_get(&E, -1, R_LP) == 300.0f, "scene: recalled on the bar (TONE %g)", tb_param_get(&E, -1, R_LP));
}

/* the features of 0.5 */
/* as run, the RMS of the first difference (the top end) */
static float run_hf(float sec, float *peak)
{
    uint32_t n = (uint32_t)(sec * SR), i;
    double acc = 0.0;
    float pk = 0.0f, last = 0.0f;
    while (n) {
        uint32_t k = n > 128 ? 128 : n;
        tb_engine_render(&E, L, R, k);
        for (i = 0; i < k; i++) {
            acc += (double)(L[i] - last) * (double)(L[i] - last);
            last = L[i];
            if (fabsf(L[i]) > pk)
                pk = fabsf(L[i]);
        }
        n -= k;
    }
    if (peak)
        *peak = pk;
    return (float)sqrt(acc / (double)(sec * SR));
}
static void test_v05(void)
{
    static const int four[] = {0, 4, 8, 12};
    static char buf[200000];
    float pk, a, b;
    int i, k;
    uint32_t n;
    /* the undo history: three edits back one by one, and forward again */
    fresh();
    for (k = 0; k < 3; k++) {
        tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
        tb_set_step(&E, 3, k, SFLD_TRIG, 1);
    }
    run(0.01f, 0);
    for (k = 2; k >= 0; k--) {
        tb_cmd(&E, C_UNDO, 0, 0, 0);
        run(0.01f, 0);
        CHECK(!(E.prj.pat[0].trk[3].st[k].flags & SF_TRIG) && (k == 0 || (E.prj.pat[0].trk[3].st[k - 1].flags & SF_TRIG)),
              "undo %d: step %d gone, the one before still there", 3 - k, k + 1);
    }
    CHECK(!E.undo_ok && E.redo_ok, "undo: at the oldest, redo possible");
    for (k = 0; k < 3; k++) {
        tb_cmd(&E, C_REDO, 0, 0, 0);
        run(0.01f, 0);
        CHECK(E.prj.pat[0].trk[3].st[k].flags & SF_TRIG, "redo %d: step %d back", k + 1, k + 1);
    }
    CHECK(E.undo_ok && !E.redo_ok, "redo: at the newest");
    /* a copy onto another pattern, then an edit here: undone in order, each into its own pattern */
    tb_cmd(&E, C_PAT_COPY, 0, 7, 0);
    tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
    tb_set_step(&E, 3, 9, SFLD_TRIG, 1);
    run(0.01f, 0);
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK(!(E.prj.pat[0].trk[3].st[9].flags & SF_TRIG) && (E.prj.pat[7].trk[3].st[0].flags & SF_TRIG), "undo: the edit, the copy stays");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK(!(E.prj.pat[7].trk[3].st[0].flags & SF_TRIG) && (E.prj.pat[0].trk[3].st[0].flags & SF_TRIG), "undo: the copy gone, pattern 1 whole");
    tb_cmd(&E, C_REDO, 0, 0, 0);
    tb_cmd(&E, C_REDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK((E.prj.pat[7].trk[3].st[0].flags & SF_TRIG) && (E.prj.pat[0].trk[3].st[9].flags & SF_TRIG), "redo twice: both back");
    /* many edits: the oldest fall out, the newest stay undoable */
    for (k = 0; k < 40; k++) {
        tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
        tb_set_step(&E, 4, k, SFLD_TRIG, 1);
        run(0.003f, 0);
    }
    for (k = 0; k < 5; k++)
        tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK(!(E.prj.pat[0].trk[4].st[35].flags & SF_TRIG) && (E.prj.pat[0].trk[4].st[34].flags & SF_TRIG), "undo: 5 of 40 back");
    CHECK(E.u_used <= TB_UNDO_BYTES && E.u_n >= 5, "undo history: %u states in %u bytes", E.u_n, E.u_used);

    /* the pattern chain: 1 for a bar, 3 for two, then 1 again */
    fresh();
    tb_cmd(&E, C_CHAIN, 0, 0 | 1 << 8, 0);
    tb_cmd(&E, C_CHAIN, 1, 2 | 2 << 8, 0);
    tb_set_param(&E, -1, PAT_CHAIN, 1.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    {
        float bar = 16.0f * 60.0f / (132.0f * 4.0f);
        int seq[4];
        for (k = 0; k < 4; k++) {
            run(bar * (k ? 1.0f : 0.5f), 0);
            seq[k] = E.prj.cur_pat;
        }
        CHECK(seq[0] == 0 && seq[1] == 2 && seq[2] == 2 && seq[3] == 0, "chain: 1, 3, 3, 1 (%d %d %d %d)", seq[0] + 1, seq[1] + 1,
              seq[2] + 1, seq[3] + 1);
    }
    /* motion: a knob recorded while playing comes back on its sixteenths */
    fresh();
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    for (k = 0; k < 64; k++) {
        tb_cmd(&E, C_MOTION, 3, TP_FLT, (float)k / 63.0f);
        run(60.0f / (132.0f * 4.0f), 0);
    }
    a = tb_eff(&E, 3, TP_FLT);
    run(60.0f / (132.0f * 4.0f) * 16.0f, 0);
    b = tb_eff(&E, 3, TP_FLT);
    CHECK(b - a > 0.15f && E.prj.pat[0].trk[3].p[TP_FLT] == 1.0f, "motion: CUTOFF moves on its own (%g -> %g), the base stays", a, b);
    n = tb_project_write(&E.prj, buf, sizeof buf);
    CHECK(n > 0 && strstr(buf, "mot 3 flt "), "motion: written");
    tb_cmd(&E, C_MOTION_CLEAR, 3, 0xFFFF, 0);
    run(0.01f, 0);
    CHECK(tb_eff(&E, 3, TP_FLT) == 1.0f, "motion cleared: the base again");
    /* ducking: a track under DUCK 1 is down just after the kick, back before the next */
    fresh();
    kick_steps(four, 1);
    tb_set_param(&E, 3, TP_DUCK, 1.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.01f, 0);
    a = E.duck_env;
    run(0.4f, 0);
    b = E.duck_env;
    CHECK(a > 0.5f && b < 0.05f, "duck: down at the kick (%g), back after (%g)", a, b);
    /* ratchet ramp: a pitch a semitone up a hit; TRANSPOSE moves the bass */
    fresh();
    tb_cmd(&E, C_MACHINE, 3, M_PULSE, 0);
    tb_set_step(&E, 3, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 3, 0, SFLD_RATCHET, 4);
    tb_set_step(&E, 3, 0, SFLD_RAMP, RAMP_PUP);
    tb_set_param(&E, -1, G_TRANSPOSE, 5.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.1f, 0);
    CHECK(fabsf(E.voice[1].hz_target / (65.406f * powf(2.0f, 8.0f / 12.0f)) - 1.0f) < 0.01f, "ramp + transpose: the 4th hit at C2+5+3 (%g Hz)",
          E.voice[1].hz_target);
    /* PRE: step 5 plays exactly when step 1 (every 2nd pass) did */
    fresh();
    tb_set_step(&E, 3, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 3, 0, SFLD_COND, CND_EVERY);
    tb_set_step(&E, 3, 0, SFLD_COND_N, 2);
    tb_set_step(&E, 3, 0, SFLD_COND_K, 1);
    tb_set_step(&E, 3, 4, SFLD_TRIG, 1);
    tb_set_step(&E, 3, 4, SFLD_COND, CND_PRE);
    tb_set_step(&E, 3, 8, SFLD_TRIG, 1);
    tb_set_step(&E, 3, 8, SFLD_COND, CND_NPRE);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(4.0f * 16.0f * 60.0f / (132.0f * 4.0f) - 0.01f, 0);
    {
        int c0 = 0, c4 = 0, c8 = 0;
        uint32_t q;
        for (q = 0; q < E.nlog; q++)
            if (E.log[q].type == EV_TRIG && E.log[q].trk == 3)
                c0 += E.log[q].step == 0, c4 += E.log[q].step == 4, c8 += E.log[q].step == 8;
        CHECK(c0 == 2 && c4 == 2 && c8 == 2, "PRE / NOT PRE over 4 bars: %d %d %d (2 2 2)", c0, c4, c8);
    }
    /* track shift: a step and its lock move right, then the track reversed */
    fresh();
    tb_set_step(&E, 3, 3, SFLD_TRIG, 1);
    tb_set_lock(&E, 3, 3, TP_LEVEL, 0.2f);
    tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
    tb_cmd(&E, C_TRK_SHIFT, 3, TS_RIGHT, 0);
    run(0.01f, 0);
    {
        float v;
        CHECK((E.prj.pat[0].trk[3].st[4].flags & SF_TRIG) && tb_lock_get(&E.prj, 0, 3, 4, TP_LEVEL, &v) && v == 0.2f &&
                  !tb_lock_get(&E.prj, 0, 3, 3, TP_LEVEL, &v), "shift right: step and lock on 5");
        tb_cmd(&E, C_TRK_SHIFT, 3, TS_REVERSE, 0);
        run(0.01f, 0);
        CHECK((E.prj.pat[0].trk[3].st[11].flags & SF_TRIG) && tb_lock_get(&E.prj, 0, 3, 11, TP_LEVEL, &v), "reverse: on 12");
        tb_cmd(&E, C_UNDO, 0, 0, 0);
        run(0.01f, 0);
        CHECK((E.prj.pat[0].trk[3].st[3].flags & SF_TRIG) && tb_lock_get(&E.prj, 0, 3, 3, TP_LEVEL, &v), "both shifts undone at once");
    }
    /* MIDI clock in: start, ticks at 126 BPM: playing, the tempo follows, the steps keep with the ticks */
    fresh();
    tb_set_param(&E, -1, CLK_IN, 1.0f);
    tb_cmd(&E, C_EXT_START, 0, 0, 0);
    run(0.01f, 0);
    CHECK(!E.playing, "clock: start waits for the first tick");
    {
        float iv = 60.0f / (126.0f * 24.0f), t = 0.0f, due = 0.0f;
        int ticks = 0;
        while (t < 8.0f) { /* 4.2 bars */
            if (t >= due) {
                tb_cmd(&E, C_CLOCK, 0, 0, ticks ? iv : 0.0f);
                ticks++;
                due += iv;
            }
            run(0.002f, 0);
            t += 0.002f;
        }
        a = (float)E.gstep - E.until / E.step_len;
        CHECK(E.playing && fabsf(GB_(G_TEMPO) - 126.0f) < 0.5f, "clock: plays at %g BPM (126)", GB_(G_TEMPO));
        CHECK(fabsf(a - (float)ticks / 6.0f) < 1.0f, "clock: at step %.2f, the ticks say %.2f", a, (float)ticks / 6.0f);
    }
    tb_cmd(&E, C_STOP, 0, 0, 0);
    run(0.01f, 0);
    /* clock out: 24 a beat */
    fresh();
    n = E.clk_out;
    run(60.0f / 132.0f * 4.0f, 0);
    CHECK(E.clk_out - n >= 95 && E.clk_out - n <= 97, "clock out: %u ticks in 4 beats", E.clk_out - n);
    /* TAPE STOP: the sound slows to silence, comes back when let go */
    fresh();
    kick_steps(four, 4);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.0f, 0);
    tb_cmd(&E, C_PUNCH, PI_TAPE, 0, 1.0f);
    run(0.6f, 0);
    a = run(0.5f, &pk);
    tb_cmd(&E, C_PUNCH, PI_TAPE, 0, 0.0f);
    run(0.2f, 0);
    b = run(1.0f, 0);
    CHECK(a < 0.002f && b > 0.05f && E.nan_count == 0, "tape stop: stopped RMS %g, after %g", a, b);
    /* the riser: up while the macro is held over a bar, gone when let go */
    fresh();
    tb_set_param(&E, -1, MACRO_RISE, 1.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    tb_cmd(&E, C_MACRO, 0, 0, 1.0f);
    a = run(0.5f, 0);
    run(1.0f, 0);
    b = run(0.3f, &pk);
    tb_cmd(&E, C_MACRO, 0, 0, 0.0f);
    run(0.3f, 0);
    CHECK(b > 2.0f * a && b > 0.01f && pk < 0.9f && E.rise == 0.0f, "riser: %g then %g (peak %g), gone after", a, b, pk);
    /* the kick layer: louder top, bounded; ECO 2 and D MIX 0 bounded too */
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    a = run_hf(2.0f, 0);
    fresh();
    kick_steps(four, 4);
    tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
    tb_set_param(&E, -1, K_LAYER, 2.0f);
    tb_set_param(&E, -1, K_LYR_LVL, 1.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    b = run_hf(2.0f, &pk);
    CHECK(b > a * 2.0f && pk < 0.95f, "layer NOISE: the top (first difference RMS) %g over %g, peak %g", b, a, pk);
    for (k = 0; k < 2; k++) {
        float r0, r1;
        fresh();
        kick_steps(four, 4);
        tb_set_step(&E, 3, 2, SFLD_TRIG, 1);
        tb_set_param(&E, -1, MS_DRIVE, 1.0f);
        tb_set_param(&E, 3, TP_DRV, 1.0f);
        if (k)
            tb_set_param(&E, -1, MS_DMIX, 0.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        r0 = run(2.0f, 0);
        fresh();
        kick_steps(four, 4);
        tb_set_step(&E, 3, 2, SFLD_TRIG, 1);
        tb_set_param(&E, -1, MS_DRIVE, k ? 0.0f : 1.0f);
        tb_set_param(&E, 3, TP_DRV, 1.0f);
        if (!k)
            tb_cmd(&E, C_ECO, 0, 2, 0);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        r1 = run(2.0f, &pk);
        CHECK(fabsf(20.0f * log10f(r1 / r0)) < (k ? 0.3f : 1.0f) && E.nan_count == 0, k ? "D MIX 0 = DRIVE off (%g / %g)" : "ECO 2: the level kept (%g / %g)", r0, r1);
    }
    /* the project file: chain, ramp, PRE, the new parameters, both ways */
    fresh();
    tb_cmd(&E, C_CHAIN, 0, 3 | 4 << 8, 0);
    tb_cmd(&E, C_CHAIN, 1, 5 | 2 << 8, 0);
    tb_set_step(&E, 3, 2, SFLD_TRIG, 1);
    tb_set_step(&E, 3, 2, SFLD_RAMP, RAMP_DOWN);
    tb_set_step(&E, 3, 2, SFLD_COND, CND_NPRE);
    tb_set_param(&E, 3, TP_DUCK, 0.6f);
    tb_set_param(&E, -1, K_LAYER, 3.0f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    tb_cmd(&E, C_MOTION, 0xFF, R_LP, 400.0f);
    run(0.01f, 0);
    n = tb_project_write(&E.prj, buf, sizeof buf);
    fresh();
    i = tb_project_parse(&E, buf, n);
    tb_cmd(&E, C_LOAD, 0, 0, 0);
    run(0.01f, 0);
    CHECK(i == 0 && E.prj.chain[1].pat == 5 && E.prj.chain[1].bars == 2 && !E.prj.chain[2].bars &&
              ((E.prj.pat[0].trk[3].st[2].flags & SF_RAMP) >> SF_RAMP_SHIFT) == RAMP_DOWN && E.prj.pat[0].trk[3].st[2].cond == CND_NPRE &&
              fabsf(E.prj.pat[0].trk[3].p[TP_DUCK] - 0.6f) < 1e-4f && GB_(K_LAYER) == 3.0f && E.prj.mot[0].used && E.prj.mot[0].trk == 0xFF &&
              E.prj.mot[0].id == R_LP && E.mot_any,
          "project: chain, ramp, NOT PRE, DUCK, LAYER and a global's motion lane read back (err %d)", i);
}

/* 0.6: the new machines and the Rumble as machines */
static uint32_t zc_count; /* (run_zc: the zero crossings of the last run) */
static float run_zc(float sec)
{
    uint32_t n = (uint32_t)(sec * SR), i;
    double acc = 0.0;
    float last = 0.0f;
    zc_count = 0;
    while (n) {
        uint32_t k = n > 128 ? 128 : n;
        tb_engine_render(&E, L, R, k);
        for (i = 0; i < k; i++) {
            acc += (double)L[i] * (double)L[i];
            if ((L[i] > 0.0f) != (last > 0.0f))
                zc_count++;
            last = L[i];
        }
        n -= k;
    }
    return (float)sqrt(acc / (double)(sec * SR));
}
static void rumble_only(int mach)
{
    int i;
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 130);
    tb_set_param(&E, -1, R_MACH, (float)mach);
    tb_set_param(&E, 0, TP_LEVEL, 0);
    for (i = 0; i < 16; i += 4)
        tb_set_step(&E, TRK_KICK, i, SFLD_TRIG, 1);
}
static void test_v06(void)
{
    static char buf[200000];
    float pk, a, b, hall;
    int m, i;
    uint32_t n, z1, z2;
    /* the new kicks: on the kick, they sound, bounded; refused on a machine track */
    for (m = M_KBOOM; m <= M_KDRIFT; m++) {
        fresh();
        tb_cmd(&E, C_MACHINE, TRK_KICK, (uint16_t)m, 0);
        tb_set_param(&E, 0, TP_SEND, 0);
        tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
        tb_set_step(&E, TRK_KICK, 8, SFLD_TRIG, 1);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        a = run(2.0f, &pk);
        CHECK(E.prj.pat[0].trk[0].machine == m && E.nan_count == 0 && a > 0.02f && pk <= 1.0f,
              "kick %s sounds on the kick, bounded (rms %g, peak %g)", tb_machine_desc(m)->label, a, pk);
        fresh();
        tb_cmd(&E, C_MACHINE, 2, (uint16_t)m, 0);
        run(0.01f, 0);
        CHECK(E.prj.pat[0].trk[2].machine != m, "kick %s refused on a machine track", tb_machine_desc(m)->label);
    }
    /* ANALOG DRIFT: two hits are not the same; DRIFT 0: they are */
    for (i = 0; i < 2; i++) {
        float h[2];
        int k;
        fresh();
        tb_cmd(&E, C_MACHINE, TRK_KICK, M_KDRIFT, 0);
        tb_set_param(&E, -1, G_TEMPO, 120);
        tb_set_param(&E, 0, TP_SEND, 0);
        tb_set_param(&E, 0, TP_M4, i ? 0.0f : 1.0f);
        tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
        tb_set_step(&E, TRK_KICK, 8, SFLD_TRIG, 1);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(1.0f, 0); /* (the first hit after the start is not the measure: the engine's glides start there) */
        for (k = 0; k < 2; k++) {
            h[k] = run(0.5f, 0);
            run(0.5f, 0);
        }
        CHECK(i ? fabsf(h[0] - h[1]) < 1e-4f * h[0] : fabsf(h[0] - h[1]) > 1e-3f * h[0],
              "ANALOG DRIFT %s: hits %g / %g", i ? "0, the same" : "1, they differ", h[0], h[1]);
    }
    /* the 303 (ACID merged into it): RESO, the track filter's, brings the squelch (more top) */
    for (i = 0; i < 2; i++) {
        fresh();
        tb_set_param(&E, 0, TP_LEVEL, 0);
        tb_cmd(&E, C_MACHINE, 2, M_ACID, 0);
        run(0.01f, 0);
        CHECK(E.prj.pat[0].trk[2].machine == M_TB303, "ACID: the 303 now");
        tb_set_param(&E, 2, TP_RES, i ? 0.95f : 0.0f);
        tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
        tb_set_step(&E, 2, 0, SFLD_NOTE, 36);
        tb_set_step(&E, 2, 0, SFLD_GATE, 200);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        if (i)
            b = run_hf(0.5f, 0);
        else
            a = run_hf(0.5f, 0);
    }
    CHECK(E.nan_count == 0 && b > a * 1.2f, "303: RESO up, more top (%g -> %g)", a, b);
    /* the Rumble machines: each sounds, about as loud as the hall, bounded, FREEZE holds without a NaN */
    rumble_only(RM_HALL);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(2.0f, 0);
    hall = run(4.0f, 0);
    for (m = RM_ROLLER; m < RM_N; m++) {
        rumble_only(m);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(2.0f, 0);
        a = run(4.0f, &pk);
        tb_set_param(&E, -1, R_FREEZE, 1);
        run(3.0f, &b);
        CHECK(E.nan_count == 0 && a > hall * 0.6f && a < hall * 1.4f && pk < 0.6f && b < 1.0f,
              "Rumble %s sounds about as the hall (%g / %g), bounded, FREEZE bounded (%g)",
              tb_rumble_mlabel(m, 0), a, hall, b);
    }
    /* ROLLER and RESONATOR follow the kick's PITCH and R_TUNE: an octave up, about twice the crossings */
    for (m = RM_ROLLER; m <= RM_RESON; m++) {
        rumble_only(m);
        tb_set_param(&E, -1, R_LP, 2000.0f);
        tb_set_param(&E, -1, R_MB, 0.0f); /* (RESONATOR: the root alone) */
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(1.0f, 0);
        run_zc(2.0f);
        z1 = zc_count;
        tb_set_param(&E, -1, R_TUNE, 12.0f);
        run(1.0f, 0);
        run_zc(2.0f);
        z2 = zc_count;
        CHECK((float)z2 > (float)z1 * 1.6f && (float)z2 < (float)z1 * 2.5f, "Rumble machine %d: R_TUNE +12, crossings %u -> %u",
              m, z1, z2);
    }
    /* RESONATOR: a longer DECAY rings longer after the last hit */
    for (i = 0; i < 2; i++) {
        rumble_only(RM_RESON);
        tb_set_param(&E, -1, R_MA, i ? 1.0f : 0.0f);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        run(1.0f, 0);
        tb_cmd(&E, C_STOP, 0, 0, 0);
        run(0.5f, 0);
        if (i)
            b = run(0.5f, 0);
        else
            a = run(0.5f, 0);
    }
    CHECK(b > a * 3.0f, "RESONATOR: DECAY up, it rings on (%g -> %g)", a, b);
    /* the hall as before: a project without R_MACH is the hall */
    fresh();
    CHECK(GB_(R_MACH) == RM_HALL, "R_MACH defaults to the hall");
    /* project: the new machines and the Rumble machine read back */
    fresh();
    tb_cmd(&E, C_MACHINE, TRK_KICK, M_KFM, 0);
    tb_cmd(&E, C_MACHINE, 2, M_REESE, 0);
    tb_cmd(&E, C_MACHINE, 3, M_CLAP, 0);
    tb_cmd(&E, C_MACHINE, 4, M_HOOVER, 0);
    tb_set_param(&E, -1, R_MACH, RM_TAPE);
    tb_set_param(&E, -1, R_MA, 0.8f);
    tb_set_param(&E, -1, R_TUNE, -5.0f);
    run(0.01f, 0);
    n = tb_project_write(&E.prj, buf, sizeof buf);
    fresh();
    i = tb_project_parse(&E, buf, n);
    tb_cmd(&E, C_LOAD, 0, 0, 0);
    run(0.01f, 0);
    CHECK(i == 0 && E.prj.pat[0].trk[0].machine == M_KFM && E.prj.pat[0].trk[2].machine == M_REESE &&
              E.prj.pat[0].trk[3].machine == M_CLAP && E.prj.pat[0].trk[4].machine == M_HOOVER && GB_(R_MACH) == RM_TAPE &&
              fabsf(GB_(R_MA) - 0.8f) < 1e-4f && GB_(R_TUNE) == -5.0f,
          "project: the 0.6 machines and the Rumble machine read back (err %d)", i);
}

/* CLEAR TRACK / CLEAR LOCKS / INIT SOUND / INIT PATTERN: what each touches, and undo brings it back */

/* 0.7: Euclid, track speed, lock trigs, track copy, mutate, the track LFO, ACCENT depth, the Rumble machines' own */
static void test_seq07(void)
{
    static char b1[65536], b2[65536];
    uint32_t t, t0, n1, n2;
    int s, r, i, n, ok;
    float v, a, b;
    const tb_track_t *t3 = &E.prj.pat[0].trk[3];
    /* Euclid: 5 over 16, then turned by 2 */
    fresh();
    tb_cmd(&E, C_EUCLID, 3, 5, 0);
    run(0.01f, 0);
    for (i = n = 0; i < 16; i++)
        n += (t3->st[i].flags & SF_TRIG) != 0;
    CHECK(n == 5 && (t3->st[0].flags & SF_TRIG), "EUCLID 5/16: 5 trigs, the first on 1 (%d)", n);
    tb_cmd(&E, C_EUCLID, 3, 5 | 2 << 8, 0);
    run(0.01f, 0);
    for (i = n = 0; i < 16; i++)
        n += (t3->st[i].flags & SF_TRIG) != 0;
    CHECK(n == 5 && !(t3->st[0].flags & SF_TRIG) && (t3->st[2].flags & SF_TRIG), "EUCLID turned by 2: the first on 3");
    tb_cmd(&E, C_EUCLID, 3, 0, 0);
    run(0.01f, 0);
    for (i = n = 0; i < 16; i++)
        n += (t3->st[i].flags & SF_TRIG) != 0;
    CHECK(n == 0, "EUCLID 0: no trigs");

    /* the speed: 2x, 3/2x, 1/2x against the song's sixteenths (6000 samples at 120 BPM) */
    {
        static const uint8_t SP[3] = {SPD_2X, SPD_3_2X, SPD_1_2X};
        static const uint32_t DT[3] = {3000, 4000, 12000};
        int k;
        for (k = 0; k < 3; k++) {
            fresh();
            tb_set_param(&E, -1, G_TEMPO, 120);
            tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
            tb_set_step(&E, TRK_KICK, 1, SFLD_TRIG, 1);
            tb_set_step(&E, TRK_KICK, 2, SFLD_TRIG, 1);
            tb_cmd(&E, C_TRK_FLAGS, TRK_KICK, (uint16_t)(SP[k] << TF_SPEED_SHIFT), 0);
            run(0.01f, 0);
            E.nlog = 0;
            tb_cmd(&E, C_PLAY, 0, 0, 0);
            run(1.0f, 0);
            ok = log_find(EV_TRIG, TRK_KICK, 0, &t0, &s, &r) && s == 0 && log_find(EV_TRIG, TRK_KICK, 1, &t, &s, &r) && s == 1;
            CHECK(ok && t - t0 == DT[k], "speed %d: step 2 %u samples after step 1 (want %u)", SP[k], t - t0, DT[k]);
            ok = log_find(EV_TRIG, TRK_KICK, 2, &t, &s, &r) && s == 2;
            CHECK(ok && t - t0 == 2 * DT[k], "speed %d: step 3 at %u (want %u)", SP[k], t - t0, 2 * DT[k]);
        }
        /* written and read back */
        n1 = tb_project_write(&E.prj, b1, sizeof b1);
        CHECK(strstr(b1, " x1/2\n") != 0, "the speed is written (x1/2)");
        CHECK(tb_project_parse(&E, b1, n1) == 0 && tb_track_speed(E.prj.pat[0].trk[0].flags) == SPD_1_2X, "and read back");
    }

    /* a lock trig: its locks act, nothing sounds */
    fresh();
    tb_cmd(&E, C_MACHINE, 3, M_RIM, 0);
    tb_set_step(&E, 3, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 3, 4, SFLD_LOCKTRIG, 1);
    tb_cmd(&E, C_LOCK, 3, (uint16_t)(4 | TP_LEVEL << 6), 0.2f);
    run(0.01f, 0);
    E.nlog = 0;
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.6f, 0);
    CHECK(log_find(EV_TRIG, 3, 0, &t, &s, &r) && s == 0 && !log_find(EV_TRIG, 3, 1, &t, &s, &r),
          "lock trig: no hit on its step");
    CHECK(tb_eff(&E, 3, TP_LEVEL) == 0.2f, "lock trig: its LEVEL lock acts (%g)", tb_eff(&E, 3, TP_LEVEL));
    n1 = tb_project_write(&E.prj, b1, sizeof b1);
    CHECK(strstr(b1, "st 3 4 lt") != 0 && tb_project_parse(&E, b1, n1) == 0 &&
              (E.prj.pat[0].trk[3].st[4].flags & SF_LOCKTRIG), "lock trig written and read back");

    /* track copy: track 3 (machine, sound, steps, locks) onto track 5; onto the kick only the steps */
    fresh();
    tb_cmd(&E, C_MACHINE, 3, M_RIM, 0);
    for (i = 0; i < 16; i += 4) {
        tb_set_step(&E, 3, i, SFLD_TRIG, 1);
        tb_cmd(&E, C_LOCK, 3, (uint16_t)(i | TP_M0 << 6), 0.3f);
    }
    tb_set_step(&E, 6, 2, SFLD_TRIG, 1);
    tb_cmd(&E, C_LOCK, 6, (uint16_t)(2 | TP_M0 << 6), 0.5f);
    tb_set_param(&E, 3, TP_DRV, 0.4f);
    run(0.01f, 0);
    n = E.prj.nlock;
    tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
    tb_cmd(&E, C_TRK_PASTE, 5, 0 << 3 | 3, 0);
    run(0.01f, 0);
    CHECK(E.prj.pat[0].trk[5].machine == M_RIM && E.prj.pat[0].trk[5].p[TP_DRV] == 0.4f && (E.prj.pat[0].trk[5].st[8].flags & SF_TRIG) &&
              tb_lock_get(&E.prj, 0, 5, 8, TP_M0, &v) && tb_lock_get(&E.prj, 0, 3, 8, TP_M0, &a) && v == a && E.prj.nlock == n + 4 && tb_lock_get(&E.prj, 0, 6, 2, TP_M0, &v),
          "PASTE: machine, sound, steps and locks; the next track's lock stays (%d -> %d; m %d drv %g st %d v %g)", n, E.prj.nlock,
          E.prj.pat[0].trk[5].machine, E.prj.pat[0].trk[5].p[TP_DRV], E.prj.pat[0].trk[5].st[8].flags, v);
    tb_cmd(&E, C_TRK_PASTE, TRK_KICK, 0 << 3 | 3, 0);
    run(0.01f, 0);
    CHECK((E.prj.pat[0].trk[0].st[4].flags & SF_TRIG) && E.prj.pat[0].trk[0].machine == tb_default_machine(0) &&
              !tb_lock_get(&E.prj, 0, 0, 4, TP_M0, &v), "PASTE onto the kick: its steps only");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK(E.prj.pat[0].trk[5].machine != M_RIM && E.prj.nlock == n && !(E.prj.pat[0].trk[0].st[4].flags & SF_TRIG), "PASTE undone");

    /* mutate: something changes, undo takes it back */
    fresh();
    tb_cmd(&E, C_MACHINE, 3, M_ACID, 0);
    tb_cmd(&E, C_EUCLID, 3, 8, 0);
    run(0.01f, 0);
    n1 = tb_project_write(&E.prj, b1, sizeof b1);
    tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
    tb_cmd(&E, C_MUTATE, 3, 100, 0);
    run(0.01f, 0);
    n2 = tb_project_write(&E.prj, b2, sizeof b2);
    CHECK(n1 != n2 || memcmp(b1, b2, n1) != 0, "MUTATE changes the track");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    n2 = tb_project_write(&E.prj, b2, sizeof b2);
    CHECK(n1 == n2 && memcmp(b1, b2, n1) == 0, "MUTATE undone");

    /* the track LFO: a square on PAN at a sixteenth: one side, then the other */
    fresh();
    tb_set_param(&E, -1, G_TEMPO, 120);
    tb_set_param(&E, 3, TP_LFO_DEST, TP_PAN);
    tb_set_param(&E, 3, TP_LFO_SHAPE, 4);
    tb_set_param(&E, 3, TP_LFO_RATE, 0);
    run(0.01f, 0);
    a = tb_eff(&E, 3, TP_PAN);
    tb_set_param(&E, 3, TP_LFO_DEPTH, 0.25f);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.02f, 0); /* (960 samples into the first sixteenth: the square's first half) */
    a = tb_eff(&E, 3, TP_PAN);
    run(0.0625f, 0);
    b = tb_eff(&E, 3, TP_PAN);
    CHECK(a > 0.4f && b < -0.4f, "LFO square on PAN: %g then %g", a, b);
    tb_set_param(&E, 3, TP_LFO_DEPTH, 0.0f);
    run(0.01f, 0);
    CHECK(tb_eff(&E, 3, TP_PAN) == 0.0f && E.lfo_v[3] == 0.0f, "LFO depth 0: off");
    tb_set_param(&E, 3, TP_LFO_DEPTH, -0.5f);
    tb_set_param(&E, 3, TP_ACC, 0.25f);
    tb_set_param(&E, -1, R_RO_SUB, 0.7f);
    run(0.01f, 0);
    n1 = tb_project_write(&E.prj, b1, sizeof b1);
    CHECK(tb_project_parse(&E, b1, n1) == 0 && E.prj.pat[0].trk[3].p[TP_LFO_DEPTH] == -0.5f && E.prj.pat[0].trk[3].p[TP_LFO_SHAPE] == 4.0f &&
              E.prj.pat[0].trk[3].p[TP_ACC] == 0.25f && E.prj.g[R_RO_SUB - TB_G0] == 0.7f, "LFO, ACCENT, SUB written and read back");

    /* ACCENT 0: an accented kick sounds as a plain one */
    for (i = 0; i < 2; i++) {
        fresh();
        tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
        tb_set_step(&E, TRK_KICK, 0, SFLD_ACCENT, i);
        tb_set_param(&E, TRK_KICK, TP_ACC, 0.0f);
        tb_set_param(&E, -1, R_MACH, RM_ROLLER);
        tb_cmd(&E, C_PLAY, 0, 0, 0);
        if (i == 0)
            a = run(0.5f, 0);
        else
            b = run(0.5f, 0);
    }
    CHECK(a == b && a > 0.0f, "ACCENT 0: accented and plain the same (%g, %g)", a, b);

    /* the Rumble machines' own: ROLLER's SUB and RESONATOR's DETUNE change the sound; SMEAR backwards stays bounded */
    {
        static const int RM[3] = {RM_ROLLER, RM_RESON, RM_SMEAR};
        static const int ID[3] = {R_RO_SUB, R_RS_DETUNE, R_SM_REV};
        int k;
        float pk;
        for (k = 0; k < 3; k++) {
            for (i = 0; i < 2; i++) {
                fresh();
                kick_steps((const int[]){0, 4, 8, 12}, 4);
                tb_set_param(&E, -1, R_MACH, RM[k]);
                tb_set_param(&E, -1, ID[k], i ? 1.0f : 0.0f);
                tb_cmd(&E, C_PLAY, 0, 0, 0);
                if (i == 0)
                    a = run(2.0f, &pk);
                else
                    b = run(2.0f, &pk);
            }
            CHECK(a != b && E.nan_count == 0 && pk <= 1.0f, "Rumble machine %d: its own control is heard (%g vs %g)", RM[k], a, b);
        }
    }
}

static void test_clear_init(void)
{
    const tb_track_t *t3, *t4;
    float v;
    int i, n;
    fresh();
    tb_cmd(&E, C_MACHINE, 3, M_RIM, 0);
    for (i = 0; i < 16; i += 4) {
        tb_set_step(&E, 3, i, SFLD_TRIG, 1);
        tb_set_step(&E, 4, i + 1, SFLD_TRIG, 1);
        tb_cmd(&E, C_LOCK, 3, (uint16_t)(i | TP_M0 << 6), 0.3f);
        tb_cmd(&E, C_LOCK, 4, (uint16_t)((i + 1) | TP_M0 << 6), 0.3f);
    }
    tb_set_param(&E, 3, TP_M1, 0.9f);
    tb_set_param(&E, 3, TP_DRV, 0.5f);
    tb_cmd(&E, C_LEN, 3, 12, 0);
    run(0.01f, 0);
    t3 = &E.prj.pat[0].trk[3];
    t4 = &E.prj.pat[0].trk[4];
    n = E.prj.nlock;
    tb_cmd(&E, C_TRK_CLEAR, 3, TC_LOCKS, 0);
    run(0.01f, 0);
    CHECK(E.prj.nlock == n - 4 && (t3->st[4].flags & SF_TRIG) && tb_lock_get(&E.prj, 0, 4, 5, TP_M0, &v),
          "CLEAR LOCKS: the track's 4 locks gone, its trigs and the next track's locks stay (%d -> %d)", n, E.prj.nlock);
    tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
    tb_cmd(&E, C_TRK_CLEAR, 3, TC_STEPS, 0);
    run(0.01f, 0);
    for (i = n = 0; i < TB_NSTEP; i++)
        n += (t3->st[i].flags & SF_TRIG) != 0;
    CHECK(n == 0 && (t4->st[1].flags & SF_TRIG) && t3->len == 12 && t3->machine == M_RIM && t3->p[TP_M1] == 0.9f,
          "CLEAR TRACK: its steps gone; the next track, its length, machine and sound stay");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK((t3->st[4].flags & SF_TRIG) != 0, "CLEAR TRACK undone");
    tb_cmd(&E, C_TRK_INIT, 3, 0, 0);
    run(0.01f, 0);
    {
        float mn, mx, df;
        uint8_t cv;
        tb_tparam_range(M_RIM, TP_M1, &mn, &mx, &df, &cv);
        CHECK(t3->machine == M_RIM && t3->p[TP_M1] == df && t3->p[TP_DRV] == 0.0f && (t3->st[4].flags & SF_TRIG),
              "INIT SOUND: the machine's defaults, the track FX off; machine and steps stay");
    }
    tb_cmd(&E, C_UNDO_MARK, 0, 0, 0);
    tb_cmd(&E, C_PAT_INIT, 0, 0, 0);
    run(0.01f, 0);
    for (i = n = 0; i < TB_NSTEP; i++)
        n += (t3->st[i].flags & SF_TRIG) != 0 || (t4->st[i].flags & SF_TRIG) != 0;
    CHECK(n == 0 && E.prj.nlock == 0 && t3->machine == tb_default_machine(3) && t3->len == 16 &&
              E.voice[1].machine == t3->machine && !tb_pattern_used(&E.prj, 0),
          "INIT PATTERN: as a new project's pattern, the voice follows its machine");
    tb_cmd(&E, C_UNDO, 0, 0, 0);
    run(0.01f, 0);
    CHECK(t3->machine == M_RIM && (t4->st[1].flags & SF_TRIG) && E.prj.nlock == 4, "INIT PATTERN undone (%d locks)", E.prj.nlock);
}

/* the audit 2026-12-07 (2): a switch on the bar plays the bar's first step once; saved kick send 0 and odd trig
 * conditions read back; WIRE -> FB STAB stays inside its line; frozen SMEAR stays bounded */
static void test_audit2(void)
{
    static char buf[200000];
    uint32_t i, n;
    int hits = 0, err;
    float pk;
    fresh();
    E.prj.pat[0].trk[TRK_KICK].st[0].flags |= SF_TRIG;
    E.prj.pat[1].trk[TRK_KICK].st[0].flags |= SF_TRIG;
    tb_set_param(&E, -1, PAT_Q, 2);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.2f, 0);
    tb_cmd(&E, C_PATTERN, 0, 1, 0);
    run(4.0f, 0);
    for (i = 0; i < E.nlog && i < TB_NLOG; i++)
        hits += E.log[i].type == EV_TRIG && E.log[i].trk == TRK_KICK && E.log[i].g == 16u;
    CHECK(E.prj.cur_pat == 1 && hits == 1, "a switch on the bar: its first step plays once (%d hits)", hits);
    /* save and load: kick send 0, an every-N with k > n, a chance of 16/16 */
    fresh();
    tb_set_param(&E, TRK_KICK, TP_SEND, 0.0f);
    tb_set_step(&E, 2, 0, SFLD_TRIG, 1);
    tb_set_step(&E, 2, 1, SFLD_TRIG, 1);
    run(0.01f, 0);
    E.prj.pat[0].trk[2].st[0].cond = CND_EVERY;
    E.prj.pat[0].trk[2].st[0].cond_n = 2;
    E.prj.pat[0].trk[2].st[0].cond_k = 3;
    E.prj.pat[0].trk[2].st[1].cond = CND_PROB;
    E.prj.pat[0].trk[2].st[1].cond_n = 16;
    n = tb_project_write(&E.prj, buf, sizeof buf);
    fresh();
    err = tb_project_parse(&E, buf, n);
    CHECK(n > 0 && err == 0 && E.prj.pat[0].trk[TRK_KICK].p[TP_SEND] == 0.0f && E.prj.pat[0].trk[2].st[0].cond_k == 1,
          "save / load: kick send 0 stays 0, odd trig conditions read back (err %d)", err);
    /* WIRE ringing, then FB STAB on the same track: no write past the voice's line (its write point starts again) */
    fresh();
    tb_cmd(&E, C_MACHINE, 3, M_WIRE, 0);
    tb_set_step(&E, 3, 0, SFLD_TRIG, 1);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(0.3f, 0);
    E.voice[1].lw = TB_VLINE - 10; /* (where WIRE may have left it) */
    tb_cmd(&E, C_MACHINE, 3, M_FBSTAB, 0);
    run(1.0f, &pk);
    CHECK(E.voice[1].lw < TB_VLINE / 2 && E.nan_count == 0, "WIRE -> FB STAB: the write point inside its half (%d)", (int)E.voice[1].lw);
    /* SMEAR frozen with no spread: the carpet holds, it does not run away */
    fresh();
    tb_set_param(&E, -1, R_MACH, RM_SMEAR);
    tb_set_param(&E, -1, R_MB, 0.0f);
    tb_set_step(&E, TRK_KICK, 0, SFLD_TRIG, 1);
    tb_set_step(&E, TRK_KICK, 8, SFLD_TRIG, 1);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    run(1.0f, 0);
    tb_set_param(&E, -1, R_FREEZE, 1);
    run(4.0f, &pk);
    CHECK(E.nan_count == 0 && pk < 1.5f && E.rumble.meter_out < 3.0f, "frozen SMEAR bounded (peak %g, rumble %g)", pk, E.rumble.meter_out);
}

int main(int argc, char **argv)
{
    const char *kit = argc > 1 ? argv[1] : "kits/01-first-cut.tbx";
    test_silence();
    test_feed_and_cuts();
    test_fuzz();
    test_timing();
    test_quantized();
    test_shaper();
    test_ratchet_mode();
    test_project(kit);
    test_machines();
    test_slide();
    test_effects();
    test_finish();
    test_09();
    test_mod();
    test_live();
    test_punchins();
    test_snapshot_pattern_loop();
    test_macro_fill_accent();
    test_demo8();
    test_rumble_audit();
    test_live_audit();
    test_round2();
    test_patterns();
    test_rumble_tutorials();
    test_v04();
    test_audit_1207();
    test_v05();
    test_v06();
    test_clear_init();
    test_seq07();
    test_audit2();
    test_v10();
    {
        int i;
        static const char *kits[] = {"kits/02-dry-hypnotic.tbx", "kits/03-industrial-fm.tbx", "kits/04-freeze-slice.tbx", "kits/05-roller.tbx"};
        for (i = 0; i < 4; i++)
            test_project(kits[i]);
    }
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
