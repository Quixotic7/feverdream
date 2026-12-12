# Fever Dream

A standalone groovebox for Ableton Move: eight tracks of synths, samplers, kits, MIDI, effect buses and audio loops,
played the way Move is played. It runs in place of Move's own software.

**Status: phase 1 runs.** The frame of the instrument is built and plays; its two sound devices, a basic
subtractive synth and a basic sampler and kit, are **temporary**. See [Phase 1](#phase-1) for what is in and what
is not.

**It also runs in a browser**, as a workstation laid out like Ableton Live, on the same core: `make serve`, then
open http://localhost:7730/. That version is being designed first; see [docs/WEB.md](docs/WEB.md).

| Read | For |
|---|---|
| [docs/WEB.md](docs/WEB.md) | the browser version: running it, how it is built, what is there and what is not |
| [docs/DESIGN.md](docs/DESIGN.md) | how it is played: every control, the screen, the LEDs, each feature |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | how it is built, and in what order |
| `design/feverdream.movedesign.json` | the same design as layouts; open it in [Ableton Move Designer](https://quixotic7.github.io/abletonmovedesigner/) (Import) |

| [The site](https://quixotic7.github.io/feverdream/) (`site/`) | what Fever Dream is, how to download and install the newest beta, every beta in short, and the manual with every device |
| The design site (`design/site/`) | the design as an interactive site: the Move state by state, a playable device belt, screens, grammar, sequencing, architecture, decisions. Served from this folder; no longer published |

![Screens](docs/img/sheet.png)

The site's data is built from the same sources as the board. After changing the documents or the mock-ups:

```bash
python3 design/tools/site.py
```

Then serve `design/site/` with any static server, for example `python3 -m http.server --directory design/site`.

**The site** (`site/`) is plain files with no build step: `python3 -m http.server --directory site`. A push to
`main` that changes `site/` publishes it to GitHub Pages, and so does a finished release. What it says about the
devices and the betas is written from the product:

```bash
make web && node tools/site_data.mjs    # site/data: every device with its help (web/js/help.js), and the betas from the tags
python3 -I tools/site_fonts.py          # site/fonts: the page's two pixel faces as fonts (needs fontTools)
```

Run the first again when a device or its help changes. A device's picture is `site/img/dev/<kind>-<name>.png`,
taken from the running page a dot a pixel (`fdSelfTest.shots()` posts each device's to a local receiver); a device
without one is shown by its words alone. The betas are also read from the tags as the site is
published, and from GitHub as the install page opens, so a new beta shows without a commit.

The screen pictures and the board are generated:

```bash
python3 design/tools/mock.py
```

This needs Python 3 with Pillow. The board is written by hand in that script for now, so edits made to it in the
Designer are overwritten the next time the script runs.

## Phase 1

```bash
make test                    # the simulator on this machine: every script in tests/, screens into build/shots
make package                 # the Move binaries, in Docker, as dist/feverdream-module.tar.gz
scripts/deploy.sh            # copy to ableton@move.local; then start it from Schwung's Tools menu
scripts/deploy.sh --test     # .. or start it with the test hook on, SILENT (--test 5: at 5% of the output)
scripts/unit.sh run tests/smoke.txt     # play a simulator script on the unit; its real screens into build/unit
```

A beta is released by its tag: `git tag -a beta-N -m "what is new"`, then `git push origin beta-N`. GitHub builds the
module from that commit and puts `feverdream-module.tar.gz` on the Releases page as a pre-release
(`.github/workflows/release.yml`).

While it runs, Move's own software is stopped. **Shift + Step 2, then Exit to Move** leaves; the power button
opens the same menu. The project is kept in `/data/UserData/feverdream/project.json` and saved three seconds after
any change. WAV files in `/data/UserData/feverdream/samples/` and in Move's own Samples folder can be loaded into
the sampler: enter it, turn the wheel left to its sample, press.

Built: eight tracks in two banks, the chain with its belt, device pages and touch views, the step sequencer with
held-step editing, locks, the TRIG page, conditions and step functions, Loop Mode with speeds and feel, Session
Mode with clips and scenes, mute and solo, copy and delete, undo, the words for every view, and a project that
saves itself.

| Layer | Files |
|---|---|
| Model, undo | `core/model.c` |
| Devices and their parameter tables | `core/devices.c` |
| Temporary synth, sampler, mixer | `core/dsp.c` |
| Clock, launcher, step sequencer | `core/seq.c` |
| Gestures, modes, actions | `core/ctl.c` |
| Screen, lights, words | `core/ui.c`, `core/leds.c`, `core/say.c` |
| Project file | `core/store.c` |
| Move host, desk simulator | `plat/move/`, `plat/sim/` |

Not in phase 1, and dark on the unit until they are: Projects (one project for now), Workflow Settings, Groove,
Full Velocity, Repeat / Arp, Tools, Capture, Sampling, macros and the map row, MIDI effects and audio effects,
sends and the master chain, the Chords, Progression and Perform layouts, views, the browser beyond samples, the
web interface. The voice is written and tested as words but not yet wired to Schwung's screen reader on the unit:
its lines go to the host's log. Audio and control share one lock for now, where `docs/ARCHITECTURE.md` asks for
lock-free queues.

## Licence

Feverdream's code is under the Mozilla Public License 2.0 ([LICENSE](LICENSE)). Its sounds and presets are content,
under [CONTENT-LICENSE.md](CONTENT-LICENSE.md): use them freely in music; do not give them on or sell them as a
pack. The parts that are not Feverdream's own, and their licences, are in
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

**Contributions from outside are not taken yet**: not until there is a contributor agreement. Reports of faults
are welcome: SAVE REPORT, in the page and on the Move, makes the one file to attach.
