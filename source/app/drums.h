/* SPDX-License-Identifier: MPL-2.0 */
/* The drums (ROXDRUM's, with kits of their own): eight tracks, each of one kit or the other, on a step sequencer of two bars. Runs at 22050 Hz.
 * The kick and the tom are synthesised (a sine that falls), driven; the snare, clap, hats, percussion
 * and cymbals are short ADPCM recordings (samples/drums), so a voice costs little and always the same. */

enum { DR_BD, DR_SD, DR_CP, DR_CH, DR_OH, DR_TM, DR_PC, DR_CY, NDR };
enum { KIT_RUST, KIT_IRON };
static const char *const KITN[2] = {"RUST", "IRON"};
enum { DR_XROLL = NDR, DR_XCRASH, NDV };             /* two more voices, the build-ups' */
#define DR_STEPS 32
#define NDPAT 8
static const char *const DRN[NDR] = {"KICK", "SNARE", "CLAP", "CL HAT", "OP HAT", "TOM", "PERC", "CYMB"};

typedef struct { uint32_t on, acc, r0, r1; uint8_t len, pad[3]; } dtrk_t;     /* a bit a sixteenth; r0, r1: how many more hits in it (0..3, a roll); its own length */
typedef struct { uint8_t kit, lvl, tune, dec; } dset4_t;     /* as it is saved */
typedef struct { uint8_t kit, lvl, tune, dec, flt; } dset_t;  /* 0..100; tune and decay: 50 as the machine has it; filter: 50 off, below it a low-pass, above a high-pass */
static dtrk_t dpat[NDPAT][NDR];
static volatile dset_t dset[NDR];
static volatile uint8_t dr_pat, dr_next, dr_mute;        /* the pattern, the one waiting for the next bar, a bit a muted track */
static volatile uint8_t dr_vol = 75, dr_swing;
static volatile uint8_t dr_hit[NDR];                     /* played by hand: 1, 2 with accent */
static volatile int32_t dr_skip[NDR] = {-1, -1, -1, -1, -1, -1, -1, -1};      /* a sixteenth whose hit has just been played by hand, early: not again */
static volatile uint8_t dr_fill;                         /* held: the pattern's last beat round and round, with a snare roll */
static volatile uint8_t dr_seen[NDR];                    /* counts hits, for the lights */

/* two bars, or one that goes round twice: x a hit, X an accent. In the order of the tracks */
static const char *const DRPAT[NDPAT][NDR] = {
    {0},                                                 /* 1 to 4: a song's (songs.h); these are the base's */
    {   "X...x...X...x...", "", "....X.......X...", "x.xxx.xxx.xxx.xx", "..X...X...X...X.", "", "...x......x..x..", ""},       /* 2 TECHNO */
    {   "X...X...X...X.x.X...X...X...X.xx", "............x..x", "....X.......X...", "xxxxxxxxxxxxxxxx", "..X...X...X...X.",
        "...x..x....x..x.", "x..x..x...x..x..", "x...x...x...x..."},                                                          /* 3 HARD */
    {   "X...x...X...x...", "", "....x..........x............x...", "..x...x...x...xx", "", ".......x......x.", "...x..x....x....", ""},  /* 4 DUB */
    {   "X.....X...X.....X.....X.X....X..", "....X.......X...", "............X...", "x.x.xxx.x.x.x.xx", "......x.......x.", "", "...x......x.....", "X..............."},   /* 5 BROKEN */
    {   "X.........X.....X..x......X.....", "....X.......X...", "", "x.xxx.x.x.xxx.x.", "......x.........", "", ".......x........", ""},              /* 6 TWO-STEP */
    {   "X..x..X...X..x..X..x..X.....x.x.", "....X.......X...", "............x...", "xxxxxxxxxxxxxxxx", "..............x.", "", "x.x..x.x..x.x...", ""}, /* 7 ELECTRO */
    {   "X.........x.....X...............", "........X.......", "", "..x...x...x...x.", "", "..............x...............x.", ".....x..........", "x..............."},  /* 8 HALF */
};
static const char *const DPN[NDPAT] = {"1 MAIN", "2 DRIVE", "3 PEAK", "4 BREAK", "5 BROKEN", "6 2-STEP", "7 ELECTRO", "8 HALF"};

