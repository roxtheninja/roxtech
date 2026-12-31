/* SPDX-License-Identifier: MPL-2.0 */
/* What lives behind ROXTECH's pages: a laboratory. A flask over a burner, test tubes that are the levels, a gel with a lane a slice, molecules, and an icon
 * for each engine and each drum. Nothing here keeps time by itself: look_tick moves it, once a frame. */

/* ---- glass: a round thing seen from the side. Its shade across is the same at any width: 32 places from edge to edge ---- */
static const uint8_t GL_LIT[32] = {30, 20, 9, 7, 13, 24, 26, 14, 9, 8, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 12, 11, 10, 9, 8, 7, 7, 9, 17, 26};      /* 0..32 */
static void glass_lut(uint16_t *l, uint16_t deep, uint16_t mid, uint16_t hi)      /* 32 colours, as the screen wants them: deep to mid to hi */
{
    for (int i = 0; i < 32; i++) { const uint32_t t = GL_LIT[i]; l[i] = swap16(t < 16u ? mixc(deep, mid, t * 2u) : mixc(mid, hi, (t - 16u) * 2u)); }
}
static void glass_row(int32_t y, int32_t cx, int32_t hw, const uint16_t *l)      /* a row of it, cx - hw .. cx + hw - 1 */
{
    if ((uint32_t)y >= cv_h || hw < 1) return;
    uint32_t u = 0;
    const uint32_t du = (31u << 16) / (uint32_t)(2 * hw - 1);
    uint16_t *p = &cv_px[(uint32_t)y * 240u];
    for (int32_t x = cx - hw; x < cx + hw; x++, u += du) if ((uint32_t)x < 240u) p[x] = l[u >> 16];
}
static int32_t round_foot(int32_t hw, int32_t left)      /* half the width of a round bottom, so many rows above its end */
{
    if (left >= hw) return hw;
    const float d = (float)hw - (float)left - 0.5f;
    return (int32_t)(fm_sqrtf((float)(hw * hw) - d * d) + 0.7f);
}
static void bubble(int32_t x, int32_t y, uint16_t c, uint32_t t) { lay(x, y - 1, c, t); lay(x - 1, y, c, t); lay(x + 1, y, c, t); lay(x, y + 1, c, t / 2u); }
/* a test tube: its foot at y1, h high, full to v (0..1); at: what its bubbles rise by; heat_ 0..32 how bright it is */
static void tube(int32_t cx, int32_t y1, int32_t hw, int32_t h, float v, float at, uint32_t heat_, int off, uint32_t seed)
{
    uint16_t lq[2][32], em[32];
    const uint16_t c = off ? RAW(24, 92, 17) : heat(heat_);
    glass_lut(lq[0], mixc(NIGHT, c, 16), c, C_WHITE);
    glass_lut(lq[1], mixc(NIGHT, c, 9), mixc(NIGHT, c, 23), ICE);
    glass_lut(em, RAW(3, 20, 3), RAW(21, 81, 15), off ? RAW(65, 133, 47) : RAW(170, 235, 140));
    const int32_t y0 = y1 - h, full = (int32_t)(v * (float)(h - 6) + 0.5f), top = y1 - full;
    for (int32_t y = y0; y < y1; y++) glass_row(y, cx, round_foot(hw, y1 - 1 - y), y < top ? em : lq[(y - top) * 3 > full * 2]);
    if (full > 1) { box(cx - hw + 1, top, 2 * hw - 2, 1, off ? SOFT : ICE); box(cx - hw + 2, top + 1, 2 * hw - 4, 1, mixc(c, ICE, 12)); }      /* the liquid's own edge */
    box(cx - hw - 1, y0, 2 * hw + 2, 1, off ? TFAINT : ICE); box(cx - hw - 1, y0 + 1, 2 * hw + 2, 1, TFAINT);      /* the lip */
    if (!off && full > 8)
        for (uint32_t i = 0; i < 2u; i++) {
            const uint32_t q = (seed * 2u + i + 3u) * 2654435761u;
            const float a = FRAC((float)(q >> 24) / 256.0f + at * (float)(1u + (q & 1u)));
            bubble(cx - hw / 2 + (int32_t)((q >> 8) % (uint32_t)hw), y1 - 4 - (int32_t)(a * (float)(full - 6)), C_WHITE, 22);
        }
}
/* the flask: a neck, a cone, a flat foot. Half its width at a row, y 0..FK_H - 1 */
enum { FK_H = 62 };
static int32_t flask_w(int32_t y) { return y < 2 ? 11 : y < 17 ? 8 : y < 54 ? 8 + (y - 17) * 27 / 37 : y < 60 ? 35 + (y - 54) / 3 : 36 - (y - 59) * 2; }
static void trefoil(int32_t cx, int32_t cy, float r, float roll, uint16_t plate, uint16_t c)      /* the sign, on its own round label */
{
    const int32_t n = (int32_t)r + 2;
    const float s = fm_sin_turns(FRAC(roll + 4.0f)), k = fm_sin_turns(FRAC(roll + 4.25f)), r2 = r * r;
    const uint16_t a = swap16(plate), b = swap16(c), e = swap16(mixc(plate, c, 20));
    for (int32_t y = -n; y <= n; y++)
        for (int32_t x = -n; x <= n; x++) {
            const float d = (float)(x * x + y * y);
            if (d > r2 * 1.5f || (uint32_t)(cy + y) >= cv_h || (uint32_t)(cx + x) >= 240u) continue;
            uint16_t q = a;
            if (d > r2 * 1.25f) q = e;
            else if (d < r2 * 0.036f) q = b;
            else if (d > r2 * 0.11f && d < r2 * 0.92f) {        /* three blades, sixty degrees each: the sine of three times its angle */
                const float u = (float)x * k + (float)y * s, v = (float)y * k - (float)x * s;
                if (v * (3.0f * u * u - v * v) > 0.0f) q = b;
            }
            cv_px[(uint32_t)(cy + y) * 240u + (uint32_t)(cx + x)] = q;
        }
}

