/* SPDX-License-Identifier: MPL-2.0 */
/* The audio engine (MemCard's, as ROXDRUM left it): sliced loops, struck metal, scenes, reverb. Computes at 22050 Hz, outputs at 44100 Hz. */
#include "fastmath.h"
#include "samples.h"

#define SR 22050.0f
#define NSTEPS 8                                 /* two bars each: 16 bars */
#define NVOICES 12                               /* notes held at once, and leaving */
static volatile uint32_t brk_fx;                 /* BREAK's black keys that are the channel's own effects */
static volatile uint8_t guard, guard_top;        /* 0 .. 4, and the highest since power-on: 1 the hits get shorter, 2 half the hits, 3 and 4 the effects. A chord that is held is never cut */
#include "fx.h"
#define INTRO_CUT_S 5.4f

/* ---- IMA ADPCM ---- */
static const int16_t AD_STEP[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,
    118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,
    1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,
    15289,16818,18500,20350,22385,24623,27086,29794,32767};
typedef struct { int32_t pred, idx; uint32_t pos; } adpcm_t;
static inline __attribute__((always_inline)) int32_t ad_next(adpcm_t *a, const uint8_t *d)
{
    uint32_t c = (d[a->pos >> 1] >> (4u * (a->pos & 1u))) & 15u;
    int32_t s = AD_STEP[a->idx], df = s >> 3;
    if (c & 4u) df += s;
    if (c & 2u) df += s >> 1;
    if (c & 1u) df += s >> 2;
    int32_t p = (c & 8u) ? a->pred - df : a->pred + df, i = a->idx + ((c & 7u) < 4u ? -1 : (int32_t)((c & 7u) - 3u) * 2);
    a->pred = p < -32768 ? -32768 : p > 32767 ? 32767 : p;
    a->idx = i < 0 ? 0 : i > 88 ? 88 : i;
    a->pos++;
    return a->pred;
}

/* ---- state ---- */
#include "userbrk.h"
#define NALL (NBREAKS + USLOTS)              /* one scene per break: the built-in ones, then the user slots */
enum { CH_M7, CH_SCALE = 14, CH_TRIAD, CH_9TH, CH_ADD9, CH_SUS2, CH_SUS4, CH_6TH, CH_OPEN, CH_NOTE, CH_CLUST, NCHTYPES, CH_FREE = 31 };        /* m7: where every scene starts */

typedef struct {
    int8_t prog[NSTEPS];                     /* chord degree of each step, -1 empty */
    uint8_t type[NSTEPS];                    /* chord type of each step */
    int8_t acc[NSTEPS];                      /* -1 flat, 0, 1 sharp */
    uint8_t ltype;                           /* chord type of the white keys */
    uint8_t space;
    uint16_t bpm;                            /* 0 = the break's own tempo */
} scene_t;
static scene_t scene[NALL];

/* the break's steps: two bars, 32 sixteenths. brk: the slice (0..15) that sounds there, TRK_NONE none. bas and pad are only in the old
 * saves (MemCard's tracker): kept in the layout, not played */
#define TRK_ROWS 32
#define TRK_NONE 127
typedef struct { int8_t brk[TRK_ROWS], bas[TRK_ROWS], pad[TRK_ROWS]; } trk_t;
static trk_t trk[NALL];
/* BREAK's take, a cell a sixteenth, up to four bars: bits 0-4 the slice + 1, 5 it starts here, 6-15 the black keys (breaks.h) */
#define BT_N 64
#define BT_HIT 32u
typedef struct { uint16_t c[BT_N]; uint8_t bars, only; } btk_t;      /* only: silence between the slices, not the loop */
/* PADS' take: what was played, when and for how long. at, len: sixteenths; key: the chord; len 0, free */
#define PT_EV 40                                 /* BASS' lines are kept the same way, key: BNOTE; PADS uses 32 of them */
#define PT_PADS 32
typedef struct { uint8_t at, len, x[2]; int32_t key; } pev_t;
typedef struct { pev_t e[PT_EV]; uint8_t bars, x[3]; } ptk_t;       /* x[0]: the bar of it that was played first */
/* the steps they were until 1.2 (a save of those is moved over) */
#define PQ_STEPS 32
typedef struct { int8_t sl[TRK_ROWS]; uint8_t len[TRK_ROWS], fl[TRK_ROWS], n, only; } bqs_t;
static const uint8_t PQ_RATE[6] = {1, 2, 4, 8, 16, 32};
typedef struct { int16_t key[PQ_STEPS]; uint8_t len[PQ_STEPS], n; } psq_t;
/* four versions, A to D, of every engine's sequence. ver sounds, ver_next is the one in hand: it sounds from the next bar. Each has
 * its own step (PQ_RATE) and its transposition: degrees of the scale for the pads and the bass, semitones for the break and the drums */
#define NVER 4
enum { V_BREAK, V_PAD, V_BASS, V_DRUM, NVE };
static volatile uint8_t ver[NVE], ver_next[NVE];
typedef struct { uint8_t rate; int8_t tr; } vset_t;
static vset_t vset[NVE][NVER];
static btk_t btkv[NVER];
static ptk_t ptkv[NVER];
#define btk (btkv[ver[V_BREAK]])
#define ptk (ptkv[ver[V_PAD]])
static volatile uint8_t brk_src;                 /* which sixteenth of the break is being read: the bass's straight line */
static volatile uint8_t brk_key;                 /* which of the 16 slices is sounding: for the lights and the wave */
static volatile uint8_t tk_busy;                 /* the main loop is at work on the takes: the render looks at them in its next block */
static volatile uint8_t ptk_new;                 /* the take in hand changed */
static volatile uint8_t pad_again, bs_hits;        /* strokes by hand: the same key again is a new one */
#define PAD_NONE (-9999)
static volatile int32_t pad_skip = PAD_NONE;           /* the sixteenth a chord being recorded starts on: the hand is what is heard, this once */
#define VS(e) (vset[e][ver[e]])

static struct {
    volatile uint8_t playing, scn, scn_next;
    volatile uint8_t seq_on;             /* the pad sequence: off until SEQ is pressed on its page */
    volatile float bpm;
    volatile int8_t slice;               /* white key held on BREAK, -1 none */
    volatile uint8_t pad;                /* the pad sound */
    volatile int8_t shot;                /* a one-shot asked for, -1 none */
    volatile uint8_t brk_vol, pad_vol, color, motion, space;   /* 0..100 */
    volatile uint8_t djf[NT];             /* DJ filters (SEL: break and pads): 50 off, below low-pass, above high-pass */
    volatile int32_t audition;           /* chord held by hand: degree | type << 8, -1 none */
    volatile uint8_t restart;
    volatile uint8_t intro;              /* the intro is on */
    volatile int8_t oct;                 /* the pads' octave: -1..1 */
    volatile uint8_t vary;               /* ALGORITHM: how much the break is shuffled, 0..100 */
    volatile uint8_t rec;                /* what is played by hand goes into the loop */
} st;

/* the pad's shape (ENV) and movement (LFO), 0..100. 50: as the preset has it; SWEEP: 0 is off */
enum { SH_ATT, SH_REL, SH_TONE, SH_PUMP, SH_WOB, SH_TREM, SH_RATE, SH_SWEEP, SH_DEC, SH_BITE, SH_SCAT, SH_MUT, NSHAPE };      /* METAL's: DECAY and BITE 50 as the preset has them; SCATTER, MUTATE: the hand's, a preset leaves them */
static volatile uint8_t shape[NSHAPE] = {50, 50, 50, 50, 50, 50, 50, 0, 50, 50, 35, 25};
static void shape_reset(void) { for (int i = 0; i < SH_SCAT; i++) shape[i] = i == SH_SWEEP ? 0 : 50; }


/* how each white key loops its slice */
enum { KM_LOOP, KM_PINGPONG, KM_REVERSE, KM_ONESHOT, NKMODE };
typedef struct { uint8_t len; int8_t pitch; uint8_t mode, decay; } keyset_t;
static keyset_t kset[16];
enum { SM_BRK, SM_PAD, SM_BASS, SM_SHOT, SM_DRUM, SM_MAIN, NSM };
static float sm_v[NSM];                  /* the levels, a few milliseconds behind their knobs: no steps */
static uint64_t song;                    /* in sixteenths, 32.32 (no doubles on the FM-1) */

static volatile int8_t shot_tr;                  /* the next one-shot's pitch, semitones (the white keys of the samples' page) */
static volatile uint64_t ck_from;               /* where the song starts at a restart, and how much it leans to a clock from outside (midi.h) */
static volatile float ck_nudge = 1.0f;
static volatile uint8_t brk_fresh;               /* PLAY: the break forgets what it was in the middle of */
static volatile int32_t bs_skip = -1;            /* a sixteenth whose note has just been played by hand, early: not again */
static volatile uint8_t shot_again;              /* it starts again, instead of stopping */
/* ---- the recorded loop: 2, 4, 8 or 16 bars of sixteenths (SEL + REC), played over the break while the transport runs ---- */
#define NLOOP 256                                /* the longest: 16 bars */
static volatile uint8_t loop_bars = 16;          /* the length in use; the loop starts where the take began (loop_org) */
static volatile int32_t loop_org;
#define LOOPLEN ((int32_t)loop_bars * 16)
static int32_t loop_pos(void) { int32_t p = ((int32_t)(uint32_t)(song >> 32) - loop_org) % LOOPLEN; return p < 0 ? p + LOOPLEN : p; }
#define NLAY 2                                   /* chords recorded with different pads sound together: two layers a row */
static struct { int8_t slice, shot, tr; int16_t chord[NLAY]; uint8_t pad[NLAY]; } loop[NLOOP];    /* a chord keeps the pad it was played with */
static volatile uint32_t loop_n;         /* events written since the last clear: 0 = empty */
static int32_t loop_at = -1, loop_skip = -1;
static volatile int8_t loop_slice = -1;  /* the slice the loop is holding now */
static void loop_clear(void)
{
    for (int i = 0; i < NLOOP; i++) {
        loop[i].slice = -1; loop[i].shot = -1; loop[i].tr = 0;
        for (int k = 0; k < NLAY; k++) { loop[i].chord[k] = -1; loop[i].pad[k] = 0; }
    }
    loop_n = 0;
    loop_slice = -1;
}
#define PCM_MAX (USER_MAX > BRK_MAX ? USER_MAX : BRK_MAX)
static int16_t brk_pcm[PCM_MAX] PLAT_POOL;
static volatile uint32_t brk_len = 16;
static uint32_t brk_size(uint32_t i) { return i < NBREAKS ? BREAKS[i].len : user_len(i - NBREAKS); }
static float held_pos, duck_env;

