/* SPDX-License-Identifier: MPL-2.0 */
/* ROXDRUM: six projects. The first is where SAVE always wrote (the store); the others lie above the update's staging area, two copies
 * each: a save goes to the older one and its header is written last, so a cut leaves the one before. Nothing is written or
 * loaded while the song plays: it waits for STOP.
 *   SAVE, a tap: keeps the project in hand. SAVE held: white 1-6 opens one, black 1-6 keeps this one there. SEL + SAVE: a new one.
 *   An empty place opens with a song of its own (songs.h); REC twice, with SAVE held: the first six songs in the six places.
 *   SEL + SAVE again, or PRESETS with SAVE held: the next one, and at last nothing at all */
#define NPROJ 6
#define PJ_BASE 0xE7000u
#define PJ_DATA 0xF00u                       /* bytes used of a sector: the update loader looks at the ones after it */
#define PJ_MAGIC 0x31505852u                 /* "RXP1" */
typedef struct { uint32_t magic, seq; uint16_t ns, nd; uint32_t crc; uint16_t bpm, song; uint32_t rsv2[2], hcrc; } pjh_t;      /* song: 1 + the one it began as, 0 before 1.9.4 */
_Static_assert(sizeof(pjh_t) == 32 && sizeof(pjh_t) + sizeof(struct saved) + sizeof dsv <= 2u * PJ_DATA, "a project must fit two sectors");
_Static_assert(PJ_BASE + (NPROJ - 1u) * 4u * 0x1000u <= PLAT_XDATA1_HI, "the projects must fit above the staging area");
static uint8_t pj_cur, pj_ask, pj_load;      /* pj_load: 1 + the one to open at STOP */
static uint8_t pj_used, pj_same;             /* the one in hand is as kept */
static uint16_t pj_bpm[NPROJ];               /* what is in each: 0 empty */
static uint32_t pj_crc;                      /* of the project as it was kept or opened */
static uint8_t pj_over;                      /* a new one, and no empty place: a tap of SAVE would write over the last */
static uint8_t pj_new;                       /* 1 + the song just begun with, untouched */
static uint32_t crc_add(uint32_t c, const uint8_t *p, uint32_t n);
_Static_assert(NSONG >= NPROJ, "a song for each empty place");

typedef struct { uint32_t magic; uint8_t cur, m[NMS], song, seen, name0; } glob_t;      /* until 1.9.0 without the last two: the song an unsaved project began with; the version that wrote this */
_Static_assert(__builtin_offsetof(glob_t, song) == 13 && sizeof(glob_t) == 16, "where 1.9.0 had its padding");
#define SEEN 100u                            /* new songs in this version: the first start opens one */
static uint8_t glob_song = NSONGX, glob_seen, pj_name[NPROJ];      /* pj_name: 1 + the song each began as; project 1's is kept with the globals */
static uint8_t pj_fill;                      /* the songs being put in the six places: 1 + the next */
#define GLOB_MAGIC 0x31475852u           /* "RXG1" */
static SMALL void globals_load(void)
{
    glob_t g;
    if (plat_store_load(OBJ_GLOBAL, &g, sizeof g) != (int)sizeof g || g.magic != GLOB_MAGIC) return;
    pj_cur = g.cur < NPROJ ? g.cur : 0;
    if (g.seen >= SEEN && g.name0 <= NSONG) pj_name[0] = g.name0;
    glob_seen = g.seen; glob_song = g.seen >= SEEN && g.song < NSONGX ? g.song : NSONGX;
    for (int i = 0; i < NMS; i++) if (g.m[i] <= MSX[i]) mset[i] = g.m[i];
}
static SMALL void globals_save(void)
{
    static glob_t g;
    g.magic = GLOB_MAGIC; g.cur = pj_cur; g.song = song_of; g.seen = SEEN; g.name0 = pj_name[0];
    for (int i = 0; i < NMS; i++) g.m[i] = mset[i];
    glob_new = 0;
    (void)plat_store_save(OBJ_GLOBAL, &g, sizeof g);
}

