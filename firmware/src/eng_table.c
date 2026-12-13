/* SPDX-License-Identifier: GPL-3.0-only */
/* (mutable-seq, ms14) TABLE: a wavetable oscillator. BANK picks one of six banks of eight single cycles
 * (tools/gen_wavetables.py: HARM PULSE VOWEL FOLD ORGAN SYNC), WAVE sweeps through them (crossfading neighbours; the
 * SHP routings move it: ENV DEST, LFO DEST, the matrix's SHP), DETUNE adds a second oscillator that many cents up
 * (0: none), SUB a sine an octave down, then DRIVE and ANALOG's low-pass (CUTOFF RES KEYTRK).
 *
 * Antialiasing: each wave is stored as its integral; a sample is the integral's change since the last one over the
 * phase step (a box filter over the sample's time), so a high note's harmonics past the Nyquist fold back far
 * quieter, with no mipmaps (Mutable Instruments' Plaits does the same; none of its code or tables are here).
 * Voice state: s[0] s[1] the filter, s[2] s[3] the two waves' integrals a sample ago (osc 1), s[5] s[6] osc 2's,
 * s[4] the bank and wave pair they are of (-1: none yet: taken again from the phase a step back) */
#include "felucca_wt.h"
static const char *const N_TABLE_BANK[] = {"HARM", "PULSE", "VOWEL", "FOLD", "ORGAN", "SYNC"};
_Static_assert(NELEM(N_TABLE_BANK) == WT_BANKS, "a name a bank");

static inline int32_t wt_at(const int16_t *w, uint32_t ph)    /* the integral at ph, linearly interpolated */
{
    uint32_t x = ph >> 24;
    int32_t a = w[x];
    return a + (((w[x + 1u] - a) * (int32_t)((ph >> 9) & 0x7FFFu)) >> 15);
}
/* the gain from an integral's change to the wave (Q15) at step inc, Q12: its scale (WT_G, Q8) * 2^24 / inc */
static inline uint32_t wt_gain(uint32_t g, uint32_t inc)
{
    uint32_t q = 0xFFFFFFFFu / ((inc >> 8) | 1u);      /* 2^32 / inc, Q8 */
    return (q >> 6) * g >> 6;                         /* ((ms19) 32-bit: q < 2^26 over every note, g < 2^14) */
}

static void table_note_on(track_t *t, voice_t *v)
{
    (void)t;
    v->ph[1] = v->ph[0] + 0x55555555u;
    v->ph[2] = v->ph[0] >> 1;
    v->s[4] = -1;                                     /* (the integrals a step back taken again) */
}

/* ((Coracle 1.2) EDIT 3 "OSC 2", EDIT 4 "COLOR" (P_X0..P_X7, each 0 by default; any set: table_render_c, else the
 * loop as it always was):
 *   INTVL   OSC 2 -24..+24 semitones from OSC 1 (DETUNE's cents on top); OSC 2 sounds with any of INTVL WSHIFT BANK 2
 *           RING set, not only DETUNE
 *   WSHIFT  OSC 2's WAVE that much from OSC 1's (-64..63)
 *   BANK 2  OSC 2's own bank (SAME: BANK's)
 *   SUBWAV  SUB's wave: SINE as always, TRI, SQR, SAW
 *   RING    OSC 1 x OSC 2 in place of their mix (127: the ring alone)
 *   FOLD    a sine wavefolder after DRIVE
 *   DRIFT   each note's oscillators a little off, apart (engx.c)
 *   FTYPE   the filter's TYPE: LP as always, BP, HP, NOTCH, MS20 (vfilter.c) */
