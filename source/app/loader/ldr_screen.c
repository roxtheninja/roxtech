/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* ROXTECH: the screen while the firmware is written, in place of felucca-bsp's loader/ldr_screen.c, whose states, timing
 * and panel setup these are; only the picture is ours (GPL-3.0 with the rest of ROXTECH, 2026).
 * The chimneys light up one by one and a trefoil goes to the end of the road as the app area is written (ldr_progress), with
 * the bar under it and its percentage. "INSTALLING", "DO NOT UNPLUG", "DO NOT POWER OFF". Until the host starts the
 * install, a short piece of light sweeps along the road (the loader waits, alive). Mid-install, a host silent for 2 s
 * turns the lines to "USB LOST", "RECONNECT THE CABLE" (a paused install is not a safe one to cut), the picture kept; the
 * host's next frame turns them back. At the end: "DONE", "RESTARTING", the only lines without the power warning.
 * Drawn only when something changes, and then only the few dots that do: about 3 KB a step at most.
 * Part of loader.c's single unit; whole numbers only; every buffer is in RAM (the SPI DMA reads RAM only). */
#ifndef LDR_SCREEN_TEST                             /* (tests/ldr_screen_test.c brings a model of the panel) */
#include "../boards/fm1/fm1_lcd_hw.h"
#endif
#include "../boards/fm1/fm1_lcd_init.h"

#define SCR_RGB(r, g, b) ((uint16_t)((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3))
#define SCR_BG SCR_RGB(1u, 8u, 1u)                 /* the night */
#define SCR_FG SCR_RGB(221u, 255u, 188u)            /* the palest green */
#define SCR_HI SCR_RGB(99u, 255u, 39u)
#define SCR_SOFT SCR_RGB(124u, 200u, 89u)
#define SCR_BAR SCR_RGB(79u, 255u, 26u)
#define SCR_TRACK SCR_RGB(11u, 50u, 9u)             /* the road not driven yet */
#define SCR_LOGO_Y 8u
#define SCR_BIG_Y 62u
#define SCR_SMALL_Y 92u
#define SCR_POWER_Y 112u
#define SCR_CITY_Y 183u                             /* the towers' foot */
#define SCR_TOWERS 28u
#define SCR_CAR_Y 187u
#define SCR_CAR_W 30u
#define SCR_CAR_H 10u
#define SCR_BAR_X 30u
#define SCR_BAR_Y 198u
#define SCR_BAR_W 180u
#define SCR_BAR_H 4u
#define SCR_PC_Y 212u
#define SCR_ROWS 21u                                /* the tallest line: 5x7 glyphs at 3x */
#define SCR_LOST_POLLS 4000u                        /* 2 s of loader.c's 0.5 ms USB polls without a frame */
#define SCR_SWEEP_POLLS 200u                        /* a sweep step every 100 ms of polls, before the install */
#define SCR_SWEEP_W 24u
#define SCR_SWEEP_STEP 6u

static uint16_t scr_strip[240u * SCR_ROWS];         /* one line of text, byte-swapped (the panel takes MSB first) */
static uint8_t scr_small[14];                      /* 14: a gamma curve (fm1_lcd_init.h) */
static uint32_t scr_shown;                          /* bar pixels drawn */
static uint32_t scr_lit;                            /* towers lit */
static uint32_t scr_pc;                             /* the percentage drawn */
static uint32_t scr_quiet;                          /* polls since the host's last frame */
static uint32_t scr_wait, scr_sweep;                /* polls waiting; the sweep's x in the bar + 1 (0: none) */
static uint8_t scr_on, scr_armed;                   /* armed: an install has started */
static uint8_t scr_state;                           /* 0 updating, 1 USB lost, 2 done */