/* ---- molecules: balls with the light on their upper left, and the bonds between them ---- */
static void ball(int32_t cx, int32_t cy, int32_t r, uint32_t s)      /* s 0..255: how bright; its shade in dots, as the facets' */
{
    if (dry) { note4(cx, cy, r, (int32_t)s, 3u); return; }
    const int32_t r2 = r * r + r / 2, hl = r / 3;
    for (int32_t y = -r; y <= r; y++) {
        if ((uint32_t)(cy + y) >= cv_h) continue;
        for (int32_t x = -r; x <= r; x++) {
            if (x * x + y * y > r2 || (uint32_t)(cx + x) >= 240u) continue;
            const int32_t d = (x + hl) * (x + hl) + (y + hl) * (y + hl), k = (int32_t)s + 60 - d * 150 / (r2 + 1);
            const uint32_t l = ((uint32_t)(k < 0 ? 0 : k > 255 ? 255 : k) * 8u + BAY[y & 3][x & 3] * 16u) >> 8;
            cv_px[(uint32_t)(cy + y) * 240u + (uint32_t)(cx + x)] = swap16(SHD[l > 8u ? 8u : l]);
        }
    }
}
/* n atoms (x, y, z, size) and m bonds, turned by yaw and tipped by pitch, r large; the far ones first */
static void molecule(int32_t cx, int32_t cy, float r, const int8_t (*A)[4], int n, const uint8_t (*B)[2], int m, float yaw, float pitch)
{
    if (dry) return;
    float p[14][3];
    uint8_t ix[14];
    eye_at(yaw, pitch, r * 5.0f, 5.0f, (float)cx, (float)cy);
    for (int i = 0; i < n; i++) {
        see((float)A[i][0] / 64.0f, (float)A[i][1] / 64.0f, (float)A[i][2] / 64.0f, p[i]);
        int at = i;
        while (at > 0 && p[ix[at - 1]][2] < p[i][2]) { ix[at] = ix[at - 1]; at--; }
        ix[at] = (uint8_t)i;
    }
    for (int i = 0; i < m; i++) {
        const float *a = p[B[i][0]], *b = p[B[i][1]];
        const int32_t x0 = (int32_t)a[0], y0 = (int32_t)a[1], x1 = (int32_t)b[0], y1 = (int32_t)b[1], wide = (x1 > x0 ? x1 - x0 : x0 - x1) > (y1 > y0 ? y1 - y0 : y0 - y1);
        for (int k = -1; k < 2; k++) line(x0 + (wide ? 0 : k), y0 + (wide ? k : 0), x1 + (wide ? 0 : k), y1 + (wide ? k : 0), k < 0 ? ICE : k ? DEEP : HI);
    }
    for (int i = 0; i < n; i++) { const int j = ix[i]; const float z = p[j][2]; ball((int32_t)p[j][0], (int32_t)p[j][1], (int32_t)((float)A[j][3] * r * 0.0078f + 0.5f), (uint32_t)fm_clampf(170.0f - (z - 5.0f) * 60.0f, 60.0f, 250.0f)); }
}

