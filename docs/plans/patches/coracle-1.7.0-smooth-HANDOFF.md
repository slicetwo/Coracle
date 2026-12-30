# Coracle: clicks, pops and speed

One commit on top of your 1.7.0 sequencer (the `coracle-sequencer` package). Every sound changes very slightly.

## Apply

- `git am coracle-1.7.0-smooth.patch` on 1.7.0 (`git apply --3way` if it has moved on).
- Build with `FELUCCA_SLICE=0 ./build.sh`, as the GitHub workflow does.
- **The version still says v1.7.0**, so the test build looks the same as the one you installed. Set the number yourself.
- Saved projects are not affected.

## Clicks and pops fixed

| What | Cause | Fix |
|---|---|---|
| A new note could start with a pop; TABLE could crash | A voice kept the filter state of whatever used it last, even another engine | `voice_start` clears it unless the voice is still sounding |
| Changing engine, preset, filter, DIST or insert type | The wave jumped from one value to another | `smooth.c`: the jump is measured and faded out; a new sound fades in over 3 blocks (2 ms) |
| Turning or automating LEVEL, PAN, SPREAD, or the chorus, delay and reverb sends | They moved in steps, once a block | They glide, about 6 ms |
| Changing BPM or delay time | The delay's read point jumped | Two read points, cross-faded |
| Reverse delay | Its length changed halfway through a pass | It changes at the start of a pass |
| Turning on COMB, CHORUS or FLANGER | The delay line started empty | It starts filled with the current sample |

Clicks found by the new test, before and after:

| | 1.7.0 | patched |
|---|---|---|
| Sweeping BPM | 24 | 0 |
| Changing to another sound | 5 | 0 |
| Sweeping every knob on six engines | 390 | 23 |

The 23 left are small. They are at hard switches: a filter MODE, a WAVE or a SOURCE.

## Faster

Instructions per sample, counted in the FM-1 build. **Not timed on a unit.**

| Loop | Before | After | How |
|---|---|---|---|
| Chorus | 97 | 52 | The moving read points are worked out once a block, with a straight line between |
| Master mix | 226, plus the loop calling it | 125 | One loop with its state in registers. Used when LOWCUT is off; same output, bit for bit |
| Sharing tracks between the cores | about 88 (estimate) | almost nothing | `mix_split` keeps its answer until a track's cost changes; same answer in 300,000 random cases |

The smoothing costs about 200 instructions per track per block (6 per sample) in return.

### What works on this chip

- `-Os` keeps loading and storing globals inside sample loops. Copying state to locals before the loop and back after it
  gave the biggest gains.
- Work out anything slow-moving (LFO positions, curves, gains) once a block and draw a line across it.
- Count instructions in the built file before keeping a change. A rewrite of the stereo delay the same way came out
  slower (339 to 364) and was dropped.
- The shared effects run all the time, so they matter most. Shares of the total on a PC, in Korakle: hall reverb 12 %,
  master 7 %, chorus 5 %, delay 4 %, before these changes.

### Not done, worth trying

- `mod_macros` scans every matrix slot every block, about 17 instructions per sample. It could scan only after a change.
- Building only the hot audio loops with `-O2`. The limit is space: about 2.2 KB is free.

## Checked

- 20 other host tests pass, including `audio`, `project`, `backup`, `perform`, `grid` and `kit`. `mod_test` failed in
  1.7.0 because it looked up a parameter by an old position; the test is corrected.
- One core and two cores give the same output in all 41 scenes.
- 60 random-input runs: 58 clean, no crashes. Seed 17 crashed 1.7.0 (TABLE, above).
- Seeds 20 and 42 fail in 1.7.0 too, and are **not fixed**: an insert type changed by a key or knob can leave a value
  outside the new type's range (FLANGER FDBK at 123 of 96, SYNC at -2).
- Image 579,340 bytes, 2,736 more than 1.7.0. RAM 88,896 of 94,208.
- **Not tried on a unit.**

To do on your side: make the 212 sound-regression renders again, since they will no longer match bit for bit.
`ui_test`, `ui_render` and its golden file were not run; nothing on screen changed.
