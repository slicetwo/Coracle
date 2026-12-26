/* SPDX-License-Identifier: GPL-3.0-only */
/* ((Coracle 1.4.8) LOGIC: ported from Ravel's LOGIC (github.com/De-Pattern/Ravel_FM1, rv_synth.c, GPL-3.0-only),
 * its floats made fixed point (Q15 signals, 32-bit phases).
 *
 * Oscillators from function blocks, after Kurzweil's VAST (whose FUNs compute a function of two inputs) and E-mu's
 * patch-cord functions. Three sources: A on the note, B and C at a RATIO of it (B DRIFT pulls B off its ratio, so the
 * pattern slowly turns). OP 1 combines A and B, OP 2 that result with C (OP2 AMT blends it in): arithmetic (A+B, A*B,
 * MIN, MAX, DIFF), bit logic on BITS-bit words (AND, OR, XOR, NAND), a comparator (A>B), GATE (A where B is high),
 * QUANT (A in steps B sets), MOD (A wrapped by B), SIN A+B, and A(B) (A's wave read at B). Run at twice the rate and
 * smoothed (SMOOTH) to tame the edges; DRY A blends the plain A back. Then GRAIN: pitch-synchronous grains of the
 * voice's own last moments (23 ms), GRAIN long (short: pulsar-like gaps; long: overlapping clouds), SPRAY scattered
 * and G PITCH transposed.
 *
 * Voice state: ph[0..2] A B C's phases, s[0] the smoothing, s[1] the noise, s[2] s[3] a DC blocker; the grains' memory in the part's area
 * (lg_voice_t, engines.c): a heavy track's only (eng_allowed), LG_POLY voices */
#define LG_BUF 1024u
#define LG_POLY 4u
#define LG_NG 4u
typedef struct {
    int16_t buf[LG_BUF];         /* the voice's last 23 ms */
    uint32_t gpos[LG_NG];        /* each grain's read position, Q16 samples (masked to the buffer) */
    uint32_t ginc[LG_NG];        /* .. its step, Q16 (G PITCH) */
    uint32_t gt[LG_NG], gdt[LG_NG];   /* .. its place in its window, Q16 (0 .. 65536), its step */
    uint16_t w;                  /* the write position */
    uint8_t gon;                 /* a grain sounding: bit k */
    uint8_t pad;
} lg_voice_t;

static const char *const N_LG_WAVE[] = {"SAW", "TRI", "SQUARE", "SINE", "PULSE", "NOISE"};
enum { LW_SAW, LW_TRI, LW_SQR, LW_SINE, LW_PULSE, LW_NOISE, LW_N };
static const char *const N_LG_RATIO[] = {"1/4", "1/3", "1/2", "2/3", "3/4", "1",  "5/4", "4/3", "3/2", "5/3",
                                         "2",   "5/2", "3",   "4",   "5",   "6",  "7",   "8",   "11",  "16"};
static const uint32_t LG_RATIO_Q16[] = {16384,  21845,  32768,  43691,  49152,  65536,  81920,  87381,  98304,  109227,
                                        131072, 163840, 196608, 262144, 327680, 393216, 458752, 524288, 720896, 1048576};
_Static_assert(NELEM(N_LG_RATIO) == NELEM(LG_RATIO_Q16), "a name a ratio");
static const char *const N_LG_OP[] = {"A+B", "A*B", "MIN", "MAX", "AND", "OR",   "XOR", "NAND",
                                      "A>B", "GATE", "DIFF", "QUANT", "MOD", "SIN A+B", "A(B)"};
enum { LO_ADD, LO_MULT, LO_MIN, LO_MAX, LO_AND, LO_OR, LO_XOR, LO_NAND, LO_COMP, LO_GATE, LO_DIFF, LO_QUANT, LO_MOD,
       LO_SINE, LO_AB, LO_N };
_Static_assert(NELEM(N_LG_OP) == LO_N && NELEM(N_LG_WAVE) == LW_N, "a name each");

static lg_voice_t *lg_voice_of(track_t *t, voice_t *v)
{
    uint32_t i;
    if (t < &trk[0] || t >= &trk[NHEAVY])               /* (a light track: none, silent: eng_allowed offers it none) */
        return 0;
    i = (uint32_t)(v - t->v);
    return i < LG_POLY ? &((lg_voice_t *)eng_part(t))[i] : 0;
}

