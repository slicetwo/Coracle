/* SPDX-License-Identifier: GPL-3.0-only */
/* (Coracle 1.2) EDIT > FILTER: a filter after any engine (voice.c track_render). MODE OFF (none: nothing runs), NOTE
 * (each voice its own, swept by its own ENV 2: a chord's notes and their tails apart) or TRACK (one on the track's sum:
 * the same cost however many notes, swept by the newest note). TYPE:
 *   LP, BP, HP, NOTCH  the trapezoidal state-variable filter (dsp.c tsvf: ANALOG's), 12 dB
 *   LP24               two of it, the second without resonance: 24 dB
 *   LADDR              four one-pole stages with the fourth's state fed back (a ladder's 24 dB, its resonance thinning
 *                      the bass, as the Moog's), a little level given back
 *   MS20               the SVF with its band state soft-clipped and a deeper resonance: it screams and stays stable
 * CUTOFF (0..127 as ANALOG's) + the voice's filter modulation (LFO, ENV 1's FILTER ENV, the matrix's CUT: m.cutoff, as
 * every engine's) + KEYTRK (as ANALOG's) + ENV AMT x ENV 2 (-64..63: up to the whole range). Integer, the signals inside
 * +-150000 as tsvf's: every product fits 32 bits. State: 4 words a voice (voice_t.vf), 3 x 4 a track (track_t.vft) */
enum { VFM_OFF, VFM_NOTE, VFM_TRACK, VFM_N };
static const char *const N_VFTYPE[] = {"LP", "LP24", "BP", "HP", "NOTCH", "LADDR", "MS20"};   /* (TYPE's names) */
enum { VFT_LP, VFT_LP24, VFT_BP, VFT_HP, VFT_NOTCH, VFT_LADDER, VFT_MS20, VFT_N };
typedef struct {
    tsvf_t a, b;                 /* the SVF's (LP24: b the second's) */
    int32_t k;                   /* its damping, Q12 */
    int32_t G, fb;               /* LADDR: a stage's gain (Q12) and the feedback (Q12, up to ~3.4) */
    uint8_t type;
} vf_coef_t;

#define VF_LIM 150000
static inline int32_t vf_cl(int32_t x) { return x > VF_LIM ? VF_LIM : x < -VF_LIM ? -VF_LIM : x; }

/* the coefficients for TYPE at cut (0..127 << 8) and RES (0..127) */
static void vf_coef(vf_coef_t *c, uint32_t type, int32_t cut, int32_t res)
{
    res = clamp(res, 0, 127);
    cut = clamp(cut, 0, 127 << 8);
    c->type = (uint8_t)(type < VFT_N ? type : VFT_LP);
    if (c->type == VFT_LADDER) {
        int32_t i = cut >> 8, g = SVF_G[i];
        if (i < 127)
            g += ((SVF_G[i + 1] - g) * (cut & 255)) >> 8;
        c->G = (int32_t)(((uint32_t)g << 12) / (uint32_t)(4096 + g));   /* g / (1 + g): the one-pole's, Q12 */
        c->fb = res * 13000 / 127;                     /* (Q12, up to ~3.2: s3 x fb inside 32 bits) */
        return;
    }
    c->k = c->type == VFT_MS20 ? 8192 - res * 7950 / 127 : 8192 - res * 7600 / 127;   /* (MS20: closer to 0) */
    tsvf_coef_k(&c->a, cut, c->k);
    if (c->type == VFT_LP24)
        tsvf_coef_k(&c->b, cut, 5793);                  /* (the second: Q 0.707) */
}

/* x[0..n) through it in place, state s[4] */
static __attribute__((noinline)) void vf_run(const vf_coef_t *c, int32_t *x, uint32_t n, int32_t *s)
{
    uint32_t i;
    switch (c->type) {
    case VFT_LADDER: {
        int32_t G = c->G, fb = c->fb, s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
        for (i = 0; i < n; i++) {
            int32_t u = vf_cl(x[i] + ((x[i] * fb) >> 14) - ((s3 * fb) >> 12)), v, y;   /* (the bass a resonance takes, */
            v = ((u - s0) * G) >> 12; y = v + s0; s0 = vf_cl(y + v);                   /* a quarter of it given back) */
            v = ((y - s1) * G) >> 12; y = v + s1; s1 = vf_cl(y + v);
            v = ((y - s2) * G) >> 12; y = v + s2; s2 = vf_cl(y + v);
            v = ((y - s3) * G) >> 12; y = v + s3; s3 = vf_cl(y + v);
            x[i] = y;
        }
        s[0] = s0; s[1] = s1; s[2] = s2; s[3] = s3;
        return;
    }
    case VFT_LP24:
        for (i = 0; i < n; i++)
            x[i] = tsvf_lp(&c->b, tsvf_lp(&c->a, vf_cl(x[i]), &s[0], &s[1]), &s[2], &s[3]);
        return;
    default: {
        int32_t a1 = c->a.a1, a2 = c->a.a2, a3 = c->a.a3, k = c->k, ic1 = s[0], ic2 = s[1];
        uint32_t t = c->type;
        for (i = 0; i < n; i++) {
            int32_t in = vf_cl(x[i]), v3 = in - ic2;
            int32_t v1 = (a1 * ic1 + a2 * v3) >> 13;     /* band */
            int32_t v2 = ic2 + ((a2 * ic1 + a3 * v3) >> 13);   /* low */
            ic1 = vf_cl(2 * v1 - ic1);
            ic2 = vf_cl(2 * v2 - ic2);
            if (t == VFT_MS20) {                         /* (the band soft-clipped: its scream bounded) */
                int32_t a = ic1 < 0 ? -ic1 : ic1;
                if (a > 60000)
                    ic1 = ic1 < 0 ? -(60000 + ((a - 60000) >> 2)) : 60000 + ((a - 60000) >> 2);
            }
            x[i] = t == VFT_BP ? v1 : t == VFT_HP ? in - ((k * v1) >> 12) - v2 : t == VFT_NOTCH ? in - ((k * v1) >> 12) : v2;
        }
        s[0] = ic1; s[1] = ic2;
        return;
    }
    }
}

/* the cutoff of a voice's filter this block: CUTOFF, the voice's filter modulation (m->cutoff), KEYTRK, ENV AMT x its
 * ENV 2 (Q24) */
static inline __attribute__((always_inline)) int32_t vf_cut(const track_t *t, const vmod_t *m, int32_t env2)
{
    const int16_t *p = t->p;
    (void)m;                                            /* ((Coracle 1.2.2) not the built-in filter's routings (TONE
                                                         * CUT, ENV and LFO's CUTOFF): its own, FLT CUT */
    return (p[P_VFCUT] << 8) + (p[P_VFKEY] * (m->pitch16 - 60 * 16) >> 4) + (((env2 >> 9) * p[P_VFENV]) >> 6);
}