static uint32_t brk_steps_of(uint32_t i, uint32_t len)       /* user loops under 2 s are one bar */
{
    return i < NBREAKS ? BREAKS[i].steps : len < 44100u ? 16u : 32u;
}
static volatile uint32_t brk_n16 = 32;

/* the break is decoded a few samples per frame, well ahead of the playhead: no stall on a scene change */
static struct { const uint8_t *d; adpcm_t a; volatile uint32_t k, n; } ld;
static void brk_decode(uint32_t count)
{
    while (count-- && ld.k < ld.n) brk_pcm[ld.k++] = (int16_t)ad_next(&ld.a, ld.d);
}

/* now: all of it at once, from the main loop. The render may come in between at any moment and decodes too (brk_decode): it must find nothing
 * to do, or both write the same buffer, each from its own place, and pieces of the break end up where they do not belong. So until it is
 * whole, what is being decoded here is nobody else's */
#define LD_FENCE() __asm__ volatile("" ::: "memory")
static void brk_load(uint32_t i, int now)
{
    const uint32_t n = brk_size(i);
    const uint8_t *d = i < NBREAKS ? BREAKS[i].d : plat_data(uslot(i - NBREAKS)) + 8;
    ld.n = 0;                            /* first: from here the render leaves it alone */
    LD_FENCE();
    brk_len = 16;                        /* audio may run while we decode: always stay inside the buffer */
    LD_FENCE();
    if (now) {
        adpcm_t a = {0, 0, 0};
        for (uint32_t k = 0; k < n; k++) {
            brk_pcm[k] = (int16_t)ad_next(&a, d);
#ifdef PLAT_HOST
            if (!(k & 8191u)) brk_decode(1024u);         /* the simulator has no interrupts: one, pretended */
#endif
        }
    } else {
        ld.d = d; ld.a = (adpcm_t){0, 0, 0}; ld.k = 0;
        LD_FENCE();
        ld.n = n;
    }
    LD_FENCE();
    brk_n16 = brk_steps_of(i, n);
    brk_len = n;
}
#ifdef PLAT_HOST
static int brk_whole(void)                   /* for the tests: the break in memory is the one it should be */
{
    adpcm_t a = {0, 0, 0};
    const uint8_t *d = st.scn < NBREAKS ? BREAKS[st.scn].d : plat_data(uslot(st.scn - NBREAKS)) + 8;
    for (uint32_t k = 0; k < brk_size(st.scn); k++) if (brk_pcm[k] != (int16_t)ad_next(&a, d)) return 0;
    return 1;
}
#endif


static const uint32_t KICKS[NBREAKS] = {0x11111111u, 0x04410441u, 0x04010401u, 0x44090441u, 0x44494449u, 0x01010101u};      /* where each break has its kicks */
static int brk_two(uint32_t i) { return i < NBREAKS && BREAKS[i].steps == 32u; }
static void scene_enter(uint32_t i, int now)
{
    if (!brk_size(i)) i = 0;
    st.scn = st.scn_next = (uint8_t)i;
    brk_load(i, now);
    uint32_t len = brk_len;
    int32_t native = (int32_t)((float)brk_n16 * SR * 15.0f / (float)len + 0.5f);
    if (st.bpm < 1.0f) st.bpm = (float)clamp(native, 80, 220);       /* the tempo and the space are ours, not the break's: a new break keeps them */
}

static void scenes_init(void)
{
    /* degrees in D minor: 0 = D, 1 = E, 2 = F, 3 = G, 4 = A, 5 = Bb, 6 = C. Each step is {degree, type, accidental}; types
     * 0 m7, 12 maj. The rounds follow one shape: tonic, a major chord a tone or two below, a minor chord of a foreign root,
     * back to the tonic, the same major chord again, then a fourth or sixth, and a minor chord that slips down by a semitone. */
    static const int8_t prog[6][NSTEPS][3] = {
        {{0, 0, 0}, {6, 12, 0}, {3, 0, -1}, {0, 0, 0}, {6, 12, 0}, {3, 0, 0}, {4, 0, 0}, {4, 0, -1}},
        {{0, 0, 0}, {6, 12, 0}, {6, 0, -1}, {0, 0, 0}, {6, 12, 0}, {3, 0, 0}, {1, 0, 0}, {1, 0, -1}},
        {{0, 0, 0}, {5, 12, 0}, {3, 0, 0}, {0, 0, 0}, {5, 12, 0}, {1, 0, 0}, {6, 0, 0}, {6, 0, 1}},
        {{0, 0, 0}, {6, 12, 0}, {4, 12, -1}, {0, 0, 0}, {6, 12, 0}, {3, 0, 0}, {3, 0, -1}, {2, 0, 0}},
        {{0, 0, 0}, {2, 12, 0}, {1, 12, -1}, {0, 0, 0}, {6, 12, 0}, {5, 0, 0}, {4, 0, 0}, {4, 0, -1}},
        {{0, 0, 0}, {3, 12, 0}, {4, 0, -1}, {0, 0, 0}, {3, 12, 0}, {5, 0, 0}, {4, 0, 0}, {4, 0, -1}},
    };
    static const uint8_t space[6] = {60, 75, 45, 85, 65, 55};
    for (uint32_t i = 0; i < NALL; i++) {
        uint32_t k = i < NBREAKS ? i : (i - NBREAKS) % 5u;      /* each break its own round; the user slots take the first five in turn */
        for (int n = 0; n < NSTEPS; n++) {
            scene[i].prog[n] = prog[k][n][0];
            scene[i].type[n] = (uint8_t)prog[k][n][1];
            scene[i].acc[n] = prog[k][n][2];
        }
        scene[i].ltype = CH_SCALE;           /* the keys: the chord the scale has on each note */
        scene[i].space = space[k];
        scene[i].bpm = 0;
        memset(&trk[i], TRK_NONE, sizeof trk[i]);
    }
}

static void pt_from(ptk_t *t, const psq_t *q, uint32_t rate)      /* steps, as a take */
{
    memset(t, 0, sizeof *t);
    uint32_t n = q->n * rate; t->bars = 1;
    while (t->bars < 16u && t->bars * 16u < n) t->bars *= 2u;
    n = t->bars * 16u;
    int k = 0;
    for (uint32_t i = 0; i < q->n && i < PQ_STEPS && i * rate < n; i++) {
        if (q->key[i] < 0) continue;
        uint32_t l = q->len[i] * rate;
        for (uint32_t j = i + 1u; j < q->n && j < PQ_STEPS; j++) if (q->key[j] >= 0) { if (l > (j - i) * rate) l = (j - i) * rate; break; }
        t->e[k].at = (uint8_t)(i * rate); t->e[k].len = (uint8_t)(l > 255u ? 255u : l); t->e[k++].key = q->key[i];
    }
}
static void bt_from(btk_t *t, const bqs_t *q)
{
    memset(t, 0, sizeof *t);
    t->bars = q->n > 16u ? 2 : 1; t->only = q->only;
    for (uint32_t i = 0; i < q->n && i < TRK_ROWS; i++) {
        if (q->sl[i] < 0 || q->sl[i] > 15) continue;
        for (uint32_t j = 0; j < q->len[i] && i + j < TRK_ROWS && !(j && q->sl[i + j] != TRK_NONE); j++)
            t->c[i + j] = (uint16_t)((uint32_t)(q->sl[i] + 1) | (j ? 0u : BT_HIT) | (q->fl[i] & 1u ? 1u << 9 : 0u) | (q->fl[i] >> 1 ? 1u << 8 : 0u));
    }
}
static void steps_init(void)                     /* the break's: none. The pads': the scenes' eight chords, two bars each */
{
    static psq_t q;
    for (int v = 0; v < NVER; v++) {
        memset(&btkv[v], 0, sizeof btkv[v]); btkv[v].bars = 2;
        q.n = NSTEPS;
        for (int i = 0; i < NSTEPS; i++) {
            q.len[i] = 1;
            q.key[i] = scene[v].prog[i] < 0 ? (int16_t)-1 : (int16_t)(scene[v].prog[i] | (int32_t)scene[v].type[i] << 8 | (scene[v].acc[i] > 0 ? 32 << 8 : scene[v].acc[i] < 0 ? 64 << 8 : 0));
        }
        pt_from(&ptkv[v], &q, 32u);
        for (int e = 0; e < NVE; e++) { vset[e][v].rate = e == V_PAD; vset[e][v].tr = 0; }
    }
    for (int e = 0; e < NVE; e++) ver[e] = ver_next[e] = 0;
    ptk_new = 1;
}

static float vres[2];

/* the key everything plays in: a root and a scale of seven notes. D minor to start with; the white key D is always its root */
#define NSCALE 7
static const struct { const char *name; int8_t n[7]; } SCALES[NSCALE] = {
    {"MINOR", {0, 2, 3, 5, 7, 8, 10}}, {"PHRYGIAN", {0, 1, 3, 5, 7, 8, 10}}, {"DORIAN", {0, 2, 3, 5, 7, 9, 10}}, {"HARM MINOR", {0, 2, 3, 5, 7, 8, 11}},
    {"PHRYG DOM", {0, 1, 4, 5, 7, 8, 10}}, {"MAJOR", {0, 2, 4, 5, 7, 9, 11}}, {"MIXOLYDIAN", {0, 2, 4, 5, 7, 9, 10}}};
static volatile uint8_t sc_type, sc_root;        /* sc_root: semitones over D, 0..11 */
static int32_t sc_semi(int32_t deg)              /* a degree (below 0 too) in semitones from the root */
{
    int32_t o = deg >= 0 ? deg / 7 : -((6 - deg) / 7);
    return 12 * o + SCALES[sc_type].n[deg - 7 * o];
}
static int32_t sc_deg(int32_t semi)              /* the degree at, or just under, so many semitones */
{
    int32_t o = semi >= 0 ? semi / 12 : -((11 - semi) / 12), r = semi - 12 * o, d = 6;
    while (d > 0 && SCALES[sc_type].n[d] > r) d--;
    return 7 * o + d;
}
/* a chord's key: degree | type << 8; bits 5 and 6 of the type: sharp, flat (a semitone up or down) */
#define CH_SHARP (32 << 8)
#define CH_FLAT (64 << 8)
static int32_t ch_acc(int32_t key) { return key & CH_SHARP ? 1 : key & CH_FLAT ? -1 : 0; }
static int32_t scale_note(int32_t deg) { return 50 + (sc_root > 6 ? sc_root - 12 : sc_root) + sc_semi(deg); }