static inline uint32_t lg_rand(int32_t *ns)             /* xorshift32 */
{
    uint32_t x = (uint32_t)*ns;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *ns = (int32_t)x;
    return x;
}

/* a source at phase ph, Q15 (+-32767) */
static inline int32_t lg_src(uint32_t wv, uint32_t ph, uint32_t pw, int32_t *ns)
{
    int32_t u = (int32_t)(ph >> 16);
    switch (wv) {
    case LW_TRI: return clamp(u < 32768 ? 2 * u - 32768 : 98304 - 2 * u, -32767, 32767);
    case LW_SQR: return ph < 0x80000000u ? 32767 : -32767;
    case LW_SINE: return sine_i(ph);
    case LW_PULSE: return ph < pw ? 32767 : -32767;
    case LW_NOISE: return (int32_t)lg_rand(ns) >> 16;
    default: return u - 32768;
    }
}

typedef struct {
    int32_t top, kq;             /* BITS: the word's top (2^BITS - 1), its scale back to Q15 (Q8: 65536 * 256 / top) */
    uint32_t wa, pw;             /* A's wave (A(B)), PULSE's width */
} lg_k_t;

static inline int32_t lg_op(uint32_t op, int32_t x, int32_t y, const lg_k_t *k, int32_t *ns)
{
    switch (op) {
    case LO_ADD: return (x + y) >> 1;
    case LO_MULT: return (x * y) >> 15;
    case LO_MIN: return x < y ? x : y;
    case LO_MAX: return x > y ? x : y;
    case LO_AND: case LO_OR: case LO_XOR: case LO_NAND: {
        int32_t ux = ((x + 32768) * k->top + 32768) >> 16, uy = ((y + 32768) * k->top + 32768) >> 16, r;
        r = op == LO_AND ? (ux & uy) : op == LO_OR ? (ux | uy) : op == LO_XOR ? (ux ^ uy) : ~(ux & uy) & k->top;
        return clamp(((r * k->kq) >> 8) - 32768, -32767, 32767);
    }
    case LO_COMP: return x > y ? 32767 : -32767;
    case LO_GATE: return y > 0 ? x : 0;
    case LO_DIFF: return clamp(__builtin_abs(x - y) - 32768, -32767, 32767);
    case LO_QUANT: {                                   /* A in 1 .. 2^BITS steps, as B sets */
        int32_t st = 1 + (((y + 32768) * k->top) >> 16), q = (x * st + 16384) >> 15;
        return clamp(q * 32768 / st, -32767, 32767);
    }
    case LO_MOD: {                                     /* A wrapped by 0.1 .. 2 (Q15: 1.0 = 32768), B setting it */
        int32_t m = 3277 + (int32_t)(((uint32_t)clamp(y + 32768, 0, 65535) * 62259u) >> 16), u = clamp(x + 32768, 0, 65535);
        return clamp((int32_t)(((uint32_t)(u % m) << 16) / (uint32_t)m) - 32768, -32767, 32767);
    }
    case LO_SINE: return sine_i((uint32_t)((x + y) >> 1) << 17);
    default: return lg_src(k->wa, (uint32_t)(y + 32768) << 16, k->pw, ns);   /* A(B): A's wave read at B */
    }
}

static void logic_note_on(track_t *t, voice_t *v)
{
    lg_voice_t *L = lg_voice_of(t, v);
    v->ph[0] = v->ph[1] = v->ph[2] = 0;               /* (the pattern starts the same each note) */
    v->s[0] = 0;
    if (!v->s[1])
        v->s[1] = 0x1D872B41 + (int32_t)v->age * 2654435 + 1;
    if (L) {
        uint32_t i;
        for (i = 0; i < LG_BUF; i++)
            L->buf[i] = 0;
        L->gon = 0;
    }
}

