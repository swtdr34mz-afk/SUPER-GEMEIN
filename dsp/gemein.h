/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* SUPER GEMEIN: a twenty-voice, two-layer binaural hybrid synthesizer, after the UDO Super Gemini (its owner's manual
 * 1.0, firmware 1.33).
 *
 *   two layers   UPPER and LOWER, identical; SINGLE (one layer, 20 voices), DUAL (stacked) or SPLIT (10 voices each);
 *                with BINAURAL on, two voices make one "super voice": a full left and a full right synth
 *   DDS 1        SINE, SAW, TRI, SQUARE, NOISE and the alternative waves (32, two at a time: A and B); RANGE 64'..2';
 *                a centroid and six sister oscillators (SUPER OFF / 1/2 / ON), spread across the stereo field
 *   DDS 2        SINE, SAW, SQUARE, TRI, NOISE, PULSE; RANGE LFO, 32'..2'; TUNE +-7 semitones; NORM, RING or SYNC; in
 *                the LFO range an LFO of its own (0.1..100 Hz) and the SUB oscillator (square or sine, an octave down)
 *   DDS MOD      pitch from LFO 1 and ENV 1 (to DDS 1, 1+2 or DDS 2); PW/DETUNE [DRIFT]; PWM/WAVE from MANUAL, LFO 1 or
 *                ENV 1; CROSS MOD (DDS 2 into DDS 1, exponential; reversed with SYNC)
 *   MIXER        MIX [PAN]
 *   VCF          DRIVE OFF / 1 / 2, a 1-pole HPF, a 4-pole 24 dB SSI-style low-pass; ENV (ENV 1, 1+2, ENV 2), LFO 1 and
 *                DDS 2 modulation; KEYTRACK OFF / 1/2 / ON
 *   VCA          ENV LEVEL (to +4 dB), LFO 1, DDS 2 (AM); ENV 2, a gate or a gate with a release; DYNAMICS OFF / 1/2 / ON
 *   ENV 1        A [AH], D [DH], S, R; NORMAL, INVERTED, LOOP; KEYTRACK of the decay and release
 *   ENV 2        A, D [DH], S, R
 *   LFO 1        per super voice (in binaural mode a phase for each side, LR PHASE apart): TRI, REV SAW, S&H, SQUARE,
 *                HF (20 Hz..20 kHz) and HF TRK; FREE, ONCE, RESET (HF: NORM, into DDS 1, into DDS 2); DELAY; clock SYNC
 *   performance  the bender (DDS, VCF), LFO 2 (six waves, RATE, DELAY; TRIG, AT + TRIG, ON), portamento, octave,
 *                the ribbon, HOLD, the lower layer's DETUNE and the performance's
 *   voices       SOLO, LEGATO, POLY 1, POLY 2; UNISON with its four sizes; BINAURAL
 *   matrix       eight sources by eight destinations, and six direct mappings to the panel's parameters
 *   arp / seq    per layer: UP, DOWN, U&D, RANDOM, RANGE 1..4; a 64-step sequencer (STEP, SLIDE, ACCENT, REST,
 *                LENGTH); CLK DIV, SWING
 *   effects      per layer: CHORUS I, II, I + II, and a stereo DELAY (TIME, FEEDBACK, SEND; FREEZE)
 *
 * One sg_t is one instance: no globals (the wave tables are built once and only read). Parameters are floats in
 * their own units (a knob or a fader 0..1, a choice or a switch its index). All calls from one thread. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------ one layer's parameters --- */
