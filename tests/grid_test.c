/* SPDX-License-Identifier: GPL-3.0-only */
/* (Coracle 1.6) CARTESIUS (grid.c): the four patterns, the moves, SEEK STUTTER SLEEP, the gates, ratchets and velocities, a
 * long run in time, tempo, the session's store, and its pages by the knobs */
#include <stddef.h>
#define UI_TEST_NO_MAIN 1
static void ghook(unsigned k, unsigned note, unsigned vel, unsigned gate);
#define GRD_HOOK(k, note, vel, gate) ghook(k, note, vel, gate)
#include "ui_test.c"
static int bad;
static void ck(const char *w, int ok) { printf("cartesius: %-92s %s\n", w, ok ? "ok" : "FAIL"); bad += !ok; }
static struct { uint32_t at; uint8_t k, n, v; uint32_t g; } ev[200000]; static uint32_t nev, now;
static void ghook(unsigned k, unsigned note, unsigned vel, unsigned gate) { if (nev < 200000) { ev[nev].at = now; ev[nev].k = k; ev[nev].n = note; ev[nev].v = vel; ev[nev++].g = gate; } }
static int32_t mout[2 * CTL];
static void run(uint32_t ms)
{
    static uint32_t left; uint32_t b, n = ms * 441u / 10u / CTL;
    for (b = 0; b < n; b++) { mix_block(mout, CTL); now += CTL; left += CTL; if (left >= 1411u) { left -= 1411u; fm1_ms += 32u; host_ticks += 32000u; } }
}
static void boot(void)
{
    uint32_t k;
    memset(trk, 0, sizeof trk); memset(&song, 0, sizeof song); memset(gen_rt, 0, sizeof gen_rt); memset(&motion, 0, sizeof motion); memset(motion_active, 0, sizeof motion_active);
    fm1_ms += 1000; ui_power_on(); song.playing = 0;
    for (k = 0; k < NTRK; k++) { set_engine_of(&trk[k], TRK_DEF[k][0]); apply_preset_to(&trk[k], TRK_DEF[k][1]); trk[k].engine = trk[k].eng_req; track_defaults_steps(&trk[k]); grd_default(grd[k], k); }
}
/* track 1 alone on GRID, plain: X every 1/16, Y nothing, notes C3 up a semitone a step, CHROMATIC */
static int16_t *g;
static void plain(void)
{
    uint32_t i;
    song.playing = 0; transport_req = 2; run(20); transport_req = 0; song.playing = 0;
    for (i = 0; i < NTRK; i++) trk[i].p[P_GEN] = GEN_OFF;
    song.g[G_BPM] = 120; song.g[G_SWING] = 0; trk[0].p[P_GEN] = GEN_CART; trk[0].p[P_SCALE] = 0; trk[0].p[P_ROOT] = 0; g = grd[0]; grd_default(g, 0);
    for (i = 0; i < NTRK; i++) trk[i].p[P_SCALE] = 0, trk[i].p[P_ROOT] = 0;
    g[0] = 16; g[1] = 16; g[2] = 13; g[3] = 100; g[8] = 16; g[9] = 0; g[10] = 13; trk[0].p[P_SDIV] = 2;
    for (i = 0; i < 16; i++) g[GV_NOTE + i] = 48 + i;
    g[GV_VEL + 1] = g[GV_VEL + 3] = 0; g[GV_VEL] = g[GV_VEL + 2] = 100; g[GV_GATE] = g[GV_GATE + 2] = 50;
}
static void go(uint32_t ms) { nev = 0; now = 0; seq_start(); run(ms); }
static int seqis(const char *cells, int dt)              /* the notes' cells (hex), dt samples apart (0: any) */
{
    uint32_t i, n = strlen(cells); int ok = nev >= n;
    for (i = 0; i < n && ok; i++) { int c = cells[i] <= '9' ? cells[i] - '0' : cells[i] - 'a' + 10; ok = ev[i].n == 48 + c && ev[i].k == 0; if (dt && i) { int d = (int)(ev[i].at - ev[0].at) - (int)i * dt; ok &= abs(d) <= 2 * CTL; } }
    if (!ok) { printf("   "); for (i = 0; i < nev && i < 24; i++) printf(" %x@%u", ev[i].n - 48, ev[i].at); printf("\n"); }
    return ok;
}
static const uint16_t S16 = 5512;                      /* 120 BPM: a 1/16 */
int main(void)
{
    uint32_t i, k, n; int ok; int16_t sv[GV_N];
    printf("         its values in a session %u, with it %u of %u\n", (unsigned)PROJ_GR_SIZE, (unsigned)PROJ_GR_AT, PROJ_STORE4);
    boot(); plain();
    go(1400); ck("X alone, every 1/16: along the row and round, in time", seqis("01230123", S16));
    ck("GATE 50 %: half a step", abs((int)ev[0].g - S16 / 2) < 60);
    plain(); g[1] = 0; g[9] = 16; go(1400); ck("Y alone: down the column", seqis("048c048c", S16));
    plain(); g[9] = 16; go(1400); ck("X and Y together: diagonal, one note a time", seqis("05af05af", S16) && nev <= 12);
    plain(); g[9] = 4; go(2000); ck("X every step, Y every fourth: a row further each time", seqis("0123456789ab", S16));
    plain(); g[6] = g[12] = 16; g[1] = 4; go(1400); ck("the free values: nothing", seqis("012", 4 * S16));
    plain(); g[1] = 4; g[9] = 8; g[GV_TRIG] = 1; go(1400); ck("TRIG OUT Y: only Y's play", nev >= 4 && abs((int)(ev[1].at - ev[0].at) - 2 * S16) < 200);
    plain(); g[3] = 0; go(1400); ck("PROB 0 %: nothing", nev == 0);
    plain(); g[3] = 50; go(30000); n = nev; ck("PROB 50 %: about half of the hits", n > 90 && n < 150);
    ck(".. a miss does not move: the next hit is the next step", ({ ok = 1; for (i = 1; i < nev; i++) ok &= ((ev[i].n - 48) & 3) == ((ev[i - 1].n - 48 + 1) & 3); ok; }));
    /* OFF steps */
    plain(); g[GV_ON + 1] = g[GV_ON + 2] = 0; go(1400); ck("SEEK: over the steps that are OFF, no hit lost", seqis("030303", S16));
    for (i = 0; i < 4; i++) g[GV_ON + i] = 0; go(1400); ck("SEEK, the whole row OFF: on to the next step that is ON", seqis("456745", S16));
    plain(); g[GV_ON + 1] = g[GV_ON + 2] = 0; g[GV_MODE] = GRD_STUTTER; go(1400); ck("STUTTER: the note before again, as many hits as steps are OFF", seqis("00030003", S16));
    g[GV_MODE] = GRD_SLEEP; go(1400); ck("SLEEP: silent that many", seqis("0303", 0) && abs((int)(ev[1].at - ev[0].at) - 3 * S16) < 200 && abs((int)(ev[2].at - ev[1].at) - S16) < 200);
    for (i = 0; i < 16; i++) g[GV_ON + i] = 0; for (ok = 1, k = 0; k < 3; k++) { g[GV_MODE] = k; go(700); ok &= nev == 0; } ck("every step OFF: silence, in all three", ok);
    /* gate, velocity, ratchet */
    plain(); g[2] = 11; g[GV_RAT] = 4; g[GV_RAT + 1] = 100; go(1800);
    ck("X RATCH x4 on 1/8: four in the step, RAMP up to the VELOCITY", seqis("00001111", S16 / 2) && ev[3].v == 100 && ev[0].v < ev[1].v && ev[1].v < ev[2].v);
    g[GV_RAT + 1] = -80; go(1800); ck("RAMP down from it", ev[0].v == 100 && ev[1].v < 100 && ev[2].v < ev[1].v && ev[3].v < ev[2].v && ev[4].v == 100);
    {   /* ((1.8) NOTES, STEPS: SELECT right down the screen, 13 - 16 .. 1 - 4, as every page; SEQ onto NOTES lands on 1 - 4 */
        uint32_t nh, n1; for (nh = 0; nh < NPAGES && !(PAGES[nh].graph == GR_GRID && PAGES[nh].id[0] == GV_NOTE + 12u); nh++) ;
        for (n1 = 0; n1 < NPAGES && !(PAGES[n1].graph == GR_GRID && PAGES[n1].id[0] == GV_NOTE); n1++) ;
        trk[0].p[P_GEN] = GEN_CART; sel_set(0); ui.home = 0; ui.menu = 0; ui.page = (uint8_t)(nh - 1u);   /* (VELOCITY, SETTINGS' last row) */
        page_step(1); ok = ui.page == nh; page_step(1); ok &= PAGES[ui.page].id[0] == GV_NOTE + 8u; page_step(1); page_step(1); ok &= ui.page == n1;
        page_step(1); ok &= PAGES[ui.page].id[0] == GV_ON + 12u;   /* (STEPS: its 13 - 16) */
        page_step(-1); ok &= ui.page == n1;
        ui.page = (uint8_t)(nh - 4u); open_family(FAM_SEQ); ok &= ui.page == n1;   /* (SETTINGS, SEQ: NOTES' 1 - 4) */
        ck("(1.8) NOTES, STEPS: SELECT 13 - 16 first, down to 1 - 4, then STEPS' 13 - 16; SEQ lands on 1 - 4", ok); }
    {   /* ((1.7) OCT on NOTES: X alone moving, OCT+ a row up (round: the bottom row); Y alone, OCT+ a column right */
        uint32_t np; for (np = 0; np < NPAGES && !(PAGES[np].graph == GR_GRID && PAGES[np].id[0] == GV_NOTE); np++) ;
        plain(); sel_set(0); ui.home = 0; ui.menu = 0; ui.page = (uint8_t)np; g[8] = 16; g[9] = 0;
        ok = grd_oct_page() && !grd_oct_col(g); grd_oct(1); go(700);
        ck("(1.7) OCT+ on NOTES, X alone: the row above (step 1 the bottom left: row 2), Y ADDR 2", ok && g[GV_ROW] == 2 && seqis("4567", S16));
        grd_oct(-1); go(700); ck("  OCT- back: row 1", g[GV_ROW] == 1 && seqis("0123", S16));
        grd_oct(-1); go(700); ck("  OCT- again: round, the top row (4)", g[GV_ROW] == 4 && seqis("cdef", S16)); g[GV_ROW] = 1;
        plain(); ui.page = (uint8_t)np; g[1] = 0; g[9] = 16; grd_oct(1); go(700);
        ck("  Y alone: OCT+ the column right, X ADDR 2", g[GV_COL] == 2 && seqis("159d", S16));
        plain(); g[8] = 16; g[9] = 0; trk[0].p[P_M1SRC] = MS_M1; trk[0].p[P_M1DST] = MD_CG + 4; trk[0].p[P_M1AMT] = 64; song.g[G_M1] = 63; mod_macros(); mod_live_ok = 0;
        go(700); ck("(1.7) the matrix's X ADDR (MACRO 1 up): the place three columns on", seqis("3012", S16));
        trk[0].p[P_M1SRC] = trk[0].p[P_M1DST] = trk[0].p[P_M1AMT] = 0; song.g[G_M1] = 0; mod_macros(); mod_live_ok = 0; }
    plain(); g[2] = 11; g[GV_RAT] = 4; g[GV_RPROB] = 0; go(1800); ck("(1.7) X R PROB 0: never ratchets (one a step)", seqis("0123", S16 * 2));
    plain(); g[2] = 11; g[GV_RAT] = 4; g[GV_RPROB] = 50; go(40000); { uint32_t one = 0, four = 0, steps = (uint32_t)(40000 * 44.1 / (2 * S16)); n = nev; four = (n - steps) / 3; one = steps - four;
      ck("X R PROB 50: about half the steps ratchet", nev > steps + steps / 4 && nev < steps * 3 && one > steps / 4 && four > steps / 4); }
    plain(); g[2] = 11; g[GV_RAT] = 6; g[GV_RPROB + 1] = 100; go(40000); { uint32_t steps = (uint32_t)(40000 * 44.1 / (2 * S16)); ck("X RNDCNT 100: a count drawn 2 .. 6 (fewer in all than x6)", nev > steps * 2 && nev < steps * 5); }
    plain(); g[2] = 11; g[GV_RAT] = 4; g[GV_RPROB] = 100; g[GV_RPROB + 1] = 0; go(1800); ck("R PROB 100, RNDCNT 0: as before, four in the step", seqis("00001111", S16 / 2));
    plain(); trk[0].p[P_LNTRN] = 4; trk[0].p[P_LDTRN] = 1; trk[0].p[P_TRRND] = 100; trk[0].p[P_TRRNG] = 7; g[2] = 11; g[GV_RAT] = 4; go(20000); for (ok = nev > 100, i = 0; i + 4 <= nev; i += 4) ok &= ev[i].n == ev[i + 1].n && ev[i].n == ev[i + 2].n && ev[i].n == ev[i + 3].n; n = 0; for (i = 4; i < nev; i += 4) n += ev[i].n != ev[i - 4].n; ck("RATCHET with TRNSPS RND: the four are one note, the next step's its own", ok && n > 10); trk[0].p[P_LNTRN] = trk[0].p[P_TRRND] = 0;
    plain(); g[9] = 16; g[GV_RAT] = 2; g[GV_RAT + 2] = 3; g[GV_VEL] = 60; g[GV_VEL + 2] = 100; g[GV_GATE] = 20; g[GV_GATE + 2] = 60; go(700);
    ck("X and Y together: x2 and x3 make x3, velocity 80, gate 40 %", seqis("000555", S16 / 3) && ev[0].v == 80 && abs((int)ev[0].g - (int)(S16 * 0.4 / 3)) < 60);
    plain(); g[GV_GATE + 1] = 50; go(20000); { uint32_t lo = ~0u, hi = 0; for (i = 0; i < nev; i++) { if (ev[i].g < lo) lo = ev[i].g; if (ev[i].g > hi) hi = ev[i].g; } ck("X RNDGATE +50: from the GATE up, never under", lo >= S16 / 2 - 60 && lo < S16 * 0.55 && hi > S16 * 0.95 && hi <= S16 + 60); }
    plain(); g[GV_GATE + 1] = -30; go(20000); { uint32_t lo = ~0u, hi = 0; for (i = 0; i < nev; i++) { if (ev[i].g < lo) lo = ev[i].g; if (ev[i].g > hi) hi = ev[i].g; } ck("(1.6.1) X RNDGATE -30: from the GATE down, never over", nev > 20 && hi <= S16 / 2 + 60 && hi > S16 * 0.45 && lo < S16 * 0.3 && lo >= S16 / 5 - 60); }
    plain(); g[GV_VEL + 1] = 20; go(20000); { int lo = 999, hi = 0; for (i = 0; i < nev; i++) { if (ev[i].v < lo) lo = ev[i].v; if (ev[i].v > hi) hi = ev[i].v; } ck("X RANDOM velocity: 20 % either way", lo >= 80 && lo < 86 && hi > 114 && hi <= 120); }
    plain(); g[GV_XSW] = 100; go(1400); ck("X SWING 100: every other a third of a step late", abs((int)(ev[1].at - ev[0].at) - S16 * 4 / 3) < 200 && abs((int)(ev[2].at - ev[0].at) - 2 * S16) < 200);
    /* time */
    { uint32_t m; static const double DEN[10] = {1, 2, 4, 8, 3, 6, .5, .25, .125, .0625}; for (ok = 1, m = 0; m < 10u; m++) for (i = 0; i < NELEM(GRD_M); i++) { double want = 4 * S16 / DEN[m] * GRD_M[i][0] / GRD_M[i][1], got; if (want > 200000 || want < 200) continue; plain(); trk[0].p[P_SDIV] = m; g[2] = i; go(want > 40000 ? 20000 : 6000); got = nev > 1 ? (double)(ev[nev - 1].at - ev[0].at) / (nev - 1) : 0; if (fabs(got - want) > want * 0.004 + 2 + 64.0 / nev) { ok = 0; printf("   DIV %s %s: %.1f not %.1f\n", N_DIV[m], N_GDIV[i], got, want); } } }
    ck("every DIV of every DIV: its length", ok);
    plain(); g[2] = 10; trk[0].p[P_SDIV] = 3; go(1400); ck("DIV 1/32, X DIV /3: every third 1/32", seqis("0123", S16 * 3 / 2)); trk[0].p[P_SDIV] = 1; nev = 0; run(3000); ck(".. the track's DIV turned to 1/8 while playing: with it", nev >= 3 && abs((int)(ev[2].at - ev[1].at) - 6 * S16) < 200);
    { uint32_t w0; plain(); g[9] = 16; g[10] = 14; song.g[G_BPM] = 97; go(600000); w0 = grc.w; double bt = now * 288.0 / div_samples(2); ck("ten minutes at 97 BPM: the count is where the clock is", fabs(w0 - bt) < 20);
      if (fabs(w0 - bt) >= 20) printf("   %u, %.2f\n", w0, bt); }
    plain(); go(2000); song.g[G_BPM] = 60; nev = 0; run(3000); ck("the tempo halved while playing: the steps twice as long", nev > 10 && abs((int)(ev[8].at - ev[2].at) - 12 * S16) < 300);
    plain(); go(1000); i = nev; g[2] = 11; run(20); ck("DIV turned while playing: nothing extra", nev <= i + 1);
    plain(); go(900); seq_start(); nev = 0; now = 0; run(700); ck("PLAY again: from step 1", seqis("0123", S16));
    plain(); go(1200); run(100); trk[0].p[P_GEN] = GEN_OFF; run(500); nev = 0; run(1000); ck("GENERATE off it: it stops", nev == 0); trk[0].p[P_GEN] = GEN_CART; run(1000); ck(".. and on it again: it plays", nev > 4);
    /* the session: out and in again */
    { static project_t p, q; static project_store_t st; uint32_t was;
      for (k = 0; k < NTRK; k++) for (i = 0; i < GV_N; i++) grd[k][i] = (int16_t)clamp(grd_desc(i)->min + (int32_t)((i * 37u + k * 11u) % (uint32_t)(grd_desc(i)->max - grd_desc(i)->min + 1)), grd_desc(i)->min, grd_desc(i)->max);
      memset(&p, 0, sizeof p); project_capture(&p); was = proj_hash(grd, sizeof grd); ck("a session stores", proj_pack4(&st, &p) >= 0 && proj_unpack4(&q, (const uint8_t *)&st, &PROJ_SKF4) >= 0);
      ck(".. its values as they were", !memcmp(p.gr, q.gr, sizeof p.gr)); (void)was;
      { static uint8_t o[4096]; uint32_t sum; const uint8_t *b = (const uint8_t *)&st; memset(o, 0xFF, sizeof o); memcpy(o, b, PROJ_STORE4D - 4u - PROJ_NAME_LEN); memcpy(o + PROJ_STORE4D - 4u - PROJ_NAME_LEN, b + PROJ_STORE4 - 4u - PROJ_NAME_LEN, PROJ_NAME_LEN); sum = PROJ_STORE4D; memcpy(o + 4, &sum, 4); sum = proj_hash(o, PROJ_STORE4D - 4u); memcpy(o + PROJ_STORE4D - 4u, &sum, 4);
        memset(&q, 0x55, sizeof q); ck("a session of 1.5.1 (2944 bytes) still loads, its at the defaults", proj_import(&q, o, sizeof(project_store_t)) && !q.gr[0][0] && !memcmp(p.t[2].p, q.t[2].p, sizeof p.t[2].p) && !memcmp(p.name, q.name, sizeof p.name)); }
      { uint32_t h = autosave_sig(); grd[3][GV_NOTE + 7] ^= 1; ck("a turned knob is a change to keep", autosave_sig() != h); } }
    { char v[12]; const char *u; param_format(grd_desc(GV_RAT), 1, v, &u); ok = !strcmp(v, "OFF"); param_format(grd_desc(GV_RAT), 8, v, &u); ck("RATCH reads OFF, x2 .. x8", ok && !strcmp(v, "x8")); }
    /* the pages */
    boot(); plain(); sel_set(0); ui.home = 0; for (i = 0; i < NPAGES && !(PAGES[i].graph == GR_GRID && PAGES[i].id[0] == 0); i++) ; ui.page = i; n = 0; for (i = 0; i < NPAGES; i++) if (PAGES[i].fam == FAM_SEQ && page_visible(i)) { if (!page_row(i)) printf("         page %s\n", PAGES[i].title); n++; }
    edit_param(0, -10); ck("LENGTH turned down: FILL no longer than it", g[0] < 16 && g[1] == g[0]); edit_param(1, 20); ck("FILL stops at LENGTH", g[1] == g[0]);
    for (i = 0; i < NPAGES && !(PAGES[i].graph == GR_GRID && PAGES[i].id[0] == GV_NOTE); i++) ; ui.page = i; for (k = 0; k < NTRK; k++) trk[k].p[P_SCALE] = 1; k = g[GV_NOTE]; edit_param(0, 1); ck("a note's knob: the next one of the scale", g[GV_NOTE] == scale_snap(&trk[0], g[GV_NOTE]) && g[GV_NOTE] > (int)k);
    for (i = 0; i < NPAGES && !(PAGES[i].graph == GR_GRID && PAGES[i].id[0] == GV_ON); i++) ; ui.page = i; edit_param(2, -1); ck("a step's knob left: OFF", !g[GV_ON + 2]); presets_turn(1); ck("PRESETS there: STUTTER", g[GV_MODE] == GRD_STUTTER); presets_turn(-1); presets_turn(-1); ck(".. SEEK", g[GV_MODE] == GRD_SEEK);
    /* ((1.7) CARTESIUS is SEQ > SEQUENCE's MODE: STEP CART BOXIES on a melodic track) */
    for (i = 0; i < NPAGES && PAGES[i].graph != GR_GEN; i++) ; trk[0].p[P_GEN] = GEN_MARBLES; trk[0].p[P_GOWN] = 0; gen_adopt(&trk[0]); trk[0].p[P_MBSPRD] = 99;
    for (k = 0; k < NPAGES && PAGES[k].id[0] != PID_SEQM; k++) ; ui.page = k; ck("BOXIES: SEQUENCE's PRINT RESET row", page_visible(i));
    edit_param(0, -1);
    { uint32_t r, xy; for (xy = 0; xy < NPAGES && !(PAGES[xy].graph == GR_GRID && PAGES[xy].id[0] == 0u); xy++) ;   /* ((1.6.2) X Y */
      ck("SEQUENCE's MODE left of BOXIES: CARTESIUS; X Y (X/Y LENGTH FILL; DIV PROB its row), no PRINT row", grd_mode(&trk[0]) && !page_visible(i) && page_visible(xy) && page_rows(xy, &r) == 2 &&
         PAGES[xy].id[1] == 1u && PAGES[xy].id[2] == 8u && PAGES[xy].id[3] == 9u && PAGES[xy + 1u].id[0] == 2u && PAGES[xy + 1u].id[3] == 11u && (ui.page = (uint8_t)xy, !act_cols()));
      g = grd[0]; k = (uint32_t)g[9]; ui.page = (uint8_t)xy; edit_param(3, 1); ck("X Y's KNOB 4: Y FILL", g[9] == (int)k + 1); g[9] = (int16_t)k; }
    for (k = 0; k < NPAGES && PAGES[k].id[0] != PID_SEQM; k++) ; ui.page = k; edit_param(0, 1); ck("MODE right: BOXIES as it was", gen_mode(&trk[0]) == GEN_MARBLES && trk[0].p[P_MBSPRD] == 99);
    { uint32_t sw; int16_t *vp; const param_desc_t *d; for (sw = 0; sw < NPAGES && !(PAGES[sw].graph == GR_GRID && PAGES[sw].id[0] == GV_XSW); sw++) ; trk[0].p[P_GEN] = GEN_CART;
      ui.page = (uint8_t)k; d = page_desc(&PAGES[k], 3, &vp);
      ck("(1.7) CART: SEQUENCE's TRIG OUT for SWING; its row X SWING, Y SWING, X ADDR, Y ADDR", d && vp == &grd[0][GV_TRIG] && page_visible(sw) && page_of_row(sw) == k &&
         PAGES[sw].id[1] == GV_YSW && PAGES[sw].id[2] == GV_COL && PAGES[sw].id[3] == GV_ROW); }
    /* ((1.6) the matrix: X LENGTH, X FILL, Y LENGTH, Y FILL (mod.c MD_CG) */
    { uint32_t fl, n0, n1, f1; plain(); g[0] = 16; g[1] = 4; n0 = grd_lf(&trk[0], g, 0, &fl); ok = n0 == 16 && fl == 4;
      trk[0].p[P_M1SRC] = MS_M1; trk[0].p[P_M1DST] = MD_CG + 1; trk[0].p[P_M1AMT] = 64; song.g[G_M1] = 63; mod_macros(); mod_live_ok = 0;
      n1 = grd_lf(&trk[0], g, 0, &f1); ck("MACRO 1 on X FILL: more hits (LENGTH as it was)", ok && n1 == 16 && f1 > 4);
      trk[0].p[P_M1DST] = MD_CG + 2; n1 = grd_lf(&trk[0], g, 2, &f1); ck(".. on Y LENGTH: Y longer", n1 > (uint32_t)g[8] || g[8] == 64);
      trk[0].p[P_M1DST] = MD_CG; song.g[G_M1] = -63; mod_macros(); mod_live_ok = 0; n1 = grd_lf(&trk[0], g, 0, &f1); ck(".. on X LENGTH, MACRO down: shorter, FILL within it", n1 < 16 && f1 <= n1);
      trk[0].p[P_M1SRC] = trk[0].p[P_M1DST] = trk[0].p[P_M1AMT] = 0; song.g[G_M1] = 0; mod_macros(); mod_live_ok = 0; }
    printf(bad ? "cartesius: FAILED\n" : "cartesius: ok\n");
    return bad != 0;
}
