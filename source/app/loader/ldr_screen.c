/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* ROXTECH: the screen while the firmware is written, in place of felucca-bsp's loader/ldr_screen.c, whose states, timing
 * and panel setup these are; only the picture is ours (GPL-3.0 with the rest of ROXTECH, 2026).
 * The test tubes fill one by one and a drop goes along a glass pipe to the beaker as the app area is written
 * (ldr_progress), with the bar in the pipe and its percentage. "INSTALLING", "DO NOT UNPLUG", "DO NOT POWER OFF". Until the host starts the
 * install, a short piece of light sweeps along the pipe (the loader waits, alive). Mid-install, a host silent for 2 s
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
#define SCR_TRACK SCR_RGB(11u, 50u, 9u)             /* the pipe still empty */
#define SCR_LOGO_Y 8u
#define SCR_BIG_Y 60u
#define SCR_SMALL_Y 90u
#define SCR_POWER_Y 110u
#define SCR_TUBE_Y 178u                             /* the test tubes' foot */
#define SCR_TUBES 14u
#define SCR_TUBE_W 12u
#define SCR_TUBE_H 40u
#define SCR_DROP_Y 186u
#define SCR_DROP_W 30u
#define SCR_DROP_H 10u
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
static uint32_t scr_lit;                            /* test tubes full */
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

/* the name in Chakra Petch (Copyright 2018 The Chakra Petch Project Authors, SIL Open Font License 1.1), and the flask: 2 bits a dot */
#define SCR_LOGO_W 184u
#define SCR_LOGO_H 31u
#define SCR_SIGN_N 39u
static const uint8_t SCR_SIGN[] = {
    0,0,64,85,85,85,85,0,0,0,0,0,240,255,255,255,63,0,0,0,0,0,252,255,255,255,15,0,0,0,0,0,
    245,86,85,189,1,0,0,0,0,0,60,0,0,15,0,0,0,0,0,0,15,0,192,3,0,0,0,0,0,192,3,10,
    240,0,0,0,0,0,0,240,128,2,60,0,0,0,0,0,0,60,0,0,15,0,0,0,0,0,0,15,0,192,3,0,
    0,0,0,0,192,3,0,240,0,0,0,0,0,0,240,0,160,60,0,0,0,0,0,0,60,0,56,15,0,0,0,0,
    0,64,15,0,192,11,0,0,0,0,0,240,1,0,208,3,0,0,0,0,0,62,40,0,240,2,0,0,0,0,192,71,
    31,0,244,1,0,0,0,0,184,128,2,0,184,0,0,0,0,64,31,0,0,0,125,0,0,0,0,224,2,0,0,0,
    46,0,0,0,0,125,0,0,0,0,31,0,0,0,192,255,255,255,255,255,15,0,0,0,244,255,255,255,255,255,7,0,
    0,0,255,255,27,144,255,255,3,0,0,224,255,255,1,224,255,255,2,0,0,252,255,255,0,252,255,255,0,0,128,255,
    255,191,128,255,255,191,0,0,244,255,255,191,250,255,255,127,0,0,254,255,255,111,254,255,255,47,0,208,255,255,170,3,
    171,254,255,31,0,248,255,63,128,162,0,255,255,15,64,255,255,15,192,15,192,255,255,7,240,255,255,11,240,3,248,255,
    255,3,252,255,255,7,254,66,255,255,255,0,253,255,255,211,255,241,255,255,31,0,254,255,255,255,255,255,255,255,2,0,
    255,255,255,255,255,255,255,63,0,64,255,255,255,255,255,255,255,7,0,64,170,170,170,170,170,170,106,0,0 };
