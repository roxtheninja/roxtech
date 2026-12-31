/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH: the loop, played by hand. The white keys are its sixteen slices (held, they loop), the black ones what is done to it while
 * they are down; REC writes both, a sixteenth at a time, and the break goes on under it. The way of playing is CHOPPAH's
 * (Laurens Profittlich, github.com/profikid/fm1-break-choppah); the code is ours. */
enum { KP_R8, KP_R16, KP_R32, KP_REV, KP_GLITCH, KP_HALF, KP_TAPE, KP_GATE, KP_RND, KP_DUB, NKP };
static volatile uint16_t brk_hand;               /* the black keys down, a bit each */
static volatile uint8_t brk_snap = 1;            /* a slice waits for: 0 nothing, 1 the next sixteenth, 2 the next eighth */
static volatile uint8_t brk_erase;               /* what the take has goes, as it passes */
static volatile uint8_t brk_ph;                  /* how far into it, 0..255 */
static volatile uint16_t brk_did;                /* the black keys at work, the take's too */
static volatile uint8_t brk_busy;                /* something sounds, though the song is stopped */
static uint32_t brk_off;                         /* sixteenths added to the clock's, after a slice, until the bar line */

/* how much of the break a key loops, in slices. The codes 1..8 are halves, as they were always saved */
#define NKL 9
static const uint8_t KLO[NKL] = {9, 10, 1, 2, 3, 4, 6, 8, 11};
static float klen(uint8_t c) { return c == 9 ? 0.125f : c == 10 ? 0.25f : c == 11 ? 8.0f : (float)(c < 1 ? 2 : c > 8 ? 8 : c) * 0.5f; }
#define KDEC(k) ((k)->decay & 15u)               /* the decay's byte: its high half is where in the slice the loop starts, sixteenths of it */
#define KSTART(k) ((k)->decay >> 4)

static void bt_cell(btk_t *t, uint32_t p, uint16_t keep, uint16_t put) { t->c[p] = (uint16_t)((t->c[p] & keep) | put); }

