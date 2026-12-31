/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH's SYNTH, in the place of the pads. Two machines: METAL, struck by FM, a sine bent by two others at ratios that are not whole, and ACID,
 * one line, a saw through a resonant filter. A note of a chord is a voice, which only knows whether it is held; what sounds are the hits it
 * strikes, a pool of HIT_N, or the acid line, which is one: the cost has a ceiling whatever is played.
 *   Every sound the sequence makes throws its dice (mt_dice): the ratios, how hard, how long, which note of the scale, where across the room.
 * SCATTER is how far from the preset the dice may go. A sound's dice are its own, so a loop comes round the same; MUTATE is how often one is
 * thrown again, as it comes: at 0 the loop stays as it is now, at 100 it never repeats. (The idea of a sequence that drifts and can be held
 * is the Turing machine's, by Music Thing Modular; EXS/MT4 by Exsiderurgica has it for its engines. No code of either is here.) */
#define HIT_N 14                                 /* hits at once, two of them only to let one go */
#define MT_CTL 32                                /* samples between two looks at the voices and at the envelopes */

typedef struct {
    const char *name;
    float r1, r2, i1, i2;                    /* the two benders: how many times the note, and how much (radians) */
    float di, da;                            /* how fast the bending goes, and the sound (seconds) */
    float ring, sus;                         /* the first bender heard by itself; what stays while the key is down */
    uint8_t div, oct;                        /* struck again, so many a sixteenth (0: once); hits in a hundred an octave up */
    float wide, att, rel, tone, vib, trem, hz, gain;
} preset_t;
#define ATT 0.004f
#define REL 0.0006f
static const preset_t PRE[] = {
    /* name          r1     r2     i1    i2    di     da    ring   sus   div oct wide  att     rel     tone   vib     trem   Hz     gain */
    {"ANVIL",       1.41f, 3.24f, 3.6f, 1.6f, 0.060f, 0.13f, 0.00f, 0.0f, 0, 12, 0.7f, ATT,    REL,    1.00f, 0.000f, 0.0f,  0.30f, 1.20f},
    {"REBAR",       2.76f, 6.35f, 4.2f, 1.4f, 0.050f, 0.16f, 0.10f, 0.0f, 0,  8, 0.8f, ATT,    REL,    1.00f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"GIRDER",      0.71f, 1.63f, 5.5f, 1.8f, 0.100f, 0.24f, 0.00f, 0.0f, 0,  0, 0.6f, ATT,    REL,    0.90f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"RIVET",       3.53f, 5.19f, 3.0f, 2.4f, 0.020f, 0.05f, 0.00f, 0.0f, 0, 20, 0.9f, ATT,    REL,    1.40f, 0.000f, 0.0f,  0.30f, 1.55f},
    {"SHRAPNEL",    5.19f, 1.41f, 2.6f, 4.0f, 0.035f, 0.09f, 0.15f, 0.0f, 0, 25, 1.0f, ATT,    REL,    1.40f, 0.000f, 0.0f,  0.30f, 1.25f},
    {"SCRAP",       1.73f, 2.33f, 6.0f, 4.0f, 0.045f, 0.10f, 0.00f, 0.0f, 0,  6, 0.9f, ATT,    REL,    1.10f, 0.000f, 0.0f,  0.30f, 1.25f},
    {"BELL JAR",    3.53f, 1.41f, 1.8f, 0.8f, 0.250f, 0.55f, 0.20f, 0.0f, 0, 18, 1.0f, ATT,    0.0003f,1.10f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"CONTROL ROD", 2.76f, 5.40f, 1.2f, 0.7f, 0.350f, 0.70f, 0.28f, 0.0f, 0, 10, 0.9f, ATT,    0.0003f,1.20f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"GEIGER",      7.13f, 4.61f, 3.0f, 3.0f, 0.008f, 0.02f, 0.00f, 0.0f, 0, 35, 1.0f, ATT,    REL,    1.80f, 0.000f, 0.0f,  0.30f, 1.50f},
    {"PLATE",       1.19f, 2.76f, 2.6f, 2.2f, 0.180f, 0.38f, 0.12f, 0.0f, 0,  4, 1.0f, ATT,    0.0004f,0.80f, 0.000f, 0.0f,  0.30f, 1.0f},
    /* low, and driven */
    {"CORE",        0.50f, 1.41f, 7.0f, 2.0f, 0.070f, 0.18f, 0.00f, 0.0f, 0,  0, 0.4f, ATT,    REL,    0.70f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"BUNKER",      1.41f, 0.71f, 3.0f, 3.0f, 0.120f, 0.30f, 0.00f, 0.0f, 0,  0, 0.6f, ATT,    0.0004f,0.45f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"FURNACE",     1.03f, 2.07f, 5.0f, 2.5f, 0.140f, 0.20f, 0.00f, 0.0f, 0,  6, 0.6f, ATT,    REL,    0.90f, 0.000f, 0.0f,  0.30f, 1.0f},
    /* in time with the song while the key is down */
    {"CHAIN",       2.76f, 3.53f, 3.4f, 1.8f, 0.022f, 0.05f, 0.00f, 0.0f, 2, 18, 1.0f, ATT,    REL,    1.20f, 0.000f, 0.0f,  0.30f, 1.30f},
    {"CENTRIFUGE",  1.41f, 5.19f, 4.4f, 1.2f, 0.016f, 0.04f, 0.00f, 0.0f, 4, 10, 0.8f, ATT,    REL,    1.00f, 0.000f, 0.0f,  0.30f, 1.15f},
    {"CONVEYOR",    3.24f, 1.73f, 2.8f, 2.8f, 0.040f, 0.08f, 0.08f, 0.0f, 1, 12, 0.9f, ATT,    REL,    1.10f, 0.000f, 0.0f,  0.30f, 1.0f},
    /* these stay: metal that hums under the hits */
    {"TURBINE",     1.41f, 2.01f, 1.6f, 0.9f, 0.600f, 0.50f, 0.00f, 0.6f, 0,  0, 0.8f, 0.0002f,0.00012f,0.60f,0.003f, 0.25f, 0.40f, 1.0f},
    {"REACTOR",     0.50f, 1.50f, 2.4f, 0.8f, 0.900f, 0.60f, 0.00f, 0.7f, 0,  0, 0.7f, 0.0001f,0.00008f,0.45f,0.003f, 0.20f, 0.13f, 1.0f},
    {"SIREN",       1.00f, 1.41f, 1.4f, 1.0f, 0.700f, 0.50f, 0.00f, 0.6f, 0,  0, 0.6f, 0.0002f,0.00012f,0.80f,0.014f, 0.00f, 0.50f, 1.0f},
    {"MELTDOWN",    2.33f, 0.71f, 3.2f, 3.6f, 0.800f, 0.60f, 0.08f, 0.5f, 0, 10, 1.0f, 0.0002f,0.00010f,0.70f,0.006f, 0.35f, 0.21f, 1.0f},
    /* ACID: r1 where the filter rests (times the note), r2 how far it is kicked open (octaves), i1 the resonance, i2 the drive; di, da: the filter's fall, the note's */
    {"ACID",        3.0f,  2.4f, 9.0f, 2.2f, 0.070f, 0.22f, 0.00f, 0.0f, 0,  0, 0.0f, ATT,    REL,    1.80f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"TOXIC",       2.2f,  3.2f,13.0f, 3.0f, 0.045f, 0.14f, 0.00f, 0.0f, 0, 12, 0.0f, ATT,    REL,    1.80f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"CAUSTIC",     5.0f,  2.0f,11.0f, 5.0f, 0.120f, 0.30f, 0.00f, 0.0f, 0, 20, 0.0f, ATT,    REL,    1.80f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"SLUDGE",      1.6f,  2.2f, 6.0f, 4.0f, 0.090f, 0.26f, 0.00f, 0.0f, 0,  0, 0.0f, ATT,    REL,    1.00f, 0.000f, 0.0f,  0.30f, 1.0f},
    {"ACID RAIN",   4.0f,  2.8f,12.0f, 2.0f, 0.030f, 0.08f, 0.00f, 0.0f, 2, 10, 0.0f, ATT,    REL,    1.80f, 0.000f, 0.0f,  0.30f, 1.0f},
};
#define NMETAL 20u                               /* the first of the acid ones */
#define NPRE ((uint32_t)(sizeof PRE / sizeof PRE[0]))
#define CUR_INST (st.pad)
static uint32_t pad_heal;                        /* how often their sum was not a number */
static volatile float pad_lvl;                   /* how loud they are now, for the picture */
static float lfo_pos, vib_mul = 1.0f;

/* ---- the dice ---- */
typedef struct { uint8_t div; int8_t semi, up; float r1, r2, bite, da, pan, vel, cent; } dice_t;
static uint32_t mt_rs = 0x5EED1986u;             /* the hand's own luck: never the same */
static uint32_t mt_rnd(void) { mt_rs ^= mt_rs << 13; mt_rs ^= mt_rs >> 17; mt_rs ^= mt_rs << 5; return mt_rs; }
static float hs_u(uint32_t *h) { *h = *h * 1664525u + 1013904223u; uint32_t x = *h; x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 13; return (float)(x >> 8) * (1.0f / 16777216.0f); }
static dice_t mt_dice(uint32_t pad, uint32_t h, int32_t deg)      /* h: the sound's own number. The same one, the same sound */
{
    static const float RT[8] = {1.41f, 2.76f, 3.53f, 0.71f, 5.19f, 1.73f, 4.24f, 2.33f};
    static const uint8_t DG[8] = {1, 2, 4, 5, 7, 7, 8, 11};      /* degrees up: the note stays in the scale */
    const preset_t *p = &PRE[pad];
    const float s = (float)shape[SH_SCAT] * 0.01f;
    float r[11];
    for (int i = 0; i < 11; i++) r[i] = hs_u(&h);
    dice_t d = {p->div, 0, r[9] * 100.0f < (float)p->oct ? 12 : 0, p->r1, p->r2, 1.0f, 1.0f, 0.0f, 1.0f, (r[10] - 0.5f) * 0.08f};
    if (r[0] < 1.3f * s) d.r1 = RT[(uint32_t)(r[1] * 7.99f)];
    if (r[2] < 0.8f * s) d.r2 = RT[(uint32_t)(r[3] * 7.99f)] * 1.31f;
    d.bite = fm_exp2f((r[4] - 0.5f) * 3.0f * s);
    d.da = fm_exp2f((r[5] - 0.45f) * 3.6f * s);
    if (r[6] < 0.55f * s) d.semi = (int8_t)(sc_semi(deg + DG[(uint32_t)(r[7] * 7.99f)]) - sc_semi(deg)); else if (r[6] > 1.0f - 0.35f * s) d.semi = -12;
    d.vel = 1.0f - 0.55f * s * r[8];
    d.pan = (r[3] - 0.5f) * 1.7f * p->wide;
    if (!d.div && r[8] > 1.0f - 0.16f * s * s) d.div = r[1] < 0.6f ? 2 : 4;      /* a stutter */
    return d;
}

/* ---- a voice: a note held ---- */
typedef struct {
    uint8_t on, gate, pn;                        /* pn, nt: the preset and the note it was struck as */
    int8_t nt;
    float env, att, rel, rel0;
    uint32_t idx, age, seed, own, idle;                /* seed: its dice; own: the sixteenth it plays by itself */
    int32_t due, deg;
    dice_t d;
} voice_t;
static voice_t vo[NVOICES];
typedef struct {
    uint8_t on, v;
    uint32_t p, p1, p2, q, q1, q2;               /* phases, a turn is 2^32, and their steps (the q: with the vibrato) */
    float f, f1, f2;                             /* the steps as they are */
    float i1, i2, k1, i1t, i2t;                  /* the bending now, in table places; how it falls a look; its floor */
    float di1, di2;
    float a, ka, amp, g, dg, sus, ring, l, r;
} hit_t;
static hit_t hit[HIT_N];
static uint8_t gact[HIT_N], nact;                /* the hits that sound */
#define SN_N 1024
static float mt_sin[SN_N];                       /* in RAM, beside the code */
static void mt_init(void) { for (int i = 0; i < SN_N; i++) mt_sin[i] = fm_sin_turns((float)i / (float)SN_N); }
/* ACID's line: one saw (its corner rounded), a state-variable filter that saturates, an envelope for each */
static struct { uint8_t on, held; float ph, inc, to, glide, fe, kf, a, ka, kg, g, dg, cut, open, res, drv, drv0, lo, bd, c, dc, rq, gain; } ac;
static void ac_strike(int vi)
{
    voice_t *v = &vo[vi];
    const preset_t *p = &PRE[v->pn];
    int32_t nt = v->nt + v->d.semi + 12 * st.oct - 12 + v->d.up;
    while (nt > 76) nt -= 12;
    while (nt < 26) nt += 12;
    const float c = (float)MT_CTL / SR, len = fm_exp2f(((float)shape[SH_DEC] - 50.0f) * 0.045f) * v->d.da, bite = fm_exp2f(((float)shape[SH_BITE] - 50.0f) * 0.02f);
    ac.to = 440.0f * fm_exp2f(((float)nt - 69.0f) * (1.0f / 12.0f)) / SR;
    const int slide = ac.on && ac.a > 0.25f && v->d.pan > 0.0f;      /* half of the notes that touch slide into one another */
    if (!ac.on || !slide) { ac.inc = ac.to; ac.a = 1.0f; }
    ac.a = 1.0f;
    ac.glide = slide ? 0.045f : 1.0f;
    ac.fe = 0.45f + 0.75f * (1.0f - v->d.vel) + 0.2f * v->d.bite;      /* the accent: how far it opens */
    if (ac.fe > 1.5f) ac.fe = 1.5f;
    ac.kf = fm_exp2f(-1.4427f * c / (p->di * (0.4f + 0.6f * len))); ac.ka = fm_exp2f(-1.4427f * c / fm_clampf(p->da * len, 0.02f, 3.0f));
    ac.cut = p->r1; ac.open = p->r2 * bite; ac.drv0 = p->i2; ac.res = fm_clampf(p->i1 * bite, 1.0f, 16.0f);
    ac.gain = p->gain * (0.8f + 0.2f * ac.fe);
    ac.on = 1;
}
static void ac_look(void)                        /* every MT_CTL samples */
{
    if (!ac.on) return;
    ac.inc += (ac.to - ac.inc) * ac.glide * (ac.glide < 1.0f ? 4.0f : 1.0f);
    ac.fe *= ac.kf; ac.a *= ac.ka;
    if (ac.a < 0.003f && ac.g < 0.002f) { ac.on = 0; ac.g = ac.lo = ac.bd = 0.0f; return; }
    ac.dg = (ac.a - ac.g) * (1.0f / (float)MT_CTL);
    /* the filter opens and closes by itself, over eight bars */
    const float sw = st.playing ? 0.5f - 0.5f * fm_sin_turns(FRAC((float)((uint32_t)(song >> 32) & 127u) / 128.0f + 0.25f)) : 0.4f;
    float w = ac.inc * ac.cut * (0.7f + 2.2f * sw) * fm_exp2f(ac.open * ac.fe);
    if (w > 0.30f) w = 0.30f;
    const float x = 3.14159f * w, c = x * (1.0f + x * x * 0.333f + x * x * x * x * 0.1333f);      /* tan */
    ac.dc = (c - ac.c) * (1.0f / (float)MT_CTL);
    ac.rq = 1.0f / ac.res; ac.drv = dirt_mul(ac.drv0, DT_SYNTH);
}
static uint8_t v_new;                            /* the chord changed: look at once */
static float att_mul = 1.0f, rel_mul = 1.0f;

static void mt_strike(int vi)
{
    voice_t *v = &vo[vi];
    const preset_t *p = &PRE[v->pn];
    int k = -1, busy = 0, low = -1;
    const int most = guard >= 2 ? HIT_N / 2 : HIT_N - 2;
    for (int i = 0; i < HIT_N; i++) {
        if (!hit[i].on) { if (k < 0) k = i; continue; }
        busy++;
        if (hit[i].ka > 0.7f && (low < 0 || hit[i].g < hit[low].g)) low = i;
    }
    if (busy >= most && low >= 0) { hit[low].ka = 0.6f; hit[low].sus = 0.0f; }      /* full: the faintest one leaves, in a few milliseconds */
    if (k < 0) return;
    hit_t *h = &hit[k];
    memset(h, 0, sizeof *h);
    int32_t nt = v->nt + v->d.semi + 12 * st.oct + v->d.up;
    while (nt > 88) nt -= 12;
    const float hz = 440.0f * fm_exp2f(((float)nt - 69.0f + v->d.cent) * (1.0f / 12.0f)), u = 1.0f / SR;
    const float bite = v->d.bite * fm_exp2f(((float)shape[SH_BITE] - 50.0f) * 0.035f), t = 1.0f / (hz + 1.0f);
    float r1 = v->d.r1, r2 = v->d.r2;
    while (hz * r1 > 7000.0f) r1 *= 0.5f;
    while (hz * r2 > 7000.0f) r2 *= 0.5f;
    float i1 = p->i1 * bite, i2 = p->i2 * bite;
    const float m1 = 9000.0f * t / r1, m2 = 9000.0f * t / r2;      /* no more than what still fits under the top of the band */
    if (i1 > m1) i1 = m1;
    if (i2 > m2) i2 = m2;
    if (i1 > 9.0f) i1 = 9.0f;
    if (i2 > 9.0f) i2 = 9.0f;
    h->f = hz * u; h->f1 = h->f * r1; h->f2 = h->f * r2;
    h->i1 = i1 * (float)SN_N * 0.15915494f; h->i2 = i2 * (float)SN_N * 0.15915494f;
    h->sus = p->sus; h->i1t = h->i1 * (p->sus > 0.0f ? 0.45f : 0.06f); h->i2t = h->i2 * (p->sus > 0.0f ? 0.35f : 0.03f);
    const float len = fm_exp2f(((float)shape[SH_DEC] - 50.0f) * 0.05f) * v->d.da * (guard >= 1 ? 0.6f : 1.0f), c = (float)MT_CTL * u;
    h->k1 = fm_exp2f(-1.4427f * c / (p->di * (0.5f + 0.5f * len)));
    h->ka = fm_exp2f(-1.4427f * c / fm_clampf(p->da * len, 0.008f, 3.0f));
    h->a = 1.0f; h->ring = p->ring;
    uint32_t again = v->seed + v->idx * 31u;     /* a strike of a roll: a little louder or softer, and elsewhere, the same each time round */
    const float acc = v->d.div ? 0.72f + 0.28f * hs_u(&again) : 1.0f, pan = fm_clampf(v->d.pan + (v->d.div ? (hs_u(&again) - 0.5f) * 0.6f : 0.0f), -0.85f, 0.85f);
    h->amp = p->gain * v->d.vel * acc;
    h->l = 1.0f - pan; h->r = 1.0f + pan;
    h->v = (uint8_t)vi; h->on = 2;               /* 2: new, the next look starts its envelope */
}
static void strike(int i) { if (vo[i].pn >= NMETAL) ac_strike(i); else mt_strike(i); }
/* every MT_CTL samples: who is struck now, and how each hit moves until the next look */
static void v_list(float spb)
{
    for (int i = 0; i < NVOICES; i++) {
        voice_t *v = &vo[i];
        if (!v->on) continue;
        if (v->gate) v->rel = v->rel0 * rel_mul;
        const float way = fm_clampf((v->gate ? fm_clampf(v->att * att_mul, 0.0f, 0.03f) : v->rel) * (float)MT_CTL, 0.0f, 1.0f);
        v->env += ((v->gate ? 1.0f : 0.0f) - v->env) * way;
        if (!v->gate && v->env < 0.005f) { v->on = 0; continue; }
        v->age += MT_CTL;
        if (v->idx == ~0u) {                     /* struck: a chord's notes one after another, by a hair */
            if ((v->due -= MT_CTL) > 0) continue;
            v->own = st.playing ? (uint32_t)(song >> 32) : 0u;
            v->idx = v->d.div ? (st.playing ? (uint32_t)(song >> 32) * v->d.div + (((uint32_t)song >> 16) * v->d.div >> 16) : 0u) : 0u;
            v->age = 0;
            strike(i);
            continue;
        }
        if (!v->gate) continue;
        const preset_t *p = &PRE[v->pn];
        const uint32_t six = st.playing ? (uint32_t)(song >> 32) : (uint32_t)((float)v->age / spb);
        if (six != v->own) {                     /* held for more than two sixteenths: it goes on by itself, a line made of its own dice */
            v->own = six;
            if (++v->idle >= 2 && !(p->sus > 0.0f)) {
                uint32_t h = v->seed + v->idle * 7919u;
                const int hit_ = hs_u(&h) < 0.5f;
                if (hit_ || !p->div) v->d = mt_dice(v->pn, h, v->deg);
                if (v->d.div) v->idx = st.playing ? (uint32_t)(song >> 32) * v->d.div + (((uint32_t)song >> 16) * v->d.div >> 16) : (uint32_t)((float)v->age / spb * (float)v->d.div);
                if (!p->div && !hit_) { v->d.div = 0; continue; }
                strike(i);
                continue;
            }
        }
        if (v->d.div) {                          /* and again, in time */
            const uint32_t dv = v->d.div, n = st.playing ? (uint32_t)(song >> 32) * dv + (((uint32_t)song >> 16) * dv >> 16) : (uint32_t)((float)v->age / spb * (float)dv);
            if (n != v->idx) { v->idx = n; strike(i); }
        }
    }
    ac_look();
    int n = 0;
    const float soft = att_mul < 1.0f ? fm_clampf(0.02f * att_mul * (float)MT_CTL, 0.004f, 1.0f) : 1.0f;      /* ATTACK to the right: the blow is softened */
    for (int k = 0; k < HIT_N; k++) {
        hit_t *h = &hit[k];
        if (!h->on) continue;
        const voice_t *v = &vo[h->v];
        if (h->on == 1) {
            if (h->g < 0.0015f && h->a * h->amp < 0.004f && !(h->sus > 0.0f && v->on && v->gate)) { h->on = 0; continue; }
            h->a *= h->ka;
        } else h->on = 1;
        const float e = h->sus > 0.0f ? h->a * (1.0f - h->sus) * v->env + h->sus * (v->on ? v->env : 0.0f) : h->a;
        h->dg = (h->amp * e - h->g) * soft * (1.0f / (float)MT_CTL);
        h->di1 = (h->i1t - h->i1) * (1.0f - h->k1) * (1.0f / (float)MT_CTL);
        h->di2 = (h->i2t - h->i2) * (1.0f - h->k1) * (1.4f / (float)MT_CTL);
        const float w = vib_mul * 4294967296.0f;
        h->q = (uint32_t)(h->f * w); h->q1 = (uint32_t)(h->f1 * w); h->q2 = (uint32_t)(h->f2 * w);
        gact[n++] = (uint8_t)k;
    }
    nact = (uint8_t)n;
}
/* the hits' sum, from RAM: out of the way of the flash cache's misses. It calls nothing */
static PLAT_RAM_CODE void v_sum(float *out)
{
    float pl = 0.0f, pr = 0.0f;
    for (uint32_t k = 0; k < nact; k++) {
        hit_t *h = &hit[gact[k]];
        const float m = mt_sin[h->p1 >> 22], x = mt_sin[((h->p >> 22) + (uint32_t)(int32_t)(m * h->i1 + mt_sin[h->p2 >> 22] * h->i2)) & (SN_N - 1u)];
        const float s = (x + m * h->ring) * h->g;
        h->p += h->q; h->p1 += h->q1; h->p2 += h->q2;
        h->i1 += h->di1; h->i2 += h->di2; h->g += h->dg;
        pl += s * h->l; pr += s * h->r;
    }
    if (ac.on) {
        const float inc = ac.inc * vib_mul;
        float ph = ac.ph + inc;
        if (ph >= 1.0f) ph -= 1.0f;
        ac.ph = ph;
        float x = 2.0f * ph - 1.0f;
        if (ph < inc) { const float t = ph / inc - 1.0f; x += t * t; } else if (ph > 1.0f - inc) { const float t = (ph - 1.0f) / inc + 1.0f; x -= t * t; }
        ac.c += ac.dc; ac.g += ac.dg;
        const float c = ac.c, h = (x * 0.6f - (ac.rq + c) * ac.bd - ac.lo) / (1.0f + c * (c + ac.rq));
        float b = ac.bd + 2.0f * c * h;
        ac.lo += c * (2.0f * ac.bd + 2.0f * c * h) ;
        b = b > 1.6f ? 1.6f : b < -1.6f ? -1.6f : b;
        ac.lo = ac.lo > 2.5f ? 2.5f : ac.lo < -2.5f ? -2.5f : ac.lo;
        ac.bd = b - b * b * b * 0.03f;
        float y = ac.lo * ac.g * ac.drv;
        y = y > 1.0f ? 1.0f : y < -1.0f ? -1.0f : y;
        y = y * (1.5f - 0.5f * y * y);
        pl += y * ac.gain; pr += y * ac.gain;
    }
    out[0] = pl; out[1] = pr;
}
static void mt_quiet(void) { for (int i = 0; i < NVOICES; i++) vo[i].on = 0; for (int i = 0; i < HIT_N; i++) hit[i].on = 0; nact = 0; ac.on = 0; ac.lo = ac.bd = ac.c = ac.g = 0.0f; }
static void mt_hush(void) { for (int i = 0; i < HIT_N; i++) if (hit[i].on) hit[i].ka = 0.8f; ac.ka = 0.8f; }      /* STOP: in a few milliseconds, without a click */
