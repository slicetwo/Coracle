/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* ANALOG: two band-limited oscillators (saw / square / tri / sine / PWM),
 * noise, drive and a trapezoidal low-pass.
 * (Skiff 1.3, from Felucca 1.5) WAVE SYNC and SUB (appended: WAVE 0..4 play as they always did; firmware before reads
 * them as PWM) are two more oscillator pairs (analog_render_x):
 *   SYNC  OSC 2 a saw hard-synced to OSC 1 (a saw): it restarts with OSC 1's every cycle, band-limited at the restart
 *         (polyBLEP scaled by the step the restart makes). DTN (shown SYNC) sets OSC 2 above OSC 1, 3/16 semitone a
 *         step (127: +23.8 semitones), and the SHP routings sweep it (ENV DEST / LFO DEST SHP, the matrix's SHP: 3/16
 *         semitone a step of shape, as PWM takes them for its width): the sync sweep. MIX between the two as for
 *         every pair (OSC 2 alone at 127)
 *   SUB   OSC 1 a saw, OSC 2 a square an octave below it (detuned by DTN in cents as before): MIX (shown SUB) is the
 *         sub oscillator's level */
static const char *const N_ANALOG_WAVE[] = {"SAW", "SQR", "TRI", "SIN", "PWM", "SYNC", "SUB",
                                            "SAWSQR", "PD", "HALFSN", "STEPS"};   /* (four appended */
enum { AW_SYNC = 5, AW_SUB = 6, AW_SAWSQR = 7, AW_N = 11 };
/* (the four shapes after SUB, each set by SHAPE (LOGIC's KNOB 2, -64..63 on top of the SHAPE routings, as
 * PWM's width; 0 the middle):
 *   SAWSQR  the saw into the square (the middle: half of each)
 *   PD      phase distortion (Casio CZ): a cosine whose first half is read faster, the rest slower; from a pure
 *           cosine (the left end) to a bright, resonant saw-like edge (the right)
 *   HALFSN  a sine into its half-wave rectified form (the middle) into the full-wave one (the right: an octave up),
 *           the rectifiers' DC taken off
 *   STEPS   a sine read in 2, 4, 8, 16 or 32 steps a cycle (the left: 2, a square; the middle 8): lo-fi, aliasing on
 *           purpose
 * And LOGIC (KNOB 1) picks how RING combines OSC 1 and OSC 2 (a, b): RING a x b as ever; MIN and MAX the lower / higher
 * of the two; DIFF |a - b|; AND OR XOR the two as pulses (each on while above 0); BXOR the samples' bits XORed. RING
 * still fades into it from the mix. LOGIC and SHAPE are stored in P_LDECAY0, 1 (the lanes' DECAY: a kit's only, no
 * ANALOG track's), the engine's names on them (params.c track_desc); presets set them to 0 (RING, the middle) */
enum { AL_RING, AL_MIN, AL_MAX, AL_DIFF, AL_AND, AL_OR, AL_XOR, AL_BXOR, AL_N };
static const char *const N_ANALOG_LOGIC[] = {"RING", "MIN", "MAX", "DIFF", "AND", "OR", "XOR", "BXOR"};
_Static_assert(NELEM(N_ANALOG_LOGIC) == AL_N, "LOGIC's names");
static const param_desc_t ANALOG_LOGIC_D[2] = {{"LOGIC", N_ANALOG_LOGIC, 0, AL_N - 1, 0, F_ENUM, 0},
                                               {"SHAPE", 0, -64, 63, 0, F_BIPCT, 0}};
#define AP_LOGIC P_LDECAY0
#define AP_SHAPE P_LDECAY1
/* the shape (Q8, 0 .. 127 << 8): the routings' (m->shape) moved by SHAPE */
static inline int32_t analog_shape(const int16_t *p, const vmod_t *m)
{
    return clamp(m->shape + clamp(p[AP_SHAPE], -64, 63) * 256, 0, 127 << 8);
}
/* RING's other half: OSC 1 and OSC 2 combined by LOGIC (the DC of MIN MAX DIFF taken off, about: each a third) */
static inline int32_t analog_logic(uint32_t lg, int32_t a, int32_t b)
{
    switch (lg) {
    case AL_MIN: return (a < b ? a : b) + 10923;
    case AL_MAX: return (a > b ? a : b) - 10923;
    case AL_DIFF: { int32_t d = a - b; return (d < 0 ? -d : d) - 21845; }
    case AL_AND: return (a >= 0 && b >= 0) ? 24000 : -8000;
    case AL_OR: return (a >= 0 || b >= 0) ? 8000 : -24000;
    case AL_XOR: return (a >= 0) != (b >= 0) ? 16000 : -16000;
    case AL_BXOR: return (int32_t)(int16_t)((uint32_t)clamp(a, -32768, 32767) ^ (uint32_t)clamp(b, -32768, 32767));
    default: return (a * b) >> 15;
    }
}
static const param_desc_t ANALOG_SYNC = {"SYNC", 0, 0, 127, 10, F_INT, 0};   /* DTN's range and default */
static const param_desc_t ANALOG_SUB = {"SUB", 0, 0, 127, 64, F_PCT, 0};      /* MIX's */

