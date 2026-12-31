/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH's screens (look.h draws them). Every page is a picture of what is there; what moves by itself (lights that go out, needles,
 * the sea) moves in look_tick, once a frame. */
static struct {
    uint8_t flash[NDR], seen[NDR], shot[NSHOTS];      /* the light of each hit, going out */
    uint8_t glow[2][48];                     /* the pianos' keys: they light at once and go out slowly */
    float lv[NLM], pk[NLM];                  /* the levels, and their peaks, 0..1 */
    float gr;                                /* what GLUE holds back, dB */
    float up, ph;                            /* the sea: how high, how far */
    float dial[4]; uint8_t dial_pg;          /* the needles */
    float rot, road, sp, curve;                  /* what turns, how far the track has run, how it bends */
    int8_t trail[9];                         /* the last keys of the bass's piano: its trail over the liquid */
    uint32_t t, page_t; uint8_t page;        /* the last frame; when this page came, for the liquid that brings it in */
} lk;
#include "scenes.h"

static const char *const EN4[4] = {"LOOPS", "SYNTH", "BASS", "DRUMS"};
static float ease(float a, float b, float k) { return a + (b - a) * (k > 1.0f ? 1.0f : k); }
static uint32_t beat_glow(void) { return st.playing ? 32u - ((uint32_t)song >> 27 & 31u) / 2u - (uint32_t)((uint32_t)(song >> 32) & 3u) * 4u : 0u; }      /* 32 on the beat, less until the next */

static void piano_tick(int e, int fade)
{
    const int low = e == E_BASS ? 17 : 41;
    uint32_t on[2] = {0, 0};
    int any = 0;
#define NOTE_ON(m) do { int i_ = (m) - low; while (i_ < 0) i_ += 12; while (i_ > 47) i_ -= 12; on[i_ >> 5] |= 1u << (i_ & 31); any = 1; } while (0)
    if (e == E_BASS) { if (bass_nt >= 0) NOTE_ON(bass_nt); }
    else {
        for (int i = 0; i < NVOICES; i++) if (vo[i].on && vo[i].gate) NOTE_ON((int)vo[i].nt);
        const int32_t snd = st.audition >= 0 ? st.audition : st.playing ? cur_chord : -1;
        if (!any && snd >= 0) { int8_t iv[6]; const int c = ch_notes(snd, iv); for (int k = 0; k < c; k++) NOTE_ON(scale_note(snd & 255) + ch_acc(snd) + iv[k]); }
    }
#undef NOTE_ON
    uint8_t *g = lk.glow[e == E_BASS];
    for (int i = 0; i < 48; i++) g[i] = on[i >> 5] >> (i & 31) & 1u ? 32 : (uint8_t)(g[i] > fade ? g[i] - fade : 0);
}
static void look_tick(void)
{
    const uint32_t now = plat_ms();
    uint32_t ms = now - lk.t;
    if (ms > 200u) ms = 200u;
    lk.t = now;
    const int fade = (int)ms * 255 / 260;
    for (int t = 0; t < NDR; t++) {
        lk.flash[t] = (uint8_t)(lk.flash[t] > fade ? lk.flash[t] - fade : 0);
        if (dr_seen[t] != lk.seen[t]) { lk.seen[t] = dr_seen[t]; lk.flash[t] = 255; }
    }
    for (uint32_t i = 0; i < NSHOTS; i++) lk.shot[i] = shot_voice((int)i) >= 0 ? 255 : (uint8_t)(lk.shot[i] > fade ? lk.shot[i] - fade : 0);
    const float k = (float)ms * 0.018f;
    for (int i = 0; i < NLM; i++) {
        const float v = fm_clampf(fm_sqrtf(fm_clampf(lv_pk[i], 0.0f, 1.0f) * 1.25f), 0.0f, 1.0f);      /* closer to how loud it is heard */
        lk.lv[i] = v > lk.lv[i] ? ease(lk.lv[i], v, k * 3.0f) : ease(lk.lv[i], v, k * 0.6f);
        if (!i) { const float gr = glue_gr + (1.0f - glue_sc) * 10.0f; lk.gr = ease(lk.gr, gr, k * (gr > lk.gr ? 6.0f : 2.0f)); }
        lk.pk[i] = lk.lv[i] > lk.pk[i] ? lk.lv[i] : lk.pk[i] - (float)ms * 0.0005f;
        if (lk.pk[i] < 0.0f) lk.pk[i] = 0.0f;
    }
    if (ui.page == PG_PAD || ui.page == PG_BASS) {
        const int e = ui.page == PG_BASS ? E_BASS : E_PAD;
        piano_tick(e, 1 + (int)ms / 12);
        lk.up = ease(lk.up, fm_clampf(e == E_BASS ? bass_lvl * 1.1f : pad_lvl * 9.0f, 0.0f, 1.0f), k * 0.33f);
        lk.ph = FRAC(lk.ph + (float)ms * (0.00005f + 0.00008f * lk.up));
        int at = -1;
        if (e == E_BASS) for (int i = 0; i < 48; i++) if (lk.glow[1][i] >= 32) at = i;
        if (at >= 0 && at != lk.trail[0]) { for (int i = 8; i > 0; i--) lk.trail[i] = lk.trail[i - 1]; lk.trail[0] = (int8_t)at; }
    }
    float sp = 1.0f;                         /* how fast the ground goes: with the song, and with what the hands do to it */
    if (ui.page == PG_BREAK) sp = brk_hand >> KP_REV & 1u ? -1.0f : brk_hand >> 5 & 1u ? 0.5f : brk_hand >> KP_TAPE & 1u ? 0.15f : brk_hand & 7u ? 1.8f : 1.0f;
    else if (bd_on) sp = 1.0f + 1.5f * bd_p;
    else if (lv_cut) sp = 0.3f;
    lk.sp = ease(lk.sp, st.playing ? sp : 0.0f, k * 0.25f);
    lk.road += (float)ms * st.bpm * lk.sp * 0.00006f;
    if (lk.road >= 64.0f) lk.road -= 64.0f;
    if (lk.road < 0.0f) lk.road += 64.0f;
    lk.rot = FRAC(lk.rot + (float)ms * (0.00003f + 0.00007f * lk.sp * lk.sp + (ui.page == PG_BASS || ui.page == PG_PAD ? 0.00012f * lk.up : 0.0f)) + 1.0f);
    lk.curve = ease(lk.curve, st.playing ? 0.95f * fm_sin_turns(FRAC((float)((uint32_t)(song >> 32) & 127u) / 128.0f)) : 0.0f, k * 0.12f);
    if (ui.page != lk.page) { lk.page = ui.page; lk.page_t = now; }
}
static int page_in(void) { const uint32_t t = plat_ms() - lk.page_t; return lk_slow || t > 180u ? 256 : (int)(t * 256u / 180u); }      /* 0..256: how much of a new page is in */
static SMALL void sweep(int32_t o)                 /* a new page comes in behind a liquid that runs over the screen */
{
    const int k = page_in();
    if (k >= 256) return;
    if (dry) { note((uint32_t)k, 99u); return; }
    const int32_t x = k * 290 / 256;
    for (int32_t y = 0; y < (int32_t)cv_h; y++) {
        const int32_t e = x - 6 + (int32_t)(5.0f * fm_sin_turns(FRAC((float)(y - o) * 0.021f + (float)k * 0.006f + 1.0f)));
        if (e < 240) cv_rect(e, y, 240 - e, 1, C_BLACK);
        uint16_t q[4];
        dth(q, HI, DEEP, 90u, y);
        row4(e - 14, y, 14, q);
        cv_rect(e - 15, y, 1, 1, SOFT); cv_rect(e, y, 2, 1, ICE);
    }
    for (int32_t y = 9 - (o & 31); y < (int32_t)cv_h; y += 32) if (y >= 0) bubble(x - 12 + (y >> 3 & 3), y, C_WHITE, 28);
}

static int32_t title(int32_t y, const char *s)          /* the flask and a name; where it ends */
{
    const int32_t in = (256 - page_in()) / 5;
    if (dry) note4(4 - in, y, 13, 13, HI); else gl_bits(4 - in, y - 1, RS_D, RS_W, RS_W, HI);
    ps_text(22 - in, y - 1, &FONT_S, s, INK);
    return 22 + ps_w(&FONT_S, s);
}
#define PLUS 1000                            /* a figure with its sign is shown as PLUS and it */
static SMALL void dial_col(int i, int32_t y, const char *nm, int32_t v, int32_t show, int mid, uint16_t c)      /* a knob: its name, its figure (show, -1 none) as bright as it is high, and a star on its line. v 0..1000 */
{
    const int32_t x = 6 + i * 59, w = 51, at = v * (w - 1) / 1000, z = mid ? w / 2 : 0;
    const uint32_t t = (uint32_t)(mid ? (v > 500 ? v - 500 : 500 - v) * 2 : v) * 32u / 1000u;
    char q[8];
    ps_text(x, y, &FONT_XS, nm, c);
    if (show >= 0) { const int32_t s = show - PLUS; if (show < PLUS - 99) num(q, show); else { q[0] = s < 0 ? '-' : '+'; num(q + (s ? 1 : 0), s < 0 ? -s : s); } ps_text(x, y + 10, &FONT_S, q, heat(11u + t * 21u / 32u)); }
    const int32_t b = y + (show >= 0 ? 25 : 17);
    box(x, b, w, 2, DIM0);
    if (mid) box(x + z, b - 2, 1, 6, TFAINT);
    if (at > z) gh(x + z, b, at - z, 2, w - z, RAW(28, 154, 15), heat(t)); else if (at < z) box(x + at, b, z - at, 2, heat(t / 2u + 8u));
    star(x + at, b, ICE, 26);
}

/* ---- the header ---- */
static SMALL void battery(int lv)
{
    const int usb = lv == 4, n = usb ? 3 : lv < 0 ? 0 : lv > 3 ? 3 : lv;
    box(223, 6, 13, 1, TFAINT); box(223, 14, 13, 1, TFAINT); box(222, 7, 1, 7, TFAINT); box(236, 7, 1, 7, TFAINT); box(237, 9, 1, 3, TFAINT);
    for (int k = 0; k < 3; k++) box(224 + k * 4, 8, 3, 5, k < n ? (usb ? ICE : HI) : DIM1);
}
static void draw_beats(void)                 /* the bar's four beats: each lights up and goes out; while REC counts in they fill */
{
    const int beat = st.playing ? (int)((uint32_t)(song >> 34) & 3u) : -1;
    const uint32_t g = beat_glow();
    for (int b = 0; b < 4; b++) {
        const uint32_t k = rec_arm ? (b <= beat ? 32u : 0u) : b == beat ? g : 0u;
        box(149 + b * 7, 8, 5, 5, mixc(b ? DIM0 : LINE, mixc(HI, ICE, k), k));
    }
}
static void draw_loopbar(void)               /* under the header: the bar going by; with samples recorded, their loop's bars */
{
    const int armed = rec_arm && !st.rec, loop_ = st.rec || armed || loop_n;
    if (!loop_) {
        const int32_t at = st.playing ? (int32_t)((uint32_t)(song >> 32) & 15u) : -1, x = at * 15 + (int32_t)((uint32_t)song >> 28) * 15 / 16;
        for (int i = 0; i < 16; i++) box(i * 15, 21, 14, 1, i == at ? HI : i & 3 ? DIM1 : LINE);      /* sixteen sixteenths */
        if (at >= 0) { gh(x - 40 < 0 ? 0 : x - 40, 22, x < 40 ? x : 40, 1, 40, DIM1, HI); star(x, 21, ICE, 32); }
        return;
    }
    const int n = loop_bars;
    const int32_t pos = st.playing ? loop_pos() : 0, bar = pos / 16, in = (pos % 16) * 16 + (int32_t)((uint32_t)song >> 28), gap = 2, w = (232 - (n - 1) * gap) / n;
    const uint16_t on = st.rec ? ICE : HI;
    for (int b = 0; b < n; b++) {
        const int32_t x = 4 + b * (w + gap), fill = armed || !st.playing ? 0 : b < bar ? w : b == bar ? w * in / 256 : 0;
        box(x, 21, w, 2, LINE);
        if (fill) box(x, 21, fill, 2, b == n - 1 && b == bar && (in >> 6 & 1) ? C_WHITE : on);
    }
}
static SMALL void draw_header(int32_t o)
{
    (void)o;
    static const char *const HOMES[5] = {"LIVE", "DRUMS", "LOOPS", "SYNTH", "BASS"};
    char head[24] = "", count[8] = "REC  4", v[8];
    const char *nm = "";                     /* what is on: the pattern, the break, the pad, the line */
    int wait = 0;
    if (ui.page == PG_MIDI || ui.page == PG_SMP || ui.page == PG_SEQ || ui.page == PG_LAY || ui.page == PG_LFO) {
        cat(head, ui.page == PG_MIDI ? "MIDI" : ui.page == PG_SMP ? "SAMPLES" : ui.page == PG_SEQ ? "SEQ" : ui.page == PG_LAY ? "LAYERS" : "ENV/LFO");
        if (ui.page == PG_LFO) nm = EN[ui.mod_to];
        if (ui.page == PG_LAY) nm = LYN[ui.lay];
        if (ui.page == PG_SMP) nm = "";
    } else {
        const int h = ui.home == PG_LIVE ? 0 : ui.home == PG_DRUM ? 1 : ui.home == PG_BREAK ? 2 : ui.home == PG_PAD ? 3 : 4;
        cat(head, HOMES[h]);
        if (h == 1) { nm = DPN[dr_next] + 2; wait = dr_next != dr_pat; }
        if (h == 2) { nm = brk_name(st.scn_next); wait = st.scn_next != st.scn; }
        if (h == 3) nm = PRE[st.pad].name;
        if (h == 4) { nm = BASSN[bass_pend[0] % NBASSX]; wait = bass_pend[0] != bass_sel[0]; }
    }
    if (ui.page == PG_PAD && ui.hold && st.audition >= 0) { v[0] = 0; head[0] = 0; chord_name(head, st.audition & 255, st.audition >> 8); }
    int msg = plat_ms() < ui.msg_until;
    if (rec_arm) { count[5] = (char)('4' - ((uint32_t)(song >> 34) & 3u)); msg = 1; }
    int32_t end;
    if (msg) {
        const char *m = rec_arm ? count : ui.msg;
        end = 12 + ps_w(&FONT_XS, m);
        chip(2, 3, end, 15, HI);
        ps_text(8, 6, &FONT_XS, m, C_BLACK);
    } else {
        const int32_t all = 22 + ps_w(&FONT_S, head) + 7 + ps_w(&FONT_S, nm);
        end = all < 148 || !nm[0] ? title(4, head) : 15;
        if (nm[0]) { if (end == 15) (void)title(4, ""); if (!wait || plat_ms() % 400u < 260u) ps_text(end + 7, 3, &FONT_S, nm, HI); }
        end = end + 7 + ps_w(&FONT_S, nm);
    }
    if (rec_arm || end < 146) draw_beats();
    draw_loopbar();
    num(v, (int32_t)(st.bpm + 0.5f));
    if (end < 178) {
        if (st.playing) { box(182, 6, 1, 9, HI); box(183, 7, 1, 7, HI); box(184, 8, 1, 5, HI); box(185, 9, 1, 3, HI); box(186, 10, 1, 1, HI); } else box(182, 8, 5, 5, TFAINT);
        ps_text(190, 3, &FONT_S, v, st.playing ? INK : SOFT);
    }
    battery(plat_battery());
    if (st.rec || pt_rec == 2 || loop_n) {   /* a dot by the battery: recording, or dim when there is a loop */
        const int r = st.rec || pt_rec == 2;
        box(215, 8, 4, 6, r ? C_WHITE : TFAINT); box(214, 9, 6, 4, r ? C_WHITE : TFAINT);
        if (r && plat_ms() % 600u < 300u) star(216, 10, ICE, 32);
    }
    if (ui.hold) { box(216, 2, 3, 1, ICE); box(215, 3, 1, 2, ICE); box(219, 3, 1, 2, ICE); box(214, 5, 7, 2, ICE); }      /* HOLD: a padlock */
}

