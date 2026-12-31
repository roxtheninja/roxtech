/* SPDX-License-Identifier: MPL-2.0 */
/* MemCard UI. HOME switches BREAK / PAD, PRESETS picks the scene (BREAK) or the pad sound (PAD), SEQ the pad
 * steps, FX the effects, GLO the CPU meter. PLAY starts and stops. */
#ifdef __clang__
#define SMALL __attribute__((minsize))       /* what the sound does not wait for: compact before quick */
#else
#define SMALL
#endif
#include "fastmath.h"
#include "engine.h"
#include "legend.h"
/* here the sequences are the ones in hand (they sound from the next bar), not the ones that sound */
#undef btk
#undef ptk
#undef VS
#define btk (btkv[ver_next[V_BREAK]])
#define ptk (ptkv[ver_next[V_PAD]])
#define VS(e) (vset[e][ver_next[e]])
enum { E_BREAK, E_PAD, E_BASS, E_DRUM, NENG };      /* as V_* */
static uint8_t vdr[NVER], vbs[NVER];         /* DRUMS' and BASS's versions: which pattern, which line */
static uint8_t eng_steps = 8u;               /* a bit an engine: the white keys are its steps (DRUMS at first; the others are played) */
static uint8_t pad_free;                     /* PADS: 0 a chord a key, 1 a note a key */
#ifndef offsetof
#define offsetof(t, m) __builtin_offsetof(t, m)
#endif
static const char *const RN[6] = {"1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS"};

static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
/* the keys that stand for a set of pitch classes (one bit each, C = 0): a white key plays a note of D minor, so the white key of
 * that note; a note outside it goes to the black key at its place on the keyboard (the first key is F); B, which no key plays, to the key of Bb */
