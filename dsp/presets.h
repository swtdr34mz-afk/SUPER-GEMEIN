/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
#pragma once
#include "gemein.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { int p; float v; } sg_set_t;            /* a parameter and its value; p -1 ends a list */
typedef struct {
    const char *name, *category;
    const sg_set_t *set;
    const char *seq[2];                                  /* UPPER's and LOWER's sequence as text (or 0) */
} sg_preset_t;
extern const sg_preset_t SG_PRESETS[];
extern const int SG_NPRESETS;                 /* INIT PATCH + three SIGNATURE sounds */
extern const sg_preset_t SG_LEGACY[];                /* the old bank (Legacy folder, MPC, tests) */
extern const int SG_NLEGACY;
void sg_legacy_values(int i, float *out);
void sg_preset_values(int i, float *out);                /* every parameter's value in factory sound i (SG_NPARAM) */
/* a factory sound's sequence for a layer (an empty one when it has none) */
void sg_preset_seq(int i, int layer, sg_seq_t *out);
void sg_legacy_seq(int i, int layer, sg_seq_t *out);
/* a sequence from text: notes ("C3", chords "C3+E3+G3"), "." a rest; after a note "~" ties it to the next step
 * (SLIDE) and "!" accents it */
void sg_seq_parse(const char *text, sg_seq_t *out);

#ifdef __cplusplus
}
#endif
