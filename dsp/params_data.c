/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The parameters: names, kinds and defaults (the INIT PATCH: one sawtooth, the filter open, ENV 2 an organ-like
 * gate, BINAURAL on, POLY 1). Tables only; the functions are in params.c. */
#include "gemein.h"

static const char *const C_W1[] = { "SINE", "SAW", "TRI", "SQUARE", "NOISE", "ALT" };
static const char *const C_W2[] = { "SINE", "SAW", "SQUARE", "TRI", "NOISE", "PULSE" };
static const char *const C_R1[] = { "64'", "32'", "16'", "8'", "4'", "2'" };
static const char *const C_R2[] = { "LFO", "32'", "16'", "8'", "4'", "2'" };
static const char *const C_ALT[] = { "W1", "W2", "W3", "W4", "W5", "W6", "W7", "W8", "W9", "W10", "W11", "W12", "W13", "W14",
                                     "W15", "W16", "W17", "W18", "W19", "W20", "W21", "W22", "W23", "W24", "W25", "W26",
                                     "W27", "W28", "W29", "W30", "W31", "W32" };
static const char *const C_D2M[] = { "NORM", "RING", "SYNC" };
static const char *const C_TG[] = { "DDS 1", "1 + 2", "DDS 2" };
static const char *const C_SU[] = { "OFF", "1/2", "ON" };
static const char *const C_PS[] = { "MANUAL", "LFO 1", "ENV 1" };
static const char *const C_DR[] = { "OFF", "1", "2" };
static const char *const C_FE[] = { "ENV 1", "1 + 2", "ENV 2" };
static const char *const C_KT[] = { "OFF", "1/2", "ON" };
static const char *const C_VS[] = { "ENV 2", "GATE", "GATE + REL" };
static const char *const C_EM[] = { "NORMAL", "INVERT", "LOOP" };
static const char *const C_L1[] = { "TRI", "REV SAW", "S&H", "SQUARE", "HF", "HF TRK" };
static const char *const C_LM[] = { "FREE / NORM", "ONCE / DDS 1", "RESET / DDS 2" };
static const char *const C_VM[] = { "SOLO", "LEGATO", "POLY 1", "POLY 2" };
static const char *const C_US[] = { "1 HALF", "2 ALL", "3 OCTAVE", "4 FIFTH + OCT" };
static const char *const C_L2W[] = { "SINE", "REV SAW", "S&H", "SQUARE", "SAW", "NOISE" };
static const char *const C_LT[] = { "TRIG", "AT + TRIG", "ON (AT > BEND)" };
static const char *const C_OCT[] = { "-2", "-1", "0", "+1", "+2" };
static const char *const C_AM[] = { "UP", "DOWN", "U&D", "RANDOM", "SEQ" };
static const char *const C_AR[] = { "1", "2", "3", "4" };
static const char *const C_CD[] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T" };
static const char *const C_SW[] = { "OFF", "1", "2", "3", "4" };
static const char *const C_DSRC[] = { "OFF", "DDS 2", "LFO 2", "ENV 1", "VEL", "AT", "EXPR", "RIBN", "NOTE" };
static const char *const C_DDST[] = { "DDS 2 TUNE", "LPF", "VCF ENV", "VCF LFO 1", "VCF DDS 2", "VCA ENV LEVEL", "VCA LFO 1",
                                      "VCA DDS 2", "ENV 1 ATTACK", "ENV 1 SUSTAIN", "ENV 1 RELEASE", "ENV 2 ATTACK",
                                      "ENV 2 DECAY", "ENV 2 SUSTAIN", "ENV 2 RELEASE", "LFO 1 DELAY", "LFO 1 LR PHASE",
                                      "LFO 2 RATE", "LFO 2 DELAY", "DDS MOD LFO 1", "PW / DETUNE", "PORTAMENTO",
                                      "DELAY SEND", "DELAY FEEDBACK" };
