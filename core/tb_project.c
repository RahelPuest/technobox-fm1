/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The project file: plain text, versioned, the same on the FM-1, in the browser and in the tests.
 *
 *   TECHNOBOX-PROJECT 1
 *   g tempo 132                       a global parameter (enums by name or index)
 *   curve 0 3 0:0:H 0.04:0:H 0.6:1:S  a shaper curve (0 = A, 1 = B): count, then time:level:segment (L, S, H)
 *   pat 0                             the pattern the following trk / tp / st lines belong to
 *   cur 0                             the pattern that plays
 *   mute 2 1
 *   trk 0 k909 16 0 [r] [x2]          track, machine, length, reset after N bars (0 = free); r: a pattern switch
 *                                     restarts the track (else its phase runs on); x2, x3/2, x3/4, x1/2, x1/4: its
 *                                     speed against the song's sixteenths
 *   tp 0 m0 48                        a track parameter
 *   st 0 4 t a n=36 g=50 u=-10 r=2 c=e4.4 L=send:0.8 L=sh_ab:1
 *                                     a step: t trig, a accent, s slide, lt lock trig (no sound, the locks act), n note, g gate %, u micro %, r ratchets,
 *                                     c condition (f fill, nf not fill, eN.K the K-th of every N, pNN a chance in %,
 *                                     pre / npre: the track's last condition held / did not), v the ratchets' ramp
 *                                     (up, dn: velocity; pu, pd: a semitone a hit), L lock id:value
 *   chain 0:4 3:8                     the pattern chain: pattern:bars per link (up to 8)
 *   mot 3 flt 80ff..                  a motion lane: track (g: a global), parameter, 64 knob positions in hex (ff none)
 *   scene 0                           a scene (0..3), after the patterns: it starts as the project's globals and
 *                                     the playing pattern's tracks, the lines after it are where it differs:
 *   sm 3 rim                          a track's machine (its own parameters then start at that machine's defaults)
 *   sg r_lp 220                       a global
 *   sp 3 level 0.6                    a track parameter
 *   end
 *
 * Parsing reads the file twice: once only to check it (a file with an error leaves the project as it was and the
 * parser returns the line number), then into the project. Numbers are read without libc (no double on the FM-1).
 * A pattern without a "pat" section is the default pattern; the writer leaves those out. */
#include "tb_engine.h"

static const char *const SPEED_TOK[SPD_N] = {"x1", "x2", "x3/2", "x3/4", "x1/2", "x1/4"};

/* the parse: the project it writes (0 on the checking pass), the machines as they stand (the checking pass has no
 * project to read them from), the locks counted */
typedef struct {
    tb_project_t *p;
    uint8_t mach[TB_NPAT][TB_NTRK];
    uint32_t nlock, line;
    int pat, header, ended;
    int cur, scene;               /* the pattern that plays, the scene the sm / sg / sp lines go to (-1 none) */
    uint8_t smach[TB_NTRK];       /* that scene's machines */
    int nmot;                     /* motion lanes read */
} pc_t;

typedef struct { const char *s; uint32_t n; } tok_t;