static void logic_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    lg_voice_t *L = lg_voice_of(t, v);
    uint32_t wa = (uint32_t)p[P_E0] % LW_N, wb = (uint32_t)p[P_E2] % LW_N, wc = (uint32_t)p[P_E5] % LW_N;
    uint32_t op1 = (uint32_t)p[P_E3] % LO_N, op2 = (uint32_t)p[P_E6] % LO_N, i, s, g;
    int32_t bits = clamp(p[P_X0], 1, 12), amt2 = p[P_E7] * 258, dry = p[P_X3] * 258;   /* (Q15) */
    int32_t sm = 32768 - p[P_X4] * 250, grain = p[P_X5] * 258, spray = p[P_X6] * 258;   /* SMOOTH: 1 .. 0.03 */
    int32_t gmix = clamp(grain * 3, 0, 32768), lp = v->s[0], ns = v->s[1] ? v->s[1] : 1, dx = v->s[2], dy = v->s[3];
    uint32_t dt = m->inc >> 1, a0 = v->ph[0], b0 = v->ph[1], c0 = v->ph[2];   /* (half a sample's step: twice the rate) */
    uint32_t rb = LG_RATIO_Q16[(uint32_t)p[P_E1] % NELEM(LG_RATIO_Q16)], dtb, dtc, per, len, ginc;
    lg_k_t k;
    if (!L)
        return;                                        /* (a light track: silent) */
    k.top = (1 << bits) - 1;
    k.kq = (65536 << 8) / k.top;
    k.wa = wa;
    k.pw = (uint32_t)(0.05 * 4294967296.0) + (uint32_t)p[P_X1] * (uint32_t)(0.9 * 4294967296.0 / 127.0);
    if (dt > (uint32_t)(0.24 * 4294967296.0))
        dt = (uint32_t)(0.24 * 4294967296.0);
    rb += (uint32_t)(((uint64_t)rb * (uint32_t)(p[P_X2] * 9)) >> 16);   /* B DRIFT: up to 30 cents off */
    dtb = (uint32_t)(((uint64_t)dt * rb) >> 16);
    dtc = (uint32_t)(((uint64_t)dt * LG_RATIO_Q16[(uint32_t)p[P_E4] % NELEM(LG_RATIO_Q16)]) >> 16);
    /* the grains: a period, a grain's length (0.15 .. 4 periods, 0.5 .. 20 ms), its pitch (Q16) */
    per = 0xFFFFFFFFu / (m->inc > 1947894u ? m->inc : 1947894u);   /* (samples; the note at 20 Hz or above) */
    len = (uint32_t)clamp((int32_t)((per * (uint32_t)(4915 + p[P_X5] * 993)) >> 15), 22, 882);
    ginc = pow2_q16(clamp(p[P_X7], -24, 24) * 16);
    for (i = 0; i < n; i++) {
        int32_t acc = 0, y;
        int wrapped = 0;
        for (s = 0; s < 2u; s++) {
            int32_t a, b, r;
            uint32_t pa = a0;
            a0 += dt;
            wrapped |= a0 < pa;
            b0 += dtb;
            c0 += dtc;
            a = lg_src(wa, a0, k.pw, &ns);
            b = lg_src(wb, b0, k.pw, &ns);
            r = lg_op(op1, a, b, &k, &ns);
            if (amt2) {
                int32_t c = lg_src(wc, c0, k.pw, &ns);
                r = clamp(r + (((lg_op(op2, r, c, &k, &ns) - r) * amt2) >> 15), -32767, 32767);
            }
            acc += r + (((a - r) * dry) >> 15);
        }
        lp += (int32_t)(((int64_t)((acc >> 1) - lp) * sm) >> 15);
        y = lp;
        L->buf[L->w] = (int16_t)clamp(y, -32000, 32000);
        L->w = (uint16_t)((L->w + 1u) & (LG_BUF - 1u));
        if (grain) {
            int32_t gsum = 0;
            if (wrapped && L->gon != (1u << LG_NG) - 1u) {   /* a grain a period, the voice's last moments */
                int32_t room = (int32_t)(LG_BUF - 8u) - (int32_t)(((uint64_t)len * ginc) >> 16), back = (int32_t)per;
                for (g = 0; (L->gon >> g) & 1u; g++)
                    ;
                if (room < 4)
                    room = 4;
                if (back > room)
                    back = room;
                back += (int32_t)(((int64_t)((spray * (int32_t)(lg_rand(&ns) >> 17)) >> 15) * (room - back)) >> 15);
                back = clamp(back, 4, (int32_t)LG_BUF - 8);
                L->gpos[g] = (((uint32_t)L->w - (uint32_t)back) & (LG_BUF - 1u)) << 16;
                L->gt[g] = 0;
                L->gdt[g] = 65536u / len;
                L->ginc[g] = ginc;
                L->gon |= (uint8_t)(1u << g);
            }
            for (g = 0; g < LG_NG; g++) {
                uint32_t q, fr, t16;
                int32_t a, b, wdw;
                if (!((L->gon >> g) & 1u))
                    continue;
                q = L->gpos[g] >> 16;
                fr = (L->gpos[g] >> 1) & 0x7FFFu;
                a = L->buf[q & (LG_BUF - 1u)];
                b = L->buf[(q + 1u) & (LG_BUF - 1u)];
                t16 = L->gt[g];
                wdw = (int32_t)((t16 * (65536u - t16)) >> 15);   /* 4 t (1 - t), Q15 */
                gsum += ((a + (((b - a) * (int32_t)fr) >> 15)) * wdw) >> 15;
                L->gpos[g] = (L->gpos[g] + L->ginc[g]) & ((LG_BUF << 16) - 1u);
                L->gt[g] = t16 + L->gdt[g];
                if (L->gt[g] >= 65536u)
                    L->gon &= (uint8_t)~(1u << g);
            }
            y += (int32_t)(((int64_t)(((gsum * 1229) >> 10) - y) * gmix) >> 15);   /* (the grains at 1.2) */
        }
        y = clamp(y, -65535, 65535);
        dy = clamp(y - dx + ((dy * 32604) >> 15), -65535, 65535);   /* (a DC blocker: DIFF, MOD, A>B have their offsets) */
        dx = y;
        out[i] += voice_amp(clamp(dy, -65535, 65535), m, i);
    }
    v->s[2] = dx;
    v->s[3] = dy;
    v->ph[0] = a0;
    v->ph[1] = b0;
    v->ph[2] = c0;
    v->s[0] = lp;
    v->s[1] = ns;
}

