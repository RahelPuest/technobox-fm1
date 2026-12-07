/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The engine's interface for the browser: plain exported functions over one static engine, no JS glue needed.
 * The AudioWorklet instantiates technobox.wasm and calls tb_w_render each 128-frame quantum; the page talks to it
 * through messages that become these calls (the same command queue as on the FM-1). */
#include "../../core/tb_engine.h"

#define EXPORT __attribute__((visibility("default"), used))
#define TEXT_CAP 1048576 /* a full project (16 dense patterns, every lock) is ~0.4 MB of text */

static tb_engine_t E;
static float BL[1024], BR[1024];
static char TEXT[TEXT_CAP];

EXPORT void tb_w_init(float sr) { tb_engine_init(&E, sr); }
EXPORT uint32_t tb_w_render(uint32_t n)
{
    if (n > 1024)
        n = 1024;
    tb_engine_render(&E, BL, BR, n);
    return n;
}
EXPORT float *tb_w_l(void) { return BL; }
EXPORT float *tb_w_r(void) { return BR; }
EXPORT char *tb_w_text(void) { return TEXT; }
EXPORT uint32_t tb_w_text_cap(void) { return TEXT_CAP; }
EXPORT uint32_t tb_w_engine_size(void) { return (uint32_t)sizeof E; }

EXPORT int tb_w_cmd(int op, int a, int b, float v) { return tb_cmd(&E, (uint8_t)op, (uint8_t)a, (uint16_t)b, v); }
EXPORT int tb_w_lock(int trk, int step, int id, float v) { return tb_set_lock(&E, trk, step, id, v); }
EXPORT int tb_w_parse(uint32_t len) { return tb_project_parse(&E, TEXT, len < TEXT_CAP ? len : TEXT_CAP); }
EXPORT uint32_t tb_w_write(void) { return tb_project_write(&E.prj, TEXT, TEXT_CAP); }
/* apply pending commands now (for the page's state reads right after a change, while stopped) */
EXPORT void tb_w_sync(void)
{
    float l[1], r[1];
    (void)l;
    (void)r;
    tb_engine_render(&E, BL, BR, 0);
}

/* state */
EXPORT int tb_w_playing(void) { return E.playing; }
EXPORT uint32_t tb_w_cur_step(void) { return E.cur_step; }
EXPORT uint32_t tb_w_now(void) { return E.now; }
EXPORT int tb_w_pos(int t) { return tb_track_pos(&E, t); }
EXPORT float tb_w_param(int t, int id) { return tb_param_get(&E, t, id); }
EXPORT float tb_w_eff(int t, int id) { return tb_eff(&E, t, id); }
EXPORT int tb_w_mute(int t) { return (t >= 0 && t < TB_NTRK) ? E.prj.mute[t] : 0; }
EXPORT int tb_w_mute_pending(int t) { return (t >= 0 && t < TB_NTRK) ? (E.rt[t].pend_mute != 0xFF ? 1 + E.rt[t].pend_mute : 0) : 0; }
EXPORT int tb_w_ab(void) { return E.ab_now; }
EXPORT int tb_w_ab_pending(void) { return E.ab_pend_set ? 1 + E.ab_pend : 0; }
EXPORT int tb_w_load_pending(void) { return E.load_pending; }
EXPORT float tb_w_peak(int ch) { return ch ? E.peak_r : E.peak_l; }
EXPORT float tb_w_rumble_in(void) { return E.rumble.meter_in; }
EXPORT float tb_w_rumble_out(void) { return E.rumble.meter_out; }
EXPORT float tb_w_shaper_gain(void) { return E.shaper.g_lo; }
EXPORT float tb_w_shaper_level(void) { return E.shaper.level; }
EXPORT uint32_t tb_w_nan(void) { return E.nan_count; }
EXPORT int tb_w_cur_pat(void) { return E.prj.cur_pat; }

