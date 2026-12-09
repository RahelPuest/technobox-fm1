/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
#include <stddef.h>
#include "tb_engine.h"

static tb_snap_t g_snap;          /* one engine per program: the snapshot, the undo history and the FX delay's line */
static uint8_t g_uh[TB_UNDO_BYTES];
static int16_t g_fx[TB_FX_MAX];  /* (on the FM-1 in .bss) */

static void e_zero(void *p, uint32_t n)
{
    char *b = (char *)p;
    while (n--)
        *b++ = 0;
}
static void e_copy(void *d, const void *s, uint32_t n)
{
    char *a = (char *)d;
    const char *b = (const char *)s;
    while (n--)
        *a++ = *b++;
}

/* ---------------------------------------------------------------- project --- */
static void step_clear(tb_step_t *s)
{
    e_zero(s, sizeof *s);
    s->note = 36;
    s->gate = 50;
    s->ratchet = 1;
}

/* ------------------------------------------------------------------ locks --- */
/* the first lock at or after (key, id) */
static int lk_lower(const tb_project_t *p, int key, int id)
{
    int lo = 0, hi = p->nlock;
    int32_t k = key << 8 | id;
    while (lo < hi) {
        int mid = (lo + hi) >> 1;
        if (((int32_t)p->lock[mid].key << 8 | p->lock[mid].id) < k)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}
static void lk_remove(tb_project_t *p, int a, int b) /* [a, b) */
{
    int i, n = b - a;
    if (n <= 0)
        return;
    for (i = a; i + n < p->nlock; i++)
        p->lock[i] = p->lock[i + n];
    p->nlock = (uint16_t)(p->nlock - n);
}
static int lk_open(tb_project_t *p, int at, int n) /* room for n at at; returns how many fit */
{
    int i;
    if (n > TB_NLOCKS - p->nlock)
        n = TB_NLOCKS - p->nlock;
    if (n <= 0)
        return 0;
    for (i = p->nlock - 1; i >= at; i--)
        p->lock[i + n] = p->lock[i];
    p->nlock = (uint16_t)(p->nlock + n);
    return n;
}
int tb_step_locks(const tb_project_t *p, int pat, int trk, int step, uint8_t *id, float *v)
{
    int key = tb_lock_key(pat, trk, step), i = lk_lower(p, key, 0), n = 0;
    for (; i < p->nlock && p->lock[i].key == key && n < TB_NLOCK; i++, n++) {
        id[n] = p->lock[i].id;
        v[n] = p->lock[i].v;
    }
    return n;
}
int tb_lock_get(const tb_project_t *p, int pat, int trk, int step, int id, float *v)
{
    int key = tb_lock_key(pat, trk, step), i = lk_lower(p, key, id);
    if (i < p->nlock && p->lock[i].key == key && p->lock[i].id == id) {
        *v = p->lock[i].v;
        return 1;
    }
    return 0;
}
int tb_lock_put(tb_project_t *p, int pat, int trk, int step, int id, float v)
{
    int key = tb_lock_key(pat, trk, step), i = lk_lower(p, key, id), a = lk_lower(p, key, 0), b = lk_lower(p, key + 1, 0);
    if (i < p->nlock && p->lock[i].key == key && p->lock[i].id == id) {
        p->lock[i].v = v;
        return 1;
    }
    if (b - a >= TB_NLOCK || !lk_open(p, i, 1))
        return 0;
    p->lock[i].key = (uint16_t)key;
    p->lock[i].id = (uint8_t)id;
    p->lock[i].pad = 0;
    p->lock[i].v = v;
    return 1;
}
void tb_lock_del(tb_project_t *p, int pat, int trk, int step, int id)
{
    int key = tb_lock_key(pat, trk, step);
    if (id < 0) {
        lk_remove(p, lk_lower(p, key, 0), lk_lower(p, key + 1, 0));
    } else {
        int i = lk_lower(p, key, id);
        if (i < p->nlock && p->lock[i].key == key && p->lock[i].id == id)
            lk_remove(p, i, i + 1);
    }
}
static void pat_range(const tb_project_t *p, int pat, int *a, int *b)
{
    *a = lk_lower(p, pat << 9, 0);
    *b = lk_lower(p, (pat + 1) << 9, 0);
}
/* a pattern's locks replaced by a kept set (keys of pattern 0) */
static void lk_restore(tb_project_t *p, int pat, const tb_lock_t *l, int n, int cut)
{
    int a, b, i;
    pat_range(p, pat, &a, &b);
    if (cut && n > 0) /* the set was cut short: only the locks up to its last are replaced, those after it stay */
        b = lk_lower(p, l[n - 1].key | pat << 9, l[n - 1].id + 1);
    lk_remove(p, a, b);
    n = lk_open(p, a, n);
    for (i = 0; i < n; i++) {
        p->lock[a + i] = l[i];
        p->lock[a + i].key = (uint16_t)(l[i].key | pat << 9);
    }
}
/* a pattern's locks into a kept set (as many as it holds) */
static uint16_t lk_keep(const tb_project_t *p, int pat, tb_lock_t *l, uint8_t *cut)
{
    int a, b, i;
    pat_range(p, pat, &a, &b);
    *cut = (uint8_t)(b - a > TB_SNAP_LOCKS);
    for (i = 0; i < b - a && i < TB_SNAP_LOCKS; i++) {
        l[i] = p->lock[a + i];
        l[i].key &= 0x1FF;
    }
    return (uint16_t)i;
}

static void track_machine_defaults(tb_track_t *t, int machine)
{
    t->machine = (uint8_t)machine;
    tb_machine_apply(machine, t->p); /* its eight, its voicing: the track's filter as the machine sounds best from */
}

static void track_defaults(tb_track_t *t, int machine)
{
    int i;
    t->len = 16;
    t->reset_bars = 0;
    t->flags = 0;
    for (i = 0; i < TP_COUNT; i++)
        t->p[i] = tb_param_desc(i)->def; /* the track FX off, the LFO off, accents as they were */
    track_machine_defaults(t, machine);
    for (i = 0; i < TB_NSTEP; i++)
        step_clear(&t->st[i]);
}

/* the default kit on the machine tracks */
static const uint8_t KIT[TB_NTRK] = {M_K909, M_NONE, M_RIM, M_SCRAPE, M_SKIN, M_HATS, M_IMPULSE, M_FBSTAB};

void tb_project_defaults(tb_project_t *p)
{
    int i, k;
    e_zero(p, sizeof *p);
    p->version = TB_PROJECT_VERSION;
    for (i = 0; i < TB_NGLOBAL; i++)
        p->g[i] = tb_param_desc(TB_G0 + i)->def;
    tb_curve_preset(&p->curve[0], SHP_DUCK, 1.0f, 0.04f, 0.55f);
    tb_curve_preset(&p->curve[1], SHP_DOUBLE, 0, 0, 0);
    p->nlock = 0;
    for (k = 0; k < TB_NPAT; k++)
        for (i = 0; i < TB_NTRK; i++) {
            track_defaults(&p->pat[k].trk[i], KIT[i]);
            if (i == TRK_KICK)
                p->pat[k].trk[i].p[TP_SEND] = 0.6f;
        }
}

/* a pattern in use: trigs, locks, or a track not as the default pattern has it */
int tb_pattern_used(const tb_project_t *p, int pat)
{
    int t, i, a, b;
    pat_range(p, pat, &a, &b);
    if (b > a)
        return 1;
    for (t = 0; t < TB_NTRK; t++) {
        const tb_track_t *tr = &p->pat[pat].trk[t];
        tb_track_t d;
        e_zero(&d, sizeof d); /* (the track FX parameters: 0, as tb_project_defaults leaves them) */
        track_defaults(&d, KIT[t]);
        if (t == TRK_KICK)
            d.p[TP_SEND] = 0.6f;
        if (tr->machine != d.machine || tr->len != d.len || tr->reset_bars != d.reset_bars || tr->flags != d.flags)
            return 1;
        for (i = 0; i < TP_COUNT; i++)
            if (tr->p[i] != d.p[i])
                return 1;
        for (i = 0; i < TB_NSTEP; i++) {
            const tb_step_t *s = &tr->st[i];
            if (s->flags || s->note != 36 || s->gate != 50 || s->ratchet != 1 || s->micro || s->cond)
                return 1;
        }
    }
    return 0;
}
uint8_t tb_default_machine(int t) { return KIT[t & 7]; }
/* a track's sound as a new project has it on that machine (the kick's send as the default kit has it) */
static void track_sound_defaults(tb_track_t *t, int trk_i, int machine)
{
    int i;
    for (i = 0; i < TP_COUNT; i++)
        t->p[i] = tb_param_desc(i)->def; /* the track FX off, the LFO off, accents as they were */
    track_machine_defaults(t, machine);
    if (trk_i == TRK_KICK)
        t->p[TP_SEND] = 0.6f;
}

/* ------------------------------------------------------------------ setup --- */
static void rt_reset(tb_engine_t *e)
{
    int t, i;
    for (t = 0; t < TB_NTRK; t++) {
        tb_trkrt_t *r = &e->rt[t];
        for (i = 0; i < TB_NLOCK; i++)
            r->lk_id[i] = 0xFF;
        r->pos = 0;
        r->origin = 0;
        r->pend_mute = 0xFF;
        r->skip_g = 0xFFFFFFFFu;
        r->loops = 0;
        r->acc = 0;
        r->slide_prev = 0;
        r->loop_len = 0;
        r->loop_req = 0xFF;
    }
}

static void update_tempo(tb_engine_t *e)
{
    float bpm = tb_clampf(e->prj.g[G_TEMPO - TB_G0], 20.0f, 400.0f);
    float nl = e->sr * 60.0f / (bpm * 4.0f);
    if (e->step_len > 0.0f && nl != e->step_len)
        e->until *= nl / e->step_len;
    e->step_len = nl;
}

static tb_track_t *trk(tb_engine_t *e, int t) { return &e->prj.pat[e->prj.cur_pat].trk[t]; }
static const tb_track_t *ctrk(const tb_engine_t *e, int t) { return &e->prj.pat[e->prj.cur_pat].trk[t]; }

/* the voices follow the playing pattern's machines (a voice keeps ringing if its machine did not change) */
static void sync_machines(tb_engine_t *e)
{
    int t;
    if (e->kick.machine != ctrk(e, TRK_KICK)->machine)
        tb_kick_set_machine(&e->kick, ctrk(e, TRK_KICK)->machine);
    for (t = 2; t < TB_NTRK; t++)
        if (e->voice[t - 2].machine != ctrk(e, t)->machine) {
            tb_voice_set_machine(&e->voice[t - 2], ctrk(e, t)->machine);
            e->vp_mach[t] = -1; /* its parameters are worked out again */
        }
}

void tb_engine_init(tb_engine_t *e, float sr)
{
    int t;
    e_zero(e, sizeof *e);
    if (sr < 8000.0f)
        sr = 8000.0f;
    if (sr > (float)TB_SR_MAX)
        sr = (float)TB_SR_MAX;
    e->sr = sr;
    e->inv_sr = 1.0f / sr;
    e->fx = g_fx;
    e->snap = &g_snap;
    e->snap->valid = 0;
    e->uh = g_uh;
    e->u_used = e->u_n = e->u_pos = 0;
    e->undo_ok = e->redo_ok = 0;
    e->hum = 0x2545F491u;
    tb_project_defaults(&e->prj);
    tb_kick_init(&e->kick, sr, 0x5EEDu);
    tb_rumble_init(&e->rumble, sr);
    tb_shaper_init(&e->shaper, sr);
    for (t = 0; t < TB_NVOICE; t++)
        tb_voice_init(&e->voice[t], sr, 0x1234u + 977u * (uint32_t)t);
    for (t = 0; t < TB_NTRK; t++)
        e->vp_mach[t] = -1;
    sync_machines(e);
    tb_curve_preset(&e->slice_curve, SHP_SLICE, 0, 0, 0);
    tb_svf_set(&e->band_c, 1100.0f, 1.6f, sr);
    rt_reset(e);
    for (t = 0; t < TB_NTRK; t++)
        e->rt[t].live_note = 36; /* (not in rt_reset: a key held through PLAY keeps its note for the release) */
    update_tempo(e);
    e->master_now = e->prj.g[G_MASTER - TB_G0];
    e->fx_t = e->fx_t_target = 0.3f * sr;
    tb_svf_set(&e->ms_dc_c, 20.0f, 0.707f, sr);
    e->ms_gr = e->ms_gr_t = 1.0f;
    e->fin_gr = e->fin_gr_t = e->fin_push = 1.0f;
    e->lim_hold = e->lim_g = 1.0f;
    e->lim_len = (int32_t)(0.001f * sr);
    if (e->lim_len > TB_LIM_MAX - 2)
        e->lim_len = TB_LIM_MAX - 2;
    e->log_on = 1;
}

void tb_engine_panic(tb_engine_t *e)
{
    int t;
    tb_kick_panic(&e->kick);
    tb_rumble_clear(&e->rumble);
    for (t = 0; t < TB_NVOICE; t++)
        tb_voice_panic(&e->voice[t]);
    e_zero(e->fx, sizeof g_fx);
    e->nev = 0;
}

/* ------------------------------------------------------------- parameters --- */
static int lock_find(const uint8_t *ids, const float *vs, int id, float *v)
{
    int i;
    for (i = 0; i < TB_NLOCK; i++)
        if (ids[i] == (uint8_t)id) {
            *v = vs[i];
            return 1;
        }
    return 0;
}

float tb_param_get(const tb_engine_t *e, int t, int id)
{
    if (id >= TB_G0 && id < G_END)
        return e->prj.g[id - TB_G0];
    if (t >= 0 && t < TB_NTRK && id >= 0 && id < TP_COUNT)
        return ctrk(e, t)->p[id];
    return 0.0f;
}
#define GB(e, id) ((e)->prj.g[(id) - TB_G0])

uint32_t tb_target_tracks(const tb_engine_t *e, int target)
{
    uint32_t m = 0;
    int t;
    if (target == PT_KICK || target == PT_RUMBLE)
        return 1u;
    if (target >= PT_T3 && target <= PT_T8)
        return 1u << (2 + target - PT_T3);
    for (t = 2; t < TB_NTRK; t++) {
        int k = tb_machine_desc(ctrk(e, t)->machine)->kind;
        if ((target == PT_PERC && k == MK_PERC) || (target == PT_SYNTH && (k == MK_BASS || k == MK_SYNTH)))
            m |= 1u << t;
    }
    return m;
}

/* accent modulation: the slot's target as a track parameter (-1 none) */
static int acc_target(float sel)
{
    int i = tb_floori(sel + 0.5f);
    if (i == 1)
        return TP_LEVEL;
    if (i == 2)
        return TP_SEND;
    if (i >= 3 && i <= 10)
        return TP_M0 + i - 3;
    return -1;
}

/* MORPH and the scenes: the globals they leave alone (tempo, master, the live settings, the toggles, MORPH) */
int tb_scene_skip(int id)
{
    switch (id) {
    case G_TEMPO: case G_MASTER: case G_MORPH: case G_MORPH_TO: case G_LIFE: case SN_Q: case PAT_Q: case MUTE_Q: case R_MUTE: case R_SENDCUT:
    case R_FREEZE: case MACRO_DEPTH: case PI_THROW_T: case PI_BAND_T: case PI_REPEAT_T: case PI_REPEAT_DIV: case PI_SLICE_Q:
    case PI_REPEAT_Q: case PI_REL_Q: case PI_THROW_AMT: case SH_QUANT: case G_TRANSPOSE: case MACRO_RISE: case PI_TAPE_LEN:
    case PAT_CHAIN: case CLK_IN: case CLK_OUT: case MS_FINISH:
        return 1;
    default:
        return 0;
    }
}
/* a value on its way to the snapshot's: continuous ones glide, steps (enums, switches) change at half way */
static float morph_to(float v, float s, int cont, float mo)
{
    return cont ? v + (s - v) * mo : (mo >= 0.5f ? s : v);
}

/* MORPH's target: the snapshot (MORPH TO SNAP) or a scene; its globals, a track's parameters and machine */
static int morph_target(const tb_engine_t *e, const float **g, int t, const float **tp, uint8_t *mach)
{
    int k = (int)(e->prj.g[G_MORPH_TO - TB_G0] + 0.5f);
    if (k <= 0) {
        if (!e->snap->valid)
            return 0;
        *g = e->snap->g;
        if (t >= 0) {
            *tp = e->snap->pat.trk[t].p;
            *mach = e->snap->pat.trk[t].machine;
        }
        return 1;
    }
    if (k > TB_NSCENE || !e->prj.scene[k - 1].valid)
        return 0;
    *g = e->prj.scene[k - 1].g;
    if (t >= 0) {
        *tp = e->prj.scene[k - 1].tp[t];
        *mach = e->prj.scene[k - 1].machine[t];
    }
    return 1;
}

static int mot_value(const tb_engine_t *e, int t, int id, float *v);
float tb_eff(const tb_engine_t *e, int t, int id)
{
    const float *mg = 0, *mtp = 0;
    uint8_t mm = 0;
    float v, m = e->macro, mo = e->prj.g[G_MORPH - TB_G0];
    if (mo > 0.0005f && !morph_target(e, &mg, (id >= TB_G0 || t < 0 || t >= TB_NTRK) ? -1 : t, &mtp, &mm))
        mo = 0.0f;
    if (id >= TB_G0 && id < G_END) {
        if (id == R_FREEZE && e->pi_on[PI_FREEZE])
            return 1.0f;
        if (id == SH_AB && e->fill && GB(e, FILL_SHAPE) > 0.5f)
            return GB(e, FILL_SHAPE) - 1.0f;
        if (!lock_find(e->rt[TRK_RUMBLE].lk_id, e->rt[TRK_RUMBLE].lk_v, id, &v) &&
            !lock_find(e->rt[TRK_KICK].lk_id, e->rt[TRK_KICK].lk_v, id, &v) &&
            !(e->mot_any && e->playing && mot_value(e, 0, id, &v)))
            v = GB(e, id);
        if (mo > 0.0005f && !tb_scene_skip(id))
            v = morph_to(v, mg[id - TB_G0], tb_param_desc(id)->kind == PK_CONT, mo);
        { /* a track's LFO or ENV on one of the song's targets */
            int k;
            for (k = 0; k < TB_MOD_NG; k++)
                if (e->gmod[k] != 0.0f && tb_mod_global(k) == id) /* (along the knob: TONE and DECAY by octaves) */
                    v = tb_param_from_knob(id, tb_clampf(tb_param_to_knob(id, v) + e->gmod[k], 0.0f, 1.0f));
        }
        if (m > 0.0005f) { /* the transition macro thins the Rumble */
            if (id == R_HP)
                v = tb_minf(1000.0f, v * (1.0f + 6.0f * m));
            else if (id == R_LEVEL)
                v *= 1.0f - 0.5f * m;
        }
        return v;
    }
    if (t < 0 || t >= TB_NTRK || id < 0 || id >= TP_COUNT)
        return 0.0f;
    {
        const tb_track_t *tk = ctrk(e, t);
        int s;
        if (!lock_find(e->rt[t].lk_id, e->rt[t].lk_v, id, &v) && !(e->mot_any && e->playing && mot_value(e, t, id, &v)))
            v = tk->p[id];
        if (mo > 0.0005f) { /* MORPH: the target's value (a machine's own parameters only for the same machine) */
            if (id < TP_M0 || id > TP_M7 || mm == tk->machine)
                v = morph_to(v, mtp[id], 1, mo);
        }
        if (e->rt[t].acc) /* accent as a modulation source: up to three targets, each its own amount */
            for (s = 0; s < 3; s++)
                if (acc_target(GB(e, AC1_T + 2 * s)) == id) {
                    float mn, mx, df;
                    uint8_t cv;
                    float ad = tk->p[TP_ACC];
                    tb_tparam_range(tk->machine, id, &mn, &mx, &df, &cv);
                    lock_find(e->rt[t].lk_id, e->rt[t].lk_v, TP_ACC, &ad);
                    v += ad >= 1.0f ? GB(e, AC1_A + 2 * s) * (mx - mn) : GB(e, AC1_A + 2 * s) * (mx - mn) * ad; /* (ACCENT's depth) */
                }
        if (id <= TB_MOD_TRK && ((e->lfo_v[t] != 0.0f && id == tb_floori(tk->p[TP_LFO_DEST] + 0.5f)) ||
                                 (e->env_v[t] != 0.0f && id == tb_floori(tk->p[TP_ENV_DEST] + 0.5f)))) { /* the LFO, the ENV on their target */
            float mn, mx, df;
            uint8_t cv;
            tb_tparam_range(tk->machine, id, &mn, &mx, &df, &cv);
            if (id == tb_floori(tk->p[TP_LFO_DEST] + 0.5f))
                v += e->lfo_v[t] * (mx - mn);
            if (id == tb_floori(tk->p[TP_ENV_DEST] + 0.5f))
                v += e->env_v[t] * (mx - mn);
        }
        if (id == TP_SEND) {
            if (t == TRK_KICK && e->fill && GB(e, FILL_SEND) > 0.001f)
                v = GB(e, FILL_SEND);
            if (e->pi_on[PI_THROW] && (tb_target_tracks(e, (int)GB(e, PI_THROW_T)) >> t & 1u))
                v = tb_maxf(v, GB(e, PI_THROW_AMT));
            if (m > 0.0005f && t >= 2 && tb_machine_desc(tk->machine)->kind != MK_PERC)
                v += 0.6f * m; /* the macro lifts the synth delay */
        }
        if (m > 0.0005f && tk->machine == M_HATS) { /* and opens the hats: DECAY longer, OPEN longer */
            if (id == TP_M0 + TB_MP_DEC)
                v *= 1.0f + 3.0f * m;
            else if (id == TP_M1)
                v += 0.4f * m;
        }
        return tb_tparam_clamp(tk->machine, id, v);
    }
}
#define G(e, id) tb_eff(e, TRK_KICK, id)

int tb_track_pos(const tb_engine_t *e, int t) { return (t >= 0 && t < TB_NTRK) ? e->rt[t].pos : 0; }

/* --------------------------------------------------------- command queue --- */
/* the queue's entry written before its index is published (and read after): no compiler may reorder the two
 * (the FM-1's render is an interrupt on the same core: a compiler fence is enough) */
#if defined(__GNUC__) || defined(__clang__)
#define CMD_FENCE() __asm__ __volatile__("" ::: "memory")
#else
#define CMD_FENCE() ((void)0)
#endif
int tb_cmd(tb_engine_t *e, uint8_t op, uint8_t a, uint16_t b, float v)
{
    uint32_t w = e->cmd_w, nw = (w + 1u) % TB_NCMD;
    if (nw == e->cmd_r)
        return 0;
    e->cmd[w].op = op;
    e->cmd[w].a = a;
    e->cmd[w].b = b;
    e->cmd[w].v = v;
    CMD_FENCE();
    e->cmd_w = nw; /* published after the entry is written */
    return 1;
}

int tb_set_lock(tb_engine_t *e, int t, int step, int id, float v)
{
    if (t < 0 || t >= TB_NTRK || step < 0 || step >= TB_NSTEP || id < 0 || id > 1023)
        return 0;
    return tb_cmd(e, C_LOCK, (uint8_t)t, (uint16_t)(step | id << 6), v);
}

static void log_ev(tb_engine_t *e, uint32_t t, uint32_t g, int type, int tr, int st, int rat)
{
    tb_log_t *l;
    if (!e->log_on)
        return;
    l = &e->log[e->nlog % TB_NLOG];
    l->t = t;
    l->g = g;
    l->type = (uint8_t)type;
    l->trk = (uint8_t)tr;
    l->step = (uint8_t)st;
    l->rat = (uint8_t)rat;
    e->nlog++;
}

/* ------------------------------------------------------------- scheduling --- */
static void ev_push(tb_engine_t *e, uint32_t at, uint32_t g, int type, int tr, int st, int rat)
{
    uint32_t i;
    if (e->nev >= TB_NEVT)
        return;
    i = e->nev++;
    while (i > 0 && (int32_t)(e->ev[i - 1].at - at) > 0) { /* stable: equal times keep their order */
        e->ev[i] = e->ev[i - 1];
        i--;
    }
    e->ev[i].at = at;
    e->ev[i].g = g;
    e->ev[i].type = (uint8_t)type;
    e->ev[i].trk = (uint8_t)tr;
    e->ev[i].step = (uint8_t)st;
    e->ev[i].rat = (uint8_t)rat;
}

/* a step's condition; the outcome of every other condition is kept for PRE / NOT PRE (a chain of chances that
 * belong together: a fill that plays whole or not at all) */
static int cond_ok(const tb_engine_t *e, tb_trkrt_t *r, const tb_step_t *s, uint32_t G, int t)
{
    int ok;
    switch (s->cond) {
    case CND_PROB: { /* a hash of the step's global position and track: repeatable, different every pass */
        uint32_t h = (G * 2654435761u) ^ ((uint32_t)t * 0x9E3779B9u);
        h ^= h >> 15;
        h *= 0x85EBCA6Bu;
        h ^= h >> 13;
        ok = (int)(h & 15u) < (int)(s->cond_n ? s->cond_n : 8);
        break;
    }
    case CND_FILL: ok = e->fill; break;
    case CND_NOTFILL: ok = !e->fill; break;
    case CND_EVERY: {
        int n = s->cond_n ? s->cond_n : 1, k = s->cond_k ? s->cond_k : 1;
        ok = (int)(r->loops % (uint32_t)n) == (k - 1) % n;
        break;
    }
    case CND_PRE: return r->cond_last;
    case CND_NPRE: return !r->cond_last;
    default: return 1;
    }
    r->cond_last = (uint8_t)(ok != 0);
    return ok;
}

static uint32_t at_offset(tb_engine_t *e, float off)
{
    if (off < 0.0f)
        off = 0.0f;
    return e->now + (uint32_t)(off + 0.5f);
}

/* each track's position at global step G (its free phase, a temporary loop over it) and its trigs; base is the
 * boundary's offset from now in samples; again: a re-schedule of the same step (after a switch at its boundary) */
/* a track's speed: num track steps in den sixteenths of the song */
static const uint8_t SPD[SPD_N][2] = {{1, 1}, {2, 1}, {3, 2}, {3, 4}, {1, 2}, {1, 4}};
/* the track step a song step G (in track steps from the origin) is on: the first at or after G's start */
static uint32_t trk_j0(uint32_t gp, int sp) { return (gp * SPD[sp][0] + SPD[sp][1] - 1u) / SPD[sp][1]; }

static void sched_trigs(tb_engine_t *e, uint32_t G, float base, int again)
{
    int t;
    for (t = 0; t < TB_NTRK; t++) {
        tb_track_t *tk = trk(e, t);
        tb_trkrt_t *r = &e->rt[t];
        uint32_t len = tk->len ? tk->len : 16u, bg, p, j, j1, jf, gp;
        int sp = tb_track_speed(tk->flags);
        float tstep = sp == SPD_1X ? e->step_len : e->step_len * (float)SPD[sp][1] / (float)SPD[sp][0];
        if (!again && tk->reset_bars && G % (16u * tk->reset_bars) == 0u && G != r->origin) {
            r->origin = G;
            r->loops = 0;
        }
        gp = G - r->origin;
        j = sp == SPD_1X ? gp : trk_j0(gp, sp);   /* the track's steps in this sixteenth: j .. j1 - 1 */
        j1 = sp == SPD_1X ? gp + 1u : trk_j0(gp + 1u, sp);
        if (j == j1) /* (slower than the song: none here; the playhead stays) */
            r->pos_ring[G & 3u] = r->pos_ring[(G - 1u) & 3u];
        for (jf = j; j < j1; j++) {
            const tb_step_t *s;
            float off = sp == SPD_1X ? 0.0f : ((float)(j * SPD[sp][1] - gp * SPD[sp][0]) / (float)SPD[sp][0]) * e->step_len;
            uint32_t gj = r->origin + j; /* (the song's G at 1x) */
            bg = j % len;
            if (!again && bg == 0u && j != 0u)
                r->loops++;
            if (r->loop_req != 0xFF) { /* a loop engages from the step it is on, or lets go to the background */
                r->loop_len = r->loop_req;
                r->loop_start = (uint8_t)bg;
                r->loop_g0 = gj;
                r->loop_req = 0xFF;
                log_ev(e, e->now, G, LG_LOOP, t, r->loop_len, 0);
            }
            p = r->loop_len ? (r->loop_start + (gj - r->loop_g0) % r->loop_len) % len : bg;
            if (j == jf) /* (the playhead: the first of them) */
                r->pos_ring[G & 3u] = (uint8_t)p;
            s = &tk->st[p];
            if ((s->flags & SF_LOCKTRIG) && !(s->flags & SF_TRIG) && !(again && base + off < 0.0f))
                ev_push(e, at_offset(e, base + off), G, EV_LOCKS, t, (int)p, 0);
            if ((s->flags & SF_TRIG) && G != r->skip_g && cond_ok(e, r, s, gj, t) && (t < 2 || tk->machine != M_NONE)) {
                int k, n = s->ratchet ? s->ratchet : 1;
                float b0 = base + off + (float)s->micro * 0.01f * tstep, rs = tstep / (float)n;
                if (sp == SPD_1X && (G & 1u)) /* SWING: the off-sixteenths later (50 % straight, 66 % a triplet feel, 75 % dotted) */
                    b0 += (tb_clampf(GB(e, G_SWING), 50.0f, 75.0f) - 50.0f) * 0.02f * e->step_len;
                for (k = 0; k < n; k++) {
                    if (again && b0 + rs * (float)k < 0.0f)
                        continue; /* (before the boundary: played already, from the pattern before) */
                    ev_push(e, at_offset(e, b0 + rs * (float)k), G, EV_TRIG, t, (int)p, k);
                    if (t >= 2 && !(s->flags & SF_SLIDE)) /* a gate closes at its length; a slide holds into the next */
                        ev_push(e, at_offset(e, b0 + rs * (float)k + (s->gate <= 200 ? rs : tstep) * tb_gate_steps(s->gate)), G, EV_OFF, t, (int)p, k);
                }
            }
        }
    }
}

static void schedule_step(tb_engine_t *e)
{
    uint32_t G = e->gstep;
    /* the boundary first: at the same sample it goes before the step's trigs (a switch there is heard on the step,
     * not after its first hit), and a full queue drops a trig, never the boundary */
    ev_push(e, at_offset(e, e->until), G, EV_BOUNDARY, 0, 0, 0);
    sched_trigs(e, G, e->until, 0);
    e->gstep = G + 1u;
    e->until += e->step_len;
}

/* the boundary of G changed the pattern: its trigs again, from the new data (those not yet fired) */
static void reschedule(tb_engine_t *e, uint32_t G)
{
    uint32_t i, j = 0;
    uint8_t pend[TB_NTRK] = {0}; /* the hits of G not yet played (a negative micro played some before the boundary) */
    for (i = 0; i < e->nev; i++)
        if (e->ev[i].g == G && e->ev[i].type == EV_TRIG && e->ev[i].trk < TB_NTRK)
            pend[e->ev[i].trk] |= (uint8_t)(1u << (e->ev[i].rat & 7u));
    for (i = 0; i < e->nev; i++) { /* their trigs and gate ends go; a played hit keeps its gate end */
        const tb_evt_t *v = &e->ev[i];
        if (!(v->g == G && (v->type == EV_TRIG || v->type == EV_LOCKS || (v->type == EV_OFF && v->trk < TB_NTRK && (pend[v->trk] >> (v->rat & 7u) & 1u)))))
            e->ev[j++] = e->ev[i];
    }
    e->nev = j;
    sched_trigs(e, G, 0.0f, 1);
}

/* ------------------------------------------------- track copy, mutate --- */
static void rt_locks_off(tb_engine_t *e, int t);
/* C_ACID: a line as a 303 player writes one: the root most, the scale around it, now and then the octave up; a
 * rest here and there (DENSITY), accents and slides that come in pairs and threes; the same seed the same line */
static void trk_acid(tb_track_t *tk, uint32_t seed, int scale, float dens)
{
    static const int8_t SC[ACS_N][7] = {{0, 2, 3, 5, 7, 8, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10},
                                        {0, 3, 5, 7, 10, 3, 7}, {0, 12, 0, 12, 7, 0, 12}};
    uint32_t h = seed * 2654435761u + 0x5bd1e995u;
    int i, n = tk->len ? tk->len : 16;
#define ACID_RND() (h ^= h << 13, h ^= h >> 17, h ^= h << 5, (float)(h >> 8) * (1.0f / 16777216.0f))
    for (i = 0; i < 8; i++)
        (void)ACID_RND();
    for (i = 0; i < n && i < TB_NSTEP; i++) {
        tb_step_t *st = &tk->st[i];
        float r = ACID_RND(), q = ACID_RND(), a = ACID_RND(), s = ACID_RND();
        int note = 0, trig = i == 0 || r < dens;
        if (q < 0.38f)
            note = 0;
        else if (q < 0.86f)
            note = SC[scale][(int)(ACID_RND() * 6.99f)];
        else
            note = 12 + SC[scale][(int)(ACID_RND() * 2.99f)];
        st->flags = (uint8_t)(st->flags & SF_LOCKTRIG);
        if (trig) {
            int prev_acc = i > 0 && (tk->st[i - 1].flags & SF_ACCENT), prev_sl = i > 0 && (tk->st[i - 1].flags & SF_SLIDE);
            st->flags |= SF_TRIG;
            if (a < (prev_acc ? 0.4f : 0.2f))
                st->flags |= SF_ACCENT;
            if (s < (prev_sl ? 0.35f : 0.17f))
                st->flags |= SF_SLIDE;
        }
        st->note = (uint8_t)(36 + note);
        st->gate = 50;
        st->ratchet = 1;
        st->micro = 0;
        st->cond = st->cond_n = st->cond_k = 0;
    }
#undef ACID_RND
}
/* a track's kind: the kick, the RUMBLE lane, a machine track: a whole copy only within a kind */
static int trk_kind(int t) { return t == TRK_KICK ? 0 : (t == TRK_RUMBLE ? 1 : 2); }
static void trk_paste(tb_engine_t *e, int t, int fp, int ft)
{
    int pat = e->prj.cur_pat, a, b, sa, sb, n, i;
    tb_track_t *d = trk(e, t);
    const tb_track_t *s = &e->prj.pat[fp].trk[ft];
    if (fp == pat && ft == t)
        return;
    if (trk_kind(t) != trk_kind(ft)) { /* another kind: the steps (their trigs, notes, timing), not the sound or locks */
        e_copy(d->st, s->st, sizeof d->st);
        return;
    }
    e_copy(d, s, sizeof *d);
    a = lk_lower(&e->prj, tb_lock_key(pat, t, 0), 0);
    b = lk_lower(&e->prj, tb_lock_key(pat, t, 0) + 64, 0);
    lk_remove(&e->prj, a, b);
    rt_locks_off(e, t);
    sa = lk_lower(&e->prj, tb_lock_key(fp, ft, 0), 0);
    sb = lk_lower(&e->prj, tb_lock_key(fp, ft, 0) + 64, 0);
    n = lk_open(&e->prj, a, sb - sa); /* (the locks keep their order: the track's keys are one block) */
    if (a <= sa)
        sa += n;
    for (i = 0; i < n; i++) {
        e->prj.lock[a + i] = e->prj.lock[sa + i];
        e->prj.lock[a + i].key = (uint16_t)((e->prj.lock[sa + i].key & 63u) | (uint32_t)tb_lock_key(pat, t, 0));
    }
    sync_machines(e); /* (the kick's or a voice's machine, if it changed) */
}
/* the mutation: deterministic from the engine's own draw; on a trig: the accent, the note (tonal: an octave, a fifth
 * or a fourth), ratchets; off a trig: now and then one more; a quarter of it a trig less */
static void trk_mutate(tb_engine_t *e, int t, uint32_t amt)
{
    tb_track_t *tk = trk(e, t);
    uint32_t n = tk->len ? tk->len : 16u, i;
    int tonal = t >= 2 && (tb_machine_desc(tk->machine)->kind == MK_BASS || tb_machine_desc(tk->machine)->kind == MK_SYNTH);
    static const int8_t IV[6] = {12, 7, 5, -5, -7, -12};
    for (i = 0; i < n; i++) {
        tb_step_t *st = &tk->st[i];
        uint32_t h;
        e->hum = e->hum * 1664525u + 1013904223u;
        h = e->hum >> 8;
        if (h % 100u >= amt)
            continue;
        h /= 100u;
        if (st->flags & SF_TRIG) {
            switch (h % 4u) {
            case 0: st->flags ^= SF_ACCENT; break;
            case 1:
                if (tonal) {
                    int nt = (int)st->note + IV[(h >> 2) % 6u];
                    st->note = (uint8_t)(nt < 0 ? nt + 12 : (nt > 127 ? nt - 12 : nt));
                } else {
                    st->flags ^= SF_ACCENT;
                }
                break;
            case 2: st->ratchet = (uint8_t)(st->ratchet > 1 ? 1 : 2); break;
            default:
                if ((h >> 2) & 1u)
                    st->flags &= (uint8_t)~(SF_TRIG | SF_ACCENT); /* a trig less */
                else
                    st->micro = (int8_t)(((int)((h >> 3) % 21u) - 10)); /* a little off the grid */
                break;
            }
        } else if (h % 3u == 0u) {
            st->flags |= SF_TRIG; /* one more */
        }
    }
}

/* ---------------------------------------------------- live actions (audio) --- */
static void take_snap(tb_engine_t *e);
static void mot_any_update(tb_engine_t *e);
static void apply_load(tb_engine_t *e)
{
    int t, i;
    sync_machines(e);
    for (t = 0; t < TB_NTRK; t++)
        for (i = 0; i < TB_NLOCK; i++)
            e->rt[t].lk_id[i] = 0xFF;
    update_tempo(e);
    e->ab_now = (uint8_t)(GB(e, SH_AB) > 0.5f);
    e->load_pending = 0;
    e->u_used = e->u_n = e->u_pos = 0;
    e->undo_ok = e->redo_ok = 0;
    e->chain_was = 0;
    mot_any_update(e);
    take_snap(e); /* RECALL always has a way home: the project as loaded */
    log_ev(e, e->now, e->cur_step, LG_LOAD, 0, 0, 0);
}

/* the globals a recall and an undo leave as they are: the tempo, the master, the live settings */
static const uint8_t LIVE_G[] = {G_TEMPO - TB_G0, G_MASTER - TB_G0, SN_Q - TB_G0, PAT_Q - TB_G0, MUTE_Q - TB_G0,
                                 MACRO_DEPTH - TB_G0, PI_THROW_T - TB_G0, PI_BAND_T - TB_G0, PI_REPEAT_T - TB_G0,
                                 PI_REPEAT_DIV - TB_G0, PI_SLICE_Q - TB_G0, PI_REPEAT_Q - TB_G0, PI_REL_Q - TB_G0,
                                 PI_THROW_AMT - TB_G0, G_LIFE - TB_G0, G_TRANSPOSE - TB_G0, MACRO_RISE - TB_G0,
                                 PI_TAPE_LEN - TB_G0, PAT_CHAIN - TB_G0, CLK_IN - TB_G0, CLK_OUT - TB_G0,
                                 MS_FINISH - TB_G0};
static void take_snap(tb_engine_t *e)
{
    tb_snap_t *s = e->snap;
    e_copy(&s->pat, &e->prj.pat[e->prj.cur_pat], sizeof s->pat);
    s->nlock = lk_keep(&e->prj, e->prj.cur_pat, s->lock, &s->lk_cut);
    e_copy(s->g, e->prj.g, sizeof s->g);
    e_copy(s->curve, e->prj.curve, sizeof s->curve);
    e_copy(s->mute, e->prj.mute, sizeof s->mute);
    s->pat_idx = e->prj.cur_pat;
    s->valid = 1;
}

/* ------------------------------------------------------------- the undo --- */
/* A state: a header, the pattern's tracks without their steps, the globals, the curves, the steps that are not plain
 * (their place and the step) and the pattern's locks (keys with pattern 0). The history keeps as many as fit, oldest
 * first; undo and redo swap a kept state with the project's (so the way back and forth stays one list). */
typedef struct { uint16_t size, nst, nlk; uint8_t pat, pad; } uh_head_t;
#define UH_TRK ((uint32_t)offsetof(tb_track_t, st))
#define UH_FIX ((uint32_t)sizeof(uh_head_t) + TB_NTRK * UH_TRK + (uint32_t)sizeof(float) * TB_NGLOBAL + (uint32_t)sizeof(tb_curve_t) * 2u)

static int step_is_plain(const tb_step_t *s)
{
    return !s->flags && s->note == 36 && s->gate == 50 && s->ratchet == 1 && !s->micro && !s->cond && !s->cond_n && !s->cond_k;
}
static uint32_t uh_need(const tb_engine_t *e, int pat)
{
    uint32_t n = UH_FIX;
    int t, i, a, b;
    for (t = 0; t < TB_NTRK; t++)
        for (i = 0; i < TB_NSTEP; i++)
            if (!step_is_plain(&e->prj.pat[pat].trk[t].st[i]))
                n += 2u + (uint32_t)sizeof(tb_step_t);
    pat_range(&e->prj, pat, &a, &b);
    return n + (uint32_t)(b - a) * (uint32_t)sizeof(tb_lock_t);
}
/* the project's state of pattern pat into d (uh_need bytes) */
static void uh_write(const tb_engine_t *e, int pat, uint8_t *d)
{
    uh_head_t h;
    uint8_t *q = d + sizeof h;
    int t, i, a, b;
    h.pat = (uint8_t)pat;
    h.pad = 0;
    h.nst = 0;
    for (t = 0; t < TB_NTRK; t++) {
        e_copy(q, &e->prj.pat[pat].trk[t], UH_TRK);
        q += UH_TRK;
    }
    e_copy(q, e->prj.g, sizeof(float) * TB_NGLOBAL);
    q += sizeof(float) * TB_NGLOBAL;
    e_copy(q, e->prj.curve, sizeof(tb_curve_t) * 2u);
    q += sizeof(tb_curve_t) * 2u;
    for (t = 0; t < TB_NTRK; t++)
        for (i = 0; i < TB_NSTEP; i++) {
            const tb_step_t *s = &e->prj.pat[pat].trk[t].st[i];
            if (step_is_plain(s))
                continue;
            q[0] = (uint8_t)t;
            q[1] = (uint8_t)i;
            e_copy(q + 2, s, sizeof *s);
            q += 2u + sizeof *s;
            h.nst++;
        }
    pat_range(&e->prj, pat, &a, &b);
    h.nlk = (uint16_t)(b - a);
    for (i = a; i < b; i++) {
        tb_lock_t l = e->prj.lock[i];
        l.key &= 0x1FF;
        e_copy(q, &l, sizeof l);
        q += sizeof l;
    }
    h.size = (uint16_t)(q - d);
    e_copy(d, &h, sizeof h);
}
/* a kept state back into the project (the live settings stay) */
static void uh_read(tb_engine_t *e, const uint8_t *d)
{
    uh_head_t h;
    const uint8_t *q = d + sizeof h;
    float keep[sizeof LIVE_G];
    int t, i, a, b, n;
    unsigned k;
    tb_pattern_t *pt;
    e_copy(&h, d, sizeof h);
    pt = &e->prj.pat[h.pat];
    for (k = 0; k < sizeof LIVE_G; k++)
        keep[k] = e->prj.g[LIVE_G[k]];
    for (t = 0; t < TB_NTRK; t++) {
        e_copy(&pt->trk[t], q, UH_TRK);
        q += UH_TRK;
        for (i = 0; i < TB_NSTEP; i++)
            step_clear(&pt->trk[t].st[i]);
    }
    e_copy(e->prj.g, q, sizeof(float) * TB_NGLOBAL);
    q += sizeof(float) * TB_NGLOBAL;
    e_copy(e->prj.curve, q, sizeof(tb_curve_t) * 2u);
    q += sizeof(tb_curve_t) * 2u;
    for (i = 0; i < h.nst; i++) {
        e_copy(&pt->trk[q[0] & 7].st[q[1] & 63], q + 2, sizeof(tb_step_t));
        q += 2u + sizeof(tb_step_t);
    }
    pat_range(&e->prj, h.pat, &a, &b);
    lk_remove(&e->prj, a, b);
    n = lk_open(&e->prj, a, h.nlk);
    for (i = 0; i < n; i++) {
        e_copy(&e->prj.lock[a + i], q + (uint32_t)i * sizeof(tb_lock_t), sizeof(tb_lock_t));
        e->prj.lock[a + i].key = (uint16_t)((e->prj.lock[a + i].key & 0x1FF) | h.pat << 9);
    }
    for (k = 0; k < sizeof LIVE_G; k++)
        e->prj.g[LIVE_G[k]] = keep[k];
    sync_machines(e);
    for (t = 0; t < TB_NTRK; t++)
        for (i = 0; i < TB_NLOCK; i++)
            e->rt[t].lk_id[i] = 0xFF;
    update_tempo(e);
    e->ab_now = (uint8_t)(GB(e, SH_AB) > 0.5f);
}
static uint32_t uh_size(const tb_engine_t *e, uint32_t off)
{
    uh_head_t h;
    e_copy(&h, e->uh + off, sizeof h);
    return h.size;
}
static uint32_t uh_off(const tb_engine_t *e, uint32_t k)
{
    uint32_t off = 0, i;
    for (i = 0; i < k; i++)
        off += uh_size(e, off);
    return off;
}
static void uh_move(uint8_t *d, const uint8_t *s, uint32_t n) /* overlapping */
{
    uint32_t i;
    if (d < s)
        for (i = 0; i < n; i++)
            d[i] = s[i];
    else
        for (i = n; i > 0; i--)
            d[i - 1] = s[i - 1];
}
static void uh_drop_oldest(tb_engine_t *e)
{
    uint32_t z = uh_size(e, 0);
    uh_move(e->uh, e->uh + z, e->u_used - z);
    e->u_used -= z;
    e->u_n--;
    if (e->u_pos)
        e->u_pos--;
}
static void uh_flags(tb_engine_t *e)
{
    e->undo_ok = (uint8_t)(e->u_pos > 0);
    e->redo_ok = (uint8_t)(e->u_pos < e->u_n);
}
/* before a destructive edit of pattern pat: its state kept (what could be redone is dropped) */
static void undo_mark(tb_engine_t *e, int pat)
{
    uint32_t need;
    if (e->load_pending)
        return;
    if (e->u_pos < e->u_n) { /* a new edit after an undo: the redos go */
        e->u_used = uh_off(e, e->u_pos);
        e->u_n = e->u_pos;
    }
    need = uh_need(e, pat);
    if (need > TB_UNDO_BYTES) { /* (a pattern too full to keep: the history is cleared, no undo for this one) */
        e->u_used = e->u_n = e->u_pos = 0;
        uh_flags(e);
        return;
    }
    while (e->u_used + need > TB_UNDO_BYTES)
        uh_drop_oldest(e);
    uh_write(e, pat, e->uh + e->u_used);
    e->u_used += need;
    e->u_n++;
    e->u_pos = e->u_n;
    uh_flags(e);
}
/* state k and the project's state of its pattern change places: the project's is written at the end of the buffer
 * first, then k is read back, then the rest moves and the new one goes into k's place */
static int uh_swap(tb_engine_t *e, uint32_t k)
{
    uh_head_t h;
    uint32_t off, old, need, tail;
    e_copy(&h, e->uh + uh_off(e, k), sizeof h);
    need = uh_need(e, h.pat);
    for (;;) {
        off = uh_off(e, k);
        old = uh_size(e, off);
        if (e->u_used + need + (need > old ? need - old : 0u) <= TB_UNDO_BYTES)
            break;
        if (k == 0)
            return 0; /* no room even without the older ones */
        uh_drop_oldest(e);
        k--;
    }
    uh_write(e, h.pat, e->uh + TB_UNDO_BYTES - need);
    uh_read(e, e->uh + off);
    tail = e->u_used - off - old;
    uh_move(e->uh + off + need, e->uh + off + old, tail);
    uh_move(e->uh + off, e->uh + TB_UNDO_BYTES - need, need);
    e->u_used = e->u_used - old + need;
    return 1;
}

/* ------------------------------------------------------------ scenes --- */
static void scene_store(tb_engine_t *e, int k)
{
    tb_scene_t *sc = &e->prj.scene[k];
    const tb_pattern_t *pt = &e->prj.pat[e->prj.cur_pat];
    int t;
    e_copy(sc->g, e->prj.g, sizeof sc->g);
    for (t = 0; t < TB_NTRK; t++) {
        sc->machine[t] = pt->trk[t].machine;
        e_copy(sc->tp[t], pt->trk[t].p, sizeof sc->tp[t]);
    }
    sc->valid = 1;
}
static void scene_apply(tb_engine_t *e, int k)
{
    const tb_scene_t *sc = &e->prj.scene[k];
    tb_pattern_t *pt = &e->prj.pat[e->prj.cur_pat];
    int t, i;
    e->scene_pend = 0;
    if (!sc->valid)
        return;
    for (i = 0; i < TB_NGLOBAL; i++)
        if (!tb_scene_skip(TB_G0 + i))
            e->prj.g[i] = sc->g[i];
    for (t = 0; t < TB_NTRK; t++)
        for (i = 0; i < TP_COUNT; i++)
            if (i < TP_M0 || i > TP_M7 || sc->machine[t] == pt->trk[t].machine)
                pt->trk[t].p[i] = sc->tp[t][i];
    update_tempo(e);
    e->ab_now = (uint8_t)(GB(e, SH_AB) > 0.5f);
    log_ev(e, e->now, e->cur_step, LG_SCENE, (uint8_t)k, 0, 0);
}

/* ---------------------------------------------------- Rumble presets --- */
typedef struct { int16_t id; float v; } rp_val_t;
static const struct { const char *name; rp_val_t v[24]; } RPRESET[TB_RPRESETS] = {
    /* a long dark hall, a deep TONE, a soft growl: the classic Berghain rumble */
    {"DARK HALL", {{R_MACH, RM_HALL}, {R_ROUTE, RT_REVERB}, {R_HALL, HC_HALL}, {R_DECAY, 5.5f}, {R_SIZE, 0.85f}, {R_DAMP, 2500}, {R_PSYNC, 0},
                   {R_PREDELAY, 20}, {R_LP, 180}, {R_RES, 0.15f}, {R_HP, 32}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6},
                   {R_RET_TYPE, 2}, {R_RET_DRIVE, 14}, {R_WIDTH, 0.3f}, {SH_DEPTH, 0.9f}, {SH_LEN, 450}, {-1, 0}}},
    /* a shorter room, more grit, the mids open: concrete and noise */
    {"WAREHOUSE", {{R_MACH, RM_HALL}, {R_ROUTE, RT_REVERB}, {R_HALL, HC_ROOM}, {R_DECAY, 2.4f}, {R_SIZE, 0.6f}, {R_DAMP, 4500}, {R_PSYNC, 0},
                   {R_PREDELAY, 8}, {R_LP, 320}, {R_RES, 0.2f}, {R_HP, 40}, {R_IN_TYPE, 2}, {R_IN_DRIVE, 9},
                   {R_RET_TYPE, 1}, {R_RET_DRIVE, 18}, {R_WIDTH, 0.45f}, {SH_DEPTH, 0.85f}, {SH_LEN, 320}, {-1, 0}}},
    /* the hall and dotted echoes side by side, the repeats darkening: dub techno */
    {"DUB", {{R_MACH, RM_HALL}, {R_ROUTE, RT_PARALLEL}, {R_HALL, HC_HALL}, {R_DECAY, 3.0f}, {R_SIZE, 0.7f}, {R_DAMP, 3000}, {R_PSYNC, 0},
             {R_PREDELAY, 12}, {R_DSYNC, 8}, {R_FB, 0.55f}, {R_FBLP, 1200}, {R_FB_TYPE, 1}, {R_FB_DRIVE, 6},
             {R_LP, 450}, {R_RES, 0.1f}, {R_HP, 45}, {R_RET_TYPE, 1}, {R_RET_DRIVE, 8}, {R_WIDTH, 0.5f}, {SH_DEPTH, 0.8f}, {-1, 0}}},
    /* a bright dense plate folded and hard-clipped, then shut down to a low growl */
    {"GRIND", {{R_MACH, RM_HALL}, {R_ROUTE, RT_REVERB}, {R_HALL, HC_PLATE}, {R_DECAY, 2.8f}, {R_SIZE, 0.5f}, {R_DAMP, 5000}, {R_PSYNC, 0},
               {R_PREDELAY, 4}, {R_LP, 250}, {R_RES, 0.35f}, {R_HP, 38}, {R_IN_TYPE, 3}, {R_IN_DRIVE, 12},
               {R_RET_TYPE, 3}, {R_RET_DRIVE, 26}, {R_WIDTH, 0.2f}, {SH_DEPTH, 0.9f}, {SH_LEN, 380}, {-1, 0}}},
    /* the hall rolling in three bands (1/8, 1/16T, 1/16): a tail with its own groove */
    {"BANDS", {{R_MACH, RM_HALL}, {R_ROUTE, RT_MULTI}, {R_HALL, HC_HALL}, {R_DECAY, 3.5f}, {R_SIZE, 0.7f}, {R_DAMP, 3500}, {R_PSYNC, 3},
                {R_DSYNC, 6}, {R_FB, 0.45f}, {R_FBLP, 2000}, {R_FB_TYPE, 0}, {R_LP, 220}, {R_RES, 0.2f}, {R_HP, 36},
                {R_RET_TYPE, 2}, {R_RET_DRIVE, 12}, {R_WIDTH, 0.3f}, {SH_DEPTH, 0.9f}, {SH_LEN, 400}, {-1, 0}}},
    /* a small room, short and pumping: the rumble as a pulse under fast kicks */
    {"TIGHT", {{R_MACH, RM_HALL}, {R_ROUTE, RT_REVERB}, {R_HALL, HC_ROOM}, {R_DECAY, 1.3f}, {R_SIZE, 0.4f}, {R_DAMP, 4000}, {R_PSYNC, 0},
               {R_PREDELAY, 6}, {R_LP, 400}, {R_RES, 0.1f}, {R_HP, 42}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6},
               {R_RET_TYPE, 2}, {R_RET_DRIVE, 10}, {R_WIDTH, 0.25f}, {SH_DEPTH, 0.95f}, {SH_LEN, 250}, {-1, 0}}},
    /* ROLLER: a bass tone on the kick's pitch, ducked by each hit: deep and round, the sub under it */
    {"ROLL DEEP", {{R_MACH, RM_ROLLER}, {R_MA, 0.45f}, {R_MB, 0.5f}, {R_TUNE, 0}, {R_RO_WAVE, 0.25f}, {R_RO_SUB, 0.6f},
                   {R_LP, 200}, {R_RES, 0.15f}, {R_HP, 30}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6}, {R_RET_TYPE, 1},
                   {R_RET_DRIVE, 8}, {R_WIDTH, 0.2f}, {SH_DEPTH, 0.9f}, {SH_LEN, 400}, {-1, 0}}},
    /* ROLLER: brighter, a resonant edge, shorter: a rolling bassline of its own */
    {"ROLL BITE", {{R_MACH, RM_ROLLER}, {R_MA, 0.25f}, {R_MB, 0.35f}, {R_TUNE, 0}, {R_RO_WAVE, 0.75f}, {R_RO_SUB, 0.25f},
                   {R_LP, 450}, {R_RES, 0.4f}, {R_HP, 38}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 8}, {R_RET_TYPE, 2},
                   {R_RET_DRIVE, 12}, {R_WIDTH, 0.25f}, {SH_DEPTH, 0.85f}, {SH_LEN, 320}, {-1, 0}}},
    /* RESONATOR: the kick rings in tuned combs: a dark drone on the root */
    {"RESO DRONE", {{R_MACH, RM_RESON}, {R_MA, 0.6f}, {R_MB, 0.0f}, {R_TUNE, 0}, {R_RS_DETUNE, 0.2f}, {R_LP, 260},
                    {R_RES, 0.1f}, {R_HP, 34}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6}, {R_RET_TYPE, 1}, {R_RET_DRIVE, 8},
                    {R_WIDTH, 0.35f}, {SH_DEPTH, 0.85f}, {SH_LEN, 420}, {-1, 0}}},
    /* RESONATOR: root, fifth and octave, a little apart: a chord that swells off each kick */
    {"RESO CHORD", {{R_MACH, RM_RESON}, {R_MA, 0.5f}, {R_MB, 0.7f}, {R_TUNE, 0}, {R_RS_DETUNE, 0.45f}, {R_LP, 600},
                    {R_RES, 0.1f}, {R_HP, 45}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 4}, {R_RET_TYPE, 1}, {R_RET_DRIVE, 6},
                    {R_WIDTH, 0.5f}, {SH_DEPTH, 0.8f}, {SH_LEN, 380}, {-1, 0}}},
    /* DUB TAPE: dotted echoes on a tape that wows a little, each repeat darker */
    {"TAPE DUB", {{R_MACH, RM_TAPE}, {R_MA, 0.3f}, {R_MB, 0.45f}, {R_TP_FLUT, 0.4f}, {R_DSYNC, 8}, {R_FB, 0.55f},
                  {R_LP, 380}, {R_RES, 0.1f}, {R_HP, 42}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6}, {R_RET_TYPE, 1},
                  {R_RET_DRIVE, 8}, {R_WIDTH, 0.45f}, {SH_DEPTH, 0.8f}, {SH_LEN, 400}, {-1, 0}}},
    /* DUB TAPE: a worn tape, slow quarter echoes that smear and sink */
    {"TAPE WORN", {{R_MACH, RM_TAPE}, {R_MA, 0.6f}, {R_MB, 0.8f}, {R_TP_FLUT, 0.7f}, {R_DSYNC, 9}, {R_FB, 0.6f},
                   {R_LP, 300}, {R_RES, 0.15f}, {R_HP, 40}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6}, {R_RET_TYPE, 2},
                   {R_RET_DRIVE, 10}, {R_WIDTH, 0.4f}, {SH_DEPTH, 0.85f}, {SH_LEN, 420}, {-1, 0}}},
    /* SMEAR: the tail cut into grains and spread: a cloud under the kick */
    {"SMEAR", {{R_MACH, RM_SMEAR}, {R_MA, 0.5f}, {R_MB, 0.5f}, {R_TUNE, 0}, {R_SM_REV, 0.0f}, {R_LP, 400},
               {R_RES, 0.1f}, {R_HP, 40}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6}, {R_RET_TYPE, 1}, {R_RET_DRIVE, 8},
               {R_WIDTH, 0.45f}, {SH_DEPTH, 0.85f}, {SH_LEN, 400}, {-1, 0}}},
    /* SMEAR: long grains backwards, an octave down: a sucking, dark swell */
    {"SMEAR REV", {{R_MACH, RM_SMEAR}, {R_MA, 0.65f}, {R_MB, 0.65f}, {R_TUNE, -12}, {R_SM_REV, 0.7f}, {R_LP, 320},
                   {R_RES, 0.1f}, {R_HP, 36}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6}, {R_RET_TYPE, 1}, {R_RET_DRIVE, 8},
                   {R_WIDTH, 0.4f}, {SH_DEPTH, 0.9f}, {SH_LEN, 450}, {-1, 0}}},
};
const char *tb_rumble_preset_name(int i) { return (i >= 0 && i < TB_RPRESETS) ? RPRESET[i].name : ""; }
static void rumble_preset(tb_engine_t *e, int k)
{
    int i;
    if (k < 0 || k >= TB_RPRESETS)
        return;
    for (i = 0; i < 24 && RPRESET[k].v[i].id >= 0; i++)
        e->prj.g[RPRESET[k].v[i].id - TB_G0] = tb_param_clamp(RPRESET[k].v[i].id, RPRESET[k].v[i].v);
}

