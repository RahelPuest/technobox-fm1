/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
#include "tb_engine.h"

static tb_snap_t g_snap, g_undo; /* one engine per program: the snapshot, the undo and the FX delay's line */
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
static void lk_restore(tb_project_t *p, int pat, const tb_lock_t *l, int n)
{
    int a, b, i;
    pat_range(p, pat, &a, &b);
    lk_remove(p, a, b);
    n = lk_open(p, a, n);
    for (i = 0; i < n; i++) {
        p->lock[a + i] = l[i];
        p->lock[a + i].key = (uint16_t)(l[i].key | pat << 9);
    }
}
/* a pattern's locks into a kept set (as many as it holds) */
static uint16_t lk_keep(const tb_project_t *p, int pat, tb_lock_t *l)
{
    int a, b, i;
    pat_range(p, pat, &a, &b);
    for (i = 0; i < b - a && i < TB_SNAP_LOCKS; i++) {
        l[i] = p->lock[a + i];
        l[i].key &= 0x1FF;
    }
    return (uint16_t)i;
}

static void track_machine_defaults(tb_track_t *t, int machine)
{
    int i;
    float mn, mx, df;
    uint8_t cv;
    t->machine = (uint8_t)machine;
    for (i = TP_M0; i <= TP_M7; i++) {
        tb_tparam_range(machine, i, &mn, &mx, &df, &cv);
        t->p[i] = df;
    }
}

static void track_defaults(tb_track_t *t, int machine)
{
    int i;
    t->len = 16;
    t->reset_bars = 0;
    t->flags = 0;
    for (i = 0; i < TP_M0; i++)
        t->p[i] = tb_param_desc(i)->def;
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
        if (e->voice[t - 2].machine != ctrk(e, t)->machine)
            tb_voice_set_machine(&e->voice[t - 2], ctrk(e, t)->machine);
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
    e->undo = &g_undo;
    e->undo->valid = 0;
    e->undo_ok = 0;
    e->hum = 0x2545F491u;
    tb_project_defaults(&e->prj);
    tb_kick_init(&e->kick, sr, 0x5EEDu);
    tb_rumble_init(&e->rumble, sr);
    tb_shaper_init(&e->shaper, sr);
    for (t = 0; t < TB_NVOICE; t++)
        tb_voice_init(&e->voice[t], sr, 0x1234u + 977u * (uint32_t)t);
    sync_machines(e);
    tb_curve_preset(&e->slice_curve, SHP_SLICE, 0, 0, 0);
    tb_svf_set(&e->band_c, 1100.0f, 1.6f, sr);
    rt_reset(e);
    for (t = 0; t < TB_NTRK; t++)
        e->rt[t].live_note = 36; /* (not in rt_reset: a key held through PLAY keeps its note for the release) */
    update_tempo(e);
    e->master_now = e->prj.g[G_MASTER - TB_G0];
    e->fx_t = e->fx_t_target = 0.3f * sr;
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
    case PI_REPEAT_Q: case PI_REL_Q: case PI_THROW_AMT: case SH_QUANT:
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
            !lock_find(e->rt[TRK_KICK].lk_id, e->rt[TRK_KICK].lk_v, id, &v))
            v = GB(e, id);
        if (mo > 0.0005f && !tb_scene_skip(id))
            v = morph_to(v, mg[id - TB_G0], tb_param_desc(id)->kind == PK_CONT, mo);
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
        if (!lock_find(e->rt[t].lk_id, e->rt[t].lk_v, id, &v))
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
                    tb_tparam_range(tk->machine, id, &mn, &mx, &df, &cv);
                    v += GB(e, AC1_A + 2 * s) * (mx - mn);
                }
        if (id == TP_SEND) {
            if (t == TRK_KICK && e->fill && GB(e, FILL_SEND) > 0.001f)
                v = GB(e, FILL_SEND);
            if (e->pi_on[PI_THROW] && (tb_target_tracks(e, (int)GB(e, PI_THROW_T)) >> t & 1u))
                v = tb_maxf(v, GB(e, PI_THROW_AMT));
            if (m > 0.0005f && t >= 2 && tb_machine_desc(tk->machine)->kind != MK_PERC)
                v += 0.6f * m; /* the macro lifts the synth delay */
        }
        if (m > 0.0005f && tk->machine == M_HATS) { /* and opens the hats */
            if (id == TP_M2)
                v *= 1.0f + 3.0f * m;
            else if (id == TP_M3)
                v *= 1.0f + m;
        }
        return tb_tparam_clamp(tk->machine, id, v);
    }
}
#define G(e, id) tb_eff(e, TRK_KICK, id)