static uint32_t pj_at(int p, int copy) { return PJ_BASE + (uint32_t)((p - 1) * 2 + copy) * 0x2000u; }
static const uint8_t *pj_mem(uint32_t base, uint32_t off) { const uint8_t *d = plat_data(base + (off / PJ_DATA) * 0x1000u); return d ? d + off % PJ_DATA : 0; }
static uint32_t pj_walk(uint32_t base, uint32_t off, uint8_t *dst, uint32_t n, uint32_t c)      /* read n bytes (dst may be 0): the CRC goes on */
{
    while (n) {
        uint32_t k = PJ_DATA - off % PJ_DATA;
        if (k > n) k = n;
        const uint8_t *s = pj_mem(base, off);
        if (!s) return 0;
        if (dst) { memcpy(dst, s, k); dst += k; }
        c = crc_add(c, s, k); off += k; n -= k;
    }
    return c;
}
static int pj_put(uint32_t base, uint32_t off, const uint8_t *s, uint32_t n)
{
    while (n) {
        uint32_t k = PJ_DATA - off % PJ_DATA;
        if (k > n) k = n;
        if (k > 256u) k = 256u;
        if (plat_data_write(base + off / PJ_DATA * 0x1000u + off % PJ_DATA, s, k)) return -1;
        s += k; off += k; n -= k;
    }
    return 0;
}
static int pj_head(int p, int copy, pjh_t *h)            /* 1: a good copy, by its header */
{
    const uint8_t *d = plat_data(pj_at(p, copy));
    if (!d) return 0;
    memcpy(h, d, sizeof *h);
    return h->magic == PJ_MAGIC && h->hcrc == crc_add(0xFFFFFFFFu, (const uint8_t *)h, sizeof *h - 4u) && h->ns <= sizeof sv && h->nd <= sizeof dsv;
}
static int pj_good(int p, int copy, pjh_t *h)            /* and by all of it */
{
    return pj_head(p, copy, h) && pj_walk(pj_at(p, copy), sizeof *h, 0, (uint32_t)h->ns + h->nd, 0xFFFFFFFFu) == h->crc;
}
static int pj_find(int p, pjh_t *h)          /* the newest good copy, or -1 */
{
    pjh_t a, b;
    const int x = pj_good(p, 0, &a), y = pj_good(p, 1, &b);
    if (!x && !y) return -1;
    const int c = x && (!y || (int32_t)(a.seq - b.seq) > 0) ? 0 : 1;
    *h = c ? b : a;
    return c;
}
static void pj_look(void)                    /* what is in each */
{
    for (int p = 1; p < NPROJ; p++) { pjh_t h; const int c = pj_find(p, &h); pj_bpm[p] = c < 0 ? 0 : h.bpm ? h.bpm : 1; pj_name[p] = c < 0 || h.song > NSONG ? 0 : (uint8_t)h.song; }
    struct { uint32_t magic; scene4_t s; } h;
    pj_bpm[0] = plat_store_size(OBJ_SETTINGS) > 0 && plat_store_head(OBJ_SETTINGS, &h, sizeof h) == (int)sizeof h ? (h.s.bpm ? h.s.bpm : 1) : 0;
}

static SMALL void proj_mark(void) { state_pack(); pj_crc = crc_add(crc_add(0xFFFFFFFFu, (const uint8_t *)&sv, sizeof sv), (const uint8_t *)&dsv, sizeof dsv); }
static int proj_dirty(void)
{
    const uint32_t was = pj_crc;
    proj_mark();
    const int d = pj_crc != was;
    pj_crc = was;
    return d;
}
static void pj_say(const char *a, int p) { char t[4]; num(t, p + 1); app_say(a, t); }

