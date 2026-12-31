/* SPDX-License-Identifier: MPL-2.0 */
/* ROXDRUM's drawing: flat panels, shades made of dots, solids with facets, shapes that move, stars; all of it blue on black. The sound comes first: a strip of
 * the screen is drawn only when something on it has changed. Each strip's picture runs twice: dry, where the calls only add up to a
 * number, and, if that number is another, for real. So a picture must not move anything of its own when dry. */
#define RAW(r, g, b) ((uint16_t)((((uint32_t)(r) >> 3) << 11) | (((uint32_t)(g) >> 2) << 5) | ((uint32_t)(b) >> 3)))
#undef RGB
#define LUM_(r, g, b) (((r) * 77 + (g) * 150 + (b) * 29) >> 8)
#define BLUE_(l) RAW((l) < 170 ? 0 : ((l) - 170) * 200 / 85, (l) < 150 ? (l) * 110 / 150 : 110 + ((l) - 150) * 120 / 105, (l) >= 150 ? 255 : (l) * 255 / 150)
#define RGB(r, g, b) BLUE_(LUM_(r, g, b))        /* whatever colour is asked for becomes the blue as bright as it is */
#define ICE RAW(224, 242, 255)
#include "racefont.h"

static uint16_t INK, SOFT, HI, LINE, TFAINT;     /* theme() sets them; HI is the page's own blue */
static uint16_t DIM0, DIM1;                      /* a panel that is there but not lit */
#define DEEP RAW(0, 18, 92)                      /* where a blue goes when it gets darker: not to black, that would make it green */
#define NIGHT RAW(0, 6, 34)
#define PAN0 RAW(10, 32, 74)
#define PAN1 RAW(2, 9, 24)

static uint8_t dry;
static uint32_t sg;
static void note(uint32_t a, uint32_t b) { sg = (sg ^ a) * 16777619u; sg = (sg ^ b ^ sg >> 13) * 16777619u; }
static void note4(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c) { note((uint32_t)(x & 0xFFFF) | (uint32_t)(y & 0xFFFF) << 16, (uint32_t)(w & 0xFFFF) | (uint32_t)(h & 0xFFFF) << 16); note(c, 7u); }