static int dr_roll(const dtrk_t *t, int k) { return (int)((t->r0 >> k & 1u) | (t->r1 >> k & 1u) << 1); }
static void dr_roll_set(dtrk_t *t, int k, int r)
{
    const uint32_t b = 1u << k;
    t->r0 = r & 1 ? t->r0 | b : t->r0 & ~b; t->r1 = r & 2 ? t->r1 | b : t->r1 & ~b;
}
static void dr_clear(dtrk_t *t, uint32_t bits) { t->on &= ~bits; t->acc &= ~bits; t->r0 &= ~bits; t->r1 &= ~bits; }

/* a new pattern in the manner of the slot's own: straight (the kick on the beats) or broken, with quiet hits between and accents */
static uint32_t dr_rs = 0x2545F491u;
static uint32_t dr_rnd(uint32_t n) { dr_rs ^= dr_rs << 13; dr_rs ^= dr_rs >> 17; dr_rs ^= dr_rs << 5; return (dr_rs >> 8) % n; }
static void dr_regen(dtrk_t *p, int broken)
{
    static const uint32_t KB[4] = {0x0C05u, 0x0405u, 0x0441u, 0x0209u};                      /* broken kicks, a bar */
    dtrk_t q[NDR];
    for (int t = 0; t < NDR; t++) q[t] = (dtrk_t){.len = p[t].len};
    const uint32_t k = KB[dr_rnd(4)], k2 = KB[dr_rnd(4)];
    q[DR_BD].on = broken ? k | k2 << 16 : 0x11111111u; q[DR_BD].acc = broken ? 1u | 1u << 16 : 0x01010101u;
    if (!broken && dr_rnd(2)) q[DR_BD].on |= 1u << (dr_rnd(2) ? 30 : 27);
    if (broken) { q[DR_SD].on = q[DR_SD].acc = 0x10101010u; for (int i = 0; i < 5; i++) q[DR_SD].on |= 1u << (7 + 2 * dr_rnd(13)); }     /* the ghosts */
    else { q[DR_CP].on = q[DR_CP].acc = 0x10101010u; if (dr_rnd(2)) q[DR_SD].on = 1u << (13 + dr_rnd(3)) | 1u << (29 + dr_rnd(3)); }
    const uint32_t hat = dr_rnd(3);
    q[DR_CH].on = hat == 0 ? 0xFFFFFFFFu : hat == 1 ? 0xBBBBBBBBu : 0x55555555u;
    q[DR_CH].acc = broken ? 0x11111111u : 0x44444444u;
    q[DR_OH].on = broken ? 1u << (6 + 8 * dr_rnd(2)) | 1u << 30 : 0x44444444u;
    q[DR_CH].on &= ~q[DR_OH].on;
    if (dr_rnd(2)) dr_roll_set(&q[DR_CH], 15 + 16 * (int)dr_rnd(2), 1 + (int)dr_rnd(2));
    q[DR_CH].on |= q[DR_CH].r0 | q[DR_CH].r1;
    for (uint32_t i = 0, n = 2 + dr_rnd(4); i < n; i++) { uint32_t b = 1u << (1 + dr_rnd(15)); q[DR_PC].on |= b | b << 16; }
    if (dr_rnd(2)) { uint32_t b = 1u << (10 + dr_rnd(6)); q[DR_TM].on = b << 16 | (dr_rnd(2) ? b << 13 : 0u); }
    if (broken && dr_rnd(2)) q[DR_CY].on = 1u;
    for (int t = 0; t < NDR; t++) { q[t].acc &= q[t].on; p[t] = q[t]; }
}