static const uint8_t SCR_LOGO[] = {
    255,255,255,255,11,0,0,64,255,255,255,31,0,64,255,11,0,0,248,63,224,255,255,255,255,255,0,252,255,255,255,255,
    2,0,240,255,255,255,0,0,240,127,0,0,208,255,255,255,255,255,31,0,0,192,255,255,255,127,0,0,254,31,0,0,
    253,47,224,255,255,255,255,255,0,252,255,255,255,255,2,0,248,255,255,255,3,0,240,127,0,0,208,255,255,255,255,255,
    127,0,0,240,255,255,255,255,1,0,253,47,0,0,255,15,224,255,255,255,255,255,0,252,255,255,255,255,2,0,254,255,
    255,255,11,0,240,127,0,0,208,255,255,255,255,255,255,0,0,248,255,255,255,255,3,0,248,127,0,128,255,7,224,255,
    255,255,255,255,0,252,255,255,255,255,2,128,255,255,255,255,47,0,240,127,0,0,208,255,255,255,255,255,255,3,0,254,
    255,255,255,255,15,0,240,255,0,208,255,2,224,255,255,255,255,255,0,252,255,255,255,255,2,208,255,255,255,255,127,0,
    240,127,0,0,208,255,255,7,0,192,255,3,64,255,111,85,149,255,31,0,208,255,2,224,255,1,0,0,224,191,0,0,
    0,252,31,0,0,0,0,240,255,87,85,249,255,0,240,127,0,0,208,255,255,7,0,0,255,3,64,255,11,0,0,254,
    47,0,128,255,7,244,191,0,0,0,224,191,0,0,0,252,31,0,0,0,0,240,255,1,0,240,255,0,240,127,0,0,
    208,255,255,7,0,0,255,3,64,255,3,0,0,252,47,0,64,255,11,252,63,0,0,0,224,191,0,0,0,252,31,0,
    0,0,0,240,127,0,0,208,255,0,240,127,0,0,208,255,255,7,0,0,255,3,64,255,3,0,0,248,47,0,0,254,
    31,254,31,0,0,0,224,191,0,0,0,252,31,0,0,0,0,240,127,0,0,208,255,0,240,127,0,0,208,255,255,7,
    0,0,255,3,64,255,3,0,0,248,47,0,0,252,127,255,11,0,0,0,224,191,0,0,0,252,31,0,0,0,0,240,
    127,0,0,144,170,0,240,127,0,0,208,255,255,7,0,0,255,3,64,255,3,0,0,248,47,0,0,244,255,255,7,0,
    0,0,224,191,0,0,0,252,31,0,0,0,0,240,127,0,0,0,0,0,240,127,0,0,208,255,255,7,0,0,255,3,
    64,255,3,0,0,248,47,0,0,224,255,255,2,0,0,0,224,191,0,0,0,252,31,0,0,0,0,240,127,0,0,0,
    0,0,240,127,0,0,208,255,255,7,0,0,255,3,64,255,3,0,0,248,47,0,0,192,255,255,0,0,0,0,224,191,
    0,0,0,252,31,0,0,0,0,240,127,0,0,0,0,0,240,127,0,0,208,255,255,7,0,128,255,3,64,255,3,0,
    0,248,47,0,0,128,255,127,0,0,0,0,224,191,0,0,0,252,255,255,255,191,0,240,127,0,0,0,0,0,240,255,
    255,255,255,255,255,171,170,234,255,2,64,255,3,0,0,248,47,0,0,0,255,47,0,0,0,0,224,191,0,0,0,252,
    255,255,255,191,0,240,127,0,0,0,0,0,240,255,255,255,255,255,255,255,255,255,255,0,64,255,3,0,0,248,47,0,
    0,0,255,47,0,0,0,0,224,191,0,0,0,252,255,255,255,191,0,240,127,0,0,0,0,0,240,255,255,255,255,255,
    255,255,255,255,127,0,64,255,3,0,0,248,47,0,0,64,255,127,0,0,0,0,224,191,0,0,0,252,255,255,255,191,
    0,240,127,0,0,0,0,0,240,255,255,255,255,255,255,255,255,255,47,0,64,255,3,0,0,248,47,0,0,192,255,191,
    0,0,0,0,224,191,0,0,0,252,255,255,255,127,0,240,127,0,0,0,0,0,240,255,255,255,255,255,255,255,255,255,
    191,0,64,255,3,0,0,248,47,0,0,224,255,255,1,0,0,0,224,191,0,0,0,252,31,0,0,0,0,240,127,0,
    0,0,0,0,240,127,85,85,213,255,255,7,0,240,255,1,64,255,3,0,0,248,47,0,0,244,255,255,3,0,0,0,
    224,191,0,0,0,252,31,0,0,0,0,240,127,0,0,0,0,0,240,127,0,0,208,255,255,7,0,208,255,3,64,255,
    3,0,0,248,47,0,0,252,191,255,11,0,0,0,224,191,0,0,0,252,31,0,0,0,0,240,127,0,0,0,0,0,
    240,127,0,0,208,255,255,7,0,64,255,7,64,255,3,0,0,248,47,0,0,253,47,254,15,0,0,0,224,191,0,0,
    0,252,31,0,0,0,0,240,127,0,0,144,170,0,240,127,0,0,208,255,255,7,0,0,255,7,64,255,3,0,0,248,
    47,0,0,255,15,253,47,0,0,0,224,191,0,0,0,252,31,0,0,0,0,240,127,0,0,208,255,0,240,127,0,0,
    208,255,255,7,0,0,255,7,64,255,3,0,0,252,47,0,128,255,7,248,127,0,0,0,224,191,0,0,0,252,31,0,
    0,0,0,240,127,0,0,208,255,0,240,127,0,0,208,255,255,7,0,0,255,7,64,255,11,0,0,254,47,0,208,255,
    2,240,255,0,0,0,224,191,0,0,0,252,31,0,0,0,0,240,255,1,0,240,255,0,240,127,0,0,208,255,255,7,
    0,0,255,7,64,255,111,85,149,255,31,0,224,255,0,208,255,2,0,0,224,191,0,0,0,252,31,0,0,0,0,240,
    255,87,85,249,255,0,240,127,0,0,208,255,255,7,0,0,255,7,0,254,255,255,255,255,15,0,244,191,0,128,255,3,
    0,0,224,191,0,0,0,252,255,255,255,255,2,208,255,255,255,255,127,0,240,127,0,0,208,255,255,7,0,0,255,7,
    0,248,255,255,255,255,3,0,252,63,0,64,255,11,0,0,224,191,0,0,0,252,255,255,255,255,2,128,255,255,255,255,
    47,0,240,127,0,0,208,255,255,7,0,0,255,7,0,240,255,255,255,255,1,0,254,31,0,0,254,31,0,0,224,191,
    0,0,0,252,255,255,255,255,2,0,254,255,255,255,11,0,240,127,0,0,208,255,255,7,0,0,255,7,0,192,255,255,
    255,127,0,64,255,11,0,0,252,63,0,0,224,191,0,0,0,252,255,255,255,255,2,0,248,255,255,255,3,0,240,127,
    0,0,208,255,255,7,0,0,255,7,0,64,255,255,255,31,0,128,255,7,0,0,244,127,0,0,224,191,0,0,0,252,
    255,255,255,255,2,0,240,255,255,255,0,0,240,127,0,0,208,255 };