static const struct { const char *name; uint8_t n; int8_t iv[5]; } CHTYPE[NCHTYPES] = {
    {"m7", 4, {0, 3, 7, 10}},      {"M7", 4, {0, 4, 7, 11}},
    {"m9", 5, {0, 3, 7, 10, 14}},  {"M9", 5, {0, 4, 7, 11, 14}},
    {"7", 4, {0, 4, 7, 10}},       {"9", 5, {0, 4, 7, 10, 14}},
    {"sus2", 4, {0, 2, 7, 12}},    {"sus4", 4, {0, 5, 7, 12}},
    {"add9", 4, {0, 4, 7, 14}},    {"m11", 5, {0, 3, 7, 10, 17}},
    {"6", 4, {0, 4, 7, 9}},        {"m", 4, {0, 3, 7, 12}},
    {"maj", 4, {0, 4, 7, 12}},     {"m7b5", 4, {0, 3, 6, 10}},
    {"KEY", 4, {0, 3, 7, 10}},     /* the chord the scale itself has there: worked out in ch_iv; so are the next */
    {"TRIAD", 4, {0, 3, 7, 11}}, {"9TH", 5, {0, 3, 7, 10, 14}}, {"ADD9", 4, {0, 3, 7, 14}}, {"SUS2", 4, {0, 2, 7, 11}},
    {"SUS4", 4, {0, 5, 7, 11}},  {"6TH", 4, {0, 3, 7, 9}},      {"OPEN", 3, {0, 7, 11}},
    {"NOTE", 1, {0}},        {"CLUSTER", 3, {0, 1, 7}},
};
static int32_t ch_iv(int32_t deg, int32_t type, int32_t n)
{
    static const uint8_t DIA[9][5] = {{0, 2, 4, 7}, {0, 2, 4, 6, 8}, {0, 2, 4, 8}, {0, 1, 4, 7}, {0, 3, 4, 7}, {0, 2, 4, 5}, {0, 4, 7}, {0, 7}, {0, 1, 4}};      /* degrees over the root */
    if (type == CH_SCALE || type >= NCHTYPES) return sc_semi(deg + 2 * n) - sc_semi(deg);
    if (type > CH_SCALE) return sc_semi(deg + DIA[type - CH_TRIAD][n]) - sc_semi(deg);
    return CHTYPE[type].iv[n];
}
/* a chord's notes, semitones over its root. CH_FREE: the degrees held over the lowest, a bit each from 16 up */
static int ch_notes(int32_t key, int8_t *iv)
{
    const int32_t deg = key & 255, type = key >> 8 & 31;
    if (type != CH_FREE) { const int t = type < NCHTYPES ? type : CH_SCALE; for (int i = 0; i < CHTYPE[t].n; i++) iv[i] = (int8_t)ch_iv(deg, t, i); return CHTYPE[t].n; }
    int n = 1; iv[0] = 0;
    for (int b = 0; b < 15 && n < 5; b++) if (key >> (16 + b) & 1) iv[n++] = (int8_t)(sc_semi(deg + b + 1) - sc_semi(deg));
    return n;
}

#include "dirt.h"
static uint8_t mt_salt[NVER][PT_EV];             /* which throw of the dice each sound of the takes is on: MUTATE changes it */
#include "synth.h"
static void chord_on(int32_t key, uint8_t pad, int layer, int keep, uint32_t dice)    /* degree | type << 8; < 0 = release; the second layer adds to the first.
                                              * keep: fingers that change one at a time, so the notes that stay are not struck again */
{
    v_new = 1;
    int8_t civ[6];
    const int cn = key >= 0 ? ch_notes(key, civ) : 0, fr = key >= 0 && (key >> 8 & 31) == CH_FREE;
    uint8_t has = 0;
    if (!layer) {
        for (int i = 0; i < NVOICES; i++) {
            int stay = 0;
            if (keep && fr && vo[i].on && vo[i].gate && vo[i].pn == pad)
                for (int n = 0; n < cn; n++) if (vo[i].nt == scale_note(key & 255) + ch_acc(key) + civ[n]) { stay = 1; has |= (uint8_t)(1u << n); }
            if (!stay) vo[i].gate = 0;
        }
        for (int i = 0; i < NVOICES; i++)    /* a new chord: the old tails leave in a quarter of a second (the reverb
                                              * keeps them sounding), or twenty voices pile up */
            if (vo[i].on && !vo[i].gate && vo[i].rel < 0.0011f) vo[i].rel = 0.0011f;
    }
    if (key < 0) return;
    int32_t deg = key & 255, type = (key >> 8) & 31, acc = ch_acc(key);
    /* the fingers' own chord is as they play it. The others, the voicing: each tone goes to the octave nearest the last chord's middle, so the chords move by the smallest steps and
     * the notes stay in one window; a ninth or eleventh keeps off its neighbours by sitting an octave up */
    static float vcs[NLAY] = {50.0f, 50.0f};
    float vc = vcs[layer];
    int32_t vnote[6], np = cn, lo = (int32_t)vc - 6, sum = 0;
    for (int n = 0; n < np; n++) {
        int32_t pc = scale_note(deg) + acc + civ[n];
        if (fr || type == CH_NOTE) { vnote[n] = pc; sum += pc; continue; }
        int32_t note = lo + (((pc - lo) % 12) + 12) % 12;
        if (note < 41) note += 12;
        for (int m = 0; m < n && CHTYPE[type].iv[n] >= 12; m++)      /* an extension: once up, away from the tone it would rub on */
            if (note - vnote[m] < 3 && vnote[m] - note < 3) { note += 12; break; }
        vnote[n] = note;
        sum += note;
    }
    if (!fr && type != CH_NOTE) vcs[layer] = vc = fm_clampf((float)sum / (float)np, 46.0f, 55.0f);
    for (int n = 0; n < np; n++) {
        int32_t note = vnote[n];
        if (has >> n & 1u) continue;
        voice_t *v = 0;
        float low = 9.0f;
        for (int i = 0; i < NVOICES; i++) {                /* a free voice, or the quietest released one */
            if (!vo[i].on) { v = &vo[i]; break; }
            if (!vo[i].gate && vo[i].env < low) { low = vo[i].env; v = &vo[i]; }
        }
        if (!v) return;
        memset(v, 0, sizeof *v);
        v->on = v->gate = 1; v->pn = pad; v->nt = (int8_t)note;
        v->d = mt_dice(pad, dice + (uint32_t)n * 13u, deg);
        v->seed = dice + (uint32_t)n * 13u; v->deg = deg;
        v->due = n * 200; v->idx = ~0u;
        v->att = PRE[pad].att; v->rel = v->rel0 = PRE[pad].rel;
    }
}

/* ---- reverb (4 combs + 2 all-passes per side) and delay ---- */
static int16_t comb[2][4][1801] PLAT_POOL;
#define TO16(x) ((int16_t)clamp((int32_t)((x) * 8192.0f), -32767, 32767))
#define FROM16(v) ((float)(v) / 8192.0f)
static int16_t ap[2][2][601] PLAT_POOL;
static int16_t echo[8192] PLAT_POOL;
static uint32_t ci[2][4], ai[2][2], ei;
static float cs[2][4];
static const uint16_t CL[2][4] = {{1116, 1277, 1422, 1617}, {1188, 1356, 1491, 1800}};
static const uint16_t AL[2][2] = {{556, 225}, {600, 248}};

static inline __attribute__((always_inline)) int16_t rv16(float x)
{
    int32_t v = (int32_t)(x * 8192.0f);
    return (int16_t)(v < -32767 ? -32767 : v > 32767 ? 32767 : v);
}
/* both sides in one call, from RAM: out of the way of the flash cache's misses */
static PLAT_RAM_CODE void reverb(float xl, float xr, float fb, float damp, float *out)
{
    for (int c = 0; c < 2; c++) {
        float x = c ? xr : xl, y = 0.0f;
        for (int k = 0; k < 4; k++) {
            float v = FROM16(comb[c][k][ci[c][k]]);
            cs[c][k] += (v - cs[c][k]) * damp;
            comb[c][k][ci[c][k]] = rv16(x + cs[c][k] * fb);
            if (++ci[c][k] >= CL[c][k]) ci[c][k] = 0;
            y += v;
        }
        y *= 0.25f;
        for (int k = 0; k < 2; k++) {
            float v = FROM16(ap[c][k][ai[c][k]]);
            ap[c][k][ai[c][k]] = rv16(y + v * 0.5f);
            y = v - y * 0.5f;
            if (++ai[c][k] >= AL[c][k]) ai[c][k] = 0;
        }
        out[c] = y;
    }
}

#include "mod.h"
static float brk_at(float p)
{
    p += (float)brk_len - mod_wob[MB_BREAK];     /* the LFO's wobble: read a little behind, more and less */
    uint32_t len = brk_len, i = (uint32_t)p % len;
    float f = p - (float)(uint32_t)p;
    return ((float)brk_pcm[i] * (1.0f - f) + (float)brk_pcm[(i + 1u) % len] * f) / 32768.0f;
}

/* a place to read in the break, and how loud */
typedef struct { float pos, gain; } rd_t;

/* x samples into a piece of "length" samples that starts at "start". The break always plays at its own speed, so
 * the tempo never changes the pitch: a slower tempo leaves a gap, filled by rocking on the piece's end while it
 * fades; a faster one cuts the piece short. */
static rd_t piece(float start, float length, float x)
{
    rd_t r = {start + x, 1.0f};
    if (x >= length) {
        float d = x - length, w = length * 0.5f > 441.0f ? 441.0f : length * 0.5f;
        float q = d - (float)(int)(d / (2.0f * w)) * 2.0f * w;
        r.pos = start + (q < w ? length - q : length - 2.0f * w + q);
        r.gain = fm_clampf(1.0f - d / length, 0.0f, 1.0f);
    }
    return r;
}

static float read_at(rd_t r) { return brk_at(r.pos) * r.gain; }
static float read_way(float start, float length, float x, int back)   /* a piece, forwards or backwards */
{
    rd_t r = piece(start, length, x);
    if (back) r.pos = 2.0f * start + length - r.pos;
    return read_at(r);
}

/* ALGORITHM: eighths are taken from elsewhere in the loop; the higher the knob, the more often and from farther
 * away, and some play backwards. The first eighth of each bar stays */