/* (FTYPE past vfilter's seven: WEST's low-pass gate (eng_west.c), the filter and the level as one, a
 * vactrol's: LPG the voice's envelope opens it (RES: DEPTH, how far it shuts), PING every note strikes it open and it
 * dies away by itself (RES: DECAY), RING as PING with the filter near ringing and the strike's click into it. CUTOFF
 * its corner with the gate open. State: s[0] s[1] the filter, s[4] the gate (Q15), s[5] the note it was struck for */
static const char *const N_ANALOG_FT[] = {"LP", "LP24", "BP", "HP", "NOTCH", "LADDR", "MS20", "LPG", "PING", "RING"};
enum { AF_LPG = VFT_N, AF_PING, AF_RING, AF_N };
_Static_assert(NELEM(N_ANALOG_FT) == AF_N && VFT_N == 7, "FTYPE: vfilter's seven, then the gate's three");
static const param_desc_t ANALOG_DEPTH = {"DEPTH", 0, 0, 127, 30, F_PCT, 0};   /* RES's range and default */
static const param_desc_t ANALOG_DECAY = {"DECAY", 0, 0, 127, 30, F_TIME, 0};
static const param_desc_t *analog_desc(const track_t *t, uint32_t k)
{
    if (k == 6u && t->p[P_E4] >= AF_LPG)                /* (the gate: RES its DEPTH, DECAY */
        return t->p[P_E4] == AF_LPG ? &ANALOG_DEPTH : &ANALOG_DECAY;
    if (k == 2u && t->p[P_E0] == AW_SYNC)             /* ((Coracle 1.2.2) DETUNE, MIX: E3, E4) */
        return &ANALOG_SYNC;
    if (k == 3u && t->p[P_E0] == AW_SUB)
        return &ANALOG_SUB;
    return 0;
}

static void analog_note_on(track_t *t, voice_t *v)
{
    uint32_t sin = t->p[P_E0] == 3;
    if (sin)                                          /* ((2.7, #110) SIN: both oscillators from their zero crossing, */
        v->ph[0] = 0;                                 /* not where the voice's last note left OSC 1 (nor OSC 2 a quarter
                                                       * on: at its peak with MIX up), a click; a retrigger keeps its
                                                       * phases: voice_start) */
    v->ph[1] = sin ? 0u : v->ph[0] + 0x40000000u;
    v->s[0] = v->s[1] = 0;                            /* filter */
    if (!v->s[2])
        v->s[2] = 0x1234567 + (int32_t)v->age;        /* noise state */
    v->s[3] = 0;                                      /* SYNC: no restart pending */
    v->s[4] = v->s[5] = v->s[6] = v->s[7] = 0;        /* ((Coracle 1.2) FTYPE LP24, LADDR: their filter */
    v->ph[2] = v->ph[0];                              /* (SUBOSC) */
}

/* ((Coracle 1.2.2) the pages as the sound flows: OSC (WAVE, WAVE 2, DETUNE, MIX) and OSC 2 (XMOD, RING, NOISE,
 * NOISE TONE) the source; TONE (FTYPE, CUTOFF, RES, DRIVE) its filter, DRIVE into it; COLOR (FOLD, DRIFT, SUBOSC, SUB
 * WAVE) after it: FOLD folds what TONE gives, then the sub oscillator joins, neither filtered by TONE nor folded. Then
 * EDIT > FILTER (voice.c), then the amplitude. Key tracking: the matrix's KEY -> TONE CUT (a preset's slot 8: ktrk).
 *   WAVE 2      OSC 2's own wave (SAME: WAVE's)
 *   DETUNE      OSC 2 from OSC 1, -12.00 .. +12.00 semitones in cents (WAVE SYNC: SYNC, OSC 2 above OSC 1 in 3/16
 *               semitones, 0..127)
 *   XMOD        OSC 2 phase-modulates OSC 1 (0..half a cycle): from a growl to FM bells
 *   RING        OSC 1 x OSC 2 in place of their mix (127: the ring alone)
 *   NOISE TONE  the noise darker (left: a low-pass) or thinner (right: a high-pass); 0 as it comes
 *   FTYPE       TONE's type (vfilter.c: LP as always, LP24, BP, HP, NOTCH, LADDR, MS20)
 *   FOLD        a sine wavefolder after TONE
 *   DRIFT       each note's oscillators a little off, apart (up to +-25 cents: the note's RAND, mod.c)
 *   SUBOSC      a sub oscillator an octave below OSC 1, after FOLD; SUB WAVE its wave: SQR, SIN, TRI
 * analog_osc: the plain case (WAVE 0..4, WAVE 2 SAME, TONE LP, no XMOD RING NOISE TONE FOLD DRIFT SUBOSC), the loop as
 * it always was; else analog_render_c (WAVE 0..4) or analog_render_x (SYNC, SUB), both through analog_tail */
