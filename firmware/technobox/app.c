/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* TECHNOBOX on the FM-1: the panel, the screen and the store around the shared engine (core/, compiled in
 * dsp_o2.c). Part of fm1-base's unity build: gfx.c and announce.c are in scope.
 *
 * The control map follows the larger FM-1 firmwares (JUNGLE OS 0.5, TONIC): a tap on a page button opens its page
 * (again: the page's next row of knobs, after the last the group's next page; SEL + it: back), a hold is a layer
 * while held, letting go is always safe. docs/manual.md has the whole map.
 *   keys     KEYS (the start): all 27 keys play the selected track (F3..G5, OCT-/+ the octave; SEL + key: accent);
 *              on RUMBLE they play ghost hits into the Rumble only (two octaves down: the middle C is the kick's pitch)
 *            GRID (REC tap): white 1..16 the steps (OCT-/+ 17..64): tap on/off; hold + K1..K4 a lock, + PRESET the
 *              note, + ALGO the trig condition, + REC clears its locks (none: the step), + SEQ the step's rows;
 *              SEL + white: accent; black 1..8 the track, 9 SEND CUT, 10 RETURN MUTE, 11 FREEZE
 *            LIVE REC (REC held + PLAY): as KEYS, the notes written into the nearest sixteenth; REC or stop ends it
 *   encoders SELECT the track, ALGO the row, PRESET the machine (SHAPER: the curve, RUMBLE / SPACE: the Rumble
 *              preset, LIVE: the pattern), K1..K4 the row
 *   tap      HOME tracks · SEQ track/step · EDIT sound, track FX · ENV Rumble pages · LFO shaper · FX delay, master,
 *            punch, accent · ARP song · GLO global · SAVE (stopped) · PLAY start/stop
 *   hold     FX (300 ms or with a key) PERFORM: white 1..6 CUT SLICE THROW BAND REPEAT FREEZE, 7 fill, 8 macro,
 *              9..11 loop 2/4/8; K1..K4 the punch targets; SEL + FX latches it (FX ends it)
 *            EDIT (300 ms or with a key) MACHINE: each machine on a key (white 1..9 and black 7..8 percussion,
 *              white 10..14 bass, black 1..6 synth, 11 none; the kick: white 1..4), loaded at once (SEL + HOME undoes it); K1..K4 its sound
 *            ARP PATTERN: white 1..16 the 16 patterns (PAT Q; SEL: the playing one copied there), black 1..8 mutes
 *              (MUTE Q; SEL: solo), REC clears the playing pattern (undoable), OCT- recall, SEL + OCT+ snapshot
 *            GLO MUTE: white or black 1..8 a track's mute (MUTE Q; SEL: solo), white 16 all back in; white 9..12 the
 *              scenes 1..4 (a tap recalls, SN Q; SEL + it stores); K1 MUTE Q, K2 MORPH, K3 MORPH TO, K4 RECALL Q
 *   SEL      + PLAY panic, + LFO shape A/B, + SELECT tempo, + K fine; alone: the next row / page
 * A stop or the end of the PERFORM layer lets every held punch-in go. */
#define TB_SR_MAX 44118 /* as dsp_o2.c: one layout of the engine in both units */
#include "../../core/tb_engine.h"
#include "help.h"

static tb_engine_t eng PLAT_POOL;
static float buf_l[APP_BLOCK], buf_r[APP_BLOCK];
static char text_buf[PLAT_STORE_MAX + TB_LINE_MAX]; /* one store object and a line's start (the project goes in chunks) */
#define SR_FM1 44117.647f /* 24 MHz / 544 (felucca-bsp fm1_audio.h) */

/* ------------------------------------------------------------------- audio --- */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i;
    float g = (float)master_q12 * (1.0f / 4096.0f) * 8300000.0f;
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    tb_engine_render(&eng, buf_l, buf_r, n);
    for (i = 0; i < n; i++) {
        lr[2 * i] = (int32_t)(buf_l[i] * g);
        lr[2 * i + 1] = (int32_t)(buf_r[i] * g);
    }
}

void app_panic(void) { tb_engine_panic(&eng); }

/* ------------------------------------------------------------------- store --- */
static int store_flush(void *ctx, const char *b, uint32_t n)
{
    uint32_t *k = (uint32_t *)ctx;
    if (*k >= APP_NPROJ || plat_store_save(OBJ_P0 + *k, b, n) != 0)
        return -1;
    (*k)++;
    return 0;
}
static int store_get(void *ctx, uint32_t k, char *dst, uint32_t max)
{
    (void)ctx;
    return k < APP_NPROJ ? plat_store_load(OBJ_P0 + k, dst, max) : -1;
}
/* the project as text, object by object; the loader stops at the first one shorter than a full object */
static int project_save(void)
{
    uint32_t k = 0;
    if (!tb_project_write_chunks(&eng.prj, text_buf, PLAT_STORE_MAX, store_flush, &k))
        return k >= APP_NPROJ ? -1 : -2; /* larger than the objects, or a write failed */
    return 0;
}
static int project_load(void)
{
    if (plat_store_size(OBJ_P0) <= 0)
        return -1;
    return tb_project_parse_chunks(&eng, store_get, 0, text_buf, PLAT_STORE_MAX);
}

/* the built-in demo (kits/02-dry-hypnotic.tbx, the same text): the first start plays it */
#include "demo_kit.h"

void app_init(void)
{
    tb_engine_init(&eng, SR_FM1);
    eng.log_on = 0;
    if (project_load() != 0 && tb_project_parse(&eng, DEMO, sizeof DEMO - 1u) != 0)
        return; /* (the demo always parses: tests/host checks it) */
    tb_cmd(&eng, C_LOAD, 0, 0, 0);
}

/* --------------------------------------------------------------------- UI --- */
enum { PG_HOME, PG_SEQ, PG_SOUND, PG_TFX, PG_RUMBLE, PG_ROUTE, PG_TIME, PG_DRIVE, PG_FILTER, PG_SHAPER, PG_FX, PG_MASTER, PG_PUNCH, PG_ACCENT, PG_SONG, PG_GLOBAL, PG_N };
static const char *const PAGE_NAME[PG_N] = {"HOME", "SEQ", "SOUND", "TRACK FX", "RUMBLE", "SPACE", "R DELAY", "DRIVE", "FILTER", "SHAPER", "FX DELAY", "MASTER", "PUNCH", "ACCENT", "LIVE", "GLOBAL"};
/* the page buttons and their groups: a tap opens the first page, another tap the next, SEL + the button the one
 * before */
#define GRP_MAX 5
static const struct { uint8_t btn, n, pg[GRP_MAX]; } GROUP[] = {
    {B_HOME, 1, {PG_HOME}},
    {B_SEQ, 1, {PG_SEQ}},
    {B_EDIT, 2, {PG_SOUND, PG_TFX}},
    {B_ENV, 2, {PG_RUMBLE, PG_ROUTE}}, /* the Rumble in two pages (the rest: the project file, the browser) */
    {B_LFO, 1, {PG_SHAPER}},
    {B_FX, 4, {PG_FX, PG_MASTER, PG_PUNCH, PG_ACCENT}},
    {B_ARP, 1, {PG_SONG}},
    {B_GLO, 1, {PG_GLOBAL}},
};
#define NGROUP ((int)(sizeof GROUP / sizeof GROUP[0]))
static const char *const TRK_NAME[TB_NTRK] = {"KICK", "RUMBLE", "T3", "T4", "T5", "T6", "T7", "T8"};
static const char *const PI_NAME[PI_N] = {"CUT", "SLICE", "THROW", "BAND", "REPEAT", "FREEZE"};
#define NONE -1
#define ROWS 3
/* the sequencer's own values on the SEQ page: the track's and (a step held) the step's; not lockable */
enum { Q_LEN = 200, Q_RESET, Q_SWITCH, Q_NOTE, Q_MICRO, Q_RATCH, Q_GATE, Q_ACC, Q_SLIDE, Q_COND };
/* each page: up to three rows of four parameter ids; ids below TB_G0 are the selected track's */
static const int16_t PAGE[PG_N][ROWS][4] = {
    {{TP_LEVEL, TP_PAN, TP_SEND, TP_FLT}, {NONE, NONE, NONE, NONE}, {NONE, NONE, NONE, NONE}},
    {{Q_LEN, Q_RESET, Q_SWITCH, G_SWING}, {NONE, NONE, NONE, NONE}, {NONE, NONE, NONE, NONE}},
    {{TP_M0, TP_M1, TP_M2, TP_M3}, {TP_M4, TP_M5, TP_M6, TP_M7}, {NONE, NONE, NONE, NONE}},
    {{TP_FLT, TP_RES, TP_DRV, TP_CRUSH}, {TP_LEVEL, TP_PAN, TP_SEND, NONE}, {NONE, NONE, NONE, NONE}},
    {{TP_SEND, R_DECAY, R_LP, R_LEVEL}, {SH_DEPTH, SH_LEN, R_RET_DRIVE, R_SIZE}, {NONE, NONE, NONE, NONE}},
    {{R_ROUTE, R_DSYNC, R_FB, R_WIDTH}, {R_HP, R_RES, R_GHOST, R_IN_DRIVE}, {R_HALL, R_PSYNC, R_PREDELAY, R_DAMP}},
    {{R_DSYNC, R_DTIME, R_FB, R_FBLP}, {NONE, NONE, NONE, NONE}, {NONE, NONE, NONE, NONE}},
    {{R_IN_TYPE, R_IN_DRIVE, R_IN_TRIM, NONE}, {R_FB_TYPE, R_FB_DRIVE, R_FB_TRIM, NONE}, {R_RET_TYPE, R_RET_DRIVE, R_RET_TRIM, NONE}},
    {{R_HP, R_LP, R_RES, R_POSTLP}, {NONE, NONE, NONE, NONE}, {NONE, NONE, NONE, NONE}},
    {{SH_MODE, SH_RATCH, SH_LOOP, SH_LEN}, {SH_DEPTH, SH_SHIFT, SH_QUANT, SH_AB}, {SH_SPLIT, SH_HIDEPTH, SH_LSYNC, NONE}},
    {{FX_SYNC, FX_TIME, FX_FB, FX_LP}, {FX_LEVEL, NONE, NONE, NONE}, {NONE, NONE, NONE, NONE}},
    {{MS_FLT, MS_RES, MS_LOW, MS_HIGH}, {MS_DRIVE, MS_GLUE, G_MASTER, NONE}, {NONE, NONE, NONE, NONE}},
    {{PI_THROW_T, PI_BAND_T, PI_REPEAT_T, PI_REPEAT_DIV}, {PI_SLICE_Q, PI_REPEAT_Q, PI_REL_Q, PI_THROW_AMT}, {NONE, NONE, NONE, NONE}},
    {{AC1_T, AC1_A, AC2_T, AC2_A}, {AC3_T, AC3_A, NONE, NONE}, {NONE, NONE, NONE, NONE}},
    {{MUTE_Q, SN_Q, PAT_Q, FILL_SEND}, {FILL_SHAPE, MACRO_DEPTH, G_MORPH, G_MORPH_TO}, {NONE, NONE, NONE, NONE}},
    {{G_TEMPO, G_SWING, G_LIFE, G_MASTER}, {R_LEVEL, FX_LEVEL, NONE, NONE}, {NONE, NONE, NONE, NONE}},
};
/* the RUMBLE lane's SOUND page: the Rumble parameters its locks form */
static const int16_t LANE[ROWS][4] = {{R_GHOST, SH_DEPTH, SH_SHIFT, SH_AB}, {R_DECAY, R_LP, R_RES, R_HP}, {R_IN_DRIVE, R_RET_DRIVE, SH_HIDEPTH, NONE}};
/* HOME on the RUMBLE lane: the kick's send into it, its return, its tone, its tail */
static const int16_t HOME_R[4] = {TP_SEND, R_LEVEL, R_LP, R_DECAY};
/* SOUND on a bass / synth: the sound first, TUNE (semitones) and GLIDE in the second row */
static const int16_t TONAL[2][4] = {{TP_M1, TP_M2, TP_M3, TP_M4}, {TP_M5, TP_M6, TP_M0, TP_M7}};
/* K1..K4 while a layer is held: what its screen shows */
static const int16_t PERF_K[4] = {MS_FLT, TP_SEND, R_LP, PI_THROW_AMT}; /* the master filter, the kick's send into the Rumble, its tone, THROW */
static const int16_t MUTE_K[4] = {MUTE_Q, G_MORPH, G_MORPH_TO, SN_Q}; /* GLO held: mutes, scenes and MORPH */
static const int16_t SONG_K[4] = {G_MORPH, PAT_Q, MUTE_Q, G_SWING}; /* MORPH to the snapshot; when patterns and mutes change; swing */
/* the SEQ page with a step held */
static const int16_t STEPROWS[ROWS][4] = {{Q_NOTE, Q_MICRO, Q_RATCH, Q_GATE}, {Q_ACC, Q_SLIDE, Q_COND, NONE}, {NONE, NONE, NONE, NONE}};
/* the trig conditions in the order Q_COND steps through: cond, n, k */
static const uint8_t CONDS[][3] = {{CND_ALWAYS, 1, 1}, {CND_PROB, 12, 1}, {CND_PROB, 8, 1}, {CND_PROB, 4, 1},
                                   {CND_FILL, 1, 1}, {CND_NOTFILL, 1, 1}, {CND_EVERY, 2, 1}, {CND_EVERY, 2, 2},
                                   {CND_EVERY, 3, 1}, {CND_EVERY, 3, 2}, {CND_EVERY, 3, 3}, {CND_EVERY, 4, 1}, {CND_EVERY, 4, 2},
                                   {CND_EVERY, 4, 3}, {CND_EVERY, 4, 4}};
#define NCONDS ((int)(sizeof CONDS / sizeof CONDS[0]))