static uint32_t vary_seed = 0x2F6E2B1u;
static uint32_t vary_rnd(void)
{
    vary_seed ^= vary_seed << 13; vary_seed ^= vary_seed >> 17; vary_seed ^= vary_seed << 5;
    return vary_seed;
}
static uint8_t vary_roll;                                     /* the eighth is a roll: 2 of sixteenths, 3 of thirty-seconds */
static uint8_t vary_rev;                                      /* this sixteenth is read backwards */
static uint32_t vary_pick(uint32_t step, uint32_t n16, uint32_t much)
{
    static int32_t jump;                                      /* in sixteenths, held for the whole eighth */
    static uint8_t back;                                      /* so is the whole eighth */
    if (!much || step % 16u < 2u) jump = 0, back = 0, vary_roll = 0;
    else if (step % 2u == 0u) {
        jump = 0;
        vary_roll = much > 40u && vary_rnd() % 100u < (much - 40u) / 3u ? (vary_rnd() & 1u ? 2 : 3) : 0;      /* past 40: rolls, up to one eighth in five */
        back = vary_rnd() % 100u < much * 2u / 5u;         /* up to four in ten */
        if (vary_rnd() % 100u < 25u + much * 2u / 3u) {
            uint32_t far = 1u + much * (n16 / 4u - 1u) / 100u;    /* in eighths: one .. half the loop */
            int32_t d = (int32_t)(far - vary_rnd() % (far / 2u + 1u));
            jump = vary_rnd() & 1u ? 2 * d : -2 * d;
        }
    }
    vary_rev = back;
    int32_t swap = back ? (step % 2u ? -1 : 1) : 0;           /* backwards: the second half first */
    return (uint32_t)((int32_t)(step + n16) + jump + swap) % n16;
}

/* ---- fills: a bar made of the break's own kick, snare and ghost note, then the break again. PRESETS while
 * playing brings the new break in through one, at the same tempo ---- */
#define NFILL 5
static volatile uint8_t fill_req;            /* 1..NFILL: asked for, waiting for the bar line */
static volatile uint8_t fill_on, fill_kind, fill_next;
static float fill_read(float spb, uint32_t step, float x, uint32_t n16, float src, float ra)
{
    /* K kick, S snare, s soft snare, g ghost, r the snare twice */
    static const char *const F[NFILL] = {"K.S.gggsSsSSg.Ks", "KgKgSgKgKgKgSggS", "S.ggK.sKgKsgS.SS",
                                         "K.sSgsK.sSgsSsSS", "K..KS.g.ssSSrrrr"};
    static const uint8_t KIT[NBREAKS][3] = {{0, 5, 14}, {0, 4, 3}, {0, 2, 3}, {0, 4, 12}, {0, 4, 13}, {0, 12, 3}};
    uint32_t k = step % 16u;
    char c = F[fill_kind % NFILL][k];
    if (c == '.') return 0.0f;
    int w = c == 'K' ? 0 : c == 'g' ? 2 : 1;
    uint32_t at = st.scn < NBREAKS ? KIT[st.scn][w] : w == 0 ? 0u : w == 1 ? 4u : 2u;
    at %= n16;
    float g = c == 's' ? 0.55f : c == 'g' || c == 'r' ? 0.8f : 1.0f, L = spb;
    if (c == 's' || c == 'r') g *= 0.7f + 0.3f * (float)k / 15.0f;
    if (c == 'r') { L = spb * 0.5f; if (x >= L) x -= L; }
    brk_key = (uint8_t)(at * 16u / n16);
    brk_src = (uint8_t)at;
    return read_at(piece((float)at * src, ra > 1.0f ? src : src * ra, x * ra)) * g * fm_clampf((L - x) / 40.0f, 0.0f, 1.0f);
}

/* ---- the bass, synthesised: line 0 hits with the break's kick, the others are two-bar lines on the chord ---- */
static int32_t cur_chord = -1;
static uint32_t cur_sig;                     /* the same with the pads: a chord replayed with another pad sounds again */
#define NBASSL 8
static volatile uint16_t pad_pcs;                   /* the pitch classes of the chord sounding, one bit each (the keys' lights) */
static volatile int16_t bass_nt = -1;               /* the same, the note itself */
static volatile float bass_lvl;
static volatile int16_t bass_pc = -1;               /* the bass note sounding, its pitch class (the keys' lights) */
static volatile uint8_t bass_sel[NALL], bass_vol = 70;
static volatile uint8_t bass_pend[NALL];     /* the line picked; it takes over at the next bar (the screen shows this one) */
static volatile int8_t bass_oct;             /* -1..1, OCT - / + on the BASS page */
/* sixteenth, semitones over the root (99: the chord's third), length in sixteenths */
typedef struct { uint8_t at; int8_t iv; uint8_t len; } bnote_t;
/* the last three suit any loop: between the kicks, rolling behind them, and one note under it all */
#define ANY_LINES \
    {{2,0,2}, {6,0,2}, {10,0,2}, {14,0,2}, {18,0,2}, {22,0,2}, {26,0,2}, {30,0,2}}, \
    {{2,0,1}, {3,0,1}, {6,0,1}, {7,0,1}, {10,0,1}, {11,0,1}, {14,12,1}, {18,0,1}, {19,0,1}, {22,0,1}, {26,0,1}, {30,10,1}}, \
    {{0,0,30}}
