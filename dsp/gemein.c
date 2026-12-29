/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* SUPER GEMEIN's engine (see gemein.h). Each voice: DDS 1 (a centroid and six sisters), DDS 2 (or the SUB), the mixer,
 * DRIVE, the high-pass and the 4-pole low-pass run oversampled; the envelopes, the LFOs, the matrix, portamento, the
 * arpeggiators and the sequencers once a sample at the output rate. A voice with BINAURAL on is two of everything up
 * to the VCA: a left and a right synth, each with its own oscillators, phases, LFO 1 phase and (a hair apart, as on
 * firmware 1.26) its own envelopes.
 *
 * The sound, as the Super Gemini's: digital oscillators, clean and exact (their life comes from SUPER, the stereo
 * field and DRIFT, not from wobble), a warm analogue 4-pole that sings when driven, everything wide. */
#include "swtd_vcm.h"
#include "EnvReach.h"
#include "gemein.h"
#include "curves.h"
#include <math.h>
#include "swtd_out.h"
#include <stdlib.h>
#include <string.h>
#include "../common/swtd_delay.h"

#define PI_F 3.14159265f
#define NV SG_VOICES                    /* voices per layer (SINGLE: all of them; DUAL, SPLIT: ten) */
#define NSUP 7                   /* DDS 1: the centroid and six sisters */
#define NHELD 16
#define WT_N 2048
#define WT_LEVELS 11
#define NALT 32
#define WT_H 256                 /* the alternative waves' harmonics (at the lowest notes) */
#define DL_MAX_S 1.4f            /* the delay's line (1 s and its modulation) */
#define CH_MAX_S 0.03f

