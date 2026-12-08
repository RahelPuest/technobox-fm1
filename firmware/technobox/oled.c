/* SPDX-License-Identifier: MPL-2.0
 * TECHNOBOX's screen, drawn the way TONIC draws it (tonic/app/draw.c, MPL-2.0, ../tonic-fm1): a 1-bit 240 x 240
 * picture with a colour index for each 4 x 4 cell, laid out in units of 2 x 2 pixels (120 x 120); fills take whole
 * units, lines and frames are one pixel thin, the fonts are TONIC's OLED pixel fonts (oled_font.h). Only the bands of
 * 24 rows that changed go to the LCD. The primitives below are TONIC's, without its text audit; the colours are
 * TONIC's OLED theme with eight track colours. Part of app.c. */
#include "oled_font.h"

#define OW 120
#define OH 120
#define HW 240
static uint8_t hb[HW][HW / 8]; /* (in .bss: 0.7's track parameters took the pool's room; only the CPU reads it) */
static uint8_t hc[HW / 4][HW / 8];   /* colour indices, two cells a byte (high nibble: the even cell) */
static uint32_t band_sum[10];
static uint8_t ob_valid;
static uint8_t o_ink = 1;

/* the data sheet: white on black, grey for names and hints, the rules and frames darker; one signal colour (orange:
 * the value being turned, accents, locks) and cyan for the track selected and the playhead */
enum { K_BG, K_FG, K_DIM, K_ACC, K_CY, K_LINE, K_MLO, K_MMID, K_MHI, NK };
static const uint16_t OLED[NK] = {
    RGB(0, 0, 0), RGB(240, 240, 240), RGB(150, 150, 150), RGB(255, 106, 0), /* (DIM: hints readable at arm's length) */
    RGB(0, 209, 255), RGB(84, 84, 84),
    RGB(200, 200, 200), RGB(255, 106, 0), RGB(255, 42, 64)};
/* a track's ink: the one selected cyan, the others white (the numbers tell them apart) */
#define K_TRK(t) ((uint8_t)((t) == ui.trk ? K_CY : K_FG))