static const bnote_t BLINE[NBREAKS][NBASSL - 1][12] = {
    {   /* COBALT */
        {{2,0,6}, {10,0,6}, {18,0,6}, {26,-2,6}},
        {{2,0,2}, {7,0,2}, {10,0,2}, {15,12,1}, {18,0,2}, {23,0,2}, {26,10,2}},
        {{2,0,1}, {3,0,1}, {6,0,1}, {11,0,1}, {14,0,1}, {15,7,1}, {18,0,1}, {19,0,1}, {22,0,1}, {27,0,1}, {30,10,1}, {31,12,1}},
        {{2,0,2}, {5,12,1}, {10,0,2}, {13,12,1}, {18,0,2}, {21,12,1}, {26,10,2}, {29,7,1}},
        ANY_LINES,
    },
    {   /* CESIUM */
        {{0,0,6}, {10,0,6}, {16,0,6}, {26,-2,6}},
        {{0,0,3}, {6,0,3}, {10,0,2}, {13,99,2}, {16,0,3}, {22,0,3}, {26,-2,4}},
        {{0,0,2}, {3,0,2}, {6,0,2}, {10,0,2}, {13,7,2}, {16,0,2}, {19,0,2}, {22,0,2}, {26,10,2}, {29,12,2}},
        {{0,0,2}, {6,12,2}, {10,0,2}, {14,7,1}, {16,0,2}, {22,12,2}, {26,0,2}, {30,10,1}},
        ANY_LINES,
    },
    {   /* RADON */
        {{0,0,8}, {10,0,6}, {16,0,8}, {26,-2,6}},
        {{0,0,2}, {3,0,2}, {7,0,2}, {10,0,3}, {16,0,2}, {19,0,2}, {23,99,2}, {26,0,3}},
        {{0,0,1}, {2,0,1}, {3,0,1}, {6,0,1}, {8,0,1}, {10,0,1}, {11,12,1}, {16,0,1}, {18,0,1}, {19,0,1}, {22,10,1}, {26,0,1}},
        {{0,0,2}, {5,12,1}, {10,0,2}, {13,10,1}, {16,0,2}, {21,12,1}, {26,0,2}, {29,7,1}},
        ANY_LINES,
    },
    {   /* THORIUM */
        {{0,0,6}, {10,0,6}, {16,0,8}, {26,-2,6}},
        {{0,0,3}, {6,0,3}, {10,0,4}, {16,0,2}, {19,0,3}, {26,0,2}, {30,99,2}},
        {{0,0,2}, {4,0,2}, {6,0,2}, {10,0,2}, {12,7,2}, {16,0,2}, {19,0,2}, {22,10,2}, {26,0,2}, {30,12,2}},
        {{0,0,2}, {6,12,2}, {10,0,2}, {16,0,2}, {19,12,2}, {26,0,2}, {30,10,2}},
        ANY_LINES,
    },
    {   /* POLONIUM */
        {{0,0,6}, {6,0,4}, {10,0,6}, {16,0,6}, {22,0,4}, {26,-2,6}},
        {{0,0,2}, {3,0,2}, {6,0,3}, {10,0,3}, {16,0,2}, {19,0,2}, {22,99,3}, {26,0,3}},
        {{0,0,1}, {3,0,1}, {6,0,1}, {9,0,1}, {12,0,1}, {14,0,1}, {16,0,1}, {19,0,1}, {22,0,1}, {25,12,1}, {28,10,1}, {30,7,1}},
        {{0,0,2}, {3,12,1}, {6,0,2}, {10,0,2}, {14,12,1}, {16,0,2}, {19,12,1}, {22,0,2}, {26,10,2}},
        ANY_LINES,
    },
    {   /* PLUTONIUM */
        {{0,0,7}, {8,0,7}, {16,0,7}, {24,-2,7}},
        {{0,0,3}, {4,0,2}, {8,0,3}, {14,99,2}, {16,0,3}, {20,0,2}, {24,0,3}, {30,10,2}},
        {{0,0,2}, {3,0,2}, {6,0,2}, {8,0,2}, {11,0,2}, {14,7,2}, {16,0,2}, {19,0,2}, {22,0,2}, {24,10,2}, {27,12,2}, {30,7,2}},
        {{0,0,2}, {4,12,2}, {8,0,2}, {12,10,2}, {16,0,2}, {20,12,2}, {24,0,2}, {28,7,2}},
        ANY_LINES,
    },
};
#include "bass.h"
static int32_t bs_in(int32_t m) { const int32_t r = 50 + (sc_root > 6 ? sc_root - 12 : sc_root); return r + sc_semi(sc_deg(m - r)); }
static int32_t bs_tr(int32_t m, int32_t tr) { const int32_t r = 50 + (sc_root > 6 ? sc_root - 12 : sc_root), d = sc_deg(m - r); return tr ? m + sc_semi(d + tr) - sc_semi(d) : m; }     /* so many notes of the scale up or down */     /* the note, or the one under it, in the scale */
static uint8_t bs_cut;                           /* a note struck: the step it would make is let go in three milliseconds */
static float bass_voice(float spb)
{
    /* where each break has its kick, a bit a sixteenth; a user's break: the quarters */
    
    static float env, target, ph, inc = 0.0017f, to = 0.0017f;
    static int32_t left, seen = -1, deg, type;
    static int32_t bacc, bpc = -1, bnt;
    if (cur_chord >= 0) deg = cur_chord & 255, type = cur_chord >> 8 & 31, bacc = ch_acc(cur_chord);    /* the last chord stays */
    {                                        /* a new line waits for the first beat of the next bar */
        static int32_t pseen = -1;
        int32_t s16 = (int32_t)(uint32_t)(song >> 32);
        if (s16 != pseen) {
            pseen = s16;
            if (!(s16 & 15) && bass_pend[0] != bass_sel[0]) bass_sel[0] = bass_pend[0];
        }
    }
    uint32_t line = bass_sel[0] % NBASSX;
    static int acc;
    int hit = 0;
    const int own = line >= NBASSL, fixed = own && (bu_fix >> (line - NBASSL) & 1u);
    if (fixed) deg = bacc = 0;                   /* a line that stays in the key */
    int32_t root = 26 + (scale_note(deg) + bacc - 26) % 12 + 12 * bass_oct;             /* D1 .. Db2, an octave either way */
    {                                        /* a key held on the BASS page: its note, over the line */
        static int8_t was = BU_NONE;
        static uint8_t hits;
        const uint8_t hn = bs_hits;
        const int8_t h = bs_hand;
        const int again = h == was && h != BU_NONE && hn != hits;
        hits = hn;
        if (h != was || again) {
            left = 0;
            if (h != BU_NONE) {
                const uint8_t fl = bs_hfl;
                const int32_t hr = own ? root : 26 + (scale_note(0) - 26) % 12 + 12 * bass_oct, m = own && bacc ? hr + h : bs_in(hr + h);      /* the key says its note: only over a line of yours that follows the pads it moves with them */
                bnt = m;
                bpc = (m % 12 + 12) % 12;
                to = 440.0f * fm_exp2f((float)(m - 69) / 12.0f) / SR;
                if (again || (was == BU_NONE && !(fl & BF_SLIDE)) || env < 0.05f) { inc = to; env *= 0.35f; hit = 1; }        /* a second key while one is down slides to it */
                acc = fl & BF_ACC;
            } else if (own && st.playing && bs_seq && !tk_busy) {      /* let go over its own place in the line: the line goes on with it */
                const ptk_t *u = &bul[line - NBASSL];
                const int32_t nn = u->bars * 16, at = (int32_t)((uint32_t)(song >> 32) % (uint32_t)nn);
                for (int i = 0; i < PT_EV; i++) {
                    const int32_t d = u->e[i].len ? (at - u->e[i].at + nn) % nn : 999;
                    if (d < u->e[i].len && BNOTE(u->e[i].key) == was) left = (int32_t)((float)(u->e[i].len - d) * spb * 0.95f);
                }
            }
            was = h;
        }
    }
    if (bs_hand != BU_NONE) { target = 1.0f; seen = st.playing ? (int32_t)(uint32_t)(song >> 32) : -1; }
    else if (!bs_seq) { seen = -1; left = 0; target = 0.0f; }
    else     if (!st.playing) { seen = -1; left = 0; target = 0.0f; }
    else if (!line) {
        int32_t at = (int32_t)(uint32_t)(song >> 32);
        if (at != seen) {
            seen = at;
            uint32_t kicks = st.scn < NBREAKS ? KICKS[st.scn] : 0x11111111u;
            if (kicks >> (brk_src & 31u) & 1u) {
                const int32_t m = bs_tr(root, VS(V_BASS).tr); bnt = m;
                bpc = (m % 12 + 12) % 12;
                to = inc = 440.0f * fm_exp2f((float)(m - 69) / 12.0f) / SR;
                target = 1.0f;
                hit = 1; acc = 0;
            }
        }
        target = flush(target * 0.99985f);
    } else {
        int32_t at = (int32_t)(uint32_t)(song >> 32);
        if (at != seen && !(own && tk_busy)) {
            seen = at;
            const uint32_t idx = (uint32_t)at;
            const float lspb = spb;
            const int32_t tr = VS(V_BASS).tr;
            if (at != bs_skip) {
            const bnote_t *n = line < NBASSL ? BLINE[st.scn % NBREAKS][line - 1u] : 0;
            if (!n) {                                         /* a line of yours */
                const ptk_t *u = &bul[line - NBASSL];
                const uint32_t nn = u->bars * 16u, row = idx % nn;
                const pev_t *v = 0;
                for (int i = 0; i < PT_EV; i++) if (u->e[i].len && u->e[i].at == row) v = &u->e[i];
                if (v) {
                    const uint32_t len = v->len, nx = (row + len) % nn, fl = BFLAG(v->key);
                    int tie = 0;                              /* held into a slide */
                    for (int i = 0; i < PT_EV; i++) tie |= u->e[i].len && u->e[i].at == nx && (BFLAG(u->e[i].key) & BF_SLIDE);
                    const int32_t nt = BNOTE(v->key), m = bs_tr(bacc ? root + nt : bs_in(root + nt), tr);     /* over a chord from outside the scale: as written */
                    bpc = (m % 12 + 12) % 12; bnt = m;
                    to = 440.0f * fm_exp2f((float)(m - 69) / 12.0f) / SR;
                    acc = (int)(fl & BF_ACC);
                    if (!(fl & BF_SLIDE) || left <= 0) { inc = to; hit = 1; env *= 0.35f; }
                    left = (int32_t)((float)len * lspb * (tie || len > 8u ? 1.03f : 0.90f));
                }
            } else for (int i = 0; i < 12; i++)
                if (n[i].len && n[i].at == idx % 32u) {
                    int iv = n[i].iv == 99 ? ch_iv(deg, type, 1) : n[i].iv;
                    const int32_t m = bs_tr(root + iv, tr); bnt = m;
                    bpc = (m % 12 + 12) % 12;
                    to = 440.0f * fm_exp2f((float)(m - 69) / 12.0f) / SR;
                    hit = 1; acc = 0;
                    if (left <= 0) inc = to;                  /* a fresh note starts in tune; a tied one slides */
                    left = (int32_t)((float)n[i].len * lspb * 0.96f);
                }
            }
        }
        target = left > 0 ? 1.0f : 0.0f;
        if (left > 0) left--;
    }
    inc += (to - inc) * 0.004f;
    env = flush(env + (target - env) * (target > env ? 0.02f : 0.003f));
    if (hit) ph = 0.0f;                      /* (bass_frame lets the step go) */
    const float binc = inc * mod_wob[MB_BASS];
    ph = FRAC(ph + binc);
    bass_pc = env > 0.05f && (st.playing || bs_hand != BU_NONE) ? (int16_t)bpc : (int16_t)-1;
    bass_nt = bass_pc >= 0 ? (int16_t)bnt : (int16_t)-1; bass_lvl = env * (float)bass_vol * 0.01f;
    if (hit) bs_cut = 1;
    if (env < 0.001f && !hit) return 0.0f;
    float x;
    if (bs_snd == BS_SUB) {
        static float dv = 2.4f, h2 = 0.22f;
        static uint8_t cut = 45;
        if (cut != bs_p[BP_CUT]) { cut = bs_p[BP_CUT]; float m = fm_exp2f(((float)cut - 45.0f) * 0.035f); dv = 2.4f * m; h2 = fm_clampf(0.22f * m, 0.0f, 0.5f); }     /* CUTOFF: how many harmonics it has */
        x = dv * fm_sin_turns(ph);
        x = (x / (1.0f + fm_fabsf(x)) * 1.3f + h2 * fm_sin_turns(FRAC(2.0f * ph))) * (acc ? 1.25f : 1.0f);
    } else x = bs_osc(binc, hit, acc);
    return x * env * sm_v[SM_BASS] * 0.0048f * (1.0f - 0.45f * fm_clampf(duck_env * 3.0f, 0.0f, 1.0f));
}
static float bass_frame(float spb)
{
    static float last, res;
    static uint8_t was;
    float x = bass_voice(spb);
    if (bs_cut || was != bs_snd) { bs_cut = 0; was = bs_snd; res = last - x; }
    res = flush(res * 0.983f);
    x += res;
    return last = x;
}

#include "breaks.h"

/* ---- one-shots: effects and voices ---- */
#define NSHOTV 3
/* what each is like, 0..100. LEVEL: 70 as recorded; TUNE: 50, an octave either way; LENGTH: 100 the whole of it; FILTER: 50 off, below it
 * a low-pass, above a high-pass */
enum { SP_LEVEL, SP_TUNE, SP_LEN, SP_FILT, NSP };
static volatile uint8_t smpp[NSHOTS][NSP];
static void smp_reset(int i) { smpp[i][SP_LEVEL] = 70; smpp[i][SP_TUNE] = 50; smpp[i][SP_LEN] = 100; smpp[i][SP_FILT] = 50; }
static struct { const uint8_t *d; uint32_t n; adpcm_t ad; float a, b, g, fade, ph, inc, env, k, fk, z[2]; uint8_t i, tick; int8_t tr, mode; float o; } sh[NSHOTV];
static uint32_t sh_next;
static float sh_res;
#define SHOT_LOOP 64                             /* on st.shot: the REC loop asks, so it never stops a sound */
static int shot_voice(int i)                     /* the voice sounding this one-shot, or -1 */
{
    for (int k = 0; k < NSHOTV; k++)
        if (sh[k].d == SHOTS[i].d && sh[k].fade == 0.0f) return k;
    return -1;
}
static void shot_set(int i)                      /* the knobs, as they are now */
{
    const volatile uint8_t *q = smpp[sh[i].i];
    sh[i].g = (float)q[SP_LEVEL] * (1.0f / 70.0f);
    sh[i].inc = 0.5f * fm_exp2f(((float)q[SP_TUNE] - 50.0f) / 50.0f + (float)sh[i].tr / 12.0f);
    sh[i].k = q[SP_LEN] >= 100 ? 1.0f : fm_expf(-1.0f / (SR * 0.015f * fm_exp2f((float)q[SP_LEN] * 0.065f)));
    const int f = q[SP_FILT];
    sh[i].mode = f < 50 ? -1 : f > 50;
    if (sh[i].mode) { const float w = 6.2831853f * (f > 50 ? 60.0f * fm_exp2f((float)(f - 50) * 0.13f) : 150.0f * fm_exp2f((float)f * 0.105f)) / SR; sh[i].fk = w / (1.0f + w); }
}
static float shots_frame(void)
{
    float out = 0.0f;
    if (st.shot >= 0) {                          /* by hand a second press stops it; the loop starts it again */
        int k = st.shot & (SHOT_LOOP - 1), at = shot_voice(k);
        const int keep = st.shot & SHOT_LOOP, again = shot_again;
        if (at >= 0 && !keep && !again)
            sh[at].fade = 1.0f / 256.0f;         /* about ten milliseconds, or it clicks */
        else {
            uint32_t i = at >= 0 ? (uint32_t)at : NSHOTV;
            for (uint32_t j = 0; i == NSHOTV && j < NSHOTV; j++)
                if (!sh[j].d) i = j;
            if (i == NSHOTV) i = sh_next++ % NSHOTV;
            if (sh[i].d) sh_res += sh[i].o;      /* it was sounding: no step */
            sh[i].d = SHOTS[k].d; sh[i].n = SHOTS[k].len; sh[i].i = (uint8_t)k;
            sh[i].ad = (adpcm_t){0, 0, 0}; sh[i].a = sh[i].b = 0.0f; sh[i].ph = 0.0f;
            sh[i].env = 1.0f; sh[i].fade = 0.0f; sh[i].z[0] = sh[i].z[1] = 0.0f;
            sh[i].tr = shot_tr; sh[i].tick = 0;
            shot_set((int)i);
        }
        st.shot = -1; shot_tr = 0; shot_again = 0;
    }
    for (int i = 0; i < NSHOTV; i++) {
        if (!sh[i].d) continue;
        if (!(++sh[i].tick & 63u)) shot_set(i);
        if (sh[i].fade > 0.0f && (sh[i].env -= sh[i].fade) <= 0.0f) { sh[i].d = 0; continue; }
        sh[i].ph += sh[i].inc;                   /* 11025 Hz: a new sample every other frame, faster or slower with TUNE */
        while (sh[i].ph >= 1.0f && sh[i].d) {
            sh[i].ph -= 1.0f;
            if (sh[i].ad.pos >= sh[i].n) { sh[i].d = 0; break; }
            sh[i].a = sh[i].b;
            sh[i].b = (float)ad_next(&sh[i].ad, sh[i].d) / 32768.0f;
        }
        if (!sh[i].d) continue;
        float x = (sh[i].a + (sh[i].b - sh[i].a) * sh[i].ph) * sh[i].g * sh[i].env;
        if (sh[i].mode)
            for (int n = 0; n < 2; n++) { sh[i].z[n] = flush(sh[i].z[n] + (x - sh[i].z[n]) * sh[i].fk); x = sh[i].mode > 0 ? x - sh[i].z[n] : sh[i].z[n]; }
        out += sh[i].o = x;
        if ((sh[i].env *= sh[i].k) < 0.0006f) sh[i].d = 0;
    }
    sh_res = flush(sh_res * 0.98f);
    return out + sh_res;
}