static const char *const N_TABLE_B2[] = {"SAME", "HARM", "PULSE", "VOWEL", "FOLD", "ORGAN", "SYNC"};
static const char *const N_TABLE_SUBW[] = {"SINE", "TRI", "SQR", "SAW"};
_Static_assert(NELEM(N_TABLE_B2) == WT_BANKS + 1, "SAME and a name a bank");
enum { TX_INTVL, TX_WSHIFT, TX_BANK2, TX_SUBW, TX_RING, TX_FOLD, TX_DRIFT, TX_FTYPE };
/* a WAVE position (0..127 << 8): its pair of waves and the fraction between them (Q15) */
static inline void table_pair(int32_t pos, uint32_t *wa, uint32_t *wb, int32_t *f)
{
    uint32_t wp = (((uint32_t)clamp(pos, 0, 127 << 8) * 7u) << 8) / 127u;
    *wa = wp >> 16;
    *wb = *wa < 7u ? *wa + 1u : 7u;
    *f = (int32_t)((wp >> 1) & 0x7FFFu);
    if (*wa >= 7u) {
        *wa = 7u;
        *f = 0;
    }
}
static __attribute__((noinline)) void table_render_c(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t bank = (uint32_t)p[P_E0] % WT_BANKS, bank2 = p[P_X0 + TX_BANK2] ? (uint32_t)(p[P_X0 + TX_BANK2] - 1) % WT_BANKS : bank;
    int32_t pos = (p[P_E1] << 8) + m->shape - (64 << 8), f, f2;
    uint32_t wa, wb, wa2, wb2, i, sw = (uint32_t)clamp(p[P_X0 + TX_SUBW], 0, 3);
    int32_t det = p[P_E2], sub = p[P_E3] * 258, drv = p[P_E6], drive = 32768 + drv * 512;
    int32_t cut = (p[P_E4] << 8) + m->cutoff + (p[P_E7] * (v->pitch16 - 60 * 16) >> 4);
    int32_t iv = clamp(p[P_X0 + TX_INTVL], -24, 24), rg = p[P_X0 + TX_RING] * 258, fd = p[P_X0 + TX_FOLD];
    int32_t dr = p[P_X0 + TX_DRIFT];
    int o2 = det || iv || p[P_X0 + TX_WSHIFT] || p[P_X0 + TX_BANK2] || rg;
    uint32_t inc1 = dr ? cents_inc(m->pitch16, ex_drift(v, dr, 0), m->fine) : m->inc;
    uint32_t inc2 = o2 ? cents_inc(m->pitch16 + iv * 16, det + ex_drift(v, dr, 1), m->fine) : inc1, inc3 = inc1 >> 1;
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2];
    int32_t pa = v->s[2], pb = v->s[3], qa = v->s[5], qb = v->s[6], bf[CTL], key;
    const int16_t *A, *B, *A2, *B2;
    int32_t ra, rb, ra2, rb2;
    if (n > CTL)
        n = CTL;
    table_pair(pos, &wa, &wb, &f);
    table_pair(pos + (p[P_X0 + TX_WSHIFT] << 8), &wa2, &wb2, &f2);
    A = WT_I[bank * 8u + wa];
    B = WT_I[bank * 8u + wb];
    A2 = WT_I[bank2 * 8u + wa2];
    B2 = WT_I[bank2 * 8u + wb2];
    ra = (int32_t)wt_gain(WT_G[bank * 8u + wa], inc1);
    rb = (int32_t)wt_gain(WT_G[bank * 8u + wb], inc1);
    ra2 = (int32_t)wt_gain(WT_G[bank2 * 8u + wa2], inc2);
    rb2 = (int32_t)wt_gain(WT_G[bank2 * 8u + wb2], inc2);
    key = (int32_t)((1u << 16) | (bank * 8u + wa) | (bank2 * 8u + wa2) << 8);   /* (both pairs: table_render's keys
                                                       * are under 0x10000, so a change of path takes them again too) */
    if (key != v->s[4]) {
        pa = wt_at(A, ph0 - inc1);
        pb = wt_at(B, ph0 - inc1);
        qa = wt_at(A2, ph1 - inc2);
        qb = wt_at(B2, ph1 - inc2);
        v->s[4] = key;
    }
    for (i = 0; i < n; i++) {
        int32_t a = wt_at(A, ph0), b = wt_at(B, ph0), s, za, zb;
        za = ((a - pa) * ra) >> 12;
        zb = ((b - pb) * rb) >> 12;
        pa = a;
        pb = b;
        s = clamp(za + (((zb - za) * f) >> 15), -65535, 65535);
        ph0 += inc1;
        {                                             /* (OSC 2 always on: its integrals current, no jump at a knob) */
            int32_t c = wt_at(A2, ph1), d = wt_at(B2, ph1), s2;
            za = ((c - qa) * ra2) >> 12;
            zb = ((d - qb) * rb2) >> 12;
            qa = c;
            qb = d;
            ph1 += inc2;
            if (o2) {
                s2 = clamp(za + (((zb - za) * f2) >> 15), -65535, 65535);
                if (rg) {
                    int32_t mx = (s + s2) * 5 >> 3, r = ((s >> 1) * (s2 >> 1)) >> 13;
                    s = mx + mulq15(r - mx, rg);
                } else {
                    s = (s + s2) * 5 >> 3;
                }
            }
        }
        if (sub) {
            int32_t w = sw == 1u ? osc_tri(ph2) : sw == 2u ? osc_pulse(ph2, inc3, 0x80000000u) : sw == 3u ? osc_saw(ph2, inc3)
                                                                                                            : osc_sine(ph2);
            s += mulq15(w, sub);
        }
        ph2 += inc3;
        if (drv)
            s = softclip(((s >> 2) * (drive >> 2)) >> 11);
        if (fd)
            s = ex_fold(s, fd);
        bf[i] = clamp(s, -65535, 65535) >> 1;
    }
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->ph[2] = ph2;
    v->s[2] = pa;
    v->s[3] = pb;
    v->s[5] = qa;
    v->s[6] = qb;
    ex_filter_out(bf, out, n, m, ex_ftype2(p[P_X0 + TX_FTYPE]), cut, p[P_E5], &v->s[0], 16000, 1);
}

