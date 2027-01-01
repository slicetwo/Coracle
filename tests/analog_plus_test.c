/* SPDX-License-Identifier: GPL-3.0-only */
/* ANALOG's FTYPE LPG PING RING, WAVE 2 TZFM, the four waves (SAWSQR PD HALFSN STEPS) with SHAPE, and LOGIC (RING MIN MAX
 * DIFF AND OR XOR BXOR): each sounds, bounded, does what it says; a fuzz of random ANALOG sounds (run it under
 * -fsanitize=address,undefined). cc -O1 -Ibuild/gen -Ifirmware/src -Itests -o build/host/analog_plus_test
 * tests/analog_plus_test.c -lm */
#define UI_TEST_MAIN ui_test_main                 /* (the UI too: the LOGIC row, the user presets, AUTOMATION's names) */
#include "ui_test.c"
static int ap_bad;
static int32_t ob[2 * CTL];
static void ck(const char *what, int ok) { printf("analog+: %-96s %s\n", what, ok ? "ok" : "FAIL"); ap_bad += !ok; }
static uint32_t ap_peak;
#define peak ap_peak
#define bad ap_bad
#define fresh ap_fresh
#define play ap_play
static uint32_t play(track_t *t, uint32_t note, uint32_t blocks, int off)   /* its hash; peak set */
{
    uint32_t b, i, h = 2166136261u;
    peak = 0;
    trk_note_on(t, note, 110);
    for (b = 0; b < blocks; b++) {
        mix_block(ob, CTL);
        for (i = 0; i < CTL; i++) {
            h = (h ^ (uint32_t)ob[2 * i]) * 16777619u;
            if ((uint32_t)abs(ob[2 * i]) > peak) peak = (uint32_t)abs(ob[2 * i]);
        }
    }
    if (off) {
        trk_note_off(t, note);
        for (b = 0; b < 600; b++) mix_block(ob, CTL);
    }
    return h;
}
static track_t *fresh(void)
{
    ui_power_on();
    host_tracks_init();
    host_preset(&trk[0], 0, 0);
    trk[0].p[P_VOICE] = V_POLY;
    trk[0].p[P_LEVEL] = 100;
    return &trk[0];
}
int main(void)
{
    track_t *t;
    uint32_t f, w, sh, j, h[AL_N], hs[3], pk[4], late[4], ok;
    ashape_t hh;
    /* FTYPE LPG PING RING */
    for (f = 0; f < 4u; f++) {
        t = fresh();
        t->p[P_SUS] = 127;
        t->p[P_E4] = (int16_t)(f == 0u ? 0 : AF_LPG + f - 1u);
        t->p[P_E6] = 40;
        play(t, 48, 20, 0); pk[f] = peak;
        for (j = 0; j < 200; j++) mix_block(ob, CTL);
        play(t, 48, 60, 1); late[f] = peak;     /* (the same note again: a retrigger; PING / RING struck again) */
    }
    t = fresh(); t->p[P_E4] = AF_LPG;
    ok = str_eq(track_desc(t, P_E6)->label, "DEPTH");
    t->p[P_E4] = AF_PING;
    ok &= str_eq(track_desc(t, P_E6)->label, "DECAY");
    ck("FTYPE LPG PING RING: each sounds; RES named DEPTH (LPG), DECAY (PING RING)", pk[0] > 500u && pk[1] > 200u &&
       pk[2] > 200u && pk[3] > 200u && late[2] > 0u && ok);
    /* TZFM */
    for (f = 0; f < 2u; f++) {
        t = fresh();
        t->p[P_E0] = 3; t->p[P_E1] = (int16_t)(f ? AW2_TZFM : 4); t->p[P_E3] = 0; t->p[P_X0] = 90;
        h[f] = play(t, 48, 40, 1);
    }
    ck("WAVE 2 TZFM: XMOD a through-zero FM index, another sound than XMOD's PM", h[0] != h[1] && peak < 32767u);
    /* the four waves */
    for (w = 0, ok = 1; w < 4u; w++)
        for (f = 0; f < 2u; f++) {
            for (sh = 0; sh < 3u; sh++) {
                t = fresh();
                t->p[P_E0] = (int16_t)(f ? 0 : AW_SAWSQR + w);
                t->p[P_E1] = (int16_t)(f ? AW2_TZFM + 1u + w : 0);
                t->p[P_E3] = f ? 127 : 0;
                t->p[AP_SHAPE] = (int16_t)(sh == 0u ? -64 : sh == 1u ? 0 : 63);
                hs[sh] = play(t, 57, 30, 1);
                ok &= peak > 300u && peak < 32767u;
            }
            ok &= hs[0] != hs[1] && hs[1] != hs[2];
        }
    ck("SAWSQR PD HALFSN STEPS (WAVE and WAVE 2): each sounds, bounded, SHAPE moves it", ok);
    analog_shape_of(&hh, 0);
    for (j = 0, ok = 1; j < 256u; j++) {
        uint32_t ph = j << 24;
        ok &= abs(analog_wave(AS_PD, ph, 0, &hh) - osc_sine(ph + 0x40000000u)) < 400;
        ok &= abs(analog_wave(AS_STEPS, ph, 0, &hh)) > 32000;
        ok &= analog_wave(AS_SAWSQR, ph, 0, &hh) == osc_saw(ph, 0);
    }
    {
        int64_t dc = 0;
        analog_shape_of(&hh, 64 << 8);
        for (j = 0; j < 4096u; j++) dc += analog_wave(AS_HALFSN, j << 20, 0, &hh);
        ok &= llabs(dc / 4096) < 400;
    }
    ck("  at SHAPE's left PD a cosine, STEPS a square, SAWSQR the saw; HALFSN's DC taken off", ok);
    /* LOGIC */
    for (w = 0, ok = 1; w < AL_N; w++) {
        t = fresh();
        t->p[P_E2] = 700; t->p[P_E3] = 64; t->p[P_X1] = 127; t->p[AP_LOGIC] = (int16_t)w;
        h[w] = play(t, 48, 30, 1);
        ok &= peak > 200u && peak < 32767u;
    }
    for (w = 0; w < AL_N; w++) for (j = w + 1u; j < AL_N; j++) ok &= h[w] != h[j];
    t = fresh();
    ok &= str_eq(track_desc(t, AP_LOGIC)->label, "LOGIC") && str_eq(track_desc(t, AP_SHAPE)->label, "SHAPE");
    for (j = 0, w = 0; j < NPAGES; j++) w += PAGES[j].graph == GR_ALOGIC;
    ck("LOGIC: RING MIN MAX DIFF AND OR XOR BXOR each its own sound, bounded; LOGIC and SHAPE named; one LOGIC row",
       ok && w == 1u);
    {
        int32_t a, b2;
        for (j = 0, ok = 1; j < 8u; j++) {
            a = (int32_t)(j * 9000u) - 32000; b2 = 30000 - (int32_t)(j * 7000u);
            ok &= analog_logic(AL_MIN, a, b2) - 10923 == (a < b2 ? a : b2) &&
                  analog_logic(AL_MAX, a, b2) + 10923 == (a > b2 ? a : b2) && analog_logic(AL_RING, a, b2) == (a * b2) >> 15;
        }
        ck("  MIN, MAX, RING as their math", ok);
    }
    /* presets untouched: every factory ANALOG preset plays as the plain path always did (LOGIC, SHAPE 0) */
    t = fresh();
    for (j = 0, ok = 1; j < ENG_ANALOG.npresets; j++) {
        host_preset(t, 0, j);
        ok &= t->p[AP_LOGIC] == 0 && t->p[AP_SHAPE] == 0;
    }
    ck("every ANALOG preset loads LOGIC RING, SHAPE 0 (as before)", ok);
    /* the UI and the stores: the LOGIC row on ANALOG only, five rows shown at once; a user sound keeps LOGIC and SHAPE;
     * AUTOMATION names them as themselves, not a drum lane's DECAY */
    {
        uint32_t r, n, lrow = NPAGES;
        char nm[16];
        t = fresh();
        sel_set(0);
        set_engine_of(TSEL, 0); TSEL->engine = TSEL->eng_req;
        for (j = 0; j < NPAGES; j++) if (PAGES[j].graph == GR_ALOGIC) lrow = j;
        ok = lrow < NPAGES && page_visible(lrow);
        go_title("EDIT 1"); frame();
        n = stk_rows(&r);
        ok &= n == 5u && r == 0u && !graph_h();
        go_title("LOGIC"); frame();
        n = stk_rows(&r);
        ok &= n == 5u && r == 4u && stk_skip == 0u;
        set_engine_of(TSEL, ENGI_WEST); TSEL->engine = TSEL->eng_req;
        ok &= !page_visible(lrow);
        ck("the LOGIC row: ANALOG's only; all five of ANALOG's rows shown at once, no panel under them", ok);
        t = fresh();
        sel_set(0);
        set_engine_of(TSEL, 0); TSEL->engine = TSEL->eng_req;
        TSEL->p[AP_LOGIC] = AL_XOR; TSEL->p[AP_SHAPE] = -37; TSEL->p[P_E0] = AW_SAWSQR + 1;
        up_store(7, "LOGICTEST");
        TSEL->p[AP_LOGIC] = 0; TSEL->p[AP_SHAPE] = 0; TSEL->p[P_E0] = 0;
        up_load(7);
        ok = TSEL->p[AP_LOGIC] == AL_XOR && TSEL->p[AP_SHAPE] == -37 && TSEL->p[P_E0] == AW_SAWSQR + 1;
        memset(up_rec(7), 0, sizeof *up_rec(7));
        ck("a user ANALOG sound saved and loaded: its LOGIC, SHAPE and WAVE come back", ok);
        ok = ev_id_ok(TSEL, AP_LOGIC) && ev_id_ok(TSEL, AP_SHAPE);
        ev_name(TSEL, AP_LOGIC, nm);
        ok &= strstr(nm, "LOGIC") != 0;
        ev_name(TSEL, AP_SHAPE, nm);
        ok &= strstr(nm, "SHAPE") != 0;
        ck("AUTOMATION: LOGIC and SHAPE on an ANALOG track are events of their own, named so", ok);
    }
    /* a fuzz: random ANALOG values (the new ones too), notes on and off */
    {
        uint32_t it, b, i, r = 12345;
        t = fresh();
        for (it = 0; it < 3000u; it++) {
            if (it % 50u == 0u) t = fresh();
            for (i = 0; i < 16u; i++) {
                uint32_t id = i < 8u ? P_E0 + i : P_X0 + i - 8u;
                const param_desc_t *d = track_desc(t, id);
                r = r * 1103515245u + 12345u;
                t->p[id] = (int16_t)(d->min + (int32_t)((r >> 8) % (uint32_t)(d->max - d->min + 1)));
            }
            r = r * 1103515245u + 12345u; t->p[AP_LOGIC] = (int16_t)((int32_t)((r >> 8) % 128u) - 64);
            r = r * 1103515245u + 12345u; t->p[AP_SHAPE] = (int16_t)((int32_t)((r >> 8) % 128u) - 64);
            r = r * 1103515245u + 12345u; t->p[P_LD_SHP] = (int16_t)((int32_t)((r >> 8) % 128u) - 64);
            trk_note_on(t, 20u + (r >> 9) % 90u, 120);
            for (b = 0; b < 8u; b++) mix_block(ob, CTL);
            if (it % 7u == 0u) trk_note_off(t, 20u + (r >> 9) % 90u);
        }
        ck("fuzz: 3000 random ANALOG sounds (every value, LOGIC and SHAPE out of range too): no crash", 1);
    }
    puts(bad ? "ANALOG+ TEST FAILED" : "analog+ tests passed");
    return bad != 0;
}
#undef bad
#undef peak
