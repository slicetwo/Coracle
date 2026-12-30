/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 slicetwo */
/* (Coracle 1.6; first in Korakle 0.5) GENERATE CARTESIUS: a track's sequencer as sixteen notes in a 4 x 4 grid and a place on it (seq.c includes it).
 * Two Euclidean patterns, each with its own LENGTH, FILL, DIV (of the track's DIV) and PROB: a hit of X moves the
 * place one to the right, one of Y one down. TRIG OUT says which moves play the note they reach. Both
 * in the same moment are one note: its GATE, VELOCITY and RATCHET those of the axis that played it, or, both, the
 * middle of the two.
 * A step can be OFF. SEEK: the place goes on at once to the next that is ON. STUTTER, SLEEP: it counts on underneath, and
 * until it comes to one that is ON the note before plays again (STUTTER) or nothing does (SLEEP).
 * The clocks: one count from PLAY, in 1152ths of a quarter (GRD_Q), which step each pattern is on is worked out of it: patterns of
 * any DIV stay together however long they play, a tempo that moves too, and a DIV changed on the way is in time.
 * The values: core.h grd[], params.c GRD_D (their descriptors) */
static struct {
    uint32_t w, f, rem;                              /* the count, its fraction / 2^12, what a block left over */
    uint8_t first, gen;                              /* the block PLAY starts in; PLAY's number (a track of another: from the top) */
} grc __attribute__((section(".pool")));
typedef struct {
    uint32_t last[4];                                /* the step each pattern played last */
    uint32_t rn, rp, rg;                             /* RATCHET: samples to the next repeat, between them, their gate */
    uint32_t u[4];                                   /* the step each counts in */
    uint8_t gen, moved, vx, vy, cur, wait, playing;  /* the count's place; the step heard; under it on one that is OFF */
    int8_t ox, oy;                                   /* ((1.7) the matrix's X ADDR, Y ADDR at the last move */
    uint8_t rl, ri, rc, rv;                          /* repeats left, the one next, how many, the first's velocity */
    int8_t rr;                                       /* .. their RAMP */
} grr_t;
static grr_t grr[NTRK] __attribute__((section(".pool")));
static int grd_mode(const track_t *t) { return gen_mode(t) == GEN_CART; }
static int grd_on(const int16_t *v, uint32_t c) { return v[GV_ON + (c & 15u)] != 0; }
static int grd_hit_nf(uint32_t n, uint32_t f, uint32_t pos) { return f && pos * f % n < f; }
static int grd_hit(const int16_t *v, uint32_t c, uint32_t pos)   /* pattern c (0 X, 2 Y): a hit at pos of its LENGTH */
{
    uint32_t n = (uint32_t)clamp(v[c * 4u], 1, 64), f = (uint32_t)clamp(v[c * 4u + 1u], 0, (int32_t)n);
    return grd_hit_nf(n, f, pos);
}
/* (1.6) pattern c's LENGTH and FILL as they play: the matrix's X LENGTH, X FILL, Y LENGTH, Y FILL (mod.c MD_CG) on
 * them, AMT 64 their whole range (LENGTH 1..64, FILL 0..64, at most the LENGTH) */
