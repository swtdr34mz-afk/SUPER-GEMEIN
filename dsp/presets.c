/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The factory performances: each the INIT PATCH (in both layers) with a few parameters changed. The faders in their
 * own 0..1 (LPF 0.5 is 630 Hz, 0.6 1.26 kHz, 0.7 2.5 kHz, 0.78 4.4 kHz; the envelope times 0.25 about 10 ms, 0.4
 * 40 ms, 0.5 100 ms, 0.6 250 ms, 0.7 630 ms, 0.8 1.6 s, 0.9 4 s; a matrix amount of 0.5 is none). */
#include "presets.h"
#include "EnvReach.h"
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

#define E { -1, 0 }
#define U(p, v) { PU(p), v }
#define L(p, v) { PL(p), v }
#define G(p, v) { p, v }
#define EU1(a, d, s, r) U(MP_E1_A, a), U(MP_E1_D, d), U(MP_E1_S, s), U(MP_E1_R, r)
#define EU2(a, d, s, r) U(MP_E2_A, a), U(MP_E2_D, d), U(MP_E2_S, s), U(MP_E2_R, r)
#define EL1(a, d, s, r) L(MP_E1_A, a), L(MP_E1_D, d), L(MP_E1_S, s), L(MP_E1_R, r)
#define EL2(a, d, s, r) L(MP_E2_A, a), L(MP_E2_D, d), L(MP_E2_S, s), L(MP_E2_R, r)
#define DUAL G(P_KEYMODE, KM_DUAL)
#define SPLIT G(P_KEYMODE, KM_SPLIT)

static const sg_set_t S_INIT[] = { E };

/* ------------------------------------------------------------- CHIMERA (0.2.0) --- */
#define CH G(P_CHIMERA, 1)
static const sg_set_t S_TWINSTORM[] = {      /* the upper twin rings and drives the lower one's filter */
    CH, DUAL, U(MP_D1_WAVE, W1_SAW), U(MP_SUPER, SU_HALF), U(MP_DETUNE, 0.45f), U(MP_LPF, 0.66f), EU2(0.3f, 0.7f, 0.8f, 0.6f),
    L(MP_D1_WAVE, W1_SAW), L(MP_D1_RANGE, R1_16), L(MP_LPF, 0.48f), L(MP_RES, 0.45f), EL2(0.3f, 0.7f, 0.85f, 0.6f),
    G(P_XFM, 0.45f), G(P_XRING, 0.3f), G(P_DIRT, 0.35f), G(P_REV, RV_PLATE), G(P_REVMIX, 0.2f), E };
static const sg_set_t S_SHIMHALL[] = {       /* a slow super-saw pad in the shimmer: octaves rising out of the tail */
    CH, U(MP_SUPER, SU_ON), U(MP_DETUNE, 0.5f), U(MP_LPF, 0.62f), U(MP_RES, 0.12f), EU2(0.74f, 0.7f, 0.9f, 0.84f),
    U(MP_CH1, 1), G(P_REV, RV_SHIMMER), G(P_REVSIZE, 0.75f), G(P_REVMIX, 0.38f), E };
static const sg_set_t S_FOLDBASS[] = {       /* a square folded hard, the 2-pole filter, a short pluck */
    CH, U(MP_D1_WAVE, W1_SQUARE), U(MP_D1_RANGE, R1_16), U(MP_LPF, 0.54f), U(MP_RES, 0.3f), U(MP_F_ENV, 0.72f),
    EU1(0.2f, 0.52f, 0.2f, 0.4f), EU2(0.2f, 0.6f, 0.8f, 0.4f), G(P_FMODE, FMD_LP2), G(P_FOLD, 0.55f), G(P_DIRT, 0.25f), E };
static const sg_set_t S_CRUSHCHOIR[] = {     /* the choir, through the crusher and the ping-pong */
    CH, U(MP_D1_WAVE, W1_ALT), U(MP_LPF, 0.64f), EU2(0.6f, 0.7f, 0.85f, 0.75f), U(MP_DL_SEND, 0.4f), U(MP_DL_TIME, 0.8f),
    U(MP_DL_FB, 0.45f), U(MP_VCA_LEVEL, 0.9f), G(P_CRUSH, 0.42f), G(P_PINGPONG, 1), G(P_REV, RV_HALL), G(P_REVMIX, 0.22f), E };
static const sg_set_t S_MORPHPAD[] = {       /* two different twins, MORPH halfway: a third sound between them */
    CH, DUAL, U(MP_D1_WAVE, W1_SAW), U(MP_LPF, 0.72f), U(MP_RES, 0.2f), EU2(0.68f, 0.7f, 0.9f, 0.8f),
    L(MP_D1_WAVE, W1_SQUARE), L(MP_LPF, 0.5f), L(MP_RES, 0.5f), EL2(0.72f, 0.7f, 0.85f, 0.8f), L(MP_VCA_LEVEL, 0.6f),
    G(P_MORPH, 0.5f), G(P_REV, RV_HALL), G(P_REVMIX, 0.28f), E };
static const sg_set_t S_SCANBELLS[] = {      /* the 32 alt waves scanned by the LFO, the band-pass ringing */
    CH, U(MP_D1_WAVE, W1_ALT), U(MP_LPF, 0.68f), U(MP_RES, 0.35f), EU2(0.2f, 0.74f, 0.3f, 0.76f), U(MP_L1_RATE, 0.4f),
    U(MP_VCA_LEVEL, 0.9f), G(P_SCAN, 0.3f), G(P_SCANMOD, 0.55f), G(P_FMODE, FMD_BP), G(P_REV, RV_PLATE), G(P_REVMIX, 0.3f), E };
#undef CH

