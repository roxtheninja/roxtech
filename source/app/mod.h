/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH: the envelope and the movement (LFO) of LOOPS, BASS and DRUMS, as the grains have theirs. Included by engine.h before
 * the engines' voices. Everything at rest costs nothing. */
enum { LF_WOB, LF_TREM, LF_RATE, LF_SWEEP, NLF };
enum { MB_BREAK, MB_BASS, MB_DRUM, NMB };
static volatile uint8_t lfm[NMB][NLF] = {{0, 0, 50, 0}, {0, 0, 50, 0}, {0, 0, 50, 0}};
enum { EB_ATT, EB_DEC, EB_RATE, EB_PUMP, NEB };          /* the break's: attack, decay (100: none), how often it starts again, how much the kick ducks it */
static volatile uint8_t ebk[NEB] = {0, 100, 50, 0};
enum { ED_ATT, ED_DEC, ED_TUNE, ED_PUNCH, NED };         /* all the drums': 50 as each has it */
static volatile uint8_t edr[NED] = {0, 50, 50, 50};

static void mod_init(void)
{
    for (int i = 0; i < NMB; i++) { lfm[i][LF_WOB] = lfm[i][LF_TREM] = lfm[i][LF_SWEEP] = 0; lfm[i][LF_RATE] = 50; }
    ebk[EB_ATT] = 0; ebk[EB_DEC] = 100; ebk[EB_RATE] = 50; ebk[EB_PUMP] = 0;
    edr[ED_ATT] = 0; edr[ED_DEC] = edr[ED_TUNE] = edr[ED_PUNCH] = 50;
}

static float mod_wob[NMB] = {0.0f, 1.0f, 1.0f};          /* BREAK: samples to read behind; the others: a factor of the pitch */
static struct { float amp, amp_to, k, k_to, z[2][2], free; uint8_t rest; } mb[NMB] = {{.amp = 1.0f, .k = 1.0f, .rest = 1}, {.amp = 1.0f, .k = 1.0f, .rest = 1}, {.amp = 1.0f, .k = 1.0f, .rest = 1}};     /* rest: nothing to do */
static void mod_tick(float spb)                          /* every 32 samples */
{
    static uint32_t n;
    if (n++ & 31u) return;
    static const uint8_t SIXT[8] = {64, 32, 16, 8, 4, 3, 2, 1};
    for (int i = 0; i < NMB; i++) {
        const uint8_t *m = (const uint8_t *)lfm[i];
        if (!m[LF_WOB] && !m[LF_TREM] && !m[LF_SWEEP]) {       /* at rest, once it has settled */
            if (mb[i].rest) continue;
            const float w0 = i == MB_BREAK ? 0.0f : 1.0f;
            mb[i].amp_to = mb[i].k_to = 1.0f;
            mod_wob[i] += (w0 - mod_wob[i]) * 0.06f;
            if (fm_fabsf(mod_wob[i] - w0) < 0.0005f && mb[i].amp > 0.999f && mb[i].k > 0.985f) { mod_wob[i] = w0; mb[i].amp = mb[i].k = 1.0f; mb[i].rest = 1; }
            continue;
        }
        mb[i].rest = 0;
        const float per = (float)SIXT[m[LF_RATE] < 100 ? m[LF_RATE] * 8 / 100 : 7];
        if (st.playing) mb[i].free = FRAC((float)((uint32_t)(song >> 32) % 192u) / per + (float)(uint32_t)(song >> 8 & 0xFFFFFFu) / 16777216.0f / per);
        else mb[i].free = FRAC(mb[i].free + 32.0f / (per * spb));
        const float s = fm_sin_turns(mb[i].free), w = (float)m[LF_WOB] * 0.01f;
        mb[i].amp_to = 1.0f - (float)m[LF_TREM] * 0.009f * (0.5f + 0.5f * s);
        const float to = i == MB_BREAK ? fm_clampf(w * w * 0.03f * per * spb * 0.159f, 0.0f, 900.0f) * (1.0f + s) : fm_exp2f(w * w * 0.5f * s);
        mod_wob[i] += (to - mod_wob[i]) * (i == MB_BREAK ? 0.06f : 0.5f);
        mb[i].k_to = m[LF_SWEEP] ? fm_clampf(0.9f * fm_exp2f(-(float)m[LF_SWEEP] * 0.055f * (0.5f + 0.5f * s)), 0.01f, 0.9f) : 1.0f;
    }
}
static void mod_run(int i, float *l, float *r)
{
    if (mb[i].rest) return;
    mb[i].amp += (mb[i].amp_to - mb[i].amp) * 0.02f;
    mb[i].k += (mb[i].k_to - mb[i].k) * 0.02f;
    *l *= mb[i].amp; *r *= mb[i].amp;
    if (mb[i].k > 0.985f && mb[i].k_to >= 1.0f) { mb[i].z[0][0] = mb[i].z[0][1] = *l; mb[i].z[1][0] = mb[i].z[1][1] = *r; return; }
    float *x[2] = {l, r};
    for (int c = 0; c < 2; c++) {
        for (int n = 0; n < 2; n++) { mb[i].z[c][n] = flush(mb[i].z[c][n] + (*x[c] - mb[i].z[c][n]) * mb[i].k); *x[c] = mb[i].z[c][n]; }
    }
}
static float brk_env(float kick)                         /* the break's envelope, started again on every so many sixteenths */
{
    static float a = 1.0f, d = 1.0f, g = 1.0f, kd = 1.0f, ka = 1.0f, ke;
    static int32_t seen = -1;
    static uint32_t n;
    if (!ebk[EB_ATT] && ebk[EB_DEC] >= 100 && !ebk[EB_PUMP] && g > 0.9995f) { ke = 0.0f; return 1.0f; }
    ke += (fm_fabsf(kick) - ke) * (fm_fabsf(kick) > ke ? 0.02f : 0.0006f);
    const float duck = 1.0f - fm_clampf(ke * (float)ebk[EB_PUMP] * 0.022f, 0.0f, 0.92f);
    if (!ebk[EB_ATT] && ebk[EB_DEC] >= 100) { a = d = 1.0f; g += (1.0f - g) * 0.05f; return g * duck; }
    if (!(n++ & 63u)) {
        kd = ebk[EB_DEC] >= 100 ? 1.0f : fm_expf(-1.0f / (SR * 0.012f * fm_exp2f((float)ebk[EB_DEC] * 0.065f)));
        ka = 1.0f - fm_expf(-1.0f / (SR * 0.001f * fm_exp2f((float)ebk[EB_ATT] * 0.075f)));
    }
    const uint32_t rt = ebk[EB_RATE], every = rt < 20 ? 1u : rt < 40 ? 2u : rt < 60 ? 4u : rt < 80 ? 8u : 16u;
    const int32_t at = (int32_t)((uint32_t)(song >> 32) / every);
    if (at != seen) { seen = at; d = 1.0f; a = ebk[EB_ATT] ? 0.0f : 1.0f; }
    a += (1.0f - a) * ka; d *= kd;
    g += (a * d - g) * 0.12f;                            /* no clicks */
    return g * duck;
}