static void apply_recall(tb_engine_t *e)
{
    const tb_snap_t *s = e->snap;
    float keep[sizeof LIVE_G];
    int t;
    unsigned i;
    if (!s->valid)
        return;
    for (i = 0; i < sizeof LIVE_G; i++)
        keep[i] = e->prj.g[LIVE_G[i]];
    e_copy(&e->prj.pat[s->pat_idx], &s->pat, sizeof s->pat); /* into the pattern it came from, which plays */
    lk_restore(&e->prj, s->pat_idx, s->lock, s->nlock, s->lk_cut);
    e->prj.cur_pat = e->pat_next = s->pat_idx;
    e->pat_pend = 0;
    e_copy(e->prj.g, s->g, sizeof s->g);
    for (i = 0; i < sizeof LIVE_G; i++)
        e->prj.g[LIVE_G[i]] = keep[i];
    e_copy(e->prj.curve, s->curve, sizeof s->curve);
    for (t = 0; t < TB_NTRK; t++) {
        e->prj.mute[t] = s->mute[t];
        e->rt[t].pend_mute = 0xFF;
    }
    sync_machines(e);
    update_tempo(e);
    e->ab_now = (uint8_t)(GB(e, SH_AB) > 0.5f);
    e->recall_pend = 0;
    log_ev(e, e->now, e->cur_step, LG_RECALL, 0, 0, 0);
}