enum {
    /* DDS 1 */
    MP_D1_WAVE, MP_D1_RANGE, MP_D1_ALTA, MP_D1_ALTB,
    /* DDS 2 */
    MP_D2_WAVE, MP_D2_RANGE, MP_D2_TUNE, MP_D2_MODE,
    /* the mixer */
    MP_MIX, MP_PAN,
    /* the DDS modulator */
    MP_DM_LFO1, MP_DM_ENV1, MP_DM_TGT, MP_SUPER, MP_DETUNE, MP_DRIFT, MP_PWM, MP_PWM_SRC, MP_XMOD,
    /* VCF */
    MP_DRIVE, MP_HPF, MP_LPF, MP_RES, MP_F_SRC, MP_KTRK, MP_F_ENV, MP_F_LFO1, MP_F_DDS2,
    /* VCA */
    MP_DYN, MP_VCA_SRC, MP_VCA_LEVEL, MP_VCA_LFO1, MP_VCA_DDS2,
    /* ENV 1, ENV 2 */
    MP_E1_AH, MP_E1_A, MP_E1_DH, MP_E1_D, MP_E1_S, MP_E1_R, MP_E1_KTRK, MP_E1_MODE,
    MP_E2_A, MP_E2_DH, MP_E2_D, MP_E2_S, MP_E2_R,
    /* LFO 1 */
    MP_L1_RATE, MP_L1_DELAY, MP_L1_PHASE, MP_L1_WAVE, MP_L1_MODE,
    /* the effects */
    MP_CH1, MP_CH2, MP_DL_TIME, MP_DL_FB, MP_DL_SEND,
    /* voice assign */
    MP_V_MODE, MP_V_UNI, MP_V_USIZE, MP_V_BIN,
    /* the performance section: the bender, LFO 2, the destination, portamento, octave, hold */
    MP_BEND_DDS, MP_BEND_VCF, MP_L2_WAVE, MP_L2_RATE, MP_L2_DELAY, MP_L2_TRIG, MP_L2_RMOD, MP_L2_DDS, MP_L2_VCF,
    MP_L2_VCA, MP_DEST, MP_PORTA, MP_OCTAVE, MP_HOLD,
    /* the arpeggiator / sequencer */
    MP_A_ON, MP_A_MODE, MP_A_RANGE, MP_A_DIV, MP_A_SYNC, MP_A_SWING,
    /* the matrix: the amount of each source (8) to each destination (8) */
    MP_MX0,
    MP_MX_LAST = MP_MX0 + 63,
    /* the direct mappings: six slots of source, panel parameter, amount */
    MP_DR0,
    MP_DR_LAST = MP_DR0 + 6 * 3 - 1,
    MP_COUNT
};
#define SG_NMSRC 8
#define SG_NMDST 8
#define SG_NDIRECT 6
#define MX(s, d) (MP_MX0 + (s) * SG_NMDST + (d))
#define DR_SRC(k) (MP_DR0 + 3 * (k))
#define DR_DST(k) (MP_DR0 + 3 * (k) + 1)
#define DR_AMT(k) (MP_DR0 + 3 * (k) + 2)

/* the parameters: UPPER's, LOWER's (the same at PL(p)), then the performance's */
#define PU(p) (P_UPPER + (p))
#define PL(p) (P_LOWER + (p))
#define PP(m, p) ((m) ? PL(p) : PU(p))
enum {
    P_UPPER = 0,
    P_LOWER = P_UPPER + MP_COUNT,
    P_KEYMODE = P_LOWER + MP_COUNT, P_LAYER, P_SPLIT,
    P_LDETUNE, P_PDETUNE, P_TEMPO, P_TRANSPOSE, P_FINE,
    P_SEL_PORTA, P_SEL_DEST,             /* the performance section's layer switches (which layer its controls set) */
    P_QUALITY, P_VOLUME,
    /* CHIMERA: the monster mode (the plugin's own; off, the synth is the Super Gemini) and the playing aids */
    P_CHIMERA, P_XFM, P_XRING, P_MORPH, P_SCAN, P_SCANMOD, P_FMODE, P_FOLD, P_DIRT, P_CRUSH,
    P_REV, P_REVSIZE, P_REVMIX, P_PINGPONG, P_RIBHOLD, P_MPE,
    SG_NPARAM
};