static int is_sp(char c) { return c == ' ' || c == '\t' || c == '\r'; }
static int tok_eq(tok_t t, const char *z)
{
    uint32_t i;
    for (i = 0; i < t.n; i++)
        if (!z[i] || z[i] != t.s[i])
            return 0;
    return z[t.n] == 0;
}
/* split a line into tokens; returns the count */
static int split(const char *s, uint32_t n, tok_t *out, int max)
{
    uint32_t i = 0;
    int k = 0;
    while (i < n && k < max) {
        while (i < n && is_sp(s[i]))
            i++;
        if (i >= n || s[i] == '#')
            break;
        out[k].s = s + i;
        while (i < n && !is_sp(s[i]))
            i++;
        out[k].n = (uint32_t)(s + i - out[k].s);
        k++;
    }
    return k;
}
/* a decimal number: [-]digits[.digits][e[-]digits]; returns 1 on success and the whole token used */
static int num(tok_t t, float *v)
{
    uint32_t i = 0;
    float x = 0.0f, sc = 1.0f;
    int neg = 0, any = 0, ex = 0, eneg = 0;
    if (i < t.n && (t.s[i] == '-' || t.s[i] == '+'))
        neg = t.s[i++] == '-';
    while (i < t.n && t.s[i] >= '0' && t.s[i] <= '9') {
        x = x * 10.0f + (float)(t.s[i++] - '0');
        any = 1;
    }
    if (i < t.n && t.s[i] == '.') {
        i++;
        while (i < t.n && t.s[i] >= '0' && t.s[i] <= '9') {
            sc *= 0.1f;
            x += (float)(t.s[i++] - '0') * sc;
            any = 1;
        }
    }
    if (any && i < t.n && (t.s[i] == 'e' || t.s[i] == 'E')) {
        i++;
        if (i < t.n && (t.s[i] == '-' || t.s[i] == '+'))
            eneg = t.s[i++] == '-';
        while (i < t.n && t.s[i] >= '0' && t.s[i] <= '9' && ex < 60)
            ex = ex * 10 + (t.s[i++] - '0');
        while (ex-- > 0)
            x = eneg ? x * 0.1f : x * 10.0f;
    }
    if (!any || i != t.n)
        return 0;
    *v = neg ? -x : x;
    return 1;
}
static int inum(tok_t t, int32_t *v)
{
    float f;
    if (!num(t, &f) || f != (float)tb_floori(f))
        return 0;
    *v = (int32_t)f;
    return 1;
}
static int name_of(tok_t t, char *buf, uint32_t cap)
{
    uint32_t i;
    if (t.n + 1 > cap)
        return 0;
    for (i = 0; i < t.n; i++)
        buf[i] = t.s[i];
    buf[t.n] = 0;
    return 1;
}
/* a value for a parameter: a number, or an enum's choice name */
static int pvalue(int id, tok_t t, float *v)
{
    const tb_param_desc_t *d = tb_param_desc(id);
    int i;
    if (num(t, v))
        return *v == *v;
    if (!d || !d->choices)
        return 0;
    for (i = 0; i < d->nchoices; i++)
        if (tok_eq(t, d->choices[i])) {
            *v = (float)i;
            return 1;
        }
    return 0;
}
/* a track parameter by its file name (level, pan, send, m0..m7) or a machine's label in lower case (pitch) */
static int tparam_id(int machine, tok_t t)
{
    char nm[24];
    int id, i;
    if (!name_of(t, nm, sizeof nm))
        return -1;
    id = tb_param_by_name(nm);
    if (id >= 0 && id < TP_COUNT)
        return id;
    for (i = 0; i < TB_NMP; i++) {
        const char *lb = tb_machine_desc(machine)->p[i].label;
        uint32_t k;
        for (k = 0; k < t.n && lb[k]; k++) {
            char c = lb[k] >= 'A' && lb[k] <= 'Z' ? (char)(lb[k] + 32) : (lb[k] == ' ' ? '_' : lb[k]);
            if (c != t.s[k])
                break;
        }
        if (k == t.n && !lb[k])
            return TP_M0 + i;
    }
    return -1;
}

static int parse_step(pc_t *c, int pat, tok_t *tk, int nt)
{
    int32_t t, s;
    int i, nl = 0, machine;
    tb_step_t dummy, *st;
    if (nt < 3 || !inum(tk[1], &t) || !inum(tk[2], &s) || t < 0 || t >= TB_NTRK || s < 0 || s >= TB_NSTEP)
        return 0;
    machine = c->mach[pat][t];
    st = c->p ? &c->p->pat[pat].trk[t].st[s] : &dummy;
    if (!c->p)
        dummy.flags = 0;
    for (i = 3; i < nt; i++) {
        tok_t a = tk[i], v;
        int32_t iv;
        if (tok_eq(a, "t")) {
            st->flags |= SF_TRIG;
            continue;
        }
        if (tok_eq(a, "a")) {
            st->flags |= SF_ACCENT;
            continue;
        }
        if (tok_eq(a, "s")) {
            st->flags |= SF_SLIDE;
            continue;
        }
        if (tok_eq(a, "lt")) {
            st->flags |= SF_LOCKTRIG;
            continue;
        }
        if (a.n < 3 || (a.s[1] != '=' && !(a.n > 2 && a.s[0] == 'L' && a.s[1] == '=')))
            return 0;
        v.s = a.s + 2;
        v.n = a.n - 2;
        switch (a.s[0]) {
        case 'n':
            if (!inum(v, &iv) || iv < 0 || iv > 127)
                return 0;
            st->note = (uint8_t)iv;
            break;
        case 'g':
            if (!inum(v, &iv) || iv < 1 || iv > TB_GATE_MAX)
                return 0;
            st->gate = (uint8_t)iv;
            break;
        case 'u':
            if (!inum(v, &iv) || iv < -50 || iv > 50)
                return 0;
            st->micro = (int8_t)iv;
            break;
        case 'r':
            if (!inum(v, &iv) || iv < 1 || iv > 8)
                return 0;
            st->ratchet = (uint8_t)iv;
            break;
        case 'v': {
            static const char *const RN[RAMP_N] = {"", "up", "dn", "pu", "pd"};
            int k;
            for (k = 1; k < RAMP_N && !tok_eq(v, RN[k]); k++)
                ;
            if (k >= RAMP_N)
                return 0;
            st->flags = (uint8_t)((st->flags & ~SF_RAMP) | k << SF_RAMP_SHIFT);
            break;
        }
        case 'c':
            if (tok_eq(v, "pre"))
                st->cond = CND_PRE;
            else if (tok_eq(v, "npre"))
                st->cond = CND_NPRE;
            else if (tok_eq(v, "f"))
                st->cond = CND_FILL;
            else if (tok_eq(v, "nf"))
                st->cond = CND_NOTFILL;
            else if (v.n >= 2 && v.s[0] == 'p') { /* c=p50: the chance in percent (in sixteenths inside) */
                tok_t pp;
                int32_t pc;
                pp.s = v.s + 1;
                pp.n = v.n - 1;
                if (!inum(pp, &pc) || pc < 1 || pc > 99)
                    return 0;
                st->cond = CND_PROB;
                st->cond_n = (uint8_t)((pc * 16 + 50) / 100 < 1 ? 1 : ((pc * 16 + 50) / 100 > 15 ? 15 : (pc * 16 + 50) / 100));
            }
            else if (v.n >= 4 && v.s[0] == 'e') {
                uint32_t dot = 1;
                tok_t nn, kk;
                int32_t n, k;
                while (dot < v.n && v.s[dot] != '.')
                    dot++;
                if (dot >= v.n)
                    return 0;
                nn.s = v.s + 1;
                nn.n = dot - 1;
                kk.s = v.s + dot + 1;
                kk.n = v.n - dot - 1;
                if (!inum(nn, &n) || !inum(kk, &k) || n < 1 || n > 16 || k < 1 || k > n)
                    return 0;
                st->cond = CND_EVERY;
                st->cond_n = (uint8_t)n;
                st->cond_k = (uint8_t)k;
            } else
                return 0;
            break;
        case 'L': {
            uint32_t cc = 0;
            tok_t id_t, val_t;
            int id;
            float fv;
            char nm[24];
            while (cc < v.n && v.s[cc] != ':')
                cc++;
            if (cc >= v.n || nl >= TB_NLOCK)
                return 0;
            id_t.s = v.s;
            id_t.n = cc;
            val_t.s = v.s + cc + 1;
            val_t.n = v.n - cc - 1;
            id = tparam_id(machine, id_t);
            if (id < 0) {
                if (!name_of(id_t, nm, sizeof nm))
                    return 0;
                id = tb_param_by_name(nm);
            }
            if (id < 0 || !tb_param_desc(id)->lockable || !pvalue(id, val_t, &fv))
                return 0;
            if (c->p) { /* (a fifth lock on a step given in two lines: dropped, as live; the check pass let it through,
                         * so an error here would leave the project half read) */
                (void)tb_lock_put(c->p, pat, t, s, id, id < TP_COUNT ? tb_tparam_clamp(machine, id, fv) : tb_param_clamp(id, fv));
            } else if (++c->nlock > TB_NLOCKS) {
                return 0; /* more locks than the project holds */
            }
            nl++;
            break;
        }
        default:
            return 0;
        }
    }
    return 1;
}