static const char *const N_ANALOG_W2[] = {"SAME", "SAW", "SQR", "TRI", "SIN", "TZFM",
                                          "SAWSQR", "PD", "HALFSN", "STEPS"};   /* (WAVE's four too */   /* (TZFM: OSC 2 a
                                                         * sine, XMOD its through-zero FM of OSC 1 (WEST's), DETUNE its
                                                         * ratio */
enum { AW2_TZFM = 5, AW2_N = 10 };
static const char *const N_ANALOG_SUBW[] = {"SQR", "SIN", "TRI"};
enum { AE_WAVE, AE_WAVE2, AE_DET, AE_MIX, AE_FTYPE, AE_CUT, AE_RES, AE_DRIVE };   /* P_E0 + */
enum { AX_XMOD, AX_RING, AX_NOISE, AX_NTONE, AX_FOLD, AX_DRIFT, AX_SUB, AX_SUBW };   /* P_X0 + */
#define AE(k) (p[P_E0 + AE_##k])
#define AX(k) (p[P_X0 + AX_##k])
static inline int analog_plain(const int16_t *p)
{
    return !(AE(WAVE2) | AE(FTYPE) | AX(XMOD) | AX(RING) | AX(NTONE) | AX(FOLD) | AX(DRIFT) | AX(SUB) | p[AP_SHAPE]) &&
           AE(WAVE) < AW_SYNC;                          /* (SHAPE, the four waves: analog_render_c */
}
static inline int analog_ft4(uint32_t ft) { return ft == VFT_LP24 || ft == VFT_LADDER; }
/* NOISE TONE: noise x through a one-pole by tone (-64..63), its state *z */
static inline int32_t analog_ntone(int32_t x, int32_t tone, int32_t *z)
{
    *z = clamp(*z, -32768, 32767);                    /* (its word may hold LP24's or LADDR's state from a
                                                       * FTYPE turned while the note sounds: no overflow */
    if (tone < 0) {                                   /* low-pass: 127 Hz at -64 */
        *z += mulq15(x - *z, 32767 - (-tone) * 500);
        return *z;
    }
    *z += mulq15(x - *z, 32767 - tone * 500);         /* high-pass: what a low-pass (from ~20 kHz at 1 down to ~150 */
    return x - *z;                                    /* Hz at 63) leaves out */
}
/* after the source: b[] (the signal into TONE, halved) through TONE (FTYPE: LP and the 2-word TYPEs on s[0..1], LP24
 * and LADDR on s[4..7]), its soft knee, FOLD, the sub oscillator (OSC 1's step inc1, an octave down), the amplitude */
