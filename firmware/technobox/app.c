/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* TECHNOBOX on the FM-1: the panel, the screen and the store around the shared engine (core/, compiled in
 * dsp_o2.c). Part of fm1-base's unity build: gfx.c and announce.c are in scope.
 *
 * The control map: one page is K1..K4 and the four boxes on the screen, nothing hidden (as the OP-Z's dials,
 * Elektron's one page a key); a page button's pages are its tabs: a tap its first, again the next (SEL + it: the one
 * before), ALGO turns through them; a hold is a layer while held, letting go is always safe (as JUNGLE OS, TONIC).
 * The buttons as the panel names them. docs/manual.md has the whole map.
 *   keys     KEYS (the start): all 27 keys play the selected track (F3..G5, OCT-/+ the octave; SEL + key: accent);
 *              on RUMBLE they play ghost hits into the Rumble only (two octaves down: the middle C is the kick's pitch)
 *            GRID (REC tap): white 1..16 the steps (OCT-/+ 17..64): tap on/off; hold + K1..K4 a lock, + PRESET the
 *              note, + ALGO the trig condition, + REC clears its locks (none: the step), + SEQ the step's rows;
 *              SEL + white: accent; black 1..8 the track, 9 SEND CUT, 10 RETURN MUTE, 11 FREEZE
 *            LIVE REC (REC held + PLAY): as KEYS, the notes written into the nearest sixteenth; REC or stop ends it
 *   encoders SELECT the track, ALGO the button's pages, PRESET the machine (SHAPER: the curve, RUMBLE / SPACE: the Rumble
 *              preset, LIVE: the pattern), K1..K4 the row
 *   tap      HOME mix · SEQ track, euclid (a step held: its pages) · EDIT sound · ENV filter, amp · LFO the track's
 *            LFO, shaper · FX Rumble, space, machine, delay, master · ARP live · GLO global, punch, accent · SAVE
 *            (playing: at the stop) · PLAY start/stop
 *   hold     FX (300 ms, or at once with a key or a knob) PERFORM: white 1..6 CUT SLICE THROW BAND REPEAT FREEZE,
 *              7 fill, 8 macro, 9..11 loop 2/4/8; K1..K4 master filter, R SND, TONE, THROW; SEL + FX latches it
 *            EDIT (300 ms or with a key) MACHINE: each machine on a key (white 1..9 and black 7..8 percussion,
 *              white 10..14 bass, black 1..6 synth, 11 none; the kick: white 1..4), loaded at once (SEL + HOME undoes it); K1..K4 its sound
 *            ARP PATTERN: white 1..16 the 16 patterns (PAT Q; SEL: the playing one copied there, onto one with
 *              content only on a second press), black 1..8 mutes (MUTE Q; SEL: solo), 9..11 the Rumble's toggles,
 *              REC held 1 s clears the playing pattern (undoable), OCT- recall, SEL + OCT+ snapshot;
 *              K1 MORPH, K2 MORPH TO, K3 PAT Q, K4 SWING
 *            GLO MUTE: white or black 1..8 a track's mute (MUTE Q; SEL: solo), white 16 all back in, black 9..11 the
 *              Rumble's toggles; white 9..12 the scenes 1..4 (a tap recalls, SN Q, again before it lands: called
 *              off; SEL + it stores); K1 MORPH, K2 MORPH TO, K3 MUTE Q, K4 RECALL Q (the same order as ARP's)
 *   SEL      + PLAY panic, + LFO shape A/B, + SELECT tempo (tenths), + K fine; alone: the next page
 * A stop or the end of the PERFORM layer lets every held punch-in go. */
#define TB_SR_MAX 44118 /* as dsp_o2.c: one layout of the engine in both units */
#define TB_NLOG 16      /* as dsp_o2.c: no log on the FM-1 (log_on 0): 6 KB of the pool back */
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
    { /* MIDI out (USB): start and stop, and 24 clocks a beat (CLK OUT; not while following a clock in) */
        static uint32_t sent;
        static uint8_t was;
        int out = eng.prj.g[CLK_OUT - TB_G0] > 0.5f && !(eng.prj.g[CLK_IN - TB_G0] > 0.5f && (eng.ext_run || eng.ext_wait));
        if (out && eng.playing != was)
            plat_midi_out(0x0Fu | (eng.playing ? 0xFAu : 0xFCu) << 8);
        was = eng.playing;
        while (out && sent != eng.clk_out && plat_midi_out_room(TO_USB)) {
            plat_midi_out(0x0Fu | 0xF8u << 8);
            sent++;
        }
        sent = eng.clk_out; /* (no room: dropped, never sent late in a burst) */
    }
    for (i = 0; i < n; i++) {
        lr[2 * i] = (int32_t)(buf_l[i] * g);
        lr[2 * i + 1] = (int32_t)(buf_r[i] * g);
    }
}

void app_panic(void) { tb_engine_panic(&eng); }

/* ------------------------------------------------------------------- store --- */
/* four project slots (app.h): slot 0 in up to 16 objects, the others in 5 each; the settings object keeps the slot */
static uint8_t slot_now;
static uint32_t slot_objs(int sl) { return sl ? APP_SLOT_OBJS : APP_NPROJ; }
static uint32_t slot_obj(int sl, uint32_t k) { return sl ? OBJ_S1 + (uint32_t)(sl - 1) * APP_SLOT_OBJS + k : OBJ_P0 + k; }
typedef struct { uint32_t k; int sl; } st_ctx_t;
static int store_flush(void *ctx, const char *b, uint32_t n)
{
    st_ctx_t *c = (st_ctx_t *)ctx;
    if (c->k >= slot_objs(c->sl) || plat_store_save(slot_obj(c->sl, c->k), b, n) != 0)
        return -1;
    c->k++;
    return 0;
}
static int store_get(void *ctx, uint32_t k, char *dst, uint32_t max)
{
    const st_ctx_t *c = (const st_ctx_t *)ctx;
    return k < slot_objs(c->sl) ? plat_store_load(slot_obj(c->sl, k), dst, max) : -1;
}
/* the size first: the project's text counted object by object, nothing written */
static int count_flush(void *ctx, const char *b, uint32_t n)
{
    st_ctx_t *c = (st_ctx_t *)ctx;
    (void)b;
    (void)n;
    return ++c->k > slot_objs(c->sl) ? -1 : 0;
}
/* the project as text, object by object; the loader stops at the first one shorter than a full object. Too large:
 * refused before the flash is touched (the project saved before stays whole) */
static int project_save(void)
{
    st_ctx_t c = {0, slot_now};
    if (!tb_project_write_chunks(&eng.prj, text_buf, PLAT_STORE_MAX, count_flush, &c))
        return -1;
    c.k = 0;
    if (!tb_project_write_chunks(&eng.prj, text_buf, PLAT_STORE_MAX, store_flush, &c))
        return -2; /* a write failed */
    return 0;
}
static int slot_used(int sl) { return plat_store_size(slot_obj(sl, 0)) > 0; }
static int project_load(int sl)
{
    st_ctx_t c = {0, sl};
    if (!slot_used(sl))
        return -1;
    return tb_project_parse_chunks(&eng, store_get, &c, text_buf, PLAT_STORE_MAX);
}
static void slot_remember(void)
{
    uint8_t b[4] = {'T', 'B', 0, 0};
    b[2] = slot_now;
    plat_store_save(OBJ_SET, b, sizeof b);
}

/* the built-in demos (kits/02-dry-hypnotic.tbx, the same text): the first start plays it; slot 2 empty: the acid
 * demo (kits/06-acid-duck.tbx: the 303, its line, the ducks) */
#include "demo_kit.h"

/* a new project: FINISH on (CLUB); a project from before 0.8 has no FINISH line and plays as it did (OFF) */
static const char EMPTY_PRJ[] = "TECHNOBOX-PROJECT 1\ng ms_finish CLUB\nend\n";
void app_init(void)
{
    uint8_t set[4];
    tb_engine_init(&eng, SR_FM1);
    eng.log_on = 0;
    if (plat_store_load(OBJ_SET, set, sizeof set) == (int)sizeof set && set[0] == 'T' && set[1] == 'B' && set[2] < APP_NSLOT)
        slot_now = set[2];
    if (project_load(slot_now) != 0) { /* nothing there: slot 1 the demo (the first start), slot 2 the acid demo, another slot empty */
        if (slot_now == 1 ? tb_project_parse(&eng, DEMO_ACID, sizeof DEMO_ACID - 1u) != 0
            : slot_now ? tb_project_parse(&eng, EMPTY_PRJ, sizeof EMPTY_PRJ - 1u) != 0
                       : tb_project_parse(&eng, DEMO, sizeof DEMO - 1u) != 0)
            return; /* (both always parse: tests/host checks it) */
    }
    tb_cmd(&eng, C_LOAD, 0, 0, 0);
}

/* --------------------------------------------------------------------- UI --- */
/* A page is one row of four values: K1..K4 are its four boxes, nothing hidden (as the OP-Z's four dials, Elektron's
 * one page a key). The pages of one button are its tabs: a tap the next, SEL + the button the one before, ALGO turns
 * through them. Internally a PG_* holds up to three such pages (ui.row: which). */
enum { PG_HOME, PG_SEQ, PG_SOUND, PG_TFX, PG_LFO, PG_RUMBLE, PG_ROUTE, PG_RMACH, PG_SHAPER, PG_FX, PG_MASTER, PG_PUNCH, PG_ACCENT, PG_SONG, PG_GLOBAL, PG_N };
static const char *const PAGE_NAME[PG_N] = {"HOME", "SEQ", "SOUND", "TRACK", "LFO", "RUMBLE", "SPACE", "MACHINE", "SHAPER", "FX DELAY", "MASTER", "PUNCH", "ACCENT", "LIVE", "GLOBAL"};
/* the page buttons, as the panel names them: EDIT the sound, ENV filter and amp, LFO the LFOs, FX the effects (the
 * Rumble, the delay, the master), ARP live, GLO the settings */
#define GRP_MAX 5
static const struct { uint8_t btn, n, pg[GRP_MAX]; } GROUP[] = {
    {B_HOME, 1, {PG_HOME}},
    {B_SEQ, 1, {PG_SEQ}},
    {B_EDIT, 1, {PG_SOUND}},
    {B_ENV, 1, {PG_TFX}},
    {B_LFO, 2, {PG_LFO, PG_SHAPER}},
    {B_FX, 5, {PG_RUMBLE, PG_ROUTE, PG_RMACH, PG_FX, PG_MASTER}},
    {B_ARP, 1, {PG_SONG}},
    {B_GLO, 3, {PG_GLOBAL, PG_PUNCH, PG_ACCENT}},
};
#define NGROUP ((int)(sizeof GROUP / sizeof GROUP[0]))
/* a millisecond time not yet reached (wrap-safe: plat_ms wraps after 49.7 days) */
#define MS_BEFORE(now, t) ((int32_t)((uint32_t)(now) - (uint32_t)(t)) < 0)
static const char *const TRK_NAME[TB_NTRK] = {"KICK", "RUMBLE", "T3", "T4", "T5", "T6", "T7", "T8"};
static const char *const PI_NAME[PI_N] = {"CUT", "SLICE", "THROW", "BAND", "REPEAT", "FREEZE", "TAPE"};
#define NONE -1
enum { AK_TRIG = 0, AK_ACC, AK_SLIDE }; /* the 303 KEYS: what a GRID key sets on the SEQ page */
#define ROWS 3
/* the sequencer's own values on the SEQ page: the track's and (a step held) the step's; not lockable */
enum { Q_LEN = 200, Q_RESET, Q_SWITCH, Q_NOTE, Q_MICRO, Q_RATCH, Q_GATE, Q_ACC, Q_SLIDE, Q_COND, Q_RAMP, Q_SPEED, Q_EUCLID,
       Q_EROT, Q_MUTATE, Q_LTRIG, Q_AGEN, Q_ASCALE, Q_ADENS, Q_AKEYS };
/* each page: up to three rows of four parameter ids; ids below TB_G0 are the selected track's */
static const int16_t PAGE[PG_N][ROWS][4] = {
    {{TP_LEVEL, TP_PAN, TP_SEND, TP_CRUSH}, {NONE, NONE, NONE, NONE}, {NONE, NONE, NONE, NONE}},
    {{Q_LEN, Q_RESET, Q_SWITCH, Q_SPEED}, {Q_EUCLID, Q_EROT, Q_MUTATE, NONE}, {Q_AGEN, Q_ASCALE, Q_ADENS, Q_AKEYS}}, /* (SWING: GLOBAL, ARP held) */
    /* tracks 3..8: the machine's four sounds, then PLAY (TUNE, DECAY, GLIDE, ACCENT); the kick: its eight, its LAYER */
    {{TP_M0, TP_M1, TP_M2, TP_M3}, {TP_M4, TP_M5, TP_M6, TP_ACC}, {NONE, NONE, NONE, NONE}},
    /* the filter (CUTOFF, RESO, TYPE, DRIVE), its envelope (AMOUNT: the machine's TP_M7; the kick: ACCENT here), MOD ENV */
    {{TP_FLT, TP_RES, TP_FTYPE, TP_DRV}, {TP_FE_ATK, TP_FE_DEC, TP_M7, NONE}, {TP_ENV_ATK, TP_ENV_DEC, TP_ENV_DEPTH, TP_ENV_DEST}},
    {{TP_LFO_RATE, TP_LFO_SHAPE, TP_LFO_DEPTH, TP_LFO_DEST}, {TP_DUCK, TP_DK_SRC, TP_DK_REL, NONE}, {NONE, NONE, NONE, NONE}},
    {{TP_SEND, R_DECAY, R_LP, R_LEVEL}, {SH_DEPTH, SH_LEN, R_RET_DRIVE, R_SIZE}, {NONE, NONE, NONE, NONE}},
    {{R_ROUTE, R_DSYNC, R_FB, R_WIDTH}, {R_HP, R_RES, R_GHOST, R_IN_DRIVE}, {R_HALL, R_PSYNC, R_PREDELAY, R_DAMP}},
    {{R_MACH, R_MA, R_MB, R_TUNE}, {NONE, NONE, NONE, NONE}, {NONE, NONE, NONE, NONE}}, /* (row 2: the machine's own) */
    {{SH_MODE, SH_RATCH, SH_LOOP, SH_LEN}, {SH_DEPTH, SH_SHIFT, SH_QUANT, SH_AB}, {SH_SPLIT, SH_HIDEPTH, SH_LSYNC, NONE}},
    {{FX_SYNC, FX_TIME, FX_FB, FX_LP}, {FX_LEVEL, FX_DUCK, FX_HP, NONE}, {NONE, NONE, NONE, NONE}},
    {{MS_FLT, MS_RES, MS_LOW, MS_HIGH}, {MS_DRIVE, MS_GLUE, G_MASTER, MS_DMIX}, {MS_FINISH, NONE, NONE, NONE}},
    {{PI_THROW_T, PI_BAND_T, PI_REPEAT_T, PI_REPEAT_DIV}, {PI_SLICE_Q, PI_REPEAT_Q, PI_REL_Q, PI_THROW_AMT}, {PI_TAPE_LEN, NONE, NONE, NONE}},
    {{AC1_T, AC1_A, AC2_T, AC2_A}, {AC3_T, AC3_A, NONE, NONE}, {NONE, NONE, NONE, NONE}},
    {{MUTE_Q, SN_Q, PAT_Q, FILL_SEND}, {FILL_SHAPE, MACRO_DEPTH, G_MORPH, G_MORPH_TO}, {G_TRANSPOSE, PAT_CHAIN, MACRO_RISE, NONE}},
    /* the tempo not on the first row: a stray turn on arrival must not jump it */
    {{G_SWING, G_LIFE, R_LEVEL, FX_LEVEL}, {G_TEMPO, G_MASTER, MS_FINISH, NONE}, {CLK_IN, CLK_OUT, NONE, NONE}},
};
/* the RUMBLE lane's SOUND page: the Rumble parameters its locks form */
static const int16_t LANE[ROWS][4] = {{R_GHOST, SH_DEPTH, SH_SHIFT, SH_AB}, {R_DECAY, R_LP, R_RES, R_HP}, {R_IN_DRIVE, R_RET_DRIVE, SH_HIDEPTH, NONE}};
/* SOUND on the kick: the third row its layer */
static const int16_t KICK_LYR[4] = {K_LAYER, K_LYR_LVL, K_LYR_TUNE, NONE};
/* each page's name on its tab (the PG_* by its rows) */
static const char *const VIEW_NAME[PG_N][ROWS] = {
    {"MIX", "", ""}, {"TRACK", "EUCLID", "303"}, {"SOUND", "PLAY", ""}, {"FILTER", "F-ENV", "MOD ENV"}, {"LFO", "DUCK", ""},
    {"RUMBLE", "BODY", ""}, {"ROUTE", "TONE", "HALL"}, {"MACHINE", "OWN", ""}, {"SHAPER", "DEPTH", "SPLIT"},
    {"DELAY", "DLY OUT", ""}, {"MASTER", "M DRIVE", "FINISH"}, {"TARGETS", "QUANT", "BRAKE"}, {"ACCENT", "ACC 3", ""},
    {"QUANT", "MORPH", "SONG"}, {"GROOVE", "TEMPO", "CLOCK"}};
/* HOME on the RUMBLE lane: the kick's send into it, its return, its tone, its tail */
static const int16_t HOME_R[4] = {TP_SEND, R_LEVEL, R_LP, R_DECAY};
/* SOUND on the kick: its eight (the second row in place of PLAY); ENV on the kick: ACCENT in place of the envelope */
static const int16_t KICK_SND2[4] = {TP_M4, TP_M5, TP_M6, TP_M7}, KICK_ACC[4] = {TP_ACC, NONE, NONE, NONE};
/* K1..K4 while a layer is held: what its screen shows */
static const int16_t PERF_K[4] = {MS_FLT, TP_SEND, R_LP, PI_THROW_AMT}; /* the master filter, the kick's send into the Rumble, its tone, THROW */
/* ARP and GLO held: the same order: MORPH, where it goes, the layer's own quantization, then ARP's swing / GLO's
 * scene recall quantization */