/* one line (without its newline): 0, or its number on an error */
static int parse_line(pc_t *c, const char *text, uint32_t n)
{
    tb_project_t *p = c->p;
    tok_t tk[16];
    int nt;
    c->line++;
    if (c->ended)
        return 0;
    nt = split(text, n, tk, 16);
    if (nt == 0)
        return 0;
    if (!c->header) {
        int32_t v;
        if (nt != 2 || !tok_eq(tk[0], "TECHNOBOX-PROJECT") || !inum(tk[1], &v) || v < 1 || v > TB_PROJECT_VERSION)
            return (int)c->line;
        c->header = 1;
        return 0;
    }
    if (tok_eq(tk[0], "end")) {
        c->ended = 1;
    } else if (tok_eq(tk[0], "g")) {
        char nm[24];
        int id;
        float v;
        if (nt != 3 || !name_of(tk[1], nm, sizeof nm) || (id = tb_param_by_name(nm)) < TB_G0 || !pvalue(id, tk[2], &v))
            return (int)c->line;
        if (p)
            p->g[id - TB_G0] = tb_param_clamp(id, v);
    } else if (tok_eq(tk[0], "pat") || tok_eq(tk[0], "cur")) {
        int32_t k;
        if (nt != 2 || !inum(tk[1], &k) || k < 0 || k >= TB_NPAT)
            return (int)c->line;
        if (tk[0].s[0] == 'p')
            c->pat = (int)k;
        else {
            c->cur = (int)k;
            if (p)
                p->cur_pat = (uint8_t)k;
        }
    } else if (tok_eq(tk[0], "scene")) {
        int32_t k;
        int t;
        if (nt != 2 || !inum(tk[1], &k) || k < 0 || k >= TB_NSCENE)
            return (int)c->line;
        c->scene = (int)k;
        for (t = 0; t < TB_NTRK; t++)
            c->smach[t] = c->mach[c->cur][t];
        if (p) {
            tb_scene_t *sc = &p->scene[k];
            const tb_pattern_t *pt = &p->pat[c->cur];
            uint32_t i;
            for (i = 0; i < TB_NGLOBAL; i++)
                sc->g[i] = p->g[i];
            for (t = 0; t < TB_NTRK; t++) {
                sc->machine[t] = pt->trk[t].machine;
                for (i = 0; i < TP_COUNT; i++)
                    sc->tp[t][i] = pt->trk[t].p[i];
            }
            sc->valid = 1;
        }
    } else if (tok_eq(tk[0], "sm")) {
        int32_t t;
        char nm[24];
        int m, k;
        if (c->scene < 0 || nt != 3 || !inum(tk[1], &t) || t < 0 || t >= TB_NTRK || !name_of(tk[2], nm, sizeof nm) ||
            (m = tb_machine_by_name(nm)) < 0 || (t == TRK_KICK) != (tb_machine_desc(m)->kind == MK_KICK) ||
            (t == TRK_RUMBLE && m != M_NONE))
            return (int)c->line;
        c->smach[t] = (uint8_t)m;
        if (p) {
            tb_scene_t *sc = &p->scene[c->scene];
            float mn, mx, df;
            uint8_t cv;
            sc->machine[t] = (uint8_t)m;
            (void)k, (void)mn, (void)mx, (void)df, (void)cv;
            tb_machine_apply(m, sc->tp[t]);
        }
    } else if (tok_eq(tk[0], "sg")) {
        char nm[24];
        int id;
        float v;
        if (c->scene < 0 || nt != 3 || !name_of(tk[1], nm, sizeof nm) || (id = tb_param_by_name(nm)) < TB_G0 ||
            !pvalue(id, tk[2], &v))
            return (int)c->line;
        if (p)
            p->scene[c->scene].g[id - TB_G0] = tb_param_clamp(id, v);
    } else if (tok_eq(tk[0], "sp")) {
        int32_t t;
        int id;
        float v;
        if (c->scene < 0 || nt != 4 || !inum(tk[1], &t) || t < 0 || t >= TB_NTRK)
            return (int)c->line;
        id = tparam_id(c->smach[t], tk[2]);
        if (id < 0 || !num(tk[3], &v) || !(v == v))
            return (int)c->line;
        if (p)
            p->scene[c->scene].tp[t][id] = tb_tparam_clamp(c->smach[t], id, v);
    } else if (tok_eq(tk[0], "chain")) {
        int k;
        if (nt > 1 + TB_NCHAIN)
            return (int)c->line;
        for (k = 1; k < nt; k++) {
            tok_t a = tk[k], x, y;
            uint32_t d = 0;
            int32_t pt, bars;
            while (d < a.n && a.s[d] != ':')
                d++;
            if (d >= a.n)
                return (int)c->line;
            x.s = a.s;
            x.n = d;
            y.s = a.s + d + 1;
            y.n = a.n - d - 1;
            if (!inum(x, &pt) || !inum(y, &bars) || pt < 0 || pt >= TB_NPAT || bars < 1 || bars > 64)
                return (int)c->line;
            if (p) {
                p->chain[k - 1].pat = (uint8_t)pt;
                p->chain[k - 1].bars = (uint8_t)bars;
            }
        }
    } else if (tok_eq(tk[0], "mot")) {
        int32_t t = 0xFF;
        char nm[24];
        int id, k;
        uint32_t i;
        if (nt != 4 || (!tok_eq(tk[1], "g") && (!inum(tk[1], &t) || t < 0 || t >= TB_NTRK)) ||
            !name_of(tk[2], nm, sizeof nm) || (id = tb_param_by_name(nm)) < 0 || (id >= TB_G0) != (t == 0xFF) ||
            tk[3].n != 2 * TB_MOT_LEN)
            return (int)c->line;
        if (c->nmot >= TB_NMOT)
            return (int)c->line;
        k = c->nmot++;
        for (i = 0; i < 2 * TB_MOT_LEN; i += 2) {
            int hv = 0, j;
            for (j = 0; j < 2; j++) {
                char ch = tk[3].s[i + (uint32_t)j];
                int d = ch >= '0' && ch <= '9' ? ch - '0' : (ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1);
                if (d < 0)
                    return (int)c->line;
                hv = hv * 16 + d;
            }
            if (p)
                p->mot[k].v[i / 2] = (uint8_t)hv;
        }
        if (p) {
            p->mot[k].used = 1;
            p->mot[k].trk = (uint8_t)t;
            p->mot[k].id = (uint8_t)id;
        }
    } else if (tok_eq(tk[0], "mute")) {
        int32_t t, v;
        if (nt != 3 || !inum(tk[1], &t) || !inum(tk[2], &v) || t < 0 || t >= TB_NTRK || v < 0 || v > 1)
            return (int)c->line;
        if (p)
            p->mute[t] = (uint8_t)v;
    } else if (tok_eq(tk[0], "trk")) {
        int32_t t, ln, rb;
        char nm[24];
        int m, k;
        tb_track_t *tr;
        int fl = 0;
        if (nt < 5 || nt > 7 || !inum(tk[1], &t) || t < 0 || t >= TB_NTRK || !name_of(tk[2], nm, sizeof nm) ||
            (m = tb_machine_by_name(nm)) < 0 || !inum(tk[3], &ln) || ln < 1 || ln > TB_NSTEP || !inum(tk[4], &rb) ||
            rb < 0 || rb > 16)
            return (int)c->line;
        for (k = 5; k < nt; k++) { /* r: restart on a switch; x2, x3/2, x3/4, x1/2, x1/4: the speed */
            int sp;
            if (tok_eq(tk[k], "r") && !(fl & TF_RESET_ON_SWITCH)) {
                fl |= TF_RESET_ON_SWITCH;
                continue;
            }
            for (sp = 1; sp < SPD_N; sp++)
                if (tok_eq(tk[k], SPEED_TOK[sp]))
                    break;
            if (sp >= SPD_N || (fl & TF_SPEED))
                return (int)c->line;
            fl |= sp << TF_SPEED_SHIFT;
        }
        /* the kick takes a kick machine, the RUMBLE lane none, the machine tracks any other */
        if ((t == TRK_KICK) != (tb_machine_desc(m)->kind == MK_KICK) || (t == TRK_RUMBLE && m != M_NONE))
            return (int)c->line;
        c->mach[c->pat][t] = (uint8_t)m;
        if (!p)
            return 0;
        tr = &p->pat[c->pat].trk[t];
        if (tr->machine != (uint8_t)m) {
            float mn, mx, df;
            uint8_t cv;
            tr->machine = (uint8_t)m;
            (void)k, (void)mn, (void)mx, (void)df, (void)cv;
            tb_machine_apply(m, tr->p);
        }
        tr->len = (uint8_t)ln;
        tr->reset_bars = (uint8_t)rb;
        tr->flags = (uint8_t)fl;
    } else if (tok_eq(tk[0], "tp")) {
        int32_t t;
        int id;
        float v;
        if (nt != 4 || !inum(tk[1], &t) || t < 0 || t >= TB_NTRK)
            return (int)c->line;
        id = tparam_id(c->mach[c->pat][t], tk[2]);
        if (id < 0 || !num(tk[3], &v) || !(v == v))
            return (int)c->line;
        if (p)
            p->pat[c->pat].trk[t].p[id] = tb_tparam_clamp(c->mach[c->pat][t], id, v);
    } else if (tok_eq(tk[0], "st")) {
        if (!parse_step(c, c->pat, tk, nt))
            return (int)c->line;
    } else if (tok_eq(tk[0], "curve")) {
        int32_t ci, n;
        int k;
        tb_curve_t cu = {0}; /* (the points after n: zero, the same on every platform) */
        if (nt < 3 || !inum(tk[1], &ci) || ci < 0 || ci > 1 || !inum(tk[2], &n) || n < 1 || n > TB_SH_NPT || nt != 3 + n)
            return (int)c->line;
        cu.n = (uint8_t)n;
        for (k = 0; k < n; k++) {
            tok_t a = tk[3 + k], x, y;
            uint32_t c1 = 0, c2;
            float fx, fy;
            while (c1 < a.n && a.s[c1] != ':')
                c1++;
            c2 = c1 + 1;
            while (c2 < a.n && a.s[c2] != ':')
                c2++;
            if (c2 + 2 != a.n)
                return (int)c->line;
            x.s = a.s;
            x.n = c1;
            y.s = a.s + c1 + 1;
            y.n = c2 - c1 - 1;
            if (!num(x, &fx) || !num(y, &fy) || fx < 0.0f || fx > 1.0f || fy < 0.0f || fy > 1.0f)
                return (int)c->line;
            cu.pt[k].t = fx;
            cu.pt[k].lvl = fy;
            switch (a.s[a.n - 1]) {
            case 'L': cu.pt[k].seg = SEG_LIN; break;
            case 'S': cu.pt[k].seg = SEG_SMOOTH; break;
            case 'H': cu.pt[k].seg = SEG_HOLD; break;
            default: return (int)c->line;
            }
        }
        tb_curve_fix(&cu);
        if (p)
            p->curve[ci] = cu;
    } else {
        return (int)c->line;
    }
    return 0;
}

