/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
#define FELUCCA_FAVORITES 1
/* Stable engine/preset references; fixed capacity independent of optional engines. */
typedef struct {
    uint8_t factory[16][32]; /* engine 0..15, preset 0..255 */
    uint32_t user, filter;
} favorites_t;
static favorites_t favorites;
/* ((Coracle 1.4) the byte of a factory sound's mark, 0: none kept. Rows 14 and 15 are also Skiff's settings (row 15:
 * CPU 2 CORES, the flags, the project restored; row 14 from byte 8: THEME CUSTOM's colours), row 1 from byte 2 MIDI
 * LEARN's map: before, a TABLE sound's mark wrote over the settings (TABLE, 15, its sounds 40..47: CPU 2 CORES) and
 * WEST's had none. Now DIGITAL keeps row 1's bytes 0, 1; DRUM-X row 14's 0..7; TABLE and WEST row 10's 24, 25 and
 * 26, 27 (DRUM's, retired, whose 13 sounds use bytes 0, 1) */
static uint8_t *fav_byte(uint32_t engine, uint32_t preset)
{
    uint32_t row = engine, at = 0, n = 32;
    if (engine >= NENGINES || preset >= 256u)
        return 0;
    if (engine == ENGI_DIGITAL)
        n = 2;
    else if (engine == ENGI_DRUMX)
        n = 8;
    else if (engine == ENGI_TABLE || engine == ENGI_WEST || engine == 17u || engine == 18u) {   /* ((Coracle 1.4.8)
                                                         * and LOGIC, HARMONIC (ENGI_LOGIC, ENGI_HARM) */
        row = 10;
        at = engine == ENGI_TABLE ? 24u : engine == ENGI_WEST ? 26u : engine == 17u ? 28u : 30u;
        n = 2;
    }
    return preset / 8u < n ? &favorites.factory[row][at + preset / 8u] : 0;
}
static int favorite_has(uint32_t engine, uint32_t preset)
{
    const uint8_t *b;
    if (engine == NENGINES)
        return preset < UP_SLOTS && ((favorites.user >> preset) & 1u);
    b = fav_byte(engine, preset);
    return b && ((*b >> (preset % 8u)) & 1u);
}
static int favorite_set(uint32_t engine, uint32_t preset, int on)
{
    uint8_t *b;
    if (engine > NENGINES || (engine == NENGINES ? preset >= UP_SLOTS : !fav_byte(engine, preset)))
        return 0;
    if (favorite_has(engine, preset) == !!on) return 0;
    if (engine == NENGINES) {
        if (on) favorites.user |= 1u << preset;
        else favorites.user &= ~(1u << preset);
    } else {
        b = fav_byte(engine, preset);
        if (on) *b |= (uint8_t)(1u << (preset % 8u));
        else *b &= (uint8_t)~(1u << (preset % 8u));
    }
    return 1;
}