/* -------------------------------------------------------------------- A: PADS --- */
static const sg_set_t S_GEMEIN[] = {         /* the signature: two binaural super-saw layers, wide and slow */
    DUAL, U(MP_SUPER, SU_ON), U(MP_DETUNE, 0.55f), U(MP_MIX, 0.3f), U(MP_D2_WAVE, W2_SQUARE), U(MP_D2_RANGE, R2_16),
    U(MP_LPF, 0.6f), U(MP_RES, 0.15f), U(MP_F_ENV, 0.32f), EU1(0.72f, 0.78f, 0.45f, 0.8f), EU2(0.66f, 0.7f, 0.9f, 0.8f),
    U(MP_CH1, 1), U(MP_DL_SEND, 0.45f), U(MP_DL_TIME, 0.82f), U(MP_DL_FB, 0.45f), U(MP_PAN, 0.42f),
    L(MP_D1_WAVE, W1_SQUARE), L(MP_SUPER, SU_ON), L(MP_DETUNE, 0.4f), L(MP_D1_RANGE, R1_16), L(MP_LPF, 0.52f), L(MP_F_ENV, 0.3f),
    EL1(0.75f, 0.8f, 0.5f, 0.82f), EL2(0.7f, 0.7f, 0.85f, 0.82f), L(MP_CH2, 1), L(MP_PAN, 0.58f), L(MP_VCA_LEVEL, 0.55f),
    L(MP_L1_PHASE, 0.5f), L(MP_F_LFO1, 0.25f), L(MP_L1_RATE, 0.25f), G(P_LDETUNE, 0.502f), E };
static const sg_set_t S_SUPERWIDE[] = {      /* one layer, SUPER on, the sisters spread wide */
    U(MP_SUPER, SU_ON), U(MP_DETUNE, 0.68f), U(MP_LPF, 0.7f), U(MP_RES, 0.1f), EU2(0.45f, 0.7f, 0.85f, 0.72f),
    U(MP_CH1, 1), U(MP_DL_SEND, 0.35f), U(MP_DL_FB, 0.4f), U(MP_DRIFT, 0.3f), E };
static const sg_set_t S_DRIFTING[] = {       /* binaural: LFO 1 sweeps the two ears' filters a quarter turn apart */
    U(MP_D1_WAVE, W1_SAW), U(MP_MIX, 0.45f), U(MP_D2_WAVE, W2_TRI), U(MP_D2_TUNE, 0.5f + 0.07f / 14.0f), U(MP_LPF, 0.5f),
    U(MP_RES, 0.42f), U(MP_F_LFO1, 0.55f), U(MP_L1_RATE, 0.3f), U(MP_L1_PHASE, 0.25f), EU2(0.62f, 0.7f, 0.9f, 0.82f),
    U(MP_DL_SEND, 0.5f), U(MP_DL_TIME, 0.86f), U(MP_DL_FB, 0.55f), E };
static const sg_set_t S_HALO[] = {           /* strings: a half-super saw, the ensemble of CHORUS I + II */
    U(MP_SUPER, SU_HALF), U(MP_DETUNE, 0.5f), U(MP_LPF, 0.68f), U(MP_KTRK, KT_ON), U(MP_HPF, 0.18f),
    EU2(0.58f, 0.7f, 0.9f, 0.76f), U(MP_CH1, 1), U(MP_CH2, 1), U(MP_L2_TRIG, LT_ON), U(MP_L2_DDS, 0.12f), U(MP_L2_RATE, 0.55f),
    U(MP_DL_SEND, 0.3f), E };
static const sg_set_t S_CATHEDRAL[] = {      /* GLASS against a sine a fifth up, a long bloom */
    U(MP_D1_WAVE, W1_ALT), U(MP_D1_ALTA, 5), U(MP_D1_ALTB, 4), U(MP_D2_WAVE, W2_SINE), U(MP_D2_TUNE, 1.0f), U(MP_MIX, 0.3f),
    U(MP_PWM_SRC, PS_LFO1), U(MP_PWM, 0.6f), U(MP_L1_RATE, 0.22f), U(MP_LPF, 0.74f), U(MP_KTRK, KT_ON),
    EU2(0.55f, 0.85f, 0.55f, 0.88f), U(MP_CH1, 1), U(MP_DL_SEND, 0.6f), U(MP_DL_TIME, 0.9f), U(MP_DL_FB, 0.6f), E };
static const sg_set_t S_ANGELS[] = {         /* VOX A to VOX O and back: LFO 1 moving the wave */
    U(MP_D1_WAVE, W1_ALT), U(MP_D1_ALTA, 0), U(MP_D1_ALTB, 1), U(MP_PWM_SRC, PS_LFO1), U(MP_PWM, 1.0f), U(MP_L1_RATE, 0.26f),
    U(MP_SUPER, SU_ON), U(MP_DETUNE, 0.3f), U(MP_LPF, 0.72f), EU2(0.62f, 0.7f, 0.9f, 0.8f), U(MP_CH1, 1), U(MP_CH2, 1),
    U(MP_DL_SEND, 0.4f), U(MP_DL_TIME, 0.8f), E };
static const sg_set_t S_ORBITS[] = {         /* DUAL: a bell above, a pad below, the lower layer a few cents apart */
    DUAL, U(MP_D1_WAVE, W1_ALT), U(MP_D1_ALTA, 4), U(MP_LPF, 0.85f), EU2(0.0f, 0.78f, 0.0f, 0.78f), U(MP_DYN, KT_ON),
    U(MP_DL_SEND, 0.5f), U(MP_DL_TIME, 0.72f), U(MP_PAN, 0.35f),
    L(MP_SUPER, SU_ON), L(MP_DETUNE, 0.45f), L(MP_LPF, 0.55f), L(MP_F_ENV, 0.25f), EL1(0.7f, 0.8f, 0.5f, 0.8f),
    EL2(0.68f, 0.7f, 0.9f, 0.8f), L(MP_CH1, 1), L(MP_PAN, 0.65f), L(MP_VCA_LEVEL, 0.5f), G(P_LDETUNE, 0.5f - 0.1f / 14.0f), E };