static void table_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t bank = (uint32_t)p[P_E0] % WT_BANKS, i, wa, wb;
    int32_t pos = clamp((p[P_E1] << 8) + m->shape - (64 << 8), 0, 127 << 8);
    uint32_t wp = (uint32_t)pos * 7u;                 /* (then << 8 / 127: 0 .. 7 << 16, the wave and its fraction) */
    int32_t det = p[P_E2], sub = p[P_E3] * 258, drv = p[P_E6], f;
    int32_t cut = (p[P_E4] << 8) + m->cutoff + (p[P_E7] * (v->pitch16 - 60 * 16) >> 4);
    int32_t drive = 32768 + drv * 512;
    uint32_t inc1 = m->inc, inc2 = det ? cents_inc(m->pitch16, det, 0) : inc1, inc3 = inc1 >> 1;
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2], key;
    int32_t ic1 = v->s[0], ic2 = v->s[1], pa = v->s[2], pb = v->s[3], qa = v->s[5], qb = v->s[6];
    const int16_t *A, *B;
    int32_t ra, rb, ra2, rb2;
    tsvf_t flt;
    if (p[P_X0] | p[P_X1] | p[P_X2] | p[P_X3] | p[P_X4] | p[P_X5] | p[P_X6] | p[P_X7]) {   /* ((Coracle 1.2) EDIT 3, 4 */
        table_render_c(t, v, out, n, m);
        return;
    }
    wp = (wp << 8) / 127u;                            /* 0 .. 7 << 16 */
    wa = wp >> 16;
    wb = wa < 7u ? wa + 1u : 7u;
    f = (int32_t)((wp >> 1) & 0x7FFFu);
    if (wa >= 7u) {
        wa = 7u;
        f = 0;
    }
    A = WT_I[bank * 8u + wa];
    B = WT_I[bank * 8u + wb];
    ra = (int32_t)wt_gain(WT_G[bank * 8u + wa], inc1);
    rb = (int32_t)wt_gain(WT_G[bank * 8u + wb], inc1);
    ra2 = (int32_t)wt_gain(WT_G[bank * 8u + wa], inc2);
    rb2 = (int32_t)wt_gain(WT_G[bank * 8u + wb], inc2);
    key = bank * 8u + wa;
    if ((int32_t)key != v->s[4]) {                    /* another pair (or a new note): where they were a step back */
        pa = wt_at(A, ph0 - inc1);
        pb = wt_at(B, ph0 - inc1);
        qa = wt_at(A, ph1 - inc2);
        qb = wt_at(B, ph1 - inc2);
        v->s[4] = (int32_t)key;
    }
    tsvf_coef(&flt, cut, p[P_E5]);
    for (i = 0; i < n; i++) {
        int32_t a = wt_at(A, ph0), b = wt_at(B, ph0), s, wa, wb;
        /* (32-bit: the change times its gain is the wave, Q15, under 2^27; ms19: no 64-bit multiply on the unit) */
        wa = ((a - pa) * ra) >> 12;
        wb = ((b - pb) * rb) >> 12;
        pa = a;
        pb = b;
        s = clamp(wa + (((wb - wa) * f) >> 15), -65535, 65535);
        ph0 += inc1;
        if (det) {
            int32_t c = wt_at(A, ph1), d = wt_at(B, ph1), za = ((c - qa) * ra2) >> 12, zb = ((d - qb) * rb2) >> 12;
            qa = c;
            qb = d;
            s = (s + clamp(za + (((zb - za) * f) >> 15), -65535, 65535)) * 5 >> 3;
            ph1 += inc2;
        }
        if (sub) {
            s += mulq15(osc_sine(ph2), sub);
            ph2 += inc3;
        }
        if (drv)
            s = softclip(((s >> 2) * (drive >> 2)) >> 11);
        s = soft_knee(tsvf_lp(&flt, clamp(s, -65535, 65535) >> 1, &ic1, &ic2), 16000) << 1;
        out[i] += voice_amp2(s, m, i);
    }
    if (!det) {                                       /* (osc 2 silent: kept where it would be, no jump at DETUNE up) */
        ph1 += inc2 * n;
        qa = wt_at(A, ph1 - inc2);
        qb = wt_at(B, ph1 - inc2);
    }
    if (!sub)
        ph2 += inc3 * n;
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->ph[2] = ph2;
    v->s[0] = ic1;
    v->s[1] = ic2;
    v->s[2] = pa;
    v->s[3] = pb;
    v->s[5] = qa;
    v->s[6] = qb;
}