/* ---- LIVE: the bench, and under it what sounds, the drums' tracks, the layers ---- */
static int blink(int on, int wait) { return wait && plat_ms() % 300u < 150u ? !on : on; }
static SMALL void draw_live(int32_t o)
{
    (void)o;
    static const char *const TN[NDR] = {"BD", "SD", "CP", "CH", "OH", "TM", "PC", "CY"}, *const BN[4] = {"ROLL", "SWEEP", "FULL", "CUT"};
    draw_track();
    for (int i = 0; i < 4; i++) {
        const int32_t x = 2 + i * 59;
        const int off = lv_mute >> i & 1u, on = blink(!off, lv_wait >> i & 1u);
        chip(x, 84, 57, 21, on ? PAN0 : DIM1);
        box(x, 86, 2, 17, on ? HI : LINE);
        emblem(i, x + 11, 94, i == E_BASS ? 6.5f : 5.0f + lk.lv[i], (uint32_t)(lk.lv[i] * 32.0f), on ? HI : TFAINT);
        ps_text(x + 21, 86, &FONT_XS, EN4[i], on ? INK : TFAINT);
        if (off) ps_text(x + 21, 95, &FONT_XS, "MUTE", TFAINT);
        else {
            const int32_t w = (int32_t)(lk.lv[i] * 32.0f), p = (int32_t)(lk.pk[i] * 32.0f);
            box(x + 21, 98, 32, 3, DIM1);
            if (w > 0) gh(x + 21, 98, w, 3, 32, RAW(35, 177, 18), ICE);
            if (p > 1) box(x + 20 + p, 97, 1, 5, ICE);
        }
    }
    const int all = !(lv_mute >> LM_DRUM & 1u);
    for (int t = 0; t < NDR; t++) {
        const int32_t x = 2 + t * 29 + (t >> 2) * 4;
        const uint32_t f = (uint32_t)lk.flash[t] >> 3;
        const int on = blink(all && !(dr_mute >> t & 1u), lv_dwait >> t & 1u);
        chip(x, 108, 27, 13, on ? mixc(PAN0, mixc(HI, ICE, f), f) : DIM1);
        center(x, 109, 27, &FONT_XS, TN[t], on ? (f > 16u ? C_BLACK : INK) : TFAINT);
    }
    const int sel = (int)(plat_buttons() >> B_SEL & 1u);
    for (int i = 0; i < 4 && !sel; i++) {    /* the layers: what each does now; an empty frame, one that is at 0 */
        const int32_t x = 2 + i * 59;
        const int off = ly_mute >> i & 1u || lv_mute >> LM_LAY & 1u, w = (int)(ly_now(i) * 51.0f);
        if (ly_v[i]) chip(x, 124, 57, 18, off ? DIM1 : PAN0); else frame(x, 124, 57, 18, LINE);
        center(x, 126, 57, &FONT_S, LYN[i], off || !ly_v[i] ? TFAINT : INK);
        if (ly_v[i] && !off) { box(x + 3, 139, 51, 2, DIM1); if (w > 0) gh(x + 3, 139, w, 2, 51, RAW(35, 177, 18), ICE); }
        if (ly_v[i] && off) box(x + 6, 132, 45, 1, TFAINT);
    }
    for (int i = 0; i < 4 && sel; i++) {     /* SEL held: the build-ups and the cut */
        const int32_t x = 2 + i * 59;
        const int act = i < 3 ? bd_on == i + 1 : lv_cut, on = i < 3 ? blink(act, bd_req == i + 1) : act;
        if (on) chip(x, 124, 57, 18, HI); else frame(x, 124, 57, 18, LINE);
        if (i < 3 && act) { const int32_t w = (int32_t)(53.0f * bd_p); box(x + 2, 138, 53, 2, C_BLACK); box(x + 2, 138, w, 2, C_WHITE); }
        center(x, 127 - (i < 3 && act ? 2 : 0), 57, &FONT_S, BN[i], on ? C_BLACK : SOFT);
    }
    sweep(0);
}

/* ---- DRUMS: the eight, alive; a row a track, the sixteen steps of the bar ---- */
static SMALL void draw_drums(int32_t o)
{
    (void)o;
    const dtrk_t *p = dpat[dr_next];
    gr(0, 0, 240, 41, C_BLACK, RAW(4, 35, 3));
    for (int t = 0; t < NDR; t++) {
        const int32_t cx = 15 + t * 30;
        const int me = t == dru.trk, off = dr_mute >> t & 1u;
        if (me) { gr(cx - 14, 0, 28, 41, RAW(7, 51, 5), RAW(31, 154, 15)); box(cx - 14, 40, 28, 2, ICE); }
        drum_shape(t, cx, 21, dset[t].kit, off, off ? 0u : (uint32_t)lk.flash[t] >> 3, me);
    }
    box(0, 41, 240, 1, LINE);
    for (int t = 0; t < NDR; t++) {
        const int32_t y = 45 + t * 12 + (t >> 2) * 2;
        const int me = t == dru.trk, off = dr_mute >> t & 1u;
        const uint32_t fl = off ? 0u : (uint32_t)lk.flash[t] >> 3;
        const int32_t now = st.playing ? (int32_t)((uint32_t)(song >> 32) / PQ_RATE[VS(V_DRUM).rate] % p[t].len) : -1;
        if (me) { box(0, y, 48, 11, HI); }
        ps_text(4, y, &FONT_XS, DRN[t], me ? C_BLACK : off ? TFAINT : mixc(SOFT, ICE, fl));
        if (off) box(3, y + 5, ps_w(&FONT_XS, DRN[t]) + 2, 1, me ? C_BLACK : SOFT);
        for (int k = 0; k < 16; k++) {
            const int32_t x = 51 + k * 11 + (k >> 2) * 4, b = k + 16 * dru.bar;
            const int on = p[t].on >> b & 1u, ac = p[t].acc >> b & 1u, here = b == now;
            if (b >= p[t].len) { box(x + 4, y + 5, 2, 1, DIM0); continue; }
            box(x, y, 10, 11, here ? RAW(38, 177, 18) : k & 4 ? RAW(5, 26, 4) : PAN0);
            if (on) {
                const uint16_t c = off ? TFAINT : here ? C_WHITE : ac ? ICE : HI;
                if (ac) box(x, y, 10, 11, c); else box(x + 1, y + 2, 8, 7, c);
                for (int r = dr_roll(&p[t], b); r > 0; r--) box(x + 1 + 2 * r, y + 2, 1, 7, C_BLACK);     /* a roll: cut in so many */
            } else if (me) box(x + 4, y + 5, 2, 1, HI);
        }
    }
    draw_menu();
    sweep(0);
}

/* ---- BREAK and BASS as steps (SEL + EDIT): the sixteen of the bar with what each plays ---- */
static SMALL void draw_eng(int32_t o)
{
    (void)o;
    const int e = eng_of(ui.page);
    const ptk_t *u = tk(E_BASS);
    const int now = eng_now(e), n = eng_len(e);
    const char *nm = e == E_BREAK ? brk_name(st.scn_next) : BASSN[bass_pend[0] % NBASSX];
    const int wait = e == E_BREAK ? st.scn_next != st.scn : bass_pend[0] != bass_sel[0];
    char t[40] = "", v[8];
    (void)nm; (void)wait;
    ps_text(8, 3, &FONT_S, "STEPS", INK);
    if (e == E_BREAK) cat(t, btk.only ? "SLICES ONLY" : "LOOP + SLICES");
    else { const uint32_t l = bass_pend[0] % NBASSX; cat(t, l >= NBASSL && bl_fix(l) ? "KEEPS THE KEY" : "FOLLOWS SYNTH"); }
    ps_text(56, 4, &FONT_XS, t, HI);
    t[0] = (char)('A' + ver_next[e]); t[1] = 0; cat(t, e != E_BREAK && !bs_seq ? " OFF  " : "  ");
    cat(t, "BAR "); num(v, dru.bar + 1); cat(t, v); cat(t, "  LEN "); num(v, n); cat(t, v);
    ps_right(232, 4, &FONT_XS, t, SOFT);
    int until = -1;                          /* how far the last step holds: a line over the cells it covers */
    for (int k = 0; k < 16 + 16 * dru.bar; k++) {
        const int ix = e == E_BREAK || k >= n ? -1 : bl_at(u, k), on = e == E_BREAK ? k < n && bt_at(k) >= 0 : ix >= 0;
        if (on) until = k + (e == E_BREAK ? bt_run(k) : u->e[ix].len);
        if (k < 16 * dru.bar) continue;
        const int c = k & 15, held = k == dru.step;
        const int32_t x = 3 + (c & 7) * 29 + (c >> 2 & 1) * 3, y = c < 8 ? 20 : 83;
        if (k >= n) { box(x + 11, y + 28, 5, 1, LINE); continue; }
        chip(x, y, 27, 57, held ? ICE : k == now ? HI : on ? mixc(NIGHT, HI, 20) : c & 4 ? RAW(5, 26, 4) : PAN0);
        if (c % 4 == 0) box(x + 2, y + 2, 3, 3, held || on ? C_WHITE : TFAINT);
        if (k < until) box(x, y + 50, 27, 3, ICE);
        if (!on) continue;
        t[0] = 0;
        int f1, f2;
        if (e == E_BREAK) { num(t, bt_at(k) + 1); f1 = btk.c[k] >> (6 + KP_REV) & 1u; f2 = btk.c[k] >> (6 + KP_R32) & 1u ? 2 : btk.c[k] >> (6 + KP_R16) & 1u; }
        else { cat(t, NOTEF[(BNOTE(u->e[ix].key) + sc_root + 26) % 12]); f1 = (int)(BFLAG(u->e[ix].key) & BF_ACC); f2 = (int)(BFLAG(u->e[ix].key) & BF_SLIDE); }
        center(x, y + 10, 27, &FONT_S, t, held || k == now ? C_BLACK : INK);
        if (f1) center(x, y + 24, 27, &FONT_XS, e == E_BREAK ? "REV" : "ACC", held || k == now ? C_BLACK : INK);
        if (f2) center(x, y + 35, 27, &FONT_XS, e == E_BASS ? "SL" : f2 == 2 ? "R32" : "R16", held || k == now ? C_BLACK : INK);
    }
    draw_menu();
    sweep(0);
}

static SMALL void take_head(int e)      /* the version, the length, REC */
{
    char t[40] = "", v[8];
    const int own = e != E_BREAK && pt_on(e), bars = own ? (pt_rec == 2 ? 1 + (pr_now > pr_org ? (int)((pr_now - pr_org) / 16u) : 0) : 0) : e != E_BREAK ? tk(e)->bars : btk.bars;
    for (int i = 0; i < NVER; i++) {         /* the four, and the one in hand */
        const char q[2] = {(char)('A' + i), 0};
        const int on = ver_next[e] == i;
        if (on) chip(6 + i * 13, 0, 12, 11, HI);
        center(6 + i * 13, 0, 13, &FONT_XS, q, on ? C_BLACK : TFAINT);
    }
    if (bars) { num(v, bars); cat(t, v); cat(t, bars == 1 ? " BAR" : " BARS"); }
    ps_right(234, 0, &FONT_XS, t, SOFT);
    if (own ? pt_rec == 2 || plat_ms() % 600u < 300u : st.rec) { chip(100, 0, 40, 11, C_WHITE); ps_text(115, 0, &FONT_XS, "REC", C_BLACK); star(107, 5, HI, 32); }
}

