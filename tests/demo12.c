/* (Coracle 1.2) a listening demo of the new sound design (not a test): each part a few seconds through the whole
 * mix (FX included), written to one WAV. cc -O2 -w -Ibuild/gen -Ifirmware/src -o demo12 tests/demo12.c -lm */
#define main hostsim_main
#include "hostsim.c"
#undef main

static FILE *wf;
static uint32_t nframes;

static uint32_t eng_named(const char *n)
{
    uint32_t e;
    for (e = 0; e < NENGINES && strcmp(ENGINES[e]->name, n); e++)
        ;
    return e;
}
static void setup(const char *engine, uint32_t preset)
{
    uint32_t p;
    memset(trk, 0, sizeof trk);
    host_tracks_init();
    for (p = 0; p < NPART; p++) host_preset(&trk[p], 0, 0);
    host_preset(&trk[0], eng_named(engine), preset);
}
/* blocks of the mix; each block f(b) may move a knob */
static void run(uint32_t blocks, void (*f)(uint32_t b, uint32_t n))
{
    static int32_t o[2 * CTL];
    uint32_t b, i;
    for (b = 0; b < blocks; b++) {
        if (f)
            f(b, blocks);
        mix_block(o, CTL);
        for (i = 0; i < CTL; i++)
            wav_put(wf, o[2 * i], o[2 * i + 1]);
        nframes += CTL;
    }
}
#define SEC(s) ((uint32_t)((s) * FS / CTL))
static void notes_on(const uint8_t *n, uint32_t k) { while (k--) trk_note_on(&trk[0], n[k], 100); }
static void notes_off(const uint8_t *n, uint32_t k) { while (k--) trk_note_off(&trk[0], n[k]); }
static int32_t ramp(uint32_t b, uint32_t n, int32_t a, int32_t z) { return a + (z - a) * (int32_t)b / (int32_t)(n - 1u); }

static void xmod_sweep(uint32_t b, uint32_t n) { trk[0].p[P_X0] = (int16_t)ramp(b, n, 0, 90); }   /* (1.2.2: XMOD) */
static void fold_sweep(uint32_t b, uint32_t n) { trk[0].p[P_X4] = (int16_t)ramp(b, n, 0, 110); }   /* (FOLD) */
static void cut_sweep(uint32_t b, uint32_t n)
{
    trk[0].p[P_VFCUT] = (int16_t)(40 + 50 * sine_i((uint32_t)b * 0x00600000u) / 32768);
}
static const uint8_t *dm_n;
static uint32_t dm_len, dm_step;
static void dm_play(uint32_t b, uint32_t n)   /* a note every dm_step blocks, held half of it */
{
    (void)n;
    if (b % dm_step == 0u)
        trk_note_on(&trk[0], dm_n[(b / dm_step) % dm_len], 80 + (b / dm_step) % 3u * 20u);
    if (b % dm_step == dm_step / 2u)
        trk_note_off(&trk[0], dm_n[(b / dm_step) % dm_len]);
}

int main(int argc, char **argv)
{
    static const uint8_t FIFTH[] = {45, 52}, CHORD[] = {48, 55, 60, 64}, LOW[] = {36};
    static const uint8_t BONGO[] = {60, 67, 63, 70, 58, 65, 62, 72}, BASS[] = {36, 36, 48, 36, 39, 36, 43, 34};
    wf = fopen(argc > 1 ? argv[1] : "demo12.wav", "wb");
    if (!wf)
        return 1;
    wav_hdr(wf, 0);
    /* 1. ANALOG: OSC 2 a fifth up (DETUNE +7.00), XMOD swept from 0 */
    setup("ANALOG", 1);                               /* (SOFT PAD) */
    trk[0].p[P_E2] = 700;
    notes_on(FIFTH, 2); run(SEC(4), xmod_sweep); notes_off(FIFTH, 2); run(SEC(0.8), 0);
    /* 2. ANALOG: FOLD swept after TONE (LADDR), the sub after it */
    setup("ANALOG", 0);                               /* (SAW LEAD) */
    trk[0].p[P_X6] = 70; trk[0].p[P_E4] = VFT_LADDER;
    notes_on(LOW, 1); run(SEC(4), fold_sweep); notes_off(LOW, 1); run(SEC(0.8), 0);
    /* 3. WEST: BONGO LPG with STRIKE, the triangle folder, DRIFT */
    setup("WEST", 0);
    trk[0].p[P_X4] = 1; trk[0].p[P_X6] = 90; trk[0].p[P_X7] = 60;
    dm_n = BONGO; dm_len = 8; dm_step = SEC(0.25); run(SEC(4), dm_play); run(SEC(1), 0);
    /* 4. TRIO: the chips' ARP (a major chord), BITS */
    setup("TRIO", 1);                                 /* (ARP LEAD) */
    trk[0].p[P_E1] = 4; trk[0].p[P_E2] = 7; trk[0].p[P_X4] = 70; trk[0].p[P_X5] = 40;
    dm_n = BASS + 2; dm_len = 1; dm_step = SEC(1); run(SEC(3), dm_play); run(SEC(0.8), 0);
    /* 5. FILTER TRACK, LADDR, its cutoff moving, on an ANALOG chord */
    setup("ANALOG", 1);
    trk[0].p[P_VFMODE] = VFM_TRACK; trk[0].p[P_VFTYPE] = VFT_LADDER; trk[0].p[P_VFRES] = 100;
    notes_on(CHORD, 4); run(SEC(5), cut_sweep); notes_off(CHORD, 4); run(SEC(1), cut_sweep);
    /* 6. FILTER NOTE, MS20, ENV 2 sweeping each note: a bass line */
    setup("ANALOG", 2);                               /* (SQR BASS) */
    trk[0].p[P_VFMODE] = VFM_NOTE; trk[0].p[P_VFTYPE] = VFT_MS20; trk[0].p[P_VFCUT] = 30; trk[0].p[P_VFRES] = 115;
    trk[0].p[P_VFENV] = 55; trk[0].p[P_EG2_ATK] = 0; trk[0].p[P_EG2_DEC] = 50; trk[0].p[P_EG2_SUS] = 0;
    dm_n = BASS; dm_len = 8; dm_step = SEC(0.2); run(SEC(3.2), dm_play); run(SEC(0.8), 0);
    /* 7. PHASE: line 2 an octave up with its own DCW */
    setup("PHASE", 0);
    trk[0].p[P_X0] = 12; trk[0].p[P_X1] = -30; trk[0].p[P_X2] = 10;
    notes_on(CHORD, 4); run(SEC(3), 0); notes_off(CHORD, 4); run(SEC(1), 0);
    /* 8. VOICE: JITTER and SHIMMER, F4 down */
    setup("VOICE", 0);
    trk[0].p[P_X1] = -20; trk[0].p[P_X2] = 70; trk[0].p[P_X3] = 70;
    notes_on(FIFTH + 1, 1); run(SEC(3), 0); notes_off(FIFTH + 1, 1); run(SEC(1), 0);
    fseek(wf, 0, SEEK_SET);
    wav_hdr(wf, nframes);
    fclose(wf);
    printf("demo12: %.1f s\n", (double)nframes / FS);
    return 0;
}