static void analog_tail(track_t *t, voice_t *v, int32_t *b, int32_t *out, uint32_t n, const vmod_t *m, int32_t cut,
                        uint32_t inc1)
{
    const int16_t *p = t->p;
    vf_coef_t c;
    uint32_t ft = (uint32_t)clamp(AE(FTYPE), 0, AF_N - 1), i, ph2 = v->ph[2], inc3 = inc1 >> 1;
    uint32_t sw = (uint32_t)clamp(AX(SUBW), 0, 2);
    int32_t fd = AX(FOLD), sl = AX(SUB) * 200;
    if (ft >= AF_LPG) {                                  /* (the low-pass gate (eng_west.c's) */
        int32_t g0 = clamp(v->s[4], 0, 32767), g1, open, kick = 0, reso = 12, res = clamp(AE(RES), 0, 127);
        tsvf_t flt;
        if (ft == AF_LPG) {                              /* the envelope opens it, DEPTH how far it shuts */
            int32_t d = res * 258;
            open = 32767 - d + mulq15(d, clamp(m->envq15, 0, 32767));
            g0 = g1 = 32767;
        } else {                                         /* struck: the vactrol */
            if (v->s[5] != (int32_t)v->age) {            /* a note: open over this block */
                v->s[5] = (int32_t)v->age;
                g1 = 32767;
                kick = ft == AF_RING ? 16000 : 0;
            } else {                                     /* falling at DECAY's rate, a third of it as it nears shut */
                uint32_t k = ENV_EXP[40 + res * 87 / 127];
                g1 = g0 - mulq16(g0, (k * (uint32_t)(10923 + g0 * 2 / 3)) >> 15);
            }
            open = g1;
            if (ft == AF_RING)
                reso = 126;
        }
        tsvf_coef(&flt, clamp(mulq15(clamp(cut, 0, 127 << 8), open), 0, 127 << 8), reso);
        for (i = 0; i < n; i++) {
            int32_t s = b[i];
            if (ft != AF_LPG)                            /* the gate's level, along the block */
                s = mulq15(s, g0 + (((g1 - g0) * (int32_t)i) >> CTL_LOG2));
            s += kick;
            kick = 0;
            b[i] = tsvf_lp(&flt, s, &v->s[0], &v->s[1]);
        }
        v->s[4] = g1;
    } else {
        vf_coef(&c, ft, cut, AE(RES));
        vf_run(&c, b, n, analog_ft4(ft) ? &v->s[4] : &v->s[0]);
    }
    for (i = 0; i < n; i++) {
        int32_t y = soft_knee(b[i], 16000) << 1;
        if (fd)
            y = ex_fold(y, fd);
        if (sl) {
            y += mulq15(sw == 1u ? osc_sine(ph2) : sw == 2u ? osc_tri(ph2) : osc_pulse(ph2, inc3, 0x80000000u), sl);
            ph2 += inc3;
        }
        out[i] += voice_amp2(y, m, i);
    }
    v->ph[2] = ph2;
}
/* WAVE SYNC / SUB: OSC 1 a saw, OSC 2 the synced saw / the sub square; then RING, the noise, DRIVE, analog_tail */
static __attribute__((noinline)) void analog_render_x(track_t *t, voice_t *v, int32_t *out, uint32_t n,
                                                      const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t sub = AE(WAVE) == AW_SUB, i, ft = (uint32_t)clamp(AE(FTYPE), 0, VFT_N - 1);
    int32_t det = AE(DET), mix = AE(MIX), noise = AX(NOISE), tone = AX(NTONE);
    int32_t cut = (AE(CUT) << 8) + m->cutoff;
    int32_t drive = 32768 + AE(DRIVE) * 512, drv = AE(DRIVE);
    int32_t m2 = mix * 258, m1 = 32767 - m2;
    int32_t nz = noise * 200, rg = AX(RING) * 258, dr = AX(DRIFT);
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], inc1 = m->inc, inc2;
    int32_t nst = v->s[2], *nzz = analog_ft4(ft) ? &v->s[0] : &v->s[7];   /* (NOISE TONE: the pair TONE leaves) */
    int32_t jl = v->s[3];                             /* SYNC: 1 + the step of a restart a sample ago (16 bits), 0 none */
    uint32_t lg = (uint32_t)clamp(p[AP_LOGIC], 0, AL_N - 1);
    int32_t bf[CTL];
    if (n > CTL)
        n = CTL;
    if (dr)                                           /* DRIFT: OSC 1 off a little; OSC 2 follows */
        inc1 = cents_inc(m->pitch16, ex_drift(v, dr, 0), m->fine);
    if (sub) {                                        /* an octave below OSC 1, DETUNE in cents */
        inc2 = (det ? cents_inc(m->pitch16, det, 0) : inc1) >> 1;
    } else {                                          /* SYNC and the shape above OSC 1, 3/16 semitone a step */
        inc2 = pitch_inc(clamp(m->pitch16 + clamp(det, 0, 127) * 3 + (((analog_shape(p, m) - (64 << 8)) * 3) >> 8), 0,
                               2047));                /* (SHAPE too */
        if (m->fine)
            inc2 += (uint32_t)((int32_t)(inc2 >> 12) * m->fine);
    }
    for (i = 0; i < n; i++) {
        int32_t a = osc_saw(ph0, inc1), b, s;
        if (sub) {
            b = osc_pulse(ph1, inc2, 0x80000000u);
        } else {
            int32_t bl = blep(ph1, inc2);
            if (jl) {                                 /* just restarted: the step was jl - 1, not a whole cycle */
                bl = (bl * ((jl - 1) >> 1)) >> 15;
                jl = 0;
            }
            b = (int32_t)(ph1 >> 16) - 32768 - bl;
            if (ph0 > 0xFFFFFFFFu - inc1)             /* OSC 1 restarts it before the next sample: round that step */
                b -= (blep(ph0, inc1) * (int32_t)(ph1 >> 17)) >> 15;
        }
        ph0 += inc1;
        ph1 += inc2;
        if (!sub && ph0 < inc1) {                     /* OSC 1 wrapped: OSC 2 restarts at the same point */
            uint32_t f = ph0 / ((inc1 >> 16) | 1u);   /* the part of a sample since, 0..65535 */
            uint32_t at = ph1 - f * (inc2 >> 16);     /* OSC 2 at the wrap */
            jl = (int32_t)(at >> 16) + 1;
            ph1 = f * (inc2 >> 16);
        }
        s = mulq15(a, m1) + mulq15(b, m2);
        if (rg)
            s += mulq15(analog_logic(lg, a, b) - s, rg);   /* (LOGIC: RING's a x b, or another */
        if (nz) {
            int32_t w = (int32_t)(noise32(&nst) >> 17) - 16384;
            s += mulq15(tone ? analog_ntone(w, tone, nzz) : w, nz);
        }
        if (drv)
            s = softclip(((s >> 2) * (drive >> 2)) >> 11);
        bf[i] = s >> 1;
    }
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->s[2] = nst;
    v->s[3] = jl;
    analog_tail(t, v, bf, out, n, m, cut, inc1);
}