static const sg_set_t S_BLOOM[] = {          /* the filter opening slowly as the pulse width swirls */
    U(MP_D1_WAVE, W1_SQUARE), U(MP_D2_WAVE, W2_PULSE), U(MP_MIX, 0.5f), U(MP_PWM_SRC, PS_LFO1), U(MP_PWM, 0.65f),
    U(MP_DETUNE, 0.25f), U(MP_L1_RATE, 0.32f), U(MP_LPF, 0.42f), U(MP_RES, 0.28f), U(MP_F_ENV, 0.45f),
    EU1(0.8f, 0.82f, 0.6f, 0.82f), EU2(0.6f, 0.7f, 0.9f, 0.82f), U(MP_CH1, 1), U(MP_DL_SEND, 0.35f), E };

/* -------------------------------------------------------------------- B: KEYS --- */
static const sg_set_t S_GEMPOLY[] = {        /* the classic polysynth: two saws, the envelope on the filter */
    U(MP_MIX, 0.5f), U(MP_D2_TUNE, 0.5f + 0.06f / 14.0f), U(MP_LPF, 0.48f), U(MP_RES, 0.18f), U(MP_F_ENV, 0.45f),
    U(MP_KTRK, KT_ON), EU1(0.0f, 0.66f, 0.3f, 0.6f), EU2(0.0f, 0.75f, 0.6f, 0.62f), U(MP_DYN, KT_ON), U(MP_CH1, 1),
    U(MP_DL_SEND, 0.2f), E };
static const sg_set_t S_TINES[] = {          /* an electric piano: CROSS MOD of two sines, a tremolo from LFO 2 */
    U(MP_D1_WAVE, W1_SINE), U(MP_D2_WAVE, W2_SINE), U(MP_D2_RANGE, R2_4), U(MP_MIX, 0.18f), U(MP_XMOD, 0.38f),
    U(MX(MS_ENV1, MD_XMOD), 0.72f), EU1(0.0f, 0.6f, 0.0f, 0.55f), U(MP_LPF, 0.82f), EU2(0.0f, 0.82f, 0.2f, 0.62f), U(MP_DYN, KT_ON),
    U(MP_L2_TRIG, LT_ON), U(MP_L2_WAVE, L2_SINE), U(MP_L2_RATE, 0.5f), U(MP_L2_VCA, 0.35f), U(MP_L2_DDS, 0), U(MP_CH1, 1),
    U(MP_V_BIN, 0), U(MP_L1_PHASE, 0.6f), E };
static const sg_set_t S_DIGIKEYS[] = {
    U(MP_D1_WAVE, W1_ALT), U(MP_D1_ALTA, 15), U(MP_D1_ALTB, 16), U(MP_PWM_SRC, PS_ENV1), U(MP_PWM, 0.9f), U(MP_VCA_LEVEL, 0.8f),
    EU1(0.0f, 0.62f, 0.1f, 0.6f), U(MP_LPF, 0.76f), U(MP_F_ENV, 0.25f), EU2(0.0f, 0.78f, 0.35f, 0.62f), U(MP_DYN, KT_ON),
    U(MP_CH2, 1), U(MP_DL_SEND, 0.3f), U(MP_DL_TIME, 0.7f), E };
static const sg_set_t S_CLAV[] = {
    U(MP_D2_WAVE, W2_PULSE), U(MP_MIX, 1.0f), U(MP_DETUNE, 0.7f), U(MP_LPF, 0.5f), U(MP_RES, 0.35f), U(MP_F_ENV, 0.55f),
    U(MP_KTRK, KT_ON), EU1(0.0f, 0.45f, 0.0f, 0.4f), EU2(0.0f, 0.6f, 0.0f, 0.38f), U(MP_DYN, KT_ON), U(MP_DRIVE, DR_1),
    U(MP_HPF, 0.3f), E };
static const sg_set_t S_DRAWBARS[] = {       /* ORGAN 1 and a sine an octave up, the gate on the VCA */
    U(MP_D1_WAVE, W1_ALT), U(MP_D1_ALTA, 2), U(MP_D1_ALTB, 3), U(MP_PWM, 0.4f), U(MP_D2_WAVE, W2_SINE), U(MP_D2_RANGE, R2_4),
    U(MP_MIX, 0.25f), U(MP_LPF, 0.88f), U(MP_VCA_SRC, VS_GATE), U(MP_DYN, KT_OFF), U(MP_DRIVE, DR_1), U(MP_CH1, 1), U(MP_CH2, 1),
    U(MP_V_BIN, 0), U(MP_L1_PHASE, 0.7f), E };
static const sg_set_t S_HARPSI[] = {         /* DDS 2 synced, ENV 1 sweeping its pitch */
    U(MP_D2_MODE, D2_SYNC), U(MP_MIX, 0.75f), U(MP_D2_TUNE, 0.8f), U(MP_DM_ENV1, 0.45f), U(MP_DM_TGT, TG_DDS2),
    EU1(0.0f, 0.5f, 0.0f, 0.45f), U(MP_LPF, 0.76f), EU2(0.0f, 0.7f, 0.0f, 0.6f), U(MP_DYN, KT_HALF), U(MP_HPF, 0.25f),
    U(MP_DL_SEND, 0.2f), E };
static const sg_set_t S_VIBES[] = {
    U(MP_D1_WAVE, W1_SINE), U(MP_D2_WAVE, W2_TRI), U(MP_D2_RANGE, R2_4), U(MP_MIX, 0.3f), U(MP_LPF, 0.8f),
    EU2(0.0f, 0.8f, 0.0f, 0.75f), U(MP_DYN, KT_ON), U(MP_L2_TRIG, LT_ON), U(MP_L2_WAVE, L2_SINE), U(MP_L2_RATE, 0.55f),
    U(MP_L2_VCA, 0.45f), U(MP_L2_DDS, 0), U(MP_DL_SEND, 0.35f), U(MP_DL_TIME, 0.7f), E };