/* 5x7 glyphs, a row a byte (bit 4 = left) */
static const struct { char c; uint8_t rows[7]; } SCR_FONT[] = {
    { '0', { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },
    { '1', { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { '2', { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F } },
    { '3', { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E } },
    { '4', { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },
    { '5', { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
    { '6', { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } },
    { '7', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
    { '8', { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },
    { '9', { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },
    { '%', { 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 } },
    { 'A', { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'B', { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
    { 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },
    { 'D', { 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E } },
    { 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
    { 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
    { 'G', { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },
    { 'H', { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
    { 'N', { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 } },
    { 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
    { 'R', { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
    { 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },
    { 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
    { 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A } },
};

static void scr_cmd(uint8_t c)
{
    fm1_lcd_send_cmd(c);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}

static void scr_data(const void *p, uint32_t n)     /* n > 0 */
{
    fm1_lcd_send_data(p, n);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}

static void scr_window(uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
    scr_small[0] = (uint8_t)(x0 >> 8); scr_small[1] = (uint8_t)x0;
    scr_small[2] = (uint8_t)(x1 >> 8); scr_small[3] = (uint8_t)x1;
    scr_cmd(0x2A);
    scr_data(scr_small, 4);
    scr_small[4] = (uint8_t)(y0 >> 8); scr_small[5] = (uint8_t)y0;
    scr_small[6] = (uint8_t)(y1 >> 8); scr_small[7] = (uint8_t)y1;
    scr_cmd(0x2B);
    scr_data(scr_small + 4, 4);
    scr_cmd(0x2C);
}

static uint16_t scr_swap(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }

static void scr_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, n = w * h, k = 240u * SCR_ROWS;
    for (i = 0; i < k && i < n; i++)
        scr_strip[i] = scr_swap(c);
    scr_window(x, y, x + w - 1u, y + h - 1u);
    for (; n; n -= k) {
        if (k > n)
            k = n;
        scr_data(scr_strip, k * 2u);
    }
}

/* one line, centred in a box of cols characters (or its own length if longer), the box cleared: a shorter line put
 * over a longer one of the same box leaves nothing behind; scale <= 3 */
static void scr_text(uint32_t y, const char *s, uint32_t scale, uint32_t cols, uint16_t c)
{
    uint32_t len = 0, i, r, b, sx, sy, x0, w, pad;
    while (s[len])
        len++;
    if (cols < len)
        cols = len;
    w = cols * 6u * scale - scale;
    x0 = (240u - w) / 2u;
    pad = (cols - len) * 6u * scale / 2u;
    for (i = 0; i < w * 7u * scale; i++)
        scr_strip[i] = scr_swap(SCR_BG);
    for (i = 0; i < len; i++) {
        const uint8_t *g = 0;
        uint32_t f;
        for (f = 0; f < sizeof SCR_FONT / sizeof SCR_FONT[0]; f++)
            if (SCR_FONT[f].c == s[i])
                g = SCR_FONT[f].rows;
        if (!g)
            continue;                               /* a space */
        for (r = 0; r < 7u; r++)
            for (b = 0; b < 5u; b++)
                if (g[r] & (0x10u >> b))
                    for (sy = 0; sy < scale; sy++)
                        for (sx = 0; sx < scale; sx++)
                            scr_strip[(r * scale + sy) * w + pad + (i * 6u + b) * scale + sx] = scr_swap(c);
    }
    scr_window(x0, y, x0 + w - 1u, y + 7u * scale - 1u);
    scr_data(scr_strip, w * 7u * scale * 2u);
}

/* the big line, the small one, and the power warning under it but at the end: 19 small characters fit (226 px) */
static void scr_lines(const char *big, const char *small, uint32_t warn)
{
    scr_text(SCR_BIG_Y, big, 3, 10, SCR_FG);        /* "INSTALLING", "USB LOST", "DONE" */
    scr_text(SCR_SMALL_Y, small, 2, 19, SCR_HI);    /* "DO NOT UNPLUG", "RECONNECT THE CABLE", "RESTARTING" */
    scr_text(SCR_POWER_Y, warn ? "DO NOT POWER OFF" : "", 2, 19, SCR_SOFT);
}

/* ---- the picture ---- */
static uint16_t scr_mix(uint16_t a, uint16_t b, uint32_t t)     /* t of b over a, 0..32 */
{
    uint32_t x = (a | (uint32_t)a << 16) & 0x07E0F81Fu, y = (b | (uint32_t)b << 16) & 0x07E0F81Fu;
    uint32_t m = (x + ((y - x) * t >> 5)) & 0x07E0F81Fu;
    return (uint16_t)(m | m >> 16);
}
static const uint8_t SCR_DOT[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
/* a dot of a shade: t 0..256 between two colours in eight steps, the steps in a 4 x 4 pattern */
static uint16_t scr_shade(uint16_t a, uint16_t b, uint32_t t, uint32_t x, uint32_t y)
{
    return scr_mix(a, b, (t * 8u + SCR_DOT[y & 3u][x & 3u] * 16u + 8u) >> 8 << 2);
}

/* the name in Black Ops One (Copyright 2022 The Black-Ops Project Authors, SIL Open Font License 1.1): 2 bits a dot */
#define SCR_LOGO_W 184u
#define SCR_LOGO_H 39u
static const uint8_t SCR_LOGO[] = {
    170,170,165,170,106,0,0,0,169,42,169,42,0,160,170,42,0,160,170,42,169,170,170,170,170,10,160,170,138,170,170,170,
    0,0,168,161,170,42,0,0,170,170,1,64,170,170,255,255,245,255,255,0,0,0,255,63,254,191,0,208,255,127,0,244,
    255,47,253,255,255,255,255,15,244,255,143,255,255,255,1,0,254,246,255,127,0,0,255,255,1,64,255,255,255,255,245,255,
    255,1,0,128,255,63,254,255,1,192,255,255,0,248,255,15,253,255,255,255,255,15,244,255,143,255,255,255,1,64,255,246,
    255,255,0,0,255,255,1,64,255,255,255,255,245,255,255,3,0,208,255,63,254,255,3,128,255,255,1,252,255,11,253,255,
    255,255,255,15,244,255,143,255,255,255,1,128,255,246,255,255,2,0,255,255,1,64,255,255,255,255,245,255,255,11,0,240,
    255,63,254,255,11,64,255,255,2,253,255,7,253,255,255,255,255,15,244,255,143,255,255,255,1,208,255,246,255,255,7,0,
    255,255,1,64,255,255,255,255,245,255,255,31,0,248,255,63,254,255,31,0,254,255,3,254,255,3,253,255,255,255,255,15,
    244,255,143,255,255,255,1,240,255,246,255,255,11,0,255,255,1,64,255,255,255,255,245,255,255,63,0,253,255,63,254,255,
    47,0,253,255,75,255,255,1,253,255,255,255,255,15,244,255,143,255,255,255,1,248,255,246,255,255,47,0,255,255,1,64,
    255,255,255,255,245,255,255,191,0,255,255,63,254,255,191,0,248,255,143,255,255,0,253,255,255,255,255,15,244,255,79,170,
    255,255,1,253,255,246,255,255,127,0,255,255,1,64,255,255,255,255,1,64,255,255,0,255,255,0,64,255,191,0,244,255,
    95,255,191,0,169,170,170,170,170,10,244,255,15,0,254,255,1,254,255,2,128,255,127,0,255,255,1,64,255,255,255,255,
    1,64,255,255,0,255,255,0,64,255,191,0,240,255,63,254,63,0,0,0,0,0,0,0,244,255,15,0,254,255,1,254,
    255,2,128,255,127,0,255,255,1,64,255,255,255,255,1,64,255,255,0,255,255,0,64,255,191,0,224,255,127,253,47,0,
    0,64,85,85,0,0,244,255,15,0,254,255,1,254,255,2,128,255,127,0,255,255,1,64,255,255,255,255,1,64,255,255,
    0,255,255,0,64,255,191,0,208,255,191,252,31,0,0,192,255,191,0,0,244,255,15,0,85,85,0,254,255,2,128,255,
    127,0,255,255,1,64,255,255,255,255,1,64,255,255,0,255,255,0,64,255,191,0,128,255,255,248,15,0,0,192,255,191,
    0,0,244,255,15,0,0,0,0,254,255,2,128,255,127,0,255,255,1,64,255,255,255,255,1,64,255,255,0,255,255,0,
    64,255,191,0,64,255,255,242,11,0,0,192,255,191,0,0,244,255,15,0,0,0,0,254,255,2,128,255,127,0,255,255,
    1,64,255,255,255,255,1,64,255,255,0,255,255,0,64,255,191,0,0,255,255,227,3,0,0,192,255,191,0,0,244,255,
    15,0,0,0,0,254,255,2,128,255,127,0,255,255,1,64,255,255,255,255,1,64,255,255,0,255,255,0,64,255,191,0,
    0,253,255,215,2,0,0,192,255,191,0,0,244,255,95,85,5,0,0,254,255,2,128,170,106,0,255,255,81,149,255,255,
    255,255,1,64,255,255,0,255,255,0,64,255,191,0,0,252,255,139,1,0,0,192,255,191,0,0,244,255,255,255,15,0,
    0,254,255,2,0,0,0,0,255,255,245,255,255,255,255,255,1,64,255,255,0,255,255,0,64,255,191,0,0,248,255,79,
    0,0,0,192,255,191,0,0,244,255,255,255,15,0,0,254,255,2,0,0,0,0,255,255,245,255,255,255,255,255,1,64,
    255,255,0,255,255,0,64,255,191,0,0,244,255,47,0,0,0,192,255,191,0,0,244,255,255,255,15,0,0,254,255,2,
    0,0,0,0,255,255,245,255,255,255,255,255,81,85,255,255,0,255,255,0,64,255,191,0,0,224,255,63,0,0,0,192,
    255,191,0,0,244,255,255,255,15,0,0,254,255,2,0,0,0,0,255,255,245,255,255,255,255,255,245,255,255,127,0,255,
    255,0,64,255,191,0,0,208,255,191,0,0,0,192,255,191,0,0,244,255,255,255,15,0,0,254,255,2,0,0,0,0,
    255,255,245,255,255,255,255,255,245,255,255,47,0,255,255,0,64,255,191,0,0,200,255,255,0,0,0,192,255,191,0,0,
    244,255,255,255,15,0,0,254,255,2,0,0,0,0,255,255,245,255,255,255,255,255,245,255,255,15,0,255,255,0,64,255,
    191,0,0,141,255,255,1,0,0,192,255,191,0,0,244,255,255,255,15,0,0,254,255,2,0,0,0,0,255,255,245,255,
    255,255,255,255,245,255,255,7,0,255,255,0,64,255,191,0,0,30,255,255,2,0,0,192,255,191,0,0,244,255,15,0,
    0,0,0,254,255,2,0,0,0,0,255,255,81,85,255,255,255,255,245,255,255,2,0,255,255,0,64,255,191,0,0,63,
    254,255,7,0,0,192,255,191,0,0,244,255,15,0,0,0,0,254,255,2,0,0,0,0,255,255,1,64,255,255,255,255,
    245,255,255,1,0,255,255,0,64,255,191,0,128,127,253,255,11,0,0,192,255,191,0,0,244,255,15,0,0,0,0,254,
    255,2,64,85,85,0,255,255,1,64,255,255,255,255,245,255,255,1,0,255,255,0,64,255,191,0,192,191,248,255,15,0,
    0,192,255,191,0,0,244,255,15,0,0,0,0,254,255,2,128,255,127,0,255,255,1,64,255,255,255,255,81,254,255,2,
    0,255,255,0,64,255,191,0,208,255,244,255,31,0,0,192,255,191,0,0,244,255,15,0,170,170,0,254,255,2,128,255,
    127,0,255,255,1,64,255,255,255,255,1,252,255,3,0,255,255,0,64,255,191,0,240,255,242,255,63,0,0,192,255,191,
    0,0,244,255,15,0,255,255,1,254,255,2,128,255,127,0,255,255,1,64,255,255,255,255,1,248,255,7,0,255,255,0,
    64,255,191,0,244,255,227,255,127,0,0,192,255,191,0,0,244,255,15,0,255,255,1,254,255,2,128,255,127,0,255,255,
    1,64,255,255,255,255,1,248,255,11,0,255,255,0,64,255,191,0,248,255,199,255,191,0,0,192,255,191,0,0,244,255,
    15,0,255,255,1,254,255,2,128,255,127,0,255,255,1,64,255,255,255,255,1,244,255,31,0,255,255,42,233,255,191,0,
    252,255,139,255,255,1,0,192,255,191,0,0,244,255,79,170,255,255,1,254,255,162,234,255,127,0,255,255,1,64,255,255,
    255,255,1,240,255,47,0,253,255,63,254,255,63,0,254,255,71,255,255,2,0,192,255,191,0,0,244,255,143,255,255,255,
    1,252,255,246,255,255,47,0,255,255,1,64,255,255,255,255,1,224,255,63,0,248,255,63,254,255,31,0,255,255,3,255,
    255,7,0,192,255,191,0,0,244,255,143,255,255,255,1,244,255,246,255,255,15,0,255,255,1,64,255,255,255,255,1,208,
    255,127,0,240,255,63,254,255,11,128,255,255,2,253,255,11,0,192,255,191,0,0,244,255,143,255,255,255,1,224,255,246,
    255,255,7,0,255,255,1,64,255,255,255,255,1,192,255,191,0,208,255,63,254,255,3,192,255,255,1,252,255,15,0,192,
    255,191,0,0,244,255,143,255,255,255,1,192,255,246,255,255,2,0,255,255,1,64,255,255,255,255,1,128,255,255,0,128,
    255,63,254,255,1,208,255,255,0,248,255,31,0,192,255,191,0,0,244,255,143,255,255,255,1,64,255,246,255,255,0,0,
    255,255,1,64,255,255,255,255,1,64,255,255,1,0,255,63,254,191,0,224,255,127,0,244,255,47,0,192,255,191,0,0,
    244,255,143,255,255,255,1,0,254,246,255,127,0,0,255,255,1,64,255,255,255,255,1,0,255,255,2,0,253,63,254,63,
    0,244,255,63,0,224,255,127,0,192,255,191,0,0,244,255,143,255,255,255,1,0,252,246,255,47,0,0,255,255,1,64,
    255,255 };

static void scr_logo(void)                          /* three stripes and the name, 21 rows at a time */
{
    uint32_t r0, r, x, k;
    for (r0 = 0; r0 < SCR_LOGO_H; r0 += SCR_ROWS) {
        uint32_t n = SCR_LOGO_H - r0 < SCR_ROWS ? SCR_LOGO_H - r0 : SCR_ROWS;
        for (r = 0; r < n; r++) {
            uint32_t y = r0 + r, t = y * 256u / SCR_LOGO_H, lean = (SCR_LOGO_H - y) / 4u;
            uint16_t *o = &scr_strip[r * 236u];
            for (x = 0; x < 236u; x++)
                o[x] = scr_swap(SCR_BG);
            for (k = 0; k < 3u; k++)
                for (x = 0; x < 9u; x++)
                    o[2u + k * 13u + lean + x] = scr_swap(scr_shade(SCR_RGB(16u + k * 40u, 110u + k * 66u, 10u + k * 14u), SCR_RGB(6u + k * 20u, 40u + k * 60u, 4u + k * 8u), t, x, y));
            for (x = 0; x < SCR_LOGO_W; x++) {
                uint32_t i = y * SCR_LOGO_W + x, a = SCR_LOGO[i >> 2] >> (2u * (i & 3u)) & 3u;
                if (a)
                    o[38u + x] = scr_swap(scr_mix(scr_swap(o[38u + x]), scr_shade(SCR_FG, SCR_RGB(66u, 244u, 24u), t, x, y), a == 3u ? 32u : a * 11u));
            }
        }
        scr_window(2, SCR_LOGO_Y + r0, 237, SCR_LOGO_Y + r0 + n - 1u);
        scr_data(scr_strip, n * 236u * 2u);
    }
}

static uint32_t scr_hash(uint32_t i) { return (i + 1u) * 2654435761u; }
static void scr_tower(uint32_t i, uint32_t lit)     /* one of the city's: dark, or with its lights on */
{
    uint32_t q = scr_hash(i), h = 12u + (q >> 27) + (i % 9u < 4u ? 8u : 0u), x, y;
    for (y = 0; y < h; y++)
        for (x = 0; x < 6u; x++) {
            uint16_t c = lit ? scr_shade(SCR_RGB(160u, 255u, 98u), SCR_RGB(12u, 83u, 8u), y * 256u / h, x, y) : y ? SCR_RGB(6u, 34u, 5u) : SCR_RGB(24u, 89u, 17u);
            if (lit && y > 2u && y % 4u == 3u && (x == 1u + (y >> 2 & 1u) || x == 4u))
                c = SCR_FG;
            scr_strip[y * 6u + x] = scr_swap(c);
        }
    scr_window(8u + i * 8u, SCR_CITY_Y - h, 13u + i * 8u, SCR_CITY_Y - 1u);
    scr_data(scr_strip, h * 12u);
}

static const char SCR_CAR[SCR_CAR_H][SCR_CAR_W + 1u] = {      /* the trefoil and its trail: b: paint, w: white, d: dark */
    "..............................",
    ".....................bb....bb.",
    ".....................bbb..bbb.",
    "....................bbbb..bbbb",
    "........d..d..d..d..bbb.ww.bbb",
    ".......d..d..d..d..d....ww....",
    "..............................",
    "........................bb....",
    ".......................bbbb...",
    ".......................bbbb..." };
static void scr_car(uint32_t from, uint32_t to)     /* it goes from here to there: one picture of both places */
{
    uint32_t w = to - from + SCR_CAR_W, x, y;       /* (to >= from; 210 x 10 at most) */
    for (y = 0; y < SCR_CAR_H; y++)
        for (x = 0; x < w; x++) {
            char k = x >= to - from ? SCR_CAR[y][x - (to - from)] : '.';
            scr_strip[y * w + x] = scr_swap(k == 'b' ? SCR_HI : k == 'w' ? SCR_FG : k == 'd' ? SCR_RGB(16u, 99u, 10u) : SCR_BG);
        }
    scr_window(from, SCR_CAR_Y, from + w - 1u, SCR_CAR_Y + SCR_CAR_H - 1u);
    scr_data(scr_strip, w * SCR_CAR_H * 2u);
}

static void scr_scene(void)                         /* what does not move: the stars, the horizon, the sign at the end */
{
    uint32_t i, x, y;
    for (i = 0; i < 14u; i++)
        scr_fill(scr_hash(i + 40u) >> 24, i & 1u ? 1u + (i & 6u) : 53u + (i & 6u), 1, 1, i % 3u ? SCR_SOFT : SCR_FG);
    for (i = 0; i < SCR_TOWERS; i++)
        scr_tower(i, 0);
    scr_fill(0, SCR_CITY_Y, 240, 1, SCR_HI);
    for (y = 0; y < 16u; y++)                       /* a plate with a hazard tape, on its pole */
        for (x = 0; x < 16u; x++)
            scr_strip[y * 16u + x] = scr_swap(x < 1u ? SCR_FG : y < 12u ? (x + y) / 4u & 1u ? SCR_FG : SCR_RGB(31u, 154u, 15u) : SCR_BG);
    scr_window(216, SCR_BAR_Y + SCR_BAR_H - 16u, 231, SCR_BAR_Y + SCR_BAR_H - 1u);
    scr_data(scr_strip, 512);
}

/* the waiting sweep: a piece of the empty bar, one step on */
static void scr_sweep_step(void)
{
    if (scr_sweep)
        scr_fill(SCR_BAR_X + scr_sweep - 1u, SCR_BAR_Y, SCR_SWEEP_W, SCR_BAR_H, SCR_TRACK);
    scr_sweep = scr_sweep && scr_sweep + SCR_SWEEP_STEP <= SCR_BAR_W - SCR_SWEEP_W + 1u ? scr_sweep + SCR_SWEEP_STEP : 1u;
    scr_fill(SCR_BAR_X + scr_sweep - 1u, SCR_BAR_Y, SCR_SWEEP_W, SCR_BAR_H, SCR_BAR);
}

static void scr_percent(uint32_t pc)                /* "0%" .. "100%" */
{
    char t[5], *p = t;
    if (pc >= 100u)
        *p++ = '1';
    if (pc >= 10u)
        *p++ = (char)('0' + pc / 10u % 10u);
    *p++ = (char)('0' + pc % 10u);
    *p++ = '%';
    *p = 0;
    scr_text(SCR_PC_Y, t, 2, 4, SCR_FG);
}

static void ldr_screen_init(void)
{
    uint32_t i, k;
    fm1_lcd_hw_init();                              /* pins, backlight on, SPI1 */
    fm1_delay_ms(20);
    for (i = 0; i < sizeof FM1_LCD_INIT; i += 2u + FM1_LCD_INIT[i + 1u]) {   /* the panel's setup */
        const uint8_t *c = &FM1_LCD_INIT[i];
        if (c[0] == FM1_LCD_INIT_WAIT) {
            fm1_delay_ms(c[2]);
            continue;
        }
        scr_cmd(c[0]);
        for (k = 0; k < c[1]; k++)                  /* to RAM first: the SPI DMA reads RAM only */
            scr_small[k] = c[2u + k];
        if (c[1])
            scr_data(scr_small, c[1]);
    }
    scr_fill(0, 0, 240, 240, SCR_BG);
    scr_logo();
    scr_scene();
    scr_lines("INSTALLING", "DO NOT UNPLUG", 1);
    scr_fill(SCR_BAR_X, SCR_BAR_Y, SCR_BAR_W, SCR_BAR_H, SCR_TRACK);
    scr_car(0, 0);
    scr_percent(0);
    scr_cmd(0x29);                                  /* DISPON */
    scr_on = 1;
}

/* the bar and the percentage only grow: a resumed install starts below what is shown and keeps it */
static void ldr_screen_progress(uint32_t done, uint32_t total)
{
    uint32_t px, pc;
    if (!scr_on || !total)
        return;
    if (!scr_armed && scr_sweep)                    /* the install starts: the sweep goes */
        scr_fill(SCR_BAR_X + scr_sweep - 1u, SCR_BAR_Y, SCR_SWEEP_W, SCR_BAR_H, SCR_TRACK);
    scr_armed = 1;
    px = done >= total ? SCR_BAR_W : done * SCR_BAR_W / total;     /* < 2^32: total <= 2 MiB */
    pc = done >= total ? 100u : done * 100u / total;
    if (px > scr_shown) {
        scr_fill(SCR_BAR_X + scr_shown, SCR_BAR_Y, px - scr_shown, SCR_BAR_H, SCR_BAR);
        scr_car(scr_shown, px);
        scr_shown = px;
        for (; scr_lit < SCR_TOWERS && scr_lit * SCR_BAR_W < px * SCR_TOWERS; scr_lit++)
            scr_tower(scr_lit, 1);
    }
    if (pc > scr_pc) {
        scr_percent(pc);
        scr_pc = pc;
    }
}

/* a frame from the host (cheap: called for each one) */
static void ldr_screen_heard(void)
{
    scr_quiet = 0;
    if (scr_state == 1u) {
        scr_state = 0;
        scr_lines("INSTALLING", "DO NOT UNPLUG", 1);
    }
}

/* one USB poll (0.5 ms) without a frame: before the install the sweep steps; an install whose host stays silent 2 s is
 * shown lost, once */
static void ldr_screen_tick(void)
{
    if (!scr_on)
        return;
    if (!scr_armed) {
        if (++scr_wait >= SCR_SWEEP_POLLS) {
            scr_wait = 0;
            scr_sweep_step();
        }
        return;
    }
    if (scr_state || ++scr_quiet < SCR_LOST_POLLS)
        return;
    scr_state = 1;
    scr_lines("USB LOST", "RECONNECT THE CABLE", 1);
}

/* written and verified: the app starts next */
static void ldr_screen_done(void)
{
    if (!scr_on)
        return;
    ldr_screen_progress(1, 1);
    scr_state = 2;
    scr_lines("DONE", "RESTARTING", 0);
}