static SMALL void dr_parse(dtrk_t *o, const char *s)      /* a character a sixteenth, going round: X accented, x, . none */
{
    dtrk_t r = {.len = DR_STEPS};
    uint32_t n = 0;
    while (s && s[n]) n++;
    for (uint32_t i = 0; n && i < DR_STEPS; i++) {
        if (s[i % n] != '.') r.on |= 1u << i;
        if (s[i % n] == 'X') r.acc |= 1u << i;
    }
    *o = r;
}
static SMALL void drums_init(void)
{
    static const uint8_t KIT[NDR] = {KIT_IRON, KIT_IRON, KIT_IRON, KIT_IRON, KIT_IRON, KIT_RUST, KIT_RUST, KIT_IRON};
    static const uint8_t LVL[NDR] = {80, 72, 68, 68, 64, 70, 56, 56};
    for (int p = 0; p < NDPAT; p++)
        for (int t = 0; t < NDR; t++) {
            dr_parse(&dpat[p][t], DRPAT[p][t]);
        }
    for (int t = 0; t < NDR; t++) { dset[t].kit = KIT[t]; dset[t].lvl = LVL[t]; dset[t].tune = dset[t].dec = dset[t].flt = 50; }
    dr_pat = dr_next = dr_mute = 0;
    dr_vol = 75; dr_swing = 0;
}

/* ---- voices ---- */
typedef struct {
    uint8_t on, smp;                         /* smp: a recording, else the sine */
    float g, inc;                            /* level with the accent; the rate, or the sine's step */
    float a, ka, ph, up, ku;                 /* the envelope, and its rise */
    float b, kb, sweep, c, drive;            /* the sine: its fall, its click, its saturation */
    const uint8_t *d; uint32_t n;            /* the recording */
    adpcm_t ad; float s0, s1;
    float fk, z0, z1; int8_t fm;             /* the sound's filter: its coefficient, two poles, -1 low 1 high */
    float o, res;                            /* what it sounded last; what is left of the hit before, going in two milliseconds */
} dvoice_t;
static dvoice_t dv[NDV];
static float dr_extra;                       /* what the two extra voices sound */
static uint32_t dr_nz = 88172645u;           /* the build-ups' noise */

static float dr_k(float tau) { return fm_expf(-1.0f / (tau * SR)); }                 /* a decay to 1/e in tau seconds */

/* the recordings, RUST then IRON: level, and the decay in seconds with the knob in the middle (0: as recorded, the knob shortens it) */
static const struct { const uint8_t *d; uint32_t n; float g, tau; } DSM[2][NDR] = {
    {{0}, {dsm_rust_snare, DSN_rust_snare, 0.90f, 0.0f}, {dsm_rust_clap, DSN_rust_clap, 0.95f, 0.0f}, {dsm_rust_hat, DSN_rust_hat, 0.80f, 0.022f},
     {dsm_rust_hat, DSN_rust_hat, 0.85f, 0.20f}, {0}, {dsm_rust_clank, DSN_rust_clank, 0.85f, 0.0f}, {dsm_rust_cymbal, DSN_rust_cymbal, 0.80f, 0.35f}},
    {{0}, {dsm_iron_snare, DSN_iron_snare, 0.90f, 0.0f}, {dsm_iron_clap, DSN_iron_clap, 0.90f, 0.0f}, {dsm_iron_closed, DSN_iron_closed, 0.80f, 0.0f},
     {dsm_iron_open, DSN_iron_open, 0.95f, 0.25f}, {0}, {dsm_iron_rim, DSN_iron_rim, 1.10f, 0.0f}, {dsm_iron_ride, DSN_iron_ride, 0.85f, 0.40f}},
};