static const int16_t MUTE_K[4] = {G_MORPH, G_MORPH_TO, MUTE_Q, SN_Q};
static const int16_t SONG_K[4] = {G_MORPH, G_MORPH_TO, PAT_Q, G_SWING};
/* the SEQ page with a step held */
static const int16_t STEPROWS[ROWS][4] = {{Q_NOTE, Q_MICRO, Q_RATCH, Q_GATE}, {Q_ACC, Q_SLIDE, Q_COND, Q_RAMP}, {Q_LTRIG, NONE, NONE, NONE}};
/* the trig conditions in the order Q_COND (ALGO with a step held) steps through: cond, n, k; the chances first */
static const uint8_t CONDS[][3] = {{CND_ALWAYS, 1, 1}, {CND_PROB, 14, 1}, {CND_PROB, 12, 1}, {CND_PROB, 8, 1}, {CND_PROB, 4, 1},
                                   {CND_PROB, 2, 1}, {CND_PRE, 1, 1}, {CND_NPRE, 1, 1},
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
    char pop_short[12];    /* the knob's popup: its label, where the written-out name leaves the value no room */
    uint16_t pat_used;     /* bit k: pattern k has something in it (refreshed by the frame) */
    uint8_t rpreset;       /* the Rumble preset loaded last (PRESET on RUMBLE / SPACE starts there) */
    uint8_t loop_trk[3];   /* the track each held loop key looped */
    uint16_t key_seq[NKEYS], seq_n;   /* the order the keys went down in (a released key returns to the last one) */
    int8_t oct;            /* the keyboard's octave (KEYS) */
    uint8_t key_note[NKEYS], key_trk[NKEYS];   /* each key's note and track while it sounds (0xFF: none) */
    uint8_t lay_used;      /* a key or a knob was used while the layer's button was down: no page on release */
    uint8_t lay_busy;      /* keys sounded when the layer's button went down: a further key plays, it is no layer yet */
    uint8_t under_perf;    /* a latched PERFORM under the ARP / GLO / EDIT layer held now: it comes back after */
    uint8_t sel_used;      /* SEL was part of a combination */
    uint32_t lay_t0, keys, btn;
    uint32_t perf_keys;    /* the white keys pressed in the PERFORM layer (their release ends what they started) */
    int32_t held;          /* the white key held (step index), -1 none */
    uint8_t held_used;     /* an encoder turned while it was held: no toggle on release */
    int8_t linger;         /* SEQ page: the step edited last, still edited for a second after its key went up */
    uint32_t linger_until;
    int8_t copy_k;         /* ARP + SEL + white onto a pattern with content: the key pressed once (a second copies) */
    uint32_t copy_t;
    uint8_t rec_clear;     /* ARP + REC down: the CLEAR / INIT choice (clr_op) is done when REC is held 1 s (INIT ALL 2 s) */
    uint8_t clr_op;        /* CL_*: what ARP + REC clears; PRESET while REC is held chooses (the hold starts again) */
    uint16_t clip;         /* COPY TRACK: 0x100 | pattern << 3 | track (0: nothing copied) */
    uint32_t q_gest;       /* EUCLID, ROTATE, MUTATE: the last turn's time (a pause starts a new undo step) */
    int8_t eu_k, eu_rot;   /* EUCLID: the hits and the rotation of this gesture */
    uint16_t ac_seed;      /* 303: the last line's seed, its scale (ACS_*), its density (%), what the GRID keys set (AK_*) */
    uint8_t ac_scale, ac_dens, akeys;
    uint8_t init_undo;     /* INIT ALL done, the project before it in its slot: SEL + HOME loads it back (till a change) */
    uint32_t rec_t0;
    uint8_t save_pend;     /* SAVE while playing: the save waits for the stop */
    uint8_t save_fail;     /* the last save failed: no autosave until the project changes */
    uint32_t fail_hash;
    uint32_t hash_now;     /* prj_hash as prj_dirty last took it (every 500 ms) */
    uint32_t pop_t;        /* the knob turned last: its help shows after it rests */
    char msg[2][24];
    uint32_t msg_until;
    uint8_t msg_pop;       /* the message is a turned knob's value: shown big at the bottom */
    uint8_t browse;        /* PRESET turned: a machine / curve / Rumble preset / pattern chosen, OCT+ loads it, OCT-,
                            * time or any other control drops it */
    int16_t browse_v;
    uint32_t browse_until;
    int16_t acc_id;        /* the knob turned last and when: fast turns move further */
    uint32_t acc_t;
    uint32_t saved_hash;   /* the project as saved / loaded: SAVE lights while it differs */
    uint32_t act_t;        /* the last key, button or playing moment (autosave waits 3 s after it) */
    int8_t pat_hold;       /* PATTERN layer: the pattern key held (another key tapped meanwhile: a chain), -1 none */
    uint8_t chain_new;     /* the next key tapped starts a new chain (the held one its first link) */
    uint8_t chain_n, chain_pat[TB_NCHAIN], chain_bars[TB_NCHAIN];
    uint8_t seq_marked;    /* SEQ held: the shifts of this hold have their undo */
    uint32_t eco_t;        /* the CPU guard's last change */
    uint8_t mach_pg;       /* EDIT held: the machines' page (0: up to 0.5, 1: the 0.6 ones) */
} ui;
enum { BR_NONE = 0, BR_MACH, BR_SHAPE, BR_RUMBLE, BR_PAT, BR_SLOT };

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
    ui.pop_short[0] = 0;
    ui.pop_t = plat_ms();
    ui.msg_until = ui.pop_t + 2600u; /* (the help comes when the knob rests 600 ms) */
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
/* the step the SEQ page edits: the one held, or for a second the one edited last */
static int seq_step(void)
{
    if (ui.held >= 0)
        return ui.held;
    return ui.page == PG_SEQ && ui.linger >= 0 && MS_BEFORE(plat_ms(), ui.linger_until) ? ui.linger : -1;
}
/* the MACHINE page's second row: each Rumble machine's own controls (HALL has none) */
static const int16_t RMACH_OWN[5][4] = {{NONE, NONE, NONE, NONE},
                                        {R_RO_WAVE, R_RO_SUB, NONE, NONE},
                                        {R_RS_DETUNE, NONE, NONE, NONE},
                                        {R_TP_FLUT, NONE, NONE, NONE},
                                        {R_SM_REV, NONE, NONE, NONE}};