static int parse_end(pc_t *c)
{
    if (!c->header)
        return (int)(c->line ? c->line : 1);
    if (c->p)
        c->p->version = TB_PROJECT_VERSION;
    return 0;
}

static int parse_pass(pc_t *c, const char *text, uint32_t len)
{
    uint32_t i = 0;
    int err;
    while (i < len && !c->ended) {
        uint32_t b = i;
        while (i < len && text[i] != '\n')
            i++;
        if ((err = parse_line(c, text + b, i - b)) != 0)
            return err;
        i++;
    }
    return parse_end(c);
}

static void pc_init(pc_t *c, tb_project_t *p)
{
    int k, t;
    c->p = p;
    c->nlock = c->line = 0;
    c->pat = c->header = c->ended = c->cur = 0;
    c->scene = -1;
    c->nmot = 0;
    for (k = 0; k < TB_NPAT; k++)
        for (t = 0; t < TB_NTRK; t++)
            c->mach[k][t] = tb_default_machine(t);
}

/* the same from chunks (the FM-1's store objects): a line may run across two; buf holds a chunk and a line's start */
static int chunk_pass(pc_t *c, tb_chunk_fn get, void *ctx, char *buf, uint32_t chunk)
{
    uint32_t have = 0, k = 0;
    int err, done = 0;
    while (!done && !c->ended) {
        int r = get(ctx, k++, buf + have, chunk);
        uint32_t i = 0, b = 0;
        if (r < 0)
            r = 0;
        have += (uint32_t)r;
        done = (uint32_t)r < chunk;
        for (; i < have && !c->ended; i++)
            if (buf[i] == '\n') {
                if ((err = parse_line(c, buf + b, i - b)) != 0)
                    return err;
                b = i + 1;
            }
        if (done && b < have && !c->ended) { /* the last line, without its newline */
            if ((err = parse_line(c, buf + b, have - b)) != 0)
                return err;
            b = have;
        }
        if (have - b > TB_LINE_MAX)
            return (int)c->line + 1; /* a line longer than any the writer makes */
        for (i = 0; b + i < have; i++)
            buf[i] = buf[b + i];
        have -= b;
    }
    return parse_end(c);
}

