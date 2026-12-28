/* SPDX-License-Identifier: GPL-3.0-only */
/* ((Coracle 1.4) the buses asleep (fx.c fxs_sleep) and the master at rest (master_rest): a render with them, against the
 * same render with every bus kept awake (fxs_never), bit for bit, over each reverb model, each DELAY MODE (TAPE with its
 * AGE, REVERSE), each CHORUS MODE with FEEDBACK, BASS+, notes with long silences between; and that they did sleep */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
#include <unistd.h>
#include <sys/wait.h>

static uint32_t slept;
static uint8_t play_on;                                 /* (render1: the sequencer's flag set, ui_power_on aside) */
static uint64_t render1(uint32_t rt, uint32_t dm, uint32_t cm, uint32_t never)
{
    static int32_t out[2 * CTL];
    uint64_t h = 1469598103934665603ull;
    uint32_t b, i, k;
    track_t *t;
    ui_power_on();
    song.playing = play_on;
    fxs_never = (uint8_t)never;
    song.master_q12 = 4096;                             /* (the harness starts at 0: nothing would be heard) */
    t = &trk[0];
    t->p[P_REV] = 90;
    t->p[P_DLY] = 80;
    t->p[P_CHOR] = 70;
    song.g[G_RTYPE] = (int16_t)rt;
    song.g[G_DMODE] = (int16_t)dm;
    song.g[G_DFDBK] = 100;
    song.g[G_DD] = dm == DM_TAPE ? 60 : song.g[G_DD];   /* (TAPE: AGE, its hiss) */
    song.g[G_CMODE] = (int16_t)cm;
    song.g[G_CFDBK] = cm ? 60 : 0;
    fx_lowcut = (uint8_t)(rt & 2u);                     /* (BASS+ on two of the models) */
    for (k = 0; k < 3u; k++) {
        trk_note_on(t, 48u + 7u * k, 110);
        for (b = 0; b < 400u; b++) {
            mix_block(out, CTL);
            for (i = 0; i < 2u * CTL; i++)
                h = (h ^ (uint32_t)out[i]) * 1099511628211ull;
        }
        trk_note_off(t, 48u + 7u * k);
        for (b = 0; b < 12000u; b++) {                  /* (8.7 s: past the tails) */
            mix_block(out, CTL);
            slept |= fxs_rev.on | fxs_dly.on << 1 | fxs_cho.on << 2;
            for (i = 0; i < 2u * CTL; i++)
                h = (h ^ (uint32_t)out[i]) * 1099511628211ull;
        }
    }
    fxs_never = 0;
    return h;
}
/* each render in a process of its own, from the same start (ui_power_on leaves the pool's lines as they were) */
static uint64_t render(uint32_t rt, uint32_t dm, uint32_t cm, uint32_t never, uint32_t *sl)
{
    int fd[2];
    uint64_t r[2] = {0, 0};
    pid_t c;
    if (pipe(fd))
        return 0;
    c = fork();
    if (!c) {
        slept = 0;
        r[0] = render1(rt, dm, cm, never);
        r[1] = slept;
        if (write(fd[1], r, sizeof r) != (ssize_t)sizeof r)
            _exit(1);
        _exit(0);
    }
    if (read(fd[0], r, sizeof r) != (ssize_t)sizeof r)
        r[0] = 0;
    waitpid(c, 0, 0);
    close(fd[0]);
    close(fd[1]);
    if (getenv("FXS_V")) printf("  slept %llu\n", (unsigned long long)r[1]);
    *sl |= (uint32_t)r[1];
    return r[0];
}

int main(void)
{
    uint32_t rt, dm, cm, bad = 0, n = 0, sl = 0, a_any = 0;
    for (rt = 0; rt < RT_N; rt++)
        for (dm = 0; dm < DM_N; dm++)
            for (cm = 0; cm < 3u; cm++) {
                uint64_t a = render(rt, dm, cm, 0, &sl), b = render(rt, dm, cm, 1, &sl);
                n++;
                a_any |= a != 0;
                if (getenv("FXS_V")) printf("%u %u %u: %016llx %016llx\n", rt, dm, cm, (unsigned long long)a, (unsigned long long)b);
                if (a != b) {
                    printf("fxsleep: reverb %u, delay MODE %u, chorus MODE %u: asleep differs from awake  FAIL\n", rt, dm, cm);
                    bad++;
                }
            }
    printf("fxsleep: %u renders the same asleep as awake; slept: reverb %s, delay %s, chorus %s\n", n - bad,
           sl & 1u ? "yes" : "NO", sl & 2u ? "yes" : "NO", sl & 4u ? "yes" : "NO");
    if (bad || sl != 7u || !a_any) {
        printf("fxsleep: FAILED (bad %u, slept %u, any %u)\n", bad, sl, a_any);
        return 1;
    }
    {   /* ((Coracle 1.5.1) the sequencer playing: no bus sleeps (render1 runs the same tails, song.playing set) */
        uint32_t sp = 0;
        int fd[2];
        pid_t c;
        if (pipe(fd))
            return 1;
        c = fork();
        if (!c) {
            slept = 0;
            play_on = 1;
            (void)render1(0, 0, 1, 0);
            if (write(fd[1], &slept, sizeof slept) != (ssize_t)sizeof slept)
                _exit(1);
            _exit(0);
        }
        if (read(fd[0], &sp, sizeof sp) != (ssize_t)sizeof sp)
            sp = 99;
        waitpid(c, 0, 0);
        close(fd[0]);
        close(fd[1]);
        printf("fxsleep: sequencer playing: %s\n", sp ? "a bus slept  FAIL" : "no bus slept  ok");
        if (sp)
            return 1;
    }
    printf("fxsleep: all passed\n");
    return 0;
}