/* {A WAVE, B RATIO, B WAVE, OP 1, C RATIO, C WAVE, OP 2, OP2 AMT}, XV(BITS, PW, B DRIFT, DRY A, SMOOTH, GRAIN, G SPRAY,
 * G PITCH); Ravel's four, their filters on the FILTER page, and more */
#define LG_FLT(ty, cu, re) {P_VFMODE, 1}, {P_VFTYPE, ty}, {P_VFCUT, cu}, {P_VFRES, re}
static const preset_t LOGIC_PRESETS[] = {
    {"LOGIC XOR", {LW_SAW, 8, LW_TRI, LO_XOR, 2, LW_TRI, LO_MULT, 0}, {0, 70, 80, 30}, 20, 0, FX(0, 0, 0, 0),
     MORE(LG_FLT(1, 96, 30)), TAG(PT_LEAD), XV(6, 64, 0, 0, 40, 0, 20, 0)},
    {"COMPARATOR", {LW_SINE, 5, LW_TRI, LO_COMP, 2, LW_TRI, LO_MULT, 0}, {30, 64, 110, 70}, 0, 0, FX(0, 0, 0, 40),
     MORE(LG_FLT(0, 90, 20)), TAG(PT_PAD), XV(6, 64, 40, 0, 50, 0, 20, 0)},
    {"GRAIN VOX", {LW_SAW, 10, LW_SINE, LO_MULT, 2, LW_TRI, LO_MULT, 0}, {40, 64, 110, 70}, 0, 0, FX(0, 0, 0, 60),
     MORE(LG_FLT(2, 50, 50)), TAG(PT_PAD), XV(6, 64, 0, 0, 30, 60, 30, 12)},
    {"BIT CRUNCH", {LW_SAW, 16, LW_SAW, LO_NAND, 2, LW_TRI, LO_MOD, 60}, {0, 50, 90, 20}, 30, 1, FX(0, 0, 0, 0),
     MORE(LG_FLT(6, 80, 50)), TAG(PT_BASS), XV(3, 64, 0, 0, 20, 0, 20, 0)},
    {"AND BELLS", {LW_SINE, 13, LW_SINE, LO_AND, 18, LW_SINE, LO_ADD, 40}, {0, 60, 0, 60}, 0, 0, FX(0, 10, 30, 50),
     TAG(PT_KEYS), XV(5, 64, 10, 20, 50, 0, 20, 0)},
    {"PWM GATE", {LW_PULSE, 10, LW_SQR, LO_GATE, 5, LW_TRI, LO_MIN, 0}, {0, 64, 100, 40}, 0, 1, FX(0, 0, 0, 0),
     MORE({P_LD_SHP, 30}, {P_LRATE, 40}), TAG(PT_LEAD), XV(6, 30, 0, 30, 50, 0, 20, 0)},
    {"QUANT STAIRS", {LW_SINE, 5, LW_SAW, LO_QUANT, 2, LW_TRI, LO_MULT, 0}, {0, 70, 80, 30}, 0, 1, FX(0, 0, 20, 20),
     TAG(PT_BASS), XV(3, 64, 0, 0, 25, 0, 20, 0)},
    {"FOLD MOD", {LW_TRI, 12, LW_SINE, LO_MOD, 7, LW_SINE, LO_SINE, 50}, {0, 80, 60, 40}, 0, 0, FX(0, 0, 20, 30),
     TAG(PT_PLUCK), XV(6, 64, 20, 0, 40, 0, 20, 0)},
    {"NOISE CLOCK", {LW_SQR, 19, LW_NOISE, LO_AB, 0, LW_TRI, LO_XOR, 40}, {0, 40, 0, 20}, 0, 0, FX(0, 0, 30, 30),
     TAG(PT_FX), XV(4, 64, 0, 0, 60, 0, 20, 0)},
    {"PULSAR", {LW_SAW, 10, LW_TRI, LO_XOR, 2, LW_TRI, LO_MULT, 0}, {10, 64, 110, 80}, 0, 0, FX(0, 20, 40, 60),
     TAG(PT_PAD), XV(6, 64, 30, 0, 30, 25, 60, -12)},
    {"OCTAVE CLOUD", {LW_SAW, 8, LW_SINE, LO_DIFF, 10, LW_TRI, LO_ADD, 30}, {60, 64, 110, 90}, 0, 0, FX(0, 40, 30, 80),
     TAG(PT_PAD), XV(8, 64, 50, 20, 40, 100, 80, 12)},
};