static const preset_t TABLE_PRESETS[] = {
    {"GLASS PAD", {0, 40, 8, 0, 100, 10, 0, 48}, {70, 90, 110, 90}, 10, 0, FX(0, 60, 25, 75), MORE({P_LD_SHP, 30}, {P_LRATE, 40}), TAG(PT_PAD)},
    {"HARM SWEEP", {0, 10, 0, 0, 120, 20, 0, 64}, {10, 80, 90, 60}, 0, 1, FX(0, 20, 40, 40), MORE({P_ED_SHP, 50}), TAG(PT_LEAD)},
    {"THIN PULSE", {1, 70, 0, 40, 110, 15, 0, 64}, {0, 70, 80, 40}, 10, 1, FX(0, 10, 30, 20), TAG(PT_BASS)},
    {"PWM DRIFT", {1, 30, 12, 0, 96, 10, 0, 48}, {50, 90, 110, 80}, 0, 0, FX(0, 70, 20, 60), MORE({P_LD_SHP, 40}, {P_LRATE, 31}), TAG(PT_PAD)},
    {"VOWEL LEAD", {2, 64, 0, 0, 120, 10, 10, 64}, {8, 80, 100, 50}, 0, 1, FX(0, 20, 40, 40), MORE({P_LD_SHP, 30}, {P_LRATE, 60}), TAG(PT_LEAD)},
    {"CHOIR", {2, 30, 10, 0, 90, 5, 0, 48}, {90, 90, 115, 100}, 0, 0, FX(0, 80, 15, 90), MORE({P_LD_SHP, 20}, {P_LRATE, 29}), TAG(PT_PAD)},
    {"FOLD BASS", {3, 50, 0, 60, 80, 20, 20, 64}, {0, 64, 60, 30}, 0, 1, FX(10, 0, 10, 10), MORE({P_ED_SHP, 40}), TAG(PT_BASS)},
    {"FOLD PLUCK", {3, 20, 0, 0, 110, 10, 0, 64}, {0, 70, 0, 50}, 0, 0, FX(0, 20, 45, 40), MORE({P_ED_SHP, 63}), TAG(PT_PLUCK)},
    {"DRAWBARS", {4, 40, 4, 0, 127, 0, 10, 0}, {2, 80, 127, 30}, 0, 0, FX(0, 70, 10, 40), TAG(PT_KEYS)},
    {"PERC ORGAN", {4, 90, 0, 0, 127, 0, 20, 0}, {0, 60, 60, 30}, 0, 0, FX(15, 50, 15, 40), MORE({P_ED_SHP, -40}), TAG(PT_KEYS)},
    {"SYNC SCREAM", {5, 20, 0, 0, 110, 30, 30, 64}, {0, 80, 100, 40}, 20, 1, FX(10, 10, 40, 30), MORE({P_ED_SHP, 63}), TAG(PT_LEAD)},
    {"SYNC BELLS", {5, 100, 15, 0, 127, 0, 0, 32}, {0, 70, 40, 90}, 0, 0, FX(0, 30, 50, 70), MORE({P_LD_SHP, 25}, {P_LRATE, 70}), TAG(PT_KEYS)},
};