enum { LY_NONE = 0, LY_PERF, LY_SONG, LY_MACH, LY_MUTE };
static struct {
    uint8_t page, row, trk, spage, redraw, preset;
    uint8_t layer, latch;  /* the layer held (or latched: PERFORM) */
    uint8_t lay_pend;      /* FX / ARP down, not yet a layer: a hold (300 ms) or a key makes it one, a tap a page */
    uint8_t grid;          /* REC: the white keys are the steps (else the keys play the track) */
    uint8_t liverec;       /* REC + PLAY: what the keys play is written into the steps */
    uint8_t rec_used;      /* REC was part of REC + PLAY: no grid toggle on release */
    uint16_t rec_n;        /* notes sent to be recorded (the host's check) */
    uint8_t pop_lock;      /* the knob's popup: the value went into a lock */
    const char *pop_help;  /* the knob's popup: one line on what the parameter does (help.h) */
    uint16_t pat_used;     /* bit k: pattern k has something in it (refreshed by the frame) */
    uint8_t preset_on;     /* SHAPER: PRESET's first turn applies the preset shown, later turns step */
    uint8_t rpreset;       /* the Rumble preset loaded last (PRESET on RUMBLE / SPACE starts there) */
    uint8_t loop_trk[3];   /* the track each held loop key looped */
    uint16_t key_seq[NKEYS], seq_n;   /* the order the keys went down in (a released key returns to the last one) */
    int8_t oct;            /* the keyboard's octave (KEYS) */
    uint8_t key_note[NKEYS], key_trk[NKEYS];   /* each key's note and track while it sounds (0xFF: none) */
    uint8_t lay_used;      /* a key or a knob was used while the layer's button was down: no page on release */
    uint8_t sel_used;      /* SEL was part of a combination */
    uint32_t lay_t0, keys, btn;
    uint32_t perf_keys;    /* the white keys pressed in the PERFORM layer (their release ends what they started) */
    int32_t held;          /* the white key held (step index), -1 none */
    uint8_t held_used;     /* an encoder turned while it was held: no toggle on release */
    char msg[2][24];
    uint32_t msg_until;
    uint8_t msg_pop;       /* the message is a turned knob's value: shown big at the bottom */
    uint8_t browse;        /* PRESET turned: a machine / a curve preset chosen, OCT+ loads it, OCT- or time drops it */
    int16_t browse_v;
    uint32_t browse_until;
    int16_t acc_id;        /* the knob turned last and when: fast turns move further */
    uint32_t acc_t;
    uint32_t saved_hash;   /* the project as saved / loaded: SAVE lights while it differs */
    uint32_t act_t;        /* the last key, button or playing moment (autosave waits 3 s after it) */
} ui;
enum { BR_NONE = 0, BR_MACH, BR_SHAPE, BR_RUMBLE };

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}
static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}
static void text_n(char *d, const char *s, int n)
{
    int i;
    for (i = 0; i < n && s[i]; i++)
        d[i] = s[i];
    d[i] = 0;
}
void app_say(const char *a, const char *b)
{
    char t[48];
    text_n(ui.msg[0], a ? a : "", 23);
    text_n(ui.msg[1], b ? b : "", 23);
    ui.msg_until = plat_ms() + 1300u;
    ui.msg_pop = 0;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        text_cat(t, " ");
        text_cat(t, ui.msg[1]);
        ann_say(t, 0, ANN_NOW);
    }
}
/* only for the screen reader: the screen shows it already (a page's tabs, a layer's boxes) */
static void app_note(const char *a, const char *b)
{
    char t[48];
    ui.redraw = 1;
    if (!ann_on())
        return;
    t[0] = 0;
    text_cat(t, a);
    text_cat(t, " ");
    text_cat(t, b);
    ann_say(t, 0, ANN_NOW);
}
/* a turned knob: its name and value (big, at the bottom of the screen) */
static void app_pop(const char *a, const char *b)
{
    app_say(a, b);
    ui.msg_pop = 1;
    ui.pop_lock = 0;
    ui.pop_help = 0;
}

static const tb_track_t *trk_of(int t) { return &eng.prj.pat[eng.prj.cur_pat].trk[t]; }
static const tb_track_t *cur_trk(void) { return trk_of(ui.trk); }
static int len_of(int t) { return trk_of(t)->len ? trk_of(t)->len : 16; }
static int trk_len(void) { return len_of(ui.trk); }
static int cur_machine(void) { return cur_trk()->machine; }
static int step_nlocks(int t, int st)
{
    uint8_t id[TB_NLOCK];
    float v[TB_NLOCK];
    return tb_step_locks(&eng.prj, eng.prj.cur_pat, t, st, id, v);
}
static const char *trk_label(int t)
{
    if (t == TRK_RUMBLE)
        return "RUMBLE";
    return trk_of(t)->machine == M_NONE ? TRK_NAME[t] : tb_machine_desc(trk_of(t)->machine)->label;
}
static int page_id(int r, int k)
{
    if (ui.page == PG_SEQ && ui.held >= 0)
        return STEPROWS[r][k];
    if (ui.page == PG_SOUND && ui.trk == TRK_RUMBLE)
        return LANE[r][k];
    if (ui.page == PG_HOME && ui.trk == TRK_RUMBLE)
        return r ? NONE : HOME_R[k];
    if (ui.page == PG_SOUND && r < 2 && (tb_machine_desc(cur_machine())->kind == MK_BASS || tb_machine_desc(cur_machine())->kind == MK_SYNTH))
        return TONAL[r][k];
    if (ui.page == PG_TFX && ui.trk == TRK_RUMBLE)
        return NONE; /* the lane has no sound of its own */
    return PAGE[ui.page][r][k];
}
/* the track a track parameter acts on: on the Rumble's pages and the RUMBLE lane that is the kick (its send) */
static int ptrk(int id)
{
    if (id < TB_G0 && (ui.trk == TRK_RUMBLE || ui.layer == LY_PERF || (ui.page >= PG_RUMBLE && ui.page <= PG_SHAPER)))
        return TRK_KICK;
    return ui.trk;
}
static int nrows(void)
{
    int r, n = 0;
    for (r = 0; r < ROWS; r++)
        if (page_id(r, 0) != NONE)
            n = r + 1;
    return n ? n : 1;
}

static void note_text(int note, char *b)
{
    static const char *const N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[8];
    b[0] = 0;
    text_cat(b, N[note % 12]);
    int_text(note / 12 - 1, o);
    text_cat(b, o);
}
static int cond_index(const tb_step_t *s)
{
    int i;
    for (i = 0; i < NCONDS; i++)
        if (CONDS[i][0] == s->cond && ((s->cond != CND_EVERY && s->cond != CND_PROB) || (CONDS[i][1] == s->cond_n && (s->cond == CND_PROB || CONDS[i][2] == s->cond_k))))
            return i;
    return 0;
}

/* the SEQ page's values (Q_*): label, value as 0..1 for the bar, text */
static const char *param_help(int id);
static const char *q_label(int id)
{
    static const char *const L[] = {"LENGTH", "RESET", "PAT SW", "NOTE", "MICRO", "RATCHET", "GATE", "ACCENT", "SLIDE", "COND"};
    return L[id - Q_LEN];
}
/* the text of a Q_* value: len, reset, flags the track's, s the step's (the values shown or about to be) */
static float q_fmt(int id, int len, int reset, int flags, const tb_step_t *s, char *t)
{
    t[0] = 0;
    switch (id) {
    case Q_LEN: int_text(len, t); return (float)len / (float)TB_NSTEP;
    case Q_RESET:
        if (!reset)
            text_cat(t, "OFF");
        else {
            int_text(reset, t);
            text_cat(t, reset == 1 ? " BAR" : " BARS");
        }
        return (float)reset / 16.0f;
    case Q_SWITCH: text_cat(t, (flags & TF_RESET_ON_SWITCH) ? "RESTART" : "RUN ON"); return (flags & TF_RESET_ON_SWITCH) ? 1.0f : 0.0f;
    case Q_NOTE: note_text(s->note, t); return (float)s->note / 127.0f;
    case Q_MICRO: int_text(s->micro, t); text_cat(t, "%"); return ((float)s->micro + 50.0f) / 100.0f;
    case Q_RATCH: int_text(s->ratchet ? s->ratchet : 1, t); text_cat(t, "x"); return (float)(s->ratchet ? s->ratchet : 1) / 8.0f;
    case Q_GATE: int_text(s->gate, t); text_cat(t, "%"); return (float)s->gate / 200.0f;
    case Q_ACC: text_cat(t, (s->flags & SF_ACCENT) ? "ON" : "OFF"); return (s->flags & SF_ACCENT) ? 1.0f : 0.0f;
    case Q_SLIDE: text_cat(t, (s->flags & SF_SLIDE) ? "ON" : "OFF"); return (s->flags & SF_SLIDE) ? 1.0f : 0.0f;
    case Q_COND: {
        int i = cond_index(s);
        if (CONDS[i][0] == CND_ALWAYS)
            text_cat(t, "ALWAYS");
        else if (CONDS[i][0] == CND_FILL)
            text_cat(t, "FILL");
        else if (CONDS[i][0] == CND_NOTFILL)
            text_cat(t, "NOT FILL");
        else if (CONDS[i][0] == CND_PROB) {
            char d[4];
            int_text(CONDS[i][1] * 100 / 16, d);
            text_cat(t, d);
            text_cat(t, "%");
        } else {
            char d[4];
            int_text(CONDS[i][2], d);
            text_cat(t, d);
            text_cat(t, ":");
            int_text(CONDS[i][1], d);
            text_cat(t, d);
        }
        return (float)i / (float)(NCONDS - 1);
    }
    default: return 0.0f;
    }
}
static float q_value(int id, char *t)
{
    const tb_track_t *tr = cur_trk();
    return q_fmt(id, trk_len(), tr->reset_bars, tr->flags, &tr->st[ui.held >= 0 ? ui.held : 0], t);
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static void q_turn(int id, int32_t det)
{
    const tb_track_t *tr = cur_trk();
    int st = ui.held, len = trk_len(), reset = tr->reset_bars, flags = tr->flags, v;
    tb_step_t s = tr->st[st >= 0 ? st : 0]; /* the step as it will be: the engine takes commands in the render */
    char t[24];
    if (id >= Q_NOTE && st < 0)
        return;
    switch (id) {
    case Q_LEN:
        len = clampi(len + (int)det, 1, TB_NSTEP);
        tb_cmd(&eng, C_LEN, ui.trk, (uint16_t)len, 0);
        if (ui.spage * 16 >= len)
            ui.spage = 0;
        break;
    case Q_RESET: reset = clampi(reset + (int)det, 0, 16); tb_cmd(&eng, C_RESET_BARS, ui.trk, (uint16_t)reset, 0); break;
    case Q_SWITCH: flags = det > 0 ? TF_RESET_ON_SWITCH : 0; tb_cmd(&eng, C_TRK_FLAGS, ui.trk, (uint16_t)flags, 0); break;
    case Q_NOTE: s.note = (uint8_t)clampi(s.note + (int)det, 0, 127); tb_set_step(&eng, ui.trk, st, SFLD_NOTE, s.note); break;
    case Q_MICRO: s.micro = (int8_t)clampi(s.micro + (int)det * 5, -50, 50); tb_set_step(&eng, ui.trk, st, SFLD_MICRO, s.micro); break;
    case Q_RATCH: s.ratchet = (uint8_t)clampi((s.ratchet ? s.ratchet : 1) + (int)det, 1, 8); tb_set_step(&eng, ui.trk, st, SFLD_RATCHET, s.ratchet); break;
    case Q_GATE: s.gate = (uint8_t)clampi(s.gate + (int)det * 5, 5, 200); tb_set_step(&eng, ui.trk, st, SFLD_GATE, s.gate); break;
    case Q_ACC:
        s.flags = (uint8_t)(det > 0 ? (s.flags | SF_ACCENT) : (s.flags & ~SF_ACCENT));
        tb_set_step(&eng, ui.trk, st, SFLD_ACCENT, det > 0 ? 1.0f : 0.0f);
        break;
    case Q_SLIDE:
        s.flags = (uint8_t)(det > 0 ? (s.flags | SF_SLIDE) : (s.flags & ~SF_SLIDE));
        tb_set_step(&eng, ui.trk, st, SFLD_SLIDE, det > 0 ? 1.0f : 0.0f);
        break;
    case Q_COND:
        v = clampi(cond_index(&s) + (det > 0 ? 1 : -1), 0, NCONDS - 1);
        s.cond = CONDS[v][0];
        s.cond_n = CONDS[v][1];
        s.cond_k = CONDS[v][2];
        tb_set_step(&eng, ui.trk, st, SFLD_COND, s.cond);
        tb_set_step(&eng, ui.trk, st, SFLD_COND_N, s.cond_n);
        tb_set_step(&eng, ui.trk, st, SFLD_COND_K, s.cond_k);
        break;
    default: return;
    }
    if (st >= 0)
        ui.held_used = 1;
    q_fmt(id, len, reset, flags, &s, t);
    app_pop(q_label(id), t);
    ui.pop_help = param_help(id);
}

static const char *param_label(int id)
{
    if (id >= Q_LEN)
        return q_label(id);
    if (id >= TP_M0 && id <= TP_M7)
        return tb_machine_desc(cur_machine())->p[id - TP_M0].label;
    if (id == TP_SEND)
        return ptrk(id) == TRK_KICK ? "R SND" : "SEND";
    if (id == G_MASTER)
        return "LEVEL";
    return tb_param_desc(id) ? tb_param_desc(id)->label : "";
}
/* what a parameter does, for the popup (help.h) */
static const char *param_help(int id)
{
    static const char *const Q_HELP[] = {"steps until the track repeats (1-64)", "restarts the track every N bars",
                                         "restart on a pattern change, or run on", "the step's pitch", "nudges the step early or late",
                                         "repeats within the step", "how long the note is held", "the step's accent",
                                         "slides into the next note", "when the step plays: chance, every N.."};
    if (id >= Q_LEN)
        return Q_HELP[id - Q_LEN];
    if (id >= TP_M0 && id <= TP_M7)
        return help_find(HELP_MACH, tb_machine_desc(cur_machine())->p[id - TP_M0].label);
    if (id == TP_SEND && ptrk(id) == TRK_KICK)
        return "how much of the kick feeds the Rumble";
    return tb_param_desc(id) ? help_find(HELP_PARAM, tb_param_desc(id)->name) : "";
}
/* the value shown: a lock on the held step, else the base */
static float param_value(int id, int *locked)
{
    *locked = 0;
    if (ptrk(id) != ui.trk)
        return tb_param_get(&eng, ptrk(id), id);
    if (ui.held >= 0) {
        float v;
        if (tb_lock_get(&eng.prj, eng.prj.cur_pat, ui.trk, ui.held, id, &v)) {
            *locked = 1;
            return v;
        }
    }
    return tb_param_get(&eng, ui.trk, id);
}
/* label, text and 0..1 position of any page id */
static float id_show(int id, char *t, int *locked)
{
    int m = cur_machine();
    float v, k;
    *locked = 0;
    if (id >= Q_LEN)
        return q_value(id, t);
    v = param_value(id, locked);
    tb_param_text(id, v, t, m);
    k = tb_tparam_to_knob(m, id, v);
    return k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
}

static void turn_param(int id, int32_t det, int fine)
{
    int locked, m = cur_machine(), lockable;
    float v, k, nv;
    const tb_param_desc_t *d;
    char t[24];
    if (id >= Q_LEN) {
        q_turn(id, det);
        return;
    }
    d = tb_param_desc(id);
    if (!d || (id >= TP_M0 && id <= TP_M7 && tb_machine_desc(m)->p[id - TP_M0].label[0] == '-'))
        return;
    v = param_value(id, &locked);
    /* a lock where it acts: the track's own parameters; the Rumble's (globals) on the kick and the Rumble lane only */
    lockable = d->lockable && ui.held >= 0 && (id < TB_G0 ? ptrk(id) == ui.trk : ui.trk <= TRK_RUMBLE);
    if (lockable && !locked) {
        int used = step_nlocks(ui.trk, ui.held);
        if (used >= TB_NLOCK || eng.prj.nlock >= TB_NLOCKS) {
            app_say("LOCKS FULL", used >= TB_NLOCK ? "4 A STEP: REC CLEARS" : "THE PROJECT'S 1024");
            ui.held_used = 1;
            return;
        }
    }
    { /* acceleration: the same knob again within 40 ms moves three times as far */
        uint32_t now = plat_ms();
        if (!fine && id == ui.acc_id && now - ui.acc_t < 40u)
            det *= 3;
        ui.acc_id = (int16_t)id;
        ui.acc_t = now;
    }
    if (id == TP_M0 && (tb_machine_desc(m)->kind == MK_BASS || tb_machine_desc(m)->kind == MK_SYNTH)) {
        /* TUNE: whole semitones (stays in key), tenths with SEL */
        nv = tb_tparam_clamp(m, id, fine ? v + (float)det * 0.1f : (float)tb_floori(v + 0.5f) + (float)det);
    } else if (id == G_TEMPO) { /* whole BPM a detent, a tenth with SEL */
        nv = tb_param_clamp(id, fine ? v + (float)det * 0.1f : (float)tb_floori(v + 0.5f) + (float)det);
    } else if (d->kind != PK_CONT && id >= TB_G0) {
        nv = tb_param_clamp(id, v + (float)det);
    } else {
        k = tb_tparam_to_knob(m, id, v) + (float)det * (fine ? 0.002f : 0.01f);
        nv = tb_tparam_from_knob(m, id, k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k));
    }
    if ((id == R_IN_DRIVE || id == R_RET_DRIVE) && tb_param_get(&eng, 0, id - 1) < 0.5f)
        tb_set_param(&eng, -1, id - 1, 1.0f); /* DRIVE / GRIT on a slot that is off: SOFT, so the knob is heard */
    if (lockable) {
        tb_set_lock(&eng, ui.trk, ui.held, id, nv);
        ui.held_used = 1;
    } else if (id == SH_AB) {
        tb_cmd(&eng, C_AB, 0, (uint16_t)(nv > 0.5f), 0);
    } else {
        tb_set_param(&eng, id >= TB_G0 ? -1 : ptrk(id), id, nv);
    }
    tb_param_text(id, nv, t, m);
    app_pop(param_label(id), t);
    ui.pop_lock = (uint8_t)lockable;
    ui.pop_help = param_help(id);
}