/* ---- the drums: a molecule each, seen flat: so many atoms round one. The 909's atoms are joined to each other too; a hit throws them out ---- */
static void drum_shape(int t, int32_t cx, int32_t cy, int sharp, int off, uint32_t fl, int me)
{
    static const uint8_t S[NDR][4] = {{3, 9, 5, 100}, {4, 10, 3, 100}, {5, 10, 3, 60}, {2, 9, 3, 100}, {2, 11, 3, 60}, {3, 10, 4, 60}, {6, 9, 2, 100}, {6, 11, 2, 45}};      /* atoms, how far, how large the middle one, how flat */
    const int n = S[t][0];
    const float r = (float)S[t][1] + (float)fl * 0.09f, q = (float)S[t][3] * 0.01f, ph = lk.rot * (t & 1 ? 2.0f : -2.0f) + (float)t * 0.11f + 8.0f;
    const uint16_t bond = off ? DIM0 : mixc(me ? HI : RAW(46, 162, 27), ICE, fl);
    int32_t x[6], y[6];
    for (int i = 0; i < n; i++) {
        const float a = FRAC(ph + (float)i / (float)n);
        x[i] = cx + (int32_t)(r * fm_sin_turns(FRAC(a + 0.25f)) + 100.5f) - 100; y[i] = cy + (int32_t)(r * q * fm_sin_turns(a) + 100.5f) - 100;
        line(cx, cy, x[i], y[i], bond);
    }
    if (sharp) for (int i = 0; i < n; i++) line(x[i], y[i], x[(i + 1) % n], y[(i + 1) % n], bond);
    const uint32_t s = off ? 20u : (me ? 170u : 110u) + fl * 3u;
    for (int i = 0; i < n; i++) ball(x[i], y[i], n > 4 ? 2 : 3, s);
    ball(cx, cy, S[t][2] + (int32_t)(fl >> 4), s + (off ? 0u : 30u));
}
/* the engines': a ring of six that turns, an atom, a flask, a test tube; what is in them rises with the level */
static void emblem(int e, int32_t cx, int32_t cy, float r, uint32_t lit, uint16_t c)
{
    const int32_t n = (int32_t)(r + 0.5f);
    const uint16_t in = mixc(c, C_WHITE, lit);
    if (dry) { note4(cx, cy, n, e, c); note((uint32_t)(lk.rot * 64.0f), lit); return; }
    if (e == E_BREAK) {
        float px = 0.0f, py = 0.0f;
        for (int i = 0; i <= 6; i++) {
            const float a = FRAC((float)i / 6.0f + lk.rot + 8.0f), x = (float)cx + 0.5f + r * fm_sin_turns(FRAC(a + 0.25f)), y = (float)cy + 0.5f + r * fm_sin_turns(a);
            if (i) line((int32_t)px, (int32_t)py, (int32_t)x, (int32_t)y, c);
            if (i) cv_rect((int32_t)x - 1, (int32_t)y - 1, 2 + (i & 1), 2 + (i & 1), in);
            px = x; py = y;
        }
        blob(cx, cy, r * 0.45f, 1, 0.0f, 0.0f, 1.0f, c);
    } else if (e == E_PAD) {
        for (int k = 0; k < 2; k++) {        /* two orbits, leaning, and what runs along them */
            int32_t x0 = 0, y0 = 0;
            for (int i = 0; i <= 17; i++) {
                const float a = i == 17 ? FRAC(lk.rot * 3.0f + (float)k * 0.4f) : (float)(i & 15) / 16.0f, u = (r + 1.0f) * fm_sin_turns(FRAC(a + 0.25f)), v = r * 0.38f * fm_sin_turns(a), s = k ? 0.7071f : -0.7071f;
                const int32_t x = (int32_t)((float)cx + 0.5f + 0.7071f * u - s * v), y = (int32_t)((float)cy + 0.5f + s * u + 0.7071f * v);
                if (i == 17) cv_rect(x - 1, y - 1, 2, 2, in); else if (i) line(x0, y0, x, y, c);
                x0 = x; y0 = y;
            }
        }
        cv_rect(cx - 1, cy - 1, 3, 3, in);
    } else if (e == NENG) {                  /* the layers: four waves, one over another */
        for (int k = 0; k < 4; k++)
            for (int32_t x = -n; x <= n; x++) { const int32_t y = cy - n + 1 + k * (2 * n) / 4 + (int32_t)(1.4f * fm_sin_turns(FRAC((float)x * 0.07f + lk.rot * (float)(2 + k) + (float)k * 0.3f + 8.0f)) + 10.5f) - 10; cv_rect(cx + x, y, 1, 2, k & 1 ? in : c); }
    } else {
        const int fk = e == E_BASS;
        const int32_t h = 2 * n, top = h - 2 - (int32_t)((uint32_t)(h - (fk ? n : 4)) * (8u + lit * 3u / 4u) / 32u);
        for (int32_t j = 0; j < h; j++) {
            const int32_t w = fk ? (j < n - 1 ? n / 4 + 1 : n / 4 + 1 + (j - n + 2) * (n - n / 4 - 1) / (n + 1)) : j > h - 3 ? n / 2 - (j - h + 3) : n / 2;
            if (j >= top) cv_rect(cx - w, cy - n + j, 2 * w + 1, 1, in);
            cv_pset(cx - w, cy - n + j, c); cv_pset(cx + w, cy - n + j, c);
        }
        cv_rect(cx - (fk ? n / 4 + 2 : n / 2 + 1), cy - n - 1, 2 * (fk ? n / 4 + 2 : n / 2 + 1) + 1, 1, c);
    }
}

