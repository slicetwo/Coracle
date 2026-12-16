# Pages as rows (built on mutable-seq after 1.3.3; not released yet)

Approved by the user (2026-12-16) from the mockups: related sets of four knobs share one page as rows, as the 1.3 SEQ
pages do (page_t.row). SELECT steps row by row, then to the next page; the footer names the next row, the row number in
the track colour, the page number at the right.

Decisions:
- The active row: outlined in the track colour. The other rows stay on screen, dimmed.
- Two rows by default; three where a page needs them (the graph smaller); four with no graph (BOXIES, DELAY).

## Sound (EDIT), every engine; ANALOG first

| Page   | Row 1                          | Row 2                                  |
| ------ | ------------------------------ | -------------------------------------- |
| OSC    | OSC: WAVE WAVE 2 DETUNE MIX    | OSC 2: XMOD RING NOISE NTONE           |
| TONE   | TONE: FTYPE CUTOFF RES DRIVE   | COLOR: FOLD DRIFT SUBOSC SUBWAV        |
| FILTER | FILTER: MODE TYPE CUTOFF RES   | FILTER 2: ENV AMT KEYTRK ATTACK DECAY  |
| VOICE  | VOICE: VOICE GLIDE GL MODE PRIO| VOICE 2: ALLOC DETUNE SPREAD           |

The graph follows the active row (TONE: the filter curve on row 1, the waveform on row 2).

## GENERATE
- BOXIES: one page, four rows, no graph: GENERATE RESET PRINT / SPREAD BIAS STEPS DEJA VU / LENGTH RANGE T MODE
  T BIAS / RATCH GATE RND NOTES.
- EUCLID, GRILL: two rows (their own, then DENSITY), their graph kept.

## LFO (10 pages -> 6)
- LFO 1: RATE WAVE PHASE FADE / SYNC TRIG POLARITY ENV SYNC; its graph.
- LFO 2, 3, 4: RATE SHAPE SLOPE SMOOTH / MODE SYNC POL (LFO MODES, SYNCS, POLS gone); the "2 " prefixes dropped.
- S&H, MOD as now.

## FX
- GLO DELAY: up to four rows, no graph: DELAY / DELAY 2 (the MODE's own; none on MONO STEREO PING) / DLY TONE /
  DLY MORE; the MODE in the title, PRESETS picks it.
- GLO REVERB: REVERB / REV TONE / PLATE (only on PLATE); the decay graph.
- CHORUS, GLOBAL as now.
- Track FX: FX sends / DRIVE on one page with DRIVE's curve; DELAY, REVERB, INSERT, SLICER, DUCK as now.

## As built
- page_t.row 2: a stacked row (1 stays the SEQ rows' one page each). ui.c stk_rows: how many show; under LARGE's tall
  cards, HOME, SHIFT, a layer or a FREE TAKE one row a page as before.
- The panel is drawn full size and squashed into the room left (gfx.c cv_squash), its texts set after at their own
  size; FILTER's LOW / HIGH left out there. GLO DELAY has no panel even with three rows.
- The row counter stays in the panel's corner (none where there is no panel); the footer's page count counts pages.
- EUCLID and GRILL keep their 1.3 rows (not stacked) for now.

## Open
- ENV: each envelope's CURVE beside its ADSR (CURVES page gone)? Not yet asked for.

Mockups: ANALOG rows, BOXIES one page, FX and LFO rows (sent in the chat, 2026-12-16).