static int rmach(void)
{
    int m = (int)tb_param_get(&eng, 0, R_MACH);
    return m < 0 ? 0 : (m > 4 ? 4 : m);
}
static int page_idp(int pg, int r, int k)
{
    if (pg == PG_RMACH) {
        if (r == 1)
            return RMACH_OWN[rmach()][k];
    }
    {
        int id = PAGE[pg][r][k];
        if ((id == R_MA || id == R_MB || id == R_TUNE) && tb_rumble_mlabel(rmach(), id == R_MA ? 0 : (id == R_MB ? 1 : 2))[0] == '-')
            return NONE; /* what the Rumble's machine does not use: not shown */
    }
    if (pg == PG_SEQ && seq_step() >= 0)
        return STEPROWS[r][k];
    if (pg == PG_SOUND && ui.trk == TRK_RUMBLE)
        return LANE[r][k];
    if (pg == PG_SOUND && ui.trk == TRK_KICK && r == 2)
        return KICK_LYR[k];
    if (pg == PG_HOME && ui.trk == TRK_RUMBLE)
        return r ? NONE : HOME_R[k];
    if (pg == PG_SOUND && ui.trk == TRK_KICK && r == 1)
        return KICK_SND2[k];
    if (pg == PG_TFX && ui.trk == TRK_KICK && r == 1)
        return KICK_ACC[k];
    if (pg == PG_TFX && r == 1 && cur_machine() == M_NONE)
        return NONE;
    {   /* what the machine does not have ('-': GLIDE on percussion) not shown */
        int id = PAGE[pg][r][k];
        if (ui.trk >= 2 && id >= TP_M0 && id <= TP_M7 && (pg == PG_SOUND || pg == PG_TFX) &&
            tb_machine_desc(cur_machine())->p[id - TP_M0].label[0] == '-')
            return NONE;
    }
    if ((pg == PG_TFX || pg == PG_LFO) && ui.trk == TRK_RUMBLE)
        return NONE; /* the lane has no sound of its own */
    if ((pg == PG_LFO && r == 1 && ui.trk == TRK_KICK) || (pg == PG_SEQ && r == 2 && ui.trk < 2))
        return NONE; /* the kick ducks nothing of its own; the 303 lines: the machine tracks */
    return PAGE[pg][r][k];
}
static int page_id(int r, int k) { return page_idp(ui.page, r, k); }
/* a tab's name: the page's, or what the track or the held step makes of it */
static const char *view_name(int pg, int r)
{
    static const char *const STEPV[ROWS] = {"STEP", "TRIG", "LOCK"}, *const LANEV[ROWS] = {"GHOST", "TONE", "DRIVE"},
                             *const OWNV[5] = {"OWN", "ROLLER", "RESON", "TAPE", "SMEAR"};
    if (pg == PG_SEQ && seq_step() >= 0)
        return STEPV[r];
    if (pg == PG_SOUND && ui.trk == TRK_RUMBLE)
        return LANEV[r];
    if (pg == PG_RMACH && r == 1)
        return OWNV[rmach()];
    if (pg == PG_SOUND && ui.trk == TRK_KICK)
        return r == 0 ? "SOUND 1" : (r == 1 ? "SOUND 2" : "LAYER");
    if (pg == PG_TFX && ui.trk == TRK_KICK && r == 1)
        return "ACCENT";
    return VIEW_NAME[pg][r];
}
/* the track a track parameter acts on: on the Rumble's pages and the RUMBLE lane that is the kick (its send) */
static int ptrk(int id)
{
    if (id < TB_G0 && (ui.trk == TRK_RUMBLE || ui.layer == LY_PERF || (ui.page >= PG_RUMBLE && ui.page <= PG_SHAPER)))
        return TRK_KICK;
    return ui.trk;
}
static int nrows_p(int pg)
{
    int r, n = 0;
    for (r = 0; r < ROWS; r++)
        if (page_idp(pg, r, 0) != NONE)
            n = r + 1;
    return n ? n : 1;
}
static int nrows(void) { return nrows_p(ui.page); }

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
static const char *param_name(int id);
static const char *q_label(int id)
{
    static const char *const L[] = {"LENGTH", "RESET", "PAT SW", "NOTE", "MICRO", "RATCHET", "GATE", "ACCENT", "SLIDE", "COND", "RAMP",
                                    "SPEED", "HITS", "ROT", "VARY", "LTRIG", "LINE", "SCALE", "DENS", "KEYS"};
    return L[id - Q_LEN];
}
/* the speeds from slow to fast (the knob's order) and their names */
static const uint8_t SPD_ORD[SPD_N] = {SPD_1_4X, SPD_1_2X, SPD_3_4X, SPD_1X, SPD_3_2X, SPD_2X};
static const char *const SPD_NAME[SPD_N] = {"1x", "2x", "3/2x", "3/4x", "1/2x", "1/4x"};
static int spd_rank(int sp)
{
    int i;
    for (i = 0; i < SPD_N; i++)
        if (SPD_ORD[i] == sp)
            return i;
    return 3;
}
/* EUCLID's hits: in a gesture its own count (the engine may not have taken the last turn yet), else the track's trigs */
static int eu_hits(int len)
{
    const tb_track_t *tr = cur_trk();
    int i, n = 0;
    if (ui.q_gest && MS_BEFORE(plat_ms(), ui.q_gest + 1500u))
        return ui.eu_k > len ? len : ui.eu_k;
    for (i = 0; i < len; i++)
        n += (tr->st[i].flags & SF_TRIG) != 0;
    return n;
}
/* a gesture's first turn: one undo for all of it */
static void q_gesture(void)
{
    uint32_t now = plat_ms();
    if (!ui.q_gest || !MS_BEFORE(now, ui.q_gest + 1500u)) {
        tb_cmd(&eng, C_UNDO_MARK, 0, 0, 0);
        ui.eu_k = (int8_t)eu_hits(trk_len());
    }
    ui.q_gest = now ? now : 1u;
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
    case Q_SPEED: {
        int i = spd_rank(tb_track_speed((uint8_t)flags));
        text_cat(t, SPD_NAME[SPD_ORD[i]]);
        return (float)i / (float)(SPD_N - 1);
    }
    case Q_EUCLID: {
        int k = eu_hits(len);
        char d[4];
        int_text(k, t);
        text_cat(t, "/");
        int_text(len, d);
        text_cat(t, d);
        return (float)k / (float)len;
    }
    case Q_EROT: int_text(ui.eu_rot, t); return (float)ui.eu_rot / (float)len;
    case Q_MUTATE: text_cat(t, "TURN >"); return 0.0f;
    case Q_AGEN: text_cat(t, "TURN >"); return 0.0f;
    case Q_ASCALE: {
        static const char *const S[ACS_N] = {"MINOR", "PHRYG", "DORIAN", "PENTA", "OCTAVE"};
        text_cat(t, S[ui.ac_scale % ACS_N]);
        return (float)(ui.ac_scale % ACS_N) / (float)(ACS_N - 1);
    }
    case Q_ADENS: int_text(ui.ac_dens, t); text_cat(t, "%"); return (float)ui.ac_dens / 100.0f;
    case Q_AKEYS: {
        static const char *const K[3] = {"TRIG", "ACCENT", "SLIDE"};
        text_cat(t, K[ui.akeys % 3]);
        return (float)(ui.akeys % 3) / 2.0f;
    }
    case Q_LTRIG: text_cat(t, (s->flags & SF_LOCKTRIG) ? "ON" : "OFF"); return (s->flags & SF_LOCKTRIG) ? 1.0f : 0.0f;
    case Q_NOTE: note_text(s->note, t); return (float)s->note / 127.0f;
    case Q_MICRO: int_text(s->micro, t); text_cat(t, "%"); return ((float)s->micro + 50.0f) / 100.0f;
    case Q_RATCH: int_text(s->ratchet ? s->ratchet : 1, t); text_cat(t, "x"); return (float)(s->ratchet ? s->ratchet : 1) / 8.0f;
    case Q_GATE:
        if (s->gate > 200) { /* (whole steps above two) */
            int_text((int)tb_gate_steps(s->gate), t);
            text_cat(t, " ST");
        } else {
            int_text(s->gate, t);
            text_cat(t, "%");
        }
        return (float)s->gate / (float)TB_GATE_MAX;
    case Q_ACC: text_cat(t, (s->flags & SF_ACCENT) ? "ON" : "OFF"); return (s->flags & SF_ACCENT) ? 1.0f : 0.0f;
    case Q_SLIDE: text_cat(t, (s->flags & SF_SLIDE) ? "ON" : "OFF"); return (s->flags & SF_SLIDE) ? 1.0f : 0.0f;
    case Q_COND: {
        int i = cond_index(s);
        if (CONDS[i][0] == CND_ALWAYS)
            text_cat(t, "ALWAYS");
        else if (CONDS[i][0] == CND_PRE)
            text_cat(t, "PRE");
        else if (CONDS[i][0] == CND_NPRE)
            text_cat(t, "NOT PRE");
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
    case Q_RAMP: {
        static const char *const R[RAMP_N] = {"OFF", "VEL UP", "VEL DN", "PITCH UP", "PITCH DN"};
        int r = (s->flags & SF_RAMP) >> SF_RAMP_SHIFT;
        text_cat(t, R[r % RAMP_N]);
        return (float)r / (float)(RAMP_N - 1);
    }
    default: return 0.0f;
    }
}
static float q_value(int id, char *t)
{
    const tb_track_t *tr = cur_trk();
    int st = seq_step();
    return q_fmt(id, trk_len(), tr->reset_bars, tr->flags, &tr->st[st >= 0 ? st : 0], t);
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static void q_turn(int id, int32_t det)
{
    const tb_track_t *tr = cur_trk();
    int st = seq_step(), len = trk_len(), reset = tr->reset_bars, flags = tr->flags, v;
    tb_step_t s = tr->st[st >= 0 ? st : 0]; /* the step as it will be: the engine takes commands in the render */
    char t[24];
    if (((id >= Q_NOTE && id <= Q_RAMP) || id == Q_LTRIG) && st < 0)
        return;
    switch (id) {
    case Q_LEN:
        len = clampi(len + (int)det, 1, TB_NSTEP);
        tb_cmd(&eng, C_LEN, ui.trk, (uint16_t)len, 0);
        if (ui.spage * 16 >= len)
            ui.spage = 0;
        break;
    case Q_RESET: reset = clampi(reset + (int)det, 0, 16); tb_cmd(&eng, C_RESET_BARS, ui.trk, (uint16_t)reset, 0); break;
    case Q_SWITCH:
        flags = (flags & TF_SPEED) | (det > 0 ? TF_RESET_ON_SWITCH : 0);
        tb_cmd(&eng, C_TRK_FLAGS, ui.trk, (uint16_t)flags, 0);
        break;
    case Q_SPEED:
        v = SPD_ORD[clampi(spd_rank(tb_track_speed((uint8_t)flags)) + (det > 0 ? 1 : -1), 0, SPD_N - 1)];
        flags = (flags & ~TF_SPEED) | v << TF_SPEED_SHIFT;
        tb_cmd(&eng, C_TRK_FLAGS, ui.trk, (uint16_t)flags, 0);
        break;
    case Q_EUCLID:
    case Q_EROT:
        q_gesture();
        if (id == Q_EUCLID)
            ui.eu_k = (int8_t)clampi(ui.eu_k + (int)det, 0, len);
        else
            ui.eu_rot = (int8_t)((ui.eu_rot + (int)det % len + len) % len);
        tb_cmd(&eng, C_EUCLID, ui.trk, (uint16_t)(ui.eu_k | ui.eu_rot << 8), 0);
        break;
    case Q_AGEN:
        if (det <= 0)
            return;
        q_gesture();
        ui.ac_seed = (uint16_t)((ui.ac_seed + (uint16_t)det * 7u + 1u) & 1023u);
        tb_cmd(&eng, C_ACID, ui.trk, (uint16_t)(ui.ac_seed | (ui.ac_scale % ACS_N) << 10), (float)ui.ac_dens * 0.01f);
        app_pop("303", "NEW LINE");
        ui.pop_help = "turn on for the next, SEL+HOME takes it back";
        return;
    case Q_ASCALE: ui.ac_scale = (uint8_t)clampi(ui.ac_scale + (det > 0 ? 1 : -1), 0, ACS_N - 1); break;
    case Q_ADENS: ui.ac_dens = (uint8_t)clampi(ui.ac_dens + (int)det * 5, 20, 100); break;
    case Q_AKEYS: ui.akeys = (uint8_t)clampi(ui.akeys + (det > 0 ? 1 : -1), 0, 2); break;
    case Q_MUTATE:
        if (det <= 0)
            return;
        q_gesture();
        tb_cmd(&eng, C_MUTATE, ui.trk, (uint16_t)clampi(15 * (int)det, 15, 100), 0);
        app_pop("VARY", "MUTATED");
        ui.pop_help = "turn on for more, SEL+HOME takes it back";
        return;
    case Q_LTRIG:
        s.flags = (uint8_t)(det > 0 ? (s.flags | SF_LOCKTRIG) : (s.flags & ~SF_LOCKTRIG));
        tb_set_step(&eng, ui.trk, st, SFLD_LOCKTRIG, det > 0 ? 1.0f : 0.0f);
        break;
    case Q_NOTE: s.note = (uint8_t)clampi(s.note + (int)det, 0, 127); tb_set_step(&eng, ui.trk, st, SFLD_NOTE, s.note); break;
    case Q_MICRO: s.micro = (int8_t)clampi(s.micro + (int)det * 5, -50, 50); tb_set_step(&eng, ui.trk, st, SFLD_MICRO, s.micro); break;
    case Q_RATCH: s.ratchet = (uint8_t)clampi((s.ratchet ? s.ratchet : 1) + (int)det, 1, 8); tb_set_step(&eng, ui.trk, st, SFLD_RATCHET, s.ratchet); break;
    case Q_GATE: /* in 5 % up to two steps, then whole steps up to 16 */
        v = s.gate + (int)det * ((s.gate > 200 || (s.gate == 200 && det > 0)) ? 1 : 5);
        if (s.gate > 200 && v < 200)
            v = 200;
        s.gate = (uint8_t)clampi(v, 5, TB_GATE_MAX);
        tb_set_step(&eng, ui.trk, st, SFLD_GATE, s.gate);
        break;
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
    case Q_RAMP:
        v = clampi((int)((s.flags & SF_RAMP) >> SF_RAMP_SHIFT) + (det > 0 ? 1 : -1), 0, RAMP_N - 1);
        s.flags = (uint8_t)((s.flags & ~SF_RAMP) | v << SF_RAMP_SHIFT);
        tb_set_step(&eng, ui.trk, st, SFLD_RAMP, (float)v);
        break;
    default: return;
    }
    if (st >= 0 && ui.held >= 0)
        ui.held_used = 1;
    if (st >= 0 && ui.held < 0) /* the lingering step edited: it stays a second more */
        ui.linger_until = plat_ms() + 1000u;
    q_fmt(id, len, reset, flags, &s, t);
    app_pop(param_name(id), t);
    text_n(ui.pop_short, q_label(id), 11);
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
    /* one name, one meaning: the engine's labels where two of them meet on one page */
    if (id == G_MASTER)
        return "MASTER";
    if (id == R_LEVEL)
        return "R LEVEL";
    if (id == SH_RATCH)
        return "SH RATCH"; /* (RETRIG) */
    if (id == SH_LEN)
        return "DCK LEN";
    if (id == R_MACH)
        return "MACHINE";
    if (id == PI_THROW_AMT) /* (THROW TO: its tracks, on the same page) */
        return "THR AMT";
    if (id == PI_REL_Q)
        return "REL Q";
    if (id == R_MA || id == R_MB || id == R_TUNE) /* the Rumble machine's own names */
        return tb_rumble_mlabel((int)tb_param_get(&eng, 0, R_MACH), id == R_MA ? 0 : (id == R_MB ? 1 : 2));
    return tb_param_desc(id) ? tb_param_desc(id)->label : "";
}
/* the popup's name: written out (help.h), else the label */
static const char *param_name(int id)
{
    static const char *const Q_NAME[] = {"TRACK LENGTH", "RESET EVERY N BARS", "PATTERN SWITCH", "NOTE", "MICRO TIMING",
                                         "RATCHET", "GATE", "ACCENT", "SLIDE", "CONDITION", "RATCHET RAMP", "TRACK SPEED",
                                         "EUCLID HITS", "EUCLID ROTATE", "VARY (MUTATE)", "LOCK TRIG", "303: NEW LINE",
                                         "303: SCALE", "303: DENSITY", "303: THE KEYS SET"};
    const char *n = "";
    if (id >= Q_LEN)
        return Q_NAME[id - Q_LEN];
    if (id == TP_SEND)
        return ptrk(id) == TRK_KICK ? "KICK SEND TO RUMBLE" : "SEND TO RUMBLE";
    if (id >= TP_M0 && id <= TP_M7)
        n = help_find(NAME_MACH, param_label(id));
    else if (id != R_MA && id != R_MB && id != R_TUNE && tb_param_desc(id)) /* (the Rumble machine's own: its names) */
        n = help_find(NAME_PARAM, tb_param_desc(id)->name);
    return n[0] ? n : param_label(id);
}
/* what a parameter does, for the popup (help.h) */
static const char *param_help(int id)
{
    static const char *const Q_HELP[] = {"steps until the track repeats (1-64)", "restarts the track every N bars",
                                         "restart on a pattern change, or run on", "the step's pitch", "nudges the step early or late",
                                         "repeats within the step", "how long the note is held", "the step's accent",
                                         "slides into the next note", "when it plays: chance, PRE (as the last chance), every N",
                                         "ratchets: louder, softer, or up / down a semitone a hit",
                                         "the track's speed against the song's sixteenths",
                                         "hits spread evenly over the length (notes stay)",
                                         "turns the EUCLID pattern step by step",
                                         "turn right: the steps varied a little (SEL+HOME undo)",
                                         "no sound: the step's locks take over from here",
                                         "turn right: a new acid line (SEL+HOME undo)",
                                         "the notes the next line takes (on C)",
                                         "how many steps play in the next line",
                                         "GRID keys: trigs, accents or slides"};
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
/* an LFO's or ENV's target by its name: P1..P8 the machine's own label */
static void mod_dest_text(int dst, char *t)
{
    const tb_param_desc_t *d = tb_param_desc(TP_LFO_DEST);
    dst = dst < 0 ? 0 : (dst >= d->nchoices ? d->nchoices - 1 : dst);
    t[0] = 0;
    if (dst >= TP_M0 && dst <= TP_M7 && cur_machine() != M_NONE && tb_machine_desc(cur_machine())->p[dst - TP_M0].label[0] != '-')
        text_cat(t, tb_machine_desc(cur_machine())->p[dst - TP_M0].label);
    else
        text_cat(t, d->choices[dst]);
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
    if (id == TP_LFO_DEST || id == TP_ENV_DEST)
        mod_dest_text((int)(v + 0.5f), t);
    else
        tb_param_text(id, v, t, m);
    k = tb_tparam_to_knob(m, id, v);
    return k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
}

/* a machine parameter in semitones (unit "st"), or one that counts (COUNT, VOICING): whole steps a detent */
static int mp_semis(int m, int id)
{
    const char *u = tb_machine_desc(m)->p[id - TP_M0].unit;
    return u && u[0] == 's' && u[1] == 't' && !u[2];
}
static int mp_steps(int m, int id) { return tb_mparam_steps(m, id - TP_M0); }
static void turn_param(int id, int32_t det, int fine)
{
    int locked, m = cur_machine(), lockable, acc, motion;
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
    /* LIVE REC: a continuous knob records its motion (from where it plays now; tempo and master are never recorded) */
    motion = ui.liverec && eng.playing && ui.held < 0 && d->kind == PK_CONT && id != G_TEMPO && id != G_MASTER && id != G_MORPH;
    if (motion)
        v = tb_eff(&eng, id >= TB_G0 ? TRK_KICK : ptrk(id), id);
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
    { /* acceleration by speed (detented knobs: a fast turn is 30..120 ms a detent): x6, x3, x2; never fine, never
       * on the tempo, on choices or on steps (below) */
        uint32_t now = plat_ms(), dt = now - ui.acc_t;
        if (id != ui.acc_id || fine)
            acc = 1;
        else
            acc = dt < 30u ? 6 : (dt < 70u ? 3 : (dt < 120u ? 2 : 1));
        ui.acc_id = (int16_t)id;
        ui.acc_t = now;
    }
    if (id >= TP_M0 && id <= TP_M7 && mp_semis(m, id)) {
        /* TUNE (bass, synth) and the other semitone values (WAREHOUSE's GLIDE): whole semitones (stays in key), tenths
         * with SEL */
        nv = tb_tparam_clamp(m, id, fine ? v + (float)det * 0.1f : (float)tb_floori(v + 0.5f) + (float)det);
    } else if (id >= TP_M0 && id <= TP_M7 && mp_steps(m, id)) { /* COUNT, VOICING: one step a detent */
        nv = tb_tparam_clamp(m, id, (float)tb_floori(v + 0.5f) + (float)(det > 0 ? 1 : -1));
    } else if (id == G_TEMPO) { /* whole BPM a detent, a tenth with SEL; no acceleration (no jumps on the floor) */
        nv = tb_param_clamp(id, fine ? v + (float)det * 0.1f : (float)tb_floori(v + 0.5f) + (float)det);
    } else if (d->kind != PK_CONT && (id >= TB_G0 || id < TP_M0 || id > TP_M7)) { /* a choice: the next one a detent */
        nv = id >= TB_G0 ? tb_param_clamp(id, v + (float)(det > 0 ? 1 : -1))
                         : tb_tparam_clamp(m, id, (float)tb_floori(v + 0.5f) + (float)(det > 0 ? 1 : -1));
    } else {
        k = tb_tparam_to_knob(m, id, v) + (float)(det * acc) * (fine ? 0.002f : 0.01f);
        nv = tb_tparam_from_knob(m, id, k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k));
    }
    if ((id == R_IN_DRIVE || id == R_RET_DRIVE) && tb_param_get(&eng, 0, id - 1) < 0.5f)
        tb_set_param(&eng, -1, id - 1, 1.0f); /* DRIVE / GRIT on a slot that is off: SOFT, so the knob is heard */
    if (lockable) {
        tb_set_lock(&eng, ui.trk, ui.held, id, nv);
        ui.held_used = 1;
    } else if (motion) {
        tb_cmd(&eng, C_MOTION, id >= TB_G0 ? 0xFF : (uint8_t)ptrk(id), (uint16_t)id, nv);
    } else if (id == SH_AB) {
        tb_cmd(&eng, C_AB, 0, (uint16_t)(nv > 0.5f), 0);
    } else {
        tb_set_param(&eng, id >= TB_G0 ? -1 : ptrk(id), id, nv);
    }
    if (id == TP_LFO_DEST || id == TP_ENV_DEST)
        mod_dest_text((int)(nv + 0.5f), t);
    else
        tb_param_text(id, nv, t, m);
    app_pop(param_name(id), t);
    text_n(ui.pop_short, param_label(id), 11);
    ui.pop_lock = (uint8_t)(lockable || motion);
    ui.pop_help = motion ? "MOTION RECORDED (4 BARS). REC HELD + KNOB: OFF" : param_help(id);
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
        app_say(SN[k], "EMPTY SEL+KEY STORES");
    } else if (eng.scene_pend == k + 1) { /* again before it lands: called off (the engine drops it) */
        tb_cmd(&eng, C_SCENE_RECALL, 0, (uint16_t)k, 0);
        app_say(SN[k], "CALLED OFF");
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
    (void)kind;
    return TP_M0 + k;
}
/* EDIT held: the machines on the keys. Tracks 3..8, page 1 (the machines up to 0.5): white 1..9 the percussion,
 * black 7-8 two more, white 10..14 the basses, black 1..6 the synths; page 2 (OCT+, the 0.6 ones) in the same
 * places: white 1-2 CLAP, TOM, white 10-12 REESE, SUB BOOM, 303 (0.9; ACID merged into it in 1.0), black 1 HOOVER; black
 * 11 none on both. The kick:
 * white 1..9, no pages. The Rumble lane: white 1..5 its machine (R_MACH). w / b: the white / black index (-1 not).
 * -1: no machine there */
static int mach_pg_of(int m) { return m >= M_KBOOM && tb_machine_desc(m)->kind != MK_KICK; }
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
        if (tb_machine_desc(i)->kind == kind && (kind == MK_KICK || mach_pg_of(i) == ui.mach_pg) && n++ == want)
            return i;
    return -1;
}
/* the Rumble lane, EDIT held: white 1..5 its machine; -1 none there */
static int rmach_of_key(int w) { return ui.trk == TRK_RUMBLE && w >= 0 && w < RM_N ? w : -1; }
static void mach_key(int w, int b)
{
    int m = mach_of_key(w, b), rm = rmach_of_key(w);
    if (rm >= 0) {
        static const char *const RM_NAME[RM_N] = {"HALL", "ROLLER", "RESONATOR", "DUB TAPE", "SMEAR"};
        if (rm == (int)tb_param_get(&eng, 0, R_MACH)) {
            app_say(RM_NAME[rm], "PLAYS ALREADY");
            return;
        }
        undo_mark();
        tb_set_param(&eng, -1, R_MACH, (float)rm);
        app_say(RM_NAME[rm], "LOADED");
        return;
    }
    if (m < 0)
        return;
    ui.browse = BR_NONE;
    if (m == cur_machine()) {
        app_say(tb_machine_desc(m)->label, "PLAYS ALREADY");
        return;
    }
    undo_mark();
    tb_cmd(&eng, C_MACHINE, ui.trk, (uint16_t)m, 0);
    app_say(m == M_NONE ? "EMPTY" : tb_machine_desc(m)->label, "IN  SEL+HOME UNDO"); /* (one line in the layer) */
}
/* SEL + REC: the track's sound varied inside its sweet spot: each parameter between where it is and its default,
 * plus a random step, never the outer 5 %; on tracks 3..8 the four sounds only (TUNE, DECAY, GLIDE, AMOUNT stay) */
static void randomize_sound(void)
{
    static uint32_t r = 0x9E3779B9u;
    int i, m = cur_machine();
    if (ui.trk == TRK_RUMBLE || m == M_NONE) {
        app_say("RANDOM", "NO SOUND HERE");
        return;
    }
    undo_mark();
    r ^= plat_ms();
    for (i = 0; i < TB_NMP; i++) {
        const tb_mparam_t *d = &tb_machine_desc(m)->p[i];
        float kc, kd, k;
        if (d->label[0] == '-' || (tb_machine_desc(m)->kind != MK_KICK && i >= 4))
            continue;
        r = r * 1664525u + 1013904223u;
        kc = tb_tparam_to_knob(m, TP_M0 + i, cur_trk()->p[TP_M0 + i]);
        kd = tb_tparam_to_knob(m, TP_M0 + i, d->def);
        k = 0.5f * (kc + kd) + ((float)(r >> 8) * (1.0f / 16777216.0f) - 0.5f) * 0.5f;
        k = k < 0.05f ? 0.05f : (k > 0.95f ? 0.95f : k);
        tb_set_param(&eng, ui.trk, TP_M0 + i, tb_tparam_from_knob(m, TP_M0 + i, k));
    }
    app_say("RANDOM", "SWEETSPOT SEL+HOME UNDO");
}
static void set_page(int pg)
{
    ui.browse = BR_NONE;
    ui.page = (uint8_t)pg;
    ui.row = 0;
}
/* a tap on a page button: its first page; on one of its pages already, the next (SEL + it: the one before), after
 * the last the first again. The pages are the tabs: what K1..K4 edit is always the one shown. */
static void group_tap(int g, int back)
{
    int i, n = GROUP[g].n, wrap = 0;
    for (i = 0; i < n && GROUP[g].pg[i] != ui.page; i++)
        ;
    if (i == n) {
        set_page(GROUP[g].pg[back ? n - 1 : 0]);
        wrap = back;
    } else if (!back && ui.row + 1 < nrows()) {
        ui.row++;
    } else if (back && ui.row > 0) {
        ui.row--;
    } else {
        set_page(GROUP[g].pg[(i + (back ? n - 1 : 1)) % n]);
        wrap = back;
    }
    if (wrap) /* backwards onto a page: its last */
        ui.row = (uint8_t)(nrows() - 1);
    app_note("PAGE", view_name(ui.page, ui.row));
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
    if (ui.under_perf) { /* a latched PERFORM was under the layer let go: it is back, its punch-ins never stopped */
        ui.under_perf = 0;
        ui.layer = LY_PERF;
        ui.latch = 1;
    }
}
/* another layer over a latched PERFORM: PERFORM waits under it (its punch-ins go on), else the old layer ends */
static void layer_leave(void)
{
    if (ui.layer == LY_PERF && ui.latch) {
        ui.under_perf = 1;
        ui.layer = LY_NONE;
        ui.latch = 0;
    } else if (ui.layer != LY_NONE)
        layer_end();
}
static void held_end(void);
static void layer_begin(int ly)
{
    ui.pat_hold = -1;
    if (ly == LY_MACH) /* the page of the machine the track plays */
        ui.mach_pg = (uint8_t)(cur_machine() > 0 && mach_pg_of(cur_machine()));
    ui.layer = (uint8_t)ly;
    ui.lay_used = 0;
    ui.lay_t0 = plat_ms();
    held_end();
    ui.redraw = 1;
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
        const tb_step_t *s = &cur_trk()->st[step];
        int ak = ui.page == PG_SEQ && ui.trk >= 2 ? ui.akeys : AK_TRIG;
        if (!ui.held_used && ak != AK_TRIG) { /* 303 KEYS: the key sets the step's accent or slide (and its trig) */
            int fl = ak == AK_ACC ? SF_ACCENT : SF_SLIDE, on = !(s->flags & fl);
            if (on && !(s->flags & SF_TRIG))
                tb_set_step(&eng, ui.trk, step, SFLD_TRIG, 1.0f);
            tb_set_step(&eng, ui.trk, step, ak == AK_ACC ? SFLD_ACCENT : SFLD_SLIDE, on ? 1.0f : 0.0f);
            app_say(ak == AK_ACC ? "ACCENT" : "SLIDE", on ? "ON" : "OFF");
        } else if (!ui.held_used)
            tb_set_step(&eng, ui.trk, step, SFLD_TRIG, (s->flags & SF_TRIG) ? 0.0f : 1.0f);
        else if (ui.page == PG_SEQ) { /* its values edited: the SEQ page keeps it a second longer (a late turn) */
            ui.linger = (int8_t)step;
            ui.linger_until = plat_ms() + 1000u;
        }
        held_end();
    }
}