static float break_frame(float spb)
{
    static uint32_t seen = ~0u, until, now, prev, roll_t, half_t;
    static int8_t was_h = -1, pend = -1, hand = -1, seq = -1, src_was = -1;
    static uint8_t now_rev, prev_rev, roll_was, half_was, open_ = 1, glitch;
    static float env = 1.0f, skew, last, res, roll_p, half_p, ra = 1.0f, og = 1.0f;
    static int8_t tr_was;
    const uint32_t len = brk_len, n16 = brk_n16, clock = (uint32_t)(song >> 32);
    const float cell = (float)len / 16.0f, src = (float)len / (float)n16;       /* a key's slice; a sixteenth */
    const float x = (float)(uint32_t)(song >> 8 & 0xFFFFFFu) / 16777216.0f * spb;
    const int play = st.playing;
    int jump = 0, step_new = 0, hit = 0;

    if (brk_fresh) {
        brk_fresh = 0; seen = ~0u; pend = hand = seq = -1; was_h = st.slice; brk_off = 0; roll_was = half_was = 0; open_ = 1; brk_fx = 0; glitch = 0;
        if (play && was_h >= 0) pend = was_h;    /* a key already down when PLAY comes */
        jump = 1;
    }
    if (play && clock != seen) { seen = clock; step_new = 1; }

    /* ---- the hand: a press waits for the grid, unless it comes just after it; a tap plays its whole slice */
    const int8_t h = st.slice;
    if (h != was_h) { if (h >= 0) pend = h; was_h = h; }
    if (pend >= 0) {
        const uint32_t g = brk_snap == 2 ? 2u : 1u;
        const float gx = (float)(clock % g) * spb + x;
        if (!play || !brk_snap || gx < 0.28f * spb) {
            hand = pend; pend = -1; hit = jump = 1;
            held_pos = 0.0f; env = 1.0f; skew = play && brk_snap ? gx : 0.0f;
            const float s = klen(kset[hand].len) * (float)n16 / 16.0f;
            until = clock + (s <= 1.0f ? 1u : (uint32_t)(s + 0.99f));
        }
    } else if (hand >= 0 && h != hand) {
        const float out = klen(kset[hand].len) * spb * (float)n16 / 16.0f;
        if (!play ? held_pos >= out - 1.0f : step_new && (int32_t)(clock - until) >= 0) {
            if (play) {                          /* the break goes on from where the slice ended, until the bar line */
                brk_off = ((uint32_t)(((float)hand + klen(kset[hand].len)) * (float)n16 / 16.0f + 0.5f) % n16 + n16 - clock % n16) % n16;
                if (st.rec) { btk_t *t = &btk; const uint32_t n = t->bars * 16u; for (uint32_t p = clock % n; p < n && (t->c[p] & 31u) && !(t->c[p] & BT_HIT); p++) bt_cell(t, p, 0xFFC0u, 0); }
            }
            hand = -1; jump = 1;
        }
    }

    /* ---- the take */
    static uint16_t cellv;
    if (play && (step_new || hit)) {
        btk_t *t = &btk;
        const uint32_t p = clock % (t->bars * 16u);
        if (brk_erase) t->c[p] = 0;
        if (st.rec) {
            if (hand >= 0) bt_cell(t, p, 0xFFC0u, (uint16_t)((uint32_t)(hand + 1) | (hit ? BT_HIT : 0u)));
            if (brk_hand) bt_cell(t, p, 0xFFFFu, (uint16_t)(brk_hand << 6));
        }
        cellv = t->c[p];
    }
    if (!play) { cellv = 0; seq = -1; }
    if (step_new) {
        const int8_t s = (int8_t)((cellv & 31u) - 1);
        if (s < 0) {
            if (seq >= 0 && hand < 0) { brk_off = ((uint32_t)(((float)seq + klen(kset[seq].len)) * (float)n16 / 16.0f + 0.5f) % n16 + n16 - clock % n16) % n16; jump = 1; }
            seq = -1;
        } else if ((cellv & BT_HIT) || s != seq) {
            seq = s;
            if (hand < 0) { held_pos = 0.0f; env = 1.0f; skew = 0.0f; jump = 1; }
        }
        if (clock % 16u == 0u) brk_off = 0;      /* and back in place */
    }
    const uint32_t pads = brk_hand | (uint32_t)cellv >> 6;
    brk_did = (uint16_t)pads;
    if (step_new) {                              /* GLITCH: every sixteenth its own treatment, the same ones each bar */
        const uint32_t p = clock % 16u;
        glitch = pads >> KP_GLITCH & 1u ? (uint8_t)(1u + ((p * 0x9E3779B1u + 0x51ED270Bu) >> 28) % 6u) : 0;
    } else if (!(pads >> KP_GLITCH & 1u)) glitch = 0;
    else if (!play) glitch = 2;
    brk_fx = (pads >> KP_TAPE & 1u ? 1u << FX_TAPESTOP : 0u) | (pads >> KP_GATE & 1u ? 1u << FX_GATE16 : 0u) | (pads >> KP_DUB & 1u ? 1u << FX_DELAY : 0u) | (glitch == 3 ? 1u << FX_CRUSH : 0u);
    const int rev = (pads >> KP_REV & 1u) ^ (glitch == 4);
    const int half = (pads >> KP_HALF & 1u) || glitch == 5;
    int slice = hand >= 0 ? hand : seq >= 0 ? seq : play ? loop_slice : -1;
    if (slice != src_was) { if (hand < 0 && seq < 0 && slice >= 0) { held_pos = 0.0f; env = 1.0f; skew = 0.0f; } src_was = (int8_t)slice; jump = 1; }

    if (VS(V_BREAK).tr != tr_was) { tr_was = VS(V_BREAK).tr; ra = fm_exp2f((float)tr_was / 12.0f); }
    if (step_new) {                              /* the loop goes on under it all */
        const uint32_t s = (clock + brk_off) % n16;
        prev = now % n16; prev_rev = now_rev;
        now = vary_pick(s, n16, pads >> KP_RND & 1u ? 100u : st.vary); now_rev = vary_rev;
        if (rev) { now ^= 1u; now_rev ^= 1u; }
        open_ = !btk.only;
    }
    if (!play && slice < 0) { brk_busy = fm_fabsf(res) > 0.0002f; res += jump ? last : 0.0f; res *= 0.985f; last = 0.0f; return res; }
    if (fill_on && slice < 0) { last = fill_read(spb, (clock + brk_off) % n16, x, n16, src, ra); return last; }
    brk_busy = 1;

    /* ---- where it is read */
    uint32_t roll = pads >> KP_R32 & 1u || glitch == 1 ? 3u : pads >> KP_R16 & 1u ? 2u : pads >> KP_R8 & 1u ? 1u : glitch == 2 ? 4u : play && slice < 0 ? vary_roll : 0u;
    const keyset_t *k = slice >= 0 ? &kset[slice] : 0;
    static const keyset_t *k_was; static uint8_t k_pitch; static float k_ra = 1.0f;
    if (k && (k != k_was || k_pitch != (uint8_t)k->pitch)) { k_was = k; k_pitch = (uint8_t)k->pitch; k_ra = fm_exp2f((float)k->pitch / 12.0f); }
    const float start = k ? ((float)slice + (float)KSTART(k) * 0.0625f) * cell : 0.0f;
    if (roll && roll != roll_was) { roll_t = play ? (uint32_t)x : 0u; roll_p = k ? start : (float)(now % n16) * src; jump = 1; }
    if (!roll && roll_was) jump = 1;
    roll_was = (uint8_t)roll;
    if (half && !half_was && !k) { half_t = 0; half_p = (float)(now % n16) * src + x; }
    if (half != half_was) jump = 1;
    half_was = (uint8_t)half;

    float b;
    if (roll) {                                  /* the same start, again and again */
        static const float PART[5] = {1.0f, 2.0f, 1.0f, 0.5f, 0.25f};
        const float part = spb * PART[roll], y0 = (float)roll_t, y = y0 - (float)(int)(y0 / part) * part;
        const float r = (k ? k_ra : 1.0f) * ra * (half ? 0.5f : 1.0f), L = src * PART[roll] > part * r ? src * PART[roll] : part * r;
        roll_t++;
        b = read_way(roll_p, L, y * r, k ? (k->mode == KM_REVERSE) ^ rev : rev) * fm_clampf(y / 24.0f, 0.0f, 1.0f) * fm_clampf((part - y) / 24.0f, 0.0f, 1.0f);
        brk_key = (uint8_t)((uint32_t)(roll_p / cell) & 15u); brk_ph = (uint8_t)(y * 255.0f / part);
        if (k) held_pos += 1.0f;
    } else if (k) {                              /* a slice, as its key says */
        const float L = klen(k->len), out = spb * (float)n16 / 16.0f * L, lsrc = cell * L;
        brk_key = (uint8_t)slice; brk_src = (uint8_t)((uint32_t)slice * n16 / 16u);
        float at = held_pos;
        int back = (k->mode == KM_REVERSE) ^ rev;
        if (k->mode != KM_ONESHOT) {             /* the first time round is shorter by as much as the press was late: then it is on the grid */
            const float per = out - skew;
            if (held_pos >= per && skew > 0.0f) { held_pos -= per; skew = 0.0f; }
            const float period = k->mode == KM_PINGPONG ? 2.0f * out : out;
            while (held_pos >= period) held_pos -= period;
            at = held_pos;
            if (k->mode == KM_PINGPONG && at >= out) { at -= out; back ^= 1; }
        }
        const float r = k_ra * ra * (half ? 0.5f : 1.0f), y = at * r, g = fm_clampf(at / 32.0f, 0.0f, 1.0f);
        brk_ph = (uint8_t)(fm_clampf(at / out, 0.0f, 1.0f) * 255.0f);
        if (k->mode == KM_ONESHOT) b = y < lsrc ? brk_at(back ? start + lsrc - y : start + y) * fm_clampf((lsrc - y) / 64.0f, 0.0f, 1.0f) : 0.0f;
        else {
            b = read_way(start, lsrc, y, back);
            const float left = out - at;
            if (left < 32.0f && held_pos + 33.0f > out) b *= fm_clampf(left / 32.0f, 0.0f, 1.0f);
        }
        b *= g;
        if (KDEC(k)) {                           /* 1: two seconds ... 10: a tick */
            static uint8_t d_was; static float dk_;
            if (d_was != KDEC(k)) { d_was = (uint8_t)KDEC(k); dk_ = 1.0f / (2.0f * fm_exp2f(-0.5f * (float)(d_was - 1)) * SR); }
            env = flush(env - env * dk_);
        }
        b *= env;
        held_pos += 1.0f;
    } else if (half) {                           /* the loop at half its speed, from where it was */
        const float y = half_p + (float)half_t++ * 0.5f * ra * (rev ? -1.0f : 1.0f) + (rev ? (float)len * 16.0f : 0.0f);
        b = brk_at(y);
        brk_key = (uint8_t)((uint32_t)(y / cell) & 15u); brk_src = (uint8_t)((uint32_t)(y / src) % n16); brk_ph = 0;
    } else {
        const uint32_t at = now % n16;
        brk_src = (uint8_t)at; brk_key = (uint8_t)(at * 16u / n16);
        brk_ph = (uint8_t)((n16 > 16u ? (float)(at & 1u) * 0.5f + x / spb * 0.5f : x / spb) * 255.0f);
        const float ps = ra > 1.0f ? src : src * ra;                /* higher: its own sixteenth, sooner over, and its end held while it fades; never the next hit */
        b = read_way((float)at * src, ps, x * ra, now_rev);
        if (x < 36.0f) {                         /* crossfade from the sixteenth before; the hits begin 40 samples in, whole (tools/grid_breaks.py) */
            const float w = x / 36.0f;
            b = b * w + read_way((float)(prev % n16) * src, ps, (spb + x) * ra, prev_rev) * (1.0f - w);
        }
        og += ((open_ ? 1.0f : 0.0f) - og) * 0.02f;
        b *= og;
    }
    if (jump) res = last - b;                    /* a cut: the step it would make is let go in a few milliseconds */
    res *= 0.97f;
    if (res < 0.0002f && res > -0.0002f) res = 0.0f;
    last = b + res;
    return last;
}