static void apply_pattern(tb_engine_t *e, uint32_t G)
{
    int t;
    e->prj.cur_pat = e->pat_next;
    for (t = 0; t < TB_NTRK; t++)
        if (trk(e, t)->flags & TF_RESET_ON_SWITCH) {
            e->rt[t].origin = G;
            e->rt[t].loops = 0;
        }
    sync_machines(e);
    e->pat_pend = 0;
    log_ev(e, e->now, G, LG_PATTERN, 0, e->prj.cur_pat, 0);
}

static void pi_set(tb_engine_t *e, int i, int on)
{
    e->pi_pend_on[i] = 0;
    e->pi_pend_off[i] = 0;
    if (e->pi_on[i] == (uint8_t)on)
        return;
    e->pi_on[i] = (uint8_t)on;
    log_ev(e, e->now, e->cur_step, LG_PUNCH, i, on, 0);
    if (i == PI_TAPE) {
        /* TAPE STOP: the mix from now into the REPEAT buffer, read behind at a rate falling to 0 over the BRAKE
         * time (1/8, 1/4, 1/2 note; at most 0.45 s: the reading falls half that behind, the buffer holds 0.25 s) */
        static const float ST[3] = {2.0f, 4.0f, 8.0f};
        int k = (int)GB(e, PI_TAPE_LEN);
        float len = tb_minf(e->step_len * ST[k < 0 ? 0 : (k > 2 ? 2 : k)], 0.45f * e->sr);
        e->tape_on = (uint8_t)on;
        if (on) {
            if (e->pi_on[PI_REPEAT]) /* (they share the buffer) */
                pi_set(e, PI_REPEAT, 0);
            e->tape_rate = 1.0f;
            e->tape_dec = 1.0f / len;
            e->tape_rp = (float)e->rep_w;
        }
    }
    if (i == PI_REPEAT && on && e->pi_on[PI_TAPE])
        pi_set(e, PI_TAPE, 0);
    if (i == PI_REPEAT && on && !e->tape_on) {
        /* the last division of the target's sound loops (1/8, 1/16, 1/32 of the tempo; halved while it is longer
         * than the buffer) */
        static const float DIV[3] = {2.0f, 1.0f, 0.5f};
        int d = (int)GB(e, PI_REPEAT_DIV);
        float len = e->step_len * DIV[d < 0 ? 0 : (d > 2 ? 2 : d)];
        while (len > (float)(TB_REP_MAX - 8))
            len *= 0.5f;
        e->rep_len = (int32_t)len;
        e->rep_start = e->rep_w - e->rep_len;
        if (e->rep_start < 0)
            e->rep_start += TB_REP_MAX;
        e->rep_pos = 0;
        e->rep_tgt = (uint8_t)GB(e, PI_REPEAT_T);
    }
}