/* ---- LOOPS: the loop, and under it a gel with a lane a slice, the one that sounds lit; the sixteen keys; the take ---- */
static uint8_t bw_pk[224];
static void wave_look(void)                  /* a few columns a picture: the whole of it in half a second */
{
    static uint32_t at;
    for (int n = 0; n < 16; n++, at = (at + 1u) % 224u) {
        const uint32_t len = brk_len, a = at * len / 224u, b = (at + 1u) * len / 224u;
        int32_t m = 0;
        for (uint32_t i = a; i < b && i < PCM_MAX; i += 5u) { const int32_t v = brk_pcm[i] < 0 ? -brk_pcm[i] : brk_pcm[i]; if (v > m) m = v; }
        bw_pk[at] = (uint8_t)(m >> 7 > 255 ? 255 : m >> 7);
    }
}
static SMALL void draw_brk(int32_t o)
{
    (void)o;
    enum { SKY_ = 57, FLR_ = 40 };
    char t[24];
    const int live = st.playing || brk_busy, k = br_key;
    int bk = -1;
    for (int j = 0; j < NKP; j++) if (brk_hand >> j & 1u) bk = j;
    const float at = (float)brk_key + (float)brk_ph / 256.0f;
    const int32_t px = 8 + (int32_t)(at * 14.0f);
    take_head(E_BREAK);
    gr(0, 13, 240, SKY_ - 13, C_BLACK, RAW(8, 60, 6));
    if (live) gr(8 + brk_key * 14, 13, 14, SKY_ - 13, C_BLACK, RAW(45, 200, 20));
    for (int i = 0; i <= 16; i++) box(8 + i * 14, i & 3 ? SKY_ - 3 : 13, 1, i & 3 ? 3 : 3, i & 3 ? TFAINT : SOFT);
    for (int i = 0; i < 224; i++) {          /* the higher, the brighter; what has just sounded brighter still */
        const int32_t h = 1 + bw_pk[i] * 40 / 255, d = px - 8 - i;
        const int hot = live && d >= 0 && d < 14;
        box(8 + i, SKY_ - h, 1, h, hot ? C_WHITE : heat((uint32_t)bw_pk[i] * 24u / 255u + 1u));
        if (h > 6 && !hot) box(8 + i, SKY_ - h / 3, 1, h / 3, RAW(23, 131, 13));
    }
    float lo = (float)brk_key, hi = live ? lo + 1.0f : lo, bm = at;
    if (k >= 0) { const keyset_t *q = &kset[k]; lo = (float)k + (float)KSTART(q) / 16.0f; hi = lo + klen(q->len); if (hi > 16.0f) hi = 16.0f; bm = lo + (hi - lo) * (float)brk_ph / 256.0f; }
    gel(SKY_, FLR_, bw_pk, lk.road, lo, hi, live ? bm : -1.0f);
    box(0, SKY_, 240, 1, HI);
    if (live) box(px, 13, 1, SKY_ - 13, ICE);
    if (k >= 0) {                            /* a key held: its loop */
        const keyset_t *q = &kset[k];
        num(t, k + 1);
        chip(8, 17, 26, 16, HI); center(8, 19, 26, &FONT_S, t, C_BLACK);
        chip(36, 17, ps_w(&FONT_S, MODE[q->mode]) + 12, 16, C_BLACK); ps_text(42, 19, &FONT_S, MODE[q->mode], INK);
        ps_right(232, 20, &FONT_XS, "SEL: RESET", INK);
    } else if (bk >= 0) {                    /* a black key: what it does, large */
        const int32_t w = big_w(KPN[bk], 0), x = w < 226 ? 120 - w / 2 : 120 - ps_w(&FONT_S, KPN[bk]) / 2;
        const int32_t h = w < 226 ? 26 : 18, bw = 2 * (120 - x) + 14;
        chip(x - 7, 22, bw, h, HI);
        for (int i = 0; i < 4; i++) box(x - 7 + bw * i / 4 + (int32_t)(plat_ms() / 12u % (uint32_t)(bw / 4 - 5)), 22 + h - 3, 6, 2, C_BLACK);
        if (w < 226) (void)big_text(x, 24, KPN[bk], 0, C_BLACK); else ps_text(x, 25, &FONT_S, KPN[bk], C_BLACK);
    }
    for (int i = 0; i < 16; i++) {           /* the sixteen keys, at the foot of their lanes */
        const int own = kset[i].len != 2 || kset[i].pitch || kset[i].mode || kset[i].decay, on = k >= 0 ? k == i : live && brk_key == i;
        num(t, i + 1);
        box(8 + i * 14, SKY_ + FLR_, 13, 13, on ? ICE : i & 4 ? RAW(5, 26, 4) : PAN0);
        center(8 + i * 14, SKY_ + FLR_ + 1, 14, &FONT_XS, t, on ? C_BLACK : SOFT);
        if (own) box(8 + i * 14, SKY_ + FLR_ + 12, 13, 1, HI);
    }
    const int n = (int)bt_len(), now = eng_now(E_BREAK);
    box(8, 116, 224, 26, PAN1);
    for (int i = 0; i < n; i++) {            /* the take: the slices, and under them the black keys */
        const int32_t x = 8 + i * 224 / n, w = 8 + (i + 1) * 224 / n - x;
        const uint32_t c = btk.c[i];
        if (!(i & 15)) box(x, 116, 1, 26, TFAINT); else if (!(i & 3)) box(x, 116, 1, 3, LINE);
        if (c & 31u) { const uint32_t sl = (c & 31u) - 1u; const int32_t h = 4 + (int32_t)sl * 12 / 15; box(x, 135 - h, w - (w > 3), h, i == now ? C_WHITE : heat(sl * 2u + 1u)); if (c & BT_HIT) box(x, 118, 1, 17, ICE); }
        if (c >> 6) box(x, 137, w - (w > 3), 4, i == now ? C_WHITE : ICE);
    }
    if (now >= 0) { const int32_t x = 8 + now * 224 / n; box(x, 114, 2, 30, C_WHITE); }
    draw_menu();
    sweep(0);
}

/* ---- PADS and BASS: a piano with the notes that sound; the loop, a block a chord or a note; its name over a sea that rises with it; the sixteen keys ---- */
static int32_t piano_x(int i)                /* the middle of its key i, as the piano is drawn */
{
    static const uint8_t W[12] = {0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6};      /* white keys before it, from F */
    static const uint16_t BK = 0x52A;        /* F# G# A# C# D# */
    const int k = i % 12, b = BK >> k & 1;
    return 8 + (i / 12 * 7 + W[k]) * 8 + (b ? -1 : 3);
}
static SMALL void draw_piano(int e)
{
    const uint8_t *glow = lk.glow[e == E_BASS];
    box(8, 13, 224, 1, HI);
    for (int black = 0; black < 2; black++)
        for (int i = 0, w = 0; i < 48; i++) {
            const int pc = (i + 5) % 12, bk = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            const uint32_t g = glow[i];
            const int32_t x = 8 + w * 8;
            if (!bk) w++;
            if (bk != black) continue;
            if (!bk) {
                if (g > 4u) gr(x, 14, 7, 26, mixc(RAW(39, 133, 25), HI, g), mixc(RAW(87, 200, 53), C_WHITE, g));
                else { box(x, 14, 7, 26, RAW(60, 167, 37)); box(x, 36, 7, 4, RAW(96, 212, 58)); }
            } else {
                box(x - 3, 14, 5, 17, C_BLACK);
                box(x - 2, 14, 3, 15, mixc(RAW(8, 36, 6), ICE, g));
            }
        }
}
static SMALL void draw_loop(int e_)                /* its chords, each as long as it is, from the bar played first */
{
    const ptk_t *tp = tk(e_);
    const int live = pt_on(e_) == 2, bs = e_ == E_BASS;
    const uint32_t s16 = (uint32_t)(song >> 32);
    int n = (int)(tp->bars * 16u), org = (int)((uint32_t)(tp->x[0] % tp->bars) * 16u), now = st.playing ? (int)((s16 + (uint32_t)n - (uint32_t)org) % (uint32_t)n) : -1;
    if (live) { now = pr_now > pr_org ? (int)(pr_now - pr_org) : 0; org = (int)(pr_org & 255u); n = 64; while (n < 256 && now >= n) n *= 2; }
    box(8, 44, 224, 14, PAN1);
    for (int b = 1; b < n / 16; b++) box(8 + b * 224 * 16 / n, 44, 1, 14, TFAINT);
    if (pt_on(e_) == 1) return;
    for (int i = 0; i < PT_EV; i++) {
        const pev_t *e = &tp->e[i];
        if (!e->len || (!live && e->at >= n)) continue;
        const int m = live ? 256 : n, a0 = ((e->at - org) % m + m) % m;
        int z0 = a0 + e->len;
        if (live && z0 > now + 1) z0 = now + 1 > a0 ? now + 1 : a0 + 1;
        if (live && z0 > n) z0 = n;
        for (int part = 0; part < 2; part++) {       /* one that goes round is drawn in two */
            const int a = part ? 0 : a0, z = part ? z0 - n : z0 > n ? n : z0;
            if (z <= a) continue;
            const int32_t x = 8 + a * 224 / n;
            int32_t w = 8 + z * 224 / n - x - 1;
            if (w < 2) w = 2;
            const int on = now >= a && now < z, ac = bs && (BFLAG(e->key) & BF_ACC);
            const uint32_t ht = bs ? (uint32_t)(BNOTE(e->key) + 24) * 24u / 48u : 6u + (uint32_t)(e->key & 7) * 2u;      /* the higher, the brighter */
            box(x, 44, w, 14, on ? C_WHITE : mixc(heat(ht > 24u ? 24u : ht), NIGHT, 10));
            box(x, 44, w, ac ? 3 : 1, on || ac ? ICE : HI);
            if (part) continue;
            char q[16];
            const int fr = (e->key >> 8 & 31) == CH_FREE;
            if (bs) { q[0] = 0; cat(q, NOTEF[((BNOTE(e->key) + sc_root + 26) % 12 + 12) % 12]); }
            else chord_name(q, e->key & 255, fr ? (int32_t)CH_OPEN | (e->key >> 8 & 96) : e->key >> 8 & 127);
            const int r = q[1] == '#' || q[1] == 'b' ? 2 : 1;
            if ((fr && !bs) || ps_w(&FONT_XS, q) > w - 4) q[r] = 0;
            if (ps_w(&FONT_XS, q) <= w - (bs ? 0 : 2)) ps_text(x + (w > 11 ? 3 : 1), 46, &FONT_XS, q, on ? C_BLACK : C_WHITE);
        }
    }
    if (now >= 0) {                          /* where it is, between two sixteenths too */
        const int32_t x = 8 + (now * 224 + (live ? 0 : (int32_t)((uint32_t)song >> 27) * 7)) / n;
        box(x, 42, 2, 18, C_WHITE); star(x, 59, ICE, 32);
    }
}
static void sea(void)                        /* the liquid: three waves, one behind another, each lit at its crest; and the bubbles that leave it */
{
    static const float F[3] = {0.0062f, 0.0101f, 0.0151f}, S[3] = {1.0f, -2.0f, 3.0f};
    const uint16_t top[3] = {mixc(HI, DEEP, 14), mixc(HI, DEEP, 21), mixc(HI, NIGHT, 24)}, deep[3] = {RAW(10, 71, 7), RAW(5, 42, 4), RAW(2, 18, 2)}, edge[3] = {mixc(HI, ICE, 22), HI, mixc(HI, DEEP, 14)};
    uint16_t lut[3][16][4];                  /* in dots, as the rest */
    for (int l = 0; l < 3; l++) for (int32_t i = 0; i < 16; i++) dth(lut[l][i], top[l], deep[l], (uint32_t)i * 17u, i);
    const float up = lk.up, ph = lk.ph;
    for (uint32_t i = 0; i < 14u; i++) {     /* bubbles */
        const uint32_t h = (i + 1u) * 2654435761u;
        const float a = FRAC((float)(h >> 24) / 256.0f + ph * (float)(2u + (h & 3u))), v = up * (1.0f - a);
        const int32_t x = (int32_t)(h >> 8 & 255u) * 240 / 256 + (int32_t)(4.0f * fm_sin_turns(a)), y = 106 - (int32_t)(a * 34.0f);
        const uint32_t t = (uint32_t)(v * 30.0f);
        if (y > 62) bubble(x, y, i & 1u ? ICE : HI, t);
    }
    int32_t was[3] = {0, 0, 0};
    for (int32_t x = 0; x <= 240; x += 2) {
        int32_t y16[3];
        for (int l = 0; l < 3; l++) {
            const float w = fm_sin_turns(FRAC((float)x * F[l] + S[l] * ph + 4.0f)) + 0.5f * fm_sin_turns(FRAC((float)x * F[l] * 2.3f - S[l] * ph + 8.0f));
            const float h = (float)(12 - 4 * l) + up * (float)(10 - 2 * l) + w * (2.0f + up * 5.0f);
            y16[l] = (int32_t)((117.0f - (h < 1.0f ? 1.0f : h)) * 32.0f);
        }
        for (int c = x ? 0 : 1; c < 2; c++) {        /* the column between, and this one */
            const int32_t xx = x - 1 + c;
            if (xx >= 240) break;
            uint16_t *const p = &cv_px[xx];
            int32_t t[3], y[3], foot = 117;
            for (int l = 2; l >= 0; l--) {   /* the nearest first, each down to where one before it begins */
                t[l] = c ? y16[l] : (was[l] + y16[l]) / 2; y[l] = t[l] >> 5;
                const int32_t top_ = y[l] + 1;
                uint16_t *q = p + (uint32_t)top_ * 240u;
                for (int32_t r = top_, d = 0; r < foot; r++, q += 240, d++) *q = lut[l][d > 15 ? 15 : d][(xx + (d & 1) * 2) & 3];
                if (y[l] < foot) {           /* its crest, smooth between two dots */
                    const uint32_t f = (uint32_t)(t[l] & 31);
                    uint16_t *const a = p + (uint32_t)y[l] * 240u;
                    *a = swap16(mixc(l ? edge[2] : swap16(*a), edge[l], 32u - f));
                    if (top_ < foot) a[240] = swap16(mixc(swap16(a[240]), edge[l], f));
                    foot = y[l];
                }
            }
        }
        for (int l = 0; l < 3; l++) was[l] = y16[l];
    }
}
static SMALL void draw_take(int32_t o)
{
    (void)o;
    const int e = eng_of(ui.page), bs = e == E_BASS;
    char q[24];
    const int32_t snd = bs ? bass_nt : st.audition >= 0 ? st.audition : st.playing ? cur_chord : -1;
    const uint8_t *glow = lk.glow[bs];
    take_head(e);
    draw_piano(e);
    draw_loop(e);
    gr(0, 60, 240, 40, C_BLACK, RAW(9, 64, 6));
    {                                        /* a molecule, larger as it sounds, and an electron that goes round the SYNTH's with the loop */
        static const int8_t RING[12][4] = {{42, 0, 0, 40}, {21, 36, 0, 40}, {-21, 36, 0, 40}, {-42, 0, 0, 40}, {-21, -36, 0, 40}, {21, -36, 0, 40}, {80, 0, 0, 26}, {40, 69, 0, 26}, {-40, 69, 0, 26}, {-80, 0, 0, 26}, {-40, -69, 0, 26}, {40, -69, 0, 26}};
        static const uint8_t RB_[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 0}, {0, 6}, {1, 7}, {2, 8}, {3, 9}, {4, 10}, {5, 11}};
        static const int8_t CAGE[8][4] = {{0, 0, 0, 58}, {56, 40, 10, 38}, {-52, 44, -16, 38}, {4, -50, 48, 38}, {-10, -40, -58, 34}, {84, 14, 44, 26}, {-86, 16, 14, 26}, {12, 82, -20, 26}};
        static const uint8_t CB_[7][2] = {{0, 1}, {0, 2}, {0, 3}, {0, 4}, {1, 5}, {2, 6}, {0, 7}};
        const float r = 21.0f + 4.0f * lk.up;
        if (bs) molecule(194, 84, r, RING, 12, RB_, 12, 0.14f * fm_sin_turns(lk.rot), 0.07f);
        else {
            molecule(194, 84, r, CAGE, 8, CB_, 7, lk.rot, 0.06f);
            blob(194, 84, r * 1.5f, 1, 0.0f, 0.0f, 0.3f, mixc(NIGHT, HI, 14));
            if (st.playing) { const uint32_t n = tk(e)->bars * 16u; const float a = ((float)((uint32_t)(song >> 32) % (n ? n : 1u)) + (float)((uint32_t)song >> 24) / 256.0f) / (float)(n ? n : 1u); star(194 + (int32_t)(r * 1.5f * fm_sin_turns(FRAC(a + 0.25f))), 84 + (int32_t)(r * 0.45f * fm_sin_turns(a)), ICE, 32); }
        }
    }
    sea();
    if (bs) {                                /* the line's last notes, the oldest highest and faintest */
        for (int i = 7; i >= 0; i--) {
            const int32_t x = piano_x(lk.trail[i]), y = 88 - i * 3;
            if (lk.trail[i + 1] != lk.trail[i] && i < 7) line(x, y, piano_x(lk.trail[i + 1]), y - 3, mixc(HI, NIGHT, (uint32_t)(8 + i * 3)));
            star(x, y, i ? HI : ICE, (uint32_t)(i ? 24 - i * 2 : snd >= 0 ? 32 : 18));
        }
    } else {                                 /* the chord's notes joined, each under its key */
        int32_t lx = -1, ly = 0;
        for (int i = 0, n = 0; i < 48; i++) {
            if (glow[i] < 3) continue;
            const int32_t x = piano_x(i), y = 67 + (n & 1) * 9;
            if (lx >= 0) line(lx, ly, x, y, mixc(NIGHT, HI, glow[i]));
            lx = x; ly = y; n++;
        }
        for (int i = 0, n = 0; i < 48; i++) {
            if (glow[i] < 3) continue;
            const int32_t x = piano_x(i), y = 67 + (n++ & 1) * 9;
            star(x, y, ICE, glow[i]);
            if (snd >= 0 && glow[i] > 20) center(x - 10, y + 4, 21, &FONT_XS, (ch_acc(snd) > 0 ? NOTE12 : NOTEF)[(i + 5) % 12], ICE);
        }
    }
    if (snd >= 0) {                          /* its name, large; the bass's with its octave */
        int two;
        if (bs) { q[0] = 0; cat(q, NOTEF[snd % 12]); two = q[1] != 0; num(q + 1 + two, snd / 12 - 1); }
        else { const int fr = (snd >> 8 & 31) == CH_FREE; chord_name(q, snd & 255, fr ? (int32_t)CH_OPEN | (snd >> 8 & 96) : snd >> 8 & 127); two = q[1] == '#' || q[1] == 'b'; if (fr) q[1 + two] = 0; }
        for (int k = 0; k < 2; k++) (void)big_text(8 - k, 95 - k, q, 0, k ? C_WHITE : C_BLACK);
    } else if (pt_on(e) == 1) { if (plat_ms() % 800u < 560u) { chip(28, 82, 184, 17, HI); center(28, 84, 184, &FONT_S, bs ? "PLAY YOUR FIRST NOTE" : "PLAY THE FIRST SOUND", C_BLACK); } }
    else if (!pt_count(e)) { chip(70, 82, 100, 17, HI); center(70, 84, 100, &FONT_S, "PRESS REC", C_BLACK); }
    if (bs) ps_right(234, 105, &FONT_XS, BSN[bs_snd], C_WHITE);
    for (int i = 0; i < 16; i++) {           /* the keys */
        const int32_t x = 4 + i * 232 / 16, d = i + 2;
        const int rt = d % 7 == 0, on = bs ? snd >= 0 && snd == bass_key(i) : snd >= 0 && ((snd & 255) == d || ((snd >> 8 & 31) == CH_FREE && d > (snd & 255) && (snd >> (15 + d - (snd & 255)) & 1)));
        chip(x, 120, 13, 23, on ? C_WHITE : rt ? mixc(NIGHT, HI, 22) : PAN0);
        box(x + 1, 140, 11, 2, on ? HI : rt ? ICE : LINE);
        chord_name(q, d, (int32_t)CH_OPEN | (bs ? 0 : acc > 0 ? 32 : acc < 0 ? 64 : 0));
        q[q[1] == '#' || q[1] == 'b' ? 2 : 1] = 0;
        center(x, 125, 13, &FONT_XS, q, on ? C_BLACK : rt ? C_WHITE : RAW(173, 255, 120));
    }
    draw_menu();
    sweep(0);
}

