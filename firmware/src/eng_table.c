/* SPDX-License-Identifier: GPL-3.0-only */
/* (mutable-seq, ms14) TABLE: a wavetable oscillator. BANK picks one of six banks of eight single cycles
 * (tools/gen_wavetables.py: HARM PULSE VOWEL FOLD ORGAN SYNC), WAVE sweeps through them (crossfading neighbours; the
 * SHP routings move it: ENV DEST, LFO DEST, the matrix's SHP). ((Coracle 1.2.2) as ANALOG: OSC 1 and OSC 2 (DETUNE
 * +-1 octave in cents, MIX between them, BANK 2, WSHIFT, RING, NOISE), DRIVE into TONE (FTYPE CUTOFF RES: vfilter.c's
 * types), then COLOR: FOLD, DRIFT, the sub oscillator (SUB, SUBWAV) after FOLD. KEYTRK is the matrix's KEY -> TONE CUT.)
 *
 * Antialiasing: each wave is stored as its integral; a sample is the integral's change since the last one over the
 * phase step (a box filter over the sample's time), so a high note's harmonics past the Nyquist fold back far
 * quieter, with no mipmaps (Mutable Instruments' Plaits does the same; none of its code or tables are here).
 * Voice state ((Coracle 1.2.2)): s[0..3] TONE (LP and the 2-word types s[0] s[1], LP24 LADDR all four), s[4] the bank
 * and wave pairs (-1: none yet: the integrals taken again from the phase a step back), s[5] OSC 1's two waves'
 * integrals a sample ago (16 bits each: the tables' values), s[6] OSC 2's, s[7] the noise */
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
    v->s[7] = 0x2345671 + (int32_t)v->age;            /* (the noise; a retrigger keeps its own: .keep) */
}

/* ((Coracle 1.2.2) the pages, in the sound's order: WAVE (BANK WAVE DETUNE MIX), OSC 2 (BANK 2 WSHIFT RING NOISE),
 * TONE (FTYPE CUTOFF RES DRIVE), COLOR (FOLD DRIFT SUB SUBWAV):
 *   DETUNE  OSC 2 from OSC 1, -1200..+1200 cents (shown in semitones)
 *   MIX     OSC 1 to OSC 2 (0: OSC 1 alone)
 *   BANK 2  OSC 2's own bank (SAME: BANK's); WSHIFT its WAVE that much from OSC 1's (-64..63)
 *   RING    OSC 1 x OSC 2 in place of their mix (127: the ring alone)
 *   NOISE   white noise into DRIVE and TONE
 *   FTYPE   TONE's type (vfilter.c: LP LP24 BP HP NOTCH LADDR MS20); DRIVE before it
 *   FOLD    a sine wavefolder after TONE; DRIFT each note's oscillators a little off, apart (engx.c)
 *   SUB     an oscillator an octave below OSC 1 after FOLD (neither TONE nor FOLD on it), SUBWAV its wave */
