/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The parameter model: one table for the engine, the FM-1 app, the browser and the project files.
 * Every parameter has a stable id, a short name (used in project files), a range in real units and a default.
 *   ids   0 .. 15  track parameters (each track its own copy; lockable per step)
 *   ids  64 ..     global parameters (tempo, Rumble, Volume Shaper); some lockable per step on the kick track
 * Values are real units (Hz, ms, dB, 0..1 amounts, enum indices). */
#pragma once
#include <stdint.h>

/* ------------------------------------------------------------------ tracks --- */
enum {
    TP_LEVEL = 0,  /* dry level 0..1.5 */
    TP_PAN,        /* -1..1 */
    TP_SEND,       /* kick: Rumble send; other tracks: delay send (later) */
    TP_M0,         /* machine parameters: their meaning comes from the machine (tb_machines) */
    TP_M1,
    TP_M2,
    TP_M3,
    TP_M4,
    TP_M5,
    TP_M6,
    TP_M7,
    /* the track's own effects (after its voice, before pan and sends); 0 = off, then bypassed */
    TP_FLT,        /* 0..1 the filter's CUTOFF (tb_cut_hz: 20 Hz .. 20 kHz); its type TP_FTYPE (1.0: a low-pass open) */
    TP_RES,        /* 0..1 the filter's resonance */
    TP_DRV,        /* 0..1 drive (soft saturation, level compensated) */
    TP_CRUSH,      /* 0..1 bit and sample-rate reduction */
    TP_DUCK,       /* 0..1 ducked by the kick (a side chain: down at each kick hit, back over about a step) */
    /* added in 0.7: neutral defaults keep older projects as they sounded */
    TP_ACC,        /* 0..1 how much an accent does (1: as before; 0: an accented step plays as any other) */
    TP_LFO_RATE,   /* enum TB_LFO_RATES: the track's LFO in note values, in time with the song */
    TP_LFO_SHAPE,  /* enum SINE, TRI, SAW DN, SAW UP, SQUARE, RANDOM (a new value each cycle) */
    TP_LFO_DEPTH,  /* -1..1 of the target's range; 0 off */
    TP_LFO_DEST,   /* the target: a track parameter id TP_LEVEL..TP_CRUSH */
    /* added in 0.9 */
    TP_DK_SRC,     /* enum DK_*: what TP_DUCK ducks against: the kick heard, or a fixed beat (in time with the song) */
    TP_DK_REL,     /* 0.25..4: how long the duck takes to come back (1: about a step for the kick, the unit's half) */
    /* added in 0.9.2: a modulation envelope, started by each of the track's hits; its targets as the LFO's */
    TP_ENV_ATK,    /* ms: the rise */
    TP_ENV_DEC,    /* ms: the fall (to about 1 %) */
    TP_ENV_DEPTH,  /* -1..1 of the target's range; 0 off */
    TP_ENV_DEST,   /* the target, as TP_LFO_DEST */
    /* added in 1.0: the filter's type and its envelope (its AMOUNT: TP_M7 of the machine tracks, a machine's voicing) */
    TP_FTYPE,      /* enum FT_*: LP24, LP12, BP, HP */
    TP_FE_ATK,     /* ms: the filter envelope's rise */
    TP_FE_DEC,     /* ms: its fall (to about 1 %) */
    TP_COUNT
};
#define TB_NMP 8 /* machine parameters per machine */
/* since 1.0 the machines of tracks 3..8 (not the kicks) share one layout: TP_M0..TP_M3 their four sounds (A..D, made to
 * have no bad setting), TP_M4 TUNE (semitones) or PITCH, TP_M5 DECAY, TP_M6 GLIDE (bass and synth; '-' percussion),
 * TP_M7 the filter envelope's AMOUNT; the kicks keep their eight */