/* ---- MIDI ---- */
static SMALL void draw_midi(int32_t o)
{
    (void)o;
    char t[32], v[8];
    const int half = (plat_buttons() >> B_SEL & 1u) || ui.alt, md = mset[MS_CLOCK];
    t[0] = 0;
    cat(t, md == CK_OFF ? "NO SYNC " : md == CK_SEND ? "SENDING " : ck_far && dl.n ? "CLOCK NOT IN 80-220" : ck_on ? "FOLLOWING " : "INTERNAL ");
    if (md != CK_FOLLOW || !ck_far || !dl.n) { num(v, (int32_t)(st.bpm + 0.5f)); cat(t, v); cat(t, " BPM"); }
    topo(0, 5);
    ps_text(8, 5, &FONT_S, t, ck_on || md == CK_SEND ? HI : INK);
    if (ck_on || md == CK_SEND) star(228, 11, ICE, 10u + beat_glow() * 22u / 32u);
    t[0] = 0;
    if (ck_join) cat(t, "COMES IN AT THE NEXT BAR");
    else if (midi_ch && plat_ms() - midi_ms < 2000u) { cat(t, "NOTE IN: CHANNEL "); num(v, midi_ch); cat(t, v); }
    else cat(t, md == CK_FOLLOW && !ck_on ? "WAITING FOR A MIDI CLOCK" : ck_run ? "THE MASTER IS RUNNING" : "");
    ps_text(8, 25, &FONT_XS, t, SOFT);
    for (int h = 0; h < 2; h++)
        for (int k = 0; k < 4; k++) {
            const int i = h * 4 + k, x = mset[i], me = h == half;
            const int32_t px = 6 + h * 118, y = 43 + k * 25;
            chip(px - 2, y - 2, 113, 21, me ? PAN0 : DIM1); if (me) box(px - 2, y, 2, 17, HI);
            ps_text(px + 7, y + 4, &FONT_XS, h ? EN[k] : MSN[i], me ? INK : SOFT);
            t[0] = 0;
            if (h) { if (!x) cat(t, "OFF"); else if (x == (int)CH_ALL) cat(t, "THE REST"); else { cat(t, "CH "); num(v, x); cat(t, v); } }
            else if (i == MS_CLOCK) cat(t, x == CK_FOLLOW ? "FOLLOW" : x == CK_SEND ? "SEND" : "OFF");
            else if (i == MS_OFFS) { cat(t, x > 20 ? "+" : x < 20 ? "-" : ""); num(v, x > 20 ? x - 20 : 20 - x); cat(t, v); cat(t, " MS"); }
            else cat(t, x ? "ON" : "OFF");
            ps_right(px + 105, y + 4, &FONT_XS, t, me ? HI : SOFT);
        }
    sweep(0);
}

/* ---- SEQ: a row an engine: its four versions, and what the one in hand is like ---- */
static SMALL void draw_seq(int32_t o)
{
    (void)o;
    char t[32], v[8];
    for (int e = 0; e < NENG; e++) {
        const int32_t y = 2 + e * 28;
        const int me = e == ui.seq_to, tr = VS(e).tr, live = seq_is_on(e) || e == E_BREAK;
        if (me) { box(0, y - 1, 240, 27, RAW(9, 64, 6)); box(0, y - 1, 2, 27, ICE); }
        emblem(e, 14, y + 9, 6.5f + lk.lv[e] * 2.0f, (uint32_t)(lk.lv[e] * 32.0f), live ? HI : TFAINT);
        ps_text(26, y + 4, &FONT_XS, EN[e], live ? (me ? INK : HI) : TFAINT);
        for (int i = 0; i < NVER; i++) {
            const int in = ver_next[e] == i, now = ver[e] == i, on = in && !(!now && plat_ms() % 300u < 150u);
            const int32_t x = 62 + i * 23;
            chip(x, y + 2, 21, 20, on ? HI : PAN0);
            if (now && !on) frame(x, y + 2, 21, 20, ICE);
            t[0] = (char)('A' + i); t[1] = 0;
            center(x, y + 6, 21, &FONT_S, t, on ? C_BLACK : SOFT);
        }
        t[0] = 0;
        if (e != E_DRUM) { num(v, eng_len(e) / 16); cat(t, v); cat(t, eng_len(e) == 16 ? " BAR" : " BARS"); }
        else { num(v, eng_len(e)); cat(t, v); cat(t, " x "); cat(t, RN[VS(e).rate]); }
        ps_text(162, y + 2, &FONT_XS, t, me ? INK : SOFT);
        t[0] = 0; cat(t, tr < 0 ? "PITCH -" : "PITCH +"); num(v, tr < 0 ? -tr : tr); cat(t, v);
        ps_text(162, y + 13, &FONT_XS, t, tr ? HI : TFAINT);
        if (st.playing && live) {            /* how far into it: a line under its name */
            const int n = eng_len(e);
            box(26, y + 18, 30, 2, LINE); gh(26, y + 18, 30 * (eng_now(e) + 1) / (n > 0 ? n : 1), 2, 30, RAW(35, 177, 18), ICE);
        }
    }
    t[0] = 0; cat(t, NOTE12[(sc_root + 2) % 12]); cat(t, " "); cat(t, SCALES[sc_type].name);
    ps_text(8, 114, &FONT_XS, "SCALE", SOFT);
    ps_text(8, 124, &FONT_S, t, INK);
    { const int w0 = 150; uint32_t in = 0; for (int i = 0; i < 7; i++) in |= 1u << ((sc_semi(i) + sc_root + 26) % 12);      /* its notes, on a small keyboard */
      for (int i = 0, w = 0; i < 12; i++) { const int bk = 0x54A >> i & 1, on = in >> i & 1u; if (!bk) { box(w0 + w * 12, 114, 11, 24, on ? HI : PAN0); w++; } }
      for (int i = 0, w = 0; i < 12; i++) { const int bk = 0x54A >> i & 1, on = in >> i & 1u; if (bk) { box(w0 + w * 12 - 4, 114, 7, 14, C_BLACK); box(w0 + w * 12 - 3, 114, 5, 13, on ? ICE : LINE); } else w++; } }
    draw_menu();
    sweep(0);
}

