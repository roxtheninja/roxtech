/* SPDX-License-Identifier: MPL-2.0 */
/* What lives behind ROXDRUM's pages: a track at night that runs with the song, a car, a city of levels, a moon and a ring over a sea, and a
 * shape for each drum. Nothing here keeps time by itself: look_tick moves it, once a frame. */

/* the ground in perspective, r rows of it: a chequered floor to a far point. cw: how wide a square is at the near edge; lo..hi: the columns in light (0..16 across the screen) */
static float road_s(int32_t r, int32_t R) { return ((float)r + 3.0f) / ((float)R + 2.0f); }      /* how near a row is, up to 1 */
static float road_c(float s, float curve) { return 120.0f + curve * (1.0f - s) * (1.0f - s) * 80.0f; }
static void road(int32_t y, int32_t R, float curve, float cw, float at, float lo, float hi)
{
    if (dry) { note4(y, R, (int32_t)(curve * 256.0f), (int32_t)(at * 32.0f), (uint32_t)(int32_t)(lo * 8.0f) << 8 | (uint32_t)(int32_t)(hi * 8.0f)); return; }
    const uint16_t far_ = RAW(0, 10, 40), a = RAW(4, 24, 84), b = RAW(20, 66, 176);
    for (int32_t r = 0; r < R; r++) {
        if ((uint32_t)(y + r) >= cv_h) continue;
        const float s = road_s(r, R), w = cw * s, cx = road_c(s, curve), v = 2.2f / s + at;
        const uint32_t odd = (uint32_t)(int32_t)v & 1u, t = (uint32_t)(s * 256.0f);
        uint16_t o[2][4];
        dth(o[0], far_, a, t, y + r); dth(o[1], far_, b, t, y + r);
        uint32_t u = (uint32_t)(int32_t)((64.0f - cx / w) * 65536.0f);
        const uint32_t du = (uint32_t)(65536.0f / w);
        uint16_t *p = &cv_px[(uint32_t)(y + r) * 240u];
        for (int32_t x = 0; x < 240; x++, u += du) p[x] = o[(u >> 16 ^ odd) & 1u][x & 3];
        if (hi > lo) {
            const int32_t xa = (int32_t)(cx + (lo - 8.0f) * w + 0.5f), xb = (int32_t)(cx + (hi - 8.0f) * w + 0.5f);
            dth(o[0], RAW(0, 40, 130), odd ? HI : mixc(HI, ICE, 18), t, y + r);
            row4(xa, y + r, xb > xa ? xb - xa : 1, o[0]);
        }
    }
}
static void beam(int32_t y, int32_t R, float lane, float cw, uint16_t c)      /* a line down one place of it */
{
    const float s0 = road_s(0, R), n = 120.0f + (lane - 8.0f) * cw, f = 120.0f + (lane - 8.0f) * cw * s0;
    line((int32_t)f, y, (int32_t)n, y + R - 1, c); line((int32_t)f, y, (int32_t)n + 1, y + R - 1, c);
}