static const sg_set_t S_SPLITKEYS[] = {      /* SPLIT: a sub bass below C4, the polysynth above */
    SPLIT, U(MP_MIX, 0.5f), U(MP_D2_TUNE, 0.5f + 0.05f / 14.0f), U(MP_LPF, 0.55f), U(MP_F_ENV, 0.35f), EU1(0.0f, 0.62f, 0.3f, 0.6f),
    EU2(0.0f, 0.72f, 0.6f, 0.6f), U(MP_CH1, 1), U(MP_DYN, KT_ON),
    L(MP_D1_WAVE, W1_SAW), L(MP_D2_RANGE, R2_LFO), L(MP_D2_MODE, D2_RING), L(MP_MIX, 0.5f), L(MP_V_MODE, VM_LEGATO),
    L(MP_LPF, 0.42f), L(MP_RES, 0.2f), L(MP_F_ENV, 0.35f), EL1(0.0f, 0.55f, 0.2f, 0.4f), EL2(0.0f, 0.6f, 0.8f, 0.35f),
    L(MP_V_BIN, 0), L(MP_L1_PHASE, 0), E };

/* --------------------------------------------------------------- C: BRASS, LEADS --- */
static const sg_set_t S_BRASS[] = {
    U(MP_SUPER, SU_HALF), U(MP_DETUNE, 0.35f), U(MP_MIX, 0.4f), U(MP_LPF, 0.42f), U(MP_RES, 0.12f), U(MP_F_ENV, 0.5f),
    EU1(0.42f, 0.6f, 0.55f, 0.55f), EU2(0.3f, 0.6f, 0.85f, 0.55f), U(MP_DYN, KT_ON), U(MP_DRIVE, DR_1), U(MP_KTRK, KT_ON),
    U(MP_CH1, 1), U(MP_L2_DDS, 0.18f), E };
static const sg_set_t S_SYNCLEAD[] = {
    U(MP_D2_MODE, D2_SYNC), U(MP_MIX, 0.85f), U(MP_D2_TUNE, 0.72f), U(MP_DM_ENV1, 0.5f), U(MP_DM_TGT, TG_DDS2),
    EU1(0.0f, 0.65f, 0.25f, 0.5f), U(MP_LPF, 0.74f), U(MP_RES, 0.15f), U(MP_V_MODE, VM_LEGATO), U(MP_PORTA, 0.35f),
    U(MP_DRIVE, DR_2), U(MP_DL_SEND, 0.35f), U(MP_DL_TIME, 0.66f), U(MP_DL_FB, 0.45f), U(MP_L2_DDS, 0.25f), E };
static const sg_set_t S_FATSOLO[] = {        /* SOLO, UNISON: every voice on one key */
    U(MP_V_MODE, VM_SOLO), U(MP_V_UNI, 1), U(MP_V_USIZE, US_ALL), U(MP_MIX, 0.5f), U(MP_D2_WAVE, W2_SQUARE),
    U(MP_LPF, 0.55f), U(MP_RES, 0.25f), U(MP_F_ENV, 0.4f), EU1(0.0f, 0.62f, 0.4f, 0.5f), U(MP_DRIVE, DR_2),
    U(MP_DRIFT, 0.35f), U(MP_DL_SEND, 0.3f), U(MP_V_BIN, 0), U(MP_L1_PHASE, 0.8f), E };
static const sg_set_t S_RINGLEAD[] = {
    U(MP_D1_WAVE, W1_SQUARE), U(MP_D2_MODE, D2_RING), U(MP_D2_WAVE, W2_SINE), U(MP_D2_TUNE, 0.5f + 5.0f / 14.0f), U(MP_MIX, 0.6f),
    U(MP_LPF, 0.7f), U(MP_V_MODE, VM_LEGATO), U(MP_PORTA, 0.25f), U(MP_DL_SEND, 0.35f), U(MP_L2_DDS, 0.3f), E };
static const sg_set_t S_CROSSBELL[] = {
    U(MP_D1_WAVE, W1_TRI), U(MP_D2_WAVE, W2_SINE), U(MP_D2_RANGE, R2_2), U(MP_D2_TUNE, 0.5f + 3.0f / 14.0f), U(MP_XMOD, 0.55f),
    U(MX(MS_ENV1, MD_XMOD), 0.8f), EU1(0.0f, 0.7f, 0.0f, 0.65f), U(MP_MIX, 0.1f), U(MP_LPF, 0.85f), EU2(0.0f, 0.82f, 0.0f, 0.8f),
    U(MP_DYN, KT_ON), U(MP_DL_SEND, 0.45f), U(MP_DL_TIME, 0.76f), U(MP_DL_FB, 0.5f), E };
static const sg_set_t S_PORTALEAD[] = {
    U(MP_V_MODE, VM_LEGATO), U(MP_PORTA, 0.45f), U(MP_D1_WAVE, W1_SQUARE), U(MP_MIX, 0.45f), U(MP_D2_TUNE, 0.5f + 0.1f / 14.0f),
    U(MP_LPF, 0.62f), U(MP_RES, 0.2f), U(MP_F_ENV, 0.3f), EU1(0.2f, 0.6f, 0.5f, 0.5f), U(MP_L1_DELAY, 0.55f),
    U(MP_DM_LFO1, 0.22f), U(MP_L1_RATE, 0.52f), U(MP_DL_SEND, 0.4f), U(MP_DL_FB, 0.5f), E };
static const sg_set_t S_RIBBONCRY[] = {      /* the ribbon bends what is held; a vocal wave, slow attack */
    U(MP_D1_WAVE, W1_ALT), U(MP_D1_ALTA, 0), U(MP_D1_ALTB, 6), U(MP_PWM_SRC, PS_ENV1), U(MP_PWM, 0.8f),
    EU1(0.6f, 0.75f, 0.3f, 0.6f), U(MP_LPF, 0.78f), EU2(0.45f, 0.6f, 0.9f, 0.6f), U(MP_V_MODE, VM_LEGATO), U(MP_VCA_LEVEL, 0.85f),
    U(MP_L2_DDS, 0.3f), U(MP_L2_TRIG, LT_ATTRIG), U(MP_DL_SEND, 0.5f), U(MP_DL_TIME, 0.83f), U(MP_DL_FB, 0.5f), E };
