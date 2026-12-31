/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH's granular engine, in the place of the pads: short grains cut from eight dark textures in flash (samples/textures), or from the
 * loop that is playing. A note of a chord is a voice, which only holds an envelope and sends out grains; what sounds are the grains, a pool
 * of GR_N, so the cost has a ceiling whatever is played.
 *   Every sound the sequence makes throws its dice (gr_dice): where in the texture, how long the grains, which octave, how thick, even another
 * texture. SCATTER is how far from the preset the dice may go. A sound's dice are its own, so a loop comes round the same; MUTATE is how
 * often one is thrown again, as it comes: at 0 the loop stays as it is now, at 100 it never repeats. (The idea of a sequence that drifts and
 * can be held is the Turing machine's, by Music Thing Modular; EXS/MT4 by Exsiderurgica has it for its engines. No code of either is here.) */
#define GR_N 14                                  /* grains at once */
#define GR_CTL 32                                /* samples between two looks at the voices */
#define TX_LOOP NTEX                             /* the source that is the loop in memory */
#define TX_NONE 255

typedef struct {
    const char *name;
    uint8_t a, b, mix;                       /* two textures, and how many grains in a hundred are the second's */
    uint8_t div, perc;                       /* div: grains in time, so many a sixteenth (0: free); perc: struck, instead of swelling */
    uint8_t oct;                             /* grains in a hundred that go an octave up */
    float ms, over;                          /* a grain's length; how many sound at once */
    float pos, spray, scan;                  /* where in the texture, how far around it, and how fast that moves (textures a second) */
    float det, wide, att, rel, tone, vib, trem, hz, gain;      /* det: semitones */
} preset_t;
#define ATT 0.00009f
#define REL 0.00006f
enum { TX_HUM, TX_IRON, TX_CHOIR, TX_GLASS, TX_GROWL, TX_STATIC, TX_MACHINE, TX_GEIGER };
static const preset_t PRE[] = {
    /* name          a          b         mix div perc oct  ms    over  pos   spray scan   det    wide  att      rel      tone  vib     trem   Hz     gain */
    {"REACTOR",     TX_HUM,    TX_GROWL,  25, 0, 0,  8, 320.f, 7.0f, 0.10f, 0.25f, 0.030f, 0.10f, 0.9f, 0.00005f, 0.00003f, 0.35f, 0.003f, 0.0f,  0.20f, 1.74f},
    {"FALLOUT",     TX_CHOIR,  TX_STATIC, 18, 0, 0, 14, 380.f, 7.0f, 0.30f, 0.40f, 0.020f, 0.12f, 1.0f, 0.00003f, 0.00003f, 0.60f, 0.004f, 0.0f,  0.30f, 2.27f},
    {"HALF-LIFE",   TX_IRON,   TX_HUM,    35, 0, 0, 10, 260.f, 6.0f, 0.50f, 0.50f, 0.050f, 0.08f, 1.0f, 0.00005f, 0.00003f, 0.55f, 0.000f, 0.30f, 0.12f, 3.08f},
    {"CONTROL ROD", TX_GLASS,  TX_IRON,   30, 0, 0, 22, 300.f, 6.0f, 0.20f, 0.60f, 0.020f, 0.06f, 1.0f, 0.00005f, 0.00003f, 0.70f, 0.000f, 0.0f,  0.30f, 1.61f},
    {"CORE",        TX_GROWL,  TX_GROWL,   0, 0, 0,  0, 240.f, 6.0f, 0.40f, 0.15f, 0.120f, 0.05f, 0.5f, 0.00008f, 0.00005f, 0.45f, 0.002f, 0.0f,  0.50f, 1.53f},
    {"BUNKER",      TX_IRON,   TX_GROWL,  40, 0, 0,  0, 420.f, 6.0f, 0.70f, 0.30f, 0.015f, 0.10f, 0.8f, 0.00004f, 0.00003f, 0.22f, 0.003f, 0.0f,  0.15f, 2.57f},
    {"SARCOPHAGUS", TX_CHOIR,  TX_HUM,    30, 0, 0,  4, 460.f, 7.0f, 0.60f, 0.30f, 0.010f, 0.14f, 1.0f, 0.00002f, 0.00002f, 0.30f, 0.005f, 0.20f, 0.08f, 3.43f},
    {"DECAY",       TX_GLASS,  TX_STATIC, 25, 0, 0, 30, 220.f, 5.0f, 0.50f, 0.90f, 0.040f, 0.10f, 1.0f, 0.00006f, 0.00002f, 0.80f, 0.000f, 0.25f, 0.20f, 2.89f},
    {"VENT",        TX_STATIC, TX_CHOIR,  25, 0, 0, 10, 180.f, 6.0f, 0.10f, 0.50f, 0.100f, 0.30f, 1.0f, 0.00005f, 0.00004f, 0.50f, 0.000f, 0.35f, 0.25f, 5.68f},
    {"TURBINE",     TX_MACHINE,TX_HUM,    30, 0, 0,  0, 140.f, 5.0f, 0.00f, 0.10f, 0.250f, 0.10f, 0.8f, 0.00007f, 0.00004f, 0.60f, 0.004f, 0.20f, 1.50f, 2.05f},
    /* in time with the song: pulses */
    {"GEIGER",      TX_GEIGER, TX_GLASS,  30, 2, 1, 25,  70.f, 2.0f, 0.50f, 1.00f, 0.000f, 0.20f, 1.0f, 0.00100f, 0.00015f, 1.10f, 0.000f, 0.0f,  0.30f, 6.00f},
    {"ISOTOPE",     TX_GLASS,  TX_IRON,   40, 1, 1, 30, 160.f, 2.0f, 0.30f, 0.80f, 0.000f, 0.04f, 1.0f, 0.00100f, 0.00012f, 0.80f, 0.000f, 0.0f,  0.30f, 6.00f},
    {"HOT CELL",    TX_MACHINE,TX_GEIGER, 40, 2, 1, 10, 110.f, 2.0f, 0.50f, 1.00f, 0.000f, 0.30f, 1.0f, 0.00100f, 0.00015f, 0.80f, 0.000f, 0.0f,  0.30f, 6.00f},
    {"CENTRIFUGE",  TX_GROWL,  TX_IRON,   35, 4, 1, 12,  60.f, 2.0f, 0.50f, 0.30f, 0.100f, 0.05f, 0.7f, 0.00100f, 0.00012f, 0.60f, 0.000f, 0.0f,  0.30f, 5.89f},
    /* struck, and gone: stabs */
    {"ALPHA",       TX_GROWL,  TX_HUM,    50, 0, 0, 10, 130.f, 6.0f, 0.30f, 0.20f, 0.000f, 0.10f, 0.8f, 0.01000f, 0.00060f, 0.70f, 0.000f, 0.0f,  0.30f, 1.21f},
    {"GAMMA",       TX_IRON,   TX_GLASS,  40, 0, 0, 20, 150.f, 6.0f, 0.00f, 0.20f, 0.000f, 0.06f, 1.0f, 0.01000f, 0.00040f, 0.90f, 0.000f, 0.0f,  0.30f, 1.25f},
    {"GHOST TOWN",  TX_CHOIR,  TX_MACHINE,20, 0, 0, 12, 120.f, 6.0f, 0.40f, 0.30f, 0.000f, 0.12f, 1.0f, 0.00300f, 0.00030f, 0.60f, 0.000f, 0.0f,  0.30f, 1.40f},
    /* made of the loop that is playing, yours too */
    {"DEBRIS",      TX_LOOP,   TX_LOOP,    0, 0, 0, 15, 240.f, 5.0f, 0.00f, 1.00f, 0.000f, 0.20f, 1.0f, 0.00008f, 0.00004f, 0.55f, 0.000f, 0.0f,  0.30f, 2.32f},
    {"SHRAPNEL",    TX_LOOP,   TX_GEIGER, 20, 2, 1, 20,  80.f, 2.0f, 0.00f, 1.00f, 0.000f, 0.00f, 1.0f, 0.00100f, 0.00020f, 0.90f, 0.000f, 0.0f,  0.30f, 6.00f},
    {"BLACK RAIN",  TX_LOOP,   TX_CHOIR,  45, 0, 0,  0, 500.f, 6.0f, 0.00f, 0.60f, 0.020f, 0.15f, 1.0f, 0.00003f, 0.00002f, 0.25f, 0.004f, 0.25f, 0.10f, 4.07f},
};
#define NPRE ((uint32_t)(sizeof PRE / sizeof PRE[0]))
#define CUR_INST (st.pad)
static const uint8_t TX_ROOT[NTEX + 1] = {48, 48, 48, 60, 36, 0, 0, 0, 50};      /* the note each is on; 0: none, and a chord moves it a third as far */
static const float TX_G[NTEX + 1] = {1.0f, 1.05f, 1.0f, 1.05f, 0.75f, 1.65f, 1.4f, 1.8f, 1.1f};      /* and what brings them to one loudness */
static uint32_t pad_heal;                        /* how often their sum was not a number */
static volatile float pad_lvl;                   /* how loud they are now, for the picture */
static float lfo_pos, vib_mul = 1.0f;

/* ---- the dice ---- */
typedef struct { uint8_t tex, oct, div, perc; float pos, spray, ms, over, pan, scan; } dice_t;
static uint32_t gr_rs = 0x5EED1986u;             /* the grains' own luck: never the same */
static uint32_t gr_rnd(void) { gr_rs ^= gr_rs << 13; gr_rs ^= gr_rs >> 17; gr_rs ^= gr_rs << 5; return gr_rs; }
static float gr_u(void) { return (float)(gr_rnd() >> 8) * (1.0f / 16777216.0f); }
static float hs_u(uint32_t *h) { *h = *h * 1664525u + 1013904223u; uint32_t x = *h; x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 13; return (float)(x >> 8) * (1.0f / 16777216.0f); }
static dice_t gr_dice(uint32_t pad, uint32_t h)   /* h: the sound's own number. The same one, the same sound */
{
    const preset_t *p = &PRE[pad];
    const float s = (float)shape[SH_SCAT] * 0.01f;
    float r[9];
    for (int i = 0; i < 9; i++) r[i] = hs_u(&h);
    dice_t d = {TX_NONE, 0, p->div, p->perc, p->pos, p->spray, p->ms, p->over, 0.0f, p->scan};
    d.pos = FRAC(p->pos + 1.0f + (r[0] - 0.5f) * 2.0f * s);
    d.spray = p->spray * (1.0f - 0.6f * s * r[1]);
    d.ms *= fm_exp2f((r[2] - 0.5f) * 3.6f * s);
    d.over *= fm_exp2f((r[3] - 0.6f) * 1.6f * s);
    if (r[4] < 0.32f * s) d.oct = 1; else if (r[4] > 1.0f - 0.38f * s) d.oct = 2;       /* down, up */
    if (r[5] < 0.55f * s * s) d.tex = (uint8_t)(r[6] * (float)NTEX) % NTEX;              /* another texture altogether */
    if (r[7] < 0.35f * s * s) { static const uint8_t D[4] = {1, 2, 3, 4}; d.div = D[(uint32_t)(r[7] * 9000.0f) & 3u]; d.perc = 1; if (d.ms > 150.0f) d.ms = 150.0f; }     /* a stutter */
    d.pan = (r[8] - 0.5f) * 1.6f * s;
    d.scan = p->scan * (1.0f + (r[1] - 0.5f) * 4.0f * s);
    return d;
}

/* ---- a voice: a note held ---- */
typedef struct {
    uint8_t on, gate, pn;                        /* pn, nt: the preset and the note it was struck as */
    int8_t nt, up;                               /* up: octaves from there to where it sounds, in semitones */
    float env, att, rel, rel0;
    int32_t due; uint32_t idx, age;
    dice_t d;
} voice_t;
static voice_t vo[NVOICES];
typedef struct {
    uint8_t on, v, perc; int8_t back;
    const uint8_t *d; uint32_t pos, len;         /* a texture; 0: the loop in memory */
    int32_t pred, idx;
    float ph, inc, a, b, w, dw, l, r, g, dg, amp;
} grain_t;
static grain_t grain[GR_N];
static uint8_t gact[GR_N], nact;                 /* the grains that sound */
static int16_t gr_step[89];                      /* the decoder's steps, in RAM beside the code */
static uint8_t v_new;                            /* the chord changed: look at once */
static float att_mul = 1.0f, rel_mul = 1.0f;

static void gr_spawn(int vi, float spb)
{
    voice_t *v = &vo[vi];
    const preset_t *p = &PRE[v->pn];
    int k = 0;
    const int most = guard >= 2 ? GR_N / 2 : GR_N;
    while (k < most && grain[k].on) k++;
    if (k == most) return;                       /* all of them sound: this one is not missed */
    grain_t *g = &grain[k];
    uint32_t tx = v->d.tex != TX_NONE ? v->d.tex : (gr_rnd() >> 7) % 100u < p->mix ? p->b : p->a;
    if (tx > TX_LOOP || (tx == TX_LOOP && brk_len < 4096u)) tx = TX_HUM;
    float ms = v->d.ms * fm_exp2f(((float)shape[SH_SIZE] - 50.0f) * 0.05f);
    if (v->d.div) ms = fm_clampf(ms, 8.0f, 4000.0f * spb / SR / (float)v->d.div);
    ms = fm_clampf(ms, 8.0f, 1500.0f);
    float semi = (float)(v->nt + v->up + 12 * st.oct - (TX_ROOT[tx] ? TX_ROOT[tx] : 55));
    if (!TX_ROOT[tx]) semi *= 0.33f;
    if ((gr_rnd() >> 9) % 100u < p->oct) semi += 12.0f;
    semi += (gr_u() - 0.5f) * 2.0f * p->det * (0.5f + 0.017f * (float)st.motion);
    float inc = fm_exp2f(semi / 12.0f) * (tx == TX_LOOP ? 1.0f : 0.5f);
    while (inc > 2.6f) inc *= 0.5f;              /* as far up as it is worth reading */
    const float at = FRAC(v->d.pos + 2.0f + v->d.scan * (float)v->age * (1.0f / SR) + (gr_u() - 0.5f) * v->d.spray);
    memset(g, 0, sizeof *g);
    g->v = (uint8_t)vi; g->inc = inc; g->perc = v->d.perc;
    if (tx == TX_LOOP) {
        g->len = brk_len; g->pos = (uint32_t)(at * (float)g->len);
        if (v->d.div) g->pos = (uint32_t)(at * 16.0f) * (g->len / 16u) + 36u;       /* struck: from where a hit is */
        if (g->pos >= g->len) g->pos = 0;
        g->back = !v->d.perc && (gr_rnd() >> 11) % 100u < 30u ? -1 : 1;
        g->b = (float)brk_pcm[g->pos] * (1.0f / 32768.0f);
    } else {
        const uint32_t bl = (uint32_t)(at * (float)(TEX_LEN / TEX_BLOCK)) % (TEX_LEN / TEX_BLOCK);
        const uint8_t *h = TEX[tx].h + 3u * bl;
        g->d = TEX[tx].d; g->len = TEX_LEN; g->pos = bl * TEX_BLOCK;
        g->pred = (int16_t)((uint32_t)h[0] | (uint32_t)h[1] << 8); g->idx = h[2];
        g->b = (float)g->pred * (1.0f / 32768.0f);
    }
    g->a = g->b;
    g->dw = 1000.0f / (ms * SR);
    const float pan = fm_clampf(v->d.pan + (gr_u() - 0.5f) * 1.7f * p->wide, -0.9f, 0.9f);
    g->l = 1.0f - pan; g->r = 1.0f + pan;
    g->amp = p->gain * TX_G[tx] * (v->d.perc ? 1.15f : 0.62f);
    g->g = g->amp * v->env;
    g->on = 1;
}
/* every GR_CTL samples: the envelopes, who sends a grain now, how each grain's level moves until the next look */
static void v_list(float spb)
{
    int gates = 0;
    for (int i = 0; i < NVOICES; i++) gates += vo[i].on && vo[i].gate;
    for (int i = 0; i < NVOICES; i++) {
        voice_t *v = &vo[i];
        if (!v->on) continue;
        if (guard >= 1 && !v->gate && v->rel < 0.004f) v->rel = 0.004f;      /* the tails: short, the reverb has them */
        if (v->gate) v->rel = v->rel0 * rel_mul;
        const float way = fm_clampf((v->gate ? fm_clampf(v->att * att_mul, 0.0f, 0.02f) : v->rel) * (float)GR_CTL, 0.0f, 1.0f);
        v->env += ((v->gate ? 1.0f : 0.0f) - v->env) * way;
        if (!v->gate && v->env < 0.005f) { v->on = 0; continue; }
        v->age += GR_CTL;
        const float dens = fm_exp2f(((float)shape[SH_DENS] - 50.0f) * 0.04f);
        if (v->d.div) {                          /* in time: the notes take turns, DENSITY how many places are taken */
            const uint32_t dv = v->d.div;
            const uint32_t n = st.playing ? (uint32_t)(song >> 32) * dv + (((uint32_t)song >> 16) * dv >> 16) : (uint32_t)((float)v->age / spb * (float)dv);
            if (n != v->idx) { const int first = v->idx == ~0u; v->idx = n; if (first || gr_u() * (float)(gates > 0 ? gates : 1) < 1.1f * dens) gr_spawn(i, spb); }
        } else if ((v->due -= GR_CTL) <= 0) {
            const float ms = fm_clampf(v->d.ms * fm_exp2f(((float)shape[SH_SIZE] - 50.0f) * 0.05f), 8.0f, 1500.0f), n = (float)(gates > 0 && v->gate ? gates : 3);
            float over = fm_clampf(v->d.over * dens, 0.4f, (float)GR_N - 1.0f) / n;
            gr_spawn(i, spb);
            v->due = (int32_t)(ms * 0.001f * SR / over * (0.6f + 0.8f * gr_u()));
        }
    }
    int n = 0;
    for (int k = 0; k < GR_N; k++) {
        grain_t *g = &grain[k];
        if (!g->on) continue;
        if (g->w >= 1.0f) { g->on = 0; continue; }
        const voice_t *v = &vo[g->v];
        g->dg = (g->amp * (v->on ? v->env : 0.0f) - g->g) * (1.0f / (float)GR_CTL);
        gact[n++] = (uint8_t)k;
    }
    nact = (uint8_t)n;
}
/* the grains' sum, from RAM: out of the way of the flash cache's misses. It calls nothing */
static PLAT_RAM_CODE void v_sum(float vib, float *out)
{
    float pl = 0.0f, pr = 0.0f;
    for (uint32_t k = 0; k < nact; k++) {
        grain_t *g = &grain[gact[k]];
        float w = g->w;
        if (w >= 1.0f) continue;
        g->w = w + g->dw;
        float ph = g->ph + g->inc * vib;
        while (ph >= 1.0f) {
            ph -= 1.0f;
            g->a = g->b;
            uint32_t p = g->pos;
            if (g->d) {                          /* IMA ADPCM, as ad_next: the texture is a ring and the decoder comes round to where it was */
                const uint32_t c = g->d[p >> 1] >> (4u * (p & 1u)) & 15u;
                const int32_t s = gr_step[g->idx];
                int32_t df = s >> 3;
                if (c & 4u) df += s;
                if (c & 2u) df += s >> 1;
                if (c & 1u) df += s >> 2;
                int32_t x = c & 8u ? g->pred - df : g->pred + df;
                x = x < -32768 ? -32768 : x > 32767 ? 32767 : x;
                int32_t i = g->idx + ((c & 7u) < 4u ? -1 : (int32_t)((c & 7u) - 3u) * 2);
                g->idx = i < 0 ? 0 : i > 88 ? 88 : i;
                g->pred = x;
                g->b = (float)x * (1.0f / 32768.0f);
                if (++p >= g->len) p = 0;
            } else {
                if (g->back < 0) p = p ? p - 1u : g->len - 1u; else if (++p >= g->len) p = 0;
                g->b = (float)brk_pcm[p] * (1.0f / 32768.0f);
            }
            g->pos = p;
        }
        g->ph = ph;
        float e;
        const float q = 1.0f - w;
        if (g->perc) { e = w * 40.0f; if (e > 1.0f) e = 1.0f; e *= q * q * q; }
        else { e = 4.0f * w * q; e *= e; }
        const float a = g->g;
        g->g = a + g->dg;
        const float s = (g->a + (g->b - g->a) * ph) * e * a;
        pl += s * g->l; pr += s * g->r;
    }
    out[0] = pl; out[1] = pr;
}
static void gr_quiet(void) { for (int i = 0; i < NVOICES; i++) vo[i].on = 0; for (int i = 0; i < GR_N; i++) grain[i].on = 0; nact = 0; }
