#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The README's pictures from the firmware's own screen renders (tests/ui_render.c: build/ui_new/ppm), pixel for pixel
at twice their size: docs/img/<screen>.png, docs/img/themes.png (HOME in every THEME, 3 x 2), docs/img/fm6_themes.png (FM6's
OPERATOR in CRYPT, NEON and QUARK) and docs/skiff.png (the README's first picture: HOME, STEP, PERFORM, the MIXER, DELAY, SHIFT's map; 3 x 2 on the dark ground).

  tools/gen_readme_shots.py build/ui_new/ppm

((Coracle) the pictures show the unit as it is: render them from a ui_render built as the unit builds, with no SONG,
no DRUM engine and no user sample slots (DRUM-X the kit, LISTS without a SONG knob):
  cc -O1 -w -DSKIFF_SONG=0 -DSKIFF_DRUM=0 -DSKIFF_USMP=0 ... -o build/host/ui_render_unit tests/ui_render.c -lm)
gen_euclid and gen_grids are scripted on a DRUM track, so those two come from the default render (build/ui_new/ppm).
"""
import sys
from pathlib import Path

from PIL import Image

SHOTS = ["step_tiles", "roll_chords", "drum", "auto_list", "layer_seq_tools",
         "song_playing", "pool", "layer_perform_scenes", "layer_glo_active",
         "env", "mod_grid", "dly", "reverb_spring", "global_swing", "voice_glide", "edit_analog", "edit_fm6",
         "dx_sound", "edit_sample", "edit_phys", "chord", "fx_duck", "menu",
         "fm_op_tone", "fm_op_env", "fm_op_keys", "fm_all_lfo",
         "presets_bass", "drive_fold", "env_2", "edit_wheel", "chorus_flanger", "six_fx", "perform_held",   # (phase 9)
         "insert_flanger", "lfo_2", "menu_midi", "learn_cc",   # (1.3)
         "notes_overlap", "song_chains", "song_rest_pick", "lane_mix", "six_mixer",   # (2.0's; LISTS, the MIXER)
         # ((Coracle 1.3) its own pages: ANALOG's four, WEST's, FILTER's two, the SEQ pages' rows, the generators, LFO
         # MODES, the matrix)
         "edit3_analog", "edit4_analog", "edit3_west", "filter", "filter_2", "ratchet",
         "gen_euclid", "gen_grids", "gen_marbles", "lanes_kria", "lanes_transp", "lfox_modes"]
THEMES = ["SKIFF", "HI-CON", "PAPER", "CRYPT", "NEON", "QUARK"]
HERO = ["home", "step_tiles", "layer_perform", "six_mixer", "dly", "shift_env"]   # docs/skiff.png, as 1.0's


def main(ppm):
    ppm, out = Path(ppm), Path(__file__).resolve().parents[1] / "docs" / "img"
    out.mkdir(parents=True, exist_ok=True)
    big = lambda name: Image.open(ppm / f"{name}.ppm").convert("RGB").resize((480, 480), Image.NEAREST)
    for s in SHOTS:
        big(f"SKIFF_{s}").save(out / f"{s}.png", optimize=True)
    gap, sheet = 24, Image.new("RGBA", (3 * 480 + 2 * 24, 2 * 480 + 24), (0, 0, 0, 0))
    for i, t in enumerate(THEMES):                   # (a transparent gap: the README's page shows through)
        sheet.paste(big(f"{t}_six_home"), ((i % 3) * (480 + gap), (i // 3) * (480 + gap)))
    sheet.save(out / "themes.png", optimize=True)
    fm6 = Image.new("RGBA", (3 * 480 + 2 * 24, 480), (0, 0, 0, 0))   # (1.1) OPERATOR in the three themes of their own
    for i, t in enumerate(["CRYPT", "NEON", "QUARK"]):
        fm6.paste(big(f"{t}_fm_op_tone"), (i * (480 + gap), 0))
    fm6.save(out / "fm6_themes.png", optimize=True)
    hero = Image.new("RGB", (3 * 480 + 4 * 16, 2 * 480 + 3 * 16), (20, 20, 20))   # (16 px margins and gaps)
    for i, s in enumerate(HERO):
        hero.paste(big(f"SKIFF_{s}"), (16 + (i % 3) * 496, 16 + (i // 3) * 496))
    hero.save(out.parent / "skiff.png", optimize=True)
    print(f"wrote {len(SHOTS)} screens, themes.png and ../skiff.png to {out}")


if __name__ == "__main__":
    main(sys.argv[1])