static const char *const N_TABLE_B2[] = {"SAME", "HARM", "PULSE", "VOWEL", "FOLD", "ORGAN", "SYNC"};
static const char *const N_TABLE_SUBW[] = {"SINE", "TRI", "SQR", "SAW"};
_Static_assert(NELEM(N_TABLE_B2) == WT_BANKS + 1, "SAME and a name a bank");
enum { TE_BANK, TE_WAVE, TE_DET, TE_MIX, TE_FTYPE, TE_CUT, TE_RES, TE_DRIVE };    /* P_E0 + */
enum { TX_BANK2, TX_WSHIFT, TX_RING, TX_NOISE, TX_FOLD, TX_DRIFT, TX_SUB, TX_SUBW };   /* P_X0 + */
#define TE(k) (p[P_E0 + TE_##k])
#define TX(k) (p[P_X0 + TX_##k])
static inline int32_t wt_pack(int32_t a, int32_t b) { return (int32_t)(((uint32_t)(uint16_t)a << 16) | (uint16_t)b); }
#define WT_HI(w) ((w) >> 16)
#define WT_LO(w) ((int32_t)(int16_t)(w))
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
/* OSC 2 sounding, NOISE, TONE not LP, or any of COLOR: table_render_c; else the plain loop */
static __attribute__((noinline)) void table_render_c(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t bank = (uint32_t)TE(BANK) % WT_BANKS, bank2 = TX(BANK2) ? (uint32_t)(TX(BANK2) - 1) % WT_BANKS : bank;
    int32_t pos = (TE(WAVE) << 8) + m->shape - (64 << 8), f, f2;
    uint32_t wa, wb, wa2, wb2, i, sw = (uint32_t)clamp(TX(SUBW), 0, 3), ft = (uint32_t)clamp(TE(FTYPE), 0, VFT_N - 1);
    int32_t det = TE(DET), drv = TE(DRIVE), drive = 32768 + drv * 512, m2 = TE(MIX) * 258, m1 = 32767 - m2;
    int32_t cut = (TE(CUT) << 8) + m->cutoff;
    int32_t rg = TX(RING) * 258, nz = TX(NOISE) * 200, fd = TX(FOLD), sl = TX(SUB) * 258, dr = TX(DRIFT);
    int o2 = m2 || rg;
    uint32_t inc1 = dr ? cents_inc(m->pitch16, ex_drift(v, dr, 0), m->fine) : m->inc;
    uint32_t inc2 = det || dr ? cents_inc(m->pitch16, det + ex_drift(v, dr, 1), m->fine) : inc1, inc3 = inc1 >> 1;
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2];
    int32_t pa = WT_HI(v->s[5]), pb = WT_LO(v->s[5]), qa = WT_HI(v->s[6]), qb = WT_LO(v->s[6]), nst = v->s[7];
    int32_t bf[CTL], key;
    const int16_t *A, *B, *A2, *B2;
    int32_t ra, rb, ra2, rb2;
    vf_coef_t c;
    if (n > CTL)
        n = CTL;
    table_pair(pos, &wa, &wb, &f);
    table_pair(pos + (TX(WSHIFT) << 8), &wa2, &wb2, &f2);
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
        za = (int32_t)(((int64_t)(a - pa) * ra) >> 12);   /* ((Coracle 1.3.2) 64 bits: a low note's gain on a big step wrapped 32) */
        zb = (int32_t)(((int64_t)(b - pb) * rb) >> 12);
        pa = a;
        pb = b;
        s = clamp(za + (((zb - za) * f) >> 15), -65535, 65535);
        ph0 += inc1;
        {                                             /* (OSC 2 always on: its integrals current, no jump at a knob) */
            int32_t c2 = wt_at(A2, ph1), d = wt_at(B2, ph1), s2;
            za = (int32_t)(((int64_t)(c2 - qa) * ra2) >> 12);
            zb = (int32_t)(((int64_t)(d - qb) * rb2) >> 12);
            qa = c2;
            qb = d;
            ph1 += inc2;
            if (o2) {
                s2 = clamp(za + (((zb - za) * f2) >> 15), -65535, 65535);
                if (rg) {
                    int32_t mx = mulq15(s, m1) + mulq15(s2, m2), r = ((s >> 1) * (s2 >> 1)) >> 13;
                    s = mx + mulq15(r - mx, rg);
                } else {
                    s = mulq15(s, m1) + mulq15(s2, m2);
                }
            }
        }
        if (nz)
            s += mulq15((int32_t)(noise32(&nst) >> 17) - 16384, nz);
        if (drv)
            s = softclip(((s >> 2) * (drive >> 2)) >> 11);
        bf[i] = clamp(s, -65535, 65535) >> 1;
    }
    vf_coef(&c, ft, cut, TE(RES));                    /* TONE, then COLOR: FOLD, the sub */
    vf_run(&c, bf, n, &v->s[0]);
    for (i = 0; i < n; i++) {
        int32_t y = soft_knee(bf[i], 16000) << 1;
        if (fd)
            y = ex_fold(y, fd);
        if (sl)
            y += mulq15(sw == 1u ? osc_tri(ph2) : sw == 2u ? osc_pulse(ph2, inc3, 0x80000000u) : sw == 3u ? osc_saw(ph2, inc3)
                                                                                                        : osc_sine(ph2), sl);
        ph2 += inc3;
        out[i] += voice_amp2(y, m, i);
    }
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->ph[2] = ph2;
    v->s[5] = wt_pack(pa, pb);
    v->s[6] = wt_pack(qa, qb);
    v->s[7] = nst;
}

