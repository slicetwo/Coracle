/* SPDX-License-Identifier: GPL-3.0-only */
/* ((Coracle 1.4.8) HARMONIC: ported from Ravel's HARMONIC (github.com/De-Pattern/Ravel_FM1, rv_synth.c,
 * GPL-3.0-only), after Make Noise's Telharmonic; its floats made fixed point.
 *
 * H: 24 harmonics, the loudest at CENTROID, its neighbours falling away the more FLUX, LOCK one held at full, EVEN the
 * odd ones against the even; worked into a one-cycle table only when that changes (or the voice's pitch drops
 * harmonics past the top), so it costs a table read a voice. P: a carrier phase-modulated by two sines locked to it,
 * at the two harmonics either side of CENTROID (1 to 8), FLUX taking the modulation away (a sine at full). N: noise,
 * FLUX wide, in two sidebands around the note. Up to three oscillators (STACK) an INTERVAL apart (a chord), DETUNE
 * between them.
 *
 * Voice state: ph[0..2] the three phases; the table, the noise's low passes and the table's key in the part's area
 * (hm_voice_t, engines.c), HM_POLY voices */
#define HM_TAB 128u
#define HM_POLY 4u
typedef struct {
    int16_t tab[HM_TAB + 1u];    /* the spectrum's one cycle (Q15 at a quarter: the peaks past 1), the first sample again last */
    int16_t pad;
    int32_t nz[3][2];            /* each oscillator's noise, its two low passes (Q15) */
    uint32_t key;                /* the spectrum the table holds (0: none yet) */
    int32_t ns;                  /* the noise */
} hm_voice_t;

static const char *const N_HM_IV[] = {"UNISON", "OCTAVES", "FIFTHS", "FOURTHS", "MAJOR", "MINOR", "SUS", "SEVENTH"};
static const char *const N_HM_STACK[] = {"1", "2", "3"};
static const int8_t HM_IV[8][2] = {{0, 0}, {12, -12}, {7, 12}, {5, 12}, {4, 7}, {3, 7}, {5, 7}, {4, 10}};

static hm_voice_t *hm_voice_of(track_t *t, voice_t *v)
{
    uint32_t i = (uint32_t)(v - t->v);
    return i < HM_POLY ? &((hm_voice_t *)eng_part(t))[i] : 0;
}

/* the one-cycle table of the spectrum: c the centroid (Q8, 1 .. 24), fl FLUX (0..127), lock (0: none, 1..24), ev
 * EVEN (0..127, 64: even and odd alike), top the harmonics below ~18 kHz */
static __attribute__((noinline)) void harm_table(hm_voice_t *H, int32_t c, int32_t fl, int32_t lock, int32_t ev, int32_t top)
{
    int32_t a[24], sum = 0, norm, k, i;
    int32_t ff = fl * fl * 5;                          /* FLUX^2 2.5, Q15 (fl^2 / 127^2 2.5 32768 ~ fl^2 5.08) */
    int32_t eo = ev * 512, ee = 65536 - eo;            /* EVEN: the even harmonics x ev / 64, the odd x 2 - ev / 64 (Q15) */
    for (k = 0; k < 24; k++) {
        int32_t d = __builtin_abs(((k + 1) << 8) - c), x;   /* (Q8) */
        x = (int32_t)(((int64_t)d * ff) >> 15);       /* the octaves down, Q8 */
        a[k] = k < top ? (int32_t)((pow2_q16(-clamp((x * 192) >> 8, 0, 3071)) >> 1) * (uint32_t)((k & 1) ? eo : ee) >> 15)
                       : 0;
        if (k + 1 == lock && k < top)
            a[k] = 32768;
        sum += a[k];
    }
    /* (about as loud, few harmonics or many): 0.9 / max(sum, 1) min(4, 1 + sum 0.15) */
    norm = 29491 * (clamp(65536 + (int32_t)(((int64_t)sum * 19661) >> 16), 0, 262144) >> 2) /   /* (32-bit: no 64-bit */
           ((sum > 32768 ? sum : 32768) >> 1);                                                       /* division on the FM-1) */
    for (i = 0; i < (int32_t)HM_TAB; i++) {
        int32_t y = 0;
        for (k = 0; k < 24; k++)
            if (a[k])
                y += (a[k] * SINE[((uint32_t)(k + 1) * (uint32_t)i * (1024u / HM_TAB)) & 1023u]) >> 15;
        H->tab[i] = (int16_t)clamp((int32_t)(((int64_t)y * norm) >> 17), -32767, 32767);   /* (at a quarter: its peaks) */
    }
    H->tab[HM_TAB] = H->tab[0];
}