/* the PERFORM layer's white keys: all held (their release ends them) */
#define PERF_N 12
static const char *const PERF_KEY[PERF_N] = {"CUT", "SLICE", "THROW", "BAND", "REPEAT", "FREEZE", "FILL", "MACRO", "LOOP 2", "LOOP 4", "LOOP 8", "TAPE"};
/* a PERFORM key's punch-in: white 1..6 the first six, white 12 TAPE STOP; -1 none */
static int perf_pi(int k) { return k < 6 ? k : (k == 11 ? PI_TAPE : -1); }
static void white_perf(int k, int down)
{
    if (k >= PERF_N)
        return;
    if (down)
        ui.perf_keys |= 1u << k;
    else if (!(ui.perf_keys >> k & 1u))
        return; /* pressed before the layer */
    else
        ui.perf_keys &= ~(1u << k);
    if (perf_pi(k) >= 0)
        tb_cmd(&eng, C_PUNCH, (uint8_t)perf_pi(k), 0, down ? 1.0f : 0.0f);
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
        app_note(perf_pi(k) >= 0 ? "PUNCH" : "HOLD", PERF_KEY[k]);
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
        /* onto a pattern with something in it: only on a second press within 2 s (the key blinks meanwhile) */
        if (tb_pattern_used(&eng.prj, k) && !(ui.copy_k == k && plat_ms() - ui.copy_t < 2000u)) {
            ui.copy_k = (int8_t)k;
            ui.copy_t = plat_ms();
            t[0] = 0;
            text_cat(t, n);
            text_cat(t, " HAS STEPS");
            app_say(t, "AGAIN: OVERWRITE");
            return;
        }
        ui.copy_k = -1;
        tb_cmd(&eng, C_PAT_COPY, 0, (uint16_t)k, 0); /* (the engine keeps the old one for SEL + HOME) */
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

static void clr_show(void);
static void select_track(int k)
{
    if (k == ui.trk)
        return;
    ui.trk = (uint8_t)k;
    ui.spage = 0;
    ui.browse = BR_NONE;
    ui.linger = -1; /* (the step edited last belongs to the track before) */
    ui.eu_rot = 0;
    ui.q_gest = 0; /* (EUCLID's next turn starts from this track's trigs) */
    held_end();
    app_say("TRACK", trk_label(k));
    if (ui.rec_clear) { /* ARP + REC held: the new target shown, the hold starts again */
        ui.rec_t0 = plat_ms();
        clr_show();
    }
}

/* black keys in GRID and PERFORM: 1..8 the track, 9..11 the Rumble's toggles (ARP and GLO held: 1..8 mutes, 9..11
 * the same toggles) */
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
    b = (const uint8_t *)eng.prj.scene; /* and the rest after the lock list: scenes, the chain, the motion lanes */
    n = (uint32_t)((const uint8_t *)(&eng.prj + 1) - b);
    for (i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}
static int prj_dirty(void)
{
    static uint32_t t;
    uint32_t now = plat_ms();
    if (now - t >= 500u || !t) {
        t = now | 1u;
        ui.hash_now = prj_hash();
        if (!ui.saved_hash && eng.cmd_r == eng.cmd_w && !eng.load_pending)
            ui.saved_hash = ui.hash_now; /* the project as it came up (loaded or the demo) is clean */
    }
    return ui.hash_now != ui.saved_hash;
}
/* changed since saved or loaded, now (not the half-second-old answer of prj_dirty): before a project is replaced */
static int prj_changed(void) { return ui.saved_hash && prj_hash() != ui.saved_hash; }
static int blink(void);
static int fast_blink(void) { return (plat_ms() / 100u) & 1u; }
/* black 9..11: SEND CUT, RETURN MUTE, FREEZE lit when on, dim when off (in every layer that has them) */
static void rumble_toggles(uint32_t *lk, uint32_t *dk)
{
    static const uint8_t BK[11] = PLAT_BLACK_KEYS;
    static const int16_t ID[3] = {R_SENDCUT, R_MUTE, R_FREEZE};
    int i;
    for (i = 0; i < 3; i++)
        if (tb_param_get(&eng, 0, ID[i]) > 0.5f)
            *lk |= 1u << BK[8 + i];
        else
            *dk |= 1u << BK[8 + i];
}
static void lights(uint32_t btn)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    uint32_t lk = 0, dk = 0, lb = 0, db = 0, k;
    int pos = tb_track_pos(&eng, ui.trk), g;
    if (ui.layer == LY_MACH) {
        for (k = 0; k < 16u; k++) {
            int m = mach_of_key((int)k, -1), rm = rmach_of_key((int)k);
            if (rm >= 0) {
                if (rm == (int)tb_param_get(&eng, 0, R_MACH))
                    lk |= 1u << WK[k];
                else
                    dk |= 1u << WK[k];
                continue;
            }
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
        for (k = 0; k < PERF_N; k++) { /* on lit; waiting for its sixteenth (or its release for the one) blinking */
            int pi = perf_pi((int)k);
            if (pi < 0)
                continue;
            if ((eng.pi_pend_on[pi] || eng.pi_pend_off[pi]) ? blink() : eng.pi_on[pi])
                lk |= 1u << WK[k];
            else
                dk |= 1u << WK[k];
        }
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
        rumble_toggles(&lk, &dk);
        lb |= 1u << B_GLO;
    } else if (ui.layer == LY_SONG) { /* white: the playing pattern lit, the one queued blinking, the used ones dim */
        for (k = 0; k < TB_NPAT; k++)
            if (k == eng.prj.cur_pat || (eng.pat_pend && k == eng.pat_next && blink()) ||
                ((int)k == ui.copy_k && plat_ms() - ui.copy_t < 2000u && fast_blink()))
                lk |= 1u << WK[k];
            else if (ui.pat_used >> k & 1u)
                dk |= 1u << WK[k];
        rumble_toggles(&lk, &dk);
        for (k = 0; k < TB_NTRK; k++) /* black: the tracks that sound */
            if (!eng.prj.mute[k] && has_content((int)k))
                lk |= 1u << BK[k];
            else if (has_content((int)k))
                dk |= 1u << BK[k];
        lb |= 1u << B_ARP;
    } else if (ui.grid) { /* the trigs lit (303 KEYS: the accents or slides); the playhead dim on an empty step, dark on a trig */
        int ak = ui.page == PG_SEQ && ui.trk >= 2 ? ui.akeys : AK_TRIG, fl = ak == AK_ACC ? SF_ACCENT : ak == AK_SLIDE ? SF_SLIDE : SF_TRIG;
        for (k = 0; k < 16u; k++) {
            int s = ui.spage * 16 + (int)k, trig = s < trk_len() && (cur_trk()->st[s].flags & fl);
            if (eng.playing && s == pos)
                dk |= trig ? 0u : 1u << WK[k];
            else if (trig)
                lk |= 1u << WK[k];
        }
    }
    if (ui.layer == LY_MACH || ui.layer == LY_SONG || ui.layer == LY_MUTE) {
        ; /* (their keys, above) */
    } else if (ui.layer != LY_NONE || ui.grid) { /* black: the tracks, the Rumble's toggles */
        lk |= 1u << BK[ui.trk];
        for (k = 0; k < TB_NTRK; k++)
            if (k != ui.trk && !eng.prj.mute[k] && has_content((int)k))
                dk |= 1u << BK[k];
        rumble_toggles(&lk, &dk);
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
    if (ui.liverec || ui.rec_clear) { /* blinking: live recording, or REC held to clear a pattern */
        if (blink())
            lb |= 1u << B_REC;
    } else if (ui.grid) /* dim: GRID (an edit mode, not a recording) */
        db |= 1u << B_REC;
    if (eng.playing)
        lb |= 1u << B_PLAY;
    if (ui.save_pend ? fast_blink() : (prj_dirty() && blink())) /* unsaved: SAVE blinks; waiting for the stop: fast */
        lb |= 1u << B_SAVE;
    if (ui.browse && MS_BEFORE(plat_ms(), ui.browse_until) && blink()) /* a PRESET choice armed: OCT+ loads, OCT- keeps */
        lb |= 1u << B_OCTUP | 1u << B_OCTDN;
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

/* PRESET's choice dropped (any other control than OCT+ / OCT- / SEL / PRESET): its name goes with it */
static void browse_cancel(void)
{
    if (!ui.browse)
        return;
    ui.browse = BR_NONE;
    if (ui.msg_until == ui.browse_until)
        ui.msg_until = plat_ms();
}
/* the PRESET choice armed: the name stays in the header until OCT+ loads it, OCT- keeps the old or 4 s pass */
static void browse_arm(int kind, int v, const char *name)
{
    ui.browse = (uint8_t)kind;
    ui.browse_v = (int16_t)v;
    ui.browse_until = plat_ms() + 4000u;
    app_say(name, "OCT+ LOAD  OCT- KEEP");
    ui.msg_until = ui.browse_until;
}
static int mute_q(void)
{
    int q = (int)(tb_param_get(&eng, 0, MUTE_Q) + 0.5f);
    return q == 0 ? Q_NOW : (q == 1 ? Q_BEAT : Q_BAR);
}
static void do_save(int autosave)
{
    int r = project_save();
    ui.save_pend = 0;
    if (r == 0) {
        ui.saved_hash = prj_hash();
        ui.save_fail = 0;
        ui.init_undo = 0; /* (the slot holds this one now) */
        app_say(autosave ? "SAVED" : "SAVE", autosave ? "AUTOSAVE" : "DONE");
    } else { /* no autosave again until the project changes (each try stops the sound) */
        ui.save_fail = 1;
        ui.fail_hash = prj_hash();
        app_say(autosave ? "AUTOSAVE FAILED" : "SAVE FAILED", r == -1 ? "TOO BIG: CLEAR PATTERNS" : "FLASH WRITE");
    }
}

/* the motion lane of a knob's parameter (where it acts), -1 none */
static int mot_lane(int id)
{
    int k, t = id >= TB_G0 ? 0xFF : ptrk(id);
    for (k = 0; k < TB_NMOT; k++)
        if (eng.prj.mot[k].used && eng.prj.mot[k].trk == (uint8_t)t && eng.prj.mot[k].id == (uint8_t)id)
            return k;
    return -1;
}

static int slen(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}
/* the pattern chain as text: "1x4 3x8 .." (the project's) */
static void chain_text(char *t, int max)
{
    int k;
    t[0] = 0;
    for (k = 0; k < TB_NCHAIN && eng.prj.chain[k].bars && slen(t) + 7 < max; k++) {
        char n[8];
        int_text(eng.prj.chain[k].pat + 1, n);
        text_cat(t, k ? " " : "");
        text_cat(t, n);
        text_cat(t, "x");
        int_text(eng.prj.chain[k].bars, n);
        text_cat(t, n);
    }
}
/* one more link: the same pattern again lengthens the last link by 4 bars, another adds a link of 4 */
static void chain_put(int p)
{
    int n = ui.chain_n;
    if (n && ui.chain_pat[n - 1] == p) {
        ui.chain_bars[n - 1] = (uint8_t)(ui.chain_bars[n - 1] + 4 > 64 ? 64 : ui.chain_bars[n - 1] + 4);
        tb_cmd(&eng, C_CHAIN, (uint8_t)(n - 1), (uint16_t)(p | ui.chain_bars[n - 1] << 8), 0);
        return;
    }
    if (n >= TB_NCHAIN)
        return;
    ui.chain_pat[n] = (uint8_t)p;
    ui.chain_bars[n] = 4;
    tb_cmd(&eng, C_CHAIN, (uint8_t)n, (uint16_t)(p | 4 << 8), 0);
    ui.chain_n = (uint8_t)(n + 1);
    if (n + 1 < TB_NCHAIN)
        tb_cmd(&eng, C_CHAIN, (uint8_t)(n + 1), 0, 0); /* the links after it cleared */
}
static void chain_add(int w)
{
    char t[24], b[24];
    int k;
    if (ui.chain_new) { /* a new chain: the held pattern its first link */
        ui.chain_new = 0;
        ui.chain_n = 0;
        chain_put(ui.pat_hold);
    }
    chain_put(w);
    tb_set_param(&eng, -1, PAT_CHAIN, 1.0f);
    t[0] = 0; /* (the engine has the links only after the render: the text from the UI's copy) */
    for (k = 0; k < ui.chain_n && slen(t) + 7 < 23; k++) {
        int_text(ui.chain_pat[k] + 1, b);
        text_cat(t, k ? " " : "");
        text_cat(t, b);
        text_cat(t, "x");
        int_text(ui.chain_bars[k], b);
        text_cat(t, b);
    }
    app_say("CHAIN", t);
    ui.lay_used = 1;
}

/* the project replaced by slot sl's (-1: a new, empty one). The engine silenced first: PANIC applied (the render
 * drains the queue; a MIDI start queued before it shows as playing then), because the parse writes the project the
 * render reads. 0 done; -2 playing; else the parse's error (nothing changed) */
static int project_replace(int sl)
{
    uint32_t t0 = plat_ms(), n;
    int err;
    tb_cmd(&eng, C_PANIC, 0, 0, 0);
    for (n = 0; eng.cmd_r != eng.cmd_w && n < 1000000u && plat_ms() - t0 < 100u; n++)
        ; /* (the simulator renders between the main loop's steps: there it just runs out) */
    if (eng.playing)
        return -2;
    err = sl >= 0 ? project_load(sl)
          : sl == -3 ? tb_project_parse(&eng, DEMO_ACID, sizeof DEMO_ACID - 1u) /* (slot 2 empty: the acid demo) */
                     : tb_project_parse(&eng, EMPTY_PRJ, sizeof EMPTY_PRJ - 1u);
    if (err)
        return err;
    tb_cmd(&eng, C_LOAD, 0, 0, 0);
    ui.saved_hash = 0; /* (the project as it came up is clean) */
    ui.save_fail = 0;
    ui.chain_n = 0;
    ui.init_undo = 0;
    ui.spage = 0;
    ui.linger = -1;
    ui.browse = BR_NONE;
    ui.copy_k = -1;
    ui.pat_hold = -1;
    ui.clip = 0; /* (a copied track of the project before) */
    held_end();
    return 0;
}

/* another project slot: stopped only (the flash stops the sound); this one saved first if it changed */
static void slot_switch(int v)
{
    char t[8] = {'S', 'L', 'O', 'T', ' ', 0, 0, 0};
    int used = slot_used(v), r;
    t[5] = (char)('1' + v);
    if (v == slot_now) {
        app_say(t, "PLAYS ALREADY");
        return;
    }
    if (eng.playing) {
        app_say(t, "STOP FIRST");
        return;
    }
    if (prj_changed()) {
        r = project_save();
        if (r != 0) {
            app_say("SLOT", r == -1 ? "TOO BIG: NOT SAVED" : "SAVE FAILED: STAYED");
            return;
        }
    }
    r = project_replace(used ? v : (v == 1 ? -3 : -1));
    if (r != 0) {
        app_say(t, r == -2 ? "STOP FIRST" : "DAMAGED: NOT LOADED");
        return;
    }
    slot_now = (uint8_t)v;
    slot_remember();
    app_say(t, used ? "LOADED" : (v == 1 ? "EMPTY: THE ACID DEMO" : "EMPTY: A NEW PROJECT"));
}

/* INIT ALL: a new project in this slot, stopped; the one before saved first if it changed, so that SEL + HOME can
 * load it back until the new one is changed or saved (then the slot holds the new one) */
static void init_all(void)
{
    int r;
    if (eng.playing) {
        app_say("INIT ALL", "STOP FIRST");
        return;
    }
    if (prj_changed()) {
        r = project_save();
        if (r != 0) {
            app_say("INIT ALL", r == -1 ? "TOO BIG: NOT DONE" : "SAVE FAILED");
            return;
        }
    }
    r = project_replace(-1);
    if (r != 0) {
        app_say("INIT ALL", "STOP FIRST");
        return;
    }
    ui.init_undo = (uint8_t)slot_used(slot_now);
    app_say("INIT ALL", ui.init_undo ? "SEL+HOME: OLD BACK" : "NEW PROJECT");
}
/* SEL + HOME after INIT ALL (nothing changed since): the project before it, from its slot */
static void init_all_undo(void)
{
    int r;
    if (eng.playing) { /* (the way back stays: stop, then SEL + HOME) */
        app_say("INIT ALL", "STOP FIRST");
        return;
    }
    r = project_replace(slot_now);
    if (r != 0) {
        if (r != -2)
            ui.init_undo = 0;
        app_say("INIT ALL", r == -2 ? "STOP FIRST" : "OLD ONE DAMAGED");
        return;
    }
    app_say("INIT ALL", "TAKEN BACK");
}

/* ARP + REC held: CLEAR / INIT; PRESET (REC still held) chooses, the hold does it (the header holds ~27 characters) */
enum { CL_PAT = 0, CL_TRK, CL_LOCKS, CL_SOUND, CL_PINIT, CL_COPY, CL_PASTE, CL_ALL, CL_N };
static const char *const CL_NAME[CL_N] = {"CLEAR PATTERN", "CLEAR TRACK", "CLEAR LOCKS", "INIT SOUND", "INIT PATTERN",
                                          "COPY TRACK", "PASTE TRACK", "INIT ALL"};
static const char *const CL_DONE[CL_N] = {"CLEARED", "CLEARED", "NO LOCKS", "SOUND NEW", "AS NEW", "COPIED", "PASTED", ""};
/* what it works on: the playing pattern (P01) or the selected track (T1..T8) */
static void clr_target(char *t)
{
    if (ui.clr_op == CL_PAT || ui.clr_op == CL_PINIT) {
        pat_text(t, eng.prj.cur_pat);
    } else if (ui.clr_op == CL_ALL) {
        t[0] = 0;
    } else {
        t[0] = 'T';
        t[1] = (char)('1' + ui.trk);
        t[2] = 0;
    }
}
static void clr_show(void)
{
    char t[24], n[4];
    t[0] = 0;
    text_cat(t, CL_NAME[ui.clr_op]);
    clr_target(n);
    if (n[0]) {
        text_cat(t, " ");
        text_cat(t, n);
    }
    app_say(t, ui.clr_op == CL_ALL ? "HOLD 2S" : "HOLD 1S");
    ui.msg_until = plat_ms() + 4000u;
}
static void clr_do(void)
{
    char n[4], t[24];
    if (ui.clr_op == CL_ALL) {
        init_all();
        return;
    }
    if (ui.clr_op == CL_COPY) { /* (the track as it is when pasted: the copy is where it is, not a snapshot) */
        ui.clip = (uint16_t)(0x100u | (uint32_t)eng.prj.cur_pat << 3 | (uint32_t)ui.trk);
    } else if (ui.clr_op == CL_PASTE) {
        if (!ui.clip) {
            app_say("PASTE TRACK", "COPY ONE FIRST");
            return;
        }
        undo_mark();
        tb_cmd(&eng, C_TRK_PASTE, ui.trk, (uint16_t)(ui.clip & 0xFFu), 0);
    } else {
        undo_mark();
    }
    if (ui.clr_op == CL_COPY || ui.clr_op == CL_PASTE)
        ;
    else if (ui.clr_op == CL_PAT)
        tb_cmd(&eng, C_PAT_CLEAR, 0, TB_PAT_NOW, 0);
    else if (ui.clr_op == CL_TRK || ui.clr_op == CL_LOCKS)
        tb_cmd(&eng, C_TRK_CLEAR, ui.trk, ui.clr_op == CL_TRK ? TC_STEPS : TC_LOCKS, 0);
    else if (ui.clr_op == CL_SOUND)
        tb_cmd(&eng, C_TRK_INIT, ui.trk, 0, 0);
    else
        tb_cmd(&eng, C_PAT_INIT, 0, TB_PAT_NOW, 0);
    clr_target(n);
    t[0] = 0;
    text_cat(t, n);
    text_cat(t, " ");
    text_cat(t, CL_DONE[ui.clr_op]);
    app_say(t, ui.clr_op == CL_COPY ? "PASTE: ON ANOTHER" : "SEL+HOME UNDO");
}

static void input(void)
{
    uint32_t keys = plat_keys(), btn = plat_buttons(), k, now = plat_ms(), pkt;
    int32_t e, enc[7];
    int sel = (btn >> B_SEL) & 1u, port, any_enc = 0, j;
    static int was_playing;
    /* MIDI (USB, TRS), here in the main loop: the command queue has one producer. Start / stop; notes 36..43 play
     * tracks 1..8 (the note's own pitch: 36), velocity over 100 accented; their note-offs close the gate */
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        int ext = tb_param_get(&eng, 0, CLK_IN) > 0.5f;
        if (st == 0xF8u) { /* a clock tick (CLK IN): its spacing and how long ago it landed (a clock never stops an autosave) */
            static uint32_t last;
            static uint8_t have;
            uint32_t t = plat_midi_in_t24(), age = (plat_ticks24() - t) / PLAT_TICKS_PER_US / 10u;
            float iv = have ? (float)(t - last) / (float)PLAT_TICKS_PER_US * 1e-6f : 0.0f;
            last = t;
            have = 1;
            if (ext)
                tb_cmd(&eng, C_CLOCK, 0, (uint16_t)(age > 65535u ? 65535u : age), iv > 0.25f ? 0.0f : iv);
            continue;
        }
        if (st == 0xFAu || st == 0xFBu || st == 0xFCu || (st & 0xE0u) == 0x80u)
            ui.act_t = now; /* transport and notes: playing from outside, no autosave under it (not Active Sensing) */
        if (st == 0xFAu || st == 0xFBu) /* start, continue: with CLK IN on the next tick (continue: at the song position) */
            tb_cmd(&eng, ext ? C_EXT_START : C_PLAY, 0, (uint16_t)(st == 0xFBu), 0);
        else if (st == 0xF2u)
            tb_cmd(&eng, C_SPP, 0, (uint16_t)(d1 | (d2 & 0x7Fu) << 7), 0);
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
    /* the encoders first: a knob turned while FX / ARP / EDIT / GLO is down makes it the layer at once */
    for (j = 0; j < 7; j++)
        any_enc |= (enc[j] = plat_enc(EN_SELECT + j)) != 0;
    /* a held FX / ARP / EDIT / GLO becomes its layer after 300 ms, or at once with a key (unless keys were sounding
     * when it went down: then the next key still plays) or a knob (a latched PERFORM waits under it) */
    if (ui.lay_pend && (now - ui.lay_t0 >= 300u || ((keys & ~ui.keys) && !ui.lay_busy) || any_enc ||
                        (ui.lay_pend == LY_SONG && (btn & ~ui.btn & (1u << B_REC | 1u << B_OCTUP | 1u << B_OCTDN))) ||
                        (ui.lay_pend == LY_MACH && (btn & ~ui.btn & (1u << B_OCTUP | 1u << B_OCTDN))))) {
        layer_leave();
        layer_begin(ui.lay_pend);
        ui.lay_pend = 0;
        keys_release_all();
    }
    if (ui.linger >= 0 && ui.held < 0 && (!MS_BEFORE(now, ui.linger_until) || ui.page != PG_SEQ)) { /* the lingering step gone */
        ui.linger = -1;
        if (ui.held < 0 && (ui.row >= nrows() || ui.page == PG_SEQ))
            ui.row = 0; /* (the step's rows gone: the track's first, never EUCLID under a knob by chance) */
        ui.redraw = 1;
    }
    if (ui.rec_clear && (ui.layer != LY_SONG || !(btn >> B_REC & 1u))) { /* ARP + REC let go too early: nothing */
        ui.rec_clear = 0;
        app_say(CL_NAME[ui.clr_op], "NOT DONE: HOLD");
    } else if (ui.rec_clear && now - ui.rec_t0 >= (ui.clr_op == CL_ALL ? 2000u : 1000u)) { /* held: done (undoable) */
        ui.rec_clear = 0;
        clr_do();
    }
    if (ui.init_undo && ui.saved_hash && prj_dirty()) /* the new project changed: the old one is no longer kept */
        ui.init_undo = 0;
    { /* another pattern plays (a switch, the chain, an undo, a load): a held step ends there (its release toggles
       * nothing in the new one), the step page stays inside the track's length */
        static uint8_t pat_was = 0xFF;
        if (eng.prj.cur_pat != pat_was) {
            if (pat_was != 0xFF) {
                held_end();
                ui.linger = -1;
            }
            pat_was = eng.prj.cur_pat;
        }
        if (!(btn >> B_SEQ & 1u) && ui.spage && ui.spage * 16 >= trk_len())
            ui.spage = (uint8_t)((trk_len() - 1) / 16);
    }
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        int down = (keys & bit) && !(ui.keys & bit), up = !(keys & bit) && (ui.keys & bit);
        int w = white_index((int)k), b = black_index((int)k);
        if (!down && !up)
            continue;
        if (down)
            browse_cancel();
        if (up && ui.key_trk[k] != 0xFF) { /* a sounding key: its note ends, whatever the mode is now */
            key_play((int)k, 0, 0);
            continue;
        }
        if (up && w >= 0 && (ui.perf_keys >> w & 1u)) { /* a PERFORM key: its punch-in ends, whatever layer is up now */
            white_perf(w, 0);
            continue;
        }
        if (down && sel)
            ui.sel_used = 1; /* (SEL with a key: a combination, its release no page step) */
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
                    int q = mute_q();
                    for (j = 0; j < TB_NTRK; j++)
                        tb_cmd(&eng, C_MUTE, (uint8_t)j, (uint16_t)q, 0.0f);
                    app_say("ALL TRACKS", "BACK IN");
                } else if (b >= TB_NTRK) { /* black 9..11: the Rumble's toggles, as everywhere */
                    black(b);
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
                    if (down && !sel && ui.pat_hold >= 0 && w != ui.pat_hold && w < TB_NPAT) {
                        chain_add(w); /* a pattern key held, another tapped: the chain */
                    } else if (down) {
                        white_pat(w, sel);
                        if (!sel && w < TB_NPAT) {
                            ui.pat_hold = (int8_t)w;
                            ui.chain_new = 1;
                        }
                    } else if (w == ui.pat_hold) {
                        ui.pat_hold = -1;
                    }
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
        if (down && k != B_OCTUP && k != B_OCTDN && k != B_SEL)
            browse_cancel();
        if (k == B_SEL) {
            if (down)
                ui.sel_used = 0;
            else if (!ui.sel_used && ui.layer == LY_NONE && !ui.lay_pend) /* SEL alone: the group's next page */
                group_tap(group_of_page(ui.page), 0);
            continue;
        }
        if (sel && down)
            ui.sel_used = 1;
        if (k == B_REC && ui.layer == LY_SONG) { /* in the PATTERN layer: REC held 1 s clears (PRESET: what) */
            if (down) {
                ui.lay_used = 1;
                ui.rec_used = 1; /* (its release, after ARP's, is no GRID tap) */
                ui.rec_clear = 1;
                ui.rec_t0 = now;
                ui.clr_op = CL_PAT;
                clr_show();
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
                    ui.lay_busy = 0;
                    for (j = 0; j < NKEYS; j++) /* keys sounding (KEYS): a key now plays on, it makes no layer */
                        ui.lay_busy |= ui.key_trk[j] != 0xFF;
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
        if (k == B_HOME && sel) { /* SEL + HOME: a waiting scene / recall called off, else undo (again: redo) */
            ui.sel_used = 1;
            if (ui.init_undo && !eng.scene_pend && !eng.recall_pend && (!ui.saved_hash || prj_hash() == ui.saved_hash)) {
                init_all_undo();
                continue;
            }
            if (eng.scene_pend || eng.recall_pend)
                app_say("CALLED OFF", eng.scene_pend ? "THE SCENE" : "THE RECALL");
            else
                app_say("UNDO", eng.undo_ok ? "AGAIN: FURTHER BACK" : "NOTHING TO UNDO");
            tb_cmd(&eng, C_UNDO, 0, 0, 0);
            continue;
        }
        if (k == B_LFO && sel) {
            tb_cmd(&eng, C_AB, 0, (uint16_t)!eng.ab_now, 0);
            app_say(eng.ab_now ? "SHAPE A" : "SHAPE B", (int)(tb_param_get(&eng, 0, SH_QUANT) + 0.5f) && eng.playing ? "QUEUED" : "NOW");
            continue;
        }
        if (k == B_SEQ)
            ui.seq_marked = 0; /* a new SEQ hold: its shifts one undo */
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
                char t[12], e2[4];
                ui.spage = (uint8_t)(k == B_OCTUP ? (ui.spage < 3 ? ui.spage + 1 : 3) : (ui.spage ? ui.spage - 1 : 0));
                int_text(ui.spage * 16 + 1, t);
                text_cat(t, "-");
                int_text(ui.spage * 16 + 16, e2);
                text_cat(t, e2);
                app_say("STEPS", t);
            } else if (ui.layer == LY_SONG) { /* the PATTERN layer: OCT- recall, SEL + OCT+ the snapshot stored */
                ui.lay_used = 1;
                if (k == B_OCTDN) {
                    int was = eng.recall_pend;
                    if (!was)
                        undo_mark();
                    tb_cmd(&eng, C_RECALL, 0, 0, 0); /* (again before it lands: called off) */
                    app_say("RECALL", !eng.snap->valid ? "NO SNAPSHOT" : (was ? "CALLED OFF" : when_text(SN_Q)));
                } else if (!sel) { /* storing needs SEL: a slip must not overwrite the way home */
                    app_say("SNAPSHOT", "SEL + OCT+ STORES");
                } else {
                    tb_cmd(&eng, C_SNAP, 0, 0, 0);
                    app_say("SNAPSHOT", "STORED");
                }
            } else if (ui.layer == LY_MACH) { /* EDIT held: OCT+ / OCT- the machines' second / first page */
                ui.lay_used = 1;
                ui.mach_pg = (uint8_t)(k == B_OCTUP);
                ui.redraw = 1;
            } else if (sel && k == B_OCTUP && ui.held < 0 && !(ui.browse && MS_BEFORE(now, ui.browse_until))) {
                /* SEL + OCT+: redo (forward again after undos; not while a PRESET choice waits for its OCT+) */
                ui.sel_used = 1;
                app_say("REDO", eng.redo_ok ? "SEL+HOME: BACK AGAIN" : "NOTHING TO REDO");
                tb_cmd(&eng, C_REDO, 0, 0, 0);
            } else if (ui.browse && MS_BEFORE(now, ui.browse_until)) { /* a PRESET choice: OCT+ loads it, OCT- drops it */
                if (k == B_OCTUP) {
                    if (ui.browse == BR_SLOT) {
                        slot_switch(ui.browse_v);
                    } else if (ui.browse == BR_PAT) {
                        white_pat(ui.browse_v, 0);
                    } else {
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
        case B_SAVE:
            if (eng.playing) { /* the flash stops the sound while it writes: at the stop (SAVE blinks fast till then) */
                ui.save_pend = (uint8_t)!ui.save_pend;
                app_say("SAVE", ui.save_pend ? "AT THE STOP" : "CALLED OFF");
                break;
            }
            do_save(0);
            break;
        default: break;
        }
    }
    if (was_playing && !eng.playing && ui.save_pend) /* stopped: the save that waited */
        do_save(0);
    was_playing = eng.playing;
    if ((e = enc[EN_SELECT - EN_SELECT]) != 0) {
        browse_cancel();
        if (sel) { /* SEL + SELECT: the tempo in tenths (GLOBAL row 2: whole BPM) */
            ui.sel_used = 1;
            turn_param(G_TEMPO, e, 1);
        } else {
            int t = ((int)ui.trk + (e > 0 ? 1 : TB_NTRK - 1)) % TB_NTRK;
            select_track(t);
        }
        ui.lay_used = 1;
    }
    if ((e = enc[EN_ALGO - EN_SELECT]) != 0) {
        browse_cancel();
        if (sel)
            ui.sel_used = 1;
        if (ui.held >= 0) { /* a held step: its trig condition (as JUNGLE OS) */
            q_turn(Q_COND, e);
        } else if ((btn >> B_SEQ & 1u) && ui.layer == LY_NONE) { /* SEQ held + ALGO: the track's steps shifted */
            int n = e > 0 ? (int)e : -(int)e;
            if (!ui.seq_marked) {
                undo_mark();
                ui.seq_marked = 1;
            }
            while (n--)
                tb_cmd(&eng, C_TRK_SHIFT, ui.trk, e > 0 ? TS_RIGHT : TS_LEFT, 0);
            app_pop("SHIFT", e > 0 ? "RIGHT" : "LEFT");
            ui.pop_help = "SEQ HELD: ALGO SHIFTS, PRESET REVERSES (SEL+HOME UNDO)";
        } else if (ui.layer != LY_NONE) {
            ;
        } else { /* the button's pages, one a detent */
            int n = e > 0 ? (int)e : -(int)e;
            while (n--)
                group_tap(group_of_page(ui.page), e < 0);
        }
        ui.lay_used = 1;
        ui.redraw = 1;
    }
    if ((e = enc[EN_PRESET - EN_SELECT]) != 0) {
        int dir = e > 0 ? 1 : -1;
        if (sel)
            ui.sel_used = 1;
        if (ui.held >= 0) { /* a held step: its note */
            q_turn(Q_NOTE, e);
        } else if (ui.rec_clear) { /* ARP + REC held: what CLEAR / INIT does (the hold starts again) */
            ui.clr_op = (uint8_t)((ui.clr_op + CL_N + dir) % CL_N);
            ui.rec_t0 = now;
            clr_show();
        } else if ((btn >> B_SEQ & 1u) && ui.layer == LY_NONE) { /* SEQ held + PRESET: the track reversed */
            if (!ui.seq_marked) {
                undo_mark();
                ui.seq_marked = 1;
            }
            tb_cmd(&eng, C_TRK_SHIFT, ui.trk, TS_REVERSE, 0);
            app_pop("REVERSE", "THE TRACK BACKWARDS");
            ui.pop_help = "SEQ HELD: ALGO SHIFTS, PRESET REVERSES (SEL+HOME UNDO)";
        } else if (ui.layer != LY_NONE) {
            ; /* (the machine is not changed under a layer's screen) */
        } else if (ui.page == PG_SHAPER) { /* a curve preset chosen, not yet loaded */
            int v = ui.browse == BR_SHAPE ? (ui.browse_v + SHP_COUNT + dir) % SHP_COUNT : ui.preset;
            browse_arm(BR_SHAPE, v, tb_curve_preset_name(v));
        } else if (ui.page == PG_RUMBLE || ui.page == PG_ROUTE || ui.page == PG_RMACH) { /* a Rumble preset chosen, not yet loaded */
            int v = ui.browse == BR_RUMBLE ? (ui.browse_v + TB_RPRESETS + dir) % TB_RPRESETS : ui.rpreset;
            browse_arm(BR_RUMBLE, v, tb_rumble_preset_name(v));
        } else if (ui.page == PG_SONG) { /* a pattern chosen, not yet switched to: OCT+ switches (by PAT Q) */
            char t[12], n[4];
            int v = (ui.browse == BR_PAT ? ui.browse_v : (eng.pat_pend ? eng.pat_next : eng.prj.cur_pat)) + dir;
            v = v < 0 ? TB_NPAT - 1 : v % TB_NPAT;
            pat_text(n, v);
            t[0] = 0;
            text_cat(t, "PATTERN ");
            text_cat(t, n + 1);
            browse_arm(BR_PAT, v, t);
        } else if (ui.page == PG_GLOBAL) { /* a project slot chosen: OCT+ switches to it (stopped; this one saved first) */
            char t[16];
            int v = ((ui.browse == BR_SLOT ? ui.browse_v : slot_now) + dir + APP_NSLOT) % APP_NSLOT;
            t[0] = 0;
            text_cat(t, "SLOT ");
            t[5] = (char)('1' + v);
            t[6] = 0;
            text_cat(t, v == slot_now ? " (THIS)" : (slot_used(v) ? "" : " (EMPTY)"));
            browse_arm(BR_SLOT, v, t);
        } else if (ui.trk == TRK_RUMBLE) { /* the RUMBLE lane: the Rumble presets, each with its machine */
            int v = ui.browse == BR_RUMBLE ? (ui.browse_v + TB_RPRESETS + dir) % TB_RPRESETS : ui.rpreset;
            browse_arm(BR_RUMBLE, v, tb_rumble_preset_name(v));
        } else { /* a machine chosen, not yet loaded: one stray detent never replaces a sound */
            int v = next_machine(ui.browse == BR_MACH ? ui.browse_v : cur_machine(), (int)e, sel);
            browse_arm(BR_MACH, v, tb_machine_desc(v)->label);
        }
        ui.lay_used = 1;
    }
    for (k = 0; k < 4u; k++)
        if ((e = enc[EN_K1 - EN_SELECT + (int)k]) != 0) {
            int id = ui.layer == LY_PERF ? PERF_K[k] : (ui.layer == LY_SONG ? SONG_K[k] : ui.layer == LY_MACH ? mach_k((int)k) :
                     ui.layer == LY_MUTE ? MUTE_K[k] : page_id(ui.row, (int)k));
            browse_cancel();
            if (id != NONE && ui.held >= 0 && (btn >> B_REC & 1u) && id < Q_LEN) {
                /* a step held + REC held + a knob: just that knob's lock off (REC's release then clears nothing) */
                float v;
                ui.rec_used = 1;
                ui.held_used = 1;
                if (tb_lock_get(&eng.prj, eng.prj.cur_pat, ui.trk, ui.held, id, &v)) {
                    undo_mark();
                    tb_cmd(&eng, C_LOCK_CLEAR, ui.trk, (uint16_t)ui.held, (float)id);
                    app_say("LOCK OFF", param_label(id));
                } else
                    app_say(param_label(id), "NO LOCK HERE");
            } else if (id != NONE && id < Q_LEN && ui.held < 0 && (btn >> B_REC & 1u) && mot_lane(id) >= 0) {
                /* REC held + a knob with a motion lane: the lane cleared */
                ui.rec_used = 1;
                tb_cmd(&eng, C_MOTION_CLEAR, id >= TB_G0 ? 0xFF : (uint8_t)ptrk(id), (uint16_t)id, 0);
                app_say("MOTION OFF", param_label(id));
            } else if (id != NONE) {
                turn_param(id, e, sel);
            }
            if (sel)
                ui.sel_used = 1;
            ui.lay_used = 1;
        }
    if (keys != ui.keys || btn != ui.btn || any_enc) {
        ui.redraw = 1;
        ui.act_t = now;
    }
    if (eng.playing || keys)
        ui.act_t = now; /* playing, or a key held (a drone, a ghost hit): no autosave under it */
    /* autosave (as JUNGLE OS / TONIC): stopped, hands off and the whole output silent for 3 s, the project changed;
     * after a failed save only once the project changed again */
    if (!eng.playing && now - ui.act_t > 3000u && eng.peak_l + eng.peak_r < 0.001f && prj_dirty() &&
        !(ui.save_fail && ui.hash_now == ui.fail_hash)) {
        do_save(1);
        ui.act_t = now;
    }
    ui.keys = keys;
    ui.btn = btn;
    lights(btn);
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------- draw --- */
/* the screen as a data sheet (oled.c, TONIC's primitives and fonts): the name big with the pattern's code and the
 * page's place at the right, the group's pages as tabs, four cells (name, value, the knob's number, the value as a bar
 * code), the meters at the left, the track's 16 steps as hex-numbered cells, the active track and the tempo at the
 * bottom; white, greys, one signal colour (orange) and cyan for the selection. Held buttons get the whole screen; a
 * turned knob shows its value big. */
#include "oled.c"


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
    int x = 118, k, pend = eng.recall_pend || eng.scene_pend;
    /* what is on that silences or waits: FREEZE, SEND CUT, RETURN MUTE, a queued mute, recall or scene, a queued
     * shape A/B */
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
    if (eng.ab_pend_set && blink())
        text_cat(right, eng.ab_pend ? ">B " : ">A ");
    if (right0)
        text_cat(right, right0);
    /* the data sheet's head: the name big at the left; at the right the pattern's code (P01; a queued one blinks in
     * the signal colour) over what is on and where the page stands (01>03); a rule under it */
    (void)ink;
    if (eng.pat_pend && blink()) {
        p[0] = (char)('0' + (eng.pat_next + 1) / 10);
        p[1] = (char)('0' + (eng.pat_next + 1) % 10);
    }
    {
        char pc[8] = {'P', p[0], p[1], 0};
        int wr = o_ws(right), wp = o_ws(pc);
        x = OW - (wr > wp ? wr : wp) - 1;
        o_ink = eng.pat_pend ? K_ACC : K_DIM;
        o_ts(OW - wp - 1, 0, pc, 1);
        o_ink = K_ACC;
        if (right[0])
            o_ts(OW - wr - 1, 5, right, 1);
    }
    for (k = 0; name[k] && k < 23 && (k + 1) * 6 - 1 <= x - 3; k++)
        n[k] = name[k];
    n[k] = 0;
    o_ink = K_FG;
    o_tm(0, 1, n, 1, 1);
    o_ink = K_LINE;
    h_rect(0, 19, HW, 1, 1);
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

/* the button's pages in order (their PG_* and row); returns how many, *cur the one shown */
#define NVIEW 16
static int group_views(uint8_t *vp, uint8_t *vr, int *cur)
{
    int g = group_of_page(ui.page), i, r, n = 0;
    *cur = 0;
    for (i = 0; i < GROUP[g].n; i++)
        for (r = 0; r < nrows_p(GROUP[g].pg[i]) && n < NVIEW; r++) {
            if (GROUP[g].pg[i] == ui.page && r == ui.row)
                *cur = n;
            vp[n] = GROUP[g].pg[i];
            vr[n++] = (uint8_t)r;
        }
    return n;
}
/* the tabs: the button's pages, the one shown inverted in the accent; more than fit: < and > at the ends */
static void o_tabs(void)
{
    uint8_t vp[NVIEW], vr[NVIEW];
    int cur, n = group_views(vp, vr, &cur), i, x, w, start = 0;
    for (;;) { /* the first tab: the one shown fits (with < before it) */
        for (w = start ? 6 : 0, i = start; i <= cur; i++)
            w += o_ws(view_name(vp[i], vr[i])) + 6;
        if (w <= OW - 6 || start == cur)
            break;
        start++;
    }
    x = 0;
    if (start) {
        o_ink = K_LINE;
        o_ts(0, 12, "<", 1);
        x = 6;
    }
    for (i = start; i < n; i++) {
        const char *t = view_name(vp[i], vr[i]);
        w = o_ws(t) + 4;
        if (x + w > (i + 1 < n ? OW - 6 : OW)) {
            o_ink = K_LINE;
            o_ts(OW - 4, 12, ">", 1);
            break;
        }
        if (i == cur) {
            o_ink = K_ACC;
            o_ts(x + 2, 12, t, 1);
            h_rect(2 * x + 4, 34, 2 * (w - 4) + 1, 2, 1);
        } else {
            o_ink = K_DIM;
            o_ts(x + 2, 12, t, 1);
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
    o_ink = K_LINE;
    o_vline(16, y0, h, 1);
    o_ink = K_FG;
}

/* a value in its cell, as a data sheet has it: a square frame, the name at the top, the value under it (big if it
 * fits; a lock in the signal colour), the knob's number (01..04) at the bottom and next to it the value as a bar code
 * (ten bars, the ones reached tall; a choice as n/N); the knob turned now framed in the signal colour */
static void o_slot(int id, int x, int y, int w, int active)
{
    char v[24], n[12], c[8];
    int locked, i, X = 2 * x, Y = 2 * y + 4, W = 2 * w - 4, H = 54, hot;
    float k;
    if (id == NONE || (id >= TP_M0 && id <= TP_M7 && tb_machine_desc(cur_machine())->p[id - TP_M0].label[0] == '-')) {
        o_ink = K_LINE;                              /* an empty slot: a dotted frame */
        for (i = 0; i < W; i += 3) { h_px(X + i, Y, 1); h_px(X + i, Y + H - 1, 1); }
        for (i = 0; i < H; i += 3) { h_px(X, Y + i, 1); h_px(X + W - 1, Y + i, 1); }
        o_ink = K_FG;
        return;
    }
    k = id_show(id, v, &locked);
    hot = active && ui.msg_pop && ui.acc_id == id && MS_BEFORE(plat_ms(), ui.msg_until);
    o_ink = hot ? K_ACC : K_LINE;
    h_frame(X, Y, W, H);
    text_n(n, param_label(id), 11);
    o_fitw(n, (W - 8) / 2);
    o_ink = active ? K_FG : K_DIM;
    o_ts_px(X + 4, (Y + 4) / 2, n, 1);
    o_ink = locked || hot ? K_ACC : K_FG;
    if (o_wm(v, 1) * 2 <= W - 8)
        o_tm(x + 2, (Y + 20) / 2, v, 1, 1);
    else {
        o_fitv(v, (W - 8) / 2);
        o_ts_px(X + 4, (Y + 22) / 2, v, 1);
    }
    o_num(c, x / w + 1, 2);                          /* the knob's number */
    o_ink = K_DIM;
    o_ts_px(X + 4, (Y + 42) / 2, c, 1);
    {
        const tb_param_desc_t *d = id < Q_LEN ? tb_param_desc(id) : 0;
        if (id >= Q_LEN || (d && (d->kind == PK_CONT || d->kind == PK_INT))) {
            int f = (int)(k * 10.0f + 0.5f), bx = X + 22;
            for (i = 0; i < 10; i++) {
                o_ink = i < f ? (hot ? K_ACC : K_FG) : K_LINE;
                if (i < f)
                    h_rect(bx + 3 * i, Y + 43, 2, 7, 1);
                else
                    h_rect(bx + 3 * i, Y + 47, 2, 3, 1);
            }
        } else if (d && d->kind != PK_BOOL && d->nchoices > 1) {
            int ci = (int)(k * (float)(d->nchoices - 1) + 0.5f);
            char m[4];
            c[0] = 0;
            int_text(ci + 1, c);
            text_cat(c, "/");
            int_text(d->nchoices, m);
            text_cat(c, m);
            o_ink = K_DIM;
            if (2 * o_ws(c) <= W - 28) /* (beside the knob's number, or left out) */
                o_ts_px(X + W - 4 - 2 * o_ws(c), (Y + 42) / 2, c, 1);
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
    if (eng.ab_pend_set && blink()) /* the other shape queued (SH QUANT) */
        o_ts(x + 8, y + 1, eng.ab_pend ? ">B" : ">A", 1);
    o_ink = K_FG;
}

/* ---- the picture under the page: what the page's four values do, over a bar of the song (a column per 1/12 step) ---- */
#define VZ_X 44  /* in pixels: the box (its inside: VZ_N columns, VZ_H rows) */
#define VZ_Y 98
#define VZ_N 192
#define VZ_H 38
static struct { int8_t src; int16_t col; uint8_t v[VZ_N]; char lab[24]; } vz = {-1, -1, {0}, ""};
static float vz_bar(void) { float b = eng.play_steps; return b - 16.0f * (float)tb_floori(b * (1.0f / 16.0f)); } /* 0..16 */
static int vz_col(float steps) { int c = (int)(steps * (float)VZ_N / 16.0f); return c < 0 ? 0 : (c >= VZ_N ? VZ_N - 1 : c); }
static void vz_px(int c, int y) { h_px(VZ_X + 1 + c, VZ_Y + 1 + (y < 0 ? 0 : (y >= VZ_H ? VZ_H - 1 : y)), 1); }
static void vz_vline(int c, int y0, int y1)
{
    int y;
    for (y = y0; y <= y1; y++)
        vz_px(c, y);
}
/* the box, the beats (dotted); its label (drawn last, on black, by vz_label) */
static void vz_box(const char *label)
{
    int b, y;
    o_ink = K_LINE;
    h_frame(VZ_X, VZ_Y, VZ_N + 2, VZ_H + 2);
    for (b = 1; b < 4; b++)
        for (y = 0; y < VZ_H; y += 3)
            vz_px(b * VZ_N / 4, y);
    vz.lab[0] = 0;
    if (label)
        text_n(vz.lab, label, 23);
}
static void vz_label(void)
{
    if (!vz.lab[0])
        return;
    h_rect(VZ_X + 1, VZ_Y + 1, 2 * o_ws(vz.lab) + 5, 12, 0);
    o_ink = K_DIM;
    o_ts_px(VZ_X + 3, (VZ_Y + 3) / 2, vz.lab, 1);
}
static void vz_head(void)
{
    if (!eng.playing)
        return;
    o_ink = K_CY;
    vz_vline(vz_col(vz_bar()), 0, VZ_H - 1);
}
/* a curve 0..1 (1 at the top), column by column, joined */
static void vz_curve(const float *y01)
{
    int c, py = 0;
    for (c = 0; c < VZ_N; c++) {
        int y = (int)((1.0f - tb_clampf(y01[c], 0.0f, 1.0f)) * (float)(VZ_H - 1) + 0.5f);
        if (c)
            vz_vline(c, py < y ? py : y, py < y ? y : py);
        vz_px(c, y);
        py = y;
    }
}
/* the sound itself: its peaks over the last bar (the envelope, scaled to the bar's loudest), written where the song is */
static void vz_scope(int src, const char *label)
{
    int c, now;
    float pk;
    if (src != vz.src) {
        vz.src = (int8_t)src;
        vz.col = -1;
        for (c = 0; c < VZ_N; c++)
            vz.v[c] = 0;
        eng.scope_pk[src] = 0.0f;
    }
    if (eng.playing) {
        now = vz_col(vz_bar());
        pk = eng.scope_n ? eng.scope_pk[src] / (float)eng.scope_n : 0.0f; /* (the mean level: a peak limiter hides the peaks) */
        if (src == TB_NTRK)
            pk *= 0.5f;
        for (c = 0; c <= TB_NTRK; c++)
            eng.scope_pk[c] = 0.0f;
        eng.scope_n = 0;
        if (vz.col < 0)
            vz.col = (int16_t)now;
        {
            uint8_t v = (uint8_t)(tb_minf(pk * 2.0f, 1.0f) * 255.0f + 0.5f);
            int n = 0;
            for (c = vz.col; c != now && n < VZ_N; c = (c + 1) % VZ_N, n++)
                vz.v[(c + 1) % VZ_N] = v;
            vz.v[now] = v;
        }
        vz.col = (int16_t)now;
    }
    vz_box(label);
    {
        int mx = 24; /* (a near-silent track stays low) */
        for (c = 0; c < VZ_N; c++)
            mx = vz.v[c] > mx ? vz.v[c] : mx;
        o_ink = K_FG;
        for (c = 0; c < VZ_N; c++) {
            int h = vz.v[c] * (VZ_H - 2) / mx;
            if (h)
                vz_vline(c, VZ_H - h, VZ_H - 1);
        }
    }
    vz_head();
}
/* the track filter: its response at CUTOFF (type, resonance), dotted where the filter envelope's peak takes it, where
 * it is now */
static void vz_filter(int t)
{
    static const char *const TY[FT_N] = {"LP24", "LP12", "BP", "HP"};
    float c0 = tb_param_get(&eng, t, TP_FLT), res = tb_param_get(&eng, t, TP_RES), q = 0.6f + res * res * 9.0f, y[VZ_N], yo[VZ_N];
    float fc = tb_cut_hz(c0), amt = 0.0f;
    int c, ty = (int)(tb_param_get(&eng, t, TP_FTYPE) + 0.5f), m = cur_machine(), kind = tb_machine_desc(m)->kind, k;
    char lb[28];
    ty = ty < 0 || ty >= FT_N ? 0 : ty;
    if (t >= 2 && (kind == MK_PERC || kind == MK_BASS || kind == MK_SYNTH))
        amt = tb_param_get(&eng, t, TP_M7) * 7.0f;
    for (k = 0; k < 2; k++) { /* the response at CUTOFF, and (dotted) where the envelope's peak takes it */
        float f0 = k ? fc * tb_exp2f(amt) : fc;
        for (c = 0; c < VZ_N; c++) {
            float f = 20.0f * tb_exp2f((float)c * 9.9658f / (float)(VZ_N - 1)), r = f / f0, a = 1.0f - r * r, mg, db;
            mg = 1.0f / tb_maxf(1e-8f, a * a + r * r / (q * q)); /* (the power: no square root) */
            if (ty == FT_LP24)
                mg /= tb_maxf(1e-8f, a * a + r * r / 0.2916f);
            else if (ty == FT_BP)
                mg *= r * r / (q * q);
            else if (ty == FT_HP)
                mg *= r * r * r * r;
            db = 3.0103f * tb_log2f(tb_maxf(mg, 1e-10f));
            (k ? yo : y)[c] = (db + 30.0f) / 48.0f;
        }
    }
    if (m == M_TB303 && t >= 2)
        lb[0] = 0, text_cat(lb, "303 LADDER (ITS OWN)");
    else {
        char hz[16];
        tb_param_text(TP_FLT, c0, hz, m);
        lb[0] = 0;
        text_cat(lb, TY[ty]);
        text_cat(lb, " ");
        text_cat(lb, hz);
    }
    vz_box(lb);
    o_ink = K_DIM;
    for (c = 0; c < VZ_N; c += 2) /* 0 dB */
        vz_px(c, (int)((1.0f - 30.0f / 48.0f) * (float)(VZ_H - 1) + 0.5f));
    if (amt > 0.05f || amt < -0.05f)
        for (c = 0; c < VZ_N; c += 3) {
            int yy = (int)((1.0f - tb_clampf(yo[c], 0.0f, 1.0f)) * (float)(VZ_H - 1) + 0.5f);
            vz_px(c, yy);
        }
    o_ink = K_ACC;
    vz_curve(y);
    { /* where it is now: CUTOFF as it glides, the envelope on it */
        float now = eng.tfx_oct[t] + eng.fe_v[t] * eng.fe_pk[t] * amt;
        if (!eng.tfx_was[t])
            now = tb_log2f(fc / 20.0f);
        o_ink = K_CY;
        c = (int)(now / 9.9658f * (float)(VZ_N - 1));
        if (c >= 0 && c < VZ_N)
            vz_vline(c, VZ_H - 4, VZ_H - 1);
    }
}
/* the filter envelope: its rise and fall, AMOUNT as the height (in octaves), where it is now */
static void vz_fenv(int t)
{
    float a = tb_param_get(&eng, t, TP_FE_ATK), dc = tb_param_get(&eng, t, TP_FE_DEC), d = tb_param_get(&eng, t, TP_M7);
    float span = (a + dc) * 1.1f, y[VZ_N], mid = d < 0.0f ? 1.0f : 0.0f, v = eng.fe_v[t];
    int c;
    char lb[28] = "CUTOFF ", n[12];
    for (c = 0; c < VZ_N; c++) {
        float ms = (float)c * span / (float)VZ_N, e = ms < a ? ms / tb_maxf(a, 1e-3f) : tb_expf(-4.6f * (ms - a) / tb_maxf(dc, 1.0f));
        y[c] = mid + (d < 0.0f ? -1.0f : 1.0f) * e * (0.08f + 0.9f * (d < 0.0f ? -d : d));
    }
    text_cat(lb, d >= 0.0f ? "+" : "-");
    { /* the octaves it sweeps */
        int o10 = (int)((d < 0.0f ? -d : d) * 70.0f + 0.5f), i = 0;
        n[i++] = (char)('0' + o10 / 10);
        n[i++] = '.';
        n[i++] = (char)('0' + o10 % 10);
        n[i] = 0;
        text_cat(lb, n);
        text_cat(lb, " OCT");
    }
    vz_box(lb);
    o_ink = K_ACC;
    vz_curve(y);
    if (v > 1e-3f && span > 0.0f) { /* where it is: from its value (rising: up the attack; falling: down the decay) */
        float ms = eng.fe_up[t] ? v * a : a - tb_log2f(v) * 0.6931f * dc / 4.6f;
        if (ms >= 0.0f && ms < span) {
            o_ink = K_CY;
            vz_vline((int)(ms * (float)VZ_N / span), 0, VZ_H - 1);
        }
    }
}
/* the track's LFO: a bar of it (a longer cycle: one cycle), its depth as the swing, where it is now */
static void vz_lfo(int t)
{
    static const float ST[11] = {1.0f, 2.0f, 8.0f / 3.0f, 4.0f, 6.0f, 8.0f, 16.0f, 32.0f, 64.0f, 128.0f, 256.0f}; /* (as the engine's) */
    float d = tb_param_get(&eng, t, TP_LFO_DEPTH), y[VZ_N], st, span, pos;
    int r = (int)(tb_param_get(&eng, t, TP_LFO_RATE) + 0.5f), sh = (int)(tb_param_get(&eng, t, TP_LFO_SHAPE) + 0.5f), c;
    int dst = (int)(tb_param_get(&eng, t, TP_LFO_DEST) + 0.5f);
    char lb[24] = "LFO > ";
    st = ST[r < 0 ? 0 : (r > 10 ? 10 : r)];
    span = st > 16.0f ? st : 16.0f;
    for (c = 0; c < VZ_N; c++) {
        float s = (float)c * span / (float)VZ_N, cy = (float)tb_floori(s / st), x = s / st - cy, v;
        switch (sh) {
        case 1: v = x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x; break;
        case 2: v = 1.0f - 2.0f * x; break;
        case 3: v = 2.0f * x - 1.0f; break;
        case 4: v = x < 0.5f ? 1.0f : -1.0f; break;
        case 5: {
            uint32_t h = (uint32_t)(int32_t)cy * 2654435761u ^ (uint32_t)(t + 1) * 40503u;
            h ^= h >> 15;
            h *= 2246822519u;
            h ^= h >> 13;
            v = (float)(h >> 8) * (2.0f / 16777216.0f) - 1.0f;
            break;
        }
        default: v = tb_sin_turns(x); break;
        }
        y[c] = 0.5f + 0.48f * v * d;
    }
    mod_dest_text(dst, lb + 6);
    vz_box(lb);
    o_ink = K_DIM;
    for (c = 0; c < VZ_N; c += 2)
        vz_px(c, VZ_H / 2);
    o_ink = K_ACC;
    vz_curve(y);
    if (eng.playing && (d > 0.0001f || d < -0.0001f)) {
        pos = eng.lfo_pos - span * (float)tb_floori(eng.lfo_pos / span);
        o_ink = K_CY;
        vz_vline(vz_col(pos * 16.0f / span), 0, VZ_H - 1);
    }
}
/* the track's ENV: its rise and fall over its own time (ATTACK + DECAY), the depth as its height, where it is now */
static void vz_env(int t)
{
    float a = tb_param_get(&eng, t, TP_ENV_ATK), dc = tb_param_get(&eng, t, TP_ENV_DEC), d = tb_param_get(&eng, t, TP_ENV_DEPTH);
    float span = (a + dc) * 1.1f, y[VZ_N], mid = d < 0.0f ? 1.0f : 0.0f;
    int c, dst = (int)(tb_param_get(&eng, t, TP_ENV_DEST) + 0.5f);
    char lb[24] = "ENV > ";
    for (c = 0; c < VZ_N; c++) {
        float ms = (float)c * span / (float)VZ_N, v = ms < a ? ms / a : tb_expf(-4.6f * (ms - a) / tb_maxf(dc, 1.0f));
        y[c] = mid + (d < 0.0f ? -1.0f : 1.0f) * v * (0.08f + 0.9f * (d < 0.0f ? -d : d));
    }
    mod_dest_text(dst, lb + 6);
    vz_box(lb);
    o_ink = K_ACC;
    vz_curve(y);
    if (eng.rt[t].env_on && eng.env_raw[t] > 0.0f) { /* where it is: from its start */
        float ms = (float)(int32_t)(eng.now - eng.rt[t].env_t0) * 1000.0f * eng.inv_sr;
        if (ms >= 0.0f && ms < span) {
            o_ink = K_CY;
            vz_vline((int)(ms * (float)VZ_N / span), 0, VZ_H - 1);
        }
    }
}
/* the track's duck over a bar: the level it lets through, the hits that duck it */
static void vz_duck(int t)
{
    static const float UNIT[DK_N] = {0.9f, 0.45f, 0.9f, 1.8f, 3.6f}, EVERY[DK_N] = {0.0f, 1.0f, 2.0f, 4.0f, 8.0f};
    static const char *const SRC[DK_N] = {"DUCK BY THE KICK", "DUCK EVERY 1/16", "DUCK EVERY 1/8", "DUCK EVERY 1/4", "DUCK EVERY 1/2"};
    float dk = tb_param_get(&eng, t, TP_DUCK), tau, y[VZ_N], hit[32];
    int s = (int)(tb_param_get(&eng, t, TP_DK_SRC) + 0.5f), nh = 0, c, i;
    s = s < 0 || s >= DK_N ? 0 : s;
    tau = UNIT[s] * tb_clampf(tb_param_get(&eng, t, TP_DK_REL), 0.25f, 4.0f);
    if (s == DK_KICK) { /* the kick's trigs in this bar (its length may be another) */
        const tb_track_t *k = &eng.prj.pat[eng.prj.cur_pat].trk[TRK_KICK];
        int len = k->len ? k->len : 16;
        for (i = 0; i < 16 && nh < 32; i++)
            if (k->st[i % len].flags & SF_TRIG)
                hit[nh++] = (float)i;
    } else
        for (i = 0; (float)i * EVERY[s] < 16.0f && nh < 32; i++)
            hit[nh++] = (float)i * EVERY[s];
    for (c = 0; c < VZ_N; c++) {
        float st = (float)c * 16.0f / (float)VZ_N, last = -1e9f, e;
        for (i = 0; i < nh; i++)
            if (hit[i] <= st)
                last = hit[i];
        if (last < -1e8f && nh) /* (from the bar before) */
            last = hit[nh - 1] - 16.0f;
        e = nh ? tb_expf(-(st - last) / tau) : 0.0f;
        y[c] = 1.0f - dk * e;
    }
    vz_box(SRC[s]);
    o_ink = K_DIM;
    for (i = 0; i < nh; i++)
        vz_vline(vz_col(hit[i]), VZ_H - 4, VZ_H - 1);
    o_ink = K_ACC;
    vz_curve(y);
    vz_head();
}
/* the FX delay: the echoes of a hit over a bar, each the feedback quieter */
static void vz_delay(void)
{
    float dt = eng.fx_t_target / eng.step_len, fb = tb_clampf(tb_param_get(&eng, 0, FX_FB), 0.0f, 0.95f), a = 1.0f, s;
    int c;
    char lb[24] = "ECHOES ";
    vz_box(0);
    o_ink = K_FG;
    vz_vline(0, 14, VZ_H - 1);
    if (dt > 0.05f)
        for (s = dt; s < 16.0f && a > 0.02f; s += dt, a *= fb) {
            c = vz_col(s);
            o_ink = K_ACC;
            vz_vline(c, (int)((1.0f - a) * (float)(VZ_H - 1)), VZ_H - 1);
            if (c + 1 < VZ_N)
                vz_vline(c + 1, (int)((1.0f - a) * (float)(VZ_H - 1)), VZ_H - 1);
        }
    tb_param_text(FX_SYNC, tb_param_get(&eng, 0, FX_SYNC), lb + 7, 0);
    text_n(vz.lab, lb, 23);
}
/* the SEQ page of a bass or a synth: its notes as a roll (a long note long, accents orange, slides joined) */
static void vz_notes(void)
{
    const tb_track_t *tr = cur_trk();
    int len = trk_len(), i, lo = 127, hi = 0, held = seq_step();
    for (i = 0; i < 16; i++) {
        int st = ui.spage * 16 + i;
        if (st < len && (tr->st[st].flags & SF_TRIG)) {
            lo = tr->st[st].note < lo ? tr->st[st].note : lo;
            hi = tr->st[st].note > hi ? tr->st[st].note : hi;
        }
    }
    vz_box(lo > hi ? "NOTES: NONE YET" : 0);
    if (lo > hi) {
        vz_head();
        return;
    }
    if (hi - lo < 12) { /* at least an octave tall */
        lo -= (12 - (hi - lo)) / 2;
        hi = lo + 12;
    }
    for (i = 0; i < 16; i++) {
        int st = ui.spage * 16 + i, c0, c1, y, c;
        const tb_step_t *s = &tr->st[st < TB_NSTEP ? st : 0];
        float g;
        if (st >= len || !(s->flags & SF_TRIG))
            continue;
        g = (s->flags & SF_SLIDE) ? 1.0f : tb_minf(tb_gate_steps(s->gate), 16.0f - (float)i);
        c0 = i * VZ_N / 16 + 1;
        c1 = vz_col((float)i + tb_maxf(g, 0.15f)) - (s->flags & SF_SLIDE ? 0 : 1);
        y = 2 + (int)((float)(hi - s->note) * (float)(VZ_H - 6) / (float)(hi - lo) + 0.5f);
        o_ink = st == held ? K_CY : (s->flags & SF_ACCENT) ? K_ACC : K_FG;
        for (c = c0; c <= c1 && c < VZ_N; c++) {
            vz_px(c, y);
            vz_px(c, y + 1);
            vz_px(c, y + 2);
        }
        if ((s->flags & SF_SLIDE) && i < 15) { /* into the next note */
            const tb_step_t *n = &tr->st[(st + 1) % (len ? len : 1)];
            if (n->flags & SF_TRIG) {
                int y2 = 2 + (int)((float)(hi - n->note) * (float)(VZ_H - 6) / (float)(hi - lo) + 0.5f);
                vz_vline(c1 < VZ_N ? c1 : VZ_N - 1, y < y2 ? y : y2, (y < y2 ? y2 : y) + 2);
            }
        }
    }
    vz_head();
}
static void o_viz(void)
{
    int t = ui.trk, kind = tb_machine_desc(cur_machine())->kind;
    switch (ui.page) {
    case PG_SEQ:
        if (t >= 2 && (kind == MK_BASS || kind == MK_SYNTH))
            vz_notes();
        else
            vz_scope(t, "OUT, LAST BAR");
        break;
    case PG_TFX:
        if (t == TRK_RUMBLE)
            vz_scope(TRK_RUMBLE, "RUMBLE OUT");
        else if (ui.row == 0)
            vz_filter(t);
        else if (ui.row == 2)
            vz_env(t);
        else if (t >= 2 && cur_machine() != M_NONE)
            vz_fenv(t);
        else
            vz_scope(t, "OUT, LAST BAR");
        break;
    case PG_LFO:
        if (t == TRK_RUMBLE)
            vz_scope(TRK_RUMBLE, "RUMBLE OUT");
        else if (ui.row == 1 && t >= 2)
            vz_duck(t);
        else
            vz_lfo(t);
        break;
    case PG_SOUND: vz_scope(t, t == TRK_RUMBLE ? "RUMBLE OUT" : "OUT, LAST BAR"); break;
    case PG_RUMBLE:
    case PG_ROUTE:
    case PG_RMACH: vz_scope(TRK_RUMBLE, "RUMBLE OUT"); break;
    case PG_FX: vz_delay(); break;
    default: vz_scope(TB_NTRK, "MASTER OUT"); break;
    }
    vz_label();
    o_ink = K_FG;
}

static void o_page(void)
{
    char name[24], right[8] = "", t[40];
    uint8_t vp[NVIEW], vr[NVIEW];
    int j, pitch = 30, cur, nv = group_views(vp, vr, &cur);
    if (nv > 1) { /* which of the button's pages: 03>10 */
        o_num(right, cur + 1, 2);
        right[2] = '>';
        o_num(right + 3, nv, 2);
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
    /* the page: K1..K4, four wide boxes (names up to seven characters) */
    for (j = 0; j < 4; j++)
        o_slot(page_id(ui.row, j), j * pitch, 18, pitch, 1);
    o_meters(50, 15);
    if (ui.page == PG_SHAPER)
        o_curve(22, 49, OW - 23, 20);
    else
        o_viz(); /* under it: what the four values do (a picture), or the sound itself */
    (void)vp, (void)vr, (void)t;
    o_ink = K_FG;
}

/* the keys' part: the track's 16 steps, the step pages, the mode; the held step; the bottom line */
static void o_steps(int y)
{
    /* the data sheet's steps: square cells with their number in hex; a trig filled white (the number cut out), an
     * accent in the signal colour, the playhead cyan; a step with locks framed white */
    int s, t = ui.trk, play = tb_track_pos(&eng, t), len = trk_len();
    for (s = 0; s < 16; s++) {
        int st = ui.spage * 16 + s, x = 1 + s * 7 + (s / 4), on, X, Y = 2 * y;
        const tb_step_t *g = &cur_trk()->st[st];
        char hx[2] = {"0123456789ABCDEF"[s], 0};
        int lk;
        if (st >= len)
            continue;
        X = 2 * x;
        lk = step_nlocks(t, st) > 0;
        on = eng.playing && play == st;
        if ((g->flags & SF_TRIG) || on) {
            o_ink = on ? K_CY : ((g->flags & SF_ACCENT) ? K_ACC : K_FG);
            h_rect(X, Y, 12, 12, 1);
            o_ts_px(X + 4, y + 1, hx, 0);
            if (on && !(g->flags & SF_TRIG)) /* the playhead on an empty step: hollow */
                h_rect(X + 2, Y + 10, 8, 1, 0);
        } else {
            o_ink = lk ? K_FG : K_LINE;
            h_frame(X, Y, 12, 12);
            o_ink = lk ? K_FG : K_DIM;
            o_ts_px(X + 4, y + 1, hx, 1);
        }
        o_ink = K_ACC;
        if (lk)
            o_px(x + 1, y - 3, 1);
        if (g->cond != CND_ALWAYS)
            o_px(x + 3, y - 3, 1);
        if (g->flags & SF_SLIDE)
            o_hline(x + 4, y - 3, 2, 0);
        o_ink = K_CY;
        if (st == ui.held)
            o_hline(x, y + 7, 6, 0);
    }
    o_ink = K_FG;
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
    o_ink = K_LINE;
    h_rect(0, 219, HW, 1, 1);
    o_ink = K_CY;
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
    {                                                /* the CPU: shown when it is busy, ECO when the guard acts */
        uint32_t pct = plat_cpu_pct();
        if (eng.eco || pct >= 75u || plat_xruns()) {
            char c[8];
            c[0] = 0;
            if (eng.eco) {
                text_cat(c, "ECO");
                c[3] = (char)('0' + eng.eco);
                c[4] = 0;
            } else {
                int_text((int32_t)(pct > 99u ? 99u : pct), c);
                text_cat(c, "%");
            }
            o_ink = K_ACC;
            o_ts(52, 113, c, 1);
            o_ink = K_FG;
        }
    }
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
    o_ink = K_LINE;
    o_hline(0, 71, OW, 0);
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

/* the machines' names short enough for a key's box (EDIT held) and HOME's rows */
static const char *const MSHORT[M_COUNT] = {
    [M_NONE] = "---", [M_K909] = "909", [M_KWARE] = "WAREHS", [M_KHAMMER] = "HAMMER", [M_KTAIL] = "TAIL",
    [M_RIM] = "RIM", [M_SCRAPE] = "SCRAPE", [M_SKIN] = "SKIN", [M_WIRE] = "WIRE", [M_BURST] = "BURST", [M_HATS] = "HATS",
    [M_RIDE] = "RIDE", [M_SNARE] = "SNARE", [M_METAL] = "METAL", [M_IMPULSE] = "IMPULS", [M_RESPAIR] = "PAIR",
    [M_FILTVOICE] = "VOICE", [M_FBSTAB] = "FBSTAB", [M_PULSE] = "PULSE", [M_FMBASS] = "FMBASS", [M_RESBASS] = "RESBAS",
    [M_CHORD] = "CHORD", [M_FMHOOK] = "FMHOOK", [M_SYNC] = "SYNC", [M_DRONE] = "DRONE", [M_MODAL] = "MODAL",
    [M_COWBELL] = "COWBEL", [M_KBOOM] = "BOOM", [M_KDIST] = "DIST", [M_KFM] = "FMKICK", [M_KLOFI] = "LOFI",
    [M_KDRIFT] = "DRIFT", [M_CLAP] = "CLAP", [M_TOM] = "TOM", [M_REESE] = "REESE", [M_SUBBOOM] = "SUBBOM",
    [M_ACID] = "ACID", [M_HOOVER] = "HOOVER", [M_TB303] = "303"};
static const char *const RM_SHORT[RM_N] = {"HALL", "ROLLER", "RESON", "TAPE", "SMEAR"};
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
        o_ink = mu ? K_DIM : K_FG;
        text_n(b, !has_content(t) ? "-" : (t == TRK_RUMBLE ? "RUMBLE" : MSHORT[tr->machine]), 8);
        o_ts(13, y, b, 1);
        if (mu) {
            o_ink = K_DIM;
            o_hline(13, y + 2, o_ws(b) / 1 + 1, 0);
        }
        o_ink = K_LINE;
        o_frame(48, y, 16, 5);
        o_ink = mu ? K_DIM : K_TRK(t);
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
                if (g->flags & SF_ACCENT) o_ink = mu ? K_DIM : K_ACC, o_rect(x, y, 2, 5, 1);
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
    for (t = 0; t < 4; t++) { /* K1..K4 of the selected track: their names and values */
        int id = page_id(0, t), lk;
        char v[24], n[12];
        text_n(n, param_label(id), 11);
        o_fitw(n, 27);
        id_show(id, v, &lk);
        o_fitv(v, 27);
        o_ink = K_DIM;
        o_ts(t * 30 + 1, 97, n, 1);
        o_ink = K_FG;
        o_ts(t * 30 + 1, 103, v, 1);
    }
    mode_text(b);
    o_bottom();
    o_ink = ui.liverec ? K_MHI : K_DIM;
    o_ts(46, 113, b, 1);
    o_ink = K_FG;
}

/* the held buttons' screens: what the keys do, drawn as the keys lie */
/* a key's box: on filled in its ink (the name cut out), off a grey frame with the name in its ink */
static void o_kbox(int x, int y, int w, const char *t, int on, int dim)
{
    uint8_t ink = dim ? K_DIM : o_ink;
    if (on) {
        o_ink = ink;
        o_box(x, y, w, 9);
        o_ts_c(x, w, y + 2, t, 0);
    } else {
        o_ink = K_LINE;
        o_frame(x, y, w, 9);
        o_ink = ink;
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
    if (id < 0) /* the punch targets: on the PUNCH pages (GLO) */
        text_n(t, "GLO PAGE: PUNCH", 23);
    else
        tb_param_text(id, tb_param_get(&eng, 0, id), t, 0);
    o_ts(40, y, t, 1);
}
static void o_perf(void)                             /* FX held */
{
    int i;
    o_header("PERFORM", ui.latch ? "LATCHED" : "HELD", K_ACC);
    o_ink = K_DIM;
    o_ts(0, 12, "WHITE KEYS HELD   BLACK: TRACK", 1);
    for (i = 0; i < PERF_N; i++) {
        int on, pi = perf_pi(i);
        if (pi >= 0)
            on = eng.pi_on[pi] || ((eng.pi_pend_on[pi] || eng.pi_pend_off[pi]) && blink());
        else if (i == 6)
            on = eng.fill != 0;
        else if (i == 7)
            on = eng.macro > 0.01f;
        else
            on = eng.rt[ui.trk].loop_len == (2u << (i - 8));
        o_ink = pi >= 0 ? K_ACC : (i < 8 ? K_FG : K_TRK(ui.trk));
        o_kbox((i % 4) * 30, 21 + (i / 4) * 11, 29, PERF_KEY[i], on, 0);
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
        int i, cur = (int)tb_param_get(&eng, 0, R_MACH);
        o_ink = K_DIM;
        o_ts(0, 11, "WHITE 1-5: THE RUMBLE MACHINE", 1);
        for (i = 0; i < RM_N; i++) {
            o_ink = K_TRK(TRK_RUMBLE);
            o_kbox((i % 4) * 30, 18 + (i / 4) * 11, 29, RM_SHORT[i], i == cur, 0);
        }
        o_ink = K_DIM;
        o_ts(0, 46, "CONTROLS: FX, PAGE MACHINE", 1);
        o_ts(0, 54, "LANE TRIGS: GHOST HITS", 1);
    } else if (ui.trk == TRK_KICK) {
        o_mach_group(12, "WHITE 1-9: KICKS", 0, 9, -1, 9);
    } else if (ui.mach_pg) {
        o_mach_group(11, "PAGE 2 (OCT-: 1)  W 1-2: PERC", 0, 2, -1, 2);
        o_mach_group(33, "WHITE 10-12: BASS", 9, 3, -1, 3);
        o_mach_group(55, "BLACK 1: SYNTH  11: EMPTY", -1, 0, 0, 7);
    } else {
        o_mach_group(11, "W 1-9, B 7-8: PERC  OCT+: PAGE 2", 0, 9, 6, 11);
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
        int q = eng.pat_pend && i == eng.pat_next, full = cur || (q && blink()) ||
                (i == ui.copy_k && plat_ms() - ui.copy_t < 2000u && fast_blink());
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
    o_info(72, "K1 MORPH", G_MORPH);
    o_info(78, "K2 MORPH>", G_MORPH_TO);
    o_info(84, "K3 PAT Q", PAT_Q);
    o_info(90, "K4 SWING", G_SWING);
    if (eng.prj.chain[0].bars) { /* the chain: lit while it plays */
        char c[32];
        c[0] = 0;
        text_cat(c, "CHAIN ");
        chain_text(c + 6, 24);
        o_ink = tb_param_get(&eng, 0, PAT_CHAIN) > 0.5f ? K_ACC : K_DIM;
        o_ts(0, 97, c, 1);
    } else {
        o_ink = K_DIM;
        o_ts(0, 97, "W PAT SEL+W COPY HOLD+W CHAIN", 1);
    }
    o_ink = K_DIM;
    o_ts(0, 103, "B1-8 MUTE SEL SOLO  REC 1S CLR", 1);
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
        /* the data sheet's pads: playing framed bright (the selected cyan), muted a grey frame, the name greyed */
        o_ink = full && has_content(i) ? K_TRK(i) : K_LINE;
        if (full)
            o_thick(x, y, 29, 24);
        else
            o_frame(x, y, 29, 24);
        o_num(n, i + 1, 2);
        o_ink = full && has_content(i) ? K_TRK(i) : K_DIM;
        o_tm(x + 2, y + 2, n, 1, 1);
        text_n(n, !has_content(i) ? "-" : (i == TRK_RUMBLE ? "RUMBLE" : MSHORT[trk_of(i)->machine]), 6);
        o_ink = full && has_content(i) ? K_FG : K_DIM;
        o_ts(x + 2, y + 16, n, 1);
        if (!full) { /* muted: struck through */
            o_ink = K_DIM;
            o_hline(x + 2, y + 18, o_ws(n) + 1, 0);
        }
    }
    for (i = 0; i < TB_NSCENE; i++) { /* the scenes on white 9..12: filled stored, blinking queued */
        char sc[6] = {'S', 'C', 'N', ' ', (char)('1' + i), 0};
        o_ink = K_FG;
        o_kbox(i * 30, 64, 29, sc, eng.scene_pend == i + 1 ? blink() : eng.prj.scene[i].valid, !eng.prj.scene[i].valid);
    }
    o_info(75, "K1 MORPH", G_MORPH);
    o_info(81, "K2 MORPH>", G_MORPH_TO);
    o_info(87, "K3 MUTE Q", MUTE_Q);
    o_info(93, "K4 RECALL", SN_Q);
    o_ink = K_DIM;
    o_ts(0, 100, "1-8 MUTE 9-12 SCENE SEL STORES", 1);
    o_ts(0, 106, "W16 ALL IN  B9-11 RUMBLE", 1);
    o_ink = K_FG;
    o_bottom();
}
static void o_sel(void)                              /* SEL held: its combinations */
{
    static const char *const L[] = {
        "+ WHITE      ACCENT", "+ PLAY       PANIC", "+ FX         PERFORM LATCH", "+ LFO        SHAPE A / B",
        "+ SELECT     TEMPO (TENTHS)", "+ K1-K4      FINE", "+ PAGE BTN   PAGE BEFORE", "+ HOME UNDO  + OCT+ REDO",
        "+ REC        RANDOM SOUND (SAFE)", "+ PRESET     ALSO: EMPTY TRACK", "ARP: +W COPY  +OCT+ SNAPSHOT",
        "ARP/GLO: +KEY SOLO  GLO: +W9-12", "  STORES THE SCENE"};
    int i;
    o_header("SEL", "", K_DIM);
    for (i = 0; i < (int)(sizeof L / sizeof L[0]); i++) {
        o_ink = i < 10 ? K_FG : K_DIM;
        o_ts(0, 12 + i * 7, L[i], 1);
    }
    o_ink = K_DIM;
    o_ts(0, 103, "ALONE: NEXT PAGE  ALGO: PAGES", 1);
    o_ink = K_FG;
    o_bottom();
}

/* a message as a toast over the header and the tabs (the rows the knobs edit stay in view); a turned knob: its name
 * and value in the band under the steps */
static void o_msg(void)
{
    char a[24];
    if (ui.layer != LY_NONE) { /* a layer's screen has its keys right under the header: one line over the header */
        char t[48];
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        text_cat(t, ": ");
        text_cat(t, ui.msg[1]);
        while (o_ws(t) > OW - 4 && t[0])
            t[tx_len(t) - 1] = 0;
        o_rect(0, 0, OW, 10, 0);
        o_ink = K_ACC;
        o_box(0, 0, OW, 10);
        o_ts(2, 1, t, 0);
        o_ink = K_FG;
        return;
    }
    text_n(a, ui.msg[0], 23);
    while (o_wm(a, 1) > OW - 4 && a[0])
        a[tx_len(a) - 1] = 0;
    o_rect(0, 0, OW, 18, 0);
    o_ink = K_ACC;
    o_frame(0, 0, OW, 18);
    o_ink = K_FG;
    o_tm(2, 1, a, 1, 1);
    o_ink = K_ACC;
    o_ts(2, 10, ui.msg[1], 1);
    o_ink = K_FG;
}
static void o_popup(void)
{
    char v[24];
    int rest = plat_ms() - ui.pop_t >= 600u && ui.pop_help && ui.pop_help[0], tag;
    text_n(v, ui.msg[1], 23);
    o_ink = K_FG;
    if (ui.page == PG_HOME && ui.layer == LY_NONE && !rest && !(ui.btn >> B_SEL & 1u))
        return; /* HOME: its value row shows it; the band only for the help */
    /* the band under the steps (y 84..110): the rows edited and the steps stay in view. Turning: the name small, the
     * value big; the knob at rest 600 ms: the value in one line, what the parameter does under it */
    o_rect(0, 84, OW, 27, 0);
    o_ink = K_ACC;
    o_frame(0, 84, OW, 27);
    o_ink = K_FG;
    tag = ui.held >= 0 && (ui.pop_lock || ui.page == PG_SEQ);
    if (rest) {
        const char *h = ui.pop_help, *nm = ui.msg[0];
        char ln[30];
        int y = 96, n, cut;
        if (ui.pop_short[0] && o_wm(v, 1) > OW - 6 - o_ws(nm) - 4)
            nm = ui.pop_short; /* the value whole: the short name */
        o_ts(3, 87, nm, 1);
        o_ink = K_ACC;
        while (o_wm(v, 1) > OW - 6 - o_ws(nm) - 4 && v[0])
            v[tx_len(v) - 1] = 0;
        o_tm(OW - 3 - o_wm(v, 1), 86, v, 1, 1);
        o_ink = K_FG;
        while (*h && y <= 102) { /* wrapped at a space (28 characters a line) */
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
        return;
    }
    o_ts(3, 87, ui.msg[0], 1);
    if (tag) {
        o_ink = K_ACC;
        o_ts(OW - o_ws("LOCK") - 3, 87, ui.page == PG_SEQ ? "STEP" : "LOCK", 1);
    }
    o_ink = K_ACC;
    if (o_wm(v, 2) <= OW - 6)
        o_tm((OW - o_wm(v, 2)) / 2, 94, v, 1, 2);
    else { /* too wide for the big font */
        while (o_wm(v, 1) > OW - 6 && v[0])
            v[tx_len(v) - 1] = 0;
        o_tm((OW - o_wm(v, 1)) / 2, 97, v, 1, 1);
    }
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
    if (MS_BEFORE(now, ui.msg_until)) {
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
    ui.linger = -1;
    ui.copy_k = -1;
    ui.ac_dens = 75; /* (303: a line with a few rests) */
    ui.pat_hold = -1;
    ui.page = PG_HOME;
    ui.redraw = 1;
    ob_valid = 0;
}

/* the CPU guard: over 88 % of the render's budget the engine simplifies (ECO 1: the drives at the base rate, the
 * limiter's look between samples off; ECO 2: the Rumble's sway every 16 samples); under 50 % for 4 s a step back */
static void cpu_guard(uint32_t now)
{
    uint32_t pct = plat_cpu_pct();
    int eco = eng.eco;
    if (pct > 88u && eco < 2 && now - ui.eco_t > 300u)
        eco++;
    else if (pct < 50u && eco > 0 && now - ui.eco_t > 4000u)
        eco--;
    else
        return;
    ui.eco_t = now;
    tb_cmd(&eng, C_ECO, 0, (uint16_t)eco, 0);
    if (eco > eng.eco)
        app_say("CPU", eco == 1 ? "ECO 1: DRIVES SIMPLER" : "ECO 2: RUMBLE SIMPLER");
}

void app_frame(void)
{
    static uint32_t last_draw, last_step = 0xFFFFFFFFu;
    uint32_t now = plat_ms();
    input();
    cpu_guard(now);
    ann_tick(now);
    if (eng.cur_step != last_step || (ui.msg_until && !MS_BEFORE(now, ui.msg_until))) {
        last_step = eng.cur_step;
        if (!MS_BEFORE(now, ui.msg_until))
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
    else if (!strcmp(what, "tmask")) { /* the selected track's steps 1..16 as bits */
        int i, m = 0;
        for (i = 0; i < 16; i++)
            m |= ((cur_trk()->st[i].flags & SF_TRIG) != 0) << i;
        *got = m;
    }
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "clr_op"))
        *got = ui.clr_op;
    else if (!strcmp(what, "init_undo"))
        *got = ui.init_undo;
    else if (!strcmp(what, "trk_locks")) { /* the selected track's locks in the playing pattern */
        int i, n = 0;
        for (i = 0; i < TB_NSTEP; i++)
            n += step_nlocks(ui.trk, i);
        *got = n;
    } else if (!strcmp(what, "snd_def")) { /* the selected track's machine parameters all at their defaults */
        int i, d = 1;
        float mn, mx, df;
        uint8_t cv;
        for (i = TP_M0; i <= TP_M7; i++) {
            tb_tparam_range(cur_trk()->machine, i, &mn, &mx, &df, &cv);
            d &= cur_trk()->p[i] == df;
        }
        *got = d;
    }
    else if (!strcmp(what, "trkfx_flt_milli"))
        *got = (int)(tb_param_get(&eng, ui.trk, TP_FLT) * 1000.0f);
    else if (!strcmp(what, "speed")) /* the selected track's SPD_* */
        *got = tb_track_speed(cur_trk()->flags);
    else if (!strcmp(what, "clip"))
        *got = ui.clip;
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
    else if (!strcmp(what, "chain_links")) { /* the chain's links */
        int k = 0;
        while (k < TB_NCHAIN && eng.prj.chain[k].bars)
            k++;
        *got = k;
    } else if (!strcmp(what, "chain_bars0"))
        *got = eng.prj.chain[0].bars;
    else if (!strcmp(what, "chain_on"))
        *got = tb_param_get(&eng, 0, PAT_CHAIN) > 0.5f;
    else if (!strcmp(what, "motion_lanes")) {
        int k, n = 0;
        for (k = 0; k < TB_NMOT; k++)
            n += eng.prj.mot[k].used;
        *got = n;
    } else if (!strcmp(what, "undo_ok"))
        *got = eng.undo_ok;
    else if (!strcmp(what, "redo_ok"))
        *got = eng.redo_ok;
    else if (!strcmp(what, "slot"))
        *got = slot_now;
    else if (!strcmp(what, "mach_pg"))
        *got = ui.mach_pg;
    else if (!strcmp(what, "rmach"))
        *got = (int)tb_param_get(&eng, 0, R_MACH);
    else if (!strcmp(what, "eco"))
        *got = eng.eco;
    else if (!strcmp(what, "tempo"))
        *got = (int)(tb_param_get(&eng, 0, G_TEMPO) + 0.5f);
    else if (!strcmp(what, "ext_run"))
        *got = eng.ext_run;

    else if (!strncmp(what, "ramp", 4))
        *got = (cur_trk()->st[atoi(what + 4) & 63].flags & SF_RAMP) >> SF_RAMP_SHIFT;
    else if (!strcmp(what, "tape"))
        *got = eng.pi_on[PI_TAPE];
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
