/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The percussion, bass and synth machines (tracks 2..7): one mono voice per track, original synthesis.
 * Percussion: RIM, SCRAPE, SKIN, WIRE, BURST, NOISE HATS, RIDE, SNARE, METAL, MODAL, COWBELL.
 * Bass / synth: IMPULSE BASS, RES PAIR, FILTER VOICE, FB STAB, PULSE BASS, FM BASS, RES BASS, CHORD STAB, FM HOOK,
 * SYNC LEAD, RES DRONE. Since 0.6: CLAP, TOM (percussion), REESE, SUB BOOM, ACID (bass), HOOVER (synth). Tonal machines play the step's note + TUNE; a slide glides to the next note with the
 * envelopes running on (no retrigger); a gate closes at the step's gate length. */
#pragma once
#include "tb_dsp.h"
#include "tb_params.h"

#define TB_VLINE 1024 /* per voice: the comb / coupled lines (WIRE, FB STAB) */
/* what the engine gives a voice: the machine's eight (TP_M0..TP_M7), then the track filter's CUTOFF (0..1), RESO and
 * the filter envelope's DECAY (the 303 runs its own filter from them) */
#define TB_VNP (TB_NMP + 3)
#define TB_VP_CUT TB_NMP
#define TB_VP_RES (TB_NMP + 1)
#define TB_VP_FDEC (TB_NMP + 2)

/* a two-pole resonator: an impulse of 1 rings at about 1 */
typedef struct { float y1, y2, a1, a2, g; } tb_res_t;

typedef struct {
    float sr, inv_sr;
    int machine;
    float mp[TB_VNP];             /* the parameters as the track has them (four sounds, TUNE, DECAY, GLIDE, AMOUNT; +3) */
    float p[TB_NMP];              /* what the synthesis below reads: each machine's own inner values, from mp */
    float glide_ms, mgain;        /* GLIDE; a level trim the four sounds ask for */
    float note, detune;           /* the note playing (MIDI) and its LIFE offset: TUNE moves it while it sounds */
    /* the note */
    float hz, hz_target, glide_c; /* pitch now / target, the glide coefficient */
    float vel, acc;
    float accd;                   /* the track's ACCENT depth (1: an accent as it always was) */
    float life;                   /* LIFE (set by the engine): a few cents of pitch variation per hit */
    float kgain;                  /* the key-follow level trim of the note playing */
    uint8_t on, gate, open;       /* sounding, gate held, NOISE HATS open */
    float t;                      /* seconds since the trigger */
    float env[4], ec[4];          /* envelopes and their per-sample coefficients */
    float ph[6];                  /* oscillator phases (turns) */
    float z[6];                   /* misc state */
    tb_res_t res[4];
    tb_svf_t f[4];
    tb_svf_coef_t fc[4];
    tb_rng_t rng;
    float line[TB_VLINE];
    int32_t lw;
    float out_last;
    float crat[3];                /* CHORD's three pitch factors (voicing, detune), per block; HOOVER's pulse widths */
    float lad[4];                 /* the 303's ladder stages */
    float pk, pk_c, dc_r;         /* the output's decaying peak: a resonator stops when it has died away, not at a time */
    tb_dc_t dc, ldc[2];           /* the output's DC blocker; FB STAB's loops' */
    uint32_t cnt;                 /* samples since the trigger: coefficient updates every 16 */
} tb_voice_t;

void tb_voice_init(tb_voice_t *v, float sr, uint32_t seed);
void tb_voice_set_machine(tb_voice_t *v, int machine);
/* this block's parameters (locks and accent modulation applied): TB_VNP values */
void tb_voice_params(tb_voice_t *v, const float *mp);
/* a trigger: note (MIDI), velocity, accent 0/1, legato (the previous step slid into this one) */
void tb_voice_trigger(tb_voice_t *v, int note, float vel, float acc, int legato);
void tb_voice_release(tb_voice_t *v);
float tb_voice_tick(tb_voice_t *v);
void tb_voice_panic(tb_voice_t *v);