int tb_track_pos(const tb_engine_t *e, int t) { return (t >= 0 && t < TB_NTRK) ? e->rt[t].pos : 0; }

/* --------------------------------------------------------- command queue --- */
int tb_cmd(tb_engine_t *e, uint8_t op, uint8_t a, uint16_t b, float v)
{
    uint32_t w = e->cmd_w, nw = (w + 1u) % TB_NCMD;
    if (nw == e->cmd_r)
        return 0;
    e->cmd[w].op = op;
    e->cmd[w].a = a;
    e->cmd[w].b = b;
    e->cmd[w].v = v;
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

static int cond_ok(const tb_engine_t *e, const tb_trkrt_t *r, const tb_step_t *s, uint32_t G, int t)
{
    switch (s->cond) {
    case CND_PROB: { /* a hash of the step's global position and track: repeatable, different every pass */
        uint32_t h = (G * 2654435761u) ^ ((uint32_t)t * 0x9E3779B9u);
        h ^= h >> 15;
        h *= 0x85EBCA6Bu;
        h ^= h >> 13;
        return (int)(h & 15u) < (int)(s->cond_n ? s->cond_n : 8);
    }
    case CND_FILL: return e->fill;
    case CND_NOTFILL: return !e->fill;
    case CND_EVERY: {
        int n = s->cond_n ? s->cond_n : 1, k = s->cond_k ? s->cond_k : 1;
        return (int)(r->loops % (uint32_t)n) == (k - 1) % n;
    }
    default: return 1;
    }
}

static uint32_t at_offset(tb_engine_t *e, float off)
{
    if (off < 0.0f)
        off = 0.0f;
    return e->now + (uint32_t)(off + 0.5f);
}

/* each track's position at global step G (its free phase, a temporary loop over it) and its trigs; base is the
 * boundary's offset from now in samples; again: a re-schedule of the same step (after a switch at its boundary) */
static void sched_trigs(tb_engine_t *e, uint32_t G, float base, int again)
{
    int t;
    for (t = 0; t < TB_NTRK; t++) {
        tb_track_t *tk = trk(e, t);
        tb_trkrt_t *r = &e->rt[t];
        uint32_t len = tk->len ? tk->len : 16u, bg, p;
        const tb_step_t *s;
        if (!again && tk->reset_bars && G % (16u * tk->reset_bars) == 0u && G != r->origin) {
            r->origin = G;
            r->loops = 0;
        }
        bg = (G - r->origin) % len;
        if (!again && bg == 0u && G != r->origin)
            r->loops++;
        if (r->loop_req != 0xFF) { /* a loop engages from the step it is on, or lets go to the background */
            r->loop_len = r->loop_req;
            r->loop_start = (uint8_t)bg;
            r->loop_g0 = G;
            r->loop_req = 0xFF;
            log_ev(e, e->now, G, LG_LOOP, t, r->loop_len, 0);
        }
        p = r->loop_len ? (r->loop_start + (G - r->loop_g0) % r->loop_len) % len : bg;
        r->pos_ring[G & 3u] = (uint8_t)p;
        s = &tk->st[p];
        if ((s->flags & SF_TRIG) && G != r->skip_g && cond_ok(e, r, s, G, t) && (t < 2 || tk->machine != M_NONE)) {
            int k, n = s->ratchet ? s->ratchet : 1;
            float b0 = base + (float)s->micro * 0.01f * e->step_len, sp = e->step_len / (float)n;
            if (G & 1u) /* SWING: the off-sixteenths later (50 % straight, 66 % a triplet feel, 75 % dotted) */
                b0 += (tb_clampf(GB(e, G_SWING), 50.0f, 75.0f) - 50.0f) * 0.02f * e->step_len;
            for (k = 0; k < n; k++) {
                ev_push(e, at_offset(e, b0 + sp * (float)k), G, EV_TRIG, t, (int)p, k);
                if (t >= 2 && !(s->flags & SF_SLIDE)) /* a gate closes at its length; a slide holds into the next */
                    ev_push(e, at_offset(e, b0 + sp * (float)k + sp * (float)s->gate * 0.01f), G, EV_OFF, t, (int)p, k);
            }
        }
    }
}

static void schedule_step(tb_engine_t *e)
{
    uint32_t G = e->gstep;
    sched_trigs(e, G, e->until, 0);
    ev_push(e, at_offset(e, e->until), G, EV_BOUNDARY, 0, 0, 0);
    e->gstep = G + 1u;
    e->until += e->step_len;
}

/* the boundary of G changed the pattern: its trigs again, from the new data (those not yet fired) */
static void reschedule(tb_engine_t *e, uint32_t G)
{
    uint32_t i, j = 0;
    for (i = 0; i < e->nev; i++)
        if (!(e->ev[i].g == G && (e->ev[i].type == EV_TRIG || e->ev[i].type == EV_OFF)))
            e->ev[j++] = e->ev[i];
    e->nev = j;
    sched_trigs(e, G, 0.0f, 1);
}

/* ---------------------------------------------------- live actions (audio) --- */
static void take_snap(tb_engine_t *e);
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
    e->undo_ok = 0;
    take_snap(e); /* RECALL always has a way home: the project as loaded */
    log_ev(e, e->now, e->cur_step, LG_LOAD, 0, 0, 0);
}