static SMALL void proj_save(int p)
{
    int bad;
    pk_dice = 1; state_pack(); pk_dice = 0;
    if (!p) { bad = plat_store_save(OBJ_SETTINGS, &sv, sizeof sv); bad |= plat_store_save(OBJ_DRUMS, &dsv, sizeof dsv); }
    else {
        static pjh_t h;                      /* (RAM: the flash is written from it) */
        const int c = pj_find(p, &h), to = c == 0 ? 1 : 0;
        const uint32_t b = pj_at(p, to), seq = c < 0 ? 1u : h.seq + 1u;
        memset(&h, 0, sizeof h);
        h.magic = PJ_MAGIC; h.seq = seq; h.ns = (uint16_t)sizeof sv; h.nd = (uint16_t)sizeof dsv; h.bpm = scene[0].bpm; h.song = song_of < NSONG ? (uint16_t)(song_of + 1u) : 0u;
        h.crc = crc_add(crc_add(0xFFFFFFFFu, (const uint8_t *)&sv, sizeof sv), (const uint8_t *)&dsv, sizeof dsv);
        h.hcrc = crc_add(0xFFFFFFFFu, (const uint8_t *)&h, sizeof h - 4u);
        bad = plat_data_erase(b) || plat_data_erase(b + 0x1000u) || pj_put(b, sizeof h, (const uint8_t *)&sv, sizeof sv)
              || pj_put(b, sizeof h + sizeof sv, (const uint8_t *)&dsv, sizeof dsv) || pj_put(b, 0, (const uint8_t *)&h, sizeof h);
        pjh_t g;
        bad = bad || !pj_good(p, to, &g);    /* read back */
    }
    if (bad) { app_say("SAVE FAILED", ""); return; }
    pj_new = 0; pj_over = 0;
    proj_mark();
    if (!p) { const uint8_t m = song_of < NSONG ? (uint8_t)(song_of + 1u) : 0; if (m != pj_name[0]) { pj_name[0] = m; glob_new = 1; } }
    if (pj_cur != p) { pj_cur = (uint8_t)p; glob_new = 1; }
    if (glob_new) globals_save();
    pj_say("SAVED IN", p);
}
static SMALL void proj_read(int p)                 /* over the defaults, which stay where nothing was kept */
{
    int ns, nd;
    if (!p) { nd = plat_store_load(OBJ_DRUMS, &dsv, sizeof dsv); ns = plat_store_load(OBJ_SETTINGS, &sv, sizeof sv); }
    else {
        pjh_t h;
        const int c = pj_find(p, &h);
        if (c < 0) return;
        ns = h.ns; nd = h.nd;
        (void)pj_walk(pj_at(p, c), sizeof h, (uint8_t *)&sv, h.ns, 0);
        (void)pj_walk(pj_at(p, c), sizeof h + h.ns, (uint8_t *)&dsv, h.nd, 0);
    }
    dsv_ok = 0;
    drums_load(nd); state_load(ns);
    if (!dsv_ok) {                           /* a save of MemCard's own: its chords become the pads' steps, its tracker's slices the break's */
        trk_t t = trk[0];
        const uint8_t bl = bass_sel[0];
        steps_init(); vers_init();
        vbs[0] = bass_sel[0] = bass_pend[0] = bl;
        for (int i = 0; i < TRK_ROWS; i++) if (t.brk[i] >= 0 && t.brk[i] < 16) btk.c[i] = (uint16_t)((uint32_t)(t.brk[i] + 1) | BT_HIT);
    } else {
        for (int i = 0; i < NLOOP; i++) loop[i].tr = (int8_t)clamp(dsv.ltr[i], -24, 24);
        bass_sel[0] = bass_pend[0] = vbs[ver[V_BASS]]; dr_pat = dr_next = vdr[ver[V_DRUM]];
    }
}
static void proj_open(int p)
{
    const int full = pj_bpm[p] != 0;
    new_project();
    if (full) { proj_read(p); song_of = pj_name[p] ? (uint8_t)(pj_name[p] - 1u) : NSONGX; } else song_put((uint32_t)p);
    proj_mark();
    pj_over = 0; pj_new = full ? 0 : (uint8_t)(p + 1); kp_ok = 0; undo_ok = 0; dru.step = -1; ui.save = 0;
    pj_cur = (uint8_t)p; globals_save();
    if (full) pj_say("OPENED", p); else app_say("NEW:", song_name((uint32_t)p));
}

static int pj_free(void)                     /* the first empty place, or -1 */
{
    for (int i = 0; i < NPROJ; i++) if (!pj_bpm[i]) return i;
    return -1;
}
static int song_new(uint32_t k)              /* a new project with song k, on the first empty place. 0: it asks first */
{
    if (st.playing) { app_say("STOP FIRST", ""); return 0; }
    if (proj_dirty() && !(pj_ask == 100 && plat_ms() < ui.msg_until)) { pj_ask = 100; app_say("NOT SAVED: AGAIN", ""); return 0; }
    pj_ask = 0;
    pj_look();
    const int f = pj_free(), p = f < 0 ? pj_cur : f;
    new_project(); song_put(k); proj_mark(); kp_ok = 0;
    pj_new = (uint8_t)(k + 1u);
    pj_cur = (uint8_t)p; glob_new = 1; pj_over = f < 0; app_say("NEW:", song_name(k));
    return 1;
}
/* power-on: the last project; the first time with this version, a song of its own, beside what was kept */
static SMALL void proj_boot(void)
{
    globals_load();
    pj_look();
    const int f = pj_free();
    if (glob_seen < SEEN && f >= 0) {
        pj_cur = (uint8_t)f; song_put(0); pj_new = 1; glob_new = 1;
    } else if (pj_bpm[pj_cur]) { proj_read(pj_cur); song_of = pj_name[pj_cur] ? (uint8_t)(pj_name[pj_cur] - 1u) : NSONGX; if (glob_seen < SEEN) glob_new = 1; }
    else { const uint32_t k = glob_song < NSONGX ? glob_song : pj_cur; song_put(k); pj_new = (uint8_t)(k + 1u); }
    proj_mark();
}

