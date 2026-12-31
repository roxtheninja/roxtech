/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH: LOOPS and GRAIN under the fingers. What is played is what REC keeps, with its length; there is nothing to program.
 *   LOOPS  white: the slices (held, they loop; K1-K4 are that key's). black 1-10: rolls, reverse, glitch ... while held. 11: erase
 *   GRAIN  white: a chord each, or your own chord, a note a finger. black 1-8: the chord's colour. 9: chords / notes. 10: hold. 11: clear, and back.
 *          REC waits for the first chord; REC again closes the loop, 1 to 16 bars. SEL + PLAY makes an atmosphere up, SEL + ARP brings the ones before
 *   BASS   white: a note each, always in the scale. black 1-4: the sound. 5 accent, 6 slide, 7 and 8 an octave down and up, while held.
 *          9: stay in the key / follow the pads. 10: hold. 11: clear. REC, SEL + PLAY and SEL + ARP as in PADS */
static const char *const KPN[NKP] = {"ROLL 1/8", "ROLL 1/16", "ROLL 1/32", "REVERSE", "GLITCH", "HALF SPEED", "TAPE STOP", "GATE", "RANDOM", "DUB"};
static const uint8_t COL[8] = {CH_NOTE, CH_OPEN, CH_CLUST, CH_TRIAD, CH_SCALE, CH_9TH, CH_SUS2, CH_SUS4};
static const char *const COLN[8] = {"NOTE", "OPEN", "CLUSTER", "TRIAD", "7TH", "9TH", "SUS2", "SUS4"};
static const char *const QTN[4] = {"LONG", "1/16", "1/8", "1/4"};       /* LONG: on the half bar, and each chord goes on until the next */

static void key_name(char *t, int32_t key)   /* a chord by its name; the fingers' own by its notes */
{
    if ((key >> 8 & 31) != CH_FREE) { chord_name(t, key & 255, key >> 8 & 127); return; }
    int8_t iv[6];
    const int n = ch_notes(key, iv);
    t[0] = 0;
    for (int i = 0; i < n; i++) { if (i) cat(t, " "); cat(t, NOTEF[(scale_note(key & 255) + iv[i]) % 12]); }
}
static const char *col_name(void) { for (int i = 0; i < 8; i++) if (COL[i] == scene[0].ltype) return COLN[i]; return CHTYPE[scene[0].ltype].name; }

/* ---- the takes of PADS and BASS ---- */
static const char *const QBN[4] = {"1/16", "1/8", "1/4", "LONG"};       /* BASS: as played on these, or on the beat and until the next */
static ptk_t *tk(int e)                      /* the one in hand; a factory bass line, as notes to look at */
{
    static ptk_t view;
    if (e == E_PAD) return &ptkv[ver_next[V_PAD]];
    const uint32_t l = bass_pend[0] % NBASSX;
    if (l >= NBASSL) return &bul[l - NBASSL];
    bass_notes(&view);
    return &view;
}
static ptk_t *tk_own(int e) { return e == E_PAD ? tk(e) : bass_own(); }      /* to write on it; 0: there is no line left */
static uint8_t pr_e = E_PAD, pr_we = E_PAD;  /* the engine of the take; of the note being written */
static ptk_t *pr_t;                          /* where it goes */
static void song_start(void);
static void pad_before(void);
static uint8_t pt_rec;                       /* a new take: 1 waits for its first chord, 2 being played */
static uint8_t pr_late;                      /* 1 + the engine of a key let go before its chord's place: it stays until there */
static uint32_t pr_org, pr_hit, pr_now;              /* the sixteenth its first bar began on, the one it was struck on, the last one seen */
static struct { ptk_t t; uint8_t ok, line, fix; } pt_was[2];       /* the take before, PADS' and BASS': ok, 1 + its version; the bass line it was */
#define WAS(e) (&pt_was[(e) == E_BASS])
static int16_t pr_ev = -1;                   /* the chord being written, and the sixteenth it began on */
static uint32_t pr_at;
static int16_t pl_ev = -1;                   /* the last stroke written, held or not: its place, the moment it was struck */
static uint8_t pl_e, pr_add;                 /* pr_add: more of the chord that is down, not another one */
static uint32_t pl_at, pl_ms;
static uint64_t pl_raw;
static uint8_t pr_lg;                        /* the take is of LONG ones */
static int pt_on(int e) { return pr_e == e ? pt_rec : 0; }
static uint32_t pt_len(int e) { return tk(e)->bars * 16u; }
static int pt_count(int e) { const ptk_t *t = tk(e); int n = 0; for (int i = 0; i < PT_EV; i++) n += t->e[i].len != 0; return n; }
static int pt_long(int e) { return VS(e).rate == (e == E_PAD ? 0 : 3); }
static uint32_t pt_grid(int e) { return e == E_PAD ? 1u << (VS(e).rate - 1u) : 1u << VS(e).rate; }
static int pt_next(const ptk_t *t, int k)    /* sixteenths from a chord to the next one, round the end */
{
    const int n = t->bars * 16;
    int d = n;
    for (int i = 0; i < PT_EV; i++) if (i != k && t->e[i].len) { const int x = (t->e[i].at - t->e[k].at + n) % n; if (x && x < d) d = x; }
    return d > 255 ? 255 : d;
}
/* The bar PLAY starts on: the one where the loops recorded over one another have their beginning. They are never moved: what was heard
 * together stays together. The chords' first bar, then the bass's, and the break on its own first one */
static uint32_t song_home(void)
{
    const ptk_t *p = tk(E_PAD), *b = bass_pend[0] % NBASSX >= NBASSL ? tk(E_BASS) : 0;
    if (!st.seq_on || !pt_count(E_PAD)) p = 0;
    if (b && (!bs_seq || !pt_count(E_BASS))) b = 0;
    uint32_t best = 0; int most = -1;
    for (uint32_t i = 0; i < 16u; i++) {
        const int g = (!p || i % p->bars == p->x[0] % p->bars) * 4 + (!b || i % b->bars == b->x[0] % b->bars) * 2 + !(i & 1u);
        if (g > most) { most = g; best = i; }
    }
    return best;
}
static void pads_reset(void) { pt_rec = 0; pt_was[0].ok = pt_was[1].ok = 0; pr_ev = -1; pr_late = 0; }
static uint8_t bl_fix(uint32_t line) { return line >= NBASSL ? bu_fix >> (line - NBASSL) & 1u : 0u; }
static void bl_fix_set(uint32_t line, uint32_t on) { if (line >= NBASSL) { const uint8_t b = (uint8_t)(1u << (line - NBASSL)); bu_fix = on ? bu_fix | b : (uint8_t)(bu_fix & ~b); } }
static void pt_keep(int e)
{
    WAS(e)->t = *tk(e); WAS(e)->ok = (uint8_t)(1u + ver_next[e]);
    WAS(e)->line = bass_pend[0] % NBASSX; WAS(e)->fix = bl_fix(WAS(e)->line);
}
static void pt_empty(ptk_t *t) { for (int i = 0; i < PT_EV; i++) t->e[i].len = 0; t->x[0] = 0; ptk_new = 1; }
static void pt_free(void) { if (pr_late == 1 + E_PAD) st.audition = -1; else if (pr_late) bs_hand = BU_NONE; pr_late = 0; }      /* a key that was let go and waited for its place */
static void pt_off(void)                     /* a take given up: nothing of it stays */
{
    if (pt_rec == 2) { pt_empty(pr_t); pr_t->bars = 4; }
    pt_rec = 0; pr_ev = pl_ev = -1; pt_free();
}
static SMALL void pt_close(uint32_t now)           /* the loop: as many bars as were played, 1, 2, 4, 8 or 16 */
{
    ptk_t t = *pr_t;
    const uint32_t el = now > pr_hit ? now - pr_hit : 0u;
    int a = -1, z = -1;
    for (int i = 0; i < PT_EV; i++) if (t.e[i].len) {
        const uint8_t o = (uint8_t)(t.e[i].at - pr_org);
        if (a < 0 || o < (uint8_t)(t.e[a].at - pr_org)) a = i;
        if (z < 0 || o > (uint8_t)(t.e[z].at - pr_org)) z = i;
    }
    pt_rec = 0; pr_ev = pl_ev = -1; pt_free();
    if (a < 0) { pr_t->bars = 4; ptk_new = 1; return; }
    const uint32_t last = (uint8_t)(t.e[z].at - pr_org);
    uint32_t l = 1;                          /* half a bar late still counts; so does the first chord struck again to end it */
    while (l < 16u && (l * 16u + (l > 1u ? 8u : 4u) < el || (last >= l * 16u && t.e[z].key != t.e[a].key))) l *= 2u;
    t.bars = (uint8_t)l; t.x[0] = (uint8_t)((pr_org / 16u) % l);
    for (int i = 0; i < PT_EV; i++) {
        if (!t.e[i].len) continue;
        const uint32_t o = (uint8_t)(t.e[i].at - pr_org);
        if (o >= l * 16u) t.e[i].len = 0; else t.e[i].at = (uint8_t)((pr_org + o) % (l * 16u));
    }
    for (int i = 0; i < PT_EV; i++) if (t.e[i].len) { const int d = pt_next(&t, i); if (pr_lg || t.e[i].len > d) t.e[i].len = (uint8_t)d; }
    *pr_t = t; ptk_new = 1;
    char v[20]; num(v, (int32_t)l); cat(v, l == 1u ? " BAR" : " BARS"); app_say("LOOP:", v);
}
static void pt_press(int e)                  /* REC on PADS and BASS */
{
    if (pt_rec == 2) pt_close((uint32_t)((song_now() + 0x80000000u) >> 32));
    else if (pt_rec) { pt_rec = 0; app_say("REC OFF", ""); }
    else { pt_rec = 1; pr_e = (uint8_t)e; pr_ev = -1; app_say(e == E_PAD ? "PLAY A SOUND" : "PLAY A NOTE", ""); }
}
static SMALL void pt_swap(int e)                   /* the take before; again: this one */
{
    __typeof__(pt_was[0]) *w = WAS(e);
    if (pt_rec == 2 && pr_e == e) pt_off();
    pt_rec = 0;
    if (w->ok != 1u + ver_next[e]) { app_say("NOTHING BEFORE", ""); return; }
    static ptk_t t;
    t = *tk(e);
    if (e == E_PAD) { *tk(e) = w->t; st.seq_on = 1; }
    else {
        const uint8_t l = bass_pend[0] % NBASSX, f = bl_fix(l);
        bass_pend[0] = bass_sel[0] = vbs[ver_next[V_BASS]] = w->line;
        if (w->line >= NBASSL) { bul[w->line - NBASSL] = w->t; bl_fix_set(w->line, w->fix); }
        w->line = l; w->fix = f; bs_seq = 1;
    }
    w->t = t; ptk_new = 1;
    app_say(e == E_PAD ? "ATMOSPHERE BACK" : "LINE BACK", "");
}
static void pt_clear(int e)
{
    if (pt_on(e) == 2) { pt_empty(pr_t); pt_rec = 1; pr_ev = -1; app_say("START OVER", ""); return; }
    if (!pt_count(e)) { pt_swap(e); return; }
    pt_keep(e);
    ptk_t *t = tk_own(e);
    if (t) { pt_empty(t); app_say("CLEAR", ""); }
}
static SMALL void pad_dream(void)                  /* SEL + PLAY: an atmosphere. Sounds, not a melody: where they fall, how long they last, few and low
                                                    * notes; and a new seed, so that each one's dice are new too */
{
    static const char *const N[6] = {"DRONES", "SIGNALS", "CALLS", "SWARM", "PULSES", "SIREN"};
    static const uint32_t R[6] = {0x04110411u, 0x20812081u, 0x00490841u, 0x10244100u, 0x24212421u, 0x08200882u};     /* two bars, a bit a sixteenth */
    static const uint8_t T[8] = {CH_NOTE, CH_NOTE, CH_OPEN, CH_CLUST, CH_NOTE, CH_SUS2, CH_OPEN, CH_TRIAD};
    static const uint8_t D[8] = {0, 0, 0, 1, 5, 4, 0, 3};
    static uint32_t before = 99;
    pt_off();
    pt_keep(E_PAD); pt_empty(&ptk);
    dr_rs ^= plat_ms() | 1u; if (!dr_rs) dr_rs = 1u;
    uint32_t k = dr_rnd(6); if (k == before) k = (k + 1u) % 6u;
    before = k;
    ptk.x[1] = (uint8_t)dr_rnd(256); ptk.x[2] = (uint8_t)dr_rnd(256);
    memset(gr_salt[ver_next[V_PAD]], 0, sizeof gr_salt[0]);
    ptk.bars = 4;
    int c = 0;
    if (!k) for (uint32_t at = 0; at < 64u; ) {                           /* long ones, end to end */
        const uint32_t l = 8u << dr_rnd(3);
        ptk.e[c].at = (uint8_t)at; ptk.e[c].len = (uint8_t)(l > 64u - at ? 64u - at : l); ptk.e[c++].key = D[dr_rnd(8)] | (int32_t)T[dr_rnd(8)] << 8;
        at += l;
    } else {
        const uint32_t r = R[dr_rnd(6)];
        const int bed = k == 2 || k == 5;                                 /* CALLS, SIREN: a long sound, and something that answers */
        for (uint32_t i = 0; i < 64u && c < PT_PADS; i++) {
            int on = r >> (i & 31u) & 1u;
            if (k == 3) on = !(i & 1u) && dr_rnd(3) != 0; else if (k == 4) on = (i % 3u == 0u || i % 16u == 14u) && dr_rnd(6) != 0;
            if (i >= 32u && !dr_rnd(5)) on = !on;                         /* the second time round is not quite the first */
            if (bed && i % 32u < 12u) on = i % 32u == 0u;
            if (!on) continue;
            const uint32_t d = D[dr_rnd(8)] + (k != 2 && !dr_rnd(4) ? 7u : 0u);
            ptk.e[c].at = (uint8_t)i; ptk.e[c].len = (uint8_t)(bed && i % 32u == 0u ? 12u : 1u + dr_rnd(k == 3 ? 2u : 4u)); ptk.e[c++].key = (int32_t)d | (int32_t)T[dr_rnd(8)] << 8;
        }
        for (int i = 0; i < c; i++) { const int n = pt_next(&ptk, i); if (ptk.e[i].len > n) ptk.e[i].len = (uint8_t)n; }
    }
    st.seq_on = 1; ptk_new = 1;
    app_say(N[k], "");
    if (!st.playing) song_start();
}
static SMALL void bass_dream(void)                 /* SEL + PLAY: a line of two bars, in the scale */
{
    static const uint32_t R[10] = {0x44444444u, 0x49494949u, 0x24492449u, 0x04810481u, 0x11111111u, 0x4A114A11u, 0x54445444u, 0x09210921u, 0x41094409u, 0x00410409u};      /* where it plays, a bit a sixteenth */
    static const int8_t D[8] = {0, 0, 0, 0, 2, 4, 7, -1};
    static uint32_t before = 99;
    pt_off();
    pt_keep(E_BASS);
    ptk_t *t = bass_own();
    if (!t) return;
    pt_empty(t); t->bars = 2; bl_fix_set(bass_pend[0] % NBASSX, 1);
    dr_rs ^= plat_ms() | 1u; if (!dr_rs) dr_rs = 1u;
    uint32_t k = dr_rnd(10); if (k == before) k = (k + 1u) % 10u;
    before = k;
    const uint32_t shrt = dr_rnd(2);
    int c = 0;
    int32_t bar[16];
    for (int i = 0; i < 16; i++) bar[i] = D[dr_rnd(8)];
    for (uint32_t i = 0; i < 32u; i++) if (R[k] >> i & 1u) {
        const int32_t d = !c ? 0 : i < 16u || dr_rnd(4) ? bar[i & 15u] : D[dr_rnd(8)];      /* the second bar is the first, with a change or two */
        const uint32_t f = (dr_rnd(5) ? 0u : BF_ACC) | (c && !dr_rnd(5) ? BF_SLIDE : 0u);
        t->e[c].at = (uint8_t)i; t->e[c].key = BKEY(sc_semi(d), f); t->e[c++].len = 1;
    }
    for (int i = 0; i < c; i++) { const int n = pt_next(t, i); t->e[i].len = (uint8_t)(shrt && n > 2 ? 2 : n > 6 ? 6 : n); }
    for (int i = 0; i + 1 < c; i++) if (BFLAG(t->e[i + 1].key) & BF_SLIDE) t->e[i].len = (uint8_t)pt_next(t, i);      /* a slide needs the note before to reach it */
    bs_seq = 1;
    app_say("NEW LINE", "");
    if (!st.playing) song_start();
}
static uint32_t pt_near(uint64_t at, uint32_t q) { return (uint32_t)((at + ((uint64_t)q << 31)) >> 32) / q * q; }
static SMALL void pt_write(int e, int32_t key)     /* a chord or a note struck while REC is on */
{
    const int lg = pt_long(e);
    if (pt_on(e) == 1) {                       /* the first one: the take starts here */
        if (ck_on && ck_run && !st.playing) { if (!ck_join) song_start(); return; }
        pad_before();
        pt_keep(e);
        if (!(pr_t = tk_own(e))) { pt_rec = 0; return; }
        pt_empty(pr_t); pr_t->bars = 16; pr_lg = (uint8_t)lg;
        if (e == E_BASS) bl_fix_set(bass_pend[0] % NBASSX, 1);
        if (!st.playing) song_start();
        pt_rec = 2; pr_ev = pl_ev = -1;
        pr_now = (uint32_t)(song_at() >> 32);
        pr_hit = pr_now; pr_org = ~0u;                        /* LONG: on a bar line */
    }
    const int own = pt_on(e) == 2;
    if (!own && (!st.rec || !st.playing)) return;
    ptk_t *t = own ? pr_t : tk_own(e);
    if (!t) return;
    const uint32_t n = t->bars * 16u, ms = plat_ms();
    const uint64_t raw = song_at();
    const int first = own && pr_org == ~0u, prev = pl_ev >= 0 && pl_e == e && t->e[pl_ev].len && raw >= pl_raw;
    const uint32_t gap = prev ? (uint32_t)((raw - pl_raw + 0x40000000u) >> 32) : 99u;      /* since the stroke before */
    uint32_t q = lg ? (first ? 16u : e == E_PAD ? 8u : 4u) : pt_grid(e);
    if (lg && !first) while (q > 1u && q * 2u > gap) q /= 2u;       /* LONG: on the beat when it is slow; quicker chords keep their own time */
    uint32_t near = pt_near(raw, q);
    if (own) { if (first) pr_org = near & ~15u; if (near < pr_org) near = pr_org; }
    const int one = pr_add || ms - pl_ms < (e == E_PAD ? 75u : 40u);      /* fingers that land one after another: one chord */
    if (prev && !one && near <= pl_at) {     /* two strokes on one place: both are kept, on a finer grid */
        if (q > 2u) q = 2u;
        for (;; q /= 2u) {
            uint32_t was = pt_near(pl_raw, q);
            near = pt_near(raw, q);
            if (near == was && q > 1u) continue;
            if (near <= was) near = was + 1u;
            if (own && pt_count(e) == 1) pr_org = was & ~15u;       /* the take's first one: its bar goes with it */
            if (own && was < pr_org) was = pr_org;
            if (near <= was) near = was + 1u;
            const uint32_t w = was % n;
            int there = 0;
            for (int i = 0; i < PT_EV; i++) there |= i != pl_ev && t->e[i].len && t->e[i].at == w;
            if (!there) t->e[pl_ev].at = (uint8_t)w;
            break;
        }
    }
    const uint32_t k = near % n;
    if (own && near - pr_org >= 256u) return;
    pev_t *v = t->e;
    const int most = e == E_PAD ? PT_PADS : PT_EV;
    if (one && pr_ev >= 0 && pr_we == e && pr_at == near) { v[pr_ev].key = key; ptk_new = 1; return; }
    int at = -1;
    for (int i = 0; i < PT_EV; i++) {
        if (!v[i].len) { if (at < 0 && i < most) at = i; continue; }
        const uint32_t d = (k + n - v[i].at) % n;
        if (!d) { v[i].len = 0; if (i < most) at = i; }
        else if (d < v[i].len) v[i].len = (uint8_t)d;    /* the one before ends here */
    }
    if (at < 0) { app_say(e == E_PAD ? "32 SOUNDS: FULL" : "40 NOTES: FULL", ""); pr_ev = -1; return; }
    v[at].at = (uint8_t)k; v[at].key = key; v[at].len = 1;
    if (lg) v[at].len = (uint8_t)pt_next(t, at);
    pr_ev = (int16_t)at; pr_at = near; pr_we = (uint8_t)e; pr_t = t;
    pl_ev = pr_ev; pl_at = near; pl_raw = raw; pl_ms = ms; pl_e = (uint8_t)e;
    if (e == E_PAD) { pad_skip = lg ? PAD_NONE : (int32_t)near; st.seq_on = 1; }
    else { bs_skip = !lg && near > (uint32_t)(song_at() >> 32) ? (int32_t)near : -1; bs_seq = 1; }
    ptk_new = 1;
}
static void pt_let(int e)                    /* the keys are up */
{
    if (pt_long(e) && pr_ev >= 0 && pr_we == e && st.playing && (uint32_t)(song_at() >> 32) < pr_at) pr_late = (uint8_t)(1 + e);
    else if (e == E_PAD) st.audition = -1; else bs_hand = BU_NONE;
}
static void pad_tick(void)                   /* it lasts as long as it is held */
{
    if (st.restart) return;
    if (!st.playing) pl_ev = -1;
    const uint32_t now = (uint32_t)(song >> 32);
    if (pr_late && (!st.playing || now >= pr_at)) pt_free();
    if (pt_rec == 1 && ui.page != (pr_e == E_PAD ? PG_PAD : PG_BASS)) pt_rec = 0;
    if (pt_rec == 2) {
        if (!st.playing || now < pr_now) pt_close(pr_now);       /* STOP ends it too */
        else if (pr_t != tk(pr_e) || now >= pr_org + 256u) pt_close(now);
        else pr_now = now;
    }
    if (pr_ev < 0) return;
    if (!(st.rec || pt_rec == 2) || !st.playing) { pr_ev = -1; return; }
    if (pt_long(pr_we)) return;
    if (pr_we == E_PAD ? st.audition < 0 : bs_hand == BU_NONE) { pr_ev = -1; return; }
    const uint32_t n = pr_t->bars * 16u;
    int32_t l = (int32_t)((uint32_t)((song_now() + 0x80000000u) >> 32) - pr_at);
    l = clamp(l, 1, (int32_t)(n > 255u ? 255u : n));
    pev_t *e = pr_t->e;
    if (l == e[pr_ev].len) return;
    for (int i = 0; i < PT_EV; i++) if (i != pr_ev && e[i].len && (e[i].at + n - e[pr_ev].at) % n < (uint32_t)l) e[i].len = 0;
    e[pr_ev].len = (uint8_t)l; ptk_new = 1;
}
static void pad_play(int32_t key)
{
    char t[24];
    pr_late = 0; st.audition = key; last.chord = key; pad_again = 1;
    key_name(t, key); app_say(t, "");
    pt_write(E_PAD, key);
}
static void pad_mode_turn(void)
{
    pad_free ^= 1u; if (!ui.hold) st.audition = -1;
    app_say(pad_free ? "KEYS: NOTES" : "KEYS: CHORDS", "");
}
static SMALL void pad_keys(uint32_t keys, uint32_t down)
{
    static uint32_t back; static uint8_t wait; static int8_t top = -1;      /* the one that plays */
    static int8_t order[16]; static int no;
    uint16_t now = 0, nd = 0;
    for (int k = 0; k < 16; k++) { if (keys >> WK[k] & 1u) now |= (uint16_t)(1u << k); if (down >> WK[k] & 1u) nd |= (uint16_t)(1u << k); }
    int m = 0;
    for (int i = 0; i < no; i++) if (now >> order[i] & 1u) order[m++] = order[i];
    const int gone = m != no;
    no = m;
    for (int k = 0; k < 16; k++) if ((nd >> k & 1u) && no < 16) { int in = 0; for (int i = 0; i < no; i++) in |= order[i] == k; if (!in) order[no++] = (int8_t)k; }
    if (nd) {
        const int k = order[no - 1];
        if (!pad_free) {
            const int32_t key = (k + 2) | (int32_t)scene[0].ltype << 8 | acc_bits();      /* the first white key is F: each plays its own note */
            if (ui.hold && st.audition == key) st.audition = -1;       /* the held chord's own key lets it go */
            else { pr_add = 0; pad_play(key); }
        } else {
            int lo = 0; while (!(now >> lo & 1u)) lo++;
            pr_add = (now & (uint16_t)~nd) != 0;
            pad_play((lo + 2) | CH_FREE << 8 | acc_bits() | (int32_t)((uint32_t)now >> (lo + 1) & 0x7FFFu) << 16);
        }
    } else if (gone && !ui.hold) {
        if (!no) pt_let(E_PAD);                                            /* fingers that leave one by one do not change the chord */
        else if (!pad_free && order[no - 1] != top) { back = plat_ms(); wait = 1; }
    }
    if (nd || !no || ui.hold) wait = 0;
    else if (wait && plat_ms() - back > 110u) { wait = 0; pr_add = 0; pad_play((order[no - 1] + 2) | (int32_t)scene[0].ltype << 8 | acc_bits()); }      /* back to the one still down; not when both are on their way up */
    if (!wait) top = no ? order[no - 1] : (int8_t)-1;
    pr_add = 1;                              /* its colour is not another chord */
    for (int j = 0; j < 8; j++)
        if (down >> BK[j] & 1u) {
            scene[0].ltype = COL[j];
            if (pad_free) { pad_free = 0; }
            app_say("COLOUR:", COLN[j]);
            if (st.audition >= 0 && (st.audition >> 8 & 31) != CH_FREE) pad_play((st.audition & (255 | CH_SHARP | CH_FLAT)) | (int32_t)COL[j] << 8);      /* the one that sounds, too */
        }
    if (down >> BK[8] & 1u) pad_mode_turn();
    if (down >> BK[9] & 1u) { ui.hold ^= 1u; if (!ui.hold && !no) st.audition = -1; app_say(ui.hold ? "HOLD ON" : "HOLD OFF", ""); }
    if (down >> BK[10] & 1u) pt_clear(E_PAD);
}

/* ---- the bass ---- */
static void bass_play(int32_t n, uint32_t fl)
{
    n = clamp(n, -24, 24);
    last.note = (int8_t)n;
    pr_late = 0; bs_hfl = (uint8_t)fl; bs_hand = (int8_t)n; bs_hits++;
    app_say(NOTEF[((n + sc_root + 26) % 12 + 12) % 12], "");
    pt_write(E_BASS, BKEY(n, fl));
}
static SMALL void bass_keys(uint32_t keys, uint32_t down)      /* the white keys: the scale, no wrong note; the one that is down last plays, and slides from the one before */
{
    static int8_t order[16]; static int no;
    int m = 0, hit = 0;
    for (int i = 0; i < no; i++) if (keys >> WK[order[i]] & 1u) order[m++] = order[i];
    const int gone = m && no && order[m - 1] != order[no - 1], up = no && !m;      /* the one that played is up */
    static int8_t top = -1; static uint32_t back; static uint8_t wait;
    if (!m) wait = 0;
    if (m) no = m; else no = 0;
    for (int k = 0; k < 16; k++) if (down >> WK[k] & 1u) { int in = 0; for (int i = 0; i < no; i++) in |= order[i] == k; if (!in && no < 16) order[no++] = (int8_t)k; hit = 1; }
    const uint32_t fl = (keys >> BK[4] & 1u ? BF_ACC : 0u) | (keys >> BK[5] & 1u ? BF_SLIDE : 0u);
    const int32_t oc = 12 * ((int32_t)(keys >> BK[7] & 1u) - (int32_t)(keys >> BK[6] & 1u));
    if (hit) wait = 0;
    if (hit && no) {
        const int32_t n = clamp(sc_semi(order[no - 1] - 5) + oc, -24, 24);
        if (ui.hold && no == 1 && bs_hand == n) bs_hand = BU_NONE;       /* with HOLD the note stays; its own key lets it go */
        else bass_play(n, fl | (no > 1 ? BF_SLIDE : 0u));
    } else if (no && order[no - 1] != top && !ui.hold) {              /* back to the one still down; not when both are on their way up */
        if (!wait) { wait = 1; back = plat_ms(); }
        else if (plat_ms() - back > 45u) { wait = 0; bass_play(sc_semi(order[no - 1] - 5) + oc, fl | BF_SLIDE); }
    }
    else if (up && !ui.hold) pt_let(E_BASS);
    (void)gone;
    if (!wait) top = no ? order[no - 1] : (int8_t)-1;
    for (int j = 0; j < NBS; j++) if (down >> BK[j] & 1u) { bs_snd = (uint8_t)j; app_say("SOUND:", BSN[j]); }
    if (down >> BK[4] & 1u) app_say("ACCENT", ""); else if (down >> BK[5] & 1u) app_say("SLIDE", ""); else if (down >> BK[6] & 1u) app_say("OCTAVE -", ""); else if (down >> BK[7] & 1u) app_say("OCTAVE +", "");
    if (down >> BK[8] & 1u) {
        const uint32_t l = bass_pend[0] % NBASSX;
        if (l < NBASSL) app_say("ONLY IN MY LINES", "");
        else { bl_fix_set(l, !bl_fix(l)); app_say(bl_fix(l) ? "STAYS IN THE KEY" : "FOLLOWS GRAIN", ""); }
    }
    if (down >> BK[9] & 1u) { ui.hold ^= 1u; if (!ui.hold && !no) bs_hand = BU_NONE; app_say(ui.hold ? "HOLD ON" : "HOLD OFF", ""); }
    if (down >> BK[10] & 1u) pt_clear(E_BASS);
}
/* a line as steps (SEL + EDIT): a note where it starts */
static int bl_at(const ptk_t *t, int k) { for (int i = 0; i < PT_EV; i++) if (t->e[i].len && t->e[i].at == k) return i; return -1; }
static void bl_put(ptk_t *t, int k, int32_t key)
{
    int i = bl_at(t, k);
    for (int j = 0; j < PT_EV && i < 0; j++) if (!t->e[j].len) i = j;
    if (i < 0) { app_say("40 NOTES: FULL", ""); return; }
    for (int j = 0; j < PT_EV; j++) if (j != i && t->e[j].len && t->e[j].at < k && t->e[j].at + t->e[j].len > k) t->e[j].len = (uint8_t)(k - t->e[j].at);
    t->e[i].at = (uint8_t)k; t->e[i].len = 1; t->e[i].key = key;
}

/* ---- the break ---- */
static int8_t br_key = -1;                   /* the white key whose loop the knobs change */
static SMALL void brk_keys(uint32_t keys, uint32_t down)
{
    static int8_t order[16]; static int no;
    int m = 0;
    for (int i = 0; i < no; i++) if (keys >> WK[order[i]] & 1u) order[m++] = order[i];
    const int gone = m != no;
    no = m;
    int hit = 0;
    for (int k = 0; k < 16; k++) if (down >> WK[k] & 1u) { int in = 0; for (int i = 0; i < no; i++) in |= order[i] == k; if (!in) order[no++] = (int8_t)k; hit = 1; }
    if (hit) {
        const int8_t k = order[no - 1];
        if (ui.hold && st.slice == k) st.slice = -1;                   /* with HOLD the slice stays; its own key lets it go */
        else { st.slice = k; last.slice = (uint8_t)k; }
    } else if (gone && !ui.hold) st.slice = no ? order[no - 1] : -1;   /* back to the one still down */
    br_key = no ? order[no - 1] : -1;
    uint16_t b = 0;
    for (int j = 0; j < NKP; j++) if (keys >> BK[j] & 1u) b |= (uint16_t)(1u << j);
    brk_hand = b;
    brk_erase = keys >> BK[10] & 1u;
    if (down >> BK[10] & 1u) app_say(st.playing ? "ERASING" : "PLAY, AND HOLD IT", "");
}
static void hands_off(void) { brk_hand = 0; brk_erase = 0; br_key = -1; }
static const char *kl_name(uint8_t code)     /* the key's loop, in notes of this break */
{
    static const char *const N[] = {"1/128", "1/64", "1/32", "3/64", "1/16", "3/32", "1/8", "3/16", "1/4", "3/8", "1/2", "1 BAR"};
    static const uint8_t V[] = {1, 2, 4, 6, 8, 12, 16, 24, 32, 48, 64, 128};      /* 128ths */
    const int v = (int)(klen(code) * (float)brk_n16 * 0.5f + 0.5f);
    for (unsigned i = 0; i < sizeof V; i++) if (V[i] >= v) return N[i];
    return N[11];
}
static SMALL void brk_knobs(int32_t d1, int32_t d2, int32_t d3, int32_t d4, int32_t da)      /* a white key held: its own loop */
{
    keyset_t *k = &kset[br_key];
    char t[12];
    if (d1) {
        int i = 0; while (i < NKL - 1 && klen(KLO[i]) < klen(k->len)) i++;
        k->len = KLO[clamp(i + (d1 > 0 ? 1 : -1), 0, NKL - 1)]; app_say("LOOP", kl_name(k->len));
    }
    if (d2) { k->pitch = (int8_t)clamp(k->pitch + d2, -12, 12); num(t + 1, k->pitch < 0 ? -k->pitch : k->pitch); t[0] = k->pitch < 0 ? '-' : '+'; app_say("PITCH", t); }
    if (d3) { const int s = clamp((int32_t)KSTART(k) + d3, 0, 15); k->decay = (uint8_t)(KDEC(k) | (uint32_t)s << 4); num(t, s * 100 / 16); cat(t, "%"); app_say("START", t); }
    if (d4) { k->mode = (uint8_t)clamp(k->mode + (d4 > 0 ? 1 : -1), 0, NKMODE - 1); app_say(MODE[k->mode], ""); }
    if (da) { const int c = clamp((int32_t)KDEC(k) + (da > 0 ? 1 : -1), 0, 10); k->decay = (uint8_t)((k->decay & 0xF0u) | (uint32_t)c); num(t, c); app_say("FADE", c ? t : "OFF"); }
}
/* the take as steps (SEL + EDIT): a slice where it starts, and how long it goes on */
static uint32_t bt_len(void) { return btk.bars * 16u; }
static int bt_at(int k) { return btk.c[k] & BT_HIT ? (int)(btk.c[k] & 31u) - 1 : -1; }
static int bt_run(int k) { int l = 1; while (k + l < (int)bt_len() && l < 16 && (btk.c[k + l] & 31u) && !(btk.c[k + l] & BT_HIT)) l++; return l; }
static void bt_put(int k, int sl, int len, uint16_t pads)      /* sl -1: away */
{
    if (bt_at(k) >= 0) for (int i = bt_run(k) - 1; i >= 0; i--) btk.c[k + i] = 0;
    if (sl < 0) return;
    for (int i = 0; i < len && k + i < (int)bt_len() && !(i && (btk.c[k + i] & BT_HIT)); i++) btk.c[k + i] = (uint16_t)((uint32_t)(sl + 1) | (i ? 0u : BT_HIT) | pads);
}
static void bars_turn(int e, int32_t d)
{
    char v[16];
    ptk_t *t = 0;
    if (e != E_BREAK) {
        if (pt_on(e) == 2) { app_say("REC SETS THE LENGTH", ""); return; }
        if (!(t = tk_own(e))) return;
    }
    uint8_t *b = t ? &t->bars : &btk.bars;
    const int most = t ? 16 : 4, n = d > 0 ? *b * 2 : *b / 2;
    if (n < 1 || n > most) { num(v, *b); app_say(v, *b == 1 ? "BAR" : "BARS"); return; }
    if (t && d > 0) {                        /* twice as long: what it had, twice. What waited there is as it was */
        const int o = *b * 16, cap = e == E_PAD ? PT_PADS : PT_EV;
        int c = 0, there = 0;
        for (int i = 0; i < PT_EV; i++) if (t->e[i].len) { if (t->e[i].at >= o) there = 1; else c++; }
        if (!there && c * 2 <= cap)
            for (int i = 0, k = 0; i < cap && c; i++) {
                if (!t->e[i].len || t->e[i].at >= o) continue;
                while (k < cap && t->e[k].len) k++;
                if (k == cap) break;
                t->e[k] = t->e[i]; t->e[k].at = (uint8_t)(t->e[i].at + o); c--;
            }
    }
    *b = (uint8_t)n; ptk_new = 1;
    if (t) {
        t->x[0] = (uint8_t)(t->x[0] % n);
        for (int i = 0; i < PT_EV; i++) if (t->e[i].len > n * 16) t->e[i].len = (uint8_t)(n * 16);      /* what is past the end waits there */
    }
    num(v, n); app_say(v, n == 1 ? "BAR" : "BARS");
}
