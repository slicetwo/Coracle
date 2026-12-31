/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 slicetwo */
/* (Coracle; first in Korakle 0.6.1) no clicks from a value that jumps (fx.c includes it, before the tracks are mixed):
 *   - sm_set: LEVEL, PAN and the sends of a track go to where they are set over some 6 ms, a block at a time; a part that was silent
 *     starts where they are;
 *   - sm_join: a sound that changes at once (another preset, a WAVE, the FILTER's MODE ..) leaves its wave somewhere else from
 *     one sample to the next. The difference is taken in at that sample and let go over the next 5 ms: the wave goes on
 *     from where it was. Only when what the sound is made of changed, and only a step larger than the wave itself makes */
static struct { int32_t v[6]; struct { int32_t z[4], o; uint32_t sig, snd; uint8_t f; } j[2]; uint8_t on, dn; } smt[NTRK];   /* (j: the track, SPREAD's side) */
enum { SM_PAN, SM_CHO, SM_DLY, SM_REV, SM_SPR, SM_LVL };
/* a track's six for this block, on their way to where they are set: q[]; its PAN back */
static __attribute__((noinline)) int32_t sm_set(const track_t *t, int32_t *q)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, j;
    int32_t *v = smt[k].v, d;
    q[SM_PAN] = t->p[P_PAN] * 64, q[SM_CHO] = t->p[P_CHOR] * 258, q[SM_DLY] = t->p[P_DLY] * 258;
    q[SM_REV] = t->p[P_REV] * 258, q[SM_SPR] = ((t->p[P_SPRD] + 1) >> 1) * 64;   /* ((1.8) as 1.7: 127 hard apart */
    q[SM_LVL] = LEVEL_Q12[t->p[P_LEVEL] & 127] * 16;
    for (j = 0; j < 6u; j++) {
        d = q[j] - v[j];
        if (d && (smt[k].on & 1u))
            q[j] = v[j] + (d / 8 ? d / 8 : d);
        v[j] = q[j];
    }
    smt[k].on |= 1u;
    return q[SM_PAN];
}
static __attribute__((noinline)) void sm_rest(uint32_t k)   /* the part silent: the next note starts afresh */
{
    memset(&smt[k], 0, sizeof smt[k]);
}
/* no voice left, but the wave was not at 0 (a sound changed under it): one more block and more, till it is there */
/* ((Coracle 1.8) no longer than 4 blocks (3 ms): the part faded to 0 over them (sm_join), then silent. A DIST or INSERT
 * that leaves a DC kept it running for ever, never silent) */
static __attribute__((noinline)) int sm_left(uint32_t k)
{
    int32_t z = smt[k].j[0].z[0];
    if (smt[k].dn)
        return --smt[k].dn != 0;
    smt[k].j[0].sig = smt[k].j[1].sig = 0;
    if (smt[k].j[0].o || z > 8 || z < -8)
        return smt[k].dn = 4;
    return 0;
}
static uint32_t sm_sig(const track_t *t)             /* what the sound is made of */
{
    uint32_t i, h = t->engine | (uint32_t)t->preset << 8 | (uint32_t)(uint16_t)t->p[P_VFMODE] << 16;
    h = h * 31u + (uint32_t)(t->p[P_VFTYPE] | t->p[P_DTYPE] << 8 | t->p[P_ITYPE] << 16 | (t->p[P_SPRD] > 0) << 24);
    for (i = 0; i < 8u; i++)
        h = h * 31u + (uint32_t)(t->p[P_E0 + i] + t->p[P_X0 + i] * 256);
    return h;
}
static __attribute__((noinline)) void sm_join(const track_t *t, int32_t *b, uint32_t n, uint32_t side)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i, s = sm_sig(t) | 1u;
    int32_t *z = smt[k].j[side].z, o = smt[k].j[side].o;
    int fresh = !smt[k].j[side].sig;                    /* ((1.8) a side's first block: nothing to join, nor to fade in
                                                         * (SPREAD's side alone faded: its middle and sides apart) */
    if (s != smt[k].j[side].sig && !fresh && (smt[k].on & 0x80u)) {
        int32_t e = 2 * z[0] - z[1] - b[0], a = z[0] - 2 * z[1] + z[2], c = z[1] - 2 * z[2] + z[3], q = e < 0 ? -e : e;
        a = a < 0 ? -a : a, c = c < 0 ? -c : c;
        if (q > 3 * (a > c ? a : c) + 48)             /* (the wave's own bends: left alone) */
            o = clamp(e, -(1 << 20), 1 << 20);
    }
    smt[k].j[side].sig = s;
    s = t->engine | (uint32_t)t->preset << 8 | (uint32_t)t->user << 16;   /* (another sound: its wave may go off anywhere */
    if (s != smt[k].j[side].snd && !fresh && (smt[k].on & 0x80u)) {                 /* from there: in over 3 blocks, the old one's */
        smt[k].j[side].f = 3;                                             /* place let go under it) */
        o = z[0];
    }
    smt[k].j[side].snd = s;
    if (smt[k].j[side].f) {
        uint32_t f = 3u - smt[k].j[side].f--;
        for (i = 0; i < n; i++)
            b[i] = (b[i] >> 5) * (int32_t)(f * 32u + (i < 32u ? i : 31u)) / 3;
    }
    if (smt[k].dn) {                                    /* ((1.8) the last blocks: down to 0, dn/4 .. (dn-1)/4 (64ths) */
        int32_t g = smt[k].dn * (16 << 10), st = (16 << 10) / (int32_t)n;   /* (Q10 64ths) */
        for (i = 0; i < n; i++, g -= st)
            b[i] = (b[i] >> 6) * (g >> 10);
    }
    if (o)
        for (i = 0; i < n && o; i++) {
            b[i] += o;
            o -= o / 64 ? o / 64 : o > 0 ? 1 : -1;
        }
    smt[k].j[side].o = o;
    z[0] = b[n - 1u], z[1] = b[n - 2u], z[2] = b[n - 3u], z[3] = b[n - 4u];
    if (!side)
        smt[k].on |= 0x80u;
}