static void table_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t bank = (uint32_t)TE(BANK) % WT_BANKS, i, wa, wb;
    int32_t pos = (TE(WAVE) << 8) + m->shape - (64 << 8), det = TE(DET), drv = TE(DRIVE), f;
    int32_t cut = (TE(CUT) << 8) + m->cutoff;
    int32_t drive = 32768 + drv * 512;
    uint32_t inc1 = m->inc, inc2 = det ? cents_inc(m->pitch16, det, m->fine) : inc1, inc3 = inc1 >> 1;
    uint32_t ph0 = v->ph[0], ph1, key;
    int32_t ic1 = v->s[0], ic2 = v->s[1], pa = WT_HI(v->s[5]), pb = WT_LO(v->s[5]);
    const int16_t *A, *B;
    int32_t ra, rb;
    tsvf_t flt;
    if (TE(MIX) | TE(FTYPE) | p[P_X0] | p[P_X1] | p[P_X2] | p[P_X3] | p[P_X4] | p[P_X5] | p[P_X6] | p[P_X7]) {
        table_render_c(t, v, out, n, m);
        return;
    }
    table_pair(pos, &wa, &wb, &f);
    A = WT_I[bank * 8u + wa];
    B = WT_I[bank * 8u + wb];
    ra = (int32_t)wt_gain(WT_G[bank * 8u + wa], inc1);
    rb = (int32_t)wt_gain(WT_G[bank * 8u + wb], inc1);
    key = bank * 8u + wa;
    if ((int32_t)key != v->s[4]) {                    /* another pair (or a new note): where they were a step back */
        pa = wt_at(A, ph0 - inc1);
        pb = wt_at(B, ph0 - inc1);
        v->s[4] = (int32_t)key;
    }
    tsvf_coef(&flt, cut, TE(RES));
    for (i = 0; i < n; i++) {
        int32_t a = wt_at(A, ph0), b = wt_at(B, ph0), s, za, zb;
        /* (32-bit: the change times its gain is the wave, Q15, under 2^27; ms19: no 64-bit multiply on the unit) */
        za = (int32_t)(((int64_t)(a - pa) * ra) >> 12);   /* ((Coracle 1.3.2) 64 bits: a low note's gain on a big step wrapped 32) */
        zb = (int32_t)(((int64_t)(b - pb) * rb) >> 12);
        pa = a;
        pb = b;
        s = clamp(za + (((zb - za) * f) >> 15), -65535, 65535);
        ph0 += inc1;
        if (drv)
            s = softclip(((s >> 2) * (drive >> 2)) >> 11);
        s = soft_knee(tsvf_lp(&flt, clamp(s, -65535, 65535) >> 1, &ic1, &ic2), 16000) << 1;
        out[i] += voice_amp2(s, m, i);
    }
    ph1 = v->ph[1] + inc2 * n;                        /* (OSC 2 and the sub silent: kept where they would be, their
                                                       * integrals current: no jump at MIX or SUB up) */
    v->s[6] = wt_pack(wt_at(A, ph1 - inc2), wt_at(B, ph1 - inc2));
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->ph[2] += inc3 * n;
    v->s[0] = ic1;
    v->s[1] = ic2;
    v->s[5] = wt_pack(pa, pb);
}