static uint32_t pc_keys(uint32_t pcs)
{
    uint32_t m = 0;
    for (int pc = 0; pc < 12; pc++) {
        if (!(pcs >> pc & 1u)) continue;
        int scale = 0;
        for (int k = 0; k < 16; k++)
            if ((scale_note(k + 2) % 12) == pc) { m |= 1u << WK[k]; scale = 1; }
        if (scale) continue;
        if (pc == 11 && !sc_type && !sc_root) { m |= 1u << WK[3] | 1u << WK[10]; continue; }
        for (int idx = (pc + 7) % 12; idx < 27; idx += 12)
            for (int j = 0; j < 11; j++)
                if (BK[j] == idx) m |= 1u << idx;
    }
    return m;
}
static const char *const NOTE12[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

enum { PG_BREAK, PG_PAD, PG_FX, PG_GLO, PG_EQ, PG_NONE, PG_LFO, PG_BASS, PG_DRUM, PG_LIVE, PG_MIX, PG_SEQ, PG_SMP, PG_MIDI, PG_LAY };
#define FX_ALL NT                            /* FX page target: break, pad or both */
#define FX_TAP 350u                          /* shorter than this latches, longer is momentary */

static const char *brk_name(uint32_t i)
{
    static const char *const U[USLOTS] = {"USER 1", "USER 2", "USER 3", "USER 4", "USER 5", "USER 6"};
    return i < NBREAKS ? BREAKS[i].name : U[i - NBREAKS];
}

static struct {
    uint8_t page, home, fx_to, eq_to, mod_to, seq_to, smp, lay, alt, help, leg, save, pj, hold;      /* mod_to: the engine LFO shows; lay: the layer ENV does; alt: SEL tapped, the second set of knobs stays */
    uint32_t keys, btn, msg_until, last_draw;
    uint32_t fx_lat[NT], fx_t[NFK];          /* fx_lat: what is on for each channel, as it is saved (fx_send) */
    uint16_t fx_on, fx_held, fx_ed;          /* a bit an effect: on; its key down; its tracks changed meanwhile */
    uint8_t fx_rt[NFK], fx_sel;              /* the channels each goes to; the last one touched */
    uint32_t cpu_peak, cpu_next, peak_at;
    char msg[32];
} ui;

void app_say(const char *a, const char *b)
{
    int n = 0;
    while (a && *a && n < 29) ui.msg[n++] = *a++;
    if (b && *b) { ui.msg[n++] = ' '; while (*b && n < 31) ui.msg[n++] = *b++; }
    ui.msg[n] = 0;
    ui.msg_until = plat_ms() + 1200u;
}

static void vers_init(void)
{
    for (uint32_t i = 0; i < NSHOTS; i++) smp_reset((int)i);
    static const uint8_t D[NVER] = {0, 1, 2, 4}, B[NVER] = {0, 1, 3, 5};
    for (int v = 0; v < NVER; v++) { vdr[v] = D[v]; vbs[v] = B[v]; }
    bass_pend[0] = bass_sel[0] = vbs[0]; dr_pat = dr_next = vdr[0];
    eng_steps = 8u; pad_free = 0; brk_snap = 1;
}

void app_init(void)
{
    scenes_init();
    drums_init(); bass_user_init(); live_init(); ly_init(); sc_type = sc_root = 0; mod_init(); steps_init(); vers_init(); st.seq_on = 1;
    st.slice = -1; st.audition = -1; st.shot = -1;
    for (int k = 0; k < 16; k++) kset[k] = (keyset_t){2, 0, KM_LOOP, 0};
    for (int i = 0; i < NT; i++) st.djf[i] = 50;
    st.brk_vol = 80; st.pad_vol = 70; st.color = 70; st.motion = 30;
    st.bpm = 0.0f; st.space = scene[0].space;      /* 0: scene 1 takes its break's own tempo */
    scene_enter(1, 1);                             /* power-on: the second loop */
    mt_init();
    shape_reset(); shape[SH_SCAT] = 35; shape[SH_MUT] = 25;
}

/* STOP. The sequences rest, what waited for the bar is taken, and what still sounds goes in a few milliseconds, without a click;
 * the echo and the reverb end by themselves */
void app_panic(void)
{
    live_stop();
    rec_arm = 0; rec_click = 0; fill_on = fill_req = 0;
    st.playing = 0; st.audition = -1; st.rec = 0; st.shot = -1; loop_slice = -1; st.slice = -1; bs_hand = BU_NONE;
    for (int e = 0; e < NVE; e++) ver[e] = ver_next[e];
    bass_sel[0] = bass_pend[0]; dr_pat = dr_next;
    if (lv_wait) { lv_mute = (uint8_t)((lv_mute & ~lv_wait) | (lv_next & lv_wait)); lv_wait = 0; }
    if (lv_dwait) { dr_mute = (uint8_t)((dr_mute & ~lv_dwait) | (lv_dnext & lv_dwait)); lv_dwait = 0; }
    for (int t = 0; t < NDR; t++) dr_skip[t] = -1;
    for (int i = 0; i < NVOICES; i++) { vo[i].gate = 0; vo[i].rel = 0.004f; }
    mt_hush();
    for (int i = 0; i < NSHOTV; i++) if (sh[i].d && sh[i].fade == 0.0f) sh[i].fade = 1.0f / 512.0f;
}

/* how much of a block's own time it took, and on average. Close to all of it, or 85 % on average: a step simpler. Under 77 % on average
 * for a second: a step back; if that was too soon, the next try waits twice as long */
#ifdef PLAT_HOST
static uint32_t guard_test;                  /* a load to pretend, percent */
#endif
#ifdef PLAT_WEB
#define GUARD_MOST 2u                         /* a page that stumbles does not take the effects away */
#else
#define GUARD_MOST 4u
#endif
static void guard_step(uint32_t ticks, uint32_t n)
{
    static uint32_t calm, wait, since, hold = 44100u, avg;
    const uint32_t room = n * 5442u / 10u;   /* 24 MHz ticks in n frames at 44100 Hz */
#ifdef PLAT_HOST
    if (guard_test) ticks = room * guard_test / 100u;
#endif
    uint32_t now = ticks * 1000u / (room ? room : 1u);       /* thousandths */
    if (now > 4000u) now = 4000u;
    avg = (avg * 31u + now + 16u) / 32u;
    if (since < 44100u * 8u) since += n;
    if (wait > n) wait -= n; else wait = 0;
    if (now > 930u || avg > 850u) {
        calm = 0;
        if (guard < GUARD_MOST && !wait) {
            if (since < 44100u * 4u && hold < 44100u * 16u) hold *= 2u;
            guard++; wait = 6000u; if (guard > guard_top) guard_top = guard;
        }
    } else if (avg < 770u) {
        if (guard && (calm += n) > hold) { guard--; calm = 0; since = 0; }
        else if (!guard && since >= 44100u * 8u) hold = 44100u;
    } else calm = 0;
}

#include "midi.h"
/* the last fifth before the top bends instead of being cut off: with MASTER high the loud hits get rounder, and do not click */
static inline float top(float x)
{
    const float a = fm_fabsf(x);
    if (a <= 6700000.0f) return x;
    const float o = a - 6700000.0f, y = 6700000.0f + o * 1680000.0f / (o + 1680000.0f);
    return x < 0.0f ? -y : y;
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    ck_block();
    static float pl, pr;
    static uint32_t half;
    const float full = (float)master_q12 / 4096.0f * 16000000.0f, low = full > 9600000.0f ? 9600000.0f : full;      /* low: with MASTER high and only lows left (LOWPASS, TAPE STOP), a step down, so that they are not bent */
    static float g;
    const uint32_t t0 = plat_ticks24();
    for (uint32_t i = 0; i < n; i++) {
        float l = pl, r = pr;
        if ((half ^= 1u)) {                    /* one sample computed out of two: interpolated */
            float nl, nr;
            engine_frame(&nl, &nr);
            g += (full + (low - full) * fx_dull - g) * 0.01f;
            nl = top(nl * g); nr = top(nr * g);
            l = (pl + nl) * 0.5f; r = (pr + nr) * 0.5f;
            pl = nl; pr = nr;
        }
        lr[2 * i] = clamp((int32_t)l, -8388607, 8388607);
        lr[2 * i + 1] = clamp((int32_t)r, -8388607, 8388607);
    }
    guard_step(plat_ticks24() - t0, n);
}

static void num(char *t, int32_t v)
{
    char b[8]; int n = 0, i = 0;
    do b[n++] = (char)('0' + v % 10); while ((v /= 10) && n < 7);
    while (n) t[i++] = b[--n];
    t[i] = 0;
}

static void knob(int32_t d, volatile uint8_t *v, const char *name)
{
    if (!d) return;
    *v = (uint8_t)clamp((int32_t)*v + d * 4, 0, 100);
    app_say(name, "");
}

static void cat(char *t, const char *s) { while (*t) t++; while ((*t++ = *s++)) {} }

static const char *const NOTEF[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};      /* as the chords are named */
static int8_t acc;                         /* SEL + OCT: 1 sharp, -1 flat, 0 natural, for the chords played from the white keys */
static int32_t acc_bits(void) { return acc > 0 ? CH_SHARP : acc < 0 ? CH_FLAT : 0; }

static void chord_name(char *t, int32_t deg, int32_t type)
{
    t[0] = 0;
    if (deg < 0) { cat(t, "-"); return; }
    int32_t ac = type & 32 ? 1 : type & 64 ? -1 : 0;      /* altered: named by the note it lands on */
    static const char *const SH[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const char *const FL[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    cat(t, (ac > 0 ? SH : FL)[(scale_note(deg) + ac) % 12]);
    if ((type & 31) == CH_SCALE) {           /* named by what it is there */
        const int32_t a = ch_iv(deg, CH_SCALE, 1), b = ch_iv(deg, CH_SCALE, 2), c = ch_iv(deg, CH_SCALE, 3);
        cat(t, b == 6 ? (c == 9 ? "dim" : "m7b5") : b == 8 ? "aug" : a == 3 ? (c == 11 ? "mM7" : "m7") : c == 11 ? "M7" : "7");
    } else if ((type & 31) > CH_SCALE && (type & 31) < NCHTYPES) {
        const int32_t a = sc_semi(deg + 2) - sc_semi(deg), b = sc_semi(deg + 4) - sc_semi(deg), c = sc_semi(deg + 6) - sc_semi(deg);
        const char *const m = a == 3 ? "m" : "";
        switch (type & 31) {
        case CH_TRIAD: cat(t, b == 6 ? "dim" : b == 8 ? "aug" : m); break;
        case CH_9TH: cat(t, m); cat(t, c == 11 ? "M9" : "9"); break;
        case CH_ADD9: cat(t, m); cat(t, "add9"); break;
        case CH_SUS2: cat(t, "sus2"); break;
        case CH_SUS4: cat(t, "sus4"); break;
        case CH_6TH: cat(t, m); cat(t, "6"); break;
        case CH_NOTE: break;
        case CH_CLUST: cat(t, "*"); break;
        default: cat(t, "5");
        }
    } else if ((type & 31) < NCHTYPES) cat(t, CHTYPE[type & 31].name);
}

static void say_chord(int32_t deg, int32_t type)
{
    char t[12];
    chord_name(t, deg, type);
    app_say(t, "");                          /* short: the beats stay in sight while playing */
}

static void dj_knob(int32_t d, int i, const char *name)     /* steps of 5: the middle is always met again */
{
    if (!d) return;
    int32_t v = clamp((int32_t)st.djf[i] + 5 * d, 0, 100);
    st.djf[i] = (uint8_t)v;
    char t[8];
    num(t, v == 50 ? 0 : v < 50 ? (50 - v) * 2 : (v - 50) * 2);
    app_say(name, v == 50 ? "OFF" : t);
}

static void fx_from(void);
/* ---- SAVE: everything you set, kept over power-off ---- */
#define SAVE_MAGIC 0x31545852u               /* "RXT1": ROXTECH's own, so a save of ROXDRUM on the same FM-1 is left alone, and not read */
typedef struct { int8_t prog[4]; uint8_t type[4]; uint8_t ltype, space; uint16_t bpm; } scene4_t;     /* a scene as it was saved before eight steps */
static struct saved {
    uint32_t magic;
    scene4_t scene[NALL];                    /* the first four steps; the other four are at the end */
    keyset_t kset[16];
    int8_t loop_slice[32], loop_shot[32];    /* the first two bars; the rest are at the end, from 0.9.3 */
    int16_t loop_chord[32];
    uint32_t loop_n, fx_lat[2];
    uint8_t fx_am[2][NAM], eq[2][NEQ], djf[2];
    uint8_t scn, pad, brk_vol, pad_vol, color, motion, vary;
    int8_t oct;
    uint8_t shape[NSHAPE];                   /* added in 0.8: an older save stops before it */
    uint8_t bass_sel[NALL], bass_vol;        /* added in 0.9.1: the same */
    uint32_t x_lat[NTS - 2];                  /* added in 0.9.2: bass and one-shot channels */
    uint8_t x_am[NTS - 2][NAM], x_eq[NTS - 2][NEQ], x_djf[NTS - 2];
    int8_t bass_oct;                         /* added after 0.9.2: an older save stops before it */
    uint8_t loop_bars, loop_org;             /* the loop: its length in bars and its start (mod 256 sixteenths) */
    int8_t xl_slice[NLOOP - 32], xl_shot[NLOOP - 32];
    int16_t xl_chord[NLOOP - 32];
    int8_t xs_prog[NALL][4];                 /* added in 0.9.4: steps 5 to 8 of each scene, and the accidentals of all eight */
    uint8_t xs_type[NALL][4];
    int8_t xs_acc[NALL][8];
    trk_t xtrk[NALL];                        /* added in 0.9.4: the tracker of each scene */
    int16_t lp_chord2[NLOOP];                /* added in 0.9.4: the loop's second layer of chords, and each layer's pad (a byte each) */
    uint8_t lp_pad[NLOOP], lp_pad2[NLOOP];
    uint8_t keyv, arp;                       /* 1 + GLUE (the key voice, long ago), and the arpeggiator */
} sv;
_Static_assert(sizeof(struct saved) <= PLAT_STORE_MAX, "the saved state must fit one object");

/* the drums, in an object of their own: MemCard's save keeps its layout, and each loads without the other */
#define DRUM_MAGIC 0x31445852u               /* "RXD1" */
typedef struct { pev_t e[PT_PADS]; uint8_t bars, x[3]; } pks_t;
static struct dsaved { uint32_t magic; dtrk_t pat[NDPAT][NDR]; dset4_t set[NDR]; uint8_t p, mute, vol, swing, bu_fix, bs_snd, bs_p[NBP], shot, main; bsv_t bul[NBU]; pks_t ptk_[NVER]; btk_t btk_[NVER]; vset_t vset[NVE][NVER]; uint8_t ver[NVE], vdr[NVER], vbs[NVER], smpp[NSHOTS][NSP], steps, seq_on, bs_seq, sc_type, sc_root, lfm[NMB][NLF], ebk[NEB], edr[NED], am[NAM], eq[NEQ], djf; uint32_t lat; int8_t ltr[NLOOP]; uint8_t fxr[NFK], dfl[NDR]; uint8_t lyp[NLY][NLP], lyvol, dirt[NDT], lam[NAM], leq[NEQ], ldj; uint32_t llat; } dsv;      /* lyp, lyvol: from 1.4.0; dirt and the layers' channel, from 1.5.0; an older save stops before them */
#define DSV_130 ((int)((offsetof(struct dsaved, lyp) + 3u) & ~3u))
#define DSV_140 ((int)((offsetof(struct dsaved, dirt) + 3u) & ~3u))
_Static_assert(sizeof dsv <= PLAT_STORE_MAX, "the drums' and sequences' save must fit one object");
static uint8_t dsv_ok;
static int same_text(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static uint8_t pk_dice;                      /* the dice MUTATE has thrown go into the save, but are not a change to ask about */
static void pks_put(void)
{
    for (int v = 0; v < NVER; v++) {
        memcpy(dsv.ptk_[v].e, ptkv[v].e, sizeof dsv.ptk_[v].e); dsv.ptk_[v].bars = ptkv[v].bars; memcpy(dsv.ptk_[v].x, ptkv[v].x, 3);
        for (int i = 0; i < PT_PADS; i++) dsv.ptk_[v].e[i].x[0] = pk_dice ? mt_salt[v][i] : 0;
    }
}
static SMALL void drums_pack(void)
{
    memset(&dsv, 0, sizeof dsv);
    dsv.magic = DRUM_MAGIC;
    memcpy(dsv.pat, dpat, sizeof dpat);
    for (int t = 0; t < NDR; t++) { dsv.set[t] = (dset4_t){dset[t].kit, dset[t].lvl, dset[t].tune, dset[t].dec}; dsv.dfl[t] = dset[t].flt; }
    dsv.p = dr_next; dsv.mute = dr_mute; dsv.vol = dr_vol; dsv.swing = dr_swing;
    for (int i = 0; i < NBU; i++) bl_pack(&dsv.bul[i], &bul[i]);
    pks_put(); memcpy(dsv.btk_, btkv, sizeof btkv); memcpy(dsv.vset, vset, sizeof vset);
    for (int i = 0; i < NLY; i++) dsv.vset[V_BREAK][i].rate = ly_v[i];      /* a place LOOPS never used: 1.1.0 wrote 0 there, and its projects open without layers */
    for (int i = 0; i < NLY; i++) for (int k = 0; k < NLP; k++) dsv.lyp[i][k] = ly_p[i][k];
    dsv.lyvol = ly_vol;
    for (int i = 0; i < NDT; i++) dsv.dirt[i] = dirt[i];
    for (int k = 0; k < NAM; k++) dsv.lam[k] = fx_am[T_LAY][k];
    for (int k = 0; k < NEQ; k++) dsv.leq[k] = eq_v[T_LAY][k];
    dsv.ldj = st.djf[T_LAY]; dsv.llat = ui.fx_lat[T_LAY];
    for (int i = 0; i < 4; i++) { dsv.ver[i] = ver_next[i]; dsv.vdr[i] = vdr[i]; dsv.vbs[i] = vbs[i]; }
    dsv.steps = (uint8_t)((eng_steps & 13u) | (uint32_t)pad_free << 4 | (uint32_t)(brk_snap ^ 1u) << 5);
    for (int i = 0; i < NLOOP; i++) dsv.ltr[i] = loop[i].tr;
    for (uint32_t i = 0; i < NSHOTS; i++) for (int k = 0; k < NSP; k++) dsv.smpp[i][k] = smpp[i][k];
    dsv.seq_on = st.seq_on; dsv.bs_seq = bs_seq; dsv.sc_type = sc_type; dsv.sc_root = sc_root;
    for (int i = 0; i < NMB; i++) for (int k = 0; k < NLF; k++) dsv.lfm[i][k] = lfm[i][k];
    for (int k = 0; k < NEB; k++) dsv.ebk[k] = ebk[k];
    for (int k = 0; k < NED; k++) dsv.edr[k] = edr[k];
    for (int k = 0; k < NAM; k++) dsv.am[k] = fx_am[T_DRUM][k];
    for (int k = 0; k < NEQ; k++) dsv.eq[k] = eq_v[T_DRUM][k];
    dsv.djf = st.djf[T_DRUM]; dsv.lat = ui.fx_lat[T_DRUM];
    for (int i = 0; i < NFK; i++) dsv.fxr[i] = (uint8_t)(ui.fx_rt[i] | 0x80u);
    dsv.bu_fix = bu_fix; dsv.bs_snd = bs_snd; dsv.shot = shot_vol; dsv.main = main_vol;
    for (int i = 0; i < NBP; i++) dsv.bs_p[i] = bs_p[i];
}
static void drums_load(int n)                /* what dsv holds, n bytes of it; nothing saved: the factory patterns stay */
{
    if ((n != (int)sizeof dsv && n != DSV_140 && n != DSV_130) || dsv.magic != DRUM_MAGIC) return;
    dsv_ok = 1;
    memcpy(dpat, dsv.pat, sizeof dpat);
    for (int i = 0; i < NDPAT; i++) for (int t = 0; t < NDR; t++) if (dpat[i][t].len < 1 || dpat[i][t].len > DR_STEPS) dpat[i][t].len = DR_STEPS;
#define LIM(x) ((uint8_t)((x) > 100u ? 100u : (x)))
    for (int t = 0; t < NDR; t++) {
        dset[t].kit = dsv.set[t].kit & 1u; dset[t].lvl = LIM(dsv.set[t].lvl);
        dset[t].tune = LIM(dsv.set[t].tune); dset[t].dec = LIM(dsv.set[t].dec); dset[t].flt = LIM(dsv.dfl[t]);
    }
    dr_pat = dr_next = dsv.p % NDPAT; dr_mute = dsv.mute; dr_vol = LIM(dsv.vol);
    dr_swing = LIM(dsv.swing);
    for (int i = 0; i < NBU; i++) bl_unpack(&bul[i], &dsv.bul[i]);
    memset(ptkv, 0, sizeof ptkv);
    for (int v = 0; v < NVER; v++) { memcpy(ptkv[v].e, dsv.ptk_[v].e, sizeof dsv.ptk_[v].e); ptkv[v].bars = dsv.ptk_[v].bars; memcpy(ptkv[v].x, dsv.ptk_[v].x, 3); for (int i = 0; i < PT_PADS; i++) mt_salt[v][i] = ptkv[v].e[i].x[0]; }
    memcpy(btkv, dsv.btk_, sizeof btkv); memcpy(vset, dsv.vset, sizeof vset);
    for (int i = 0; i < NLY; i++) ly_v[i] = LIM(dsv.vset[V_BREAK][i].rate);
    if (n >= DSV_140) { for (int i = 0; i < NLY; i++) for (int k = 0; k < NLP; k++) ly_p[i][k] = LIM(dsv.lyp[i][k]); ly_vol = LIM(dsv.lyvol); }
    eng_steps = dsv.steps & 13u; pad_free = dsv.steps >> 4 & 1u; brk_snap = (uint8_t)((dsv.steps >> 5 & 3u) ^ 1u); if (brk_snap > 2) brk_snap = 1;
    for (uint32_t i = 0; i < NSHOTS; i++) for (int k = 0; k < NSP; k++) smpp[i][k] = LIM(dsv.smpp[i][k]);
    for (int i = 0; i < 4; i++) { ver[i] = ver_next[i] = dsv.ver[i] % NVER; vdr[i] = dsv.vdr[i] % NDPAT; vbs[i] = dsv.vbs[i] % NBASSX; }
    st.seq_on = dsv.seq_on & 1u; bs_seq = dsv.bs_seq & 1u;
    sc_type = dsv.sc_type % NSCALE; sc_root = dsv.sc_root % 12u;
    for (int i = 0; i < NMB; i++) for (int k = 0; k < NLF; k++) lfm[i][k] = LIM(dsv.lfm[i][k]);
    for (int k = 0; k < NEB; k++) ebk[k] = LIM(dsv.ebk[k]);
    for (int k = 0; k < NED; k++) edr[k] = LIM(dsv.edr[k]);
    for (int k = 0; k < NAM; k++) fx_am[T_DRUM][k] = LIM(dsv.am[k]);
    for (int k = 0; k < NEQ; k++) eq_v[T_DRUM][k] = LIM(dsv.eq[k]);
    st.djf[T_DRUM] = LIM(dsv.djf); ui.fx_lat[T_DRUM] = dsv.lat;
    const int all = n == (int)sizeof dsv;    /* an older one: nothing on the layers' channel, and the DIRT it had not */
    for (int i = 0; i < NDT; i++) dirt[i] = all ? LIM(dsv.dirt[i]) : DIRT_DEF;
    for (int k = 0; k < NAM; k++) fx_am[T_LAY][k] = all ? LIM(dsv.lam[k]) : 0;
    for (int k = 0; k < NEQ; k++) eq_v[T_LAY][k] = all ? LIM(dsv.leq[k]) : 50;
    st.djf[T_LAY] = all ? LIM(dsv.ldj) : 50; ui.fx_lat[T_LAY] = all ? dsv.llat : 0u;
    for (int i = 0; i < NFK; i++) if (dsv.fxr[i] & 0x80u) ui.fx_rt[i] = dsv.fxr[i] & 63u;
    fx_from();
    for (int v = 0; v < NVER; v++) {
        ptk_t *t = &ptkv[v]; btk_t *b = &btkv[v];
        if (t->bars != 1 && t->bars != 2 && t->bars != 4 && t->bars != 8 && t->bars != 16) t->bars = 4;
        if (b->bars != 1 && b->bars != 2 && b->bars != 4) b->bars = 2;
        for (int i = 0; i < PT_EV; i++) {
            const int32_t k = t->e[i].key, ty = k >> 8 & 31;
            if (k < 0 || (k & 255) > 20 || (ty >= NCHTYPES && ty != CH_FREE)) t->e[i].len = 0;
        }
        for (int i = 0; i < BT_N; i++) if ((b->c[i] & 31u) > 16u) b->c[i] = 0;
        vset[V_BREAK][v].rate = 0; if (vset[V_PAD][v].rate > 3) vset[V_PAD][v].rate = 0; if (vset[V_BASS][v].rate > 3) vset[V_BASS][v].rate = 0;
        for (int e = 0; e < NVE; e++) { if (vset[e][v].rate > 5) vset[e][v].rate = 0; vset[e][v].tr = (int8_t)clamp(vset[e][v].tr, -12, 12); }
    }
    ptk_new = 1;
    bu_fix = dsv.bu_fix; bs_snd = dsv.bs_snd % NBS; shot_vol = LIM(dsv.shot); main_vol = LIM(dsv.main);
    for (int i = 0; i < NBP; i++) bs_p[i] = LIM(dsv.bs_p[i]);
#undef LIM
}

static SMALL void state_pack(void)                 /* everything, into sv and dsv */
{
    scene[0].bpm = (uint16_t)(st.bpm + 0.5f);
    for (int i = 0; i < TRK_ROWS; i++) trk[0].brk[i] = btkv[0].c[i] & BT_HIT ? (int8_t)((btkv[0].c[i] & 31u) - 1u) : TRK_NONE;       /* MemCard's own save keeps version A */
    scene[0].space = st.space;
    for (uint32_t i = 1; i < NALL; i++) { scene[i] = scene[0]; trk[i] = trk[0]; bass_sel[i] = bass_sel[0]; }     /* one progression, tracker and bass line for every break: written to each slot, as the old saves have them */
    memset(&sv, 0, sizeof sv);
    sv.magic = SAVE_MAGIC;
    for (uint32_t i = 0; i < NALL; i++) {
        for (int n = 0; n < 4; n++) {
            sv.scene[i].prog[n] = scene[i].prog[n]; sv.scene[i].type[n] = scene[i].type[n];
            sv.xs_prog[i][n] = scene[i].prog[n + 4]; sv.xs_type[i][n] = scene[i].type[n + 4];
        }
        sv.scene[i].ltype = scene[i].ltype; sv.scene[i].space = scene[i].space; sv.scene[i].bpm = scene[i].bpm;
        for (int n = 0; n < 8; n++) sv.xs_acc[i][n] = scene[i].acc[n];
    }
    memcpy(sv.kset, kset, sizeof kset);
    memcpy(sv.xtrk, trk, sizeof trk);
    for (int i = 0; i < NLOOP; i++) {
        if (i < 32) { sv.loop_slice[i] = loop[i].slice; sv.loop_shot[i] = loop[i].shot; sv.loop_chord[i] = loop[i].chord[0]; }
        else { sv.xl_slice[i - 32] = loop[i].slice; sv.xl_shot[i - 32] = loop[i].shot; sv.xl_chord[i - 32] = loop[i].chord[0]; }
        sv.lp_chord2[i] = loop[i].chord[1];
        sv.lp_pad[i] = loop[i].pad[0]; sv.lp_pad2[i] = loop[i].pad[1];
    }
    sv.loop_bars = loop_bars; sv.loop_org = (uint8_t)(loop_org & 255);
    sv.loop_n = loop_n;
    for (int i = 0; i < NTS; i++) {
        uint32_t *lat = i < 2 ? &sv.fx_lat[i] : &sv.x_lat[i - 2];
        uint8_t *am = i < 2 ? sv.fx_am[i] : sv.x_am[i - 2], *q = i < 2 ? sv.eq[i] : sv.x_eq[i - 2];
        *lat = ui.fx_lat[i];
        *(i < 2 ? &sv.djf[i] : &sv.x_djf[i - 2]) = st.djf[i];
        for (int k = 0; k < NAM; k++) am[k] = fx_am[i][k];
        for (int k = 0; k < NEQ; k++) q[k] = eq_v[i][k];
    }
    sv.keyv = (uint8_t)(glue + 1u); sv.arp = 0;      /* (free since the keys' voice went: 0 before 1.9.6) */
    sv.scn = st.scn_next; sv.pad = st.pad; sv.oct = st.oct; sv.vary = st.vary;
    sv.brk_vol = st.brk_vol; sv.pad_vol = st.pad_vol; sv.color = st.color; sv.motion = st.motion;
    for (int i = 0; i < NSHAPE; i++) sv.shape[i] = shape[i];
    for (uint32_t i = 0; i < NALL; i++) sv.bass_sel[i] = bass_sel[i];
    sv.bass_vol = bass_vol;
    sv.bass_oct = bass_oct;
    drums_pack();
}

#define LIM100(x) ((uint8_t)((x) > 100u ? 100u : (x)))
static void state_load(int n)                /* what sv holds, n bytes of it; nothing saved, or by another firmware: the defaults stay */
{
    if (n != (int)sizeof sv || sv.magic != SAVE_MAGIC) return;
    for (uint32_t i = 0; i < NALL; i++) bass_sel[i] = bass_pend[i] = sv.bass_sel[i];
    bass_vol = sv.bass_vol;
    for (int i = 0; i < NSHAPE; i++) shape[i] = LIM100(sv.shape[i]);
    for (uint32_t i = 0; i < NALL; i++) {
        for (int k = 0; k < 4; k++) {
            scene[i].prog[k] = sv.scene[i].prog[k]; scene[i].type[k] = sv.scene[i].type[k];
            scene[i].prog[k + 4] = sv.xs_prog[i][k]; scene[i].type[k + 4] = sv.xs_type[i][k];
        }
        for (int k = 0; k < 8; k++) scene[i].acc[k] = (int8_t)clamp(sv.xs_acc[i][k], -1, 1);
        scene[i].ltype = sv.scene[i].ltype; scene[i].space = sv.scene[i].space; scene[i].bpm = sv.scene[i].bpm;
    }
    memcpy(kset, sv.kset, sizeof kset);
    for (uint32_t i = 0; i < NALL; i++)
            for (int r = 0; r < TRK_ROWS; r++) {
                int8_t b = sv.xtrk[i].brk[r], a = sv.xtrk[i].bas[r], d = sv.xtrk[i].pad[r];
                trk[i].brk[r] = b >= 0 && b < 16 ? b : TRK_NONE;
                trk[i].bas[r] = a >= -24 && a <= 24 ? a : TRK_NONE;
                trk[i].pad[r] = d >= -13 && d <= 13 ? d : TRK_NONE;
            }
    for (int i = 0; i < NLOOP; i++) {
        const int lo = i < 32;
        loop[i].slice = lo ? sv.loop_slice[i] : sv.xl_slice[i - 32];
        loop[i].shot = lo ? sv.loop_shot[i] : sv.xl_shot[i - 32];
        loop[i].chord[0] = lo ? sv.loop_chord[i] : sv.xl_chord[i - 32]; loop[i].chord[1] = sv.lp_chord2[i];
        loop[i].pad[0] = sv.lp_pad[i] < NPRE ? sv.lp_pad[i] : 0; loop[i].pad[1] = sv.lp_pad2[i] < NPRE ? sv.lp_pad2[i] : 0;
    }
    loop_bars = sv.loop_bars == 2 || sv.loop_bars == 4 || sv.loop_bars == 8 || sv.loop_bars == 16 ? sv.loop_bars : 16;
    loop_org = sv.loop_org;
    if (!sv.loop_n) loop_bars = 16;
    loop_n = sv.loop_n;
    if (dsv_ok && sv.keyv >= 1u && sv.keyv <= 101u) glue = (uint8_t)(sv.keyv - 1u);
    bass_oct = (int8_t)clamp(sv.bass_oct, -1, 1);
    for (int i = 0; i < NTS; i++) {
        const uint8_t *am = i < 2 ? sv.fx_am[i] : sv.x_am[i - 2], *q = i < 2 ? sv.eq[i] : sv.x_eq[i - 2];
        ui.fx_lat[i] = i < 2 ? sv.fx_lat[i] : sv.x_lat[i - 2];
        st.djf[i] = i < 2 ? sv.djf[i] : sv.x_djf[i - 2];
        for (int k = 0; k < NAM; k++) fx_am[i][k] = am[k];
        for (int k = 0; k < NEQ; k++) eq_v[i][k] = q[k];
    }
    st.pad = sv.pad < NPRE ? sv.pad : 0; st.oct = sv.oct;
    st.vary = sv.vary;
    st.brk_vol = sv.brk_vol; st.pad_vol = sv.pad_vol; st.color = sv.color; st.motion = sv.motion;
    uint32_t i = sv.scn < NALL && brk_size(sv.scn) ? sv.scn : 0u;
    if (i) { scene[0] = scene[i]; trk[0] = trk[i]; bass_sel[0] = bass_pend[0] = bass_sel[i]; }    /* the one we were in is the one for all */
    st.bpm = (float)scene[0].bpm;
    st.space = scene[0].space;
    scene_enter(i, 1);
    fx_from();
}

/* ---- FX page: a white key an effect (a tap: on, off; held: while it is down), the black ones the tracks it goes to ---- */
static const uint8_t FXT[NT] = {T_BREAK, T_PAD, T_BASS, T_DRUM, T_SHOT, T_LAY};      /* the black keys' order */
#define TB(x) (1u << (x))
#define FX_EVERY (TB(T_BREAK) | TB(T_PAD) | TB(T_BASS) | TB(T_DRUM) | TB(T_SHOT) | TB(T_LAY))
static void fx_send(void)
{
    for (int i = 0; i < NT; i++) {
        uint32_t on = 0, now = 0;
        for (int k = 0; k < NFK; k++) {
            if (!(ui.fx_rt[k] >> i & 1u)) continue;
            if (ui.fx_on >> k & 1u) on |= 1u << FXK[k];
            if ((ui.fx_on | ui.fx_held) >> k & 1u) now |= 1u << FXK[k];
        }
        ui.fx_lat[i] = on; fx_mask[i] = now;
    }
}
static void fx_from(void)                    /* fx_lat, as a save has it -> what is on and where */
{
    ui.fx_on = 0;
    for (int k = 0; k < NFK; k++) {
        uint32_t m = 0;
        for (int i = 0; i < NT; i++) if (ui.fx_lat[i] >> FXK[k] & 1u) m |= 1u << i;
        if (m) { ui.fx_on |= (uint16_t)(1u << k); ui.fx_rt[k] = (uint8_t)m; }
    }
    fx_send();
}
static void fx_init(void)
{
    static const uint8_t R[NFK] = {FX_EVERY, FX_EVERY, FX_EVERY, TB(T_PAD), TB(T_BREAK) | TB(T_DRUM), TB(T_BREAK) | TB(T_DRUM), TB(T_BREAK) | TB(T_PAD) | TB(T_SHOT), TB(T_PAD) | TB(T_SHOT),
                                   TB(T_PAD), TB(T_PAD), TB(T_PAD) | TB(T_BASS), TB(T_PAD), TB(T_BREAK) | TB(T_DRUM), TB(T_BREAK) | TB(T_DRUM), TB(T_BREAK), FX_EVERY};
    for (int k = 0; k < NFK; k++) ui.fx_rt[k] = R[k];
    ui.fx_on = ui.fx_held = ui.fx_ed = 0;
    fx_send();
}
static SMALL void fx_keys(uint32_t keys)
{
    const uint32_t down = keys & ~ui.keys;
    const uint8_t mine = ui.fx_to < NT ? (uint8_t)TB(ui.fx_to) : 0u;       /* the engine it was opened from (SELECT: another): the white keys are its own effects. From LIVE: each to its tracks */
    for (int k = 0; k < NFK; k++) {
        const uint16_t b = (uint16_t)(1u << k);
        if (down >> WK[k] & 1u) {
            ui.fx_sel = (uint8_t)k; ui.fx_t[k] = plat_ms(); ui.fx_held |= b; ui.fx_ed &= (uint16_t)~b;
            if (mine && !(ui.fx_on & b)) ui.fx_rt[k] = mine;
            else if (mine && !(ui.fx_rt[k] & mine)) { ui.fx_rt[k] |= mine; ui.fx_ed |= b; }
            if (!ui.fx_rt[k]) app_say("CHOOSE TRACKS: BLACK", "");
        }
        if ((ui.fx_held & b) && !(keys >> WK[k] & 1u)) {
            ui.fx_held &= (uint16_t)~b;
            if (ui.fx_ed & b) ui.fx_on |= b;                          /* its tracks were chosen: it stays */
            else if (plat_ms() - ui.fx_t[k] < FX_TAP) {
                if (mine && (ui.fx_on & b) && ui.fx_rt[k] != mine) ui.fx_rt[k] &= (uint8_t)~mine;      /* off here, on in the others */
                else ui.fx_on ^= b;
            }
        }
    }
    const uint16_t who = ui.fx_held ? ui.fx_held : (uint16_t)(1u << ui.fx_sel);
    for (int j = 0; j <= NT; j++) {          /* the seventh: all of them, or none */
        if (!(down >> BK[j] & 1u)) continue;
        const uint8_t lead = ui.fx_rt[ui.fx_sel], m = j < NT ? (uint8_t)(1u << FXT[j]) : (uint8_t)FX_EVERY;
        const int set = (lead & m) != m;
        for (int k = 0; k < NFK; k++) if (who >> k & 1u) ui.fx_rt[k] = set ? ui.fx_rt[k] | m : (uint8_t)(ui.fx_rt[k] & ~m);
        ui.fx_ed |= ui.fx_held;
    }
    if (down >> BK[10] & 1u) { ui.fx_on = 0; app_say("ALL EFFECTS OFF", ""); }
    fx_send();
}

/* the list that opens when something that goes round is turned: it follows the knob and closes by itself */
enum { MN_NONE, MN_PAD, MN_SCENE, MN_TYPE, MN_MODE, MN_BASS, MN_FILL, MN_DRUM, MN_SOUND, MN_SCALE };
static const char *const BASSN[NBASSX] = {"KICKS", "DEEP", "SYNCO", "ROLL", "BOUNCE", "OFFBEAT", "RUMBLE", "DRONE", "MY LINE 1", "MY LINE 2", "MY LINE 3", "MY LINE 4"};
static const char *const FILLN[NFILL + 1] = {"OFF", "FILL 1", "FILL 2", "FILL 3", "FILL 4", "FILL 5"};
#define MENU_MS 1500u
static const char *const MODE[NKMODE] = {"LOOP", "PING-PONG", "REVERSE", "ONE SHOT"};
static struct { uint8_t kind, sel; uint32_t until; } mn;
static void menu_open(uint8_t kind, uint32_t sel) { mn.kind = kind; mn.sel = (uint8_t)sel; mn.until = plat_ms() + MENU_MS; ui.msg_until = 0; }

#define IS_HOME(p) ((p) == PG_BREAK || (p) == PG_PAD || (p) == PG_BASS || (p) == PG_DRUM || (p) == PG_LIVE)
static struct { uint8_t trk, bar, used, fresh, undo; int8_t step; uint32_t t; } dru = {.step = -1};     /* the step held down, the track and the bar in hand */
static void page(uint8_t p)                  /* keys already down do not count as new on the next page */
{
    if (ui.page == p) return;
    dru.bar = 0;
    const uint8_t from = ui.page;
    ui.page = p;
    mn.kind = MN_NONE;
    if (IS_HOME(p)) ui.home = p;
    st.slice = -1;
    if (!ui.hold) st.audition = -1;
    ui.alt = 0;
    {                                        /* open on the engine you come from; from LIVE: FX and EQ on all, LFO on the last one */
        static const uint8_t TOF[4] = {T_BREAK, T_PAD, T_BASS, T_DRUM};
        const int h = ui.home == PG_BREAK ? 0 : ui.home == PG_PAD ? 1 : ui.home == PG_BASS ? 2 : ui.home == PG_DRUM ? 3 : -1;
        if (p == PG_FX) ui.fx_to = h < 0 ? FX_ALL : TOF[h];
        if (p == PG_EQ) ui.eq_to = h < 0 ? FX_ALL : TOF[h];
        if (from == PG_SMP && p == PG_FX) ui.fx_to = T_SHOT;
        if (from == PG_SMP && p == PG_EQ) ui.eq_to = T_SHOT;
        if (from == PG_LAY && p == PG_FX) ui.fx_to = T_LAY;
        if (from == PG_LAY && p == PG_EQ) ui.eq_to = T_LAY;
        if (p == PG_SEQ && h >= 0) ui.seq_to = (uint8_t)h;
        if (p == PG_LFO && h >= 0) ui.mod_to = (uint8_t)h;
    }
    ui.fx_held = 0;
    fx_send();
    ui.keys = plat_keys();
}

static void scene_step(int d)
{
    uint32_t i = st.scn_next;
    do i = (i + NALL + (d > 0 ? 1u : NALL - 1u)) % NALL; while (!brk_size(i));   /* skip empty slots */
    menu_open(MN_SCENE, i);
    if (st.playing) st.scn_next = (uint8_t)i;
    else scene_enter(i, 1);
}

/* SEL + SAVE: a new project. The working state goes back to what the firmware had at power-on (steps, tracker, loop, bass
 * line, key and pad voices, mix); what is saved on the card stays until SAVE is pressed again, so power-off brings it back. */
static void pads_reset(void);
static SMALL void new_project(void)
{
    app_panic();
    scenes_init();
    drums_init(); bass_user_init(); live_init(); sc_type = sc_root = 0; mod_init(); steps_init(); vers_init(); st.seq_on = 1;
    loop_clear();
    undo_ok = 0; rec_arm = 0; pads_reset();
    for (int k = 0; k < 16; k++) kset[k] = (keyset_t){2, 0, KM_LOOP, 0};
    for (int i = 0; i < NT; i++) st.djf[i] = 50;
    for (uint32_t i = 0; i < NALL; i++) bass_sel[i] = bass_pend[i] = 0;
    bass_vol = 70; bass_oct = 0;
    ly_init(); dirt[0] = dirt[1] = DIRT_DEF;
    st.slice = -1; st.audition = -1; st.shot = -1;
    st.brk_vol = 80; st.pad_vol = 70; st.color = 70; st.motion = 30;
    st.bpm = 0.0f; st.space = scene[0].space;
    acc = 0;
    scene_enter(1, 1);
    shape_reset(); shape[SH_SCAT] = 35; shape[SH_MUT] = 25; memset(mt_salt, 0, sizeof mt_salt);
    for (int i = 0; i < NT; i++) {           /* and nothing on any channel */
        for (int k = 0; k < NEQ; k++) eq_v[i][k] = 50;
        for (int k = 0; k < NAM; k++) fx_am[i][k] = k == AM_DELAY && i == T_PAD ? 35 : k != AM_REVERB || i == T_BASS || i == T_LAY ? 0 : i == T_DRUM ? 8 : 50;
    }
    fx_init();
    ui.page = ui.home;
}


/* ---- DRUMS: the white keys are the bar's sixteen steps (on, off; with SEL the accent), the first eight black ones the tracks ---- */
static uint64_t song_now(void)              /* both halves of the same moment: the render moves it */
{
    uint64_t a, b;
    do { a = *(volatile uint64_t *)&song; b = *(volatile uint64_t *)&song; } while (a != b);
    return a;
}
static uint64_t song_at(void)               /* where it is, or where it is about to start */
{
    uint64_t a, f; uint32_t r;
    do { r = st.restart; a = song_now(); f = ck_from; } while (r != st.restart);
    return r ? f : a;
}
static uint32_t rec_step(int e) { const uint32_t r = PQ_RATE[VS(e).rate]; return ((uint32_t)((song_now() + 0x80000000u) >> 32) + r / 2u) / r; }     /* the nearest step, for what is played */
static void dr_write(int k, int hard)        /* a hit played while REC is on: on the nearest step; if that one is still to come, it is not played twice */
{
    dtrk_t *t = &dpat[dr_next][k];
    const uint32_t s = rec_step(E_DRUM), at = s * PQ_RATE[VS(V_DRUM).rate], b = 1u << (s % t->len);
    t->on |= b; if (hard) t->acc |= b; else t->acc &= ~b;
    if (at > (uint32_t)(song >> 32)) dr_skip[k] = (int32_t)at;
}
static dtrk_t dr_was[NDR];                   /* the pattern before REGEN */
static uint8_t dr_was_p;
#define HOLD_MS 350u
static void drum_keys(uint32_t keys, uint32_t down, int sel)
{
    dtrk_t *p = dpat[dr_next];
    if (dru.step >= 0 && !(keys >> WK[dru.step & 15] & 1u)) {     /* let go: a tap on a step that was there takes it away; a held or edited one stays */
        if (!dru.fresh && !dru.used && plat_ms() - dru.t < HOLD_MS) dr_clear(&p[dru.trk], 1u << dru.step);
        dru.step = -1;
    }
    for (int k = 0; k < 16; k++) {
        if (!(down >> WK[k] & 1u)) continue;
        uint32_t b = 1u << (k + 16 * dru.bar);
        dtrk_t *t = &p[dru.trk];
        if (sel) {                           /* SEL + a step: its accent (a step with none gets the hit too) */
            if (t->on & t->acc & b) t->acc &= ~b; else { t->on |= b; t->acc |= b; }
            continue;
        }
        if (dru.step >= 0 && !dru.fresh && !dru.used) dr_clear(t, 1u << dru.step);       /* another before that one was let go: it was a tap */
        dru.fresh = !(t->on & b);            /* a step appears at once; one that was there waits for the release */
        dru.step = (int8_t)(k + 16 * dru.bar); dru.used = 0; dru.t = plat_ms();
        if (dru.fresh) { t->on |= b; if (!st.playing) dr_hit[dru.trk] = 1; }
    }
    for (int k = 0; k < 11; k++) {
        if (!(down >> BK[k] & 1u)) continue;
        if (k < NDR && sel) {                /* SEL + a track: mute */
            dr_mute ^= (uint8_t)(1u << k);
            app_say(DRN[k], dr_mute >> k & 1u ? "MUTE" : "ON");
        } else if (k < NDR) {                /* a sound: chosen, and heard while stopped; playing, it only gets the steps, unless REC is on: then it plays and is written */
            dru.trk = (uint8_t)k;
            app_say(DRN[k], KITN[dset[k].kit & 1]);
            if (!st.playing || st.rec) dr_hit[k] = 1;
            if (st.rec && st.playing) dr_write(k, 0);
        } else if (k == 8) {                 /* this bar onto the other one, all the tracks */
            for (int t = 0; t < NDR; t++) {
                uint32_t *w[4] = {&p[t].on, &p[t].acc, &p[t].r0, &p[t].r1};
                for (int i = 0; i < 4; i++) { uint32_t v = *w[i] >> (16 * dru.bar) & 0xFFFFu; *w[i] = v | v << 16; }
            }
            app_say("BAR COPIED", "");
        } else if (k == 9 && sel) {          /* all of them */
            uint8_t kit = !dset[dru.trk].kit;
            for (int t = 0; t < NDR; t++) dset[t].kit = kit;
            app_say(kit ? "ALL IRON" : "ALL RUST", "");
        } else if (k == 9) {                 /* the sound: RUST or IRON */
            dset[dru.trk].kit ^= 1u;
            app_say(DRN[dru.trk], KITN[dset[dru.trk].kit & 1]);
            if (!st.playing) dr_hit[dru.trk] = 2;
        } else app_say("FILL", "");     /* held: input() */
    }
}

/* ---- a page an engine: its sound, its knobs and its sixteen steps. SEQ: the white keys play it, or are its steps ---- */
static struct { uint8_t slice; int8_t note; int32_t chord; } last = {0, 0, CH_SCALE << 8};       /* the last one played on the keys: what a new step gets */
static int eng_of(uint8_t pg) { return pg == PG_BREAK ? E_BREAK : pg == PG_PAD ? E_PAD : pg == PG_BASS ? E_BASS : pg == PG_DRUM ? E_DRUM : -1; }
static int eng_stepping(void) { int e = eng_of(ui.page); return e >= 0 && (eng_steps >> e & 1u); }

typedef struct { const char *name; volatile uint8_t *v; } knob_t;
static const knob_t EK[3][2][4] = {          /* the knobs, and with SEL; no value: the loop's pitch, which has a place a version (VS) */
    {{{"LEVEL", &st.brk_vol}, {"FILTER", &st.djf[T_BREAK]}, {"CHAOS", &st.vary}, {"PITCH", 0}},
     {{"DRIVE", &fx_am[T_BREAK][AM_DRIVE]}, {"REVERB", &fx_am[T_BREAK][AM_REVERB]}, {"DELAY", &fx_am[T_BREAK][AM_DELAY]}, {"CHORUS", &fx_am[T_BREAK][AM_CHORUS]}}},
    {{{"LEVEL", &st.pad_vol}, {"SCATTER", &shape[SH_SCAT]}, {"MUTATE", &shape[SH_MUT]}, {"DIRT", &dirt[DT_SYNTH]}},
     {{"DECAY", &shape[SH_DEC]}, {"BITE", &shape[SH_BITE]}, {"REVERB", &fx_am[T_PAD][AM_REVERB]}, {"DELAY", &fx_am[T_PAD][AM_DELAY]}}},
    {{{"LEVEL", &bass_vol}, {"CUTOFF", &bs_p[BP_CUT]}, {"RESO", &bs_p[BP_RES]}, {"DIRT", &dirt[DT_BASS]}},
     {{"ENVEL", &bs_p[BP_ENV]}, {"DECAY", &bs_p[BP_DEC]}, {"DRIVE", &fx_am[T_BASS][AM_DRIVE]}, {"REVERB", &fx_am[T_BASS][AM_REVERB]}}}};
static const knob_t MK[NENG][2][4] = {       /* ENV and LFO, for every engine */
    {{{"ATTACK", &ebk[EB_ATT]}, {"DECAY", &ebk[EB_DEC]}, {"RATE", &ebk[EB_RATE]}, {"PUMP", &ebk[EB_PUMP]}},
     {{"WOBBLE", &lfm[MB_BREAK][LF_WOB]}, {"TREMOLO", &lfm[MB_BREAK][LF_TREM]}, {"RATE", &lfm[MB_BREAK][LF_RATE]}, {"SWEEP", &lfm[MB_BREAK][LF_SWEEP]}}},
    {{{"ATTACK", &shape[SH_ATT]}, {"RELEASE", &shape[SH_REL]}, {"TONE", &shape[SH_TONE]}, {"PUMP", &shape[SH_PUMP]}},
     {{"WOBBLE", &shape[SH_WOB]}, {"TREMOLO", &shape[SH_TREM]}, {"RATE", &shape[SH_RATE]}, {"SWEEP", &shape[SH_SWEEP]}}},
    {{{"CUTOFF", &bs_p[BP_CUT]}, {"RESO", &bs_p[BP_RES]}, {"ENVEL", &bs_p[BP_ENV]}, {"DECAY", &bs_p[BP_DEC]}},
     {{"WOBBLE", &lfm[MB_BASS][LF_WOB]}, {"TREMOLO", &lfm[MB_BASS][LF_TREM]}, {"RATE", &lfm[MB_BASS][LF_RATE]}, {"SWEEP", &lfm[MB_BASS][LF_SWEEP]}}},
    {{{"ATTACK", &edr[ED_ATT]}, {"DECAY", &edr[ED_DEC]}, {"TUNE", &edr[ED_TUNE]}, {"PUNCH", &edr[ED_PUNCH]}},
     {{"WOBBLE", &lfm[MB_DRUM][LF_WOB]}, {"TREMOLO", &lfm[MB_DRUM][LF_TREM]}, {"RATE", &lfm[MB_DRUM][LF_RATE]}, {"SWEEP", &lfm[MB_DRUM][LF_SWEEP]}}}};
static const char *const LYN[NLY] = {"RUMBLE", "DRONE", "PULSE", "STEAM"};
#define LSPACE(i) {{"REVERB", &ly_p[i][LP_REV]}, {"ECHO", &ly_p[i][LP_ECHO]}, {"PAN", &ly_p[i][LP_PAN]}, {"PUMP", &ly_p[i][LP_PUMP]}}
static const knob_t LYK[NLY][2][4] = {        /* the layers': what each is, and where it stands */
    {{{"LEVEL", &ly_v[0]}, {"TUNE", &ly_p[0][LP_A]}, {"LENGTH", &ly_p[0][LP_B]}, {"DIRT", &ly_p[0][LP_C]}}, LSPACE(0)},
    {{{"LEVEL", &ly_v[1]}, {"TUNE", &ly_p[1][LP_A]}, {"CLASH", &ly_p[1][LP_B]}, {"BITE", &ly_p[1][LP_C]}}, LSPACE(1)},
    {{{"LEVEL", &ly_v[2]}, {"TUNE", &ly_p[2][LP_A]}, {"LENGTH", &ly_p[2][LP_B]}, {"RATE", &ly_p[2][LP_C]}}, LSPACE(2)},
    {{{"LEVEL", &ly_v[3]}, {"COLOUR", &ly_p[3][LP_A]}, {"RESO", &ly_p[3][LP_B]}, {"CHOP", &ly_p[3][LP_C]}}, LSPACE(3)}};
#undef LSPACE
static const char *const EN[NENG] = {"LOOPS", "SYNTH", "BASS", "DRUMS"};
static volatile uint8_t *const CV[NT] = {&st.brk_vol, &st.pad_vol, &bass_vol, &shot_vol, &dr_vol, &ly_vol};      /* each channel's level */
static const char *const HK[NENG][4] = {     /* the knobs while a step is held */
    {"SLICE", "LENGTH", "REVERSE", "ROLL"}, {"DEGREE", "LENGTH", "COLOUR", "#/b"}, {"NOTE", "LENGTH", "ACC/SLIDE", "OCTAVE"}, {"ACCENT", "", "", "ROLL"}};

/* the bass line in hand as notes, a factory one too */
static void bass_notes(ptk_t *u)
{
    const uint32_t line = bass_pend[0] % NBASSX;
    if (line >= NBASSL) { *u = bul[line - NBASSL]; return; }
    memset(u, 0, sizeof *u); u->bars = 2;
    int c = 0;
    if (line)
        for (int i = 0; i < 12; i++) {
            const bnote_t *n = &BLINE[st.scn % NBREAKS][line - 1u][i];
            if (n->len) { u->e[c].at = (uint8_t)n->at; u->e[c].len = (uint8_t)n->len; u->e[c++].key = BKEY(n->iv == 99 ? 3 : n->iv, 0); }
        }
    else
        for (int k = 0; k < 32; k++)
            if ((st.scn < NBREAKS ? KICKS[st.scn] : 0x11111111u) >> k & 1u) { u->e[c].at = (uint8_t)k; u->e[c].len = 2; u->e[c++].key = BKEY(0, 0); }
}
static int ver_shared(const uint8_t *w, int but, uint8_t x);
static ptk_t *bass_own(void)                 /* the line to write on: a factory one is copied to the first free one of yours */
{
    const uint32_t line = bass_pend[0] % NBASSX;
    if (line >= NBASSL) return &bul[line - NBASSL];
    int to = 0;
    while (to < NBU && (!bu_empty(to) || ver_shared(vbs, ver_next[V_BASS], (uint8_t)(NBASSL + (uint32_t)to)))) to++;
    if (to == NBU) { app_say("4 IN USE: PICK MY LINE", ""); return 0; }
    bass_notes(&bul[to]); bu_fix &= (uint8_t)~(1u << to);      /* it follows the pads, as it did */
    bass_pend[0] = bass_sel[0] = vbs[ver_next[V_BASS]] = (uint8_t)(NBASSL + (uint32_t)to);
    return &bul[to];
}

#include "hands.h"
static int eng_len(int e)
{
    return e == E_BREAK ? (int)bt_len() : e != E_DRUM ? (int)pt_len(e) : dpat[dr_next][dru.trk].len;
}
static int eng_now(int e)                    /* the step that sounds, -1 stopped */
{
    if (!st.playing) return -1;
    const uint32_t at = (uint32_t)(song >> 32);
    return (int)((e != E_DRUM ? at : at / PQ_RATE[VS(e).rate]) % (uint32_t)eng_len(e));
}
static int step_on(int e, int k)
{
    if (e == E_BREAK) return bt_at(k) >= 0;
    return bl_at(tk(E_BASS), k) >= 0;
}
static int step_put(int e, int k)            /* 0: it could not */
{
    if (e == E_BREAK) bt_put(k, last.slice, 2, 0);
    else {
        ptk_t *u = bass_own();
        if (!u) return 0;
        bl_put(u, k, BKEY(last.note, 0));
    }
    return 1;
}
static void step_del(int e, int k)
{
    if (e == E_BREAK) bt_put(k, -1, 0, 0);
    else { ptk_t *u = bass_own(); const int i = u ? bl_at(u, k) : -1; if (i >= 0) u->e[i].len = 0; }
}
/* the steps of BREAK, PADS and BASS, as DRUMS has them: a tap puts one or takes it away, a step held is changed with the knobs */
static SMALL void step_keys(int e, uint32_t keys, uint32_t down, int sel)
{
    if (dru.step >= 0 && !(keys >> WK[dru.step & 15] & 1u)) {
        if (!dru.fresh && !dru.used && plat_ms() - dru.t < HOLD_MS) step_del(e, dru.step);
        dru.step = -1;
    }
    for (int k = 0; k < 16; k++) {
        if (!(down >> WK[k] & 1u)) continue;
        const int i = k + 16 * dru.bar;
        if (sel) {                           /* SEL + a step: backwards (BREAK), its accent (BASS) */
            if (!step_on(e, i)) continue;
            if (e == E_BREAK) { const int l = bt_run(i); for (int j = 0; j < l; j++) btk.c[i + j] ^= (uint16_t)(1u << (6 + KP_REV)); }
            else if (e == E_BASS) { ptk_t *u = bass_own(); const int j = u ? bl_at(u, i) : -1; if (j >= 0) u->e[j].key ^= BF_ACC << 8; }
            continue;
        }
        if (dru.step >= 0 && !dru.fresh && !dru.used) step_del(e, dru.step);
        dru.step = -1;
        const int was = step_on(e, i);
        if (!was && !step_put(e, i)) continue;
        dru.fresh = !was; dru.step = (int8_t)i; dru.used = 0; dru.t = plat_ms();
    }
}
static SMALL void step_knobs(int e, int32_t d1, int32_t d2, int32_t d3, int32_t d4)      /* on the step held */
{
    const int k = dru.step;
    char v[8];
    if (!(d1 || d2 || d3 || d4)) return;
    dru.used = 1;
    if (e == E_BREAK) {
        int sl = bt_at(k), l = bt_run(k);
        if (sl < 0) return;
        uint32_t pd = btk.c[k] >> 6;
        if (d1) { sl = clamp(sl + d1, 0, 15); last.slice = (uint8_t)sl; num(v, sl + 1); app_say("SLICE", v); }
        if (d2) l = clamp(l + d2, 1, 16);
        if (d3) pd = d3 > 0 ? pd | 1u << KP_REV : pd & ~(1u << KP_REV);
        if (d4) { const int r = clamp((pd >> KP_R32 & 1u ? 2 : pd >> KP_R16 & 1u ? 1 : 0) + (d4 > 0 ? 1 : -1), 0, 2); pd = (pd & ~7u) | (r == 2 ? 1u << KP_R32 : r ? 1u << KP_R16 : 0u); app_say("ROLL", r == 2 ? "1/32" : r ? "1/16" : "OFF"); }
        bt_put(k, sl, l, (uint16_t)(pd << 6));
        if (d2) { num(v, bt_run(k)); app_say("LENGTH", v); }
        return;
    } else {
        ptk_t *u = bass_own();
        const int i = u ? bl_at(u, k) : -1;
        if (i < 0) return;
        int32_t n = BNOTE(u->e[i].key);
        uint32_t f = BFLAG(u->e[i].key);
        if (d1) n = clamp(sc_semi(sc_deg(n) + d1), -24, 24);      /* a note of the scale at a time */
        if (d4) n = clamp(n + (d4 > 0 ? 12 : -12), -24, 24);
        last.note = (int8_t)n;
        if (d2) { u->e[i].len = (uint8_t)clamp((int32_t)u->e[i].len + d2, 1, 64); num(v, u->e[i].len); app_say("LENGTH", v); }
        if (d3) f = (uint32_t)clamp((int32_t)f + (d3 > 0 ? 1 : -1), 0, 3);
        u->e[i].key = BKEY(n, f);
    }
}
/* before a take, and before a clear: the four sequences in hand, to take back */
typedef struct { dtrk_t d[NDR]; ptk_t b; ptk_t p; btk_t k; uint8_t ver[NVE], pat, line, fix, seq_on; int8_t e; } keep_t;      /* e: the engine cleared, -1 a take */
static keep_t kp_rec, kp_clr;
static uint8_t kp_ok;                        /* 1: a take can be undone */
static void keep(keep_t *q, int e)
{
    for (int t = 0; t < NDR; t++) q->d[t] = dpat[dr_next][t];
    bass_notes(&q->b); q->p = ptk; q->k = btk;
    for (int i = 0; i < NVE; i++) q->ver[i] = ver_next[i];
    q->pat = dr_next; q->line = bass_pend[0]; q->fix = bu_fix; q->seq_on = st.seq_on; q->e = (int8_t)e;
}
static void keep_back(const keep_t *q)
{
    if (q->e < 0 || q->e == E_DRUM) for (int t = 0; t < NDR; t++) dpat[q->pat][t] = q->d[t];
    if (q->e < 0 || q->e == E_BASS) {
        vbs[q->ver[V_BASS]] = q->line;
        if (q->line >= NBASSL) { bul[q->line - NBASSL] = q->b; bu_fix = q->fix; }
        if (ver_next[V_BASS] == q->ver[V_BASS]) { bass_pend[0] = q->line; if (!st.playing) bass_sel[0] = q->line; }
    }
    if (q->e < 0 || q->e == E_PAD) { ptkv[q->ver[V_PAD]] = q->p; st.seq_on = q->seq_on; ptk_new = 1; }
    if (q->e < 0 || q->e == E_BREAK) btkv[q->ver[V_BREAK]] = q->k;
}

static void pad_before(void)                 /* a take of the pads begins: LIVE can take it back too */
{
    keep(&kp_rec, -1); kp_ok = 1;
    for (int i = 0; i < NLOOP; i++) undo_loop[i] = loop[i];
    undo_n = loop_n; undo_ok = 1;
}

static int8_t midi_bs = BU_NONE;             /* the bass note held over MIDI */
static uint8_t midi_ch; static uint32_t midi_ms;      /* the last channel heard */
static void step_notes(int e, uint32_t keys, uint32_t down)      /* the black keys while the white ones are steps: eleven notes up the scale (BREAK: slices). With
                                              * a step held it takes that note; alone, the note is heard and the next steps get it */
{
    static int8_t key = -1;
    for (int j = 0; j < 11; j++) {
        if (!(down >> BK[j] & 1u)) continue;
        if (e == E_BREAK) last.slice = (uint8_t)j;
        else if (e == E_BASS) last.note = (int8_t)sc_semi(j);
        if (dru.step >= 0) {
            dru.used = 1;
            if (e == E_BREAK) bt_put(dru.step, j, bt_run(dru.step), btk.c[dru.step] & 0xFFC0u);
            else { ptk_t *u = bass_own(); const int i = u ? bl_at(u, dru.step) : -1; if (i >= 0) u->e[i].key = BKEY(last.note, BFLAG(u->e[i].key)); }
        }
        if (dru.step < 0 || !st.playing) {
            key = (int8_t)j;
            if (e == E_BREAK) st.slice = (int8_t)j;
            else if (dru.step < 0) bass_play(last.note, 0);
            else { bs_hfl = 0; bs_hand = last.note; }
        }
        if (e == E_BASS) app_say(NOTE12[(last.note + sc_root + 26) % 12], "");
        else { char v[8]; num(v, j + 1); app_say("SLICE", v); }
    }
    if (key >= 0 && !(keys >> BK[key] & 1u)) {
        key = -1;
        if (e == E_BREAK) st.slice = -1; else pt_let(E_BASS);
    }
}
static void drum_play(uint32_t dn, int hard)     /* the first eight white keys: the sounds; REC writes them */
{
    for (int k = 0; k < NDR; k++)
        if (dn >> WK[k] & 1u) {
            dru.trk = (uint8_t)k; dr_hit[k] = hard ? 2 : 1;
            if (st.rec && st.playing) dr_write(k, hard);
        }
}
/* ---- SEQ: four versions of each engine's sequence, and what each is like ---- */
static void ver_pick(int e, int v)           /* it sounds from the next bar; stopped, at once */
{
    ver_next[e] = (uint8_t)v;
    if (e == E_DRUM) dr_next = vdr[v];
    if (e == E_BASS) { bass_pend[0] = vbs[v]; if (!st.playing) bass_sel[0] = vbs[v]; }
    if (!st.playing) ver[e] = (uint8_t)v;
    dru.step = -1;
}
static int ver_shared(const uint8_t *w, int but, uint8_t x) { for (int v = 0; v < NVER; v++) if (v != but && w[v] == x) return 1; return 0; }
static void ver_copy(int e, int to)          /* the one in hand onto another */
{
    const int from = ver_next[e];
    char t[8] = {(char)('A' + from), '>', (char)('A' + to), 0};
    if (from == to) return;
    if (e == E_BREAK) btkv[to] = btkv[from];
    else if (e == E_PAD) { ptkv[to] = ptkv[from]; for (int i = 0; i < PT_EV; i++) mt_salt[to][i] = mt_salt[from][i]; }
    else if (e == E_DRUM) {
        uint8_t x = vdr[to];
        for (int i = NDPAT - 1; i >= 0 && ver_shared(vdr, to, x); i--) x = (uint8_t)i;       /* a pattern no other version has */
        for (int k = 0; k < NDR; k++) dpat[x][k] = dpat[vdr[from]][k];
        vdr[to] = x;
    } else {
        int x = vbs[to];
        if (x < (int)NBASSL || ver_shared(vbs, to, (uint8_t)x)) { x = 0; while (x < NBU && !bu_empty(x)) x++; x += NBASSL; }
        if (x >= (int)NBASSX) { app_say("4 LINES IN USE", ""); return; }
        static ptk_t u;
        const uint32_t was = bass_pend[0] % NBASSX;
        bass_notes(&u);
        bul[x - (int)NBASSL] = u; vbs[to] = (uint8_t)x; bl_fix_set((uint32_t)x, bl_fix(was));
    }
    vset[e][to] = vset[e][from];
    app_say("COPY", t);
}
static int seq_is_on(int e) { return e == E_BREAK ? !btk.only : e == E_PAD ? st.seq_on : e == E_BASS ? bs_seq : !(lv_mute >> LM_DRUM & 1u); }
static void live_mute(int i, int wait);
static void seq_toggle(int e)
{
    if (e == E_BREAK) { btk.only ^= 1u; app_say(btk.only ? "SLICES ONLY" : "LOOP + SLICES", ""); return; }
    if (e == E_PAD) st.seq_on = !st.seq_on; else if (e == E_BASS) bs_seq ^= 1u; else live_mute(LM_DRUM, 0);
    app_say(EN[e], seq_is_on(e) ? "ON" : "OFF");
}
static SMALL void len_turn(int e, int32_t d)
{
    char v[8];
    if (e != E_DRUM) { bars_turn(e, d); return; }
    const uint8_t n = (uint8_t)clamp((int32_t)eng_len(e) + (d > 0 ? 1 : -1), 1, 32);
    if (ui.page == PG_SEQ) { for (int t = 0; t < NDR; t++) dpat[dr_next][t].len = n; } else dpat[dr_next][dru.trk].len = n;
    num(v, n);
    app_say("STEPS", v);
}
static void scale_turn(int32_t d) { sc_type = (uint8_t)((sc_type + NSCALE + (d > 0 ? 1 : -1)) % NSCALE); cur_chord = -1; menu_open(MN_SCALE, sc_type); }
static void root_turn(int32_t d) { sc_root = (uint8_t)((sc_root + 12 + (d > 0 ? 1 : -1)) % 12); cur_chord = -1; app_say("KEY", NOTE12[(sc_root + 2) % 12]); }
static void tempo_turn(int32_t d)
{
    if (ck_on) { app_say("MIDI CLOCK SETS TEMPO", ""); return; }
    st.bpm = (float)clamp((int32_t)(st.bpm + 0.5f) + d, 80, 220); app_say("TEMPO", "");
}
static void seq_keys(uint32_t down)          /* white: a row of A B C D an engine. Black: 1-4 all of them, 5-8 copy, 9 on / off, 10 the keys, 11 as it was */
{
    static const char *const VN[NVER] = {"A", "B", "C", "D"};
    const int e = ui.seq_to;
    for (int k = 0; k < 16; k++)
        if (down >> WK[k] & 1u) { ui.seq_to = (uint8_t)(k >> 2); ver_pick(k >> 2, k & 3); app_say(EN[k >> 2], VN[k & 3]); }
    for (int k = 0; k < 11; k++) {
        if (!(down >> BK[k] & 1u)) continue;
        if (k < 4) { for (int i = 0; i < NENG; i++) ver_pick(i, k); app_say("ALL", VN[k]); }
        else if (k < 8) ver_copy(e, k - 4);
        else if (k == 8) seq_toggle(e);
        else if (k == 9) { eng_steps ^= (uint8_t)(1u << e); app_say(EN[e], eng_steps >> e & 1u ? "STEPS" : "PLAY"); }
        else { VS(e).tr = 0; VS(e).rate = 0; app_say(EN[e], "RESET"); }
    }
}
static const char *const MSN[NMS] = {"CLOCK", "PLAY/STOP", "OFFSET", "NOTES", "LOOPS", "SYNTH", "BASS", "DRUMS"};
static void midi_knobs(int alt, int32_t d1, int32_t d2, int32_t d3, int32_t d4)
{
    const int32_t d[4] = {d1, d2, d3, d4};
    for (int i = 0; i < 4; i++) {
        const int k = i + 4 * alt;
        if (!d[i]) continue;
        const uint8_t was = mset[k];
        mset[k] = (uint8_t)clamp((int32_t)was + (MSX[k] <= 2 ? (d[i] > 0 ? 1 : -1) : d[i]), 0, MSX[k]);
        if (mset[k] == was) continue;
        glob_new = 1;
        if (k == MS_CLOCK) ck_lost();
    }
}
static void snap_turn(int32_t d) { static const char *const N[3] = {"OFF", "1/16", "1/8"}; brk_snap = (uint8_t)clamp((int32_t)brk_snap + (d > 0 ? 1 : -1), 0, 2); app_say("SNAP", N[brk_snap]); }
static void bass_grid(int32_t d) { VS(V_BASS).rate = (uint8_t)clamp((int32_t)VS(V_BASS).rate + (d > 0 ? 1 : -1), 0, 3); app_say("NOTES GO", QBN[VS(V_BASS).rate]); }
static SMALL void tr_turn(int e, int32_t d)  /* a version's pitch: semitones for the loop, notes of the scale for the others */
{
    char v[8];
    const int32_t t = clamp(VS(e).tr + (d > 0 ? 1 : -1), -12, 12);
    VS(e).tr = (int8_t)t; v[0] = t < 0 ? '-' : '+'; num(v + 1, t < 0 ? -t : t); app_say("PITCH", v);
    cur_chord = e == E_PAD ? -1 : cur_chord;
}
static SMALL void seq_knobs(int alt, int32_t d1, int32_t d2, int32_t d3, int32_t d4)
{
    const int e = ui.seq_to;
    if (alt) {
        knob(d1, &dr_swing, "SWING");
        if (d2 && (d2 > 0) != seq_is_on(e)) seq_toggle(e);
        if (d3) scale_turn(d3);
        if (d4) root_turn(d4);
        return;
    }
    if (d1) len_turn(e, d1);
    if (d2 && e == E_BREAK) snap_turn(d2);
    else if (d2 && e == E_PAD) { VS(e).rate = (uint8_t)clamp((int32_t)VS(e).rate + (d2 > 0 ? 1 : -1), 0, 3); app_say("SOUNDS GO", QTN[VS(e).rate]); }
    else if (d2 && e == E_BASS) bass_grid(d2);
    else if (d2) { VS(e).rate = (uint8_t)clamp((int32_t)VS(e).rate + (d2 > 0 ? 1 : -1), 0, 5); app_say("STEP", RN[VS(e).rate]); }
    if (d3) tr_turn(e, d3);
    if (d4) tempo_turn(d4);
}
static void eng_clear(int e)                 /* SEL + REC; again: what was there comes back */
{
    static uint8_t trk, armed;
    if (e == E_PAD || e == E_BASS) { pt_clear(e); return; }
    if (armed && kp_clr.e == e && (e != E_DRUM || trk == dru.trk)) {
        int any = 0;
        if (e == E_DRUM) any = dpat[dr_next][dru.trk].on != 0u; else if (e == E_PAD) any = pt_count(E_PAD); else for (int k = 0; k < BT_N; k++) any |= btk.c[k] != 0;
        const int same = kp_clr.ver[e] == ver_next[e];
        if (!any && same) { armed = 0; keep_back(&kp_clr); app_say("CLEAR", "UNDONE"); return; }
    }
    keep(&kp_clr, e); trk = dru.trk; armed = 1;
    if (e == E_BREAK) for (int i = 0; i < BT_N; i++) btk.c[i] = 0;
    else dr_clear(&dpat[dr_next][dru.trk], ~0u);
    app_say(e == E_DRUM ? DRN[dru.trk] : EN[e], "CLEAR");
}
/* ---- LIVE: white keys 1-4 the channels, 5-12 the drums' tracks, 13-16 the layers, or with SEL the build-ups and the cut; black keys the one-shots ---- */
static void lay_mute(int i)                  /* one layer, at once. One at 0 comes in at a middling level */
{
    if (!ly_v[i]) { ly_v[i] = 45; ly_mute &= (uint8_t)~(1u << i); } else ly_mute ^= (uint8_t)(1u << i);
    app_say(LYN[i], ly_mute >> i & 1u ? "OFF" : "ON");
}
static void live_mute(int i, int wait)       /* a channel; with SEL, at the bar line */
{
    uint8_t b = (uint8_t)(1u << i);
    if (wait && st.playing) { lv_next = (uint8_t)((lv_next & ~b) | (~lv_mute & b)); lv_wait ^= b; }
    else { lv_wait &= (uint8_t)~b; lv_mute ^= b; }
}
static void shot_keys(uint32_t down)
{
    for (uint32_t k = 0; k < NSHOTS; k++)
        if (down >> BK[k] & 1u) { st.shot = (int8_t)k; app_say(SHOTS[k].name, ""); }
}
static void lay_keys(uint32_t down, int sel)       /* ENV: white 1-4 which, with SEL as it was made; 13-16 mute, as on LIVE */
{
    for (int k = 0; k < NLY; k++) {
        if (down >> WK[k] & 1u) { ui.lay = (uint8_t)k; if (sel) { ly_reset(k); app_say(LYN[k], "RESET"); } }
        if (down >> WK[12 + k] & 1u) lay_mute(k);
    }
    shot_keys(down);
}
/* ---- the samples (ARP): the black keys choose one and play it, the white ones play it at the notes of the scale (D: as it is) ---- */
static const char *const SMN[2][4] = {{"LEVEL", "TUNE", "LENGTH", "FILTER"}, {"REVERB", "DELAY", "DRIVE", "CHORUS"}};
static void smp_keys(uint32_t down, int sel)
{
    for (uint32_t k = 0; k < NSHOTS; k++) {
        if (!(down >> BK[k] & 1u)) continue;
        ui.smp = (uint8_t)k;
        if (sel) { smp_reset((int)k); app_say(SHOTS[k].name, "RESET"); }
        else { st.shot = (int8_t)k; app_say(SHOTS[k].name, ""); }
    }
    for (int w = 0; w < 16; w++)
        if (down >> WK[w] & 1u) { shot_tr = (int8_t)sc_semi(w - 5); shot_again = 1; st.shot = (int8_t)ui.smp; }
}
static void live_keys(uint32_t keys, uint32_t down, int sel)
{
    for (int k = 0; k < 16; k++) {
        if (!(down >> WK[k] & 1u)) continue;
        if (k < 4) live_mute(k, sel);
        else if (k < 12) {
            uint8_t b = (uint8_t)(1u << (k - 4));
            if (sel && st.playing) { lv_dnext = (uint8_t)((lv_dnext & ~b) | (~dr_mute & b)); lv_dwait ^= b; }
            else { lv_dwait &= (uint8_t)~b; dr_mute ^= b; }
        } else if (!sel) lay_mute(k - 12);
        else if (k < 15) {
            uint8_t kind = (uint8_t)(k - 11);
            if (!st.playing) app_say("PLAY FIRST", "");
            else if (bd_req == kind) bd_req = 0;
            else if (bd_on == kind) { bd_on = 0; bd_p = 0.0f; }      /* again: called off */
            else bd_req = kind;
        }
    }
    if (!(keys >> WK[15] & 1u)) lv_cut = 0; else if (sel && down >> WK[15] & 1u) lv_cut = 1;      /* SEL may go first */
    shot_keys(down);
}

#include "songs.h"
#include "proj.h"
static void song_stop(void) { app_panic(); midi_bs = BU_NONE; ck_join = ck_lock = 0; ck_nudge = 1.0f; if (st.scn_next != st.scn) scene_enter(st.scn_next, 1); }
static void song_start(void)                 /* a clock from outside that is going: at its next bar, with it */
{
    if (ck_on && ck_run) { ck_join = !ck_join; app_say(ck_join ? "WAITING FOR THE BAR" : "CANCELLED", ""); }
    else { ck_from = (uint64_t)song_home() << 36; st.restart = 1; st.playing = 1; }
}
static void midi_poll(void)                  /* what came in: the clock, and notes for the engines, each on its channel */
{
    static int32_t held = -1, held_bs = -1, held_br = -1;
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        const uint32_t s = pkt >> 8 & 0xFFu, sta = s & 0xF0u, ch = (s & 15u) + 1u, n = pkt >> 16 & 127u, vel = pkt >> 24 & 127u;
        if (s >= 0xF0u) {
            if (mset[MS_CLOCK] != CK_FOLLOW) continue;
            if (s == 0xF8u) ck_tick(CK_STAMP());
            else if (s == 0xF2u) { if (!ck_run) ck_n = (n | vel << 7) * 6u; }
            else if (s == 0xFAu || s == 0xFBu) {
                if (s == 0xFAu) ck_n = 0;
                ck_run = 1; ck_join = 0; ck_arm = mset[MS_TRANS];
            } else if (s == 0xFCu) {
                ck_run = ck_arm = ck_join = 0;
                if (mset[MS_TRANS] && st.playing) song_stop();
            }
            continue;
        }
        if (sta != 0x90u && sta != 0x80u) continue;
        midi_ch = (uint8_t)ch; midi_ms = plat_ms();
        if (!mset[MS_NOTES]) continue;
        int e = -1;
        for (int i = 0; i < NENG; i++) if (mset[MS_BREAK + i] == ch) { e = i; break; }
        for (int i = 0; i < NENG && e < 0; i++) if (mset[MS_BREAK + i] == CH_ALL) e = i;
        const int on = sta == 0x90u && vel;
        if (e == E_DRUM && on) {             /* the usual notes */
            static const uint8_t GM[16][2] = {{35, DR_BD}, {36, DR_BD}, {37, DR_PC}, {38, DR_SD}, {39, DR_CP}, {40, DR_SD}, {41, DR_TM}, {42, DR_CH},
                                              {43, DR_TM}, {44, DR_CH}, {45, DR_TM}, {46, DR_OH}, {47, DR_TM}, {49, DR_CY}, {51, DR_CY}, {56, DR_PC}};
            for (int i = 0; i < 16; i++)
                if (GM[i][0] == n) { dr_hit[GM[i][1]] = vel > 95u ? 2 : 1; if (st.rec && st.playing) dr_write(GM[i][1], vel > 95u); }
        } else if (e == E_BASS && on) {
            int v = (int)n - 38 - sc_root;
            while (v < -24) v += 12;
            while (v > 24) v -= 12;
            midi_bs = (int8_t)v; held_bs = (int32_t)n;
            bass_play(v, vel > 95u ? BF_ACC : 0u);
        } else if (e == E_BASS && (int32_t)n == held_bs) { held_bs = -1; midi_bs = BU_NONE; pt_let(E_BASS); }
        else if (e == E_BREAK && on) {
            st.slice = (int8_t)((n + 12u) & 15u); last.slice = (uint8_t)st.slice; held_br = (int32_t)n;      /* 36, the first */
        } else if (e == E_BREAK && (int32_t)n == held_br) { held_br = -1; if (!ui.hold) st.slice = -1; }
        else if (e == E_PAD && on) {         /* a note is a chord on it, its type the scene's; one from outside the scale is the next one down, sharp */
            const int32_t type = scene[0].ltype, m = (int32_t)n - scale_note(0), dg = sc_deg(m), ac = m != sc_semi(dg);
            int32_t deg = dg;
            while (deg < 0) deg += 7;
            while (deg > 20) deg -= 7;
            held = (int32_t)n;
            { pr_add = 0; pad_play(deg | type << 8 | (ac ? CH_SHARP : 0)); }
        } else if (e == E_PAD && (int32_t)n == held) { held = -1; if (!ui.hold) pt_let(E_PAD); }
    }
    if (dl.n && plat_ms() - dl.ms > 500u) { const int on = ck_on; ck_lost(); if (on && st.playing) app_say("CLOCK LOST: GOING ON", ""); }
}

static int32_t bass_key(int i) { return 26 + (scale_note(0) - 26) % 12 + 12 * bass_oct + sc_semi(i - 5); }      /* the note of a white key */
static SMALL void input_run(void)
{
    midi_poll();
    uint32_t keys = plat_keys(), btn = plat_buttons(), down = btn & ~ui.btn;
    int32_t ds = plat_enc(EN_SELECT), da = plat_enc(EN_ALGO), dp = plat_enc(EN_PRESET);
    int32_t d1 = plat_enc(EN_K1), d2 = plat_enc(EN_K2), d3 = plat_enc(EN_K3), d4 = plat_enc(EN_K4);

    const int sel = btn >> B_SEL & 1u, eng = eng_of(ui.page);
    if (proj_input(keys, btn, down, dp)) return;
    if (ui.page == PG_GLO) {                 /* GLO, the legend: a control touched is told about, and does nothing */
        const uint32_t kd = keys & ~ui.keys;
        const int32_t en[7] = {ds, da, dp, d1, d2, d3, d4};
        for (int i = 0; i < 14; i++) if ((down >> i & 1u) && i != B_GLO) { ui.leg = (uint8_t)i; ui.help = 0; }
        for (int i = 0; i < 7; i++) if (en[i]) { ui.leg = (uint8_t)(LG_SELECT + i); ui.help = 0; }
        for (int i = 0; i < 16; i++) if (kd >> WK[i] & 1u) { ui.leg = LG_WHITE; ui.help = 0; }
        for (int i = 0; i < 11; i++) if (kd >> BK[i] & 1u) { ui.leg = LG_BLACK; ui.help = 0; }
        if (down >> B_GLO & 1u) { if (!ui.help) ui.help = 1; else page(ui.home); }
        ui.keys = keys; ui.btn = btn;
        plat_leds(btn | (ui.leg < 14 ? 1u << ui.leg : 0u) | 1u << B_GLO | (st.playing ? 1u << B_PLAY : 0u), keys);
        return;
    }
    {                                        /* SEL tapped alone: the second set of knobs stays, until the next tap */
        static uint8_t used;
        if (down & 1u << B_SEL) used = 0;
        if (sel && ((down & ~(1u << B_SEL)) || d1 || d2 || d3 || d4 || ds || da || dp || (keys & ~ui.keys) || br_key >= 0)) used = 1;
        if ((ui.btn >> B_SEL & 1u) && !sel && !used && ui.page != PG_GLO) { ui.alt ^= 1u; app_say(ui.alt ? "KNOBS: 2ND SET" : "KNOBS: 1ST SET", ""); }
    }
    const int alt = sel || ui.alt, hm = eng_of(ui.home) >= 0 ? eng_of(ui.home) : E_BREAK;
    /* the engine the keys and PRESETS work on: the page's own, or the one LFO or EQ show */
    const int pe = eng >= 0 ? eng : ui.page == PG_LFO ? ui.mod_to
                 : ui.page == PG_EQ && ui.eq_to != FX_ALL && ui.eq_to != T_SHOT ? (ui.eq_to == T_DRUM ? E_DRUM : ui.eq_to) : hm;
    /* on an engine's page: ALGORITHM is its variation (shuffle, chord type, sound, swing), SELECT the length of its steps */
    if ((da || dp || ds) && ui.page == PG_SMP) {      /* the samples' page: SELECT, PRESETS and ALGORITHM walk the list */
        const int32_t d = da + dp + ds;
        ui.smp = (uint8_t)((ui.smp + NSHOTS + (d > 0 ? 1u : NSHOTS - 1u)) % NSHOTS);
        da = dp = ds = 0;
    }
    if ((da || dp || ds) && ui.page == PG_LAY) {      /* the layers': the three of them choose one */
        ui.lay = (uint8_t)((ui.lay + NLY + (da + dp + ds > 0 ? 1 : -1)) % NLY);
        da = dp = ds = 0;
    }
    if (ui.page == PG_MIDI) { midi_knobs(alt, d1, d2, d3, d4); da = dp = ds = d1 = d2 = d3 = d4 = 0; }
    if (da && ui.page == PG_SEQ) root_turn(da);
    else if (da && eng == E_DRUM) knob(da, &dr_swing, "SWING");
    else if (da && eng == E_BASS && sel) bass_grid(da);      /* SEL + ALGORITHM: where the notes go */
    else if (da && eng == E_BASS) {
        bs_snd = (uint8_t)((bs_snd + (da > 0 ? 1 : NBS - 1)) % NBS);
        menu_open(MN_SOUND, bs_snd);
    } else if (da && eng == E_PAD && sel) {                 /* SEL + ALGORITHM: the grid what is played goes to */
        VS(V_PAD).rate = (uint8_t)clamp((int32_t)VS(V_PAD).rate + (da > 0 ? 1 : -1), 0, 3);
        app_say("SOUNDS GO", QTN[VS(V_PAD).rate]);
    } else if (da && eng == E_PAD) {
        const int32_t t = (scene[0].ltype + NCHTYPES + (da > 0 ? 1 : -1)) % NCHTYPES;
        scene[0].ltype = (uint8_t)t;
        last.chord = (last.chord & (255 | CH_SHARP | CH_FLAT)) | t << 8;
        if (st.audition >= 0 && (st.audition >> 8 & 31) != CH_FREE) pad_play((st.audition & (255 | CH_SHARP | CH_FLAT)) | t << 8);
        pad_free = 0;
        menu_open(MN_TYPE, (uint32_t)t);
    } else if (da && eng == E_BREAK && br_key >= 0 && !eng_stepping()) brk_knobs(0, 0, 0, 0, da);
    else if (da && eng == E_BREAK) snap_turn(da);
    else if (da) {
        st.vary = (uint8_t)clamp((int32_t)st.vary + 5 * da, 0, 100);
        char t[8];
        num(t, st.vary);
        app_say("CHAOS", t);
    }
    int oct = (down >> B_OCTUP & 1u) - (down >> B_OCTDN & 1u);
    if (oct && eng_stepping()) {         /* the keys are steps: OCT picks the bar they show */
        const int most = eng == E_DRUM ? 1 : eng_len(eng) / 16 - 1;
        dru.bar = (uint8_t)clamp((int32_t)dru.bar + oct, 0, most);
        char t[4]; num(t, dru.bar + 1); app_say("BAR", t);
    } else if (oct && (btn >> B_SEL & 1u)) {    /* SEL + OCT: the chords a semitone up (+) or down (-); again: natural */
        acc = (int8_t)(oct > 0 ? (acc > 0 ? 0 : 1) : (acc < 0 ? 0 : -1));
        app_say(acc > 0 ? "SHARP #" : acc < 0 ? "FLAT b" : "NATURAL", "");
    } else if (oct && ui.page == PG_BASS) {         /* in BASS the octave keys move the bass */
        bass_oct = (int8_t)clamp(bass_oct + oct, -1, 1);
        app_say("BASS OCTAVE", bass_oct > 0 ? "+1" : bass_oct < 0 ? "-1" : "0");
    } else if (oct) {
        st.oct = (int8_t)clamp(st.oct + oct, -1, 1);
        cur_chord = -1;                                  /* what is sounding moves too */
        app_say("SYNTH OCTAVE", st.oct > 0 ? "+1" : st.oct < 0 ? "-1" : "0");
    }
    if (down & 1u << B_REC) {                /* REC: the loop on / off. SEL + REC: on an engine its steps go, elsewhere the loop's length, 2 / 4 / 8 / 16 bars */
        if (sel && (eng >= 0 || ui.page == PG_SEQ)) {
            eng_clear(eng >= 0 ? eng : ui.seq_to);
        } else if (btn >> B_SEL & 1u) {
            if (st.rec || rec_arm) app_say("STOP FIRST", "");
            else {
                loop_bars = (uint8_t)(loop_bars >= 16 ? 2 : loop_bars * 2);
                char t[16] = "";
                num(t, loop_bars);
                cat(t, " BARS");
                app_say("LOOP", t);
            }
        } else if (pt_rec || ((eng == E_PAD || eng == E_BASS) && !st.rec && !rec_arm)) {
            pt_press(eng == E_BASS ? E_BASS : E_PAD);      /* PADS, BASS: a new loop, from its first note until REC again */
        } else if (st.rec || rec_arm) {
            st.rec = rec_arm = 0;
            app_say("REC OFF", "");
        } else {
            arm_bar = -1;
            keep(&kp_rec, -1); kp_ok = 1;
            for (int t = 0; t < NDR; t++) dr_was[t] = dpat[dr_next][t];
            dr_was_p = dr_next; dru.undo = 1;
            rec_click = !st.playing;         /* from silence, the count-in is heard; over the music, only seen */
            if (!st.playing && !ck_join) song_start();
            rec_arm = 1;
            ui.msg_until = 0;
        }
    }
    /* ARP: the samples, and back. SEL + ARP: what holds or takes back on this page */
    if ((down & 1u << B_ARP) && !sel) page(ui.page == PG_SMP ? ui.home : PG_SMP);
    else if ((down & 1u << B_ARP) && ui.page == PG_DRUM) { /* DRUMS: the pattern before the new one */
        if (dru.undo) for (int t = 0; t < NDR; t++) { dtrk_t x = dpat[dr_was_p][t]; dpat[dr_was_p][t] = dr_was[t]; dr_was[t] = x; }
        app_say(dru.undo ? "PATTERN BACK" : "NOTHING TO UNDO", "");
    } else if ((down & 1u << B_ARP) && (eng == E_PAD || eng == E_BASS)) {
        pt_swap(eng);
    } else if ((down & 1u << B_ARP) && (ui.page == PG_LIVE || ui.page == PG_SMP)) {     /* LIVE: undo the last take, then empty the loop */
        st.rec = rec_arm = 0;
        if (undo_ok) {
            for (int i = 0; i < NLOOP; i++) loop[i] = undo_loop[i];
            loop_n = undo_n;
            undo_ok = 0;
            if (kp_ok) keep_back(&kp_rec);
            kp_ok = 0;
            app_say("TAKE UNDONE", "");
        } else {
            loop_clear();
            app_say("LOOP CLEARED", "");
        }
    } else if (down & 1u << B_ARP) {         /* a chord or a slice stays on after its key */
        ui.hold = !ui.hold;
        if (!ui.hold) st.audition = st.slice = -1;
        app_say(ui.hold ? "HOLD ON" : "HOLD OFF", "");
    }
    if (down & 1u << B_HOME)                 /* LIVE, DRUMS, BREAK, PAD, BASS (SEL + HOME: LIVE at once); from another page, back to the last one */
        page(sel ? PG_LIVE : ui.page == PG_LIVE ? PG_DRUM : ui.page == PG_DRUM ? PG_BREAK : ui.page == PG_BREAK ? PG_PAD
             : ui.page == PG_PAD ? PG_BASS : ui.page == PG_BASS ? PG_LIVE : ui.home);
    if (down & 1u << B_SEQ)                  /* the sequences' page, and back. SEL + SEQ: MIDI */
        page(sel ? (ui.page == PG_MIDI ? ui.home : PG_MIDI) : ui.page == PG_SEQ || ui.page == PG_MIDI ? ui.home : PG_SEQ);
    if ((down & 1u << B_EDIT) && sel) {      /* SEL + EDIT: the white keys play the engine, or are its steps */
        const int e = eng >= 0 ? eng : ui.page == PG_SEQ ? ui.seq_to : eng_of(ui.home);
        if (e == E_PAD) pad_mode_turn();
        else if (e >= 0) {
            eng_steps ^= (uint8_t)(1u << e);
            dru.step = -1; dru.bar = 0; st.slice = -1; bs_hand = BU_NONE;
            if (!ui.hold) st.audition = -1;
            keys = plat_keys(); ui.keys = keys;
            app_say(eng_steps >> e & 1u ? "KEYS: STEPS" : "KEYS: PLAY", "");
        }
    }
    if (down & 1u << B_FX) page(ui.page == PG_FX ? ui.home : PG_FX);
    if (down & 1u << B_GLO) { ui.help = 0; ui.leg = LG_MAP; page(PG_GLO); }      /* the legend; again: the machine's figures; then out */
    if ((down & 1u << B_EDIT) && !sel) page(ui.page == PG_MIX ? PG_EQ : ui.page == PG_EQ ? ui.home : PG_MIX);     /* the mixer, the equalizer, out */
    if (down & 1u << B_ENV) page(ui.page == PG_LAY ? ui.home : PG_LAY);      /* the layers; the engines' envelopes are with their LFO */
    if (down & 1u << B_LFO) page(ui.page == PG_LFO ? ui.home : PG_LFO);
    /* BREAK or PAD: EDIT and GLO keep the keys, SELECT and PRESETS of the one you came from */
    int pad_mode = pe == E_PAD;
    if (dp && (ui.page == PG_SEQ || (sel && (eng == E_PAD || eng == E_BASS)))) {      /* the scale, for the pads and the bass */
        scale_turn(dp);
    } else if (dp) {
        if (pe == E_DRUM && ui.page != PG_LIVE) {            /* the pattern: it waits for the next bar */
            dr_next = (uint8_t)((dr_next + (dp > 0 ? 1u : NDPAT - 1u)) % NDPAT);
            vdr[ver_next[V_DRUM]] = dr_next;
            menu_open(MN_DRUM, dr_next);
        } else if (pe == E_BASS && ui.page != PG_BASS) {           /* the bass's sound */
            bs_snd = (uint8_t)((bs_snd + (dp > 0 ? 1u : NBS - 1u)) % NBS);
            menu_open(MN_SOUND, bs_snd);
        } else if (ui.page == PG_BASS) {                            /* the bass line, of this break */
            uint32_t i = (bass_pend[0] + (dp > 0 ? 1u : NBASSX - 1u)) % NBASSX;
            bass_pend[0] = vbs[ver_next[V_BASS]] = (uint8_t)i;
            if (!st.playing) bass_sel[0] = (uint8_t)i;      /* playing: it waits for the next bar */
            menu_open(MN_BASS, i);
        } else if (pad_mode) {       /* the pad sound */
            const uint32_t cur = (st.pad + NPRE + (dp > 0 ? 1u : NPRE - 1u)) % NPRE;
            st.pad = (uint8_t)cur;
            cur_chord = -1;                                  /* what is sounding moves to the new one */
            shape_reset();                                   /* each pad starts as it is */
            menu_open(MN_PAD, cur);
        } else
            scene_step(dp);
    }
    if ((down & 1u << B_PLAY) && (btn >> B_SEL & 1u) && ui.page == PG_DRUM) {      /* DRUMS: SEL + PLAY, a new pattern in this slot */
        for (int t = 0; t < NDR; t++) dr_was[t] = dpat[dr_next][t];
        dr_was_p = dr_next; dru.undo = 1;
        dr_rs ^= plat_ms() | 1u; if (!dr_rs) dr_rs = 1u;
        dr_regen(dpat[dr_next], dr_next == 4 || dr_next == 5 || dr_next == 6);
        app_say("NEW PATTERN", "");
    } else if ((down & 1u << B_PLAY) && (btn >> B_SEL & 1u) && ui.page == PG_PAD) {
        pad_dream();
    } else if ((down & 1u << B_PLAY) && (btn >> B_SEL & 1u) && ui.page == PG_BASS) {
        bass_dream();
    } else if (down & 1u << B_PLAY) {
        if (st.playing) song_stop();
        else { if (ck_join) rec_arm = 0; song_start(); }
    }

    if (!eng_stepping()) dru.step = -1;
    if (pe != E_BASS || ui.page == PG_FX || ui.page == PG_LIVE || ui.page == PG_MIX || ui.page == PG_SEQ || ui.page == PG_SMP || ui.page == PG_MIDI || ui.page == PG_LAY) bs_hand = midi_bs;
    dr_fill = ui.page == PG_DRUM && (keys >> BK[10] & 1u);
    if (pe != E_BREAK || eng_stepping() || ui.page == PG_LIVE || ui.page == PG_FX || ui.page == PG_SEQ || ui.page == PG_SMP || ui.page == PG_MIX || ui.page == PG_MIDI || ui.page == PG_LAY) hands_off();
    if (ui.page != PG_LIVE) lv_cut = 0;
    if (ui.page == PG_FX)
        fx_keys(keys);
    else if (ui.page == PG_SEQ) seq_keys(keys & ~ui.keys);
    else if (ui.page == PG_MIDI) { }
    else if (ui.page == PG_LAY) lay_keys(keys & ~ui.keys, sel);
    else if (ui.page == PG_SMP) smp_keys(keys & ~ui.keys, sel);
    else if (ui.page == PG_LIVE) live_keys(keys, keys & ~ui.keys, btn >> B_SEL & 1u);
    else if (ui.page == PG_MIX) {
        for (int i = 0; i < NLM; i++) if ((keys & ~ui.keys) >> WK[i] & 1u) live_mute(i, btn >> B_SEL & 1u);
        shot_keys(keys & ~ui.keys);
    }
    else if (ui.page == PG_DRUM) {
        uint32_t dn = keys & ~ui.keys;
        if (!(eng_steps >> E_DRUM & 1u)) {   /* KEYS: PLAY: the first eight white keys are the sounds, to play with the fingers */
            drum_play(dn, sel);
            for (int k = 0; k < 16; k++) dn &= ~(1u << WK[k]);
        }
        drum_keys(keys, dn, sel);
    } else if (eng_stepping()) {
        step_keys(eng, keys, keys & ~ui.keys, sel);
        step_notes(eng, keys, keys & ~ui.keys);
    } else if (ui.page == PG_BASS) bass_keys(keys, keys & ~ui.keys);
    else if (pe == E_BASS) { uint32_t w = 0; for (int i = 0; i < 16; i++) w |= 1u << WK[i]; bass_keys(keys & w, keys & ~ui.keys & w); shot_keys(keys & ~ui.keys); }
    else if (pe == E_DRUM) { drum_play(keys & ~ui.keys, sel); shot_keys(keys & ~ui.keys); }
    else if (pad_mode) pad_keys(keys, keys & ~ui.keys);
    else brk_keys(keys, keys & ~ui.keys);
    pad_tick();

    if (ds && ui.page == PG_LIVE) {                          /* SELECT: how long a build-up is */
        bd_bars = (uint8_t)(ds > 0 ? (bd_bars >= 8 ? 8 : bd_bars * 2) : (bd_bars <= 1 ? 1 : bd_bars / 2));
    } else if (ds && eng == E_BREAK && sel) {                /* SEL + SELECT on BREAK: a fill */
        if (!st.playing) app_say("PLAY FIRST", "");
        else {
            fill_req = (uint8_t)clamp((int32_t)fill_req + (ds > 0 ? 1 : -1), 0, NFILL);
            menu_open(MN_FILL, fill_req);
        }
    } else if (ds && sel && (eng == E_PAD || eng == E_BASS)) {      /* SEL + SELECT: the root */
        root_turn(ds);
    } else if (ds && eng >= 0) {                             /* the length of the steps, 1..32: each engine its own */
        len_turn(eng, ds);
    } else if (ds && ui.page == PG_SEQ) {
        ui.seq_to = (uint8_t)((ui.seq_to + NENG + (ds > 0 ? 1 : -1)) % NENG);
    } else if (ds && ui.page == PG_LFO) {     /* the engine */
        ui.mod_to = (uint8_t)((ui.mod_to + NENG + (ds > 0 ? 1 : -1)) % NENG);
        st.slice = -1; bs_hand = BU_NONE; if (!ui.hold) st.audition = -1;
    } else if (ds) {
        if (ui.page == PG_EQ)
            ui.eq_to = (uint8_t)((ui.eq_to + NT + 1 + (ds > 0 ? 1 : -1)) % (NT + 1));
        else if (ui.page == PG_FX) {
            ui.fx_to = (uint8_t)((ui.fx_to + NT + 1 + (ds > 0 ? 1 : -1)) % (NT + 1));
            fx_send();
        }
    }

    if (ui.page == PG_LAY) {
        const int32_t d[4] = {d1, d2, d3, d4};
        const knob_t *q = LYK[ui.lay][alt];
        for (int k = 0; k < 4; k++) if (d[k]) {
            knob(d[k], q[k].v, q[k].name);
            char t[8];
            if (!alt && k == 1 && ui.lay != LY_STEAM) { const int n = (int)ly_semi(ui.lay); t[0] = n < 0 ? '-' : '+'; num(t + 1, n < 0 ? -n : n); app_say("TUNE", t); }      /* in semitones */
            if (!alt && k == 3 && ui.lay == LY_PULSE) { num(t, (int32_t)ly_every()); cat(t, "/16"); app_say("A HIT EVERY", t); }
            if (alt && k == 2) { const int n = (int)*q[k].v - 50; num(t, (n < 0 ? -n : n) * 2); app_say(!n ? "PAN: MIDDLE" : n < 0 ? "PAN: LEFT" : "PAN: RIGHT", n ? t : ""); }
        }
    } else if (ui.page == PG_EQ) {
        const int32_t d[NEQ] = {d1, d2, d3};
        for (int k = 0; k < NEQ; k++)
            for (int i = 0; i < NT; i++)
                if (d[k] && (ui.eq_to == i || ui.eq_to == FX_ALL))
                    eq_v[i][k] = (uint8_t)clamp((int32_t)eq_v[i][k] + 2 * d[k], 0, 100);
        for (int i = 0; i < NT && d4; i++)
            if (ui.eq_to == i || ui.eq_to == FX_ALL) st.djf[i] = (uint8_t)clamp((int32_t)st.djf[i] + 5 * d4, 0, 100);
    } else if (ui.page == PG_FX && alt) {                    /* the second set: the channel itself */
        for (int i = 0; i < NT; i++) {
            if (ui.fx_to != i && ui.fx_to != FX_ALL) continue;
            if (d1) st.djf[i] = (uint8_t)clamp((int32_t)st.djf[i] + 5 * d1, 0, 100);
            if (d2) *CV[i] = (uint8_t)clamp((int32_t)*CV[i] + 2 * d2, 0, 100);
            if (d3) eq_v[i][EQ_LOW] = (uint8_t)clamp((int32_t)eq_v[i][EQ_LOW] + 2 * d3, 0, 100);
            if (d4) eq_v[i][EQ_HIGH] = (uint8_t)clamp((int32_t)eq_v[i][EQ_HIGH] + 2 * d4, 0, 100);
        }
    } else if (ui.page == PG_FX) {
        const int32_t d[NAM] = {d1, d2, d3, d4};
        for (int k = 0; k < NAM; k++)
            for (int i = 0; i < NT; i++)
                if (d[k] && (ui.fx_to == i || ui.fx_to == FX_ALL))
                    fx_am[i][k] = (uint8_t)clamp((int32_t)fx_am[i][k] + 2 * d[k], 0, 100);
    } else if (ui.page == PG_BREAK && br_key >= 0) {         /* a key held: its own loop; SEL: as it was */
        if (down >> B_SEL & 1u) { kset[br_key] = (keyset_t){2, 0, KM_LOOP, 0}; app_say("KEY RESET", ""); }
        else brk_knobs(d1, d2, d3, d4, 0);
    } else if (eng >= 0 && eng != E_DRUM && dru.step >= 0) {
        step_knobs(eng, d1, d2, d3, d4);
    } else if (eng >= 0 && eng != E_DRUM) {                  /* the engine's own knobs; SEL: four more */
        const int32_t d[4] = {d1, d2, d3, d4};
        for (int i = 0; i < 4; i++) {
            const knob_t *q = &EK[eng][alt][i];
            if (!d[i]) continue;
            if (!q->v) tr_turn(E_BREAK, d[i]);
            else if (q->v == &st.djf[T_BREAK]) dj_knob(d[i], T_BREAK, "FILTER");
            else knob(d[i], q->v, q->name);
        }
        if (eng == E_BASS && !alt && d3 && bs_snd == BS_SUB) app_say("SUB HAS NONE", "");
    } else if (ui.page == PG_LFO) {          /* the engine's movement; the second set, its envelope */
        const knob_t *q = MK[ui.mod_to][!alt];
        const int32_t d[4] = {d1, d2, d3, d4};
        for (int k = 0; k < 4; k++) knob(d[k], q[k].v, q[k].name);
    } else if (ui.page == PG_SMP) {          /* this sample's; the second set: the effects of them all */
        const int32_t d[4] = {d1, d2, d3, d4};
        static const uint8_t A[4] = {AM_REVERB, AM_DELAY, AM_DRIVE, AM_CHORUS};
        for (int k = 0; k < 4; k++) {
            if (!d[k]) continue;
            if (alt) knob(d[k], &fx_am[T_SHOT][A[k]], SMN[1][k]);
            else {
                volatile uint8_t *q = &smpp[ui.smp][k];
                *q = (uint8_t)clamp((int32_t)*q + (k == SP_LEVEL || k == SP_LEN ? 4 : 2) * d[k], 0, 100);
                char t[8]; num(t, *q); app_say(SMN[0][k], t);
            }
        }
    } else if (ui.page == PG_SEQ) {
        seq_knobs(alt, d1, d2, d3, d4);
    } else if (ui.page == PG_LIVE && alt) {                  /* the four levels */
        const int32_t d[4] = {d1, d2, d3, d4};
        for (int k = 0; k < 4; k++) knob(d[k], CV[k == 3 ? T_DRUM : k], EN[k]);
    } else if (ui.page == PG_LIVE) {
        if (d1) {
            lv_filt = (uint8_t)clamp((int32_t)lv_filt + 5 * d1, 0, 100);
            app_say("FILTER", lv_filt == 50 ? "OFF" : lv_filt < 50 ? "LOW" : "HIGH");
        }
        knob(d2, &st.space, "SPACE");
        knob(d3, &lv_echo, "ECHO");
        if (d4) tempo_turn(d4);
    } else if (ui.page == PG_MIX) {
        if (alt) { knob(d1, &shot_vol, ""); knob(d2, &main_vol, ""); knob(d3, &glue, ""); knob(d4, &ly_vol, ""); }
        else { knob(d1, &st.brk_vol, ""); knob(d2, &st.pad_vol, ""); knob(d3, &bass_vol, ""); knob(d4, &dr_vol, ""); }
    } else if (ui.page == PG_DRUM) {
        if (alt && dru.step < 0) {           /* all the drums */
            knob(d1, &dr_vol, "DRUMS");
            dj_knob(d2, T_DRUM, "ALL DRUMS:");
            knob(d3, &fx_am[T_DRUM][AM_REVERB], "REVERB");
        } else if (dru.step >= 0) {          /* a step held: K1 its accent, K4 its roll */
            dtrk_t *t = &dpat[dr_next][dru.trk];
            const uint32_t b = 1u << dru.step;
            if (d1) { t->acc = d1 > 0 ? t->acc | b : t->acc & ~b; dru.used = 1; app_say(d1 > 0 ? "ACCENT" : "SOFT", ""); }
            if (d4) {
                const int r = clamp(dr_roll(t, dru.step) + (d4 > 0 ? 1 : -1), 0, 3);
                char v[3] = {'X', (char)('1' + r), 0};
                dr_roll_set(t, dru.step, r); dru.used = 1; app_say("ROLL", v);
            }
            if (d2 || d3) dru.used = 1;
            d4 = 0;
        } else {                             /* the track */
            knob(d1, &dset[dru.trk].lvl, "LEVEL");
            knob(d2, &dset[dru.trk].tune, "TUNE");
            knob(d3, &dset[dru.trk].dec, "DECAY");
            if (d4) {                        /* this sound's own filter; the tempo is with SEL */
                const int v = clamp((int32_t)dset[dru.trk].flt + 5 * d4, 0, 100);
                dset[dru.trk].flt = (uint8_t)v;
                app_say(DRN[dru.trk], v == 50 ? "FILTER OFF" : v < 50 ? "LOW-PASS" : "HIGH-PASS");
            }
            d4 = 0;
        }
        if (d4) tempo_turn(d4);
    }
    ui.keys = keys;
    ui.btn = btn;

    uint32_t lit = btn | (st.playing || (ck_join && plat_ms() % 300u < 150u) ? 1u << B_PLAY : 0u), klit = keys;
    if (ui.page == PG_MIDI) lit |= 1u << B_SEQ | 1u << B_SEL;
    if (ui.fx_lat[0] | ui.fx_lat[1] | ui.fx_lat[2] | ui.fx_lat[3] | ui.fx_lat[4] | ui.fx_lat[5] | ui.fx_held) lit |= 1u << B_FX;
    for (int i = 0; i < NT; i++)             /* EDIT lit: the EQ is not flat */
        for (int k = 0; k < NEQ; k++)
            if (eq_v[i][k] != 50) lit |= 1u << B_EDIT;
    if (ui.save && plat_ms() % 600u < 300u) lit |= 1u << B_SAVE;
    if (ui.alt) lit |= 1u << B_SEL;
    if (ui.page == PG_LAY) lit |= 1u << B_ENV;
    if (ui.page == PG_LFO) lit |= 1u << B_LFO;
    if (st.rec || pt_rec == 2 || ((rec_arm || pt_rec) && plat_ms() % 300u < 150u)) lit |= 1u << B_REC;
    if (ui.hold) lit |= 1u << B_ARP;
    int8_t oct_lit = eng_stepping() ? (dru.bar ? 1 : -1) : ui.page == PG_BASS ? bass_oct : st.oct;       /* the octave keys show the page's own */
    if (oct_lit < 0) lit |= 1u << B_OCTDN;
    if (oct_lit > 0) lit |= 1u << B_OCTUP;
    if (ui.page == PG_BREAK && (st.playing || brk_busy)) {                /* the break runs along the keys; the black ones the take holds */
        klit |= 1u << WK[brk_key];
        for (int j = 0; j < NKP; j++) if (brk_did >> j & 1u) klit |= 1u << BK[j];
    }
    if (ui.page == PG_BASS && !eng_stepping()) {      /* the bass: its note, its sound */
        for (int i = 0; i < 16; i++) if (bass_nt >= 0 && bass_nt == bass_key(i)) klit |= 1u << WK[i];
        klit |= 1u << BK[bs_snd & 3u];
        if (bl_fix(bass_pend[0] % NBASSX)) klit |= 1u << BK[8];
        if (ui.hold) klit |= 1u << BK[9];
    }
    if (ui.page == PG_PAD) {                 /* the chord that sounds, on its key; and the colour in hand */
        const int32_t c = st.audition >= 0 ? st.audition : st.playing ? cur_chord : -1;
        if (c >= 0) { const int d0 = (c & 255) - 2; if (d0 >= 0 && d0 < 16) klit |= 1u << WK[d0]; if ((c >> 8 & 31) == CH_FREE) for (int b = 0; b < 15; b++) if ((c >> (16 + b) & 1) && d0 + b + 1 >= 0 && d0 + b + 1 < 16) klit |= 1u << WK[d0 + b + 1]; }
        if (!pad_free) { for (int j = 0; j < 8; j++) if (COL[j] == scene[0].ltype) klit |= 1u << BK[j]; } else klit |= 1u << BK[8];
        if (ui.hold) klit |= 1u << BK[9];
    }
    if (ui.page == PG_SMP) {                 /* the sample chosen, and the ones that sound */
        lit |= 1u << B_ARP; klit = keys | 1u << BK[ui.smp];
        for (uint32_t k = 0; k < NSHOTS; k++) if (shot_voice((int)k) >= 0) klit |= 1u << BK[k];
    }
    if (ui.page == PG_SEQ) {                 /* the versions in hand; one that waits for the bar blinks */
        lit |= 1u << B_SEQ; klit = keys;
        for (int e = 0; e < NENG; e++) if (ver[e] == ver_next[e] || plat_ms() % 300u < 150u) klit |= 1u << WK[e * 4 + ver_next[e]];
    }
    {
        const int e = eng_of(ui.page);
        if (e >= 0 && e != E_DRUM && (eng_steps >> e & 1u)) {
            const int now = eng_now(e), n = eng_len(e);
            klit = keys;
            for (int k = 0; k < 16; k++) {
                const int i = k + 16 * dru.bar;
                if (i < n && (step_on(e, i) != (i == now))) klit |= 1u << WK[k];
            }
            for (int j = 0; j < 11; j++)     /* the note the next step gets */
                if (e == E_BREAK ? last.slice == j : last.note == sc_semi(j)) klit |= 1u << BK[j];
        }
    }
    if (ui.page == PG_DRUM) {                /* the steps of the bar, the playing one turned over; the track chosen, and the ones that sound */
        klit = keys;
        const dtrk_t *dt = &dpat[dr_next][dru.trk];
        uint32_t on = (dt->on & (0xFFFFFFFFu >> (DR_STEPS - dt->len))) >> (16 * dru.bar), now = (uint32_t)(song >> 32) / PQ_RATE[VS(V_DRUM).rate] % dt->len;
        for (int k = 0; k < 16 && (eng_steps >> E_DRUM & 1u); k++)
            if ((on >> k & 1u) ^ (uint32_t)(st.playing && now == (uint32_t)(k + 16 * dru.bar))) klit |= 1u << WK[k];
        static uint8_t was[NDR]; static uint32_t till[NDR];
        for (int t = 0; t < NDR; t++) {
            if (was[t] != dr_seen[t]) { was[t] = dr_seen[t]; till[t] = plat_ms() + 60u; }
            int flash = plat_ms() < till[t];
            if ((t == dru.trk) != flash) klit |= 1u << BK[t];
        }
    }
    if (ui.page == PG_LIVE || ui.page == PG_MIX) {           /* lit: it sounds; blinking: it changes at the bar */
        int blink = plat_ms() % 300u < 150u;
        klit = keys;
        for (int i = 0; i < (ui.page == PG_MIX ? NLM : 4); i++)
            if (lv_wait >> i & 1u ? blink : !(lv_mute >> i & 1u)) klit |= 1u << WK[i];
        if (ui.page == PG_LIVE) {
            for (int t = 0; t < NDR; t++)
                if (lv_dwait >> t & 1u ? blink : !(dr_mute >> t & 1u)) klit |= 1u << WK[4 + t];
            for (int i = 0; i < NLY && !(plat_buttons() >> B_SEL & 1u); i++) if (ly_v[i] && !(ly_mute >> i & 1u)) klit |= 1u << WK[12 + i];
            if (plat_buttons() >> B_SEL & 1u) for (int i = 1; i <= NBD; i++) if (bd_on == i || (bd_req == i && blink)) klit |= 1u << WK[11 + i];
        }
    }
    if (ui.page == PG_MIX) lit |= 1u << B_EDIT;
    if (ui.page == PG_LAY) {                 /* the one in hand; the ones that sound */
        klit = keys | 1u << WK[ui.lay];
        for (int i = 0; i < NLY; i++) if (ly_v[i] && !(ly_mute >> i & 1u)) klit |= 1u << WK[12 + i];
    }
    if (ui.page == PG_FX) {                  /* white: what is on; black: where the one in hand goes */
        klit = 0;
        for (int k = 0; k < NFK; k++) if ((ui.fx_on | ui.fx_held) >> k & 1u) klit |= 1u << WK[k];
        for (int j = 0; j < NT; j++) if (ui.fx_rt[ui.fx_sel] >> FXT[j] & 1u) klit |= 1u << BK[j];
        if (ui.fx_rt[ui.fx_sel] == FX_EVERY) klit |= 1u << BK[NT];
        if (ui.fx_on) klit |= 1u << BK[10];
    }
    plat_glow(1);
    plat_leds(lit, klit);
}
#define TK_FENCE() __asm__ volatile("" ::: "memory")
static void input(void)                      /* all that writes the takes happens in here: the render waits a block before it reads them */
{
    tk_busy = 1; TK_FENCE();
    input_run();
    TK_FENCE(); tk_busy = 0;
}

void app_input_only(void) { input(); }

#include "look.h"
static void draw_menu(void);
#include "screens.h"

void app_ui_init(void) { fx_init(); ui.page = ui.home = PG_LIVE; loop_clear(); in.pad = st.pad; st.intro = 1; plat_leds(0, 0); }

void app_frame(void)
{
    if (st.intro) { intro_step(); return; }
    input();
    /* CPU peak: the worst reading of the last two to four seconds */
    uint32_t cpu = plat_cpu_pct(), now = plat_ms();
#ifdef PLAT_HOST
    if (guard_test) cpu = guard_test;
#endif
    if (cpu > ui.cpu_next) ui.cpu_next = cpu;
    if (cpu > ui.cpu_peak) ui.cpu_peak = cpu;
    if (now - ui.peak_at >= 2000u) { ui.peak_at = now; ui.cpu_peak = ui.cpu_next; ui.cpu_next = 0; }
    static uint32_t moved, was_k, was_b;
    if (plat_keys() != was_k || plat_buttons() != was_b || now < ui.msg_until || mn.kind) { was_k = plat_keys(); was_b = plat_buttons(); moved = now; }
    /* the picture gives way to the sound: 25 a second, fewer as the render needs the time, and then without what only moves for show */
    lk_slow = guard || cpu > 78u;
    const uint32_t every = lk_slow ? 100u : cpu > 62u ? 66u : st.playing || now - moved < 600u || now - lk.page_t < 600u ? 40u : 80u;
    if (now - ui.last_draw >= every) {
        ui.last_draw = now;
        draw();
    }
}

/* ---- files for the computer: the 6 slots (fm1-base's companion protocol) ---- */
int app_file_busy(void) { return st.playing; }

int app_file(uint32_t i, plat_file_info_t *f)
{
    if (i >= USLOTS) return -1;
    uint32_t n = user_len(i);
    f->name = brk_name(NBREAKS + i);
    f->kind = PLAT_FK_SAMPLE;
    f->flags = PLAT_FF_READ | PLAT_FF_WRITE | PLAT_FF_DELETE;
    f->size = n ? 8u + (n + 1u) / 2u : 0u;
    f->room = USLOT_BYTES;
    return 0;
}

int app_file_read(uint32_t i, uint32_t off, void *dst, uint32_t n)
{
    const uint8_t *p = i < USLOTS ? plat_data(uslot(i)) : 0;
    if (!p || off > USLOT_BYTES || n > USLOT_BYTES - off) return -1;
    for (uint32_t k = 0; k < n; k++) ((uint8_t *)dst)[k] = p[off + k];
    return 0;
}

static void slot_gone(uint32_t i)            /* the slot is changing: if it was playing, back to scene 1 */
{
    if (st.scn == NBREAKS + i || st.scn_next == NBREAKS + i) scene_enter(0, 1);
}

int app_file_begin(uint32_t i, uint32_t size)
{
    if (i >= USLOTS || size < 16u || size > USLOT_BYTES) return -1;
    slot_gone(i);
    scene[NBREAKS + i].bpm = 0;                /* a new loop: its own tempo again */
    if (plat_data_erase(uslot(i))) return -1;
    uw.erased = 0x1000u;
    return 0;
}

int app_file_write(uint32_t i, uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    if (i >= USLOTS || off > USLOT_BYTES || n > USLOT_BYTES - off) return -1;
    while (uw.erased < off + n) {
        if (plat_data_erase(uslot(i) + uw.erased)) return -1;
        uw.erased += 0x1000u;
    }
    while (n && off < 8u) { uw.head[off++] = *s++; n--; }   /* the header stays in RAM */
    return n ? plat_data_write(uslot(i) + off, s, n) : 0;
}

int app_file_commit(uint32_t i, uint32_t size, uint32_t crc)
{
    const uint8_t *p = i < USLOTS ? plat_data(uslot(i)) : 0;
    if (!p || size < 16u || size > USLOT_BYTES) return -1;
    uint32_t c = crc_add(0xFFFFFFFFu, uw.head, 8u);
    if ((crc_add(c, p + 8, size - 8u) ^ 0xFFFFFFFFu) != crc) return -2;
    uint32_t len = mc_rd32(uw.head + 4);
    if (mc_rd32(uw.head) != 0x3142434Du || len > USER_MAX || 8u + (len + 1u) / 2u != size) return -1;
    if (plat_data_write(uslot(i), uw.head, 8u)) return -1;
    app_say(brk_name(NBREAKS + i), "LOADED");
    return 0;
}

int app_file_delete(uint32_t i)
{
    if (i >= USLOTS) return -1;
    slot_gone(i);
    return plat_data_erase(uslot(i));
}

#ifdef PLAT_HOST
/* for tests: "load SLOT FILE.mcb" does the same steps as the computer */
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    if (!strcmp(cmd, "calm")) { ui.hold = 0; ui.fx_on = 0; ui.fx_held = 0; fx_send(); song_stop(); return 1; }      /* STOP, nothing held, no effect */
    if (!strcmp(cmd, "cpu")) { guard_test = (uint32_t)atoi(a); return 1; }      /* pretend a load, percent */
    if (!strcmp(cmd, "fxs")) {               /* fxs EFFECTS TRACKS (hex): those effects, on those tracks */
        ui.fx_on = (uint16_t)strtoul(a, 0, 16);
        for (int k = 0; k < NFK; k++) ui.fx_rt[k] = (uint8_t)strtoul(b, 0, 16);
        fx_send(); lim_most[0] = lim_most[1] = 0.0f;
        return 1;
    }
    if (strcmp(cmd, "load")) return 0;
    static uint8_t buf[USLOT_BYTES + 1];
    FILE *fp = fopen(b, "rb");
    uint32_t i = (uint32_t)atoi(a), n = fp ? (uint32_t)fread(buf, 1, sizeof buf, fp) : 0;
    if (fp) fclose(fp);
    int r = app_file_begin(i, n);
    for (uint32_t off = 0; !r && off < n; off += 512u)
        r = app_file_write(i, off, buf + off, n - off < 512u ? n - off : 512u);
    if (!r) r = app_file_commit(i, n, crc_add(0xFFFFFFFFu, buf, n) ^ 0xFFFFFFFFu);
    printf("  load slot %u: %s (%u samples)\n", i, r ? "FAILED" : "ok", user_len(i));
    return 1;
}
static int bt_note(int k) { const int i = bl_at(&bul[0], k); return i < 0 ? BU_NONE : BNOTE(bul[0].e[i].key); }
int app_expect(const char *what, int *got)   /* the drums, for the tests */
{
    if (!strcmp(what, "dr_pat")) *got = dr_pat;
    else if (!strcmp(what, "brk_tr")) *got = VS(V_BREAK).tr;
    else if (!strcmp(what, "glue")) *got = glue; else if (!strcmp(what, "glue_db10")) *got = (int)(glue_gr * 10.0f); else if (!strcmp(what, "side")) *got = (int)(glue_sc * 100.0f + 0.5f);
    else if (!strcmp(what, "tails_ok")) *got = lim_most[0] > 0.02f && lim_most[0] < 1.0f; else if (!strcmp(what, "mix_ok")) *got = lim_most[1] > 0.05f && lim_most[1] < 1.8f;
    else if (!strcmp(what, "dr_next")) *got = dr_next;
    else if (!strcmp(what, "dr_page")) *got = ui.page == PG_DRUM;
    else if (!strcmp(what, "dr_kick_on")) *got = (int)(dpat[dr_next][DR_BD].on & 0xFFFFu);
    else if (!strcmp(what, "dr_kick_on2")) *got = (int)(dpat[dr_next][DR_BD].on >> 16);
    else if (!strcmp(what, "dr_kick_acc")) *got = (int)(dpat[dr_next][DR_BD].acc & 0xFFFFu);
    else if (!strcmp(what, "dr_kick_kit")) *got = dset[DR_BD].kit;
    else if (!strcmp(what, "dr_kick_hits")) *got = dr_seen[DR_BD];
    else if (!strcmp(what, "dr_mute")) *got = dr_mute;
    else if (!strcmp(what, "guard")) *got = guard;
    else if (!strcmp(what, "alt")) *got = ui.alt;
    else if (!strcmp(what, "fx_on")) *got = ui.fx_on; else if (!strcmp(what, "fx_rt")) *got = ui.fx_rt[ui.fx_sel]; else if (!strcmp(what, "fx_mask_drum")) *got = (int)fx_mask[T_DRUM];
    else if (!strcmp(what, "fx_to")) *got = ui.fx_to; else if (!strcmp(what, "fx_mask_lay")) *got = (int)fx_mask[T_LAY]; else if (!strcmp(what, "eq_to")) *got = ui.eq_to; else if (!strcmp(what, "lay_low")) *got = eq_v[T_LAY][0]; else if (!strcmp(what, "lay_rev")) *got = fx_am[T_LAY][AM_REVERB];
    else if (!strcmp(what, "dirt_synth")) *got = dirt[0]; else if (!strcmp(what, "dirt_bass")) *got = dirt[1];
    else if (!strcmp(what, "mod_to")) *got = ui.mod_to;
    else if (!strcmp(what, "pad_vol")) *got = st.pad_vol;
    else if (!strcmp(what, "loop_tr")) { *got = 0; for (int i = 0; i < NLOOP; i++) if (loop[i].shot >= 0) *got = loop[i].tr; }
    else if (!strcmp(what, "smp")) *got = ui.smp;
    else if (!strcmp(what, "smp_level")) *got = smpp[ui.smp][0]; else if (!strcmp(what, "smp_tune")) *got = smpp[ui.smp][1];
    else if (!strcmp(what, "smp_len")) *got = smpp[ui.smp][2]; else if (!strcmp(what, "smp_filt")) *got = smpp[ui.smp][3];
    else if (!strcmp(what, "smp_on")) *got = shot_voice(ui.smp) >= 0;
    else if (!strcmp(what, "hold")) *got = ui.hold;
    else if (!strcmp(what, "rec")) *got = st.rec; else if (!strcmp(what, "armed")) *got = rec_arm;
    else if (!strcmp(what, "shots")) { *got = 0; for (int i = 0; i < NSHOTV; i++) *got += sh[i].d != 0; }
    else if (!strcmp(what, "pads_on")) { *got = 0; for (int i = 0; i < NVOICES; i++) *got += vo[i].on != 0; }
    else if (!strcmp(what, "loop_n")) *got = (int)loop_n; else if (!strcmp(what, "save")) *got = ui.save;
    else if (!strcmp(what, "snare_on")) *got = (int)dpat[dr_next][DR_SD].on; else if (!strcmp(what, "snare_hits")) *got = dr_seen[DR_SD];
    else if (!strcmp(what, "bar16")) *got = (int)((uint32_t)(song >> 32) & 15u);
    else if (!strcmp(what, "ck_on")) *got = ck_on; else if (!strcmp(what, "ck_lock")) *got = ck_lock; else if (!strcmp(what, "ck_join")) *got = ck_join;
    else if (!strcmp(what, "ck_err")) *got = (int)((ck_err < 0 ? -ck_err : ck_err) * 1000.0f); else if (!strcmp(what, "bpm")) *got = (int)(st.bpm + 0.5f);
    else if (!strcmp(what, "bare")) { new_project(); song_of = NSONGX; st.pad = 0; scene_enter(3, 1); st.bpm = 161.0f; proj_mark(); *got = 1; }      /* the tests' ground: the defaults, without a song, a loop of two bars and a tempo they are timed for */
    else if (!strncmp(what, "preset_", 7)) { st.pad = (uint8_t)atoi(what + 7); cur_chord = -1; shape_reset(); *got = 1; }
    else if (!strcmp(what, "scatter")) *got = shape[SH_SCAT]; else if (!strcmp(what, "mutate")) *got = shape[SH_MUT];
    else if (!strcmp(what, "still")) { shape[SH_MUT] = 0; *got = 1; } else if (!strcmp(what, "tame")) { shape[SH_SCAT] = 0; *got = 1; }
    else if (!strcmp(what, "salts")) { *got = 0; for (int v = 0; v < NVER; v++) for (int i = 0; i < PT_EV; i++) *got += mt_salt[v][i]; }
    else if (!strcmp(what, "hits")) *got = nact + ac.on;
    else if (!strncmp(what, "solo_", 5)) { lv_mute = (uint8_t)(0xFu & ~(1u << (what[5] - '0'))); *got = 1; }
    else if (!strcmp(what, "brk_whole")) *got = brk_whole();
    else if (!strncmp(what, "pj_name", 7)) *got = pj_name[what[7] - '1'];
    else if (!strcmp(what, "song")) *got = song_of; else if (!strncmp(what, "song_", 5)) { new_project(); song_put((uint32_t)atoi(what + 5) - 1u); proj_mark(); *got = 1; }
    else if (!strcmp(what, "proj")) *got = pj_cur + 1; else if (!strcmp(what, "pj")) *got = ui.pj; else if (!strcmp(what, "dirty")) *got = proj_dirty();
    else if (!strcmp(what, "slice")) *got = st.slice; else if (!strcmp(what, "bs_hand")) *got = bs_hand; else if (!strcmp(what, "audition")) *got = st.audition;
    else if (!strcmp(what, "mclock")) *got = mset[MS_CLOCK]; else if (!strcmp(what, "chbass")) *got = mset[MS_BASS]; else if (!strcmp(what, "song16")) *got = (int)(song >> 32);
    else if (!strcmp(what, "leg")) *got = ui.leg;
    else if (!strcmp(what, "leg_fit")) {     /* every line of the legend fits the screen: how many do not */
        *got = 0;
        for (int i = 0; i < NLG; i++) for (int k = 0; k < LG_LINES; k++) if (LEG[i].l[k].t && (58 + ps_w(&FONT_XS, LEG[i].l[k].t) > 238 || ps_w(&FONT_XS, LEG[i].l[k].pg) > 51)) { printf("  too long: %s\n", LEG[i].l[k].t); ++*got; }
    }
    else if (!strcmp(what, "ver_brk")) *got = ver[0]; else if (!strcmp(what, "ver_pad")) *got = ver[1];
    else if (!strcmp(what, "ver_bass")) *got = ver[2]; else if (!strcmp(what, "ver_drum")) *got = ver[3];
    else if (!strcmp(what, "tr")) *got = VS(ui.seq_to).tr; else if (!strcmp(what, "rate")) *got = VS(ui.seq_to).rate;
    else if (!strcmp(what, "seq_to")) *got = ui.seq_to;
    else if (!strcmp(what, "playing")) *got = st.playing;
    else if (!strcmp(what, "scale")) *got = sc_type;
    else if (!strcmp(what, "root")) *got = sc_root;
    else if (!strcmp(what, "bass_pc")) *got = bass_pc;
    else if (!strcmp(what, "bass_n4")) *got = bt_note(4);
    else if (!strcmp(what, "steps")) *got = eng_stepping();
    else if (!strcmp(what, "brk0")) *got = bt_at(0);
    else if (!strcmp(what, "brk4")) *got = bt_at(4);
    else if (!strcmp(what, "brk0_fl")) *got = btk.c[0] >> (6 + KP_REV) & 1;
    else if (!strcmp(what, "bt_hits")) { *got = 0; for (int i = 0; i < BT_N; i++) *got += bt_at(i) >= 0; }
    else if (!strcmp(what, "bt_cells")) { *got = 0; for (int i = 0; i < BT_N; i++) *got += (btk.c[i] & 31u) != 0; }
    else if (!strcmp(what, "bt_pads")) { *got = 0; for (int i = 0; i < BT_N; i++) *got += btk.c[i] >> 6 != 0; }
    else if (!strcmp(what, "bt_first")) { *got = -1; for (int i = BT_N - 1; i >= 0; i--) if (bt_at(i) >= 0) *got = i; }
    else if (!strcmp(what, "bt_sl")) { *got = -1; for (int i = BT_N - 1; i >= 0; i--) if (bt_at(i) >= 0) *got = bt_at(i); }
    else if (!strcmp(what, "brk_key")) *got = brk_key; else if (!strcmp(what, "brk_did")) *got = brk_did; else if (!strcmp(what, "brk_off")) *got = (int)brk_off;
    else if (!strcmp(what, "k0_len")) *got = kset[0].len; else if (!strcmp(what, "k4_len")) *got = kset[4].len; else if (!strcmp(what, "k4_mode")) *got = kset[4].mode; else if (!strcmp(what, "k4_start")) *got = KSTART(&kset[4]);
    else if (!strcmp(what, "pad")) *got = st.pad; else if (!strcmp(what, "pt_rec")) *got = pt_rec;
    else if (!strcmp(what, "pt_n")) *got = pt_count(E_PAD); else if (!strcmp(what, "pt_bars")) *got = ptk.bars; else if (!strcmp(what, "bt_bars")) *got = btk.bars;
    else if (!strncmp(what, "pt_at", 5) || !strncmp(what, "pt_len", 6) || !strncmp(what, "pt_key", 6) || !strncmp(what, "pt_deg", 6) || !strncmp(what, "pt_notes", 8)) {      /* the take's chords, in order */
        int8_t iv[6];
        int w = what[strlen(what) - 1] - '0';
        *got = -1;
        for (int k = 0; k < 256; k++) { const int i = bl_at(&ptk, k); if (i < 0) continue; if (!w--) { const pev_t *e = &ptk.e[i]; *got = what[3] == 'a' ? k : what[3] == 'l' ? e->len : what[3] == 'd' ? e->key & 255 : what[3] == 'n' ? ch_notes(e->key, iv) : e->key; break; } }
    }
    else if (!strcmp(what, "bl_n")) *got = pt_count(E_BASS); else if (!strcmp(what, "bl_bars")) *got = tk(E_BASS)->bars; else if (!strcmp(what, "bl_fix")) *got = bl_fix(bass_pend[0] % NBASSX);
    else if (!strcmp(what, "bass_nt")) *got = bass_nt; else if (!strcmp(what, "bs_snd")) *got = bs_snd; else if (!strncmp(what, "layer_", 6)) *got = ly_v[(what[6] - '0') & 3]; else if (!strcmp(what, "lay")) *got = ui.lay; else if (!strcmp(what, "ly_mute")) *got = ly_mute; else if (!strcmp(what, "ly_vol")) *got = ly_vol; else if (!strcmp(what, "lv_cut")) *got = lv_cut; else if (!strcmp(what, "bd_req")) *got = bd_req; else if (!strncmp(what, "lyp_", 4)) *got = ly_p[(what[4] - '0') & 3][(what[5] - '0') % NLP]; else if (!strcmp(what, "dr_flt")) *got = dset[dru.trk].flt;
    else if (!strncmp(what, "bl_at", 5) || !strncmp(what, "bl_len", 6) || !strncmp(what, "bl_nt", 5) || !strncmp(what, "bl_fl", 5)) {      /* the line's notes, in order */
        const ptk_t *t = tk(E_BASS);
        int w = what[strlen(what) - 1] - '0';
        *got = -99;
        for (int k = 0; k < 256; k++) { const int i = bl_at(t, k); if (i < 0) continue; if (!w--) { *got = what[3] == 'a' ? k : what[3] == 'l' ? t->e[i].len : what[3] == 'n' ? BNOTE(t->e[i].key) : (int)BFLAG(t->e[i].key); break; } }
    }
    else if (!strcmp(what, "pad_free")) *got = pad_free; else if (!strcmp(what, "ltype")) *got = scene[0].ltype; else if (!strcmp(what, "cur_deg")) *got = cur_chord < 0 ? -1 : cur_chord & 255;
    else if (!strcmp(what, "gates")) { *got = 0; for (int i = 0; i < NVOICES; i++) *got += vo[i].on && vo[i].gate; }
    else if (!strcmp(what, "pad_rate")) *got = VS(V_PAD).rate;
    else if (!strcmp(what, "seq_on")) *got = st.seq_on;
    else if (!strcmp(what, "len")) *got = eng_of(ui.page) >= 0 ? eng_len(eng_of(ui.page)) : -1;
    else if (!strcmp(what, "bass_hand")) *got = bs_hand;
    else if (!strcmp(what, "dr_len")) *got = dpat[dr_next][dru.trk].len;
    else if (!strcmp(what, "dr_roll0")) *got = dr_roll(&dpat[dr_next][DR_BD], 0);
    else if (!strcmp(what, "dr_trk")) *got = dru.trk;
    else if (!strcmp(what, "page")) *got = ui.page;
    else if (!strcmp(what, "lv_mute")) *got = lv_mute;
    else if (!strcmp(what, "bd_on")) *got = bd_on;
    else if (!strcmp(what, "bass_line")) *got = bass_pend[0];
    else if (!strcmp(what, "bass_n0")) *got = bt_note(0);
    else if (!strcmp(what, "bass_n1")) *got = bt_note(1);
    else if (!strcmp(what, "bass_l0")) { const int i = bl_at(&bul[0], 0); *got = i < 0 ? -1 : bul[0].e[i].len; }
    else if (!strcmp(what, "bass_f0")) { const int i = bl_at(&bul[0], 0); *got = i < 0 ? -1 : (int)BFLAG(bul[0].e[i].key); }
    else if (!strcmp(what, "brk_vol")) *got = st.brk_vol;
    else return 0;
    return 1;
}
#endif