/* ---- the samples: a row each, its four knobs as four small bars ---- */
static SMALL void draw_smp(int32_t o)
{
    (void)o;
    for (uint32_t i = 0; i < NSHOTS; i++) {
        const int32_t y = 1 + (int32_t)i * 13;
        const int me = i == ui.smp;
        const uint32_t on = (uint32_t)lk.shot[i] >> 3;
        if (me) { box(0, y - 1, 240, 13, RAW(13, 83, 8)); box(0, y - 1, 2, 13, ICE); }
        if (on > 4u) blob(11, y + 5, 4.0f + (float)on * 0.06f, 7, 0.3f, lk.rot * 4.0f, 1.0f, ICE); else blob(11, y + 5, 3.5f, 3, 0.12f, (float)i * 0.3f, 1.0f, me ? HI : TFAINT);
        ps_text(22, y, &FONT_XS, SHOTS[i].name, mixc(me ? INK : SOFT, C_WHITE, on));
        for (int k = 0; k < NSP; k++) {
            const int32_t x = 128 + k * 28, v = smpp[i][k], mid = k == SP_TUNE || k == SP_FILT, a = mid ? (v < 50 ? v : 50) : 0, b = mid ? (v < 50 ? 50 : v) : v;
            box(x, y + 5, 24, 2, me ? TFAINT : DIM0);
            box(x + a * 24 / 100, y + 5, (b - a) * 24 / 100, 2, heat((uint32_t)(b - a) * (mid ? 56u : 28u) / 100u));
            box(x + v * 23 / 100, y + 3, 2, 6, me ? C_WHITE : HI);
        }
    }
    sweep(0);
}

/* ---- ENV/LFO: the shape and the movement of an engine, drawn, and its eight knobs. LAYERS: the same page for a layer ---- */
static SMALL void tabs(const char *const *names, int n, int at, int32_t o)
{
    const int32_t w = 238 / n;
    for (int i = 0; i < n; i++) {
        const int32_t x = 1 + w * i;
        chip(x, o + 3, w - 2, 15, i == at ? HI : PAN0);
        center(x, o + 5, w - 2, &FONT_XS, names[i], i == at ? C_BLACK : SOFT);
    }
}
static void trace(int32_t x, int32_t y0, int32_t h, const float *v, int n, int me)      /* a line through n heights (0..1), as bright as it is high, dots under it. Not when dry */
{
    int32_t was = 0;
    for (int i = 0; i < n; i++) {
        const float q = fm_clampf(v[i], 0.0f, 1.0f);
        const int32_t y = y0 + (int32_t)((1.0f - q) * (float)(h - 2)), a = !i || was > y ? y : was, b = i && was > y ? was : y;
        const uint32_t t = (uint32_t)(q * 32.0f);
        const uint16_t c = me ? heat(t) : mixc(NIGHT, heat(t), 18), u = mixc(NIGHT, HI, me ? 8u + t / 3u : 9u);
        for (int32_t r = b + 1; r < y0 + h; r++) if ((uint32_t)r < cv_h && BAY[r & 3][(x + i) & 3] >= (r - y) * 16 / h) cv_pset(x + i, r, u);
        cv_rect(x + i, a, 1, b - a + 2, c);
        was = y;
    }
}
static void lay_shape(int l, float *v)       /* a bar of it, as its knobs make it: 113 heights */
{
    const float n = (float)ly_v[l] * 0.009f, c = 16.0f / 113.0f, len = ly_x(l, LP_B, -0.05f), ch = (float)ly_p[l][LP_C] * 0.02f;
    float e = 0.0f;
    int was = -1;
    for (int i = 0; i < 113; i++) {
        const int at = i * 16 / 113, q = at & 3, hit = at != was;
        const uint32_t h = ly_hash((uint32_t)at + 5u);
        const float x = (float)i / 113.0f;
        was = at;
        if (l == LY_RUMBLE) { if (hit && q) e = q == 1 ? 0.62f : q == 2 ? 1.0f : 0.8f; e *= 1.0f - fm_clampf(0.55f * c * len, 0.0f, 0.5f); v[i] = e * n; }
        else if (l == LY_PULSE) { if (hit && !((uint32_t)at % ly_every())) e = 0.6f + 0.4f * (float)(h & 255u) / 255.0f; e *= 1.0f - fm_clampf(0.95f * c * len, 0.0f, 0.5f); v[i] = e * n; }
        else if (l == LY_STEAM) { if (hit) { e = 0.3f + 0.7f * (float)(h & 255u) / 255.0f; if (ch < 1.0f) e = 1.0f - ch * (1.0f - e); else if ((float)(h >> 8 & 255u) < (ch - 1.0f) * 170.0f) e = 0.0f; } v[i] = e * n * (0.82f + 0.18f * fm_sin_turns(FRAC(x * (5.0f + (float)ly_p[l][LP_A] * 0.4f)))); }
        else { const float b = 0.3f * ly_x(l, LP_C, 0.03f); v[i] = n * (0.5f + 0.24f * fm_sin_turns(FRAC(x * 6.0f + 0.12f * b * fm_sin_turns(FRAC(x * 17.0f)))) + 0.24f * fm_sin_turns(FRAC(x * (6.0f + (float)ly_p[l][LP_B] * 0.06f)))); }
    }
}
static SMALL void draw_mod(int32_t o)
{
    (void)o;
    const int lay = ui.page == PG_LAY, alt = (plat_buttons() >> B_SEL & 1u) || ui.alt, half = lay ? alt : !alt, e = lay ? ui.lay : ui.mod_to;
    if (lay) {
        tabs(LYN, NLY, e, 0);
        for (int i = 0; i < NLY; i++) if (!ly_v[i] || ly_mute >> i & 1u || lv_mute >> LM_LAY & 1u) box(10 + i * 59, 10, 40, 1, i == e ? C_BLACK : SOFT);      /* struck out: it is not heard */
    } else tabs(EN, NENG, e, 0);
    for (int h = 0; h < 2; h++) {
        const int32_t x = 4 + h * 119;
        const int me = h == half;
        const knob_t *q = lay ? LYK[e][h] : MK[e][h];
        box(x, 23, 113, 46, me ? PAN1 : C_BLACK);
        for (int i = 0; i < 5; i++) box(x + i * 28, 23, 1, i ? 46 : 46, DIM1);
        box(x, 69, 113, 1, me ? HI : LINE);
        for (int k = 0; k < 4; k++) if (dry) note(*q[k].v, (uint32_t)k);
        if (lay && !dry) {
            float *const v = scr;
            if (!h) {
                lay_shape(e, v);
                trace(x, 26, 42, v, 113, me);
                if (st.playing) { const int32_t a = (int32_t)(((float)((uint32_t)(song >> 32) & 15u) + (float)((uint32_t)song >> 24) / 256.0f) * 7.0f); star(x + a, 26 + (int32_t)((1.0f - fm_clampf(v[a], 0.0f, 1.0f)) * 40.0f), ICE, 32); }
            } else for (int i = 0; i < NLY; i++) {      /* the four of them, as they sound */
                const int off = !ly_v[i] || ly_mute >> i & 1u;
                tube(x + 15 + i * 28, 66, 6, 40, ly_v[i] ? 0.08f + 0.9f * ly_now(i) : 0.0f, lk.road * 0.25f, i == e ? 22u : 8u, off, (uint32_t)i);
                if (i == e) box(x + 8 + i * 28, 67, 14, 2, ICE);
            }
        } else if (lay) { if (st.playing) note(plat_ms() / 50u, 3u); note(ly_mute, (uint32_t)e); for (int i = 0; i < NLY; i++) note(ly_v[i], 4u); }
        else if (!dry) {
            float *const v = scr;
            if (!h) {                        /* up, and down: attack, and decay or release; the bass: its filter's */
                const float a = e == E_BASS ? 0.0f : (float)*q[0].v * 0.35f, d = 6.0f + (float)*q[e == E_BASS ? 3 : 1].v * 0.75f, top = e == E_BASS ? 0.25f + (float)*q[2].v * 0.0065f : 0.92f, lo = e == E_BASS ? (float)*q[0].v * 0.003f : 0.0f;
                for (int i = 0; i < 113; i++) { const float t = (float)i - 4.0f; v[i] = t < 0.0f ? lo : t < a ? top * t / a : lo + (top - lo) * fm_expf(-(t - a) / d * 1.6f); }
            } else {                         /* the wave, as deep as the deepest of the three, going by */
                const int deep = *q[0].v > *q[1].v ? (*q[0].v > *q[3].v ? *q[0].v : *q[3].v) : *q[1].v > *q[3].v ? *q[1].v : *q[3].v;
                const float f = 1.0f + (float)*q[2].v * 0.06f, p = FRAC((float)(plat_ms() & 4095u) / 4096.0f * (float)(int)(1.0f + f));
                for (int i = 0; i < 113; i++) v[i] = 0.5f + (0.04f + (float)deep * 0.0042f) * fm_sin_turns(FRAC((float)i / 113.0f * f + p + 1.0f));
            }
            trace(x, 26, 42, v, 113, me);
            if (me) for (int i = 0; i < 3; i++) { const int32_t a = h ? 14 + i * 42 : i ? 30 + i * 30 : 4 + (int32_t)(e == E_BASS ? 0.0f : (float)*q[0].v * 0.35f); star(x + a, 26 + (int32_t)((1.0f - v[a]) * 40.0f), ICE, 32); }
        } else if (h) note(plat_ms() / 50u, 3u);
        if (!lay) ps_right(x + 109, 24, &FONT_XS, h ? "LFO" : "ENV", me ? INK : SOFT);
        for (int k = 0; k < 4; k++) {
            const int32_t y = 72 + k * 18;
            char t[8];
            ps_text(x + 2, y, &FONT_XS, q[k].name, me ? INK : SOFT);
            num(t, *q[k].v);
            ps_right(x + 112, y, &FONT_XS, t, me ? heat((uint32_t)*q[k].v * 24u / 100u + 8u) : SOFT);
            box(x + 2, y + 13, 110, 1, DIM0);
            gh(x + 2, y + 13, 110 * *q[k].v / 100, 1, 110, RAW(28, 154, 15), me ? ICE : SOFT);
            star(x + 2 + 109 * *q[k].v / 100, y + 13, me ? ICE : SOFT, me ? 24 : 12);
        }
    }
    draw_menu();
    sweep(0);
}

