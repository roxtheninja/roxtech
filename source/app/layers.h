/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH's LAYERS: four things that play by themselves under the rest, each with a level and nothing else. They follow the key, the tempo and
 * the kick, and are silent when the song is.
 *   RUMBLE  what a big room gives back of the kick: low, on the sixteenths between one and the next, and out of the bass's way
 *   DRONE   two pieces of metal that hum on the root and never agree
 *   PULSE   a small muted sound in threes over the four, its notes drawn again every eight bars
 *   STEAM   air: noise that opens and closes, broken up by the sixteenth
 * Looked at every LY_CTL samples; between two looks everything goes in straight lines, and a layer at 0 costs nothing. */
enum { LY_RUMBLE, LY_DRONE, LY_PULSE, LY_STEAM, NLY };
#define LY_CTL 32
static volatile uint8_t ly_v[NLY];
static struct {
    float g[NLY], dg[NLY], lv[NLY];              /* the gains, on their way; as they are asked for, gliding */
    float re, pe, se, pi, pan, k;                /* envelopes: rumble, pulse, steam; the pulse's bending */
    uint32_t rp, rq, d[4], dq[4], pp, pq, pm, pmq, seen, rs;
    float di[2], ddi[2], n1, lp, b1l, b2l, b1r, b2r, f, df;
    uint8_t on, busy;
} ly = {.seen = ~0u, .rs = 0x1986u};
static uint32_t ly_hash(uint32_t h) { h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; return h ^ h >> 15; }
static uint32_t ly_inc(float note) { return (uint32_t)(440.0f * fm_exp2f((note - 69.0f) * (1.0f / 12.0f)) / SR * 4294967296.0f); }
static void ly_look(float spb)
{
    const int run = st.playing && guard < 2;
    int any = 0;
    for (int i = 0; i < NLY; i++) {
        const float to = run ? (float)ly_v[i] * 0.01f : 0.0f;
        ly.lv[i] += (to - ly.lv[i]) * 0.03f;
        if (ly.lv[i] < 0.0005f && to == 0.0f) ly.lv[i] = 0.0f;
        any |= ly.lv[i] > 0.0f;
    }
    ly.on = (uint8_t)any;
    if (!any) { for (int i = 0; i < NLY; i++) ly.g[i] = ly.dg[i] = 0.0f; ly.seen = ~0u; return; }
    const uint32_t at = (uint32_t)(song >> 32);
    const int32_t root = 26 + (scale_note(0) - 26) % 12;
    const float c = (float)LY_CTL / spb;
    if (st.playing && at != ly.seen) {
        ly.seen = at;
        const uint32_t q = at & 3u, h = ly_hash(at & 63u);
        if (q) ly.re = q == 1u ? 0.62f : q == 2u ? 1.0f : 0.8f;
        ly.rq = ly_inc((float)root + (root < 31 ? 12.0f : 0.0f));
        /* PULSE: three and three and two, over two bars, and now and then one more */
        static const uint8_t DG[8] = {0, 0, 4, 7, 1, 0, 5, 9};
        const uint32_t p = at % 32u % 3u, seed = ly_hash((at >> 7) * 977u + (uint32_t)sc_root * 31u + (uint32_t)st.scn);
        if (!p || (h & 15u) == 3u) {
            const uint32_t w = ly_hash(seed + at % 16u * 131u);
            ly.pq = ly_inc((float)(root + 36 + sc_semi(DG[w & 7u])));
            ly.pmq = (uint32_t)((float)ly.pq * ((w & 64u) ? 1.41f : 2.76f));
            ly.pe = 0.55f + 0.45f * (float)(w >> 8 & 255u) * (1.0f / 255.0f); ly.pi = 1.0f; ly.pan = (float)(w >> 16 & 255u) * (1.4f / 255.0f) - 0.7f;
        }
        ly.se = (h >> 8 & 3u) ? 0.35f + 0.65f * (float)(h >> 12 & 255u) * (1.0f / 255.0f) : 0.12f;
    }
    ly.re *= 1.0f - 0.55f * c; ly.pe *= 1.0f - 0.95f * c; ly.pi *= 1.0f - 1.6f * c; ly.se *= 1.0f - 0.5f * c;
    const float pos = (float)(at & 255u) + (float)(uint32_t)(song >> 16 & 0xFFFFu) * (1.0f / 65536.0f);      /* sixteen bars */
    /* the drone: its bending moves at two speeds that never meet */
    ly.dq[0] = ly_inc((float)root + 24.0f); ly.dq[1] = (uint32_t)((float)ly.dq[0] * 1.414f);
    ly.dq[2] = ly_inc((float)root + 30.06f); ly.dq[3] = (uint32_t)((float)ly.dq[2] * 0.7071f);
    const float w1 = 0.5f - 0.5f * fm_sin_turns(FRAC(pos * (1.0f / 128.0f) + 0.25f)), w2 = 0.5f - 0.5f * fm_sin_turns(FRAC(pos * (1.0f / 85.333f) + 0.25f));
    ly.ddi[0] = ((0.10f + 0.42f * w1) * (float)SN_N - ly.di[0]) * (0.05f / (float)LY_CTL);
    ly.ddi[1] = ((0.08f + 0.36f * w2) * (float)SN_N - ly.di[1]) * (0.05f / (float)LY_CTL);
    const float cut = 0.12f + 0.55f * (0.5f - 0.5f * fm_sin_turns(FRAC(pos * (1.0f / 64.0f) + 0.25f)));
    ly.df = (cut - ly.f) * (0.05f / (float)LY_CTL);
    ly.k = ly.pi * 0.42f * (float)SN_N;
    const float away = 1.0f - 0.6f * fm_clampf(bass_lvl * 1.6f, 0.0f, 1.0f), duck = 1.0f - fm_clampf(duck_env * 2.2f, 0.0f, 0.75f);
    const float to[NLY] = {ly.re * away * duck * 0.30f, (0.55f + 0.45f * w2) * duck * 0.115f, ly.pe * 0.20f * (0.4f + 0.6f * duck), ly.se * duck * 0.21f};
    for (int i = 0; i < NLY; i++) ly.dg[i] = (to[i] * ly.lv[i] - ly.g[i]) * (0.35f / (float)LY_CTL);
}
/* one sample: o[0], o[1] the sum, o[2], o[3] what of it goes to the reverb, o[4] to the echo. From RAM; it calls nothing */
static PLAT_RAM_CODE void ly_sum(float *o)
{
    float l = 0.0f, r = 0.0f, wl, wr, e = 0.0f;
    ly.rs = ly.rs * 1664525u + 1013904223u;
    const float n0 = (float)(int32_t)ly.rs * (1.0f / 2147483648.0f), n1 = (float)(int32_t)(ly.rs << 13) * (1.0f / 2147483648.0f);
    if (ly.lv[LY_DRONE] > 0.0f) {
        ly.di[0] += ly.ddi[0]; ly.di[1] += ly.ddi[1]; ly.g[LY_DRONE] += ly.dg[LY_DRONE];
        for (int i = 0; i < 4; i++) ly.d[i] += ly.dq[i];
        const float a = mt_sin[((ly.d[0] >> 22) + (uint32_t)(int32_t)(mt_sin[ly.d[1] >> 22] * ly.di[0])) & (SN_N - 1u)];
        const float b = mt_sin[((ly.d[2] >> 22) + (uint32_t)(int32_t)(mt_sin[ly.d[3] >> 22] * ly.di[1])) & (SN_N - 1u)];
        l += (a + 0.35f * b) * ly.g[LY_DRONE]; r += (b + 0.35f * a) * ly.g[LY_DRONE];
    }
    if (ly.lv[LY_STEAM] > 0.0f) {
        ly.g[LY_STEAM] += ly.dg[LY_STEAM]; ly.f += ly.df;
        const float f = ly.f;
        ly.b2l += f * ly.b1l; ly.b1l += f * (n0 - ly.b2l - 0.55f * ly.b1l);
        ly.b2r += f * ly.b1r; ly.b1r += f * (n1 - ly.b2r - 0.55f * ly.b1r);
        l += ly.b1l * ly.g[LY_STEAM]; r += ly.b1r * ly.g[LY_STEAM];
    }
    wl = l * 0.7f; wr = r * 0.7f;
    if (ly.lv[LY_PULSE] > 0.0f) {
        ly.g[LY_PULSE] += ly.dg[LY_PULSE];
        ly.pp += ly.pq; ly.pm += ly.pmq;
        const float s = mt_sin[((ly.pp >> 22) + (uint32_t)(int32_t)(mt_sin[ly.pm >> 22] * ly.k)) & (SN_N - 1u)] * ly.g[LY_PULSE];
        l += s * (1.0f - ly.pan); r += s * (1.0f + ly.pan); wl += s; wr += s; e = s;
    }
    if (ly.lv[LY_RUMBLE] > 0.0f) {
        ly.g[LY_RUMBLE] += ly.dg[LY_RUMBLE];
        ly.rp += ly.rq;
        ly.n1 += (n0 - ly.n1) * 0.03f;
        ly.lp += (ly.n1 - ly.lp) * 0.03f;                /* the room: noise under 100 Hz, that shakes it */
        float s = (mt_sin[ly.rp >> 22] * (0.8f + 5.0f * ly.lp) + 4.0f * ly.lp) * 1.6f;
        s = s > 2.0f ? 2.0f : s < -2.0f ? -2.0f : s;
        s = s * (1.0f - s * s * 0.0833f) * ly.g[LY_RUMBLE];
        l += s; r += s;
    }
    o[0] = l; o[1] = r; o[2] = wl; o[3] = wr; o[4] = e;
}