static const engine_t ENG_TABLE = {
    .name = "TABLE",
    .page_title = {"WAVE", "TONE"},   /* ((Coracle 1.2.2) FLT: TONE, the built-in filter */
    .edit = {
        {"BANK", N_TABLE_BANK, 0, WT_BANKS - 1, 0, F_ENUM, 0},
        {"WAVE", 0, 0, 127, 0, F_INT, 0},
        {"DETUNE", 0, 0, 127, 0, F_INT, U_CT},
        {"SUB", 0, 0, 127, 0, F_PCT, 0},
        {"CUTOFF", 0, 0, 127, 110, F_CUTOFF, 0},
        {"RES", 0, 0, 127, 10, F_PCT, 0},
        {"DRIVE", 0, 0, 127, 0, F_PCT, 0},
        {"KEYTRK", 0, 0, 127, 64, F_PCT, 0},
    },
    .page_title2 = {"OSC 2", "COLOR"},
    .edit2 = {                   /* ((Coracle 1.2) table_render_c) */
        {"INTVL", 0, -24, 24, 0, F_INT, U_ST},
        {"WSHIFT", 0, -64, 63, 0, F_INT, 0},
        {"BANK 2", N_TABLE_B2, 0, WT_BANKS, 0, F_ENUM, 0},
        {"SUBWAV", N_TABLE_SUBW, 0, 3, 0, F_ENUM, 0},
        {"RING", 0, 0, 127, 0, F_PCT, 0},
        {"FOLD", 0, 0, 127, 0, F_PCT, 0},
        {"DRIFT", 0, 0, 127, 0, F_PCT, 0},
        {"FTYPE", N_FTYPE2, 0, 4, 0, F_ENUM, 0},
    },
    .presets = TABLE_PRESETS,
    .npresets = NELEM(TABLE_PRESETS),
    .note_on = table_note_on,
    .render = table_render,
    .knob = {P_E1, P_E4, P_ATK, P_REL},
    .keep = 0x03,                /* the filter */
};