static const sg_set_t S_FIFTHS[] = {         /* UNISON size 4: the fifth and the octave on every key */
    U(MP_V_UNI, 1), U(MP_V_USIZE, US_FIFTH), U(MP_V_MODE, VM_SOLO), U(MP_SUPER, SU_HALF), U(MP_DETUNE, 0.25f),
    U(MP_LPF, 0.52f), U(MP_F_ENV, 0.4f), EU1(0.0f, 0.6f, 0.35f, 0.5f), U(MP_RES, 0.2f), U(MP_DL_SEND, 0.3f), E };

/* --------------------------------------------------------------------- D: BASS --- */
static const sg_set_t S_SUBBASS[] = {        /* DDS 2 in the LFO range: the square SUB an octave down */
    U(MP_D1_WAVE, W1_SAW), U(MP_D2_RANGE, R2_LFO), U(MP_D2_MODE, D2_RING), U(MP_MIX, 0.55f), U(MP_LPF, 0.45f),
    U(MP_F_ENV, 0.35f), EU1(0.0f, 0.55f, 0.2f, 0.4f), EU2(0.0f, 0.6f, 0.8f, 0.35f), U(MP_V_MODE, VM_LEGATO),
    U(MP_V_BIN, 0), U(MP_L1_PHASE, 0), U(MP_OCTAVE, 1), E };
static const sg_set_t S_ACID[] = {           /* SOLO, DRIVE 2, a resonant envelope, the sequencer */
    U(MP_D1_WAVE, W1_SAW), U(MP_V_MODE, VM_SOLO), U(MP_LPF, 0.36f), U(MP_RES, 0.72f), U(MP_F_ENV, 0.55f),
    EU1(0.0f, 0.5f, 0.0f, 0.4f), EU2(0.0f, 0.6f, 0.75f, 0.35f), U(MP_DRIVE, DR_2), U(MP_DYN, KT_ON), U(MP_PORTA, 0.22f),
    U(MP_A_ON, 1), U(MP_A_MODE, AM_SEQ), U(MP_V_BIN, 0), U(MP_L1_PHASE, 0), U(MP_DL_SEND, 0.25f), U(MP_A_SYNC, 1),
    U(MP_DL_TIME, 10.0f / 15.0f), U(MP_DL_FB, 0.35f), E };
static const sg_set_t S_PLUCKBASS[] = {
    U(MP_D1_WAVE, W1_SQUARE), U(MP_D1_RANGE, R1_16), U(MP_MIX, 0.4f), U(MP_LPF, 0.44f), U(MP_RES, 0.3f), U(MP_F_ENV, 0.5f),
    EU1(0.0f, 0.5f, 0.0f, 0.42f), EU2(0.0f, 0.62f, 0.45f, 0.4f), U(MP_VCA_LEVEL, 0.8f), U(MP_DYN, KT_ON), U(MP_V_MODE, VM_LEGATO), U(MP_V_BIN, 0),
    U(MP_L1_PHASE, 0), E };
static const sg_set_t S_DRIVEBASS[] = {
    U(MP_D1_RANGE, R1_16), U(MP_MIX, 0.5f), U(MP_D2_WAVE, W2_SQUARE), U(MP_D2_RANGE, R2_16), U(MP_D2_TUNE, 0.5f + 0.08f / 14.0f),
    U(MP_LPF, 0.45f), U(MP_RES, 0.25f), U(MP_F_ENV, 0.4f), EU1(0.0f, 0.55f, 0.25f, 0.45f), U(MP_DRIVE, DR_2),
    U(MP_V_MODE, VM_LEGATO), U(MP_V_BIN, 0), U(MP_L1_PHASE, 0), E };
static const sg_set_t S_OCTBASS[] = {        /* UNISON in octaves */
    U(MP_V_MODE, VM_SOLO), U(MP_V_UNI, 1), U(MP_V_USIZE, US_OCT), U(MP_D1_RANGE, R1_16), U(MP_LPF, 0.42f),
    U(MP_F_ENV, 0.42f), U(MP_RES, 0.22f), EU1(0.0f, 0.55f, 0.2f, 0.45f), EU2(0.0f, 0.6f, 0.8f, 0.4f), U(MP_V_BIN, 0), E };
static const sg_set_t S_FMBASS[] = {
    U(MP_D1_WAVE, W1_SINE), U(MP_D1_RANGE, R1_16), U(MP_D2_WAVE, W2_SINE), U(MP_D2_RANGE, R2_16), U(MP_XMOD, 0.6f),
    U(MX(MS_ENV1, MD_XMOD), 0.78f), EU1(0.0f, 0.48f, 0.0f, 0.4f), U(MP_LPF, 0.7f), EU2(0.0f, 0.65f, 0.6f, 0.35f),
    U(MP_V_MODE, VM_LEGATO), U(MP_DYN, KT_ON), U(MP_V_BIN, 0), U(MP_VCA_LEVEL, 0.85f), E };
static const sg_set_t S_HOLLOW[] = {
    U(MP_D1_WAVE, W1_ALT), U(MP_D1_ALTA, 24), U(MP_D1_RANGE, R1_16), U(MP_LPF, 0.5f), U(MP_RES, 0.35f), U(MP_F_ENV, 0.3f),
    EU1(0.0f, 0.6f, 0.2f, 0.5f), EU2(0.0f, 0.7f, 0.7f, 0.45f), U(MP_V_MODE, VM_LEGATO), U(MP_V_BIN, 0), U(MP_VCA_LEVEL, 0.85f), E };
static const sg_set_t S_SEQBASS[] = {        /* a bassline on the sequencer: hold a key, it transposes */
    U(MP_D1_WAVE, W1_SQUARE), U(MP_MIX, 0.4f), U(MP_D2_RANGE, R2_16), U(MP_LPF, 0.4f), U(MP_RES, 0.45f), U(MP_F_ENV, 0.45f),
    EU1(0.0f, 0.5f, 0.0f, 0.4f), EU2(0.0f, 0.6f, 0.7f, 0.35f), U(MP_DYN, KT_ON), U(MP_V_MODE, VM_SOLO), U(MP_PORTA, 0.18f),
    U(MP_A_ON, 1), U(MP_A_MODE, AM_SEQ), U(MP_DRIVE, DR_1), U(MP_V_BIN, 0), E };