static uint16_t mixc(uint16_t a, uint16_t b, uint32_t t)      /* t of b over a, 0..32 */
{
    const uint32_t x = (a | (uint32_t)a << 16) & 0x07E0F81Fu, y = (b | (uint32_t)b << 16) & 0x07E0F81Fu, m = (x + ((y - x) * t >> 5)) & 0x07E0F81Fu;
    return (uint16_t)(m | m >> 16);
}
static void lay(int32_t x, int32_t y, uint16_t c, uint32_t t)
{
    if (!t || (uint32_t)x >= cv_w || (uint32_t)y >= cv_h) return;
    uint16_t *p = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    *p = swap16(t >= 32u ? c : mixc(swap16(*p), c, t));
}
static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { if (dry) note4(x, y, w, h, c); else cv_rect(x, y, w, h, c); }
static void wash(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c, uint32_t t)      /* a colour laid thinly */
{
    if (dry) { note4(x, y, w, h, c | t << 16); return; }
    if (x < 0) { w += x; x = 0; }
    if (x + w > (int32_t)cv_w) w = (int32_t)cv_w - x;
    const uint32_t cc = (c | (uint32_t)c << 16) & 0x07E0F81Fu;
    if (t > 32u) t = 32u;
    for (int32_t r = y < 0 ? 0 : y; r < y + h && r < (int32_t)cv_h; r++) {
        uint16_t *p = &cv_px[(uint32_t)r * cv_w + (uint32_t)x];
        uint16_t was = 0, is = 0;            /* most dots are like the one before */
        for (int32_t i = 0; i < w; i++, p++) {
            if (i && *p == was) { *p = is; continue; }
            was = *p;
            const uint32_t a = swap16(was), b = (a | a << 16) & 0x07E0F81Fu, m = (b + ((cc - b) * t >> 5)) & 0x07E0F81Fu;
            *p = is = swap16(m | m >> 16);
        }
    }
}
/* four dots of a shade, t 0..256 between two colours, in a 4 x 4 pattern of few steps: the grain of an old console, and no wide bands */
static const uint8_t BAY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static void dth(uint16_t *o, uint16_t c0, uint16_t c1, uint32_t t, int32_t y)
{
    const uint8_t *b = BAY[y & 3];
    for (int i = 0; i < 4; i++) o[i] = swap16(mixc(c0, c1, ((t * 8u + b[i] * 16u + 8u) >> 8) * 4u));
}
static void row4(int32_t x, int32_t y, int32_t w, const uint16_t *o)      /* a row of them */
{
    if ((uint32_t)y >= cv_h) return;
    if (x < 0) { w += x; x = 0; }
    if (x + w > (int32_t)cv_w) w = (int32_t)cv_w - x;
    uint16_t *p = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    for (; w > 0 && (x & 3); w--) *p++ = o[x++ & 3];
    for (; w >= 4; w -= 4, p += 4) { p[0] = o[0]; p[1] = o[1]; p[2] = o[2]; p[3] = o[3]; }
    for (int32_t i = 0; i < w; i++) p[i] = o[i];
}
static void gr(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c0, uint16_t c1)      /* a box, shaded down */
{
    if (dry) { note4(x, y, w, h, c0 | (uint32_t)c1 << 16); return; }
    uint16_t o[4];
    for (int32_t r = y < 0 ? -y : 0; r < h && y + r < (int32_t)cv_h; r++) { dth(o, c0, c1, h > 1 ? (uint32_t)(r * 256 / (h - 1)) : 0u, y + r); row4(x, y + r, w, o); }
}
static void gh(int32_t x, int32_t y, int32_t w, int32_t h, int32_t full, uint16_t c0, uint16_t c1)      /* the same, sideways, over a full width */
{
    if (dry) { note4(x, y, w, h | full << 8, c0 | (uint32_t)c1 << 16); return; }
    for (int32_t i = 0; i < w; i++) {
        if ((uint32_t)(x + i) >= cv_w) continue;
        const uint32_t t = (uint32_t)(i * 2048 / (full > 0 ? full : 1));
        for (int32_t r = y < 0 ? 0 : y; r < y + h && r < (int32_t)cv_h; r++) cv_px[(uint32_t)r * cv_w + (uint32_t)(x + i)] = swap16(mixc(c0, c1, (t + BAY[r & 3][(x + i) & 3] * 16u + 8u) >> 8 << 2));
    }
}
static void slant(int32_t x, int32_t y, int32_t w, int32_t h, int32_t lean, uint16_t c)      /* a plate that leans forward */
{
    if (dry) { note4(x, y, w, h | lean << 8, c); return; }
    for (int32_t r = 0; r < h; r++) cv_rect(x + lean * (h - 1 - r) / (h > 1 ? h - 1 : 1), y + r, w, 1, c);
}
static void chip(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)      /* a flat panel, its corners cut */
{
    box(x + 1, y, w - 2, 1, c); box(x, y + 1, w, h - 2, c); box(x + 1, y + h - 1, w - 2, 1, c);
}
static void frame(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)     /* only its edge, two corners cut deeper */
{
    if (dry) { note4(x, y, w, h, c | 5u << 28); return; }
    cv_rect(x + 4, y, w - 5, 1, c); cv_rect(x + 1, y + h - 1, w - 5, 1, c); cv_rect(x, y + 4, 1, h - 5, c); cv_rect(x + w - 1, y + 1, 1, h - 5, c);
    for (int32_t i = 1; i < 4; i++) { cv_pset(x + i, y + 4 - i, c); cv_pset(x + w - 1 - i, y + h - 5 + i, c); }
}
static void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    if (dry) { note4(x0, y0, x1, y1, c); return; }
    const int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    const uint16_t s = swap16(c);
    for (int32_t e = dx + dy, n = 0; n < 700; n++) {
        if ((uint32_t)x0 < cv_w && (uint32_t)y0 < cv_h) cv_px[(uint32_t)y0 * cv_w + (uint32_t)x0] = s;
        if (x0 == x1 && y0 == y1) break;
        const int32_t e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static void star(int32_t x, int32_t y, uint16_t c, uint32_t t)      /* a small star; t 0..32 how bright, over 24 with longer rays */
{
    if (dry) { note4(x, y, (int32_t)t, 0, c); return; }
    lay(x, y, mixc(c, C_WHITE, t / 2u), t);
    const uint32_t u = t * 3u / 4u;
    lay(x - 1, y, c, u); lay(x + 1, y, c, u); lay(x, y - 1, c, u); lay(x, y + 1, c, u);
    if (t > 12u) { const uint32_t v = (t - 12u) * 3u / 2u; lay(x - 2, y, c, v); lay(x + 2, y, c, v); lay(x, y - 2, c, v); lay(x, y + 2, c, v); }
    if (t > 24u) { lay(x - 3, y, c, 14); lay(x + 3, y, c, 14); lay(x, y - 3, c, 14); lay(x, y + 3, c, 14); }
}
static uint16_t heat(uint32_t t)             /* 0..32: cold and deep, then electric, then ice: a value's colour says how much */
{
    static const uint16_t H[5] = {RAW(38, 60, 176), RAW(0, 104, 255), RAW(36, 160, 255), RAW(130, 214, 255), RAW(236, 248, 255)};
    if (t >= 32u) return H[4];
    return mixc(H[t >> 3], H[(t >> 3) + 1u], (t & 7u) * 4u);
}
/* a closed shape alive: a ring with n waves round it, k (0..1) deep, turned by ph, flattened by sq */
static void blob(int32_t cx, int32_t cy, float r, int n, float k, float ph, float sq, uint16_t c)
{
    if (dry) { note4(cx, cy, (int32_t)(r * 8.0f), n, c); note((uint32_t)(int32_t)(ph * 64.0f), (uint32_t)(int32_t)(k * 64.0f)); return; }
    int32_t x0 = 0, y0 = 0;
    const int m = n > 6 ? 40 : 24;
    for (int i = 0; i <= m; i++) {
        const float a = (float)(i == m ? 0 : i) / (float)m, q = r * (1.0f + k * fm_sin_turns(FRAC(a * (float)n + ph + 8.0f)));
        const int32_t x = (int32_t)((float)cx + 0.5f + q * fm_sin_turns(FRAC(a + 0.25f))), y = (int32_t)((float)cy + 0.5f + q * sq * fm_sin_turns(a));
        if (i) line(x0, y0, x, y, c);
        x0 = x; y0 = y;
    }
}
static void topo(int32_t o, uint32_t seed)   /* the lines of a map, dotted, far behind */
{
    if (dry) { note(seed, 77u); return; }
    for (int l = 0; l < 9; l++) {
        const float p = (float)(seed & 15u) * 0.07f + (float)l * 0.045f;
        for (int32_t x = l & 1; x < 240; x += 3) {
            const float a = (float)x * 0.0036f;
            const int32_t y = o + 8 + l * 27 + (int32_t)(15.0f * fm_sin_turns(FRAC(a + p)) + 8.0f * fm_sin_turns(FRAC(a * 2.7f + p * 2.0f)));
            if ((uint32_t)y < cv_h) cv_pset(x, y, l % 3 ? RAW(4, 22, 58) : RAW(8, 38, 92));
        }
    }
}
/* ---- solids: flat facets, their shade in dots ---- */
static uint16_t SHD[9];                      /* theme(): the dark to the light */
static float scr[340];                       /* room to work in (not on the stack) */
static void facet(int n, const float *x, const float *y, uint32_t s)      /* a convex face; s 0..255 */
{
    float lo = y[0], hi = y[0];
    for (int i = 1; i < n; i++) { if (y[i] < lo) lo = y[i]; if (y[i] > hi) hi = y[i]; }
    int32_t y0 = (int32_t)(lo + 0.5f), y1 = (int32_t)(hi + 0.5f);
    if (y0 < 0) y0 = 0;
    if (y1 > (int32_t)cv_h) y1 = (int32_t)cv_h;
    for (int32_t r = y0; r < y1; r++) {
        const float yc = (float)r + 0.5f;
        float a = 9999.0f, b = -9999.0f;
        for (int i = 0, j = n - 1; i < n; j = i++)
            if ((y[i] <= yc) != (y[j] <= yc)) { const float q = x[i] + (yc - y[i]) * (x[j] - x[i]) / (y[j] - y[i]); if (q < a) a = q; if (q > b) b = q; }
        uint16_t o[4];
        for (int i = 0; i < 4; i++) { uint32_t l = (s * 8u + BAY[r & 3][i] * 16u) >> 8; o[i] = swap16(SHD[l > 8u ? 8u : l]); }
        if (b > a) { const int32_t xa = (int32_t)(a + 0.5f); row4(xa, r, (int32_t)(b + 0.5f) - xa, o); }
    }
}
static struct { float cy, sy, cp, sp, f, d, x, y; } eye;      /* turned by, tipped by, how large, how far, where on the canvas */
static void eye_at(float yaw, float pitch, float f, float d, float x, float y)
{
    eye.cy = fm_sin_turns(FRAC(yaw + 4.25f)); eye.sy = fm_sin_turns(FRAC(yaw + 4.0f)); eye.cp = fm_sin_turns(FRAC(pitch + 4.25f)); eye.sp = fm_sin_turns(FRAC(pitch + 4.0f));
    eye.f = f; eye.d = d; eye.x = x; eye.y = y;
}
static void see(float x, float y, float z, float *o)      /* on the canvas, and how far */
{
    const float u = x * eye.cy + z * eye.sy, w = z * eye.cy - x * eye.sy, v = y * eye.cp + w * eye.sp, k = w * eye.cp - y * eye.sp + eye.d, q = eye.f / k;
    o[0] = eye.x + u * q; o[1] = eye.y - v * q; o[2] = k;
}
static float turn(const float *a, const float *b, const float *c) { return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); }      /* > 0: clockwise as seen */