/* ---- LIVE: two test tubes an engine are the levels; in the middle a flask over a burner, whose flame is the kick ---- */
static void wall(int32_t y, int32_t h)       /* the room: dark, squared like a lab's paper */
{
    gr(0, y, 240, h, C_BLACK, RAW(6, 42, 4));
    for (int32_t i = y + 7; i < y + h; i += 12) for (int32_t x = 0; x < 240; x += 4) lay(x, i, RAW(26, 100, 18), 14);
    for (int32_t x = 11; x < 240; x += 24) for (int32_t i = y; i < y + h; i += 4) lay(x, i, RAW(26, 100, 18), 14);
}
static void draw_track(void)
{
    enum { TOP = 3, BENCH = 74 };
    const uint32_t kick = (uint32_t)lk.flash[0] >> 3;
    if (dry) { note((uint32_t)(int32_t)(lk.road * 32.0f), kick); note((uint32_t)bd_on << 8 | (uint32_t)lv_cut, (uint32_t)(int32_t)(lk.curve * 128.0f)); for (int i = 0; i < NLM; i++) note((uint32_t)(int32_t)(lk.lv[i] * 52.0f), 9u); return; }
    static const uint8_t X[8] = {13, 34, 55, 76, 164, 185, 206, 227};
    const float at = lk.road * 0.25f;
    wall(0, BENCH);
    gr(0, BENCH, 240, 7, RAW(30, 140, 18), RAW(7, 48, 6));        /* the bench */
    box(0, BENCH, 240, 1, HI);
    for (int s = 0; s < 2; s++) {            /* the racks: a foot and two bars; the tubes go through them */
        const int32_t x = s ? 153 : 2;
        gr(x, 64, 85, 9, RAW(24, 110, 16), RAW(6, 42, 5)); box(x, 64, 85, 1, RAW(75, 190, 50));
        box(x, 26, 2, 47, RAW(24, 110, 16)); box(x + 83, 26, 2, 47, RAW(24, 110, 16));
    }
    for (int i = 0; i < 8; i++) {
        const int e = i >> 1, off = lv_mute >> e & 1u;
        const float v = off ? 0.12f : fm_clampf(0.12f + (i & 1 ? lk.pk[e] * 0.35f + lk.lv[e] * 0.45f : lk.lv[e] * 0.88f), 0.0f, 1.0f);
        tube(X[i], 67, 7, 60, v, at, 5u + (uint32_t)(lk.lv[e] * 22.0f), off, (uint32_t)i);
    }
    for (int s = 0; s < 2; s++) {            /* the bar in front of them */
        const int32_t x = s ? 153 : 2;
        gr(x, 30, 85, 5, RAW(38, 150, 24), RAW(10, 62, 8)); box(x, 30, 85, 1, RAW(106, 220, 75));
    }
    /* the burner, and the tripod over it */
    const int32_t cx = 120, foot = TOP + FK_H;
    line(cx - 28, foot + 1, cx - 33, BENCH + 3, TFAINT); line(cx + 28, foot + 1, cx + 33, BENCH + 3, TFAINT);
    box(cx - 31, foot, 63, 1, SOFT);
    if (!lv_cut) {
        const int32_t w = 5 + (int32_t)kick / 2;
        for (int32_t y = foot + 1; y < BENCH + 3; y++) {     /* the flame spreads under the glass */
            const int32_t q = w * (BENCH + 5 - y) / (BENCH + 4 - foot);
            box(cx - q, y, 2 * q + 1, 1, mixc(DEEP, HI, 10u + kick / 2u)); box(cx - q / 2, y, q + 1, 1, mixc(HI, C_WHITE, 6u + kick * 3u / 4u));
        }
    }
    box(cx - 6, BENCH + 2, 13, 5, C_BLACK); box(cx - 5, BENCH + 2, 11, 1, ICE);
    /* the flask: what is in it leans as it turns, boils on the build-ups, goes down on CUT */
    uint16_t lq[4][32], em[32];
    const float full = lv_cut ? 0.16f : 0.56f + 0.10f * lk.lv[LM_FX] + (bd_on ? 0.26f * bd_p : 0.0f);
    const uint16_t hot = mixc(RAW(52, 230, 24), RAW(150, 255, 90), kick);
    for (uint32_t i = 0; i < 4u; i++) glass_lut(lq[i], mixc(RAW(8, 74, 6), hot, i * 4u + kick / 4u), mixc(RAW(22, 140, 13), hot, 6u + i * 7u + kick / 5u), ICE);
    glass_lut(em, RAW(5, 32, 4), RAW(26, 96, 18), RAW(190, 245, 160));
    const int32_t sy = TOP + FK_H - 3 - (int32_t)(full * (float)(FK_H - 4));
    for (int32_t y = 0; y < FK_H; y++) {
        const int32_t yy = TOP + y;
        glass_row(yy, cx, flask_w(y), yy < sy ? em : lq[(yy - sy) * 4 / (TOP + FK_H - sy + 1)]);
    }
    {                                        /* its surface: a wave that leans */
        const int32_t w = flask_w(sy - TOP) - 1;
        const float lean = lk.curve * 0.10f, amp = 0.6f + (float)kick * 0.06f + (bd_on ? 1.5f * bd_p : 0.0f);
        for (int32_t x = -w; x < w; x++) {
            const int32_t y = sy + (int32_t)(lean * (float)x + amp * fm_sin_turns(FRAC((float)x * 0.045f + at * 2.0f + 4.0f)) + 20.5f) - 20;
            lay(cx + x, y, ICE, 32); lay(cx + x, y + 1, ICE, 18); lay(cx + x, y + 2, HI, 14);
            if (y > sy) lay(cx + x, sy, RAW(12, 60, 9), 26);
        }
    }
    const uint32_t nb = bd_on ? 10u + (uint32_t)(bd_p * 14.0f) : lv_cut ? 2u : 8u;
    for (uint32_t i = 0; i < nb; i++) {      /* bubbles, inside the cone */
        const uint32_t q = (i + 5u) * 2654435761u;
        const float a = FRAC((float)(q >> 24) / 256.0f + at * (float)(1u + (q & 3u)));
        const int32_t y = TOP + FK_H - 5 - (int32_t)(a * (float)(TOP + FK_H - 7 - sy)), w = flask_w(y - TOP) - 4;
        bubble(cx + (int32_t)((q >> 8 & 255u) * (uint32_t)(2 * w) / 255u) - w, y, C_WHITE, 14u + (q >> 20 & 15u));
    }
    for (int k = 0; k < 5; k++) { const int32_t y = 25 + k * 7, n = k & 1 ? 4 : 7; box(cx + flask_w(y) - 3 - n, TOP + y, n, 1, ICE); }      /* its marks */
    trefoil(cx - 4, TOP + 45, 9.0f, lk.rot + 0.25f, C_BLACK, lv_cut ? C_WHITE : mixc(HI, C_WHITE, kick));
    if (bd_on)                               /* and the steam that leaves it */
        for (uint32_t i = 0; i < 6u + (uint32_t)(bd_p * 14.0f); i++) {
            const uint32_t q = (i + 1u) * 2654435761u;
            const float a = FRAC((float)(q >> 22) / 1024.0f + at * 2.0f);
            const int32_t x = cx + (int32_t)(((float)(q >> 8 & 255u) - 127.0f) * 0.16f * (0.3f + a) * (1.0f + bd_p)), y = TOP + 14 - (int32_t)(a * 20.0f);
            bubble(x, y, i & 1u ? HI : ICE, (uint32_t)((1.0f - a) * 28.0f));
        }
}