static void toggle_global(int id, const char *name)
{
    int on = tb_param_get(&eng, 0, id) < 0.5f;
    tb_set_param(&eng, -1, id, on ? 1.0f : 0.0f);
    app_say(name, on ? "ON" : "OFF");
}

/* the next machine for the track: kicks on the kick, everything else (or none) on 3..8 */
static int next_machine(int m, int dir, int allow_none)
{
    int i;
    for (i = 0; i < M_COUNT; i++) {
        int k;
        m = (m + (dir > 0 ? 1 : M_COUNT - 1)) % M_COUNT;
        k = tb_machine_desc(m)->kind;
        if (ui.trk == TRK_KICK ? k == MK_KICK : (k != MK_KICK && (allow_none || m != M_NONE)))
            return m;
    }
    return m;
}

static void undo_mark(void) { tb_cmd(&eng, C_UNDO_MARK, 0, 0, 0); }
static const char *when_text(int q_id);
/* GLO held, white 9..12: a scene recalled (quantized by RECALL Q, undoable), SEL + it stored */
static void scene_key(int k, int sel)
{
    static const char *const SN[TB_NSCENE] = {"SCENE 1", "SCENE 2", "SCENE 3", "SCENE 4"};
    if (sel) {
        tb_cmd(&eng, C_SCENE_STORE, 0, (uint16_t)k, 0);
        app_say(SN[k], "STORED");
    } else if (!eng.prj.scene[k].valid) {
        app_say(SN[k], "EMPTY  SEL+KEY STORES");
    } else {
        undo_mark();
        tb_cmd(&eng, C_SCENE_RECALL, 0, (uint16_t)k, 0);
        app_say(SN[k], when_text(SN_Q));
    }
}
/* K1..K4 in the machine layer: the first SOUND row of the machine just loaded */
static int mach_k(int k)
{
    int kind = tb_machine_desc(cur_machine())->kind;
    if (ui.trk == TRK_RUMBLE || cur_machine() == M_NONE)
        return NONE;
    return (kind == MK_BASS || kind == MK_SYNTH) ? TONAL[0][k] : TP_M0 + k;
}
/* EDIT held: the machines on the keys. Tracks 3..8: white 1..9 the percussion, white 10..14 the basses, black 1..6
 * the synths, black 11 none; the kick: white 1..4. w / b: the white / black index (-1 not). -1: no machine there */
static int mach_of_key(int w, int b)
{
    int i, n = 0, want, kind;
    if (ui.trk == TRK_RUMBLE)
        return -1;
    if (ui.trk == TRK_KICK) {
        want = w;
        kind = MK_KICK;
    } else if (w >= 0 && w < 9) {
        want = w;
        kind = MK_PERC;
    } else if (b == 6 || b == 7) { /* the percussion past nine (MODAL, COWBELL) */
        want = 9 + b - 6;
        kind = MK_PERC;
    } else if (w >= 9 && w < 14) {
        want = w - 9;
        kind = MK_BASS;
    } else if (b >= 0 && b < 6) {
        want = b;
        kind = MK_SYNTH;
    } else
        return b == 10 ? M_NONE : -1;
    if (want < 0)
        return -1;
    for (i = 1; i < M_COUNT; i++)
        if (tb_machine_desc(i)->kind == kind && n++ == want)
            return i;
    return -1;
}
static void mach_key(int w, int b)
{
    int m = mach_of_key(w, b);
    if (m < 0)
        return;
    ui.browse = BR_NONE;
    if (m == cur_machine()) {
        app_say(tb_machine_desc(m)->label, "PLAYS ALREADY");
        return;
    }
    undo_mark();
    tb_cmd(&eng, C_MACHINE, ui.trk, (uint16_t)m, 0);
    app_say(m == M_NONE ? "TRACK EMPTY" : tb_machine_desc(m)->label, "LOADED  SEL+HOME UNDO");
}
/* SEL + REC: the track's sound varied inside its sweet spot: each parameter between where it is and its default,
 * plus a random step, never the outer 5 %; TUNE and GLIDE stay (the key, the slides) */
static void randomize_sound(void)
{
    static uint32_t r = 0x9E3779B9u;
    int i, m = cur_machine(), tonal_m = tb_machine_desc(m)->kind == MK_BASS || tb_machine_desc(m)->kind == MK_SYNTH;
    if (ui.trk == TRK_RUMBLE || m == M_NONE) {
        app_say("RANDOM", "NO SOUND HERE");
        return;
    }
    undo_mark();
    r ^= plat_ms();
    for (i = 0; i < TB_NMP; i++) {
        const tb_mparam_t *d = &tb_machine_desc(m)->p[i];
        float kc, kd, k;
        if (d->label[0] == '-' || (tonal_m && (i == 0 || i == 7)))
            continue;
        r = r * 1664525u + 1013904223u;
        kc = tb_tparam_to_knob(m, TP_M0 + i, cur_trk()->p[TP_M0 + i]);
        kd = tb_tparam_to_knob(m, TP_M0 + i, d->def);
        k = 0.5f * (kc + kd) + ((float)(r >> 8) * (1.0f / 16777216.0f) - 0.5f) * 0.5f;
        k = k < 0.05f ? 0.05f : (k > 0.95f ? 0.95f : k);
        tb_set_param(&eng, ui.trk, TP_M0 + i, tb_tparam_from_knob(m, TP_M0 + i, k));
    }
    app_say("RANDOM", "SWEET SPOT  SEL+HOME UNDO");
}
static void set_page(int pg)
{
    ui.preset_on = 0;
    ui.browse = BR_NONE;
    ui.page = (uint8_t)pg;
    ui.row = 0;
    app_note("PAGE", PAGE_NAME[pg]);
}
/* a tap on a page button: the group's first page, or (on it already) the next; back = the one before */
/* a tap on a page button (as TONIC): the group's first page; on it already, the page's next row of knobs, after its
 * last row the group's next page; back (SEL + the button) the other way */
static void group_tap(int g, int back)
{
    int i, n = GROUP[g].n;
    for (i = 0; i < n; i++)
        if (GROUP[g].pg[i] == ui.page) {
            if (!back && ui.row + 1 < nrows()) {
                ui.row++;
                app_note("ROW", PAGE_NAME[ui.page]);
            } else if (back && ui.row > 0) {
                ui.row--;
                app_note("ROW", PAGE_NAME[ui.page]);
            } else {
                set_page(GROUP[g].pg[(i + (back ? n - 1 : 1)) % n]);
                if (back)
                    ui.row = (uint8_t)(nrows() - 1);
            }
            return;
        }
    set_page(GROUP[g].pg[back ? n - 1 : 0]);
}
static int group_of_btn(int b)
{
    int g;
    for (g = 0; g < NGROUP; g++)
        if (GROUP[g].btn == b)
            return g;
    return -1;
}
static int group_of_page(int pg)
{
    int g, i;
    for (g = 0; g < NGROUP; g++)
        for (i = 0; i < GROUP[g].n; i++)
            if (GROUP[g].pg[i] == pg)
                return g;
    return 0;
}

static void perf_release_all(void)
{
    tb_cmd(&eng, C_PERF_CLEAR, 0, 0, 0);
    ui.perf_keys = 0;
}
static void layer_end(void)
{
    if (ui.layer == LY_PERF)
        perf_release_all();
    ui.layer = LY_NONE;
    ui.latch = 0;
}
static void held_end(void);
static void layer_begin(int ly)
{
    ui.layer = (uint8_t)ly;
    ui.lay_used = 0;
    ui.lay_t0 = plat_ms();
    held_end();
}

/* white keys: the steps */
static void held_end(void)
{
    ui.held = -1;
    if (ui.row >= nrows())
        ui.row = 0;
}
static void white_edit(int k, int down, uint32_t btn)
{
    int step = ui.spage * 16 + k;
    if (step >= trk_len())
        return;
    if (down) {
        const tb_step_t *s = &cur_trk()->st[step];
        if (btn >> B_SEL & 1u) {
            ui.sel_used = 1;
            tb_set_step(&eng, ui.trk, step, SFLD_ACCENT, (s->flags & SF_ACCENT) ? 0.0f : 1.0f);
            app_say("ACCENT", (s->flags & SF_ACCENT) ? "OFF" : "ON");
        } else {
            ui.held = step;
            ui.held_used = 0;
        }
    } else if (ui.held == step) {
        if (!ui.held_used)
            tb_set_step(&eng, ui.trk, step, SFLD_TRIG, (cur_trk()->st[step].flags & SF_TRIG) ? 0.0f : 1.0f);
        held_end();
    }
}

/* the PERFORM layer's white keys: all held (their release ends them) */
static const char *const PERF_KEY[11] = {"CUT", "SLICE", "THROW", "BAND", "REPEAT", "FREEZE", "FILL", "MACRO", "LOOP 2", "LOOP 4", "LOOP 8"};
static void white_perf(int k, int down)
{
    if (k >= 11)
        return;
    if (down)
        ui.perf_keys |= 1u << k;
    else if (!(ui.perf_keys >> k & 1u))
        return; /* pressed before the layer */
    else
        ui.perf_keys &= ~(1u << k);
    if (k < PI_N)
        tb_cmd(&eng, C_PUNCH, (uint8_t)k, 0, down ? 1.0f : 0.0f);
    else if (k == 6)
        tb_cmd(&eng, C_FILL, 0, 0, down ? 1.0f : 0.0f);
    else if (k == 7)
        tb_cmd(&eng, C_MACRO, 0, 0, down ? 1.0f : 0.0f);
    else {
        static const uint16_t LEN[3] = {2, 4, 8};
        if (down)
            ui.loop_trk[k - 8] = ui.trk;
        tb_cmd(&eng, C_LOOP, ui.loop_trk[k - 8], down ? LEN[k - 8] : 0u, 0);
    }
    if (down)
        app_note(k < PI_N ? "PUNCH" : "HOLD", PERF_KEY[k]);
}

