# Fever Dream

A standalone groovebox for Ableton Move: eight tracks of synths, samplers, kits, MIDI, effect buses and audio loops,
played the way Move is played. It runs in place of Move's own software.

**Status: beta 30**, released in December 2026 as a pre-release on GitHub. It plays on the Move and in a browser,
with its own instruments, effects, MIDI effects and sequencers, devices from outside, projects, presets and kits,
and an optional FM-1 as a second control surface. What each beta brought is in its tag (`git tag -n99 beta-30`)
and on the site's install page.

**It also runs in a browser**, as a workstation laid out like Ableton Live, on the same core: `make serve`, then
open http://localhost:7730/. That version is being designed first; see [docs/WEB.md](docs/WEB.md).

| Read | For |
|---|---|
| [docs/WEB.md](docs/WEB.md) | the browser version: running it, how it is built, what is there and what is not |
| [docs/DESIGN.md](docs/DESIGN.md) | how it is played: every control, the screen, the LEDs, each feature |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | how it is built: the original plan, and in its section 0 how the code differs from it |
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

## On the Move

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
opens the same menu. Projects are kept in `/data/UserData/feverdream/projects/<name>/project.json`, each saved
three seconds after any change. WAV files in `/data/UserData/feverdream/samples/` and in Move's own Samples folder can be loaded into
the sampler: enter it, turn the wheel left to its sample, press.

The Move also serves the page at `http://move.local:7730/`, which can then use the Move as its
engine.

| Layer | Files |
|---|---|
| Commands: every change to the project | `core/cmd.def`, `core/cmd.c` |
| Model, undo | `core/model.c` |
| Devices and their parameter tables | `core/devices.c`, `core/registry.c` |
| Sampler, kit, loops, track mixer; effects, returns, master | `core/dsp.c`, `core/fx.c` |
| Instruments | `core/synths.c`, `core/tone.c`, `core/june.c`, `core/quartet.c`, `core/waves.c`, `core/strum.c`, `core/evil.c`, `core/brackish.c`, `core/badrec.c`, `core/badrec_notes.c`, `core/badrec_kept.c`, `core/elasti.c`, `core/multi.c` |
| Clock, launcher, sequencers, MIDI effects | `core/seq.c`, `core/tumble.c`, `core/midifx.c` |
| Gestures, modes on the Move | `core/ctl.c` |
| Screen, lights, words | `core/ui.c`, `core/leds.c`, `core/say.c`; the FM-1's screens in `core/fm1.c` |
| Project files, sounds | `core/store.c`, `core/sounds.c` |
| Move host, desk simulator | `plat/move/`, `plat/sim/` |
| The server for pages, the FM-1 link | `plat/net/`, `plat/fm1/` |
| The page | `web/` ([docs/WEB.md](docs/WEB.md)); its program's source is the parts in `web/js/main/`, which `make web` joins into `web/js/main.js`: edit a part, never `main.js` |

The words for every view are spoken by Schwung's screen reader (`plat/move/voice.c`). Audio and control share one
lock for now, where `docs/ARCHITECTURE.md` asks for lock-free queues (its section 0).

## Licence

Feverdream's code is under the Mozilla Public License 2.0 ([LICENSE](LICENSE)). Its sounds and presets are content,
under [CONTENT-LICENSE.md](CONTENT-LICENSE.md): use them freely in music; do not give them on or sell them as a
pack. The parts that are not Feverdream's own, and their licences, are in
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

**Contributions from outside are not taken yet**: not until there is a contributor agreement. Reports of faults
are welcome: SAVE REPORT, in the page and on the Move, makes the one file to attach.
