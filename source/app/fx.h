/* SPDX-License-Identifier: MPL-2.0 */
/* MemCard FX page: 26 effects and 4 amounts, separately for the break and the pads. Runs at 22050 Hz.
 * The layout follows Nightporter's FX menu. Inserts in series on each target; reverb and delay are sends.
 * With everything off the sound goes through unchanged. */

enum { T_BREAK, T_PAD, T_BASS, T_SHOT, T_DRUM, T_LAY, NT };   /* SHOT: the black keys' effects and voices */
#define NTS 4                                  /* the channels MemCard's own save has: the drums are in ours */
enum { FX_CHORUS, FX_FLANGER, FX_PHASER, FX_DRIVE, FX_CRUSH, FX_REVERB, FX_DELAY, FX_LOWPASS, FX_HIPASS,
       FX_GATE8, FX_GATE16, FX_PUMP, FX_TREMOLO, FX_AUTOPAN, FX_VIBRATO, FX_WAH, FX_SWEEP, FX_FREEZE, FX_CYMBAL,
       FX_RADIO, FX_ROLL8, FX_ROLL16, FX_REVERSE, FX_TAPESTOP, FX_GATE3, FX_MUTE, NFX };
/* ROXTECH: sixteen of them, one per white key; the others keep their number (old saves) and none of their code */
#define NFK 16
static const uint8_t FXK[NFK] = {FX_LOWPASS, FX_HIPASS, FX_SWEEP, FX_PHASER, FX_DRIVE, FX_CRUSH, FX_REVERB, FX_DELAY,
                                 FX_GATE8, FX_GATE16, FX_PUMP, FX_FREEZE, FX_ROLL8, FX_ROLL16, FX_REVERSE, FX_TAPESTOP};
#define FB(x) (1u << (x))
#define FX_KEEP (FB(FX_LOWPASS) | FB(FX_HIPASS) | FB(FX_SWEEP) | FB(FX_PHASER) | FB(FX_DRIVE) | FB(FX_CRUSH) | FB(FX_REVERB) | FB(FX_DELAY) \
                 | FB(FX_GATE8) | FB(FX_GATE16) | FB(FX_PUMP) | FB(FX_FREEZE) | FB(FX_ROLL8) | FB(FX_ROLL16) | FB(FX_REVERSE) | FB(FX_TAPESTOP))
#define FXG(x) (FX_KEEP >> (x) & 1u ? g[x] : 0.0f)
enum { AM_CHORUS, AM_REVERB, AM_DELAY, AM_DRIVE, NAM };

static volatile uint32_t fx_mask[NT];
static volatile uint8_t fx_am[NT][NAM] = {{0, 50, 0, 0}, {0, 50, 0, 0}, {0, 0, 0, 0}, {0, 50, 0, 0}, {0, 8, 0, 0}, {0, 0, 0, 0}};   /* reverb 50 = the normal send */
static float fxg[NT][NFX];                  /* each effect fades in and out (no clicks) */
static float fx_rv[NT] = {1.0f, 1.0f, 0.0f, 1.0f}, fx_dl[NT], fx_dr[NT];
static float fx_act[NT];                         /* what fx_process needs to know to stand aside */

#define CH_N 1024                           /* chorus and vibrato */
#define RB_N 4096                           /* rolls, reverse, tape stop: 0.37 s at 11025 Hz */
#define RB_MAX (2 * RB_N - 4)               /* the same, in 22050 Hz samples */
/* the pool holds four targets' buffers; the other two live in ordinary RAM */
static int16_t ch_a[4][CH_N] PLAT_POOL, ch_b[2][CH_N];
static int16_t rb_a[4][RB_N] PLAT_POOL, rb_b[2][RB_N];
static int16_t *const fx_ch[NT] = {ch_a[0], ch_a[1], ch_b[0], ch_b[1], ch_a[2], ch_a[3]};
static int16_t *const fx_rb[NT] = {rb_a[0], rb_a[1], rb_b[0], rb_b[1], rb_a[2], rb_a[3]};