/* ------------------------------------------------------------------ helpers --- */
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float tanh_f(float x)
{
    x = clampf(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
static inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
static inline float blamp(float t, float dt)
{
    if (t < dt) { t = t / dt - 1.0f; return -t * t * t / 3.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt + 1.0f; return t * t * t / 3.0f; }
    return 0.0f;
}
static inline uint32_t rnd(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static inline float rndf(uint32_t *s) { return (float)(rnd(s) >> 8) * (2.0f / 16777216.0f) - 1.0f; }
static inline float rnd01(uint32_t *s) { return (float)(rnd(s) >> 8) * (1.0f / 16777216.0f); }
static inline float fexp2(float x)
{
    if (!(x == x)) x = 0.0f;
    x = clampf(x, -60.0f, 60.0f);
    float fl = floorf(x), f = x - fl;
    float p = 1.0f + f * (0.6951786f + f * (0.2261586f + f * 0.0780463f));
    union { float f; int32_t i; } u = { p };
    u.i += (int32_t)fl * (1 << 23);
    return u.f;
}
static inline float sin01(float p)
{
    float x = (p < 0.5f ? p : p - 1.0f) * 2.0f;
    float y = 4.0f * x * (1.0f - fabsf(x));
    return y * (0.775f + 0.225f * fabsf(y));
}
static inline float frac(float x) { return x - floorf(x); }
/* the curves of curves.h, with the fast 2^x (they run for every voice at every sample) */
static inline float f_time(float v) { return 0.001f * fexp2(v * 13.287712f); }
static inline float f_hold(float v) { return v < 0.002f ? 0.0f : 0.001f * fexp2(v * 13.287712f); }
static inline float f_delay(float v) { return v < 0.002f ? 0.0f : 0.004f * fexp2(v * 10.287712f); }
static inline float f_porta(float v) { return v < 0.004f ? 0.0f : 0.004f * fexp2(v * 11.287712f); }
static inline float f_lfo1(float v, int wave)
{
    return wave == L1_HF ? 20.0f * fexp2(v * 9.965784f) : wave == L1_HFTRK ? 0.25f * fexp2(v * 6.0f) : 0.04f * fexp2(v * 12.872675f);
}
static inline float f_lfo2(float v) { return 0.05f * fexp2(v * 9.965784f); }
static inline float f_d2lfo(float v) { return 0.1f * fexp2(v * 9.965784f); }
static inline float f_hpf(float v) { return 12.0f * fexp2(v * 8.643856f); }
static inline float f_lpf_oct(float v) { return 4.321928f + v * 9.965784f; }   /* log2 of uc_lpf */

/* the clock's divisions in beats: the arpeggiator's CLK DIV, LFO 1's and the delay's synced settings */
static const float CDIV[NCD] = { 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f, 2.0f / 3.0f, 1.0f / 3.0f };
static const float L1SYNC[16] = { 32, 16, 8, 4, 2, 1.5f, 4.0f / 3.0f, 1, 0.75f, 2.0f / 3.0f, 0.5f, 0.375f, 1.0f / 3.0f, 0.25f, 0.1875f, 1.0f / 6.0f };
static const float DLSYNC[16] = { 1.0f / 12.0f, 3.0f / 32.0f, 0.125f, 1.0f / 6.0f, 0.1875f, 0.25f, 1.0f / 3.0f, 0.375f, 0.5f, 2.0f / 3.0f,
                                  0.75f, 1.0f, 4.0f / 3.0f, 1.5f, 2.0f, 8.0f / 3.0f };

/* the half-band decimators (polyphase IIR), 2 to 1 */
static const float HB_2[10] = { 0.035572986325f, 0.132792135946f, 0.268223042129f, 0.415490782908f, 0.554392021337f,
                                0.674172987728f, 0.772192382352f, 0.850958174092f, 0.915586680728f, 0.972370292771f };
static const float HB_4[5] = { 0.043751628948f, 0.165966743828f, 0.346406252508f, 0.569034401011f, 0.837719989175f };
typedef struct { float x[10], y[10]; } hb_t;
static inline float hb_down(hb_t *h, const float *c, int nc, float in0, float in1)
{
    float a = in1, b = in0;
    int i = 0;
    for (; i + 1 < nc; i += 2) {
        float t = (a - h->y[i]) * c[i] + h->x[i]; h->x[i] = a; h->y[i] = t; a = t;
        t = (b - h->y[i + 1]) * c[i + 1] + h->x[i + 1]; h->x[i + 1] = b; h->y[i + 1] = t; b = t;
    }
    if (i < nc) { float t = (a - h->y[i]) * c[i] + h->x[i]; h->x[i] = a; h->y[i] = t; a = t; }
    return 0.5f * (a + b);
}

/* ---------------------------------------------------------- the alternative waves --- */
/* 32 single-cycle waves, each drawn once (by its harmonics or as a shape in time), turned into its spectrum and kept
 * as band-limited tables, one per octave: level L keeps the harmonics below 1024 >> L (at most WT_H) */
static float WT[NALT][WT_LEVELS][WT_N + 1];
static int wt_built = 0;
static const char *const ALT_NAMES[NALT] = {
    "VOX A", "VOX O", "ORGAN 1", "ORGAN 2", "BELL", "GLASS", "REED", "BRASS",
    "SYNC 1", "SYNC 2", "FOLD 1", "FOLD 2", "PULSE 10", "PULSE 25", "STEP SAW", "DIGI 1",
    "DIGI 2", "FORMANT", "ODD", "EVEN", "SAW+OCT", "SQR+5TH", "RESO SAW", "RESO SQR",
    "HOLLOW", "CRUSH", "SINE STACK", "STRINGS", "KLANG", "METAL", "NOISE CYCLE", "OCTAVES" };
const char *sg_alt_name(int w) { return w >= 0 && w < NALT ? ALT_NAMES[w] : "?"; }

/* an in-place complex FFT (radix 2); sign -1 forward, +1 inverse (unscaled) */
static void fft(double *re, double *im, int n, int sign)
{
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double a = 2.0 * 3.14159265358979323846 / (double)len * (double)sign;
        double wr = cos(a), wi = sin(a);
        for (int i = 0; i < n; i += len) {
            double cr = 1.0, ci = 0.0;
            for (int k = 0; k < len / 2; k++) {
                int p = i + k, q = i + k + len / 2;
                double xr = re[q] * cr - im[q] * ci, xi = re[q] * ci + im[q] * cr;
                re[q] = re[p] - xr; im[q] = im[p] - xi;
                re[p] += xr; im[p] += xi;
                double nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
}

static double gau(double n, double c, double w) { return exp(-(n - c) * (n - c) / (w * w)); }
static double tfold(double x) { while (x > 1.0 || x < -1.0) x = x > 1.0 ? 2.0 - x : -2.0 - x; return x; }
static double tsaw(double t) { t -= floor(t); return 2.0 * t - 1.0; }
static double tsqr(double t, double w) { t -= floor(t); return t < w ? 1.0 : -1.0; }

/* a wave's spectrum: either from its harmonics (amp, phase) or from its shape in time (8192 points, transformed) */
#define TN 8192
static void alt_spectrum(int w, double *are, double *aim)
{
    static double re[TN], im[TN];
    const double TWO_PI = 6.283185307179586;
    memset(are, 0, sizeof(double) * (WT_H + 1));
    memset(aim, 0, sizeof(double) * (WT_H + 1));
    int additive = 1;
    double amp[WT_H + 1], ph[WT_H + 1];
    memset(amp, 0, sizeof amp); memset(ph, 0, sizeof ph);
    switch (w) {
    case 0: case 1: {                                            /* VOX A, VOX O: a buzz through formants */
        double f1 = w ? 3.2 : 6.5, f2 = w ? 8.0 : 13.0, f3 = w ? 22.0 : 26.0;
        for (int n = 1; n <= WT_H; n++) { amp[n] = (1.0 / n) * (0.25 + 2.6 * gau(n, f1, 2.2) + 1.7 * gau(n, f2, 3.5) + 0.8 * gau(n, f3, 7.0)); ph[n] = 0.3 * n; }
        break;
    }
    case 2: { static const int H[] = { 1, 2, 3, 4, 6, 8 }; static const double A[] = { 1, 0.9, 0.6, 0.55, 0.35, 0.4 };
              for (int i = 0; i < 6; i++) amp[H[i]] = A[i];
              break; }
    case 3: { static const int H[] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 16 }; static const double A[] = { 1, 0.8, 0.7, 0.6, 0.3, 0.5, 0.45, 0.25, 0.3, 0.25 };
              for (int i = 0; i < 10; i++) amp[H[i]] = A[i];
              break; }
    case 4: { static const int H[] = { 1, 3, 5, 7, 9, 12, 15, 19, 24, 31 }; static const double A[] = { 1, 0.6, 0.5, 0.42, 0.36, 0.3, 0.22, 0.16, 0.12, 0.08 };
              for (int i = 0; i < 10; i++) { amp[H[i]] = A[i]; ph[H[i]] = 0.7 * i; } break; }
    case 5: { static const int H[] = { 1, 4, 7, 11, 16, 23, 31, 42 }; static const double A[] = { 1, 0.45, 0.4, 0.33, 0.27, 0.2, 0.13, 0.08 };
              for (int i = 0; i < 8; i++) amp[H[i]] = A[i];
              break; }
    case 6: for (int n = 1; n <= WT_H; n++) amp[n] = ((n & 1) ? 1.0 : 0.1) / pow(n, 0.95) * (n > 20 ? 0.45 : 1.0); break;
    case 7: for (int n = 1; n <= WT_H; n++) amp[n] = (1.0 / n) * (0.6 + 1.4 * gau(n, 5.0, 3.5)); break;
    case 15: for (int n = 1; n <= WT_H; n++) amp[n] = (n == 1 ? 0.8 : 0.0) + (n >= 6 && n <= 22 ? 0.55 / sqrt(n - 4.0) : 0.0) + (n > 22 && n < 64 ? 0.3 / n : 0.0); break;
    case 16: for (int n = 1; n <= WT_H; n++) amp[n] = (n == 1 ? 0.7 : 0.0) + ((n & 1) && n >= 11 && n <= 41 ? 0.45 : 0.0); break;
    case 18: for (int n = 1; n <= WT_H; n += 2) amp[n] = 1.0 / pow(n, 0.7); break;
    case 19: amp[1] = 1.0; for (int n = 2; n <= WT_H; n += 2) amp[n] = 0.9 / pow(n, 0.8); break;
    case 24: amp[1] = 1.0; amp[3] = 0.55; ph[3] = 1.2; amp[5] = 0.12; amp[7] = 0.2; ph[7] = 0.5; break;
    case 26: amp[1] = 1.0; amp[2] = 0.7; amp[4] = 0.5; amp[8] = 0.35; break;
    case 27: for (int n = 1; n <= WT_H; n++) amp[n] = (n % 5 == 0 ? 0.15 : 1.0) / n * (1.0 + 0.4 * sin(n * 0.9)); break;
    case 28: { static const int H[] = { 1, 2, 5, 9, 14, 20, 27 }; for (int i = 0; i < 7; i++) { amp[H[i]] = 1.0 / (1.0 + 0.5 * i); ph[H[i]] = 1.1 * i; } break; }
    case 29: { uint32_t s = 0x6d2b79f5u; for (int n = 1; n <= 96; n++) { float r = rnd01(&s); amp[n] = (r > 0.62f ? 0.6 + 0.4 * rnd01(&s) : 0.0) / pow(n, 0.35); ph[n] = 6.28 * rnd01(&s); } amp[1] = 0.8; break; }
    case 31: for (int n = 1; n <= WT_H; n <<= 1) amp[n] = 1.0; break;
    default: additive = 0; break;
    }
    if (additive) {
        for (int n = 1; n <= WT_H; n++) { are[n] = amp[n] * cos(ph[n]); aim[n] = amp[n] * sin(ph[n]); }
        return;
    }
    /* the shapes in time */
    uint32_t s = 0x1234567u;
    float nz = 0.0f;
    for (int i = 0; i < TN; i++) {
        double t = (double)i / TN, x = 0.0;
        switch (w) {
        case 8: x = tsaw(t * 2.5); break;                                           /* SYNC 1: a saw synced at 2.5 */
        case 9: x = tsaw(t * 3.7) * (1.0 - 0.3 * t); break;                         /* SYNC 2 */
        case 10: x = tfold(1.9 * sin(TWO_PI * t)); break;                           /* FOLD 1 */
        case 11: x = tfold(3.3 * sin(TWO_PI * t) + 0.5 * sin(2 * TWO_PI * t)); break;
        case 12: x = tsqr(t, 0.1); break;
        case 13: x = tsqr(t, 0.25); break;
        case 14: x = floor(t * 8.0) / 3.5 - 1.0; break;                             /* STEP SAW */
        case 17: x = sin(TWO_PI * 7.0 * t) * pow(sin(3.14159265 * t), 2.0); break;  /* FORMANT: a burst */
        case 20: x = tsaw(t) + 0.55 * tsaw(2.0 * t); break;
        case 21: x = tsqr(t, 0.5) + 0.5 * tsqr(3.0 * t, 0.5); break;
        case 22: x = (1.0 - t) * sin(TWO_PI * 9.0 * t) * 0.9 + 0.3 * tsaw(t); break; /* RESO SAW */
        case 23: x = (t < 0.5 ? 1.0 : -1.0) * (0.3 + 0.7 * exp(-6.0 * fmod(t, 0.5)) * cos(TWO_PI * 10.0 * t)); break;
        case 25: x = floor(sin(TWO_PI * t) * 2.5 + 0.5) / 2.5; break;               /* CRUSH */
        case 30: if ((i & 63) == 0) nz = rndf(&s); x = nz; break;                   /* NOISE CYCLE */
        default: x = sin(TWO_PI * t); break;
        }
        re[i] = x; im[i] = 0.0;
    }
    if (w == 30) {                                               /* (the noise cycle smoothed, still a cycle) */
        static double sm[TN];
        for (int i = 0; i < TN; i++) { double acc = 0; for (int k = -24; k <= 24; k++) acc += re[(i + k + TN) % TN]; sm[i] = acc / 49.0; }
        memcpy(re, sm, sizeof sm);
    }
    fft(re, im, TN, -1);
    for (int n = 1; n <= WT_H; n++) { are[n] = re[n] / (TN / 2); aim[n] = im[n] / (TN / 2); }
}

static void wt_build(void)
{
    if (wt_built) return;
    static double sre[WT_H + 1], sim[WT_H + 1], re[WT_N], im[WT_N];
    for (int w = 0; w < NALT; w++) {
        alt_spectrum(w, sre, sim);
        float peak0 = 0.0f;
        for (int L = 0; L < WT_LEVELS; L++) {
            int maxh = 1024 >> L; if (maxh > WT_H) maxh = WT_H;
            memset(re, 0, sizeof re); memset(im, 0, sizeof im);
            for (int n = 1; n <= maxh; n++) {                     /* the positive and the negative frequency */
                re[n] = sre[n] * 0.5; im[n] = sim[n] * 0.5;
                re[WT_N - n] = sre[n] * 0.5; im[WT_N - n] = -sim[n] * 0.5;
            }
            fft(re, im, WT_N, 1);
            float peak = 0.0f;
            for (int i = 0; i < WT_N; i++) { WT[w][L][i] = (float)re[i]; if (fabsf((float)re[i]) > peak) peak = fabsf((float)re[i]); }
            if (L == 0) {
                double ss = 0.0;
                for (int i = 0; i < WT_N; i++) ss += re[i] * re[i];
                float rmsv = (float)sqrt(ss / WT_N);
                peak0 = rmsv > 1e-9f ? rmsv / 0.5f : 1.0f;              /* (as loud as a saw, its RMS 0.58) */
                if (peak / peak0 > 1.7f) peak0 = peak / 1.7f;
            }
            for (int i = 0; i < WT_N; i++) WT[w][L][i] /= peak0;        /* (all levels by level 0's peak: no jumps) */
            WT[w][L][WT_N] = WT[w][L][0];
        }
    }
    wt_built = 1;
}
static inline int wt_level(float dt)
{
    float maxh = 0.5f / (dt > 1e-7f ? dt : 1e-7f);
    int L = 0;
    while (L < WT_LEVELS - 1 && (float)(1024 >> L) > maxh) L++;
    return L;
}
static inline float wt_read(int w, int L, float p)
{
    float x = p * (float)WT_N;
    int i = (int)x;
    if (i >= WT_N) i = WT_N - 1;
    if (i < 0) i = 0;
    float f = x - (float)i;
    const float *t = WT[w][L];
    return t[i] + (t[i + 1] - t[i]) * f;
}

/* ------------------------------------------------------------------- the structures --- */
enum { ES_IDLE, ES_AHOLD, ES_ATTACK, ES_DHOLD, ES_DECAY, ES_SUSTAIN, ES_RELEASE };
typedef struct { int stage; float lvl, t; } env_t;
typedef struct { float y[4], t[4], lpf, hp, hpl, nz, x0; } core_t;

/* a voice's settings for its oscillators, filter and VCA (worked out every few samples; cutoff and VCA every sample) */
typedef struct {
    float dt1, dt2, hfdt, cut, coef, vca, am;
    int lv1;
} sidep_t;
typedef struct {
    int w1, alta, altb, w2, nsis, d2lfo, sub, d2mode, hfto, drive, comp, sides;
    float morph, pw, gc, gs, gsup, ratio[7], xmod, g1, g2, res, fm, hpa[2], xfm, fold;
    int fmode;
    sidep_t s[2];
} vparams_t;
typedef struct {
    vparams_t q;
    float e1a, e1d, e1s, e1r, e2a, e2d, e2s, e2r, ah, dh1, dh2, vrel;
    int loop, e1mode, vsrc, lw, lmode, hf, trig, l2wave, fsrc, d2wave;
    float lrate, ldel, loff[2], gesture, l2rate, l2d, pt, d2hz, drift;
    float cbase[2], fenv, flfo, fl2, lev, vl1, l2vca, gl, gr;
} kstate_t;

/* one side of a voice: a whole synth up to the VCA */
typedef struct {
    float ph1[NSUP], ph2, hph;
    int flip;                            /* the SUB's flip-flop (DDS 1's cycles counted in twos) */
    float o1c, o2, o2raw;                /* DDS 1's centroid, DDS 2's audio (or the SUB), DDS 2's own wave */
    float nlp1, nlp2;
    core_t core;
    env_t e1, e2, eg;
    float lval, lsh, lprev;
    float d2ph, d2val, d2sh;             /* DDS 2 in the LFO range */
    hb_t hb;
    float drift, driftv, tvar;           /* DRIFT's wander; the envelopes' small difference (binaural) */
} side_t;

typedef struct {
    int active, gate, note, age, bin, idx;
    float vel, pitch, target, at, rib;
    float uoff, upan, ugain;
    side_t s[2];
    float lph;                           /* LFO 1's phase (the right side LR PHASE ahead) */
    int ldone;
    float ltime, l2ph, l2raw, l2sh, l2time, l2;
    float out_l, out_r;
    kstate_t k;
    int kc;
    float dlmod, dsend, dfb;             /* the matrix's DELAY TIME, the direct SEND and FEEDBACK (the newest voice) */
    float cvar;                          /* the voice's own cutoff (a tolerance) */
    uint32_t seed;
} voice_t;

typedef struct {
    voice_t v[NV];
    int age;
    int held[NHELD], nheld;
    float hvel[NHELD];
    int hold[128];
    /* the arpeggiator */
    int an[NHELD], nan;
    float avel[NHELD];
    int alatch_fresh, arunning, aidx, agate;
    long astep;
    double appq0;
    double astop_q; int astop_valid;     /* when the last key let go: a chord pressed again within a step goes on rolling */
    int asound[NHELD * 4], nasound;
    /* the sequencer */
    sg_seq_t seq;
    int sidx, sprev_slide, stransp, srun;
    int rec_step, rec_n, rec_note[SG_SEQ_NOTES];
    /* LFO 2's master clock */
    float l2ph, l2raw, l2sh;
    /* the effects */
    float *dl[2];
    int dlen, dw;
    float dtime, ddip, dfbs, dled, dlp[2], dhp[2], wow, wseed;
    int freeze;
    float *ch[2];
    int clen, cw;
    float cph, clp[2], clp2[2];
    float meter, dcx[2], dcy[2];
} layer_t;

typedef struct { uint8_t mask; int8_t note; } route_t;
typedef struct { int src, dst; float *amt; } mxl_t;      /* an active matrix entry */

struct sg {
    int vlimit;                    /* VOICE LIMIT: never more voices than this at once (NV: no limit) */
    swtd_vcm_card_t vcm[2 * NV];   /* VCM: each voice (of both layers) its own small, fixed character */
    float vcm_amt;
    float sr, osr, nlpa;
    int os, offline;
    float p[SG_NPARAM], ps[SG_NPARAM];
    int ps_still;
    swtd_out_t out; float out_sr;        /* the output stage (swtd_out.h: warmth, high guard, limiter) */
    long quiet_n;                          /* samples in a row: no voice, no key, the output under -120 dB */                          /* 1: the smoothed values reached their targets (nothing to smooth) */
    float smooth;
    layer_t layer[2];
    route_t route[128];
    int keyn[128];                       /* how often a key is down: a DAW may start a note again before ending it */
    uint32_t keyclock, keyagain[128];    /* the samples played, and when a key that was down came again */
    int sus, sustained[128];
    float bendv, mw, at, cc74, expr, pat[128];
    int rib_on;
    float rib_pos, rib_pos0, rib_semi, rib_src;
    uint32_t seed;
    float host_bpm;
    double ppq;
    int host_playing;
    /* the matrix's and the direct mappings' active entries, per layer (once a block) */
    int nmx[2], mxs[2][64], mxd[2][64], mxi[2][64];
    int ndr[2], drs[2][SG_NDIRECT], drd[2][SG_NDIRECT], dri[2][SG_NDIRECT];
    int ribmapped[2];
    /* MPE: each note's own bend and slide */
    float nbend[128], nslide[128];
    /* CHIMERA: the upper layer's last sample (into the lower's filter and ring), the reverb, the crusher */
    float xsig, xl[2];
    float *rv;                           /* the reverb's eight lines, one block */
    int rvlen[8], rvw[8], rvoff[8];
    float rvlp[8], rvph, rvhp[2];
    float *ps_buf; int ps_len, ps_w; float ps_ph;   /* (SHIMMER: an octave up, two grains) */
    float crh[2]; int crc;
    float dirt_lp[2];
};

/* ------------------------------------------------------------------ parameters --- */
static void set_os(sg_t *u)
{
    int q = (int)u->p[P_QUALITY];
    int os = q == Q_ECO ? 1 : q == Q_HIGH ? 2 : 4;
    if (u->offline && os < 4) os = 4;
    if (os != u->os) {
        u->os = os;
        u->osr = u->sr * (float)os;
        u->nlpa = 1.0f - expf(-2.0f * PI_F * 15000.0f / u->osr);
        for (int m = 0; m < 2; m++) for (int i = 0; i < NV; i++) for (int s = 0; s < 2; s++) memset(&u->layer[m].v[i].s[s].hb, 0, sizeof(hb_t));
    }
}

void sg_param(sg_t *u, int p, float v)
{
    if (p < 0 || p >= SG_NPARAM) return;
    if (!(v == v)) v = 0.0f;
    const sg_param_t *d = sg_param_info(p);
    v = clampf(v, 0.0f, sg_param_max(p));
    if (d->kind == PK_CHOICE || d->kind == PK_SWITCH) v = floorf(v + 0.5f);
    u->p[p] = v;
    u->ps_still = 0;
    if (d->kind == PK_CHOICE || d->kind == PK_SWITCH) u->ps[p] = v;
    if (p == P_QUALITY) set_os(u);
}
float sg_get(const sg_t *u, int p) { return p >= 0 && p < SG_NPARAM ? u->p[p] : 0.0f; }

static void voice_reset(voice_t *v, int idx, int layer)
{
    memset(v, 0, sizeof *v);
    v->seed = 0x9e3779b9u * (uint32_t)(idx + 1 + layer * 31) + 12345u;
    v->note = -1;
    v->idx = idx;
    for (int s = 0; s < 2; s++) {
        for (int k = 0; k < NSUP; k++) v->s[s].ph1[k] = rnd01(&v->seed);
        v->s[s].tvar = rndf(&v->seed);
        v->s[s].core.nz = rnd01(&v->seed);
    }
    v->cvar = rndf(&v->seed);
    v->lph = rnd01(&v->seed);
}

static void fx_free(layer_t *L)
{
    for (int c = 0; c < 2; c++) { free(L->dl[c]); L->dl[c] = 0; free(L->ch[c]); L->ch[c] = 0; }
}
static void fx_alloc(layer_t *L, float sr)
{
    fx_free(L);
    L->dlen = (int)(DL_MAX_S * sr) + 8;
    L->clen = (int)(CH_MAX_S * sr) + 8;
    for (int c = 0; c < 2; c++) {
        L->dl[c] = (float *)calloc((size_t)L->dlen, sizeof(float));
        L->ch[c] = (float *)calloc((size_t)L->clen, sizeof(float));
    }
    L->dw = L->cw = 0;
    L->dtime = 0.3f * sr; L->ddip = 1.0f;
}
static void fx_clear(layer_t *L)
{
    for (int c = 0; c < 2; c++) {
        if (L->dl[c]) memset(L->dl[c], 0, sizeof(float) * (size_t)L->dlen);
        if (L->ch[c]) memset(L->ch[c], 0, sizeof(float) * (size_t)L->clen);
        L->dlp[c] = L->clp[c] = L->clp2[c] = L->dhp[c] = 0.0f;
    }
}

static void seq_empty(sg_seq_t *s)
{
    memset(s->note, -1, sizeof s->note);
    memset(s->flags, 0, sizeof s->flags);
    s->length = 16;
}

void sg_set_rate(sg_t *u, float sr)
{
    if (!(sr > 1000.0f)) sr = 44100.0f;
    u->sr = sr;
    u->os = 0;
    set_os(u);
    for (int m = 0; m < 2; m++) {
        layer_t *L = &u->layer[m];
        for (int i = 0; i < NV; i++) voice_reset(&L->v[i], i, m);
        L->nheld = L->nan = L->nasound = 0;
        L->arunning = L->agate = 0;
        L->srun = 0;
        L->rec_step = -1;
        memset(L->hold, 0, sizeof L->hold);
        fx_alloc(L, sr);
    }
    memset(u->route, 0, sizeof u->route);
    memset(u->keyn, 0, sizeof u->keyn);
    memset(u->sustained, 0, sizeof u->sustained);
    u->smooth = 1.0f - expf(-1.0f / (0.012f * sr));
    u->ps_still = 0;
    /* CHIMERA's reverb: eight lines up to 170 ms, the shimmer's 100 ms */
    free(u->rv); free(u->ps_buf);
    int ln = (int)(0.17f * sr) + 4;
    u->rv = (float *)calloc((size_t)ln * 8, sizeof(float));
    for (int k = 0; k < 8; k++) { u->rvoff[k] = k * ln; u->rvlen[k] = ln - 2; u->rvw[k] = 0; u->rvlp[k] = 0.0f; }
    u->ps_len = (int)(0.1f * sr) + 4;
    u->ps_buf = (float *)calloc((size_t)u->ps_len, sizeof(float));
    u->ps_w = 0; u->ps_ph = 0.0f;
}

sg_t *sg_new(float sr)
{
    wt_build();
    sg_t *u = (sg_t *)calloc(1, sizeof(sg_t));
    if (!u) return 0;
    u->seed = 0x2545f491u;
    u->cc74 = 0.5f;
    u->expr = 1.0f;
    for (int i = 0; i < 128; i++) u->nslide[i] = 0.5f;
    for (int i = 0; i < SG_NPARAM; i++) { u->p[i] = sg_param_info(i)->def; u->ps[i] = u->p[i]; }
    for (int m = 0; m < 2; m++) { seq_empty(&u->layer[m].seq); u->layer[m].rec_step = -1; }
    sg_set_rate(u, sr);
    u->vlimit = NV;
    swtd_vcm_make(u->vcm, 2 * NV, 1, swtd_vcm_seed("super gemein"), 0.0f);
    return u;
}
void sg_free(sg_t *u)
{
    if (!u) return;
    for (int m = 0; m < 2; m++) fx_free(&u->layer[m]);
    free(u->rv); free(u->ps_buf);
    free(u);
}
void sg_clear_fx(sg_t *u)
{
    for (int m = 0; m < 2; m++) fx_clear(&u->layer[m]);
    if (u->rv) memset(u->rv, 0, sizeof(float) * (size_t)(u->rvoff[7] + u->rvlen[7] + 2));
    if (u->ps_buf) memset(u->ps_buf, 0, sizeof(float) * (size_t)u->ps_len);
    memset(u->rvlp, 0, sizeof u->rvlp);
}
void sg_offline(sg_t *u, int on) { if (u->offline != on) { u->offline = on; set_os(u); } }
void sg_bend(sg_t *u, float v) { u->bendv = clampf(v, -1, 1); }
void sg_modwheel(sg_t *u, float v) { u->mw = clampf(v, 0, 1); }
void sg_pressure(sg_t *u, float v) { u->at = clampf(v, 0, 1); }
void sg_poly_pressure(sg_t *u, int note, float v) { if (note >= 0 && note < 128) u->pat[note] = clampf(v, 0, 1); }
void sg_brightness(sg_t *u, float v) { u->cc74 = clampf(v, 0, 1); }
void sg_expression(sg_t *u, float v) { u->expr = clampf(v, 0, 1); }
void sg_ribbon(sg_t *u, int touched, float pos)
{
    pos = clampf(pos, 0, 1);
    if (touched && !u->rib_on) u->rib_pos0 = pos;          /* (a pitch bend from where the finger lands) */
    u->rib_on = touched;
    if (touched) u->rib_pos = pos;
}
void sg_note_bend(sg_t *u, int note, float semis) { if (note >= 0 && note < 128) u->nbend[note] = clampf(semis, -96.0f, 96.0f); }
void sg_note_slide(sg_t *u, int note, float v) { if (note >= 0 && note < 128) u->nslide[note] = clampf(v, 0, 1); }
void sg_freeze(sg_t *u, int layer, int on)
{
    for (int m = 0; m < 2; m++) if (layer < 0 || layer == m) u->layer[m].freeze = on;
}
void sg_transport(sg_t *u, float bpm, double ppq, int playing)
{
    u->host_bpm = bpm;
    if (playing) u->ppq = ppq;
    u->host_playing = playing;
}

/* -------------------------------------------------------------------------- envelopes --- */
/* 1 - e^-y for a one-pole's step: fexp2's polynomial is off by ~3e-4 next to 1, which capped every slow time (long
 * envelopes, low cutoffs) at a few dozen milliseconds; small steps by their series instead */
static inline float one_minus_exp(float y)
{
    if (y < 0.05f) return y * (1.0f - y * (0.5f - y * (1.0f / 6.0f)));
    return 1.0f - fexp2(-1.442695f * y);
}
static inline float coef(float seconds, float sr) { return one_minus_exp(1.0f / (fmaxf(seconds, 0.0002f) * sr)); }

static void env_gate(env_t *e, int on, float ahold)
{
    if (on) { e->stage = ahold > 0.0f ? ES_AHOLD : ES_ATTACK; e->t = 0; }
    else if (e->stage != ES_IDLE) e->stage = ES_RELEASE;
}
/* an analogue envelope: the attack aims past the top (nearly straight, ending with a snap), the decay and the release
 * fall exponentially; ATTACK HOLD before the attack, DECAY HOLD at the top. LOOP: the attack, the decay hold and the
 * decay repeat from and to the sustain level while the key is held */
static float env_tick(env_t *e, float ah, float a, float dh, float d, float s, float r, int loop, float sr)
{
    switch (e->stage) {
    case ES_AHOLD:
        e->t += 1.0f / sr;
        if (e->t >= ah) e->stage = ES_ATTACK;
        break;
    case ES_ATTACK:
        e->lvl += (1.25f - e->lvl) * coef(a / 1.6f, sr);
        if (e->lvl >= 1.0f) { e->lvl = 1.0f; e->stage = dh > 0.0f ? ES_DHOLD : ES_DECAY; e->t = 0; }
        break;
    case ES_DHOLD:
        e->t += 1.0f / sr;
        if (e->t >= dh) e->stage = ES_DECAY;
        break;
    case ES_DECAY: {
        float target = loop ? s * 0.98f - 0.02f : s;
        e->lvl += (target - e->lvl) * coef(d / 3.2f, sr);
        if (e->lvl < 1e-7f && !loop) e->lvl = 0.0f;
        if (loop) { if (e->lvl <= s + 0.003f) e->stage = ES_ATTACK; }
        else if (fabsf(e->lvl - s) < 0.0003f) e->stage = ES_SUSTAIN;
        break;
    }
    case ES_SUSTAIN:
        e->lvl += (s - e->lvl) * 0.002f;
        if (e->lvl < 1e-7f) e->lvl = 0.0f;                    /* (never a denormal) */
        break;
    case ES_RELEASE:
        e->lvl += (0.0f - e->lvl) * coef(r / 3.2f, sr);
        if (e->lvl < 0.00003f) { e->lvl = 0; e->stage = ES_IDLE; }
        break;
    default: break;
    }
    return e->lvl;
}

/* ------------------------------------------------------------------- the layers' voices --- */
static inline int keymode(const sg_t *u) { return (int)u->p[P_KEYMODE]; }
static inline int binaural(const sg_t *u, int m) { return u->p[PP(m, MP_V_BIN)] > 0.5f; }
static int layer_nv(const sg_t *u, int m)
{
    int n = keymode(u) == KM_SINGLE ? NV : NV / 2;
    /* VOICE LIMIT: shared out between the layers; a key always sounds whole, whatever the limit */
    int lim = keymode(u) == KM_SINGLE ? u->vlimit : m == 0 ? (u->vlimit + 1) / 2 : u->vlimit / 2;
    if (n > lim) n = lim;
    if (binaural(u, m)) n /= 2;
    return n < 1 ? 1 : n;
}

static void voice_start(sg_t *u, int m, int idx, int note, float vel, int legato)
{
    layer_t *L = &u->layer[m];
    voice_t *v = &L->v[idx];
    const float *p = u->p + PP(m, 0);
    int was = v->active && (v->gate || v->s[0].e2.stage != ES_IDLE);
    v->active = 1;
    v->note = note;
    v->target = (float)note;
    if (!was || f_porta(p[MP_PORTA]) <= 0.0f) v->pitch = v->target;
    v->vel = vel;
    v->age = ++L->age;
    v->gate = 1;
    v->bin = binaural(u, m);
    v->kc = 0;                                               /* (its settings worked out at once) */
    if (!legato) {
        float ah = f_hold(p[MP_E1_AH]);
        for (int s = 0; s < 2; s++) {
            side_t *S = &v->s[s];
            env_gate(&S->e1, 1, ah); env_gate(&S->e2, 1, 0); env_gate(&S->eg, 1, 0);
            /* DDS 2 starts its cycle with the note (its phase is what LFO 1's binaural modulation offsets) */
            S->ph2 = 0.0f; S->d2ph = 0.0f; S->flip = 0;
            if ((int)p[MP_SUPER] == SU_HALF) for (int k = 0; k < NSUP; k++) S->ph1[k] = 0.0f;   /* (1/2: in phase) */
            if (!was) { memset(&S->core, 0, sizeof S->core); S->core.nz = rnd01(&v->seed); }
        }
        int lw = (int)p[MP_L1_WAVE], lm = (int)p[MP_L1_MODE];
        if (lw < L1_HF && lm != LM_FREE) { v->lph = 0.0f; v->ldone = 0; }
        v->ltime = 0.0f;
        v->l2time = 0.0f;
        v->l2ph = L->l2ph;                                   /* (LFO 2's voices start in step with the layer's) */
    }
}
static void voice_stop(sg_t *u, int m, int idx)
{
    voice_t *v = &u->layer[m].v[idx];
    v->gate = 0;
    for (int s = 0; s < 2; s++) { env_gate(&v->s[s].e1, 0, 0); env_gate(&v->s[s].e2, 0, 0); env_gate(&v->s[s].eg, 0, 0); }
}

/* UNISON's stacks: U. SIZE 1 and 2 detuned a little, 3 in octaves, 4 the fifth and the octave */
static float stack_off(int usize, int i, int n)
{
    float spread = n > 1 ? ((float)i / (float)(n - 1) - 0.5f) * 0.16f : 0.0f;
    switch (usize) {
    case US_OCT: return (float)((i & 1) * 12) + spread * 0.5f;
    case US_FIFTH: { static const float F[3] = { 0, 7, 12 }; return F[i % 3] + spread * 0.5f; }
    default: return spread;
    }
}
static int stack_size(const sg_t *u, int m)
{
    int nv = layer_nv(u, m), us = (int)u->p[PP(m, MP_V_USIZE)];
    return us == US_HALF ? (nv / 2 > 1 ? nv / 2 : 1) : nv;
}

static int pick_voice(layer_t *L, int nv, int note, const int *taken)
{
    int best = -1, age = 1 << 30;
    for (int i = 0; i < nv; i++) if (!taken[i] && L->v[i].active && L->v[i].note == note && !L->v[i].gate) return i;
    for (int i = 0; i < nv; i++) if (!taken[i] && !L->v[i].active && L->v[i].age < age) { age = L->v[i].age; best = i; }
    if (best >= 0) return best;
    for (int i = 0; i < nv; i++) if (!taken[i] && !L->v[i].gate && L->v[i].age < age) { age = L->v[i].age; best = i; }
    if (best >= 0) return best;
    for (int i = 0; i < nv; i++) if (!taken[i] && L->v[i].age < age) { age = L->v[i].age; best = i; }
    return best;
}

static void mono_play(sg_t *u, int m, int note, float vel, int retrig)
{
    layer_t *L = &u->layer[m];
    int uni = u->p[PP(m, MP_V_UNI)] > 0.5f;
    int n = uni ? stack_size(u, m) : 1, us = (int)u->p[PP(m, MP_V_USIZE)];
    for (int i = 0; i < n; i++) {
        L->v[i].uoff = uni ? stack_off(us, i, n) : 0.0f;
        L->v[i].upan = n > 1 ? ((float)i / (float)(n - 1)) * 2.0f - 1.0f : 0.0f;
        L->v[i].ugain = n > 1 ? 1.1f / sqrtf((float)n) : 1.0f;
        voice_start(u, m, i, note, vel, !retrig && L->v[i].gate);
    }
    for (int i = n; i < NV; i++) if (L->v[i].gate) voice_stop(u, m, i);
}

static void voices_on(sg_t *u, int m, int note, float vel)
{
    layer_t *L = &u->layer[m];
    int vm = (int)u->p[PP(m, MP_V_MODE)];
    if (vm == VM_POLY1 || vm == VM_POLY2) {
        int nv = layer_nv(u, m);
        if (vm == VM_POLY2)                                    /* POLY 2: the overlapping releases cut short */
            for (int i = 0; i < nv; i++) {
                voice_t *v = &L->v[i];
                if (v->active && !v->gate) for (int s = 0; s < 2; s++) { v->s[s].e2.lvl *= 0.35f; v->s[s].eg.lvl *= 0.35f; }
            }
        int uni = u->p[PP(m, MP_V_UNI)] > 0.5f, n = 1;
        if (uni) {                                             /* the stack shared by the notes held */
            int notes = 1;
            for (int k = 0; k < 128; k++) if (k != note && ((u->route[k].mask >> m) & 1)) notes++;
            n = stack_size(u, m) / notes;
            if (n < 1) n = 1;
        }
        int taken[NV] = { 0 }, us = (int)u->p[PP(m, MP_V_USIZE)];
        for (int i = 0; i < n; i++) {
            int b = pick_voice(L, nv, note, taken);
            if (b < 0) break;
            taken[b] = 1;
            L->v[b].uoff = uni ? stack_off(us, i, n) : 0.0f;
            L->v[b].upan = n > 1 ? ((float)i / (float)(n - 1)) * 2.0f - 1.0f : ((b & 1) ? 1.0f : -1.0f);
            L->v[b].ugain = n > 1 ? 1.1f / sqrtf((float)n) : 1.0f;
            voice_start(u, m, b, note, vel, 0);
        }
        return;
    }
    int had = L->nheld > 0;
    for (int i = 0; i < L->nheld; i++) if (L->held[i] == note) { memmove(&L->held[i], &L->held[i + 1], sizeof(int) * (size_t)(L->nheld - i - 1)); memmove(&L->hvel[i], &L->hvel[i + 1], sizeof(float) * (size_t)(L->nheld - i - 1)); L->nheld--; break; }
    if (L->nheld == NHELD) { memmove(&L->held[0], &L->held[1], sizeof(int) * (NHELD - 1)); memmove(&L->hvel[0], &L->hvel[1], sizeof(float) * (NHELD - 1)); L->nheld--; }
    L->held[L->nheld] = note; L->hvel[L->nheld] = vel; L->nheld++;
    mono_play(u, m, note, vel, vm == VM_SOLO || !had);
}
static void voices_off(sg_t *u, int m, int note)
{
    layer_t *L = &u->layer[m];
    int vm = (int)u->p[PP(m, MP_V_MODE)];
    if (vm == VM_POLY1 || vm == VM_POLY2) {
        for (int i = 0; i < NV; i++) if (L->v[i].gate && L->v[i].note == note) voice_stop(u, m, i);
        return;
    }
    int was_last = L->nheld > 0 && L->held[L->nheld - 1] == note, found = 0;
    for (int i = 0; i < L->nheld; i++) if (L->held[i] == note) found = 1;
    if (!found) {                           /* (a key held since before the patch went mono: its poly voice ends) */
        for (int i = 0; i < NV; i++) if (L->v[i].gate && L->v[i].note == note) voice_stop(u, m, i);
        return;
    }
    for (int i = 0; i < L->nheld; i++) if (L->held[i] == note) { memmove(&L->held[i], &L->held[i + 1], sizeof(int) * (size_t)(L->nheld - i - 1)); memmove(&L->hvel[i], &L->hvel[i + 1], sizeof(float) * (size_t)(L->nheld - i - 1)); L->nheld--; break; }
    if (!was_last) return;
    if (L->nheld > 0) mono_play(u, m, L->held[L->nheld - 1], L->hvel[L->nheld - 1], vm == VM_SOLO);
    else for (int i = 0; i < NV; i++) if (L->v[i].gate) voice_stop(u, m, i);
}
/* ------------------------------------------------------- the arpeggiator and the sequencer --- */
static inline int arp_on(const sg_t *u, int m) { return u->p[PP(m, MP_A_ON)] > 0.5f; }
static inline int seq_mode(const sg_t *u, int m) { return (int)u->p[PP(m, MP_A_MODE)] == AM_SEQ; }
static void arp_release_sounding(sg_t *u, int m)
{
    layer_t *L = &u->layer[m];
    for (int i = 0; i < L->nasound; i++) voices_off(u, m, L->asound[i]);
    L->nasound = 0;
    L->agate = 0;
}
static int layer_keys_down(const sg_t *u, int m)
{
    int n = 0;
    for (int k = 0; k < 128; k++) if ((u->route[k].mask >> m) & 1) n++;
    return n;
}

static void layer_key_on(sg_t *u, int m, int note, float vel)
{
    layer_t *L = &u->layer[m];
    if (L->rec_step >= 0) {                                    /* SEQ REC: the chord gathered, heard */
        int have = 0;
        for (int i = 0; i < L->rec_n; i++) if (L->rec_note[i] == note) have = 1;
        if (!have && L->rec_n < SG_SEQ_NOTES) L->rec_note[L->rec_n++] = note;
        voices_on(u, m, note, vel);
        return;
    }
    if (arp_on(u, m)) {
        if (L->alatch_fresh) { L->nan = 0; L->alatch_fresh = 0; }
        if (seq_mode(u, m)) L->stransp = note - 60;            /* (the sequence transposed from middle C) */
        for (int i = 0; i < L->nan; i++) if (L->an[i] == note) return;
        if (L->nan < NHELD) { L->an[L->nan] = note; L->avel[L->nan] = vel; L->nan++; }
        if (!L->arunning) {
            /* keys let go and pressed again within a step (a DAW ending one part and starting the next, a loop, an
               all-notes-off): the arpeggio goes on where it was instead of starting over */
            double divq = CDIV[(int)u->p[PP(m, MP_A_DIV)]];
            int resume = L->astop_valid && u->ppq - L->astop_q >= -1e-9 && u->ppq - L->astop_q < divq;
            L->arunning = 1; L->astop_valid = 0;
            if (!resume) { L->appq0 = u->ppq; L->astep = -1; L->aidx = -1; L->sidx = -1; L->sprev_slide = 0; }
        }
        return;
    }
    /* HOLD with the arpeggiator off: a new chord (no key of this layer down) ends the held one */
    if (layer_keys_down(u, m) <= 1)
        for (int k = 0; k < 128; k++) if (L->hold[k]) { L->hold[k] = 0; voices_off(u, m, k); }
    voices_on(u, m, note, vel);
}
static void layer_key_off(sg_t *u, int m, int note)
{
    layer_t *L = &u->layer[m];
    int hold = u->p[PP(m, MP_HOLD)] > 0.5f;
    if (L->rec_step >= 0) {
        voices_off(u, m, note);
        if (layer_keys_down(u, m) == 0 && L->rec_n > 0) {      /* all keys up: the chord is the step's */
            int s = L->rec_step;
            for (int i = 0; i < SG_SEQ_NOTES; i++) L->seq.note[s][i] = (int8_t)(i < L->rec_n ? L->rec_note[i] : -1);
            L->seq.flags[s] &= (uint8_t)~SQ_REST;
            if (L->seq.length < s + 1) L->seq.length = (int8_t)(s + 1);
            L->rec_step = (s + 1) % SG_SEQ_STEPS;
            L->rec_n = 0;
        }
        return;
    }
    if (arp_on(u, m)) {
        if (hold) { if (layer_keys_down(u, m) == 0) L->alatch_fresh = 1; return; }
        for (int i = 0; i < L->nan; i++) if (L->an[i] == note) { memmove(&L->an[i], &L->an[i + 1], sizeof(int) * (size_t)(L->nan - i - 1)); memmove(&L->avel[i], &L->avel[i + 1], sizeof(float) * (size_t)(L->nan - i - 1)); L->nan--; break; }
        if (L->nan == 0) { arp_release_sounding(u, m); L->arunning = 0; L->astop_q = u->ppq; L->astop_valid = 1; }
        return;
    }
    if (hold) { L->hold[note & 127] = 1; return; }
    voices_off(u, m, note);
}

static int cmpint(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static void arp_tick(sg_t *u, int m, float bpm)
{
    layer_t *L = &u->layer[m];
    const float *p = u->p + PP(m, 0);
    (void)bpm;
    if (!arp_on(u, m)) {
        if (L->nasound) arp_release_sounding(u, m);
        L->nan = 0; L->arunning = 0; L->astop_valid = 0;
        if (p[MP_HOLD] < 0.5f) for (int k = 0; k < 128; k++) if (L->hold[k]) { L->hold[k] = 0; voices_off(u, m, k); }
        return;
    }
    if (!L->arunning || L->nan == 0) { if (L->nasound) arp_release_sounding(u, m); L->sidx = -1; return; }
    double q = u->host_playing ? u->ppq : u->ppq - L->appq0;
    double divq = CDIV[(int)p[MP_A_DIV]];
    static const double SW[5] = { 0.0, 0.08, 0.16, 0.25, 0.33 };
    double sw = SW[(int)p[MP_A_SWING] % 5];
    double pair = 2.0 * divq, base = floor(q / pair), pos = q - base * pair, second = divq * (1.0 + sw);
    long step = (long)base * 2 + (pos >= second ? 1 : 0);
    double in_step = pos >= second ? pos - second : pos, len = pos >= second ? pair - second : second;
    int sq = seq_mode(u, m);
    if (step == L->astep - 1) step = L->astep;      /* (the host's position a hair behind the last block's: no step) */
    if (step != L->astep) {
        L->astep = step;
        if (sq) {
            int n = L->seq.length < 1 ? 1 : L->seq.length > SG_SEQ_STEPS ? SG_SEQ_STEPS : L->seq.length;
            L->sidx = (L->sidx + 1) % n;
            int s = L->sidx, fl = L->seq.flags[s];
            int old[NHELD * 4], nold = L->nasound;
            memcpy(old, L->asound, sizeof(int) * (size_t)nold);
            if (!L->sprev_slide) { arp_release_sounding(u, m); nold = 0; }
            else L->nasound = 0;
            float vel = (fl & SQ_ACCENT) ? 1.0f : 0.72f;
            if (!(fl & SQ_REST))
                for (int k = 0; k < SG_SEQ_NOTES; k++) {
                    int nn = L->seq.note[s][k];
                    if (nn < 0) continue;
                    nn += L->stransp;
                    if (nn < 0 || nn > 127) continue;
                    voices_on(u, m, nn, vel);
                    L->asound[L->nasound++] = nn;
                }
            for (int i = 0; i < nold; i++) {                   /* (a slide: the old notes let go after the new ones) */
                int keep = 0;
                for (int k = 0; k < L->nasound; k++) if (L->asound[k] == old[i]) keep = 1;
                if (!keep) voices_off(u, m, old[i]);
            }
            L->sprev_slide = (fl & SQ_SLIDE) != 0;
            L->agate = 1;
        } else {
            arp_release_sounding(u, m);
            int nb = L->nan, base_n[NHELD];
            memcpy(base_n, L->an, sizeof(int) * (size_t)nb);
            qsort(base_n, (size_t)nb, sizeof(int), cmpint);
            int oct = (int)p[MP_A_RANGE] + 1, mode = (int)p[MP_A_MODE];
            int seqn[NHELD * 4], ns = 0;
            for (int o = 0; o < oct; o++) for (int i = 0; i < nb; i++) seqn[ns++] = base_n[i] + 12 * o;
            float vel = L->avel[L->nan - 1];
            int idx;
            if (mode == AM_RANDOM) idx = (int)(rnd(&u->seed) % (uint32_t)ns);
            else if (mode == AM_UD && ns > 1) {
                int period = 2 * ns - 2;
                L->aidx = (L->aidx + 1) % period;
                idx = L->aidx < ns ? L->aidx : period - L->aidx;
            } else {
                L->aidx = (L->aidx + 1) % ns;
                idx = mode == AM_DOWN ? ns - 1 - L->aidx : L->aidx;
            }
            if (seqn[idx] >= 0 && seqn[idx] <= 127) { voices_on(u, m, seqn[idx], vel); L->asound[L->nasound++] = seqn[idx]; }
            L->agate = 1;
        }
    }
    int slide = sq && L->sidx >= 0 && (L->seq.flags[L->sidx] & SQ_SLIDE);
    if (L->agate && !slide && in_step >= len * 0.5) arp_release_sounding(u, m);
}

/* --------------------------------------------------------------------------- the keys --- */
static void release_key(sg_t *u, int note);
void sg_note_on(sg_t *u, int note, float vel)
{
    if (note < 0 || note > 127) return;
    if (vel <= 0.0f) { sg_note_off(u, note); return; }
    if (u->route[note].mask && u->sustained[note]) {      /* let go, only the pedal holds it: struck again, a new note */
        u->sustained[note] = 0;
        release_key(u, note);
    }
    if (u->route[note].mask) {
        /* the same note again before its end (a DAW's next chord sharing a note, its note-on before the old
           note-off): the key counts twice, and the old note-off later does not cut the new note */
        u->keyn[note]++;
        u->keyagain[note] = u->keyclock;
        return;
    }
    u->keyn[note] = 1;
    u->sustained[note] = 0;
    u->pat[note] = 0.0f;
    int km = keymode(u);
    uint8_t mask = km == KM_DUAL ? 3 : km == KM_SPLIT ? (note >= uc_split(u->p[P_SPLIT]) ? 1 : 2) : ((int)u->p[P_LAYER] ? 2 : 1);
    u->route[note].mask = mask;
    u->route[note].note = (int8_t)note;
    if (mask & 1) layer_key_on(u, 0, note, vel);
    if (mask & 2) layer_key_on(u, 1, note, vel);
}
static void release_key(sg_t *u, int note)
{
    route_t r = u->route[note];
    if (!r.mask) return;
    u->route[note].mask = 0;
    u->keyn[note] = 0;
    if (r.mask & 1) layer_key_off(u, 0, r.note);
    if (r.mask & 2) layer_key_off(u, 1, r.note);
}
void sg_note_off(sg_t *u, int note)
{
    if (note < 0 || note > 127 || !u->route[note].mask) return;
    /* the old note-off, right behind the new note-on: the new note stays. Later it is the key itself let go, however
       often it was struck (a note-on sent twice has one note-off: it must not ring on) */
    if (u->keyn[note] > 1 && u->keyclock - u->keyagain[note] < 1024u) { u->keyn[note]--; return; }
    u->keyn[note] = 1;
    if (u->sustained[note]) return;
    if (u->sus) { u->sustained[note] = 1; return; }
    release_key(u, note);
    /* the last key up: a voice still gated ends too - one started under the patch before a patch change (poly ->
       mono, DUAL -> SINGLE ...), which the new patch's key-up does not reach; HOLD keeps its notes */
    for (int k = 0; k < 128; k++) if (u->route[k].mask) return;
    for (int m = 0; m < 2; m++) {
        if (u->p[PP(m, MP_HOLD)] > 0.5f || u->layer[m].rec_step >= 0) continue;
        for (int i = 0; i < NV; i++) if (u->layer[m].v[i].gate) voice_stop(u, m, i);
    }
}
void sg_voice_limit(sg_t *u, int n)
{
    n = n < 1 ? 1 : n > NV ? NV : n;
    if (n == u->vlimit) return;
    u->vlimit = n;
    for (int m = 0; m < 2; m++)                               /* (turned down while they sound: the voices above it let go) */
        for (int i = layer_nv(u, m); i < NV; i++) if (u->layer[m].v[i].gate) voice_stop(u, m, i);
}
void sg_sustain(sg_t *u, int on)
{
    u->sus = on;
    if (!on) for (int k = 0; k < 128; k++) if (u->sustained[k]) { u->sustained[k] = 0; release_key(u, k); }
}
void sg_all_off(sg_t *u)
{
    u->sus = 0;
    memset(u->sustained, 0, sizeof u->sustained);
    memset(u->route, 0, sizeof u->route);
    memset(u->keyn, 0, sizeof u->keyn);
    for (int m = 0; m < 2; m++) {
        layer_t *L = &u->layer[m];
        if (L->arunning) { L->astop_q = u->ppq; L->astop_valid = 1; }
        L->nheld = L->nan = L->nasound = 0;
        L->arunning = 0; L->agate = 0; L->rec_n = 0;
        memset(L->hold, 0, sizeof L->hold);
        for (int i = 0; i < NV; i++) voice_stop(u, m, i);
    }
}

/* ------------------------------------------------------------------------ the sequencer --- */
void sg_seq_get(const sg_t *u, int m, sg_seq_t *out) { *out = u->layer[m & 1].seq; }
void sg_seq_set(sg_t *u, int m, const sg_seq_t *in)
{
    sg_seq_t s = *in;
    if (s.length < 1) s.length = 1;
    if (s.length > SG_SEQ_STEPS) s.length = SG_SEQ_STEPS;
    for (int i = 0; i < SG_SEQ_STEPS; i++) for (int k = 0; k < SG_SEQ_NOTES; k++) if (s.note[i][k] < -1) s.note[i][k] = -1;
    u->layer[m & 1].seq = s;
}
void sg_seq_record(sg_t *u, int m, int step)
{
    layer_t *L = &u->layer[m & 1];
    L->rec_step = step < 0 ? -1 : step % SG_SEQ_STEPS;
    L->rec_n = 0;
}
int sg_seq_rec_step(const sg_t *u, int m) { return u->layer[m & 1].rec_step; }
int sg_seq_play_step(const sg_t *u, int m)
{
    const layer_t *L = &u->layer[m & 1];
    return arp_on(u, m & 1) && seq_mode(u, m & 1) && L->arunning ? L->sidx : -1;
}
void sg_seq_clear(sg_t *u, int m) { seq_empty(&u->layer[m & 1].seq); }

/* --------------------------------------------------------------------- the filter core --- */
/* the 4-pole: four saturating stages, the resonance fed back from the last. As the SSI chip's: the resonance thins
 * the lows; DRIVE 1 gives them back (its feedback taken through a band-pass) and adds a little warmth, DRIVE 2 drives
 * the input hard */
static inline float core_tick(core_t *c, float x, float a, float k, int comp)
{
    float fb = c->y[3];
    const float kr = k;                                       /* (the RESONANCE knob, 0..1) */
    k *= 4.2f * (1.0f + 1.3f * a);
    c->nz += 0.618034f; if (c->nz > 1.0f) c->nz -= 1.0f;
    x += 2e-5f * c->nz - 1e-5f;                              /* (an analogue noise floor: the resonance starts by itself) */
    float in;
    if (comp) { c->lpf += (fb - c->lpf) * a * 0.2f; in = tanh_f(x * (1.0f + 0.25f * k) - k * (fb - c->lpf)); }
    else in = tanh_f(x * (1.0f + 0.45f * kr) - tanh_f(k * fb * 0.8f) / 0.8f);   /* (warmer: the lows thin less) */
    c->x0 = in;
    /* the first stage a hair lopsided, as a real transistor pair: a little 2nd harmonic, the warmth */
    c->y[0] += a * (in - c->t[0]); c->t[0] = tanh_f(c->y[0] + 0.14f) - tanh_f(0.14f);
    c->y[1] += a * (c->t[0] - c->t[1]); c->t[1] = tanh_f(c->y[1]);
    c->y[2] += a * (c->t[1] - c->t[2]); c->t[2] = tanh_f(c->y[2]);
    c->y[3] += a * (c->t[2] - c->t[3]); c->t[3] = tanh_f(c->y[3]);
    return c->y[3];
}
static inline float core_coef(float hz, float osr)
{
    float w = PI_F * clampf(hz, 8.0f, 0.42f * osr) / osr;
    return 2.0f * w / (1.0f + 2.0f * w);
}

/* ---------------------------------------------------------------------- the oscillators --- */
/* DDS 1's sisters: their detune (a fraction of DETUNE) and their place in the stereo field */
static const float SUP_DET[NSUP] = { 0.0f, -0.110f, 0.107f, -0.063f, 0.062f, -0.019f, 0.021f };

static inline float wave1_base(int w, float p, float dt, float *nlp, uint32_t *seed, float nlpa)
{
    switch (w) {
    case W1_SINE: return sinf(2.0f * PI_F * p);
    case W1_SAW: return 2.0f * p - 1.0f - blep(p, dt);
    case W1_TRI: { float t = 1.0f - 4.0f * fabsf(p - 0.5f); float h = p + 0.5f; h -= floorf(h); return t + 4.0f * dt * (blamp(p, dt) - blamp(h, dt)); }
    case W1_SQUARE: { float q = p + 0.5f; q -= floorf(q); return (p < 0.5f ? 1.0f : -1.0f) + blep(p, dt) - blep(q, dt); }
    default: { float x = rndf(seed); *nlp += (x - *nlp) * nlpa; return *nlp * 1.6f; }
    }
}
/* DDS 1 at phase p: WAVE morphing to the neighbour (SINE > SAW > TRI > SQUARE > NOISE, NOISE darker; ALT: A > B) */
static inline float wave1(int w, int alta, int altb, float p, float dt, float morph, int lv, float *nlp, uint32_t *seed, float nlpa)
{
    if (w == W1_ALT) {
        float a = wt_read(alta, lv, p);
        if (morph < 0.002f) return a;
        return a + (wt_read(altb, lv, p) - a) * morph;
    }
    if (w == W1_NOISE) { float x = rndf(seed); *nlp += (x - *nlp) * nlpa * (1.0f - 0.85f * morph); return *nlp * (1.6f + 2.5f * morph); }
    float a = wave1_base(w, p, dt, nlp, seed, nlpa);
    if (morph < 0.002f) return a;
    float b = w == W1_SQUARE ? wave1_base(W1_NOISE, p, dt, nlp, seed, nlpa) * 0.6f : wave1_base(w + 1, p, dt, nlp, seed, nlpa);
    return a + (b - a) * morph;
}
/* DDS 2 at phase p: its six waves (PULSE with its width) */
static inline float wave2(int w, float p, float dt, float pw, float *nlp, uint32_t *seed, float nlpa)
{
    switch (w) {
    case W2_SINE: return sinf(2.0f * PI_F * p);
    case W2_SAW: return 2.0f * p - 1.0f - blep(p, dt);
    case W2_SQUARE: case W2_PULSE: {
        float w0 = w == W2_SQUARE ? 0.5f : pw;
        float q = p + 1.0f - w0; q -= floorf(q);
        return (p < w0 ? 1.0f : -1.0f) + blep(p, dt) - blep(q, dt) - (2.0f * w0 - 1.0f);
    }
    case W2_TRI: { float t = 1.0f - 4.0f * fabsf(p - 0.5f); float h = p + 0.5f; h -= floorf(h); return t + 4.0f * dt * (blamp(p, dt) - blamp(h, dt)); }
    default: { float x = rndf(seed); *nlp += (x - *nlp) * nlpa; return *nlp * 1.6f; }
    }
}
/* DDS 2 as an LFO (its six waves; the square and the pulse positive, as LFO 1's) */
static inline float lfo2wave(int w, float p, float pw, float *sh, int wrapped, uint32_t *seed)
{
    switch (w) {
    case W2_SINE: return sin01(p);
    case W2_SAW: return 2.0f * p - 1.0f;
    case W2_SQUARE: return p < 0.5f ? 1.0f : 0.0f;
    case W2_TRI: return 1.0f - 4.0f * fabsf(p - 0.5f);
    case W2_NOISE: if (wrapped) *sh = rndf(seed); return *sh;
    default: return p < pw ? 1.0f : 0.0f;
    }
}

/* ---------------------------------------------------------------- one voice, one sample --- */
static const float SUP_W_BIN[NSUP] = { 1.0f, 1.0f, 0.0f, 1.0f, 0.38f, 1.0f, 0.72f };    /* (a sister's weight in one ear) */
static const float SUP_W_MONO[NSUP] = { 1.0f, 0.5f, 0.5f, 0.69f, 0.69f, 0.86f, 0.86f };

static void voice_tick(sg_t *u, voice_t *v, const vparams_t *q, float *ol, float *or_)
{
    int os = u->os;
    float acc[2][4] = { { 0 } };
    float nlpa = u->nlpa;
    const float *wgt = q->sides == 2 ? SUP_W_BIN : SUP_W_MONO;
    for (int sd = 0; sd < q->sides; sd++) {
        side_t *S = &v->s[sd];
        const sidep_t *sp = &q->s[sd];
        for (int s = 0; s < os; s++) {
            /* CROSS MOD: DDS 2 into DDS 1 (exponential); with SYNC the other way round */
            float d1 = sp->dt1, d2 = sp->dt2;
            if (q->xmod > 0.0f) {
                if (q->d2mode == D2_SYNC && !q->d2lfo) d2 = clampf(d2 * fexp2(q->xmod * 4.0f * S->o1c), 1e-6f, 0.45f);
                else d1 = clampf(d1 * fexp2(q->xmod * 4.0f * S->o2raw), 1e-6f, 0.45f);
            }
            /* DDS 1: the centroid and (SUPER) its sisters, each ear its own (binaural), weighted by its place */
            float a;
            int wrapped = 0;
            {
                float x = wave1(q->w1, q->alta, q->altb, S->ph1[0], d1, q->morph, sp->lv1, &S->nlp1, &v->seed, nlpa);
                S->o1c = x;
                a = x * q->gc;
                S->ph1[0] += d1;
                if (S->ph1[0] >= 1.0f) { S->ph1[0] -= 1.0f; wrapped = 1; }
                if (!(S->ph1[0] >= 0.0f && S->ph1[0] < 1.0f)) S->ph1[0] = 0.0f;
            }
            if (q->nsis > 1) {
                float sum = 0.0f;
                for (int k = 1; k < NSUP; k++) {
                    float d = clampf(d1 * q->ratio[k], 1e-6f, 0.45f);
                    sum += wave1(q->w1, q->alta, q->altb, S->ph1[k], d, q->morph, sp->lv1, &S->nlp1, &v->seed, nlpa) * wgt[k];
                    S->ph1[k] += d;
                    if (S->ph1[k] >= 1.0f) S->ph1[k] -= 1.0f;
                    if (!(S->ph1[k] >= 0.0f && S->ph1[k] < 1.0f)) S->ph1[k] = 0.0f;
                }
                a = (a + sum * q->gs) * q->gsup;
            }
            if (wrapped) S->flip ^= 1;
            /* DDS 2, or (in the LFO range) the SUB an octave under DDS 1, locked to its cycles */
            float b = 0.0f;
            if (q->d2lfo) {
                if (q->sub == 1) {
                    float sp2 = (S->ph1[0] + (float)S->flip) * 0.5f, hd = d1 * 0.5f;
                    float qq = sp2 + 0.5f; qq -= floorf(qq);
                    b = (sp2 < 0.5f ? 1.0f : -1.0f) + blep(sp2, hd) - blep(qq, hd);
                } else if (q->sub == 2) b = sinf(PI_F * (S->ph1[0] + (float)S->flip));
            } else {
                if (q->d2mode == D2_SYNC && wrapped) S->ph2 = S->ph1[0] * (d2 / fmaxf(d1, 1e-9f));
                float x = wave2(q->w2, S->ph2, d2, q->pw, &S->nlp2, &v->seed, nlpa);
                S->o2raw = x;
                S->ph2 += d2;
                if (S->ph2 >= 1.0f) S->ph2 -= floorf(S->ph2);
                if (!(S->ph2 >= 0.0f && S->ph2 < 1.0f)) S->ph2 = 0.0f;
                b = q->d2mode == D2_RING ? x * S->o1c * 1.3f : x;     /* RING: DDS 1 carried by DDS 2 */
            }
            S->o2 = b;
            /* LFO 1 at audio rate into a channel */
            if (q->hfto) {
                S->hph += sp->hfdt; if (S->hph >= 1.0f) S->hph -= 1.0f;
                float hf = sin01(S->hph);
                if (q->hfto == 1) a += hf; else b += hf;
            }
            /* the mixer, DRIVE, the high-pass, the 4-pole */
            float x = a * q->g1 + b * q->g2;
            if (q->drive == DR_2) x = tanh_f(x * 2.6f) * 1.15f;
            else if (q->drive == DR_1) x = tanh_f(x * 1.25f) * 0.95f;
            else x *= 0.7f;
            S->core.hpl += (x - S->core.hpl) * q->hpa[sd];
            x -= S->core.hpl;
            if (q->fold > 0.0f) {                              /* CHIMERA's FOLD: a sine folder before the filter */
                float g = 1.0f + q->fold * 5.0f;
                float y0 = sinf(x * g * 1.3f) * 0.85f;
                x += (y0 - x) * fminf(1.0f, q->fold * 2.5f);
            }
            float aa;
            if (q->fm != 0.0f || q->xfm != 0.0f) {
                float cmod = q->fm * 4.0f * (q->d2lfo ? S->d2val : S->o2raw) + q->xfm * 5.0f * u->xsig;
                aa = core_coef(sp->cut * fexp2(clampf(cmod, -8.0f, 8.0f)), u->osr);
            } else aa = sp->coef;
            float y = core_tick(&S->core, x, aa, q->res, q->comp);
            if (q->fmode) {                                    /* CHIMERA's filter modes: the stages mixed (as in the Xpander) */
                const core_t *C = &S->core;
                if (q->fmode == FMD_LP2) y = C->y[1];
                else if (q->fmode == FMD_BP) y = 2.0f * (C->y[0] - C->y[1]) * 1.4f;
                else y = (C->x0 - 2.0f * C->y[0] + C->y[1]) * 0.9f;
            }
            if (sp->am != 0.0f) y *= 1.0f + sp->am * (q->d2lfo ? S->d2val : S->o2raw);
            acc[sd][s] = y * sp->vca;
        }
    }
    float out[2] = { 0.0f, 0.0f };
    for (int c = 0; c < q->sides; c++) {
        side_t *S = &v->s[c];
        if (os == 1) out[c] = acc[c][0];
        else if (os == 2) out[c] = hb_down(&S->hb, HB_2, 10, acc[c][0], acc[c][1]);
        else {
            float a = hb_down(&S->hb, HB_4, 5, acc[c][0], acc[c][1]);
            float b = hb_down(&S->hb, HB_4, 5, acc[c][2], acc[c][3]);
            out[c] = hb_down(&S->hb, HB_2, 10, a, b);
        }
    }
    *ol = out[0]; *or_ = q->sides == 2 ? out[1] : out[0];
}

/* LFO 1's waves: TRI and S&H bipolar, REV SAW and SQUARE positive (0..1) */
static inline float lfo1_wave(int w, float ph, float *sh, int wrapped, uint32_t *seed)
{
    switch (w) {
    case L1_TRI: return 1.0f - 4.0f * fabsf(ph - 0.5f);
    case L1_RSAW: return 1.0f - ph;
    case L1_SH: if (wrapped) *sh = rndf(seed); return *sh;
    case L1_SQUARE: return ph < 0.5f ? 1.0f : 0.0f;
    default: return sin01(ph);
    }
}
static inline float uni01(int w, float x) { return w == L1_TRI || w == L1_SH || w >= L1_HF ? 0.5f + 0.5f * x : x; }

/* the direct mappings: each destination's offset (in the parameter's own 0..1) */
static inline float pd(const float *p, const float *dd, int dest, int param) { return clampf(p[param] + dd[dest], 0.0f, 1.0f); }

/* the voice's slower modulations, every KR samples: the matrix and the direct mappings, the times and the rates, the
 * pitches, the oscillators' and the filter's settings (the envelopes, the LFOs, the cutoff and the VCA run every
 * sample) */
#define KR 8
static const swtd_vcm_card_t *vcard(const sg_t *u, int m, const voice_t *v) { return &u->vcm[m * NV + (int)(v - u->layer[m].v)]; }

static void voice_krate(sg_t *u, int m, voice_t *v, float bpm)
{
    const swtd_vcm_card_t *vk = vcard(u, m, v);
    kstate_t *K = &v->k;
    vparams_t *q = &K->q;
    const float *p = u->ps + PP(m, 0), *pc = u->p + PP(m, 0);
    int bin = v->bin, sides = bin ? 2 : 1;
    float vat = fmaxf(u->at, v->note >= 0 ? u->pat[v->note & 127] : 0.0f);
    v->at += (vat - v->at) * 0.08f;
    /* the matrix's and the direct mappings' sources */
    int e1mode = (int)pc[MP_E1_MODE];
    float e1 = v->s[0].e1.lvl, e1b = e1mode == EM_INV ? -e1 : e1;
    float msrc[SG_NMSRC];
    msrc[MS_DDS2] = (int)pc[MP_D2_RANGE] == R2_LFO ? v->s[0].d2val : v->s[0].o2raw;
    msrc[MS_LFO2] = v->l2raw; msrc[MS_ENV1] = e1b; msrc[MS_VEL] = v->vel; msrc[MS_AT] = v->at; msrc[MS_EXPR] = u->expr;
    msrc[MS_RIBN] = u->rib_src; msrc[MS_NOTE] = ((float)v->note - 60.0f) / 48.0f;
    float md[SG_NMDST] = { 0 }, dd[NDD] = { 0 };
    for (int k = 0; k < u->nmx[m]; k++) md[u->mxd[m][k]] += msrc[u->mxs[m][k]] * uc_bip(p[u->mxi[m][k]]);
    for (int k = 0; k < u->ndr[m]; k++) dd[u->drd[m][k]] += msrc[u->drs[m][k]] * uc_bip(p[u->dri[m][k]]);
    v->dlmod = md[MD_DLTIME];
    v->dsend = dd[DD_DLSEND]; v->dfb = dd[DD_DLFB];
    float drift = p[MP_DRIFT];
    K->drift = drift;
    /* the envelopes' times (ENV 1's KEYTRACK shortening its decay and release up the keys) */
    float kt1 = (int)pc[MP_E1_KTRK] == KT_ON ? 1.0f : (int)pc[MP_E1_KTRK] == KT_HALF ? 0.5f : 0.0f;
    float ktf = fexp2(-kt1 * ((float)v->note - 60.0f) / 12.0f);
    K->e1a = f_time(pd(p, dd, DD_E1A, MP_E1_A)); K->e1d = f_time(p[MP_E1_D]) * ktf * fexp2(md[MD_E1DEC] * 4.0f);
    K->e1r = f_time(pd(p, dd, DD_E1R, MP_E1_R)) * ktf; K->e1s = pd(p, dd, DD_E1S, MP_E1_S);
    K->e2a = f_time(pd(p, dd, DD_E2A, MP_E2_A)); K->e2d = f_time(pd(p, dd, DD_E2D, MP_E2_D)); K->e2s = pd(p, dd, DD_E2S, MP_E2_S);
    K->e2r = f_time(pd(p, dd, DD_E2R, MP_E2_R));
    K->ah = f_hold(p[MP_E1_AH]); K->dh1 = f_hold(p[MP_E1_DH]); K->dh2 = f_hold(p[MP_E2_DH]);
    K->loop = e1mode == EM_LOOP; K->e1mode = e1mode;
    K->vsrc = (int)pc[MP_VCA_SRC];
    K->vrel = K->vsrc == VS_GATEREL ? 0.35f : 0.004f;
    /* LFO 1 */
    int lw = (int)pc[MP_L1_WAVE], lmode = (int)pc[MP_L1_MODE], hf = lw >= L1_HF;
    float rate;
    if (lw == L1_HFTRK) rate = f_lfo1(p[MP_L1_RATE], lw) * 440.0f * fexp2((v->pitch + v->uoff - 69.0f) / 12.0f);
    else if (pc[MP_A_SYNC] > 0.5f && !hf) rate = bpm / 60.0f / L1SYNC[(int)lroundf(p[MP_L1_RATE] * 15.0f)];
    else rate = f_lfo1(p[MP_L1_RATE], lw);
    rate *= fexp2(md[MD_L1RATE] * 4.0f);
    K->lrate = rate; K->lw = lw; K->lmode = lmode; K->hf = hf;
    K->ldel = hf ? 0.0f : f_delay(pd(p, dd, DD_L1DELAY, MP_L1_DELAY));
    float phase = pd(p, dd, DD_L1PHASE, MP_L1_PHASE);
    K->loff[0] = bin ? 0.0f : phase * 0.5f * (float)(v->idx & 1);   /* (SPREAD: the voices' LFOs apart) */
    K->loff[1] = bin ? phase : 0.0f;
    /* LFO 2 */
    int trig = (int)pc[MP_L2_TRIG];
    K->trig = trig;
    K->gesture = trig == LT_TRIG ? u->mw : trig == LT_ATTRIG ? fmaxf(u->mw, v->at) : 1.0f;
    float rgest = trig == LT_ON ? v->at : K->gesture;
    K->l2rate = f_lfo2(pd(p, dd, DD_L2RATE, MP_L2_RATE)) * (1.0f + 4.0f * p[MP_L2_RMOD] * rgest);
    K->l2d = f_delay(pd(p, dd, DD_L2DELAY, MP_L2_DELAY));
    K->l2wave = (int)pc[MP_L2_WAVE];
    K->pt = f_porta(pd(p, dd, DD_PORTA, MP_PORTA));
    /* the pitches (semitones): the bender, LFO 2 and the ribbon to the DEST oscillators; the DDS MODULATOR's to its own */
    int dest = (int)pc[MP_DEST], to1 = dest != TG_DDS2, to2 = dest != TG_DDS1;
    int tg = (int)pc[MP_DM_TGT], tm1 = tg != TG_DDS2, tm2 = tg != TG_DDS1;
    float bendr = trig == LT_ON ? 2.0f : p[MP_BEND_DDS] * 12.0f;
    float bend = u->bendv * bendr + (trig == LT_ON ? v->at * p[MP_BEND_DDS] * 12.0f : 0.0f);
    float base = v->pitch + v->uoff + 12.0f * ((float)(int)pc[MP_OCTAVE] - 2.0f) + uc_transpose(u->p[P_TRANSPOSE])
                 + uc_fine(u->ps[P_FINE]) / 100.0f + uc_semi7(u->ps[P_PDETUNE]) + (m ? uc_semi7(u->ps[P_LDETUNE]) : 0.0f)
                 + (v->note >= 0 ? u->nbend[v->note & 127] : 0.0f) + swtd_vcm_cents(vk, v->note >= 0 ? (float)v->note : 60.0f) * 0.01f;   /* (VCM) */
    float perf = bend + v->rib + v->l2 * p[MP_L2_DDS] * p[MP_L2_DDS] * 12.0f;
    float dml = clampf(p[MP_DM_LFO1] + dd[DD_DMLFO1], 0, 1);
    float pm_e = p[MP_DM_ENV1] * p[MP_DM_ENV1] * 36.0f * e1b;
    q->sides = sides;
    float dtrng1 = 12.0f * (float)((int)pc[MP_D1_RANGE] - R1_8), r2 = (float)(int)pc[MP_D2_RANGE];
    float tune2 = uc_semi7(pd(p, dd, DD_D2TUNE, MP_D2_TUNE));
    q->d2lfo = (int)r2 == R2_LFO;
    q->d2mode = (int)pc[MP_D2_MODE];
    q->sub = q->d2lfo ? q->d2mode : 0;
    K->d2hz = f_d2lfo(pd(p, dd, DD_D2TUNE, MP_D2_TUNE));
    K->d2wave = (int)pc[MP_D2_WAVE];
    for (int s = 0; s < sides; s++) {
        side_t *S = &v->s[s];
        float dr = drift * clampf(S->drift, -1.5f, 1.5f) * 0.22f;
        float pml = dml * dml * 12.0f * S->lval;
        float n1 = base + dtrng1 + (to1 ? perf : 0.0f) + (tm1 ? pml + pm_e : 0.0f) + dr;
        float n2 = base + 12.0f * (r2 - (float)R2_8) + tune2 + (to2 ? perf : 0.0f) + (tm2 ? pml + pm_e : 0.0f) - dr * 0.7f;
        q->s[s].dt1 = clampf(440.0f * fexp2((n1 - 69.0f) / 12.0f) / u->osr, 1e-7f, 0.45f);
        q->s[s].dt2 = clampf(440.0f * fexp2((n2 - 69.0f) / 12.0f) / u->osr, 1e-7f, 0.45f);
        q->s[s].lv1 = wt_level(q->s[s].dt1 * (float)u->os);
    }
    /* PW/DETUNE, PWM/WAVE: by hand, or LFO 1 or ENV 1 moving them */
    int ps = (int)pc[MP_PWM_SRC];
    float e1u = e1mode == EM_INV ? 1.0f - e1 : e1;
    float msrcv = ps == PS_MAN ? 1.0f : ps == PS_LFO1 ? uni01(lw, v->s[0].lval) : e1u;
    float pwm = p[MP_PWM] * msrcv;
    float pwf = pd(p, dd, DD_DETUNE, MP_DETUNE);
    q->morph = clampf(pwm + md[MD_WAVE], 0, 1);
    q->pw = 0.5f - 0.47f * clampf(pwf + pwm + md[MD_WAVE], 0, 1);
    int sup = (int)pc[MP_SUPER];
    q->w1 = (int)pc[MP_D1_WAVE]; q->alta = (int)pc[MP_D1_ALTA]; q->altb = (int)pc[MP_D1_ALTB];
    const int chim = u->p[P_CHIMERA] > 0.5f;
    if (chim && q->w1 == W1_ALT && (u->ps[P_SCAN] > 0.001f || u->ps[P_SCANMOD] > 0.001f)) {
        /* CHIMERA's SCAN: all 32 waves as one table, WAVE A the start, LFO 1 sweeping through them */
        float pos = (float)q->alta + u->ps[P_SCAN] * 31.0f + u->ps[P_SCANMOD] * u->ps[P_SCANMOD] * 16.0f * v->s[0].lval;
        pos = clampf(pos, 0.0f, (float)(NALT - 1) - 0.001f);
        q->alta = (int)pos; q->altb = q->alta + 1; q->morph = pos - (float)q->alta;
    }
    q->fmode = chim ? (int)u->p[P_FMODE] : 0;
    q->fold = chim ? u->ps[P_FOLD] * u->ps[P_FOLD] : 0.0f;
    q->xfm = chim && m == 1 ? u->ps[P_XFM] * u->ps[P_XFM] : 0.0f;
    q->nsis = sup == SU_OFF || q->w1 == W1_NOISE ? 1 : NSUP;
    float det = sup == SU_OFF ? 0.0f : sup == SU_HALF ? pwf * 0.5f : pwf;
    {
        float dp = det > 1e-4f ? fexp2(0.6f * log2f(det)) : 0.0f;   /* (the sisters come in quickly) */
        /* (the swarm fuller: the sisters a little louder against the centroid, spread a little further) */
        q->gc = 1.0f - 0.45f * dp; q->gs = 0.70f * dp;
        q->gsup = 1.0f / (1.0f + 1.3f * det);
        for (int k = 0; k < NSUP; k++) q->ratio[k] = 1.0f + SUP_DET[k] * det * det * 0.70f;
    }
    q->w2 = (int)pc[MP_D2_WAVE];
    q->xmod = q->d2lfo ? 0.0f : clampf(p[MP_XMOD] * p[MP_XMOD] + md[MD_XMOD], 0, 1.5f);
    q->hfto = hf && lmode != LM_FREE ? lmode : 0;
    {
        float hz = lw == L1_HFTRK ? rate : f_lfo1(p[MP_L1_RATE], lw) * fexp2(md[MD_L1RATE] * 4.0f);
        for (int s = 0; s < sides; s++) q->s[s].hfdt = clampf(hz / u->osr, 0, 0.45f);
    }
    /* the mixer: MIX between DDS 1 and DDS 2 (or the SUB) */
    float mix = clampf(p[MP_MIX] + md[MD_MIX], 0, 1);
    q->g1 = cosf(mix * PI_F * 0.5f) * 1.25f;
    q->g2 = sinf(mix * PI_F * 0.5f) * 1.25f;
    if (q->d2lfo && q->sub == 0) q->g2 = 0.0f;                   /* (the LFO range: no audio from DDS 2) */
    /* DYNAMICS: velocity (and the sequencer's accents) to the VCA and the cutoff */
    float dyn = (int)pc[MP_DYN] == KT_ON ? 1.0f : (int)pc[MP_DYN] == KT_HALF ? 0.5f : 0.0f;
    /* the VCF's slow part: LPF, KEYTRACK, the bender, CC 74, DYNAMICS, DRIFT, the tolerances */
    int ktr = (int)pc[MP_KTRK];
    float kt = ktr == KT_ON ? 1.0f : ktr == KT_HALF ? 0.5f : 0.0f;
    K->fsrc = (int)pc[MP_F_SRC];
    K->fenv = pd(p, dd, DD_FENV, MP_F_ENV) * 8.5f + swtd_reach_more(&ENV_REACH, p[MP_F_ENV]);
    float flfo = pd(p, dd, DD_FLFO1, MP_F_LFO1);
    K->flfo = flfo * flfo * 4.0f;
    K->fl2 = p[MP_L2_VCF] * p[MP_L2_VCF] * 5.0f;
    float bendv = u->bendv * p[MP_BEND_VCF] * 6.0f + (trig == LT_ON ? v->at * p[MP_BEND_VCF] * 6.0f : 0.0f);
    for (int s = 0; s < sides; s++) {
        side_t *S = &v->s[s];
        K->cbase[s] = f_lpf_oct(pd(p, dd, DD_LPF, MP_LPF)) + kt * (v->pitch + v->uoff - 60.0f) / 12.0f + bendv
                      + (u->cc74 - 0.5f) * 6.0f + dyn * (v->vel - 0.65f) * 2.4f
                      + (v->note >= 0 ? (u->nslide[v->note & 127] - 0.5f) * 5.0f : 0.0f)
                      + drift * clampf(S->drift, -1.5f, 1.5f) * 0.25f + v->cvar * 0.04f + (s ? 0.012f : -0.012f) * (float)bin + vk->cutoff;
        q->hpa[s] = one_minus_exp(6.2832f * clampf(f_hpf(p[MP_HPF]) * fexp2(md[MD_HPF] * 5.0f), 5.0f, 0.4f * u->osr) / u->osr);
    }
    q->fm = p[MP_F_DDS2] * p[MP_F_DDS2] + dd[DD_FDDS2] * 0.5f;
    float res = clampf(p[MP_RES] + md[MD_RES] * 0.5f + vk->reso, 0, 1);
    q->res = res * res * (2.0f - res) * 1.05f;
    q->drive = (int)pc[MP_DRIVE];
    q->comp = q->drive == DR_1;
    /* the VCA's slow part */
    K->lev = pd(p, dd, DD_VCALEV, MP_VCA_LEVEL) * 1.585f * v->ugain * (1.0f - dyn * (1.0f - clampf(v->vel, 0, 1)) * 0.85f);
    K->vl1 = pd(p, dd, DD_VCALFO1, MP_VCA_LFO1);
    K->l2vca = p[MP_L2_VCA];
    float am = pd(p, dd, DD_VCADDS2, MP_VCA_DDS2);
    for (int s = 0; s < sides; s++) q->s[s].am = am * am;
    /* without BINAURAL: SPREAD pans the voices (POLY), UNISON's stack is spread across the field */
    float pan = 0.0f;
    if (!bin) {
        int vm = (int)pc[MP_V_MODE];
        if (vm == VM_POLY1 || vm == VM_POLY2) pan = v->upan * phase;
        else if (u->p[PP(m, MP_V_UNI)] > 0.5f) pan = v->upan * 0.75f;
    }
    K->gl = fminf(1.0f, 1.0f - pan); K->gr = fminf(1.0f, 1.0f + pan);
}

/* one voice's sample: its envelopes, LFOs, portamento, cutoff and VCA, the slower part every KR samples */
static void voice_sample(sg_t *u, int m, voice_t *v, float bpm, float *L, float *R)
{
    kstate_t *K = &v->k;
    float sr = u->sr;
    int bin = v->bin, sides = bin ? 2 : 1;
    if (v->kc-- <= 0) { v->kc = KR - 1; voice_krate(u, m, v, bpm); }
    vparams_t *q = &K->q;
    /* DRIFT: a slow wander, each side its own */
    for (int s = 0; s < sides; s++) {
        side_t *S = &v->s[s];
        S->driftv += (rndf(&v->seed) - S->driftv) * (1.0f / (2.0f * sr));   /* (slow, as OBERBUERGERMEISTER: never a jitter) */
        S->drift += (S->driftv * 54.0f - S->drift) * (1.0f / (1.2f * sr));
    }
    /* the envelopes (binaural: each ear's a hair apart) */
    for (int s = 0; s < sides; s++) {
        side_t *S = &v->s[s];
        float tm = 1.0f + K->drift * 0.2f * clampf(S->drift, -1.5f, 1.5f) + (bin ? 0.03f * S->tvar : 0.0f);
        env_tick(&S->e1, K->ah, K->e1a * tm, K->dh1, K->e1d * tm, K->e1s, K->e1r * tm, K->loop, sr);
        env_tick(&S->e2, 0, K->e2a * tm, K->dh2, K->e2d * tm, K->e2s, K->e2r * tm, 0, sr);
        env_tick(&S->eg, 0, 0.0008f, 0, 0.001f, 1.0f, K->vrel, 0, sr);
    }
    if (!v->gate) {
        int done = 1;
        for (int s = 0; s < sides; s++) if ((K->vsrc == VS_ENV2 ? v->s[s].e2.stage : v->s[s].eg.stage) != ES_IDLE) done = 0;
        if (done) { v->active = 0; *L = *R = 0; v->out_l = v->out_r = 0; return; }
    }
    /* LFO 1: one phase per voice, the right ear LR PHASE ahead */
    v->ltime += 1.0f / sr;
    float fade = K->ldel <= 0.0f ? 1.0f : clampf((v->ltime - K->ldel * 0.5f) / (K->ldel * 0.5f), 0, 1);
    int wr = 0, once = K->lmode == LM_ONCE && !K->hf;
    if (!(once && v->ldone)) {
        v->lph += K->lrate / sr;
        if (v->lph >= 1.0f) { v->lph -= floorf(v->lph); wr = 1; if (once) v->ldone = 1; }
    }
    for (int s = 0; s < sides; s++) {
        side_t *S = &v->s[s];
        float ph = once && v->ldone ? 0.9999f : frac(v->lph + K->loff[s]);
        int w2 = ph < S->lprev;
        S->lprev = ph;
        S->lval = lfo1_wave(K->lw, ph, &S->lsh, w2 || (s == 0 && wr), &v->seed) * fade;
    }
    if (!bin) v->s[1].lval = v->s[0].lval;
    /* LFO 2: each voice its own */
    v->l2ph += K->l2rate / sr;
    int l2w = 0;
    if (v->l2ph >= 1.0f) { v->l2ph -= floorf(v->l2ph); l2w = 1; }
    {
        float ph = v->l2ph, x;
        switch (K->l2wave) {
        case L2_SINE: x = sin01(ph); break;
        case L2_RSAW: x = 1.0f - ph; break;
        case L2_SH: if (l2w) v->l2sh = rndf(&v->seed); x = v->l2sh; break;
        case L2_SQUARE: x = ph < 0.5f ? 1.0f : 0.0f; break;
        case L2_SAW: x = ph; break;
        default: v->l2sh += (rndf(&v->seed) - v->l2sh) * 0.3f; x = clampf(v->l2sh * 2.0f, -1, 1); break;
        }
        v->l2raw += (x - v->l2raw) * 0.05f;
    }
    v->l2time += 1.0f / sr;
    v->l2 = v->l2raw * K->gesture * (K->l2d <= 0.0f ? 1.0f : clampf(v->l2time / K->l2d, 0, 1));
    /* DDS 2 in the LFO range: an LFO of its own (TUNE its rate) */
    if (q->d2lfo)
        for (int s = 0; s < sides; s++) {
            side_t *S = &v->s[s];
            S->d2ph += K->d2hz / sr;
            int w = 0;
            if (S->d2ph >= 1.0f) { S->d2ph -= floorf(S->d2ph); w = 1; }
            S->d2val = lfo2wave(K->d2wave, S->d2ph, 0.5f, &S->d2sh, w, &v->seed);
        }
    /* portamento: a constant rate (an octave in PORTAMENTO's time), so wider leaps take longer */
    if (K->pt > 0.0f) {
        float step = 12.0f / (K->pt * sr), d = v->target - v->pitch;
        v->pitch += fabsf(d) <= step ? d : (d > 0 ? step : -step);
    } else v->pitch = v->target;
    /* the ribbon: only notes still held */
    float ribt = v->gate && !u->ribmapped[m] ? u->rib_semi : 0.0f;
    v->rib += (ribt - v->rib) * 0.004f;
    /* the cutoff: the envelope(s), LFO 1, LFO 2 on the slow part; the VCA: its envelope, LFO 1, LFO 2 */
    float gl2 = 1.0f - K->l2vca * 0.5f * K->gesture * (1.0f - (K->gesture > 1e-4f ? v->l2 / K->gesture : 0.0f));
    for (int s = 0; s < sides; s++) {
        side_t *S = &v->s[s];
        float e1 = K->e1mode == EM_INV ? -S->e1.lvl : S->e1.lvl, e2 = S->e2.lvl;
        float env = K->fsrc == FE_ENV1 ? e1 : K->fsrc == FE_ENV2 ? e2 : clampf(e1 + e2, -1.2f, 1.2f);
        float cut = fexp2(K->cbase[s] + K->fenv * env + K->flfo * S->lval + K->fl2 * v->l2);
        q->s[s].cut = cut;
        q->s[s].coef = core_coef(cut, u->osr);
        float e = K->vsrc == VS_ENV2 ? e2 : S->eg.lvl;
        e = e * (0.3f + 0.7f * e);
        float trem = 1.0f - K->vl1 * (1.0f - uni01(K->lw, S->lval));
        q->s[s].vca = fmaxf(0.0f, e * K->lev * trem * gl2) * vcard(u, m, v)->level;   /* (VCM) */
    }
    float l, r;
    voice_tick(u, v, q, &l, &r);
    if (!isfinite(l) || !isfinite(r)) {                        /* (a voice that ran away: silenced and reset) */
        for (int s = 0; s < 2; s++) { memset(&v->s[s].core, 0, sizeof(core_t)); memset(&v->s[s].hb, 0, sizeof(hb_t)); v->s[s].o1c = v->s[s].o2 = v->s[s].o2raw = 0.0f; }
        l = r = 0.0f;
    }
    v->out_l = l * K->gl; v->out_r = r * K->gr;
    *L = v->out_l; *R = v->out_r;
}

/* --------------------------------------------------------------------------- the effects --- */
/* CHORUS I, II, I + II: a BBD-style stereo chorus, the two sides' delays swept in opposite phase */
static void chorus_tick(layer_t *L, int mode, float sr, float *l, float *r)
{
    if (!mode || !L->ch[0]) return;
    static const float RATE[4] = { 0, 0.513f, 0.863f, 9.75f };
    static const float DEPTH[4] = { 0, 0.00185f, 0.00185f, 0.00022f };
    static const float BASE[4] = { 0, 0.0035f, 0.0035f, 0.0033f };
    L->cph += RATE[mode] / sr; if (L->cph >= 1.0f) L->cph -= 1.0f;
    float tri = 1.0f - 4.0f * fabsf(L->cph - 0.5f);
    tri = tri * (1.5f - 0.5f * tri * tri);                   /* (the analogue triangle: its tips a little round) */
    float in[2] = { *l, *r }, out[2];
    for (int c = 0; c < 2; c++) {
        L->ch[c][L->cw] = in[c];
        float d = (BASE[mode] + DEPTH[mode] * (c ? -tri : tri)) * sr;
        float pos = (float)L->cw - d;
        while (pos < 0) pos += (float)L->clen;
        int i0 = (int)pos; float fr = pos - (float)i0;
        if (i0 >= L->clen) i0 -= L->clen;
        int i1 = i0 + 1 >= L->clen ? 0 : i0 + 1;
        float w = L->ch[c][i0] + (L->ch[c][i1] - L->ch[c][i0]) * fr;
        /* the bucket brigade: its anti-alias filters (two poles near 8 kHz), and the compander's soft edge */
        float ca = 1.0f - expf(-2.0f * PI_F * 8000.0f / sr);
        L->clp[c] += (w - L->clp[c]) * ca;
        L->clp2[c] += (L->clp[c] - L->clp2[c]) * ca;
        out[c] = tanh_f(1.2f * L->clp2[c]) / 1.2f;
    }
    if (++L->cw >= L->clen) L->cw = 0;
    *l = 0.72f * (in[0] + out[0]);
    *r = 0.72f * (in[1] + out[1]);
}
/* the DELAY: TIME (or synced), FEEDBACK up to an endless repeat, SEND; FREEZE holds the loop and takes nothing new */
static void delay_tick(layer_t *L, float secs, float fb, float send, float sr, int pp, float *l, float *r)
{
    if (!L->dl[0]) return;
    float target = clampf(secs, 0.001f, DL_MAX_S - 0.05f) * sr;
    const float dgain = swtd_dl_move(&L->dtime, &L->ddip, target, 1.0f / (0.08f * sr), 1.0f, sr);   /* (a jump dips and is there: no chirp, no bent echo) */
    /* a slow drift of the read point, as the hardware's: a few tenths of a millisecond, the repeats alive */
    L->wseed = L->wseed * 0.9999f + 0.0001f * sinf(L->wow * 2.0f * PI_F * 0.37f);
    L->wow += 1.0f / sr; if (L->wow > 1000.0f) L->wow -= 1000.0f;
    float d = L->dtime + (0.00025f * sr * (sinf(2.0f * PI_F * 0.29f * L->wow) + 0.5f * L->wseed)), o[2];
    if (d > (float)L->dlen - 4.0f) d = (float)L->dlen - 4.0f;
    for (int c = 0; c < 2; c++) {
        float pos = (float)L->dw - d;
        while (pos < 0) pos += (float)L->dlen;
        int i0 = (int)pos; float fr = pos - (float)i0;
        if (i0 >= L->dlen) i0 -= L->dlen;
        int i1 = i0 + 1 >= L->dlen ? 0 : i0 + 1;
        o[c] = (L->dl[c][i0] + (L->dl[c][i1] - L->dl[c][i0]) * fr) * dgain;
    }
    float fbk = L->freeze ? 1.0f : clampf(fb, 0, 1);
    float in[2] = { *l * send, *r * send };
    if (pp) { in[0] = 0.5f * (in[0] + in[1]); in[1] = 0.0f; }      /* (PING-PONG: in on the left, crossing over) */
    if (L->freeze) in[0] = in[1] = 0.0f;
    for (int c = 0; c < 2; c++) {
        float x = pp ? o[1 - c] : o[c];
        if (fbk < 0.999f) {                                   /* each repeat darker, thinner and a little warmer */
            L->dlp[c] += (x - L->dlp[c]) * (1.0f - expf(-2.0f * PI_F * 5200.0f / sr)); x = L->dlp[c];
            L->dhp[c] += (x - L->dhp[c]) * (1.0f - expf(-2.0f * PI_F * 70.0f / sr)); x -= L->dhp[c];
            x = tanh_f(x * 1.1f) / 1.1f;
        }
        float w = in[c] + x * fbk;
        if (fabsf(w) > 1.5f) w = (w > 0 ? 1.5f : -1.5f);       /* (an endless loop never runs away) */
        L->dl[c][L->dw] = w;
    }
    if (++L->dw >= L->dlen) L->dw = 0;
    if (pp) {   /* (the second side's echoes come a feedback quieter by nature: evened out, so the repeats sit as loud left as right) */
        const float f2 = fbk > 1.0f ? 1.0f : fbk, g = f2 > 0.35f ? f2 : 0.35f;
        const float p1 = sqrtf((1.0f + f2 * f2) / (1.0f + f2 * f2 / (g * g)));
        o[0] *= p1; o[1] *= p1 / g;
    }
    *l += o[0]; *r += o[1];
    L->dled += 1.0f / fmaxf(d, 1.0f);
    if (L->dled >= 1.0f) L->dled -= 1.0f;
}

/* CHIMERA's reverb: eight delay lines fed back through a Householder matrix, each line darkened as it decays;
 * PLATE short and bright, HALL long and dark, SHIMMER a hall whose tail climbs in octaves */
static const float RV_MS[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 47.9f, 53.3f, 59.1f, 67.3f };
static void reverb_tick(sg_t *u, int mode, float size, float mix, float *l, float *r)
{
    if (!u->rv || mode == RV_OFF || mix <= 0.0001f) return;
    float sr = u->sr;
    float scale = mode == RV_PLATE ? 0.55f + 0.9f * size : 1.0f + 1.4f * size;
    float rt = mode == RV_PLATE ? 0.8f + 2.6f * size : mode == RV_HALL ? 1.6f + 5.0f * size : 3.0f + 7.0f * size;
    float damp = mode == RV_PLATE ? 0.55f : 0.32f;
    float y[8], sum = 0.0f;
    for (int k = 0; k < 8; k++) {
        int len = (int)(RV_MS[k] * scale * 0.001f * sr);
        if (len > u->rvlen[k]) len = u->rvlen[k];
        if (len < 8) len = 8;
        int rp = u->rvw[k] - len; if (rp < 0) rp += u->rvlen[k];
        float x = u->rv[u->rvoff[k] + rp];
        u->rvlp[k] += (x - u->rvlp[k]) * damp;
        float g = fexp2(-3.0f * 3.321928f * (float)len / (rt * sr));   /* (60 dB in RT seconds) */
        y[k] = u->rvlp[k] * g;
        sum += y[k];
    }
    sum *= 0.25f;                                              /* (2 / N) */
    /* the input: a little high-passed, left into the even lines, right into the odd ones */
    float il = *l, ir = *r;
    u->rvhp[0] += (il - u->rvhp[0]) * 0.012f; il -= u->rvhp[0];
    u->rvhp[1] += (ir - u->rvhp[1]) * 0.012f; ir -= u->rvhp[1];
    float sh = 0.0f;
    if (mode == RV_SHIMMER && u->ps_buf) {                     /* an octave up: two grains read twice as fast */
        float tail = 0.5f * (y[0] + y[3] + y[5] + y[6]) * 0.5f;
        u->ps_buf[u->ps_w] = tail;
        int n = u->ps_len - 4;
        u->ps_ph += 1.0f / (float)n; if (u->ps_ph >= 1.0f) u->ps_ph -= 1.0f;
        for (int gi = 0; gi < 2; gi++) {
            float ph = u->ps_ph + 0.5f * (float)gi; if (ph >= 1.0f) ph -= 1.0f;
            float d = (1.0f - ph) * (float)n;                  /* (the read head runs at twice the write speed) */
            float pos = (float)u->ps_w - d; while (pos < 0) pos += (float)u->ps_len;
            int i0 = (int)pos; float fr = pos - (float)i0; if (i0 >= u->ps_len) i0 -= u->ps_len;
            int i1 = i0 + 1 >= u->ps_len ? 0 : i0 + 1;
            float w = 1.0f - fabsf(2.0f * ph - 1.0f);
            sh += (u->ps_buf[i0] + (u->ps_buf[i1] - u->ps_buf[i0]) * fr) * w;
        }
        if (++u->ps_w >= u->ps_len) u->ps_w = 0;
        sh *= 0.42f;
    }
    float ol = 0.0f, orr = 0.0f;
    for (int k = 0; k < 8; k++) {
        float in = (k & 1 ? ir : il) * 0.35f + (y[k] - sum) + sh * 0.5f;
        if (fabsf(in) > 2.0f) in = in > 0 ? 2.0f : -2.0f;
        u->rv[u->rvoff[k] + u->rvw[k]] = in;
        if (++u->rvw[k] >= u->rvlen[k]) u->rvw[k] = 0;
        if (k & 1) orr += y[k]; else ol += y[k];
    }
    float wet = mix * mix * 1.4f;
    *l = *l * (1.0f - 0.35f * mix) + ol * 0.5f * wet;
    *r = *r * (1.0f - 0.35f * mix) + orr * 0.5f * wet;
}
/* CHIMERA's DIRT (tape-like saturation, the highs a little softened as it drives) and CRUSH (fewer samples, fewer bits) */
static void dirt_tick(sg_t *u, float dirt, float crush, float *l, float *r)
{
    float io[2] = { *l, *r };
    if (dirt > 0.001f) {
        float g = 1.0f + dirt * dirt * 9.0f;
        for (int c = 0; c < 2; c++) {
            float x = io[c] * g;
            x = tanh_f(x + 0.12f * dirt * x * x) / (1.0f + 2.2f * dirt);
            u->dirt_lp[c] += (x - u->dirt_lp[c]) * (1.0f - 0.55f * dirt);
            io[c] = u->dirt_lp[c];
        }
    }
    if (crush > 0.001f) {
        int hold = 1 + (int)(crush * crush * 24.0f);
        if (++u->crc >= hold) { u->crc = 0; u->crh[0] = io[0]; u->crh[1] = io[1]; }
        float bits = 16.0f - 12.0f * crush, q = fexp2(bits - 1.0f);
        for (int c = 0; c < 2; c++) io[c] = floorf(u->crh[c] * q + 0.5f) / q;
    }
    *l = io[0]; *r = io[1];
}

/* ------------------------------------------------------------------------------ render --- */
static void build_lists(sg_t *u)
{
    for (int m = 0; m < 2; m++) {
        const float *p = u->p + PP(m, 0);
        int n = 0, rib = 0;
        for (int s = 0; s < SG_NMSRC; s++)
            for (int d = 0; d < SG_NMDST; d++) {
                int i = MX(s, d);
                if (fabsf(p[i] - 0.5f) > 0.002f) { u->mxs[m][n] = s; u->mxd[m][n] = d; u->mxi[m][n] = i; n++; if (s == MS_RIBN) rib = 1; }
            }
        u->nmx[m] = n;
        n = 0;
        for (int k = 0; k < SG_NDIRECT; k++) {
            int s = (int)p[DR_SRC(k)] - 1, d = (int)p[DR_DST(k)];
            if (s >= 0 && s < SG_NMSRC && d >= 0 && d < NDD && fabsf(p[DR_AMT(k)] - 0.5f) > 0.002f) {
                u->drs[m][n] = s; u->drd[m][n] = d; u->dri[m][n] = DR_AMT(k); n++;
                if (s == MS_RIBN) rib = 1;
            }
        }
        u->ndr[m] = n;
        u->ribmapped[m] = rib;
    }
}

void sg_render(sg_t *u, float *outl, float *outr, int n)
{
    float sr = u->sr;
    if (u->out_sr != sr) { swtd_out_init(&u->out, sr); u->out_sr = sr; }
    u->keyclock += (uint32_t)n;
    float bpm = u->host_bpm > 0.0f ? u->host_bpm : uc_tempo(u->p[P_TEMPO]);
    build_lists(u);
    const int chim = u->p[P_CHIMERA] > 0.5f;
    /* silence: no voice, no key down, no arp, the echoes long gone - nothing to compute, the output is silent */
    int busy = arp_on(u, 0) || arp_on(u, 1);
    for (int m = 0; m < 2 && !busy; m++)
        for (int k = 0; k < NV; k++) if (u->layer[m].v[k].active) { busy = 1; break; }
    for (int k = 0; k < 128 && !busy; k++) if (u->keyn[k]) busy = 1;
    if (!busy && u->ps_still && u->quiet_n >= (long)(0.5f * sr)) {
        for (int i = 0; i < n; i++) outl[i] = outr[i] = 0.0f;
        u->ppq += (double)bpm / 60.0 / (double)sr * n;
        return;
    }
    float out_pk = 0.0f;
    for (int i = 0; i < n; i++) {
        if (!u->ps_still) {                    /* (once a whole pass changes nothing, nothing changes until a new value) */
            int moved = 0;
            for (int k = 0; k < SG_NPARAM; k++) {
                float o = u->ps[k];
                u->ps[k] += (u->p[k] - u->ps[k]) * u->smooth;
                moved |= u->ps[k] != o;
            }
            u->ps_still = !moved;
        }
        u->ppq += (double)bpm / 60.0 / (double)sr;
        /* the ribbon: a bend from the touch, back to nothing when let go */
        float rt = u->rib_on || u->p[P_RIBHOLD] > 0.5f ? (u->rib_pos - u->rib_pos0) * 12.0f : 0.0f;   /* (RIBBON HOLD: it stays) */
        u->rib_semi += (rt - u->rib_semi) * 0.01f;
        if (u->rib_on) u->rib_src = u->rib_pos;
        float mixL = 0.0f, mixR = 0.0f;
        for (int m = 0; m < 2; m++) {
            layer_t *L = &u->layer[m];
            const float *ps = u->ps + PP(m, 0);
            arp_tick(u, m, bpm);
            /* LFO 2's master (the voices start in step with it; its LED) */
            L->l2ph += f_lfo2(ps[MP_L2_RATE]) / sr;
            if (L->l2ph >= 1.0f) L->l2ph -= 1.0f;
            float pl = 0.0f, pr = 0.0f;
            int newest = -1, nage = -1;
            for (int k = 0; k < NV; k++) {
                voice_t *v = &L->v[k];
                if (!v->active) { v->out_l = v->out_r = 0; continue; }
                float l, r;
                voice_sample(u, m, v, bpm, &l, &r);
                pl += l; pr += r;
                if (v->active && v->age > nage) { nage = v->age; newest = k; }
            }
            pl *= 0.30f; pr *= 0.30f;
            if (m == 0) { u->xsig = tanh_f((pl + pr) * 1.6f); u->xl[0] = pl; u->xl[1] = pr; }
            else if (chim && u->ps[P_XRING] > 0.001f) {        /* CHIMERA's RING: the lower layer carried by the upper */
                float rg = u->ps[P_XRING];
                pl += (pl * tanh_f(u->xl[0] * 3.0f) * 2.2f - pl) * rg;
                pr += (pr * tanh_f(u->xl[1] * 3.0f) * 2.2f - pr) * rg;
            }
            /* the chorus, the delay (its modulations: the newest voice's) */
            int chm = (ps[MP_CH1] > 0.5f ? 1 : 0) + (ps[MP_CH2] > 0.5f ? 2 : 0);
            chorus_tick(L, chm, sr, &pl, &pr);
            float dlm = 0.0f, dsend = 0.0f, dfb = 0.0f;
            if (newest >= 0) { dlm = L->v[newest].dlmod; dsend = L->v[newest].dsend; dfb = L->v[newest].dfb; }
            float secs = ps[MP_A_SYNC] > 0.5f ? DLSYNC[(int)lroundf(ps[MP_DL_TIME] * 15.0f)] * 60.0f / bpm : uc_dltime(ps[MP_DL_TIME]);
            secs *= fexp2(clampf(dlm, -2.0f, 2.0f) * 2.0f);
            float send = clampf(ps[MP_DL_SEND] + dsend, 0, 1);
            delay_tick(L, secs, clampf(ps[MP_DL_FB] + dfb, 0, 1), send * send * 1.2f, sr, chim && u->p[P_PINGPONG] > 0.5f, &pl, &pr);
            {                                                  /* (the layer's output AC-coupled) */
                const float k = 1.0f - 2.0f * PI_F * 8.0f / sr;
                float yl = pl - L->dcx[0] + k * L->dcy[0], yr = pr - L->dcx[1] + k * L->dcy[1];
                L->dcx[0] = pl; L->dcx[1] = pr; L->dcy[0] = yl; L->dcy[1] = yr;
                pl = yl; pr = yr;
            }
            float pan = uc_bip(ps[MP_PAN]);
            float gl = fminf(1.0f, 1.0f - pan), gr = fminf(1.0f, 1.0f + pan);
            mixL += pl * gl; mixR += pr * gr;
            L->meter += (0.5f * (fabsf(pl) + fabsf(pr)) - L->meter) * 0.0005f;
        }
        if (chim) {
            dirt_tick(u, u->ps[P_DIRT], u->ps[P_CRUSH], &mixL, &mixR);
            reverb_tick(u, (int)u->p[P_REV], u->ps[P_REVSIZE], u->ps[P_REVMIX], &mixL, &mixR);
        }
        float vol = u->ps[P_VOLUME];
        vol = 1.585f * vol * vol;                              /* (+4 dB at the top, unity at 0.8) */
        vol *= 0.6f;   /* (headroom, -4.4 dB: a full chord stays clear of the limiter - it was pumping by 2-3 dB on pads) */
        float Lo = mixL * vol, Ro = mixR * vol;
        swtd_out_tick(&u->out, &Lo, &Ro);       /* (warmth, high guard, a limiter riding the gain: chords never distorted, never past -3 dBFS) */
        outl[i] = Lo; outr[i] = Ro;
        out_pk = fmaxf(out_pk, fmaxf(fabsf(Lo), fabsf(Ro)));
    }
    u->quiet_n = !busy && out_pk < 1e-6f ? u->quiet_n + n : 0;
}

/* ---------------------------------------------------------------------------- the panel --- */
int sg_voices(const sg_t *u, int m, int *notes)
{
    int nv = layer_nv(u, m & 1);
    for (int i = 0; i < nv; i++) notes[i] = u->layer[m & 1].v[i].active ? u->layer[m & 1].v[i].note : -1;
    return nv;
}
static const voice_t *newest(const sg_t *u, int m)
{
    const voice_t *b = 0;
    for (int i = 0; i < NV; i++) { const voice_t *v = &u->layer[m & 1].v[i]; if (v->active && (!b || v->age > b->age)) b = v; }
    return b;
}
float sg_env(const sg_t *u, int m, int which)
{
    const voice_t *v = newest(u, m);
    if (!v) return 0;
    return which == 0 ? v->s[0].e1.lvl : v->s[0].e2.lvl;
}
float sg_lfo(const sg_t *u, int m, int which)
{
    if (which) {
        float ph = u->layer[m & 1].l2ph;
        return ph < 0.5f ? 1.0f : 0.0f;
    }
    const voice_t *v = newest(u, m);
    if (v) return v->s[0].lval;
    return 0.0f;
}
float sg_delay_led(const sg_t *u, int m) { return u->layer[m & 1].dled < 0.12f ? 1.0f : 0.0f; }
float sg_level(const sg_t *u, int m) { return u->layer[m & 1].meter; }

/* VCM: 0..1 (0: every voice alike, as before) */
void sg_vcm(sg_t *u, float amount)
{
    if (amount < 0) amount = 0; else if (amount > 1) amount = 1;
    if (amount == u->vcm_amt) return;
    u->vcm_amt = amount;
    swtd_vcm_make(u->vcm, 2 * NV, 1, swtd_vcm_seed("super gemein"), amount);
}
