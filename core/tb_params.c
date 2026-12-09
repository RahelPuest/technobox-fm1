/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
#include "tb_params.h"
#include "tb_math.h"

static const char *const CH_TAP[] = {"FULL", "BODY", "TAIL"};
static const char *const CH_PREPOST[] = {"PRE", "POST"};
static const char *const CH_RMACH[] = {"HALL", "ROLLER", "RESONATR", "DUB TAPE", "SMEAR"};
static const char *const CH_ROUTE[] = {"REVERB", "DELAY", "DLY>REV", "REV>DLY", "REV+DLY", "REV+MB"};
static const char *const CH_SYNC[] = {"OFF", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/4D", "1/2"};
static const char *const CH_INDRV[] = {"OFF", "SOFT", "ASYM", "FOLD"};
static const char *const CH_FBDRV[] = {"OFF", "SOFT", "HARD", "CRUSH"};
static const char *const CH_RETDRV[] = {"OFF", "SOFT", "ASYM", "HARD"};
static const char *const CH_OFFON[] = {"OFF", "ON"};
static const char *const CH_SHMODE[] = {"OFF", "KICK", "CLOCK", "STEP"};
static const char *const CH_RATCH[] = {"EVERY", "FIRST"};
static const char *const CH_LOOP[] = {"BEAT", "BAR", "2 BARS"};
static const char *const CH_AB[] = {"A", "B"};
static const char *const CH_QUANT[] = {"OFF", "BEAT", "BAR"};
static const char *const CH_ACT[] = {"OFF", "LEVEL", "SEND", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8"};
static const char *const CH_PT[] = {"KICK", "RUMBLE", "PERC", "SYNTH", "T3", "T4", "T5", "T6", "T7", "T8"};
static const char *const CH_DIV[] = {"1/8", "1/16", "1/32"};
static const char *const CH_Q16[] = {"OFF", "1/16"};
static const char *const CH_RELQ[] = {"NOW", "BAR"};
static const char *const CH_FSHAPE[] = {"OFF", "A", "B"};
static const char *const CH_NBB[] = {"NOW", "BEAT", "BAR"};
static const char *const CH_HALL[] = {"ROOM", "PLATE", "HALL"};
static const char *const CH_PSYNC[] = {"OFF", "1/64", "1/32T", "1/32", "1/16T", "1/16"};
static const char *const CH_MTO[] = {"SNAP", "SCENE 1", "SCENE 2", "SCENE 3", "SCENE 4"};
static const char *const CH_LAYER[] = {"OFF", "CLICK", "NOISE", "RIM"};
static const char *const CH_RISE[] = {"OFF", "1 BAR", "2 BARS", "4 BARS", "8 BARS"};
static const char *const CH_TAPE[] = {"1/8", "1/4", "1/2"};
static const char *const CH_LRATE[] = {"1/16", "1/8", "1/4T", "1/4", "1/4D", "1/2", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS"};
static const char *const CH_LSHAPE[] = {"SINE", "TRI", "SAW DN", "SAW UP", "SQUARE", "RANDOM"};
static const char *const CH_DKSRC[] = {"KICK", "1/16", "1/8", "1/4", "1/2"};
static const char *const CH_FINISH[] = {"OFF", "SOFT", "CLUB", "HOT"};
static const char *const CH_LDEST[] = {"LEVEL", "PAN", "SEND", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "FLTR", "RESO", "DRIVE", "CRUSH",
                                       "DUCK", "ACCENT", "R TONE", "R DECAY", "R LEVEL", "SH DEPTH", "DLY FB", "DLY LVL", "M FLTR"};
int tb_mod_global(int k)
{
    static const int16_t G[TB_MOD_NG] = {R_LP, R_DECAY, R_LEVEL, SH_DEPTH, FX_FB, FX_LEVEL, MS_FLT};
    return k >= 0 && k < TB_MOD_NG ? G[k] : -1;
}

#define C(nm, lb, mn, mx, df, cv, lk, un) {nm, lb, mn, mx, df, PK_CONT, cv, lk, 0, 0, un}
#define E(nm, lb, df, lk, ch) {nm, lb, 0.0f, (float)(sizeof ch / sizeof ch[0]) - 1.0f, df, PK_ENUM, PC_LIN, lk, (uint8_t)(sizeof ch / sizeof ch[0]), ch, ""}
#define I(nm, lb, mn, mx, df, lk, un) {nm, lb, mn, mx, df, PK_INT, PC_LIN, lk, 0, 0, un}
#define B(nm, lb, df, lk) {nm, lb, 0.0f, 1.0f, df, PK_BOOL, PC_LIN, lk, 2, CH_OFFON, ""}

static const tb_param_desc_t TRACK[TP_COUNT] = {
    C("level", "LEVEL", 0.0f, 1.5f, 0.8f, PC_SQR, 1, ""),
    C("pan", "PAN", -1.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("send", "SEND", 0.0f, 1.0f, 0.0f, PC_SQR, 1, ""),
    C("m0", "M0", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("m1", "M1", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("m2", "M2", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("m3", "M3", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("m4", "M4", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("m5", "M5", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("m6", "M6", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("m7", "M7", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("flt", "FLTR", -1.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("res", "RESO", 0.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("drv", "DRIVE", 0.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("crush", "CRUSH", 0.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("duck", "DUCK", 0.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("acc", "ACCENT", 0.0f, 1.0f, 1.0f, PC_LIN, 1, ""),
    E("lfo_rate", "LFO RATE", 6.0f, 0, CH_LRATE),
    E("lfo_shape", "LFO WAVE", 0.0f, 0, CH_LSHAPE),
    C("lfo_depth", "LFO DPTH", -1.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    E("lfo_dest", "LFO DEST", 11.0f, 0, CH_LDEST),
    E("dk_src", "SOURCE", 0.0f, 0, CH_DKSRC),
    C("dk_rel", "RETURN", 0.25f, 4.0f, 1.0f, PC_EXP, 1, "x"),
    C("env_atk", "ATTACK", 0.0f, 2000.0f, 2.0f, PC_SQR, 1, "ms"),
    C("env_dec", "DECAY", 10.0f, 8000.0f, 300.0f, PC_EXP, 1, "ms"),
    C("env_depth", "DEPTH", -1.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    E("env_dest", "DEST", 11.0f, 0, CH_LDEST),
};

static const tb_param_desc_t GLOBAL[TB_NGLOBAL] = {
    C("tempo", "TEMPO", 60.0f, 200.0f, 132.0f, PC_LIN, 0, "BPM"),
    C("swing", "SWING", 50.0f, 75.0f, 50.0f, PC_LIN, 0, "%"),
    C("master", "MASTER", 0.0f, 1.5f, 0.9f, PC_SQR, 0, ""),
    E("r_tap", "TAP", 0.0f, 0, CH_TAP),
    E("r_tap_post", "TAP AT", 0.0f, 0, CH_PREPOST),
    E("r_route", "ROUTE", 0.0f, 0, CH_ROUTE),
    C("r_predelay", "PREDLY", 0.0f, 200.0f, 12.0f, PC_LIN, 0, "ms"),
    C("r_decay", "DECAY", 0.3f, 12.0f, 3.5f, PC_EXP, 1, "s"),
    C("r_size", "SIZE", 0.0f, 1.0f, 0.7f, PC_LIN, 0, ""),
    C("r_damp", "DAMP", 500.0f, 16000.0f, 3500.0f, PC_EXP, 0, "Hz"),
    C("r_dtime", "D TIME", 1.0f, 1000.0f, 340.0f, PC_EXP, 0, "ms"),
    E("r_dsync", "D SYNC", 8.0f, 0, CH_SYNC),
    C("r_fb", "FEEDBK", 0.0f, 0.98f, 0.45f, PC_LIN, 0, ""),
    C("r_fblp", "FB LP", 200.0f, 16000.0f, 2400.0f, PC_EXP, 0, "Hz"),
    E("r_in_type", "IN DRV", 1.0f, 0, CH_INDRV),
    C("r_in_drive", "PRE DRV", 0.0f, 24.0f, 6.0f, PC_LIN, 1, "dB"),
    C("r_in_trim", "IN TRIM", -24.0f, 6.0f, -3.0f, PC_LIN, 0, "dB"),
    E("r_fb_type", "FB DRV", 0.0f, 0, CH_FBDRV),
    C("r_fb_drive", "FB AMT", 0.0f, 24.0f, 6.0f, PC_LIN, 0, "dB"),
    C("r_fb_trim", "FB TRIM", -24.0f, 0.0f, -3.0f, PC_LIN, 0, "dB"),
    E("r_ret_type", "RET DRV", 1.0f, 0, CH_RETDRV),
    C("r_ret_drive", "GRIT", 0.0f, 24.0f, 9.0f, PC_LIN, 1, "dB"),
    C("r_ret_trim", "RET TRM", -24.0f, 6.0f, -2.0f, PC_LIN, 0, "dB"),
    C("r_hp", "HP", 20.0f, 300.0f, 40.0f, PC_EXP, 1, "Hz"),
    C("r_lp", "TONE", 60.0f, 2500.0f, 900.0f, PC_EXP, 1, "Hz"),
    C("r_postlp", "POST LP", 200.0f, 20000.0f, 20000.0f, PC_EXP, 0, "Hz"),
    C("r_level", "LEVEL", 0.0f, 1.5f, 0.8f, PC_SQR, 0, ""),
    B("r_mute", "RET MUTE", 0.0f, 0),
    B("r_sendcut", "SENDCUT", 0.0f, 0),
    B("r_freeze", "FREEZE", 0.0f, 0),
    E("sh_mode", "SHAPER", 1.0f, 0, CH_SHMODE),
    E("sh_ratch", "RATCHET", 0.0f, 0, CH_RATCH),
    E("sh_loop", "LOOP", 0.0f, 0, CH_LOOP),
    C("sh_len", "LENGTH", 20.0f, 2000.0f, 420.0f, PC_EXP, 0, "ms"),
    C("sh_depth", "DUCK", 0.0f, 1.0f, 0.9f, PC_LIN, 1, ""),
    C("sh_shift", "SHIFT", -0.5f, 0.5f, 0.0f, PC_LIN, 1, ""),
    E("sh_ab", "SHAPE", 0.0f, 1, CH_AB),
    E("sh_quant", "AB QUANT", 0.0f, 0, CH_QUANT),
    C("sh_split", "SPLIT", 0.0f, 1000.0f, 0.0f, PC_LIN, 0, "Hz"),
    C("sh_hidepth", "HI DEPTH", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    E("fx_sync", "FX SYNC", 8.0f, 0, CH_SYNC),
    C("fx_time", "FX TIME", 10.0f, 1000.0f, 300.0f, PC_EXP, 0, "ms"),
    C("fx_fb", "FX FB", 0.0f, 0.95f, 0.45f, PC_LIN, 0, ""),
    C("fx_lp", "FX LP", 200.0f, 12000.0f, 1800.0f, PC_EXP, 0, "Hz"),
    C("fx_level", "FX LEVEL", 0.0f, 1.5f, 0.7f, PC_SQR, 0, ""),
    E("ac1_t", "ACC1 TO", 1.0f, 0, CH_ACT),
    C("ac1_a", "ACC1 AMT", -1.0f, 1.0f, 0.1f, PC_LIN, 0, ""),
    E("ac2_t", "ACC2 TO", 0.0f, 0, CH_ACT),
    C("ac2_a", "ACC2 AMT", -1.0f, 1.0f, 0.0f, PC_LIN, 0, ""),
    E("ac3_t", "ACC3 TO", 0.0f, 0, CH_ACT),
    C("ac3_a", "ACC3 AMT", -1.0f, 1.0f, 0.0f, PC_LIN, 0, ""),
    E("pi_throw_t", "THROW TO", 3.0f, 0, CH_PT),
    E("pi_band_t", "BAND TO", 1.0f, 0, CH_PT),
    E("pi_repeat_t", "REPT TO", 2.0f, 0, CH_PT),
    E("pi_repeat_div", "REPT DIV", 1.0f, 0, CH_DIV),
    E("pi_slice_q", "SLICE Q", 0.0f, 0, CH_Q16),
    E("pi_repeat_q", "REPT Q", 1.0f, 0, CH_Q16),
    E("pi_rel_q", "RELEASE", 0.0f, 0, CH_RELQ),
    C("pi_throw_amt", "THROW", 0.0f, 1.0f, 0.9f, PC_SQR, 0, ""),
    C("fill_send", "FILL SND", 0.0f, 1.0f, 0.0f, PC_SQR, 0, ""),
    E("fill_shape", "FILL SHP", 0.0f, 0, CH_FSHAPE),
    E("sn_q", "RECALL Q", 2.0f, 0, CH_NBB),
    E("pat_q", "PAT Q", 2.0f, 0, CH_NBB),
    C("macro_depth", "MACRO", 0.0f, 1.0f, 0.8f, PC_LIN, 0, ""),
    C("ms_flt", "FLTR", -1.0f, 1.0f, 0.0f, PC_LIN, 0, ""),
    C("ms_res", "RESO", 0.0f, 1.0f, 0.0f, PC_LIN, 0, ""),
    C("ms_low", "LOW", -12.0f, 12.0f, 0.0f, PC_LIN, 0, "dB"),
    C("ms_high", "HIGH", -12.0f, 12.0f, 0.0f, PC_LIN, 0, "dB"),
    C("ms_drive", "DRIVE", 0.0f, 1.0f, 0.0f, PC_LIN, 0, ""),
    C("ms_glue", "GLUE", 0.0f, 1.0f, 0.0f, PC_LIN, 0, ""),
    E("mute_q", "MUTE Q", 2.0f, 0, CH_NBB),
    C("r_res", "RESO", 0.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("r_ghost", "GHOST", 0.0f, 1.0f, 0.7f, PC_LIN, 1, ""),
    E("sh_lsync", "L SYNC", 0.0f, 0, CH_SYNC),
    C("life", "LIFE", 0.0f, 1.0f, 0.3f, PC_LIN, 0, ""),
    C("fx_hp", "FX HP", 20.0f, 1000.0f, 20.0f, PC_EXP, 0, "Hz"),
    C("morph", "MORPH", 0.0f, 1.0f, 0.0f, PC_LIN, 0, ""),
    C("r_width", "WIDTH", 0.0f, 1.0f, 0.35f, PC_LIN, 1, ""),
    E("r_hall", "CHARACTR", 2.0f, 0, CH_HALL),
    E("r_psync", "PRE SYNC", 0.0f, 0, CH_PSYNC),
    E("morph_to", "MORPH TO", 0.0f, 0, CH_MTO),
    C("ms_dmix", "D MIX", 0.0f, 1.0f, 1.0f, PC_LIN, 0, ""),
    C("fx_duck", "FX DUCK", 0.0f, 1.0f, 0.0f, PC_LIN, 0, ""),
    E("k_layer", "LAYER", 0.0f, 1, CH_LAYER),
    C("k_lyr_lvl", "LYR LVL", 0.0f, 1.0f, 0.5f, PC_SQR, 1, ""),
    I("k_lyr_tune", "LYR TUNE", -12.0f, 12.0f, 0.0f, 1, "st"),
    I("transpose", "TRANSP", -12.0f, 12.0f, 0.0f, 0, "st"),
    E("macro_rise", "RISER", 2.0f, 0, CH_RISE),
    E("pi_tape_len", "BRAKE", 1.0f, 0, CH_TAPE),
    B("chain", "CHAIN", 0.0f, 0),
    B("clk_in", "CLK IN", 0.0f, 0),
    B("clk_out", "CLK OUT", 1.0f, 0),
    E("r_mach", "R MACH", 0.0f, 0, CH_RMACH),
    C("r_ma", "R A", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("r_mb", "R B", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    I("r_tune", "R TUNE", -12.0f, 12.0f, 0.0f, 1, "st"),
    C("r_ro_wave", "WAVE", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("r_ro_sub", "SUB", 0.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("r_rs_detune", "DETUNE", 0.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    C("r_tp_flut", "FLUTTER", 0.0f, 1.0f, 0.5f, PC_LIN, 1, ""),
    C("r_sm_rev", "REVERSE", 0.0f, 1.0f, 0.0f, PC_LIN, 1, ""),
    E("ms_finish", "FINISH", 0.0f, 0, CH_FINISH),
};

/* the Rumble machines' names for R_MA, R_MB, R_TUNE ("-": the machine does not use it) */
const char *tb_rumble_mlabel(int mach, int which)
{
    static const char *const L[5][3] = {{"-", "-", "-"}, {"DUCK", "DECAY", "TUNE"}, {"DECAY", "CHORD", "TUNE"},
                                        {"WOW", "WEAR", "-"}, {"GRAIN", "SMEAR", "PITCH"}};
    if (mach < 0 || mach > 4 || which < 0 || which > 2)
        return "-";
    return L[mach][which];
}

float tb_dj_hz(float v)
{
    return v < 0.0f ? 18000.0f * tb_exp2f(v * 9.8f) : 20.0f * tb_exp2f(v * 9.8f);
}

const tb_param_desc_t *tb_param_desc(int id)
{
    if (id >= 0 && id < TP_COUNT)
        return &TRACK[id];
    if (id >= TB_G0 && id < G_END)
        return &GLOBAL[id - TB_G0];
    return 0;
}

static int str_eq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

int tb_param_by_name(const char *name)
{
    int i;
    for (i = 0; i < TP_COUNT; i++)
        if (str_eq(TRACK[i].name, name))
            return i;
    for (i = 0; i < TB_NGLOBAL; i++)
        if (str_eq(GLOBAL[i].name, name))
            return TB_G0 + i;
    return -1;
}

static float log2_approx(float x) /* log2 for x > 0, to about 1e-4 */
{
    union { float f; uint32_t u; } v;
    float m, e, y;
    v.f = x;
    e = (float)((int32_t)((v.u >> 23) & 0xFFu) - 127);
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;
    m = v.f; /* 1..2 */
    y = (m - 1.0f) / (m + 1.0f);
    {
        float y2 = y * y;
        return e + 2.8853901f * y * (1.0f + y2 * (0.33333333f + y2 * (0.2f + y2 * 0.14285714f)));
    }
}
static float map_from(float mn, float mx, uint8_t curve, float k)
{
    k = tb_clampf(k, 0.0f, 1.0f);
    if (curve == PC_SQR)
        return mn + (mx - mn) * k * k;
    if (curve == PC_EXP && mn > 0.0f) {
        /* log-spaced: mn * (mx/mn)^k */
        float oct = log2_approx(mx / mn);
        return mn * tb_exp2f(oct * k);
    }
    return mn + (mx - mn) * k;
}
static float map_to(float mn, float mx, uint8_t curve, float v)
{
    if (mx <= mn)
        return 0.0f;
    v = tb_clampf(v, mn, mx);
    if (curve == PC_SQR) { /* sqrt by Newton, no libm */
        float x = (v - mn) / (mx - mn), r = 0.5f + 0.5f * x;
        int i;
        if (x <= 0.0f)
            return 0.0f;
        for (i = 0; i < 6; i++)
            r = 0.5f * (r + x / r);
        return r;
    }
    if (curve == PC_EXP && mn > 0.0f)
        return log2_approx(v / mn) / log2_approx(mx / mn);
    return (v - mn) / (mx - mn);
}

float tb_param_from_knob(int id, float k)
{
    const tb_param_desc_t *d = tb_param_desc(id);
    float v;
    if (!d)
        return 0.0f;
    v = map_from(d->min, d->max, d->curve, k);
    if (d->kind != PK_CONT)
        v = (float)tb_floori(v + 0.5f);
    return v;
}
float tb_param_to_knob(int id, float v)
{
    const tb_param_desc_t *d = tb_param_desc(id);
    return d ? map_to(d->min, d->max, d->curve, v) : 0.0f;
}
float tb_param_clamp(int id, float v)
{
    const tb_param_desc_t *d = tb_param_desc(id);
    if (!d)
        return 0.0f;
    if (!(v == v)) /* NaN */
        v = d->def;
    v = tb_clampf(v, d->min, d->max);
    if (d->kind != PK_CONT)
        v = (float)tb_floori(v + 0.5f);
    return v;
}

/* ------------------------------------------------------------------ text --- */
static char *put_s(char *b, const char *s)
{
    while (*s)
        *b++ = *s++;
    *b = 0;
    return b;
}
static char *put_i(char *b, int32_t v)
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
    return b;
}
static char *put_f(char *b, float v, int dec) /* fixed decimals 0..2 */
{
    int32_t scale = dec == 2 ? 100 : (dec == 1 ? 10 : 1), w;
    float r = v < 0.0f ? -v : v;
    w = (int32_t)(r * (float)scale + 0.5f);
    if (v < 0.0f && w)
        *b++ = '-';
    b = put_i(b, w / scale);
    if (dec) {
        int32_t f = w % scale;
        *b++ = '.';
        if (dec == 2 && f < 10)
            *b++ = '0';
        b = put_i(b, f);
    }
    return b;
}
static void value_text(float v, float mn, float mx, const char *unit, char *buf)
{
    char *b = buf;
    float span = mx - mn;
    if (unit[0] == 0) { /* amounts: 0..100 */
        if (mn >= 0.0f && mx <= 1.5f)
            b = put_i(b, (int32_t)(v * 100.0f + (v >= 0.0f ? 0.5f : -0.5f)));
        else if (mn < 0.0f && mx <= 1.0f)
            b = put_i(b, (int32_t)(v * 100.0f + (v >= 0.0f ? 0.5f : -0.5f)));
        else
            b = put_f(b, v, span < 20.0f ? 2 : 1);
        return;
    }
    if (unit[0] == 'H' && v >= 1000.0f) {
        b = put_f(b, v * 0.001f, v < 10000.0f ? 2 : 1);
        put_s(b, " kHz");
        return;
    }
    if (unit[0] == 'm' && unit[1] == 's' && v >= 1000.0f) {
        b = put_f(b, v * 0.001f, 2);
        put_s(b, " s");
        return;
    }
    b = put_f(b, v, (unit[0] == 'd' || unit[0] == 's' || (v < 10.0f && unit[0] != '%' && unit[0] != 'B')) ? 1 : 0);
    *b++ = ' ';
    put_s(b, unit);
}

void tb_param_text(int id, float v, char *buf, int machine)
{
    const tb_param_desc_t *d = tb_param_desc(id);
    buf[0] = 0;
    if (!d)
        return;
    if (id >= TP_M0 && id <= TP_M7) {
        const tb_machine_desc_t *m = tb_machine_desc(machine);
        const tb_mparam_t *p = &m->p[id - TP_M0];
        static const char *const VOI[5] = {"FIFTH", "SUS2", "MIN-ROOT", "SUS4", "M9-ROOT"};
        int k = tb_floori(v + 0.5f);
        if (machine == M_CHORD && id == TP_M1) { /* the voicings by name */
            put_s(buf, VOI[k < 0 ? 0 : (k > 4 ? 4 : k)]);
            return;
        }
        if (machine == M_SCRAPE && id == TP_M2) {
            put_s(buf, v > 0.5f ? "UP" : "DOWN");
            return;
        }
        if (machine == M_BURST && id == TP_M0) {
            put_i(buf, k);
            return;
        }
        if (p->label[0] == '-') {
            put_s(buf, "-");
            return;
        }
        value_text(v, p->min, p->max, p->unit, buf);
        return;
    }
    if (id == TP_LFO_DEST) { /* a machine parameter by its machine's name */
        int k = tb_floori(v + 0.5f);
        if (k >= 3 && k <= 10 && machine > M_NONE && machine < M_COUNT) {
            put_s(buf, tb_machine_desc(machine)->p[k - 3].label);
            return;
        }
    }
    if (id == TP_FLT || id == MS_FLT) { /* the DJ filter: OFF, LP or HP and its cutoff */
        if (v > -TB_DJ_DEAD && v < TB_DJ_DEAD) {
            put_s(buf, "OFF");
            return;
        }
        put_s(buf, v < 0.0f ? "LP " : "HP ");
        value_text(tb_dj_hz(v), 20.0f, 20000.0f, "Hz", buf + 3);
        return;
    }
    if (d->kind == PK_ENUM || d->kind == PK_BOOL) {
        int i = tb_floori(v + 0.5f);
        if (i < 0)
            i = 0;
        if (i >= d->nchoices)
            i = d->nchoices - 1;
        put_s(buf, d->choices[i]);
        return;
    }
    if (id == SH_SPLIT && v < 1.0f) {
        put_s(buf, "OFF");
        return;
    }
    if (id == R_POSTLP && v >= 19999.0f) {
        put_s(buf, "OFF");
        return;
    }
    value_text(v, d->min, d->max, d->unit, buf);
}

/* --------------------------------------------------------------- machines --- */
#define MP(lb, mn, mx, df, cv, un) {lb, mn, mx, df, cv, un}
#define NOP MP("-", 0.0f, 1.0f, 0.0f, PC_LIN, "")
#define TUNE MP("TUNE", -24.0f, 24.0f, 0.0f, PC_LIN, "st")
#define GLIDE MP("GLIDE", 5.0f, 400.0f, 60.0f, PC_EXP, "ms")
#define KICK_COMMON(pdef, punch, dec, drv) \
    MP("PITCH", 30.0f, 90.0f, pdef, PC_EXP, "Hz"), MP("PUNCH", 0.0f, 1.0f, punch, PC_LIN, ""), \
    MP("DECAY", 60.0f, 2500.0f, dec, PC_EXP, "ms"), MP("DRIVE", 0.0f, 1.0f, drv, PC_LIN, "")

static const tb_machine_desc_t MACH[M_COUNT] = {
    {"none", "---", MK_NONE, {MP("-", 0, 1, 0, 0, ""), MP("-", 0, 1, 0, 0, ""), MP("-", 0, 1, 0, 0, ""), MP("-", 0, 1, 0, 0, ""),
                              MP("-", 0, 1, 0, 0, ""), MP("-", 0, 1, 0, 0, ""), MP("-", 0, 1, 0, 0, ""), MP("-", 0, 1, 0, 0, "")}},
    {"k909", "909 PUNCH", MK_KICK, {KICK_COMMON(48.0f, 0.6f, 420.0f, 0.2f),
        MP("CLICK", 0.0f, 1.0f, 0.5f, PC_LIN, ""), MP("SWEEP", 0.0f, 5.0f, 2.6f, PC_LIN, "oct"),
        MP("SWP T", 2.0f, 60.0f, 11.0f, PC_EXP, "ms"), MP("CLK TONE", 0.0f, 1.0f, 0.5f, PC_LIN, "")}},
    {"kware", "WAREHOUSE", MK_KICK, {KICK_COMMON(45.0f, 0.5f, 900.0f, 0.25f),
        MP("SWEEP", 20.0f, 400.0f, 120.0f, PC_EXP, "ms"), MP("DEPTH", 0.0f, 5.0f, 3.0f, PC_LIN, "oct"),
        MP("GLIDE", 0.0f, 12.0f, 4.0f, PC_LIN, "st"), MP("CLICK", 0.0f, 1.0f, 0.2f, PC_LIN, "")}},
    {"khammer", "IND HAMMER", MK_KICK, {KICK_COMMON(50.0f, 0.7f, 350.0f, 0.35f),
        MP("METAL", 0.0f, 1.0f, 0.5f, PC_LIN, ""), MP("RATIO", 1.0f, 8.0f, 3.41f, PC_LIN, ""),
        MP("HIT", 2.0f, 60.0f, 14.0f, PC_EXP, "ms"), MP("CLICK", 0.0f, 1.0f, 0.3f, PC_LIN, "")}},
    {"ktail", "HARD TAIL", MK_KICK, {KICK_COMMON(44.0f, 0.6f, 1400.0f, 0.2f),
        MP("TAIL DRV", 0.0f, 1.0f, 0.5f, PC_LIN, ""), MP("ATTACK", 0.0f, 1.0f, 0.6f, PC_LIN, ""),
        MP("SWEEP", 0.0f, 4.0f, 1.5f, PC_LIN, "oct"), MP("TONE", 0.0f, 1.0f, 0.6f, PC_LIN, "")}},
    /* percussion */
    {"rim", "RIM", MK_PERC, {MP("TUNE", 300.0f, 2500.0f, 1100.0f, PC_EXP, "Hz"), MP("SPREAD", 0.0f, 1.0f, 0.45f, PC_LIN, ""),
        MP("DAMP", 5.0f, 300.0f, 45.0f, PC_EXP, "ms"), MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, ""),
        MP("CLICK", 0.0f, 1.0f, 0.5f, PC_LIN, ""), MP("TONE", 100.0f, 2000.0f, 400.0f, PC_EXP, "Hz"), NOP, NOP}},
    {"scrape", "SCRAPE", MK_PERC, {MP("FREQ", 300.0f, 9000.0f, 2200.0f, PC_EXP, "Hz"), MP("SWEEP", 0.0f, 4.0f, 1.5f, PC_LIN, "oct"),
        MP("DIRECT", 0.0f, 1.0f, 0.0f, PC_LIN, ""), MP("HIT", 0.0f, 1.0f, 0.6f, PC_LIN, ""),
        MP("FRICTION", 10.0f, 800.0f, 140.0f, PC_EXP, "ms"), MP("Q", 0.5f, 10.0f, 3.0f, PC_EXP, ""),
        MP("DRIVE", 0.0f, 1.0f, 0.1f, PC_LIN, ""), MP("RATE", 10.0f, 600.0f, 120.0f, PC_EXP, "ms")}},
    {"skin", "SKIN", MK_PERC, {MP("PITCH", 40.0f, 500.0f, 110.0f, PC_EXP, "Hz"), MP("TENSION", 0.0f, 1.0f, 0.5f, PC_LIN, ""),
        MP("STRIKE", 0.0f, 1.0f, 0.5f, PC_LIN, ""), MP("DECAY", 30.0f, 2000.0f, 380.0f, PC_EXP, "ms"),
        MP("NOISE", 0.0f, 1.0f, 0.3f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.15f, PC_LIN, ""),
        MP("BEND", 0.0f, 1.0f, 0.3f, PC_LIN, ""), NOP}},
    {"wire", "WIRE", MK_PERC, {MP("LENGTH", 50.0f, 2000.0f, 220.0f, PC_EXP, "Hz"), MP("DAMP", 0.0f, 1.0f, 0.5f, PC_LIN, ""),
        MP("BURST", 1.0f, 30.0f, 6.0f, PC_EXP, "ms"), MP("TONE", 0.0f, 1.0f, 0.5f, PC_LIN, ""),
        MP("DRIVE", 0.0f, 1.0f, 0.1f, PC_LIN, ""), MP("DECAY", 50.0f, 4000.0f, 800.0f, PC_EXP, "ms"), NOP, NOP}},
    {"burst", "BURST", MK_PERC, {MP("COUNT", 2.0f, 4.0f, 3.0f, PC_LIN, ""), MP("SPACING", 2.0f, 60.0f, 11.0f, PC_EXP, "ms"),
        MP("FREQ", 300.0f, 9000.0f, 1150.0f, PC_EXP, "Hz"), MP("Q", 0.5f, 8.0f, 1.9f, PC_EXP, ""),
        MP("ENV", 0.0f, 4.0f, 2.0f, PC_LIN, "oct"), MP("DECAY", 2.0f, 80.0f, 12.0f, PC_EXP, "ms"),
        MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, ""), MP("TAIL", 10.0f, 500.0f, 60.0f, PC_EXP, "ms")}},
    {"hats", "NOISE HATS", MK_PERC, {MP("COLOR", 0.0f, 1.0f, 0.5f, PC_LIN, ""), MP("TONE", 2000.0f, 14000.0f, 7000.0f, PC_EXP, "Hz"),
        MP("CLOSED", 10.0f, 250.0f, 45.0f, PC_EXP, "ms"), MP("OPEN", 80.0f, 2000.0f, 420.0f, PC_EXP, "ms"),
        MP("DRIVE", 0.0f, 1.0f, 0.1f, PC_LIN, ""), MP("RING", 0.0f, 1.0f, 0.3f, PC_LIN, ""), NOP, NOP}},
    /* a ride after the 808's cymbal: six square oscillators (205.3 .. 800 Hz, PITCH scales them, SPREAD pulls them
     * apart) through two bands with their own decays (the low wash long, the high sizzle shorter), a bell from three
     * bar modes (1, 2.76, 5.40) and the stick's tick; LO-FI is the 909's 6-bit ROM (rate and bits down) */
    {"ride", "RIDE", MK_PERC, {MP("PITCH", 200.0f, 800.0f, 400.0f, PC_EXP, "Hz"), MP("BELL", 0.0f, 1.0f, 0.35f, PC_LIN, ""),
        MP("DECAY", 150.0f, 4000.0f, 1100.0f, PC_EXP, "ms"), MP("TONE", 2000.0f, 12000.0f, 6000.0f, PC_EXP, "Hz"),
        MP("SPREAD", 0.0f, 1.0f, 0.2f, PC_LIN, ""), MP("STICK", 0.0f, 1.0f, 0.5f, PC_LIN, ""),
        MP("LO-FI", 0.0f, 1.0f, 0.0f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.15f, PC_LIN, "")}},
    /* the 909 way: two shaped sines (about 180 / 330 Hz) with their own decays, noise split into a snappy high and a
     * body low path; for techno pitched down, cut, driven */
    {"snare", "SNARE", MK_PERC, {MP("TUNE", 100.0f, 400.0f, 180.0f, PC_EXP, "Hz"), MP("SPREAD", 1.2f, 2.6f, 1.83f, PC_LIN, ""),
        MP("BODY", 30.0f, 600.0f, 130.0f, PC_EXP, "ms"), MP("SNAPPY", 0.0f, 1.0f, 0.6f, PC_LIN, ""),
        MP("SNAP DEC", 30.0f, 800.0f, 170.0f, PC_EXP, "ms"), MP("TONE", 0.0f, 1.0f, 0.5f, PC_LIN, ""),
        MP("BEND", 0.0f, 2.0f, 0.4f, PC_LIN, "oct"), MP("DRIVE", 0.0f, 1.0f, 0.25f, PC_LIN, "")}},
    /* an industrial FM strike: a carrier, a modulator with a short HIT envelope, a second one far up (RING) on it */
    {"metal", "METAL", MK_PERC, {MP("PITCH", 60.0f, 2000.0f, 220.0f, PC_EXP, "Hz"), MP("RATIO", 1.0f, 12.0f, 3.73f, PC_LIN, ""),
        MP("INDEX", 0.0f, 12.0f, 5.0f, PC_LIN, ""), MP("HIT", 2.0f, 200.0f, 25.0f, PC_EXP, "ms"),
        MP("DECAY", 30.0f, 3000.0f, 450.0f, PC_EXP, "ms"), MP("RING", 0.0f, 1.0f, 0.35f, PC_LIN, ""),
        MP("TONE", 30.0f, 1500.0f, 120.0f, PC_EXP, "Hz"), MP("DRIVE", 0.0f, 1.0f, 0.3f, PC_LIN, "")}},
    /* bass and synth: M0 TUNE (semitones on the step's note), M7 mostly GLIDE (slide time) */
    {"impulse", "IMPULSE BS", MK_BASS, {TUNE, MP("DECAY", 30.0f, 2000.0f, 260.0f, PC_EXP, "ms"),
        MP("BALANCE", 0.0f, 1.0f, 0.35f, PC_LIN, ""), MP("RATIO", 1.5f, 6.0f, 3.1f, PC_LIN, ""),
        MP("HOLLOW", 3.0f, 200.0f, 25.0f, PC_EXP, "ms"), MP("DRIVE", 0.0f, 1.0f, 0.3f, PC_LIN, ""),
        MP("FILTER", 60.0f, 3000.0f, 1200.0f, PC_EXP, "Hz"), GLIDE}},
    {"respair", "RES PAIR", MK_BASS, {TUNE, MP("DAMP", 30.0f, 2000.0f, 300.0f, PC_EXP, "ms"),
        MP("BEND", -1.0f, 1.0f, 0.4f, PC_LIN, "oct"), MP("RATIO", 1.0f, 3.0f, 1.5f, PC_LIN, ""),
        MP("MOVE", 5.0f, 800.0f, 90.0f, PC_EXP, "ms"), MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, ""),
        MP("FILTER", 80.0f, 4000.0f, 900.0f, PC_EXP, "Hz"), GLIDE}},
    {"filtvoice", "FILT VOICE", MK_SYNTH, {TUNE, MP("FILTER", 100.0f, 6000.0f, 600.0f, PC_EXP, "Hz"),
        MP("SPREAD", 1.0f, 4.0f, 2.0f, PC_LIN, ""), MP("Q", 1.0f, 30.0f, 10.0f, PC_EXP, ""),
        MP("ENV DEC", 20.0f, 1500.0f, 180.0f, PC_EXP, "ms"), MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, ""),
        MP("LEAK", 0.0f, 0.3f, 0.0f, PC_LIN, ""), GLIDE}},
    {"fbstab", "FB STAB", MK_SYNTH, {TUNE, MP("COUPLING", 0.0f, 1.0f, 0.4f, PC_LIN, ""),
        MP("INTERVAL", 0.0f, 12.0f, 7.0f, PC_LIN, "st"), MP("DECAY", 0.0f, 1.0f, 0.6f, PC_LIN, ""),
        MP("TONE", 0.0f, 1.0f, 0.5f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, ""),
        MP("EXCITE", 0.5f, 20.0f, 3.0f, PC_EXP, "ms"), GLIDE}},
    {"pulse", "PULSE BASS", MK_BASS, {TUNE, MP("WIDTH", 0.05f, 0.95f, 0.35f, PC_LIN, ""),
        MP("CUTOFF", 60.0f, 8000.0f, 400.0f, PC_EXP, "Hz"), MP("ENV", 0.0f, 5.0f, 2.5f, PC_LIN, "oct"),
        MP("DECAY", 20.0f, 2000.0f, 220.0f, PC_EXP, "ms"), MP("RESO", 0.0f, 1.0f, 0.3f, PC_LIN, ""),
        MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, ""), GLIDE}},
    {"fmbass", "FM BASS", MK_BASS, {TUNE, MP("RATIO", 0.5f, 8.0f, 1.0f, PC_LIN, ""),
        MP("INDEX", 0.0f, 10.0f, 3.0f, PC_LIN, ""), MP("BITE", 3.0f, 400.0f, 40.0f, PC_EXP, "ms"),
        MP("DECAY", 30.0f, 2000.0f, 300.0f, PC_EXP, "ms"), MP("FEEDBK", 0.0f, 0.48f, 0.1f, PC_LIN, ""),
        MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, ""), GLIDE}},
    {"resbass", "RES BASS", MK_BASS, {TUNE, MP("DAMP", 20.0f, 3000.0f, 400.0f, PC_EXP, "ms"),
        MP("TONE", 100.0f, 8000.0f, 1200.0f, PC_EXP, "Hz"), MP("NOISE", 0.0f, 1.0f, 0.15f, PC_LIN, ""),
        MP("DRIVE", 0.0f, 1.0f, 0.3f, PC_LIN, ""), MP("SUB", 0.0f, 1.0f, 0.3f, PC_LIN, ""),
        MP("PUNCH", 0.0f, 1.0f, 0.5f, PC_LIN, ""), GLIDE}},
    {"chord", "CHORD STAB", MK_SYNTH, {TUNE, MP("VOICING", 0.0f, 4.0f, 0.0f, PC_LIN, ""),
        MP("CUTOFF", 100.0f, 10000.0f, 1400.0f, PC_EXP, "Hz"), MP("ENV", 0.0f, 4.0f, 1.5f, PC_LIN, "oct"),
        MP("DECAY", 30.0f, 2000.0f, 260.0f, PC_EXP, "ms"), MP("DETUNE", 0.0f, 30.0f, 8.0f, PC_LIN, "ct"),
        MP("RESO", 0.0f, 1.0f, 0.3f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.1f, PC_LIN, "")}},
    {"fmhook", "FM HOOK", MK_SYNTH, {TUNE, MP("RATIO", 0.5f, 12.0f, 3.5f, PC_LIN, ""),
        MP("DETUNE", 0.0f, 0.1f, 0.005f, PC_LIN, ""), MP("INDEX", 0.0f, 10.0f, 4.0f, PC_LIN, ""),
        MP("IDX DEC", 5.0f, 2000.0f, 200.0f, PC_EXP, "ms"), MP("DECAY", 30.0f, 4000.0f, 600.0f, PC_EXP, "ms"),
        MP("FEEDBK", 0.0f, 0.48f, 0.1f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.1f, PC_LIN, "")}},
    {"sync", "SYNC LEAD", MK_SYNTH, {TUNE, MP("SWEEP", 0.0f, 4.0f, 2.0f, PC_LIN, "oct"),
        MP("SWP DEC", 5.0f, 1500.0f, 160.0f, PC_EXP, "ms"), MP("RATIO", 1.0f, 4.0f, 1.5f, PC_LIN, ""),
        MP("DECAY", 30.0f, 3000.0f, 400.0f, PC_EXP, "ms"), MP("CUTOFF", 200.0f, 12000.0f, 4000.0f, PC_EXP, "Hz"),
        MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, ""), GLIDE}},
    {"drone", "RES DRONE", MK_SYNTH, {TUNE, MP("SPREAD", 0.0f, 12.0f, 7.0f, PC_LIN, "st"),
        MP("DRIFT", 0.01f, 2.0f, 0.15f, PC_EXP, "Hz"), MP("Q", 5.0f, 80.0f, 30.0f, PC_EXP, ""),
        MP("ATTACK", 5.0f, 3000.0f, 400.0f, PC_EXP, "ms"), MP("RELEASE", 20.0f, 5000.0f, 1200.0f, PC_EXP, "ms"),
        MP("BODY", 200.0f, 8000.0f, 2000.0f, PC_EXP, "Hz"), GLIDE}},
    /* a struck bar or plate: four modes (MATERIAL from a tuned wooden bar's 1 : 4 : 10 : 17 to a metal's 1 : 2.3 :
     * 4.3 : 6.6, the wood's upper modes dying fast), excited by a mallet (STRIKE: soft and dark to hard and bright)
     * at a POSITION along the bar that weights the modes */
    {"modal", "MODAL", MK_PERC, {MP("PITCH", 60.0f, 2000.0f, 330.0f, PC_EXP, "Hz"), MP("MATERIAL", 0.0f, 1.0f, 0.3f, PC_LIN, ""),
        MP("DECAY", 30.0f, 4000.0f, 700.0f, PC_EXP, "ms"), MP("STRIKE", 0.0f, 1.0f, 0.5f, PC_LIN, ""),
        MP("POSITION", 0.0f, 1.0f, 0.3f, PC_LIN, ""), MP("SPREAD", 0.0f, 1.0f, 0.0f, PC_LIN, ""),
        MP("NOISE", 0.0f, 1.0f, 0.1f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.1f, PC_LIN, "")}},
    /* the 808's cowbell: two square waves (540 and 800 Hz at the default) through a band-pass, a short hit on a
     * longer ring */
    {"cowbell", "COWBELL", MK_PERC, {MP("PITCH", 300.0f, 1200.0f, 540.0f, PC_EXP, "Hz"), MP("RATIO", 1.2f, 2.0f, 1.48f, PC_LIN, ""),
        MP("DECAY", 20.0f, 1500.0f, 300.0f, PC_EXP, "ms"), MP("TONE", 800.0f, 6000.0f, 2600.0f, PC_EXP, "Hz"),
        MP("HIT", 0.0f, 1.0f, 0.6f, PC_LIN, ""), MP("Q", 0.5f, 8.0f, 1.5f, PC_EXP, ""),
        MP("LO-FI", 0.0f, 1.0f, 0.0f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, "")}},
    /* 0.6 kicks. BOOM: a long sine kettle with a soft pitch fall, its tail tuned (a bass kick) */
    {"kboom", "BOOM", MK_KICK, {KICK_COMMON(41.0f, 0.3f, 1300.0f, 0.15f),
        MP("SWEEP", 0.0f, 3.0f, 1.2f, PC_LIN, "oct"), MP("SWP T", 5.0f, 200.0f, 45.0f, PC_EXP, "ms"),
        MP("HOLD", 0.0f, 1.0f, 0.4f, PC_LIN, ""), MP("CLICK", 0.0f, 1.0f, 0.15f, PC_LIN, "")}},
    /* DISTORTED: a sine through a hard clip, the tail tonal (a filtered square on the pitch) */
    {"kdist", "DISTORTED", MK_KICK, {KICK_COMMON(46.0f, 0.7f, 700.0f, 0.0f),
        MP("DIST", 0.0f, 1.0f, 0.7f, PC_LIN, ""), MP("SWEEP", 0.0f, 5.0f, 3.0f, PC_LIN, "oct"),
        MP("SWP T", 2.0f, 80.0f, 16.0f, PC_EXP, "ms"), MP("TONE", 0.0f, 1.0f, 0.45f, PC_LIN, "")}},
    /* FM KICK: the body phase-modulated by a second sine, the index falling fast (wood to metal) */
    {"kfm", "FM KICK", MK_KICK, {KICK_COMMON(50.0f, 0.5f, 450.0f, 0.15f),
        MP("INDEX", 0.0f, 8.0f, 3.0f, PC_LIN, ""), MP("RATIO", 0.5f, 4.0f, 1.5f, PC_LIN, ""),
        MP("IDX DEC", 2.0f, 200.0f, 22.0f, PC_EXP, "ms"), MP("SWEEP", 0.0f, 4.0f, 2.0f, PC_LIN, "oct")}},
    /* LOFI: the 909 body coarsened: fewer bits, a lower rate */
    {"klofi", "LOFI", MK_KICK, {KICK_COMMON(49.0f, 0.6f, 380.0f, 0.2f),
        MP("BITS", 0.0f, 1.0f, 0.5f, PC_LIN, ""), MP("RATE", 0.0f, 1.0f, 0.4f, PC_LIN, ""),
        MP("SWEEP", 0.0f, 5.0f, 2.5f, PC_LIN, "oct"), MP("CLICK", 0.0f, 1.0f, 0.4f, PC_LIN, "")}},
    /* ANALOG DRIFT: a kettle that is never the same twice: pitch, sweep and decay drift per hit, warm saturation */
    {"kdrift", "ANLG DRIFT", MK_KICK, {KICK_COMMON(48.0f, 0.55f, 500.0f, 0.15f),
        MP("DRIFT", 0.0f, 1.0f, 0.4f, PC_LIN, ""), MP("SWEEP", 0.0f, 5.0f, 2.2f, PC_LIN, "oct"),
        MP("SWP T", 2.0f, 60.0f, 13.0f, PC_EXP, "ms"), MP("WARMTH", 0.0f, 1.0f, 0.4f, PC_LIN, "")}},
    /* CLAP: a few noise bursts through a band-pass, then the tail */
    {"clap", "CLAP", MK_PERC, {MP("TONE", 500.0f, 5000.0f, 1250.0f, PC_EXP, "Hz"), MP("Q", 0.5f, 6.0f, 1.3f, PC_EXP, ""),
        MP("SPACING", 3.0f, 30.0f, 9.0f, PC_EXP, "ms"), MP("COUNT", 1.0f, 5.0f, 4.0f, PC_LIN, ""),
        MP("DECAY", 30.0f, 1500.0f, 230.0f, PC_EXP, "ms"), MP("HIT", 0.0f, 1.0f, 0.7f, PC_LIN, ""),
        MP("SNAP", 0.0f, 1.0f, 0.4f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, "")}},
    /* TOM: a tuned sine with a pitch fall and a stick's noise */
    {"tom", "TOM", MK_PERC, {MP("PITCH", 40.0f, 500.0f, 120.0f, PC_EXP, "Hz"), MP("BEND", 0.0f, 2.0f, 0.7f, PC_LIN, "oct"),
        MP("BEND T", 5.0f, 300.0f, 55.0f, PC_EXP, "ms"), MP("DECAY", 30.0f, 2000.0f, 420.0f, PC_EXP, "ms"),
        MP("NOISE", 0.0f, 1.0f, 0.15f, PC_LIN, ""), MP("TONE", 500.0f, 8000.0f, 2500.0f, PC_EXP, "Hz"),
        MP("STICK", 0.0f, 1.0f, 0.3f, PC_LIN, ""), MP("DRIVE", 0.0f, 1.0f, 0.15f, PC_LIN, "")}},
    /* REESE: two detuned saws drifting against each other (MOTION: how fast), a sub, 24 dB low-pass */
    {"reese", "REESE", MK_BASS, {TUNE, MP("DETUNE", 0.0f, 50.0f, 16.0f, PC_LIN, "ct"),
        MP("FILTER", 60.0f, 6000.0f, 650.0f, PC_EXP, "Hz"), MP("MOTION", 0.02f, 4.0f, 0.3f, PC_EXP, "Hz"),
        MP("RESO", 0.0f, 1.0f, 0.2f, PC_LIN, ""), MP("DECAY", 50.0f, 4000.0f, 1500.0f, PC_EXP, "ms"),
        MP("DRIVE", 0.0f, 1.0f, 0.35f, PC_LIN, ""), GLIDE}},
    /* SUB BOOM: a sine with a pitch fall and a long decay (the tonal bass under a short kick) */
    {"subboom", "SUB BOOM", MK_BASS, {TUNE, MP("DECAY", 50.0f, 4000.0f, 900.0f, PC_EXP, "ms"),
        MP("P ENV", 0.0f, 24.0f, 12.0f, PC_LIN, "st"), MP("P TIME", 5.0f, 300.0f, 40.0f, PC_EXP, "ms"),
        MP("DRIVE", 0.0f, 1.0f, 0.25f, PC_LIN, ""), MP("HARMON", 0.0f, 1.0f, 0.2f, PC_LIN, ""),
        MP("CLICK", 0.0f, 1.0f, 0.2f, PC_LIN, ""), GLIDE}},
    /* ACID: a saw or square into a resonant four-pole ladder (twice oversampled), accent and slide from the steps */
    {"acid", "ACID", MK_BASS, {TUNE, MP("CUTOFF", 60.0f, 6000.0f, 350.0f, PC_EXP, "Hz"),
        MP("RESO", 0.0f, 1.0f, 0.6f, PC_LIN, ""), MP("ENV MOD", 0.0f, 5.0f, 2.8f, PC_LIN, "oct"),
        MP("DECAY", 20.0f, 2000.0f, 200.0f, PC_EXP, "ms"), MP("WAVE", 0.0f, 1.0f, 0.0f, PC_LIN, ""),
        MP("DRIVE", 0.0f, 1.0f, 0.3f, PC_LIN, ""), GLIDE}},
    /* HOOVER: pulse-width-modulated pulses, detuned and an octave down, with a pitch bend into the note */
    {"hoover", "HOOVER", MK_SYNTH, {TUNE, MP("WIDTH", 0.0f, 1.0f, 0.6f, PC_LIN, ""),
        MP("BEND", 0.0f, 12.0f, 5.0f, PC_LIN, "st"), MP("BEND T", 10.0f, 800.0f, 120.0f, PC_EXP, "ms"),
        MP("CHORUS", 0.0f, 1.0f, 0.6f, PC_LIN, ""), MP("FILTER", 200.0f, 12000.0f, 3500.0f, PC_EXP, "Hz"),
        MP("DECAY", 50.0f, 4000.0f, 900.0f, PC_EXP, "ms"), MP("DRIVE", 0.0f, 1.0f, 0.2f, PC_LIN, "")}},
    /* 303: a saw into a resonant ladder, the six knobs of the original (TUNE CUTOFF RESO ENV MOD DECAY ACCENT), its
     * slide fixed at 60 ms; then a distortion pedal and a send into the FX delay */
    {"tb303", "303", MK_BASS, {TUNE, MP("CUTOFF", 60.0f, 5000.0f, 420.0f, PC_EXP, "Hz"),
        MP("RESO", 0.0f, 1.0f, 0.7f, PC_LIN, ""), MP("ENV MOD", 0.0f, 1.0f, 0.5f, PC_LIN, ""),
        MP("DECAY", 200.0f, 2500.0f, 600.0f, PC_EXP, "ms"), MP("ACCENT", 0.0f, 1.0f, 0.6f, PC_LIN, ""),
        MP("DIST", 0.0f, 1.0f, 0.25f, PC_LIN, ""), MP("DELAY", 0.0f, 1.0f, 0.2f, PC_SQR, "")}},
};

const tb_machine_desc_t *tb_machine_desc(int m)
{
    if (m < 0 || m >= M_COUNT)
        m = 0;
    return &MACH[m];
}
int tb_machine_by_name(const char *name)
{
    int i;
    for (i = 0; i < M_COUNT; i++)
        if (str_eq(MACH[i].name, name))
            return i;
    if (str_eq(name, "texture")) /* the machine RIDE replaced (projects from before 2026-11-27) */
        return M_RIDE;
    return -1;
}
void tb_tparam_range(int machine, int tp, float *mn, float *mx, float *df, uint8_t *curve)
{
    if (tp >= TP_M0 && tp <= TP_M7) {
        const tb_mparam_t *p = &tb_machine_desc(machine)->p[tp - TP_M0];
        *mn = p->min;
        *mx = p->max;
        *df = p->def;
        *curve = p->curve;
        return;
    }
    {
        const tb_param_desc_t *d = tb_param_desc(tp);
        *mn = d ? d->min : 0.0f;
        *mx = d ? d->max : 1.0f;
        *df = d ? d->def : 0.0f;
        *curve = d ? d->curve : 0;
    }
}

float tb_tparam_from_knob(int machine, int tp, float k)
{
    float mn, mx, df;
    uint8_t cv;
    if (tp < TP_M0 || tp > TP_M7)
        return tb_param_from_knob(tp, k);
    tb_tparam_range(machine, tp, &mn, &mx, &df, &cv);
    return map_from(mn, mx, cv, k);
}
float tb_tparam_to_knob(int machine, int tp, float v)
{
    float mn, mx, df;
    uint8_t cv;
    if (tp < TP_M0 || tp > TP_M7)
        return tb_param_to_knob(tp, v);
    tb_tparam_range(machine, tp, &mn, &mx, &df, &cv);
    return map_to(mn, mx, cv, v);
}
float tb_tparam_clamp(int machine, int tp, float v)
{
    float mn, mx, df;
    uint8_t cv;
    if (tp < TP_M0 || tp > TP_M7)
        return tb_param_clamp(tp, v);
    tb_tparam_range(machine, tp, &mn, &mx, &df, &cv);
    if (!(v == v))
        v = df;
    return tb_clampf(v, mn, mx);
}