/* ----------------------------------------------------------- E: ARP, SEQ, MOTION --- */
static const sg_set_t S_ARPCASC[] = {        /* DUAL: two arpeggios at different divisions, an octave apart */
    DUAL, U(MP_A_ON, 1), U(MP_A_MODE, AM_UP), U(MP_A_RANGE, 1), U(MP_A_DIV, CD_16), U(MP_LPF, 0.55f), U(MP_F_ENV, 0.4f),
    EU1(0.0f, 0.5f, 0.0f, 0.45f), EU2(0.0f, 0.6f, 0.0f, 0.5f), U(MP_DL_SEND, 0.4f), U(MP_DL_FB, 0.4f), U(MP_PAN, 0.3f),
    U(MP_HOLD, 1),
    L(MP_A_ON, 1), L(MP_A_MODE, AM_DOWN), L(MP_A_DIV, CD_8T), L(MP_D1_WAVE, W1_SQUARE), L(MP_OCTAVE, 1), L(MP_LPF, 0.5f),
    L(MP_F_ENV, 0.35f), EL1(0.0f, 0.55f, 0.0f, 0.45f), EL2(0.0f, 0.62f, 0.0f, 0.5f), L(MP_PAN, 0.7f), L(MP_HOLD, 1),
    L(MP_VCA_LEVEL, 0.55f), E };
static const sg_set_t S_BINARP[] = {         /* binaural arpeggio: LFO 1 a half turn apart in the two ears */
    U(MP_A_ON, 1), U(MP_A_MODE, AM_UD), U(MP_A_RANGE, 2), U(MP_A_DIV, CD_16), U(MP_SUPER, SU_ON), U(MP_DETUNE, 0.35f),
    U(MP_LPF, 0.58f), U(MP_RES, 0.35f), U(MP_F_LFO1, 0.5f), U(MP_L1_PHASE, 0.5f), U(MP_L1_RATE, 0.3f),
    EU2(0.0f, 0.6f, 0.25f, 0.5f), U(MP_VCA_LEVEL, 0.8f), U(MP_DL_SEND, 0.5f), U(MP_A_SYNC, 1), U(MP_DL_TIME, 9.0f / 15.0f), U(MP_DL_FB, 0.45f), E };
static const sg_set_t S_SEQPULSE[] = {       /* a chord sequence with ties and accents */
    U(MP_SUPER, SU_HALF), U(MP_DETUNE, 0.3f), U(MP_LPF, 0.48f), U(MP_RES, 0.3f), U(MP_F_ENV, 0.45f), EU1(0.0f, 0.55f, 0.1f, 0.45f),
    EU2(0.0f, 0.6f, 0.5f, 0.4f), U(MP_DYN, KT_ON), U(MP_A_ON, 1), U(MP_A_MODE, AM_SEQ), U(MP_A_DIV, CD_8), U(MP_CH1, 1),
    U(MP_DL_SEND, 0.4f), U(MP_A_SYNC, 1), U(MP_DL_TIME, 10.0f / 15.0f), U(MP_DL_FB, 0.4f), E };
static const sg_set_t S_LOOPPERC[] = {       /* ENV 1 in LOOP: a pulsing filter that keytracks */
    U(MP_D1_WAVE, W1_SQUARE), U(MP_MIX, 0.3f), U(MP_E1_MODE, EM_LOOP), EU1(0.25f, 0.42f, 0.1f, 0.5f), U(MP_E1_KTRK, KT_HALF),
    U(MP_LPF, 0.38f), U(MP_RES, 0.5f), U(MP_F_ENV, 0.5f), EU2(0.3f, 0.7f, 0.9f, 0.6f), U(MP_DL_SEND, 0.35f), E };
static const sg_set_t S_HFDRONE[] = {        /* LFO 1 at audio rate, tracking the keys, into DDS 2's channel */
    U(MP_L1_WAVE, L1_HFTRK), U(MP_L1_MODE, LM_RESET), U(MP_L1_RATE, 0.431f),
    U(MP_MIX, 0.5f), U(MP_D2_WAVE, W2_SINE), U(MP_D2_RANGE, R2_LFO), U(MP_D1_WAVE, W1_SAW), U(MP_SUPER, SU_ON), U(MP_DETUNE, 0.2f),
    U(MP_LPF, 0.55f), U(MP_RES, 0.4f), U(MP_F_DDS2, 0.35f), U(MP_D2_TUNE, 0.25f), EU2(0.7f, 0.7f, 1.0f, 0.85f),
    U(MP_DL_SEND, 0.5f), U(MP_DL_TIME, 0.88f), U(MP_DL_FB, 0.6f), U(MP_CH2, 1), E };
static const sg_set_t S_METALRAIN[] = {      /* S&H on the cutoff, the two ears apart */
    U(MP_D1_WAVE, W1_ALT), U(MP_D1_ALTA, 29), U(MP_D1_ALTB, 28), U(MP_PWM_SRC, PS_LFO1), U(MP_PWM, 0.7f), U(MP_L1_WAVE, L1_SH),
    U(MP_L1_RATE, 0.55f), U(MP_L1_PHASE, 0.37f), U(MP_LPF, 0.68f), U(MP_RES, 0.45f), U(MP_F_LFO1, 0.5f),
    EU2(0.0f, 0.72f, 0.3f, 0.75f), U(MP_VCA_LEVEL, 0.8f), U(MP_DL_SEND, 0.55f), U(MP_DL_TIME, 0.74f), U(MP_DL_FB, 0.55f), E };
static const sg_set_t S_FREEZEPAD[] = {      /* a long delay to freeze (CC 69, or a footswitch) and play over */
    U(MP_SUPER, SU_ON), U(MP_DETUNE, 0.45f), U(MP_D1_WAVE, W1_TRI), U(MP_LPF, 0.62f), EU2(0.55f, 0.7f, 0.9f, 0.7f),
    U(MP_CH1, 1), U(MP_DL_SEND, 0.7f), U(MP_DL_TIME, 0.97f), U(MP_DL_FB, 0.7f), E };
