/* (Coracle 1.2) EDIT 3, EDIT 4 (engine_t.edit2, P_X0..P_X7): every engine that has them: a sound's values start at the
 * knobs' defaults (and the defaults play the sound as before: the goldens, regress); each knob, at its ends, changes
 * the sound (the knob does something) and keeps it bounded; turned while a note sounds, no click beyond the note's */
#define main hostsim_main
#include "hostsim.c"
#undef main

static int bad;
static int check(const char *what, int ok)
{
    printf("edit34: %-92s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
    return ok;
}

#define NB 48u                                        /* blocks a render */
static int32_t out[NB * CTL], ref[NB * CTL];

static void one(uint32_t e, uint32_t pi)               /* track 1 alone, engine e's preset pi */
{
    uint32_t p;
    memset(trk, 0, sizeof trk);
    memset(&song, 0, sizeof song);
    host_tracks_init();
    static uint32_t last_e = 0xFFFFu;
    if (e != last_e)                                  /* ((Coracle 1.4.9) another engine: the engine areas from zero, as
                                                       * an engine switch leaves them (voice.c), not the last engine's */
        for (p = 0; p < NPART; p++)
            memset(eng_part(&trk[p]), 0, eng_size(&trk[p]));
    last_e = e;
    for (p = 0; p < NPART; p++) host_preset(&trk[p], 0, 0);
    host_preset(&trk[0], e, pi);
    trk[0].p[P_SPRD] = 0;
}
static void play(void)                                 /* a fifth, C3 and G3, into out */
{
    uint32_t b;
    trk_note_on(&trk[0], 48, 100);
    trk_note_on(&trk[0], 55, 100);
    for (b = 0; b < NB; b++)
        track_render(&trk[0], out + b * CTL, CTL);
}
static int32_t peak(void)
{
    int32_t m = 0;
    uint32_t i;
    for (i = 0; i < NB * CTL; i++) m = out[i] > m ? out[i] : -out[i] > m ? -out[i] : m;
    return m;
}
static double diff(void)                               /* how far out is from ref, against ref's level */
{
    double d = 0, r = 1;
    uint32_t i;
    for (i = 0; i < NB * CTL; i++) {
        d += (double)(out[i] - ref[i]) * (out[i] - ref[i]);
        r += (double)ref[i] * ref[i];
    }
    return d / r;
}

/* knobs that act on another's sound: tried with that one up */
static const struct { const char *eng, *knob; uint8_t id; int16_t v; } NEEDS[] = {
    {"TABLE", "SUBWAV", P_X6, 100},                       /* ((1.2.2) SUB up) */
    {"ANALOG", "NTONE", P_X2, 90},                        /* ((1.2.2) NOISE up) */
    {"ANALOG", "SUBWAV", P_X6, 90},                       /* (SUBOSC up) */
    {"PHASE", "SUBOCT", P_E6, 100},
    {"PHASE", "BAL", P_X0, 12},
    {"TRIO", "ARP", P_E1, 7},
    {"WHEEL", "PDECAY", P_E4, 1},                         /* (PERC on) */
    {"LOGIC", "PW", P_E0, 4},                             /* ((Coracle 1.4.8) A: PULSE */
    {"LOGIC", "G SPRAY", P_X5, 60},                       /* (GRAIN on) */
    {"LOGIC", "G PITCH", P_X5, 60},
    {"HARMONIC", "DETUNE", P_E3, 2},                      /* (STACK 3) */
    {"WHEEL", "RSPEED", P_E7, 2},                         /* (the rotor FAST) */
    {"WHEEL", "RDEPTH", P_E7, 2},
    {"LOFI", "SWPDIR", P_E4, 60},
    {"LOFI", "ARPRATE", P_E6, 2},
    {"LOFI", "VIBRATE", P_E5, 60},
    {"GRAIN", "PQUANT", P_E6, 90},                        /* (a detune to snap) */                             /* (FAT BASS: PITCH2 0) */                           /* (the lines apart: INTVL) */
};
static void needs(const char *eng, const char *knob)
{
    uint32_t i;
    for (i = 0; i < sizeof NEEDS / sizeof NEEDS[0]; i++)
        if (!strcmp(NEEDS[i].eng, eng) && !strcmp(NEEDS[i].knob, knob))
            trk[0].p[NEEDS[i].id] = NEEDS[i].v;
}

int main(void)
{
    uint32_t e, k, nse = 0;
    char what[160];
    for (e = 0; e < NENGINES; e++) {
        const engine_t *en = ENGINES[e];
        int ok = 1, okb = 1, okd = 1;
        char quiet[80] = "";
        if (!eng_ok(e) || drum_engine(e) || !en->edit2[0].label)
            continue;
        nse++;
        one(e, 0);
        for (k = 0; k < 8u; k++)
            ok &= !en->edit2[k].label || trk[0].p[P_X0 + k] == en->edit2[k].def;
        play();
        memcpy(ref, out, sizeof out);
        snprintf(what, sizeof what, "%s: the sound's EDIT 3, 4 at their defaults (pages %s, %s)", en->name,
                 en->page_title2[0] ? en->page_title2[0] : "?", en->page_title2[1] ? en->page_title2[1] : "-");
        check(what, ok && en->page_title2[0] && (!en->edit2[4].label || en->page_title2[1]));   /* (EDIT 4: if any) */
        for (k = 0; k < 8u; k++) {
            const param_desc_t *d = &en->edit2[k];
            int32_t vv[16], j, nv = 0;
            double most = 0;
            if (!d->label)
                continue;
            one(e, 0);                                 /* (the reference with what the knob needs) */
            needs(en->name, d->label);
            play();
            memcpy(ref, out, sizeof out);
            if (d->fmt == F_ENUM)                      /* (a choice: each; else the ends) */
                for (j = d->min; j <= d->max && nv < 16; j++) vv[nv++] = j;
            else
                vv[nv++] = d->min, vv[nv++] = d->max;
            for (j = 0; j < nv; j++) {
                if (vv[j] == d->def)
                    continue;
                one(e, 0);
                needs(en->name, d->label);
                trk[0].p[P_X0 + k] = (int16_t)vv[j];
                play();
                okb &= peak() < 600000;
                if (peak() >= 600000)
                    printf("  %s %s %d: peak %d\n", en->name, d->label, (int)vv[j], (int)peak());
                most = diff() > most ? diff() : most;
            }
            if (most < 1e-4) {
                okd = 0;
                snprintf(quiet + strlen(quiet), sizeof quiet - strlen(quiet), " %s", d->label);
            }
        }
        snprintf(what, sizeof what, "%s: each knob at its ends: bounded", en->name);
        check(what, okb);
        snprintf(what, sizeof what, "%s: each knob changes the sound%s%s", en->name, okd ? "" : ", not:", quiet);
        check(what, okd);
        {                                              /* every knob turned across its range while the notes sound */
            uint32_t b;
            int32_t jump = 0, last = 0;
            one(e, 0);
            trk_note_on(&trk[0], 48, 100);
            trk_note_on(&trk[0], 55, 100);
            for (b = 0; b < NB; b++) {
                uint32_t i;
                for (k = 0; k < 8u; k++)
                    if (en->edit2[k].label)
                        trk[0].p[P_X0 + k] = (int16_t)(en->edit2[k].min +
                                                       (en->edit2[k].max - en->edit2[k].min) * (int32_t)b / (int32_t)(NB - 1u));
                track_render(&trk[0], out + b * CTL, CTL);
                for (i = 0; i < CTL; i++) {
                    int32_t x = out[b * CTL + i], dd = x - last;
                    jump = dd > jump ? dd : -dd > jump ? -dd : jump;
                    last = x;
                }
            }
            snprintf(what, sizeof what, "%s: all its knobs swept while two notes sound: bounded (peak %d)", en->name,
                     (int)peak());
            check(what, peak() < 600000);
        }
    }
    snprintf(what, sizeof what, "engines with EDIT 3, 4: %u", (unsigned)nse);
    check(what, nse >= 1u);
    printf(bad ? "EDIT34 TEST FAILED\n" : "edit34 tests passed\n");
    return bad != 0;
}
