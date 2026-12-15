/* (Coracle 1.3.2) a random hand on the panel: buttons (SHIFT with them), the seven knobs, keys and chords, played
 * and stopped, the audio running; every few frames the pattern data and every track's values checked for what the
 * firmware itself promises (step_t, param_desc_t). Built under the sanitizers it is the run that looks for memory
 * errors too.
 *   fuzz_test [seed] [frames]
 */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static uint32_t fz_state;
static uint32_t fz(uint32_t n)                          /* 0..n-1, its own generator (the firmware's rng() untouched) */
{
    fz_state ^= fz_state << 13;
    fz_state ^= fz_state >> 17;
    fz_state ^= fz_state << 5;
    return n ? fz_state % n : 0u;
}

static uint32_t fz_bad;
static char fz_last[96];                                /* the last action, for the report */
static void fz_fail(uint32_t f, const char *what, uint32_t a, uint32_t b, int32_t c)
{
    if (fz_bad < 24u)
        printf("fuzz: frame %u: %s (%u, %u, %d) after %s\n", f, what, a, b, c, fz_last);
    fz_bad++;
}

static void fz_check(uint32_t f)
{
    uint32_t tr, i, k, j, id;
    for (tr = 0; tr < NTRK; tr++) {
        const track_t *t = &trk[tr];
        for (i = 0; i < NSTEP; i++) {
            const step_t *s = &t->step[i];
            if (s->n > 4u)
                fz_fail(f, "a step with more than 4 notes", tr, i, s->n);
            if (s->time != ST_REST && s->time != ST_NOTE && s->time != ST_TIE)
                fz_fail(f, "a step's time unknown", tr, i, s->time);
            if (s->probability > 101u)
                fz_fail(f, "a step's CHANCE past 101", tr, i, s->probability);
            if (s->nudge < NUDGE_MIN || s->nudge > NUDGE_MAX)
                fz_fail(f, "a step's NUDGE out of range", tr, i, s->nudge);
            if ((s->cond & 15u) >= TC_COUNT)
                fz_fail(f, "a step's condition unknown", tr, i, s->cond);
            if (s->time == ST_NOTE && !s->hit) {
                if (s->acc & (uint8_t)~((1u << (s->n > 4u ? 4u : s->n)) - 1u))
                    fz_fail(f, "a tie bit past the step's notes", tr, i, s->acc);
                for (k = 0; k < s->n && k < 4u; k++) {
                    if (s->note[k] > 127u)
                        fz_fail(f, "a note past 127", tr, i, s->note[k]);
                    for (j = k + 1u; j < s->n && j < 4u; j++)
                        if (s->note[j] == s->note[k])
                            fz_fail(f, "a pitch twice on one step", tr, i, s->note[k]);
                }
            }
            if (s->time == ST_NOTE && !s->hit && i > 0u && i < (uint32_t)t->p[P_SLEN])   /* a tied note: sounding before */
                for (k = 0; k < s->n && k < 4u; k++)
                    if (step_tied(s, k)) {
                        uint32_t q = i - 1u, ok = 0;
                        while (q > 0u && t->step[q].time == ST_TIE)
                            q--;
                        for (j = 0; j < t->step[q].n && j < 4u; j++)
                            ok |= t->step[q].time == ST_NOTE && t->step[q].note[j] == s->note[k];
                        if (!ok)
                            fz_fail(f, "a tied note not sounding the step before", tr, i, s->note[k]);
                    }
        }
        for (id = 0; id < P_COUNT; id++) {
            const param_desc_t *d = track_desc(t, id);
            if (!d || !d->label)
                continue;
            if (id >= P_G0 && id <= P_G23 && !t->p[P_GOWN])
                continue;                               /* (the block: adopted when a generator first reads it, gen_adopt) */
            if (t->p[id] < d->min || t->p[id] > d->max)
                fz_fail(f, d->label, tr, id, t->p[id]);
        }
    }
}

static const uint8_t FZ_BTN[] = {B_FX, B_SCL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY,
                                 B_REC, B_OCTDN, B_OCTUP};

static const char *ui_title_now(void)
{
    static char b[40];
    snprintf(b, sizeof b, "page %u %s (GEN %d OWN %d)", (unsigned)ui.page, PAGES[ui.page].title, TSEL->p[P_GEN], TSEL->p[P_GOWN]);
    return b;
}