static void dr_trigger(int slot, int t, int accent)     /* the voice to use, and the track whose sound it has */
{
    dvoice_t *v = &dv[slot];
    const int kit = dset[t].kit & 1;
    const float tu = fm_exp2f(((float)dset[t].tune + (float)edr[ED_TUNE] - 100.0f) / 50.0f + (slot == t ? (float)VS(V_DRUM).tr / 12.0f : 0.0f)), de = fm_exp2f(((float)dset[t].dec + (float)edr[ED_DEC] - 100.0f) / 25.0f);   /* an octave, two octaves of time either way */
    const float l = (float)dset[t].lvl * 0.01f;
    const float was = v->on ? v->o : 0.0f;
    *v = (dvoice_t){0}; v->res = was;
    v->g = l * l * 1.5f * (accent ? 1.0f : 0.62f);
    v->a = v->b = 1.0f;
    if (t == DR_BD || t == DR_TM) {
        static const struct { float hz, sweep, kb, tau, drive, click; } P[2][2] = {
            {{43.0f, 2.40f, 0.0110f, 0.300f, 2.60f, 0.10f}, {48.0f, 3.10f, 0.0140f, 0.190f, 1.50f, 0.22f}},       /* the kicks: RUST long and driven, IRON hard */
            {{66.0f, 0.55f, 0.0500f, 0.170f, 1.80f, 0.05f}, {78.0f, 0.40f, 0.0400f, 0.120f, 0.90f, 0.10f}}};     /* the toms */
        const int k = t == DR_TM;
        v->inc = P[k][kit].hz * tu / SR; v->sweep = P[k][kit].sweep; v->kb = dr_k(P[k][kit].kb);
        v->ka = dr_k(P[k][kit].tau * de); v->drive = P[k][kit].drive; v->c = P[k][kit].click;
        if (k) v->g *= 0.85f;
        v->sweep *= (float)edr[ED_PUNCH] * 0.02f; v->c *= (float)edr[ED_PUNCH] * 0.02f;
    } else {
        v->smp = 1; v->d = DSM[kit][t].d; v->n = DSM[kit][t].n; v->inc = tu; v->ph = 1.0f;
        v->g *= DSM[kit][t].g;
        const float len = (float)v->n / SR;
        v->ka = DSM[kit][t].tau > 0.0f ? dr_k(DSM[kit][t].tau * de) : dset[t].dec + edr[ED_DEC] < 100 ? dr_k(len * 0.7f * de) : 1.0f;
        if (slot == DR_CH && dv[DR_OH].on) dv[DR_OH].ka = dr_k(0.004f);         /* the closed one chokes the open one */
    }
    if (t == DR_SD || t == DR_CP) v->g *= 0.7f + 0.006f * (float)edr[ED_PUNCH];
    v->up = edr[ED_ATT] ? 0.0f : 1.0f;       /* ATTACK: 1 to 200 ms */
    v->ku = edr[ED_ATT] ? 1.0f - fm_expf(-1.0f / (SR * 0.001f * fm_exp2f((float)edr[ED_ATT] * 0.076f))) : 0.0f;
    const int f = dset[t].flt;
    if (f != 50 && slot == t) { const float w = 6.2831853f * (f > 50 ? 60.0f * fm_exp2f((float)(f - 50) * 0.13f) : 90.0f * fm_exp2f((float)f * 0.12f)) / SR; v->fm = f > 50 ? 1 : -1; v->fk = w / (1.0f + w); }
    v->on = 1;
    if (slot == t) dr_seen[t]++;
}

static float dr_voice(int slot)
{
    dvoice_t *v = &dv[slot];
    float x;
    if (v->smp) {
        v->ph += v->inc * mod_wob[MB_DRUM];
        while (v->ph >= 1.0f) {
            v->ph -= 1.0f;
            v->s0 = v->s1;
            if (v->ad.pos >= v->n) { v->on = 0; return 0.0f; }
            v->s1 = (float)ad_next(&v->ad, v->d) * (1.0f / 32768.0f);
        }
        x = (v->s0 + (v->s1 - v->s0) * v->ph) * v->a;
    } else {
        v->ph = FRAC(v->ph + v->inc * mod_wob[MB_DRUM] * (1.0f + v->sweep * v->b));
        x = fm_sin_turns(v->ph);
        if (v->drive > 0.0f) x = x * (1.0f + v->drive) / (1.0f + v->drive * fm_fabsf(x));
        x = x * v->a + v->c;
        v->b *= v->kb; v->c *= 0.982f;
    }
    v->a *= v->ka;
    if (v->a < 0.0008f) v->on = 0;
    if (v->ku > 0.0f) { v->up += (1.0f - v->up) * v->ku; x *= v->up; }
    if (v->fm) {
        v->z0 = flush(v->z0 + (x - v->z0) * v->fk); x = v->fm > 0 ? x - v->z0 : v->z0;
        v->z1 = flush(v->z1 + (x - v->z1) * v->fk); x = v->fm > 0 ? x - v->z1 : v->z1;
    }
    v->res = flush(v->res * 0.975f);
    return v->o = x * v->g + v->res;
}