static uint32_t grd_lf(const track_t *t, const int16_t *v, uint32_t c, uint32_t *fill)
{
    int32_t n = v[c * 4u], f = v[c * 4u + 1u];
    if (mod_has(t, MD_CG + c))
        n += mod_dsum(t, MD_CG + c, 63);
    n = clamp(n, 1, 64);
    if (mod_has(t, MD_CG + c + 1u))
        f += mod_dsum(t, MD_CG + c + 1u, 64);
    *fill = (uint32_t)clamp(f, 0, n);
    return (uint32_t)n;
}
static uint32_t grd_at(uint32_t k) { return ((uint32_t)(grr[k].vy + grr[k].oy) & 3u) * 4u + ((uint32_t)(grr[k].vx + grr[k].ox) & 3u); }   /* the place track k is on ((1.7) the matrix's ADDRs on it) */
#define GRD_Q 1152u                                  /* (48 x 24: every DIV of every DIV whole) */
#define GRD_16 (GRD_Q / 4u)
static void grd_start(uint32_t pos16)                /* PLAY, or a place in the song (1/16s) */
{
    grc.w = pos16 * GRD_16;
    grc.f = grc.rem = 0;
    grc.first = 1;
    grc.gen++;
}
static __attribute__((noinline)) void grd_clock(uint32_t n)   /* once a block, before the tracks */
{
    uint32_t s = div_samples(2), x;                  /* (samples to a 1/16) */
    if (grc.first == 1u) {                           /* (this block: step 1 of all) */
        grc.first = 2;
        return;
    }
    grc.first = 0;
    if (!s || !n)
        return;
    while (n) {                                      /* (an external clock's block may be long) */
        x = n > 256u ? 256u : n;
        n -= x;
        x = (x * GRD_16 << 12) + grc.rem;
        grc.f += x / s;
        grc.rem = x % s;
        grc.w += grc.f >> 12;
        grc.f &= 0xFFFu;
    }
}
/* pattern c's step: the track's DIV, slower or faster by its own */
static uint32_t grd_u(const track_t *t, const int16_t *v, uint32_t c)
{
    static const uint8_t DEN[6] = {1, 2, 4, 8, 3, 6};    /* (fx.c DIV_DEN's) */
    uint32_t d = (uint32_t)clamp(t->p[P_SDIV], 0, 9), i = (uint32_t)clamp(v[c * 4u + 2u], 0, (int32_t)NELEM(GRD_M) - 1);
    return (d < 6u ? GRD_Q / DEN[d] : GRD_Q << (d - 5u)) * GRD_M[i][0] / GRD_M[i][1];
}
/* the step a pattern of u a step is on, SWING (0..100: its every other step up to a third of one late) in */
static uint32_t grd_step(uint32_t u, int32_t sw)
{
    uint32_t p = grc.w / (2u * u), r = grc.w % (2u * u);
    return 2u * p + ((uint64_t)((r << 8) | (grc.f >> 4)) * 300u >= (uint64_t)(u << 8) * (uint32_t)(300 + clamp(sw, 0, 100)));
}
static uint32_t grd_note(const track_t *t, uint32_t c)
{
    if (drum_track(t))                               /* (a kit: a drum) */
        return kit_note(kit_place((uint32_t)grd[trk_index(t)][GV_NOTE + (c & 15u)]));
    return (uint32_t)clamp(scale_snap(t, clamp(grd[trk_index(t)][GV_NOTE + (c & 15u)], 24, 103)), 0, 127);
}
#ifndef GRD_HOOK
#define GRD_HOOK(k, note, vel, gate) ((void)0)         /* host: a note of CARTESIUS's */
#endif
static __attribute__((noinline)) void grd_play(track_t *t, grr_t *r, uint32_t vel, uint32_t gate, uint32_t again)
{
    static step_t held[NTRK] __attribute__((section(".pool")));   /* (what a RATCHET plays again: the step as it was, TRNSPS in it) */
    step_t g = GEN_STEP0;
    const step_t *s;
    uint32_t k = trk_index(t);
    g.time = ST_NOTE;
    g.n = 1;
    g.note[0] = (uint8_t)grd_note(t, r->cur);
    g.vel = (uint8_t)clamp((int32_t)vel, 1, 127);
    if (again) {
        g = held[k];
        g.vel = (uint8_t)clamp((int32_t)vel, 1, 127);
        s = &g;
    } else {
        s = lanes_apply(t, &gen_rt[k], &g, 0, &g);   /* (TRNSPS) */
        held[k] = *s;
    }
    t->fire_idx = (uint8_t)t->seq_idx;
    t->seq_hold = 0;
    t->rat_left = 0;
    seq_step(t, s, div_samples((uint32_t)t->p[P_SDIV]), SEQ_ROLLED);
    t->rat_left = 0;                                 /* (its GATE and repeats are the grid's own) */
    t->seq_hold = 0;
    seq_k[k] = seq_tm[k] = 0;
    seq_h2[k] = 0;
    t->seq_off = gate ? gate : 1u;
    GRD_HOOK(k, s->note[0], s->vel, gate);
}
static uint32_t grd_ramp(uint32_t v, int32_t ramp, uint32_t i, uint32_t n)   /* repeat i of n: up to v, or down from it */
{
    int32_t a = ramp < 0 ? -ramp : ramp, far = (int32_t)(ramp < 0 ? i : n - 1u - i);
    return n < 2u ? v : (uint32_t)clamp((int32_t)v * (100 * (int32_t)(n - 1u) - a * far) / (100 * (int32_t)(n - 1u)), 1, 127);
}
static __attribute__((noinline)) void grd_tick(track_t *t, uint32_t n)
{
    uint32_t k = trk_index(t), c, ev = 0, a, ax = 0, s, per = 0, gate = 0, vel = 0, rat = 0, fire[2];
    int32_t ramp = 0;
    const int16_t *v = grd[k];
    grr_t *r = &grr[k];
    if (r->gen != grc.gen || !r->playing) {          /* PLAY, or CARTESIUS just chosen: from the first step */
        memset(r, 0, sizeof *r);
        r->vx = (uint8_t)((v[GV_COL] - 1) & 3);          /* ((1.7) from X ADDR, Y ADDR (OCT on NOTES moves them) */
        r->vy = (uint8_t)((v[GV_ROW] - 1) & 3);
        r->gen = grc.gen;
        r->playing = 1;
        r->cur = 0xFF;
        for (c = 0; c < 4u; c += 2u) {
            r->u[c] = grd_u(t, v, c);
            r->last[c] = grc.w % r->u[c] || grc.first != 2u ? grd_step(r->u[c], v[c < 2u ? GV_XSW : GV_YSW]) : 0xFFFFFFFFu;
        }
    }
    if (r->rl) {
        if (r->rn > n)
            r->rn -= n;
        else {
            r->rn = r->rn + r->rp - n;
            r->rl--;
            grd_play(t, r, grd_ramp(r->rv, r->rr, r->ri, r->rc), r->rg, 1);
            r->ri++;
        }
    }
    for (c = 0; c < 4u; c += 2u) {
        uint32_t u = grd_u(t, v, c);
        s = grd_step(u, v[c < 2u ? GV_XSW : GV_YSW]);
        if (u != r->u[c])                            /* (another DIV: from its next step) */
            r->u[c] = u, r->last[c] = s;
        if (s == r->last[c])
            continue;
        r->last[c] = s;
        uint32_t fl, ln = grd_lf(t, v, c, &fl);      /* ((1.6) the matrix's on them) */
        if (grd_hit_nf(ln, fl, s % ln) && (v[c * 4u + 3u] >= 100 || (int32_t)(rng() % 100u) < v[c * 4u + 3u]))
            ev |= 1u << c;
    }
    if (!ev)
        return;
    for (c = 0; c < 16u && !grd_on(v, c); c++)
        ;
    if (c == 16u) {                                  /* (every step OFF) */
        r->cur = 0xFF;
        r->rl = 0;
        return;
    }
    {                                                /* a move (the first hit: onto step 1) */
        if (r->moved) {
            r->vx = (uint8_t)((r->vx + (ev & 1u)) & 3u);
            r->vy = (uint8_t)((r->vy + ((ev >> 2) & 1u)) & 3u);
        }
        r->moved = 1;
        r->ox = (int8_t)(mod_has(t, MD_CG + 4u) ? mod_dsum(t, MD_CG + 4u, 4) : 0);   /* ((1.7) the matrix's X ADDR, */
        r->oy = (int8_t)(mod_has(t, MD_CG + 5u) ? mod_dsum(t, MD_CG + 5u, 4) : 0);   /* Y ADDR: the place moved */
        c = ((uint32_t)(r->vy + r->oy) & 3u) * 4u + ((uint32_t)(r->vx + r->ox) & 3u);
        r->wait = 0;
        if (!grd_on(v, c)) {
            if (v[GV_MODE] == GRD_SEEK) {            /* along the way it goes, else in reading order */
                uint32_t i, d = (ev & 5u) == 1u ? 1u : (ev & 5u) == 4u ? 4u : 0u;
                for (i = 1; d && i < 4u; i++) {
                    uint32_t e = d == 1u ? (c & 12u) | ((c + i) & 3u) : (c + 4u * i) & 15u;
                    if (grd_on(v, e))
                        break;
                }
                if (d && i < 4u)
                    c = d == 1u ? (c & 12u) | ((c + i) & 3u) : (c + 4u * i) & 15u;
                else
                    while (!grd_on(v, c))
                        c = (c + 1u) & 15u;
                r->vx = (uint8_t)((c - (uint32_t)r->ox) & 3u);   /* (the place itself: without the matrix's) */
                r->vy = (uint8_t)(((c >> 2) - (uint32_t)r->oy) & 3u);
            } else
                r->wait = 1;
        }
        if (!r->wait)
            r->cur = (uint8_t)c;
    }
    fire[0] = (ev & 1u) && v[GV_TRIG] != 1;
    fire[1] = (ev & 4u) && v[GV_TRIG] != 0;
    if (!(fire[0] | fire[1]))
        return;
    r->rl = 0;
    if (r->cur == 0xFF || (r->wait && v[GV_MODE] == GRD_SLEEP))
        return;
    s = div_samples(2);
    for (a = 0; a < 2u; a++)                         /* X's, Y's, or the two together: the middle */
        if (fire[a]) {
            uint32_t o = a * 2u, u = r->u[o], len = u / GRD_16 * s + u % GRD_16 * s / GRD_16;
            int32_t g = v[GV_GATE + o], q = v[GV_VEL + o], z = v[GV_VEL + o + 1u];
            if (v[GV_GATE + o + 1u])                   /* ((1.6.1) RNDGATE both ways: - shorter, + longer) */
                g += (v[GV_GATE + o + 1u] > 0 ? 1 : -1) * (int32_t)(rng() % (uint32_t)((v[GV_GATE + o + 1u] < 0 ? -v[GV_GATE + o + 1u] : v[GV_GATE + o + 1u]) + 1));
            q += z > 0 ? q * ((int32_t)(rng() % (uint32_t)(2 * z + 1)) - z) / 100 : 0;
            ax++;
            per += len;
            gate += len / 100u * (uint32_t)clamp(g, 1, 200);
            vel += (uint32_t)clamp(q, 1, 127);
            {                                        /* ((1.7) R PROB: the chance it ratchets; RNDCNT: that it ratchets a
                                                      * count drawn, 2 .. RATCH) */
                uint32_t rc = (uint32_t)clamp(v[GV_RAT + o], 1, 8);
                int32_t rp = v[GV_RPROB + o], rn = v[GV_RPROB + o + 1u];
                if (rc > 1u && rp < 100 && (int32_t)(rng() % 100u) >= rp)
                    rc = 1u;
                else if (rc > 2u && rn > 0 && (int32_t)(rng() % 100u) < rn)
                    rc = 2u + rng() % (rc - 1u);
                rat += rc;
            }
            ramp += v[GV_RAT + o + 1u];
        }
    per /= ax, gate /= ax, vel /= ax, ramp /= (int32_t)ax;
    rat = (rat + ax - 1u) / ax;
    if (rat > 1u) {
        r->rp = r->rn = per / rat;
        r->rg = gate / rat;
        if (r->rg >= r->rp)                          /* (each its own hit) */
            r->rg = r->rp - r->rp / 16u;
        r->rl = (uint8_t)(rat - 1u);
        r->ri = 1;
        r->rc = (uint8_t)rat;
        r->rv = (uint8_t)vel;
        r->rr = (int8_t)ramp;
        gate = r->rg;
    }
    grd_play(t, r, grd_ramp(vel, ramp, 0, rat), gate, 0);
}

/* (1.6.1) SEQUENCE's GATE RND for track k (seq.c seq_step) */
static int32_t seq_grnd(uint32_t k) { return clamp(grd[k % NTRK][GV_GRND], -100, 100); }