static void perf_clear(tb_engine_t *e)
{
    int i;
    for (i = 0; i < PI_N; i++) {
        e->pi_held[i] = 0;
        pi_set(e, i, 0);
    }
    e->fill = 0;
    e->macro_target = 0.0f;
    for (i = 0; i < TB_NTRK; i++)
        if (e->rt[i].loop_len || e->rt[i].loop_req != 0xFF)
            e->rt[i].loop_req = e->rt[i].loop_len ? 0 : 0xFF; /* a running loop lets go, a pending one is dropped */
}

static void stop(tb_engine_t *e)
{
    int t;
    e->playing = 0;
    e->nev = 0;
    perf_clear(e);
    for (t = 0; t < TB_NTRK; t++) {
        e->rt[t].loop_len = 0;
        e->rt[t].loop_req = 0xFF;
    }
    for (t = 0; t < TB_NVOICE; t++)
        tb_voice_release(&e->voice[t]);
    e->recall_pend = e->pat_pend = e->scene_pend = 0;
}

/* ---------------------------------------------------------- motion lanes --- */
static void mot_any_update(tb_engine_t *e)
{
    int k;
    e->mot_any = 0;
    for (k = 0; k < TB_NMOT; k++)
        if (e->prj.mot[k].used)
            e->mot_any = 1;
}
static int mot_find(const tb_project_t *p, int trk, int id)
{
    int k;
    for (k = 0; k < TB_NMOT; k++)
        if (p->mot[k].used && p->mot[k].trk == (uint8_t)trk && p->mot[k].id == (uint8_t)id)
            return k;
    return -1;
}
static float to_knob(const tb_engine_t *e, int t, int id, float v)
{
    return id >= TB_G0 ? tb_param_to_knob(id, v) : tb_tparam_to_knob(ctrk(e, t)->machine, id, v);
}
/* a knob turned while recording: its position on this sixteenth (and the ones a fast turn skipped since the last) */
static void mot_write(tb_engine_t *e, int trk, int id, float v)
{
    int k = mot_find(&e->prj, trk, id), i, j;
    uint8_t q;
    float kn = to_knob(e, trk == 0xFF ? 0 : trk, id, v);
    if (k < 0) {
        for (k = 0; k < TB_NMOT && e->prj.mot[k].used; k++)
            ;
        if (k >= TB_NMOT)
            return; /* every lane in use */
        e->prj.mot[k].used = 1;
        e->prj.mot[k].trk = (uint8_t)trk;
        e->prj.mot[k].id = (uint8_t)id;
        for (i = 0; i < TB_MOT_LEN; i++)
            e->prj.mot[k].v[i] = 255;
        e->mot_last[k] = 0xFF;
        e->mot_any = 1;
    }
    q = (uint8_t)tb_floori(tb_clampf(kn, 0.0f, 1.0f) * 254.0f + 0.5f);
    i = (int)((uint32_t)tb_floori(e->play_steps + 0.5f) % TB_MOT_LEN); /* the nearest sixteenth */
    if (e->mot_last[k] != 0xFF) {
        int gap = (i - e->mot_last[k] + TB_MOT_LEN) % TB_MOT_LEN, from = e->prj.mot[k].v[e->mot_last[k]];
        if (gap > 1 && gap <= 8 && from != 255)
            for (j = 1; j < gap; j++)
                e->prj.mot[k].v[(e->mot_last[k] + j) % TB_MOT_LEN] = (uint8_t)(from + (q - from) * j / gap);
    }
    e->prj.mot[k].v[i] = q;
    e->mot_last[k] = (uint8_t)i;
}
/* the lane's value now, if it has one here (between two sixteenths it glides) */
static int mot_value(const tb_engine_t *e, int t, int id, float *v)
{
    int k = mot_find(&e->prj, id >= TB_G0 ? 0xFF : t, id), i0, i1;
    float f, a, b;
    if (k < 0)
        return 0;
    f = e->play_steps - (float)(TB_MOT_LEN * tb_floori(e->play_steps * (1.0f / TB_MOT_LEN)));
    i0 = tb_floori(f);
    f -= (float)i0;
    i0 &= TB_MOT_LEN - 1;
    i1 = (i0 + 1) & (TB_MOT_LEN - 1);
    if (e->prj.mot[k].v[i0] == 255)
        return 0;
    a = (float)e->prj.mot[k].v[i0];
    b = e->prj.mot[k].v[i1] == 255 ? a : (float)e->prj.mot[k].v[i1];
    a = (a + (b - a) * f) * (1.0f / 254.0f);
    *v = id >= TB_G0 ? tb_param_from_knob(id, a) : tb_tparam_from_knob(ctrk(e, t)->machine, id, a);
    return 1;
}

/* ------------------------------------------------------------ track shift --- */
static void trk_shift(tb_engine_t *e, int t, int how)
{
    tb_track_t *tk = trk(e, t);
    int len = tk->len ? tk->len : 16, i, a, b, pat = e->prj.cur_pat;
    tb_step_t z;
    if (how == TS_LEFT) {
        z = tk->st[0];
        for (i = 0; i < len - 1; i++)
            tk->st[i] = tk->st[i + 1];
        tk->st[len - 1] = z;
    } else if (how == TS_RIGHT) {
        z = tk->st[len - 1];
        for (i = len - 1; i > 0; i--)
            tk->st[i] = tk->st[i - 1];
        tk->st[0] = z;
    } else {
        for (i = 0; i < len / 2; i++) {
            z = tk->st[i];
            tk->st[i] = tk->st[len - 1 - i];
            tk->st[len - 1 - i] = z;
        }
    }
    /* its locks move with their steps, then are sorted again (the track's are together in the list) */
    a = lk_lower(&e->prj, tb_lock_key(pat, t, 0), 0);
    b = lk_lower(&e->prj, (pat << 9) + ((t + 1) << 6), 0);
    for (i = a; i < b; i++) {
        tb_lock_t *l = &e->prj.lock[i];
        int st = l->key & 63;
        if (st >= len)
            continue;
        st = how == TS_LEFT ? (st + len - 1) % len : (how == TS_RIGHT ? (st + 1) % len : len - 1 - st);
        l->key = tb_lock_key(pat, t, st);
    }
    for (i = a + 1; i < b; i++) {
        tb_lock_t l = e->prj.lock[i];
        int j = i;
        while (j > a && (e->prj.lock[j - 1].key > l.key || (e->prj.lock[j - 1].key == l.key && e->prj.lock[j - 1].id > l.id))) {
            e->prj.lock[j] = e->prj.lock[j - 1];
            j--;
        }
        e->prj.lock[j] = l;
    }
    for (i = 0; i < TB_NLOCK; i++)
        e->rt[t].lk_id[i] = 0xFF;
}

/* a track's locks in force let go (their steps cleared: else they would hold until a trig that may never come) */
static void rt_locks_off(tb_engine_t *e, int t)
{
    int i;
    for (i = 0; i < TB_NLOCK; i++)
        e->rt[t].lk_id[i] = 0xFF;
}

/* ------------------------------------------------------------- MIDI clock --- */
static void play_from(tb_engine_t *e, uint32_t g0)
{
    e->playing = 1;
    e->gstep = g0;
    e->cur_step = g0;
    e->until = 0.0f;
    e->play_steps = (float)(g0 % 512u);
    e->lfo_pos = (float)(g0 % 1536u);
    e->nev = 0;
    e->chain_was = 0;
    e->clk_ph = 0.0f;
    e->clk_out++; /* a clock tick out at once: the start's */
    rt_reset(e);
    log_ev(e, e->now, g0, LG_PLAY, 0, 0, 0);
}
static void clock_tick(tb_engine_t *e, float iv, float age)
{
    if (iv > 0.004f && iv < 0.2f) { /* the tempo: the average spacing over the last beat */
        if (e->ext_ivn == 24)
            e->ext_sum -= e->ext_iv[e->ext_ivw];
        else
            e->ext_ivn++;
        e->ext_iv[e->ext_ivw] = iv;
        e->ext_sum += iv;
        e->ext_ivw = (uint8_t)((e->ext_ivw + 1) % 24);
        if (e->ext_ivn >= 6) {
            float bpm = tb_param_clamp(G_TEMPO, 60.0f * (float)e->ext_ivn / (24.0f * e->ext_sum));
            if (tb_absf(bpm - GB(e, G_TEMPO)) > 0.04f) {
                GB(e, G_TEMPO) = bpm;
                update_tempo(e);
            }
        }
    }
    if (e->ext_wait) { /* the first tick after start / continue: the downbeat (or the song position) */
        e->ext_wait = 0;
        e->ext_run = 1;
        e->ext_ticks = 0;
        play_from(e, e->ext_cont ? e->spp : 0u);
        if (!e->ext_cont)
            e->spp = 0;
        return;
    }
    if (e->playing && e->ext_run) { /* the phase: where the ticks say we are, the next step moved toward it */
        float want, at, err;
        e->ext_ticks++;
        want = (float)e->spp + (float)e->ext_ticks * (1.0f / 6.0f);
        at = (float)e->gstep - (e->until + age * e->sr) / e->step_len; /* where we were when the tick came */
        err = want - at;
        if (err > 4.0f || err < -4.0f) /* far off (a stall): the next step where it should be */
            err = tb_clampf(err, -1.0f, 1.0f);
        e->until -= tb_clampf(err * 0.25f, -0.1f, 0.1f) * e->step_len;
    }
}