/* "NOW" or when a quantized change lands (Q: NOW, BEAT, BAR) */
static const char *when_text(int id)
{
    int q = (int)(tb_param_get(&eng, 0, id) + 0.5f);
    return !eng.playing || q == 0 ? "NOW" : (q == 1 ? "NEXT BEAT" : "NEXT ONE");
}
/* the PATTERN layer (ARP held): black 1..8 a track's mute (SEL: solo) */
static void pat_mute(int k, int sel)
{
    if (sel) { /* SEL + a track: solo it (all others muted, by MUTE Q); again: all back */
        int j, q = (int)(tb_param_get(&eng, 0, MUTE_Q) + 0.5f), solo = !eng.prj.mute[k];
        uint16_t qq = (uint16_t)(q == 0 ? Q_NOW : (q == 1 ? Q_BEAT : Q_BAR));
        ui.sel_used = 1;
        for (j = 0; j < TB_NTRK; j++)
            if (j != k && !eng.prj.mute[j])
                solo = 0;
        for (j = 0; j < TB_NTRK; j++)
            tb_cmd(&eng, C_MUTE, (uint8_t)j, qq, solo ? 0.0f : (j == k ? 0.0f : 1.0f));
        app_say(solo ? "SOLO OFF" : "SOLO", solo ? "ALL BACK" : trk_label(k));
    } else { /* a mute; again before it lands: called off */
        const tb_trkrt_t *r = &eng.rt[k];
        int m = r->pend_mute != 0xFF ? !r->pend_mute : !eng.prj.mute[k];
        int q = (int)(tb_param_get(&eng, 0, MUTE_Q) + 0.5f);
        tb_cmd(&eng, C_MUTE, (uint8_t)k, (uint16_t)(q == 0 ? Q_NOW : (q == 1 ? Q_BEAT : Q_BAR)), (float)m);
        app_note(m ? "MUTE" : "UNMUTE", trk_label(k));
    }
}
/* white 1..16: the pattern (by PAT Q); SEL + white: the playing one copied there */
static void pat_text(char *t, int k)
{
    t[0] = 'P';
    t[1] = (char)('0' + (k + 1) / 10);
    t[2] = (char)('0' + (k + 1) % 10);
    t[3] = 0;
}
static void white_pat(int k, int sel)
{
    char t[24], n[4];
    if (k >= TB_NPAT)
        return;
    pat_text(n, k);
    if (sel) {
        ui.sel_used = 1;
        if (k == eng.prj.cur_pat) {
            app_say("COPY", "PLAYS ALREADY");
            return;
        }
        tb_cmd(&eng, C_PAT_COPY, 0, (uint16_t)k, 0);
        t[0] = 0;
        text_cat(t, "PLAYING > ");
        text_cat(t, n);
        app_say("COPY", t);
        return;
    }
    tb_cmd(&eng, C_PATTERN, 0, (uint16_t)k, 0);
    t[0] = 0;
    text_cat(t, "PATTERN ");
    text_cat(t, n + 1);
    app_say(t, k == eng.prj.cur_pat ? "PLAYS" : when_text(PAT_Q));
}

static void select_track(int k)
{
    if (k == ui.trk)
        return;
    ui.trk = (uint8_t)k;
    ui.spage = 0;
    ui.browse = BR_NONE;
    held_end();
    app_say("TRACK", trk_label(k));
}

/* black keys: 1..8 the track, 9..11 the Rumble's toggles; the same on every page and layer */
static void black(int k)
{
    if (k < TB_NTRK)
        select_track(k);
    else if (k == 8)
        toggle_global(R_SENDCUT, "SEND CUT");
    else if (k == 9)
        toggle_global(R_MUTE, "RET MUTE");
    else
        toggle_global(R_FREEZE, "FREEZE");
}

static int has_content(int t) { return t < 2 || trk_of(t)->machine != M_NONE; }

/* the project's fingerprint (FNV-1a over it, every 500 ms): unsaved changes light SAVE */
static uint32_t prj_hash(void)
{
    const uint8_t *b = (const uint8_t *)&eng.prj;
    uint32_t h = 2166136261u, i, n = (uint32_t)((const uint8_t *)&eng.prj.lock[eng.prj.nlock] - b); /* the locks in use */
    for (i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    b = (const uint8_t *)eng.prj.scene; /* and the scenes (after the lock list) */
    for (i = 0; i < sizeof eng.prj.scene; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}
static int prj_dirty(void)
{
    static uint32_t t, h;
    uint32_t now = plat_ms();
    if (now - t >= 500u || !t) {
        t = now | 1u;
        h = prj_hash();
        if (!ui.saved_hash && eng.cmd_r == eng.cmd_w && !eng.load_pending)
            ui.saved_hash = h; /* the project as it came up (loaded or the demo) is clean */
    }
    return h != ui.saved_hash;
}
static int blink(void);
static void lights(uint32_t btn)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    uint32_t lk = 0, dk = 0, lb = 0, db = 0, k;
    int pos = tb_track_pos(&eng, ui.trk), g;
    if (ui.layer == LY_MACH) {
        for (k = 0; k < 16u; k++) {
            int m = mach_of_key((int)k, -1);
            if (m >= 0 && m == cur_machine())
                lk |= 1u << WK[k];
            else if (m >= 0)
                dk |= 1u << WK[k];
        }
        for (k = 0; k < 11u; k++) {
            int m = mach_of_key(-1, (int)k);
            if (m >= 0 && m == cur_machine())
                lk |= 1u << BK[k];
            else if (m >= 0)
                dk |= 1u << BK[k];
        }
        lb |= 1u << B_EDIT;
    } else if (ui.layer == LY_PERF) {
        for (k = 0; k < PI_N; k++)
            if (eng.pi_on[k])
                lk |= 1u << WK[k];
            else
                dk |= 1u << WK[k];
        if (eng.fill)
            lk |= 1u << WK[6];
        else
            dk |= 1u << WK[6];
        if (eng.macro > 0.01f)
            lk |= 1u << WK[7];
        else
            dk |= 1u << WK[7];
        for (k = 0; k < 3u; k++)
            if (eng.rt[ui.trk].loop_len == (2u << k))
                lk |= 1u << WK[8 + k];
            else
                dk |= 1u << WK[8 + k];
        lb |= 1u << B_FX;
    } else if (ui.layer == LY_MUTE) { /* white and black 1..8: lit = sounds, dim = muted; white 16 all back */
        for (k = 0; k < TB_NTRK; k++) {
            const tb_trkrt_t *r = &eng.rt[k];
            int on = !eng.prj.mute[k], pend = r->pend_mute != 0xFF && r->pend_mute == (uint8_t)on;
            if (!has_content((int)k))
                continue;
            if (pend ? blink() : on) {
                lk |= 1u << WK[k];
                lk |= 1u << BK[k];
            } else {
                dk |= 1u << WK[k];
                dk |= 1u << BK[k];
            }
        }
        for (k = 0; k < TB_NSCENE; k++) /* white 9..12 the scenes: lit stored, blinking queued */
            if (eng.scene_pend == k + 1 ? blink() : eng.prj.scene[k].valid)
                lk |= 1u << WK[8 + k];
            else
                dk |= 1u << WK[8 + k];
        dk |= 1u << WK[15];
        lb |= 1u << B_GLO;
    } else if (ui.layer == LY_SONG) { /* white: the playing pattern lit, the one queued blinking, the used ones dim */
        for (k = 0; k < TB_NPAT; k++)
            if (k == eng.prj.cur_pat || (eng.pat_pend && k == eng.pat_next && blink()))
                lk |= 1u << WK[k];
            else if (ui.pat_used >> k & 1u)
                dk |= 1u << WK[k];
        for (k = 0; k < TB_NTRK; k++) /* black: the tracks that sound */
            if (!eng.prj.mute[k] && has_content((int)k))
                lk |= 1u << BK[k];
            else if (has_content((int)k))
                dk |= 1u << BK[k];
        lb |= 1u << B_ARP;
    } else if (ui.grid) {
        for (k = 0; k < 16u; k++) {
            int s = ui.spage * 16 + (int)k;
            if (s < trk_len() && (cur_trk()->st[s].flags & SF_TRIG))
                lk |= 1u << WK[k];
            if (eng.playing && s == pos)
                dk |= 1u << WK[k];
        }
    }
    if (ui.layer == LY_MACH || ui.layer == LY_SONG || ui.layer == LY_MUTE) {
        ; /* (their keys, above) */
    } else if (ui.layer != LY_NONE || ui.grid) { /* black: the tracks, the Rumble's toggles */
        lk |= 1u << BK[ui.trk];
        for (k = 0; k < TB_NTRK; k++)
            if (k != ui.trk && !eng.prj.mute[k] && has_content((int)k))
                dk |= 1u << BK[k];
        if (tb_param_get(&eng, 0, R_SENDCUT) > 0.5f)
            lk |= 1u << BK[8];
        if (tb_param_get(&eng, 0, R_MUTE) > 0.5f)
            lk |= 1u << BK[9];
        if (tb_param_get(&eng, 0, R_FREEZE) > 0.5f)
            lk |= 1u << BK[10];
    } else { /* KEYS: the Cs dim, the keys that sound lit */
        for (k = 0; k < NKEYS; k++) {
            if ((53 + (int)k) % 12 == 0)
                dk |= 1u << k;
            if (ui.key_trk[k] != 0xFF)
                lk |= 1u << k;
        }
        dk &= ~lk;
    }
    g = group_of_page(ui.page);
    if (ui.layer == LY_NONE)
        lb |= 1u << GROUP[g].btn;
    for (g = 0; g < NGROUP; g++)
        db |= 1u << GROUP[g].btn;
    if (ui.grid || (ui.liverec && ((plat_ms() / 250u) & 1u)))
        lb |= 1u << B_REC;                           /* lit: GRID; blinking: live recording */
    if (eng.playing)
        lb |= 1u << B_PLAY;
    if (prj_dirty() && blink()) /* unsaved changes: SAVE blinks */
        lb |= 1u << B_SAVE;
    plat_lights(lb | btn, lk & ~dk, db & ~(lb | btn), dk, 1);
}

/* the keys as a keyboard (KEYS): the selected track plays, F3..G5 shifted by the octave; SEL: accented */
static void key_play(int k, int down, int sel)
{
    if (down) {
        int n = 53 + k + 12 * ui.oct - (ui.trk == TRK_RUMBLE ? 24 : 0); /* RUMBLE: the C key in the middle is C2, the kick's pitch */
        n = n < 0 ? 0 : (n > 127 ? 127 : n);
        ui.key_note[k] = (uint8_t)n;
        ui.key_trk[k] = ui.trk;
        ui.key_seq[k] = ++ui.seq_n;
        tb_cmd(&eng, ui.liverec && eng.playing ? C_REC_NOTE : C_NOTE_ON, ui.trk, (uint16_t)n, sel ? 1.0f : 0.0f);
        if (ui.liverec && eng.playing)
            ui.rec_n++;
        if (sel)
            ui.sel_used = 1;
    } else if (ui.key_trk[k] != 0xFF) {
        int t = ui.key_trk[k], j, last = -1;
        ui.key_trk[k] = 0xFF;
        for (j = 0; j < NKEYS; j++)
            if (ui.key_trk[j] == t && (last < 0 || ui.key_seq[j] > ui.key_seq[last]))
                last = j;
        if (last >= 0 && eng.rt[t].live_note == ui.key_note[k]) /* mono: back to the key still held */
            tb_cmd(&eng, C_NOTE_ON, (uint8_t)t, ui.key_note[last], 0);
        else if (last < 0)
            tb_cmd(&eng, C_NOTE_OFF, (uint8_t)t, ui.key_note[k], 0);
    }
}
static void keys_release_all(void)
{
    int k;
    for (k = 0; k < NKEYS; k++)
        if (ui.key_trk[k] != 0xFF)
            key_play(k, 0, 0);
}
/* black keys in a layer and in GRID: 1..8 the track, 9..11 the Rumble's toggles */
static int white_index(int bit)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    int i;
    for (i = 0; i < 16; i++)
        if (WK[i] == bit)
            return i;
    return -1;
}
static int black_index(int bit)
{
    static const uint8_t BK[11] = PLAT_BLACK_KEYS;
    int i;
    for (i = 0; i < 11; i++)
        if (BK[i] == bit)
            return i;
    return -1;
}

