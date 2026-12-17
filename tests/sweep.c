/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* Every knob, one at a time, turned while a chord plays - scratching, whistling, broken numbers.
 *   - SCRATCH: the knob turned from one end to the other in half a second, set every 64 samples (a DAW's automation,
 *     a mouse) and again every 4 samples (smooth). Zipper noise is highs the steps add: the stepped turn's highs over
 *     the smooth turn's. More than 1.5 dB scratches (a pitch knob only drifts the phases: no highs added).
 *   - WHISTLE: the knob held at five places; its highs against the brightest the patch may honestly be (the filter
 *     wide open, no resonance). More than 6 dB over that is a whistle (aliasing, a resonance that screams).
 *   - BROKEN: NaN / inf anywhere, or a peak past the -3 dBFS guard.
 *   cc -O2 -o sweep sweep.c ../dsp/gemein.c ../dsp/params.c ../dsp/params_data.c ../dsp/presets.c -lm && ./sweep */
#include "../dsp/gemein.h"
#include "../dsp/presets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SR 48000
#define BLK 64
static float base[SG_NPARAM];

static sg_t *start(int preset)
{
    sg_t *u = sg_new(SR);
    sg_legacy_values(preset, base);
    for (int p = 0; p < SG_NPARAM; p++) sg_param(u, p, base[p]);
    sg_set_rate(u, SR);
    static const int CH[3] = { 48, 55, 64 };
    for (int k = 0; k < 3; k++) sg_note_on(u, CH[k], 0.8f);
    static float l[4800], r[4800];
    for (int i = 0; i < 10; i++) sg_render(u, l, r, 4800);   /* (a second to settle: attacks, LFOs) */
    return u;
}
/* the highs: a 4th difference (about +24 dB an octave), as energy */
static double highs(const float *x, int n)
{
    double s = 0;
    for (int i = 4; i < n; i++) { float d = x[i] - 4 * x[i - 1] + 6 * x[i - 2] - 4 * x[i - 3] + x[i - 4]; s += d * d; }
    return s + 1e-20;
}
static double energy(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += x[i] * x[i]; return s + 1e-20; }

int main(int argc, char **argv)
{
    int preset = argc > 1 ? atoi(argv[1]) : 0, bad = 0;
    const int N = SR / 2;                   /* the turn: half a second */
    float *a = malloc(sizeof(float) * N), *b = malloc(sizeof(float) * N), *ar = malloc(sizeof(float) * N), *br = malloc(sizeof(float) * N);
    float *d = malloc(sizeof(float) * N);
    printf("SUPER GEMEIN, every knob turned (performance %d)\n", preset);
    for (int p = 0; p < SG_NPARAM; p++) {
        const sg_param_t *in = sg_param_info(p);
        if (!in || (in->kind != PK_KNOB && in->kind != PK_BIPOLAR)) continue;
        if (p >= MP_COUNT && p < 2 * MP_COUNT) continue;   /* (LOWER: the same knobs as UPPER) */
        char name[64]; snprintf(name, sizeof name, "%s%s", p < 2 * MP_COUNT ? (p < MP_COUNT ? "U " : "L ") : "", in->name);
        /* SCRATCH */
        sg_t *s1 = start(preset), *s2 = start(preset);
        for (int i = 0; i < N; i += BLK) {
            sg_param(s1, p, (float)i / (float)N);
            sg_render(s1, a + i, ar + i, BLK);
            for (int j = 0; j < BLK; j += 4) { sg_param(s2, p, (float)(i + j) / (float)N); sg_render(s2, b + i + j, br + i + j, 4); }
        }
        double zip = 10 * log10((highs(a, N) + highs(ar, N)) / (highs(b, N) + highs(br, N)));
        (void)d;
        int nan = 0; float pk = 0;
        for (int i = 0; i < N; i++) { if (!isfinite(a[i]) || !isfinite(ar[i])) nan++; pk = fmaxf(pk, fmaxf(fabsf(a[i]), fabsf(ar[i]))); }
        sg_free(s1); sg_free(s2);
        /* WHISTLE: five places against the default */
        double ref = 0, worstJ = -99; float worstV = 0;
        for (int k = -1; k < 5; k++) {
            sg_t *u = start(preset);
            float v = k < 0 ? base[p] : (float)k / 4.0f;
            if (k < 0) { sg_param(u, MP_LPF, 1.0f); sg_param(u, MP_RES, 0.0f); }   /* (the honest brightest) */
            else sg_param(u, p, v);
            sg_render(u, a, ar, N / 4);           /* (settle) */
            sg_render(u, a, ar, N / 2);
            for (int i = 0; i < N / 2; i++) { if (!isfinite(a[i])) nan++; pk = fmaxf(pk, fmaxf(fabsf(a[i]), fabsf(ar[i]))); a[i] += ar[i]; }
            double tot = energy(a, N / 2), hf = highs(a, N / 2) / tot;
            if (k < 0) ref = hf;
            else if (tot > 1e-3 * N / 2 * 0.0 + 1e-4) { double j = 10 * log10(hf / ref); if (j > worstJ) { worstJ = j; worstV = v; } }
            sg_free(u);
        }
        int fz = zip > 1.5, fw = worstJ > 6.0, fb = nan > 0 || pk > 0.75f;
        if (fz || fw || fb || argc > 2)
            printf("  %-24s scratch %6.1f dB%s  whistle %+5.1f dB at %.2f%s  peak %.2f%s\n", name, zip, fz ? " (!)" : "    ", worstJ, worstV,
                   fw ? " (!)" : "    ", pk, fb ? (nan ? "  NaN!" : "  (!)") : "");
        bad += fz + fw + fb;
    }
    printf("%d problems\n", bad);
    return bad ? 1 : 0;
}