/* a dial with marks round it, open at the foot: SYSTEM's */
static void dial_ring(int32_t x, int32_t y, int32_t d, int32_t v)      /* v 0..1000 */
{
    const float m = (float)d * 0.5f;
    for (int i = 0; i <= 40; i++) {
        const float a = FRAC(0.125f + 0.75f * (float)i / 40.0f + 4.25f), dx = fm_sin_turns(FRAC(a + 0.25f)), dy = fm_sin_turns(a), r0 = m * (i % 5 ? 0.84f : 0.72f);
        line(x + (int32_t)(m + dx * r0), y + (int32_t)(m + dy * r0), x + (int32_t)(m + dx * m), y + (int32_t)(m + dy * m), i * 25 <= v ? heat((uint32_t)(i * 32 / 40)) : i % 5 ? DIM0 : TFAINT);
    }
}

/* ---- the lettering: FONT_S, the titles, Anton; FONT_XS, the rest, Barlow Semi Condensed. Four shades over whatever is under them ---- */
static uint8_t gl_ix[2][96];
static void gl_index(void)
{
    for (int b = 0; b < 2; b++) {
        const char *set = b ? RF_CH : XF_CH;
        for (int i = 0; set[i]; i++) gl_ix[b][(set[i] - 32) & 127] = (uint8_t)i;
        for (int c = 'a'; c <= 'z'; c++) if (!gl_ix[b][c - 32]) gl_ix[b][c - 32] = gl_ix[b][c - 64];
    }
}
static const glyph2_t *glyf(int big, char c) { const uint32_t k = (uint32_t)(uint8_t)c - 32u, i = k < 96u ? gl_ix[big][k] : 0u; return big ? &RF_G[i] : &XF_G[i]; }
static int32_t ps_w(const felucca_font_t *f, const char *s)
{
    int32_t w = 0;
    for (; *s; s++) w += glyf(f == &FONT_S, *s)->adv;
    return w ? w - 1 : 0;
}
static void gl_bits(int32_t x, int32_t y, const uint8_t *d, int32_t w, int32_t h, uint16_t c)
{
    const uint16_t sc = swap16(c);
    for (int32_t r = y < 0 ? -y : 0; r < h && y + r < (int32_t)cv_h; r++) {
        uint16_t *p = &cv_px[(uint32_t)(y + r) * cv_w];
        for (int32_t i = 0, n = r * w; i < w; i++, n++) {
            const uint32_t a = d[n >> 2] >> (2 * (n & 3)) & 3u;
            if (!a || (uint32_t)(x + i) >= cv_w) continue;
            p[x + i] = a == 3u ? sc : swap16(mixc(swap16(p[x + i]), c, a * 11u));
        }
    }
}
static int32_t ps_n(int32_t x, int32_t y, const felucca_font_t *f, const char *s, int n, uint16_t c)      /* n letters of it; where the next goes */
{
    const int big = f == &FONT_S;
    for (; n-- > 0 && *s; s++) {
        const glyph2_t *g = glyf(big, *s);
        if (dry) note4(x, y, *s, big, c);
        else if (g->w) gl_bits(x + g->l, y + (big ? 2 : 1), (big ? RF_D : XF_D) + g->at, g->w, big ? RF_H : XF_H, c);
        x += g->adv;
    }
    return x;
}
static void ps_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { (void)ps_n(x, y, f, s, 99, c); }
static void ps_right(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { ps_text(x - ps_w(f, s), y, f, s, c); }
static void center(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, const char *s, uint16_t c) { ps_text(x + (w - ps_w(f, s)) / 2, y, f, s, c); }
static void hint(int32_t x, int32_t y, const char *s)      /* "REC: NEW LOOP   11: CLEAR": the control bright, what it does soft */
{
    while (*s) {
        int n = 0, k = 0;
        while (s[n] && !(s[n] == ' ' && s[n + 1] == ' ')) { if (s[n] == ':' && !k) k = n; n++; }
        if (k) x = ps_n(x, y, &FONT_XS, s, k, INK);
        x = ps_n(x, y, &FONT_XS, s + k, n - k, SOFT);
        s += n;
        while (*s == ' ') { x += 3; s++; }
    }
}
/* letters at twice their size, smoothed between the dots */
static int32_t big_text(int32_t x, int32_t y, const char *s, int xs, uint16_t c)
{
    for (; *s; s++) {
        const glyph2_t *g = glyf(!xs, *s);
        const uint8_t *d = (xs ? XF_D : RF_D) + g->at;
        const int w = g->w, h = xs ? XF_H : RF_H;
        if (dry) note4(x, y, *s, xs, c);
        else for (int j = -1; j < h; j++)
            for (int i = -1; i < w; i++) {   /* four dots at a time, from the four letters' dots round them */
#define DOT(i, j) ((i) < 0 || (j) < 0 || (i) >= w || (j) >= h ? 0u : (uint32_t)d[((j) * w + (i)) >> 2] >> (2 * (((j) * w + (i)) & 3)) & 3u)
                const uint32_t p = DOT(i, j), q = DOT(i + 1, j), r = DOT(i, j + 1), t = DOT(i + 1, j + 1);
#undef DOT
                if (!(p | q | r | t)) continue;
                static const uint8_t K[4][4] = {{9, 3, 3, 1}, {3, 9, 1, 3}, {3, 1, 9, 3}, {1, 3, 3, 9}};
                for (int k = 0; k < 4; k++) {
                    const uint32_t a = p * K[k][0] + q * K[k][1] + r * K[k][2] + t * K[k][3];      /* 0..48 */
                    if (a > 12u) lay(x + 2 * (g->l + i) + 1 + (k & 1), y + 2 * j + 1 + (k >> 1), c, a > 36u ? 32u : (a - 12u) * 32u / 24u);
                }
            }
        x += 2 * g->adv;
    }
    return x;
}
static int32_t big_w(const char *s, int xs) { int32_t w = 0; for (; *s; s++) w += 2 * glyf(!xs, *s)->adv; return w; }

/* ---- the strips ---- */
static uint32_t lk_sig[4], lk_at[4];
static uint8_t lk_mode, lk_slow;             /* the screen in three strips or in two; the sound has little time to spare */
static void look_begin(uint32_t h, uint32_t top)      /* the ground: black, a breath of blue towards the foot of the screen */
{
    lcd_sync();
    cv_w = 240; cv_h = h; cv_oy = cv_y0 = 0; cv_y1 = (int32_t)h;
    uint16_t *p = cv_px;
    for (uint32_t y = 0; y < h; y++) {
        const uint32_t s = y + top, v = s > 96u ? (s - 96u) : 0u, d = y & 1u ? 24u : 8u;      /* 0..143 -> the blue 0..3, green 0..2 */
        const uint32_t b = (v * 96u / 143u + d) >> 5, g = (v * 64u / 143u + d) >> 5;
        const uint16_t c = swap16(g << 5 | b);
        for (uint32_t i = 0; i < 240u; i += 8u, p += 8) p[0] = p[1] = p[2] = p[3] = p[4] = p[5] = p[6] = p[7] = c;
    }
}
static void strip(int k, int32_t top, int32_t h, int32_t o, void (*f)(int32_t), int moves)      /* moves: it is another picture every time, not worth a dry run */
{
    const uint32_t now = plat_ms();
    if (!moves) {
        dry = 1; sg = 2166136261u; f(o); dry = 0;
        if (sg == lk_sig[k] && now - lk_at[k] < 900u + (uint32_t)k * 130u) return;      /* now and then all the same: the machine's own screens draw over ours */
        lk_sig[k] = sg;
    } else lk_sig[k] = 0;
    lk_at[k] = now;
    look_begin((uint32_t)h, (uint32_t)top);
    f(o);
    lcd_blit(0, (uint32_t)top, cv_w, cv_h, cv_px);
}
static void look_mode(uint8_t m) { if (lk_mode != m) { lk_mode = m; for (int i = 0; i < 4; i++) lk_sig[i] = 0, lk_at[i] = 0; } }