static void harm_note_on(track_t *t, voice_t *v)
{
    hm_voice_t *H = hm_voice_of(t, v);
    v->ph[0] = v->ph[1] = v->ph[2] = 0;
    if (H) {
        H->key = 0;
        H->nz[0][0] = H->nz[0][1] = H->nz[1][0] = H->nz[1][1] = H->nz[2][0] = H->nz[2][1] = 0;
        if (!H->ns)
            H->ns = 0x5EED1234 + (int32_t)v->age * 40503 + 1;
    }
}

static inline int32_t hm_rand(int32_t *ns)               /* xorshift32, bipolar Q15 */
{
    uint32_t x = (uint32_t)*ns;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *ns = (int32_t)x;
    return (int32_t)x >> 16;
}

static void harm_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    static const int32_t G_NV[3] = {32767, 23170, 18919};   /* 1 / sqrt(STACK) */
    const int16_t *p = t->p;
    hm_voice_t *H = hm_voice_of(t, v);
    uint32_t iv = (uint32_t)p[P_E2] % 8u, nv = (uint32_t)p[P_E3] % 3u + 1u, i, j, inc[3], hi = m->inc, key;
    int32_t c0 = clamp(p[P_E0] + (m->shape >> 8) - 64, 0, 127);   /* (SHP: the centroid, as the knob) */
    int32_t c = 256 + c0 * 46, fl = p[P_E1], lock = clamp(p[P_E7], 0, 24), ev = p[P_X0];
    int32_t lh = p[P_E4] * 258, lp = p[P_E5] * 206, ln = p[P_E6] * 258;   /* (P: 0.8) */
    int32_t pr = 256 + c0 * 14, pf = pr & 255, pk = pr >> 8, idx = (32767 - fl * 258) * 7 / 10;   /* (1 - FLUX) 0.7 */
    int32_t nc, ng, g = G_NV[nv - 1u], top;
    if (!H)
        return;
    for (j = 0; j < 3u; j++) {
        uint32_t r = 65536;
        if (j) {
            int32_t dq = p[P_X1] * 9;                     /* DETUNE: up to 0.3 semitones, the 2nd up, the 3rd down */
            r = pow2_q16(HM_IV[iv][j - 1u] * 16);
            r = (uint32_t)(((uint64_t)r * (uint32_t)(65536 + (j == 1u ? dq : -dq))) >> 16);
        }
        inc[j] = (uint32_t)(((uint64_t)m->inc * r) >> 16);
        if (j < nv && inc[j] > hi)
            hi = inc[j];
    }
    top = clamp((int32_t)(1753060000u / (hi > 1947894u ? hi : 1947894u)), 1, 24);   /* 18 kHz / the top pitch */
    key = 1u + ((uint32_t)c0 | (uint32_t)fl << 7 | (uint32_t)lock << 14 | (uint32_t)ev << 19 | (uint32_t)top << 26);
    if (lh && H->key != key) {
        harm_table(H, c, fl, lock, ev, top);
        H->key = key;
    }
    {   /* N: the low passes' coefficient, 10 Hz 2^(FLUX 11) (1 - e^-w, w = 2 pi f / 44100), their gain 1.6 / sqrt(FLUX) */
        uint32_t hz = (10u * pow2_q16(fl * 192 * 11 / 127)) >> 16;
        int32_t w = (int32_t)((hz * 9562u) >> 10);     /* w, Q16 (2 pi / 44100 2^16 = 9.338) */
        int32_t e = (int32_t)pow2_q16(-clamp((int32_t)(((int64_t)w * 277) >> 16), 0, 3071));   /* e^-w = 2^(-w / ln 2), 192 a octave */
        int32_t fq = fl > 3 ? fl : 3, sq = 1;
        nc = clamp(32768 - (e >> 1), 1, 32767);
        while (sq * sq < fq * 128)                     /* sqrt(FLUX 128) ~ 128 sqrt(FLUX / 127) */
            sq++;
        ng = (4096 * 128) / sq;                        /* Q10: 4 / sqrt(FLUX / 127) (Ravel's 1.6, louder: on its own) */
    }
    for (i = 0; i < n; i++) {
        int32_t y = 0;
        for (j = 0; j < nv; j++) {
            uint32_t ph = v->ph[j] + inc[j];
            v->ph[j] = ph;
            if (lh) {
                uint32_t q = ph >> 25, fr = (ph >> 10) & 0x7FFFu;
                int32_t a = H->tab[q], b = H->tab[q + 1u];
                y += (lh * (a + (((b - a) * (int32_t)fr) >> 15))) >> 13;
            }
            if (lp) {                                  /* the two modulators, locked to the carrier: harmonics pk, pk + 1 */
                int32_t md = (sine_i(ph * (uint32_t)pk) * (256 - pf) + sine_i(ph * (uint32_t)(pk + 1)) * pf) >> 8;
                y += (lp * sine_i(ph + ((uint32_t)((idx * md) >> 15) << 17))) >> 15;
            }
            if (ln) {                                  /* low-passed noise times the note: two sidebands, FLUX wide */
                H->nz[j][0] += ((hm_rand(&H->ns) - H->nz[j][0]) * nc) >> 15;
                H->nz[j][1] += ((H->nz[j][0] - H->nz[j][1]) * nc) >> 15;
                y += (int32_t)(((int64_t)ln * ng * H->nz[j][1] >> 25) * sine_i(ph) >> 15);
            }
        }
        out[i] += voice_amp2(clamp((int32_t)(((int64_t)y * g) >> 15), -65535, 65535), m, i);   /* (Ravel's level: twice LOGIC's) */
    }
}

