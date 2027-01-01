/* ((Coracle 1.8) TUNING (SCALE > TUNING, G_TUNING; voice.c tun16): a melodic track's notes moved off equal temperament
 * by the table, counted from the scale's ROOT; EQUAL none; a kit's notes never; a legato note tuned too */
#define main hostsim_main
#include "hostsim.c"
#undef main
static int bad;
static void check(const char *what, int ok)
{
    printf("tuning: %-90s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}
static int32_t played(track_t *t, uint32_t note)         /* the voice's pitch16 after a note-on, less note * 16 */
{
    uint32_t i;
    int32_t r = 9999;
    trk_note_on(t, note, 100);
    for (i = 0; i < NVOICE; i++)
        if (t->v[i].active && t->v[i].note == note)
            r = t->v[i].pitch16 - (int32_t)note * 16;
    trk_note_off(t, note);
    memset(t->v, 0, sizeof t->v);
    return r;
}
int main(void)
{
    track_t *t = &trk[0], *k;
    uint32_t n, d, ok = 1, i;
    memset(&song, 0, sizeof song);
    host_tracks_init();
    host_preset(t, 0, 0);
    for (n = 48; n < 72; n++) ok &= played(t, n) == 0;
    check("EQUAL: every note on its semitone", ok);
    song.g[G_TUNING] = 1;                              /* JUST, ROOT C */
    ok = played(t, 64) == -2 && played(t, 67) == 0 && played(t, 60) == 0 && played(t, 70) == 3 && played(t, 71) == -2;
    check("JUST from C: E -14 ct (-2/16), G +2 ct (0), B flat +18 ct (3/16), B -12 ct (-2/16)", ok);
    t->p[P_ROOT] = 2;                                  /* ROOT D: D's third (F#) the flat one */
    ok = played(t, 66) == -2 && played(t, 64 + 12) == 1 && played(t, 62) == 0;
    check("counted from the ROOT: from D, F# -14 ct, E +4 ct (1/16), D 0", ok);
    t->p[P_ROOT] = 0;
    song.g[G_TUNING] = 5;                              /* RAST: E and B a quarter tone down */
    ok = played(t, 64) == -8 && played(t, 71) == -8 && played(t, 65) == 0;
    check("RAST: E and B a quarter tone (8/16) down, F not", ok);
    for (d = 1, ok = 1; d < 8u; d++)                   /* no table moves a note a semitone or more */
        for (i = 0; i < 12u; i++)
            ok &= TUNE_16[d][0] == 0 && TUNE_16[d][i] > -16 && TUNE_16[d][i] < 16;
    check("every table: the ROOT itself 0, no note moved a semitone", ok);
    k = &trk[3];
    host_preset(k, ENGI_DRUMX, 0);
    k->eng_req = ENGI_DRUMX;
    ok = tun16(k, 64) == 0 && tun16(t, 64) == -8;
    check("a kit's notes never tuned (DRUM-X)", ok);
    song.g[G_TUNING] = 0;
    check("EQUAL again: none", played(t, 64) == 0);
    printf(bad ? "tuning: %d FAILED\n" : "tuning: all passed\n", bad);
    return bad != 0;
}