static const sg_set_t S_WIND[] = {           /* noise through a resonant filter, LFO 2 sweeping it */
    U(MP_D1_WAVE, W1_NOISE), U(MP_PWM, 0.4f), U(MP_LPF, 0.55f), U(MP_RES, 0.78f), U(MP_KTRK, KT_ON), EU2(0.75f, 0.7f, 1.0f, 0.85f),
    U(MP_L2_TRIG, LT_ON), U(MP_L2_RATE, 0.22f), U(MP_L2_VCF, 0.5f), U(MP_L2_DDS, 0.0f), U(MP_L2_WAVE, L2_SINE),
    U(MP_DL_SEND, 0.5f), U(MP_DL_TIME, 0.85f), E };

/* the sequences (UPPER's) */
static const char Q_ACID[] = "C2! C2 C3~ C2 . Eb2! C2 Bb1~ C2 C2 . G2! C2 C3 Bb1 G1!";
static const char Q_SEQBASS[] = "C2! . C2 C3 . C2 Eb2 F2! . F2 C2 . G1! Bb1 C2 C3~";
static const char Q_PULSE[] = "C3+Eb3+G3! . C3+Eb3+G3 C3+Eb3+G3~ C3+F3+Ab3 . Bb2+D3+F3! . Bb2+Eb3+G3 . Bb2+Eb3+G3~ "
                              "Ab2+C3+Eb3 G2+B2+D3! . G2+C3+Eb3 .";

const sg_preset_t SG_LEGACY[] = {
    { "GEMEIN PAD", "PAD", S_GEMEIN, { 0, 0 } },        { "SUPER WIDE", "PAD", S_SUPERWIDE, { 0, 0 } },
    { "DRIFTING EARS", "PAD", S_DRIFTING, { 0, 0 } },   { "HALO STRINGS", "STRINGS", S_HALO, { 0, 0 } },
    { "GLASS CATHEDRAL", "PAD", S_CATHEDRAL, { 0, 0 } }, { "VOX ANGELS", "PAD", S_ANGELS, { 0, 0 } },
    { "TWIN ORBITS", "DUAL", S_ORBITS, { 0, 0 } },      { "SLOW BLOOM", "PAD", S_BLOOM, { 0, 0 } },
    { "GEMEIN POLY", "KEYS", S_GEMPOLY, { 0, 0 } },     { "ELECTRIC TINES", "KEYS", S_TINES, { 0, 0 } },
    { "DIGI KEYS", "KEYS", S_DIGIKEYS, { 0, 0 } },      { "PULSE CLAV", "KEYS", S_CLAV, { 0, 0 } },
    { "DRAWBARS", "ORGAN", S_DRAWBARS, { 0, 0 } },      { "SYNC HARPSI", "KEYS", S_HARPSI, { 0, 0 } },
    { "SOFT VIBES", "KEYS", S_VIBES, { 0, 0 } },        { "BASS / KEYS", "SPLIT", S_SPLITKEYS, { 0, 0 } },
    { "SUPER BRASS", "BRASS", S_BRASS, { 0, 0 } },      { "SYNC LEAD", "LEAD", S_SYNCLEAD, { 0, 0 } },
    { "FAT SOLO", "LEAD", S_FATSOLO, { 0, 0 } },        { "RING LEAD", "LEAD", S_RINGLEAD, { 0, 0 } },
    { "CROSS BELL", "BELL", S_CROSSBELL, { 0, 0 } },    { "PORTA LEAD", "LEAD", S_PORTALEAD, { 0, 0 } },
    { "RIBBON CRY", "LEAD", S_RIBBONCRY, { 0, 0 } },    { "FIFTH STACK", "LEAD", S_FIFTHS, { 0, 0 } },
    { "SUB BASS", "BASS", S_SUBBASS, { 0, 0 } },        { "ACID GEMEIN", "SEQ", S_ACID, { Q_ACID, 0 } },
    { "PLUCK BASS", "BASS", S_PLUCKBASS, { 0, 0 } },    { "DRIVE BASS", "BASS", S_DRIVEBASS, { 0, 0 } },
    { "OCTAVE BASS", "BASS", S_OCTBASS, { 0, 0 } },     { "FM BASS", "BASS", S_FMBASS, { 0, 0 } },
    { "HOLLOW BASS", "BASS", S_HOLLOW, { 0, 0 } },      { "SEQ BASS", "SEQ", S_SEQBASS, { Q_SEQBASS, 0 } },
    { "ARP CASCADE", "ARP", S_ARPCASC, { 0, 0 } },      { "BINAURAL ARP", "ARP", S_BINARP, { 0, 0 } },
    { "SEQ PULSE", "SEQ", S_SEQPULSE, { Q_PULSE, 0 } }, { "LOOP PERC", "MOTION", S_LOOPPERC, { 0, 0 } },
    { "HF DRONE", "DRONE", S_HFDRONE, { 0, 0 } },       { "METAL RAIN", "MOTION", S_METALRAIN, { 0, 0 } },
    { "FREEZE PAD", "FX", S_FREEZEPAD, { 0, 0 } },      { "WIND", "FX", S_WIND, { 0, 0 } },
    { "TWIN STORM", "CHIMERA", S_TWINSTORM, { 0, 0 } }, { "SHIMMER HALL", "CHIMERA", S_SHIMHALL, { 0, 0 } },
    { "FOLD BASS", "CHIMERA", S_FOLDBASS, { 0, 0 } },   { "CRUSHED CHOIR", "CHIMERA", S_CRUSHCHOIR, { 0, 0 } },
    { "MORPH PAD", "CHIMERA", S_MORPHPAD, { 0, 0 } },   { "SCAN BELLS", "CHIMERA", S_SCANBELLS, { 0, 0 } },
    { "INIT", "INIT", S_INIT, { 0, 0 } },
};
const int SG_NLEGACY = (int)(sizeof SG_LEGACY / sizeof SG_LEGACY[0]);