/* the pattern */
static tb_track_t *T(int t) { return &E.prj.pat[E.prj.cur_pat].trk[(t >= 0 && t < TB_NTRK) ? t : 0]; }
EXPORT int tb_w_machine(int t) { return T(t)->machine; }
EXPORT int tb_w_len(int t) { return T(t)->len; }
EXPORT int tb_w_reset_bars(int t) { return T(t)->reset_bars; }
EXPORT int tb_w_step(int t, int s, int field)
{
    const tb_step_t *st = &T(t)->st[s & 63];
    switch (field) {
    case SFLD_TRIG: return (st->flags & SF_TRIG) != 0;
    case SFLD_ACCENT: return (st->flags & SF_ACCENT) != 0;
    case SFLD_SLIDE: return (st->flags & SF_SLIDE) != 0;
    case SFLD_NOTE: return st->note;
    case SFLD_GATE: return st->gate;
    case SFLD_MICRO: return st->micro;
    case SFLD_RATCHET: return st->ratchet;
    case SFLD_COND: return st->cond;
    case SFLD_COND_N: return st->cond_n;
    case SFLD_COND_K: return st->cond_k;
    case SFLD_LOCKTRIG: return (st->flags & SF_LOCKTRIG) != 0;
    default: return 0;
    }
}
/* a step's locks (the project's lock list): slot 0..3, 255 = none */
EXPORT int tb_w_lock_id(int t, int s, int slot)
{
    uint8_t id[TB_NLOCK];
    float v[TB_NLOCK];
    int n = tb_step_locks(&E.prj, E.prj.cur_pat, t & 7, s & 63, id, v);
    return (slot & 3) < n ? id[slot & 3] : 255;
}
EXPORT float tb_w_lock_v(int t, int s, int slot)
{
    uint8_t id[TB_NLOCK];
    float v[TB_NLOCK];
    int n = tb_step_locks(&E.prj, E.prj.cur_pat, t & 7, s & 63, id, v);
    return (slot & 3) < n ? v[slot & 3] : 0.0f;
}
EXPORT int tb_w_pat_used(int k) { return tb_pattern_used(&E.prj, k & 15); }
EXPORT int tb_w_pat_next(void) { return E.pat_next; }
EXPORT int tb_w_curve_n(int c) { return E.prj.curve[c & 1].n; }
EXPORT float tb_w_curve_t(int c, int p) { return E.prj.curve[c & 1].pt[p & 7].t; }
EXPORT float tb_w_curve_l(int c, int p) { return E.prj.curve[c & 1].pt[p & 7].lvl; }
EXPORT int tb_w_curve_seg(int c, int p) { return E.prj.curve[c & 1].pt[p & 7].seg; }
EXPORT float tb_w_curve_eval(int c, float u) { return tb_curve_eval(&E.prj.curve[c & 1], u); }

/* the event log */
EXPORT uint32_t tb_w_nlog(void) { return E.nlog; }
EXPORT uint32_t tb_w_log(uint32_t i, int f)
{
    const tb_log_t *l = &E.log[i % TB_NLOG];
    switch (f) {
    case 0: return l->t;
    case 1: return l->g;
    case 2: return l->type;
    case 3: return l->trk;
    case 4: return l->step;
    default: return l->rat;
    }
}