/* ---- the car, from behind: seven solids, the far ones first ---- */
static void solid(const int8_t *q, int kind)           /* z near, far; the same at the top; half widths near and far, foot and top; heights of foot, near top, far top; where it is across. Fiftieths */
{
    float p[8][3];
    for (int i = 0; i < 8; i++) {            /* 0-3 the foot, 4-7 the top; near left, near right, far right, far left */
        const int top = i >> 2, fz = (i & 3) > 1, right = (i & 3) == 1 || (i & 3) == 2, w = q[4 + top * 2 + fz];
        see((float)(q[11] + (right ? w : -w)) * 0.02f, (float)(top ? q[9 + fz] : q[8]) * 0.02f, (float)q[top * 2 + fz] * 0.02f, p[i]);
    }
    static const uint8_t F[4][4] = {{0, 4, 7, 3}, {1, 5, 6, 2}, {4, 5, 6, 7}, {0, 1, 5, 4}};      /* left, right, top, back */
    static const uint8_t L[4][4] = {{70, 84, 186, 122}, {16, 20, 34, 24}, {74, 90, 214, 64}, {0, 0, 255, 200}};      /* paint, rubber, glass, stripe */
    for (int f = 0; f < 4; f++) {
        const float *a = p[F[f][0]], *b = p[F[f][1]], *c = p[F[f][2]], *d = p[F[f][3]], t = turn(a, b, c);
        if (f < 2 ? t <= 0.0f : t >= 0.0f) continue;
        const float x[4] = {a[0], b[0], c[0], d[0]}, y[4] = {a[1], b[1], c[1], d[1]};
        facet(4, x, y, L[kind][f]);
    }
}
static void car(float x, float y, float size, float yaw, uint32_t lights)
{
    static const int8_t P[9][12] = {
        {30, 60, 30, 60, 9, 9, 9, 9, 0, 22, 22, 45}, {30, 60, 30, 60, 9, 9, 9, 9, 0, 22, 22, -45},      /* front wheels */
        {-66, 74, -62, 72, 44, 38, 42, 32, 8, 31, 20, 0}, {12, 74, 12, 72, 7, 6, 7, 6, 20, 26, 21, 0},      /* the body and its stripe */
        {-48, 28, -34, 8, 34, 32, 26, 24, 26, 50, 49, 0}, {-34, 8, -33, 7, 7, 7, 7, 7, 49, 51, 50, 0},      /* the cabin */
        {-62, -30, -62, -30, 10, 10, 10, 10, 0, 24, 24, 45}, {-62, -30, -62, -30, 10, 10, 10, 10, 0, 24, 24, -45},
        {-76, -62, -78, -62, 46, 46, 48, 48, 44, 48, 49, 0}};  /* the wing */
    static const uint8_t KIND[9] = {1, 1, 0, 3, 2, 3, 1, 1, 0};
    if (dry) { note4((int32_t)(x * 8.0f), (int32_t)(y * 8.0f), (int32_t)(yaw * 999.0f), (int32_t)lights, 3u); return; }
    for (int32_t i = 0; i < 5; i++) wash((int32_t)(x - size * 0.2f) + i, (int32_t)y - 1 + i / 2, (int32_t)(size * 0.4f) - 2 * i, 1, C_BLACK, 24);      /* its shadow */
    eye_at(yaw, 0.062f, size, 5.0f, x, y);
    for (int i = 0; i < 9; i++) {
        if (i == 8) {                        /* under the wing: the lights */
            for (int k = -1; k < 2; k += 2) {
                float a[3], b[3];
                see((float)k * 0.82f, 0.50f, -1.30f, a); see((float)k * 0.42f, 0.36f, -1.31f, b);
                const int32_t xa = (int32_t)(k < 0 ? a[0] : b[0]), xb = (int32_t)(k < 0 ? b[0] : a[0]);
                box(xa, (int32_t)a[1], xb - xa + 1, 3, lights > 20u ? C_WHITE : mixc(HI, ICE, lights + 8u));
                if (lights > 8u) wash(xa - 2, (int32_t)a[1] - 1, xb - xa + 5, 5, HI, lights / 2u);
            }
        }
        solid(P[i], KIND[i]);
    }
}