enum { PK_KNOB, PK_BIPOLAR, PK_CHOICE, PK_SWITCH };
typedef struct {
    const char *name;                    /* "DDS 1 WAVE" (the host sees "UPPER DDS 1 WAVE") */
    uint8_t kind;
    uint8_t count;                       /* PK_CHOICE: the choices */
    float def;                           /* the default (the INIT PATCH) */
    const char *const *choice;
} sg_param_t;
extern const sg_param_t SG_LAYER_PARAMS[MP_COUNT];
extern const sg_param_t SG_GLOBAL_PARAMS[SG_NPARAM - P_KEYMODE];
const sg_param_t *sg_param_info(int p);
float sg_param_max(int p);               /* 1 for a knob or a switch, count - 1 for a choice */
void sg_value_text(int p, float v, char *out, int len);
const char *sg_param_label(int p);       /* the name without the layer */
int sg_param_layer(int p);               /* 0 UPPER, 1 LOWER, -1 the performance's */
const char *sg_alt_name(int w);          /* the alternative waves' names */

/* the choices */
enum { W1_SINE, W1_SAW, W1_TRI, W1_SQUARE, W1_NOISE, W1_ALT, NW1 };
enum { W2_SINE, W2_SAW, W2_SQUARE, W2_TRI, W2_NOISE, W2_PULSE, NW2 };
enum { R1_64, R1_32, R1_16, R1_8, R1_4, R1_2 };
enum { R2_LFO, R2_32, R2_16, R2_8, R2_4, R2_2 };
enum { D2_NORM, D2_RING, D2_SYNC };                       /* in the LFO range: the SUB off, square, sine */
enum { TG_DDS1, TG_BOTH, TG_DDS2 };
enum { SU_OFF, SU_HALF, SU_ON };
enum { PS_MAN, PS_LFO1, PS_ENV1 };
enum { DR_OFF, DR_1, DR_2 };
enum { FE_ENV1, FE_BOTH, FE_ENV2 };
enum { KT_OFF, KT_HALF, KT_ON };
enum { VS_ENV2, VS_GATE, VS_GATEREL };
enum { EM_NORM, EM_INV, EM_LOOP };
enum { L1_TRI, L1_RSAW, L1_SH, L1_SQUARE, L1_HF, L1_HFTRK, NL1 };
enum { LM_FREE, LM_ONCE, LM_RESET };                      /* in HF: NORM, DDS 1, DDS 2 */
enum { VM_SOLO, VM_LEGATO, VM_POLY1, VM_POLY2 };
enum { US_HALF, US_ALL, US_OCT, US_FIFTH };
enum { L2_SINE, L2_RSAW, L2_SH, L2_SQUARE, L2_SAW, L2_NOISE };
enum { LT_TRIG, LT_ATTRIG, LT_ON };
enum { AM_UP, AM_DOWN, AM_UD, AM_RANDOM, AM_SEQ };
enum { CD_1, CD_2, CD_4, CD_8, CD_16, CD_32, CD_4T, CD_8T, NCD };
enum { KM_SINGLE, KM_DUAL, KM_SPLIT };
enum { LY_UPPER, LY_LOWER };
enum { SL_UPPER, SL_LOWER, SL_BOTH };
enum { Q_ECO, Q_HIGH, Q_ULTRA };
enum { FMD_LP4, FMD_LP2, FMD_BP, FMD_HP };                /* CHIMERA's filter modes (the 4-pole's stages mixed) */
enum { RV_OFF, RV_PLATE, RV_HALL, RV_SHIMMER };
/* the matrix's sources and destinations (as the buttons 1..8 and A..H) */
enum { MS_DDS2, MS_LFO2, MS_ENV1, MS_VEL, MS_AT, MS_EXPR, MS_RIBN, MS_NOTE };
enum { MD_L1RATE, MD_XMOD, MD_WAVE, MD_MIX, MD_HPF, MD_RES, MD_E1DEC, MD_DLTIME };
/* the direct mappings' destinations: the panel's continuous controls outside the matrix */
enum { DD_D2TUNE, DD_LPF, DD_FENV, DD_FLFO1, DD_FDDS2, DD_VCALEV, DD_VCALFO1, DD_VCADDS2, DD_E1A, DD_E1S, DD_E1R,
       DD_E2A, DD_E2D, DD_E2S, DD_E2R, DD_L1DELAY, DD_L1PHASE, DD_L2RATE, DD_L2DELAY, DD_DMLFO1, DD_DETUNE, DD_PORTA,
       DD_DLSEND, DD_DLFB, NDD };