/* WAVE 0..4 with any of the extras: OSC 2 its own wave, XMOD, RING, the noise's tone, DRIFT; DRIVE; analog_tail */
/* (a block's shape, worked out once: PWM's width, the blend (Q15), PD's knee and its two slopes, STEPS'
 * mask */
typedef struct {
    uint32_t pw, sq, k, mask, half;
    uint64_t g1, g2;
} ashape_t;
static void analog_shape_of(ashape_t *h, int32_t shape)   /* (Q8, 0 .. 127 << 8) */
{
    uint32_t bits;
    h->pw = 0x80000000u + (uint32_t)((shape - (64 << 8)) << 15);
    h->sq = (uint32_t)(shape + (shape >> 7));          /* 0 .. 32766 */
    h->k = 0x80000000u - (uint32_t)(((uint64_t)0x7A000000u * h->sq) >> 15);   /* PD: the knee, 1/2 .. 1/43 of a cycle */
    h->g1 = ((uint64_t)0x80000000u << 24) / (h->k >> 8);
    h->g2 = ((uint64_t)0x80000000u << 24) / ((0u - h->k) >> 8);
    bits = 1u + h->sq * 5u / 32767u;                   /* STEPS: 2 .. 32 a cycle */
    bits = bits > 5u ? 5u : bits;
    h->mask = ~((1u << (32u - bits)) - 1u);
    h->half = 1u << (31u - bits);
}
enum { AS_SAWSQR = 5, AS_PD, AS_HALFSN, AS_STEPS };    /* analog_wave's after PWM */
static inline int32_t analog_wave(uint32_t w, uint32_t ph, uint32_t inc, const ashape_t *h)
{
    switch (w) {
    case 1: return osc_pulse(ph, inc, 0x80000000u);
    case 2: return osc_tri(ph);
    case 3: return osc_sine(ph);
    case 4: return osc_pulse(ph, inc, h->pw);
    case AS_SAWSQR: {
        int32_t a = osc_saw(ph, inc), b = osc_pulse(ph, inc, 0x80000000u);
        return a + ((((b - a) >> 1) * (int32_t)h->sq) >> 14);   /* (the halves: no overflow past a blep's) */
    }
    case AS_PD: {                                      /* the phase bent at the knee: fast to it, slow after */
        uint32_t q = ph < h->k ? (uint32_t)(((uint64_t)(ph >> 8) * h->g1) >> 24)
                               : 0x80000000u + (uint32_t)(((uint64_t)((ph - h->k) >> 8) * h->g2) >> 24);
        return osc_sine(q + 0x40000000u);              /* (a cosine: from its top, no edge at the wrap) */
    }
    case AS_HALFSN: {
        int32_t y = osc_sine(ph), r = y > 0 ? y : 0, a = y < 0 ? -y : y, t = (int32_t)h->sq;
        if (t < 16384)
            return y + (((r - y) * t) >> 14) - ((10430 * t) >> 14);
        t -= 16384;
        return r + (((a - r) * t) >> 14) - 10430 - ((10430 * t) >> 14);
    }
    case AS_STEPS: return osc_sine((ph & h->mask) + h->half);
    default: return osc_saw(ph, inc);
    }
}
/* WAVE (0..4, 7..10) -> analog_wave's number; WAVE 2 (SAME, then SAW .. SIN, TZFM, the four) likewise */
static inline uint32_t analog_w1(int32_t w) { return w < AW_SYNC ? (uint32_t)w : (uint32_t)w - 2u; }
static __attribute__((noinline)) void analog_render_c(track_t *t, voice_t *v, int32_t *out, uint32_t n,
                                                      const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t tz = AE(WAVE2) == AW2_TZFM, w1 = analog_w1(AE(WAVE)), i;
    uint32_t w2 = tz ? 3u : AE(WAVE2) ? (uint32_t)AE(WAVE2) - 1u : w1;   /* (TZFM: OSC 2 a sine; the four */
    uint32_t lg = (uint32_t)clamp(p[AP_LOGIC], 0, AL_N - 1);
    ashape_t h;
    uint32_t ft = (uint32_t)clamp(AE(FTYPE), 0, VFT_N - 1);
    int32_t det = AE(DET), mix = AE(MIX), noise = AX(NOISE), tone = AX(NTONE), dr = AX(DRIFT);
    int32_t cut = (AE(CUT) << 8) + m->cutoff;
    int32_t drive = 32768 + AE(DRIVE) * 512, drv = AE(DRIVE);
    int32_t m2 = mix * 258, m1 = 32767 - m2, nz = noise * 200;
    int32_t xm = AX(XMOD), rg = AX(RING) * 258;
    uint32_t inc1 = dr ? cents_inc(m->pitch16, ex_drift(v, dr, 0), m->fine) : m->inc;
    uint32_t inc2 = det || dr ? cents_inc(m->pitch16, det + ex_drift(v, dr, 1), m->fine) : inc1;
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1];
    int32_t nst = v->s[2], *nzz = analog_ft4(ft) ? &v->s[0] : &v->s[7], bf[CTL];
    if (n > CTL)
        n = CTL;
    analog_shape_of(&h, analog_shape(p, m));
    for (i = 0; i < n; i++) {
        int32_t b = analog_wave(w2, ph1, inc2, &h), a, s;
        if (tz) {                                        /* (TZFM: XMOD the index, up to 4, through zero */
            a = analog_wave(w1, ph0, inc1, &h);
            ph0 += inc1 + ((uint32_t)((int32_t)(inc1 >> 14) * ((b * xm * 129) >> 15)) << 2);
        } else {
            a = analog_wave(w1, xm ? ph0 + ((uint32_t)(b * xm) << 9) : ph0, inc1, &h);   /* (XMOD: up to half a cycle) */
            ph0 += inc1;
        }
        ph1 += inc2;
        s = mulq15(a, m1) + mulq15(b, m2);
        if (rg)
            s += mulq15(analog_logic(lg, a, b) - s, rg);   /* (LOGIC */
        if (nz) {
            int32_t w = (int32_t)(noise32(&nst) >> 17) - 16384;
            s += mulq15(tone ? analog_ntone(w, tone, nzz) : w, nz);
        }
        if (drv)
            s = softclip(((s >> 2) * (drive >> 2)) >> 11);
        bf[i] = s >> 1;
    }
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->s[2] = nst;
    analog_tail(t, v, bf, out, n, m, cut, inc1);
}