/* a hand set the faders, not a table: the ones in use a hair off their round values (each performance, each fader its
 * own way; the filter's cutoff least of all, nothing that is off turned on, the sound the same) */
static float hand(int preset, int p)
{
    unsigned h = (unsigned)(preset + 1) * 2654435761u ^ (unsigned)(p + 7) * 2246822519u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return (float)(h & 0xffff) / 65535.0f * 2.0f - 1.0f;     /* -1 .. 1 */
}
static void humanize(int preset, float *out)
{
    static const int FADERS[] = { MP_L1_RATE, MP_L1_DELAY, MP_DM_LFO1, MP_DM_ENV1, MP_DETUNE, MP_PWM, MP_XMOD, MP_HPF, MP_LPF,
                                  MP_RES, MP_F_ENV, MP_F_LFO1, MP_F_DDS2, MP_VCA_LEVEL, MP_VCA_LFO1, MP_VCA_DDS2, MP_E1_A,
                                  MP_E1_D, MP_E1_S, MP_E1_R, MP_E2_A, MP_E2_D, MP_E2_S, MP_E2_R, MP_DL_SEND };
    for (int m = 0; m < 2; m++)
        for (unsigned k = 0; k < sizeof FADERS / sizeof FADERS[0]; k++) {
            int q = FADERS[k], p = PP(m, q);
            float v = out[p];
            if (v <= 0.02f) continue;                           /* (off stays off) */
            float r = q == MP_LPF ? 0.010f : q == MP_RES || q == MP_HPF ? 0.012f : 0.022f;
            v += hand(preset, p) * r;
            if (v > 0.985f) v = 0.985f - 0.02f * (0.5f + 0.5f * hand(preset, p + 1));
            out[p] = v < 0.025f ? 0.025f : v;
        }
}

void sg_legacy_values(int i, float *out)
{
    for (int p = 0; p < SG_NPARAM; p++) out[p] = sg_param_info(p)->def;
    if (i < 0 || i >= SG_NLEGACY) return;
    for (const sg_set_t *s = SG_LEGACY[i].set; s->p >= 0; s++) out[s->p] = s->v;
    if (SG_LEGACY[i].set != S_INIT) humanize(i, out);
    /* (made with the envelope's shorter reach: the same sound on the longer one) */
    out[PU(MP_F_ENV)] = swtd_reach_upgrade(&ENV_REACH, out[PU(MP_F_ENV)]);
    out[PL(MP_F_ENV)] = swtd_reach_upgrade(&ENV_REACH, out[PL(MP_F_ENV)]);
}

static int note_of(const char *t, int len)
{
    static const int BASE[7] = { 9, 11, 0, 2, 4, 5, 7 };    /* A B C D E F G */
    if (len < 2) return -1;
    int c = toupper((unsigned char)t[0]);
    if (c < 'A' || c > 'G') return -1;
    int n = BASE[c - 'A'], k = 1;
    if (t[k] == '#') { n++; k++; } else if (t[k] == 'b') { n--; k++; }
    if (k >= len) return -1;
    int oct = atoi(t + k);
    return 12 * (oct + 1) + n;
}

void sg_seq_parse(const char *text, sg_seq_t *out)
{
    memset(out->note, -1, sizeof out->note);
    memset(out->flags, 0, sizeof out->flags);
    out->length = 16;
    if (!text) return;
    int step = 0;
    const char *s = text;
    while (*s && step < SG_SEQ_STEPS) {
        while (*s == ' ') s++;
        if (!*s) break;
        const char *e = s;
        while (*e && *e != ' ') e++;
        if (*s == '.') out->flags[step] |= SQ_REST;
        else {
            int k = 0;
            const char *a = s;
            while (a < e && k < SG_SEQ_NOTES) {
                const char *b = a;
                while (b < e && *b != '+' && *b != '~' && *b != '!') b++;
                int n = note_of(a, (int)(b - a));
                if (n >= 0 && n < 128) out->note[step][k++] = (int8_t)n;
                if (b < e && *b == '+') b++;
                a = b;
                if (a < e && (*a == '~' || *a == '!')) break;
            }
            for (const char *f = s; f < e; f++) {
                if (*f == '~') out->flags[step] |= SQ_SLIDE;
                if (*f == '!') out->flags[step] |= SQ_ACCENT;
            }
        }
        step++;
        s = e;
    }
    out->length = (int8_t)(step < 1 ? 16 : step);
}

void sg_legacy_seq(int i, int layer, sg_seq_t *out)
{
    const char *t = i >= 0 && i < SG_NLEGACY ? SG_LEGACY[i].seq[layer & 1] : 0;
    sg_seq_parse(t, out);
}

/* the factory: the INIT PATCH and three SIGNATURE sounds to learn from (GEMEIN PAD pad, GEMEIN POLY poly, DRIVE BASS bass) -
 * the rest is the player's to make. LEGACY (SG_LEGACY): the old bank, kept as their own programs for players who had it
 * (written once to a Legacy folder), for the MPC and the tests. */
const sg_preset_t SG_PRESETS[] = {
    { "INIT PATCH", "INIT", S_INIT, { 0, 0 } },
    { "GEMEIN PAD", "SIGNATURE", S_GEMEIN, { 0, 0 } },
    { "GEMEIN POLY", "SIGNATURE", S_GEMPOLY, { 0, 0 } },
    { "DRIVE BASS", "SIGNATURE", S_DRIVEBASS, { 0, 0 } },
};
const int SG_NPRESETS = 4;
static const int SG_PICK[4] = {46, 0, 8, 27};
void sg_preset_values(int i, float *out)
{
    sg_legacy_values(SG_PICK[i < 0 || i >= 4 ? 0 : i], out);
}
void sg_preset_seq(int i, int layer, sg_seq_t *out)
{
    sg_legacy_seq(SG_PICK[i < 0 || i >= 4 ? 0 : i], layer, out);
}
