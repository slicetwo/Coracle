/* SPDX-License-Identifier: GPL-3.0-only */
/* (Coracle 1.2) helpers the engines' EDIT 3, EDIT 4 knobs share (engine_t.edit2, P_X0..P_X7) */

/* DRIFT d (0..127): cents for a note's oscillator k (0, 1, 2 ..): the note's RAND (mod.c), a different way each, up to
 * +-25 cents at 127: each note a little off, its oscillators apart */
static inline int32_t ex_drift(const voice_t *v, int32_t d, uint32_t k)
{
    int32_t r = k ? (int16_t)(uint16_t)((uint32_t)(uint16_t)v->mrnd * (40503u + 2u * k)) : v->mrnd;
    return (r * d * 25) >> 22;
}
/* FOLD f (1..127): a sine wavefolder, x (|x| < 2^20) at a gain of 1 .. ~7 folded into +-32767 */
static inline int32_t ex_fold(int32_t x, int32_t f)
{
    x = (x * (64 + f * 3)) >> 6;
    return osc_sine((uint32_t)x << 15);
}
/* an FTYPE knob of only the TYPEs that need two words of state (LP BP HP NOTCH MS20): its value's vfilter.c TYPE */
static const char *const N_FTYPE2[] = {"LP", "BP", "HP", "NOTCH", "MS20"};
static inline uint32_t ex_ftype2(int32_t v)
{
    static const uint8_t T[5] = {VFT_LP, VFT_BP, VFT_HP, VFT_NOTCH, VFT_MS20};
    return T[clamp(v, 0, 4)];
}
/* b[0..n): through the filter of TYPE ft at cut (0..127 << 8) and res (0..127), state st (2 words; LP24 and LADDR 4),
 * then a soft knee above k (0: none) and << sh, onto out at the voice's amplitude (voice_amp2) */
static void ex_filter_out(int32_t *b, int32_t *out, uint32_t n, const vmod_t *m, uint32_t ft, int32_t cut, int32_t res,
                          int32_t *st, int32_t k, uint32_t sh)
{
    vf_coef_t c;
    uint32_t i;
    vf_coef(&c, ft, cut, res);
    vf_run(&c, b, n, st);
    for (i = 0; i < n; i++)
        out[i] += voice_amp2((k ? soft_knee(b[i], k) : b[i]) << sh, m, i);
}
