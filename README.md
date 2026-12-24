# Double Rainbow (Flipper Zero app)

IR tools built on deduplicated Flipper-IRDB codes.

## Universal LED Remote

A scrolling 3-column grid of 21 buttons: Power, On, Off, Bright+, Bright-,
White, Red, Green, Blue, Yellow, Orange, Pink, Purple, Cyan, Lt Green, Lt Blue,
Warm W, Cool W, Flash, Strobe, Fade. Pressing one sends every known code for
that function from every LED brand in IRDB (deduplicated, most common first),
like the stock universal TV remote. Back stops a send in progress.

Button names in IRDB are sorted into functions by the regexes in
`tools/build_universal.py` (`FUNCTIONS`); run it with `--show-unmatched 50` to
see which names are not covered yet.

### Sub-GHz codes

After a button's infrared codes, the app sends the Sub-GHz codes for the same
function, for lights with RF remotes (the LED blinks magenta for infrared, cyan
for Sub-GHz). They come from the `Sub-GHz/LED` folder of
[UberGuidoZ/Flipper](https://github.com/UberGuidoZ/Flipper) (GPL-3.0), about 20
products, at the commit recorded in `files/SUBGHZ_SOURCE.txt`:

```sh
cd tools && python3 build_subghz_universal.py --out-dir ../files/universal_led --list
```

(downloads the folder into `.cache/` on first run). 18 of the 21 buttons have
Sub-GHz codes; they add 1-5 s to a press.

Limits worth knowing:

- Unlike infrared, most RF remotes carry an ID of their own. A capture of
  someone else's remote only works on lights that accept any remote of that
  model, so expect far fewer hits than with infrared.
- Only fixed codes are packed (Princeton, Holtek HT12X, BinRAW and raw
  captures). Rolling-code protocols are refused, and brute-force sets are
  skipped.
- A code is skipped when its frequency is not allowed in the Flipper's region
  (315 MHz outside the Americas, for example). A Flipper whose region was never
  provisioned (`info device` shows `hardware.region.provisioned : --`) transmits
  nothing on Sub-GHz; connecting it to the Flipper mobile app or qFlipper sets
  the region. The log line `DoubleRainbow: <button>: ... Sub-GHz sent n/m`
  shows how many went out.

## Identify LED Lights

Finds which IRDB remote your lights use by elimination. Each question sends a
batch of codes covering about half of the remaining remotes, then asks "Did the
lights change?" (No / Resend / Yes; Back undoes the last answer). About 8
questions for 177 remotes. On/off and brightness codes are only used as a last
resort, because their effect can be invisible (e.g. "On" when already on).

The result screen offers Retry, Test (send the match's codes one by one) and
Save, which writes a standard `.ir` file to `/ext/infrared/` so it shows up in
Infrared > Saved Remotes. (FAT has no symlinks, so this is a real file rebuilt
from the shared code table; existing files are never overwritten.)

Data: `files/led_lighting.irrm`, a remote index whose buttons point at codes in
`led_lighting.irpk` instead of duplicating them.

## Sub-GHz Identify Lights

The same elimination for lights with RF remotes, using the same screens. It
tries the 26 remotes captured in the `Sub-GHz/LED` folder of UberGuidoZ/Flipper
(about 5 questions) and ends in one of two ways:

- **Found it!** with Retry, Test and Save. Save writes a folder of standard
  `.sub` files, one per button, to `/ext/subghz/<name>/`, where the stock app
  lists them under Sub-GHz > Saved. Existing folders are never written into.
- **No match**, when every question was answered No. Expect this often: most
  RF remotes carry an ID of their own, so a light usually answers only to its
  own remote, or to any remote of its model if it was built without pairing.

The codes are sent with the Flipper's internal antenna; no aiming is needed,
but stay within a few metres. Region limits apply as for the universal remote.

Data: `files/subghz_led.sgpk` (codes) and `files/subghz_led.irrm` (remotes, in
the infrared index format, ending with a button-less "No match" entry), built
by `tools/build_subghz_identify.py`. Left out: rolling codes, and two folders
that are tables of DIP-switch settings rather than remotes.

## LED Code Cycler controls

| Button      | Action                                   |
|-------------|------------------------------------------|
| Left/Right  | previous / next code, sent immediately (hold to repeat) |
| OK          | send current code again (stops auto mode) |
| Hold OK     | start / stop auto cycling                |
| Up/Down     | auto cycling faster / slower (0.25–5 s)  |
| Back        | back to menu                             |

The list is the 1129 infrared codes followed by the 232 Sub-GHz codes of the
Sub-GHz identify data (`files/subghz_led.sgpk`). Stepping wraps around, so
Left from the first code jumps to the Sub-GHz end. A Sub-GHz code shows its
button, the remote it was captured from, and its protocol and frequency; the
LED blinks cyan instead of magenta when it is sent. Raw captures take up to
0.7 s each, so auto cycling cannot go faster than that on those.

The header shows the position (`12/1361`). The second line shows the brand it
came from and how many other IRDB remotes share the code. Codes are ordered
most-shared first, so the common cheap-LED-strip codes come early.

## Build / run

The app builds from the code packs committed in `files/`; Flipper-IRDB is only
needed to regenerate them. It is a shallow git submodule pinned to the commit
the packs were built from (recorded in `files/IRDB_SOURCE.txt`):

```sh
git submodule update --init           # fetch Flipper-IRDB (~110 MB, 1 commit deep)
```

To move to a newer IRDB: `git -C Flipper-IRDB pull --depth 1`, regenerate the
packs, rebuild, and commit the new submodule pointer together with `files/`.

```sh
pip install ufbt pyserial pillow      # once (ideally in a virtualenv)

# from the repo root: regenerate code packs from IRDB (only when IRDB changes)
python3 tools/build_codepack.py --out files/led_lighting.irpk \
    --remotes-out files/led_lighting.irrm
python3 tools/build_universal.py --out-dir files/universal_led
python3 tools/make_icon.py            # only after editing the icon art

ufbt                                  # build -> dist/double_rainbow.fap
ufbt launch                           # build, upload and start on a USB-connected Flipper
```

The SDK must match the Flipper's firmware (`ufbt update --channel=release`, or
`--index-url` for a custom firmware's SDK).

## Tests and on-device tooling

```sh
gcc -std=c11 -Wall -Wextra -O2 -I core tests/test_identify.c core/identify.c \
    -o /tmp/test_identify
/tmp/test_identify files/led_lighting.irrm        # every remote, perfect answers
/tmp/test_identify files/led_lighting.irrm 132    # answers for one remote

python3 tools/flipper_keys.py down ok             # press Flipper buttons over USB
python3 tools/flipper_screenshot.py shot.png      # save a screenshot of the Flipper
```

`tests/` and `tools/` are excluded from the app build (`sources` in `application.fam`).

The generator drops corrupt raw recordings (a mark over 20 ms or more than 2 s
in total); the app also refuses to send raw signals over 2 s.

## Layout

```
application.fam          app manifest; files/ is shipped as app assets
double_rainbow.c / _i.h      app setup, shared state, view ids, custom events
core/codepack.[ch]       reader for .irpk code packs (random access by index)
core/ir_tx.[ch]          transmit an IrCode (parsed protocol or raw)
core/identify.[ch]       elimination engine (pure C, unit-tested on the PC)
core/remote_index.[ch]   reader for .irrm remote indexes
core/ir_file.[ch]        export a remote as a stock .ir file
views/cycler_view.[ch]   reusable "step through codes" screen (draw + input only)
views/remote_grid_view.[ch]  reusable button grid + "Sending..." progress overlay
views/identify_view.[ch] question screen (progress, No / Resend / Yes)
scenes/                  one file per screen; list in double_rainbow_scene_config.h
files/*.irpk, *.irrm     generated code packs / remote index (do not edit by hand)
files/IRDB_SOURCE.txt    IRDB commit the generated files came from
Flipper-IRDB/            git submodule (shallow): source data for files/
tools/build_codepack.py  IRDB -> .irpk code pack + .irrm remote index
tools/build_universal.py IRDB -> one .irpk per universal-remote function
tools/make_icon.py       writes double_rainbow_10px.png from ASCII art
tools/flipper_*.py       USB helpers: press buttons, take screenshots
tests/test_identify.c    PC unit test for the identify engine
double_rainbow_10px.png  menu icon (generated, see tools/make_icon.py)
```

## Extending

* **Another code category** (e.g. TV power): build a pack
  `python3 tools/build_codepack.py --source TVs --out files/tvs.irpk`
  and add one line to `double_rainbow_packs[]` in `scenes/double_rainbow_scene_start.c`.
* **Another universal button** (e.g. Yellow): add it to `FUNCTIONS` in
  `tools/build_universal.py`, rebuild, and add a row to `universal_buttons[]`
  in `scenes/double_rainbow_scene_universal.c` (the grid scrolls; up to 24).
* **A new feature/screen**: add `ADD_SCENE(double_rainbow, my_feature, MyFeature)` to
  `scenes/double_rainbow_scene_config.h`, create `scenes/double_rainbow_scene_my_feature.c`
  with `_on_enter/_on_event/_on_exit`, add a menu entry in the start scene, and
  register any new view in `double_rainbow.c`.

## License

Double Rainbow is free software: you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation, either version 3 of the License, or (at your option) any
later version (`GPL-3.0-or-later`). It is distributed in the hope that it will
be useful, but WITHOUT ANY WARRANTY; see [LICENSE](LICENSE) for details.

The IR code data in `files/` is generated from
[Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB), which is dedicated to
the public domain under CC0 1.0; the submodule keeps its own license.
