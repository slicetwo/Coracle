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

## 4. Effects awake while the sequencer plays (the user's clicks, 2026-12-26)

Clicks on the first DRUM-X hit after a quiet gap, with the delay asleep (fx.c fxs_sleep: a bus whose send has been
silent 0.5 s and whose state is exactly zero is skipped). The user confirmed the delay going to sleep; asleep is bit
for bit what running gives (tests/fxsleep_test.c), so the likely cause is the wake: the hit's voices, the delay and
the reverb all starting in one block, past its time (MENU › CPU 35 % is an average). Fix: while the sequencer plays,
the buses don't sleep (or only after several seconds' silence); stopped, as now. Costs CPU only in quiet passages.

## 5. DRUM grid: velocity per hit (the user's bug report, 2026-12-26)

A step holds one velocity (step_t.vel) shared by every lane's hit, and an accent bit per lane (127), so the grid's
VELOCITY changes all the step's hits. Chosen direction: a ghost bit per lane (1 byte a step: about 400 B of RAM, plus
the undo ring's and the launch queue's step copies), so a hit is ghost, normal (the step's velocity) or accented. The
ghost level: undecided (MENU, the project, or a GHOST knob on the drum track's LANE MIX page, recommended). Old
projects load unchanged, no ghosts. RAM is tight (1.1 KB left): see 6.

## 6. More memory (asked 2026-12-26; options given, none chosen)

Now: RAM (.data + .bss) 93,104 of 94,208; pool 351,864 of 360,448 (8 KB kept spare); flash about 17 KB left.

Chosen (the user, 2026-12-26):
- Undo: 5 levels to 3 (undo_ring, .ramx: about 4 KB of the RAM code's area).
- (5 tracks, not 6: chosen, then withdrawn the same evening: keep 6 for now.)
- SLICER (stutter): one shared recording for 2 tracks at a time, not one each (sl_buf: about 32 KB of the pool with 6
  tracks). To settle: what a third track's STUTTER does (nothing, or takes the oldest one's).
- Save/load buffers shared (proj_slot, proj_scratch, proj_wire_u, upf, up_bank, st_buf: about 34 KB, never in use
  together, to confirm first): about 10 to 15 KB across RAM and the pool.
- Then the line between RAM and the pool moved (firmware/app.ld MEMORY: POOL's ORIGIN up, RAM's LENGTH by the same,
  in 4 KiB steps, as Skiff 2.5 moved 4 KiB the other way): both are the same SRAM, the line is our map's. Part of what
  the pool frees goes to RAM (the tight one: 1.1 KB left), the rest stays, the pool's 8 KB spare kept. How much each
  way: to settle with the user when building (suggested: about half to RAM). The per-hit ghost velocity (5) needs
  about 0.4 KB of RAM of it. To check: the update loader's region (loader.ld LDR) over RAM, the stacks, the PC guard.
