# Notes for future updates (after 1.4.8)

The user's list, collected from 2026-12-25. Each item waits for the user's go-ahead.

Done in 1.4.9: 1 and 2 (SAMPLE merged too, SET and TONE; REVERSE on TONE's row after DRIVE, not an EDIT 3 row; it plays
once, LOOP no say). SAMPLE's CUTOFF stays (the user: FILTER does more, but it costs next to nothing).
1.5.0: every synth, not only the five examples (the user: "ALL synth pages"); FILTER page 2 for all.

Done in 1.5.1 (2026-12-28): 3, 4, 5, and of 6 the undo levels, the save/load buffer and STUT's recordings. 7
(four-operator FM in FM6's place): set aside by the user for now.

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

## 3. The family button steps pages, SELECT steps rows (asked 2026-12-26, after 1.5.0) — done

Done: ui.c open_family skips the page's other rows (page_of_row); SELECT as before. EDIT on ANALOG now walks EDIT 1,
FILTER, VOICE; LARGE the same. tests/ui_test.c test_fam_pages, the cycles updated.

On a page with rows, pressing its button (EDIT, LFO, FX, SEQ...) goes to the next page, its first row, whichever row
is active; SELECT keeps stepping row by row (and on to the next page after the last row). Today both step row by row
(tests/ui_test.c engine_cycle: EDIT tapped walks EDIT 1, EDIT 3, EDIT 2, EDIT 4 as rows). To check when building:
the wrap from the family's last page back to its first, the footer's SELECT hint, MENU › LARGE (a row a page there:
the button by pages still), the EDIT layer's and the locks' page memory (ui.fam_last), the tests' cycles.

## 4. Effects awake while the sequencer plays (the user's clicks, 2026-12-26) — done

Done: fx.c fxs_sleep keeps every bus awake while song.playing; stopped, they sleep as before. tests/fxsleep_test.c
checks it.

Clicks on the first DRUM-X hit after a quiet gap, with the delay asleep (fx.c fxs_sleep: a bus whose send has been
silent 0.5 s and whose state is exactly zero is skipped). The user confirmed the delay going to sleep; asleep is bit
for bit what running gives (tests/fxsleep_test.c), so the likely cause is the wake: the hit's voices, the delay and
the reverb all starting in one block, past its time (MENU › CPU 35 % is an average). Fix: while the sequencer plays,
the buses don't sleep (or only after several seconds' silence); stopped, as now. Costs CPU only in quiet passages.

## 5. DRUM grid: velocity per hit (the user's bug report, 2026-12-26) — done

Done: step_t.gst, a ghost bit per lane. A hit is GHOST, as written or ACCENT: KNOB 3 (ACC) on the selection steps it a
level each way; ACC + a hit's key goes ACCENT, GHOST, as written in turn. The grid draws a ghost small and faint; the
footer's ACC says ON, GHOST or --. Its level: MENU › CONTROL › GHOST, 25 40 55 70 % of the step's velocity (40 % by
default), a setting of the unit: a track parameter is not possible (P_COUNT is at 247, the editor's limit) and the
project record has no room for a global. Kept in the PLAYHEAD LINE byte's spare bits (firmware before 1.5.1 reads a
GHOST other than 40 % as PLAYHEAD LINE ON). The pattern bank keeps ghosts: a step with any has time 3 (never written
before), its record version 4, which 1.5.0 and before show as an empty pattern; a pattern without ghosts is saved byte
for byte as before. The web editor knows no ghosts (they stay on the unit unless it rewrites the step).