/* the plain case: the loop as it always was */
static inline __attribute__((always_inline)) void analog_osc(track_t *t, voice_t *v, int32_t *out, uint32_t n,
                                                             const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t wave = (uint32_t)AE(WAVE), i;
    int32_t det = AE(DET), mix = AE(MIX), noise = AX(NOISE);
    int32_t cut = (AE(CUT) << 8) + m->cutoff;
    tsvf_t flt;
    int32_t drive = 32768 + AE(DRIVE) * 512;                     /* 1x .. 3x */
    uint32_t inc1 = m->inc;
    uint32_t inc2 = det ? cents_inc(m->pitch16, det, 0) : inc1;      /* DETUNE in cents */
    uint32_t pw = 0x80000000u + (uint32_t)((m->shape - (64 << 8)) << 15);
    int32_t m2 = mix * 258, m1 = 32767 - m2;                    /* osc mix Q15 */
    int32_t nz = noise * 200, drv = AE(DRIVE);
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1];                  /* state in locals: out[] may alias v->s[] */
    int32_t ic1 = v->s[0], ic2 = v->s[1], nst = v->s[2];
    tsvf_coef(&flt, cut, AE(RES));
    for (i = 0; i < n; i++) {
        int32_t a, b, s;
        switch (wave) {
        case 1:
            a = osc_pulse(ph0, inc1, 0x80000000u);
            b = osc_pulse(ph1, inc2, 0x80000000u);
            break;
        case 2:
            a = osc_tri(ph0);
            b = osc_tri(ph1);
            break;
        case 3:
            a = osc_sine(ph0);
            b = osc_sine(ph1);
            break;
        case 4:
            a = osc_pulse(ph0, inc1, pw);
            b = osc_pulse(ph1, inc2, pw);
            break;
        default:
            a = osc_saw(ph0, inc1);
            b = osc_saw(ph1, inc2);
            break;
        }
        ph0 += inc1;
        ph1 += inc2;
        s = mulq15(a, m1) + mulq15(b, m2);
        if (nz)
            s += mulq15((int32_t)(noise32(&nst) >> 17) - 16384, nz);
        if (drv)
            s = softclip(((s >> 2) * (drive >> 2)) >> 11);   /* pre-shifts: drive is up to 3x, no overflow */
        {   /* filter, linear up to half scale, then a soft knee (only resonance peaks saturate); soft_knee()
             * written out: the host compiler makes this loop 1 % slower with the call */
            int32_t y = tsvf_lp(&flt, s >> 1, &ic1, &ic2);
            int32_t a = y < 0 ? -y : y;
            if (a > 16000) {
                a = 16000 + (softclip((a - 16000) * 2) >> 1);
                y = y < 0 ? -a : a;
            }
            s = y << 1;
        }
        out[i] += voice_amp2(s, m, i);
    }
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->s[0] = ic1;
    v->s[1] = ic2;
    v->s[2] = nst;
}
static void analog_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    if (t->p[P_E0] == AW_SYNC || t->p[P_E0] == AW_SUB)   /* (the four after them: analog_render_c */
        analog_render_x(t, v, out, n, m);
    else if (!analog_plain(t->p))
        analog_render_c(t, v, out, n, m);
    else
        analog_osc(t, v, out, n, m);
}

