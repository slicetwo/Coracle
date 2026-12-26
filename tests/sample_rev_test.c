/* (Coracle 1.4.9) SAMPLE's REVERSE (EDIT 2, TONE's last knob): every built-in zone's chunks (tools/gen_samples.py SMP_RCKP, SMP_RCKI)
 * decode to exactly the samples the forward decoder makes; a reversed note plays the zone from its end to its start
 * (the forward note's samples in the other order), ends by itself (LOOP has no say), stays bounded, and a note with
 * REVERSE off plays as before */
#define main hostsim_main
#include "hostsim.c"
#undef main

static int bad;
static int check(const char *what, int ok)
{
    printf("sample_rev: %-92s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
    return ok;
}

#define NB 1200u                                      /* blocks: longer than any zone at its root */
static int32_t out[NB * CTL], fwd[NB * CTL];
static int16_t dec[200000];

static uint32_t render(int rev, uint32_t note, int loop, int set)   /* track 1 alone, SAMPLE's SET set; the blocks it sounded */
{
    uint32_t b, last = 0;
    memset(trk, 0, sizeof trk);
    memset(&song, 0, sizeof song);
    host_tracks_init();
    host_preset(&trk[0], ENGI_SAMPLE, 0);
    trk[0].p[P_E0] = (int16_t)set;
    trk[0].p[P_E7] = (int16_t)rev;
    trk[0].p[P_E3] = (int16_t)loop;
    trk[0].p[P_SPRD] = 0;
    trk[0].p[P_DIST] = trk[0].p[P_CHOR] = trk[0].p[P_DLY] = trk[0].p[P_REV] = 0;
    trk[0].p[P_SUS] = 127;
    memset(out, 0, sizeof out);
    trk_note_on(&trk[0], (uint8_t)note, 100);
    for (b = 0; b < NB; b++) {
        uint32_t i;
        track_render(&trk[0], out + b * CTL, CTL);
        for (i = 0; i < CTL; i++)
            if (out[b * CTL + i])
                last = b + 1u;
    }
    return last;
}

int main(void)
{
    uint32_t zi, k, nz = 0, ok = 1, n;
    int32_t pk = 0;
    for (zi = 0; zi < NELEM(SMP_ZONES); zi++) {   /* the chunks: what the forward decoder makes, sample for sample */
        const smp_zone_t *z = &SMP_ZONES[zi];
        smp_rv_t R;
        int32_t ps[2] = {0, 0};
        uint32_t pos = 0;
        if (z->n < 2u || z->n > NELEM(dec))
            continue;
        nz++;
        for (k = 0; k < z->n; k++) {
            adpcm_next(z, &pos, ps);
            dec[k] = (int16_t)ps[0];
        }
        R.c = -1;
        for (k = z->n; k-- > 0;)                       /* (backwards, as a reversed note reads them) */
            if (smp_rv_at(z, zi, &R, k) != dec[k]) {
                printf("  (zone %u: sample %u %d, not %d)\n", (unsigned)zi, (unsigned)k, smp_rv_at(z, zi, &R, k), dec[k]);
                ok = 0;
                break;
            }
        ok &= SMP_RCK0[zi + 1u] - SMP_RCK0[zi] == (z->n + SMP_RCHUNK - 1u) / SMP_RCHUNK;
    }
    check("every built-in zone's chunks decode as the forward decoder does (backwards, a chunk at a time)", ok && nz > 0);

    {   /* a reversed note: the zone's end first, its start last; it ends by itself, LOOP on or off */
        uint32_t lf = render(0, 60, 0, 0), lr, lrl, i;
        int32_t first_r = 0, first_f = 0, pf = 0, pr = 0;
        memcpy(fwd, out, sizeof out);
        lr = render(1, 60, 0, 0);
        for (i = 0; i < NB * CTL; i++) {
            pf = fwd[i] > pf ? fwd[i] : -fwd[i] > pf ? -fwd[i] : pf;
            pr = out[i] > pr ? out[i] : -out[i] > pr ? -out[i] : pr;
        }
        for (i = 0; i < 4410u; i++) {                  /* (the first 100 ms: a piano's attack forwards, its tail reversed) */
            first_f += fwd[i] < 0 ? -fwd[i] : fwd[i];
            first_r += out[i] < 0 ? -out[i] : out[i];
        }
        n = render(1, 72, 1, 2);                      /* (FLUTE at its root: its zones loop) */
        lrl = n;
        pk = pr;
        printf("  (forward %u blocks, reversed %u, reversed with LOOP %u; peaks %d %d; first 100 ms %d %d)\n", (unsigned)lf,
               (unsigned)lr, (unsigned)lrl, (int)pf, (int)pr, (int)first_f, (int)first_r);
        check("a reversed note sounds, ends by itself (LOOP has no say), as long as the forward one, quiet where that is loud",
              lr > 10u && lr < NB && lrl > 10u && lrl < NB && (lr + 8u >= lf || lf >= NB) && first_r * 2 < first_f &&
              pr > pf / 4);
        check("a reversed note stays bounded", pk < 200000);
    }
    {   /* REVERSE off: as before (forward, the goldens: regress), locked per step it is read at each note */
        uint32_t l0 = render(0, 72, 1, 2);
        check("REVERSE off: the sample forwards, looping as before (held, it still sounds)", l0 >= NB);
    }
    printf("sample_rev: %s\n", bad ? "FAILED" : "all passed");
    return bad != 0;
}
