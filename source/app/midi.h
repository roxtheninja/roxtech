/* SPDX-License-Identifier: MPL-2.0 */
/* ROXDRUM: MIDI. The clock followed (USB, the TRS jack) or sent (USB), start and stop, and the notes' channels.
 * Following: a filter takes the jitter out of the ticks and gives the tempo; the song's place is never jumped, it is leaned (6 % at the
 * most) until it sits on the master's. The clock lost, the song goes on by itself at the last tempo. */
enum { CK_FOLLOW, CK_SEND, CK_OFF };
enum { MS_CLOCK, MS_TRANS, MS_OFFS, MS_NOTES, MS_BREAK, MS_PADS, MS_BASS, MS_DRUMS, NMS };
#define CH_ALL 17u
static uint8_t mset[NMS] = {CK_FOLLOW, 1, 20, 1, 3, CH_ALL, 2, 10};      /* offset: 20 is none, a step a millisecond; channels: 0 off, 1..16, 17 the ones nobody has */
static const uint8_t MSX[NMS] = {2, 1, 40, 1, CH_ALL, CH_ALL, CH_ALL, CH_ALL};       /* the most of each */
static uint8_t glob_new;                     /* something here changed: proj.h keeps it, at STOP */
#ifdef PLAT_HOST                             /* the simulator's time is its own, not the computer's */
#define CK_NOW() (plat_ms() * 24000u)
#define CK_STAMP() CK_NOW()
#else
#define CK_NOW() plat_ticks24()
#define CK_STAMP() plat_midi_in_t24()
#endif
#define CK_LAT 139264u                       /* 24ths of a microsecond from a block's render to its sound: the block before it, 256 frames */

/* 64 bits without the compiler's library, which the FM-1's build does not have: sixteenths in 32.32 from a float and back, and ticks (six a sixteenth) */
static uint64_t q32(float x)
{
    int32_t i = (int32_t)x;
    if ((float)i > x) i--;
    return (uint64_t)(uint32_t)i << 32 | (uint32_t)((x - (float)i) * 4294967040.0f);
}
static uint64_t ticks_q32(uint32_t t)
{
    static const uint32_t S[6] = {0u, 715827882u, 1431655765u, 2147483648u, 2863311530u, 3579139413u};
    return (uint64_t)(t / 6u) << 32 | S[t % 6u];
}

/* the render's side: where the song was at this block's start */
static volatile uint64_t ck_song;
static volatile uint32_t ck_at, ck_seq;
static volatile uint32_t ck_inc, ck_acc, ck_want;      /* the clock sent: its phase, 32 bits a tick */
static volatile uint8_t ck_go, ck_halt, ck_track;
static void ck_block(void)
{
    static uint8_t was;
    static uint32_t left;
    const uint32_t now = CK_NOW();
    ck_seq++; ck_song = st.restart ? ck_from : song; ck_at = now; ck_seq++;
    if (mset[MS_CLOCK] == CK_SEND && st.bpm > 1.0f) {
        const float per = 60.0e6f / st.bpm;              /* a tick, in 24ths of a microsecond */
        const uint32_t nom = (uint32_t)(4294967296.0f * 2400.0f / per);
        if (st.restart && st.playing) { ck_go = 1; ck_track = 0; left = 3u; }
        else if (was && !st.playing) { ck_halt = 1; ck_track = 0; }
        int32_t e = 0;
        if (st.playing && !st.restart && !left) {
            const float late = ((float)(CK_LAT + (20 - (int)mset[MS_OFFS]) * 24000)) / per;       /* in ticks: heard later than rendered */
            const uint32_t w = (uint32_t)song * 6u - (uint32_t)q32(late);
            e = (int32_t)(w - ck_acc);
        }
        if (left) left--;
        ck_inc = nom + (uint32_t)(e / 928);              /* taken up in sixteen blocks */
    }
    was = st.playing;
}
/* 10 kHz, in the timer: the ticks leave on time, whatever the screen and the render do */
void app_tick_fast(void)
{
    static uint16_t wait;
    if (mset[MS_CLOCK] != CK_SEND) { ck_go = ck_halt = 0; wait = 0; return; }
    if (ck_halt) { ck_halt = 0; wait = 0; ck_go = 0; if (mset[MS_TRANS]) (void)plat_midi_rt(0x0Fu | 0xFCu << 8); }
    if (ck_go) { ck_go = 0; const int w = 58 + (20 - (int)mset[MS_OFFS]) * 10; wait = (uint16_t)(w < 1 ? 1 : w); }
    if (wait) {
        if (--wait) return;                  /* a few milliseconds without a tick, then the first beat */
        if (mset[MS_TRANS]) (void)plat_midi_rt(0x0Fu | 0xFAu << 8);
        (void)plat_midi_rt(0x0Fu | 0xF8u << 8);
        ck_acc = 0;
        return;
    }
    const uint32_t a = ck_acc, b = a + ck_inc;
    ck_acc = b;
    if (b < a) (void)plat_midi_rt(0x0Fu | 0xF8u << 8);
}