/* one frame: the kick on its own (it ducks the pads and the bass, and stays out of the reverb), and the rest in stereo */
static void drums_frame(float spb, float *kick, float *l, float *r)
{
    static int32_t seen = -1;
    static struct { uint8_t left, acc; int32_t gap, in; } roll[NDR];
    static uint8_t rolls;                    /* one of them has rolled */
    *kick = *l = *r = dr_extra = 0.0f;
    if (!st.playing) { seen = -1; for (int t = 0; t < NDR; t++) roll[t].left = 0; if (dr_pat != dr_next) dr_pat = dr_next; }
    else {
        int32_t at = (int32_t)(uint32_t)(song >> 32);
        if (at != seen && (!(at & 1) || (uint32_t)song >> 16 >= (uint32_t)dr_swing * 218u)) {    /* swing: the odd sixteenths late, up to a third */
            seen = at;
            if (!(at & 15) && dr_pat != dr_next) dr_pat = dr_next;
            const dtrk_t *p = dpat[dr_pat];
            const uint32_t rt = PQ_RATE[VS(V_DRUM).rate], idx = (uint32_t)at / rt;
            if ((uint32_t)at % rt == 0u || dr_fill)
            for (int t = 0; t < NDR; t++) {
                const int k = dr_fill ? 28 + (at & 3) : (int)(idx % (p[t].len ? p[t].len : DR_STEPS));
                const int acc = p[t].acc >> k & 1u;
                roll[t].left = 0;
                if (dr_mute >> t & 1u) continue;
                if (dr_skip[t] == at) { dr_skip[t] = -1; continue; }
                if (t == DR_SD && dr_fill) dr_trigger(t, t, (at & 3) == 3);
                else if (p[t].on >> k & 1u) {
                    const int r = dr_roll(&p[t], k);
                    dr_trigger(t, t, acc);
                    if (r) { rolls = 1; roll[t].left = (uint8_t)r; roll[t].acc = (uint8_t)acc; roll[t].gap = roll[t].in = (int32_t)(spb * (float)rt / (float)(r + 1)); }
                }
            }
        }
    }
    if (rolls) for (int t = 0; t < NDR; t++)
        if (roll[t].left && --roll[t].in <= 0) { roll[t].left--; roll[t].in = roll[t].gap; dr_trigger(t, t, roll[t].acc); dv[t].g *= 0.8f; }
    int any = 0;
    static uint32_t look;
    const int hits = !(look++ & 7u);         /* (a drum under the fingers: within a third of a millisecond) */
    for (int t = 0; t < NDR; t++) {
        if (hits && dr_hit[t]) { dr_trigger(t, t, dr_hit[t] > 1); dr_hit[t] = 0; }
        any |= dv[t].on;
    }
    any |= dv[DR_XROLL].on | dv[DR_XCRASH].on;
    if (!any) return;
    static const float PAN[NDR] = {0.0f, 0.0f, 0.12f, 0.18f, 0.18f, -0.30f, -0.22f, -0.15f};
    float a = 0.0f, b = 0.0f, k = 0.0f;
    for (int t = 0; t < NDR; t++) {
        if (!dv[t].on) continue;
        float x = dr_voice(t);
        if (t == DR_BD) { k = x; continue; }
        a += x * (1.0f - PAN[t]); b += x * (1.0f + PAN[t]);
    }
    if (dv[DR_XROLL].on) dr_extra += dr_voice(DR_XROLL);
    if (dv[DR_XCRASH].on) dr_extra += dr_voice(DR_XCRASH);
    const float vol = sm_v[SM_DRUM] * 0.01f;
    *kick = k * vol; *l = a * vol; *r = b * vol;
}
