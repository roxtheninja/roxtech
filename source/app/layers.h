/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH's LAYERS: four things that play by themselves under the rest, each with a level, a mute and seven knobs of its own. They follow the key, the tempo and
 * the kick, and are silent when the song is.
 *   RUMBLE  what a big room gives back of the kick: low, on the sixteenths between one and the next, and out of the bass's way
 *   DRONE   two pieces of metal that hum on the root and never agree
 *   PULSE   a small muted sound in threes over the four, its notes drawn again every eight bars
 *   STEAM   air: noise that opens and closes, broken up by the sixteenth
 * Looked at every LY_CTL samples; between two looks everything goes in straight lines, and a layer at 0 costs nothing. */
enum { LY_RUMBLE, LY_DRONE, LY_PULSE, LY_STEAM, NLY };
#define LY_CTL 32
static volatile uint8_t ly_v[NLY], ly_mute, ly_vol = 70;       /* the levels; a bit a layer: silent; the mixer's level of the four together */
enum { LP_A, LP_B, LP_C, LP_REV, LP_ECHO, LP_PAN, LP_PUMP, NLP };       /* RUMBLE: TUNE LENGTH DIRT; DRONE: TUNE CLASH BITE; PULSE: TUNE LENGTH RATE; STEAM: COLOUR RESO CHOP */
static const uint8_t LY_DEF[NLY][NLP] = {{50, 50, 50, 0, 0, 50, 50}, {50, 50, 50, 50, 0, 50, 50}, {50, 50, 50, 50, 50, 50, 50}, {50, 50, 50, 50, 0, 50, 50}};       /* as they were before they had knobs */
static volatile uint8_t ly_p[NLY][NLP];
static void ly_reset(int i) { for (int k = 0; k < NLP; k++) ly_p[i][k] = LY_DEF[i][k]; }
static void ly_init(void) { for (int i = 0; i < NLY; i++) { ly_v[i] = 0; ly_reset(i); } ly_mute = 0; ly_vol = 70; }
static uint32_t ly_every(void) { const uint32_t v = ly_p[LY_PULSE][LP_C]; return v < 15u ? 16u : v < 30u ? 8u : v < 45u ? 5u : v < 60u ? 3u : v < 80u ? 2u : 1u; }       /* PULSE's RATE: a hit every so many sixteenths */
static struct {
    float g[NLY], dg[NLY], lv[NLY];              /* the gains, on their way; as they are asked for, gliding */
    float re, pe, se, pi, pan, k;                /* envelopes: rumble, pulse, steam; the pulse's bending */
    uint32_t rp, rq, d[4], dq[4], pp, pq, pm, pmq, seen, rs;
    float di[2], ddi[2], n1, lp, b1l, b2l, b1r, b2r, f, df, q, dirt, mk;
    float pl[NLY], pr[NLY], rv[NLY], ec[NLY];    /* where each stands, and what it sends to the reverb and the echo */
    float wet, arv, aec;                         /* how much of the channel's effects is on; what the four send, on the whole */
    uint8_t on, busy;
} ly = {.seen = ~0u, .rs = 0x1986u, .q = 0.55f, .dirt = 1.6f, .mk = 1.0f};
static uint32_t ly_hash(uint32_t h) { h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; return h ^ h >> 15; }
static uint32_t ly_inc(float note) { return (uint32_t)(440.0f * fm_exp2f((note - 69.0f) * (1.0f / 12.0f)) / SR * 4294967296.0f); }
static float ly_x(int i, int k, float by) { return fm_exp2f((float)((int)ly_p[i][k] - 50) * by); }       /* a knob as a factor: 1 in the middle */
static float ly_semi(int i) { const int v = (int)ly_p[i][LP_A] - 50; return (float)((v * 12 + (v < 0 ? -25 : 25)) / 50); }       /* TUNE: an octave down to one up, by semitones */
static float ly_now(int i) { static const float K[NLY] = {3.33f, 8.67f, 5.0f, 4.83f}; return fm_sqrtf(fm_clampf(ly.g[i] * K[i], 0.0f, 1.0f)); }       /* how loud it is at the moment, 0..1: for the screen */
static void ly_look(float spb)
{
    const int run = st.playing && guard < 2 && !(lv_mute >> LM_LAY & 1u);
    int any = 0;
    for (int i = 0; i < NLY; i++) {
        const float to = run && !(ly_mute >> i & 1u) ? (float)ly_v[i] * (float)ly_vol * (0.01f / 70.0f) : 0.0f;
        ly.lv[i] += (to - ly.lv[i]) * 0.03f;
        if (ly.lv[i] < 0.0005f && to == 0.0f) ly.lv[i] = 0.0f;
        any |= ly.lv[i] > 0.0f;
        const float pan = (float)((int)ly_p[i][LP_PAN] - 50) * 0.02f, base = i == LY_PULSE ? 0.02f : 0.014f;
        const float to4[4] = {i == LY_PULSE || pan < 0.0f ? 1.0f : 1.0f - pan, i == LY_PULSE || pan > 0.0f ? 1.0f : 1.0f + pan, (float)ly_p[i][LP_REV] * base, (float)ly_p[i][LP_ECHO] * 0.02f};
        ly.pl[i] += (to4[0] - ly.pl[i]) * 0.05f; ly.pr[i] += (to4[1] - ly.pr[i]) * 0.05f; ly.rv[i] += (to4[2] - ly.rv[i]) * 0.05f; ly.ec[i] += (to4[3] - ly.ec[i]) * 0.05f;
    }
    ly.on = (uint8_t)any;
    {
        float s = 1e-6f, rv = 0.0f, ec = 0.0f;
        for (int i = 0; i < NLY; i++) { s += ly.lv[i]; rv += ly.lv[i] * ly.rv[i]; ec += ly.lv[i] * ly.ec[i]; }
        ly.arv = rv / s; ly.aec = ec / s;
        const int flat = st.djf[T_LAY] == 50 && eq_v[T_LAY][0] == 50 && eq_v[T_LAY][1] == 50 && eq_v[T_LAY][2] == 50;
        const float to = flat ? fm_clampf(fx_act[T_LAY], 0.0f, 1.0f) : 1.0f;
        ly.wet += (to - ly.wet) * 0.05f;
        if (to == 0.0f && ly.wet < 0.001f) ly.wet = 0.0f;
    }
    if (!any) { for (int i = 0; i < NLY; i++) ly.g[i] = ly.dg[i] = 0.0f; ly.seen = ~0u; return; }
    const uint32_t at = (uint32_t)(song >> 32);
    const int32_t root = 26 + (scale_note(0) - 26) % 12;
    const float c = (float)LY_CTL / spb;
    if (st.playing && at != ly.seen) {
        ly.seen = at;
        const uint32_t q = at & 3u, h = ly_hash(at & 63u);
        if (q) ly.re = q == 1u ? 0.62f : q == 2u ? 1.0f : 0.8f;
        ly.rq = ly_inc((float)root + (root < 31 ? 12.0f : 0.0f) + ly_semi(LY_RUMBLE));
        /* PULSE: three and three and two, over two bars, and now and then one more */
        static const uint8_t DG[8] = {0, 0, 4, 7, 1, 0, 5, 9};
        const uint32_t ev = ly_every(), p = at % 32u % ev, seed = ly_hash((at >> 7) * 977u + (uint32_t)sc_root * 31u + (uint32_t)st.scn);
        if (!p || ((h & 15u) == 3u && ev < 8u)) {
            const uint32_t w = ly_hash(seed + at % 16u * 131u);
            ly.pq = ly_inc((float)(root + 36 + sc_semi(DG[w & 7u])) + ly_semi(LY_PULSE));
            ly.pmq = (uint32_t)((float)ly.pq * ((w & 64u) ? 1.41f : 2.76f));
            ly.pe = 0.55f + 0.45f * (float)(w >> 8 & 255u) * (1.0f / 255.0f); ly.pi = 1.0f; ly.pan = fm_clampf((float)(w >> 16 & 255u) * (1.4f / 255.0f) - 0.7f + (float)((int)ly_p[LY_PULSE][LP_PAN] - 50) * 0.034f, -1.0f, 1.0f);
        }
        ly.se = (h >> 8 & 3u) ? 0.35f + 0.65f * (float)(h >> 12 & 255u) * (1.0f / 255.0f) : 0.12f;
        const float ch = (float)ly_p[LY_STEAM][LP_C] * 0.02f;      /* CHOP: 0 a steady wind; past the middle, holes in it */
        if (ch < 1.0f) ly.se = 1.0f - ch * (1.0f - ly.se); else if (ch > 1.0f && (float)(h >> 20 & 255u) < (ch - 1.0f) * 170.0f) ly.se = 0.0f;
    }
    ly.re *= 1.0f - fm_clampf(0.55f * c * ly_x(LY_RUMBLE, LP_B, -0.05f), 0.0f, 0.5f); ly.pe *= 1.0f - fm_clampf(0.95f * c * ly_x(LY_PULSE, LP_B, -0.05f), 0.0f, 0.5f); ly.pi *= 1.0f - 1.6f * c; if (ly_p[LY_STEAM][LP_C] >= 50) ly.se *= 1.0f - 0.5f * c;
    const float pos = (float)(at & 255u) + (float)(uint32_t)(song >> 16 & 0xFFFFu) * (1.0f / 65536.0f);      /* sixteen bars */
    /* the drone: its bending moves at two speeds that never meet */
    const float dt = ly_semi(LY_DRONE), bite = ly_x(LY_DRONE, LP_C, 0.04f);
    ly.dq[0] = ly_inc((float)root + 24.0f + dt); ly.dq[1] = (uint32_t)((float)ly.dq[0] * 1.414f);
    ly.dq[2] = ly_inc((float)root + 30.06f + dt + (float)((int)ly_p[LY_DRONE][LP_B] - 50) * 0.13f); ly.dq[3] = (uint32_t)((float)ly.dq[2] * 0.7071f);
    const float w1 = 0.5f - 0.5f * fm_sin_turns(FRAC(pos * (1.0f / 128.0f) + 0.25f)), w2 = 0.5f - 0.5f * fm_sin_turns(FRAC(pos * (1.0f / 85.333f) + 0.25f));
    ly.ddi[0] = ((0.10f + 0.42f * w1) * bite * (float)SN_N - ly.di[0]) * (0.05f / (float)LY_CTL);
    ly.ddi[1] = ((0.08f + 0.36f * w2) * bite * (float)SN_N - ly.di[1]) * (0.05f / (float)LY_CTL);
    const float cut = fm_clampf((0.12f + 0.55f * (0.5f - 0.5f * fm_sin_turns(FRAC(pos * (1.0f / 64.0f) + 0.25f)))) * ly_x(LY_STEAM, LP_A, 0.045f), 0.02f, 0.85f);
    ly.q = fm_clampf(0.55f * ly_x(LY_STEAM, LP_B, -0.045f), 0.11f, 1.0f); ly.mk = fm_sqrtf(ly.q * 1.8182f); ly.dirt = 1.6f * ly_x(LY_RUMBLE, LP_C, 0.045f);
    ly.df = (cut - ly.f) * (0.05f / (float)LY_CTL);
    ly.k = ly.pi * 0.42f * (float)SN_N;
    const float away = 1.0f - 0.6f * fm_clampf(bass_lvl * 1.6f, 0.0f, 1.0f);
    float duck[NLY];                             /* PUMP: how far each gives way to the kick */
    for (int i = 0; i < NLY; i++) { const float p = (float)ly_p[i][LP_PUMP]; duck[i] = 1.0f - fm_clampf(duck_env * 0.044f * p, 0.0f, p * 0.015f > 0.97f ? 0.97f : p * 0.015f); }
    const float to[NLY] = {ly.re * away * duck[0] * 0.30f, (0.55f + 0.45f * w2) * duck[1] * 0.115f, ly.pe * 0.20f * (0.4f + 0.6f * duck[2]), ly.se * duck[3] * ly.mk * 0.21f};
    for (int i = 0; i < NLY; i++) ly.dg[i] = (to[i] * ly.lv[i] - ly.g[i]) * (0.35f / (float)LY_CTL);
}
/* one sample: o[0], o[1] the sum, o[2], o[3] what of it goes to the reverb, o[4] to the echo. From RAM; it calls nothing */
static PLAT_RAM_CODE void ly_sum(float *o)
{
    float l = 0.0f, r = 0.0f, wl = 0.0f, wr = 0.0f, e = 0.0f;
    ly.rs = ly.rs * 1664525u + 1013904223u;
    const float n0 = (float)(int32_t)ly.rs * (1.0f / 2147483648.0f), n1 = (float)(int32_t)(ly.rs << 13) * (1.0f / 2147483648.0f);
    if (ly.lv[LY_DRONE] > 0.0f) {
        ly.di[0] += ly.ddi[0]; ly.di[1] += ly.ddi[1]; ly.g[LY_DRONE] += ly.dg[LY_DRONE];
        for (int i = 0; i < 4; i++) ly.d[i] += ly.dq[i];
        const float a = mt_sin[((ly.d[0] >> 22) + (uint32_t)(int32_t)(mt_sin[ly.d[1] >> 22] * ly.di[0])) & (SN_N - 1u)];
        const float b = mt_sin[((ly.d[2] >> 22) + (uint32_t)(int32_t)(mt_sin[ly.d[3] >> 22] * ly.di[1])) & (SN_N - 1u)];
        const float x = (a + 0.35f * b) * ly.g[LY_DRONE] * ly.pl[LY_DRONE], y = (b + 0.35f * a) * ly.g[LY_DRONE] * ly.pr[LY_DRONE];
        l += x; r += y; wl += x * ly.rv[LY_DRONE]; wr += y * ly.rv[LY_DRONE]; e += (x + y) * 0.5f * ly.ec[LY_DRONE];
    }
    if (ly.lv[LY_STEAM] > 0.0f) {
        ly.g[LY_STEAM] += ly.dg[LY_STEAM]; ly.f += ly.df;
        const float f = ly.f, q = ly.q;
        ly.b2l += f * ly.b1l; ly.b1l += f * (n0 - ly.b2l - q * ly.b1l);
        ly.b2r += f * ly.b1r; ly.b1r += f * (n1 - ly.b2r - q * ly.b1r);
        const float x = ly.b1l * ly.g[LY_STEAM] * ly.pl[LY_STEAM], y = ly.b1r * ly.g[LY_STEAM] * ly.pr[LY_STEAM];
        l += x; r += y; wl += x * ly.rv[LY_STEAM]; wr += y * ly.rv[LY_STEAM]; e += (x + y) * 0.5f * ly.ec[LY_STEAM];
    }
    if (ly.lv[LY_PULSE] > 0.0f) {
        ly.g[LY_PULSE] += ly.dg[LY_PULSE];
        ly.pp += ly.pq; ly.pm += ly.pmq;
        const float s = mt_sin[((ly.pp >> 22) + (uint32_t)(int32_t)(mt_sin[ly.pm >> 22] * ly.k)) & (SN_N - 1u)] * ly.g[LY_PULSE];
        l += s * (1.0f - ly.pan); r += s * (1.0f + ly.pan); wl += s * ly.rv[LY_PULSE]; wr += s * ly.rv[LY_PULSE]; e += s * ly.ec[LY_PULSE];
    }
    if (ly.lv[LY_RUMBLE] > 0.0f) {
        ly.g[LY_RUMBLE] += ly.dg[LY_RUMBLE];
        ly.rp += ly.rq;
        ly.n1 += (n0 - ly.n1) * 0.03f;
        ly.lp += (ly.n1 - ly.lp) * 0.03f;                /* the room: noise under 100 Hz, that shakes it */
        float s = (mt_sin[ly.rp >> 22] * (0.8f + 5.0f * ly.lp) + 4.0f * ly.lp) * ly.dirt;
        s = s > 2.0f ? 2.0f : s < -2.0f ? -2.0f : s;
        s = s * (1.0f - s * s * 0.0833f) * ly.g[LY_RUMBLE];
        const float x = s * ly.pl[LY_RUMBLE], y = s * ly.pr[LY_RUMBLE];
        l += x; r += y; wl += x * ly.rv[LY_RUMBLE]; wr += y * ly.rv[LY_RUMBLE]; e += s * ly.ec[LY_RUMBLE];
    }
    o[0] = l; o[1] = r; o[2] = wl; o[3] = wr; o[4] = e;
}
