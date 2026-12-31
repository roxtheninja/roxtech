/* SPDX-License-Identifier: MPL-2.0 */
/* MemCard bass: four lines of your own (loops of up to 40 notes and 16 bars, as the pads' are) and four sounds. Included by engine.h before bass_frame. */
#define NBU 4
#define NBASSX (NBASSL + NBU)                    /* the factory lines, then yours */
#define BU_STEPS 32
#define BU_NONE 127
enum { BF_ACC = 1, BF_SLIDE = 2 };
#define BNOTE(k) ((int32_t)((k) & 255) - 24)      /* a note: semitones from the root of the key, -24..24 */
#define BFLAG(k) ((uint32_t)(k) >> 8 & 3u)
#define BKEY(n, f) (((n) + 24) | (int32_t)(f) << 8)
static ptk_t bul[NBU];
static volatile uint8_t bu_fix;                  /* a bit a line: it stays in the key instead of following the pads */
enum { BS_SUB, BS_ACID, BS_SQUARE, BS_REESE, NBS };
static const char *const BSN[NBS] = {"SUB", "ACID", "SQUARE", "REESE"};
static volatile uint8_t bs_snd;
static volatile uint8_t bs_seq = 1;              /* the line plays; 0: only the keys */
static volatile uint8_t bs_hfl;                  /* its flags */
static volatile int8_t bs_hand = BU_NONE;        /* the note held on the keys, as a line has it */
enum { BP_CUT, BP_RES, BP_ENV, BP_DEC, NBP };
static volatile uint8_t bs_p[NBP] = {45, 40, 50, 40};

static void bass_user_init(void)
{
    memset(bul, 0, sizeof bul);
    for (int i = 0; i < NBU; i++) bul[i].bars = 2;
    bu_fix = 15; bs_snd = BS_SUB; bs_seq = 1; bs_hand = BU_NONE;
    bs_p[BP_CUT] = 45; bs_p[BP_RES] = 40; bs_p[BP_ENV] = 50; bs_p[BP_DEC] = 40;
}
static int bu_empty(int i)
{
    for (int k = 0; k < PT_EV; k++) if (bul[i].e[k].len) return 0;
    return 1;
}

/* as they are saved: three bytes a note */
typedef struct { struct { uint8_t at, len, nf; } e[PT_EV]; uint8_t bars, org; } bsv_t;
static void bl_pack(bsv_t *o, const ptk_t *t)
{
    memset(o, 0, sizeof *o);
    for (int i = 0; i < PT_EV; i++) if (t->e[i].len) { o->e[i].at = t->e[i].at; o->e[i].len = t->e[i].len; o->e[i].nf = (uint8_t)((uint32_t)(t->e[i].key & 63) | BFLAG(t->e[i].key) << 6); }
    o->bars = t->bars; o->org = t->x[0];
}
static void bl_unpack(ptk_t *t, const bsv_t *o)
{
    memset(t, 0, sizeof *t);
    t->bars = o->bars == 1 || o->bars == 2 || o->bars == 4 || o->bars == 8 || o->bars == 16 ? o->bars : 2;
    t->x[0] = (uint8_t)(o->org % t->bars);
    for (int i = 0; i < PT_EV; i++) if ((o->e[i].nf & 63u) <= 48u) { t->e[i].at = o->e[i].at; t->e[i].len = o->e[i].len; t->e[i].key = (int32_t)(o->e[i].nf & 63u) | (int32_t)(o->e[i].nf >> 6) << 8; }
}
static inline float bs_blep(float t, float dt)
{
    if (t < dt) { float x = t / dt; return x + x - x * x - 1.0f; }
    if (t > 1.0f - dt) { float x = (t - 1.0f) / dt; return x * x + x + x + 1.0f; }
    return 0.0f;
}
static inline float bs_saw(float t, float dt) { return 2.0f * t - 1.0f - bs_blep(t, dt); }

static float bs_osc(float inc, int hit, int acc)  /* the three sounds with a filter; hit: a new note (not a slide) */
{
    static float p1, p2, sub, fe, a1, a2, a3, s1, s2, kd = 0.999f, amp = 0.8f;
    static uint32_t tick;
    static int was = -1;
    const int snd = bs_snd;
    if (hit) { fe = acc ? 1.4f : 1.0f; tick = 0; p1 = 0.97f; p2 = 0.4f; sub = 0.0f; }      /* every note begins the same way: on its sixteenth, not when its wave comes round */
    if (was != snd) { was = snd; s1 = s2 = 0.0f; tick = 0; }
    const float f = snd == BS_ACID ? 2.0f * inc : inc;                         /* ACID an octave up, where a small speaker hears it */
    if (!(tick++ & 15u)) {
        kd = fm_expf(-16.0f / (SR * 0.04f * fm_exp2f((float)bs_p[BP_DEC] * 0.045f)));
        float hz = 70.0f * fm_exp2f((float)bs_p[BP_CUT] * 0.062f + fe * (float)bs_p[BP_ENV] * 0.042f);
        float g = fm_tanf(3.14159265f * fm_clampf(hz, 40.0f, 9000.0f) / SR), r = 1.9f - (float)bs_p[BP_RES] * (acc ? 0.0180f : 0.0174f);
        a1 = 1.0f / (1.0f + g * (g + r)); a2 = g * a1; a3 = g * a2;
        fe *= kd;
        amp += ((acc ? 1.15f : 0.8f) - amp) * 0.3f;
    }
    p1 = FRAC(p1 + f);
    float x;
    if (snd == BS_REESE) {
        const float d2 = f * 1.013f;
        p2 = FRAC(p2 + d2); sub = FRAC(sub + f);
        x = 0.55f * (bs_saw(p1, f) + bs_saw(p2, d2)) + 0.4f * fm_sin_turns(sub);
    } else if (snd == BS_SQUARE) {
        float q = FRAC(p1 + 0.5f);
        x = 0.5f * (bs_saw(p1, f) - bs_saw(q, f)) * 1.1f;
    } else x = bs_saw(p1, f) * 0.95f;
    float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
    s1 = flush(2.0f * v1 - s1); s2 = flush(2.0f * v2 - s2);
    x = v2 * 1.6f * amp;
    return x / (1.0f + 0.35f * fm_fabsf(x)) * 1.35f;
}