/* the main loop's side: the clock that comes */
static struct { uint32_t pred, last, ms; float per; uint16_t n; } dl;
static uint8_t ck_on, ck_run, ck_arm, ck_join, ck_lock, ck_far;      /* here; its song goes; starts at the next tick; waits for its bar; 1 on its ticks, 2 on its bars; a tempo we cannot take */
static uint32_t ck_n, ck_a;                  /* the ticks since its start; since ours */
static float ck_err;                         /* sixteenths, for the tests */
static uint32_t song_home(void);
static void ck_start_at(uint32_t tick, uint32_t t)
{
    const float el = dl.per > 1.0f ? ((float)(int32_t)(CK_NOW() - t) + (float)CK_LAT + ((float)mset[MS_OFFS] - 20.0f) * 24000.0f) / dl.per / 6.0f : 0.0f;
    if (!tick) tick = song_home() * 96u;     /* only its place in the bar is followed */
    ck_from = ticks_q32(tick) + q32(el < 0.0f ? 0.0f : el > 0.6f ? 0.6f : el);
    ck_lock = 2; ck_join = 0; ck_nudge = 1.0f;
    st.restart = 1; st.playing = 1;
}
static void ck_lost(void)
{
    if (ck_on && st.playing) st.bpm = (float)(int32_t)(st.bpm + 0.5f);
    dl.n = 0; ck_on = ck_run = ck_arm = ck_join = ck_lock = 0; ck_nudge = 1.0f;
}
static void ck_tick(uint32_t t)
{
    if (dl.n && t - dl.last > 12000000u) dl.n = 0;
    if (!dl.n) { dl.n = 1; dl.pred = t; }
    else if (dl.n == 1) { dl.per = (float)(t - dl.last); dl.pred = t; dl.n = 2; }
    else {
        const uint32_t p = dl.pred + (uint32_t)dl.per;
        const float e = (float)(int32_t)(t - p), a = dl.n < 24 ? 0.3f : 0.08f, b = dl.n < 24 ? 0.045f : 0.0032f;
        if (e > dl.per * 0.6f || e < -dl.per * 0.6f) { dl.n = 1; dl.pred = t; }      /* another tempo, or a hole: from here again */
        else { dl.pred = p + (uint32_t)(int32_t)(a * e); dl.per += b * e; if (dl.n < 60000) dl.n++; }
    }
    dl.last = t; dl.ms = plat_ms();
    if (dl.n >= 6) {
        const float bpm = 60.0e6f / dl.per;
        ck_far = bpm < 79.5f || bpm > 220.5f;
        if (!ck_far) { ck_on = 1; if (bpm - st.bpm > 0.02f || st.bpm - bpm > 0.02f) st.bpm = bpm; }
    }
    uint32_t i = 0;
    if (ck_run) {
        i = ck_n++;
        if (ck_arm) { ck_arm = 0; ck_start_at(i, t); return; }
        if (ck_join && i % 96u == 0u) { ck_start_at(i, t); return; }
    }
    if (!st.playing) { ck_lock = 0; ck_nudge = 1.0f; return; }
    if (!ck_on || dl.n < 2 || st.restart) { if (ck_lock == 1) ck_a++; return; }
    if (ck_lock == 2 && !ck_run) ck_lock = 0;
    uint64_t s; uint32_t at, q;
    do { q = ck_seq; s = ck_song; at = ck_at; } while (q != ck_seq || (q & 1u));
    const float rate = st.bpm / 360.0e6f;                /* sixteenths in a 24th of a microsecond */
    const uint64_t pos = s + q32((float)(int32_t)(dl.pred - at) * rate);
    if (!ck_lock) { ck_lock = 1; ck_a = (uint32_t)(((pos << 2) + (pos << 1) + 0x80000000u) >> 32); }      /* started by hand: on the nearest tick */
    if (ck_lock == 1) i = ck_a++;
    const uint64_t want = ticks_q32(i) + q32(((float)CK_LAT + ((float)mset[MS_OFFS] - 20.0f) * 24000.0f) * rate);
    const uint64_t df = want - pos;
    const float e = (float)((int32_t)((uint32_t)(df >> 32) << 28) >> 28) + (float)(uint32_t)df * (1.0f / 4294967296.0f);      /* within a bar */
    ck_err = e;
    const float lim = e > 0.5f || e < -0.5f ? 0.06f : 0.04f, v = e * 0.25f;
    ck_nudge = 1.0f + (v > lim ? lim : v < -lim ? -lim : v);
}
