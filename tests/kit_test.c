/* SPDX-License-Identifier: GPL-3.0-only */
/* (Coracle 1.6) GENERATE BOXIES and CARTESIUS on a kit (DRUM-X): each note one of its eight drums; PRINT into its grid */
#define UI_TEST_NO_MAIN 1
static void ghook(unsigned k, unsigned note, unsigned vel, unsigned gate);
#define GRD_HOOK(k, note, vel, gate) ghook(k, note, vel, gate)
#include "ui_test.c"
static int bad; static void ck(const char *w, int ok) { printf("kit: %-80s %s\n", w, ok ? "ok" : "FAIL"); bad += !ok; }
static uint32_t gn[8], gall, h[8], hn, other, loud; static int32_t mout[2 * CTL];
static void ghook(unsigned k, unsigned n, unsigned v, unsigned g) { (void)v; (void)g; if (k == 3) { gall++; if (kit_note(kit_place(n)) == n) gn[kit_place(n)]++; } }
static void run(uint32_t ms) { static uint32_t left; uint32_t b, i, lp = gen_rt[3].pos; for (b = 0; b < ms * 441u / 10u / CTL; b++) { mix_block(mout, CTL); left += CTL; if (left >= 1411u) { left -= 1411u; fm1_ms += 32u; host_ticks += 32000u; }
    for (i = 0; i < 2 * CTL; i++) if ((uint32_t)abs(mout[i]) > loud) loud = abs(mout[i]);
    if (gen_rt[3].pos != lp) { lp = gen_rt[3].pos; if (gen_mode(&trk[3]) == GEN_MARBLES && gen_rt[3].fired) { uint32_t n = gen_rt[3].last.note[0]; hn++; if (kit_note(kit_place(n)) == n) h[kit_place(n)]++; else other++; } } } }
static void zero(void) { memset(h, 0, sizeof h); memset(gn, 0, sizeof gn); gall = hn = other = 0; }
static uint32_t kinds(void) { uint32_t i, n = 0; for (i = 0; i < 8; i++) n += h[i] != 0; return n; }
int main(void)
{
    uint32_t i, k, ok; track_t *t = &trk[3];
    memset(trk, 0, sizeof trk); memset(&song, 0, sizeof song); memset(gen_rt, 0, sizeof gen_rt); fm1_ms += 1000; ui_power_on(); song.playing = 0;
    for (k = 0; k < NTRK; k++) { set_engine_of(&trk[k], TRK_DEF[k][0]); apply_preset_to(&trk[k], TRK_DEF[k][1]); trk[k].engine = trk[k].eng_req; grd_default(grd[k], k); for (i = 0; i < NSTEP; i++) trk[k].step[i] = GEN_STEP0, trk[k].step[i].time = ST_REST; }
    song.master_q12 = 2048; song.g[G_BPM] = 120; sel_set(3); set_engine_of(t, ENGI_DRUMX); run(200); t->p[P_SLEN] = 16; t->p[P_SDIV] = 2;
    t->p[P_GEN] = GEN_MARBLES; gen_adopt(t); t->p[P_MBT] = MBT_ALL; t->p[P_MBSPRD] = 90; t->p[P_MBSTEPS] = 0; t->p[P_MBDEJA] = 0; seq_start(); loud = 0; zero(); run(40000);
    ck("BOXIES: every drum comes, no other note, heard", kinds() == 8 && !other && loud > 500);
    t->p[P_MBSPRD] = 0; t->p[P_MBBIAS] = 0; zero(); run(4000); ck("SPREAD 0, BIAS 0: the KICK", kinds() == 1 && h[0]);
    for (i = 0; i < 16; i += 2) t->step[i].time = ST_NOTE, t->step[i].vel = 100, t->step[i].hit = i % 8 ? 8 : 1;
    t->p[P_MBSPRD] = 64; t->p[P_MBBIAS] = 64; t->p[P_MBT] = MBT_PATTERN; zero(); run(20000); ck("(1.7) PATTERN: its lane's steps (1 5 9 13), any drum", kinds() > 4 && hn > 30 && hn < 50 && !other);
    for (i = 0; i < 8; i++) grd[3][GV_POOL + 2 * i + 1] = 0;
    grd[3][GV_PON] = 1; grd[3][GV_POOL] = (int16_t)kit_note(0); grd[3][GV_POOL + 1] = 100; grd[3][GV_POOL + 2] = (int16_t)kit_note(5); grd[3][GV_POOL + 3] = 40;
    t->p[P_MBT] = MBT_ALL; zero(); run(20000); ck("(1.7) POOL: its drums alone, as weighed (KICK more than TOM)", kinds() == 2 && h[0] > h[5] && h[5] && !other);
    t->p[P_LNTRN] = 1; t->p[P_TRS0] = 1; zero(); run(8000); ck("TRNSPS +1: the next drum", h[1] && h[6] && kinds() == 2); t->p[P_LNTRN] = 0; grd[3][GV_PON] = 0;
    t->p[P_MBT] = MBT_ALL; t->p[P_MBPOLY] = 2; gen_print_ui(); for (ok = t->p[P_GEN] == GEN_OFF, i = 0; i < 16; i++) ok &= !t->step[i].n && __builtin_popcount(t->step[i].hit) == 2; ck("PRINT: hits in its grid, two a step", ok);
    t->p[P_GEN] = GEN_CART; for (i = 0; i < 16; i++) grd[3][GV_NOTE + i] = (int16_t)kit_note(i & 3); zero(); run(10000); ck("CARTESIUS: its steps' drums", gall > 10 && gn[0] + gn[1] + gn[2] + gn[3] == gall);
    for (i = 0; i < NPAGES && !(PAGES[i].graph == GR_GRID && PAGES[i].id[0] == GV_NOTE); i++) ; ui.home = 0; ui.page = i; grd[3][GV_NOTE] = 36; edit_param(0, 1); ck("NOTES' knob: KICK, TOM", grd[3][GV_NOTE] == 45 && page_visible(i));
    puts(bad ? "kit: FAILED" : "kit test passed"); return bad != 0;
}