static const char *const C_KM[] = { "SINGLE", "DUAL", "SPLIT" };
static const char *const C_LY[] = { "UPPER", "LOWER" };
static const char *const C_SL[] = { "UPPER", "LOWER", "BOTH" };
static const char *const C_Q[] = { "ECO 1X", "HIGH 2X", "ULTRA 4X" };
static const char *const C_FMD[] = { "LP 4", "LP 2", "BP", "HP" };
static const char *const C_RV[] = { "OFF", "PLATE", "HALL", "SHIMMER" };

const int SG_DIRECT_PARAM[NDD] = {
    MP_D2_TUNE, MP_LPF, MP_F_ENV, MP_F_LFO1, MP_F_DDS2, MP_VCA_LEVEL, MP_VCA_LFO1, MP_VCA_DDS2, MP_E1_A, MP_E1_S, MP_E1_R,
    MP_E2_A, MP_E2_D, MP_E2_S, MP_E2_R, MP_L1_DELAY, MP_L1_PHASE, MP_L2_RATE, MP_L2_DELAY, MP_DM_LFO1, MP_DETUNE, MP_PORTA,
    MP_DL_SEND, MP_DL_FB };

#define K(n, d) { n, PK_KNOB, 0, d, 0 }
#define B(n, d) { n, PK_BIPOLAR, 0, d, 0 }
#define S(n, d) { n, PK_SWITCH, 2, d, 0 }
#define C(n, c, d) { n, PK_CHOICE, sizeof c / sizeof c[0], d, c }

/* the matrix's amounts: "MOD <source> > <destination>" */
#define MXR(s, sn) \
    [MX(s, MD_L1RATE)] = B("MOD " sn " > LFO 1 RATE", 0.5f), [MX(s, MD_XMOD)] = B("MOD " sn " > CROSS MOD", 0.5f), \
    [MX(s, MD_WAVE)] = B("MOD " sn " > WAVE", 0.5f), [MX(s, MD_MIX)] = B("MOD " sn " > MIX", 0.5f), \
    [MX(s, MD_HPF)] = B("MOD " sn " > HPF", 0.5f), [MX(s, MD_RES)] = B("MOD " sn " > RES", 0.5f), \
    [MX(s, MD_E1DEC)] = B("MOD " sn " > ENV 1 DECAY", 0.5f), [MX(s, MD_DLTIME)] = B("MOD " sn " > DELAY TIME", 0.5f)