static const preset_t ANALOG_PRESETS[] = {
    {"SAW LEAD", {0, 0, 12, 64, 0, 90, 30, 10}, {4, 70, 100, 50}, 20, 1, FX(0, 10, 45, 30), TAG(PT_LEAD), KT(16)},
    {"SOFT PAD", {0, 0, 20, 64, 0, 60, 10, 0}, {80, 90, 110, 95}, 10, 0, FX(0, 60, 20, 70), TAG(PT_PAD), XV(0, 0, 4), KT(8)},
    {"SQR BASS", {1, 0, 0, 0, 0, 50, 70, 40}, {0, 60, 40, 30}, 30, 1, FX(5, 0, 10, 10), TAG(PT_BASS), KT(16)},
    {"PWM STR", {4, 0, 8, 40, 0, 75, 20, 0}, {60, 80, 110, 85}, 8, 0, FX(0, 50, 20, 60), TAG(PT_PAD), KT(12)},
    {"ACID", {0, 0, 0, 0, 0, 50, 100, 25}, {0, 55, 20, 30}, 48, 1, FX(20, 0, 45, 15), TAG(PT_BASS), KT(16)},
    {"SINE KEY", {3, 0, 6, 50, 0, 127, 0, 0}, {2, 80, 30, 70}, 0, 0, FX(0, 30, 25, 40), TAG(PT_KEYS)},
    {"RAVE", {4, 0, 30, 64, 0, 85, 20, 30}, {20, 80, 110, 60}, 10, 1, FX(30, 40, 30, 30), TAG(PT_LEAD), KT(16)},
    {"SUB BASS", {3, 0, 0, 0, 0, 40, 0, 20}, {0, 60, 100, 20}, 0, 1, FX(0, 0, 0, 10), TAG(PT_BASS)},
    {"SYNTH PLUCK", {0, 0, 8, 50, 0, 30, 40, 0}, {0, 88, 0, 60}, 55, 0, FX(0, 20, 50, 30), TAG(PT_PLUCK), KT(16)},
    {"SYNTH BRASS", {0, 0, 10, 64, 0, 45, 20, 10}, {35, 70, 90, 45}, 40, 0, FX(0, 20, 20, 40), TAG(PT_LEAD), KT(16)},
    {"WIND SWEEP", {0, 0, 0, 0, 0, 30, 90, 0}, {60, 90, 60, 80}, 50, 0, FX(0, 30, 30, 70), TAG(PT_FX), XV(0, 0, 90)},
    {"STRINGS", {4, 0, 6, 64, 0, 92, 8, 0}, {48, 90, 118, 72}, 6, 0, FX(0, 95, 15, 55), MORE({P_LD_SHP, 20}, {P_LRATE, 72}, {P_LD_PIT, 8}, {P_LFADE, 80}), TAG(PT_PAD), KT(12)},   /* ((Skiff phase 9) as SOFT PAD to the ear: a bright string
                                                                         * machine now, its PWM moving, a late vibrato) */
    /* (Skiff) for the themes: CRYPT (dungeon synth), NEON (synthwave), QUARK (particles) */
    {"BONE FLUTE", {2, 0, 3, 30, 0, 84, 15, 0}, {56, 80, 110, 64}, 6, 1, FX(0, 15, 30, 85), MORE({P_LRATE, 84}, {P_LFADE, 90}, {P_LD_PIT, 8}), TAG(PT_LEAD), XV(0, 0, 22), KT(16)},
    {"WAR HORN", {0, 0, 5, 64, 0, 42, 12, 20}, {72, 80, 110, 80}, 30, 1, FX(0, 10, 10, 90), MORE({P_LRATE, 80}, {P_LFADE, 96}, {P_LD_PIT, 8}), TAG(PT_LEAD), XV(0, 0, 4), KT(16)},
    {"DARK STRINGS", {1, 0, 4, 64, 0, 40, 34, 22}, {100, 90, 120, 105}, 10, 0, FX(0, 30, 0, 110), MORE({P_LRATE, 31}, {P_LD_FLT, 8}, {P_LD_PIT, 8}, {P_LFADE, 110}), TAG(PT_PAD), XV(0, 0, 6), KT(10)},   /* ((phase 9) hollow and dark, a slow swell) */
    {"NIGHT BASS", {0, 0, 7, 64, 0, 40, 35, 15}, {0, 64, 50, 30}, 45, 1, FX(0, 5, 10, 8), TAG(PT_BASS), KT(16)},
    {"NEON LEAD", {0, 0, 14, 64, 0, 92, 25, 12}, {6, 70, 110, 55}, 14, 1, FX(0, 25, 55, 40), MORE({P_LRATE, 86}, {P_LFADE, 92}, {P_LD_PIT, 11}, {P_GLIDE, 28}), TAG(PT_LEAD), KT(16)},
    {"SUNSET PAD", {4, 0, 9, 55, 0, 74, 15, 0}, {78, 90, 115, 92}, 10, 0, FX(0, 85, 25, 70), MORE({P_LWAVE, 1}, {P_LRATE, 52}, {P_LD_SHP, 48}), TAG(PT_PAD), KT(12)},
    {"HERO BRASS", {0, 0, 16, 64, 0, 50, 18, 8}, {50, 75, 95, 55}, 44, 0, FX(0, 45, 20, 45), TAG(PT_PAD), KT(14)},
    {"SYN TOM", {3, 0, 0, 0, 0, 127, 0, 25}, {0, 76, 0, 60}, 0, 0, FX(0, 0, 10, 45), MORE({P_ED_PIT, 63}), TAG(PT_DRUM), XV(0, 0, 6)},
    {"QUANTA", {3, 0, 0, 0, 0, 127, 0, 0}, {0, 64, 127, 50}, 0, 1, FX(0, 0, 55, 35), MORE({P_LWAVE, 4}, {P_LRATE, 96}, {P_LD_PIT, 50}), TAG(PT_FX)},
    /* (Skiff phase 9) more for every engine: basses, kits */
    {"REESE", {0, 0, 40, 64, 0, 52, 15, 30}, {0, 64, 127, 30}, 10, 1, FX(10, 20, 5, 10), MORE({P_LRATE, 31}, {P_LD_FLT, 8}), TAG(PT_BASS), KT(8)},
    {"DRIVE BASS", {0, 0, 14, 64, 0, 62, 20, 10}, {0, 64, 64, 25}, 24, 1, FX(40, 0, 5, 5), MORE({P_DTYPE, 1}, {P_DTONE, -32}), TAG(PT_BASS), KT(16)},
    /* (1.3) WAVE SYNC: the envelope sweeps the synced saw (ENV DEST SHAPE); SUB: a saw on its square an octave down */
    {"HARD SYNC", {5, 0, 36, 96, 0, 88, 24, 12}, {2, 70, 96, 40}, 16, 1, FX(0, 15, 40, 30), MORE({P_ED_SHP, 44}, {P_GLIDE, 20}), TAG(PT_LEAD), KT(16)},
    {"SUB SAW", {6, 0, 0, 80, 0, 70, 22, 6}, {0, 60, 110, 22}, 20, 1, FX(0, 0, 5, 10), TAG(PT_BASS), KT(16)},
};