/* ---- two bodies for the sky: a moon with facets, and a ring ---- */
static void moon(int32_t cx, int32_t cy, float r, float rot)
{
    if (dry) return;
    eye_at(0.0f, 0.05f, r * 6.0f, 6.0f, (float)cx, (float)cy);
    float *p = scr;                          /* 5 rounds of 12 points */
    for (int j = 0; j < 6; j++) {
        const float a = (float)j * 0.1f, y = fm_sin_turns(FRAC(a + 0.25f)), q = fm_sin_turns(a);
        for (int i = 0; i < 12; i++) { const float b = FRAC((float)i / 12.0f + rot + (float)(j & 1) * 0.04167f); see(q * fm_sin_turns(FRAC(b + 0.25f)), y, q * fm_sin_turns(b), &p[(j * 12 + i) * 3]); }
    }
    for (int j = 0; j < 5; j++)
        for (int i = 0; i < 12; i++) {
            const int k = (i + 1) % 12;
            const float *a = &p[(j * 12 + i) * 3], *b = &p[(j * 12 + k) * 3], *c = &p[(j * 12 + 12 + k) * 3], *d = &p[(j * 12 + 12 + i) * 3];
            if (turn(a, b, c) + turn(a, c, d) >= 0.0f) continue;
            const float x[4] = {a[0], b[0], c[0], d[0]}, y[4] = {a[1], b[1], c[1], d[1]};
            const float lx = ((x[0] + x[1] + x[2] + x[3]) * 0.25f - (float)cx) / r, ly = ((y[0] + y[1] + y[2] + y[3]) * 0.25f - (float)cy) / r;      /* the light comes from up on the left */
            const int32_t s = (int32_t)(150.0f - 78.0f * lx - 78.0f * ly) + ((i * 5 + j * 3) & 3) * 10;
            facet(4, x, y, (uint32_t)(s < 20 ? 20 : s > 250 ? 250 : s));
        }
}
static void torus(int32_t cx, int32_t cy, float r, float fat, float rot, float roll)
{
    if (dry) return;
    enum { TN_ = 14, TM_ = 6 };
    float *p = scr;
    eye_at(rot, 0.10f, r * 5.0f, 5.0f, (float)cx, (float)cy);
    for (int i = 0; i < TN_; i++) {
        const float a = (float)i / (float)TN_, ca = fm_sin_turns(FRAC(a + 0.25f)), sa = fm_sin_turns(a);
        for (int j = 0; j < TM_; j++) { const float b = FRAC((float)j / (float)TM_ + roll), q = 1.0f + fat * fm_sin_turns(FRAC(b + 0.25f)); see(q * ca, q * sa, fat * fm_sin_turns(b), &p[(i * TM_ + j) * 3]); }
    }
    uint8_t ix[TN_ * TM_];
    int n = 0;
    float *z = &scr[TN_ * TM_ * 3];
#define TQ(i, j) &p[(((i) % TN_) * TM_ + (j) % TM_) * 3]
    for (int i = 0; i < TN_ * TM_; i++) {
        const float *a = TQ(i / TM_, i % TM_), *b = TQ(i / TM_ + 1, i % TM_), *c = TQ(i / TM_ + 1, i % TM_ + 1), *d = TQ(i / TM_, i % TM_ + 1);
        if (turn(a, b, c) + turn(a, c, d) <= 0.0f) continue;
        const float k = a[2] + b[2] + c[2] + d[2];
        int at = n++;
        while (at > 0 && z[at - 1] < k) { z[at] = z[at - 1]; ix[at] = ix[at - 1]; at--; }      /* the far ones first */
        z[at] = k; ix[at] = (uint8_t)i;
    }
    for (int q = 0; q < n; q++) {
        const int i = ix[q];
        const float *a = TQ(i / TM_, i % TM_), *b = TQ(i / TM_ + 1, i % TM_), *c = TQ(i / TM_ + 1, i % TM_ + 1), *d = TQ(i / TM_, i % TM_ + 1);
        const float x[4] = {a[0], b[0], c[0], d[0]}, y[4] = {a[1], b[1], c[1], d[1]};
        const float t = (turn(a, b, c) + turn(a, c, d)) / (r * r * 0.32f);
        const int32_t s = (int32_t)(60.0f + 130.0f * t + 1.6f * ((float)cy - y[0])) + (i & 1) * 14;
        facet(4, x, y, (uint32_t)(s < 24 ? 24 : s > 250 ? 250 : s));
    }
#undef TQ
}

/* ---- the drums: a shape each, round for the 808, sharp for the 909; a hit makes it open up ---- */
static void drum_shape(int t, int32_t cx, int32_t cy, int sharp, int off, uint32_t fl, int me)
{
    static const uint8_t S[NDR][4] = {{3, 6, 100, 12}, {8, 16, 90, 10}, {5, 34, 100, 10}, {2, 8, 34, 11}, {2, 8, 52, 12}, {3, 14, 84, 10}, {4, 34, 100, 9}, {12, 8, 30, 14}};      /* waves, how deep, how flat, how large */
    const float f = (float)fl / 32.0f, k = (float)S[t][1] * 0.01f + (sharp ? 0.09f : 0.0f) + f * 0.08f, r = (float)S[t][3] * (sharp ? 0.88f : 1.0f), q = (float)S[t][2] * 0.01f, ph = lk.rot * (t & 1 ? 1.0f : -1.0f) * (float)(1 + (t & 3));
    const int n = S[t][0] * (sharp ? 2 : 1);
    const uint16_t a = off ? LINE : mixc(me ? HI : RAW(24, 72, 176), ICE, fl), b = off ? DIM0 : mixc(me ? mixc(HI, ICE, 14) : HI, C_WHITE, fl);
    blob(cx, cy, r + 2.0f * f, n, k, ph, q, a);
    blob(cx, cy, r * 0.62f + 1.5f * f, n, k * 0.8f, ph + 0.12f, q, b);
    if (!off) { if (fl > 6u) blob(cx, cy, r * 0.32f, n, k * 0.5f, ph + 0.2f, q, C_WHITE); else star(cx, cy, me ? ICE : HI, me ? 20u : 12u); }
}
static void emblem(int e, int32_t cx, int32_t cy, float r, uint32_t lit, uint16_t c)      /* the engines': a wave with teeth, a moon, a ring, a drum */
{
    static const uint8_t S[NENG][3] = {{11, 22, 100}, {1, 6, 100}, {2, 5, 46}, {4, 18, 100}};
    const float ph = lk.rot * 2.0f;
    blob(cx, cy, r, S[e][0], (float)S[e][1] * 0.01f, ph, (float)S[e][2] * 0.01f, c);
    if (e == E_PAD) blob(cx + (int32_t)(r * 0.3f), cy - (int32_t)(r * 0.2f), r * 0.55f, 1, 0.0f, 0.0f, 1.0f, c);
    else blob(cx, cy, r * 0.5f, S[e][0], (float)S[e][1] * 0.01f, ph + 0.1f, (float)S[e][2] * 0.01f, mixc(c, C_WHITE, lit));
}