#define TB_MA 0 /* the four sounds: TP_M0 + TB_MA .. */
#define TB_MP_TUNE 4
#define TB_MP_DEC 5
#define TB_MP_GLIDE 6
#define TB_MP_FAMT 7
enum { FT_LP24 = 0, FT_LP12, FT_BP, FT_HP, FT_N };
/* the filter's CUTOFF 0..1 in Hz (10 octaves from 20 Hz) and back */
float tb_cut_hz(float c);
float tb_hz_cut(float hz);
enum { DK_KICK = 0, DK_16, DK_8, DK_4, DK_2, DK_N }; /* TP_DK_SRC: the kick, or every 1/16, 1/8, 1/4, 1/2 */
/* the LFO's and the ENV's targets (TP_LFO_DEST, TP_ENV_DEST): 0..TB_MOD_TRK the track parameter of that id (LEVEL ..
 * CRUSH, DUCK, ACCENT); above it the song's (tb_mod_global): the Rumble's TONE, DECAY, LEVEL, the shaper's depth, the
 * delay's feedback and level, the master filter */
#define TB_MOD_TRK 16
#define TB_MOD_NG 7
int tb_mod_global(int k); /* k 0..TB_MOD_NG-1: its global parameter id */

/* ------------------------------------------------------------------ globals --- */
#define TB_G0 64
enum {
    G_TEMPO = TB_G0, /* bpm */
    G_SWING,         /* 50..75 % */
    G_MASTER,        /* 0..1.5 */
    /* Rumble: tap */
    R_TAP,           /* enum Full, Body, Tail */
    R_TAP_POST,      /* enum Pre, Post (relative to the kick's drive) */
    R_ROUTE,         /* enum Reverb, Delay, Delay>Reverb, Reverb>Delay, Reverb+Delay, Reverb+multiband delay */
    /* reverb */
    R_PREDELAY,      /* ms */
    R_DECAY,         /* s (T60) */
    R_SIZE,          /* 0..1 */
    R_DAMP,          /* Hz, high-frequency damping in the hall */
    /* delay */
    R_DTIME,         /* ms (when R_DSYNC is Off) */
    R_DSYNC,         /* enum Off, 1/32, 1/16T, 1/16, 1/8T, 1/16D, 1/8, 1/4T, 1/8D, 1/4, 1/4D, 1/2 */
    R_FB,            /* 0..0.98 */
    R_FBLP,          /* Hz */
    /* drive slots: in, delay feedback, return */
    R_IN_TYPE,       /* enum Off, Soft, Asym, Fold */
    R_IN_DRIVE,      /* dB 0..36 */
    R_IN_TRIM,       /* dB -24..6 */
    R_FB_TYPE,       /* enum Off, Soft, Hard, Crush */
    R_FB_DRIVE,
    R_FB_TRIM,
    R_RET_TYPE,      /* enum Off, Soft, Asym, Hard */
    R_RET_DRIVE,
    R_RET_TRIM,
    /* filters */
    R_HP,            /* Hz */
    R_LP,            /* Hz */
    R_POSTLP,        /* Hz; 20000 = off */
    /* return */
    R_LEVEL,         /* 0..1.5 */
    R_MUTE,          /* 0/1 Return Mute */
    R_SENDCUT,       /* 0/1 Send Cut */
    R_FREEZE,        /* 0/1 Hold/Freeze */
    /* Volume Shaper */
    SH_MODE,         /* enum Off, Kick, Clock, Step */
    SH_RATCH,        /* enum Every, First */
    SH_LOOP,         /* enum Beat, Bar, 2 Bars (Clock mode) */
    SH_LEN,          /* ms: the curve's length in Kick and Step mode */
    SH_DEPTH,        /* 0..1 */
    SH_SHIFT,        /* -0.5..0.5 of the curve */
    SH_AB,           /* enum A, B */
    SH_QUANT,        /* enum Off, Beat, Bar: when an A/B change takes effect */
    SH_SPLIT,        /* Hz crossover for the split depth; 0 = one depth for all */
    SH_HIDEPTH,      /* 0..1 depth above the crossover */
    /* the FX delay (percussion, bass and synth sends: TP_SEND on tracks 2..7): dark, its feedback soft-clipped */
    FX_SYNC,         /* enum as R_DSYNC */
    FX_TIME,         /* ms when FX_SYNC is OFF */
    FX_FB,           /* 0..0.95 */
    FX_LP,           /* Hz in the feedback */
    FX_LEVEL,        /* 0..1.5 */
    /* accent as a modulation source: three targets with their own amounts (fraction of the range, -1..1) */
    AC1_T, AC1_A, AC2_T, AC2_A, AC3_T, AC3_A,
    /* the punch-in bank's settings */
    PI_THROW_T,      /* enum targets: KICK, RUMBLE, PERC, SYNTH, T3..T8 */
    PI_BAND_T,
    PI_REPEAT_T,
    PI_REPEAT_DIV,   /* enum 1/8, 1/16, 1/32 */
    PI_SLICE_Q,      /* enum OFF, 1/16: when SLICE engages */
    PI_REPEAT_Q,     /* enum OFF, 1/16 */
    PI_REL_Q,        /* enum NOW, BAR: when a release takes effect */
    PI_THROW_AMT,    /* 0..1: the send while ECHO THROW is held */
    /* fill: may override the kick's Rumble send and the shape */
    FILL_SEND,       /* 0 = off, else the send during a fill */
    FILL_SHAPE,      /* enum OFF, A, B */
    /* snapshot recall and pattern switch: quantization */
    SN_Q,            /* enum NOW, BEAT, BAR */
    PAT_Q,           /* enum NOW, BEAT, BAR */
    MACRO_DEPTH,     /* 0..1: the transition macro's strength */
    /* the master bus (after everything, before the limiter); neutral defaults: bypassed */
    MS_FLT,          /* -1..1 DJ filter as TP_FLT */
    MS_RES,          /* 0..1 */
    MS_LOW,          /* -12..12 dB low shelf (about 150 Hz) */
    MS_HIGH,         /* -12..12 dB high shelf (about 5 kHz) */
    MS_DRIVE,        /* 0..1 saturation */
    MS_GLUE,         /* 0..1 a bus compressor: threshold down, ratio up, made up */
    MUTE_Q,          /* enum NOW, BEAT, BAR: when a mute from the panel lands */
    /* Rumble additions (audit 2026-11-27): neutral defaults keep older projects as they sounded */
    R_RES,           /* 0..1 resonance of the TONE low-pass (0 = Butterworth) */
    R_GHOST,         /* 0..1 ghost hits: the RUMBLE lane's trigs (and the keys on it) feed a send-only kick, pitched by
                      * the step's note (C2 = the kick's own pitch); 0 = off; lockable: a level per step */
    SH_LSYNC,        /* enum as R_DSYNC: the shaper's length in note values (OFF: SH_LEN in ms) */
    G_LIFE,          /* 0..1 per-hit variation of the machine tracks' level (not the kick): no two hits alike */
    FX_HP,           /* Hz: a high-pass in the FX delay's feedback (dub: the repeats thin out, never mud); <= 20 off */
    G_MORPH,         /* 0..1: the sound glides from now (0) to the snapshot (1): continuous values cross, the rest at 0.5 */
    R_WIDTH,         /* 0..1: the Rumble's hall in stereo above ~150 Hz (the low end stays mono) */
    R_HALL,          /* enum ROOM, PLATE, HALL: the hall's character (density, line lengths, damping, sway) */
    R_PSYNC,         /* enum OFF, 1/64, 1/32T, 1/32, 1/16T, 1/16: the pre-delay in note values (OFF: R_PREDELAY ms) */
    G_MORPH_TO,      /* enum SNAP, SC 1..4: what MORPH glides to (the snapshot or a scene) */
    /* added in 0.5 (features after the audit 2026-12-07): neutral defaults keep older projects as they sounded */
    MS_DMIX,         /* 0..1 the master DRIVE's mix with the clean bus (1: all driven, as before; below: parallel) */
    FX_DUCK,         /* 0..1 the FX delay's return ducked by the kick */
    K_LAYER,         /* enum OFF, CLICK, NOISE, RIM: a short transient layered onto the kick (dry only) */
    K_LYR_LVL,       /* 0..1 its level */
    K_LYR_TUNE,      /* -12..12 st its pitch */
    G_TRANSPOSE,     /* -12..12 st the bass and synth tracks' sequenced notes (the keys play what they play) */
    MACRO_RISE,      /* enum OFF, 1, 2, 4, 8 bars: a noise riser while the macro is held, up over that many bars */
    PI_TAPE_LEN,     /* enum 1/8, 1/4, 1/2: how long TAPE STOP takes to stop (at most ~0.45 s) */
    PAT_CHAIN,       /* 0/1 the pattern chain plays (each link its pattern for its bars, then the next) */
    CLK_IN,          /* 0/1 follow MIDI clock (start, stop, continue, song position) */
    CLK_OUT,         /* 0/1 send MIDI clock, start and stop */
    /* added in 0.6: the Rumble as machines (RM_HALL is the Rumble as it was) */
    R_MACH,          /* enum HALL, ROLLER, RESONATOR, DUB TAPE, SMEAR */
    R_MA,            /* 0..1 the Rumble machine's first control (its name per machine: tb_rumble_mlabel) */
    R_MB,            /* 0..1 its second */
    R_TUNE,          /* -12..12 st: ROLLER, RESONATOR (on the kick's PITCH), SMEAR (the grains' pitch) */
    /* added in 0.7: each Rumble machine's own controls (neutral defaults: as 0.6 sounded) */
    R_RO_WAVE,       /* 0..1 ROLLER: the saw over the sine (0.5 as before; 0 a pure sine, 1 all saw) */
    R_RO_SUB,        /* 0..1 ROLLER: a sine an octave below */
    R_RS_DETUNE,     /* 0..1 RESONATOR: the fifth and the octave pulled apart (up to about 30 cents): a chorus */
    R_TP_FLUT,       /* 0..1 DUB TAPE: the flutter (0.5 as before), apart from the slow WOW */
    R_SM_REV,        /* 0..1 SMEAR: the share of grains played backwards */
    /* added in 0.8: the master's finish (OFF in older projects: as they sounded; a new project starts at CLUB) */
    MS_FINISH,       /* enum OFF, SOFT, CLUB, HOT: glue compressor, saturation and the push into the limiter in one */
    G_END
};
#define TB_NGLOBAL (G_END - TB_G0)

