/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH's DIRT: how SYNTH and BASS meet their saturation. What comes in is first brought to one level: a gain that sees sixteen samples ahead, so
 * a chord of five or a filter that rings never runs into the ceiling. Then the curve, and how far into it is the knob's: 0 is clean, 100 is all of it.
 * The peaks come out the same height whatever the knob says. */
enum { DT_SYNTH, DT_BASS, NDT };
#define DIRT_DEF 30
static volatile uint8_t dirt[NDT] = {DIRT_DEF, DIRT_DEF};
typedef struct { float g, dg, env, pk, k, mk, d[2][16]; uint32_t n; } hot_t;
static inline float hot_s(float x) { x = x > 3.0f ? 3.0f : x < -3.0f ? -3.0f : x; const float q = x * x; return x * (27.0f + q) / (27.0f + 9.0f * q); }
static float dirt_mul(float drive, int of)       /* a drive of the sound's own, under the knob: 50 as it is, 0 none of it */
{
    const float v = 0.6f * fm_exp2f(fm_log2f(drive * 1.6667f) * (float)dirt[of] * 0.02f);
    return v > 8.0f ? 8.0f : v;
}
static inline __attribute__((always_inline)) void hot_run(hot_t *h, float *l, float *r, int of, float full)      /* full: the level under which it is left alone; r 0: one side */
{
    const uint32_t i = h->n++ & 15u;
    const float a = fm_fabsf(*l), x = h->d[0][i], g = h->g += h->dg, mk = h->mk;
    float pk = h->pk;
    if (a > pk) pk = a;
    h->d[0][i] = *l;
    *l = hot_s(x * g) * mk;
    if (r) {
        const float b = fm_fabsf(*r), y = h->d[1][i];
        if (b > pk) pk = b;
        h->d[1][i] = *r;
        *r = hot_s(y * g) * mk;
    }
    h->pk = pk;
    if ((i & 7u) != 7u) return;
    h->env *= 0.9964f;                           /* back in a tenth of a second */
    if (h->pk > h->env) h->env = h->pk < 99.0f ? h->pk : 99.0f;
    h->pk = 0.0f;
    const float to = 0.35f * fm_exp2f((float)dirt[of] * 0.035f);
    h->k += (to - h->k) * 0.03f;
    h->mk = 1.0f / hot_s(h->k);
    h->dg = (h->k / (h->env > full ? h->env : full) - h->g) * 0.125f;
}

/* a sum that may grow past what it is meant for: turned down at once when it does, back in a third of a second, and untouched under "top" */
typedef struct { float pk, env, g, dg; uint32_t n; } lim_t;
#ifdef PLAT_HOST
static float lim_most[2];                    /* for the tests: the loudest that came out of the tails and of the mix */
#endif
#define WET_TOP 0.75f
#define MIX_TOP 1.45f
static inline __attribute__((always_inline)) void lim_run(lim_t *h, float *l, float *r, float top)
{
    const float a = fm_fabsf(*l), b = fm_fabsf(*r), m = a > b ? a : b, g = h->g += h->dg;
    if (m > h->pk) h->pk = m;
    *l *= g; *r *= g;
    if (++h->n & 7u) return;
    h->env *= 0.9989f;
    if (h->pk > h->env) h->env = h->pk < 99.0f ? h->pk : 99.0f;      /* (what is not a number is not greater) */
    h->pk = 0.0f;
    h->dg = ((h->env > top ? top / h->env : 1.0f) - g) * 0.125f;
}