/* {CENTRD, FLUX, INTRVL, STACK, H LVL, P LVL, N LVL, LOCK}, XV(EVEN, DETUNE); the defaults first, Ravel's four, more */
static const preset_t HARM_PRESETS[] = {
    {"HARMONIC", {30, 50, 0, 0, 100, 0, 0, 0}, {10, 64, 127, 40}, 0, 0, FX(0, 0, 0, 20), TAG(PT_KEYS), XV(64, 8)},
    {"TONEWHEELS", {20, 40, 1, 1, 100, 0, 0, 0}, {10, 64, 127, 40}, 0, 0, FX(0, 0, 0, 30), TAG(PT_KEYS), XV(80, 8)},
    {"SPECTRAL TRIAD", {45, 75, 4, 2, 100, 0, 0, 0}, {40, 64, 127, 85}, 0, 0, FX(0, 0, 0, 45), TAG(PT_PAD), XV(64, 14)},
    {"PM MINOR", {60, 25, 5, 2, 0, 110, 0, 0}, {0, 64, 90, 70}, 0, 0, FX(0, 0, 0, 25), TAG(PT_KEYS), XV(64, 8)},
    {"NOISE CHOIR", {30, 18, 2, 1, 30, 0, 105, 0}, {30, 64, 127, 80}, 0, 0, FX(0, 0, 0, 40), TAG(PT_PAD), XV(64, 8)},
    {"HOLLOW ODD", {15, 70, 0, 0, 100, 0, 0, 0}, {5, 64, 127, 40}, 0, 1, FX(0, 0, 20, 20), TAG(PT_LEAD), XV(0, 8)},
    {"FORMANT LOCK", {70, 90, 0, 0, 90, 0, 20, 3}, {20, 64, 120, 60}, 0, 0, FX(0, 20, 0, 50), TAG(PT_PAD), XV(40, 12)},
    {"BRIGHT SAW", {100, 10, 0, 1, 80, 0, 0, 0}, {0, 64, 127, 30}, 0, 1, FX(0, 0, 20, 20), TAG(PT_BASS), XV(64, 20)},
    {"FM OCTAVES", {30, 40, 1, 1, 0, 120, 0, 0}, {0, 60, 60, 40}, 0, 0, FX(0, 0, 20, 30), TAG(PT_PLUCK), XV(64, 6)},
    {"WIND SEVENTH", {50, 30, 7, 2, 20, 0, 110, 0}, {50, 64, 127, 90}, 0, 0, FX(0, 30, 0, 70), TAG(PT_PAD), XV(64, 10)},
    {"GLASS FIFTHS", {90, 100, 2, 1, 80, 40, 0, 12}, {0, 70, 60, 80}, 0, 0, FX(0, 20, 30, 60), TAG(PT_KEYS), XV(64, 8)},
};

static const engine_t ENG_HARM = {
    .name = "HARMONIC",
    .page_title = {"SPECTRUM", "LEVELS"},
    .edit = {
        {"CENTRD", 0, 0, 127, 30, F_PCT, 0},
        {"FLUX", 0, 0, 127, 50, F_PCT, 0},
        {"INTRVL", N_HM_IV, 0, 7, 0, F_ENUM, 0},
        {"STACK", N_HM_STACK, 0, 2, 0, F_ENUM, 0},
        {"H LVL", 0, 0, 127, 100, F_PCT, 0},
        {"P LVL", 0, 0, 127, 0, F_PCT, 0},
        {"N LVL", 0, 0, 127, 0, F_PCT, 0},
        {"LOCK", 0, 0, 24, 0, F_INT, 0},
    },
    .page_title2 = {"COLOR", 0},
    .edit2 = {
        {"EVEN", 0, 0, 127, 64, F_INT, 0},
        {"DETUNE", 0, 0, 127, 8, F_PCT, 0},
    },
    .presets = HARM_PRESETS,
    .npresets = NELEM(HARM_PRESETS),
    .note_on = harm_note_on,
    .render = harm_render,
    .merge = ENG_MERGE_EEXX,       /* ((Coracle 1.4.9) its first EDIT pages as one */
    .knob = {P_E0, P_E1, P_E4, P_E5},
    .poly = HM_POLY,
};