static void apply_cmd(tb_engine_t *e, const tb_cmd_t *c)
{
    switch (c->op) {
    case C_PARAM: {
        int id = c->b;
        if (id >= TB_G0 && id < G_END) {
            GB(e, id) = tb_param_clamp(id, c->v);
            if (id == G_TEMPO)
                update_tempo(e);
            if (id == SH_AB)
                e->ab_now = (uint8_t)(GB(e, id) > 0.5f);
        } else if (c->a < TB_NTRK && id < TP_COUNT) {
            tb_track_t *t = trk(e, c->a);
            t->p[id] = tb_tparam_clamp(t->machine, id, c->v);
        }
        break;
    }
    case C_STEP: {
        int s = c->b & 0xFF, f = c->b >> 8;
        tb_step_t *st;
        int32_t iv = tb_floori(c->v + 0.5f);
        if (c->a >= TB_NTRK || s >= TB_NSTEP)
            break;
        st = &trk(e, c->a)->st[s];
        switch (f) {
        case SFLD_TRIG: st->flags = (uint8_t)(iv ? st->flags | SF_TRIG : st->flags & ~SF_TRIG); break;
        case SFLD_ACCENT: st->flags = (uint8_t)(iv ? st->flags | SF_ACCENT : st->flags & ~SF_ACCENT); break;
        case SFLD_SLIDE: st->flags = (uint8_t)(iv ? st->flags | SF_SLIDE : st->flags & ~SF_SLIDE); break;
        case SFLD_NOTE: st->note = (uint8_t)(iv < 0 ? 0 : iv > 127 ? 127 : iv); break;
        case SFLD_GATE: st->gate = (uint8_t)(iv < 1 ? 1 : iv > TB_GATE_MAX ? TB_GATE_MAX : iv); break;
        case SFLD_MICRO: st->micro = (int8_t)(iv < -50 ? -50 : iv > 50 ? 50 : iv); break;
        case SFLD_RATCHET: st->ratchet = (uint8_t)(iv < 1 ? 1 : iv > 8 ? 8 : iv); break;
        case SFLD_COND: st->cond = (uint8_t)(iv < 0 ? 0 : iv >= CND_N ? CND_N - 1 : iv); break;
        case SFLD_RAMP:
            st->flags = (uint8_t)((st->flags & ~SF_RAMP) | ((iv < 0 ? 0 : iv >= RAMP_N ? RAMP_N - 1 : iv) << SF_RAMP_SHIFT));
            break;
        case SFLD_LOCKTRIG: st->flags = (uint8_t)(iv ? st->flags | SF_LOCKTRIG : st->flags & ~SF_LOCKTRIG); break;
        case SFLD_COND_N: st->cond_n = (uint8_t)(iv < 1 ? 1 : iv > 16 ? 16 : iv); break;
        case SFLD_COND_K: st->cond_k = (uint8_t)(iv < 1 ? 1 : iv > 16 ? 16 : iv); break;
        case SFLD_CLEAR:
            step_clear(st);
            tb_lock_del(&e->prj, e->prj.cur_pat, c->a, s, -1);
            rt_locks_off(e, c->a);
            break;
        default: break;
        }
        break;
    }
    case C_LOCK: {
        int st = c->b & 63, id = c->b >> 6;
        const tb_param_desc_t *d = tb_param_desc(id);
        if (c->a >= TB_NTRK || !d || !d->lockable)
            break;
        if (!(c->v == c->v)) /* NaN: clear */
            tb_lock_del(&e->prj, e->prj.cur_pat, c->a, st, id);
        else /* (all four in use, or the list full: nothing) */
            tb_lock_put(&e->prj, e->prj.cur_pat, c->a, st, id,
                        id < TP_COUNT ? tb_tparam_clamp(trk(e, c->a)->machine, id, c->v) : tb_param_clamp(id, c->v));
        break;
    }
    case C_LOCK_CLEAR:
        if (c->a >= TB_NTRK || c->b >= TB_NSTEP)
            break;
        tb_lock_del(&e->prj, e->prj.cur_pat, c->a, c->b, c->v < 0.0f ? -1 : tb_floori(c->v + 0.5f));
        break;
    case C_PLAY:
        if (!e->playing) {
            e->ext_run = e->ext_wait = 0;
            play_from(e, 0u);
        }
        break;
    case C_STOP:
        e->ext_run = e->ext_wait = 0;
        stop(e);
        log_ev(e, e->now, e->cur_step, LG_STOP, 0, 0, 0);
        break;
    case C_MUTE:
        if (c->a < TB_NTRK) {
            if (c->b == Q_NOW || !e->playing) {
                e->prj.mute[c->a] = (uint8_t)(c->v > 0.5f);
                e->rt[c->a].pend_mute = 0xFF;
            } else {
                e->rt[c->a].pend_mute = (uint8_t)(c->v > 0.5f);
                e->rt[c->a].pend_q = (uint8_t)c->b;
            }
        }
        break;
    case C_MACHINE:
        if (c->a < TB_NTRK && c->b < M_COUNT && c->a != TRK_RUMBLE) {
            int mb = c->b == M_ACID ? M_TB303 : c->b, k = tb_machine_desc(mb)->kind; /* (ACID: merged into the 303 in 1.0) */
            if (c->a == TRK_KICK ? k != MK_KICK : (k == MK_KICK))
                break;
            track_machine_defaults(trk(e, c->a), mb);
            sync_machines(e);
        }
        break;
    case C_LEN:
        if (c->a < TB_NTRK)
            trk(e, c->a)->len = (uint8_t)(c->b < 1 ? 1 : c->b > TB_NSTEP ? TB_NSTEP : c->b);
        break;
    case C_RESET_BARS:
        if (c->a < TB_NTRK)
            trk(e, c->a)->reset_bars = (uint8_t)(c->b > 16 ? 16 : c->b);
        break;
    case C_TRK_FLAGS:
        if (c->a < TB_NTRK)
            trk(e, c->a)->flags = (uint8_t)((c->b & TF_RESET_ON_SWITCH) | (tb_track_speed((uint8_t)c->b) << TF_SPEED_SHIFT));
        break;
    case C_CURVE_PT:
        if (c->a < 2) {
            tb_curve_t *cu = &e->prj.curve[c->a];
            int p = c->b & 0xFF, f = c->b >> 8;
            if (p < TB_SH_NPT) {
                if (f == 0)
                    cu->pt[p].t = c->v;
                else if (f == 1)
                    cu->pt[p].lvl = c->v;
                else
                    cu->pt[p].seg = (uint8_t)tb_clampf(c->v, 0.0f, 2.0f);
                if (p >= cu->n)
                    cu->n = (uint8_t)(p + 1);
                tb_curve_fix(cu);
            }
        }
        break;
    case C_CURVE_N:
        if (c->a < 2) {
            e->prj.curve[c->a].n = (uint8_t)(c->b < 1 ? 1 : c->b > TB_SH_NPT ? TB_SH_NPT : c->b);
            tb_curve_fix(&e->prj.curve[c->a]);
        }
        break;
    case C_CURVE_PRESET:
        if (c->a < 2)
            tb_curve_preset(&e->prj.curve[c->a], c->b, c->v, 0.04f, 0.55f);
        break;
    case C_AB: {
        int q = (int)GB(e, SH_QUANT);
        if (q == 0 || !e->playing) {
            e->ab_now = (uint8_t)(c->b & 1);
            GB(e, SH_AB) = (float)e->ab_now;
            e->ab_pend_set = 0;
        } else {
            e->ab_pend = (uint8_t)(c->b & 1);
            e->ab_pend_set = 1;
        }
        break;
    }
    case C_TRIG:
        if (c->a < TB_NTRK)
            ev_push(e, e->now, e->cur_step, EV_TRIG, c->a, c->v > 0.5f ? 0xFE : 0xFF, 0);
        break;
    case C_NOTE_ON:
    case C_REC_NOTE:
        if (c->a < TB_NTRK) {
            int t = c->a, acc = c->v > 0.5f;
            tb_trkrt_t *r = &e->rt[t];
            r->live_note = (uint8_t)(c->b & 127u);
            ev_push(e, e->now, e->cur_step, EV_TRIG, t, acc ? 0xFE : 0xFF, 0);
            if (c->op == C_REC_NOTE && e->playing) { /* into the nearest sixteenth (by the global grid) */
                tb_track_t *tk = trk(e, t);
                float pos = (float)e->gstep - e->until / e->step_len;
                uint32_t G = (uint32_t)tb_floori(pos + 0.5f), len = tk->len ? tk->len : 16u, p;
                tb_step_t *st;
                int sp = tb_track_speed(tk->flags);
                if (sp != SPD_1X) { /* another speed: the track's nearest step to now */
                    float tp = (pos - (float)r->origin) * (float)SPD[sp][0] / (float)SPD[sp][1];
                    uint32_t j = tp > 0.0f ? (uint32_t)tb_floori(tp + 0.5f) : 0u;
                    p = r->loop_len ? (r->loop_start + (r->origin + j - r->loop_g0) % r->loop_len) % len : j % len;
                } else if (G >= e->gstep) { /* not scheduled yet: it plays now, so not again from the step */
                    p = r->loop_len ? (r->loop_start + (G - r->loop_g0) % r->loop_len) % len : (G - r->origin) % len;
                    r->skip_g = G;
                } else {
                    p = r->pos_ring[G & 3u];
                }
                st = &tk->st[p % TB_NSTEP];
                st->flags = (uint8_t)((st->flags | SF_TRIG) & ~SF_ACCENT);
                if (acc)
                    st->flags |= SF_ACCENT;
                st->note = r->live_note;
                if (!st->gate)
                    st->gate = 50;
                log_ev(e, e->now, G, LG_REC, t, (int)p, 0);
            }
        }
        break;
    case C_PANIC:
        tb_engine_panic(e);
        break;
    case C_PAT_COPY: /* the pattern playing into pattern b, its locks too (undo keeps what b held) */
        if (c->b < TB_NPAT && c->b != e->prj.cur_pat) {
            int to = c->b, from = e->prj.cur_pat, a, b, d, n, i;
            undo_mark(e, to);
            e_copy(&e->prj.pat[to], &e->prj.pat[from], sizeof(tb_pattern_t));
            pat_range(&e->prj, to, &a, &b);
            lk_remove(&e->prj, a, b);
            d = a; /* where pattern b's locks go */
            pat_range(&e->prj, from, &a, &b);
            n = lk_open(&e->prj, d, b - a);
            if (d <= a)
                a += n;
            for (i = 0; i < n; i++) {
                e->prj.lock[d + i] = e->prj.lock[a + i];
                e->prj.lock[d + i].key = (uint16_t)((e->prj.lock[a + i].key & 0x1FF) | to << 9);
            }
        }
        break;
    case C_SCENE_STORE:
        if (c->b < TB_NSCENE)
            scene_store(e, c->b);
        break;
    case C_SCENE_RECALL:
        if (c->b < TB_NSCENE && e->prj.scene[c->b].valid) {
            if (e->scene_pend == c->b + 1)
                e->scene_pend = 0; /* the waiting scene again: taken back */
            else if (!e->playing || GB(e, SN_Q) < 0.5f)
                scene_apply(e, c->b);
            else
                e->scene_pend = (uint8_t)(c->b + 1);
        }
        break;
    case C_RUMBLE_PRESET:
        rumble_preset(e, c->b);
        break;
    case C_TRK_SHIFT:
        if (c->a < TB_NTRK && c->b <= TS_REVERSE) {
            trk_shift(e, c->a, c->b);
        }
        break;
    case C_MOTION: {
        int id = c->b, t = id >= TB_G0 ? 0xFF : c->a; /* (a global's lane is the global one, whatever track sent it) */
        if (!e->playing || (id >= TB_G0 ? id >= G_END : (t >= TB_NTRK || id >= TP_COUNT))) {
            tb_cmd_t p = *c;
            p.op = C_PARAM;
            apply_cmd(e, &p);
            break;
        }
        mot_write(e, t, id, id >= TB_G0 ? tb_param_clamp(id, c->v) : tb_tparam_clamp(trk(e, t)->machine, id, c->v));
        break;
    }
    case C_MOTION_CLEAR: {
        int k;
        for (k = 0; k < TB_NMOT; k++) {
            tb_motion_t *m = &e->prj.mot[k];
            int a = c->b != 0xFFFF && c->b >= TB_G0 ? 0xFF : c->a;
            if (m->used && (c->a == 0xFE || (m->trk == a && (c->b == 0xFFFF || m->id == c->b))))
                m->used = 0;
        }
        mot_any_update(e);
        break;
    }
    case C_CHAIN:
        if (c->a < TB_NCHAIN) {
            int k, bars = c->b >> 8;
            if (bars == 0)
                for (k = c->a; k < TB_NCHAIN; k++)
                    e->prj.chain[k].bars = 0;
            else {
                e->prj.chain[c->a].pat = (uint8_t)((c->b & 0xFF) % TB_NPAT);
                e->prj.chain[c->a].bars = (uint8_t)(bars > 64 ? 64 : bars);
            }
        }
        break;
    case C_CLOCK:
        if (GB(e, CLK_IN) > 0.5f)
            clock_tick(e, c->v, (float)c->b * 0.00001f);
        break;
    case C_EXT_START:
        if (GB(e, CLK_IN) > 0.5f) {
            if (e->playing)
                stop(e);
            e->ext_wait = 1;
            e->ext_cont = (uint8_t)(c->b == 1);
        }
        break;
    case C_SPP:
        if (!e->playing)
            e->spp = c->b;
        break;
    case C_ECO:
        e->eco = (uint8_t)(c->b > 2 ? 2 : c->b);
        e->rumble.eco = (uint8_t)(e->eco >= 2);
        break;
    case C_TRK_CLEAR: /* a track's locks, with TC_STEPS its steps too (its sound, length and settings stay) */
        if (c->a < TB_NTRK) {
            int i, p = e->prj.cur_pat, a = lk_lower(&e->prj, tb_lock_key(p, c->a, 0), 0),
                   b = lk_lower(&e->prj, tb_lock_key(p, c->a, 0) + 64, 0);
            lk_remove(&e->prj, a, b);
            rt_locks_off(e, c->a);
            if (c->b == TC_STEPS)
                for (i = 0; i < TB_NSTEP; i++)
                    step_clear(&trk(e, c->a)->st[i]);
        }
        break;
    case C_TRK_INIT: /* a track's sound: its machine's defaults, the track FX and send as new */
        if (c->a < TB_NTRK)
            track_sound_defaults(trk(e, c->a), c->a, trk(e, c->a)->machine);
        break;
    case C_PAT_INIT: /* a pattern as a new project has it (b TB_PAT_NOW: the playing one) */
        if (c->b < TB_NPAT || c->b == TB_PAT_NOW) {
            int t, a, b, pat = c->b == TB_PAT_NOW ? e->prj.cur_pat : c->b;
            for (t = 0; t < TB_NTRK; t++) {
                track_defaults(&e->prj.pat[pat].trk[t], KIT[t]);
                if (t == TRK_KICK)
                    e->prj.pat[pat].trk[t].p[TP_SEND] = 0.6f;
            }
            pat_range(&e->prj, pat, &a, &b);
            lk_remove(&e->prj, a, b);
            if (pat == e->prj.cur_pat) {
                sync_machines(e);
                for (t = 0; t < TB_NTRK; t++)
                    rt_locks_off(e, t);
            }
        }
        break;
    case C_EUCLID: /* hits spread over the track: step i a hit where (i * hits) mod len < hits, turned by the rotation */
        if (c->a < TB_NTRK) {
            tb_track_t *tk = trk(e, c->a);
            uint32_t n = tk->len ? tk->len : 16u, k = c->b & 0xFFu, rot = (c->b >> 8) % n, i;
            if (k > n)
                k = n;
            for (i = 0; i < n; i++) {
                tb_step_t *st = &tk->st[(i + rot) % n];
                if (k && (i * k) % n < k)
                    st->flags |= SF_TRIG;
                else
                    st->flags &= (uint8_t)~(SF_TRIG | SF_ACCENT);
            }
        }
        break;
    case C_TRK_PASTE:
        if (c->a < TB_NTRK && (c->b >> 3) < TB_NPAT)
            trk_paste(e, c->a, c->b >> 3, c->b & 7u);
        break;
    case C_MUTATE:
        if (c->a < TB_NTRK)
            trk_mutate(e, c->a, c->b > 100 ? 100 : c->b);
        break;
    case C_ACID:
        if (c->a >= 2 && c->a < TB_NTRK)
            trk_acid(trk(e, c->a), c->b & 1023u, (c->b >> 10) % ACS_N, tb_clampf(c->v, 0.2f, 1.0f));
        break;
    case C_PAT_CLEAR: /* a pattern's steps and locks (its sounds, lengths and settings stay; b TB_PAT_NOW: the playing one) */
        if (c->b < TB_NPAT || c->b == TB_PAT_NOW) {
            int t, i, a, b, pat = c->b == TB_PAT_NOW ? e->prj.cur_pat : c->b;
            for (t = 0; t < TB_NTRK; t++)
                for (i = 0; i < TB_NSTEP; i++)
                    step_clear(&e->prj.pat[pat].trk[t].st[i]);
            pat_range(&e->prj, pat, &a, &b);
            lk_remove(&e->prj, a, b);
            if (pat == e->prj.cur_pat)
                for (t = 0; t < TB_NTRK; t++)
                    rt_locks_off(e, t);
        }
        break;
    case C_NOTE_OFF:
        if (c->a >= 2 && c->a < TB_NTRK && e->rt[c->a].live_note == (c->b & 127u))
            tb_voice_release(&e->voice[c->a - 2]);
        break;
    case C_FILL:
        e->fill = (uint8_t)(c->v > 0.5f);
        break;
    case C_PUNCH:
        if (c->a < PI_N) {
            int i = c->a, press = c->v > 0.5f;
            e->pi_held[i] = (uint8_t)press;
            if (press) {
                int q = (i == PI_SLICE && GB(e, PI_SLICE_Q) > 0.5f) || (i == PI_REPEAT && GB(e, PI_REPEAT_Q) > 0.5f);
                e->pi_pend_off[i] = 0;
                if (q && e->playing && !e->pi_on[i])
                    e->pi_pend_on[i] = 1;
                else
                    pi_set(e, i, 1);
            } else {
                e->pi_pend_on[i] = 0;
                if (e->pi_on[i] && e->playing && GB(e, PI_REL_Q) > 0.5f)
                    e->pi_pend_off[i] = 1;
                else
                    pi_set(e, i, 0);
            }
        }
        break;
    case C_PERF_CLEAR:
        perf_clear(e);
        break;
    case C_SNAP:
        take_snap(e);
        log_ev(e, e->now, e->cur_step, LG_SNAP, 0, 0, 0);
        break;
    case C_UNDO_MARK: /* the playing pattern (with its locks), the globals and the curves kept */
        undo_mark(e, e->prj.cur_pat);
        break;
    case C_UNDO:
        if (e->scene_pend || e->recall_pend) { /* a waiting recall is taken back first, nothing else changes */
            e->scene_pend = 0;
            e->recall_pend = 0;
            break;
        }
        if (e->u_pos > 0 && !e->load_pending && uh_swap(e, e->u_pos - 1u))
            e->u_pos--;
        uh_flags(e);
        break;
    case C_REDO:
        if (e->u_pos < e->u_n && !e->load_pending && uh_swap(e, e->u_pos))
            e->u_pos++;
        uh_flags(e);
        break;
    case C_RECALL:
        if (!e->snap->valid)
            break;
        if (e->recall_pend)
            e->recall_pend = 0; /* a waiting recall again: taken back */
        else if (!e->playing || GB(e, SN_Q) < 0.5f)
            apply_recall(e);
        else
            e->recall_pend = 1;
        break;
    case C_PATTERN:
        if (c->b < TB_NPAT) {
            e->pat_next = (uint8_t)c->b;
            if (!e->playing || GB(e, PAT_Q) < 0.5f)
                apply_pattern(e, e->cur_step);
            else
                e->pat_pend = 1;
        }
        break;
    case C_LOOP:
        if (c->a < TB_NTRK) {
            if (e->playing)
                e->rt[c->a].loop_req = (uint8_t)(c->b > TB_NSTEP ? 0 : c->b);
            else
                e->rt[c->a].loop_len = 0;
        }
        break;
    case C_MACRO:
        e->macro_target = c->v > 0.5f ? GB(e, MACRO_DEPTH) : 0.0f;
        break;
    case C_LOAD:
        if (e->playing)
            e->load_pending = 1;
        else
            apply_load(e);
        break;
    default:
        break;
    }
}

static void drain(tb_engine_t *e)
{
    uint32_t r = e->cmd_r;
    while (r != e->cmd_w) {
        CMD_FENCE();
        apply_cmd(e, &e->cmd[r]);
        r = (r + 1u) % TB_NCMD;
        e->cmd_r = r;
    }
}

/* -------------------------------------------------------- per-block params --- */
static void kick_params_now(tb_engine_t *e)
{
    float mp[TB_NMP];
    int i;
    for (i = 0; i < TB_NMP; i++)
        mp[i] = tb_eff(e, TRK_KICK, TP_M0 + i);
    tb_kick_params(&e->kick, mp);
}
/* a voice's parameters for this block: its coefficients are worked out again only when a value or the machine
 * changed (a trigger works them out anyway) */
static void voice_params_now(tb_engine_t *e, int t)
{
    float mp[TB_VNP];
    tb_voice_t *v = &e->voice[t - 2];
    int i, same = v->machine == e->vp_mach[t];
    for (i = 0; i < TB_NMP; i++)
        mp[i] = tb_eff(e, t, TP_M0 + i);
    mp[TB_VP_CUT] = tb_eff(e, t, TP_FLT); /* (the 303's own filter) */
    mp[TB_VP_RES] = tb_eff(e, t, TP_RES);
    mp[TB_VP_FDEC] = tb_eff(e, t, TP_FE_DEC);
    for (i = 0; i < TB_VNP; i++)
        if (mp[i] != e->vp_last[t][i])
            same = 0;
    if (same)
        return;
    for (i = 0; i < TB_VNP; i++)
        e->vp_last[t][i] = mp[i];
    e->vp_mach[t] = (int8_t)v->machine;
    tb_voice_params(v, mp);
}

static void rumble_params_now(tb_engine_t *e)
{
    tb_rumble_par_t p;
    int bt = (int)GB(e, PI_BAND_T);
    p.predelay_ms = G(e, R_PREDELAY);
    p.hall = (int)G(e, R_HALL);
    p.psync = (int)G(e, R_PSYNC);
    p.decay_s = G(e, R_DECAY);
    p.size = G(e, R_SIZE);
    p.damp_hz = G(e, R_DAMP);
    p.dtime_ms = G(e, R_DTIME);
    p.dsync = (int)G(e, R_DSYNC);
    p.fb = G(e, R_FB);
    p.fblp_hz = G(e, R_FBLP);
    p.in_type = (int)G(e, R_IN_TYPE);
    p.in_drive = G(e, R_IN_DRIVE);
    p.in_trim = G(e, R_IN_TRIM);
    p.fb_type = (int)G(e, R_FB_TYPE);
    p.fb_drive = G(e, R_FB_DRIVE);
    p.fb_trim = G(e, R_FB_TRIM);
    p.ret_type = (int)G(e, R_RET_TYPE);
    p.ret_drive = G(e, R_RET_DRIVE);
    p.ret_trim = G(e, R_RET_TRIM);
    p.hp_hz = G(e, R_HP);
    p.lp_hz = G(e, R_LP);
    p.lp_res = G(e, R_RES);
    p.width = G(e, R_WIDTH);
    p.postlp_hz = G(e, R_POSTLP);
    p.level = G(e, R_LEVEL);
    p.mute = G(e, R_MUTE) > 0.5f || e->prj.mute[TRK_RUMBLE]; /* the RUMBLE track's mute (SONG, MUTE Q) is the return's */
    p.sendcut = G(e, R_SENDCUT) > 0.5f;
    p.freeze = G(e, R_FREEZE) > 0.5f;
    p.route = (int)G(e, R_ROUTE);
    p.split_hz = G(e, SH_SPLIT);
    p.tempo = GB(e, G_TEMPO);
    p.cut = e->pi_on[PI_CUT] ? 1.0f : 0.0f;
    p.bandcut = (e->pi_on[PI_BAND] && (bt == PT_KICK || bt == PT_RUMBLE)) ? 1.0f : 0.0f;
    p.mach = (int)G(e, R_MACH);
    p.ma = G(e, R_MA);
    p.mb = G(e, R_MB);
    p.ro_wave = G(e, R_RO_WAVE);
    p.ro_sub = G(e, R_RO_SUB);
    p.rs_detune = G(e, R_RS_DETUNE);
    p.tp_flut = G(e, R_TP_FLUT);
    p.sm_rev = G(e, R_SM_REV);
    {
        float st = G(e, R_TUNE);
        if (p.mach == RM_SMEAR)
            p.root_hz = 100.0f * tb_exp2f(st * (1.0f / 12.0f));
        else /* on the kick's PITCH (all kicks have it first), TRANSPOSE on it too */
            p.root_hz = tb_eff(e, TRK_KICK, TP_M0) * tb_exp2f((st + GB(e, G_TRANSPOSE)) * (1.0f / 12.0f));
    }
    tb_rumble_params(&e->rumble, &p);
}