/* the descriptors: names into TEXT */
static uint32_t put(const char *s)
{
    uint32_t n = 0;
    while (s && s[n] && n < 255) {
        TEXT[n] = s[n];
        n++;
    }
    TEXT[n] = 0;
    return n;
}
EXPORT int tb_w_g0(void) { return TB_G0; }
EXPORT int tb_w_gend(void) { return G_END; }
EXPORT int tb_w_tpcount(void) { return TP_COUNT; }
EXPORT int tb_w_ntrk(void) { return TB_NTRK; }
EXPORT int tb_w_nstep(void) { return TB_NSTEP; }
EXPORT int tb_w_npat(void) { return TB_NPAT; }
EXPORT uint32_t tb_w_pname(int id) { const tb_param_desc_t *d = tb_param_desc(id); return put(d ? d->name : ""); }
EXPORT uint32_t tb_w_plabel(int id) { const tb_param_desc_t *d = tb_param_desc(id); return put(d ? d->label : ""); }
EXPORT uint32_t tb_w_punit(int id) { const tb_param_desc_t *d = tb_param_desc(id); return put(d ? d->unit : ""); }
EXPORT float tb_w_pmin(int id) { const tb_param_desc_t *d = tb_param_desc(id); return d ? d->min : 0.0f; }
EXPORT float tb_w_pmax(int id) { const tb_param_desc_t *d = tb_param_desc(id); return d ? d->max : 0.0f; }
EXPORT float tb_w_pdef(int id) { const tb_param_desc_t *d = tb_param_desc(id); return d ? d->def : 0.0f; }
EXPORT int tb_w_pkind(int id) { const tb_param_desc_t *d = tb_param_desc(id); return d ? d->kind : 0; }
EXPORT int tb_w_plockable(int id) { const tb_param_desc_t *d = tb_param_desc(id); return d ? d->lockable : 0; }
EXPORT int tb_w_pnchoices(int id) { const tb_param_desc_t *d = tb_param_desc(id); return d ? d->nchoices : 0; }
EXPORT uint32_t tb_w_pchoice(int id, int i)
{
    const tb_param_desc_t *d = tb_param_desc(id);
    return put(d && d->choices && i >= 0 && i < d->nchoices ? d->choices[i] : "");
}
EXPORT uint32_t tb_w_ptext(int id, float v, int machine) { tb_param_text(id, v, TEXT, machine); return put(TEXT); }
EXPORT float tb_w_from_knob(int machine, int id, float k) { return tb_tparam_from_knob(machine, id, k); }
EXPORT float tb_w_to_knob(int machine, int id, float v) { return tb_tparam_to_knob(machine, id, v); }
EXPORT int tb_w_nmachines(void) { return M_COUNT; }
EXPORT uint32_t tb_w_mname(int m) { return put(tb_machine_desc(m)->name); }
EXPORT uint32_t tb_w_mlabel(int m) { return put(tb_machine_desc(m)->label); }
EXPORT uint32_t tb_w_rmlabel(int m, int which) { return put(tb_rumble_mlabel(m, which)); }
EXPORT int tb_w_mkind(int m) { return tb_machine_desc(m)->kind; }
EXPORT uint32_t tb_w_mplabel(int m, int i) { return put(tb_machine_desc(m)->p[i & 7].label); }
EXPORT uint32_t tb_w_version(void) { return put(TB_VERSION_STR); }
EXPORT float tb_w_tdef(int machine, int id)
{
    float mn, mx, df;
    uint8_t cv;
    tb_tparam_range(machine, id, &mn, &mx, &df, &cv);
    return df;
}

/* phase 2/3 state */
EXPORT int tb_w_pi_on(int i) { return (i >= 0 && i < PI_N) ? E.pi_on[i] : 0; }
EXPORT int tb_w_pi_pend(int i) { return (i >= 0 && i < PI_N) ? (E.pi_pend_on[i] ? 1 : (E.pi_pend_off[i] ? 2 : 0)) : 0; }
EXPORT int tb_w_snap_valid(void) { return E.snap->valid; }
EXPORT int tb_w_recall_pending(void) { return E.recall_pend; }
EXPORT int tb_w_scenes(void) /* bit k: scene k stored; bits 8..: 1 + the scene a recall waits for */
{
    int k, b = 0;
    for (k = 0; k < TB_NSCENE; k++)
        b |= E.prj.scene[k].valid << k;
    return b | E.scene_pend << 8;
}
EXPORT int tb_w_pat_pending(void) { return E.pat_pend ? 1 + E.pat_next : 0; }
EXPORT int tb_w_loop(int t) { return (t >= 0 && t < TB_NTRK) ? E.rt[t].loop_len : 0; }
EXPORT float tb_w_macro(void) { return E.macro; }
EXPORT int tb_w_fill(void) { return E.fill; }
EXPORT float tb_w_trk_meter(int t) { return (t >= 2 && t < TB_NTRK) ? E.trk_meter[t] : (t == 0 ? E.kick_lvl_now : 0.0f); }
EXPORT int tb_w_trk_flags(int t) { return T(t)->flags; }
