/* (Coracle 1.2) EDIT > FILTER (vfilter.c, voice.c track_render): OFF changes nothing; LP darkens, HP thins, BP, NOTCH,
 * LP24, LADDR, MS20 each as named; every TYPE bounded at full RESONANCE across the range; one voice: NOTE and TRACK
 * the same; ENV AMT sweeps with ENV 2 (NOTE: each note its own); KEYTRK opens it with the note */
#define main hostsim_main
#include "hostsim.c"
#undef main

#define ENGI_ANALOG 0u                                 /* (engines.c: 0) */
static int bad;
static int check(const char *what, int ok)
{
    printf("vfilter: %-90s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
    return ok;
}

#define NB 64u                                        /* blocks a render */
static int32_t out[NB * CTL];

static void one(uint32_t e, uint32_t pi)               /* track 1 alone, engine e's preset pi */
{
    uint32_t p;
    memset(trk, 0, sizeof trk);
    memset(&song, 0, sizeof song);
    host_tracks_init();
    for (p = 0; p < NPART; p++) host_preset(&trk[p], 0, 0);
    host_preset(&trk[0], e, pi);
    trk[0].p[P_SPRD] = 0;
    trk[0].p[P_VOICE] = V_POLY;                       /* (a mono preset's LEGATO: the chords here are chords) */
}
static void play(const uint8_t *notes, uint32_t nn, uint32_t blocks, uint32_t later)   /* notes on (the last `later`
                                                       * blocks in), blocks of track 1 into out */
{
    uint32_t b, i;
    for (i = 0; i + (later ? 1u : 0u) < nn; i++)
        trk_note_on(&trk[0], notes[i], 100);
    for (b = 0; b < blocks; b++) {
        if (later && b == later)
            trk_note_on(&trk[0], notes[nn - 1u], 100);
        track_render(&trk[0], out + b * CTL, CTL);
    }
}
static double energy(uint32_t from, uint32_t to)      /* the level */
{
    double s = 0;
    uint32_t i;
    for (i = from; i < to; i++) s += (double)out[i] * out[i];
    return s / (to - from);
}
static double hi(uint32_t from, uint32_t to)          /* the highs: the first difference's level */
{
    double s = 0;
    uint32_t i;
    for (i = from + 1u; i < to; i++) s += (double)(out[i] - out[i - 1u]) * (out[i] - out[i - 1u]);
    return s / (to - from);
}
static double lo(uint32_t from, uint32_t to)          /* the lows: a 32-sample average's level */
{
    double s = 0, a = 0;
    uint32_t i;
    for (i = from; i < to; i++) {
        a += (out[i] - a) / 32.0;
        s += a * a;
    }
    return s / (to - from);
}
static int32_t peak(void)
{
    int32_t m = 0;
    uint32_t i;
    for (i = 0; i < NB * CTL; i++) m = out[i] > m ? out[i] : -out[i] > m ? -out[i] : m;
    return m;
}

static const uint8_t C3[1] = {48};

static void filt(uint32_t mode, uint32_t type, int32_t cut, int32_t res)
{
    trk[0].p[P_VFMODE] = (int16_t)mode;
    trk[0].p[P_VFTYPE] = (int16_t)type;
    trk[0].p[P_VFCUT] = (int16_t)cut;
    trk[0].p[P_VFRES] = (int16_t)res;
    trk[0].p[P_VFKEY] = 0;
    trk[0].p[P_VFENV] = 0;
}

int main(void)
{
    static int32_t dry[NB * CTL];
    double e0, h0, l0;
    uint32_t t, c, r;
    int ok;
    const uint32_t A = 8u * CTL, Z = NB * CTL;        /* (past the attack) */

    one(ENGI_ANALOG, 0);                               /* (SAW LEAD) */
    play(C3, 1, NB, 0);
    memcpy(dry, out, sizeof dry);
    e0 = energy(A, Z); h0 = hi(A, Z); l0 = lo(A, Z);
    one(ENGI_ANALOG, 0);
    trk[0].p[P_VFTYPE] = VFT_LADDER; trk[0].p[P_VFCUT] = 3; trk[0].p[P_VFRES] = 127; trk[0].p[P_VFENV] = 40;
    play(C3, 1, NB, 0);                                /* (MODE OFF: the rest of it ignored) */
    check("MODE OFF: the sound bit for bit as without the FILTER (its other values set)", !memcmp(out, dry, sizeof dry));

    one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LP, 30, 0); play(C3, 1, NB, 0);
    check("NOTE LP, CUTOFF 30: the highs well down (under a fifth), the level down less", hi(A, Z) < h0 / 5 &&
          energy(A, Z) > e0 / 20);
    one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_HP, 90, 0); play(C3, 1, NB, 0);
    check("NOTE HP, CUTOFF 90: the lows taken far more than the highs (their share under a tenth of the highs')",
          lo(A, Z) / l0 < hi(A, Z) / h0 / 10 && hi(A, Z) > 0);
    one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LP, 127, 0); play(C3, 1, NB, 0);
    check("NOTE LP, CUTOFF 127: about the dry sound (the level within 30 %)", energy(A, Z) > e0 * 0.7 &&
          energy(A, Z) < e0 * 1.3);
    {
        double hl, h24, hlad;
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LP, 50, 0); play(C3, 1, NB, 0); hl = hi(A, Z);
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LP24, 50, 0); play(C3, 1, NB, 0); h24 = hi(A, Z);
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LADDER, 50, 0); play(C3, 1, NB, 0); hlad = hi(A, Z);
        check("  LP24 and LADDR at the same CUTOFF: steeper, fewer highs than LP", h24 < hl && hlad < hl);
    }
    {
        double eb, en;
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_BP, 60, 60); play(C3, 1, NB, 0); eb = energy(A, Z);
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_NOTCH, 60, 0); play(C3, 1, NB, 0); en = energy(A, Z);
        check("  BP: a band, quieter than the whole; NOTCH: most of it through", eb < e0 && eb > 0 && en > e0 * 0.4);
    }
    for (ok = 1, t = 0; t < VFT_N; t++)                /* full RESONANCE, the range across: bounded, sounding */
        for (c = 0; c <= 127u; c += 127u / 4u)
            for (r = 0; r <= 127u; r += 127u) {
                int32_t pk;
                one(ENGI_ANALOG, 0); filt(VFM_NOTE, t, (int32_t)c, (int32_t)r); play(C3, 1, NB, 0);
                pk = peak();
                ok &= pk < 600000;
                if (!(pk < 600000))
                    printf("  TYPE %u CUT %u RES %u: peak %d\n", t, c, r, pk);
            }
    check("every TYPE, CUTOFF 0..127, RES 0 and 127: bounded (under 4x a voice's top)", ok);
    {
        static int32_t note[NB * CTL];
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_MS20, 70, 110); play(C3, 1, NB, 0);
        memcpy(note, out, sizeof note);
        one(ENGI_ANALOG, 0); filt(VFM_TRACK, VFT_MS20, 70, 110); play(C3, 1, NB, 0);
        check("one voice: NOTE and TRACK the same, bit for bit", !memcmp(out, note, sizeof note));
    }
    {                                                  /* ENV AMT: ENV 2 a quick decay to 0, the filter closing */
        double early, late;
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LP, 20, 0);
        trk[0].p[P_VFENV] = 63;
        trk[0].p[P_EG2_ATK] = 0; trk[0].p[P_EG2_DEC] = 40; trk[0].p[P_EG2_SUS] = 0;
        play(C3, 1, NB, 0);
        early = hi(2u * CTL, 8u * CTL); late = hi(Z - 8u * CTL, Z);
        check("ENV AMT +63: ENV 2 opens it at the note, closes as it decays (highs early > 4x late)", early > late * 4);
    }
    {                                                  /* NOTE: a later note's sweep its own; TRACK: the newest's for all */
        static const uint8_t TWO[2] = {48, 55};
        double note_hi, track_hi;
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LP, 15, 0);
        trk[0].p[P_VFENV] = 63; trk[0].p[P_EG2_ATK] = 0; trk[0].p[P_EG2_DEC] = 30; trk[0].p[P_EG2_SUS] = 0;
        play(TWO, 2, NB, 32);
        note_hi = hi(33u * CTL, 40u * CTL);
        one(ENGI_ANALOG, 0); filt(VFM_TRACK, VFT_LP, 15, 0);
        trk[0].p[P_VFENV] = 63; trk[0].p[P_EG2_ATK] = 0; trk[0].p[P_EG2_DEC] = 30; trk[0].p[P_EG2_SUS] = 0;
        play(TWO, 2, NB, 32);
        track_hi = hi(33u * CTL, 40u * CTL);
        check("a second note: TRACK opens the first one's sound again too (more highs than NOTE)", track_hi > note_hi);
    }
    {
        static const uint8_t HIGH[1] = {84};
        double h_off, h_on;
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LP, 40, 0); play(HIGH, 1, NB, 0); h_off = hi(A, Z);
        one(ENGI_ANALOG, 0); filt(VFM_NOTE, VFT_LP, 40, 0); trk[0].p[P_VFKEY] = 127; play(HIGH, 1, NB, 0);
        h_on = hi(A, Z);
        check("KEYTRK 127: a high note's filter opened with it (more highs than KEYTRK 0)", h_on > h_off * 2);
    }
    {                                                  /* every engine: NOTE LP plays, bounded */
        uint32_t e;
        for (ok = 1, e = 0; e < NENGINES; e++) {
            if (!eng_ok(e) || drum_engine(e))
                continue;
            one(e, 0); filt(VFM_NOTE, VFT_LADDER, 60, 100); play(C3, 1, NB, 0);
            ok &= peak() < 600000;
            one(e, 0); filt(VFM_TRACK, VFT_MS20, 60, 127); play(C3, 1, NB, 0);
            ok &= peak() < 600000;
        }
        check("every engine through NOTE LADDR and TRACK MS20: bounded", ok);
    }
    printf(bad ? "VFILTER TEST FAILED\n" : "vfilter tests passed\n");
    return bad != 0;
}
