/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The controls' curves: from a fader's or a knob's 0..1 to its unit. Shared by the engine and the texts. */
#pragma once
#include <math.h>

static inline float uc_lpf(float v) { return 20.0f * powf(1000.0f, v); }                    /* 20 Hz .. 20 kHz */
static inline float uc_hpf(float v) { return 12.0f * powf(400.0f, v); }                     /* 12 Hz .. 4.8 kHz */
static inline float uc_time(float v) { return 0.001f * powf(10000.0f, v); }                 /* 1 ms .. 10 s */
static inline float uc_hold(float v) { return v < 0.002f ? 0.0f : 0.001f * powf(10000.0f, v); }   /* 0 .. 10 s */
static inline float uc_delay(float v) { return v < 0.002f ? 0.0f : 0.004f * powf(1250.0f, v); }   /* 0 .. 5 s */
static inline float uc_porta(float v) { return v < 0.004f ? 0.0f : 0.004f * powf(2500.0f, v); }   /* an octave: 0 .. 10 s */
static inline float uc_lfo1(float v, int wave)          /* Hz (HF TRK: a ratio to the note) */
{
    return wave == 4 ? 20.0f * powf(1000.0f, v) : wave == 5 ? 0.25f * powf(64.0f, v) : 0.04f * powf(7500.0f, v);
}
static inline float uc_lfo2(float v) { return 0.05f * powf(1000.0f, v); }                    /* 0.05 .. 50 Hz */
static inline float uc_d2lfo(float v) { return 0.1f * powf(1000.0f, v); }                    /* DDS 2 as an LFO: 0.1 .. 100 Hz */
static inline float uc_semi7(float v) { return (v - 0.5f) * 14.0f; }                         /* -7 .. +7 semitones */
static inline float uc_dltime(float v) { return 0.001f * powf(1000.0f, v); }                 /* 1 ms .. 1 s */
static inline float uc_tempo(float v) { return 30.0f + 270.0f * v; }                         /* 30 .. 300 BPM */
static inline int uc_split(float v) { return 24 + (int)lroundf(72.0f * v); }                  /* C1 .. C7 */
static inline float uc_bip(float v) { return (v - 0.5f) * 2.0f; }                            /* -1 .. 1 */
static inline float uc_transpose(float v) { return (float)lroundf((v - 0.5f) * 24.0f); }     /* -12 .. +12 */
static inline float uc_fine(float v) { return (v - 0.5f) * 200.0f; }                         /* -100 .. +100 cents */
static inline float uc_vcadb(float v) { return v <= 0.0005f ? -96.0f : 20.0f * log10f(v * 1.585f); }  /* to +4 dB */