/* ---- the foot of the screen: what the hands can do, and the four knobs as dials ---- */
static SMALL void draw_eng_strip(int e)
{
    static const char *const A[3][2] = {{"HOLD A WHITE KEY: IT LOOPS", "WHITE: STEP    BLACK: SLICE"}, {"", ""}, {"", "WHITE: STEP    BLACK: NOTE"}};
    static const char *const B[3] = {"BLACK: ROLLS AND FX   11: ERASE", "", "ALGO: SOUND    SELECT: LENGTH"};
    char t[40] = "";
    const char *a = A[e][e != E_PAD && (eng_steps >> e & 1u)], *b = B[e];
    const int loop = e == E_PAD || (e == E_BASS && !(eng_steps >> e & 1u)), rc = pt_on(e);
    if (loop) {                              /* PADS and BASS: what REC does next */
        a = rc == 1 ? "THE LOOP STARTS WITH IT   REC: CANCEL" : rc ? "REC AGAIN: IT LOOPS   11: START OVER" : pt_count(e) ? "REC: NEW LOOP   11: CLEAR" : e == E_PAD ? "REC, PLAY, REC: IT LOOPS" : "REC, PLAY NOTES, REC: IT LOOPS";
        b = e == E_BASS ? (rc ? "HOLD 5: ACCENT  6: SLIDE  7 8: OCTAVE" : "1-4: SOUND  5-8: HOLD  SEL+PLAY: IDEAS") : rc ? "BLACK 1-8: COLOUR   9: CHORDS/NOTES" : "1-8: COLOUR  9: NOTES  SEL+PLAY: DICE";
    }
    hint(6, 2, a);
    hint(6, 12, b);
    if (e != E_BREAK) { cat(t, NOTE12[(sc_root + 2) % 12]); cat(t, " "); cat(t, SCALES[sc_type].name); }
    else cat(t, btk.only ? "SLICES ONLY" : "LOOP + SLICES");
    if (e == E_PAD) { cat(t, "   "); cat(t, pad_free ? "NOTES" : col_name()); cat(t, "   "); cat(t, QTN[VS(V_PAD).rate & 3u]); }
    if (e == E_BASS) { cat(t, "   "); cat(t, BSN[bs_snd]); cat(t, "   "); cat(t, QBN[VS(V_BASS).rate & 3u]); }
    ps_text(6, 22, &FONT_XS, t, HI);
}
static SMALL void draw_drum_strip(void)            /* the sound in hand, the pattern's version and bar */
{
    const int k = dru.trk;
    char t[24];
    ps_text(6, 3, &FONT_S, DRN[k], INK);
    ps_text(12 + ps_w(&FONT_S, DRN[k]), 3, &FONT_S, KITN[dset[k].kit & 1], HI);
    for (int i = 0; i < NVER; i++) { const char q[2] = {(char)('A' + i), 0}; const int on = ver_next[V_DRUM] == i; if (on) chip(128 + i * 13, 3, 12, 11, HI); center(128 + i * 13, 3, 13, &FONT_XS, q, on ? C_BLACK : TFAINT); }
    for (int i = 0; i < 2; i++) box(196 + i * 19, 6, 17, 5, i == dru.bar ? ICE : DIM0);
    t[0] = 0; cat(t, "SWING "); num(t + 6, dr_swing);
    ps_text(6, 21, &FONT_XS, t, dr_swing ? HI : SOFT);
    t[0] = 0; cat(t, "LEN "); num(t + 4, dpat[dr_next][k].len);
    ps_text(62, 21, &FONT_XS, t, dpat[dr_next][k].len < DR_STEPS ? HI : SOFT);
}
static SMALL void draw_live_strip(void)            /* the tempo, large */
{
    char t[32];
    num(t, (int32_t)(st.bpm + 0.5f));
    const int32_t x = big_text(4, 6, t, 0, INK);
    ps_text(x + 3, 17, &FONT_XS, "BPM", st.playing ? HI : SOFT);
    static const char *const BN[3] = {"ROLL", "SWEEP", "FULL"};
    char v[8];
    t[0] = 0;
    if (lv_cut) cat(t, "CUT");
    else if (bd_on) { cat(t, BN[bd_on - 1]); cat(t, " "); num(v, bd_len > bd_done ? bd_len - bd_done : 0); cat(t, v); }      /* the bars left */
    else if (bd_req) cat(t, BN[bd_req - 1]);
    else { cat(t, "BUILD "); num(t + 6, bd_bars); cat(t, bd_bars == 1 ? " BAR" : " BARS"); }
    if (bd_on || lv_cut || !bd_req || plat_ms() % 300u < 150u) ps_right(234, 3, &FONT_S, t, bd_on || lv_cut ? HI : INK);
    if (bd_on) { box(154, 18, 80, 2, DIM0); box(154, 18, (int32_t)(80.0f * bd_p), 2, ICE); }
    ps_text(x + 30, 22, &FONT_XS, "SEL: BUILD", TFAINT);
    ps_text(x + 30, 5, &FONT_XS, brk_name(st.scn_next), st.scn_next == st.scn ? SOFT : HI);
}
static int is_mid(const char *n)             /* its zero is in the middle */
{
    static const char *const M[6] = {"FILTER", "TUNE", "PITCH", "ALL FILT", "OFFSET", "PAN"};
    for (int i = 0; i < 6; i++) if (same_text(n, M[i])) return 1;
    return 0;
}
static SMALL void draw_foot(int32_t o)
{
    (void)o;
    const int e = eng_of(ui.page), sel = (plat_buttons() >> B_SEL & 1u) || ui.alt, own = e >= 0 && e != E_DRUM;
    box(0, 0, 240, 1, LINE);
    if (own) draw_eng_strip(e);
    else if (ui.page == PG_DRUM) draw_drum_strip();
    else if (ui.page == PG_LIVE) draw_live_strip();
    else if (ui.page == PG_SMP) {
        hint(6, 2, "BLACK: SAMPLE    WHITE: IN KEY");
        hint(6, 12, "SEL+BLACK: RESET    REC: RECORD");
        ps_text(6, 21, &FONT_S, SHOTS[ui.smp].name, HI);
    } else if (ui.page == PG_SEQ) {
        hint(6, 2, "WHITE: A B C D OF EACH ENGINE");
        hint(6, 12, "BLACK 1-4: ALL   5-8: COPY TO");
        hint(6, 22, "PRESETS: SCALE    SEL+SEQ: MIDI");
    } else if (ui.page == PG_MIDI) {
        hint(6, 2, "FOLLOW: USB OR MIDI JACK");
        hint(6, 12, "SEND: OVER USB ONLY");
        hint(6, 22, "SEL: CHANNELS    SEQ: OUT");
    } else if (ui.page == PG_LAY) {
        hint(6, 2, sel ? "SELECT: LAYER    SEL: SOUND KNOBS" : "SELECT: LAYER    SEL: SPACE KNOBS");
        hint(6, 12, "WHITE 1-4: LAYER    13-16: MUTE");
        hint(6, 22, "SEL+WHITE 1-4: RESET    ENV: OUT");
    } else {                                 /* ENV/LFO */
        hint(6, 4, "SELECT: ENGINE");
        hint(6, 16, sel ? "SEL: LFO KNOBS    KEYS: PLAY IT" : "SEL: ENV KNOBS    KEYS: PLAY IT");
    }
    if (IS_HOME(ui.page))                    /* where HOME goes */
        ps_right(234, 22, &FONT_XS, ui.page == PG_LIVE ? "HOME: DRUMS" : ui.page == PG_DRUM ? "HOME: LOOPS" : ui.page == PG_BREAK ? "HOME: SYNTH" : ui.page == PG_PAD ? "HOME: BASS" : "HOME: LIVE", TFAINT);
    const int drm = ui.page == PG_DRUM, all = drm && sel, figure = ui.page != PG_SEQ && ui.page != PG_MIDI && !(e == E_BREAK && br_key >= 0);
    const char *KN[4];
    int32_t v[4];
    for (int i = 0; i < 4; i++) {            /* each knob: its name and its value; -1 the tempo, -2 no dial */
        static const char *const LK[4] = {"FILTER", "SPACE", "ECHO", "BPM"}, *const DK[2][4] = {{"LEVEL", "TUNE", "DECAY", "FILTER"}, {"ALL LEV", "ALL FILT", "ALL REV", "BPM"}};
        const int32_t lv[4] = {lv_filt, st.space, lv_echo, -1}, dk[2][4] = {{dset[dru.trk].lvl, dset[dru.trk].tune, dset[dru.trk].dec, dset[dru.trk].flt}, {dr_vol, st.djf[T_DRUM], fx_am[T_DRUM][AM_REVERB], -1}};
        if (e >= 0 && dru.step >= 0) { KN[i] = HK[e][i]; v[i] = -2; }
        else if (e == E_BREAK && br_key >= 0) {
            static const char *const LN[4] = {"LOOP", "PITCH", "START", "MODE"};
            const keyset_t *q = &kset[br_key];
            int li = 0; while (li < NKL - 1 && klen(KLO[li]) < klen(q->len)) li++;
            const int32_t kv[4] = {li * 100 / (NKL - 1), (q->pitch + 12) * 100 / 24, KSTART(q) * 100 / 15, q->mode * 100 / (NKMODE - 1)};
            KN[i] = i ? LN[i] : kl_name(q->len); v[i] = kv[i];
        }
        else if (own) { KN[i] = EK[e][sel][i].name; v[i] = EK[e][sel][i].v ? *EK[e][sel][i].v : (VS(E_BREAK).tr + 12) * 100 / 24; }
        else if (ui.page == PG_LFO || ui.page == PG_LAY) { const knob_t *q = ui.page == PG_LAY ? &LYK[ui.lay][sel][i] : &MK[ui.mod_to][!sel][i]; KN[i] = q->name; v[i] = *q->v; }
        else if (ui.page == PG_SMP) {
            static const uint8_t A[4] = {AM_REVERB, AM_DELAY, AM_DRIVE, AM_CHORUS};
            KN[i] = SMN[sel][i]; v[i] = sel ? fx_am[T_SHOT][A[i]] : smpp[ui.smp][i];
        }
        else if (ui.page == PG_MIDI) { KN[i] = i + 4 * sel == 1 ? "PLAY" : MSN[i + 4 * sel]; v[i] = mset[i + 4 * sel] * 100 / MSX[i + 4 * sel]; }
        else if (ui.page == PG_SEQ) {
            static const char *const QN[2][4] = {{"STEPS", "STEP", "PITCH", "BPM"}, {"SWING", "ON/OFF", "SCALE", "KEY"}};
            const int q = ui.seq_to;
            const int bars = q != E_DRUM;
            const int32_t qv[2][4] = {{bars ? eng_len(q) * 100 / (q == E_BREAK ? 64 : 256) : eng_len(q) * 100 / 32, q == E_BREAK ? brk_snap * 50 : bars ? VS(q).rate * 33 : VS(q).rate * 20, (VS(q).tr + 12) * 100 / 24, -1}, {dr_swing, seq_is_on(q) ? 100 : 0, sc_type * 100 / (NSCALE - 1), sc_root * 100 / 11}};
            KN[i] = QN[sel][i]; v[i] = qv[sel][i];
            if (bars && !sel && i < 2) KN[i] = !i ? "BARS" : q == E_BREAK ? "SNAP" : "QUANT";
        }
        else if (ui.page == PG_LIVE && sel) { KN[i] = EN[i]; v[i] = *CV[i == 3 ? T_DRUM : i]; }
        else { KN[i] = drm ? DK[all][i] : LK[i]; v[i] = drm ? dk[all][i] : lv[i]; }
    }
    if (dry && lk.dial_pg != ui.page) { lk.dial_pg = ui.page; for (int i = 0; i < 4; i++) lk.dial[i] = 0.0f; }      /* a new page: the needles go up, as when a car is switched on */
    for (int i = 0; i < 4; i++) {
        if (v[i] == -2) { if (!KN[i][0]) continue; chip(4 + i * 59, 42, 55, 18, PAN0); center(4 + i * 59, 45, 55, &FONT_XS, KN[i], INK); continue; }
        const int bpm = v[i] == -1;
        const float to = bpm ? (st.bpm - 80.0f) * 7.142857f : (float)v[i] * 10.0f;
        if (dry) {                           /* (the dry run is the one that is always made: the needle moves there) */
            lk.dial[i] = lk_slow ? to : ease(lk.dial[i], to, 0.45f);
            if (fm_fabsf(lk.dial[i] - to) < 4.0f) lk.dial[i] = to;
        }
        dial_col(i, 34, bpm ? "BPM" : KN[i], (int32_t)lk.dial[i], bpm ? (int32_t)(st.bpm + 0.5f) : !figure ? -1 : own && !EK[e][sel][i].v ? PLUS + VS(E_BREAK).tr : v[i], !bpm && is_mid(KN[i]), bpm && st.playing ? HI : SOFT);
    }
}

/* ---- a list over the picture, when something that goes round is turned ---- */
static SMALL void draw_menu(void)
{
    if (!mn.kind || plat_ms() >= mn.until) { if (!dry) mn.kind = MN_NONE; return; }
    static const char *const TITLE[10] = {"", "SYNTH", "LOOPS", "COLOUR", "MODE", "BASS LINE", "FILL", "DRUMS", "BASS SOUND", "SCALE"};
    static const char *const BY[10] = {"", "PRESETS", "PRESETS", "ALGO", "K3", "PRESETS", "SELECT", "PRESETS", "ALGO", "PRESETS"};
    uint8_t list[NPRE];
    int n = 0, at = 0;
    const int all = mn.kind == MN_PAD ? (int)NPRE : mn.kind == MN_SCENE ? (int)NALL : mn.kind == MN_TYPE ? NCHTYPES : mn.kind == MN_BASS ? NBASSX : mn.kind == MN_FILL ? NFILL + 1 : mn.kind == MN_DRUM ? NDPAT : mn.kind == MN_SOUND ? NBS : mn.kind == MN_SCALE ? NSCALE : NKMODE;
    for (int i = 0; i < all; i++)
        if (mn.kind != MN_SCENE || brk_size((uint32_t)i)) {
            if (i == mn.sel) at = n;
            list[n++] = (uint8_t)i;
        }
    const int rows = n < 5 ? n : 5, first = n <= 5 ? 0 : (at + n - 2) % n;
    const int32_t w = 156, h = 32 + rows * 19, x = (240 - w) / 2, y = (144 - h) / 2;
    if (!dry) for (int32_t r = 0; r < 144; r++) for (int32_t i = r & 1; i < 240; i += 2) cv_px[r * 240 + i] = 0;      /* the page steps back, behind a grille */
    box(x - 2, y - 2, w + 4, h + 4, C_BLACK);
    chip(x, y, w, h, PAN1);
    frame(x, y, w, h, HI);
    chip(x, y, w, 19, HI);
    ps_text(x + 8, y + 4, &FONT_S, TITLE[mn.kind], C_BLACK);
    if (ps_w(&FONT_S, TITLE[mn.kind]) < 90) ps_right(x + w - 7, y + 4, &FONT_XS, BY[mn.kind], C_BLACK);
    for (int r = 0; r < rows; r++) {
        const int i = list[(first + r) % n], on = i == mn.sel;
        const int32_t ry = y + 26 + r * 19;
        const char *t = mn.kind == MN_SCENE ? brk_name((uint32_t)i) : mn.kind == MN_PAD ? PRE[i].name : mn.kind == MN_TYPE ? CHTYPE[i].name : mn.kind == MN_BASS ? BASSN[i]
                   : mn.kind == MN_FILL ? FILLN[i] : mn.kind == MN_DRUM ? DPN[i] : mn.kind == MN_SOUND ? BSN[i] : mn.kind == MN_SCALE ? SCALES[i].name : MODE[i];
        if (on) { chip(x + 5, ry, w - 10, 17, C_WHITE); star(x + 13, ry + 8, HI, 32); ps_text(x + 22, ry + 2, &FONT_S, t, C_BLACK); }
        else ps_text(x + 22, ry + 3, &FONT_XS, t, r == 0 || r == 4 ? TFAINT : SOFT);
    }
}