static const preset_t TABLE_PRESETS[] = {
    {"GLASS PAD", {0, 40, 8, 64, 0, 100, 10, 0}, {70, 90, 110, 90}, 10, 0, FX(0, 60, 25, 75), MORE({P_LD_SHP, 30}, {P_LRATE, 40}), TAG(PT_PAD), KT(12)},
    {"HARM SWEEP", {0, 10, 0, 0, 0, 120, 20, 0}, {10, 80, 90, 60}, 0, 1, FX(0, 20, 40, 40), MORE({P_ED_SHP, 50}), TAG(PT_LEAD), KT(16)},
    {"THIN PULSE", {1, 70, 0, 0, 0, 110, 15, 0}, {0, 70, 80, 40}, 10, 1, FX(0, 10, 30, 20), TAG(PT_BASS), XV(0, 0, 0, 0, 0, 0, 40), KT(16)},
    {"PWM DRIFT", {1, 30, 12, 64, 0, 96, 10, 0}, {50, 90, 110, 80}, 0, 0, FX(0, 70, 20, 60), MORE({P_LD_SHP, 40}, {P_LRATE, 31}), TAG(PT_PAD), KT(12)},
    {"VOWEL LEAD", {2, 64, 0, 0, 0, 120, 10, 10}, {8, 80, 100, 50}, 0, 1, FX(0, 20, 40, 40), MORE({P_LD_SHP, 30}, {P_LRATE, 60}), TAG(PT_LEAD), KT(16)},
    {"CHOIR", {2, 30, 10, 64, 0, 90, 5, 0}, {90, 90, 115, 100}, 0, 0, FX(0, 80, 15, 90), MORE({P_LD_SHP, 20}, {P_LRATE, 29}), TAG(PT_PAD), KT(12)},
    {"FOLD BASS", {3, 50, 0, 0, 0, 80, 20, 20}, {0, 64, 60, 30}, 0, 1, FX(10, 0, 10, 10), MORE({P_ED_SHP, 40}), TAG(PT_BASS), XV(0, 0, 0, 0, 0, 0, 60), KT(16)},
    {"FOLD PLUCK", {3, 20, 0, 0, 0, 110, 10, 0}, {0, 70, 0, 50}, 0, 0, FX(0, 20, 45, 40), MORE({P_ED_SHP, 63}), TAG(PT_PLUCK), KT(16)},
    {"DRAWBARS", {4, 40, 4, 64, 0, 127, 0, 10}, {2, 80, 127, 30}, 0, 0, FX(0, 70, 10, 40), TAG(PT_KEYS)},
    {"PERC ORGAN", {4, 90, 0, 0, 0, 127, 0, 20}, {0, 60, 60, 30}, 0, 0, FX(15, 50, 15, 40), MORE({P_ED_SHP, -40}), TAG(PT_KEYS)},
    {"SYNC SCREAM", {5, 20, 0, 0, 0, 110, 30, 30}, {0, 80, 100, 40}, 20, 1, FX(10, 10, 40, 30), MORE({P_ED_SHP, 63}), TAG(PT_LEAD), KT(16)},
    {"SYNC BELLS", {5, 100, 15, 64, 0, 127, 0, 0}, {0, 70, 40, 90}, 0, 0, FX(0, 30, 50, 70), MORE({P_LD_SHP, 25}, {P_LRATE, 70}), TAG(PT_KEYS), KT(8)},
};

static const engine_t ENG_TABLE = {
    .name = "TABLE",
    .page_title = {"WAVE", "TONE"},   /* ((Coracle 1.2.2) as ANALOG's: WAVE, OSC 2, TONE, COLOR */
    .edit = {
        {"BANK", N_TABLE_BANK, 0, WT_BANKS - 1, 0, F_ENUM, 0},
        {"WAVE", 0, 0, 127, 0, F_INT, 0},
        {"DETUNE", 0, -1200, 1200, 0, F_CENT, 0},
        {"MIX", 0, 0, 127, 0, F_PCT, 0},
        {"FTYPE", N_VFTYPE, 0, VFT_N - 1, 0, F_ENUM, 0},
        {"CUTOFF", 0, 0, 127, 110, F_CUTOFF, 0},
        {"RES", 0, 0, 127, 10, F_PCT, 0},
        {"DRIVE", 0, 0, 127, 0, F_PCT, 0},
    },
    .page_title2 = {"OSC 2", "COLOR"},
    .edit2 = {
        {"BANK 2", N_TABLE_B2, 0, WT_BANKS, 0, F_ENUM, 0},
        {"WSHIFT", 0, -64, 63, 0, F_INT, 0},
        {"RING", 0, 0, 127, 0, F_PCT, 0},
        {"NOISE", 0, 0, 127, 0, F_PCT, 0},
        {"FOLD", 0, 0, 127, 0, F_PCT, 0},
        {"DRIFT", 0, 0, 127, 0, F_PCT, 0},
        {"SUB", 0, 0, 127, 0, F_PCT, 0},
        {"SUBWAV", N_TABLE_SUBW, 0, 3, 0, F_ENUM, 0},
    },
    .presets = TABLE_PRESETS,
    .npresets = NELEM(TABLE_PRESETS),
    .note_on = table_note_on,
    .render = table_render,
    .merge = ENG_MERGE_EXEX,     /* ((Coracle 1.4.10) its first EDIT pages as one */
    .knob = {P_E1, P_E5, P_ATK, P_REL},
    .keep = 0x83,                /* the filter (LP24, LADDR's s[2] s[3]: no note_on writes them), the noise */
};