static void scr_logo(void)                          /* the flask and the name, 21 rows at a time */
{
    uint32_t r0, r, x;
    for (r0 = 0; r0 < SCR_SIGN_N; r0 += SCR_ROWS) {
        uint32_t n = SCR_SIGN_N - r0 < SCR_ROWS ? SCR_SIGN_N - r0 : SCR_ROWS;
        for (r = 0; r < n; r++) {
            uint32_t y = r0 + r, ly = y - (SCR_SIGN_N - SCR_LOGO_H) / 2u;      /* (the name's row: past its end above it too) */
            uint16_t *o = &scr_strip[r * 236u];
            for (x = 0; x < 236u; x++)
                o[x] = scr_swap(SCR_BG);
            for (x = 0; x < SCR_SIGN_N; x++) {
                uint32_t i = y * SCR_SIGN_N + x, a = SCR_SIGN[i >> 2] >> (2u * (i & 3u)) & 3u;
                if (a)
                    o[4u + x] = scr_swap(scr_mix(SCR_BG, SCR_HI, a == 3u ? 32u : a * 11u));
            }
            for (x = 0; ly < SCR_LOGO_H && x < SCR_LOGO_W; x++) {
                uint32_t i = ly * SCR_LOGO_W + x, a = SCR_LOGO[i >> 2] >> (2u * (i & 3u)) & 3u;
                if (a)
                    o[50u + x] = scr_swap(scr_mix(SCR_BG, scr_shade(SCR_FG, SCR_RGB(66u, 244u, 24u), ly * 256u / SCR_LOGO_H, x, y), a == 3u ? 32u : a * 11u));
            }
        }
        scr_window(2, SCR_LOGO_Y + r0, 237, SCR_LOGO_Y + r0 + n - 1u);
        scr_data(scr_strip, n * 236u * 2u);
    }
}