#define DRS(k) \
    [DR_SRC(k - 1)] = C("DIRECT " #k " SOURCE", C_DSRC, 0), [DR_DST(k - 1)] = C("DIRECT " #k " DEST", C_DDST, DD_LPF), \
    [DR_AMT(k - 1)] = B("DIRECT " #k " AMOUNT", 0.5f)

const sg_param_t SG_LAYER_PARAMS[MP_COUNT] = {
    [MP_D1_WAVE] = C("DDS 1 WAVE", C_W1, W1_SAW), [MP_D1_RANGE] = C("DDS 1 RANGE", C_R1, R1_8),
    [MP_D1_ALTA] = C("DDS 1 WAVE A", C_ALT, 0), [MP_D1_ALTB] = C("DDS 1 WAVE B", C_ALT, 1),
    [MP_D2_WAVE] = C("DDS 2 WAVE", C_W2, W2_SAW), [MP_D2_RANGE] = C("DDS 2 RANGE", C_R2, R2_8),
    [MP_D2_TUNE] = B("DDS 2 TUNE", 0.5f), [MP_D2_MODE] = C("DDS 2 MODE", C_D2M, D2_NORM),
    [MP_MIX] = K("MIX", 0.0f), [MP_PAN] = B("PAN", 0.5f),
    [MP_DM_LFO1] = K("DDS MOD LFO 1", 0.0f), [MP_DM_ENV1] = K("DDS MOD ENV 1", 0.0f), [MP_DM_TGT] = C("DDS MOD TARGET", C_TG, TG_BOTH),
    [MP_SUPER] = C("SUPER (DDS 1)", C_SU, SU_OFF), [MP_DETUNE] = K("PW / DETUNE", 0.0f), [MP_DRIFT] = K("DRIFT", 0.15f),
    [MP_PWM] = K("PWM / WAVE", 0.0f), [MP_PWM_SRC] = C("PWM / WAVE SOURCE", C_PS, PS_MAN), [MP_XMOD] = K("CROSS MOD", 0.0f),
    [MP_DRIVE] = C("DRIVE", C_DR, DR_OFF), [MP_HPF] = K("HPF", 0.0f), [MP_LPF] = K("LPF", 0.78f), [MP_RES] = K("RES", 0.0f),
    [MP_F_SRC] = C("VCF ENV SOURCE", C_FE, FE_ENV1), [MP_KTRK] = C("VCF KEYTRACK", C_KT, KT_HALF),
    [MP_F_ENV] = K("VCF ENV", 0.0f), [MP_F_LFO1] = K("VCF LFO 1", 0.0f), [MP_F_DDS2] = K("VCF DDS 2", 0.0f),
    [MP_DYN] = C("DYNAMICS", C_KT, KT_HALF), [MP_VCA_SRC] = C("VCA ENVELOPE", C_VS, VS_ENV2),
    [MP_VCA_LEVEL] = K("VCA ENV LEVEL", 0.631f), [MP_VCA_LFO1] = K("VCA LFO 1", 0.0f), [MP_VCA_DDS2] = K("VCA DDS 2", 0.0f),
    [MP_E1_AH] = K("ENV 1 ATTACK HOLD", 0.0f), [MP_E1_A] = K("ENV 1 ATTACK", 0.0f), [MP_E1_DH] = K("ENV 1 DECAY HOLD", 0.0f),
    [MP_E1_D] = K("ENV 1 DECAY", 0.5f), [MP_E1_S] = K("ENV 1 SUSTAIN", 0.5f), [MP_E1_R] = K("ENV 1 RELEASE", 0.45f),
    [MP_E1_KTRK] = C("ENV 1 KEYTRACK", C_KT, KT_OFF), [MP_E1_MODE] = C("ENV 1 MODE", C_EM, EM_NORM),
    [MP_E2_A] = K("ENV 2 ATTACK", 0.0f), [MP_E2_DH] = K("ENV 2 DECAY HOLD", 0.0f), [MP_E2_D] = K("ENV 2 DECAY", 0.5f),
    [MP_E2_S] = K("ENV 2 SUSTAIN", 1.0f), [MP_E2_R] = K("ENV 2 RELEASE", 0.35f),
    [MP_L1_RATE] = K("LFO 1 RATE", 0.45f), [MP_L1_DELAY] = K("LFO 1 DELAY", 0.0f), [MP_L1_PHASE] = K("LFO 1 LR PHASE", 0.25f),
    [MP_L1_WAVE] = C("LFO 1 WAVE", C_L1, L1_TRI), [MP_L1_MODE] = C("LFO 1 MODE", C_LM, LM_FREE),
    [MP_CH1] = S("CHORUS I", 0), [MP_CH2] = S("CHORUS II", 0),
    [MP_DL_TIME] = K("DELAY TIME", 0.75f), [MP_DL_FB] = K("DELAY FEEDBACK", 0.35f), [MP_DL_SEND] = K("DELAY SEND", 0.0f),
    [MP_V_MODE] = C("VOICE MODE", C_VM, VM_POLY1), [MP_V_UNI] = S("UNISON", 0), [MP_V_USIZE] = C("UNISON SIZE", C_US, US_ALL),
    [MP_V_BIN] = S("BINAURAL", 1),
    [MP_BEND_DDS] = K("BEND > DDS", 2.0f / 12.0f), [MP_BEND_VCF] = K("BEND > VCF", 0.0f),
    [MP_L2_WAVE] = C("LFO 2 WAVE", C_L2W, L2_SINE), [MP_L2_RATE] = K("LFO 2 RATE", 0.47f), [MP_L2_DELAY] = K("LFO 2 DELAY", 0.0f),
    [MP_L2_TRIG] = C("LFO 2 TRIGGER", C_LT, LT_TRIG), [MP_L2_RMOD] = K("LFO 2 RATE MOD", 0.0f),
    [MP_L2_DDS] = K("LFO 2 > DDS", 0.22f), [MP_L2_VCF] = K("LFO 2 > VCF", 0.0f), [MP_L2_VCA] = K("LFO 2 > VCA", 0.0f),
    [MP_DEST] = C("BEND / LFO 2 DEST", C_TG, TG_BOTH), [MP_PORTA] = K("PORTAMENTO", 0.0f), [MP_OCTAVE] = C("OCTAVE", C_OCT, 2),
    [MP_HOLD] = S("HOLD", 0),
    [MP_A_ON] = S("ARP / SEQ ON", 0), [MP_A_MODE] = C("ARP MODE", C_AM, AM_UP), [MP_A_RANGE] = C("ARP RANGE", C_AR, 0),
    [MP_A_DIV] = C("CLK DIV", C_CD, CD_16), [MP_A_SYNC] = S("CLOCK SYNC", 0), [MP_A_SWING] = C("SWING", C_SW, 0),
    MXR(MS_DDS2, "DDS 2"), MXR(MS_LFO2, "LFO 2"), MXR(MS_ENV1, "ENV 1"), MXR(MS_VEL, "VEL"), MXR(MS_AT, "AT"),
    MXR(MS_EXPR, "EXPR"), MXR(MS_RIBN, "RIBN"), MXR(MS_NOTE, "NOTE"),
    DRS(1), DRS(2), DRS(3), DRS(4), DRS(5), DRS(6),
};

const sg_param_t SG_GLOBAL_PARAMS[SG_NPARAM - P_KEYMODE] = {
#define G(p) [(p) - P_KEYMODE]
    G(P_KEYMODE) = C("KEYBOARD", C_KM, KM_SINGLE), G(P_LAYER) = C("LAYER", C_LY, LY_UPPER), G(P_SPLIT) = K("SPLIT POINT", 0.5f),
    G(P_LDETUNE) = B("LOWER DETUNE", 0.5f), G(P_PDETUNE) = B("PERF DETUNE", 0.5f),
    G(P_TEMPO) = K("TEMPO", (120.0f - 30.0f) / 270.0f), G(P_TRANSPOSE) = B("TRANSPOSE", 0.5f), G(P_FINE) = B("FINE TUNE", 0.5f),
    G(P_SEL_PORTA) = C("PORTAMENTO / OCTAVE LAYER", C_SL, SL_BOTH), G(P_SEL_DEST) = C("BEND / LFO 2 LAYER", C_SL, SL_BOTH),
    G(P_QUALITY) = C("QUALITY", C_Q, Q_HIGH), G(P_VOLUME) = K("MASTER VOLUME", 0.8f),
    G(P_CHIMERA) = S("CHIMERA", 0), G(P_XFM) = K("CHIMERA U>L FM", 0.0f), G(P_XRING) = K("CHIMERA RING", 0.0f),
    G(P_MORPH) = K("CHIMERA MORPH", 0.0f), G(P_SCAN) = K("CHIMERA SCAN", 0.0f), G(P_SCANMOD) = K("CHIMERA SCAN LFO", 0.0f),
    G(P_FMODE) = C("CHIMERA FILTER", C_FMD, FMD_LP4), G(P_FOLD) = K("CHIMERA FOLD", 0.0f), G(P_DIRT) = K("CHIMERA DIRT", 0.0f),
    G(P_CRUSH) = K("CHIMERA CRUSH", 0.0f), G(P_REV) = C("CHIMERA REVERB", C_RV, RV_OFF), G(P_REVSIZE) = K("CHIMERA REVERB SIZE", 0.5f),
    G(P_REVMIX) = K("CHIMERA REVERB MIX", 0.3f), G(P_PINGPONG) = S("CHIMERA PING-PONG", 0), G(P_RIBHOLD) = S("RIBBON HOLD", 0),
    G(P_MPE) = S("MPE", 0),
#undef G
};