/* ---- the pages that take the whole screen, in two halves: o is 0, or -120 for the lower one ---- */
static SMALL void draw_mix(int32_t o)              /* six channels and the whole, each with its meter */
{
    static const char *const N[7] = {"LOOPS", "SYNTH", "BASS", "DRUMS", "SAMPL", "LAYER", "MAIN"}, *const K[7] = {"K1", "K2", "K3", "K4", "S+K1", "S+K4", "S+K2"};
    const uint8_t v[7] = {st.brk_vol, st.pad_vol, bass_vol, dr_vol, shot_vol, ly_vol, main_vol};
    char t[8];
    (void)title(o + 5, "MIXER");
    ps_right(234, o + 7, &FONT_XS, "EDIT: EQUALIZER", SOFT);
    box(0, o + 21, 240, 1, LINE);
    for (int i = 0; i < 7; i++) {
        const int32_t x = 3 + i * 34, h = v[i] * 126 / 100, fy = o + 170 - h;
        const int off = i < NLM && (lv_mute >> i & 1u), lit = blink(off, i < NLM && (lv_wait >> i & 1u));
        if (i) box(x - 3, o + 26, 1, 206, DIM1);
        num(t, v[i]);
        ps_text(x, o + 25, &FONT_S, t, off ? TFAINT : heat((uint32_t)v[i] * 24u / 100u + 8u));
        box(x, o + 42, 17, 128, PAN1);
        for (int k = 0; k < 6; k++) box(x, o + 44 + k * 25, 17, 1, DIM0);
        if (off) gr(x, fy, 17, h, LINE, DIM1); else gr(x, fy, 17, h, i == 6 ? ICE : mixc(HI, ICE, 6), RAW(22, 131, 13));      /* the fader */
        box(x - 1, fy - 1, 19, 3, off ? SOFT : C_WHITE);
        if (i < NLM) {                       /* the meter: lamps, and where it has been */
            const int n = off ? 0 : (int)(lk.lv[i] * 25.0f + 0.5f), top = (int)(lk.pk[i] * 25.0f + 0.5f);
            for (int k = 0; k < 25; k++) box(x + 20, o + 166 - k * 5, 8, 4, k < n ? heat((uint32_t)k * 32u / 24u) : k == top - 1 && !off ? HI : DIM1);
        } else {                             /* MAIN: what GLUE holds back, half a dB a lamp, from the top */
            const int n = (int)(lk.gr * 2.0f + 0.5f);
            for (int k = 0; k < 25; k++) box(x + 20, o + 46 + k * 5, 8, 4, k < n ? ICE : DIM1);
            num(t, glue);
            chip(x - 1, o + 203, 33, 23, PAN0);
            center(x, o + 204, 31, &FONT_XS, "GLUE", glue ? HI : TFAINT); center(x, o + 214, 31, &FONT_XS, glue ? t : "OFF", glue ? C_WHITE : TFAINT);
            ps_text(x, o + 229, &FONT_XS, "S+K3", TFAINT);
        }
        ps_text(x, o + 175, &FONT_XS, N[i], off ? TFAINT : INK);
        if (i < NLM) { chip(x - 1, o + 190, 32, 15, lit ? ICE : PAN0); center(x, o + 192, 30, &FONT_XS, "MUTE", lit ? C_BLACK : TFAINT); emblem(i < 4 ? i : i == LM_LAY ? NENG : 0, x + 15, o + 219, 7.0f + lk.lv[i] * 3.0f, (uint32_t)(lk.lv[i] * 32.0f), off ? LINE : HI); }
        ps_text(x, o + (i < NLM ? 229 : 190), &FONT_XS, K[i], TFAINT);
    }
    sweep(o);
}
static void draw_eq(int32_t o)               /* the curve the four knobs make; ALL shows the break's */
{
    static const char *const TO[NT + 1] = {"LOOPS", "SYNTH", "BASS", "SAMPL", "DRUMS", "LAYER", "ALL"}, *const N[NEQ + 1] = {"LOW", "MID", "HIGH", "FILTER"}, *const HZ_[5] = {"50", "200", "1K", "4K", "10K"};
    const int c = ui.eq_to < NT ? ui.eq_to : 0;
    const int32_t v[4] = {eq_v[c][0], eq_v[c][1], eq_v[c][2], st.djf[c]};
    topo(o, 3);
    tabs(TO, NT + 1, ui.eq_to, o);
    for (int i = 1; i < 6; i++) box(4 + i * 39, o + 24, 1, 136, DIM1);
    for (int i = 1; i < 4; i++) box(4, o + 24 + i * 34, 232, 1, i == 2 ? TFAINT : DIM1);
    if (dry) for (int i = 0; i < 4; i++) note((uint32_t)v[i], 5u);
    else {
        float *const y = scr;
        const float lo = (float)(v[0] - 50) * 0.0085f, mi = (float)(v[1] - 50) * 0.0085f, hi = (float)(v[2] - 50) * 0.0085f, f = (float)v[3];
        for (int i = 0; i < 232; i++) {
            const float x = (float)i / 232.0f, a = fm_clampf((x - 0.22f) * 4.5f, 0.0f, 1.0f), b = fm_clampf((x - 0.62f) * 4.5f, 0.0f, 1.0f), sa = a * a * (3.0f - 2.0f * a), sb = b * b * (3.0f - 2.0f * b);
            float g = 0.5f + lo * (1.0f - sa) + mi * sa * (1.0f - sb) + hi * sb;
            if (f < 49.0f) { const float e = x - (0.18f + f * 0.0164f); if (e > 0.0f) g -= e * e * 9.0f + e * 0.8f; }
            if (f > 51.0f) { const float e = (f - 50.0f) * 0.0150f - 0.02f - x; if (e > 0.0f) g -= e * e * 9.0f + e * 0.8f; }
            y[i] = g;
        }
        trace(4, o + 24, 136, y, 232, 1);
        static const uint8_t AT[3] = {24, 120, 208};
        for (int i = 0; i < 4; i++) {        /* a star for each knob */
            const int32_t a = i < 3 ? AT[i] : f < 49.0f ? (int32_t)((0.18f + f * 0.0164f) * 232.0f) : (int32_t)(((f - 50.0f) * 0.0150f - 0.02f) * 232.0f);
            if (i == 3 && f >= 49.0f && f <= 51.0f) continue;
            const int32_t b = a < 0 ? 0 : a > 231 ? 231 : a, yy = o + 24 + (int32_t)((1.0f - fm_clampf(y[b], 0.0f, 1.0f)) * 134.0f);
            star(4 + b, yy, C_WHITE, 32); blob(4 + b, yy, 6.0f, 1, 0.0f, 0.0f, 1.0f, i < 3 ? HI : ICE);
        }
    }
    for (int i = 0; i < 5; i++) center(4 + (i + 1) * 39 - 20, o + 149, 40, &FONT_XS, HZ_[i], SOFT);
    for (int k = 0; k < 4; k++) dial_col(k, o + 166, N[k], v[k] * 10, v[k], 1, SOFT);
    box(0, o + 203, 240, 1, LINE);
    hint(6, o + 209, "K1-K4: LOW MID HIGH FILTER");
    hint(6, o + 222, "SELECT: TRACK    50: FLAT    EDIT: OUT");
    sweep(o);
}
static SMALL void fx_sign(int k, int32_t x, int32_t y, uint16_t c)      /* what an effect does, in a line: 12 heights, 0 up .. 9 down */
{
    static const uint8_t P[NFK][12] = {{2, 2, 2, 2, 2, 2, 1, 3, 6, 9, 9, 9}, {9, 9, 9, 6, 3, 1, 2, 2, 2, 2, 2, 2}, {5, 2, 0, 2, 5, 8, 9, 7, 5, 2, 0, 2}, {1, 1, 8, 1, 1, 8, 1, 1, 8, 1, 1, 1},
        {8, 8, 1, 1, 1, 8, 8, 8, 1, 1, 1, 8}, {8, 8, 6, 6, 4, 4, 1, 1, 4, 4, 7, 7}, {0, 9, 1, 8, 2, 7, 3, 6, 4, 5, 5, 5}, {9, 0, 9, 9, 3, 9, 9, 5, 9, 9, 7, 9},
        {1, 1, 1, 9, 9, 9, 1, 1, 1, 9, 9, 9}, {1, 9, 1, 9, 1, 9, 1, 9, 1, 9, 1, 9}, {9, 6, 3, 1, 1, 1, 9, 6, 3, 1, 1, 1}, {5, 3, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5},
        {0, 4, 9, 0, 4, 9, 0, 4, 9, 0, 4, 9}, {0, 9, 0, 9, 0, 9, 0, 9, 0, 9, 0, 9}, {9, 9, 8, 8, 7, 6, 5, 4, 2, 0, 9, 9}, {0, 2, 3, 5, 6, 7, 8, 8, 9, 9, 9, 9}};
    if (dry) { note4(x, y, k, 12, c); return; }
    const int sq = k == 4 || k == 5 || k == 8 || k == 9;      /* corners, not slopes */
    for (int i = 0; i < 11; i++) {
        const int32_t a = x + i * 4, ya = y + P[k][i], yb = y + P[k][i + 1];
        if (sq) { line(a, ya, a + 4, ya, c); line(a + 4, ya, a + 4, yb, c); } else line(a, ya, a + 4, yb, c);
    }
}
static void draw_fx(int32_t o)               /* the sixteen effects, each with its sign and a lamp a track; over them, the tracks of the one in hand; under them, the knobs */
{
    static const char *const TO[NT + 1] = {"LOOPS", "SYNTH", "BASS", "SAMPLES", "DRUMS", "LAYERS", "ALL TRACKS"};
    static const char *const RT[NT] = {"LOOPS", "SYNTH", "BASS", "DRUMS", "SAMPL", "LAYER"};
    static const char *const NAME[NFK] = {"LOWPASS", "HIPASS", "SWEEP", "PHASER", "DRIVE", "CRUSH", "REVERB", "DELAY",
                                          "GATE 8", "GATE 16", "PUMP", "FREEZE", "ROLL 8", "ROLL 16", "REVERSE", "TAPE"};
    static const char *const AM[NAM] = {"CHORUS", "REVERB", "DELAY", "DRIVE"}, *const CH[NAM] = {"FILTER", "LEVEL", "LOW", "HIGH"};
    const uint32_t on = ui.fx_on | ui.fx_held, rt = ui.fx_rt[ui.fx_sel];
    const int two = (plat_buttons() >> B_SEL & 1u) || ui.alt, c = ui.fx_to < NT ? ui.fx_to : 0;
    char t[40];
    const int32_t end = title(o + 5, "FX");
    ps_text(end + 7, o + 4, &FONT_S, NAME[ui.fx_sel], HI);
    ps_right(234, o + 6, &FONT_XS, plat_ms() < ui.msg_until ? ui.msg : "BLACK KEYS: TRACKS", SOFT);
    for (int j = 0; j < NT; j++) {
        const int32_t x = 2 + j * 39 + (j > 3);
        const int l = rt >> FXT[j] & 1u;
        chip(x, o + 21, 38, 14, l ? HI : PAN0);
        center(x, o + 23, 38, &FONT_XS, RT[j], l ? C_BLACK : TFAINT);
    }
    for (int k = 0; k < NFK; k++) {
        const int32_t x = 2 + 59 * (k & 3), y = o + 39 + 38 * (k >> 2);
        const int l = on >> k & 1u, me = k == ui.fx_sel;
        chip(x, y, 57, 36, l ? (beat_glow() > 24u ? mixc(HI, ICE, 12) : HI) : PAN0);
        if (me) frame(x, y, 57, 36, C_WHITE);
        ps_text(x + 5, y + 2, &FONT_XS, NAME[k], l ? C_BLACK : me ? C_WHITE : SOFT);
        fx_sign(k, x + 6, y + 15, l ? C_WHITE : me ? ICE : HI);
        for (int j = 0; j < NT; j++) box(x + 5 + j * 8, y + 29, 6, 2, ui.fx_rt[k] >> FXT[j] & 1u ? (l ? C_BLACK : HI) : l ? mixc(HI, C_BLACK, 12) : LINE);
    }
    t[0] = 0; cat(t, ui.fx_to < NT ? "KEYS AND KNOBS: " : "KNOBS: "); cat(t, TO[ui.fx_to]);
    hint(6, o + 192, t);
    ps_right(234, o + 192, &FONT_XS, "SELECT", TFAINT);
    const int32_t cv[NAM] = {st.djf[c], *CV[c], eq_v[c][EQ_LOW], eq_v[c][EQ_HIGH]};
    for (int i = 0; i < NAM; i++) { const int32_t v = two ? cv[i] : fx_am[c][i]; dial_col(i, o + 205, two ? CH[i] : AM[i], v * 10, v, two && i != 1, SOFT); }
    sweep(o);
}
static SMALL void pads_say(char *t)          /* why the synth is silent, or how many there are and how loud: the first thing to ask when somebody does not hear them */
{
    char v[12];
    int n = 0;
    n = nact + ac.on;
    t[0] = 0;
    if (lv_mute >> LM_PAD & 1u) { cat(t, "MUTED ON LIVE"); return; }
    if (st.pad_vol < 5) { cat(t, "LEVEL AT 0"); return; }
    if (!n && !st.seq_on) { cat(t, "SEQUENCE OFF"); return; }
    if (!n && !pt_count(E_PAD)) { cat(t, "EMPTY LOOP"); return; }
    if (n || st.playing) { num(v, n); cat(t, v); cat(t, " HITS  "); num(v, (int32_t)(pad_lvl * 1000.0f)); cat(t, v); } else cat(t, "READY");
    if (pad_heal) { cat(t, "  E"); num(v, (int32_t)(pad_heal > 999u ? 999u : pad_heal)); cat(t, v); }
}
static SMALL void draw_glo(int32_t o)              /* GLO: the legend of the control last touched, and then the figures of the machine */
{
    const char *const at = ui.home == PG_LIVE ? "LIVE" : ui.home == PG_DRUM ? "DRUMS" : ui.home == PG_BREAK ? "LOOPS" : ui.home == PG_PAD ? "SYNTH" : "BASS";
    char v[12];
    topo(o, ui.help ? 9u : 2u + (uint32_t)ui.leg);
    (void)title(o + 8, ui.help ? "SYSTEM" : LEG[ui.leg].name);
    ps_right(234, o + 10, &FONT_XS, ui.help ? "" : "LEGEND", TFAINT);
    box(0, o + 27, 240, 1, HI);
    if (ui.help) {
        static const char *const L[2] = {"CPU NOW", "CPU PEAK"}, *const M[4] = {"DROPOUTS", "GUARD NOW/MAX", "SYNTH", "VERSION"};
        const int32_t q[2] = {(int32_t)plat_cpu_pct(), (int32_t)ui.cpu_peak};
        for (int i = 0; i < 2; i++) {
            const int32_t x = 18 + i * 110, p = q[i] > 100 ? 100 : q[i];
            beaker(x, o + 36, 93, p * 10);
            num(v, q[i]);
            (void)big_text(x + 46 - big_w(v, 0) / 2, o + 62, v, 0, INK);
            center(x, o + 118, 93, &FONT_XS, L[i], SOFT);
        }
        char w[32];
        pads_say(w);
        for (int i = 0; i < 4; i++) {
            const int32_t y = o + 134 + i * 20;
            if (!i) num(v, (int32_t)plat_xruns()); else { v[0] = (char)('0' + guard); v[1] = ' '; v[2] = '/'; v[3] = ' '; v[4] = (char)('0' + guard_top); v[5] = 0; }
            chip(6, y, 228, 18, PAN0);
            ps_text(14, y + 4, &FONT_XS, M[i], SOFT);
            ps_right(226, y + 3, i == 2 ? &FONT_XS : &FONT_S, i == 3 ? APP_VERSION : i == 2 ? w : v, i ? INK : plat_xruns() ? C_WHITE : HI);
        }
    } else
        for (int i = 0; i < LG_LINES && LEG[ui.leg].l[i].t; i++) {
            const char *g = LEG[ui.leg].l[i].pg;
            const int32_t y = o + 42 + 24 * i;
            if (same_text(g, at)) { box(0, y - 5, 240, 21, RAW(13, 83, 8)); box(0, y - 5, 2, 21, ICE); }      /* the page you came from */
            ps_text(8, y, &FONT_XS, g, HI);
            ps_text(58, y, &FONT_XS, LEG[ui.leg].l[i].t, INK);
        }
    box(0, o + 215, 240, 1, LINE);
    ps_text(8, o + 223, &FONT_XS, ui.help ? "GLO: OUT" : "TOUCH ANOTHER CONTROL", SOFT);
    if (!ui.help) ps_right(232, o + 223, &FONT_XS, "GLO: SYSTEM", SOFT);
    sweep(o);
}
static SMALL void draw_proj(int32_t o)             /* SAVE held: the six projects */
{
    char t[24], v[8];
    topo(o, 7);
    (void)title(o + 6, "PROJECTS");
    box(0, o + 24, 240, 1, HI);
    for (int i = 0; i < NPROJ; i++) {
        const int32_t x = 6 + (i & 1) * 116, y = o + 33 + (i >> 1) * 44;
        const int me = i == pj_cur, full = pj_bpm[i] != 0;
        chip(x, y, 112, 39, me ? HI : full ? PAN0 : C_BLACK);
        frame(x, y, 112, 39, me ? C_WHITE : full ? HI : LINE);
        num(v, i + 1);
        (void)big_text(x + 10, y + 9, v, 0, me ? C_BLACK : full ? HI : LINE);
        t[0] = 0;
        char w[16];
        num(w, pj_bpm[i]); cat(w, " BPM");
        const int nm = me && !full ? 1 : full ? (me ? song_of < NSONG : pj_name[i] != 0) : 1;      /* its name, if it began as a song; else its tempo */
        cat(t, !nm ? w : me ? song_name(song_of) : full ? SONG[pj_name[i] - 1].name : song_name((uint32_t)i));
        ps_text(x + 40, y + (me || nm ? 8 : 14), &FONT_XS, t, me ? C_BLACK : full ? INK : SOFT);
        if (!me && nm) ps_text(x + 40, y + 21, &FONT_XS, full ? w : "NEW", full ? SOFT : TFAINT);
        if (me) ps_text(x + 40, y + 21, &FONT_XS, pj_same ? "OPEN" : "NOT SAVED", C_WHITE);
    }
    if (plat_ms() < ui.msg_until) center(0, o + 168, 240, &FONT_S, ui.msg, ICE);
    else if (pj_load || ui.save) center(0, o + 172, 240, &FONT_XS, pj_load ? "ANOTHER OPENS ON STOP" : "SAVES ON STOP", ICE);
    hint(8, o + 194, "WHITE 1-6: OPEN   BLACK: SAVE THERE");
    hint(8, o + 208, "PRESETS: SONGS   REC: ALL SIX");
    hint(8, o + 222, "JUST LET GO: SAVES THE OPEN ONE");
}