typedef struct { float ap[4], lp, lp2, hp, hp2, hold, sw, sw2; } fxc_t;      /* one side's memory */
typedef struct {
    fxc_t c[2];
    float ch_ph, cd[2], cdd[2], lag, vel, keep;
    int cnt, chw, rbw, pos, half, still, same, at; float ra, rb;      /* at, ra, rb: the two records TAPE STOP is between */
} fxs_t;
static fxs_t fxs[NT];
/* what each track has on, worked out with the ramps, so that a sample asks once. The tenth and on read the clock */
enum { FP_CHORUS = 1, FP_ROLL = 2, FP_STOP = 4, FP_DRIVE = 8, FP_CRUSH = 16, FP_PHASER = 32, FP_LOW = 64, FP_HIGH = 128, FP_SWEEP = 256, FP_GATE = 512 };
static uint16_t fx_plan[NT];
static struct { float g8, g16, gp, sw, pha, dpha; } fxt = {.g8 = 1.0f, .g16 = 1.0f, .gp = 1.0f, .pha = 0.55f};      /* the same for every track: worked out once a sample */

#define FRAC(x) ((x) - (float)(int)(x))
static float flush(float x) { return x > -1e-15f && x < 1e-15f ? 0.0f : x; }
static void wrap1(float *p, float d) { *p += d; if (*p >= 1.0f) *p -= 1.0f; }

static float fx_dull;                        /* 0 .. 1: how many of the tracks have lost their highs to LOWPASS, TAPE STOP or SWEEP. What the output adds of its own would be heard then */
static uint8_t fx_idle[NT];                  /* a track with nothing on it; looked at with the ramps */
static void fx_ramp(void)
{
    static uint32_t n;
    if (n++ & 31u) return;                   /* every 32 samples is enough (the coefficients below are four times those of every 8) */
    static float ph;                         /* the phaser's slow turn, a line from one look to the next */
    wrap1(&ph, 32.0f * 0.35f / SR);
    fxt.dpha = (0.55f + 0.38f * fm_sin_turns(ph) - fxt.pha) * (1.0f / 32.0f);
    float dull = 0.0f;
    for (int i = 0; i < NT; i++) {
        uint32_t m = fx_mask[i] | (i == T_BREAK ? brk_fx : 0u);
        if (guard >= 3) m &= ~(FB(FX_PHASER) | FB(FX_SWEEP));      /* the guard's last steps: the dearest go, fading, before the sound can break */
        if (guard >= 4) m &= ~(FB(FX_DRIVE) | FB(FX_CRUSH));
        static uint32_t was[NT];             /* settled: 255 looks with the same effects, and they are all the way in or out */
        static uint8_t same[NT];
        static float sum[NT];
        if (m != was[i]) { was[i] = m; same[i] = 0; }
        const int still = same[i] == 255u;
        if (!still) {
            same[i]++;
            for (int k = 0; k < NFK; k++) {
                const int e = FXK[k];
                fxg[i][e] = same[i] == 255u ? (float)(m >> e & 1u) : flush(fxg[i][e] + ((float)(m >> e & 1u) - fxg[i][e]) * 0.092f);
            }
        }
        float rv = (float)fx_am[i][AM_REVERB] * 0.02f, dl = (float)fx_am[i][AM_DELAY] * 0.007f;
        float dr = guard >= 4 ? 0.0f : (float)fx_am[i][AM_DRIVE] * 0.01f;
        rv += (3.0f - rv) * fxg[i][FX_REVERB];
        if (dl < 0.7f * fxg[i][FX_DELAY]) dl = 0.7f * fxg[i][FX_DELAY];
        if (dr < 0.7f * fxg[i][FX_DRIVE]) dr = 0.7f * fxg[i][FX_DRIVE];
        fx_rv[i] += (rv - fx_rv[i]) * 0.063f;
        fx_dl[i] = flush(fx_dl[i] + (dl - fx_dl[i]) * 0.092f);
        fx_dr[i] = flush(fx_dr[i] + (dr - fx_dr[i]) * 0.092f);
        if (!still) {
            sum[i] = 0.0f;
            for (int k = 0; k < NFK; k++) {
                const int e = FXK[k];
                if (e != FX_REVERB && e != FX_DELAY && e != FX_FREEZE) sum[i] += fxg[i][e];
            }
        }
        const float act = fx_dr[i] + sum[i];
        fx_act[i] = act;
        const float *g = fxg[i];
        fxs_t *s = &fxs[i];
        uint32_t f = 0;
        if (fx_am[i][AM_CHORUS]) f |= FP_CHORUS;
        if (g[FX_ROLL8] > 0.5f || g[FX_ROLL16] > 0.5f || g[FX_REVERSE] > 0.5f) f |= FP_ROLL;
        if (g[FX_TAPESTOP] > 0.001f) f |= FP_STOP;
        if (fx_dr[i] > 0.001f) f |= FP_DRIVE;
        if (g[FX_CRUSH] > 0.001f) f |= FP_CRUSH;
        if (g[FX_PHASER] > 0.001f) f |= FP_PHASER;
        if (g[FX_LOWPASS] > 0.001f) f |= FP_LOW;
        if (g[FX_HIPASS] > 0.001f) f |= FP_HIGH;
        if (g[FX_SWEEP] > 0.001f) f |= FP_SWEEP;
        if (g[FX_GATE8] + g[FX_GATE16] + g[FX_PUMP] > 0.001f) f |= FP_GATE;
        if (f & FP_CHORUS) {                 /* its two delays, a line as well */
            wrap1(&s->ch_ph, 32.0f * 0.6f / SR);
            for (int c = 0; c < 2; c++) {
                const float d = (9.0f + 3.0f * fm_sin_turns(s->ch_ph + (c ? 0.25f : 0.0f))) * (SR / 1000.0f);
                if (!(fx_plan[i] & FP_CHORUS)) s->cd[c] = d;
                s->cdd[c] = (d - s->cd[c]) * (1.0f / 32.0f);
            }
        }
        for (int c = 0; c < 2; c++) {        /* what fades for ever stops here */
            fxc_t *k = &s->c[c];
            for (int j = 0; j < 4; j++) k->ap[j] = flush(k->ap[j]);
            if (f & FP_LOW) { k->lp = flush(k->lp); k->lp2 = flush(k->lp2); } else k->lp = k->lp2 = 0.0f;
            if (f & FP_HIGH) { k->hp = flush(k->hp); k->hp2 = flush(k->hp2); } else k->hp = k->hp2 = 0.0f;
            k->sw = flush(k->sw); k->sw2 = flush(k->sw2);
        }
        fx_plan[i] = (uint16_t)f;
        fx_idle[i] = !f;
        const float a = g[FX_LOWPASS] > g[FX_TAPESTOP] ? g[FX_LOWPASS] : g[FX_TAPESTOP], b = 0.7f * g[FX_SWEEP];
        dull += a > b ? a : b;
    }
    fx_dull += (dull * (1.0f / (float)NT) - fx_dull) * (dull > 0.0f ? 0.1f : 0.01f);
}