/* the globals a recall and an undo leave as they are: the tempo, the master, the live settings */
static const uint8_t LIVE_G[] = {G_TEMPO - TB_G0, G_MASTER - TB_G0, SN_Q - TB_G0, PAT_Q - TB_G0, MUTE_Q - TB_G0,
                                 MACRO_DEPTH - TB_G0, PI_THROW_T - TB_G0, PI_BAND_T - TB_G0, PI_REPEAT_T - TB_G0,
                                 PI_REPEAT_DIV - TB_G0, PI_SLICE_Q - TB_G0, PI_REPEAT_Q - TB_G0, PI_REL_Q - TB_G0,
                                 PI_THROW_AMT - TB_G0, G_LIFE - TB_G0};
static void take_snap(tb_engine_t *e)
{
    tb_snap_t *s = e->snap;
    e_copy(&s->pat, &e->prj.pat[e->prj.cur_pat], sizeof s->pat);
    s->nlock = lk_keep(&e->prj, e->prj.cur_pat, s->lock);
    e_copy(s->g, e->prj.g, sizeof s->g);
    e_copy(s->curve, e->prj.curve, sizeof s->curve);
    e_copy(s->mute, e->prj.mute, sizeof s->mute);
    s->pat_idx = e->prj.cur_pat;
    s->valid = 1;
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
static const struct { const char *name; rp_val_t v[20]; } RPRESET[TB_RPRESETS] = {
    /* a long dark hall, a deep TONE, a soft growl: the classic Berghain rumble */
    {"DARK HALL", {{R_ROUTE, RT_REVERB}, {R_HALL, HC_HALL}, {R_DECAY, 5.5f}, {R_SIZE, 0.85f}, {R_DAMP, 2500}, {R_PSYNC, 0},
                   {R_PREDELAY, 20}, {R_LP, 180}, {R_RES, 0.15f}, {R_HP, 32}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6},
                   {R_RET_TYPE, 2}, {R_RET_DRIVE, 14}, {R_WIDTH, 0.3f}, {SH_DEPTH, 0.9f}, {SH_LEN, 450}, {-1, 0}}},
    /* a shorter room, more grit, the mids open: concrete and noise */
    {"WAREHOUSE", {{R_ROUTE, RT_REVERB}, {R_HALL, HC_ROOM}, {R_DECAY, 2.4f}, {R_SIZE, 0.6f}, {R_DAMP, 4500}, {R_PSYNC, 0},
                   {R_PREDELAY, 8}, {R_LP, 320}, {R_RES, 0.2f}, {R_HP, 40}, {R_IN_TYPE, 2}, {R_IN_DRIVE, 9},
                   {R_RET_TYPE, 1}, {R_RET_DRIVE, 18}, {R_WIDTH, 0.45f}, {SH_DEPTH, 0.85f}, {SH_LEN, 320}, {-1, 0}}},
    /* the hall and dotted echoes side by side, the repeats darkening: dub techno */
    {"DUB", {{R_ROUTE, RT_PARALLEL}, {R_HALL, HC_HALL}, {R_DECAY, 3.0f}, {R_SIZE, 0.7f}, {R_DAMP, 3000}, {R_PSYNC, 0},
             {R_PREDELAY, 12}, {R_DSYNC, 8}, {R_FB, 0.55f}, {R_FBLP, 1200}, {R_FB_TYPE, 1}, {R_FB_DRIVE, 6},
             {R_LP, 450}, {R_RES, 0.1f}, {R_HP, 45}, {R_RET_TYPE, 1}, {R_RET_DRIVE, 8}, {R_WIDTH, 0.5f}, {SH_DEPTH, 0.8f}, {-1, 0}}},
    /* a bright dense plate folded and hard-clipped, then shut down to a low growl */
    {"GRIND", {{R_ROUTE, RT_REVERB}, {R_HALL, HC_PLATE}, {R_DECAY, 2.8f}, {R_SIZE, 0.5f}, {R_DAMP, 5000}, {R_PSYNC, 0},
               {R_PREDELAY, 4}, {R_LP, 250}, {R_RES, 0.35f}, {R_HP, 38}, {R_IN_TYPE, 3}, {R_IN_DRIVE, 12},
               {R_RET_TYPE, 3}, {R_RET_DRIVE, 26}, {R_WIDTH, 0.2f}, {SH_DEPTH, 0.9f}, {SH_LEN, 380}, {-1, 0}}},
    /* the hall rolling in three bands (1/8, 1/16T, 1/16): a tail with its own groove */
    {"ROLLER", {{R_ROUTE, RT_MULTI}, {R_HALL, HC_HALL}, {R_DECAY, 3.5f}, {R_SIZE, 0.7f}, {R_DAMP, 3500}, {R_PSYNC, 3},
                {R_DSYNC, 6}, {R_FB, 0.45f}, {R_FBLP, 2000}, {R_FB_TYPE, 0}, {R_LP, 220}, {R_RES, 0.2f}, {R_HP, 36},
                {R_RET_TYPE, 2}, {R_RET_DRIVE, 12}, {R_WIDTH, 0.3f}, {SH_DEPTH, 0.9f}, {SH_LEN, 400}, {-1, 0}}},
    /* a small room, short and pumping: the rumble as a pulse under fast kicks */
    {"TIGHT", {{R_ROUTE, RT_REVERB}, {R_HALL, HC_ROOM}, {R_DECAY, 1.3f}, {R_SIZE, 0.4f}, {R_DAMP, 4000}, {R_PSYNC, 0},
               {R_PREDELAY, 6}, {R_LP, 400}, {R_RES, 0.1f}, {R_HP, 42}, {R_IN_TYPE, 1}, {R_IN_DRIVE, 6},
               {R_RET_TYPE, 2}, {R_RET_DRIVE, 10}, {R_WIDTH, 0.25f}, {SH_DEPTH, 0.95f}, {SH_LEN, 250}, {-1, 0}}},
};
const char *tb_rumble_preset_name(int i) { return (i >= 0 && i < TB_RPRESETS) ? RPRESET[i].name : ""; }
static void rumble_preset(tb_engine_t *e, int k)
{
    int i;
    if (k < 0 || k >= TB_RPRESETS)
        return;
    for (i = 0; i < 20 && RPRESET[k].v[i].id >= 0; i++)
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
    lk_restore(&e->prj, s->pat_idx, s->lock, s->nlock);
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
    if (i == PI_REPEAT && on) {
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
        case SFLD_GATE: st->gate = (uint8_t)(iv < 1 ? 1 : iv > 200 ? 200 : iv); break;
        case SFLD_MICRO: st->micro = (int8_t)(iv < -50 ? -50 : iv > 50 ? 50 : iv); break;
        case SFLD_RATCHET: st->ratchet = (uint8_t)(iv < 1 ? 1 : iv > 8 ? 8 : iv); break;
        case SFLD_COND: st->cond = (uint8_t)(iv < 0 ? 0 : iv > CND_PROB ? CND_PROB : iv); break;
        case SFLD_COND_N: st->cond_n = (uint8_t)(iv < 1 ? 1 : iv > 16 ? 16 : iv); break;
        case SFLD_COND_K: st->cond_k = (uint8_t)(iv < 1 ? 1 : iv > 16 ? 16 : iv); break;
        case SFLD_CLEAR:
            step_clear(st);
            tb_lock_del(&e->prj, e->prj.cur_pat, c->a, s, -1);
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
            e->playing = 1;
            e->gstep = 0;
            e->cur_step = 0;
            e->until = 0.0f;
            e->play_steps = 0.0f;
            e->nev = 0;
            rt_reset(e);
            log_ev(e, e->now, 0, LG_PLAY, 0, 0, 0);
        }
        break;
    case C_STOP:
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
            int k = tb_machine_desc(c->b)->kind;
            if (c->a == TRK_KICK ? k != MK_KICK : (k == MK_KICK))
                break;
            track_machine_defaults(trk(e, c->a), c->b);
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
            trk(e, c->a)->flags = (uint8_t)(c->b & TF_RESET_ON_SWITCH);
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
                if (G >= e->gstep) { /* not scheduled yet: it plays now, so not again from the step */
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
    case C_PAT_COPY: /* the pattern playing into pattern b, its locks too */
        if (c->b < TB_NPAT && c->b != e->prj.cur_pat) {
            int to = c->b, from = e->prj.cur_pat, a, b, d, n, i;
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
            if (!e->playing || GB(e, SN_Q) < 0.5f)
                scene_apply(e, c->b);
            else
                e->scene_pend = (uint8_t)(c->b + 1);
        }
        break;
    case C_RUMBLE_PRESET:
        rumble_preset(e, c->b);
        break;
    case C_PAT_CLEAR: /* a pattern's steps and locks (its sounds, lengths and settings stay) */
        if (c->b < TB_NPAT) {
            int t, i, a, b;
            for (t = 0; t < TB_NTRK; t++)
                for (i = 0; i < TB_NSTEP; i++)
                    step_clear(&e->prj.pat[c->b].trk[t].st[i]);
            pat_range(&e->prj, c->b, &a, &b);
            lk_remove(&e->prj, a, b);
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
        if (!e->load_pending) {
            tb_snap_t *u = e->undo;
            u->pat_idx = e->prj.cur_pat;
            e_copy(&u->pat, &e->prj.pat[u->pat_idx], sizeof u->pat);
            u->nlock = lk_keep(&e->prj, u->pat_idx, u->lock);
            e_copy(u->g, e->prj.g, sizeof u->g);
            e_copy(u->curve, e->prj.curve, sizeof u->curve);
            u->valid = 1;
            e->undo_ok = 1;
        }
        break;
    case C_UNDO:
        if (e->undo_ok && !e->load_pending) {
            /* swap the kept state and the project's (so a second undo goes forward again) */
            tb_snap_t *u = e->undo;
            float keep[sizeof LIVE_G];
            int pat = u->pat_idx, a, b, n1, n2, m, k;
            unsigned i;
            for (i = 0; i < sizeof LIVE_G; i++)
                keep[i] = e->prj.g[LIVE_G[i]];
            {
                char *x = (char *)&e->prj.pat[pat], *y = (char *)&u->pat;
                for (i = 0; i < sizeof u->pat; i++) {
                    char z = x[i];
                    x[i] = y[i];
                    y[i] = z;
                }
                x = (char *)e->prj.g, y = (char *)u->g;
                for (i = 0; i < sizeof u->g; i++) {
                    char z = x[i];
                    x[i] = y[i];
                    y[i] = z;
                }
                x = (char *)e->prj.curve, y = (char *)u->curve;
                for (i = 0; i < sizeof u->curve; i++) {
                    char z = x[i];
                    x[i] = y[i];
                    y[i] = z;
                }
            }
            /* the locks: swapped one by one, the longer set's rest moved across */
            pat_range(&e->prj, pat, &a, &b);
            n1 = b - a;
            n2 = u->nlock;
            m = n1 < n2 ? n1 : n2;
            for (k = 0; k < m; k++) {
                tb_lock_t z = e->prj.lock[a + k];
                e->prj.lock[a + k] = u->lock[k];
                e->prj.lock[a + k].key = (uint16_t)(u->lock[k].key | pat << 9);
                u->lock[k] = z;
                u->lock[k].key &= 0x1FF;
            }
            if (n1 > n2) {
                int r = n1 - m;
                if (m + r > TB_SNAP_LOCKS)
                    r = TB_SNAP_LOCKS - m;
                for (k = 0; k < r; k++) {
                    u->lock[m + k] = e->prj.lock[a + m + k];
                    u->lock[m + k].key &= 0x1FF;
                }
                lk_remove(&e->prj, a + m, b);
                u->nlock = (uint16_t)(m + r);
            } else {
                int r = lk_open(&e->prj, a + m, n2 - m);
                for (k = 0; k < r; k++) {
                    e->prj.lock[a + m + k] = u->lock[m + k];
                    e->prj.lock[a + m + k].key = (uint16_t)(u->lock[m + k].key | pat << 9);
                }
                u->nlock = (uint16_t)m;
            }
            for (i = 0; i < sizeof LIVE_G; i++)
                e->prj.g[LIVE_G[i]] = keep[i];
            sync_machines(e);
            for (i = 0; i < TB_NTRK; i++) {
                int q;
                for (q = 0; q < TB_NLOCK; q++)
                    e->rt[i].lk_id[q] = 0xFF;
            }
            update_tempo(e);
            e->ab_now = (uint8_t)(GB(e, SH_AB) > 0.5f);
        }
        break;
    case C_RECALL:
        if (!e->snap->valid)
            break;
        if (!e->playing || GB(e, SN_Q) < 0.5f)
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
static void voice_params_now(tb_engine_t *e, int t)
{
    float mp[TB_NMP];
    int i;
    for (i = 0; i < TB_NMP; i++)
        mp[i] = tb_eff(e, t, TP_M0 + i);
    tb_voice_params(&e->voice[t - 2], mp);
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
    if (v->type == EV_OFF) {
        if (v->trk >= 2)
            tb_voice_release(&e->voice[v->trk - 2]);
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
        int acc = (s->flags & SF_ACCENT) != 0;
        if (t != TRK_KICK && e->prj.mute[t])
            return; /* the kick's mute is the dry level only: muted, it still feeds the Rumble */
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
        if (t == TRK_KICK) {
            int mode = (int)G(e, SH_MODE);
            kick_params_now(e);
            tb_kick_trigger(&e->kick, v->rat ? 0.85f : 1.0f, acc ? 1.0f : 0.0f);
            if (mode == SHM_KICK && (v->rat == 0 || (int)G(e, SH_RATCH) == 0))
                tb_shaper_start(&e->shaper);
        } else if (t == TRK_RUMBLE) {
            float gh = G(e, R_GHOST); /* after the locks above: a GHOST lock is the step's level */
            if ((int)G(e, SH_MODE) == SHM_STEP)
                tb_shaper_start(&e->shaper);
            if (gh > 0.001f) { /* a ghost hit: the kick's machine at the step's note (C2 its own pitch), send only */
                kick_params_now(e);
                tb_kick_ghost(&e->kick, gh * (v->rat ? 0.85f : 1.0f), acc ? 1.0f : 0.0f,
                              tb_exp2f(((float)s->note - 36.0f) * (1.0f / 12.0f)));
            }
        } else {
            int legato = r->slide_prev && v->rat == 0;
            voice_params_now(e, t);
            float life = GB(e, G_LIFE), vel = v->rat ? 0.85f : 1.0f;
            if (life > 0.0f) { /* LIFE: each hit a little different, up to about -2 dB at 1 */
                e->hum = e->hum * 1664525u + 1013904223u;
                vel *= 1.0f - life * 0.22f * (float)(e->hum >> 8) * (1.0f / 16777216.0f);
            }
            e->voice[t - 2].life = life;
            tb_voice_trigger(&e->voice[t - 2], s->note, vel, acc ? 1.0f : 0.0f, legato);
            if (v->rat == 0)
                r->slide_prev = (uint8_t)((s->flags & SF_SLIDE) != 0);
        }
        rumble_params_now(e);
    }
}

/* -------------------------------------------------------------------- DSP --- */
static float soft_limit(float a)
{
    if (a > 0.8f || a < -0.8f)
        a = (a > 0.0f ? 1.0f : -1.0f) * (0.8f + 0.2f * tb_softclip((tb_absf(a) - 0.8f) * 5.0f));
    return a;
}

/* a track's effects for this block: 0 bypassed, else the filter mode (bit 0..1: 1 LP, 2 HP) | drive 4 | crush 8 */
typedef struct { int on, mode; float dg, dm, hold, q; } tfx_blk_t;
static void tfx_block(tb_engine_t *e, int t, tfx_blk_t *b)
{
    float flt = tb_eff(e, t, TP_FLT), res = tb_eff(e, t, TP_RES), drv = tb_eff(e, t, TP_DRV), cr = tb_eff(e, t, TP_CRUSH);
    b->mode = flt <= -TB_DJ_DEAD ? 1 : (flt >= TB_DJ_DEAD ? 2 : 0);
    b->on = b->mode | (drv > 0.001f ? 4 : 0) | (cr > 0.001f ? 8 : 0);
    if (b->mode)
        tb_svf_set(&e->tfx_c[t], tb_dj_hz(flt), 0.6f + res * res * 9.0f, e->sr);
    b->dg = 1.0f + drv * 9.0f;
    b->dm = 1.0f / (1.0f + drv * 2.5f);
    b->hold = 1.0f / (1.0f + cr * cr * 31.0f);           /* the held samples' rate, of the sample rate */
    b->q = tb_exp2f(15.0f - cr * 11.0f);                  /* 16 bits .. 4 */
}
static float tfx_tick(tb_engine_t *e, int t, const tfx_blk_t *b, float x)
{
    if (b->mode & 3) {
        float lo, bp, hi;
        tb_svf_run(&e->tfx_f[t], &e->tfx_c[t], x, &lo, &bp, &hi);
        x = (b->mode & 1) ? lo : hi;
    }
    if (b->on & 4)
        x = tb_softclip(x * b->dg) * b->dm;
    if (b->on & 8) {
        e->tfx_ph[t] += b->hold;
        if (e->tfx_ph[t] >= 1.0f) {
            e->tfx_ph[t] -= 1.0f;
            e->tfx_hold[t] = (float)tb_floori(x * b->q + 0.5f) / b->q;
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
    float tl[TB_NTRK], tsend[TB_NTRK], tgl[TB_NTRK], tgr[TB_NTRK];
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
        tgl[t] = tb_minf(1.0f, 1.0f - pan);
        tgr[t] = tb_minf(1.0f, 1.0f + pan);
        if (ctrk(e, t)->machine != M_NONE) {
            active |= 1u << t;
            voice_params_now(e, t);
        }
    }
    tfx_blk_t tfx[TB_NTRK];
    int ms_on, ms_mode;
    float ms_lo_g, ms_hi_g, ms_dg, ms_dm, ms_glue, ms_lo_c, ms_hi_c, ms_att, ms_rel;
    for (t = 0; t < TB_NTRK; t++)
        if (t != TRK_RUMBLE)
            tfx_block(e, t, &tfx[t]);
    {   /* the master bus */
        float flt = G(e, MS_FLT), lo = G(e, MS_LOW), hi = G(e, MS_HIGH), drv = G(e, MS_DRIVE);
        ms_glue = G(e, MS_GLUE);
        ms_mode = flt <= -TB_DJ_DEAD ? 1 : (flt >= TB_DJ_DEAD ? 2 : 0);
        ms_on = ms_mode || lo != 0.0f || hi != 0.0f || drv > 0.001f || ms_glue > 0.001f;
        if (ms_mode)
            tb_svf_set(&e->ms_c, tb_dj_hz(flt), 0.6f + G(e, MS_RES) * G(e, MS_RES) * 9.0f, e->sr);
        ms_lo_g = tb_db(lo) - 1.0f;
        ms_hi_g = tb_db(hi) - 1.0f;
        ms_dg = 1.0f + drv * 6.0f;
        ms_dm = 1.0f / (1.0f + drv * 2.0f);
        ms_lo_c = tb_onepole_coef(150.0f, e->sr);
        ms_hi_c = tb_onepole_coef(5000.0f, e->sr);
        ms_att = tb_smooth_coef(8.0f, e->sr);
        ms_rel = tb_smooth_coef(180.0f, e->sr);
    }
    {   /* the macro glides (about 250 ms) */
        float a = tb_minf(1.0f, (float)n / (0.25f * e->sr));
        e->macro += (e->macro_target - e->macro) * a;
        if (e->macro < 0.0001f && e->macro_target == 0.0f)
            e->macro = 0.0f;
    }
    for (i = 0; i < n; i++) {
        tb_kick_out_t ko = tb_kick_tick(&e->kick);
        float x, y, dry, ph, oL, oR, gL = 0.0f, gR = 0.0f, fx_in = 0.0f, fxo, rec = 0.0f;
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
        dry = ko.post * e->kick_lvl_now;
        if (tfx[TRK_KICK].on)
            dry = tfx_tick(e, TRK_KICK, &tfx[TRK_KICK], dry);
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
            o = tb_voice_tick(&e->voice[t - 2]) * e->lvl_now[t];
            if (tfx[t].on)
                o = tfx_tick(e, t, &tfx[t], o);
            if (e->band_now[t] > 0.0005f) { /* BAND CUT on a track: narrowed to a band-pass */
                float bp = tb_svf_bp(&e->band_f[t], &e->band_c, o);
                o += (bp * 1.4f - o) * e->band_now[t];
            }
            e->trk_meter[t] = tb_maxf(e->trk_meter[t] * 0.99993f, tb_absf(o));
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
            oL += fxo * e->fx_level;
            oR += fxo * e->fx_level;
        }
        /* REPEAT: the target recorded while it plays, looped while held (a 64-sample window at the seams) */
        e->rep_mix += ((rep_on ? 1.0f : 0.0f) - e->rep_mix) * sm;
        if (!rep_on) {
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
        if (ms_on) { /* the master bus: DJ filter, shelves, drive, glue */
            float io[2], pk, gr;
            int c;
            io[0] = oL;
            io[1] = oR;
            for (c = 0; c < 2; c++) {
                float x = io[c], lo, bp, hi;
                if (ms_mode) {
                    tb_svf_run(&e->ms_f[c], &e->ms_c, x, &lo, &bp, &hi);
                    x = ms_mode == 1 ? lo : hi;
                }
                e->ms_lo[c] = x + (e->ms_lo[c] - x) * ms_lo_c;
                e->ms_hi[c] = x + (e->ms_hi[c] - x) * ms_hi_c;
                x += e->ms_lo[c] * ms_lo_g + (x - e->ms_hi[c]) * ms_hi_g;
                if (ms_dg > 1.0f)
                    x = tb_softclip(x * ms_dg) * ms_dm * (1.0f + (ms_dg - 1.0f) * 0.25f);
                io[c] = x;
            }
            if (ms_glue > 0.001f) { /* threshold from -6 to -24 dB, ratio 1.5 to 6, half the reduction made up */
                float th = tb_db(-6.0f - 18.0f * ms_glue), ratio = 1.5f + 4.5f * ms_glue, ex;
                pk = tb_maxf(tb_absf(io[0]), tb_absf(io[1]));
                e->ms_env += (pk - e->ms_env) * (pk > e->ms_env ? ms_att : ms_rel);
                gr = 1.0f;
                if (e->ms_env > th) {
                    ex = e->ms_env / th;              /* over the threshold: gain = ex^(1/ratio - 1) */
                    gr = tb_exp2f((1.0f / ratio - 1.0f) * tb_log2f(ex));
                }
                gr *= tb_exp2f(0.5f * (1.0f - 1.0f / ratio) * tb_log2f(1.0f / th) * 0.5f);
                io[0] *= gr;
                io[1] *= gr;
            }
            oL = io[0];
            oR = io[1];
        }
        {
            float a = soft_limit(oL * e->master_now), b = soft_limit(oR * e->master_now);
            if (!(a == a) || !(b == b)) {
                e->nan_count++;
                a = b = 0.0f;
            }
            l[i] = a;
            r[i] = b;
            e->peak_l = tb_maxf(e->peak_l * 0.99995f, tb_absf(a));
            e->peak_r = tb_maxf(e->peak_r * 0.99995f, tb_absf(b));
        }
        if (e->playing) {
            e->play_steps += inv_step;
            if (e->play_steps >= 512.0f)
                e->play_steps -= 512.0f;
        }
    }
}

void tb_engine_render(tb_engine_t *e, float *l, float *r, uint32_t n)
{
    drain(e);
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
    }
}
