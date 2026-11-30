/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The parameters' functions (the tables: params_data.c): the whole table (the layer's parameters twice, their names
 * with "UPPER" / "LOWER" in front, then the performance's) and the values as text. */
#include "gemein.h"
#include "curves.h"
#include <stdio.h>
#include <string.h>

static sg_param_t table[SG_NPARAM];
static char names[2][MP_COUNT][48];
static int built = 0;

static void build(void)
{
    if (built) return;
    for (int m = 0; m < 2; m++)
        for (int i = 0; i < MP_COUNT; i++) {
            snprintf(names[m][i], sizeof names[m][i], "%s %s", m ? "LOWER" : "UPPER", SG_LAYER_PARAMS[i].name);
            table[PP(m, i)] = SG_LAYER_PARAMS[i];
            table[PP(m, i)].name = names[m][i];
        }
    for (int i = P_KEYMODE; i < SG_NPARAM; i++) table[i] = SG_GLOBAL_PARAMS[i - P_KEYMODE];
    built = 1;
}

const sg_param_t *sg_param_info(int p)
{
    if (p < 0 || p >= SG_NPARAM) return 0;
    build();
    return &table[p];
}
float sg_param_max(int p)
{
    const sg_param_t *i = sg_param_info(p);
    if (!i) return 1;
    return i->kind == PK_CHOICE ? (float)(i->count - 1) : 1.0f;
}
int sg_param_layer(int p) { return p < P_LOWER ? 0 : p < P_KEYMODE ? 1 : -1; }
const char *sg_param_label(int p)
{
    if (p < 0 || p >= SG_NPARAM) return "?";
    return p < P_KEYMODE ? SG_LAYER_PARAMS[p % MP_COUNT].name : SG_GLOBAL_PARAMS[p - P_KEYMODE].name;
}

static void hz_text(float hz, char *out, int len)
{
    if (hz < 10.0f) snprintf(out, (size_t)len, "%.2f Hz", hz);
    else if (hz < 1000.0f) snprintf(out, (size_t)len, "%.0f Hz", hz);
    else snprintf(out, (size_t)len, "%.2f kHz", hz / 1000.0f);
}
static void time_text(float s, char *out, int len)
{
    if (s <= 0.0f) snprintf(out, (size_t)len, "0 ms");
    else if (s < 0.0095f) snprintf(out, (size_t)len, "%.1f ms", s * 1000.0f);
    else if (s < 1.0f) snprintf(out, (size_t)len, "%.0f ms", s * 1000.0f);
    else snprintf(out, (size_t)len, "%.2f s", s);
}
static void note_text(int n, char *out, int len)
{
    static const char *const N[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    snprintf(out, (size_t)len, "%s%d", N[((n % 12) + 12) % 12], n / 12 - 1);
}

void sg_value_text(int i, float v, char *out, int len)
{
    const sg_param_t *d = sg_param_info(i);
    if (!d) { snprintf(out, (size_t)len, "?"); return; }
    if (d->kind == PK_CHOICE) {
        int k = (int)lroundf(v); k = k < 0 ? 0 : k >= d->count ? d->count - 1 : k;
        if (i < P_KEYMODE && (i % MP_COUNT == MP_D1_ALTA || i % MP_COUNT == MP_D1_ALTB)) {
            snprintf(out, (size_t)len, "W%d %s", k + 1, sg_alt_name(k));
            return;
        }
        snprintf(out, (size_t)len, "%s", d->choice[k]);
        return;
    }
    if (d->kind == PK_SWITCH) { snprintf(out, (size_t)len, "%s", v > 0.5f ? "ON" : "OFF"); return; }
    if (i < P_KEYMODE) {
        switch (i % MP_COUNT) {
        case MP_LPF: hz_text(uc_lpf(v), out, len); return;
        case MP_HPF: hz_text(uc_hpf(v), out, len); return;
        case MP_E1_A: case MP_E1_D: case MP_E1_R: case MP_E2_A: case MP_E2_D: case MP_E2_R: time_text(uc_time(v), out, len); return;
        case MP_E1_AH: case MP_E1_DH: case MP_E2_DH: time_text(uc_hold(v), out, len); return;
        case MP_L1_DELAY: case MP_L2_DELAY: time_text(uc_delay(v), out, len); return;
        case MP_PORTA: time_text(uc_porta(v), out, len); return;
        case MP_L1_RATE: hz_text(uc_lfo1(v, 0), out, len); return;
        case MP_L2_RATE: hz_text(uc_lfo2(v), out, len); return;
        case MP_L1_PHASE: snprintf(out, (size_t)len, "%.0f deg", v * 360.0f); return;
        case MP_D2_TUNE: snprintf(out, (size_t)len, "%+.2f st", uc_semi7(v)); return;
        case MP_DL_TIME: time_text(uc_dltime(v), out, len); return;
        case MP_VCA_LEVEL: snprintf(out, (size_t)len, "%+.1f dB", uc_vcadb(v)); return;
        case MP_BEND_DDS: snprintf(out, (size_t)len, "%.1f st", v * 12.0f); return;
        case MP_PAN:
            if (fabsf(v - 0.5f) < 0.005f) snprintf(out, (size_t)len, "C");
            else snprintf(out, (size_t)len, "%s%.0f", v < 0.5f ? "L" : "R", fabsf(uc_bip(v)) * 50.0f);
            return;
        default: break;
        }
    } else {
        switch (i) {
        case P_SPLIT: note_text(uc_split(v), out, len); return;
        case P_TEMPO: snprintf(out, (size_t)len, "%.0f BPM", uc_tempo(v)); return;
        case P_TRANSPOSE: snprintf(out, (size_t)len, "%+.0f st", uc_transpose(v)); return;
        case P_FINE: snprintf(out, (size_t)len, "%+.0f ct", uc_fine(v)); return;
        case P_LDETUNE: case P_PDETUNE: snprintf(out, (size_t)len, "%+.2f st", uc_semi7(v)); return;
        case P_VOLUME: snprintf(out, (size_t)len, "%+.1f dB", v <= 0.001f ? -96.0f : 20.0f * log10f(1.585f * v * v)); return;
        default: break;
        }
    }
    if (d->kind == PK_BIPOLAR) { snprintf(out, (size_t)len, "%+.0f%%", uc_bip(v) * 100.0f); return; }
    snprintf(out, (size_t)len, "%.1f", v * 10.0f);
}