static void fx_params_now(tb_engine_t *e)
{
    float beats = tb_sync_beats((int)G(e, FX_SYNC)), ms = G(e, FX_TIME), len, hp = G(e, FX_HP);
    if (beats > 0.0f)
        ms = beats * 60000.0f / tb_clampf(GB(e, G_TEMPO), 20.0f, 400.0f);
    len = ms * 0.001f * e->sr;
    while (len > (float)(TB_FX_MAX - 8))
        len *= 0.5f;
    e->fx_t_target = tb_maxf(len, 2.0f);
    e->fx_fb = tb_clampf(G(e, FX_FB), 0.0f, 0.95f);
    e->fx_lp_c = tb_onepole_coef(tb_clampf(G(e, FX_LP), 100.0f, 0.45f * e->sr), e->sr);
    e->fx_level = G(e, FX_LEVEL);
    e->fx_hp_on = (uint8_t)(hp > 20.5f);
    e->fx_hp_c = tb_onepole_coef(tb_clampf(hp, 20.0f, 2000.0f), e->sr);
}

/* ---------------------------------------------------------------- events --- */
static int quant_hit(float q, uint32_t G)
{
    return (q > 1.5f && G % 16u == 0u) || (q > 0.5f && q < 1.5f && G % 4u == 0u);
}

/* the pattern chain on a bar: it starts at its first link, then each link's pattern plays for its bars; 1: the
 * pattern changed */
static int chain_link_ok(const tb_engine_t *e, int k) { return k < TB_NCHAIN && e->prj.chain[k].bars > 0; }
static int chain_bar(tb_engine_t *e, uint32_t G)
{
    int k;
    if (GB(e, PAT_CHAIN) < 0.5f || !chain_link_ok(e, 0)) {
        e->chain_was = 0;
        return 0;
    }
    if (!e->chain_was) {
        e->chain_was = 1;
        e->chain_pos = 0;
        e->chain_bar = 0;
    } else if (++e->chain_bar >= e->prj.chain[e->chain_pos].bars || !chain_link_ok(e, e->chain_pos)) {
        e->chain_bar = 0;
        e->chain_pos = (uint8_t)(chain_link_ok(e, e->chain_pos + 1) ? e->chain_pos + 1 : 0);
    } else {
        return 0;
    }
    k = e->prj.chain[e->chain_pos].pat % TB_NPAT;
    log_ev(e, e->now, G, LG_CHAIN, 0, e->chain_pos, k);
    if (k == e->prj.cur_pat)
        return 0;
    e->pat_next = (uint8_t)k;
    apply_pattern(e, G);
    return 1;
}

/* the kick's layer: a short transient on each kick hit (CLICK a sine ping, NOISE a band of noise, RIM two pings) */
static void layer_hit(tb_engine_t *e, float vel, int acc)
{
    int ty = (int)G(e, K_LAYER);
    float tune = tb_exp2f(G(e, K_LYR_TUNE) * (1.0f / 12.0f)), lv = G(e, K_LYR_LVL);
    e->lyr_type = (uint8_t)ty;
    if (ty <= 0 || lv <= 0.0f)
        return;
    e->lyr_amp = lv * vel * (acc ? 1.25f : 1.0f) * 0.6f;
    e->lyr_env = 1.0f;
    e->lyr_ph = e->lyr_ph2 = 0.0f;
    if (ty == 1) { /* CLICK: 3 kHz, 2.5 ms */
        e->lyr_inc = 3000.0f * tune * e->inv_sr;
        e->lyr_dec = tb_t60_coef(0.0125f, e->sr);
    } else if (ty == 2) { /* NOISE: a band at 6 kHz, 20 ms */
        tb_svf_set(&e->lyr_c, tb_minf(6000.0f * tune, 0.4f * e->sr), 1.2f, e->sr);
        e->lyr_dec = tb_t60_coef(0.1f, e->sr);
        e->lyr_amp *= 1.8f;
    } else { /* RIM: 1.7 and 2.45 kHz, 12 ms */
        e->lyr_inc = 1700.0f * tune * e->inv_sr;
        e->lyr_inc2 = 2450.0f * tune * e->inv_sr;
        e->lyr_dec = tb_t60_coef(0.06f, e->sr);
    }
}

static void fire(tb_engine_t *e, const tb_evt_t *v)
{
    if (v->type == EV_BOUNDARY) {
        uint32_t G = v->g;
        int t, i, changed = 0;
        e->cur_step = G;
        e->play_steps = (float)(G % 512u);
        /* quantized changes of the pattern data: the pattern, the recall, a load; then this step's trigs again */
        if (e->pat_pend && quant_hit(GB(e, PAT_Q), G)) {
            apply_pattern(e, G);
            changed = 1;
        }
        if (e->recall_pend && quant_hit(GB(e, SN_Q), G)) {
            apply_recall(e);
            changed = 1;
        }
        if (e->scene_pend && quant_hit(GB(e, SN_Q), G))
            scene_apply(e, e->scene_pend - 1);
        if (e->load_pending && G % 16u == 0u) {
            apply_load(e);
            changed = 1;
        }
        if (G % 16u == 0u && chain_bar(e, G))
            changed = 1;
        if (changed)
            reschedule(e, G);
        for (i = 0; i < PI_N; i++) {
            if (e->pi_pend_on[i])
                pi_set(e, i, 1); /* on the next sixteenth */
            else if (e->pi_pend_off[i] && G % 16u == 0u)
                pi_set(e, i, 0); /* on the next one */
        }
        for (t = 0; t < TB_NTRK; t++) {
            tb_trkrt_t *r = &e->rt[t];
            r->pos = r->pos_ring[G & 3u];
            if (r->pend_mute != 0xFF) {
                int q = r->pend_q;
                if (q == Q_STEP || q == Q_NOW || (q == Q_BEAT && G % 4u == 0u) || (q == Q_BAR && G % 16u == 0u)) {
                    e->prj.mute[t] = r->pend_mute;
                    r->pend_mute = 0xFF;
                    log_ev(e, v->at, G, LG_MUTE, t, e->prj.mute[t], 0);
                }
            }
        }
        if (e->ab_pend_set) {
            int q = (int)GB(e, SH_QUANT);
            if ((q == 1 && G % 4u == 0u) || (q == 2 && G % 16u == 0u) || q == 0) {
                e->ab_now = e->ab_pend;
                GB(e, SH_AB) = (float)e->ab_now;
                e->ab_pend_set = 0;
                log_ev(e, v->at, G, LG_AB, 0, e->ab_now, 0);
            }
        }
        return;
    }
    if (v->type == EV_OFF) { /* (a later trig's note is not closed by an earlier one's long gate) */
        if (v->trk >= 2 && v->trk < TB_NTRK && e->rt[v->trk].trig_g == v->g && e->rt[v->trk].trig_st == v->step &&
            e->rt[v->trk].trig_rat == v->rat)
            tb_voice_release(&e->voice[v->trk - 2]);
        return;
    }
    if (v->type == EV_LOCKS) { /* a lock trig: the step's locks from here, nothing sounds */
        uint8_t ids[TB_NLOCK];
        float vs[TB_NLOCK];
        int i, nl = tb_step_locks(&e->prj, e->prj.cur_pat, v->trk, v->step & 63, ids, vs);
        for (i = 0; i < TB_NLOCK; i++) {
            e->rt[v->trk].lk_id[i] = i < nl ? ids[i] : 0xFF;
            e->rt[v->trk].lk_v[i] = i < nl ? vs[i] : 0.0f;
        }
        return;
    }
    if (v->type == EV_TRIG) {
        int t = v->trk, i, live = v->step >= 0xFE;
        static const tb_step_t LIVE_ACC = {SF_TRIG | SF_ACCENT, 36, 50, 1, 0, 0, 0, 0};
        static const tb_step_t LIVE = {SF_TRIG, 36, 50, 1, 0, 0, 0, 0};
        tb_step_t ls;
        const tb_step_t *s = live ? (v->step == 0xFE ? &LIVE_ACC : &LIVE) : &trk(e, t)->st[v->step & 63];
        tb_trkrt_t *r = &e->rt[t];
        if (live) { /* the keys: the note they play */
            ls = *s;
            ls.note = r->live_note;
            s = &ls;
        }
        float ad;
        int acc = (s->flags & SF_ACCENT) != 0, ramp = live ? 0 : (s->flags & SF_RAMP) >> SF_RAMP_SHIFT, nrat = s->ratchet ? s->ratchet : 1;
        float vel = v->rat ? 0.85f : 1.0f;
        int pitch = 0;
        if (nrat > 1 && ramp) { /* the ratchets' ramp: louder or softer hit by hit, or a semitone up or down a hit */
            float f = (float)v->rat / (float)(nrat - 1);
            if (ramp == RAMP_UP)
                vel = 0.3f + 0.7f * f;
            else if (ramp == RAMP_DOWN)
                vel = 1.0f - 0.7f * f;
            else
                pitch = ramp == RAMP_PUP ? v->rat : -(int)v->rat;
        }
        if (t != TRK_KICK && e->prj.mute[t])
            return; /* the kick's mute is the dry level only: muted, it still feeds the Rumble */
        if (t != TRK_RUMBLE) { /* the filter envelope starts (from where it is); an accent opens it further */
            float ad0 = tb_eff(e, t, TP_ACC);
            e->fe_up[t] = 1;
            if (tb_eff(e, t, TP_FE_ATK) < 0.5f) {
                e->fe_v[t] = 1.0f;
                e->fe_up[t] = 0;
            }
            e->fe_pk[t] = acc ? 1.0f + 0.6f * tb_minf(ad0, 1.0f) : 1.0f;
            e->fe_kick[t] = 1;
        }
        if (t != TRK_RUMBLE) { /* the ENV starts (from where it is: no jump); at once, for this hit's sound */
            r->env_from = e->env_raw[t];
            r->env_t0 = v->at;
            r->env_on = 1;
            if (tb_eff(e, t, TP_ENV_ATK) < 0.5f)
                e->env_raw[t] = 1.0f;
            e->env_v[t] = e->env_raw[t] * tb_eff(e, t, TP_ENV_DEPTH);
        }
        if (v->rat == 0) {
            uint8_t ids[TB_NLOCK];
            float vs[TB_NLOCK];
            int nl = live ? 0 : tb_step_locks(&e->prj, e->prj.cur_pat, t, v->step & 63, ids, vs);
            for (i = 0; i < TB_NLOCK; i++) {
                r->lk_id[i] = i < nl ? ids[i] : 0xFF;
                r->lk_v[i] = i < nl ? vs[i] : 0.0f;
            }
            r->acc = (uint8_t)acc;
        }
        log_ev(e, v->at, v->g, EV_TRIG, t, v->step, v->rat);
        ad = tb_eff(e, t, TP_ACC); /* (after this step's locks: ACCENT is lockable) */
        if (t == TRK_KICK) {
            int mode = (int)G(e, SH_MODE);
            kick_params_now(e);
            tb_kick_trigger(&e->kick, vel, acc ? ad : 0.0f);
            if ((int)G(e, R_MACH) == RM_ROLLER) {
                rumble_params_now(e); /* (the hit with this step's pitch and locks) */
                tb_rumble_hit(&e->rumble, vel * (acc ? (ad >= 1.0f ? 1.25f : 1.0f + 0.25f * ad) : 1.0f) * tb_eff(e, TRK_KICK, TP_SEND));
            }
            if (mode == SHM_KICK && (v->rat == 0 || (int)G(e, SH_RATCH) == 0))
                tb_shaper_start(&e->shaper);
            layer_hit(e, vel, acc);
            if (!e->prj.mute[TRK_KICK])
                e->duck_att = 1; /* the side chain: the kick that is heard ducks */
        } else if (t == TRK_RUMBLE) {
            float gh = G(e, R_GHOST); /* after the locks above: a GHOST lock is the step's level */
            if ((int)G(e, SH_MODE) == SHM_STEP)
                tb_shaper_start(&e->shaper);
            if (gh > 0.001f) { /* a ghost hit: the kick's machine at the step's note (C2 its own pitch), send only */
                kick_params_now(e);
                tb_kick_ghost(&e->kick, gh * (v->rat ? 0.85f : 1.0f), acc ? ad : 0.0f,
                              tb_exp2f(((float)s->note - 36.0f) * (1.0f / 12.0f)));
            }
        } else {
            int legato = r->slide_prev && v->rat == 0, note = s->note + pitch, kind = tb_machine_desc(trk(e, t)->machine)->kind;
            voice_params_now(e, t);
            float life = GB(e, G_LIFE);
            if (!live && (kind == MK_BASS || kind == MK_SYNTH)) /* TRANSPOSE: the sequence, not the keys */
                note += (int)GB(e, G_TRANSPOSE);
            note = note < 0 ? 0 : (note > 127 ? 127 : note);
            if (life > 0.0f) { /* LIFE: each hit a little different, up to about -2 dB at 1 */
                e->hum = e->hum * 1664525u + 1013904223u;
                vel *= 1.0f - life * 0.22f * (float)(e->hum >> 8) * (1.0f / 16777216.0f);
            }
            e->voice[t - 2].life = life;
            e->voice[t - 2].accd = ad;
            tb_voice_trigger(&e->voice[t - 2], note, vel, acc ? 1.0f : 0.0f, legato);
            r->trig_g = v->g;
            r->trig_st = v->step;
            r->trig_rat = v->rat;
            if (v->rat == 0)
                r->slide_prev = (uint8_t)((s->flags & SF_SLIDE) != 0);
        }
        rumble_params_now(e);
    }
}

/* -------------------------------------------------------------------- DSP --- */
/* the limiter's ceiling (-1 dBFS) and the safety knee behind it: what the look-ahead misses is bent, never above 1 */
#define LIM_CEIL 0.891f
/* 8-tap windowed-sinc interpolators (Kaiser, beta 4) at 1/4, 1/2, 3/4 between taps 3 and 4: a true peak is caught to
 * within 0.05 dB */
static const float ISP[3][8] = {
    {-0.0178219f, 0.0557965f, -0.1521572f, 0.8976561f, 0.2833732f, -0.0914605f, 0.0328569f, -0.008243f},
    {-0.017639f, 0.0610465f, -0.1660083f, 0.6226008f, 0.6226008f, -0.1660083f, 0.0610465f, -0.017639f},
    {-0.008243f, 0.0328569f, -0.0914605f, 0.2833732f, 0.8976561f, -0.1521572f, 0.0557965f, -0.0178219f}};
static float safety_knee(float a)
{
    if (a > 0.93f || a < -0.93f)
        a = (a > 0.0f ? 1.0f : -1.0f) * (0.93f + 0.07f * tb_softclip((tb_absf(a) - 0.93f) * 14.285714f));
    return a;
}

/* a DJ filter's input trim: the resonance's peak (up to Q 9.6) taken back in part, so a sweep sings, not clips */
static float dj_trim(float q) { return 1.0f / (1.0f + 0.06f * (q - 0.6f)); }

/* a track's effects for this block. The filter (TP_FLT CUTOFF, TP_RES, TP_FTYPE): mode 0 off (a low-pass open, a
 * high-pass shut, the 303's track: its own), 1 LP24, 2 LP12, 3 BP, 4 HP; its cutoff glides in octaves, every 16
 * samples (and at once at a hit) the filter envelope added (AMOUNT: TP_M7 of a machine track, up to 7 octaves either
 * way). Then drive (4), crush (8). The effects sit before the track's LEVEL (a fader never changes how hard the drive
 * bites) */
typedef struct { int on, mode; float oct, q, amt, fa, fd, dg, dm, hold, cq, fin, dmix; } tfx_blk_t;
static void tfx_block(tb_engine_t *e, int t, tfx_blk_t *b)
{
    float c = tb_eff(e, t, TP_FLT), res = tb_eff(e, t, TP_RES), drv = tb_eff(e, t, TP_DRV), cr = tb_eff(e, t, TP_CRUSH);
    int m = ctrk(e, t)->machine, kind = tb_machine_desc(m)->kind, ty = (int)(tb_eff(e, t, TP_FTYPE) + 0.5f);
    float hz = tb_cut_hz(c), atk = tb_eff(e, t, TP_FE_ATK), dec = tb_eff(e, t, TP_FE_DEC);
    ty = ty < 0 || ty >= FT_N ? FT_LP24 : ty;
    b->amt = (t >= 2 && m != M_TB303 && (kind == MK_PERC || kind == MK_BASS || kind == MK_SYNTH)) ? tb_eff(e, t, TP_M7) * 7.0f : 0.0f;
    b->q = 0.6f + res * res * 9.0f;
    b->oct = 10.0f * tb_clampf(c, 0.0f, 1.0f);
    if (m == M_TB303 || (ty <= FT_LP12 && hz >= 17000.0f && b->amt >= 0.0f && res < 0.05f) ||
        (ty == FT_HP && hz <= 21.0f && b->amt <= 0.0f && res < 0.05f))
        b->mode = 0;
    else
        b->mode = ty + 1;
    b->fa = atk < 0.5f ? 1.0f : 16.0f / (atk * 0.001f * e->sr);           /* (per update: 16 samples) */
    b->fd = tb_expf(-4.6f * 16.0f / (tb_maxf(dec, 1.0f) * 0.001f * e->sr)); /* to 1 % over DECAY */
    b->on = (b->mode ? 1 : 0) | (drv > 0.001f || e->tfx_dmix[t] > 0.0f ? 4 : 0) | (cr > 0.001f ? 8 : 0);
    if (b->mode && !e->tfx_was[t]) { /* the filter comes on: from where it is set, no glide from nowhere */
        e->tfx_oct[t] = b->oct;
        e->fe_kick[t] = 1;
    }
    e->tfx_was[t] = (uint8_t)b->mode;
    b->fin = b->mode == FT_BP + 1 ? 1.0f : dj_trim(b->q);
    b->dmix = drv > 0.001f ? 1.0f : 0.0f;
    b->dg = 1.0f + drv * 9.0f;
    b->dm = 1.0f / (1.0f + drv * 2.5f);
    b->hold = 1.0f / (1.0f + cr * cr * 31.0f);           /* the held samples' rate, of the sample rate */
    b->cq = tb_exp2f(15.0f - cr * 11.0f);                 /* 16 bits .. 4 */
}
/* every track with a sound runs through here every sample: its signal TB_OS_LAT samples late whether its drive runs
 * or not (switching the drive on never shifts the time); upd: every 16th sample (the filter's envelope and glide) */