int tb_project_parse_chunks(tb_engine_t *e, tb_chunk_fn get, void *ctx, char *buf, uint32_t chunk)
{
    pc_t c;
    int err;
    pc_init(&c, 0);
    err = chunk_pass(&c, get, ctx, buf, chunk);
    if (err)
        return err;
    e->undo_ok = 0;
    tb_project_defaults(&e->prj);
    pc_init(&c, &e->prj);
    return chunk_pass(&c, get, ctx, buf, chunk);
}

int tb_project_parse(tb_engine_t *e, const char *text, uint32_t len)
{
    pc_t c;
    int err;
    pc_init(&c, 0);
    err = parse_pass(&c, text, len); /* checked whole first: an error changes nothing */
    if (err)
        return err;
    e->undo_ok = 0;
    tb_project_defaults(&e->prj);
    pc_init(&c, &e->prj);
    return parse_pass(&c, text, len);
}



/* ------------------------------------------------------------------ write --- */
typedef struct { char *b; uint32_t n, cap, total; int over; tb_flush_fn flush; void *ctx; } wr_t;
static void w_s(wr_t *w, const char *s)
{
    while (*s && !w->over) {
        if (w->flush && w->n >= w->cap) { /* a full chunk out */
            if (w->flush(w->ctx, w->b, w->n) != 0)
                w->over = 1;
            w->n = 0;
            continue;
        }
        if (!w->flush && w->n + 1 >= w->cap) {
            w->over = 1;
            return;
        }
        w->b[w->n++] = *s++;
        w->total++;
    }
}
static void w_i(wr_t *w, int32_t v)
{
    char t[14];
    int n = 0, k = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    char o[14];
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 12);
    if (v < 0)
        o[k++] = '-';
    while (n)
        o[k++] = t[--n];
    o[k] = 0;
    w_s(w, o);
}
/* a float with up to 4 decimals, trailing zeros dropped (round trip within 5e-5 of the range) */
static void w_f(wr_t *w, float v)
{
    int32_t ip, fp;
    char d[6];
    int k;
    float a = v < 0.0f ? -v : v;
    if (a > 1000000.0f)
        a = 1000000.0f;
    ip = (int32_t)a;
    fp = (int32_t)((a - (float)ip) * 10000.0f + 0.5f);
    if (fp >= 10000) {
        ip++;
        fp -= 10000;
    }
    if (v < 0.0f && (ip || fp))
        w_s(w, "-");
    w_i(w, ip);
    if (fp) {
        for (k = 3; k >= 0; k--) {
            d[k] = (char)('0' + fp % 10);
            fp /= 10;
        }
        k = 4;
        while (k > 0 && d[k - 1] == '0')
            k--;
        d[k] = 0;
        w_s(w, ".");
        w_s(w, d);
    }
}
static void w_pval(wr_t *w, int id, float v)
{
    const tb_param_desc_t *d = tb_param_desc(id);
    if (d && d->kind == PK_ENUM && d->choices) {
        int i = tb_floori(v + 0.5f);
        if (i >= 0 && i < d->nchoices) {
            /* choice names with a space can't be tokens: write those as their index */
            const char *c = d->choices[i];
            int sp = 0;
            while (*c)
                sp |= *c++ == ' ';
            if (!sp) {
                w_s(w, d->choices[i]);
                return;
            }
        }
    }
    w_f(w, v);
}
static int step_plain(const tb_project_t *p, int pat, int t, int st)
{
    const tb_step_t *s = &p->pat[pat].trk[t].st[st];
    uint8_t id[TB_NLOCK];
    float v[TB_NLOCK];
    if (s->flags || s->note != 36 || s->gate != 50 || s->ratchet != 1 || s->micro || s->cond)
        return 0;
    return tb_step_locks(p, pat, t, st, id, v) == 0;
}