/* ---- the cymbal (the FX page's, where HALF was): a crash on every eighth (the even sixteenths), each hit cutting the one before
 * (one tracker channel), a quieter roll of sixteenths on the last beat of the first bar of each step, and a pan that moves one
 * notch per hit, left to right and back (15 positions) ---- */
#define CYM_V 2
static struct { adpcm_t ad; uint32_t n, len; float g, a; uint8_t on; } cym[CYM_V];
static void cymbal_frame(float spb, float gain, float *l, float *r)
{
    (void)spb;
    static int32_t seen = -1;
    static uint32_t next, hit;
    int32_t at = (int32_t)(uint32_t)(song >> 32);
    if (!st.playing) { seen = -1; hit = 0; }
    else if (at != seen) {
        seen = at;
        uint32_t row = (uint32_t)at & 31u;
        int roll = row >= 13u && row <= 15u;
        if (gain > 0.02f && ((row & 1u) == 0u || roll)) {
            for (int v = 0; v < CYM_V; v++)          /* the new hit cuts the old one, with a short fade */
                if (cym[v].on && cym[v].len > cym[v].n + 330u) cym[v].len = cym[v].n + 330u;
            uint32_t m = hit % 28u, p = m < 14u ? m : 28u - m;      /* 0..14..0 */
            cym[next].ad = (adpcm_t){0, 0, 0}; cym[next].n = 0; cym[next].on = 1;
            cym[next].len = CYMBAL_LEN;
            cym[next].g = roll ? 0.55f : 1.0f;
            cym[next].a = (float)(p + 1u) * (0.25f / 16.0f);        /* 0 .. a quarter turn, left .. right */
            next = (next + 1u) % CYM_V;
            hit++;
        }
    }
    float xl = 0.0f, xr = 0.0f;
    for (int v = 0; v < CYM_V; v++) {
        if (!cym[v].on) continue;
        float f = (float)ad_next(&cym[v].ad, smp_cymbal) / 32768.0f;
        if (cym[v].n + 330u >= cym[v].len) f *= (float)(cym[v].len - cym[v].n) * (1.0f / 330.0f);
        f *= cym[v].g;
        xl += f * fm_sin_turns(0.25f - cym[v].a);
        xr += f * fm_sin_turns(cym[v].a);
        if (++cym[v].n >= cym[v].len || cym[v].n >= CYMBAL_LEN) cym[v].on = 0;
    }
    *l = xl * gain * 0.34f;
    *r = xr * gain * 0.34f;
}

/* ---- EQ (EDIT page): low, mid, high for the break and for the pads. 0..100, 50 = flat (the sound untouched),
 * 0 takes the band out, 100 = +12 dB ---- */
enum { EQ_LOW, EQ_MID, EQ_HIGH, NEQ };
static volatile uint8_t eq_v[NT][NEQ] = {{50, 50, 50}, {50, 50, 50}, {50, 50, 50}, {50, 50, 50}, {50, 50, 50}, {50, 50, 50}};
static uint8_t eq_rest[NT], dj_rest[NT];         /* flat and settled: nothing to work out, and not called but every 16 samples (engine_frame) */
static void eq_process(int i, float *l, float *r)
{
    uint8_t *const rest = eq_rest;
    if (rest[i]) {
        if (eq_v[i][0] == 50 && eq_v[i][1] == 50 && eq_v[i][2] == 50) return;
        rest[i] = 0;
    }
    static float g[NT][NEQ] = {{1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}}, lo[NT][2], up[NT][2];
    static uint8_t set[NT][NEQ], there[NT];  /* where the gains have arrived: nothing to glide until a knob moves */
    if (!there[i] || set[i][0] != eq_v[i][0] || set[i][1] != eq_v[i][1] || set[i][2] != eq_v[i][2]) {
    int near = 1;
    for (int k = 0; k < NEQ; k++) {
        const uint8_t v = set[i][k] = eq_v[i][k];
        float to = v <= 50 ? (float)v * 0.02f : 1.0f + (float)(v - 50) * 0.06f;
        g[i][k] += (to - g[i][k]) * 0.002f;          /* no zipper noise */
        if (fm_fabsf(to - g[i][k]) > 0.0005f) near = 0;
    }
    there[i] = (uint8_t)near;
    int flat = eq_v[i][0] == 50 && eq_v[i][1] == 50 && eq_v[i][2] == 50;
    for (int k = 0; k < NEQ; k++)
        if (fm_fabsf(g[i][k] - 1.0f) > 0.01f) flat = 0;
    if (flat) { for (int k = 0; k < NEQ; k++) g[i][k] = 1.0f; lo[i][0] = lo[i][1] = up[i][0] = up[i][1] = 0.0f; rest[i] = 1; there[i] = 0; return; }
    }
    float *x[2] = {l, r};
    for (int c = 0; c < 2; c++) {
        lo[i][c] = flush(lo[i][c] + (*x[c] - lo[i][c]) * 0.069f);    /* below about 250 Hz */
        up[i][c] = flush(up[i][c] + (*x[c] - up[i][c]) * 0.51f);     /* above about 2.5 kHz: the rest */
        float low = lo[i][c], high = *x[c] - up[i][c], mid = *x[c] - low - high;
        *x[c] = low * g[i][EQ_LOW] + mid * g[i][EQ_MID] + high * g[i][EQ_HIGH];
    }
}

/* REC counts one bar in (rec_arm), and each take can be undone */
static volatile uint8_t rec_arm, undo_ok;
static uint32_t song_from;                               /* the bar PLAY began on */
static volatile uint8_t rec_click;                       /* REC started the song: its bar of count-in is heard */
static int32_t arm_bar = -1;                     /* the bar REC was pressed in; -1: not seen yet */
static __typeof__(loop[0]) undo_loop[NLOOP];
static uint32_t undo_n;
static void rec_frame(void)
{
    if (!rec_arm) return;
    int32_t bar = (int32_t)(uint32_t)(song >> 36);
    if (arm_bar < 0) arm_bar = bar;
    else if (bar != arm_bar) {
        for (int i = 0; i < NLOOP; i++) undo_loop[i] = loop[i];
        undo_n = loop_n;
        undo_ok = 1;
        if (!loop_n) loop_org = (int32_t)(bar * 16);     /* an empty loop begins where this take does */
        rec_arm = 0;
        if (rec_click) { song = (song & 0xFFFFFFFFu) | (uint64_t)song_from << 36; bar = (int32_t)song_from; if (loop_org) loop_org = 0; loop_at = -1; rec_click = 0; }      /* from silence, the count-in is not part of the song: the take begins on its first bar */
        st.rec = 1;
    }
}

/* once a frame, while playing: write what is held, and play what the loop has on a new sixteenth. A one-shot goes
 * to the nearest sixteenth; chords and slices to the one they are held in. */
static void loop_frame(void)
{
    uint32_t i = (uint32_t)loop_pos();
    if (st.shot >= 0 && st.rec && (shot_again || shot_voice(st.shot) < 0)) {   /* a press that stops is not recorded */
        uint32_t near = i;
        if ((uint32_t)song >= 0x80000000u) { near = (i + 1u) % (uint32_t)LOOPLEN; loop_skip = (int32_t)near; }
        loop[near].shot = st.shot; loop[near].tr = shot_tr;
        loop_n++;
    }
    if ((int32_t)i != loop_at) {
        loop_at = (int32_t)i;
        if (loop_skip == (int32_t)i) loop_skip = -1;          /* just played by hand */
        else if (loop[i].shot >= 0 && st.shot < 0) { shot_tr = loop[i].tr; st.shot = (int8_t)(loop[i].shot | SHOT_LOOP); }
    }
    loop_slice = loop[i].slice;
}

/* DJ filter, one knob: 50 off, down to 0 closes a low-pass (150 Hz), up to 100 opens a high-pass (4 kHz) */
static void dj_process(int i, float *l, float *r)
{
    static float z[NT][2][2], pos[NT] = {50.0f, 50.0f, 50.0f, 50.0f, 50.0f, 50.0f};
    uint8_t *const rest = dj_rest;
    if (rest[i]) { if (st.djf[i] == 50) return; rest[i] = 0; }
    pos[i] += ((float)st.djf[i] - pos[i]) * 0.003f;
    float p = pos[i];
    if (p > 49.5f && p < 50.5f) { z[i][0][0] = z[i][0][1] = z[i][1][0] = z[i][1][1] = 0.0f; if (st.djf[i] == 50) { pos[i] = 50.0f; rest[i] = 1; } return; }
    int high = p > 50.0f;
    const float mix = fm_clampf(((high ? p - 50.0f : 50.0f - p) - 0.5f) * 0.25f, 0.0f, 1.0f);      /* it comes in as it leaves the middle: no step */
    float f = high ? 40.0f * fm_exp2f((p - 50.0f) * 0.133f) : 150.0f * fm_exp2f(p * 0.12f);
    float w = 6.2831853f * f / SR, k = w / (1.0f + w);
    float *x[2] = {l, r};
    for (int c = 0; c < 2; c++) {
        float v = *x[c];
        for (int n = 0; n < 2; n++) {
            z[i][c][n] = flush(z[i][c][n] + (v - z[i][c][n]) * k);
            v = high ? v - z[i][c][n] : z[i][c][n];
        }
        *x[c] += (v - *x[c]) * mix;
    }
}