int main(int argc, char **argv)
{
    static int32_t out[2 * 1024];
    uint32_t seed = argc > 1 ? (uint32_t)strtoul(argv[1], 0, 10) : 1u, nf = argc > 2 ? (uint32_t)atoi(argv[2]) : 20000u;
    uint32_t f, played = 0, steps = 0;
    int seqfz = getenv("FZ_SEQ") != 0;
    fz_state = seed * 2654435761u + 1u;
    ui_power_on();
    for (f = 0; f < nf; f++) {
        uint32_t a = fz(100);
        if (seqfz && a >= 54u && a < 80u && fz(2)) {    /* (FZ_SEQ: the SEQ layer, REC on now and then) */
            uint32_t b = fz(5) ? B_SEQ : B_REC;
            snprintf(fz_last, sizeof fz_last, "%s on %s", B_NAME[b], ui_title_now());
            press(b);
            if (getenv("FZ_TRACE"))
                printf("f%u %s -> rec %x\n", f, fz_last, song.rec);
            continue;
        }
        if (a < 34u) {                                  /* a knob */
            int32_t d = (int32_t)fz(9) - 4;
            uint32_t e = fz(NE);
            snprintf(fz_last, sizeof fz_last, "%s %+d on %s", E_NAME[e], d ? d : 1, ui_title_now());
            turn(e, d ? d : 1);
        } else if (a < 54u) {                           /* a key, a chord now and then, held for a few frames */
            uint32_t m = 1u << fz(27), h = 1u + fz(6), x;
            if (!fz(4))
                m |= 1u << fz(27);
            snprintf(fz_last, sizeof fz_last, "keys %x on %s", m, ui_title_now());
            fm1_in.notes |= m;
            host_notes |= m;
            for (x = 0; x < h; x++)
                frame();
            fm1_in.notes &= ~m;
            frame();
        } else if (a < 80u) {                           /* a button: tapped, held, or with SHIFT */
            uint32_t b = FZ_BTN[fz(sizeof FZ_BTN)];
            if (b == B_SAVE && fz(3))                   /* (SAVE's dialogs: now and then) */
                b = B_SEQ;
            if (ui.menu && ui.menu_sel == MI_PANEL && (b == B_OCTUP || b == B_OCTDN))
                b = B_SEQ;                              /* (PANEL SETUP waits on the hardware's own clock: not here) */
            snprintf(fz_last, sizeof fz_last, "%s on %s", B_NAME[b], ui_title_now());
            if (!fz(6))
                hold(b);
            else if (!fz(5) && b != B_HOME)
                shift_lock(b);
            else
                press(b);
        } else if (a < 84u) {                           /* SHIFT + a knob */
            uint32_t e = EN_K1 + fz(4);
            int32_t d = (int32_t)fz(5) - 2;
            snprintf(fz_last, sizeof fz_last, "SHIFT + %s %+d on %s", E_NAME[e], d, ui_title_now());
            btn_down(B_HOME);
            frame();
            turn(e, d);
            btn_up(B_HOME);
            frame();
        } else {                                        /* time going by */
            snprintf(fz_last, sizeof fz_last, "a frame on %s", ui_title_now());
            frame();
        }
        if (song.playing || fz(4) == 0u)                /* the audio: a frame's worth, its blocks */
            for (a = 0; a < 705u / CTL; a++)            /* (16 ms: 22 control blocks) */
                mix_block(out, CTL);
        if (!fz(2000))                                  /* PLAY now and then, if the hand never did */
            press(B_PLAY);
        if ((f & 63u) == 0u || getenv("FZ_EVERY")) {
            uint32_t tr, i;
            fz_check(f);
            for (tr = 0, steps = 0; tr < NTRK; tr++)
                for (i = 0; i < NSTEP; i++)
                    steps += trk[tr].step[i].time == ST_NOTE;
        }
        played += song.playing != 0u;
        if (getenv("FZ_P") && f + (getenv("FZ_WIN") ? (uint32_t)atoi(getenv("FZ_WIN")) : 6u) >= (uint32_t)atoi(getenv("FZ_TRACE")) && f <= (uint32_t)atoi(getenv("FZ_TRACE"))) {
            uint32_t T = getenv("FZ_TRK") ? (uint32_t)atoi(getenv("FZ_TRK")) : 0u, id = (uint32_t)atoi(getenv("FZ_P"));
            const param_desc_t *d = track_desc(&trk[T], id);
            printf("f%u %s | eng %u req %u p %d base %d act %u valid %x mcount %u (%s %d..%d) play %u\n", f, fz_last, trk[T].engine, trk[T].eng_req, trk[T].p[id], motion_base[T][id], (motion_active[T][id / 32u] >> (id % 32u)) & 1u, motion_base_valid, motion.count,
                   d->label, d->min, d->max, song.playing);
        }
        if (getenv("FZ_TRACE") && f + 12u >= (uint32_t)atoi(getenv("FZ_TRACE")) && f <= (uint32_t)atoi(getenv("FZ_TRACE"))) {
            uint32_t i, k;
            uint32_t T = getenv("FZ_TRK") ? (uint32_t)atoi(getenv("FZ_TRK")) : 0u;
            printf("f%u %s | play %u rec %x sel %u cur %u eng %u vm %d len %d a1 %u pk %u vp %x.%x |", f, fz_last, song.playing,
                   song.rec, song.sel, ui.cursor, trk[T].engine, trk[T].p[P_VOICE], trk[T].p[P_SLEN], nsel.a1, nsel.picked,
                   nsel.vp[0], nsel.vp[1]);
            for (i = 0; i < 5u; i++) {
                const step_t *q = &trk[T].step[i];
                printf(" [%s%s", q->time == ST_TIE ? "T" : q->time == ST_NOTE ? "N" : "-", q->hit ? "h" : "");
                for (k = 0; k < q->n; k++)
                    printf(" %u%s", q->note[k], step_tied(q, k) ? "t" : "");
                printf(" a%x]", q->acc);
            }
            printf("\n");
        }
    }
    fz_check(nf);
    printf("fuzz: seed %u, %u frames (%u playing, %u notes written at the end): %u problems\n", seed, nf, played,
           steps, fz_bad);
    return fz_bad != 0u;
}
