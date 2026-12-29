/* SPDX-License-Identifier: GPL-3.0-only */
/* (Coracle 1.6.1) SEQ > SEQUENCE's GATE RND on the real sequencer (seq.c gate_rnd, the gx_ tails) and CARTESIUS's
 * RNDGATE both ways (grid.c):
 *   0        each note its GATE, as before
 *   -        each note at random up to that much of a step shorter, never longer
 *   +        up to that much longer; past the step it goes on over the next one (its notes start meanwhile), to its
 *            own end; the same note again ends it first; STOP ends it
 * Built and run by tests/run_tests.sh. */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static track_t *t;
static int three;
static uint32_t len0;                                /* samples: one step */

static int held(uint32_t note)                       /* the sequencer holds it: a step's, or a stretched one */
{
    uint32_t i, k = trk_index(t), n = 0;
    for (i = 0; i < t->seq_n; i++)
        n += t->seq_notes[i] == note;
    for (i = 0; i < gx_n[k]; i++)
        n += gx_note[k][i] == note;
    return (int)n;
}
/* two steps, NOTE a then NOTE b, GATE g; GATE RND r; the transport started */
static void setup(uint32_t a, uint32_t b, int g, int r)
{
    ui_power_on();
    t = &trk[0];
    track_defaults_steps(t);
    t->p[P_SLEN] = 2;
    t->p[P_SDIV] = 2;
    t->p[P_SSWING] = 0;
    t->p[P_SGATE] = (int16_t)g;
    t->step[0].time = t->step[1].time = ST_NOTE;
    t->step[0].n = t->step[1].n = 1;
    t->step[0].note[0] = (uint8_t)a;
    t->step[1].note[0] = (uint8_t)b;
    t->step[0].vel = t->step[1].vel = 100;
    grd[0][GV_GRND] = (int16_t)r;
    if (three) {                                     /* (a third step: NOTE 67, so a stretched `a` ends before it again) */
        t->p[P_SLEN] = 3;
        t->step[2] = t->step[1];
        t->step[2].note[0] = 67;
    }
    song.playing = 0;
    seq_start();
    len0 = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), 0);
}
/* run `steps` steps; the lengths (samples) note `a` sounds, each time, into len[]; max: the most at once */
static uint32_t lengths(uint32_t a, uint32_t steps, uint32_t *len, uint32_t nl, int *most, uint32_t *both,
                        uint32_t other)
{
    uint32_t b, n = 0, on = 0, run = 0, blocks = steps * len0 / CTL;
    *most = 0;
    *both = 0;
    for (b = 0; b < blocks; b++) {
        int h;
        seq_tick(t, CTL);
        h = held(a);
        if (h > *most)
            *most = h;
        if (h && held(other))
            (*both)++;
        if (h)
            run += CTL;
        if (on && !h) {
            if (n < nl)
                len[n] = run;
            n++;
            run = 0;
        }
        on = (uint32_t)h;
    }
    return n < nl ? n : nl;
}

int main(void)
{
    static uint32_t L[400];
    uint32_t n, i, lo, hi, both, base;
    int bad = 0, ok, most;
    /* 0: its GATE, the same each time */
    setup(60, 64, 64, 0);
    n = lengths(60, 200, L, 400, &most, &both, 64);
    base = len0 * 64u / 128u;
    for (ok = n > 50, lo = ~0u, hi = 0, i = 2; i < n; i++)
        lo = L[i] < lo ? L[i] : lo, hi = L[i] > hi ? L[i] : hi;
    ok &= hi - lo <= CTL && lo + CTL >= base && hi <= base + CTL && !both;
    printf("gaternd: %-84s %s\n", "0: each note its GATE (half a step), the same each time, none over the next", ok ? "ok" : "FAIL");
    bad += !ok;
    /* -50: up to half a step shorter, never longer */
    setup(60, 64, 127, -50);
    n = lengths(60, 400, L, 400, &most, &both, 64);
    base = len0 * 127u / 128u;
    for (ok = n > 100, lo = ~0u, hi = 0, i = 2; i < n; i++)
        lo = L[i] < lo ? L[i] : lo, hi = L[i] > hi ? L[i] : hi;
    ok &= hi <= base + CTL && lo + CTL >= base - len0 / 2u && lo + len0 / 8u < base && !both;
    printf("gaternd: %-84s %s\n", "-50: at random up to half a step shorter, never longer", ok ? "ok" : "FAIL");
    bad += !ok;
    /* +100: longer, past the step: on over the next one, the next note starting meanwhile; at most two steps */
    three = 1;
    setup(60, 64, 127, 100);
    three = 0;
    n = lengths(60, 600, L, 400, &most, &both, 64);
    for (ok = n > 100, lo = ~0u, hi = 0, i = 2; i < n; i++)
        lo = L[i] < lo ? L[i] : lo, hi = L[i] > hi ? L[i] : hi;
    ok &= hi > len0 + len0 / 2u && hi <= 2u * len0 + CTL && lo + CTL >= len0 * 127u / 128u && both > 10u && most == 1;
    if (!ok)
        printf("  (n %u, lo %u, hi %u, step %u, both %u, most %d)\n", n, lo, hi, len0, both, most);
    printf("gaternd: %-84s %s\n", "+100: longer, over the next step (its note on meanwhile), at most two steps", ok ? "ok" : "FAIL");
    bad += !ok;
    /* the same note on both steps: a stretched one ends as it plays again (one at a time) */
    setup(60, 60, 127, 100);
    n = lengths(60, 400, L, 400, &most, &both, 61);
    ok = most == 1 && gx_n[0] <= GX_N;
    printf("gaternd: %-84s %s\n", "+100, the same note again: the stretched one ends first, never two", ok ? "ok" : "FAIL");
    bad += !ok;
    /* STOP: nothing goes on */
    setup(60, 64, 127, 100);
    for (i = 0; i < 37u * len0 / CTL; i++)
        seq_tick(t, CTL);
    seq_stop();
    ok = !t->seq_n && !gx_n[0] && !held(60) && !held(64);
    printf("gaternd: %-84s %s\n", "STOP: the stretched notes end too", ok ? "ok" : "FAIL");
    bad += !ok;
    puts(bad ? "gaternd test FAILED" : "gaternd test passed");
    return bad != 0;
}
