# Coracle

**A six-track groovebox firmware for the M-VAVE FM-1, built on [Skiff](https://github.com/illuminus5/skiff) and
[Felucca](https://github.com/hugelton/Felucca)**

[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)

![HOME, CARTESIUS' SEQUENCE and NOTES, BOXIES, DELAY and the MIXER](docs/skiff.png)

Coracle is a modified version of Skiff 2.7.2 by illuminus5, which is itself a fork of Felucca 1.1.5 by Hügelton
Instruments (Leo Kuroshita). It keeps Skiff's six tracks, engines, performance layer and sound, and reworks the
sequencer, the modulation and the effects. Coracle is not Skiff or Felucca: it is not made, endorsed or supported
by illuminus5 or by Hügelton Instruments, so please report Coracle's behaviour
[here](https://github.com/slicetwo/coracle/issues), not in their Issues.

What changed in each version: [docs/releases](docs/releases) (the latest: [1.8.0](docs/releases/v1.8.0.md)).

## What Coracle adds

- **Five ways to sequence a track** (SEQ › SEQUENCE, its MODE): **STEP** (the 64-step sequencer, piano roll and drum
  grid), **CART** (Cartesius: a 4 × 4 grid of notes walked by X and Y, each with its own length, fill, swing, ratchets
  and address, the address a modulation destination), **EUC** (Euclidean rings, a kit's), **GRILL** (drum patterns
  from Grids' maps, a kit's) and **BOXIES** (random melodies after Marbles: a rhythm lane of its own, a weighted note
  POOL, DEJA VU and locks). PRINT writes what a generator plays into steps.
- **The step sequencer, deeper:** chords of up to 4 notes, each note its own length; ratchets ×1–8 or FLAM, shaped
  (rhythm, velocity ramp, speed); per-step chance, conditions and NUDGE; Kria-style LANES (note, velocity, chance,
  ratchet, each its own length and divider); TRNSPS (transpose sequences, random or stepped).
- **Modulation:** LFO 1 and LFO 2–4 (Tides-like shapes, one-shots, random; free or synced, and (1.8) RATE bends a
  synced one's speed from half to double), ENV 2 and ENV 3 with CURVES, an 8-slot matrix with 99 destinations, and
  8 MACROs.
- **Sound:** a FILTER after any engine (seven types, per note or on the track); EDIT 3 and EDIT 4, more knobs on twelve
  engines; FM6 edited on the unit; new engines WEST, LOGIC and HARMONIC.
- **Effects:** the delay in six MODEs (MONO, STEREO, PING, TAPE, REVERSE, MULTI) with a filter, drift, ducking, sends
  into the reverb and chorus and (1.8) PAN and a stereo OFFSET; the reverb as ROOM, SPRING, HALL or PLATE; the FX
  values on the matrix; LEVEL, PAN, the sends and sound changes without clicks.
- **Song, meter and tuning (1.8):** the lists play as a song (SONG ON / ONCE, a sound per entry); a METER from 1/4 to
  15/8 for the click, count-in, launches and bars; one scale for the project, with tunings beyond equal temperament
  (JUST, PYTHAG, MEANTN, WERCK3, RAST, BAYATI, SLENDRO).
- **The screen:** every page has the engine and sound on its bottom line; pages with rows (SELECT steps the rows, the
  family button the pages); HOME held shows what every control does.

## At a glance

| | |
| --- | --- |
| **Tracks** | 6, each with its own engine, sound, sequence and mix; up to 16 voices a track (T5 and T6: 8), 16 shared on two cores |
| **Engines** | 14: ANALOG, FM6, PHASE, LOFI, SAMPLE, VOICE, TRIO, WHEEL, GRAIN, PHYS, DRUM-X, WEST, LOGIC, HARMONIC; 152 factory sounds, listed by type (BASS, LEAD, PAD, KEYS, PLUCK, DRUM, FX) |
| **Sequencer** | 64 steps a track, five MODEs (above); 1/1 to 1/32, triplets, 2 and 4 bars a step; swing, gate, ten play directions; a METER from 1/4 to 15/8 |
| **Recording** | live with overdub, count-in and click; step recording; TAKE keeps the last loop played; FREE TAKE finds the tempo of what you played stopped |
| **Automation** | knob moves and parameter locks, listed and edited on SEQ › AUTOMATION |
| **Patterns** | a pool of 64 patterns; each track a list of 16 entries, chained or launched from LISTS and PERFORM, or played as a song; 16 scenes |
| **Performance** | PERFORM's launches and staged mutes; throws; the FX layer (repeat, reverse, sweeps, tape stop, freeze, gate, dub echo ..) |
| **Memory** | 4 projects, 32 user sounds, the music back at power-on, 3 levels of undo |
| **MIDI and USB** | USB MIDI in and out, TRS MIDI in; the tracks' notes out on their channels, clock in and out, MIDI LEARN, Program Change; a USB audio input of the master |
| **Screen** | 240 × 240 colour, a graph on every page, 6 themes |

## A tour

<table>
<tr>
<td width="33%"><img src="docs/img/roll_chords.png" alt="SEQ › NOTES, the piano roll"><br><sub><b>NOTES</b>: the piano roll; the knobs move the selection, here a chord, as one</sub></td>
<td width="33%"><img src="docs/img/drum.png" alt="The drum grid"><br><sub><b>Drum grid</b>: a kit's lanes, accents bright, the white keys the steps</sub></td>
<td width="33%"><img src="docs/img/step_tiles.png" alt="SEQ › FEEL"><br><sub><b>FEEL</b>: each step's chance above, its ratchet below</sub></td>
</tr>
<tr>
<td><img src="docs/img/box_pool.png" alt="BOXIES › POOL"><br><sub><b>POOL</b>: BOXIES' notes, each with how often it comes</sub></td>
<td><img src="docs/img/lfox_modes.png" alt="LFO 3"><br><sub><b>LFO 2–4</b>: shape, slope and smoothing; one-shots, random, synced</sub></td>
<td><img src="docs/img/mod_grid.png" alt="MOD"><br><sub><b>MOD</b>: the LFO's and envelope's depths, and the matrix's routes</sub></td>
</tr>
<tr>
<td><img src="docs/img/edit_fm6.png" alt="FM6's algorithm"><br><sub><b>FM6</b>: six operators, 32 algorithms, every value on the unit</sub></td>
<td><img src="docs/img/presets_bass.png" alt="SAVE › PRESETS on BASS"><br><sub><b>PRESETS</b>: every engine's sounds of one type</sub></td>
<td><img src="docs/img/layer_perform.png" alt="PERFORM"><br><sub><b>PERFORM</b>: each track's entries launched, its mutes staged</sub></td>
</tr>
</table>

![HOME in the six themes: SKIFF, HI-CON, PAPER, CRYPT, NEON, QUARK](docs/img/themes.png)

## Controls

![FM-1 controls](docs/controls.jpg)

The black keys' legends are M-VAVE's: [docs/keystrip.pdf](docs/keystrip.pdf) is a strip to print (at 100 %) and lay
by the keys.

- **Page buttons** (FX, ENV, LFO, EDIT, GLO, ARP, SEQ, SCL ..): a tap opens the family, another tap its next page.
  **SELECT** steps a page's rows. Every family reopens the page you left.
- **HOME** goes home; **held** it is SHIFT, and shows what every control does on the page. Let go alone, it opens
  the MENU.
- **Hold** FX, GLO, SEL, EDIT, ARP, SCL or SEQ for its layer; SHIFT + the button keeps it open.
- **SAVE** tapped: PRESETS, USER, PATTERNS, PROJECT; **held**: undo. **SHIFT + SAVE**: TAKE (or FREE TAKE).
- **REC** arms the selected track; **SHIFT + REC**: click, count-in, FEEL.
- **PRESETS** changes the sound (on NOTES and FEEL it moves the step cursor, on DELAY it turns the MODE).
- **OCT+** does an action, **OCT−** goes back.
- **Parameter locks:** hold a step and turn a knob.
- **Save a sound:** stop, tap SAVE (USER), pick a slot with KNOB 1, OCT+, name it with the keys, OCT+.

## FM-1 Live

[FM-1 Live](https://github.com/PolarPatch/fm1-live-firmware-guide) (iPhone, iPad, Mac, Android) and the other FM-1
viewer apps work with Coracle over USB. Each part is silent until an app asks, so a DAW on the same port sees nothing:

- **Screen:** the FM-1's own screen, big ([Big Screen](https://github.com/pfkellogg/fm1_open/blob/screen-out/BIG_SCREEN.md)
  by Patrick F. Kellogg; also [FM-1 Mirror](https://github.com/pfkellogg/fm1-mirror) on a computer), with the sound
  playing as its title.
- **Key Lights and the remote panel:** the keys and buttons lit as on the FM-1; the app can turn the knobs and press
  the buttons and keys. What it holds is let go when it stops. MASTER stays on the real knob.
- **PANEL OUT** (PolarPatch): the buttons and keys held, the octave and the knobs as you play, for apps that draw the
  panel.
- **Screen reader** ([fm1-reader](https://charlesvestal.github.io/fm1-reader/) by Charles Vestal, and FM-1 Live's Play
  room): each page with its four values, a knob's name and value as it turns, the MENU's row and its place, PLAY and
  STOP, and every message. The words it uses are published with this site (`firmware/words.tsv`).

## Install

Custom firmware, at your own risk; the way back to the official firmware is below.

**In the browser:** [slicetwo.github.io/Coracle](https://slicetwo.github.io/Coracle/), in Chrome or Edge on a
computer, with the FM-1 on USB. Connect, then **Install**. The same page **backs up** your user presets, projects,
pattern pool and settings to a file and **restores** them (Coracle 1.0.3 on).

**The page doesn't find the FM-1?** Computers and tablets sometimes list it under another name (one they saw it under
before, from another firmware). After **Connect** finds nothing, the page lists the MIDI ports it sees: pick the
FM-1's in and out and press **Try these ports**. The browser remembers them; the page only ever tries ports named like
an FM-1 and the ones you picked.

**Updates keep what you saved** when they go through the firmware's own updater: the page above, or the Python
installer below. M-Flasher and other tools that write the whole flash erase it (user presets, projects, patterns):
back up on the page first, and restore after.

**With Python 3:** download `coracle-X.Y.fwsc` from the [latest release](https://github.com/slicetwo/coracle/releases/latest)
(or `coracle-dev-X.Y.Z.fwsc` from a build's artifact on the [Actions](https://github.com/slicetwo/coracle/actions) page) and,
with this repository's `tools/` folder,

```
pip install mido python-rtmidi
python tools/fm1_install.py coracle-X.Y.fwsc
```

It takes about two minutes and the FM-1 restarts on Coracle. Web installers for FM-1 firmware that take a `.fwsc`
file install it the same way.

Coracle doesn't use the FM-1's Bluetooth, so there is nothing to pair; holding HOME (the official firmware's Bluetooth
switch) opens the MENU when you let it go.

### Back to the official firmware

`python tools/fm1_install.py FM-1.fwsc` with M-VAVE's file, or M-VAVE's own updater. An FM-1 that ran V16 before goes
back to V16, one that only ever ran V15 to V15: its start-up part decides, and the installer says which one it needs.
V15 is in M-VAVE's [fm1_open repository](https://github.com/m-vave/fm1_open) as `sdk/firmware/FM-1_015.fwsc`. The
official firmware writes its Bluetooth settings anew on its first start, so pair Bluetooth devices again if they don't
connect. If M-Flasher put its m-bootloader on the FM-1, the start-up part is neither V15's nor V16's, so every
official file stops with FAILED -5 on the FM-1's screen, M-VAVE's updater too (nothing is written): put the stock
bootloader back with M-Flasher first.

## Build from source

[BUILDING.md](BUILDING.md): the toolchain, the JieLi AC79 SDK files the package needs, `./build.sh` (writes
`build/felucca.fwsc`) and `tests/run_tests.sh`, the host tests every change keeps passing. How every screen and
control behaves: [DESIGN.md](DESIGN.md). The USB protocol the backups use: [web/EDITOR_PROTOCOL.md](web/EDITOR_PROTOCOL.md).
Contributions: [CONTRIBUTING.md](CONTRIBUTING.md). The M-VAVE SMK-37: [SMK37.md](SMK37.md).

## If the FM-1 does not start

On the SMK-37: [SMK37.md](SMK37.md#if-it-does-not-start).

**The screen says UPDATE MODE, or stays black while a computer sees a USB MIDI device named "Felucca
Update":** an install was cut off, and the FM-1 waits in Skiff's update loader at every power-on. Nothing is
lost. Connect it by USB and run the [Skiff installer](https://illuminus5.github.io/skiff/webapp/installer/) again
(or `python tools/fm1_install.py skiff-2.7.2.fwsc`): it finishes the install. If the installer can't find it, plug
the FM-1 straight into the computer: a USB hub or USB-sharing software can lose it when it switches to update mode.
M-VAVE's own updater does not see the FM-1 in this state. (Since 1.3.2 the loader says UPDATE MODE on the screen;
one an older Skiff left there keeps it black.)

**A computer sees a USB disk named WL82 UBOOT1.00** (or WL80UBOOT, a USB mass-storage device with ID 4C4A:8057):
that is the chip's built-in boot mode, and the FM-1 can be brought back:

- First try another USB data cable, and close every other app that uses MIDI, then run `tools/fm1_install.py`
  again: it finishes an interrupted update.
- If it stays in boot mode, [FM-1 Transporter](https://github.com/kurogedelic/FM-1-transporter) reads and
  writes the FM-1's flash from a Mac through a Seeed XIAO RP2040 (three wires to the FM-1's USB lines). Back up
  the flash first, then write the official firmware (M-VAVE's FM-1.fwsc). On Windows and Linux,
  [jl-uboot-tool](https://github.com/kagaimiq/jl-uboot-tool) reads and writes it over the same USB cable, as
  [SMK37.md](SMK37.md#back-up-first) describes for the keyboard (the FM-1's flash is 1 MiB too).

**A computer sees nothing at all:** try another USB cable (a charge-only cable has no data lines) and another
port, with the FM-1 charged, then restart the computer: Windows can leave a USB port dead after a device in boot
mode goes away. FM-1 Transporter (above) reaches the chip's boot mode by itself.

## Support

Skiff stands on Felucca. If it is useful to you, support Felucca's author:
[sponsoring on GitHub](https://github.com/sponsors/hugelton) or a donation on
[itch.io](https://hugelton.itch.io/felucca).

## Credits

- **[Skiff](https://github.com/illuminus5/skiff)** by **illuminus5**: the firmware Coracle is built on (2.7.2), with
  everything credited below.
- **Ideas, no code:** Mutable Instruments' Marbles (BOXIES), Tides (LFO 2 to 4) and Plaits (TABLE's antialiasing, TABLE since retired) by
  Emilie Gillet; monome's Kria (the lanes); the Buchla 259 and 292 and Make Noise's DPO and Optomix (WEST). The GRILL
  generator uses Grids' drum maps (Emilie Gillet, GPL-3.0-or-later).
- **[Felucca](https://github.com/hugelton/Felucca)** by **[Hügelton Instruments](https://hugelton.com)** (Leo
  Kuroshita, [@kurogedelic](https://github.com/kurogedelic)): the firmware Skiff is built on, and in 1.3 the features of its
  1.2 to 1.6.1 (LFO 2, the INSERT, MIDI LEARN and the channels, SPREAD, ENV SYNC, the MOD additions, EUCLID, and more); the PHASE engine's waveforms (a C port of the oscillator of
  [CrispyZebra](https://github.com/hugelton/CrispyZebra), GPL-3.0); the DRUM voices and kits; the Hügelton Sample
  Pack (the drum samples, GPL-3.0-only, not CC0); the [Fukiai](https://github.com/hugelton/Fukiai) icon
  font ([MIT](LICENSES/MIT-Fukiai.txt))
- Fonts: [Barlow Condensed](https://github.com/jpt/barlow) by The Barlow Project Authors (the screen),
  [SIL OFL 1.1](LICENSES/OFL-BarlowCondensed.txt); [Inter Tight](https://github.com/rsms/inter-tight) by The Inter Project Authors (the control card), [SIL OFL 1.1](LICENSES/OFL-InterTight.txt);
  the browser emulator's labels: [DotGothic16](https://github.com/fontworks-fonts/DotGothic16) by The DotGothic16 Project Authors, [SIL OFL 1.1](LICENSES/OFL-DotGothic16.txt)
- Samples: the SAMPLE engine's PIANO recorded by slicetwo; FLUTE from [Versilian Studios](https://versilian-studios.com/) [VSCO-2 Community Edition](https://github.com/sgossner/VSCO-2-CE), CC0 1.0 ([attribution](assets/samples-cc0/ATTRIBUTION.txt))
- SLICE's BREAK and FUNK: made with [YuE2](https://github.com/multimodal-art-projection/YuE) by Multimodal Art Projection ([how](assets/breaks/ATTRIBUTION.txt))
- VOICE engine: after [klattsch](https://github.com/tgies/klattsch) by Tony Gies (MIT); formant data from Klatt (1980) and Hillenbrand et al. (1995)
- PHYS engine: models ported from [DaisySP](https://github.com/electro-smith/DaisySP) by Electrosmith and Emilie Gillet ([MIT](LICENSES/MIT-DaisySP.txt)) and from Emilie Gillet's [eurorack](https://github.com/pichenettes/eurorack) code ([MIT](LICENSES/MIT-Rings.txt))
- FM6 engine: msfa from [Dexed](https://github.com/asb2m10/dexed) by Google Inc. and Pascal Gauthier ([Apache-2.0](LICENSES/Apache-2.0-msfa.txt))
- DRUM-X engine: from [JIANT FM](https://github.com/juanjiant-bit/JIANT) by [juanjiant-bit](https://github.com/juanjiant-bit) (GPL-3.0-only), after the idea of Sonic Charge's Microtonic
- Browser emulator: after [X0X](https://github.com/charlesvestal/fm1-x0x) by [charlesvestal](https://github.com/charlesvestal) (GPL-3.0), a Felucca fork whose browser build showed the way
- Second core: as [Felucca](https://github.com/hugelton/Felucca) 1.6.1 has it, its start code from [X0X](https://github.com/charlesvestal/fm1-x0x),
  after [Melodee](https://github.com/keremimo/melodee) by [keremimo](https://github.com/keremimo) and with
  [Jangada](https://github.com/zednaked/jangada)'s measurements and hardening by [zednaked](https://github.com/zednaked) (all GPL-3.0);
  its host tests by gospodindilly-ops
- 320 MHz (MENU › SYSTEM › CPU CLOCK): the switch from [fm1-clk320-probe](https://github.com/curist/fm1-clk320-probe)
  by [curist](https://github.com/curist) ([MIT](LICENSES/MIT-fm1-clk320.txt)), after the JieLi AC79 SDK's clock code (Apache-2.0)
- The SMK-37 build: the board layer of [genkigenki](https://github.com/genkigenki)'s SMK-37 port of
  [Felucca](https://github.com/genkigenki/Felucca) (GPL-3.0-only: the input, screen, pad LED, flash map, update and
  installer parts), and the SMK-37 hardware notes of their [fm1-to-smk37](https://github.com/genkigenki/fm1-to-smk37) kit
- Package format and boot files: [JieLi AC79 SDK](https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK) ([Apache-2.0](LICENSES/Apache-2.0.txt); three of its files are in every package, none in this tree)
- Contributions to Felucca: [keremimo](https://github.com/keremimo) (white-key scales, #2), [ChanceTheMaker](https://github.com/ChanceTheMaker)
  (TRS MIDI, bend, sustain and clock, palettes, favourites, editor display settings: #8, #10, #11, #12),
  [andreahaku](https://github.com/andreahaku) (sample recording and trim, #29; SLICE manual slices and tests, #27, #22),
  [spinkham](https://github.com/spinkham) (the boot fix for 0.9 projects, #111),
  [zednaked](https://github.com/zednaked) (ratchets, #100),
  [jasonpersinger](https://github.com/jasonpersinger) (the ROOM reverb click fix, #121),
  [renebohne](https://github.com/renebohne) (MIDI Program Change, #179)

## Licence

Free software: [GPL-3.0-only](LICENSE), the Hügelton Sample Pack included. Coracle is a modified version of Skiff,
changed from December 2026 (its changes marked (mutable-seq), msN or (Coracle) in the sources), and Skiff a modified
version of Felucca (its changes marked (Skiff)). The bundled fonts and the ported DSP keep their own
licences ([LICENSES/](LICENSES/)); details in [LICENSING.md](LICENSING.md).

M-VAVE, FM-1 and SMK-37 are trademarks of their respective owners. Coracle, Skiff and Felucca are not affiliated with
or endorsed by them. Coracle is not made or endorsed by illuminus5 or by Hügelton Instruments, and Skiff is not made or
endorsed by Hügelton Instruments. Mutable Instruments is a registered trademark; Coracle is not affiliated with it.

Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments (Felucca)<br>
Copyright (C) 2026 illuminus5 (Skiff)<br>
Copyright (C) 2026 slicetwo (Coracle's changes and additions)