enum { PK_CONT = 0, PK_ENUM = 1, PK_INT = 2, PK_BOOL = 3 };
enum { PC_LIN = 0, PC_EXP = 1, PC_SQR = 2 };  /* how a knob's 0..1 maps to the range (SQR: levels, fine near unity) */

typedef struct {
    const char *name;   /* project file key, unique */
    const char *label;  /* short screen label (<= 8 chars) */
    float min, max, def;
    uint8_t kind, curve;
    uint8_t lockable;   /* may be locked per step */
    uint8_t nchoices;   /* PK_ENUM */
    const char *const *choices;
    const char *unit;
} tb_param_desc_t;

/* the descriptor of a parameter id (track or global); 0 for an unknown id */
const tb_param_desc_t *tb_param_desc(int id);
/* by project-file name; -1 if unknown */
int tb_param_by_name(const char *name);
/* knob position 0..1 <-> value, by the descriptor's curve */
float tb_param_from_knob(int id, float k);
float tb_param_to_knob(int id, float v);
float tb_param_clamp(int id, float v);
/* a value as text for the screen: "52 Hz", "REVERB", "-6.0 dB" (buf >= 16) */
void tb_param_text(int id, float v, char *buf, int machine);
/* the Rumble machine's name for R_MA (0), R_MB (1), R_TUNE (2) */
const char *tb_rumble_mlabel(int mach, int which);

