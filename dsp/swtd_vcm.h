/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SWTD AUDIO) */
/* VCM - Voice Component Modeling: every voice of a polysynth its own small, fixed character, as on an instrument
 * built from parts (each voice card's oscillator a few cents off, its filter a little brighter or darker, its
 * envelopes a shade quicker or slower, its VCA a little louder or quieter). Not a random wander (that is DRIFT): a
 * voice keeps its card for good - the same every time the plugin opens, the same on every computer.
 *
 * Plain C, header only: for C engines and C++ alike. Use:
 *
 *     swtd_vcm_card_t vcm[NVOICE][NPART];                          (NPART: oscillators/layers per voice, 1 if none)
 *     uint32_t seed = swtd_vcm_seed("dr34mless");                   (each synth its own set of cards)
 *     swtd_vcm_make(&vcm[0][0], NVOICE, NPART, seed, amount);      (amount 0..1 = the VCM control; 0: all neutral)
 *
 * again whenever the amount changes (cheap), then for voice v, part p:
 *     pitch      + vcm[v][p].cents          cents
 *     cutoff     + vcm[v][p].cutoff         octaves (a second filter: .cutoff2)
 *     resonance  + vcm[v][p].reso           of a 0..1 control
 *     env times  * vcm[v][p].env            (or the time step / env: the envelope runs that much faster)
 *     level      * vcm[v][p].level          (linear gain)
 *
 * At amount 1 (100 %) a card is still within what a well-kept vintage instrument shows: about +-7 cents, +-0.2
 * octave of cutoff, +-18 % envelope time, +-1.5 dB. Across the voices each deviation averages to zero, so the
 * instrument as a whole stays in tune and keeps its brightness and level. */
#ifndef SWTD_VCM_H
#define SWTD_VCM_H
#include <math.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float cents;      /* pitch, cents */
    float cutoff;     /* the (first) filter's cutoff, octaves */
    float cutoff2;    /* a second filter's, octaves */
    float reso;       /* resonance, added to a 0..1 control */
    float env;        /* envelope times: x this */
    float level;      /* gain: x this */
} swtd_vcm_card_t;

#define SWTD_VCM_CENTS 7.0f
#define SWTD_VCM_CUTOFF 0.2f
#define SWTD_VCM_RESO 0.05f
#define SWTD_VCM_ENV 0.18f
#define SWTD_VCM_LEVEL_DB 1.5f
#define SWTD_VCM_MAXCARDS 64

/* a synth's own seed, from its name (FNV-1a) */
static inline uint32_t swtd_vcm_seed(const char *name)
{
    uint32_t h = 2166136261u;
    for (; name && *name; name++) { h ^= (uint8_t)*name; h *= 16777619u; }
    return h;
}

/* -1..1, the same for (seed, card, what) every time; the sum of two, so most cards sit near the middle */
static inline float swtd_vcm_dev(uint32_t seed, int card, int what)
{
    float s = 0.0f;
    for (int k = 0; k < 2; k++) {
        uint32_t x = seed ^ ((uint32_t)card * 0x9E3779B1u) ^ ((uint32_t)(what * 2 + k + 1) * 0x85EBCA77u);
        x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
        s += (float)(x >> 8) / 16777216.0f;
    }
    return s - 1.0f;
}

/* fills nvoice x npart cards (row by row: voice v's part p at [v * npart + p]) for the amount 0..1 */
static inline void swtd_vcm_make(swtd_vcm_card_t *cards, int nvoice, int npart, uint32_t seed, float amount)
{
    enum { W_CENTS, W_CUT, W_CUT2, W_RESO, W_ENV, W_LEVEL, W_N };
    int n = nvoice * npart;
    if (n <= 0) return;
    if (n > SWTD_VCM_MAXCARDS) n = SWTD_VCM_MAXCARDS;
    if (amount < 0.0f) amount = 0.0f;
    if (amount > 1.0f) amount = 1.0f;
    float d[SWTD_VCM_MAXCARDS][W_N], mean[W_N] = { 0 };
    for (int c = 0; c < n; c++)
        for (int w = 0; w < W_N; w++) { d[c][w] = swtd_vcm_dev(seed, c, w); mean[w] += d[c][w] / (float)n; }
    for (int c = 0; c < n; c++) {
        float *x = d[c];
        for (int w = 0; w < W_N; w++) x[w] = n > 1 ? x[w] - mean[w] : 0.0f;
        swtd_vcm_card_t *k = &cards[c];
        k->cents = x[W_CENTS] * SWTD_VCM_CENTS * amount;
        k->cutoff = x[W_CUT] * SWTD_VCM_CUTOFF * amount;
        k->cutoff2 = x[W_CUT2] * SWTD_VCM_CUTOFF * amount;
        k->reso = x[W_RESO] * SWTD_VCM_RESO * amount;
        k->env = 1.0f + x[W_ENV] * SWTD_VCM_ENV * amount;
        k->level = powf(10.0f, x[W_LEVEL] * SWTD_VCM_LEVEL_DB * amount / 20.0f);
    }
}

#ifdef __cplusplus
}
#endif
#endif