static void input(void)
{
    uint32_t keys = plat_keys(), btn = plat_buttons(), k, now = plat_ms(), pkt;
    int32_t e;
    int sel = (btn >> B_SEL) & 1u, port;
    /* MIDI (USB, TRS), here in the main loop: the command queue has one producer. Start / stop; notes 36..43 play
     * tracks 1..8 (the note's own pitch: 36), velocity over 100 accented; their note-offs close the gate */
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (st == 0xFAu)
            tb_cmd(&eng, C_PLAY, 0, 0, 0);
        else if (st == 0xFCu) {
            ui.liverec = 0;
            tb_cmd(&eng, C_STOP, 0, 0, 0);
        } else if (d1 >= 36u && d1 < 36u + TB_NTRK && ((st & 0xF0u) == 0x90u || (st & 0xF0u) == 0x80u)) {
            if ((st & 0xF0u) == 0x90u && d2)
                tb_cmd(&eng, C_NOTE_ON, (uint8_t)(d1 - 36u), 36, d2 > 100u ? 1.0f : 0.0f);
            else
                tb_cmd(&eng, C_NOTE_OFF, (uint8_t)(d1 - 36u), 36, 0);
        }
    }
    /* a held FX / ARP becomes its layer after 300 ms, or at once with a key (a latched PERFORM ends first) */
    if (ui.lay_pend && (now - ui.lay_t0 >= 300u || (keys & ~ui.keys) ||
                        (ui.lay_pend == LY_SONG && (btn & ~ui.btn & (1u << B_REC | 1u << B_OCTUP | 1u << B_OCTDN))))) {
        if (ui.layer != LY_NONE)
            layer_end();
        layer_begin(ui.lay_pend);
        ui.lay_pend = 0;
        keys_release_all();
    }
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        int down = (keys & bit) && !(ui.keys & bit), up = !(keys & bit) && (ui.keys & bit);
        int w = white_index((int)k), b = black_index((int)k);
        if (!down && !up)
            continue;
        if (up && ui.key_trk[k] != 0xFF) { /* a sounding key: its note ends, whatever the mode is now */
            key_play((int)k, 0, 0);
            continue;
        }
        if (ui.layer == LY_NONE && ui.held < 0 && w >= 0 && (btn >> B_SEQ & 1u)) { /* SEQ held + white: the track ends there */
            if (down) {
                char t[8];
                int len = ui.spage * 16 + w + 1;
                tb_cmd(&eng, C_LEN, ui.trk, (uint16_t)len, 0);
                int_text(len, t);
                app_pop("LENGTH", t);
                ui.pop_help = "SEQ+OCT: STEPS 17-64. 16 AGAINST 15 = POLYRHYTHM";
            }
            continue;
        }
        if (ui.layer == LY_MUTE) { /* GLO held: white or black 1..8 a track's mute (SEL: solo), white 16 all back */
            if (down) {
                int t = w >= 0 ? w : b;
                if (t >= 0 && t < TB_NTRK) {
                    pat_mute(t, sel);
                } else if (w >= 8 && w < 8 + TB_NSCENE) { /* white 9..12: the scenes (SEL: store) */
                    scene_key(w - 8, sel);
                } else if (w == 15) {
                    int j, q = (int)(tb_param_get(&eng, 0, MUTE_Q) + 0.5f);
                    for (j = 0; j < TB_NTRK; j++)
                        tb_cmd(&eng, C_MUTE, (uint8_t)j, (uint16_t)(q == 0 ? Q_NOW : (q == 1 ? Q_BEAT : Q_BAR)), 0.0f);
                    app_say("ALL TRACKS", "BACK IN");
                }
            }
            ui.lay_used = 1;
            continue;
        }
        if (ui.layer == LY_MACH) { /* EDIT held: a key loads its machine */
            if (down)
                mach_key(w, b);
            ui.lay_used = 1;
        } else if (w >= 0 && (ui.layer == LY_PERF || (up && (ui.perf_keys >> w & 1u)))) {
            white_perf(w, down);
            ui.lay_used = 1;
        } else if (ui.layer != LY_NONE || ui.grid) {
            if (w >= 0) {
                if (ui.layer == LY_SONG) {
                    if (down)
                        white_pat(w, sel);
                } else
                    white_edit(w, down, btn);
            } else if (down && ui.layer == LY_SONG && b < TB_NTRK) {
                pat_mute(b, sel);
            } else if (down) {
                black(b);
                if (sel)
                    ui.sel_used = 1;
            }
            ui.lay_used = 1;
        } else if (down) {
            key_play((int)k, 1, sel);
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        int down = (btn & bit) && !(ui.btn & bit), up = !(btn & bit) && (ui.btn & bit), g;
        if (!down && !up)
            continue;
        ui.redraw = 1;
        if (k == B_SEL) {
            if (down)
                ui.sel_used = 0;
            else if (!ui.sel_used && ui.layer == LY_NONE && !ui.lay_pend) /* SEL alone: the group's next page */
                group_tap(group_of_page(ui.page), 0);
            continue;
        }
        if (sel && down)
            ui.sel_used = 1;
        if (k == B_REC && ui.layer == LY_SONG) { /* in the PATTERN layer: the playing pattern cleared (undoable) */
            if (down) {
                char n[4];
                ui.lay_used = 1;
                undo_mark();
                tb_cmd(&eng, C_PAT_CLEAR, 0, eng.prj.cur_pat, 0);
                pat_text(n, eng.prj.cur_pat);
                app_say(n, "CLEARED  SEL+HOME UNDO");
            }
            continue;
        }
        if (k == B_REC) { /* tap: GRID on / off (or live recording off); REC + PLAY: live recording */
            if (down && sel) { /* SEL + REC: a random sound inside the sweet spot */
                ui.rec_used = 1;
                ui.sel_used = 1;
                randomize_sound();
                continue;
            }
            if (down)
                ui.rec_used = 0;
            else if (!ui.rec_used && ui.held >= 0) { /* a step held: its locks cleared; none: the whole step */
                ui.held_used = 1;
                undo_mark();
                if (step_nlocks(ui.trk, ui.held)) {
                    tb_cmd(&eng, C_LOCK_CLEAR, ui.trk, (uint16_t)ui.held, -1.0f);
                    app_say("CLEAR", "THE STEP'S LOCKS");
                } else {
                    tb_set_step(&eng, ui.trk, ui.held, SFLD_CLEAR, 0);
                    app_say("CLEAR", "THE STEP");
                }
            } else if (!ui.rec_used) {
                if (ui.liverec) {
                    ui.liverec = 0;
                    app_say("LIVE REC", "OFF");
                } else {
                    ui.grid = (uint8_t)!ui.grid;
                    ui.held = -1;
                    keys_release_all();
                    app_say(ui.grid ? "GRID" : "KEYS", ui.grid ? "WHITE KEYS: STEPS" : "THE KEYS PLAY");
                }
            }
            continue;
        }
        if (k == B_FX || k == B_ARP || k == B_EDIT || k == B_GLO) {
            int ly = k == B_FX ? LY_PERF : (k == B_ARP ? LY_SONG : (k == B_GLO ? LY_MUTE : LY_MACH));
            if (down) {
                if (k == B_FX && ui.latch) { /* FX ends the latched PERFORM layer */
                    layer_end();
                    app_say("PERFORM", "OFF");
                } else if (k == B_FX && sel) {
                    layer_begin(LY_PERF);
                    ui.latch = 1;
                    keys_release_all();
                    app_say("PERFORM", "LATCHED");
                } else {
                    if (ui.layer != LY_NONE && !ui.latch)
                        layer_end();
                    ui.lay_pend = (uint8_t)ly;
                    ui.lay_t0 = now;
                    ui.lay_used = 0;
                }
            } else if (ui.lay_pend == ly) { /* let go before it became a layer: a tap, the page (not after a knob) */
                ui.lay_pend = 0;
                if (!ui.lay_used) {
                    if (k == B_EDIT)
                        held_end();
                    group_tap(group_of_btn((int)k), sel);
                }
            } else if (ui.layer == ly && !ui.latch) {
                layer_end();
            }
            continue;
        }
        if (!down)
            continue;
        if (k == B_HOME && sel) { /* SEL + HOME: undo (again: redo) */
            ui.sel_used = 1;
            app_say("UNDO", eng.undo_ok ? "AGAIN: REDO" : "NOTHING TO UNDO");
            tb_cmd(&eng, C_UNDO, 0, 0, 0);
            continue;
        }
        if (k == B_LFO && sel) {
            tb_cmd(&eng, C_AB, 0, (uint16_t)!eng.ab_now, 0);
            app_say(eng.ab_now ? "SHAPE A" : "SHAPE B", (int)(tb_param_get(&eng, 0, SH_QUANT) + 0.5f) && eng.playing ? "QUEUED" : "NOW");
            continue;
        }
        if ((g = group_of_btn((int)k)) >= 0) {
            if (k == B_SEQ && ui.held >= 0) /* SEQ with a step held: the step's rows (NOTE.. / ACCENT..) */
                ui.held_used = 1;
            else
                held_end();
            group_tap(g, sel);
            continue;
        }
        switch (k) {
        case B_PLAY:
            if (btn >> B_REC & 1u) { /* REC + PLAY: live recording on (playing), again: off */
                ui.rec_used = 1;
                ui.liverec = (uint8_t)!ui.liverec;
                if (ui.liverec) {
                    undo_mark();
                    ui.grid = 0;
                    ui.held = -1;
                    if (!eng.playing)
                        tb_cmd(&eng, C_PLAY, 0, 0, 0);
                }
                app_say("LIVE REC", ui.liverec ? "ON" : "OFF");
                break;
            }
            if (sel) { /* panic: stop, let everything go, silence the tails */
                perf_release_all();
                keys_release_all();
                ui.liverec = 0;
                tb_cmd(&eng, C_STOP, 0, 0, 0);
                tb_cmd(&eng, C_PANIC, 0, 0, 0);
                app_say("PANIC", "");
                break;
            }
            if (eng.playing) {
                perf_release_all();
                ui.liverec = 0;
            }
            tb_cmd(&eng, eng.playing ? C_STOP : C_PLAY, 0, 0, 0);
            break;
        case B_OCTDN:
        case B_OCTUP:
            if (btn >> B_SEQ & 1u) { /* SEQ held: the step page (1-16 .. 49-64), for a length past 16 */
                char t[12];
                ui.spage = (uint8_t)(k == B_OCTUP ? (ui.spage < 3 ? ui.spage + 1 : 3) : (ui.spage ? ui.spage - 1 : 0));
                char e2[4];
                int_text(ui.spage * 16 + 1, t);
                text_cat(t, "-");
                int_text(ui.spage * 16 + 16, e2);
                text_cat(t, e2);
                app_say("STEPS", t);
            } else if (ui.layer == LY_SONG) { /* the PATTERN layer: OCT- recall, SEL + OCT+ the snapshot stored */
                ui.lay_used = 1;
                if (k == B_OCTDN) {
                    undo_mark();
                    tb_cmd(&eng, C_RECALL, 0, 0, 0);
                    app_say("RECALL", eng.snap->valid ? when_text(SN_Q) : "NO SNAPSHOT");
                } else if (!sel) { /* storing needs SEL: a slip must not overwrite the way home */
                    app_say("SNAPSHOT", "SEL + OCT+ STORES");
                } else {
                    tb_cmd(&eng, C_SNAP, 0, 0, 0);
                    app_say("SNAPSHOT", "STORED");
                }
            } else if (ui.browse && now < ui.browse_until) { /* a PRESET choice: OCT+ loads it, OCT- drops it */
                if (k == B_OCTUP) {
                    undo_mark();
                    if (ui.browse == BR_MACH) {
                        tb_cmd(&eng, C_MACHINE, ui.trk, (uint16_t)ui.browse_v, 0);
                        app_say(tb_machine_desc(ui.browse_v)->label, "LOADED  SEL+HOME UNDO");
                    } else if (ui.browse == BR_RUMBLE) {
                        ui.rpreset = (uint8_t)ui.browse_v;
                        tb_cmd(&eng, C_RUMBLE_PRESET, 0, ui.rpreset, 0);
                        app_say(tb_rumble_preset_name(ui.rpreset), "LOADED  SEL+HOME UNDO");
                    } else {
                        ui.preset = (uint8_t)ui.browse_v;
                        tb_cmd(&eng, C_CURVE_PRESET, eng.ab_now, ui.preset, 1.0f);
                        app_say(tb_curve_preset_name(ui.preset), "LOADED  SEL+HOME UNDO");
                    }
                } else {
                    app_say("PRESET", "KEPT AS IT WAS");
                }
                ui.browse = BR_NONE;
            } else if (ui.held >= 0) { /* a step held: its page stays (the key's release must find it) */
                app_say("STEP HELD", "LET GO FIRST");
            } else if (ui.grid || ui.layer != LY_NONE) { /* GRID: the step page */
                if (k == B_OCTDN && ui.spage)
                    ui.spage--;
                else if (k == B_OCTUP && (ui.spage + 1) * 16 < trk_len())
                    ui.spage++;
            } else { /* KEYS: the octave */
                char t[4] = {0, 0, 0, 0};
                ui.oct = (int8_t)(ui.oct + (k == B_OCTUP ? 1 : -1));
                ui.oct = (int8_t)(ui.oct < -4 ? -4 : (ui.oct > 3 ? 3 : ui.oct));
                t[0] = ui.oct < 0 ? '-' : '+';
                t[1] = (char)('0' + (ui.oct < 0 ? -ui.oct : ui.oct));
                app_say("OCTAVE", t);
            }
            break;
        case B_SAVE: {
            int r;
            if (eng.playing) { /* the flash stops the sound while it writes */
                app_say("SAVE", "STOP FIRST");
                break;
            }
            r = project_save();
            if (r == 0)
                ui.saved_hash = prj_hash();
            app_say("SAVE", r == 0 ? "DONE" : (r == -1 ? "TOO BIG" : "FAILED"));
            break;
        }
        default: break;
        }
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (sel) { /* SEL + SELECT: the tempo */
            ui.sel_used = 1;
            turn_param(G_TEMPO, e, 0);
        } else {
            int t = ((int)ui.trk + (e > 0 ? 1 : TB_NTRK - 1)) % TB_NTRK;
            select_track(t);
        }
        ui.lay_used = 1;
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {
        if (sel)
            ui.sel_used = 1;
        if (ui.held >= 0) { /* a held step: its trig condition (as JUNGLE OS) */
            q_turn(Q_COND, e);
        } else if (ui.layer != LY_NONE) {
            ;
        } else {
            int n = nrows();
            ui.row = (uint8_t)((ui.row + (e > 0 ? 1 : n - 1)) % n);
        }
        ui.lay_used = 1;
        ui.redraw = 1;
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        if (sel)
            ui.sel_used = 1;
        if (ui.held >= 0) { /* a held step: its note */
            q_turn(Q_NOTE, e);
        } else if (ui.layer != LY_NONE) {
            ; /* (the machine is not changed under a layer's screen) */
        } else if (ui.page == PG_SHAPER) { /* a curve preset chosen, not yet loaded */
            if (ui.browse == BR_SHAPE)
                ui.browse_v = (int16_t)((ui.browse_v + SHP_COUNT + (e > 0 ? 1 : -1)) % SHP_COUNT);
            else
                ui.browse_v = ui.preset;
            ui.browse = BR_SHAPE;
            ui.browse_until = plat_ms() + 4000u;
            app_say(tb_curve_preset_name(ui.browse_v), "OCT+ LOAD  OCT- KEEP");
            ui.msg_until = ui.browse_until;
        } else if (ui.page == PG_RUMBLE || ui.page == PG_ROUTE) { /* a Rumble preset chosen, not yet loaded */
            if (ui.browse == BR_RUMBLE)
                ui.browse_v = (int16_t)((ui.browse_v + TB_RPRESETS + (e > 0 ? 1 : -1)) % TB_RPRESETS);
            else
                ui.browse_v = ui.rpreset;
            ui.browse = BR_RUMBLE;
            ui.browse_until = plat_ms() + 4000u;
            app_say(tb_rumble_preset_name(ui.browse_v), "OCT+ LOAD  OCT- KEEP");
            ui.msg_until = ui.browse_until;
        } else if (ui.page == PG_SONG) {
            int k = (eng.pat_pend ? eng.pat_next : eng.prj.cur_pat) + (e > 0 ? 1 : -1);
            white_pat(k < 0 ? TB_NPAT - 1 : k % TB_NPAT, 0);
        } else if (ui.trk == TRK_RUMBLE) {
            app_say("RUMBLE LANE", "NO MACHINE");
        } else { /* a machine chosen, not yet loaded: one stray detent never replaces a sound */
            ui.browse_v = (int16_t)next_machine(ui.browse == BR_MACH ? ui.browse_v : cur_machine(), (int)e, sel);
            ui.browse = BR_MACH;
            ui.browse_until = plat_ms() + 4000u;
            app_say(tb_machine_desc(ui.browse_v)->label, "OCT+ LOAD  OCT- KEEP");
            ui.msg_until = ui.browse_until;
        }
        ui.lay_used = 1;
    }
    for (k = 0; k < 4u; k++)
        if ((e = plat_enc(EN_K1 + (int)k)) != 0) {
            int id = ui.layer == LY_PERF ? PERF_K[k] : (ui.layer == LY_SONG ? SONG_K[k] : ui.layer == LY_MACH ? mach_k((int)k) :
                     ui.layer == LY_MUTE ? MUTE_K[k] : page_id(ui.row, (int)k));
            if (id != NONE)
                turn_param(id, e, sel);
            if (sel)
                ui.sel_used = 1;
            ui.lay_used = 1;
        }
    if (keys != ui.keys || btn != ui.btn) {
        ui.redraw = 1;
        ui.act_t = now;
    }
    if (eng.playing)
        ui.act_t = now;
    /* autosave (as JUNGLE OS / TONIC): stopped, hands off and the tails silent for 3 s, the project changed */
    if (!eng.playing && now - ui.act_t > 3000u && now - ui.acc_t > 3000u && eng.rumble.meter_out < 0.001f && prj_dirty()) {
        if (project_save() == 0) {
            ui.saved_hash = prj_hash();
            app_say("SAVED", "AUTOSAVE");
        }
        ui.act_t = now;
    }
    ui.keys = keys;
    ui.btn = btn;
    lights(btn);
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------- draw --- */
/* TONIC's screen (oled.c): the header with the pattern in a box and the track's name in its colour, the group's pages
 * as tabs, the meters at the left, two rows of four values in boxes over their names (the row the knobs edit framed
 * thick in the accent), the track's 16 steps, the active track and the tempo at the bottom. Held buttons get the
 * whole screen; a turned knob shows its value big. */
#include "oled.c"

static const char *const TAB_NAME[PG_N] = {"HOME", "SEQ", "SOUND", "TRK FX", "RUMBLE", "SPACE", "DLY", "DRV", "FLTR", "SHAPER", "DELAY", "MASTER", "PUNCH", "ACCNT", "LIVE", "GLOBAL"};

static float trk_level(int t)
{
    float lv = t >= 2 ? eng.trk_meter[t] * 2.0f : (t == 0 ? eng.kick.v[eng.kick.cur].amp : eng.rumble.meter_out * 2.0f);
    return lv > 1.0f ? 1.0f : lv;
}
static int has_content(int t);
static int blink(void) { return (plat_ms() / 250u) & 1u; }

/* the header: [A] and a bar in the track's colour with the name; the queued pattern blinks in the box */
static void o_header(const char *name, const char *right0, uint8_t ink)
{
    char p[3] = {(char)('0' + (eng.prj.cur_pat + 1) / 10), (char)('0' + (eng.prj.cur_pat + 1) % 10), 0}, n[24], right[32];
    int x = 118, k, pend = eng.recall_pend;
    /* what is on that silences or waits: FREEZE, SEND CUT, RETURN MUTE, a queued mute or recall */
    right[0] = 0;
    for (k = 0; k < TB_NTRK; k++)
        pend |= eng.rt[k].pend_mute != 0xFF;
    if (tb_param_get(&eng, 0, R_FREEZE) > 0.5f)
        text_cat(right, "FRZ ");
    if (tb_param_get(&eng, 0, R_SENDCUT) > 0.5f)
        text_cat(right, "CUT ");
    if (tb_param_get(&eng, 0, R_MUTE) > 0.5f)
        text_cat(right, "RM ");
    if (pend && blink())
        text_cat(right, "Q ");
    if (right0)
        text_cat(right, right0);
    if (eng.pat_pend && blink()) { /* the queued pattern blinks in the box */
        p[0] = (char)('0' + (eng.pat_next + 1) / 10);
        p[1] = (char)('0' + (eng.pat_next + 1) % 10);
    }
    o_ink = K_FG;
    o_frame(0, 0, 10, 9);
    o_ts(p[0] == '0' ? 4 : 2, 2, p[0] == '0' ? p + 1 : p, 1); /* the pattern 1..16 */
    o_ink = ink;
    o_box(12, 0, 108, 9);
    if (right[0])
        x = 118 - o_ws(right);
    for (k = 0; name[k] && k < 23 && 14 + (k + 1) * 6 - 1 <= x - 3; k++)
        n[k] = name[k];
    n[k] = 0;
    o_tm(14, 1, n, 0, 1);
    if (right[0])
        o_ts(x, 2, right, 0);
    o_ink = K_FG;
}
static void trk_title(char *b, int t)
{
    b[0] = 'T';
    b[1] = (char)('1' + t);
    b[2] = ' ';
    b[3] = 0;
    text_cat(b, trk_label(t));
}

/* the tabs: the group's pages, the one shown inverted in the accent */
static void o_tabs(void)
{
    int g = group_of_page(ui.page), i, x = 0;
    for (i = 0; i < GROUP[g].n; i++) {
        const char *t = TAB_NAME[GROUP[g].pg[i]];
        int w = o_ws(t) + 4;
        if (GROUP[g].pg[i] == ui.page) {
            o_ink = K_ACC;
            o_box(x, 10, w, 7);
            o_ts(x + 2, 11, t, 0);
        } else {
            o_ink = K_DIM;
            o_ts(x + 2, 11, t, 1);
        }
        x += w + 2;
    }
    o_ink = K_FG;
}

/* the meters: eight tracks in their colours, the master by segment; the selected track marked under its bar */
static int meter_h(float lvl, int h)
{
    int v = (int)(lvl * (float)h + 0.5f);
    return v < 0 ? 0 : (v > h ? h : v);
}
static void o_meters(int y0, int h)
{
    int t, mh;
    float m = eng.rumble.meter_out;
    for (t = 0; t < TB_NTRK; t++) {
        int x = t * 2, lh = meter_h(trk_level(t), h);
        o_ink = K_TRK(t);
        if (eng.prj.mute[t])
            o_px(x, y0 + h - 1, 1);
        else {
            if (lh)
                o_rect(x, y0 + h - lh, 1, lh, 1);
            o_px(x, y0, 1);
        }
        if (t == ui.trk)
            o_rect(x, y0 + h + 1, 1, 3, 1);
    }
    for (t = 2; t < TB_NTRK; t++)
        if (eng.trk_meter[t] > m)
            m = eng.trk_meter[t];
    mh = meter_h(m * 2.0f, h);
    for (t = 0; t < mh; t++) {
        o_ink = t >= h * 9 / 10 ? K_MHI : (t >= h * 7 / 10 ? K_MMID : K_MLO);
        o_rect(17, y0 + h - 1 - t, 2, 1, 1);
    }
    o_ink = K_DIM;
    o_vline(16, y0, h, 1);
    o_ink = K_FG;
}

/* a value in its box, its name under it (the row the knobs edit: framed thick in the accent; a lock in the accent) */
static void o_slot(int id, int x, int y, int w, int active)
{
    char v[24], n[12];
    int locked, i;
    float k;
    if (id == NONE || (id >= TP_M0 && id <= TP_M7 && tb_machine_desc(cur_machine())->p[id - TP_M0].label[0] == '-')) {
        o_ink = K_DIM;                               /* an empty slot: a dotted box */
        for (i = 0; i < w - 2; i += 2) { o_px(x + i, y + 3, 1); o_px(x + i, y + 16, 1); }
        for (i = 0; i < 13; i += 2) { o_px(x, y + 3 + i, 1); o_px(x + w - 3, y + 3 + i, 1); }
        o_ink = K_FG;
        return;
    }
    k = id_show(id, v, &locked);
    text_n(n, param_label(id), 11);
    o_fitw(n, w - 3);
    o_ink = active ? K_FG : K_DIM;
    o_ts_c(x - 1, w, y + 20, n, 1);
    o_ink = active ? K_ACC : K_DIM;
    if (active)
        o_thick(x, y + 2, w - 2, 11);
    else
        o_frame(x, y + 2, w - 2, 11);
    o_fitv(v, w - 5);
    o_ink = locked ? K_ACC : K_FG;
    o_ts_px(2 * x + (2 * (w - 2) - (2 * o_ws(v) - 1)) / 2, y + 5, v, 1);
    o_ink = active ? K_ACC : K_FG;
    {
        const tb_param_desc_t *d = id < Q_LEN ? tb_param_desc(id) : 0;
        if (id >= Q_LEN || (d && (d->kind == PK_CONT || d->kind == PK_INT))) {
            int f = (int)(k * (float)(w - 2));
            for (i = 0; i < w - 2; i++)
                if (i <= f || !(i & 1))
                    o_px(x + i, y + 15, 1);
        }
    }
    o_ink = K_FG;
}

/* the shaper's curve (the one playing; SLICE's while held) and the gain now */
static void o_curve(int x, int y, int w, int h)
{
    const tb_curve_t *c = eng.pi_on[PI_SLICE] ? &eng.slice_curve : &eng.prj.curve[eng.ab_now];
    int i;
    float py = 0.0f;
    o_ink = K_DIM;
    o_frame(x, y, w, h);
    o_ink = K_ACC;
    for (i = 0; i <= 2 * (w - 4); i++) {
        float fx = (float)i / (float)(2 * (w - 4)), yy = (float)(y + h - 2) - tb_curve_eval(c, fx) * (float)(h - 4);
        if (i)
            o_fline((float)(x + 2) + (float)(i - 1) * 0.5f, py, (float)(x + 2) + (float)i * 0.5f, yy);
        py = yy;
    }
    o_ink = K_FG;
    o_dot((float)(x + w - 3), (float)(y + h - 2) - eng.shaper.g_lo * (float)(h - 4));
    o_ts(x + 2, y + 1, eng.ab_now ? "B" : "A", 1);
    o_ink = K_FG;
}

static void o_page(void)
{
    char name[24], right[8] = "";
    int r0, j, x0 = 21, pitch = 24, n = nrows();
    if (n > 1) {
        right[0] = (char)('1' + ui.row);
        right[1] = '/';
        right[2] = (char)('0' + n);
        right[3] = 0;
    }
    if (ui.page == PG_SONG || ui.page == PG_GLOBAL || ui.page == PG_FX || ui.page == PG_MASTER || ui.page == PG_PUNCH || ui.page == PG_ACCENT ||
        (ui.page >= PG_RUMBLE && ui.page <= PG_SHAPER)) {
        text_n(name, PAGE_NAME[ui.page], 23);    /* the project's pages: no track in the header */
        o_header(name, right, ui.page >= PG_RUMBLE && ui.page <= PG_SHAPER ? K_TRK(TRK_RUMBLE) : K_ACC);
    } else {
        trk_title(name, ui.trk);
        o_header(name, right, K_TRK(ui.trk));
    }
    o_tabs();
    o_meters(19, 42);
    r0 = ui.row > 0 && ui.row >= n - 1 ? ui.row - 1 : ui.row;   /* the row the knobs edit and the one after it */
    if (n < 2)
        r0 = 0;
    if (ui.page == PG_SHAPER) {
        for (j = 0; j < 4; j++)
            o_slot(page_id(ui.row, j), x0 + j * pitch, 18, pitch, 1);
        o_curve(x0, 45, 4 * pitch - 2, 22);
        return;
    }
    for (j = 0; j < 2 && r0 + j < n; j++) {
        int k;
        for (k = 0; k < 4; k++)
            o_slot(page_id(r0 + j, k), x0 + k * pitch, 18 + j * 26, pitch, r0 + j == ui.row);
    }
    if (n == 1 && ui.page == PG_SEQ) {
        o_ink = K_DIM;
        o_ts(x0, 47, ui.grid ? "HOLD A STEP: K1-K4" : "REC: GRID, HOLD A STEP", 1);
        o_ts(x0, 53, "NOTE MICRO RATCH GATE", 1);
        o_ts(x0, 59, "SEQ AGAIN: ACC SLIDE COND", 1);
        o_ink = K_FG;
    }
}

/* the keys' part: the track's 16 steps, the step pages, the mode; the held step; the bottom line */
static void o_steps(int y)
{
    int s, t = ui.trk, play = tb_track_pos(&eng, t), len = trk_len();
    for (s = 0; s < 16; s++) {
        int st = ui.spage * 16 + s, x = 1 + s * 7 + (s / 4), on;
        const tb_step_t *g = &cur_trk()->st[st];
        int lk;
        if (st >= len)
            continue;
        lk = step_nlocks(t, st) > 0;
        on = eng.playing && play == st;
        if (g->flags & SF_TRIG) {
            if (g->flags & SF_ACCENT)
                o_rect(x, y - 1, 6, 7, 1);
            else
                o_rect(x, y, 6, 6, 1);
            if (on) o_rect(x + 2, y + 2, 2, 2, 0);
        } else if (lk) {
            o_frame(x, y, 6, 6);
            o_rect(x + 2, y + 2, 2, 2, 1);
            if (on) o_rect(x + 1, y + 1, 4, 4, 1);
        } else {
            if (on) o_rect(x, y, 6, 6, 1);
            else o_rect(x + 2, y + 2, 2, 2, 1);
        }
        if (lk)
            o_px(x + 1, y - 3, 1);
        if (g->cond != CND_ALWAYS)
            o_px(x + 3, y - 3, 1);
        if (g->flags & SF_SLIDE)
            o_hline(x + 4, y - 3, 2, 0);
        if (st == ui.held)
            o_hline(x, y + 7, 6, 0);
    }
}
/* the keys' mode: LIVE REC, GRID or KEYS with the octave; a loop or a fill over it */
static void mode_text(char *b)
{
    b[0] = 0;
    if (ui.liverec)
        text_cat(b, "LIVE REC");
    else if (ui.grid)
        text_cat(b, "GRID");
    else {
        text_cat(b, "KEYS ");
        b[5] = ui.oct < 0 ? '-' : '+';
        b[6] = (char)('0' + (ui.oct < 0 ? -ui.oct : ui.oct));
        b[7] = 0;
    }
    if (eng.rt[ui.trk].loop_len)
        text_cat(b, " LOOP");
    else if (eng.fill)
        text_cat(b, " FILL");
}
static void o_bottom(void)
{
    char b[16];
    int x, k;
    b[0] = 'T';
    b[1] = (char)('1' + ui.trk);
    b[2] = 0;
    o_ink = K_TRK(ui.trk);
    o_box(1, 111, 13, 9);
    o_ts(4, 113, b, 0);
    if (eng.prj.mute[ui.trk])
        o_line(2, 118, 12, 112);
    o_ink = K_FG;
    {
        int bpm10 = (int)(eng.prj.g[G_TEMPO - TB_G0] * 10.0f + 0.5f);
        int_text(bpm10 / 10, b);
        text_cat(b, ".");
        b[tx_len(b) + 1] = 0;
        b[tx_len(b)] = (char)('0' + bpm10 % 10);
    }
    o_tm(119 - o_wm(b, 1), 112, b, 1, 1);
    x = 119 - o_wm(b, 1) - 9;
    if (eng.playing) {
        int i;
        for (i = 0; i < 4; i++)
            o_vline(x + i, 113 + i, 7 - 2 * i, 0);
    } else
        o_rect(x, 113, 5, 5, 1);
    if (eng.playing) {                               /* bar.beat.step */
        uint32_t st = eng.cur_step;
        int_text((int32_t)((st / 16u) % 999u + 1u), b);
        k = tx_len(b);
        b[k] = '.';
        b[k + 1] = (char)('1' + (st / 4u) % 4u);
        b[k + 2] = '.';
        b[k + 3] = (char)('1' + st % 4u);
        b[k + 4] = 0;
        o_ink = K_DIM;
        o_ts(17, 113, b, 1);
        o_ink = K_FG;
    }
}
static void o_keys(void)
{
    char b[24];
    int t;
    char mode[16];
    mode_text(mode);
    o_ink = K_DIM;
    o_hline(0, 71, OW, 1);
    o_ink = K_TRK(ui.trk);
    o_steps(76);
    o_ink = K_FG;
    for (t = 0; t < 4 && trk_len() > 16; t++)
        if (t * 16 < trk_len()) {
            if (t == ui.spage) o_rect(1 + t * 6, 85, 4, 5, 1);
            else o_frame(1 + t * 6, 85, 4, 5);
        }
    o_ts(120 - o_ws(mode) - 1, 85, mode, 1);
    if (ui.held >= 0) {
        const tb_step_t *g = &cur_trk()->st[ui.held];
        int m = cur_machine(), kind = tb_machine_desc(m)->kind;
        b[0] = 0;
        text_cat(b, "STEP ");
        int_text(ui.held + 1, b + 5);
        o_ts(1, 96, b, 1);
        if (kind == MK_BASS || kind == MK_SYNTH || m == M_HATS) {
            note_text(g->note, b);
            o_tm(34, 95, b, 1, 1);
        }
        o_ink = K_ACC;
        o_ts(70, 96, ui.page == PG_SEQ ? "THE STEP" : "LOCKS", 1);
        o_ink = K_FG;
    } else {
        o_ink = K_DIM;
        o_ts(1, 96, ui.grid ? "GRID: WHITE STEP BLACK TRK" : "REC: GRID  REC+PLAY: LIVE REC", 1);
        o_ink = K_FG;
    }
    o_bottom();
}

/* HOME: every track as a row: its number in its colour, the machine, the level, its 16 steps with the playhead */
static void o_home(void)
{
    char b[24];
    int t;
    o_header("TECHNOBOX", "HOME", K_TRK(ui.trk));
    o_ink = K_DIM;
    o_ts(3, 12, "T", 1);
    o_ts(13, 12, "MACHINE", 1);
    o_ts(50, 12, "LVL", 1);
    o_ts(67, 12, "STEPS", 1);
    o_ink = K_FG;
    for (t = 0; t < TB_NTRK; t++) {
        const tb_track_t *tr = trk_of(t);
        int y = 21 + t * 9, mu = eng.prj.mute[t], len = len_of(t), w, pos = tb_track_pos(&eng, t), s, k;
        float lvl = tr->p[TP_LEVEL];
        b[0] = 'T';
        b[1] = (char)('1' + t);
        b[2] = 0;
        o_ink = K_TRK(t);
        if (t == ui.trk) {
            o_rect(0, y - 1, 11, 7, 1);
            o_ts(2, y, b, 0);
        } else
            o_ts(2, y, b, 1);
        o_ink = mu ? K_DIM : (t == ui.trk ? K_FG : K_FG);
        text_n(b, has_content(t) ? trk_label(t) : "-", 8);
        o_ts(13, y, b, 1);
        if (mu) {
            o_ink = K_DIM;
            o_hline(13, y + 2, o_ws(b) / 1 + 1, 0);
        }
        o_ink = mu ? K_DIM : K_TRK(t);
        o_frame(48, y, 16, 5);
        k = (int)(lvl * 14.0f + 0.5f);
        if (k > 14) k = 14;
        if (k > 0) o_rect(49, y + 1, k, 3, 1);
        w = eng.playing ? pos / 16 : (t == ui.trk ? ui.spage : 0);
        for (s = 0; s < 16; s++) {
            int st = w * 16 + s, x = 67 + s * 3 + s / 4;
            const tb_step_t *g;
            if (st >= len)
                break;
            g = &tr->st[st];
            o_ink = mu ? K_DIM : K_TRK(t);
            if (g->flags & SF_TRIG) {
                if (g->flags & SF_ACCENT) o_rect(x, y, 2, 5, 1);
                else o_rect(x, y + 1, 2, 4, 1);
            } else {
                o_ink = K_DIM;
                o_px(x, y + 2, 1);
            }
            if (eng.playing && st == pos) {
                o_ink = K_FG;
                o_hline(x, y + 6, 2, 0);
            }
        }
        if (eng.rt[t].loop_len) {
            o_ink = K_ACC;
            o_vline(66, y, 5, 0);
        }
    }
    o_ink = K_DIM;
    o_hline(0, 95, OW, 1);
    o_ts(1, 99, ui.trk == TRK_RUMBLE ? "K1-K4: R SND LEVEL TONE DECAY" : "K1-K4: LEVEL PAN SEND FLTR", 1);
    o_ink = ui.liverec ? K_MHI : K_FG;
    mode_text(b);
    o_ts(120 - o_ws(b) - 1, 104, b, 1);
    o_ink = K_FG;
    o_bottom();
}

/* the held buttons' screens: what the keys do, drawn as the keys lie */
static void o_kbox(int x, int y, int w, const char *t, int on, int dim)
{
    if (dim)
        o_ink = K_DIM;
    if (on) {
        o_box(x, y, w, 9);
        o_ts_c(x, w, y + 2, t, 0);
    } else {
        o_frame(x, y, w, 9);
        o_ts_c(x, w, y + 2, t, 1);
    }
    o_ink = K_FG;
}
static void o_info(int y, const char *name, int id)
{
    char t[24];
    o_ink = K_DIM;
    o_ts(0, y, name, 1);
    o_ink = K_FG;
    if (id < 0) /* the punch targets: on the PUNCH page (FX, 3rd page) */
        text_n(t, "FX PAGE: PUNCH", 23);
    else
        tb_param_text(id, tb_param_get(&eng, 0, id), t, 0);
    o_ts(40, y, t, 1);
}
static void o_perf(void)                             /* FX held */
{
    static const char *const FN[11] = {"CUT", "SLICE", "THROW", "BAND", "REPEAT", "FREEZE", "FILL", "MACRO", "LOOP 2", "LOOP 4", "LOOP 8"};
    int i;
    o_header("PERFORM", ui.latch ? "LATCHED" : "HELD", K_ACC);
    o_ink = K_DIM;
    o_ts(0, 12, "WHITE KEYS HELD   BLACK: TRACK", 1);
    for (i = 0; i < 11; i++) {
        int on;
        if (i < PI_N)
            on = eng.pi_on[i] || ((eng.pi_pend_on[i] || eng.pi_pend_off[i]) && blink());
        else if (i == 6)
            on = eng.fill != 0;
        else if (i == 7)
            on = eng.macro > 0.01f;
        else
            on = eng.rt[ui.trk].loop_len == (2u << (i - 8));
        o_ink = i < PI_N ? K_ACC : (i < 8 ? K_FG : K_TRK(ui.trk));
        o_kbox((i % 4) * 30, 21 + (i / 4) * 11, 29, FN[i], on, 0);
    }
    o_info(57, "K1 M FLTR", MS_FLT); /* the knobs a live hand wants: the master's DJ filter, the Rumble, THROW */
    o_info(64, "K2 R SND", TP_SEND);   /* (track 0: the kick's send) */
    o_info(71, "K3 TONE", R_LP);
    o_info(78, "K4 THROW", PI_THROW_AMT);
    o_info(85, "TARGETS", -1);
    o_ink = K_DIM;
    o_ts(0, 95, ui.latch ? "FX AGAIN: OFF" : "LET GO OF FX: ALL OFF", 1);
    o_ink = K_FG;
    o_bottom();
}
/* EDIT held: the machines on the keys, the one playing filled; their names short enough for a key's box */
static const char *const MSHORT[M_COUNT] = {
    [M_NONE] = "---", [M_K909] = "909", [M_KWARE] = "WAREHS", [M_KHAMMER] = "HAMMER", [M_KTAIL] = "TAIL",
    [M_RIM] = "RIM", [M_SCRAPE] = "SCRAPE", [M_SKIN] = "SKIN", [M_WIRE] = "WIRE", [M_BURST] = "BURST", [M_HATS] = "HATS",
    [M_RIDE] = "RIDE", [M_SNARE] = "SNARE", [M_METAL] = "METAL", [M_IMPULSE] = "IMPULS", [M_RESPAIR] = "PAIR",
    [M_FILTVOICE] = "VOICE", [M_FBSTAB] = "FBSTAB", [M_PULSE] = "PULSE", [M_FMBASS] = "FMBASS", [M_RESBASS] = "RESBAS",
    [M_CHORD] = "CHORD", [M_FMHOOK] = "FMHOOK", [M_SYNC] = "SYNC", [M_DRONE] = "DRONE", [M_MODAL] = "MODAL",
    [M_COWBELL] = "COWBEL"};
/* a group of machine keys: n boxes, the first nw on white w0.., the rest on black b0.. (the synth group's 7th: none) */
static void o_mach_group(int y, const char *cap, int w0, int nw, int b0, int n)
{
    int i;
    o_ink = K_DIM;
    o_ts(0, y, cap, 1);
    for (i = 0; i < n; i++) {
        int m = (nw == 0 && i == 6) ? M_NONE : mach_of_key(i < nw ? w0 + i : -1, i >= nw ? b0 + i - nw : -1);
        char t[24];
        if (m < 0)
            continue;
        text_n(t, MSHORT[m] ? MSHORT[m] : tb_machine_desc(m)->label, 23);
        o_fitw(t, 26);
        o_ink = K_TRK(ui.trk);
        o_kbox((i % 4) * 30, y + 7 + (i / 4) * 11, 29, t, m == cur_machine(), 0);
    }
}
static void o_mach(void)
{
    o_header("MACHINE", trk_label(ui.trk), K_TRK(ui.trk));
    if (ui.trk == TRK_RUMBLE) {
        o_ink = K_DIM;
        o_ts(0, 20, "THE RUMBLE LANE HAS NO MACHINE:", 1);
        o_ts(0, 28, "ITS TRIGS PLAY GHOST HITS", 1);
    } else if (ui.trk == TRK_KICK) {
        o_mach_group(12, "WHITE 1-4: KICKS", 0, 4, -1, 4);
    } else {
        o_mach_group(11, "W 1-9, B 7-8: PERCUSSION", 0, 9, 6, 11);
        o_mach_group(51, "WHITE 10-14: BASS", 9, 5, -1, 5);
        o_mach_group(80, "BLACK 1-6: SYNTH  11: EMPTY", -1, 0, 0, 7);
    }
    o_ink = K_FG;
    o_bottom();
}
static void o_song(void)                             /* ARP held: the PATTERN layer */
{
    char t[24], n[4];
    int i;
    tb_param_text(PAT_Q, tb_param_get(&eng, 0, PAT_Q), t, 0);
    o_header("PATTERN", t, K_ACC);
    for (i = 0; i < TB_NPAT; i++) { /* 16 boxes: the keys white 1..16 */
        int x = (i % 8) * 15, y = 11 + (i / 8) * 16, cur = i == eng.prj.cur_pat;
        int q = eng.pat_pend && i == eng.pat_next, full = cur || (q && blink());
        o_ink = full || (ui.pat_used >> i & 1u) ? K_FG : K_DIM;
        if (full)
            o_box(x, y, 14, 14);
        else
            o_frame(x, y, 14, 14);
        n[0] = (char)('0' + (i + 1) / 10);
        n[1] = (char)('0' + (i + 1) % 10);
        n[2] = 0;
        o_ts(x + 3, y + 2, n[0] == '0' ? n + 1 : n, !full);
        if ((ui.pat_used >> i & 1u) && !full)
            o_box(x + 5, y + 10, 4, 2);
    }
    for (i = 0; i < TB_NTRK; i++) { /* the tracks: black 1..8 mute them */
        int x = i * 15, y = 46, mu = eng.prj.mute[i];
        int pend = eng.rt[i].pend_mute != 0xFF && eng.rt[i].pend_mute != mu, full = !mu && !(pend && blink());
        o_ink = K_TRK(i);
        if (full)
            o_box(x, y, 14, 12);
        else
            o_frame(x, y, 14, 12);
        n[0] = 'T';
        n[1] = (char)('1' + i);
        n[2] = 0;
        o_ts(x + 2, y + 2, i == TRK_RUMBLE ? "RM" : (i == 0 ? "KK" : n), !full);
    }
    o_ink = K_FG;
    o_kbox(0, 61, 59, "SNAP SEL+OCT+", eng.snap->valid, 0);
    o_kbox(60, 61, 59, "RECALL OCT-", eng.recall_pend && blink(), !eng.snap->valid);
    o_ink = K_DIM;
    o_info(74, "K1 MORPH", G_MORPH);
    o_info(81, "K2 PAT Q", PAT_Q);
    o_info(88, "K3 MUTE Q", MUTE_Q);
    o_ts(0, 95, "W1-16 PATTERN  SEL+W COPY TO", 1);
    o_ts(0, 101, "B1-8 MUTE SEL+B SOLO REC CLEAR", 1);
    o_ink = K_FG;
    o_bottom();
}
static void o_mute(void)                             /* GLO held: the MUTE layer */
{
    char t[24], n[10];
    int i;
    tb_param_text(MUTE_Q, tb_param_get(&eng, 0, MUTE_Q), t, 0);
    o_header("MUTE", t, K_ACC);
    for (i = 0; i < TB_NTRK; i++) { /* two rows of four big boxes: the tracks */
        int x = (i % 4) * 30, y = 12 + (i / 4) * 26, mu = eng.prj.mute[i];
        int pend = eng.rt[i].pend_mute != 0xFF && eng.rt[i].pend_mute != mu, full = !mu && !(pend && blink());
        if (pend && mu && blink())
            full = 1;
        o_ink = has_content(i) ? K_TRK(i) : K_DIM;
        if (full)
            o_box(x, y, 29, 24);
        else
            o_frame(x, y, 29, 24);
        n[0] = (char)('1' + i);
        n[1] = 0;
        o_tm(x + 2, y + 2, n, !full, 1);
        text_n(n, has_content(i) ? trk_label(i) : "-", 6);
        o_ts(x + 2, y + 16, n, !full);
    }
    for (i = 0; i < TB_NSCENE; i++) { /* the scenes on white 9..12: filled stored, blinking queued */
        char sc[6] = {'S', 'C', 'N', ' ', (char)('1' + i), 0};
        o_ink = K_FG;
        o_kbox(i * 30, 64, 29, sc, eng.scene_pend == i + 1 ? blink() : eng.prj.scene[i].valid, !eng.prj.scene[i].valid);
    }
    o_ink = K_DIM;
    o_info(76, "K1 MUTE Q", MUTE_Q);
    o_info(83, "K2 MORPH", G_MORPH);
    o_info(90, "K3 MORPH>", G_MORPH_TO);
    o_info(97, "K4 RECALL", SN_Q);
    o_ts(0, 104, "1-8 MUTE 9-12 SCENE SEL STORES", 1);
    o_ink = K_FG;
    o_bottom();
}
static void o_sel(void)                              /* SEL held: its combinations */
{
    o_header("SEL", "", K_DIM);
    o_ink = K_FG;
    o_ts(0, 14, "+ WHITE      ACCENT", 1);
    o_ts(0, 22, "+ PLAY       PANIC", 1);
    o_ts(0, 30, "+ FX         PERFORM LATCH", 1);
    o_ts(0, 38, "+ LFO        SHAPE A / B", 1);
    o_ts(0, 46, "+ SELECT     TEMPO", 1);
    o_ts(0, 54, "+ K1-K4      FINE", 1);
    o_ts(0, 62, "+ PAGE BTN   PAGE BEFORE", 1);
    o_ts(0, 70, "+ HOME       UNDO / REDO", 1);
    o_ts(0, 78, "+ REC        RANDOM SOUND (SAFE)", 1);
    o_ink = K_DIM;
    o_ts(0, 86, "+ ALGO/PRESET (STEP) COND/NOTE", 1);
    o_ts(0, 95, "ALONE: THE NEXT ROW / PAGE", 1);
    o_ink = K_FG;
    o_bottom();
}

/* a message in a box over the page; a turned knob: its name and value big at the bottom */
static void o_msg(void)
{
    int w = o_wm(ui.msg[0], 1), w2 = o_ws(ui.msg[1]), bw = (w > w2 ? w : w2) + 12;
    if (bw < 60) bw = 60;
    if (bw > OW) bw = OW;
    o_ink = K_FG;
    o_rect((OW - bw) / 2 - 1, 21, bw + 2, 24, 0);
    o_frame((OW - bw) / 2, 22, bw, 22);
    o_frame((OW - bw) / 2 + 1, 23, bw - 2, 20);
    o_tm((OW - w) / 2, 26, ui.msg[0], 1, 1);
    o_ink = K_ACC;
    o_ts((OW - w2) / 2, 36, ui.msg[1], 1);
    o_ink = K_FG;
}
static void o_popup(void)
{
    char v[24];
    text_n(v, ui.msg[1], 23);
    o_ink = K_FG;
    if (ui.pop_help && ui.pop_help[0]) { /* what it does: two lines above, wrapped at a space (28 characters a line) */
        const char *h = ui.pop_help;
        char ln[30];
        int y = 61, n, cut;
        o_rect(0, 58, OW, 15, 0);
        o_frame(0, 58, OW, 15);
        while (*h && y <= 67) {
            for (n = 0; h[n] && n < 28; n++)
                ;
            cut = n;
            if (h[n])
                while (cut > 0 && h[cut] != ' ')
                    cut--;
            if (cut == 0)
                cut = n;
            text_n(ln, h, cut);
            o_ts(4, y, ln, 1);
            h += cut;
            while (*h == ' ')
                h++;
            y += 6;
        }
    }
    o_rect(0, 72, OW, 33, 0);
    o_frame(0, 72, OW, 33);
    o_ts(4, 75, ui.msg[0], 1);
    if (ui.held >= 0 && (ui.pop_lock || ui.page == PG_SEQ)) {
        o_ink = K_ACC;
        o_ts(120 - o_ws("LOCK") - 4, 99, ui.page == PG_SEQ ? "STEP" : "LOCK", 1);
    }
    o_ink = K_ACC;
    while (o_wm(v, 2) > OW - 8 && v[0])
        v[tx_len(v) - 1] = 0;
    o_tm((OW - o_wm(v, 2)) / 2, 84, v, 1, 2);
    o_ink = K_FG;
}

static void draw(void)
{
    uint32_t now = plat_ms();
    o_clear();
    if (ui.layer == LY_SONG) { /* which patterns hold something (the layer's screen and keys) */
        int k;
        ui.pat_used = 0;
        for (k = 0; k < TB_NPAT; k++)
            if (tb_pattern_used(&eng.prj, k))
                ui.pat_used |= (uint16_t)(1u << k);
    }
    if (ui.layer == LY_MACH)
        o_mach();
    else if (ui.layer == LY_PERF)
        o_perf();
    else if (ui.layer == LY_SONG)
        o_song();
    else if (ui.layer == LY_MUTE)
        o_mute();
    else if ((ui.btn >> B_SEL & 1u) && !ui.sel_used)
        o_sel();
    else if (ui.page == PG_HOME)
        o_home();
    else {
        o_page();
        o_keys();
    }
    if (now < ui.msg_until) {
        if (ui.msg_pop)
            o_popup();
        else
            o_msg();
    }
    o_send();
}

void app_ui_init(void)
{
    int k;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    for (k = 0; k < NKEYS; k++)
        ui.key_trk[k] = 0xFF;
    ui.held = -1;
    ui.page = PG_HOME;
    ui.redraw = 1;
    ob_valid = 0;
}

void app_frame(void)
{
    static uint32_t last_draw, last_step = 0xFFFFFFFFu;
    uint32_t now = plat_ms();
    input();
    ann_tick(now);
    if (eng.cur_step != last_step || (ui.msg_until && now >= ui.msg_until)) {
        last_step = eng.cur_step;
        if (now >= ui.msg_until)
            ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (now - last_draw > 100u)
        ui.redraw = 1; /* meters, the shaper's gain, blinking; only the bands that changed go out */
    if (ui.redraw) {
        ui.redraw = 0;
        last_draw = now;
        draw();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "playing"))
        *got = eng.playing;
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "trkfx_flt_milli"))
        *got = (int)(tb_param_get(&eng, ui.trk, TP_FLT) * 1000.0f);
    else if (!strcmp(what, "steps_on")) { /* the selected track's trigs */
        int i, n = 0;
        for (i = 0; i < TB_NSTEP; i++)
            n += (cur_trk()->st[i].flags & SF_TRIG) != 0;
        *got = n;
    } else if (!strncmp(what, "pat_trigs", 9)) { /* pat_trigsN: pattern N's trigs (1..16), all tracks */
        int t, i, n = 0, k = (atoi(what + 9) - 1) & 15;
        for (t = 0; t < TB_NTRK; t++)
            for (i = 0; i < TB_NSTEP; i++)
                n += (eng.prj.pat[k].trk[t].st[i].flags & SF_TRIG) != 0;
        *got = n;
    } else if (!strncmp(what, "cond", 4)) {
        const tb_step_t *st = &cur_trk()->st[atoi(what + 4) & 63];
        *got = cond_index(st);
    } else if (!strcmp(what, "rec_n"))
        *got = ui.rec_n;
    else if (!strcmp(what, "grid"))
        *got = ui.grid;
    else if (!strcmp(what, "liverec"))
        *got = ui.liverec;
    else if (!strcmp(what, "live_note"))
        *got = eng.rt[ui.trk].live_note;
    else if (!strcmp(what, "ghost"))
        *got = eng.kick.v[2].on || eng.kick.v[3].on;
    else if (!strcmp(what, "kick_send_milli"))
        *got = (int)(tb_param_get(&eng, TRK_KICK, TP_SEND) * 1000.0f + 0.5f);
    else if (!strcmp(what, "rumble_muted"))
        *got = eng.prj.mute[TRK_RUMBLE];
    else if (!strcmp(what, "row"))
        *got = ui.row;
    else if (!strcmp(what, "layer"))
        *got = ui.layer;
    else if (!strcmp(what, "perf"))
        *got = ui.layer == LY_PERF;
    else if (!strcmp(what, "track"))
        *got = ui.trk;
    else if (!strcmp(what, "machine"))
        *got = cur_machine();
    else if (!strcmp(what, "len"))
        *got = trk_len();
    else if (!strcmp(what, "fill"))
        *got = eng.fill;
    else if (!strncmp(what, "trig", 4)) /* trigN: the selected track's step N */
        *got = (cur_trk()->st[atoi(what + 4) & 63].flags & SF_TRIG) != 0;
    else if (!strncmp(what, "accent", 6))
        *got = (cur_trk()->st[atoi(what + 6) & 63].flags & SF_ACCENT) != 0;
    else if (!strncmp(what, "ratchet", 7))
        *got = cur_trk()->st[atoi(what + 7) & 63].ratchet;
    else if (!strncmp(what, "note", 4))
        *got = cur_trk()->st[atoi(what + 4) & 63].note;
    else if (!strncmp(what, "locks", 5)) { /* locksN: how many locks on step N */
        *got = step_nlocks(ui.trk, atoi(what + 5) & 63);
    } else if (!strncmp(what, "punch", 5)) /* punchN: punch-in N active */
        *got = eng.pi_on[atoi(what + 5) % PI_N];
    else if (!strcmp(what, "morph_milli"))
        *got = (int)(tb_param_get(&eng, 0, G_MORPH) * 1000.0f + 0.5f);
    else if (!strcmp(what, "m1_milli_same")) { /* the track's M1 against the value seen the first time asked */
        static float ref = -1.0f;
        float v = cur_trk()->p[TP_M1];
        if (ref < 0.0f)
            ref = v;
        *got = v == ref;
    } else if (!strncmp(what, "mute", 4))
        *got = eng.prj.mute[atoi(what + 4) % TB_NTRK];
    else if (!strcmp(what, "snap"))
        *got = eng.snap->valid;
    else if (!strncmp(what, "scene", 5)) /* sceneN: scene N (1..4) stored */
        *got = eng.prj.scene[(atoi(what + 5) - 1) & 3].valid;
    else if (!strcmp(what, "rlp"))
        *got = (int)(tb_param_get(&eng, 0, R_LP) + 0.5f);
    else if (!strcmp(what, "rhall"))
        *got = (int)(tb_param_get(&eng, 0, R_HALL) + 0.5f);
    else if (!strcmp(what, "pattern"))
        *got = eng.prj.cur_pat;
    else if (!strcmp(what, "loop"))
        *got = eng.rt[ui.trk].loop_len;
    else if (!strcmp(what, "sendcut"))
        *got = tb_param_get(&eng, 0, R_SENDCUT) > 0.5f;
    else if (!strcmp(what, "freeze"))
        *got = tb_param_get(&eng, 0, R_FREEZE) > 0.5f;
    else if (!strcmp(what, "ab"))
        *got = eng.ab_now;
    else if (!strcmp(what, "nan"))
        *got = (int)eng.nan_count;
    else if (!strcmp(what, "rumble_out_milli"))
        *got = (int)(eng.rumble.meter_out * 1000.0f);
    else if (!strncmp(what, "trkmeter", 8))
        *got = (int)(eng.trk_meter[atoi(what + 8) % TB_NTRK] * 1000.0f);
    else
        return 0;
    return 1;
}
#endif