A step holds one velocity (step_t.vel) shared by every lane's hit, and an accent bit per lane (127), so the grid's
VELOCITY changes all the step's hits. Chosen direction: a ghost bit per lane (1 byte a step: about 400 B of RAM, plus
the undo ring's and the launch queue's step copies), so a hit is ghost, normal (the step's velocity) or accented. The
ghost level: undecided (MENU, the project, or a GHOST knob on the drum track's LANE MIX page, recommended). Old
projects load unchanged, no ghosts. RAM is tight (1.1 KB left): see 6.

## 6. More memory (asked 2026-12-26; chosen 2026-12-27) — partly done

Done: undo 5 → 3 levels; MIDI's selection table (2 KB) moved from RAM into the room that freed in .ramx; storage.c's
own 3.8 KB buffer (st_buf) gone, it uses project.c's staging buffer (the only save/load buffer that could be shared:
the others hold data that must stay); STUT four recordings shared by the six tracks (slicer.c SL_NREC; PERFORM's 32 KB
loop still fits), 16 KB of the pool freed. Not done: moving the RAM/pool line (firmware/app.ld) — the split is the
user's to choose once the target sizes are measured (a CI build).

Now: RAM (.data + .bss) 93,104 of 94,208; pool 351,864 of 360,448 (8 KB kept spare); flash about 17 KB left.

Chosen (the user, 2026-12-26):
- Undo: 5 levels to 3 (undo_ring, .ramx: about 4 KB of the RAM code's area).
- (5 tracks, not 6: chosen, then withdrawn the same evening: keep 6 for now.)
- SLICER (stutter): (2026-12-27, chosen instead) four recordings shared by the six tracks: a fifth track on STUT plays
  live (the SLICER page says "4 TRACKS ON STUT: LIVE") until one is free.
- Save/load buffers shared (proj_slot, proj_scratch, proj_wire_u, upf, up_bank, st_buf: about 34 KB, never in use
  together, to confirm first): about 10 to 15 KB across RAM and the pool.
- Then the line between RAM and the pool moved (firmware/app.ld MEMORY: POOL's ORIGIN up, RAM's LENGTH by the same,
  in 4 KiB steps, as Skiff 2.5 moved 4 KiB the other way): both are the same SRAM, the line is our map's. Part of what
  the pool frees goes to RAM (the tight one: 1.1 KB left), the rest stays, the pool's 8 KB spare kept. How much each
  way: to settle with the user when building (suggested: about half to RAM). The per-hit ghost velocity (5) needs
  about 0.4 KB of RAM of it. To check: the update loader's region (loader.ld LDR) over RAM, the stacks, the PC guard.

## 7. Four-operator FM in FM6's place (asked 2026-12-27: "let's try fm4 and see how it goes")

DIGITAL (eng_digital.c, kept in the tree, FELUCCA_FM4=1) instead of FM6, for memory. FM6 reaches about 30 of the
firmware's files (its OPERATOR and ALL OPS pages, the user patch bank, 6 x 128 bytes of FM6 patches in every project,
the web editor's FM6 support) and 26 test and web files. A host build's sizes: FM6 about 33 KB of code (host x86, the
unit's is smaller, about 15.5 KB) and 7.5 KB of tables, 3 KB of RAM, 3.7 KB of pool (the user patches); DIGITAL about
9 KB of host code and 1.9 KB of RAM. On the unit: about 15 to 18 KB of flash and 5 to 6 KB of RAM and pool back.
Waiting on the user: what an FM6 track of a saved project becomes (a converted DIGITAL sound, lossy, or the init
sound); whether the user's FM6 patches are kept in the project record untouched; one firmware with FM6 gone, or a
second trial build beside the main one.

## 8. EDIT pages: the engine and preset name always on the bottom line (asked 2026-12-29, for the next update) — done in 1.7.0

Every EDIT page (and its rows) shows the track's engine and its preset's name at the bottom, abbreviated where they
don't fit (the user: "Even if things need slight abbreviations"). Today that line has the SELECT hint on the left
("SELECT: OSC 2") and the page count on the right ("1/3"). Settled 2026-12-29: the SELECT hint stays on the left, as the fixed text
**SELECT: NEXT ROW** (or **SLCT: NEXT ROW** where the name needs the room; either is fine with the user) on every
page with rows (the row's name no longer; it says what SELECT does); the
engine and preset name go right-justified on the same line, where the page count was; the page count moves to the top
of the screen. With the short hint, the engine and preset name have
most of the line. On a page's last row (and a page without rows) SELECT goes on to the next page: there the hint reads
**SELECT: NEXT PAGE** (settled 2026-12-29). Still to settle when it is built: how a long preset name is cut (engine short names such as ANLG, FM6, DRMX?).


## 9. SEQ pages by MODE (asked 2026-12-29, for the next update) — done in 1.7.0

The user: "The order of sequencer pages is still whacky." The plan (settled 2026-12-29):

- **SEQUENCE, page 1:** MODE chooses STEP, CART, EUC, GRILL or BOXIES: the old GENERATE choice (P_GEN; OFF shown as
  STEP), so nothing new is saved and old projects load as they are. A synth track offers STEP / CART / BOXIES, a drum
  track all five (EUCLID and GRILL play kits only). SEQ opens on SEQUENCE on every track, drum tracks too (the grid one
  SEQ tap on). Row 2 (GATE, GATE RND, DIR) shows for every mode but CART (the generators' notes play through the step
  sequencer).
- **PRINT and RESET** move to SEQUENCE, so the GENERATE page goes (its row: GENERATE, RESET, PRINT). Settled 2026-12-29: a
  third row on SEQUENCE (PRINT, RESET), the picture shrunk to make room; shown only for EUC, GRILL, BOXIES.
- **Page 2 on:** the mode's own pages: STEP NOTES (the roll; the grid on a drum track) and FEEL; CART X Y, SETTINGS,
  NOTES, STEPS; EUC, GRILL, BOXIES their own pages (rows of GENERATE before). The piano roll only in STEP. Then the
  modifier pages: LANES (STEP only, settled 2026-12-29: the other modes have their own ratchets, chance and
  velocity), TRNSPS, AUTOMATION, LISTS. The sequencing pages always come before the modifiers; CART keeps several
  pages (X Y, SETTINGS, NOTES, STEPS), so the modifiers start later there. Page mockups before building.
- **BOXIES** (its rows BOXIES, BOXIES 2, BOXIES 3; GENERATE's row gone frees row 4):
  - **T MODE PATTERN:** row 4 becomes a simple 16-step drum lane, its own rhythm to make the pattern from (the
    written steps before), set with the keys like the DRUM grid (settled 2026-12-29). Saved in a block like
    CARTESIUS's (no parameter ids left).
  - **VARY is no T MODE any more** (the user: "it's a melodic mode"); it becomes an on/off knob named **POOL**
    (settled 2026-12-29). T MODE keeps the rhythm (PATTERN, COIN, ALL). POOL OFF: notes from the scale as now
    (SPREAD, BIAS, STEPS); POOL ON: notes drawn from up to 8 notes of the scale, each with a weight (0: left out), on
    **a page of their own**, **POOL**, after BOXIES', shown while POOL is on: four rows NOTE, WEIGHT, NOTE, WEIGHT
    (1-2, 3-4, 5-6, 7-8). On a kit the notes are its drums (as CARTESIUS's). A project on T MODE VARY before loads as
    PATTERN + POOL ON, its pool filled from the notes written in its steps (by how often each plays), so it sounds the
    same. POOL and its notes are saved in the block too (not automatable, not MIDI-learnable).

## 10. Done in 1.7.0 besides 8 and 9 (asked 2026-12-29)

- CART: SEQUENCE's SWING dimmed; TRIG OUT, X SWING, Y SWING on SEQUENCE's second row; SETTINGS from GATE; under
  RATCHET X R PROB, X RNDCNT, Y R PROB, Y RNDCNT (the chance it ratchets; that its count is drawn, 2 .. RATCH).
- VOICE shows counts (16 for POLY); T5, T6 at 8 voices; they shed first unless a kit or MONO / LEGATO / UNISON.
  (Their voice arrays stay 16 long: splitting them needs track_t.v as a pointer, bound at start-up in every harness;
  not done. The cap gives the CPU side.)
- The over-budget loops: slicer_assign returns early, out of line; gx_tick out of line; launch_swap by words.
- DENSITY stays a row of its own (stacked under GRILL its map's labels overlap).
- Projects 3584 bytes (PROJ_SKF4E, 3456, read).

## 11. CART: SEQUENCE's and X Y's pictures the same size (asked 2026-12-29) — done in 1.7.0

Both pages have two rows, but SEQUENCE draws the grid and patterns at a different size from X Y (ui_graph.c draw_graph:
X Y is drawn "for its room", unsquashed; SEQUENCE through seq_cart_page). Draw them the same way.

## 12. CART NOTES: a footer tip for OCT− / OCT+ (asked 2026-12-30, for the next build) — done in 1.8.0

On CARTESIUS's NOTES page OCT moves the row or column (ui_input.c grd_oct) but nothing says so. Add a hint, e.g.
"OCT-/+: ROW" or "OCT-/+: COLUMN" by which way it would move, beside SELECT's.

## 13. The smooth patch (clicks, pops, speed; asked 2026-12-30, for the next build) — done in 1.8.0

`docs/plans/patches/coracle-1.7.0-smooth.patch` (from Korakle 0.6.1; its notes beside it). One commit on 1.7.0: fades for
engine, preset, filter, DIST and insert changes (`smooth.c`, included by `fx.c`), LEVEL PAN SPREAD and the sends glide,
the delay's two read points cross-faded, reverse delay's length changed only at a pass's start, COMB CHORUS FLANGER
start filled, `voice_start` clears a reused voice's filter state (TABLE's crash); faster chorus, master mix and
`mix_split`. Checked here on 1.7.0 (a1c5748): `git am` applies cleanly; audio_test, stdelay_test, mod_test pass.
When it goes in:
- Every sound changes slightly: make the 212 sound-regression renders again (tests/golden.txt), then run the full suite.
- `tests/smooth_test.c` needs an argument (`s`: the play scenes, `k [engine]`: every knob swept); it isn't in
  run_tests.sh and crashes without one. Add it to the suite, or keep it a tool.
- Flash: the image is 579,340 B by its notes, of 581,564: about 2.2 KB left for the rest of the next build (the OCT tip).
- Not fixed, by its notes: an insert type changed by a key or knob can leave a value out of the new type's range
  (FLANGER FDBK 123 of 96, SYNC −2: its random seeds 20, 42).
- Not tried on a unit. The version stays v1.7.0 in it: set the next number.

## 14. Delay: PAN and a stereo OFFSET (asked 2026-12-30, for the next build; design settled) — done in 1.8.0

A new row under GLO > DLY MORE, DLY SPACE: PAN, OFFSET, OFF UNIT (G_ values, saved with the project).
- PAN: the delay return's balance, every MODE (MONO, TAPE, REVERSE: places the echoes; STEREO, PING, MULTI: tilts them).
  Per-block gains, no cost to speak of.
- OFFSET: one, shared by every MODE. One side's repeats later than the other's: + the right later, - the left, 0 as now.
  MONO, TAPE, REVERSE: a second read point for the late side (they turn stereo; one read a sample more); STEREO, PING:
  the late line's time offset; MULTI: the late side's taps shifted.
- OFF UNIT, a toggle: MS (OFFSET -50 .. +50 ms) or SYNC (OFFSET in note values of the tempo, +- 1/64 .. 1/8 with the
  triplets and dotted between, as DELAY's TIME).
- Check the cost against the ~2.2 KB flash left after item 13.

## 15. Synced LFOs: RATE an offset (asked 2026-12-30, for the next build) — done in 1.8.0

With SYNC on (LFO 1, LFO 2..4), RATE bends the synced speed: noon exactly in sync; a curve, fine near noon, out to
half speed (full left) and double (full right). Automatable, so speed changes glide. Back at noon it re-locks to the
beat (catches up quietly). Factory sounds with SYNC on and RATE off noon: set RATE to noon in their presets, so they
sound as before.

## 16. Flash: FLUTE's samples halved (asked 2026-12-30, for the next build) — done in 1.8.0

The room items 13 - 15 need (about 2.2 KB is left after 13). tools/gen_samples.py: FLUTE's notes 0.68 s -> 0.34 s
(SET_KEEP), the sustain loop from 0.20 s instead of 0.40 s (the 0.06 s crossfade kept), so the loop is 0.14 s.
- Frees about 11 KB (FLUTE's three zones are ~22.5 KB of SMP_DATA). PIANO untouched; FLUTE PAD and FLUTE keep working.
- The loop is half as long: listen for a more static or buzzy sustain on a unit; if it shows, start the loop later
  (0.24 s) and keep it 0.10 s.
- Changes only SAMPLE sounds on FLUTE: regenerate their sound-regression goldens.

## 17. SCALE to all tracks: QNT and LOCK too (asked 2026-12-30, for the next build) — done in 1.8.0

Held SCL + OCT+ (ui_layer.c layer_oct, "SCALE TO ALL TRACKS") copies this track's ROOT and SCALE to every other track
(kits apart). Copy P_QUANT and P_TLOCK as well; TRANSP stays each track's own. OCT- still puts them all back (check it
restores QNT and LOCK too). Update the ui_test that covers it.

## 18. CART NOTES, CART STEPS: SELECT the usual way round (asked 2026-12-30, for the next build) — done in 1.8.0

1.7's page_order (ui.c) reversed these pages' rows, so turning SELECT right climbs the grid (1-4 up to 13-16): the
other way from every page. Drop the reversal: right goes down the screen (13-16 .. 1-4), left goes up. The pages still
open on the bottom row, 1-4 (open_family). Update grid_test's row-order tests and the ui_render scenes that step them.

## 19. To investigate: microtonal scales (asked 2026-12-31; after 1.8.0's testing)

Now: a SCALE is a 12-bit mask of the semitones allowed; every engine is given semitone notes (12-EDO).
- Cheap: a TUNING beside SCALE (the project's scale, one for the melodic tracks): 12 cents offsets, one a pitch class,
  added to the pitch before the engine (12 bytes a tuning, a few hundred of code). Just intonation, maqam (Rast,
  Bayati ..: quarter tones), Persian and raga tunings, meantone, Werckmeister, gamelan-like. The keys, steps, SCALE,
  CHORD, FOLLOW, LANES unchanged: the notes land a little sharp or flat.
- Big: more than 12 to the octave (19, 24, 31-EDO, Bohlen-Pierce): note numbering, the keys' layout, the roll, chords,
  FOLLOW, LANES, MIDI. Needs real flash freed first.
- To settle: MIDI out (other gear hears plain semitones unless pitch bend is sent per track); the project's or a
  track's; a curated list (8 - 12) the user picks. Flash: 1.8.0 has ~1.3 KB left.

## 20. To investigate: other time signatures (asked 2026-12-31; after 1.8.0's testing)

Now: a bar is 16 steps and a beat 4 (the status line's bar.beat, ui_blocks.c; the click's accent; where a launch or a
pattern change waits). LENGTH (1 - 64 steps) already makes odd lengths (a 7/8 as 14 sixteenths), but the clock and
the screen still count in 4/4.
- A METER (the project's, GLO or SEQ): beats a bar (2 - 15) and the beat's value (/4, /8: a beat 4 or 2 steps). It
  would set bar.beat, the click's accent, launch and PERFORM quantize, LISTS' bars, FREE TAKE's bar guess, the bars
  of LFO and delay SYNC (a bar's note values), REC's count-in, MIDI clock's song position.
- A track's own length stays as it is (polymeters: a 5-step track against a 4/4 project).
- To settle: one meter for the project or a list entry's own (meter changes through a song); what counts as a bar
  for SYNC values (1/1 = a bar, or 4 beats). Flash as 19.

## 21. ANALOG: LPG PING RING, TZFM, four waves with SHAPE, LOGIC (asked 2027-01-01, for the next build)

docs/plans/patches/coracle-analog-features.patch (Korakle's [PATCH 1/2]) and coracle-analog-features-ui-golden.patch
([2/2]: tests/ui_golden.txt's hashes only, ANALOG's pages with the LOGIC row, MOMENTARY's FTYPE RING). Both `git
apply` clean on 47ebcb7 (2/2 on 1/2); 1/2's analog_plus_test passes there (ASan/UBSan). The hashes are of Korakle's
render: regenerate ui_golden.txt here anyway (and again after 22's five-row layout), review the pictures.
- FTYPE + LPG, PING, RING (a vactrol gate; RES named DEPTH or DECAY); WAVE 2 + TZFM; WAVE and WAVE 2 + SAWSQR, PD,
  HALFSN, STEPS (SHAPE); a LOGIC row on EDIT (LOGIC: RING MIN MAX DIFF AND OR XOR BXOR; SHAPE), stored in lanes 1 and
  2's DECAY (a kit's only); NOISE TONE's state clamped.
- Flash: about +1.7 KB of code on the PC build, so likely 1.5 - 2 KB on the unit; 1.8.0 has ~1.3 KB left. Needs a
  cut first (see the options: TABLE's wavetables halved ~12 KB; a small engine ~2 - 4 KB).
- Sounds: presets load LOGIC RING, SHAPE 0, the plain path as before: the goldens should hold; check.

## 22. Stacked rows: five at once (asked 2027-01-01, with 21)

docs/plans/patches/coracle-analog-five-rows.patch (slicetwo's, from Korakle): a page of five stacked rows shows all
five (rows 37 px apart, cards 35 high, the label and value raised; four or fewer as before: 47, 44), no panel under
five; scrolling past five kept. Also: a saved ANALOG user sound keeps LOGIC and SHAPE (upreset.c up_skip: they were
left out), and AUTOMATION's list no longer names them as a drum lane's (ui_events.c).
- Applies clean on 21's patch on b4faa9c; ui_test passes there; rendered with 0 lint findings (DELAY in TAPE and
  MULTI, ANALOG's OSC with the LOGIC row: all five rows readable).
- tests/ui_render.c needs one change: its roll film's buffer (line ~2350) sized by COL_H, no longer a constant: size
  it by CARD_H.

## 23. TABLE out of the unit (asked 2027-01-01, for the next build)

"We can ditch TABLE again completely": the engine (eng_table.c, 4.5 KB) and its wavetables (WT_I 24.7 KB, WT_G): about
29 KB freed. As DRUM was (ms13): a SKIFF_TABLE switch, 0 on the unit (felucca.c), the engine number 15 kept (numbers
stay put, eng_ok false), its 28 factory sounds gone (164 -> 136).
- A project or user sound on TABLE loads as ANALOG (its first preset's values, as proj_nodrum does DRUM to DRUM-X),
  the track's locks and automation on engine values dropped; favorites (favorites.c's TABLE slot) and the engine
  lists (EDIT, the web editor, README's count: 15 -> 14 engines) follow.
- ui_graph.c's TABLE pages (table_tone_page) and the wavetable graph under the switch.
- The room: the ANALOG patch (21, ~2 KB), song mode (3 - 4 KB), microtonal tunings (19) and a METER (20) all fit.