static uint32_t scr_hash(uint32_t i) { return (i + 1u) * 2654435761u; }
static const uint8_t SCR_FOOT[4] = { 1, 1, 2, 4 };       /* a round foot: how much narrower, its last rows from above */
static const uint8_t SCR_GLASS[SCR_TUBE_W] = { 0, 24, 8, 4, 14, 26, 12, 8, 9, 10, 6, 22 };      /* the light across it, 0..32 */
static void scr_tube(uint32_t i, uint32_t lit)      /* a test tube: empty, or full to a height of its own */
{
    uint32_t top = lit ? 7u + (scr_hash(i) >> 28) : SCR_TUBE_H, x, y;
    for (y = 0; y < SCR_TUBE_H; y++)
        for (x = 0; x < SCR_TUBE_W; x++) {
            uint32_t in = y < 2u ? 0u : y + 4u >= SCR_TUBE_H ? SCR_FOOT[y + 4u - SCR_TUBE_H] : 1u, g = SCR_GLASS[x];
            uint16_t c;
            if (x < in || x >= SCR_TUBE_W - in)
                c = SCR_BG;
            else if (y < 2u)
                c = y ? SCR_SOFT : SCR_FG;          /* its lip */
            else if (y == top)
                c = SCR_FG;
            else if (y > top)
                c = scr_mix(scr_shade(SCR_RGB(79u, 255u, 26u), SCR_RGB(16u, 110u, 10u), (y - top) * 256u / (SCR_TUBE_H - top), x, y), SCR_FG, g / 2u);
            else
                c = scr_mix(SCR_RGB(3u, 20u, 3u), SCR_RGB(124u, 200u, 89u), g * 3u / 4u);
            if (y > top + 3u && ((x == 7u && (y + i * 5u) % 11u == 0u) || (x == 4u && (y + i * 3u) % 13u == 5u)))
                c = SCR_FG;                         /* bubbles */
            scr_strip[y * SCR_TUBE_W + x] = scr_swap(c);
        }
    scr_window(10u + i * 16u, SCR_TUBE_Y - SCR_TUBE_H, 9u + i * 16u + SCR_TUBE_W, SCR_TUBE_Y - 1u);
    scr_data(scr_strip, SCR_TUBE_W * SCR_TUBE_H * 2u);
}

static const char SCR_DROP[SCR_DROP_H][SCR_DROP_W + 1u] = {      /* the drop and the bubbles it leaves: b: liquid, w: light, d: dark */
    "..............................",
    "....................bbbb......",
    "...................bbbbbbb....",
    "..........d.......bbwwbbbbbb..",
    ".d....d..d.d..dd.bbwwbbbbbbbbb",
    "d.d..d.d..d..d..dbbwbbbbbbbbbb",
    ".d....d.......dd..bbbbbbbbbb..",
    "...................bbbbbbb....",
    "....................bbbb......",
    ".............................." };
static void scr_drop(uint32_t from, uint32_t to)    /* it goes from here to there: one picture of both places */
{
    uint32_t w = to - from + SCR_DROP_W, x, y;      /* (to >= from; 210 x 10 at most) */
    for (y = 0; y < SCR_DROP_H; y++)
        for (x = 0; x < w; x++) {
            char k = x >= to - from ? SCR_DROP[y][x - (to - from)] : '.';
            scr_strip[y * w + x] = scr_swap(k == 'b' ? SCR_HI : k == 'w' ? SCR_FG : k == 'd' ? SCR_RGB(31u, 154u, 15u) : SCR_BG);
        }
    scr_window(from, SCR_DROP_Y, from + w - 1u, SCR_DROP_Y + SCR_DROP_H - 1u);
    scr_data(scr_strip, w * SCR_DROP_H * 2u);
}

static void scr_scene(void)                         /* what does not move: the test tubes' rack, the beaker at the end */
{
    uint32_t i, x, y;
    for (i = 0; i < SCR_TUBES; i++)
        scr_tube(i, 0);
    scr_fill(4, SCR_TUBE_Y + 2u, 232, 1, SCR_HI);
    scr_fill(4, SCR_TUBE_Y + 3u, 232, 2, SCR_RGB(16u, 99u, 10u));
    for (y = 0; y < 16u; y++)                       /* a beaker, half full */
        for (x = 0; x < 16u; x++)
            scr_strip[y * 16u + x] = scr_swap(!y ? SCR_FG : x == 1u || x == 14u || (y == 15u && x && x < 15u) ? SCR_SOFT : x && x < 15u && y > 7u ? SCR_RGB(49u, 212u, 21u) : x > 9u && x < 14u && !(y & 1u) ? SCR_SOFT : SCR_BG);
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
    scr_drop(0, 0);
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
        scr_drop(scr_shown, px);
        scr_shown = px;
        for (; scr_lit < SCR_TUBES && scr_lit * SCR_BAR_W < px * SCR_TUBES; scr_lit++)
            scr_tube(scr_lit, 1);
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
