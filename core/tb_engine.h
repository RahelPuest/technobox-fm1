/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The TECHNOBOX engine: project model, sample-accurate step sequencer, the kick, the Rumble, six machine tracks,
 * the FX delay, the punch-in bank and the mix.
 * One struct holds the audio state (no allocation): the caller places it (a static on the host and in WASM,
 * fm1-base's pool on the FM-1). The staging copy for loads and the snapshot are statics of tb_engine.c (on the FM-1
 * they land in .bss, beside the pool). The UI talks to the audio only through the command queue (tb_cmd), which
 * the render drains at the start of each block.
 *
 * Priority of a parameter's value (tb_eff): punch-in override > fill override > accent modulation > the lock of
 * the track's last trig > the base value; the transition macro is applied on top. Releasing a punch-in, the fill
 * or the macro returns to whatever is valid then (the current step's lock, or the base): overrides never write the
 * project. A recall or a pattern switch changes the base values; running tails are never reset. */
#pragma once
#include "tb_kick.h"
#include "tb_rumble.h"
#include "tb_shaper.h"
#include "tb_voice.h"

#define TB_VERSION_STR "1.0.0"
#define TB_PROJECT_VERSION 1
#define TB_NTRK 8
#define TB_NVOICE (TB_NTRK - 2)
#define TB_NSTEP 64
#define TB_NLOCK 4
#define TB_NPAT 16
#ifndef TB_NLOCKS
#define TB_NLOCKS 1024 /* the project's parameter locks, all patterns together (8 bytes each) */
#endif
#define TB_NSCENE 4    /* the project's sound scenes */
#define TB_SNAP_LOCKS 384 /* the locks a snapshot or the undo keeps of its pattern */
#define TB_NEVT 192
#define TB_NCMD 256
#ifndef TB_NLOG /* (the FM-1 keeps no log: app.c sets log_on 0; its build defines a small one) */
#define TB_NLOG 512
#endif
#define TB_FX_MAX (TB_SR_MAX * 2 / 5 + 64)  /* the FX delay: 400 ms (int16); longer synced times are halved */
#define TB_REP_MAX (TB_SR_MAX / 4 + 64)     /* REPEAT: 250 ms (int16); a longer division is halved */
#define TB_LIM_MAX (TB_SR_MAX / 1000 + 8)    /* the limiter's look-ahead: 1 ms */
#define TB_NCHAIN 8    /* links of the pattern chain */
#define TB_NMOT 8      /* motion lanes: a parameter's knob recorded over 64 sixteenths */
#define TB_MOT_LEN 64
#ifndef TB_UNDO_BYTES
#define TB_UNDO_BYTES 12288 /* the undo history: compact states (only the steps that are not plain), as many as fit */
#endif

/* tracks: 0 the kick, 1 the RUMBLE lane (its trigs drive the shaper's STEP mode, its locks the Rumble), 2..7 the
 * machine tracks (percussion, bass, synth: any of them on any of these tracks) */
enum { TRK_KICK = 0, TRK_RUMBLE = 1 };

/* flags: bits 3..5 the ratchets' ramp (RAMP_*: velocity up / down, pitch up / down a semitone a hit) */
enum { SF_TRIG = 1, SF_ACCENT = 2, SF_SLIDE = 4, SF_RAMP_SHIFT = 3, SF_RAMP = 7 << 3,
       SF_LOCKTRIG = 64 /* (no SF_TRIG) the step's locks take effect on the step, nothing sounds */ };
enum { RAMP_NONE = 0, RAMP_UP, RAMP_DOWN, RAMP_PUP, RAMP_PDOWN, RAMP_N };
enum { CND_ALWAYS = 0, CND_FILL = 1, CND_NOTFILL = 2, CND_EVERY = 3 /* cond_n, cond_k: the k-th of every n */,
       CND_PROB = 4 /* cond_n/16: the chance (4 = 25 %, 8 = 50 %, 12 = 75 %), drawn anew each pass */,
       CND_PRE = 5 /* the track's last conditional step played */, CND_NPRE = 6 /* it did not */, CND_N };
typedef struct {
    uint8_t flags, note, gate, ratchet; /* gate: % of a step (1..200), 201..214 held 3..16 steps; ratchet 1..8 */
    int8_t micro;                       /* -50..50 % of a step */
    uint8_t cond, cond_n, cond_k;
} tb_step_t;                            /* 8 bytes; its locks (up to TB_NLOCK) are in the project's lock list */
#define TB_GATE_MAX 214
/* a gate's length in steps (the note's length: 1..200 % of a step, then whole steps 3..16) */
static inline float tb_gate_steps(uint8_t g) { return g <= 200 ? (float)g * 0.01f : (float)(g > TB_GATE_MAX ? 16 : g - 198); }

/* a parameter lock: sorted by key, then id (a step's locks together, a pattern's together) */
typedef struct { uint16_t key; uint8_t id, pad; float v; } tb_lock_t;
static inline uint16_t tb_lock_key(int pat, int trk, int step) { return (uint16_t)(pat << 9 | trk << 6 | step); }

/* tb_track_t.flags: TF_RESET_ON_SWITCH: a pattern switch restarts this track (else its phase runs on); TF_SPEED: the
 * track's speed (SPD_*: its steps against the song's sixteenths) */
enum { TF_RESET_ON_SWITCH = 1, TF_SPEED_SHIFT = 1, TF_SPEED = 7 << 1 };
enum { SPD_1X = 0, SPD_2X, SPD_3_2X, SPD_3_4X, SPD_1_2X, SPD_1_4X, SPD_N };
static inline int tb_track_speed(uint8_t flags) { int s = (flags & TF_SPEED) >> TF_SPEED_SHIFT; return s < SPD_N ? s : SPD_1X; }
typedef struct {
    uint8_t machine, len, reset_bars, flags;
    float p[TP_COUNT];
    tb_step_t st[TB_NSTEP];
} tb_track_t;

typedef struct { tb_track_t trk[TB_NTRK]; } tb_pattern_t;

/* a scene: the sound without the steps: the globals and the playing pattern's track parameters (with the machines
 * they belong to); a recall writes them back (a machine's own parameters only where the machine is the same) */
typedef struct {
    uint8_t valid, machine[TB_NTRK];
    float g[TB_NGLOBAL];
    float tp[TB_NTRK][TP_COUNT];
} tb_scene_t;

/* the pattern chain: each link plays its pattern for its bars (0: the link is empty, the chain ends before it) */
typedef struct { uint8_t pat, bars; } tb_link_t;
/* a motion lane: a parameter's knob position (0..254, 255 nothing) on each sixteenth of four bars */
typedef struct { uint8_t used, trk, id, pad; uint8_t v[TB_MOT_LEN]; } tb_motion_t;

typedef struct {
    uint32_t version;
    float g[TB_NGLOBAL];
    tb_curve_t curve[2];
    tb_pattern_t pat[TB_NPAT];
    uint8_t cur_pat;
    uint8_t mute[TB_NTRK];
    uint16_t nlock;
    tb_lock_t lock[TB_NLOCKS];
    tb_scene_t scene[TB_NSCENE];
    tb_link_t chain[TB_NCHAIN];
    tb_motion_t mot[TB_NMOT];
} tb_project_t;

/* a snapshot (and the undo): the playing pattern with its locks, the globals (the performance values), the curves
 * and the mutes */
typedef struct {
    uint8_t valid, pat_idx;  /* pat_idx: the pattern it was taken from (a recall goes back there) */
    tb_pattern_t pat;
    uint16_t nlock;
    uint8_t lk_cut;          /* the pattern had more locks than fit: a recall replaces only those kept */
    tb_lock_t lock[TB_SNAP_LOCKS]; /* keys with pattern 0 */
    float g[TB_NGLOBAL];
    tb_curve_t curve[2];
    uint8_t mute[TB_NTRK];
} tb_snap_t;

/* quantization of live actions */
enum { Q_NOW = 0, Q_BEAT = 1, Q_BAR = 2, Q_STEP = 3 };

typedef struct { uint32_t at, g; uint8_t type, trk, step, rat; } tb_evt_t;
enum { EV_TRIG = 1, EV_BOUNDARY = 2, EV_OFF = 3, EV_LOCKS = 4 /* a lock trig */ };

typedef struct { uint8_t op, a; uint16_t b; float v; } tb_cmd_t;
enum {
    C_NONE = 0, C_PARAM,   /* a: track (0xFF global), b: param id, v */
    C_STEP,                /* a: track, b: step | field << 8, v */
    C_LOCK,                /* a: track, b: step | id << 6, v (NaN clears) */
    C_PLAY, C_STOP,
    C_MUTE,                /* a: track, b: quant, v: 0/1 */
    C_MACHINE,             /* a: track, b: machine */
    C_LEN,                 /* a: track, b: length */
    C_CURVE_PT,            /* a: curve, b: point | field << 8, v */
    C_CURVE_N,             /* a: curve, b: count */
    C_CURVE_PRESET,        /* a: curve, b: preset, v: amount (DUCK) */
    C_AB,                  /* b: 0/1 shape, honours SH_QUANT */
    C_LOAD,                /* the parsed project starts: positions, machines, snapshot (at the next bar if playing) */
    C_LOCK_CLEAR,          /* a: track, b: step, v: lock id (-1 all) */
    C_RESET_BARS,          /* a: track, b: bars */
    C_TRIG,                /* a: track: a live hit now (MIDI, a pad), without locks; v: accent 0/1 */
    C_FILL,                /* v: 0/1, momentary fill */
    C_PUNCH,               /* a: punch-in 0..5 (PI_*), v: 1 pressed / 0 released */
    C_PERF_CLEAR,          /* every held punch-in, the fill, the macro and the loops let go (stop, focus lost) */
    C_SNAP,                /* store a snapshot */
    C_RECALL,              /* recall it, quantized by SN_Q; again while it waits: taken back */
    C_PATTERN,             /* b: pattern, quantized by PAT_Q */
    C_LOOP,                /* a: track, b: 0 off / 2, 4, 8 steps */
    C_MACRO,               /* v: 0/1, momentary transition macro */
    C_TRK_FLAGS,           /* a: track, b: TF_* */
    C_NOTE_ON,             /* a: track, b: note: played live now (the keys); v: accent 0/1 */
    C_NOTE_OFF,            /* a: track, b: note: its key let go (closes the gate if it is the track's live note) */
    C_REC_NOTE,            /* as C_NOTE_ON, and written into the nearest sixteenth of the track while playing */
    C_PANIC,               /* every voice, the Rumble and the delays silent at once (from the audio thread) */
    C_PAT_COPY,            /* b: the pattern the playing one is copied into (with its locks) */
    C_UNDO_MARK,           /* keep the project as it is now (before a destructive edit) */
    C_UNDO,                /* a waiting scene/recall: taken back; else back to the kept pattern and globals (again: forward) */
    C_PAT_CLEAR,           /* b: pattern (TB_PAT_NOW: the playing one): its steps and locks cleared (sounds, lengths kept) */
    C_SCENE_STORE,         /* b: scene 0..3: the sound as it is now */
    C_SCENE_RECALL,        /* b: scene 0..3, quantized by SN_Q; the waiting one again: taken back */
    C_RUMBLE_PRESET,       /* b: preset: the Rumble's character set (TB_RPRESETS), its machine with it */
    C_REDO,                /* forward again after an undo */
    C_TRK_SHIFT,           /* a: track, b: TS_*: its steps (and locks) rotated or reversed over its length (C_UNDO_MARK
                            * first to undo it: once for a gesture of many) */
    C_MOTION,              /* a: track (0xFF global), b: param id, v: value: written into its motion lane here (playing) */
    C_MOTION_CLEAR,        /* a: track (0xFF global), b: param id (0xFFFF: every lane of the track; a 0xFE: all) */
    C_CHAIN,               /* a: link, b: pattern | bars << 8 (bars 0: the link and those after it cleared) */
    C_CLOCK,               /* a MIDI clock tick (24 a beat); v: seconds since the last one (0: unknown); b: how long ago
                            * it came, in 10 us */
    C_EXT_START,           /* MIDI start (b 0) or continue (b 1): plays from the next tick */
    C_SPP,                 /* b: MIDI song position (sixteenths) */
    C_ECO,                 /* b: 0..2 the CPU guard's level (1: drives and the limiter's look between samples simpler, 2:
                            * also the Rumble's sway still) */
    C_TRK_CLEAR,           /* a: track of the playing pattern, b: TC_STEPS (its steps and locks) or TC_LOCKS (the locks only) */
    C_TRK_INIT,            /* a: track of the playing pattern: its sound back to its machine's defaults (steps stay) */
    C_PAT_INIT,            /* b: pattern (TB_PAT_NOW: the playing one): as a new project has it (the kit, lengths, sounds; no steps, no locks) */
    /* (C_UNDO_MARK first to undo these) */
    C_EUCLID,              /* a: track, b: hits | rotation << 8: its trigs spread as evenly as they go over its length (the
                            * steps' notes and locks stay) */
    C_TRK_PASTE,           /* a: track of the playing pattern, b: pattern << 3 | track it is copied from: a track of the same
                            * kind whole (machine, sound, length, steps, locks), another kind its steps only */
    C_MUTATE,              /* a: track, b: 1..100 how much: its steps varied (accents, notes, ratchets, a trig more or less) */
    C_ACID                 /* a: track, b: seed (bits 0..9) | scale << 10 (ACS_*), v: density 0.2..1: a new acid line
                            * over its length (notes of the scale on C, accents, slides; its locks stay) */
};
enum { ACS_MINOR = 0, ACS_PHRYG, ACS_DORIAN, ACS_PENTA, ACS_OCT, ACS_N };
enum { TC_STEPS = 0, TC_LOCKS };
#define TB_PAT_NOW 0xFFu /* C_PAT_CLEAR / C_PAT_INIT: the pattern playing when the command is applied (as C_UNDO_MARK) */
enum { TS_LEFT = 0, TS_RIGHT, TS_REVERSE };
/* step fields for C_STEP */
enum { SFLD_TRIG = 0, SFLD_ACCENT, SFLD_SLIDE, SFLD_NOTE, SFLD_GATE, SFLD_MICRO, SFLD_RATCHET, SFLD_COND, SFLD_COND_N, SFLD_COND_K, SFLD_CLEAR, SFLD_RAMP, SFLD_LOCKTRIG };
/* the punch-in bank */
enum { PI_CUT = 0, PI_SLICE, PI_THROW, PI_BAND, PI_REPEAT, PI_FREEZE, PI_TAPE, PI_N };
/* log entry types (besides EV_TRIG) */
enum { LG_LOAD = 3, LG_PLAY, LG_STOP, LG_MUTE, LG_AB, LG_PUNCH, LG_RECALL, LG_PATTERN, LG_SNAP, LG_LOOP, LG_OFF, LG_REC, LG_SCENE, LG_CHAIN };

typedef struct { uint32_t t, g; uint8_t type, trk, step, rat; } tb_log_t;

typedef struct {
    uint8_t lk_id[TB_NLOCK]; /* the last trig's locks: they hold until the track's next trig */
    float lk_v[TB_NLOCK];
    uint8_t pos;             /* the step it is on */
    uint8_t pos_ring[4];     /* the positions scheduled for the next boundaries (by global step & 3) */
    uint32_t origin;         /* the global step its phase counts from */
    uint8_t pend_mute, pend_q;
    uint32_t loops;          /* how many times the track has wrapped (for CND_EVERY) */
    uint8_t acc;             /* the last trig was accented: accent modulation applies */
    uint8_t slide_prev;      /* the last trig slid: the next one is legato */
    uint8_t loop_len, loop_start, loop_req; /* a temporary loop (0 none); loop_req: the length asked for, 0xFF none */
    uint32_t loop_g0;
    uint8_t live_note;       /* the note the keys play on this track now */
    uint32_t skip_g;         /* a recorded note's step ahead of the playhead: its trig not again at this G */
    uint8_t cond_last;       /* the last conditional step's outcome (for CND_PRE / CND_NPRE) */
    uint32_t trig_g;         /* the last trig's global step, step and ratchet: only its own gate end closes it */
    uint8_t trig_st, trig_rat;
    uint32_t env_t0;         /* the ENV: its last start (samples), the value it rose from, running */
    float env_from;
    uint8_t env_on;
} tb_trkrt_t;

typedef struct {
    float sr, inv_sr;
    tb_project_t prj;
    tb_snap_t *snap;
    /* the undo history: compact states of a pattern (with its locks), the globals and the curves, oldest first,
     * u_n of them in u_used bytes; the project is state u_pos (u_n: newer than all, not kept yet) */
    uint8_t *uh;
    uint32_t u_used, u_n, u_pos;
    uint8_t undo_ok, redo_ok;  /* an undo / a redo can go (the UI's view) */
    uint32_t hum;            /* LIFE: the random source of the per-hit variation */
    /* transport */
    uint8_t playing, fill, load_pending;
    uint32_t now;            /* samples since init */
    uint32_t gstep;          /* the next global step to schedule */
    float until;             /* samples from now to that step's boundary */
    float step_len;          /* samples per sixteenth */
    float play_steps;        /* song position in steps (wraps at 512) */
    float lfo_pos;           /* the track LFOs' clock in steps (wraps at 1536: every rate's cycle fits); from the start's
                              * step when playing, running on when stopped */
    float lfo_v[TB_NTRK];    /* each track's LFO now, times its depth (per block; 0: off) */
    float env_v[TB_NTRK];    /* each track's ENV now, times its depth (per block, and at a hit; 0: off) */
    float env_raw[TB_NTRK];  /* the ENV itself 0..1 */
    float gmod[TB_MOD_NG];   /* the LFOs' and ENVs' sum on each of the song's targets (tb_mod_global), of its range */
    uint32_t cur_step;       /* the global step whose boundary passed last */
    tb_trkrt_t rt[TB_NTRK];
    /* events, sorted by time */
    tb_evt_t ev[TB_NEVT];
    uint32_t nev;
    /* the command queue (single producer: UI; single consumer: audio) */
    tb_cmd_t cmd[TB_NCMD];
    volatile uint32_t cmd_w, cmd_r;
    /* DSP */
    tb_kick_t kick;
    tb_rumble_t rumble;
    tb_shaper_t shaper;
    tb_voice_t voice[TB_NVOICE];
    float vp_last[TB_NTRK][TB_VNP]; /* the machine parameters each voice was last given, and for which machine */
    int8_t vp_mach[TB_NTRK];
    uint8_t ab_now, ab_pend, ab_pend_set;
    float send_now, kick_lvl_now, master_now;
    float lvl_now[TB_NTRK], snd_now[TB_NTRK], band_now[TB_NTRK];
    tb_svf_t band_f[TB_NTRK];
    tb_svf_coef_t band_c;
    /* the tracks' own effects (TP_FLT..TP_CRUSH) and the master bus (MS_*); the filters' coefficients glide (c: the
     * target, cn: now), the drives run at twice the rate (os: every track's signal TB_OS_LAT samples late, always) */
    tb_svf_t tfx_f[TB_NTRK], tfx_f2[TB_NTRK];     /* the filter: the resonant stage; LP24's first (Butterworth) */
    tb_svf_coef_t tfx_c[TB_NTRK], tfx_c2[TB_NTRK];
    float tfx_oct[TB_NTRK];                       /* the cutoff as it glides (octaves above 20 Hz) */
    uint8_t tfx_was[TB_NTRK];
    float fe_v[TB_NTRK], fe_pk[TB_NTRK];          /* the filter envelope 0..1; its peak (an accent: higher) */
    uint8_t fe_up[TB_NTRK], fe_kick[TB_NTRK];     /* rising; a hit: the filter set at once */
    tb_os_t tfx_os[TB_NTRK];
    float tfx_dmix[TB_NTRK];
    float tfx_hold[TB_NTRK], tfx_ph[TB_NTRK];
    tb_svf_t ms_f[2];
    tb_svf_coef_t ms_c, ms_cn;
    uint8_t ms_was;
    float ms_lo[2], ms_hi[2], ms_env;
    tb_os_t ms_os[2];
    float ms_dmix;
    tb_svf_t ms_dc[2];       /* the master's 20 Hz high-pass: no DC, no subsonic rumble into the limiter */
    tb_svf_coef_t ms_dc_c;
    float ms_sc, ms_gr, ms_gr_t, ms_mk; /* GLUE: the side chain's high-pass state, the gain now and its target, the make-up (dB) */
    /* FINISH: the glue compressor's side chain (two high-pass states), its level, gain and make-up; the push and the
     * clip's ceiling as they glide; the clip at twice the rate; its share (it fades in and out) */
    float fin_h1, fin_h2, fin_env, fin_gr, fin_gr_t, fin_mk, fin_push, fin_mix, fin_red;
    tb_os_t fin_os[2];
    /* the output limiter: 1 ms look-ahead, ceiling -1 dBFS (inter-sample peaks estimated), then a safety knee */
    float lim_buf[2][TB_LIM_MAX];
    float lim_h[2][8];         /* the last 8 samples: the inter-sample peaks at 1/4, 1/2, 3/4 between the middle two */
    float lim_hold, lim_g;
    int32_t lim_w, lim_len, lim_cnt;
    /* the FX delay */
    int16_t *fx;             /* TB_FX_MAX samples, static (on the FM-1 in .bss: the pool holds the project) */
    int32_t fx_w;
    float fx_t, fx_t_target, fx_lp, fx_lp_c, fx_fb, fx_level, fx_hpz, fx_hp_c;
    uint8_t fx_hp_on;
    /* the punch-in bank: held (by the player), active (after quantization), pending on / off */
    uint8_t pi_held[PI_N], pi_on[PI_N], pi_pend_on[PI_N], pi_pend_off[PI_N];
    tb_curve_t slice_curve;
    /* REPEAT: the target's mono mix recorded; while on, a segment of it loops */
    int16_t rep[TB_REP_MAX];
    int32_t rep_w, rep_start, rep_len, rep_pos;
    float rep_mix;
    uint8_t rep_tgt;
    /* the transition macro (glides) */
    float macro, macro_target;
    /* recall and pattern switch, pending */
    uint8_t recall_pend, pat_pend, pat_next;
    uint8_t scene_pend;      /* 1 + the scene a recall waits for (SN_Q), 0 none */
    /* the event log (tests, the browser's status) */
    tb_log_t log[TB_NLOG];
    uint32_t nlog;
    uint8_t log_on;
    /* the pattern chain: the link playing and its bars so far */
    uint8_t chain_pos, chain_bar, chain_was;
    /* motion lanes: recording (the last sixteenth written per lane, to fill a fast turn's gaps) */
    uint8_t mot_last[TB_NMOT], mot_any;
    /* the kick's side chain (TP_DUCK, FX_DUCK): up at a kick hit, back over about a step */
    float duck_env, duck_rel;
    uint8_t duck_att;
    /* each track's own duck (TP_DUCK by TP_DK_SRC, TP_DK_REL); the beat sources' last unit (DK_16..DK_2) */
    float tdk_env[TB_NTRK];
    uint8_t tdk_att[TB_NTRK];
    int32_t dk_unit[DK_N];
    /* the kick's layer (K_LAYER) */
    float lyr_env, lyr_dec, lyr_ph, lyr_ph2, lyr_inc, lyr_inc2, lyr_amp;
    tb_svf_t lyr_f;
    tb_svf_coef_t lyr_c;
    uint32_t lyr_seed;
    uint8_t lyr_type;
    /* the macro's riser: its position 0..1 (up over MACRO_RISE bars while the macro is held) */
    float rise, rise_ff;
    tb_svf_t rise_f[2];
    uint32_t rise_seed;
    /* TAPE STOP: the whole mix (mono) written into rep[], read behind at a falling rate */
    float tape_rate, tape_dec, tape_rp, tape_mix;
    uint8_t tape_on;
    /* MIDI clock: in (the tempo from the ticks' spacing, the phase from their count) and out (ticks due) */
    uint8_t ext_run, ext_wait, ext_cont;
    uint32_t ext_ticks;
    float ext_iv[24], ext_sum;
    uint8_t ext_ivn, ext_ivw;
    uint32_t spp;
    float clk_ph;
    uint32_t clk_out;        /* ticks the UI should send (it counts how many it sent) */
    uint8_t eco;             /* the CPU guard's level (C_ECO) */
    /* meters */
    float peak_l, peak_r, trk_meter[TB_NTRK];
    float scope_pk[TB_NTRK + 1]; /* each track's (and [TB_NTRK] the master's) sum of |x| since the screen last took it */
    uint32_t scope_n;            /* the samples in it */
    uint32_t nan_count;
} tb_engine_t;

void tb_engine_init(tb_engine_t *e, float sr);
/* the project as the defaults: 909 PUNCH on the kick, the Rumble on, a kit on tracks 2..7 */
void tb_project_defaults(tb_project_t *p);
/* render n frames (any n; split internally at events) into float L/R */
void tb_engine_render(tb_engine_t *e, float *l, float *r, uint32_t n);
void tb_engine_panic(tb_engine_t *e);

/* the command queue: returns 0 when full */
int tb_cmd(tb_engine_t *e, uint8_t op, uint8_t a, uint16_t b, float v);
static inline int tb_set_param(tb_engine_t *e, int trk, int id, float v) { return tb_cmd(e, C_PARAM, (uint8_t)(trk < 0 ? 0xFF : trk), (uint16_t)id, v); }
static inline int tb_set_step(tb_engine_t *e, int trk, int step, int field, float v) { return tb_cmd(e, C_STEP, (uint8_t)trk, (uint16_t)(step | field << 8), v); }
int tb_set_lock(tb_engine_t *e, int trk, int step, int id, float v);

/* reads for the UI (racy by design: single 32-bit or float values) */
float tb_param_get(const tb_engine_t *e, int trk, int id);
int tb_track_pos(const tb_engine_t *e, int trk);
float tb_eff(const tb_engine_t *e, int trk, int id);
/* the machine tracks a punch-in target covers (bit t) */
uint32_t tb_target_tracks(const tb_engine_t *e, int target);

/* a project file: checked whole first (an error returns its line and changes nothing), then read into the project,
 * which C_LOAD then starts. Call it where the render does not run meanwhile (the browser's worklet, the FM-1's start) */
int tb_project_parse(tb_engine_t *e, const char *text, uint32_t len);
/* the same from chunks (store objects): get(ctx, k, dst, max) puts chunk k (< max bytes: the last; < 0: none); buf
 * holds chunk + TB_LINE_MAX bytes */
#define TB_LINE_MAX 400
typedef int (*tb_chunk_fn)(void *ctx, uint32_t k, char *dst, uint32_t max);
int tb_project_parse_chunks(tb_engine_t *e, tb_chunk_fn get, void *ctx, char *buf, uint32_t chunk);
/* the project in chunks of exactly chunk bytes, the last shorter (an extra "\n" when it would end on a chunk's end);
 * flush returns 0 when it kept one; the total, 0 when one failed */
typedef int (*tb_flush_fn)(void *ctx, const char *b, uint32_t n);
uint32_t tb_project_write_chunks(const tb_project_t *p, char *buf, uint32_t chunk, tb_flush_fn flush, void *ctx);
/* the project's locks */
int tb_step_locks(const tb_project_t *p, int pat, int trk, int step, uint8_t *id, float *v); /* the step's (<= TB_NLOCK) */
int tb_lock_get(const tb_project_t *p, int pat, int trk, int step, int id, float *v);         /* 1: there is one */
int tb_lock_put(tb_project_t *p, int pat, int trk, int step, int id, float v);                /* 0: the step or the list full */
void tb_lock_del(tb_project_t *p, int pat, int trk, int step, int id);                        /* id < 0: all of the step */
int tb_pattern_used(const tb_project_t *p, int pat);
uint8_t tb_default_machine(int trk); /* the default kit's machine on a track */ /* it has trigs or locks, or differs from the default pattern */
uint32_t tb_project_write(const tb_project_t *p, char *buf, uint32_t cap);
/* the globals a scene (and MORPH) leaves alone: the tempo, the master, the live settings, the toggles */
int tb_scene_skip(int id);
/* the Rumble presets (C_RUMBLE_PRESET): starting points, each a sweet spot; what they leave out stays */
#define TB_RPRESETS 14 /* 0..5 the HALL's (as before 0.9.2), then two for each other Rumble machine */
const char *tb_rumble_preset_name(int i);