static const engine_t ENG_LOGIC = {
    .name = "LOGIC",
    .page_title = {"SOURCES", "OP 2"},
    .edit = {
        {"A WAVE", N_LG_WAVE, 0, LW_N - 1, LW_SAW, F_ENUM, 0},
        {"B RATIO", N_LG_RATIO, 0, NELEM(N_LG_RATIO) - 1, 10, F_ENUM, 0},
        {"B WAVE", N_LG_WAVE, 0, LW_N - 1, LW_TRI, F_ENUM, 0},
        {"OP 1", N_LG_OP, 0, LO_N - 1, LO_XOR, F_ENUM, 0},
        {"C RATIO", N_LG_RATIO, 0, NELEM(N_LG_RATIO) - 1, 2, F_ENUM, 0},
        {"C WAVE", N_LG_WAVE, 0, LW_N - 1, LW_TRI, F_ENUM, 0},
        {"OP 2", N_LG_OP, 0, LO_N - 1, LO_MULT, F_ENUM, 0},
        {"OP2 AMT", 0, 0, 127, 0, F_PCT, 0},
    },
    .page_title2 = {"SHAPE", "GRAIN"},
    .edit2 = {
        {"BITS", 0, 1, 12, 6, F_INT, 0},
        {"PW", 0, 0, 127, 64, F_PCT, 0},
        {"B DRIFT", 0, 0, 127, 0, F_PCT, 0},
        {"DRY A", 0, 0, 127, 0, F_PCT, 0},
        {"SMOOTH", 0, 0, 127, 40, F_PCT, 0},
        {"GRAIN", 0, 0, 127, 0, F_PCT, 0},
        {"G SPRAY", 0, 0, 127, 20, F_PCT, 0},
        {"G PITCH", 0, -24, 24, 0, F_INT, 0},
    },
    .presets = LOGIC_PRESETS,
    .npresets = NELEM(LOGIC_PRESETS),
    .note_on = logic_note_on,
    .render = logic_render,
    .merge = ENG_MERGE_EEXX,       /* ((Coracle 1.4.9) its first EDIT pages as one */
    .knob = {P_E1, P_E3, P_E7, P_REL},
    .poly = LG_POLY,
    .keep = 0x0F,                /* (the smoothing, the noise, the DC blocker) */
};