/* ---- the start: the name, a light that runs over it, the FM-1's silhouette, and the test tubes that fill ---- */
static struct { uint32_t t0; uint8_t pad, started; } in;
static void theme(void);
static SMALL void intro_end(void)
{
    st.intro = 0;
    st.audition = -1;
    st.pad = in.pad;
    proj_boot();
    ui.keys = plat_keys();
    ui.btn = plat_buttons();
    for (int r = 0; r < NE; r++) (void)plat_enc(r);
}
static SMALL void in_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c0, uint16_t c1)
{
    for (int32_t j = 0; j < h; j++) {
        const int32_t d = j < r ? r - j : j >= h - r ? r - (h - 1 - j) : 0;
        int32_t n = 0;
        while (d && n < r && (r - n) * (r - n) + d * d > r * r + r / 2) n++;
        uint16_t q[4]; dth(q, c0, c1, (uint32_t)(j * 256 / (h > 1 ? h - 1 : 1)), y + j); row4(x + n, y + j, w - 2 * n, q);
    }
}
static SMALL void in_fm1(int32_t x0, int32_t y0)   /* 200 x 128, from the panel's own measures (a fifth of them) */
{
    static const uint8_t KN[8][2] = {{21, 20}, {43, 20}, {21, 41}, {43, 41}, {122, 20}, {143, 20}, {164, 20}, {184, 20}};
    static const uint8_t AFTER[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};
    const uint16_t B = RAW(72, 255, 26), T = RAW(125, 255, 63), D = RAW(22, 121, 12), K = RAW(2, 18, 2);
    in_round(x0 - 1, y0 - 1, 202, 130, 10, RAW(176, 255, 120), RAW(16, 99, 10));
    in_round(x0, y0, 200, 128, 9, B, D);
    in_round(x0 + 60, y0 + 9, 47, 47, 5, C_BLACK, K);                    /* the screen, and the sign on it */
    gl_bits(x0 + 64, y0 + 13, RB_D, RB_W, RB_W, T);
    for (int i = 0; i < 8; i++) { in_round(x0 + KN[i][0] - 7, y0 + KN[i][1] - 7, 14, 14, 7, RAW(10, 69, 7), T); in_round(x0 + KN[i][0] - 6, y0 + KN[i][1] - 6, 12, 12, 6, K, C_BLACK); cv_rect(x0 + KN[i][0], y0 + KN[i][1] - 5, 1, 4, ICE); }
    in_round(x0 + 14, y0 + 53, 17, 8, 2, K, C_BLACK); in_round(x0 + 34, y0 + 53, 17, 8, 2, K, C_BLACK);
    for (int i = 0; i < 12; i++) in_round(x0 + 116 + i % 6 * 13, y0 + 34 + i / 6 * 12, 11, 10, 2, RAW(6, 45, 5), C_BLACK);
    in_round(x0 + 7, y0 + 67, 186, 55, 4, C_BLACK, RAW(4, 33, 3));
    for (int i = 0; i < 11; i++) in_round(x0 + 9 + (AFTER[i] + 1) * 23 / 2 - 4, y0 + 70, 8, 18, 4, T, D);
    for (int i = 0; i < 16; i++) in_round(x0 + 11 + i * 23 / 2, y0 + 91, 9, 28, 4, i & 3 ? B : ICE, i & 3 ? D : B);
}
static SMALL void in_name(int32_t o, int32_t ms)   /* a flask and the name; a light runs over it from left to right */
{
    const int32_t x0 = 240 - RL_W - 8, y0 = o + 11, gl = ms * 420 / 900 - 60, come = ms < 260 ? (260 - ms) / 5 : 0;
    gl_bits(6 - come, o + 6, RB_D, RB_W, RB_W, RAW(104, 255, 45));
    gl_bits(x0 + 2, y0 + 3, RL_D, RL_W, RL_H, RAW(11, 75, 8));
    for (int32_t r = 0; r < RL_H; r++) {
        uint16_t q[4];
        dth(q, RAW(221, 255, 188), RAW(66, 244, 24), (uint32_t)(r * 256 / RL_H), r);
        for (int32_t i = 0, n = r * RL_W; i < RL_W; i++, n++) {
            const uint32_t a = RL_D[n >> 2] >> (2 * (n & 3)) & 3u;
            if (!a) continue;
            const int32_t d = i + r / 2 - gl, e = d < 0 ? -d : d;
            const uint16_t c = swap16(q[(x0 + i) & 3]);
            lay(x0 + i, y0 + r, e < 24 ? mixc(c, C_WHITE, (uint32_t)(32 - e * 4 / 3)) : c, a == 3u ? 32u : a * 11u);
        }
    }
}
#define INTRO_MS 1700u
static SMALL void in_floor(int32_t o, uint32_t ms)       /* under the machine: twelve test tubes that fill, one after another */
{
    gr(0, o, 240, 44, RAW(9, 64, 6), RAW(2, 18, 2));
    const float n = (float)(ms * ms / (INTRO_MS * INTRO_MS / 1300u)) * 0.01f;      /* faster and faster */
    box(16, o + 30, 208, 9, RAW(16, 80, 11)); box(16, o + 30, 208, 1, RAW(75, 190, 50));
    for (int32_t i = 0; i < 12; i++) tube(32 + i * 16, o + 37, 5, 34, fm_clampf(n - (float)i, 0.0f, 0.9f), (float)ms * 0.0012f, (uint32_t)(6 + i * 2), 0, (uint32_t)i);
    box(16, o + 14, 208, 3, RAW(24, 110, 16)); box(16, o + 14, 208, 1, RAW(106, 220, 75));
    box(16, o + 14, 2, 25, RAW(24, 110, 16)); box(222, o + 14, 2, 25, RAW(24, 110, 16));
}
static SMALL void intro_step(void)
{
    const uint32_t now = plat_ms();
    if (!in.started) {
        in.started = 1; in.t0 = now;
        gl_index();
        theme();
        for (int band = 0; band < 2; band++) {
            const int32_t o = -120 * band;
            look_begin(120, 120u * (uint32_t)band);
            gr(0, o + 54, 240, 142, C_BLACK, RAW(9, 64, 6));
            in_name(o, 0);
            in_fm1(20, o + 62);
            in_floor(o + 196, 0);
            lcd_blit(0, 120u * (uint32_t)band, cv_w, cv_h, cv_px);
        }
    }
    const uint32_t ms = now - in.t0;
    if (ms >= INTRO_MS || (ms > 300u && (plat_keys() || plat_buttons()))) { intro_end(); return; }
    if (now - ui.last_draw >= 40u) {
        ui.last_draw = now;
        if (ms < 1100u) { look_begin(54, 0); in_name(0, (int32_t)ms); lcd_blit(0, 0, cv_w, cv_h, cv_px); }
        look_begin(44, 196);
        in_floor(0, ms);
        lcd_blit(0, 196, cv_w, cv_h, cv_px);
    }
}
void app_splash(void) { lcd_fill(0, 0, 240, 240, RGB(0, 0, 0)); }

/* ---- a frame ---- */
static void theme(void)                      /* each page a green of its own */
{
    static const uint16_t H[5] = {RAW(83, 255, 34), RAW(121, 255, 59), RAW(128, 255, 81), RAW(87, 255, 26), RAW(106, 255, 41)};
    const int flat = ui.page == PG_FX || ui.page == PG_EQ || ui.page == PG_LAY || ui.page == PG_GLO || ui.page == PG_SEQ || ui.page == PG_SMP || ui.page == PG_MIDI;
    const int k = flat ? 3 : ui.page == PG_LFO ? ui.mod_to : ui.home == PG_PAD ? 1 : ui.home == PG_BASS ? 2 : ui.home == PG_DRUM ? 3 : ui.home == PG_LIVE ? 4 : 0;
    INK = ICE; HI = H[k]; SOFT = RAW(124, 200, 89); LINE = RAW(21, 81, 15); TFAINT = RAW(65, 133, 47); DIM0 = RAW(11, 50, 9); DIM1 = RAW(4, 21, 3);
    static const uint16_t S[9] = {RAW(3, 17, 2), RAW(7, 42, 6), RAW(15, 88, 10), RAW(29, 147, 15), RAW(51, 207, 21), RAW(86, 255, 34), RAW(133, 255, 71), RAW(181, 255, 128), RAW(222, 255, 190)};
    memcpy(SHD, S, sizeof SHD);
}
static int hands_moved(void)                 /* between two strips the keys are read again, so a note never waits for a whole picture; 1: this is another page now */
{
    const uint32_t was = ui.page | (uint32_t)ui.pj << 8;
    input();
    if (was == (ui.page | (uint32_t)ui.pj << 8)) return 0;
    ui.last_draw = plat_ms() - 1000u;
    return 1;
}
static void draw(void)
{
    theme();
    look_tick();
    const int whole = ui.pj || ui.page == PG_FX || ui.page == PG_GLO || ui.page == PG_EQ || ui.page == PG_MIX;
    look_mode((uint8_t)(1 + whole));
    if (whole) {
        void (*const f)(int32_t) = ui.pj ? draw_proj : ui.page == PG_FX ? draw_fx : ui.page == PG_GLO ? draw_glo : ui.page == PG_EQ ? draw_eq : draw_mix;
        strip(0, 0, 120, 0, f, 0);
        if (hands_moved()) return;
        strip(1, 120, 120, -120, f, 0);
        return;
    }
    strip(0, 0, 24, 0, draw_header, 0);
    if (hands_moved()) return;
    const int e = eng_of(ui.page), stp = eng_stepping();
    if (ui.page == PG_BREAK) wave_look();
    if (ui.page == PG_LIVE) strip(1, 24, 144, 0, draw_live, st.playing);
    else if (ui.page == PG_SEQ) strip(1, 24, 144, 0, draw_seq, 0);
    else if (ui.page == PG_MIDI) strip(1, 24, 144, 0, draw_midi, 0);
    else if (ui.page == PG_SMP) strip(1, 24, 144, 0, draw_smp, 0);
    else if (e == E_DRUM) strip(1, 24, 144, 0, draw_drums, st.playing);
    else if (e >= 0 && stp) strip(1, 24, 144, 0, draw_eng, 0);
    else if (e == E_BREAK) strip(1, 24, 144, 0, draw_brk, st.playing);
    else if (e >= 0) strip(1, 24, 144, 0, draw_take, 1);
    else strip(1, 24, 144, 0, draw_mod, 0);
    if (hands_moved()) return;
    strip(2, 168, 72, 0, draw_foot, 0);
}