/* ---- LIVE: the city's lights are the levels, the track runs with the song, the kick shakes the car ---- */
static void night(int32_t y, int32_t h)      /* a sky with a few stars */
{
    gr(0, y, 240, h, C_BLACK, RAW(0, 24, 84));
    for (uint32_t i = 0; i < 16u; i++) { const uint32_t q = (i + 3u) * 2654435761u; lay((int32_t)(q >> 24) * 240 / 256, y + (int32_t)((q >> 12 & 255u) * (uint32_t)h / 300u), i & 3u ? RAW(60, 110, 190) : ICE, 14u + (q & 15u)); }
}
static void draw_track(void)
{
    enum { SKY_ = 36, FLR_ = 44 };
    const uint32_t kick = (uint32_t)lk.flash[0] >> 3;
    if (dry) { note((uint32_t)(int32_t)(lk.road * 32.0f), kick); note((uint32_t)bd_on << 8 | (uint32_t)lv_cut, (uint32_t)(int32_t)(lk.curve * 128.0f)); for (int i = 0; i < NLM; i++) note((uint32_t)(int32_t)(lk.lv[i] * 26.0f), 9u); return; }
    night(0, SKY_);
    for (int i = 0; i < 30; i++) {           /* six towers an engine */
        const uint32_t q = (uint32_t)(i + 1) * 2654435761u;
        const float v = lk.lv[i / 6];
        const int32_t h = 3 + (int32_t)(q >> 29) + (int32_t)(v * (14.0f + (float)(q >> 26 & 7u) * 1.7f)), x = i * 8 + (int32_t)(lk.curve * -14.0f) + 1;
        const int off = i / 6 < NLM && (lv_mute >> (i / 6) & 1u);
        gr(x, SKY_ - h, 6, h, off ? RAW(8, 24, 56) : heat((uint32_t)(v * 26.0f) + 4u), RAW(0, 20, 72));
        if (!off) for (int32_t k = 3; k < h - 1; k += 4) { lay(x + 1 + (k >> 2 & 1), SKY_ - k, ICE, 20); lay(x + 4, SKY_ - k - 1, ICE, 10); }
    }
    box(0, SKY_, 240, 1, HI);
    road(SKY_ + 1, FLR_, lk.curve, 26.0f, lk.road, 0.0f, 0.0f);
    for (int32_t r = 0; r < FLR_; r++) {        /* the asphalt, its kerbs and its line */
        const float s = road_s(r, FLR_), c = road_c(s, lk.curve), v = 2.2f / s + lk.road;
        const int32_t w = (int32_t)(78.0f * s), x = (int32_t)c, y = SKY_ + 1 + r, k = 1 + (int32_t)(7.0f * s), odd = (int32_t)(v * 2.0f) & 1;
        const uint32_t t = (uint32_t)(s * 28.0f);
        uint16_t o[4];
        dth(o, RAW(0, 6, 24), RAW(6, 18, 46), (uint32_t)(s * 256.0f), y);
        row4(x - w, y, 2 * w, o);
        const uint16_t kc = mixc(RAW(0, 20, 70), odd ? ICE : HI, t);
        cv_rect(x - w - k, y, k, 1, kc); cv_rect(x + w, y, k, 1, kc);
        if (!((int32_t)v & 1)) cv_rect(x - k / 4, y, 1 + k / 3, 1, mixc(RAW(0, 20, 70), ICE, t));
    }
    if (bd_on)                               /* a build-up: the speed shows */
        for (uint32_t i = 0; i < 4u + (uint32_t)(bd_p * 16.0f); i++) {
            const uint32_t q = (i + 1u + (plat_ms() / 50u) * 31u) * 2654435761u;
            const float a = (float)(q >> 22) / 1024.0f, dx = fm_sin_turns(FRAC(a + 0.25f)), dy = fm_sin_turns(a), r0 = 40.0f + (float)(q & 63u);
            line(120 + (int32_t)(dx * r0 * 1.6f), SKY_ + (int32_t)(dy * r0 * 0.6f), 120 + (int32_t)(dx * (r0 + 26.0f) * 1.6f), SKY_ + (int32_t)(dy * (r0 + 26.0f) * 0.6f), i & 1u ? HI : ICE);
        }
    car(120.0f + lk.curve * 16.0f, 72.0f - (float)kick * 0.09f, 132.0f, lk.curve * 0.035f, lv_cut ? 32u : kick);
}