static float tfx_tick(tb_engine_t *e, int t, const tfx_blk_t *b, float x, int upd)
{
    if (upd) { /* the filter envelope runs whether the filter does or not (a hit's rise is never lost) */
        if (e->fe_up[t]) {
            e->fe_v[t] += b->fa;
            if (e->fe_v[t] >= 1.0f) {
                e->fe_v[t] = 1.0f;
                e->fe_up[t] = 0;
            }
        } else if (e->fe_v[t] > 1e-4f) {
            e->fe_v[t] *= b->fd;
        } else {
            e->fe_v[t] = 0.0f;
        }
    }
    if (b->mode) {
        float lo, bp, hi;
        if (upd || e->fe_kick[t]) {
            float hz;
            e->tfx_oct[t] += (b->oct - e->tfx_oct[t]) * 0.35f;
            hz = 20.0f * tb_exp2f(e->tfx_oct[t] + e->fe_v[t] * e->fe_pk[t] * b->amt);
            tb_svf_set(&e->tfx_c[t], hz, b->q, e->sr);
            if (b->mode == FT_LP24 + 1)
                tb_svf_set(&e->tfx_c2[t], hz, 0.54f, e->sr);
            e->fe_kick[t] = 0;
        }
        x *= b->fin;
        if (b->mode == FT_LP24 + 1)
            x = tb_svf_lp(&e->tfx_f2[t], &e->tfx_c2[t], x);
        tb_svf_run_sat(&e->tfx_f[t], &e->tfx_c[t], x, &lo, &bp, &hi);
        x = b->mode <= FT_LP12 + 1 ? lo : (b->mode == FT_BP + 1 ? bp * e->tfx_c[t].k : hi);
    }
    tb_os_push(&e->tfx_os[t], x);
    if (b->on & 4) { /* the drive at twice the rate; it fades in and out over ~3 ms */
        float d = tb_os_dry(&e->tfx_os[t]);
        e->tfx_dmix[t] += (b->dmix - e->tfx_dmix[t]) * 0.008f;
        if (b->dmix == 0.0f && e->tfx_dmix[t] < 0.001f)
            e->tfx_dmix[t] = 0.0f;
        x = d + ((e->eco ? tb_softclip(d * b->dg) * b->dm : tb_os_clip(&e->tfx_os[t], b->dg, b->dm)) - d) * e->tfx_dmix[t];
    } else {
        x = tb_os_dry(&e->tfx_os[t]);
    }
    if (b->on & 8) {
        e->tfx_ph[t] += b->hold;
        if (e->tfx_ph[t] >= 1.0f) {
            e->tfx_ph[t] -= 1.0f;
            e->tfx_hold[t] = (float)tb_floori(x * b->cq + 0.5f) / b->cq;
        }
        x = e->tfx_hold[t];
    }
    return x;
}

static void dsp(tb_engine_t *e, float *l, float *r, uint32_t n)
{
    uint32_t i;
    int t, tap = (int)G(e, R_TAP), post = G(e, R_TAP_POST) > 0.5f, mode = (int)G(e, SH_MODE), slice = e->pi_on[PI_SLICE];
    float sm = tb_smooth_coef(5.0f, e->sr), master = GB(e, G_MASTER);
    float send = tb_eff(e, TRK_KICK, TP_SEND), klvl = tb_eff(e, TRK_KICK, TP_LEVEL) * (e->prj.mute[TRK_KICK] ? 0.0f : 1.0f);
    float kpan = tb_eff(e, TRK_KICK, TP_PAN), kgl = tb_minf(1.0f, 1.0f - kpan), kgr = tb_minf(1.0f, 1.0f + kpan);
    float lbeats = tb_sync_beats((int)G(e, SH_LSYNC)), len_s = lbeats > 0.0f ? lbeats * 60.0f / tb_clampf(GB(e, G_TEMPO), 20.0f, 400.0f) : G(e, SH_LEN) * 0.001f, shift = G(e, SH_SHIFT), depth = G(e, SH_DEPTH);
    float hidepth = G(e, SH_SPLIT) >= 1.0f ? G(e, SH_HIDEPTH) : depth;
    int ab = (int)(G(e, SH_AB) + 0.5f) & 1, lp = (int)G(e, SH_LOOP);
    const tb_curve_t *cu = &e->prj.curve[ab];
    float loop_steps = lp == 0 ? 4.0f : (lp == 1 ? 16.0f : 32.0f), inv_step = 1.0f / e->step_len;
    float tl[TB_NTRK], tsend[TB_NTRK], tgl[TB_NTRK], tgr[TB_NTRK], tduck[TB_NTRK], tdk_r[TB_NTRK];
    int tdk_src[TB_NTRK], dk_used = 0;
    float fx_duck = G(e, FX_DUCK), duck_a = 1.0f - tb_expf(-1000.0f * e->inv_sr), duck_r = tb_expf(-1.0f / (0.9f * e->step_len));
    float ms_wet = G(e, MS_DMIX), rise_lv = 0.0f;
    tb_svf_coef_t rise_c;
    uint32_t active = 0, band_mask = 0, rep_mask = 0;
    int rep_kick = 0, rep_rumble = 0, rep_on = e->pi_on[PI_REPEAT];
    if (slice) { /* RUMBLE SLICE: the alternative curve, over a beat, in sync */
        mode = SHM_CLOCK;
        cu = &e->slice_curve;
        loop_steps = 4.0f;
        shift = 0.0f;
        depth = hidepth = 1.0f;
    }
    if (e->pi_on[PI_BAND]) {
        int bt = (int)GB(e, PI_BAND_T);
        if (bt != PT_KICK && bt != PT_RUMBLE)
            band_mask = tb_target_tracks(e, bt);
    }
    if (!rep_on) /* not repeating: the recording follows the target setting */
        e->rep_tgt = (uint8_t)GB(e, PI_REPEAT_T);
    if (e->rep_tgt == PT_KICK)
        rep_kick = 1;
    else if (e->rep_tgt == PT_RUMBLE)
        rep_rumble = 1;
    else
        rep_mask = tb_target_tracks(e, e->rep_tgt);
    for (t = 2; t < TB_NTRK; t++) {
        float pan = tb_eff(e, t, TP_PAN);
        tl[t] = tb_eff(e, t, TP_LEVEL) * (e->prj.mute[t] ? 0.0f : 1.0f);
        tsend[t] = tb_eff(e, t, TP_SEND);
        tduck[t] = tb_eff(e, t, TP_DUCK);
        { /* its duck: against the kick (back over about a step) or a fixed beat (over about half the unit) */
            static const float UNIT[DK_N] = {0.9f, 0.45f, 0.9f, 1.8f, 3.6f};
            int s = (int)tb_eff(e, t, TP_DK_SRC);
            s = s < 0 || s >= DK_N ? DK_KICK : s;
            tdk_src[t] = s;
            tdk_r[t] = tb_expf(-1.0f / (UNIT[s] * tb_clampf(tb_eff(e, t, TP_DK_REL), 0.25f, 4.0f) * e->step_len));
            if (tduck[t] > 0.0f)
                dk_used |= 1 << s;
        }
        if (ctrk(e, t)->machine == M_TB303) /* the 303's DELAY: its own send into the FX delay */
            tsend[t] = tb_maxf(tsend[t], tb_eff(e, t, TP_M3));
        tgl[t] = tb_minf(1.0f, 1.0f - pan);
        tgr[t] = tb_minf(1.0f, 1.0f + pan);
        if (ctrk(e, t)->machine != M_NONE) {
            active |= 1u << t;
            voice_params_now(e, t);
        }
    }
    tfx_blk_t tfx[TB_NTRK];
    int ms_on, ms_mode, ms_drv, drv_on;
    float ms_lo_g, ms_hi_g, ms_dg, ms_dm, ms_glue, ms_lo_c, ms_hi_c, ms_att, ms_rel, ms_fin = 1.0f;
    float gl_th = 0.0f, gl_slope = 0.0f, gl_mk = 0.0f, gl_hp = 0.0f, gl_gs = 0.0f, lim_att, lim_rel;
    int fin, fin_on;
    float fin_th, fin_sl, fin_pt, fin_att, fin_rel, fin_hc, fin_mkc, fin_ps, fin_gs, fin_k;
    for (t = 0; t < TB_NTRK; t++)
        if (t != TRK_RUMBLE)
            tfx_block(e, t, &tfx[t]);
    {   /* the master bus */
        float flt = G(e, MS_FLT), lo = G(e, MS_LOW), hi = G(e, MS_HIGH), drv = G(e, MS_DRIVE);
        ms_glue = G(e, MS_GLUE);
        float mq = 0.6f + G(e, MS_RES) * G(e, MS_RES) * 9.0f;
        ms_mode = flt <= -TB_DJ_DEAD ? 1 : (flt >= TB_DJ_DEAD ? 2 : 0);
        ms_drv = drv > 0.001f || e->ms_dmix > 0.0f;
        ms_on = ms_mode || lo != 0.0f || hi != 0.0f || ms_drv || ms_glue > 0.001f;
        if (ms_mode) {
            tb_svf_set(&e->ms_c, tb_dj_hz(flt), mq, e->sr);
            if (!e->ms_was)
                e->ms_cn = e->ms_c;
            ms_fin = dj_trim(mq);
        }
        e->ms_was = (uint8_t)ms_mode;
        ms_lo_g = tb_db(lo) - 1.0f;
        ms_hi_g = tb_db(hi) - 1.0f;
        /* DRIVE: up to 4x into the clip, its output matched to its input for a sine at -3 dBFS (a kick's peak: the
         * bus gets denser and a little louder, not squashed), at twice the rate */
        ms_dg = 1.0f + drv * 3.0f;
        ms_dm = 1.0f;
        if (drv > 0.001f) {
            float si = 0.0f, so = 0.0f;
            int k;
            for (k = 0; k < 16; k++) {
                float x = 0.708f * tb_sin_turns(((float)k + 0.5f) * (1.0f / 32.0f)), y = tb_softclip(x * ms_dg);
                si += x * x;
                so += y * y;
            }
            ms_dm = tb_exp2f(0.5f * tb_log2f(si / tb_maxf(so, 1e-12f)));
        }
        ms_lo_c = tb_onepole_coef(150.0f, e->sr);
        ms_hi_c = tb_onepole_coef(5000.0f, e->sr);
        /* GLUE: an RMS detector on the mid (a gentle 6 dB high-pass at 60 Hz in the side chain: the kick counts, its
         * sub does not dominate), threshold -10 .. -22 dB, ratio 1.5 .. 3, a 6 dB knee, attack 25 ms (the kick's click
         * passes), release 250 ms; the gain computer every 8 samples; the make-up follows the reduction's average over
         * ~2 s, so GLUE changes the dynamics, not the loudness */
        ms_att = tb_smooth_coef(25.0f, e->sr);
        ms_rel = tb_smooth_coef(250.0f, e->sr);
        if (ms_glue > 0.001f) {
            float ratio = 1.5f + 1.5f * ms_glue;
            gl_th = -10.0f - 12.0f * ms_glue;
            gl_slope = 1.0f - 1.0f / ratio;
            gl_mk = tb_smooth_coef(2000.0f, e->sr) * 8.0f; /* (per gain-computer step: every 8 samples) */
            gl_hp = tb_onepole_coef(60.0f, e->sr);
            gl_gs = tb_smooth_coef(2.0f, e->sr);
        }
    }
    /* FINISH: a bus compressor in the manner of a console's (an RMS detector on the mid, 90 Hz high-passed twice: the
     * kick's sub does not pump the mix; attack 15 ms: the click passes; release 180 ms; a 6 dB knee; its make-up
     * follows the reduction's average over ~2 s: it holds the mix together, it does not make it louder), then the push
     * (and MASTER) into a soft clip at twice the rate that rounds the kick's peaks off; the limiter catches the rest */
    {
        static const float F_TH[4] = {-17.0f, -17.0f, -17.0f, -18.0f}, F_SL[4] = {0.33f, 0.33f, 0.5f, 0.5f};
        static const float F_PUSH[4] = {1.0f, 1.2589f, 1.6788f, 2.2387f}; /* 0, +2, +4.5, +7 dB */
        static const float F_K[4] = {0.6f, 0.6f, 0.5f, 0.45f};            /* where the clip starts to bend */
        fin = (int)G(e, MS_FINISH);
        fin = fin < 0 ? 0 : (fin > 3 ? 3 : fin);
        fin_on = fin > 0 || e->fin_mix > 0.0f;
        fin_th = F_TH[fin];
        fin_sl = F_SL[fin];
        fin_pt = F_PUSH[fin];
        fin_k = F_K[fin];
        fin_att = tb_smooth_coef(15.0f, e->sr);
        fin_rel = tb_smooth_coef(180.0f, e->sr);
        fin_hc = tb_onepole_coef(90.0f, e->sr);
        fin_mkc = tb_smooth_coef(2000.0f, e->sr) * 8.0f;
        fin_ps = tb_smooth_coef(60.0f, e->sr);
        fin_gs = tb_smooth_coef(2.0f, e->sr);
    }
    drv_on = G(e, MS_DRIVE) > 0.001f;
    lim_att = 1.0f - tb_expf(-5.0f / (float)(e->lim_len > 0 ? e->lim_len : 1));
    lim_rel = tb_smooth_coef(80.0f, e->sr);
    {   /* the macro glides (about 250 ms) */
        float a = tb_minf(1.0f, (float)n / (0.25f * e->sr));
        e->macro += (e->macro_target - e->macro) * a;
        if (e->macro < 0.0001f && e->macro_target == 0.0f)
            e->macro = 0.0f;
    }
    {   /* the riser: up over MACRO_RISE bars while the macro is held (noise through a band-pass from 300 Hz to 8 kHz),
         * gone in 80 ms when it is let go */
        static const float RB[5] = {0.0f, 1.0f, 2.0f, 4.0f, 8.0f};
        int rz = (int)GB(e, MACRO_RISE);
        rz = rz < 0 ? 0 : (rz > 4 ? 4 : rz);
        if (e->macro_target > 0.0f && rz > 0)
            e->rise = tb_minf(1.0f, e->rise + (float)n / (RB[rz] * 16.0f * e->step_len));
        else
            e->rise = tb_maxf(0.0f, e->rise - (float)n / (0.08f * e->sr));
        if (e->rise > 0.0f) {
            tb_svf_set(&rise_c, 300.0f * tb_exp2f(e->rise * 4.7f), 2.0f, e->sr);
            rise_lv = 0.22f * e->rise * e->rise * tb_maxf(e->macro_target, e->macro);
        }
    }
    for (i = 0; i < n; i++) {
        tb_kick_out_t ko = tb_kick_tick(&e->kick);
        float x, y, dry, ph, oL, oR, gL = 0.0f, gR = 0.0f, fx_in = 0.0f, fxo, rec = 0.0f, lyr = 0.0f, dk;
        int glide;
        if (e->duck_att) { /* the side chain: down in ~1 ms, back over about a step */
            e->duck_env += (1.0f - e->duck_env) * duck_a;
            if (e->duck_env > 0.97f)
                e->duck_att = 0;
        } else {
            e->duck_env *= duck_r;
        }
        dk = e->duck_env;
        if (dk_used) { /* the tracks' own ducks: the kick's hits, or each new 1/16, 1/8, 1/4, 1/2 of the song */
            int s, trg = 0;
            if (e->playing)
                for (s = DK_16; s < DK_N; s++)
                    if (dk_used >> s & 1) {
                        int32_t u = tb_floori(e->play_steps * (s == DK_16 ? 1.0f : s == DK_8 ? 0.5f : s == DK_4 ? 0.25f : 0.125f));
                        if (u != e->dk_unit[s]) {
                            e->dk_unit[s] = u;
                            trg |= 1 << s;
                        }
                    }
            for (t = 2; t < TB_NTRK; t++) {
                if (tdk_src[t] == DK_KICK ? e->duck_att : (trg >> tdk_src[t] & 1))
                    e->tdk_att[t] = 1;
                if (e->tdk_att[t]) {
                    e->tdk_env[t] += (1.0f - e->tdk_env[t]) * duck_a;
                    if (e->tdk_env[t] > 0.97f)
                        e->tdk_att[t] = 0;
                } else {
                    e->tdk_env[t] *= tdk_r[t];
                }
            }
        }
        if (e->lyr_env > 1e-4f) { /* the kick's layer */
            if (e->lyr_type == 2) {
                e->lyr_seed = e->lyr_seed * 1664525u + 1013904223u;
                lyr = tb_svf_bp(&e->lyr_f, &e->lyr_c, (float)(int32_t)e->lyr_seed * (1.0f / 2147483648.0f));
            } else {
                lyr = tb_sin_turns(e->lyr_ph);
                e->lyr_ph += e->lyr_inc;
                if (e->lyr_ph >= 1.0f)
                    e->lyr_ph -= 1.0f;
                if (e->lyr_type == 3) {
                    lyr = (lyr + 0.8f * tb_sin_turns(e->lyr_ph2)) * 0.6f;
                    e->lyr_ph2 += e->lyr_inc2;
                    if (e->lyr_ph2 >= 1.0f)
                        e->lyr_ph2 -= 1.0f;
                }
            }
            lyr *= e->lyr_env * e->lyr_amp;
            e->lyr_env *= e->lyr_dec;
        }
        e->send_now += (send - e->send_now) * sm;
        e->kick_lvl_now += (klvl - e->kick_lvl_now) * sm;
        e->master_now += (master - e->master_now) * sm;
        x = tb_rumble_tap(&e->rumble, ko.pre, ko.post, ko.tailw, tap, post) * e->send_now + ko.ghost;
        if (e->playing) {
            ph = e->play_steps;
            ph -= loop_steps * (float)tb_floori(ph / loop_steps);
            ph /= loop_steps;
        } else {
            ph = 0.0f;
        }
        tb_shaper_tick(&e->shaper, cu, mode, len_s, e->inv_sr, ph, shift, depth, hidepth);
        y = tb_rumble_tick(&e->rumble, x, e->shaper.g_lo, e->shaper.g_hi);
        glide = ((e->now + i) & 15u) == 0u;
        dry = tfx_tick(e, TRK_KICK, &tfx[TRK_KICK], ko.post + lyr, glide) * e->kick_lvl_now;
        e->scope_pk[TRK_KICK] += tb_absf(dry);
        e->scope_pk[TRK_RUMBLE] += tb_absf(y);
        e->scope_n++;
        oL = dry * kgl;
        oR = dry * kgr;
        if (rep_kick) {
            gL += oL;
            gR += oR;
            oL = oR = 0.0f;
        }
        if (rep_rumble) { /* (the side: the hall in stereo above ~150 Hz) */
            gL += y + e->rumble.side;
            gR += y - e->rumble.side;
        } else {
            oL += y + e->rumble.side;
            oR += y - e->rumble.side;
        }
        /* the machine tracks */
        for (t = 2; t < TB_NTRK; t++) {
            float o;
            e->lvl_now[t] += (tl[t] - e->lvl_now[t]) * sm;
            e->snd_now[t] += (tsend[t] - e->snd_now[t]) * sm;
            e->band_now[t] += (((band_mask >> t) & 1u ? 1.0f : 0.0f) - e->band_now[t]) * sm;
            if (!(active >> t & 1u))
                continue;
            o = tfx_tick(e, t, &tfx[t], tb_voice_tick(&e->voice[t - 2]), glide) * e->lvl_now[t] * (1.0f - tduck[t] * e->tdk_env[t]);
            if (e->band_now[t] > 0.0005f) { /* BAND CUT on a track: narrowed to a band-pass */
                float bp = tb_svf_bp(&e->band_f[t], &e->band_c, o);
                o += (bp * 1.4f - o) * e->band_now[t];
            }
            e->trk_meter[t] = tb_maxf(e->trk_meter[t] * 0.99993f, tb_absf(o));
            e->scope_pk[t] += tb_absf(o);
            fx_in += o * e->snd_now[t];
            if (rep_mask >> t & 1u) {
                gL += o * tgl[t];
                gR += o * tgr[t];
            } else {
                oL += o * tgl[t];
                oR += o * tgr[t];
            }
        }
        /* the FX delay: dark, soft-clipped feedback */
        {
            float rp, fr, a, b;
            int32_t i0, i1;
            e->fx_t += (e->fx_t_target - e->fx_t) * 0.0008f;
            rp = (float)e->fx_w - e->fx_t;
            if (rp < 0.0f)
                rp += (float)TB_FX_MAX;
            i0 = (int32_t)rp;
            fr = rp - (float)i0;
            i1 = i0 + 1 >= TB_FX_MAX ? 0 : i0 + 1;
            a = (float)e->fx[i0] * (1.0f / 8192.0f);
            b = (float)e->fx[i1] * (1.0f / 8192.0f);
            fxo = a + (b - a) * fr;
            e->fx_lp = fxo + (e->fx_lp - fxo) * e->fx_lp_c;
            {
                float fb = e->fx_lp;
                if (e->fx_hp_on) { /* FX HP: each repeat thinner (dub) */
                    e->fx_hpz = fb + (e->fx_hpz - fb) * e->fx_hp_c;
                    fb -= e->fx_hpz;
                }
                e->fx[e->fx_w] = (int16_t)(tb_clampf(fx_in + tb_softclip(fb * e->fx_fb * 1.1f) * 0.91f, -3.99f, 3.99f) * 8192.0f);
            }
            if (++e->fx_w >= TB_FX_MAX)
                e->fx_w = 0;
            fxo *= e->fx_level * (1.0f - fx_duck * dk);
            oL += fxo;
            oR += fxo;
        }
        /* REPEAT: the target recorded while it plays, looped while held (a 64-sample window at the seams) */
        e->rep_mix += ((rep_on ? 1.0f : 0.0f) - e->rep_mix) * sm;
        e->tape_mix += ((e->tape_on ? 1.0f : 0.0f) - e->tape_mix) * sm;
        if (e->tape_on || e->tape_mix > 0.0005f) {
            /* (TAPE STOP writes the buffer: the REPEAT neither records nor plays) */
        } else if (!rep_on) {
            e->rep[e->rep_w] = (int16_t)(tb_clampf((gL + gR) * 0.5f, -3.99f, 3.99f) * 8192.0f);
            if (++e->rep_w >= TB_REP_MAX)
                e->rep_w = 0;
        } else if (e->rep_len > 0) {
            int32_t k = e->rep_start + e->rep_pos;
            float w = tb_minf(1.0f, tb_minf((float)e->rep_pos, (float)(e->rep_len - e->rep_pos)) * (1.0f / 64.0f));
            if (k >= TB_REP_MAX)
                k -= TB_REP_MAX;
            rec = (float)e->rep[k] * (1.0f / 8192.0f) * w;
            if (++e->rep_pos >= e->rep_len)
                e->rep_pos = 0;
        }
        oL += gL * (1.0f - e->rep_mix) + rec * e->rep_mix;
        oR += gR * (1.0f - e->rep_mix) + rec * e->rep_mix;
        if (rise_lv > 0.0f) { /* the macro's riser */
            float nl, nr;
            e->rise_seed = e->rise_seed * 1664525u + 1013904223u;
            nl = (float)(int32_t)e->rise_seed * (1.0f / 2147483648.0f);
            e->rise_seed = e->rise_seed * 1664525u + 1013904223u;
            nr = (float)(int32_t)e->rise_seed * (1.0f / 2147483648.0f);
            oL += tb_svf_bp(&e->rise_f[0], &rise_c, nl) * rise_lv;
            oR += tb_svf_bp(&e->rise_f[1], &rise_c, nr) * rise_lv;
        }
        if (e->tape_on || e->tape_mix > 0.0005f) { /* TAPE STOP: the mix read behind, ever slower */
            float rp = e->tape_rp, fr, a, b, tp;
            int32_t i0, i1;
            e->rep[e->rep_w] = (int16_t)(tb_clampf((oL + oR) * 0.5f, -3.99f, 3.99f) * 8192.0f);
            if (++e->rep_w >= TB_REP_MAX)
                e->rep_w = 0;
            i0 = (int32_t)rp;
            fr = rp - (float)i0;
            i1 = i0 + 1 >= TB_REP_MAX ? 0 : i0 + 1;
            a = (float)e->rep[i0] * (1.0f / 8192.0f);
            b = (float)e->rep[i1] * (1.0f / 8192.0f);
            tp = (a + (b - a) * fr) * tb_minf(1.0f, e->tape_rate * 3.0f);
            e->tape_rp += e->tape_rate;
            if (e->tape_rp >= (float)TB_REP_MAX)
                e->tape_rp -= (float)TB_REP_MAX;
            e->tape_rate = tb_maxf(0.0f, e->tape_rate - e->tape_dec);
            oL += (tp - oL) * e->tape_mix;
            oR += (tp - oR) * e->tape_mix;
        }
        /* the master bus: 20 Hz high-pass (always), then DJ filter, shelves, drive, glue; a NaN stopped before its
         * filters (their state would hold it: silence for good) */
        if (!(oL == oL) || !(oR == oR)) {
            e->nan_count++;
            oL = oR = 0.0f;
        }
        oL = tb_svf_hp(&e->ms_dc[0], &e->ms_dc_c, oL);
        oR = tb_svf_hp(&e->ms_dc[1], &e->ms_dc_c, oR);
        if (ms_on) {
            float io[2];
            int c;
            io[0] = oL;
            io[1] = oR;
            if (ms_mode && glide)
                tb_svf_glide(&e->ms_cn, &e->ms_c, 0.3f);
            if (ms_drv) {
                e->ms_dmix += ((drv_on ? 1.0f : 0.0f) - e->ms_dmix) * 0.008f;
                if (!drv_on && e->ms_dmix < 0.001f)
                    e->ms_dmix = 0.0f;
            }
            for (c = 0; c < 2; c++) {
                float x = io[c], lo, bp, hi;
                if (ms_mode) {
                    tb_svf_run_sat(&e->ms_f[c], &e->ms_cn, x * ms_fin, &lo, &bp, &hi);
                    x = ms_mode == 1 ? lo : hi;
                }
                e->ms_lo[c] = x + (e->ms_lo[c] - x) * ms_lo_c;
                e->ms_hi[c] = x + (e->ms_hi[c] - x) * ms_hi_c;
                x += e->ms_lo[c] * ms_lo_g + (x - e->ms_hi[c]) * ms_hi_g;
                tb_os_push(&e->ms_os[c], x); /* (the drive's latency only while it runs: switching it is rare) */
                if (ms_drv) {
                    float d = tb_os_dry(&e->ms_os[c]);
                    x = d + ((e->eco ? tb_softclip(d * ms_dg) * ms_dm : tb_os_clip(&e->ms_os[c], ms_dg, ms_dm)) - d) * e->ms_dmix * ms_wet;
                }
                io[c] = x;
            }
            if (ms_glue > 0.001f) {
                float m = (io[0] + io[1]) * 0.5f, hp, pw;
                e->ms_sc = m + (e->ms_sc - m) * gl_hp;
                hp = m - e->ms_sc;
                pw = hp * hp;
                e->ms_env += (pw - e->ms_env) * (pw > e->ms_env ? ms_att : ms_rel);
                if (glide || ((e->now + i) & 7u) == 0u) {
                    float lv = 3.0103f * tb_log2f(e->ms_env + 1e-12f), over = lv - gl_th, red;
                    if (over <= -3.0f)
                        red = 0.0f;
                    else if (over < 3.0f) /* the knee */
                        red = gl_slope * (over + 3.0f) * (over + 3.0f) * (1.0f / 12.0f);
                    else
                        red = gl_slope * over;
                    e->ms_mk += (red - e->ms_mk) * gl_mk;
                    e->ms_gr_t = tb_db(e->ms_mk - red);
                }
                e->ms_gr += (e->ms_gr_t - e->ms_gr) * gl_gs;
                io[0] *= e->ms_gr;
                io[1] *= e->ms_gr;
            } else {
                e->ms_gr = e->ms_gr_t = 1.0f;
                e->ms_env = e->ms_mk = 0.0f;
            }
            oL = io[0];
            oR = io[1];
        }
        if (fin_on) { /* FINISH's compressor (stereo-linked, on the mid) */
            float m = (oL + oR) * 0.5f, x1, pw;
            e->fin_h1 = m + (e->fin_h1 - m) * fin_hc;
            x1 = m - e->fin_h1;
            e->fin_h2 = x1 + (e->fin_h2 - x1) * fin_hc;
            x1 -= e->fin_h2;
            pw = x1 * x1;
            e->fin_env += (pw - e->fin_env) * (pw > e->fin_env ? fin_att : fin_rel);
            if (glide || ((e->now + i) & 7u) == 0u) {
                float lv = 3.0103f * tb_log2f(e->fin_env + 1e-12f), over = lv - fin_th, red;
                if (over <= -3.0f)
                    red = 0.0f;
                else if (over < 3.0f) /* the knee */
                    red = fin_sl * (over + 3.0f) * (over + 3.0f) * (1.0f / 12.0f);
                else
                    red = fin_sl * over;
                e->fin_mk += (red - e->fin_mk) * fin_mkc;
                e->fin_red = red;
                e->fin_gr_t = tb_db(e->fin_mk - red);
            }
            e->fin_gr += (e->fin_gr_t - e->fin_gr) * fin_gs;
            e->fin_push += (fin_pt - e->fin_push) * fin_ps;
            e->fin_mix += ((fin ? 1.0f : 0.0f) - e->fin_mix) * 0.004f;
            if (!fin && e->fin_mix < 0.001f) { /* off: as it was, and its states start again */
                e->fin_mix = e->fin_env = e->fin_mk = e->fin_red = 0.0f;
                e->fin_gr = e->fin_gr_t = e->fin_push = 1.0f;
            }
        }
        { /* the limiter: the peak (and the inter-sample peak between the last two samples) sets the gain the delayed
           * signal gets 1 ms later; the gain holds over the look-ahead, then releases in ~80 ms */
            float a = oL * e->master_now, b = oR * e->master_now, pk, need;
            int32_t rd;
            if (fin_on) { /* FINISH: the compressor's gain, the push, the clip (ceiling 0.88, just under the limiter's) */
                float w = e->fin_mix, g = 1.0f + (e->fin_gr * e->fin_push - 1.0f) * w, da, db;
                tb_os_push(&e->fin_os[0], a * g);
                tb_os_push(&e->fin_os[1], b * g);
                da = tb_os_dry(&e->fin_os[0]);
                db = tb_os_dry(&e->fin_os[1]);
                if (e->eco) {
                    a = da + (tb_knee(da, fin_k, 0.88f) - da) * w;
                    b = db + (tb_knee(db, fin_k, 0.88f) - db) * w;
                } else {
                    a = da + (tb_os_knee(&e->fin_os[0], fin_k, 0.88f) - da) * w;
                    b = db + (tb_os_knee(&e->fin_os[1], fin_k, 0.88f) - db) * w;
                }
            }
            if (!(a == a) || !(b == b)) { /* (from the master bus itself: its states start again) */
                e->nan_count++;
                a = b = 0.0f;
                e_zero(e->ms_dc, sizeof e->ms_dc);
                e_zero(e->ms_f, sizeof e->ms_f);
                e_zero(e->ms_lo, sizeof e->ms_lo);
                e_zero(e->ms_hi, sizeof e->ms_hi);
                e_zero(e->ms_os, sizeof e->ms_os);
                e_zero(e->fin_os, sizeof e->fin_os);
                e->fin_h1 = e->fin_h2 = e->fin_env = 0.0f;
            }
            pk = tb_maxf(tb_absf(a), tb_absf(b));
            if (!e->eco) {
                int c, j, f;
                for (c = 0; c < 2; c++) {
                    float *h = e->lim_h[c];
                    for (j = 0; j < 7; j++)
                        h[j] = h[j + 1];
                    h[7] = c ? b : a;
                    for (f = 0; f < 3; f++) {
                        float v = 0.0f;
                        for (j = 0; j < 8; j++)
                            v += ISP[f][j] * h[j];
                        pk = tb_maxf(pk, tb_absf(v));
                    }
                }
            }
            need = pk > LIM_CEIL ? LIM_CEIL / pk : 1.0f;
            if (need <= e->lim_hold) {
                e->lim_hold = need;
                e->lim_cnt = e->lim_len + 6;
            } else if (e->lim_cnt > 0) {
                e->lim_cnt--;
            } else {
                e->lim_hold += (1.0f - e->lim_hold) * lim_rel;
            }
            e->lim_g += (e->lim_hold - e->lim_g) * (e->lim_hold < e->lim_g ? lim_att : 1.0f);
            e->lim_buf[0][e->lim_w] = a;
            e->lim_buf[1][e->lim_w] = b;
            rd = e->lim_w - e->lim_len;
            if (rd < 0)
                rd += TB_LIM_MAX;
            if (++e->lim_w >= TB_LIM_MAX)
                e->lim_w = 0;
            a = safety_knee(e->lim_buf[0][rd] * e->lim_g);
            b = safety_knee(e->lim_buf[1][rd] * e->lim_g);
            l[i] = a;
            r[i] = b;
            e->peak_l = tb_maxf(e->peak_l * 0.99995f, tb_absf(a));
            e->scope_pk[TB_NTRK] += tb_absf(a) + tb_absf(b);
            e->peak_r = tb_maxf(e->peak_r * 0.99995f, tb_absf(b));
        }
        if (e->playing) {
            e->play_steps += inv_step;
            if (e->play_steps >= 512.0f)
                e->play_steps -= 512.0f;
        }
    }
}