/* once a sample, before the tracks: the gates open on the first half, PUMP ducks on every beat and comes back, SWEEP closes and opens over a bar */
static void fx_time(float t16)
{
    uint32_t any = 0;
    for (int i = 0; i < NT; i++) any |= fx_plan[i];
    fxt.pha += fxt.dpha;
    if (any & FP_GATE) {
        const float f8 = FRAC(t16 * 0.5f), f16 = FRAC(t16), e = fm_clampf(FRAC(t16 * 0.25f) * 1.6f, 0.0f, 1.0f);
        fxt.g8 = fm_clampf((0.5f - f8) * 30.0f, 0.0f, 1.0f) * fm_clampf(f8 * 60.0f, 0.0f, 1.0f) - 1.0f;
        fxt.g16 = fm_clampf((0.55f - f16) * 16.0f, 0.0f, 1.0f) * fm_clampf(f16 * 30.0f, 0.0f, 1.0f) - 1.0f;
        fxt.gp = 0.9f * e * e - 0.9f;
    }
    if (any & FP_SWEEP) { const float tr = fm_fabsf(t16 * 0.125f - 1.0f); fxt.sw = 0.02f + 0.55f * tr * tr; }
}

#define FX_IN static inline __attribute__((always_inline))
FX_IN float fx_lim(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
FX_IN int16_t fx_s16(float x) { const int32_t v = (int32_t)x; return (int16_t)(v < -32767 ? -32767 : v > 32767 ? 32767 : v); }
FX_IN float fx_sat(float x) { x = fx_lim(x, -3.0f, 3.0f); return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }      /* tanh, near enough */
FX_IN float ch_read(int i, float back)      /* "back" samples ago, from the chorus buffer */
{
    float p = (float)fxs[i].chw - back + (float)CH_N;
    int k = (int)p;
    float f = p - (float)k, a = (float)fx_ch[i][k & (CH_N - 1)], b = (float)fx_ch[i][(k + 1) & (CH_N - 1)];
    return (a + (b - a) * f) * (1.0f / 16000.0f);
}

FX_IN float rb_read(int i, float back)      /* "back" 22050 Hz samples ago, from the half-rate buffer */
{
    float p = (float)fxs[i].rbw - back * 0.5f + (float)(2 * RB_N);
    int k = (int)p;
    float f = p - (float)k, a = (float)fx_rb[i][(k - 1) & (RB_N - 1)], b = (float)fx_rb[i][k & (RB_N - 1)];
    return (a + (b - a) * f) * (1.0f / 16000.0f);
}

/* one sample of track i, with what its plan says. Both sides, or one when they are the same (two 0). From RAM; it calls nothing */
static PLAT_RAM_CODE void fx_run(int i, float *l, float *r, float spb, int two)
{
    const float *g = fxg[i];
    fxs_t *s = &fxs[i];
    const uint32_t f = fx_plan[i];
    const float mono = 0.5f * (*l + *r);
    float x[2] = {*l, *r}, gate = 1.0f;

    if (f & FP_CHORUS) { fx_ch[i][s->chw] = fx_s16(mono * 16000.0f); s->chw = (s->chw + 1) & (CH_N - 1); }
    if (f & FP_ROLL) {                       /* rolls and reverse: the last piece, repeated in time */
        int n = (int)(g[FX_ROLL16] > 0.5f ? spb : 2.0f * spb);
        if (n > RB_MAX) n = RB_MAX;
        if (s->pos >= n) s->pos = 0;
        const float e = fx_lim((float)s->pos * (1.0f / 64.0f), 0.0f, 1.0f) * fx_lim((float)(n - s->pos) * (1.0f / 64.0f), 0.0f, 1.0f);
        x[0] = x[1] = rb_read(i, g[FX_REVERSE] > 0.5f ? (float)(s->pos + 1) : (float)(n - s->pos)) * e;
        s->pos++;
    } else {                                 /* always recorded, so that they already have sound behind them */
        s->pos = 0;
        if (s->half ^= 1) s->keep = mono;
        else { fx_rb[i][s->rbw] = fx_s16((mono + s->keep) * 8000.0f); s->rbw = (s->rbw + 1) & (RB_N - 1); }
    }
    if (f & FP_STOP) {                       /* the tape slows down and stops in 0.7 s */
        s->vel = fx_lim(s->vel - 1.0f / (0.7f * SR), 0.0f, 1.0f);
        s->lag = fx_lim(s->lag + 1.0f - s->vel, 0.0f, (float)RB_MAX);
        const float y = rb_read(i, s->lag + 2.0f - (float)s->half) *      /* (the record grows every other sample: in between, half a step on) */
                        fx_lim(s->vel * 6.0f, 0.0f, 1.0f);
        x[0] += g[FX_TAPESTOP] * (y - x[0]); x[1] += g[FX_TAPESTOP] * (y - x[1]);
    } else {
        s->lag = 0.0f; s->vel = 1.0f; s->at = -1;
    }
    if (f & FP_GATE) gate = (1.0f + g[FX_GATE8] * fxt.g8) * (1.0f + g[FX_GATE16] * fxt.g16) * (1.0f + g[FX_PUMP] * fxt.gp);
    for (int c = 0; c <= two; c++) {
        fxc_t *k = &s->c[c];
        float v = x[c];
        if (f & FP_DRIVE) v += fx_dr[i] * (fx_sat(v * 9.0f) * 0.3f - v);
        if (f & FP_CRUSH) {                  /* fewer bits, fewer samples */
            if (!s->cnt) k->hold = (float)(int)(v * 20.0f) * 0.05f;
            v += g[FX_CRUSH] * (k->hold - v);
        }
        if (f & FP_PHASER) {
            const float a = fxt.pha;
            float y = v;
            for (int j = 0; j < 4; j++) { const float o = k->ap[j] - a * y; k->ap[j] = y + a * o; y = o; }
            v += g[FX_PHASER] * ((v + y) * 0.6f - v);
        }
        if (f & FP_LOW) {
            k->lp += (v - k->lp) * 0.11f; k->lp2 += (k->lp - k->lp2) * 0.11f;
            v += g[FX_LOWPASS] * (k->lp2 - v);
        }
        if (f & FP_HIGH) {
            k->hp += (v - k->hp) * 0.11f;
            const float y = v - k->hp;
            k->hp2 += (y - k->hp2) * 0.11f;
            v += g[FX_HIPASS] * (2.6f * (y - k->hp2) - v);
        }
        if (f & FP_SWEEP) {
            k->sw += (v - k->sw) * fxt.sw; k->sw2 += (k->sw - k->sw2) * fxt.sw;
            v += g[FX_SWEEP] * (k->sw2 - v);
        }
        x[c] = v * gate;
    }
    if (!two) x[1] = x[0];
    if (++s->cnt > 4) s->cnt = 0;
    if (f & FP_CHORUS) {
        const float m = (float)fx_am[i][AM_CHORUS] * 0.01f, n = 1.0f / (1.0f + m * 0.5f);
        for (int c = 0; c < 2; c++) { s->cd[c] += s->cdd[c]; x[c] = (x[c] + m * ch_read(i, s->cd[c]) * gate) * n; }
    }
    *l = x[0]; *r = x[1];
}

/* TAPE STOP with nothing else on the track: the same sound as in fx_run, for a third of the work. The slower the tape, the
 * less it reads; once it stands still there is only the record to keep. From RAM; it calls nothing */
static PLAT_RAM_CODE void fx_tape(int i, float *l, float *r)
{
    fxs_t *s = &fxs[i];
    const float g = fxg[i][FX_TAPESTOP], mono = 0.5f * (*l + *r);
    s->pos = 0;
    if (++s->cnt > 4) s->cnt = 0;
    if (s->half ^= 1) s->keep = mono;
    else { fx_rb[i][s->rbw] = fx_s16((mono + s->keep) * 8000.0f); s->rbw = (s->rbw + 1) & (RB_N - 1); }
    if (s->vel <= 0.0f && g >= 1.0f) { *l = *r = 0.0f; return; }
    s->vel = fx_lim(s->vel - 1.0f / (0.7f * SR), 0.0f, 1.0f);
    s->lag = fx_lim(s->lag + 1.0f - s->vel, 0.0f, (float)RB_MAX);
    const float p = (float)s->rbw - (s->lag + 2.0f - (float)s->half) * 0.5f + (float)(2 * RB_N);
    const int k = (int)p, at = k & (RB_N - 1);
    if (at != s->at) { s->at = at; s->ra = (float)fx_rb[i][(k - 1) & (RB_N - 1)]; s->rb = (float)fx_rb[i][at]; }
    const float y = (s->ra + (s->rb - s->ra) * (p - (float)k)) * (1.0f / 16000.0f) * fx_lim(s->vel * 6.0f, 0.0f, 1.0f);
    *l += g * (y - *l); *r += g * (y - *r);
}

/* the common case, a track with nothing on it, costs only the half-rate record that rolls and the rest read later */
static void fx_process(int i, float *l, float *r, float spb)
{
    fxs_t *s = &fxs[i];
    const float m = fm_fabsf(*l) + fm_fabsf(*r);
    if (m > 1e-6f || (fx_plan[i] & (FP_ROLL | FP_STOP))) s->still = 0;
    else if (s->still < 2 * RB_N + 64) s->still++;
    else return;                             /* silent for longer than any effect remembers: nothing to work out */
    if (fx_idle[i]) {
        const float mono = 0.5f * (*l + *r);
        if (s->half ^= 1) s->keep = mono;
        else { fx_rb[i][s->rbw] = (int16_t)(clamp((int32_t)((mono + s->keep) * 8000.0f), -32767, 32767)); s->rbw = (s->rbw + 1) & (RB_N - 1); }
        s->lag = 0.0f; s->vel = 1.0f; s->pos = 0; s->at = -1;
        return;
    }
    if (*l == *r) { if (s->same < 4096) s->same++; }      /* the same on both sides for longer than the filters remember: one is enough */
    else { if (s->same >= 4096) s->c[1] = s->c[0]; s->same = 0; }
    if (fx_plan[i] == FP_STOP || ((fx_plan[i] & (FP_STOP | FP_ROLL)) == FP_STOP && s->vel <= 0.0f && fxg[i][FX_TAPESTOP] >= 1.0f)) {      /* alone, or standing still: silence goes through the others as silence */
        PLAT_FAR(fx_tape)(i, l, r);
        return;
    }
    PLAT_FAR(fx_run)(i, l, r, spb, s->same < 4096);
}