static uint32_t write_all(wr_t *wr, const tb_project_t *p);
uint32_t tb_project_write(const tb_project_t *p, char *buf, uint32_t cap)
{
    wr_t w = {buf, 0, cap, 0, 0, 0, 0};
    uint32_t n;
    if (!cap)
        return 0;
    n = write_all(&w, p);
    if (n)
        buf[w.n] = 0;
    return n;
}
uint32_t tb_project_write_chunks(const tb_project_t *p, char *buf, uint32_t chunk, tb_flush_fn flush, void *ctx)
{
    wr_t w = {buf, 0, chunk, 0, 0, flush, ctx};
    uint32_t n = write_all(&w, p);
    if (n && w.n && flush(ctx, buf, w.n) != 0)
        return 0;
    if (n && w.n == chunk && flush(ctx, "\n", 1) != 0) /* it ended on a chunk's end: one short chunk marks the end */
        return 0;
    return n;
}
static uint32_t write_all(wr_t *wr, const tb_project_t *p)
{
    wr_t w = *wr;
    int i, k, t, s;
    w_s(&w, "TECHNOBOX-PROJECT ");
    w_i(&w, TB_PROJECT_VERSION);
    w_s(&w, "\n");
    for (i = 0; i < TB_NGLOBAL; i++) {
        w_s(&w, "g ");
        w_s(&w, tb_param_desc(TB_G0 + i)->name);
        w_s(&w, " ");
        w_pval(&w, TB_G0 + i, p->g[i]);
        w_s(&w, "\n");
    }
    for (k = 0; k < 2; k++) {
        static const char SEG[3] = {'L', 'S', 'H'};
        w_s(&w, "curve ");
        w_i(&w, k);
        w_s(&w, " ");
        w_i(&w, p->curve[k].n);
        for (i = 0; i < p->curve[k].n; i++) {
            char sg[3] = {':', SEG[p->curve[k].pt[i].seg % 3], 0};
            w_s(&w, " ");
            w_f(&w, p->curve[k].pt[i].t);
            w_s(&w, ":");
            w_f(&w, p->curve[k].pt[i].lvl);
            w_s(&w, sg);
        }
        w_s(&w, "\n");
    }
    w_s(&w, "cur ");
    w_i(&w, p->cur_pat);
    w_s(&w, "\n");
    if (p->chain[0].bars) {
        w_s(&w, "chain");
        for (k = 0; k < TB_NCHAIN && p->chain[k].bars; k++) {
            w_s(&w, " ");
            w_i(&w, p->chain[k].pat);
            w_s(&w, ":");
            w_i(&w, p->chain[k].bars);
        }
        w_s(&w, "\n");
    }
    for (k = 0; k < TB_NMOT; k++) {
        static const char HX[] = "0123456789abcdef";
        char hx[2 * TB_MOT_LEN + 1];
        const tb_motion_t *m = &p->mot[k];
        if (!m->used || !tb_param_desc(m->id))
            continue;
        w_s(&w, "mot ");
        if (m->trk == 0xFF)
            w_s(&w, "g");
        else
            w_i(&w, m->trk);
        w_s(&w, " ");
        w_s(&w, tb_param_desc(m->id)->name);
        w_s(&w, " ");
        for (i = 0; i < TB_MOT_LEN; i++) {
            hx[2 * i] = HX[m->v[i] >> 4];
            hx[2 * i + 1] = HX[m->v[i] & 15];
        }
        hx[2 * TB_MOT_LEN] = 0;
        w_s(&w, hx);
        w_s(&w, "\n");
    }
    for (t = 0; t < TB_NTRK; t++)
        if (p->mute[t]) {
            w_s(&w, "mute ");
            w_i(&w, t);
            w_s(&w, " 1\n");
        }
    for (k = 0; k < TB_NPAT; k++) {
        if (k && k != p->cur_pat && !tb_pattern_used(p, k))
            continue; /* the default pattern: left out */
        w_s(&w, "pat ");
        w_i(&w, k);
        w_s(&w, "\n");
        for (t = 0; t < TB_NTRK; t++) {
            const tb_track_t *tr = &p->pat[k].trk[t];
            w_s(&w, "trk ");
            w_i(&w, t);
            w_s(&w, " ");
            w_s(&w, tb_machine_desc(tr->machine)->name);
            w_s(&w, " ");
            w_i(&w, tr->len);
            w_s(&w, " ");
            w_i(&w, tr->reset_bars);
            if (tr->flags & TF_RESET_ON_SWITCH)
                w_s(&w, " r");
            if (tb_track_speed(tr->flags) != SPD_1X) {
                w_s(&w, " ");
                w_s(&w, SPEED_TOK[tb_track_speed(tr->flags)]);
            }
            w_s(&w, "\n");
            for (i = 0; i < TP_COUNT; i++) {
                float mn, mx, df;
                uint8_t cv;
                tb_tparam_range(tr->machine, i, &mn, &mx, &df, &cv);
                if (t == TRK_KICK && i == TP_SEND)
                    df = 0.6f; /* (the kick's send starts at 0.6 in a new project: a 0 must be written) */
                if (tr->p[i] == df || (tr->machine == M_NONE && i >= TP_M0))
                    continue;
                w_s(&w, "tp ");
                w_i(&w, t);
                w_s(&w, " ");
                w_s(&w, tb_param_desc(i)->name);
                w_s(&w, " ");
                w_f(&w, tr->p[i]);
                w_s(&w, "\n");
            }
            for (s = 0; s < TB_NSTEP; s++) {
                const tb_step_t *st = &tr->st[s];
                uint8_t lid[TB_NLOCK];
                float lv[TB_NLOCK];
                int nl;
                if (step_plain(p, k, t, s))
                    continue;
                nl = tb_step_locks(p, k, t, s, lid, lv);
                w_s(&w, "st ");
                w_i(&w, t);
                w_s(&w, " ");
                w_i(&w, s);
                if (st->flags & SF_TRIG)
                    w_s(&w, " t");
                if (st->flags & SF_ACCENT)
                    w_s(&w, " a");
                if (st->flags & SF_SLIDE)
                    w_s(&w, " s");
                if (st->flags & SF_LOCKTRIG)
                    w_s(&w, " lt");
                if (st->note != 36) {
                    w_s(&w, " n=");
                    w_i(&w, st->note);
                }
                if (st->gate != 50) {
                    w_s(&w, " g=");
                    w_i(&w, st->gate);
                }
                if (st->micro) {
                    w_s(&w, " u=");
                    w_i(&w, st->micro);
                }
                if (st->ratchet != 1) {
                    w_s(&w, " r=");
                    w_i(&w, st->ratchet);
                }
                if ((st->flags & SF_RAMP) >> SF_RAMP_SHIFT) {
                    static const char *const RN[RAMP_N] = {"", "up", "dn", "pu", "pd"};
                    w_s(&w, " v=");
                    w_s(&w, RN[((st->flags & SF_RAMP) >> SF_RAMP_SHIFT) % RAMP_N]);
                }
                if (st->cond == CND_PRE)
                    w_s(&w, " c=pre");
                else if (st->cond == CND_NPRE)
                    w_s(&w, " c=npre");
                else if (st->cond == CND_FILL)
                    w_s(&w, " c=f");
                else if (st->cond == CND_NOTFILL)
                    w_s(&w, " c=nf");
                else if (st->cond == CND_PROB) {
                    /* (as the parser takes it: 1..15 sixteenths) */
                    w_s(&w, " c=p");
                    w_i(&w, (st->cond_n < 1 ? 1 : st->cond_n > 15 ? 15 : st->cond_n) * 100 / 16);
                } else if (st->cond == CND_EVERY) { /* (as the engine plays it: n 1..16, k 1..n) */
                    int n = st->cond_n ? (st->cond_n > 16 ? 16 : st->cond_n) : 1, k = st->cond_k ? st->cond_k : 1;
                    w_s(&w, " c=e");
                    w_i(&w, n);
                    w_s(&w, ".");
                    w_i(&w, (k - 1) % n + 1);
                }
                for (i = 0; i < nl; i++) {
                    int id = lid[i];
                    if (!tb_param_desc(id))
                        continue;
                    w_s(&w, " L=");
                    w_s(&w, tb_param_desc(id)->name);
                    w_s(&w, ":");
                    w_pval(&w, id, lv[i]);
                }
                w_s(&w, "\n");
            }
        }
    }
    for (k = 0; k < TB_NSCENE; k++) { /* the scenes: where they differ from the project and its playing pattern */
        const tb_scene_t *sc = &p->scene[k];
        const tb_pattern_t *pt = &p->pat[p->cur_pat];
        if (!sc->valid)
            continue;
        w_s(&w, "scene ");
        w_i(&w, k);
        w_s(&w, "\n");
        for (i = 0; i < TB_NGLOBAL; i++) {
            if (sc->g[i] == p->g[i] || tb_scene_skip(TB_G0 + i))
                continue;
            w_s(&w, "sg ");
            w_s(&w, tb_param_desc(TB_G0 + i)->name);
            w_s(&w, " ");
            w_pval(&w, TB_G0 + i, sc->g[i]);
            w_s(&w, "\n");
        }
        for (t = 0; t < TB_NTRK; t++) {
            int other = sc->machine[t] != pt->trk[t].machine;
            if (other) {
                w_s(&w, "sm ");
                w_i(&w, t);
                w_s(&w, " ");
                w_s(&w, tb_machine_desc(sc->machine[t])->name);
                w_s(&w, "\n");
            }
            for (i = 0; i < TP_COUNT; i++) {
                float base = pt->trk[t].p[i];
                if (other && ((i >= TP_M0 && i <= TP_M7) ||
                              (tb_machine_voicing(sc->machine[t]) && (i == TP_FLT || i == TP_RES || i >= TP_FTYPE)))) {
                    float mn, mx;
                    uint8_t cv;
                    tb_tparam_range(sc->machine[t], i, &mn, &mx, &base, &cv);
                }
                if (sc->tp[t][i] == base || (sc->machine[t] == M_NONE && i >= TP_M0 && i <= TP_M7))
                    continue;
                w_s(&w, "sp ");
                w_i(&w, t);
                w_s(&w, " ");
                w_s(&w, tb_param_desc(i)->name);
                w_s(&w, " ");
                w_f(&w, sc->tp[t][i]);
                w_s(&w, "\n");
            }
        }
    }
    w_s(&w, "end\n");
    *wr = w;
    return w.over ? 0 : w.total;
}