/* ---- LOOPS: a gel, a lane a slice; its bands are the slice's own peaks, and run while it plays ---- */
static void gel(int32_t y0, int32_t h, const uint8_t *pk, float at, float lo, float hi, float now)      /* lanes in light lo..hi; now < 0: it does not play */
{
    if (dry) { note((uint32_t)(int32_t)(at * 32.0f), (uint32_t)(int32_t)(lo * 8.0f) << 8 | (uint32_t)(int32_t)(hi * 8.0f)); note((uint32_t)(int32_t)(now * 16.0f), 5u); return; }
    gr(0, y0, 240, h, RAW(12, 72, 9), RAW(5, 34, 4));
    if (hi > lo) { const int32_t a = 8 + (int32_t)(lo * 14.0f), b = 8 + (int32_t)(hi * 14.0f); gr(a, y0, b - a, h, RAW(43, 170, 24), RAW(16, 92, 11)); }
    const int32_t run = (int32_t)(at * 10.0f);
    for (int i = 0; i < 16; i++) {
        const int32_t x = 8 + i * 14;
        const int lit = (float)i + 0.5f > lo && (float)i + 0.5f < hi;
        box(x, y0, 1, h, RAW(4, 30, 3));
        box(x + 3, y0 + 2, 8, 2, C_BLACK);   /* the well it was put in */
        for (int j = 0; j < 5; j++) {
            const uint32_t p = pk[i * 14 + j * 3];
            const int32_t span = h - 8, y = (int32_t)((uint32_t)(p * 3 / 8 + j * 9 + i * 5 + run + 6400) % (uint32_t)span), d = y < span - y ? y : span - y;
            const uint32_t t = (uint32_t)(d > 7 ? 32 : 4 + d * 4) * (10u + p / 12u) / 32u;
            const uint16_t c = lit ? C_WHITE : heat(10u + p / 16u);
            wash(x + 3, y0 + 5 + y, 9, 1, c, t + (lit ? 6u : 0u)); wash(x + 2, y0 + 6 + y, 11, 1 + (j & 1), c, t + 6u); 
        }
    }
    box(232, y0, 1, h, RAW(4, 30, 3));
    if (now >= 0.0f) { const int32_t x = 8 + (int32_t)(now * 14.0f); box(x, y0, 1, h, C_WHITE); wash(x + 1, y0, 1, h, ICE, 14); }
}