/* --------------------------------------------------------------- machines --- */
enum {
    M_NONE = 0,
    M_K909,      /* 909 Punch */
    M_KWARE,     /* Warehouse */
    M_KHAMMER,   /* Industrial Hammer */
    M_KTAIL,     /* Hard Tail */
    /* percussion */
    M_RIM, M_SCRAPE, M_SKIN, M_WIRE, M_BURST, M_HATS, M_RIDE, M_SNARE, M_METAL,
    /* bass and synth */
    M_IMPULSE, M_RESPAIR, M_FILTVOICE, M_FBSTAB, M_PULSE, M_FMBASS, M_RESBASS, M_CHORD, M_FMHOOK, M_SYNC, M_DRONE,
    /* percussion added in 0.4 (at the end: the ids of the older ones stay) */
    M_MODAL, M_COWBELL,
    /* added in 0.6 */
    M_KBOOM, M_KDIST, M_KFM, M_KLOFI, M_KDRIFT,  /* kicks */
    M_CLAP, M_TOM,                              /* percussion */
    M_REESE, M_SUBBOOM, M_ACID,                 /* bass */
    M_HOOVER,                                   /* synth */
    /* added in 0.9 */
    M_TB303,                                    /* bass: the classic acid voice, its distortion and delay send */
    M_COUNT
};
/* punch-in targets (PI_*_T) */
enum { PT_KICK = 0, PT_RUMBLE, PT_PERC, PT_SYNTH, PT_T3, PT_T8 = PT_T3 + 5, PT_COUNT };
enum { MK_NONE = 0, MK_KICK = 1, MK_PERC = 2, MK_BASS = 3, MK_SYNTH = 4 };