/* the track LFOs for this block: in note values on the song's steps; RANDOM a new value each cycle */
static const float LFO_STEPS[11] = {1.0f, 2.0f, 8.0f / 3.0f, 4.0f, 6.0f, 8.0f, 16.0f, 32.0f, 64.0f, 128.0f, 256.0f};
static void lfo_update(tb_engine_t *e)
{
    int t, k;
    for (k = 0; k < TB_MOD_NG; k++)
        e->gmod[k] = 0.0f;
    for (t = 0; t < TB_NTRK; t++) { /* the ENVs: rise from where they were, fall to about 1 % over DECAY */
        tb_trkrt_t *r = &e->rt[t];
        float d = tb_eff(e, t, TP_ENV_DEPTH), raw = 0.0f;
        if (r->env_on) {
            float dt = (float)(int32_t)(e->now - r->env_t0) * e->inv_sr, a = tb_eff(e, t, TP_ENV_ATK) * 0.001f,
                  dc = tb_maxf(tb_eff(e, t, TP_ENV_DEC), 1.0f) * 0.001f;
            dt = tb_maxf(dt, 0.0f);
            if (dt < a)
                raw = r->env_from + (1.0f - r->env_from) * dt / a;
            else {
                raw = tb_expf(-4.6f * (dt - a) / dc);
                if (raw < 1e-4f) {
                    raw = 0.0f;
                    r->env_on = 0;
                }
            }
        }
        e->env_raw[t] = raw;
        e->env_v[t] = (d > -0.0001f && d < 0.0001f) ? 0.0f : raw * d;
    }
    for (t = 0; t < TB_NTRK; t++) {
        const tb_track_t *tk = ctrk(e, t);
        float d = tb_eff(e, t, TP_LFO_DEPTH), st, x, y, c;
        int r, sh;
        if (d > -0.0001f && d < 0.0001f) {
            e->lfo_v[t] = 0.0f;
            continue;
        }
        r = tb_floori(tk->p[TP_LFO_RATE] + 0.5f);
        st = LFO_STEPS[r < 0 ? 0 : (r > 10 ? 10 : r)];
        c = (float)tb_floori(e->lfo_pos / st); /* the cycle */
        x = e->lfo_pos / st - c;              /* where in it, 0..1 */
        sh = tb_floori(tk->p[TP_LFO_SHAPE] + 0.5f);
        switch (sh) {
        case 1: y = x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x; break; /* triangle */
        case 2: y = 1.0f - 2.0f * x; break;                              /* saw down */
        case 3: y = 2.0f * x - 1.0f; break;                              /* saw up */
        case 4: y = x < 0.5f ? 1.0f : -1.0f; break;                      /* square */
        case 5: { /* random: one value per cycle, the same for the same cycle */
            uint32_t h = (uint32_t)(int32_t)c * 2654435761u ^ (uint32_t)(t + 1) * 40503u;
            h ^= h >> 15;
            h *= 2246822519u;
            h ^= h >> 13;
            y = (float)(h >> 8) * (2.0f / 16777216.0f) - 1.0f;
            break;
        }
        default: y = tb_sin_turns(x); break;
        }
        e->lfo_v[t] = y * d;
    }
    for (t = 0; t < TB_NTRK; t++) { /* the song's targets: the sum of the tracks' LFOs and ENVs on each */
        const tb_track_t *tk = ctrk(e, t);
        int ld = tb_floori(tk->p[TP_LFO_DEST] + 0.5f) - TB_MOD_TRK - 1, ed = tb_floori(tk->p[TP_ENV_DEST] + 0.5f) - TB_MOD_TRK - 1;
        if (ld >= 0 && ld < TB_MOD_NG)
            e->gmod[ld] += e->lfo_v[t];
        if (ed >= 0 && ed < TB_MOD_NG)
            e->gmod[ed] += e->env_v[t];
    }
}

void tb_engine_render(tb_engine_t *e, float *l, float *r, uint32_t n)
{
    drain(e);
    if (!(GB(e, CLK_IN) > 0.5f && (e->ext_run || e->ext_wait))) { /* MIDI clock out: 24 ticks a beat, always */
        e->clk_ph += (float)n * 0.4f * tb_clampf(GB(e, G_TEMPO), 20.0f, 400.0f) * e->inv_sr;
        while (e->clk_ph >= 1.0f) {
            e->clk_ph -= 1.0f;
            e->clk_out++;
        }
    }
    lfo_update(e);
    kick_params_now(e);
    rumble_params_now(e);
    fx_params_now(e);
    while (n > 0) {
        uint32_t chunk = n;
        if (e->playing)
            while (e->until - 0.5f * e->step_len < (float)n + 1.0f)
                schedule_step(e);
        while (e->nev && (int32_t)(e->ev[0].at - e->now) <= 0) {
            tb_evt_t v = e->ev[0];
            uint32_t k;
            for (k = 1; k < e->nev; k++)
                e->ev[k - 1] = e->ev[k];
            e->nev--;
            fire(e, &v);
        }
        if (e->nev) {
            uint32_t d = e->ev[0].at - e->now;
            if (d < chunk)
                chunk = d;
        }
        dsp(e, l, r, chunk);
        l += chunk;
        r += chunk;
        n -= chunk;
        e->now += chunk;
        if (e->playing)
            e->until -= (float)chunk;
        e->lfo_pos += (float)chunk / e->step_len;
    }
    if (e->lfo_pos >= 1536.0f)
        e->lfo_pos -= 1536.0f * (float)tb_floori(e->lfo_pos * (1.0f / 1536.0f));
}
