# Notes for future updates (after 1.4.8)

The user's list, collected from 2026-12-25. Each item waits for the user's go-ahead.

Done in 1.4.9: 1 and 2 (SAMPLE merged too, SET and TONE; REVERSE on TONE's row after DRIVE, not an EDIT 3 row; it plays
once, LOOP no say). SAMPLE's CUTOFF stays (the user: FILTER does more, but it costs next to nothing).
1.5.0: every synth, not only the five examples (the user: "ALL synth pages"); FILTER page 2 for all.

## 1. An engine's first EDIT pages on one page, where it reads well

The settings before FILTER go on one page as rows (page_t.row, as GENERATE does with four), instead of EDIT 1 (with
EDIT 3 as its second row) and EDIT 2 (with EDIT 4). Engine by engine: an engine opts in, so ANALOG, TABLE and the
others whose graph matters keep their two pages. Mockups shown to the user on 2026-12-25 (CRYPT theme):

| Engine   | Merged page                                                    | Rows | Graph                   | Pages    |
| -------- | -------------------------------------------------------------- | ---- | ----------------------- | -------- |
| HARMONIC | SPECTRUM: CENTRD FLUX INTRVL STACK / H LVL P LVL N LVL LOCK / EVEN DETUNE | 3 | a short spectrum strip | 1/4 → 1/3 |
| LOGIC    | SOURCES / OP 2 / SHAPE / GRAIN (all 16)                        | 4    | none                    | 1/4 → 1/3 |
| WEST     | OSC / MOD / GATE / STRIKE (all 16)                             | 4    | none                    | 1/4 → 1/3 |
| FM6      | OPS: ALGO FEEDBACK MOD LVL RATIO / MOD ENV VEL MOD DETUNE PATCH | 2   | the algorithm chart     | 1/6 → 1/5 |
| DRUM-X   | KIT: MORPH PITCH COLOR DECAY / NOISE FM FOLD DRIVE             | 2    | the kit's lanes         | 1/5 → 1/4 |

DRUM-X: only KIT and HIT combine; SOUND, LANE MIX and the last page stay as they are and move up one (pages 2, 3, 4).
The other engines' later pages (FM6's OPERATOR and ALL OPS, FILTER, VOICE) are unchanged, a page earlier.

To check when building: SELECT's row order and its footer, the presets' and automation's page references, the
remote panel and the screen reader's page names, the UI goldens.

## 2. SAMPLE: reverse playback

A REVERSE switch (OFF, ON) on a new EDIT 3 row for SAMPLE: each note played from the sample's end to its start. A
knob like any other, so it can be locked per step. To decide when building: a looped instrument (the pads) plays its
loop backwards and stops at the start, or keeps looping in reverse.

## 3. The family button steps pages, SELECT steps rows (asked 2026-12-26, after 1.5.0)

On a page with rows, pressing its button (EDIT, LFO, FX, SEQ...) goes to the next page, its first row, whichever row
is active; SELECT keeps stepping row by row (and on to the next page after the last row). Today both step row by row
(tests/ui_test.c engine_cycle: EDIT tapped walks EDIT 1, EDIT 3, EDIT 2, EDIT 4 as rows). To check when building:
the wrap from the family's last page back to its first, the footer's SELECT hint, MENU › LARGE (a row a page there:
the button by pages still), the EDIT layer's and the locks' page memory (ui.fam_last), the tests' cycles.