static float free16;                         /* the effects' clock while stopped */

/* one stereo frame at 22050 Hz */

#include "drums.h"
#include "live.h"
#include "layers.h"

static void engine_frame(float *outl, float *outr)
{
    if (st.restart) { st.restart = 0; brk_fresh = 1; bs_skip = -1; song = ck_from; song_from = (uint32_t)(song >> 36); ck_from = 0; loop_org = 0; cur_chord = -1; pad_skip = PAD_NONE; loop_at = loop_skip = -1; fill_on = fill_req = 0; }
    if (st.playing) { rec_frame(); loop_frame(); }
    static uint32_t slow;                    /* what only moves with a knob is worked out every four samples, each at its turn */
    slow++;
    if (!(slow & 3u)) {
        const float to[NSM] = {(float)st.brk_vol, (float)st.pad_vol, (float)bass_vol, (float)shot_vol, (float)dr_vol, (float)main_vol};
        for (int i = 0; i < NSM; i++) sm_v[i] = flush(sm_v[i] + (to[i] - sm_v[i]) * 0.0316f);
    }
    brk_decode(8u);
    static float spb = 2050.0f, spb_of;      /* samples per sixteenth */
    { const float bpm = st.bpm; if (bpm != spb_of) { spb_of = bpm; spb = SR * 15.0f / bpm; } }

    int32_t want = st.audition, tag = want;        /* the chord that should sound */
    struct { int32_t key; uint8_t pad; } lay[NLAY + 1];     /* and each with its own pad: a chord by hand with the one chosen now, the loop's with theirs */
    int nl = 0;
    if (want >= 0) { lay[nl].key = want; lay[nl++].pad = CUR_INST; }
    if (st.playing) {
        const __typeof__(loop[0]) *row = &loop[loop_pos()];
        for (int k = 0; k < NLAY; k++)
            if (row->chord[k] >= 0 && !(want >= 0 && row->pad[k] == CUR_INST) && nl <= NLAY) { lay[nl].key = row->chord[k]; lay[nl++].pad = row->pad[k]; }
        if (want < 0 && nl) tag = want = lay[0].key;
    }
    uint32_t dice = 0;
    int edge = 0;                                  /* a chord of the take starts on this very sixteenth */
    {
        static uint32_t pseen = ~0u;
        static int32_t pk = -1, pabs, pi;
        const uint32_t at = (uint32_t)(song >> 32);
        if (!st.playing) { pseen = ~0u; pk = -1; }
        else if ((at != pseen || ptk_new) && !tk_busy) {
            const ptk_t *t = &ptk;
            const int32_t n = t->bars * 16;
            int32_t bd = 256;
            const int fresh = at != pseen;
            ptk_new = 0; pseen = at; pk = -1;
            for (int i = 0; i < PT_EV; i++) {      /* the last one that started and still holds */
                const int32_t d = t->e[i].len ? ((int32_t)(at % (uint32_t)n) - t->e[i].at + n) % n : 256;
                if (d < t->e[i].len && d < bd) { bd = d; pk = t->e[i].key; pi = i; }
            }
            if (pk >= 0) {
                int32_t dg = (pk & 255) + VS(V_PAD).tr;
                while (dg < 0) dg += 7;
                while (dg > 20) dg -= 7;
                pk = (pk & ~255) | dg; pabs = (int32_t)at - bd;
                edge = fresh && !bd;
                if (edge && mt_rnd() % 100u < shape[SH_MUT]) mt_salt[ver[V_PAD]][pi] = (uint8_t)(mt_rnd() >> 9);
            }
        }
        if (want < 0 && st.seq_on && pk >= 0 && pabs != pad_skip) tag = want = pk; else if (want < 0) tag = -1;
        if (st.audition >= 0 || want < 0) edge = 0;
        if (pad_again) { pad_again = 0; if (st.audition >= 0 && tag == cur_chord) edge = 1; }      /* the same chord, struck again */
        dice = want < 0 || pk < 0 || st.audition >= 0 ? mt_rnd() : ((uint32_t)ptk.x[1] | (uint32_t)ptk.x[2] << 8) * 40503u + (uint32_t)ptk.e[pi].at * 7919u + (uint32_t)mt_salt[ver[V_PAD]][pi] * 104729u;      /* by hand: thrown every time */
    }
    if (want >= 0 && !nl) { lay[nl].key = want; lay[nl++].pad = CUR_INST; }       /* the sequence's, with the pad chosen now */
    uint32_t sig = (uint32_t)tag;                  /* what sounds: the chords and their pads */
    for (int k = 0; k < nl; k++) sig = sig * 2654435761u + (uint32_t)lay[k].key * 257u + lay[k].pad + 1u;
    if (tag != cur_chord || sig != cur_sig || edge) {
        const int keep = !edge && nl == 1 && st.audition >= 0;
        cur_chord = tag; cur_sig = sig;
        if (!keep) chord_on(-1, 0, 0, 0, 0);     /* the old ones let go */
        uint16_t pm = 0;
        for (int k = 0; k < nl && k < NLAY; k++) {
            if (lay[k].pad >= NPRE) lay[k].pad = 0;
            chord_on(lay[k].key, lay[k].pad, k, keep, dice + (uint32_t)k * 77u);
            int8_t iv[6];
            const int cn = ch_notes(lay[k].key, iv);
            for (int j = 0; j < cn; j++) pm |= (uint16_t)(1u << (((scale_note(lay[k].key & 255) + ch_acc(lay[k].key) + iv[j]) % 12 + 12) % 12));
        }
        pad_pcs = pm;
    }
    float b = 0.0f, dk, drl, drr;
    mod_tick(spb);
    drums_frame(spb, &dk, &drl, &drr);
    if (st.playing || st.slice >= 0 || brk_busy) b = break_frame(spb);
    float bass = bass_frame(spb);
    if ((slow & 3u) == 1u) live_gains();
    b *= sm_v[SM_BRK] * 0.009f * lv_g[LM_BREAK] * brk_env(dk);
    bass *= lv_g[LM_BASS];
    dk *= lv_g[LM_DRUM]; drl *= lv_g[LM_DRUM]; drr *= lv_g[LM_DRUM];

    const preset_t *p = &PRE[st.pad];
    /* ENV and LFO: the knobs' factors, worked out now and then */
    static float tone_mul = 1.0f, tone_air, vib, trem, hz, period, sweep, pump = 1.0f;
    static uint32_t tick;
    if (!(tick++ & 63u)) {
        float a = (float)shape[SH_ATT] - 50.0f, r = (float)shape[SH_REL] - 50.0f, t = (float)shape[SH_TONE] - 50.0f;
        att_mul = fm_exp2f(a < 0.0f ? -a * 0.12f : -a * 0.08f);       /* left: at once; right: very slowly */
        rel_mul = fm_exp2f(r < 0.0f ? -r * 0.1f : -r * 0.06f);        /* left: cut; right: a long tail */
        tone_mul = fm_exp2f(t * 0.04f);                                /* two octaves of filter either way */
        tone_air = t > 0.0f ? t * 0.012f : 0.0f;
        float w = (float)shape[SH_WOB] / 50.0f, m = (float)shape[SH_TREM] / 50.0f;
        vib = w <= 1.0f ? p->vib * w : p->vib + (0.016f - p->vib) * (w - 1.0f);
        trem = m <= 1.0f ? p->trem * m : p->trem + (0.45f - p->trem) * (m - 1.0f);
        int rt = shape[SH_RATE];                                       /* 50: the preset's own speed; else in time */
        static const uint8_t SIXT[8] = {64, 32, 16, 8, 4, 3, 2, 1};
        period = rt == 50 ? 0.0f : (float)SIXT[rt < 50 ? rt * 4 / 50 : 4 + (rt - 51) * 4 / 50];
        hz = p->hz > 0.0f ? p->hz : 1.0f;
        sweep = (float)shape[SH_SWEEP] * 0.009f;
        pump = (float)shape[SH_PUMP] / 50.0f;
    }
    if (period > 0.0f && st.playing)         /* locked to the bar */
        lfo_pos = FRAC((float)((uint32_t)(song >> 32) % 64u) / period
                       + (float)(uint32_t)(song >> 8 & 0xFFFFFFu) / 16777216.0f / period);
    else
        lfo_pos = FRAC(lfo_pos + (period > 0.0f ? 1.0f / (period * spb) : hz / SR));
    float lfo = fm_sin_turns(lfo_pos);
    vib_mul = 1.0f + vib * lfo;
    float pl = 0.0f, pr = 0.0f;
    {
        static uint32_t vt;
        if (!(vt++ & (MT_CTL - 1u)) || v_new) { if (v_new) vt = 1; v_new = 0; v_list(spb); }
        float two[2];
        PLAT_FAR(v_sum)(two);
        pl = two[0]; pr = two[1];
    }
    for (int c = 0; c < 2; c++) vres[c] = flush(vres[c] * 0.98f);
    pl += vres[0]; pr += vres[1];
    {                                        /* the saturation: at one level whatever is played, and DIRT how far into it */
        static hot_t hot = {.g = 1.0f, .k = 1.0f, .mk = 1.0f};
        hot_run(&hot, &pl, &pr, DT_SYNTH, 0.7f);
        pl *= 0.8f; pr *= 0.8f;
    }
    static float fl, fr, dl, dr;             /* dl, dr: above 50, COLOR also lifts the treble */
    float k = fm_clampf((0.08f + 0.0092f * (float)st.color) * p->tone * tone_mul, 0.02f, 1.0f);
    if (sweep > 0.0f) {                      /* SWEEP: closes and opens again over four bars */
        static float at;
        at = st.playing ? (float)((uint32_t)(song >> 32) % 64u) / 64.0f : FRAC(at + 1.0f / (64.0f * spb));
        k *= 1.0f - sweep * (0.5f - 0.5f * fm_sin_turns(FRAC(at + 0.25f)));
        if (k < 0.012f) k = 0.012f;
    }
    fl += (pl - fl) * k;
    fr += (pr - fr) * k;
    if (!(fl > -99.0f && fl < 99.0f && fr > -99.0f && fr < 99.0f)) {      /* what is not a number would stay for ever: the pads begin again */
        pad_heal++; fl = fr = dl = dr = vres[0] = vres[1] = 0.0f;
        mt_quiet(); cur_chord = -2;
    }
    float air = (st.color > 50 ? (float)(st.color - 50) * 0.012f : 0.0f) + tone_air;
    dl += (fl - dl) * 0.35f;
    dr += (fr - dr) * 0.35f;
    float tl = fl + (fl - dl) * air, tr = fr + (fr - dr) * air;
    float ab = fm_fabsf(b) + fm_fabsf(dk);           /* the break and the kick duck the pads and the bass */
    if (!(duck_env >= 0.0f && duck_env < 99.0f)) { duck_env = 0.0f; pad_heal++; }
    duck_env += (ab - duck_env) * (ab > duck_env ? 0.01f : 0.0008f);
    float duck = 1.0f - fm_clampf(fm_clampf(duck_env, 0.0f, 0.45f) * pump, 0.0f, 0.9f);
    float g = sm_v[SM_PAD] * 0.0011f * 1.585f * duck;       /* +4 dB: the pads sit low, under the break */
    pl = tl * g * (1.0f - trem * (0.5f + 0.5f * lfo));       /* both sides breathe together */
    pr = tr * g * (1.0f - trem * (0.5f + 0.5f * lfo));
    pl *= lv_g[LM_PAD]; pr *= lv_g[LM_PAD];
    { const float a = fm_fabsf(pl) + fm_fabsf(pr); pad_lvl = flush(pad_lvl + (a - pad_lvl) * (a > pad_lvl ? 0.004f : 0.0004f)); }
    float sl = shots_frame() * 0.008f * sm_v[SM_SHOT] * lv_g[LM_FX], sr = sl;    /* their own channel on FX and EDIT, never ducked */
    float ql = bass, qr = bass;

    float t16;
    if (st.playing)
        t16 = (float)((uint32_t)(song >> 32) & 15u) + (float)(uint32_t)(song >> 8 & 0xFFFFFFu) / 16777216.0f;
    else {
        free16 += 1.0f / spb;
        if (free16 >= 16.0f) free16 -= 16.0f;
        t16 = free16;
    }
    fx_ramp();
    fx_time(t16);
    float bl = b, br = b, gl = dk + drl, gr = dk + drr;
    mod_run(MB_BREAK, &bl, &br); mod_run(MB_BASS, &ql, &qr); mod_run(MB_DRUM, &gl, &gr);
    float lyr[5] = {0.0f};                   /* LAYERS: a track like the others, before the reverb and the kick's gap */
    {
        static uint32_t n;
        if (!(n++ & (LY_CTL - 1u))) ly_look(spb);
        if (ly.on) PLAT_FAR(ly_sum)(lyr);
    }
    float *ch[NT][2] = {{&bl, &br}, {&pl, &pr}, {&ql, &qr}, {&sl, &sr}, {&gl, &gr}, {&lyr[0], &lyr[1]}};
    for (int i = 0; i < NT; i++) {
        fx_process(i, ch[i][0], ch[i][1], spb);
        const int look = !((slow + (uint32_t)i) & 15u);
        if (look || !eq_rest[i]) eq_process(i, ch[i][0], ch[i][1]);
        if (look || !dj_rest[i]) dj_process(i, ch[i][0], ch[i][1]);
    }

    live_meter(LM_BREAK, bl); live_meter(LM_PAD, pl); live_meter(LM_BASS, ql); live_meter(LM_DRUM, gl); live_meter(LM_FX, sl); live_meter(LM_LAY, lyr[0] * 2.0f);
    if (ly.wet > 0.0f) {                     /* effects on them: the reverb and the echo get what comes out, not what went in */
        const float dry = 1.0f - ly.wet, a = ly.wet * ly.arv, m = ly.wet * ly.aec * 0.5f;
        lyr[2] = lyr[2] * dry + lyr[0] * a; lyr[3] = lyr[3] * dry + lyr[1] * a; lyr[4] = lyr[4] * dry + (lyr[0] + lyr[1]) * m;
    }

    static float dhz[2];                     /* what the drums send to the echo and the reverb: without the kick's lows */
    dhz[0] = flush(dhz[0] + (gl - dhz[0]) * 0.06f); dhz[1] = flush(dhz[1] + (gr - dhz[1]) * 0.06f);
    float dhl = gl - dhz[0], dhr = gr - dhz[1];
    float *sd[NT][2] = {{&bl, &br}, {&pl, &pr}, {&ql, &qr}, {&sl, &sr}, {&dhl, &dhr}, {&lyr[0], &lyr[1]}};


    /* delay: dotted eighth */
    static float dlf;                        /* it glides to a new tempo, between two samples: a clock that breathes makes no ticks */
    const float dto = fm_clampf(spb * 3.0f, 16.0f, 8189.0f), dd = (dto - dlf) * 0.0004f;
    dlf = dlf < 16.0f ? dto : dlf + fm_clampf(dd, -0.25f, 0.25f);
    const uint32_t dly = (uint32_t)dlf;
    const float e0 = FROM16(echo[(ei - dly) & 8191u]), e = e0 + (FROM16(echo[(ei - dly - 1u) & 8191u]) - e0) * (dlf - (float)dly);
    float in = 0.0f;
    for (int i = 0; i < NT; i++) in += 0.5f * (*sd[i][0] + *sd[i][1]) * fx_dl[i];
    if (lv_echo) in += (float)lv_echo * 0.0035f * (bl + br + pl + pr + dhl + dhr) * lv_cg;      /* the whole but the lows */
    in += lyr[4];
    echo[ei & 8191u] = TO16(in + e * 0.5f);
    ei++;

    /* reverb; FREEZE holds the tail and lets nothing new in from the frozen part */
    float frz = 0.0f, rk = 0.0f;
    for (int i = 0; i < NT; i++) {
        if (fxg[i][FX_FREEZE] > frz) frz = fxg[i][FX_FREEZE];
        if (fxg[i][FX_REVERB] > rk) rk = fxg[i][FX_REVERB];
    }
    float fb = 0.70f + 0.0026f * (float)st.space, wet = 0.012f * (float)st.space, damp = 0.75f;
    if (wet < 0.5f * rk) wet = 0.5f * rk;
    if (wet < 0.6f * frz) wet = 0.6f * frz;
    fb += (0.999f - fb) * frz;
    damp += (1.0f - damp) * frz;
    static uint32_t caught[NT];              /* FREEZE first takes in two sixteenths, loud, then closes */
    static float send[NT];
    if (!(slow & 7u)) for (int i = 0; i < NT; i++) {
        send[i] = i == T_BREAK ? 0.08f * fx_rv[i] + 0.3f * fxg[i][FX_REVERB] : fx_rv[i];
        if (!(fx_mask[i] & 1u << FX_FREEZE)) caught[i] = 0;
        else if (caught[i] < (uint32_t)(2.0f * spb)) { caught[i] += 8u; if (send[i] < 0.4f) send[i] = 0.4f; }
        else send[i] *= 1.0f - fxg[i][FX_FREEZE];
    }
    float rl = 0.0f, rr = 0.0f;
    for (int i = 0; i < NT; i++) rl += *sd[i][0] * send[i], rr += *sd[i][1] * send[i];
    { const float open = 1.0f - fxg[T_LAY][FX_FREEZE]; rl += lyr[2] * open; rr += lyr[3] * open; }
    float wet2[2];
    PLAT_FAR(reverb)(rl, rr, fb, damp, wet2);
    float wl = wet2[0], wr = wet2[1];
    float cg = 0.0f, cl = 0.0f, cr = 0.0f;
    for (int i = 0; i < NT && (FX_KEEP >> FX_CYMBAL & 1u); i++) if (fxg[i][FX_CYMBAL] > cg) cg = fxg[i][FX_CYMBAL];
    if (FX_KEEP >> FX_CYMBAL & 1u) cymbal_frame(spb, cg, &cl, &cr);
    else (void)cg;
    const float side = glue_side(dk, bl, spb);
    float l = bl * glue_bk + (pl + ql + sl + cl + lyr[0]) * side + gl, r = br * glue_bk + (pr + qr + sr + cr + lyr[1]) * side + gr;
    const float up = live_build(&l, &r);                     /* the tails go on when it cuts */
    static lim_t lw = {.g = 1.0f}, lm = {.g = 1.0f};
    wl = e * 0.7f + wl * wet; wr = e * 0.7f + wr * wet;
    lim_run(&lw, &wl, &wr, WET_TOP);                         /* REVERB, DELAY and FREEZE on many tracks at once: a tail, not a wall */
    l += wl * side + up; r += wr * side + up;
    static lfilt_t mf = {.pos = 50.0f};
    lf_run(&mf, (float)lv_filt, &l, &r);
    static float dc[2];                      /* what does not move (a short slice held, a drive) is not sound: out, under 5 Hz */
    dc[0] = flush(dc[0] + (l - dc[0]) * 0.0014f); dc[1] = flush(dc[1] + (r - dc[1]) * 0.0014f);
    l -= dc[0]; r -= dc[1];
    { float mg = sm_v[SM_MAIN] * (1.0f / 70.0f) * glue_run(l, r); l *= mg; r *= mg; }
    lim_run(&lm, &l, &r, MIX_TOP);                           /* effects on everything add up: no louder than a full song without them */
#ifdef PLAT_HOST
    if (fm_fabsf(wl) > lim_most[0]) lim_most[0] = fm_fabsf(wl);
    if (fm_fabsf(l) > lim_most[1]) lim_most[1] = fm_fabsf(l);
#endif
    const float bend = 0.25f * (1.0f - fx_dull);             /* the last warmth, and none on lows alone */
    *outl = l / (1.0f + bend * fm_fabsf(l));
    *outr = r / (1.0f + bend * fm_fabsf(r));
    if (st.playing) {
        uint32_t before = (uint32_t)(song >> 36);
        song += (uint32_t)(4294967296.0f * ck_nudge / spb);
        if ((uint32_t)(song >> 36) != before) {      /* the bar line */
            live_bar();
            if (fill_on) {
                fill_on = 0;
                if (st.scn_next != st.scn) {          /* the new break, at the tempo we were going */
                    float keep = st.bpm;
                    uint32_t old = st.scn;
                    uint16_t own = scene[old].bpm;
                    scene_enter(st.scn_next, 0);
                    scene[old].bpm = own;
                    st.bpm = keep;
                    brk_off = 0;                      /* the song's position is everybody's: it goes on */
                }
            } else if (fill_req || (st.scn_next != st.scn && !(brk_two(st.scn_next) && !((uint32_t)(song >> 36) & 1u)))) {      /* a break of two bars comes in on its first */
                fill_kind = fill_req ? (uint8_t)(fill_req - 1u) : fill_next++;
                fill_req = 0;
                fill_on = 1;
            }
        }
    }
}
