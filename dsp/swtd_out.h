/* swtd_out.h - the output stage taken over from OBERBUERGERMEISTER (12.12.2026), for the C engines.
 * What makes a big chord come out like an analogue desk and not like a digital clipper:
 *   - a little weight under 120 Hz, the top rounded only far past full level (clean for chords);
 *   - a guard against shrill highs: only when the part over about 6 kHz alone is loud is it turned down;
 *   - a limiter that rides the gain (down within 0.8 ms, up again over 150 ms) instead of shaping the wave:
 *     a loud chord comes out quieter, never distorted - the soft knee is only the last safety, never past -3 dBFS.
 * Use: swtd_out_t o; swtd_out_init(&o, sr); per sample swtd_out_tick(&o, &l, &r); */
#ifndef SWTD_OUT_H
#define SWTD_OUT_H
#include <math.h>
#include <string.h>

typedef struct {
    float warm[2], warm_k, hf_lp[2][3], hf_e, hf_k, lim_g, lim_a, lim_k;
} swtd_out_t;

static inline float swtd_out_soft(float x)   /* a gentle tanh (Pade, flat at +-3) */
{
    float x2;
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
/* clean up to t, then a soft knee that never passes c */
static inline float swtd_out_knee(float x, float t, float c)
{
    float a = fabsf(x), r, y;
    if (a <= t) return x;
    r = c - t;
    y = t + r * swtd_out_soft((a - t) / r);
    return x < 0.0f ? -y : y;
}
static inline float swtd_out_flush(float x) { return fabsf(x) < 1e-15f ? 0.0f : x; }

static inline void swtd_out_reset(swtd_out_t *o)
{
    memset(o->warm, 0, sizeof o->warm);
    memset(o->hf_lp, 0, sizeof o->hf_lp);
    o->hf_e = 0.0f;
    o->lim_g = 1.0f;
}
static inline void swtd_out_init(swtd_out_t *o, float sr)
{
    o->warm_k = 1.0f - expf(-6.2831853f * 120.0f / sr);
    o->hf_k = 1.0f - expf(-6.2831853f * 6000.0f / sr);
    o->lim_k = 1.0f - expf(-1.0f / (0.15f * sr));
    o->lim_a = 1.0f - expf(-1.0f / (0.0008f * sr));
    swtd_out_reset(o);
}
/* the mixer before the filter, run hot (call it at the filter's rate if that is oversampled): pushed, it rounds off
 * a little lopsided - even harmonics, the analogue weight */
static inline float swtd_hot_mix(float in)
{
    float hot = in * 1.12f;
    return 1.5f * swtd_out_soft((hot + 0.05f * hot * hot) * (1.0f / 1.5f));
}
/* one stereo sample */
static inline void swtd_out_tick(swtd_out_t *o, float *pl, float *pr)
{
    float lr[2], lo[2], hl, hr, a, cut, pk, want;
    int c, k;
    lr[0] = *pl;
    lr[1] = *pr;
    for (c = 0; c < 2; c++) {
        o->warm[c] = swtd_out_flush(o->warm[c] + (lr[c] - o->warm[c]) * o->warm_k);
        lr[c] = swtd_out_knee(lr[c] + 0.22f * o->warm[c], 0.9f, 1.3f);
        lo[c] = lr[c];
        for (k = 0; k < 3; k++) {
            o->hf_lp[c][k] = swtd_out_flush(o->hf_lp[c][k] + (lo[c] - o->hf_lp[c][k]) * o->hf_k);
            lo[c] = o->hf_lp[c][k];
        }
    }
    hl = lr[0] - lo[0];
    hr = lr[1] - lo[1];
    a = fmaxf(fabsf(hl), fabsf(hr));
    o->hf_e = a > o->hf_e ? o->hf_e + (a - o->hf_e) * 0.02f : swtd_out_flush(o->hf_e * 0.9995f);
    cut = (o->hf_e - 0.25f) * 2.5f;
    cut = cut < 0.0f ? 0.0f : cut > 0.85f ? 0.85f : cut;
    lr[0] -= cut * hl;
    lr[1] -= cut * hr;
    pk = fmaxf(fabsf(lr[0]), fabsf(lr[1]));
    want = pk > 0.62f ? 0.62f / pk : 1.0f;
    o->lim_g += (want - o->lim_g) * (want < o->lim_g ? o->lim_a : o->lim_k);
    *pl = swtd_out_knee(lr[0] * o->lim_g, 0.67f, 0.708f);
    *pr = swtd_out_knee(lr[1] * o->lim_g, 0.67f, 0.708f);
    if (!(*pl - *pl == 0.0f) || !(*pr - *pr == 0.0f)) {   /* (not finite; no isfinite: C and C++ alike) */   /* (a broken number: silence, the stage from the start) */
        *pl = *pr = 0.0f;
        swtd_out_reset(o);
    }
}
#endif