/* SAVE, and what waits for STOP. 1: the hands are on the projects, nothing else hears them */
static int proj_input(uint32_t keys, uint32_t btn, uint32_t down, int32_t sg)
{
    static uint32_t quiet, was;
    const uint32_t now = plat_ms();
    if (st.playing || ck_join) quiet = now;
    else if (now - quiet > 600u && !ui.pj) {             /* the tails gone */
        if (ui.save) { ui.save = 0; proj_save(pj_cur); }
        else if (pj_load) { const int p = pj_load - 1; pj_load = 0; proj_open(p); }
        else if (glob_new && ui.page != PG_MIDI) globals_save();
    }
    if (pj_fill) {                           /* one place a pass: each is a second or so of flash */
        const int p = pj_fill - 1;
        new_project(); song_put((uint32_t)p); proj_save(p);
        pj_fill = p + 1 < NPROJ ? (uint8_t)(pj_fill + 1u) : 0;
        if (!pj_fill) { pj_look(); proj_open(0); app_say("THE SIX SONGS", ""); pj_look(); pj_same = 1; } else app_say(song_name((uint32_t)p), "");
        ui.keys = keys; ui.btn = btn;
        return 1;
    }
    if (ui.page == PG_GLO && !ui.pj) return 0;           /* the legend tells about SAVE */
    if (!ui.pj && (down >> B_SAVE & 1u)) {
        if (btn >> B_SEL & 1u) {             /* a new project, on the first empty place */
            (void)song_new(pj_new ? pj_new % NSONGX : 0u);
            return 0;
        }
        ui.pj = 1; pj_used = 0; if (pj_ask < 100) pj_ask = 0; was = keys;

        pj_look(); pj_same = !proj_dirty();
    }
    if (!ui.pj) return 0;
    const uint32_t kd = keys & ~was;
    was = keys;
    for (int i = 0; i < NPROJ; i++) {
        if (kd >> WK[i] & 1u) {              /* open */
            pj_used = 1;
            if (pj_load == i + 1) { pj_load = 0; app_say("CANCELLED", ""); }
            else if (pj_ask != i + 1 && !ui.save && proj_dirty()) { pj_ask = (uint8_t)(i + 1); app_say("NOT SAVED: PRESS AGAIN", ""); }
            else { pj_ask = 0; if (st.playing) { pj_load = (uint8_t)(i + 1); app_say("OPENS ON STOP", ""); } else proj_open(i); pj_look(); pj_same = !proj_dirty(); }
        }
        if (kd >> BK[i] & 1u) {              /* keep here */
            pj_used = 1;
            if (st.playing) app_say("STOP FIRST", "");
            else if (i != pj_cur && pj_bpm[i] && pj_ask != 51 + i) { pj_ask = (uint8_t)(51 + i); app_say("IN USE: AGAIN TO SAVE", ""); }
            else { pj_ask = 0; ui.save = 0; proj_save(i); pj_look(); pj_same = !proj_dirty(); }
        }
    }

    if (down >> B_REC & 1u) {                /* REC, twice: the first six songs in the six places, over what they had */
        pj_used = 1;
        if (st.playing) app_say("STOP FIRST", "");
        else if (!(pj_ask == 102 && now < ui.msg_until)) { pj_ask = 102; app_say("REC: ERASES ALL SIX", ""); }
        else { pj_ask = 0; pj_fill = 1; }
    }
    if (sg) {                                /* PRESETS: the songs, one after another */
        pj_used = 1;
        const uint32_t k = pj_new ? pj_new - 1u : NSONG;
        (void)song_new(pj_new ? (k + (sg > 0 ? 1u : NSONGX - 1u)) % NSONGX : sg > 0 ? 0u : NSONG - 1u);
        pj_look(); pj_same = !proj_dirty();
    }
    if (!(btn >> B_SAVE & 1u)) {             /* let go: a tap keeps the one in hand */
        ui.pj = 0;
        if (!pj_used) {
            if (st.playing) { ui.save = !ui.save; app_say(ui.save ? "SAVES ON STOP" : "NOT SAVED", ""); }
            else if (pj_over && !(pj_ask == 101 && now < ui.msg_until)) { pj_ask = 101; app_say("IN USE: AGAIN TO SAVE", ""); }
            else { ui.save = 0; proj_save(pj_cur); }
        }
        ui.keys |= keys;
    }
    ui.btn = btn;
    uint32_t kl = keys;
    for (int i = 0; i < NPROJ; i++) if (i == pj_cur ? now % 400u < 250u : pj_bpm[i] != 0) kl |= 1u << WK[i];
    plat_leds(btn | (st.playing ? 1u << B_PLAY : 0u), kl);
    return 1;
}