static const engine_t ENG_ANALOG = {
    .name = "ANALOG",
    .page_title = {"OSC", "TONE"},   /* ((Coracle 1.2.2) EDIT 1, EDIT 2; the pages: OSC, OSC 2, TONE, COLOR */
    .edit = {
        {"WAVE", N_ANALOG_WAVE, 0, AW_N - 1, 0, F_ENUM, 0},   /* ((1.3) SYNC SUB appended; the four) */
        {"WAVE 2", N_ANALOG_W2, 0, AW2_N - 1, 0, F_ENUM, 0},
        {"DETUNE", 0, -1200, 1200, 10, F_CENT, 0},  /* ((Coracle 1.2.2) cents, shown in semitones: +-12.00) */
        {"MIX", 0, 0, 127, 64, F_PCT, 0},
        {"FTYPE", N_ANALOG_FT, 0, AF_N - 1, 0, F_ENUM, 0},   /* (LPG PING RING appended */
        {"CUTOFF", 0, 0, 127, 90, F_CUTOFF, 0},
        {"RES", 0, 0, 127, 30, F_PCT, 0},
        {"DRIVE", 0, 0, 127, 0, F_PCT, 0},
    },
    .page_title2 = {"OSC 2", "COLOR"},
    .edit2 = {
        {"XMOD", 0, 0, 127, 0, F_PCT, 0},
        {"RING", 0, 0, 127, 0, F_PCT, 0},
        {"NOISE", 0, 0, 127, 0, F_PCT, 0},
        {"NTONE", 0, -64, 63, 0, F_BIPCT, 0},
        {"FOLD", 0, 0, 127, 0, F_PCT, 0},
        {"DRIFT", 0, 0, 127, 0, F_PCT, 0},
        {"SUBOSC", 0, 0, 127, 0, F_PCT, 0},
        {"SUBWAV", N_ANALOG_SUBW, 0, 2, 0, F_ENUM, 0},
    },
    .presets = ANALOG_PRESETS,
    .npresets = NELEM(ANALOG_PRESETS),
    .note_on = analog_note_on,
    .render = analog_render,
    .merge = ENG_MERGE_EXEX,     /* ((Coracle 1.5.0) its first EDIT pages as one */
    .desc = analog_desc,
    .knob = {P_E5, P_E6, P_ATK, P_REL},   /* (CUTOFF RES) */
    .keep = 0xF3,                /* the filter ((Coracle 1.2) FTYPE LP24, LADDR's too) */
};
