/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The engine's tests: every factory performance played (a chord, a phrase, a held note), checked for silence, clipping,
 * NaNs and its CPU; the filter's self-oscillation follows the cutoff; DUAL, SPLIT and SINGLE send the notes where
 * they belong; binaural voices differ left and right; the sequencer records and plays back; a fuzz of random patches.
 * Each sound written as a WAV (tests/out) to listen to.
 *   cc -O2 -o demo demo.c ../dsp/gemein.c ../dsp/params.c ../dsp/params_data.c ../dsp/presets.c -lm  */
#include "../dsp/gemein.h"
#include "../dsp/presets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(__x86_64__) || defined(__i386__)
#include <xmmintrin.h>
#include <pmmintrin.h>
#endif

#define SR 48000
static int fails = 0;
static void check(int ok, const char *what) { printf("  [%s] %s\n", ok ? " ok " : "FAIL", what); if (!ok) fails++; }

static void wav(const char *path, const float *l, const float *r, int n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    int bytes = n * 4;
    unsigned char h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                            0x80, 0xbb, 0, 0, 0, 0xee, 2, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0 };
    int riff = 36 + bytes;
    memcpy(h + 4, &riff, 4); memcpy(h + 40, &bytes, 4);
    fwrite(h, 1, 44, f);
    for (int i = 0; i < n; i++) {
        short s[2] = { (short)lrintf(fmaxf(-1, fminf(1, l[i])) * 32767.0f), (short)lrintf(fmaxf(-1, fminf(1, r[i])) * 32767.0f) };
        fwrite(s, 2, 2, f);
    }
    fclose(f);
}

static sg_t *with_preset(int i)
{
    sg_t *u = sg_new(SR);
    float v[SG_NPARAM];
    sg_legacy_values(i, v);
    for (int p = 0; p < SG_NPARAM; p++) sg_param(u, p, v[p]);
    for (int m = 0; m < 2; m++) { sg_seq_t s; sg_legacy_seq(i, m, &s); sg_seq_set(u, m, &s); }
    sg_set_rate(u, SR);
    return u;
}

/* a phrase: a chord, then single notes, then a held low note; 6 s */
static void play(sg_t *u, float *l, float *r, int n)
{
    static const int CH[4] = { 57, 60, 64, 67 }, LINE[8] = { 45, 52, 57, 60, 64, 60, 57, 52 };
    int blk = 128;
    for (int i = 0; i < n; i += blk) {
        int t = i;
        if (t == 0) for (int k = 0; k < 4; k++) sg_note_on(u, CH[k], 0.85f);
        if (t == SR * 3 / 2) for (int k = 0; k < 4; k++) sg_note_off(u, CH[k]);
        for (int k = 0; k < 8; k++) {
            int on = SR * 2 + k * SR / 4;
            if (t == on) sg_note_on(u, LINE[k], 0.6f + 0.05f * (float)k);
            if (t == on + SR / 6) sg_note_off(u, LINE[k]);
        }
        if (t == SR * 4) sg_note_on(u, 48, 0.9f);
        if (t == SR * 5) sg_note_off(u, 48);
        sg_render(u, l + i, r + i, i + blk <= n ? blk : n - i);
    }
}


/* all the voices that sound, both layers */
static int sg_sounding(const sg_t *u)
{
    int notes[SG_VOICES], n = 0;
    for (int l = 0; l < 2; l++)
        for (int k = 0, a = sg_voices(u, l, notes); k < a; k++)
            n += notes[k] >= 0;
    return n;
}

int main(void)
{
    check(SG_NPRESETS == 4 && strcmp(SG_PRESETS[0].name, "INIT PATCH") == 0, "factory: INIT + 3 SIGNATURE");
#if defined(__x86_64__) || defined(__i386__)
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);                    /* (as the plugin runs: denormals flushed) */
    _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