typedef struct {
    const char *label; /* <= 8 chars */
    float min, max, def;
    uint8_t curve;
    const char *unit;
} tb_mparam_t;

typedef struct {
    const char *name;  /* project file key */
    const char *label; /* screen name */
    uint8_t kind;
    tb_mparam_t p[TB_NMP];
} tb_machine_desc_t;

const tb_machine_desc_t *tb_machine_desc(int m);
/* a machine's voicing: what its track's filter and filter envelope start at (CUTOFF, RESO, TYPE, ATTACK, DECAY) when
 * the machine is loaded; 0 for a kick (its track's filter stays as it is) */
typedef struct { float cut, res; uint8_t type; float atk, dec; } tb_voicing_t;
const tb_voicing_t *tb_machine_voicing(int m);
/* a track's parameters p[TP_COUNT] set to what a machine brings: its eight, and its voicing (not on the kick) */
void tb_machine_apply(int machine, float *p);
/* a machine parameter turned in steps (a count, a chord, a ratio from a list): 1 */
int tb_mparam_steps(int m, int i);
/* FM BASS and FM HOOK's RATIO, FB STAB's INTERVAL: the values their steps stand for */
float tb_mparam_step_value(int m, int i, float v);
int tb_machine_by_name(const char *name);
/* the range of a track parameter for a machine (TP_M0.. from the machine table, others from the param table) */
void tb_tparam_range(int machine, int tp, float *min, float *max, float *def, uint8_t *curve);
/* the same for a track parameter of a machine (TP_M0..TP_M7 by the machine's ranges) */
float tb_tparam_from_knob(int machine, int tp, float k);
float tb_tparam_to_knob(int machine, int tp, float v);
float tb_tparam_clamp(int machine, int tp, float v);

/* the DJ filter (TP_FLT, MS_FLT): its cutoff for a value -1..1 (below 0 the low-pass, above the high-pass); 0 off */
float tb_dj_hz(float v);
#define TB_DJ_DEAD 0.02f
