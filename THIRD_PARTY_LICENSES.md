# Third-party notices

Feverdream's own code is under the Mozilla Public License 2.0 (`LICENSE`). Its sounds and presets are content,
under `CONTENT-LICENSE.md`. This file names every part that is not Feverdream's own, or that came from another
project, with its licence and where it is used. It is packed in every build, beside `LICENSE` and
`CONTENT-LICENSE.md`.

## Code from outside, kept under its own licence

- **FM-1 SID** (https://github.com/joakimeriksson/fm1-sid, BSD-2-Clause, Copyright (c) 2026 Joakim Eriksson):
  EVIL GENIUS's chip, `core/third_party/sid/` (`sid.c`, `sid.h`, `sid_comb.h`), taken as EvilGenius for Move keeps
  it. Its licence is in `core/third_party/sid/LICENSE`, and those files alone are under it.
- **dr_flac** (https://github.com/mackron/dr_libs, David Reid, public domain or MIT No Attribution, at the
  user's choice): `core/third_party/dr_flac.h`, which MULTI uses to read FLAC files. Its licence statements are at
  the end of that file.
- **Silkscreen** (https://github.com/googlefonts/silkscreen, Copyright 2001 The Silkscreen Project Authors, SIL
  Open Font License 1.1, no reserved font name): the page's face for the words on a device. `web/js/silk.js` is
  its 8 px size read out as a table of dots, a Modified Version under that licence; the licence is in that file in
  full. `core/fm1_silk.h` is the same table for C (the FM-1 control surface's screen), made from it by
  `tools/fm1_silk.py` with the licence again in full. Those two files alone are under it.
- **Schwung** (https://github.com/charlesvestal/schwung, MIT, Copyright (c) Charles Vestal): the SPI page layout
  and the standalone launch contract used in `plat/move/plat_move.c` and `module/standalone`; and its contract with
  its speech program, restated in `plat/move/tts_shm.h` from its `src/host/tts_shm.h` and kept in
  `plat/move/voice.c` as its `src/host/tts_client.c` keeps it. Feverdream starts that program (`schwung-tts`,
  which Schwung installs and which links eSpeak NG, GPL-3.0-or-later) as a program of its own, and links none of
  it.
- **schwung-movy** (https://github.com/DimaDake/schwung-movy, MIT, Copyright (c) 2026 megadake): the shape of the
  host (one transfer a block, the screen a slice at a time, the real-time audio thread) and the root helper
  `plat/move/heal.c`, which is cut down from its `host/heal/heal.c` and keeps its MIT line.

The MIT licence, as those two projects give it:

> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
> documentation files (the "Software"), to deal in the Software without restriction, including without limitation
> the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and
> to permit persons to whom the Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or substantial portions
> of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
> THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
> CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
> IN THE SOFTWARE.

## From the author's other projects, under the MPL-2.0

These are by Feverdream's own author and come in under the same licence as the rest.

- **EvilGenius for Move** (https://github.com/Quixotic7/evilgeniusmove, MPL-2.0): `plat/move/` and `plat/sim/`.
- **EvilGenius** (https://github.com/Quixotic7/evilgenius, MPL-2.0): EVIL GENIUS's sounds (from its 0.1.2
  firmware's `quad_voice.c`, written out in `core/evil.c`), and the brain, the machine and the runner as its
  `core/ui/px_art.h`, `ui_idle.c` and `ui_room.c` draw them (`web/js/genius.js` and the device's pictures).
- **RemoteFM1 for Move** (https://github.com/Quixotic7/remoteFM14Move, MPL-2.0): `plat/move/voice.c`, from its
  `src/announce.c`.
- **FIZZ** (MPL-2.0, at commit 7647770): FM TONE's engine, `core/third_party/fmtone/` (each file with its licence
  line; `qd_config.h` is written for this build), and its sounds: FIZZ's seventeen factory sounds and its pack of
  93 (`core/tone_fizz.h`, made by `tools/fizzlib2c.py`).
- **Elasticat FM-1** (at commit 99c0207): ELASTICAT's engine, `core/third_party/elasticat/` (22 files of its
  `src/dsp`). Its repository carries GPL-3.0 lines; its author, who is Feverdream's author, gives these files to
  Feverdream under the MPL-2.0, and each says so in its first lines.
- **Ableton Move Designer** (https://github.com/Quixotic7/abletonmovedesigner): the screen's 5 x 7 typeface,
  `design/tools/fonts.json`, which `core/font5.h` and `web/js/font5.js` are made from. It comes from that project's
  `src/lib/font.ts`, written there for the author with Claude. Its glyphs are not original designs: they match,
  glyph for glyph, the classic 5 x 7 table that Adafruit's GFX library (https://github.com/adafruit/Adafruit-GFX-Library,
  BSD licence) carries as `glcdfont.c`, which is named here as a courtesy. Nothing is copied from that library's files.

## Not in any build

- **SAM** (the C64's speech): it has no licence that allows giving it on, so none of it is in the tree, and EVIL
  GENIUS's firmware sounds that are words are left out.
- **Anything read from a GPL work.** JUNE was built from a list of facts and numbers kept outside the
  repository; nothing of the work they describe is here.
- **The Move's own sounds.** On the Move, the sound browser reads Ableton's factory library where the Move keeps
  it (`/data/CoreLibrary`); none of it is copied into the build or the repository. The sounds in `tests/lib` are
  short plain tones made for the tests, under their own names.

GRIII: the maps are Feverdream's own, made by `tools/griii_maps.py` (its output is `core/griii_maps.h`).