#endif
    const int n = SR * 6;
    float *l = malloc(sizeof(float) * n), *r = malloc(sizeof(float) * n);
    char path[256];
    printf("SUPER GEMEIN: %d factory performances, %d parameters\n", SG_NLEGACY, SG_NPARAM);
    double worst = 0;
    for (int i = 0; i < SG_NLEGACY; i++) {
        sg_t *u = with_preset(i);
        clock_t t0 = clock();
        play(u, l, r, n);
        double cpu = (double)(clock() - t0) / CLOCKS_PER_SEC / 6.0 * 100.0;
        if (cpu > worst) worst = cpu;
        double s = 0, pk = 0; int bad = 0;
        for (int k = 0; k < n; k++) {
            if (!isfinite(l[k]) || !isfinite(r[k])) bad++;
            s += l[k] * l[k] + r[k] * r[k];
            if (fabs(l[k]) > pk) pk = fabs(l[k]);
            if (fabs(r[k]) > pk) pk = fabs(r[k]);
        }
        double rm = sqrt(s / (2.0 * n));
        char what[160];
        snprintf(what, sizeof what, "%-18s rms %.3f peak %.2f cpu %4.1f%%", SG_LEGACY[i].name, rm, pk, cpu);
        check(bad == 0 && (rm > 0.01 || pk > 0.15) && rm < 0.45 && pk < 1.0, what);   /* (a pluck: its peak) */
        snprintf(path, sizeof path, "out/%02d %s.wav", i + 1, SG_LEGACY[i].name);
        for (char *c = path + 4; *c; c++) if (*c == '/') *c = '-';
        wav(path, l, r, n);
        sg_free(u);
    }
    printf("  (the heaviest: %.1f%% of one core)\n", worst);

    /* twenty voices at once, binaural and not: the CPU */
    for (int b = 0; b < 2; b++) {
        sg_t *u = sg_new(SR);
        sg_param(u, PU(MP_SUPER), SU_ON); sg_param(u, PU(MP_DETUNE), 0.5f); sg_param(u, PU(MP_V_BIN), (float)b);
        sg_param(u, PU(MP_MIX), 0.5f);
        for (int k = 0; k < 20; k++) sg_note_on(u, 36 + k * 2, 0.8f);
        clock_t t0 = clock();
        for (int i = 0; i < SR * 2; i += 128) sg_render(u, l + (i % (n - 128)), r + (i % (n - 128)), 128);
        double cpu = (double)(clock() - t0) / CLOCKS_PER_SEC / 2.0 * 100.0;
        char what[120];
        snprintf(what, sizeof what, "%s, every voice playing, SUPER on: %.1f%% of one core", b ? "binaural (10 super voices)" : "20 voices", cpu);
        check(cpu < 60.0, what);
        sg_free(u);
    }

    /* the filter: self-oscillation at the cutoff */
    for (float c = 0.45f; c < 0.75f; c += 0.12f) {
        sg_t *u = sg_new(SR);
        sg_param(u, PU(MP_MIX), 0); sg_param(u, PU(MP_D1_WAVE), W1_SINE); sg_param(u, PU(MP_VCA_LEVEL), 0.0f);
        sg_param(u, PU(MP_VCA_LEVEL), 0.63f);
        sg_param(u, PU(MP_RES), 1); sg_param(u, PU(MP_LPF), c); sg_param(u, PU(MP_KTRK), KT_OFF); sg_param(u, PU(MP_DYN), KT_OFF);
        sg_param(u, PU(MP_D1_RANGE), R1_64);
        sg_note_on(u, 24, 1);
        sg_render(u, l, r, SR);
        int zc = 0;
        for (int k = SR / 2; k < SR - 1; k++) if (l[k] <= 0 && l[k + 1] > 0) zc++;
        float want = 20.0f * powf(1000.0f, c), got = (float)zc * 2.0f;
        char what[120];
        snprintf(what, sizeof what, "the 4-pole self-oscillates at the cutoff: %.0f Hz (LPF %.0f Hz)", got, want);
        check(fabsf(got / want - 1.0f) < 0.15f, what);
        sg_free(u);
    }
    /* the keyboard modes */
    {
        int notes[20];
        sg_t *u = sg_new(SR);
        sg_param(u, P_KEYMODE, KM_SPLIT); sg_param(u, P_SPLIT, 0.5f);       /* C4 */
        sg_note_on(u, 48, 1); sg_note_on(u, 72, 1);
        sg_render(u, l, r, 256);
        int a = sg_voices(u, 0, notes), up = 0, lo = 0;
        for (int k = 0; k < a; k++) if (notes[k] == 72) up = 1; else if (notes[k] == 48) up = -9;
        a = sg_voices(u, 1, notes);
        for (int k = 0; k < a; k++) if (notes[k] == 48) lo = 1;
        check(up == 1 && lo == 1, "SPLIT: C4 and up to UPPER, below it to LOWER");
        sg_free(u);
        u = sg_new(SR);
        sg_param(u, P_KEYMODE, KM_DUAL);
        sg_note_on(u, 60, 1);
        sg_render(u, l, r, 256);
        int c1 = 0, c2 = 0;
        a = sg_voices(u, 0, notes); for (int k = 0; k < a; k++) if (notes[k] == 60) c1++;
        a = sg_voices(u, 1, notes); for (int k = 0; k < a; k++) if (notes[k] == 60) c2++;
        check(c1 == 1 && c2 == 1 && a == 5, "DUAL: both layers, five binaural super voices each");
        sg_free(u);
        u = sg_new(SR);
        sg_param(u, P_LAYER, LY_LOWER);
        sg_note_on(u, 60, 1);
        sg_render(u, l, r, 256);
        a = sg_voices(u, 1, notes); c2 = 0; for (int k = 0; k < a; k++) if (notes[k] == 60) c2++;
        check(c2 == 1 && a == 10, "SINGLE: the chosen layer alone, ten binaural super voices");
        sg_param(u, PL(MP_V_BIN), 0);
        a = sg_voices(u, 1, notes);
        check(a == 20, "SINGLE without BINAURAL: twenty voices");
        sg_free(u);
    }
    /* binaural: the two ears differ (their own oscillators), without it they are the same */
    {
        double d[2];
        for (int b = 0; b < 2; b++) {
            sg_t *u = sg_new(SR);
            sg_param(u, PU(MP_V_BIN), (float)b); sg_param(u, PU(MP_L1_PHASE), 0); sg_param(u, PU(MP_DRIFT), 0);
            sg_note_on(u, 60, 1);
            sg_render(u, l, r, SR / 2);
            double s = 0; for (int k = SR / 4; k < SR / 2; k++) s += (l[k] - r[k]) * (l[k] - r[k]);
            d[b] = sqrt(s / (SR / 4));
            sg_free(u);
        }
        check(d[0] < 1e-5 && d[1] > 0.01, "BINAURAL: a left and a right synth; without it, one");
    }
    /* MPE: a note's own bend (its member channel) moves only that note */
    {
        sg_t *u = sg_new(SR);
        sg_param(u, PU(MP_D1_WAVE), W1_SINE); sg_param(u, PU(MP_V_BIN), 0); sg_param(u, PU(MP_LPF), 1); sg_param(u, PU(MP_KTRK), KT_OFF);
        sg_param(u, PU(MP_MIX), 0); sg_param(u, PU(MP_DRIFT), 0);
        sg_note_on(u, 57, 1);
        sg_note_bend(u, 57, 12.0f);                                  /* A3 + an octave: 440 Hz */
        sg_render(u, l, r, SR);
        int zc = 0; for (int k = SR / 2; k < SR - 1; k++) if (l[k] <= 0 && l[k + 1] > 0) zc++;
        char what[100]; snprintf(what, sizeof what, "MPE: a note bent an octave on its own: %d Hz", zc * 2);
        check(abs(zc * 2 - 440) <= 8, what);
        sg_free(u);
    }
    /* CHIMERA: off, its knobs change nothing; on, each of them sounds, nothing runs away */
    {
        double ref = 0, off = 0;
        for (int pass = 0; pass < 2; pass++) {
            sg_t *u = with_preset(0);
            if (pass) { sg_param(u, P_FOLD, 1); sg_param(u, P_CRUSH, 1); sg_param(u, P_REV, RV_HALL); sg_param(u, P_XRING, 1); }
            sg_note_on(u, 60, 0.8f); sg_note_on(u, 64, 0.8f);
            sg_render(u, l, r, SR);
            double s = 0; for (int k = 0; k < SR; k++) s += l[k] * l[k];
            if (pass) off = s; else ref = s;
            sg_free(u);
        }
        check(fabs(off - ref) < 1e-9 * (ref + 1e-9) + 1e-12, "CHIMERA asleep: its knobs change nothing");
        static const struct { int p; float v; const char *name; } F[] = {
            { P_XFM, 0.8f, "U>L FM" }, { P_XRING, 0.9f, "RING" }, { P_SCAN, 0.6f, "SCAN" }, { P_SCANMOD, 0.9f, "SCAN LFO" },
            { P_FMODE, FMD_LP2, "LP 2" }, { P_FMODE, FMD_BP, "BP" }, { P_FMODE, FMD_HP, "HP" }, { P_FOLD, 1.0f, "FOLD" },
            { P_DIRT, 1.0f, "DIRT" }, { P_CRUSH, 1.0f, "CRUSH" }, { P_REV, RV_PLATE, "PLATE" }, { P_REV, RV_HALL, "HALL" },
            { P_REV, RV_SHIMMER, "SHIMMER" }, { P_PINGPONG, 1, "PING-PONG" } };
        for (unsigned i = 0; i < sizeof F / sizeof F[0]; i++) {
            sg_t *u = with_preset(0);
            sg_param(u, P_KEYMODE, KM_DUAL); sg_param(u, P_CHIMERA, 1); sg_param(u, F[i].p, F[i].v);
            sg_param(u, PU(MP_D1_WAVE), W1_ALT); sg_param(u, P_REVMIX, 0.6f); sg_param(u, P_REVSIZE, 1.0f);
            sg_note_on(u, 48, 1); sg_note_on(u, 60, 0.9f); sg_note_on(u, 67, 0.9f);
            sg_render(u, l, r, SR * 2);
            int bad = 0; double s = 0, pk = 0;
            for (int k = 0; k < SR * 2; k++) { if (!isfinite(l[k]) || !isfinite(r[k])) bad = 1; s += l[k] * l[k]; if (fabs(l[k]) > pk) pk = fabs(l[k]); }
            double rm = sqrt(s / (SR * 2));
            char what[120]; snprintf(what, sizeof what, "CHIMERA %s: rms %.3f, peak %.2f", F[i].name, rm, pk);
            check(!bad && rm > 0.01 && pk < 1.0, what);
            sg_free(u);
        }
        /* the reverb's tail, a second after the keys are let go */
        double tail[2];
        for (int rv = 0; rv < 2; rv++) {
            sg_t *u = with_preset(0);
            sg_param(u, P_CHIMERA, 1); sg_param(u, P_REV, rv ? RV_HALL : RV_OFF); sg_param(u, P_REVMIX, 0.7f); sg_param(u, P_REVSIZE, 1.0f);
            sg_param(u, PU(MP_DL_SEND), 0); sg_param(u, PL(MP_DL_SEND), 0); sg_param(u, PU(MP_E2_R), 0.2f); sg_param(u, PL(MP_E2_R), 0.2f);
            sg_param(u, PU(MP_E2_A), 0); sg_param(u, PL(MP_E2_A), 0);
            sg_note_on(u, 60, 1); sg_render(u, l, r, SR / 2); sg_note_off(u, 60);
            sg_render(u, l, r, SR * 2);
            double s = 0; for (int k = SR; k < SR + SR / 2; k++) s += l[k] * l[k];
            tail[rv] = sqrt(s / (SR / 2));
            sg_free(u);
        }
        char what[100]; snprintf(what, sizeof what, "CHIMERA HALL: a tail after the release (%.4f against %.4f)", tail[1], tail[0]);
        check(tail[1] > 0.005 && tail[1] > tail[0] * 10.0, what);
    }
    /* ENV 2's RELEASE all the way up: the note rings on for seconds after the key (it was cut at a few dozen ms) */
    {
        sg_t *u = sg_new(SR);
        sg_param(u, PU(MP_E2_S), 1.0f); sg_param(u, PU(MP_E2_R), 1.0f);
        static float l[SR], r[SR];
        sg_render(u, l, r, SR / 10);
        sg_note_on(u, 60, 0.8f);
        sg_render(u, l, r, SR / 2);
        sg_note_off(u, 60);
        sg_render(u, l, r, SR);                              /* one second after the key */
        float e = sg_env(u, 0, 1);
        char what[100]; snprintf(what, sizeof what, "ENV 2 RELEASE at max: still %.2f a second after the key", e);
        check(e > 0.5f, what);
        sg_free(u);
    }
    /* RIBBON HOLD: the bend stays when the finger lifts */
    {
        float got[2];
        for (int h = 0; h < 2; h++) {
            sg_t *u = sg_new(SR);
            sg_param(u, PU(MP_D1_WAVE), W1_SINE); sg_param(u, PU(MP_V_BIN), 0); sg_param(u, PU(MP_MIX), 0); sg_param(u, PU(MP_DRIFT), 0);
            sg_param(u, P_RIBHOLD, (float)h);
            sg_note_on(u, 57, 1);
            sg_ribbon(u, 1, 0.2f); sg_render(u, l, r, SR / 10); sg_ribbon(u, 1, 0.2f + 1.0f / 12.0f * 12.0f / 12.0f * 12.0f / 12.0f);
            sg_render(u, l, r, SR); sg_ribbon(u, 0, 0); sg_render(u, l, r, SR * 2);
            int zc = 0; for (int k = SR; k < 2 * SR - 1; k++) if (l[k] <= 0 && l[k + 1] > 0) zc++;
            got[h] = (float)zc;
            sg_free(u);
        }
        char what[100]; snprintf(what, sizeof what, "RIBBON HOLD: let go, the bend stays (%.0f Hz against %.0f Hz)", got[1], got[0]);
        check(got[0] > 200 && got[0] < 240 && got[1] > 225, what);
    }
    /* the SUB: an octave under DDS 1 */
    {
        sg_t *u = sg_new(SR);
        sg_param(u, PU(MP_D2_RANGE), R2_LFO); sg_param(u, PU(MP_D2_MODE), 2); sg_param(u, PU(MP_MIX), 1.0f);
        sg_param(u, PU(MP_V_BIN), 0); sg_param(u, PU(MP_LPF), 1); sg_param(u, PU(MP_KTRK), KT_OFF);
        sg_note_on(u, 57, 1);                                        /* A3: 220 Hz, the sub 110 Hz */
        sg_render(u, l, r, SR);
        int zc = 0; for (int k = SR / 2; k < SR - 1; k++) if (l[k] <= 0 && l[k + 1] > 0) zc++;
        char what[100]; snprintf(what, sizeof what, "the sine SUB an octave down: %d Hz", zc * 2);
        check(abs(zc * 2 - 110) <= 4, what);
        sg_free(u);
    }
    /* the sequencer: two steps recorded, played back from a key (transposed) */
    {
        sg_t *u = sg_new(SR);
        sg_seq_clear(u, 0);
        sg_seq_record(u, 0, 0);
        sg_note_on(u, 60, 1); sg_note_on(u, 64, 1); sg_render(u, l, r, 64); sg_note_off(u, 60); sg_note_off(u, 64);
        sg_note_on(u, 67, 1); sg_render(u, l, r, 64); sg_note_off(u, 67);
        sg_seq_record(u, 0, -1);
        sg_seq_t s; sg_seq_get(u, 0, &s);
        check(s.note[0][0] == 60 && s.note[0][1] == 64 && s.note[1][0] == 67 && s.length == 16, "SEQ REC: a chord and a note in steps 1 and 2");
        s.length = 2; sg_seq_set(u, 0, &s);
        sg_param(u, PU(MP_A_ON), 1); sg_param(u, PU(MP_A_MODE), AM_SEQ);
        sg_render(u, l, r, SR / 4);
        sg_note_on(u, 62, 1);                                        /* D4: up a whole tone */
        int seen66 = 0, seen69 = 0, notes[20];
        for (int t = 0; t < 40; t++) {
            sg_render(u, l, r, SR / 40);
            int a = sg_voices(u, 0, notes);
            for (int k = 0; k < a; k++) { if (notes[k] == 66) seen66 = 1; if (notes[k] == 69) seen69 = 1; }
        }
        check(seen66 && seen69, "SEQ: played back, transposed by the key held");
        sg_free(u);
    }
    /* fuzz: every parameter at random, random notes and transport; nothing may run away */
    {
        unsigned seed = 1;
        int bad = 0;
        for (int it = 0; it < 200 && !bad; it++) {
            sg_t *u = sg_new(44100);
            for (int k = 0; k < 4; k++) {
                for (int p = 0; p < SG_NPARAM; p++) { seed = seed * 1103515245u + 12345u; sg_param(u, p, (float)(seed >> 8) / 16777216.0f * sg_param_max(p)); }
                sg_param(u, P_QUALITY, Q_ECO);
                for (int q = 0; q < 6; q++) { seed = seed * 1103515245u + 12345u; sg_note_on(u, (int)((seed >> 8) % 128), 0.8f); }
                sg_transport(u, (seed & 1) ? 0.0f : 120.0f, (double)((seed >> 4) % 1000) / 10.0, (int)((seed >> 2) & 1));
                sg_ribbon(u, (seed >> 3) & 1, (float)((seed >> 5) % 100) / 100.0f);
                sg_render(u, l, r, 512);
                for (int i = 0; i < 512; i++) if (!isfinite(l[i]) || !isfinite(r[i]) || fabsf(l[i]) > 1.5f) bad = 1;
            }
            sg_free(u);
        }
        check(!bad, "fuzz: 200 random patches, nothing runs away");
    }
    free(l); free(r);
    /* a patch change while keys are held: letting go ends every note (a bug SCH1T had - Phillix, Discord). Compared
       with the same keys on the new patch alone, so a patch that rings on by design does not count */
    {
        static float hl[1024], hr[1024], hv[SG_NPARAM];
        for (int k = 0; k < SG_NLEGACY; k++) {
            int k2 = (k + 1) % SG_NLEGACY;
            double res[2];
            for (int pass = 0; pass < 2; pass++) {
                sg_t *w = sg_new(SR);
                sg_legacy_values(pass ? k2 : k, hv);
                for (int i = 0; i < SG_NPARAM; i++) sg_param(w, i, hv[i]);
                double s2 = 0;
                int total = SR / 10 + (pass ? 0 : SR / 10) + SR / 20 + SR * 12 + SR / 10;
                for (int t = 0, step = 0; t < total; step++) {
                    if (step == 0) { int M = SR / 10; while (M > 0) { int m = M > 1024 ? 1024 : M; sg_render(w, hl, hr, m); M -= m; t += m; } continue; }
                    if (step == 1) { sg_note_on(w, 60, 0.8f); sg_note_on(w, 64, 0.8f); int M = SR / 10; while (M > 0) { int m = M > 1024 ? 1024 : M; sg_render(w, hl, hr, m); M -= m; t += m; } continue; }
                    if (step == 2) {
                        if (!pass) { sg_legacy_values(k2, hv); for (int i = 0; i < SG_NPARAM; i++) sg_param(w, i, hv[i]); }
                        int M = SR / 20; while (M > 0) { int m = M > 1024 ? 1024 : M; sg_render(w, hl, hr, m); M -= m; t += m; }
                        sg_note_off(w, 60); sg_note_off(w, 64);
                        continue;
                    }
                    int m = total - t > 1024 ? 1024 : total - t;
                    sg_render(w, hl, hr, m);
                    t += m;
                    if (t > total - SR / 10)
                        for (int i = 0; i < m; i++) s2 += (double)hl[i] * hl[i] + (double)hr[i] * hr[i];
                }
                res[pass] = sqrt(s2 / (SR / 5));
                sg_free(w);
            }
            double a = res[0], b = res[1];
            char what[160];
            snprintf(what, sizeof what, "patch %d -> %d while keys are held: %.5f rms 12 s after the keys (%.5f without the change)", k, k2, a, b);
            if (a > b * 2.0 + 1e-4) printf("FAIL held %s\n", what);
            check(a <= b * 2.0 + 1e-4, what);
        }
    }
    /* idle: no key, the echoes gone - silence costs (almost) nothing, and a key sounds again at once */
    {
        sg_t *z = sg_new(48000);
        static float l[256], r[256];
        sg_note_on(z, 60, 0.9f);
        for (int i = 0; i < 48000; i += 256) sg_render(z, l, r, 256);
        sg_note_off(z, 60);
        for (int i = 0; i < 48000 * 60; i += 256) sg_render(z, l, r, 256);
        clock_t c0 = clock();
        for (int i = 0; i < 48000 * 10; i += 256) sg_render(z, l, r, 256);
        double idle = (double)(clock() - c0) / CLOCKS_PER_SEC / 10.0 * 100.0;
        sg_note_on(z, 60, 0.9f);
        float pk = 0.0f;
        for (int b = 0; b < 40; b++) { sg_render(z, l, r, 256); for (int i = 0; i < 256; i++) pk = fmaxf(pk, fabsf(l[i])); }
        char what[160];
        snprintf(what, sizeof what, "idle: %.2f %% of one core; a key after a minute of silence: peak %.3f", idle, pk);
        check(idle < 0.5 && pk > 0.01f, what);
        sg_free(z);
    }
    printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    #define NOTE(n_) sg_note_on(w, n_, 0.9f)
    /* crackle and NaN check (as pluginval does): every parameter at random, presets and automation; a NaN fails */
    {
        unsigned seed = 0x1234567u;
        #define RNDU() (seed = seed * 1664525u + 1013904223u, (float)(seed >> 8) / 16777216.0f)
        #define RNDV(p_) (sg_param_info(p_)->count > 1 ? (float)(int)(RNDU() * sg_param_info(p_)->count * 0.999f) : RNDU())
        int nanAt = -1;
        static float fl[64], fr[64], pv[SG_NPARAM];
        for (int it = 0; it < 120; it++) {
            sg_t *w = sg_new(48000.0f);
            sg_legacy_values(it % SG_NLEGACY, pv);
            for (int i = 0; i < SG_NPARAM; i++) sg_param(w, i, it >= 30 ? RNDV(i) : pv[i]);
            NOTE(48); NOTE(55); NOTE(60); NOTE(64);
            for (int b = 0; b < 48000 / 64; b++) {
                if (b > 100 && (b % 4) == 0) { int k = (int)(RNDU() * SG_NPARAM) % SG_NPARAM; sg_param(w, k, RNDV(k)); }
                sg_render(w, fl, fr, 64);
                for (int i = 0; i < 64; i++)
                    if ((!isfinite(fl[i]) || !isfinite(fr[i])) && nanAt < 0) nanAt = it;
            }
            sg_free(w);
        }
        if (nanAt >= 0) { printf("FAIL: fuzz: NaN or infinity (run %d)\n", nanAt); fails++; }
        #undef RNDU
        #undef RNDV
    }
    /* clicks: a switch while a chord sounds (a wave, the effects in and out, a cutoff jump). Measured as the hiss of
       the change (the 2nd difference's energy in 1.3 ms windows) in its first 15 ms against the sound's usual (the
       brighter of before and after, or a quarter of its loudest burst before) - a click stands out */
    {
        struct { const char *what; int p; float from, to; } evs[] = {
            {"DRIVE", PU(MP_DRIVE), 0.0f, 1.0f}, {"CRUSH", P_CRUSH, 0.0f, 1.0f},
            {"WAVE", PU(MP_D1_WAVE), 0.0f, 1.0f},
            {"REVERB IN", P_REVMIX, 0.0f, 0.8f},
            {"REVERB OUT", P_REVMIX, 0.8f, 0.0f},
            {"CUTOFF jump", PU(MP_LPF), 1.0f, 0.5f}
        };
        static float cl[48000], cr[48000], pv[SG_NPARAM];
        float worst = 0.0f;
        const char *worstWhat = "";
        for (unsigned e = 0; e < sizeof evs / sizeof evs[0]; e++) {
            sg_t *w = sg_new(48000.0f);
            sg_legacy_values(0, pv);
            pv[evs[e].p] = evs[e].from;
            for (int i = 0; i < SG_NPARAM; i++) sg_param(w, i, pv[i]);
            NOTE(48); NOTE(55); NOTE(60);
            const int W = 64;
            #define HF(w_) ({ double s_ = 0; for (int i_ = (w_) * W + 2; i_ < ((w_) + 1) * W; i_++) { float a_ = cl[i_] - 2 * cl[i_ - 1] + cl[i_ - 2], b_ = cr[i_] - 2 * cr[i_ - 1] + cr[i_ - 2]; s_ += a_ * a_ + b_ * b_; } s_; })
            for (int k = 0; k < 24000; k += 1000) sg_render(w, cl, cr, 1000);
            sg_render(w, cl, cr, 1777);
            double bef[64]; int nb = 0;
            for (int q = 0; q < 1777 / W; q++) bef[nb++] = HF(q);
            sg_param(w, evs[e].p, evs[e].to);
            sg_render(w, cl, cr, 4800);
            double burst = 0, aft[64]; int na = 0;
            for (int q = 0; q < 720 / W + 1; q++) if (HF(q) > burst) burst = HF(q);
            for (int q = 1440 / W; q < 3840 / W; q++) aft[na++] = HF(q);
            #undef HF
            /* the medians */
            for (int i = 0; i < nb; i++) for (int j = i + 1; j < nb; j++) if (bef[j] < bef[i]) { double t = bef[i]; bef[i] = bef[j]; bef[j] = t; }
            for (int i = 0; i < na; i++) for (int j = i + 1; j < na; j++) if (aft[j] < aft[i]) { double t = aft[i]; aft[i] = aft[j]; aft[j] = t; }
            double usual = (bef[nb / 2] > aft[na / 2] ? bef[nb / 2] : aft[na / 2]) + 1e-9;
            if (bef[nb - 1] / 4 > usual) usual = bef[nb - 1] / 4;
            if (aft[na - 1] / 4 > usual) usual = aft[na - 1] / 4;   /* (a driven wave's own edges, after) */   /* (a sharp low wave has a burst every period: a click must stand out of those) */
            float ratio = (float)(burst / usual);
            printf("  click %-16s %.1f x\n", evs[e].what, ratio);
            if (ratio > worst) { worst = ratio; worstWhat = evs[e].what; }
            sg_free(w);
        }
        printf("  clicks: worst %s %.1f x the sound's usual hiss\n", worstWhat, worst);
        if (worst >= 20.0f) { printf("FAIL: a click: %s, %.1f x the sound's usual hiss\n", worstWhat, worst); fails++; }
    }
    #undef NOTE

    /* VCM: off, the sound is exactly as before; on, the voices differ (and stay the same each time) */
    {
        const int n_ = 24000;
        float *a = malloc(sizeof(float) * n_), *b = malloc(sizeof(float) * n_), *c = malloc(sizeof(float) * n_), *rr = malloc(sizeof(float) * n_);
        for (int k = 0; k < 3; k++) {
            sg_t *w = sg_new(SR);
            
            if (k) sg_vcm(w, 1.0f);
            sg_note_on(w, 60, 0.8f);
            sg_note_on(w, 64, 0.8f);
            sg_note_on(w, 67, 0.8f);
            float *o = k == 0 ? a : k == 1 ? b : c;
            for (int i = 0; i < n_; i += 256) sg_render(w, o + i, rr + i, n_ - i < 256 ? n_ - i : 256);
            sg_free(w);
        }
        double d_on = 0, d_again = 0;
        for (int i = 0; i < n_; i++) { d_on += fabs((double)a[i] - b[i]); d_again += fabs((double)b[i] - c[i]); }
        printf("  VCM: off vs on %.3f, on vs on again %.6f\n", d_on, d_again);
        if (!(d_on > 0.5)) { printf("FAIL: VCM: turning it on changed nothing\n"); fails++; }
        if (!(d_again < 1e-6)) { printf("FAIL: VCM: the same voice sounded different the second time\n"); fails++; }
        free(a); free(b); free(c); free(rr);
    }
    /* VOICE LIMIT: turned down while they sound, the voices above it go; then never more than that, and never silence */
    {
        static float vl[512], vr[512];
        sg_t *w = sg_new(48000);
        for (int k = 0; k < SG_VOICES; k++) sg_note_on(w, 36 + k * 2, 0.8f);
        for (int i = 0; i < 30; i++) sg_render(w, vl, vr, 512);
        const int all = sg_sounding(w);
        sg_voice_limit(w, 3);
        for (int i = 0; i < 1500; i++) sg_render(w, vl, vr, 512);
        const int few = sg_sounding(w);
        printf("  voice limit: %d voices, 3 with the limit at 3: %d\n", all, few);
        check(all > 3 && few >= 1 && few <= 3, "voice limit 3 while more keys sound");
        for (int k = 0; k < SG_VOICES; k++) sg_note_off(w, 36 + k * 2);
        int ok = 1, heard = 1;
        for (int cap = 1; cap <= 5; cap++) {
            sg_voice_limit(w, cap);
            for (int k = 0; k < 9; k++) {
                sg_note_on(w, 40 + k * 3, 0.8f);
                for (int i = 0; i < 6; i++) sg_render(w, vl, vr, 512);
                if (k & 1) sg_note_off(w, 40 + k * 3);
            }
            for (int i = 0; i < 400; i++) sg_render(w, vl, vr, 512);
            if (sg_sounding(w) > cap) { ok = 0; printf("  limit %d: %d voices\n", cap, sg_sounding(w)); }
            float pk = 0;
            for (int i = 0; i < 20; i++) { sg_render(w, vl, vr, 512); for (int s = 0; s < 512; s++) if (!(fabsf(vl[s]) <= pk)) pk = fabsf(vl[s]); }
            if (!(pk > 0.001f && pk < 2.0f)) { heard = 0; printf("  limit %d: peak %f\n", cap, pk); }
            for (int k = 0; k < 9; k++) sg_note_off(w, 40 + k * 3);
        }
        for (int i = 0; i < 400; i++) sg_render(w, vl, vr, 512);
        check(ok, "voice limit 1 .. 5: never more voices");
        check(heard, "voice limit 1 .. 5: always a sound");
        sg_voice_limit(w, SG_VOICES);
        for (int k = 0; k < SG_VOICES; k++) sg_note_on(w, 36 + k * 2, 0.8f);
        for (int i = 0; i < 30; i++) sg_render(w, vl, vr, 512);
        check(sg_sounding(w) == all, "voice limit off again: all the voices are back");
        sg_free(w);
    }
    /* no note rings on: struck again while the pedal holds it, struck twice with one note-off, a DAW's overlap, and
     * keys and pedal at random - after the last key and the pedal are up there is silence, in every key mode */
    {
        static float nl[256], nr[256];
        int worst = 0, kept = 1;
        for (int km = 0; km < 3; km++)
            for (int seed = 0; seed < 24; seed++) {
                sg_t *w = sg_new(48000);
                sg_param(w, P_KEYMODE, (float)km);
                uint32_t rs = 77u + (uint32_t)seed * 7919u;
                int down[128] = { 0 }, ped = 0;
#define RND(k) ((int)((rs = rs * 1664525u + 1013904223u) >> 16) % (k))
#define RUN(k) for (int i_ = 0; i_ < (k); i_++) sg_render(w, nl, nr, 256)
                if (seed == 0) {                                /* the pedal, the same key three times */
                    sg_sustain(w, 1);
                    for (int k = 0; k < 3; k++) { sg_note_on(w, 60, 0.8f); RUN(40); sg_note_off(w, 60); RUN(40); }
                    sg_sustain(w, 0);
                } else if (seed == 1) {                         /* two note-ons, one note-off */
                    sg_note_on(w, 60, 0.8f); sg_note_on(w, 60, 0.8f); RUN(60); sg_note_off(w, 60);
                } else if (seed == 2) {                         /* the next chord's note-on just before the old note-off */
                    sg_note_on(w, 60, 0.8f); RUN(60); sg_note_on(w, 60, 0.8f); sg_note_off(w, 60); RUN(200);
                    if (sg_sounding(w) == 0) kept = 0;
                    sg_note_off(w, 60);
                } else {
                    for (int k = 0; k < 120; k++) {
                        const int n = 48 + RND(12), what = RND(10);
                        if (what == 0) { ped = !ped; sg_sustain(w, ped); }
                        else if (down[n]) { sg_note_off(w, n); down[n] = 0; }
                        else { sg_note_on(w, n, 0.7f); down[n] = 1; }
                        RUN(RND(12));
                    }
                    for (int n = 0; n < 128; n++) if (down[n]) { sg_note_off(w, n); RUN(3); }
                    sg_sustain(w, 0);
                }
                RUN(1500);
                const int left = sg_sounding(w);
                if (left) { printf("  key mode %d, case %d: %d voices ring on\n", km, seed, left); worst++; }
#undef RND
#undef RUN
                sg_free(w);
            }
        check(worst == 0, "every key and the pedal up: no note rings on");
        check(kept, "a DAW's overlap: the new note stays when the old note-off comes");
    }
    return fails ? 1 : 0;
}