static int tx_len(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static inline void h_px(int x, int y, int on)
{
    if ((unsigned)x >= HW || (unsigned)y >= HW)
        return;
    if (on) {
        uint8_t *c = &hc[y >> 2][x >> 3];
        hb[y][x >> 3] |= (uint8_t)(0x80u >> (x & 7));
        *c = (x & 4) ? (uint8_t)((*c & 0xF0) | o_ink) : (uint8_t)((*c & 0x0F) | o_ink << 4);
    } else
        hb[y][x >> 3] &= (uint8_t)~(0x80u >> (x & 7));
}
static void h_rect(int x, int y, int w, int h, int on)
{
    int i, j;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
            h_px(i, j, on);
}
static void h_line(int x0, int y0, int x1, int y1)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int e = dx + dy;
    for (;;) {
        int e2 = 2 * e;
        h_px(x0, y0, 1);
        if (x0 == x1 && y0 == y1)
            break;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static void o_fline(float x0, float y0, float x1, float y1)
{
    h_line((int)(x0 * 2.0f + 0.5f), (int)(y0 * 2.0f + 0.5f), (int)(x1 * 2.0f + 0.5f), (int)(y1 * 2.0f + 0.5f));
}
static void o_dot(float x, float y)
{
    int cx = (int)(x * 2.0f + 0.5f), cy = (int)(y * 2.0f + 0.5f);
    h_rect(cx - 1, cy - 2, 3, 5, 1);
    h_rect(cx - 2, cy - 1, 5, 3, 1);
}
static void o_px(int x, int y, int on) { h_rect(2 * x, 2 * y, 2, 2, on); }
static void o_rect(int x, int y, int w, int h, int on) { h_rect(2 * x, 2 * y, 2 * w, 2 * h, on); }
static void o_hline(int x, int y, int w, int dotted)
{
    int i;
    for (i = 0; i < w; i++)
        if (!dotted || !(i & 1)) {
            h_px(2 * (x + i), 2 * y, 1);
            if (!dotted) h_px(2 * (x + i) + 1, 2 * y, 1);
        }
}
static void o_vline(int x, int y, int h, int dotted)
{
    int i;
    for (i = 0; i < h; i++)
        if (!dotted || !(i & 1)) {
            h_px(2 * x, 2 * (y + i), 1);
            if (!dotted) h_px(2 * x, 2 * (y + i) + 1, 1);
        }
}
static void h_frame(int X, int Y, int W, int H)       /* in pixels: one pixel thin, square (the data sheet's) */
{
    h_rect(X, Y, W, 1, 1);
    h_rect(X, Y + H - 1, W, 1, 1);
    h_rect(X, Y + 1, 1, H - 2, 1);
    h_rect(X + W - 1, Y + 1, 1, H - 2, 1);
}
static void o_frame(int x, int y, int w, int h) { h_frame(2 * x, 2 * y, 2 * w, 2 * h); }
static void o_thick(int x, int y, int w, int h)      /* two pixels, square */
{
    h_frame(2 * x, 2 * y, 2 * w, 2 * h);
    h_frame(2 * x + 1, 2 * y + 1, 2 * w - 2, 2 * h - 2);
}
static void o_box(int x, int y, int w, int h) { h_rect(2 * x, 2 * y, 2 * w, 2 * h, 1); } /* filled, square */
static void o_line(int x0, int y0, int x1, int y1) { h_line(2 * x0, 2 * y0, 2 * x1, 2 * y1); }
static int o_glyph_i(int ch)
{
    if (ch >= 'a' && ch <= 'z')
        ch -= 32;
    return ch < 32 || ch > 95 ? '?' - 32 : ch - 32;
}
/* S: 4 units a character (5 x 9 pixels); a '.' half a cell; returns the end pixel */
static int o_ts_px(int X, int y, const char *s, int on)
{
    for (; *s; s++) {
        const uint8_t *g = OF_S9[o_glyph_i((uint8_t)*s)];
        int r, c, dot = *s == '.';
        for (r = 0; r < 9; r++)
            for (c = 0; c < 5; c++)
                if (g[r] >> (4 - c) & 1u)
                    h_px(X + c - dot, 2 * y + r, on);
        X += dot ? 4 : 8;
    }
    return X;
}
static int o_ts(int x, int y, const char *s, int on) { return o_ts_px(2 * x, y, s, on) / 2; }
/* M: 6 units a character (10 x 14 pixels); k = 2: 12 units (20 x 28) */
static int o_tm(int x, int y, const char *s, int on, int k)
{
    for (; *s; s++, x += 6 * k) {
        int gi = o_glyph_i((uint8_t)*s), r, c;
        if (k >= 2) {
            const uint32_t *g = OF_M28[gi];
            for (r = 0; r < 28; r++)
                for (c = 0; c < 20; c++)
                    if (g[r] >> (19 - c) & 1u)
                        h_px(2 * x + c, 2 * y + r, on);
        } else {
            const uint16_t *g = OF_M14[gi];
            for (r = 0; r < 14; r++)
                for (c = 0; c < 10; c++)
                    if (g[r] >> (9 - c) & 1u)
                        h_px(2 * x + c, 2 * y + r, on);
        }
    }
    return x;
}
static int o_ws(const char *s)
{
    int n = 0;
    for (; *s; s++)
        n += *s == '.' ? 2 : 4;
    return n ? n - 1 : 0;
}
static int o_wm(const char *s, int k) { int n = tx_len(s); return n ? (n * 6 - 1) * k : 0; }
static void o_ts_c(int x, int w, int y, const char *s, int on) { o_ts(x + (w - o_ws(s) + 1) / 2, y, s, on); }
/* a long word for a box, as the Elektron boxes have them (TONIC: HARM, DTUN, FDBK): written by hand for every label
 * longer than a box (5 characters), one meaning each: no CUT (the punch-in), no SPACE (the page) */
static const char *const SHORT[][2] = {
    {"AB QUANT", "A/B Q"}, {"ACC1 AMT", "AMT"}, {"ACC1 TO", "ACC 1"}, {"ACC2 AMT", "AMT"}, {"ACC2 TO", "ACC 2"},
    {"ACC3 AMT", "AMT"}, {"ACC3 TO", "ACC 3"}, {"ATTACK", "ATK"}, {"BALANCE", "BAL"}, {"BAND TO", "BAND"},
    {"CLK TONE", "CLKTN"}, {"CLOSED", "CLSD"}, {"COUPLING", "COUPL"}, {"CUTOFF", "CUTF"}, {"D SYNC", "SYNC"},
    {"D TIME", "TIME"}, {"DETUNE", "DTUN"}, {"DIRECT", "DIR"}, {"ENV DEC", "E.DEC"}, {"EXCITE", "EXCIT"},
    {"FB AMT", "FBAMT"}, {"FB DRV", "FBDRV"}, {"FB TRIM", "FBTRM"}, {"FEEDBK", "FDBK"}, {"FILL SHP", "F.SHP"},
    {"FILL SND", "F.SND"}, {"FILTER", "FLTR"}, {"FREEZE", "FRZ"}, {"FRICTION", "FRICT"}, {"FX LEVEL", "FXLVL"},
    {"FX SYNC", "SYNC"}, {"FX TIME", "TIME"}, {"HI DEPTH", "HIDEP"}, {"HOLLOW", "HOLLW"}, {"IDX DEC", "I.DEC"},
    {"IN AMT", "INAMT"}, {"IN DRV", "INDRV"}, {"IN TRIM", "INTRM"}, {"INTERVAL", "INTVL"}, {"LENGTH", "LEN"},
    {"MASTER", "MSTR"}, {"MOTION", "MOTN"}, {"MUTE Q", "MUT Q"}, {"POST LP", "POSLP"}, {"PREDLY", "PRE"},
    {"RATCHET", "RATCH"}, {"RECALL Q", "SCN Q"}, {"RELEASE", "REL"}, {"REPT DIV", "R.LEN"}, {"REPT Q", "REP Q"},
    {"REPT TO", "REPT"}, {"RET AMT", "RTAMT"}, {"RET DRV", "RTDRV"}, {"RET MUTE", "RMUTE"}, {"RET TRM", "RTTRM"},
    {"SENDCUT", "SCUT"}, {"SHAPER", "MODE"}, {"SLICE Q", "SLC Q"}, {"SPACING", "GAP"}, {"SPREAD", "SPRD"},
    {"STRIKE", "STRK"}, {"SWP DEC", "S.DEC"}, {"TAIL DRV", "T.DRV"}, {"TAP AT", "TAPAT"}, {"TENSION", "TENS"},
    {"THROW TO", "THROW"}, {"VOICING", "VOICE"}, {"ACCENT", "ACC"}, {"PAT SW", "PATSW"},
    {"CHARACTR", "CHAR"}, {"PRE SYNC", "PSYNC"}, {"MORPH TO", "TO"}, {"MATERIAL", "MATRL"}, {"POSITION", "POS"},
    {"SNAP DEC", "SNDEC"}, {"SNAPPY", "SNAPY"}, {"PRE DRV", "DRIVE"}, {"L SYNC", "SYNC"}, {"R LEVEL", "R LVL"},
    {"SH RATCH", "RETRG"}, {"DCK LEN", "D.LEN"}, {"MACHINE", "MACH"}, {"CLK IN", "CK IN"}, {"CLK OUT", "CKOUT"},
    {"LYR LVL", "L.LVL"}, {"LYR TUNE", "L.TUN"}, {"TRANSP", "TRANS"}, {"THR AMT", "T.AMT"}, {"LFO RATE", "LFO"},
    {"LFO WAVE", "WAVE"}, {"LFO DPTH", "DEPTH"}, {"LFO DEST", "DEST"}, {"FX DUCK", "DUCK"}, {"HARMON", "HARM"},
    {"ENV MOD", "E.MOD"}, {"P TIME", "P.TIM"}, {"BEND T", "B.TIM"}, {"FLUTTER", "FLUT"}, {"REVERSE", "REVRS"},
    /* values */
    {"REVERB", "REV"}, {"DELAY", "DLY"}, {"DLY>REV", "D>R"}, {"REV>DLY", "R>D"}, {"MIN-ROOT", "MIN/R"},
    {"M9-ROOT", "M9/R"}, {"RESTART", "RSTRT"}, {"RUN ON", "RUN"}, {"NOT FILL", "!FILL"}, {"ALWAYS", "ALWYS"},
};
/* the same for the page's wide boxes (seven characters) */
static const char *const SHORT7[][2] = {
    {"SH RATCH", "RETRIG"}, {"RECALL Q", "SCENE Q"}, {"AB QUANT", "A/B Q"}, {"FILL SHP", "F.SHAPE"}, {"FILL SND", "F.SEND"},
    {"MORPH TO", "MRPH TO"}, {"THROW TO", "THRW TO"}, {"REPT DIV", "REP LEN"}, {"LFO RATE", "RATE"}, {"LFO WAVE", "WAVE"},
    {"LFO DPTH", "DEPTH"}, {"LFO DEST", "DEST"}, {"CHARACTR", "CHARACT"}, {"PRE SYNC", "PRESYNC"}, {"HI DEPTH", "HI DUCK"},
    {"LYR TUNE", "L.TUNE"}, {"CLK TONE", "CLK TON"}, {"TAIL DRV", "T.DRIVE"}, {"SNAP DEC", "SNP DEC"}, {"FX LEVEL", "FX LVL"},
    {"COUPLING", "COUPLNG"}, {"FRICTION", "FRICTN"}, {"INTERVAL", "INTRVAL"}, {"MATERIAL", "MATERL"}, {"POSITION", "POSITN"},
    {"ACC1 AMT", "AMOUNT"}, {"ACC2 AMT", "AMOUNT"}, {"ACC3 AMT", "AMOUNT"},
};
static int tx_eq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
/* a word into w units: its short form; else without spaces, then without inner vowels, then cut */
static void o_fitw(char *v, int w)
{
    int i, j, k;
    if (o_ws(v) <= w)
        return;
    for (i = 0; i < (int)(sizeof SHORT7 / sizeof SHORT7[0]); i++)
        if (tx_eq(v, SHORT7[i][0]) && o_ws(SHORT7[i][1]) <= w) {
            for (k = 0; (v[k] = SHORT7[i][1][k]) != 0; k++)
                ;
            return;
        }
    for (i = 0; i < (int)(sizeof SHORT / sizeof SHORT[0]); i++)
        if (tx_eq(v, SHORT[i][0])) {
            for (k = 0; (v[k] = SHORT[i][1][k]) != 0; k++)
                ;
            if (o_ws(v) <= w)
                return;
        }
    for (i = j = 0; v[i]; i++)
        if (v[i] != ' ')
            v[j++] = v[i];
    v[j] = 0;
    for (i = j = 0; v[i] && o_ws(v + i) + 4 * j > w; i++) /* drop vowels after the first letter */
        if (!(i > 0 && (v[i] == 'A' || v[i] == 'E' || v[i] == 'I' || v[i] == 'O' || v[i] == 'U')))
            v[j++] = v[i];
    while (v[i])
        v[j++] = v[i++];
    v[j] = 0;
    while (o_ws(v) > w && v[0])
        v[tx_len(v) - 1] = 0;
}
/* a value into w units (as TONIC shows them): without spaces, kHz as K, other units off; then the decimals rounded
 * off; then a short word; then cut. The knob's popup shows it whole. */
static void o_fitv(char *v, int w)
{
    char t[24];
    int i, j = 0, k;
    if (o_ws(v) <= w)
        return;
    for (i = 0; v[i] && j < 23; i++) {
        if (v[i] == ' ')
            continue;
        if (v[i] == 'k' && v[i + 1] == 'H' && v[i + 2] == 'z') {
            t[j++] = 'K';
            i += 2;
            continue;
        }
        if ((v[i] == 'H' && v[i + 1] == 'z') || (v[i] == 'd' && v[i + 1] == 'B') || (v[i] == 'm' && v[i + 1] == 's') ||
            (v[i] == 'B' && v[i + 1] == 'P' && v[i + 2] == 'M') || (v[i] == 's' && v[i + 1] == 't') ||
            (v[i] == 'o' && v[i + 1] == 'c' && v[i + 2] == 't'))
            break;                                   /* the unit */
        t[j++] = v[i];
    }
    t[j] = 0;
    for (i = 0; i <= j; i++)
        v[i] = t[i];
    for (i = 0; v[i] && o_ws(v) > w; i++)          /* 17.8K -> 18K, -24.0 -> -24 */
        if (v[i] == '.' && v[i + 1] >= '0' && v[i + 1] <= '9') {
            int a = i, up = v[i + 1] >= '5', e = i + 1;
            while (v[e] >= '0' && v[e] <= '9')
                e++;
            k = 0;                                 /* the fraction out */
            do
                v[i + k] = v[e + k];
            while (v[e + k++]);
            while (up && a > 0) {                  /* rounded up, carrying */
                a--;
                if (v[a] < '0' || v[a] > '9') {
                    int n = tx_len(v);
                    for (k = n; k > a; k--)
                        v[k + 1] = v[k];
                    v[a + 1] = '1';
                    up = 0;
                } else if (v[a] == '9')
                    v[a] = '0';
                else {
                    v[a]++;
                    up = 0;
                }
            }
            if (up) {
                int n = tx_len(v);
                for (k = n; k >= 0; k--)
                    v[k + 1] = v[k];
                v[0] = '1';
            }
            break;
        }
    o_fitw(v, w);
}
/* a figure with leading zeros (the data sheet's numbering: 01, 007) */
static void o_num(char *b, int v, int digits)
{
    int i;
    for (i = digits - 1; i >= 0; i--, v /= 10)
        b[i] = (char)('0' + v % 10);
    b[digits] = 0;
}
static void o_clear(void)
{
    memset(hb, 0, sizeof hb);
    memset(hc, 0x11, sizeof hc);
    o_ink = K_FG;
}
/* the picture to the LCD: only the bands of 24 rows whose pixels or colours changed */
static void o_send(void)
{
    uint16_t sp[NK];
    int b, k;
    for (k = 0; k < NK; k++)
        sp[k] = swap16(OLED[k]);
    for (b = 0; b < 10; b++) {
        uint32_t h = 2166136261u;
        int y, x;
        const uint8_t *p = hb[b * 24], *q = hc[b * 6];
        for (k = 0; k < 24 * (HW / 8); k++)
            h = (h ^ p[k]) * 16777619u;
        for (k = 0; k < 6 * (HW / 8); k++)
            h = (h ^ q[k]) * 16777619u;
        if (ob_valid && h == band_sum[b])
            continue;
        band_sum[b] = h;
        cv_begin(240, 24, C_BLACK);
        for (y = 0; y < 24; y++) {
            const uint8_t *row = hb[b * 24 + y], *cr = hc[(b * 24 + y) >> 2];
            uint16_t *o = cv_px + (uint32_t)y * 240u;
            for (x = 0; x < HW; x += 8) {
                uint8_t bits = row[x >> 3], cc = cr[x >> 3];
                uint16_t c0 = sp[cc >> 4], c1 = sp[cc & 15], bg = sp[K_BG];
                o[x] = bits & 0x80 ? c0 : bg; o[x + 1] = bits & 0x40 ? c0 : bg;
                o[x + 2] = bits & 0x20 ? c0 : bg; o[x + 3] = bits & 0x10 ? c0 : bg;
                o[x + 4] = bits & 0x08 ? c1 : bg; o[x + 5] = bits & 0x04 ? c1 : bg;
                o[x + 6] = bits & 0x02 ? c1 : bg; o[x + 7] = bits & 0x01 ? c1 : bg;
            }
        }
        cv_blit(0, (uint32_t)b * 24u);
    }
    ob_valid = 1;
}