extern const int SG_DIRECT_PARAM[NDD];   /* each direct destination's layer parameter */

/* ----------------------------------------------------------------------- the sequencer --- */
#define SG_SEQ_STEPS 64
#define SG_SEQ_NOTES 6
enum { SQ_SLIDE = 1, SQ_ACCENT = 2, SQ_REST = 4 };
typedef struct {
    int8_t note[SG_SEQ_STEPS][SG_SEQ_NOTES];   /* -1: none; a chord per step */
    uint8_t flags[SG_SEQ_STEPS];
    int8_t length;                             /* 1..64 */
} sg_seq_t;

/* ------------------------------------------------------------------------ the engine --- */
typedef struct sg sg_t;
sg_t *sg_new(float sample_rate);
void sg_free(sg_t *u);
void sg_set_rate(sg_t *u, float sample_rate);    /* (silences) */
void sg_param(sg_t *u, int p, float v);
float sg_get(const sg_t *u, int p);

void sg_note_on(sg_t *u, int note, float vel);   /* a MIDI note, vel 0..1 */
void sg_note_off(sg_t *u, int note);
void sg_sustain(sg_t *u, int on);
void sg_bend(sg_t *u, float v);                  /* the bender, sideways: -1..1 */
void sg_modwheel(sg_t *u, float v);              /* the bender pushed up (TRIG): 0..1 */
void sg_pressure(sg_t *u, float v);              /* channel aftertouch 0..1 */
void sg_poly_pressure(sg_t *u, int note, float v);
void sg_vcm(sg_t *u, float amount);              /* VCM, 0..1: each voice its own small, fixed character (0: off) */
#define SG_VOICES 20
void sg_voice_limit(sg_t *u, int n);             /* never more voices than n at once (SG_VOICES: no limit) */
void sg_brightness(sg_t *u, float v);            /* CC 74: moves both cutoffs around their faders (0.5: none) */
void sg_expression(sg_t *u, float v);            /* CC 11 / the EXPR pedal: the matrix's EXPR */
void sg_ribbon(sg_t *u, int touched, float pos); /* the ribbon: touched, where (0..1) */
void sg_freeze(sg_t *u, int layer, int on);      /* DELAY FREEZE (CC 69); layer -1: both */
/* MPE: one note's own pitch (semitones, from its member channel's bend) and slide (CC 74, 0..1, 0.5 none) */
void sg_note_bend(sg_t *u, int note, float semis);
void sg_note_slide(sg_t *u, int note, float v);
void sg_transport(sg_t *u, float bpm, double ppq, int playing);
void sg_offline(sg_t *u, int on);
void sg_all_off(sg_t *u);
void sg_clear_fx(sg_t *u);                       /* the delays and choruses emptied (a new performance) */
void sg_render(sg_t *u, float *l, float *r, int n);

/* the sequencer: the layers' sequences (read and replaced whole), recording */
void sg_seq_get(const sg_t *u, int layer, sg_seq_t *out);
void sg_seq_set(sg_t *u, int layer, const sg_seq_t *in);
void sg_seq_record(sg_t *u, int layer, int step);     /* arm recording at a step (-1: stop) */
int sg_seq_rec_step(const sg_t *u, int layer);        /* the step waiting for notes (-1: not recording) */
int sg_seq_play_step(const sg_t *u, int layer);       /* the step playing (-1: stopped) */
void sg_seq_clear(sg_t *u, int layer);

/* for the panel */
int sg_voices(const sg_t *u, int layer, int *notes);  /* the notes the layer's voices play (-1: free); the count */
float sg_env(const sg_t *u, int layer, int which);    /* the layer's newest voice: ENV 1, ENV 2 */
float sg_lfo(const sg_t *u, int layer, int which);    /* LFO 1 (the newest voice's), LFO 2 (the layer's) */
float sg_delay_led(const sg_t *u, int layer);         /* the delay's time as a blink */
float sg_level(const sg_t *u, int layer);

#ifdef __cplusplus
}
#endif
