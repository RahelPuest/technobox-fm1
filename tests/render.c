/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* render KIT BARS SR OUT.wav [OUT.f32]: a project played from the start for BARS bars, in 128-frame blocks
 * (as the AudioWorklet does), written as 16-bit WAV and optionally raw float (the parity test's reference).
 * Prints the peak, the RMS and an FNV-1a hash of the float samples. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/tb_engine.h"

static tb_engine_t E;

static void w32(FILE *f, uint32_t v) { fputc((int)(v & 255), f); fputc((int)(v >> 8 & 255), f); fputc((int)(v >> 16 & 255), f); fputc((int)(v >> 24), f); }
static void w16(FILE *f, uint32_t v) { fputc((int)(v & 255), f); fputc((int)(v >> 8 & 255), f); }

int main(int argc, char **argv)
{
    FILE *f, *raw = 0;
    char *txt;
    long sz;
    int bars, err;
    float sr, l[128], r[128], peak = 0.0f;
    uint32_t frames, done = 0, i, h = 2166136261u;
    double acc = 0.0;
    if (argc < 5) {
        fprintf(stderr, "usage: render KIT BARS SR OUT.wav [OUT.f32]\n");
        return 2;
    }
    f = fopen(argv[1], "rb");
    if (!f)
        return perror(argv[1]), 1;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    txt = malloc((size_t)sz + 1);
    sz = (long)fread(txt, 1, (size_t)sz, f);
    fclose(f);
    bars = atoi(argv[2]);
    sr = (float)atof(argv[3]);
    tb_engine_init(&E, sr);
    err = tb_project_parse(&E, txt, (uint32_t)sz);
    if (err) {
        fprintf(stderr, "%s: error on line %d\n", argv[1], err);
        return 1;
    }
    tb_cmd(&E, C_LOAD, 0, 0, 0);
    tb_cmd(&E, C_PLAY, 0, 0, 0);
    frames = (uint32_t)((float)bars * 16.0f * sr * 60.0f / (E.stage->g[G_TEMPO - TB_G0] * 4.0f));
    f = fopen(argv[4], "wb");
    if (argc > 5)
        raw = fopen(argv[5], "wb");
    fwrite("RIFF", 1, 4, f);
    w32(f, 36 + frames * 4);
    fwrite("WAVEfmt ", 1, 8, f);
    w32(f, 16);
    w16(f, 1);
    w16(f, 2);
    w32(f, (uint32_t)sr);
    w32(f, (uint32_t)sr * 4);
    w16(f, 4);
    w16(f, 16);
    fwrite("data", 1, 4, f);
    w32(f, frames * 4);
    while (done < frames) {
        uint32_t n = frames - done > 128 ? 128 : frames - done;
        tb_engine_render(&E, l, r, n);
        for (i = 0; i < n; i++) {
            int32_t a = (int32_t)lrintf(l[i] * 32767.0f), b = (int32_t)lrintf(r[i] * 32767.0f);
            uint32_t bits;
            w16(f, (uint32_t)(int16_t)a & 0xFFFF);
            w16(f, (uint32_t)(int16_t)b & 0xFFFF);
            memcpy(&bits, &l[i], 4);
            h = (h ^ bits) * 16777619u;
            memcpy(&bits, &r[i], 4);
            h = (h ^ bits) * 16777619u;
            if (fabsf(l[i]) > peak)
                peak = fabsf(l[i]);
            acc += (double)l[i] * l[i];
            if (raw) {
                fwrite(&l[i], 4, 1, raw);
                fwrite(&r[i], 4, 1, raw);
            }
        }
        done += n;
    }
    fclose(f);
    if (raw)
        fclose(raw);
    printf("%s: %u frames, peak %.3f, rms %.4f, nan %u, hash %08x\n", argv[1], frames, (double)peak,
           sqrt(acc / frames), E.nan_count, h);
    return E.nan_count ? 1 : 0;
}
