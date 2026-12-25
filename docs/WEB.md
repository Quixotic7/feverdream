# Fever Dream in the browser

The browser version is the product being designed first: a workstation in a page, laid out like Ableton Live, built
on the same core as the Move build. The Move integration follows it. This note says what the page is, how it is
built and what it does not do yet. How the Move is played is in [DESIGN.md](DESIGN.md).

## Running it

```bash
make serve          # build web/fd.wasm, then serve the page at http://localhost:7730/
make serve-lan      # the same, and to the local network over HTTPS on port 7731
make web-test       # the engine tested through the calls the page makes; no browser, no sound
make golden         # the engine's sound against the recording in tests/golden (docs/M0-AUDIT.md 11)
make golden-wav     # the same three scenes as WAV files in build/golden, to listen to
make bench          # how long each block of sound takes to make on this machine
make cmd-test       # the command layer: replay, nothing hidden, refusals
make move-check     # the engine on the Move, over the network, once scripts/deploy.sh --test 0 has started it there
make seq-test       # the sequencers and their host: swaps, lanes for ten minutes, the event cap, silence, TUMBLE, the step tools
make clock-fuzz     # random launches, stops, loops and recording: every note struck once, where it belongs
make value-test     # what moves a value under a sounding note (lanes, the hand, pressure, modulators, macros), against its knob turned
make audio-test     # audio tracks and the pulse gate: speed, beats, seams, drift from the clock
make dev-test       # devices with state of their own: moved, doubled, taken out, memory from another thread
make sounds-test    # a project's sounds: pointed at, stored, missing, found, cleaned, exported
make bench-devices  # what one of each kind of device costs, scaled to about the Move's speed
make host           # a headless engine on this machine behind a socket; the page at http://localhost:7740/ controls it
make host-test      # that socket, checked with the page's own client code
make check          # every check above, one after another
```

`make web` needs `emcc` (Emscripten) on the path. The page itself has no dependencies and no build step but one:
its program, `web/js/main.js`, is made from its parts.

**Edit a part in `web/js/main/`, never `web/js/main.js`.** The parts (`01-drawing.js`, `02-devices.js`, ...) are
`main.js` cut along its section banners, each beginning with the project's three-line notice, as every source file
does, then its banner. `make web` (and so `make serve`) joins them in name order into `main.js`, taking exactly that
notice off every part but the first and adding or taking out nothing else, and `main.js` stays the one file the page
loads and the one the Move gets. Each part is valid JavaScript on its own: cut only between top-level statements.
`node web/build.mjs --main` joins them alone, without the engine's build, for the quick round of editing a part and
reloading. Commit the joined `main.js` with the part: GitHub's release build fails if `make web` changes a file. A
console error names a line of the joined file; `node tools/mainline.mjs N` names the part and its line.

**A variable is changed by the part that declares it.** The parts are one program, so any of them could change any
variable; that is how a fault in one part comes from another. `make part-check` (`web/partcheck.mjs`, in `make check`)
fails when a part changes another's variable in more places than `web/partcheck-baseline.json` allows: write a function in
the variable's own part, named for what is asked, and call it. Reading is free. It also finds a name nothing declares, and
a later part's constant used while the page loads. `node web/partcheck.mjs --map` lists every shared variable, its home,
who changes it and who reads it.

Address options: `?vol=0` starts silent; `?fresh` starts from the demo and keeps nothing in the browser.

### The page's self-tests

`?fresh&vol=0&selftest` gives the page `window.fdSelfTest`: one check a function, each answering an object with `ok`
(`strips()` answers `pass`) and `restored`, whether it put back the project and the page as it found them. A page
without `?fresh` refuses to run them. The ordered run is the 52 from `edit304` to `x1`, then `tab510`, `keys511`, `loop514`, `loop512`, `zoom513`, `loop523`, `items524`, `move525`, `strips526`, `back527`, `lanes528`, `rec529`, `pen530`, `loop541`, `menu542`, `zoom556`, `pan557`, `colour558`, `colour559`, `tall560`, `sound561`, `sess564`, `drop565`, `top567`, `audio574`, `render579`, `many587`, `four588`, `rows592`, `record593`, `other600`, `shut605`, `audio604`, `file606`, `safe607`, `names608`, `keys608`, `lost617`, `zip634`, `fault635`, `pinch700`, `home701`, `edge714`, `stop715`, `lists730`, `render732`, `time733`, `paste734`, `new740`, `bend741`, `rec742`, `whole743`, `brack757`, `big758` and `names762`, in the order they are
written in `web/js/main/09-selftest.js`, then `strips()`, then `phone792`, `sound789`, `bend797`, `fingers790`, `midiLet`, `verb780`, `phone799`, `rad808`,
`rad808kept`, `rad808hands`, `shape809` and `names813` (the order of `stKeepNames` there); a change lands when two
such runs, one after the other on one freshly loaded page, both pass, 120 of 120, every `restored.ok` true.

Run them where timers are not slowed. A hidden or background browser tab (the Claude app's browser pane when it is
not on screen, a tab behind another) has its timers clamped to one second after a few minutes; every check that
waits on the engine then fails for no fault of its own. Headless Chrome with background throttling off, at
1600 by 1000, driven over its DevTools protocol (Node 22 or later has the WebSocket it needs):

1. `PORT=7790 node web/server.mjs` (after `make web`; never while `make check` runs, which needs port 7741).
2. Start Chrome with the page's address on its command line (a `Page.navigate` to it was seen to stall):
   `"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless=new --user-data-dir=<an empty folder>
   --remote-debugging-port=9333 --disable-background-timer-throttling --disable-renderer-backgrounding
   --disable-backgrounding-occluded-windows --autoplay-policy=no-user-gesture-required --window-size=1600,1000
   --no-first-run "http://127.0.0.1:7790/?fresh&vol=0&selftest"`.
3. Take the page's `webSocketDebuggerUrl` from `http://127.0.0.1:9333/json/list`; send
   `Emulation.setDeviceMetricsOverride` `{ width: 1600, height: 1000, deviceScaleFactor: 1, mobile: false }`.
4. Click the boot screen as a person does, with `Input.dispatchMouseEvent` `mousePressed` then `mouseReleased` at
   (800, 500): the sound starts only on a real click. Once: a second click there presses a track's SOLO, and what
   records the mix (`record593`, `rad808`, `rad808kept`) then hears nothing. Wait until `fdSelfTest.peek().model` is there, then 2 s.
5. With `Runtime.evaluate`, run the 120 one after the other, `await fdSelfTest[name]()`, keeping each answer in a
   page variable, and read the answers back as they come; then run them all again on the same page.

A run of the 120 takes about 13 minutes.

## How it is built

| Part | File | What it does |
|---|---|---|
| The engine | `web/fd.wasm`, from `core/*.c` and `plat/web/web.c` | The model, the sound and the sequencer. It imports nothing, so it runs inside the audio thread. |
| The page's devices | `web/js/devices.js` | From the catalog and the page's own copy of the project: a device's name, its values in words, what a lock points at. A device the page has no picture for gets a plain panel of knobs. |
| A kit pad's routing | `core/dsp.c` (`d_pad_out`), the PAD ROUTING panel | Each pad of a kit chooses where it enters the track's effects, a choke group, and sends of its own. The track's effects are shared, never copied. |
| Routes and returns | `core/dsp.c` (`order_make`), `core/model.c` (`m_route_why`), the ROUTES tab | A track's sound goes to the master or into another track; its notes can play another track's instrument too. Two returns, A and B, each hold the delay, the reverb or the chorus. |
| Audio tracks | `core/dsp.c` (LOOP: `lp_render`, `d_loop_drive`), `core/seq.c` (`Q_AUDIO`) | A track whose clips are sound. LOOP plays the launched clip's stretch in time with the clock: REPITCH, SLICE, FREE or WARP. The host tells it where the clock is; it keeps none of its own. |
| Devices from outside | `core/device.h`, `core/load.c`, `web/js/extdev.js`, `devices/` | An effect or an instrument Feverdream was not built with: one C file against `device.h`. On the Move and the desk host it is a library loaded when the engine starts; in the page's own engine it is a WebAssembly module loaded beside the engine, which calls it through four calls the page supplies. It describes itself, and a project calls it by its uid. The page draws it a plain panel. `devices/README.md` is for authors. |
| Synths as devices | `core/device.h`, `core/dsp.c` (SUB), `core/synths.c` (FM, PLUCK), `core/pool.c` | A synth is a block of state holding its own voices, and calls that are handed it: note on, note off, make sound. Its memory is made ready by another thread. |
| Effects as devices | `core/device.h`, `core/fx.c` | Every effect is a block of state and one call, handed its values. Its state is the device's own, found by its id: moving it loses nothing, and the delay and the reverb work in a track's chain as well as on a return. |
| A project's sounds | `core/sounds.c` (a host with files), `web/js/bundle.js` (the page) | A project points at its sounds. One with no source to point at is stored in the project's folder. The engine says which are missing; the page finds them again by name, cleans out the unused, and exports the folder as a zip with every sound inside. |
| The crossing | `core/cross.h`, `core/cross.c` | How the server reaches an engine on another thread: it hands the audio thread small jobs (a command, a copy of what changed, the numbers that move) to do before each block. No lock is shared. |
| The command layer | `core/cmd.def`, `core/cmd.c` | Every change to the project is one of these commands: a 32-byte record, answered with the new revision or a refusal in words. |
| The shim | `plat/web/web.c` | Takes a command record from the page (`w_cmd`), and holds what the page reads back to draw from (`w_state`, `w_steps` and the rest). |
| BRACKISH's picture | `web/js/brackish.js`, `web/js/main/21-brackish.js` | The first draws the tank, its creatures and its signs from the engine's numbers (slot 64), dot for dot as the approved mockup, and knows nothing of the page. The second is the panel: the hand on the tank, DICE to KEEP, the keys, the large view, a step's sign (`bkStepSign`, for any row of steps) and the words. |
| Note bends | `web/js/shape.js`, `web/js/main/24-note-bends.js` | The first has the sums of a note's line, which note of the next chord it goes to and where that chord is, the same as the engine's, for drawing only. The second is the roll's BEND: the lines and their ends, the PRESSURE lane, the eight numbers. `drawClip` calls it (`17-routes-lower.js`). |
| The page's commands | `web/js/cmds.js` | Turns each thing the page does into a command record. The web checks send through the same table. |
| The page's copy of the project | `web/js/model.js`, `web/js/view.js` | The project as the engine last described it: sent whole once, then kept by the pieces that change. The session, the clip editors and the arrange view are drawn from it. |
| The audio thread | `web/js/worklet.js` | Runs the engine in blocks of 128, takes the page's commands between blocks, sends the project's changes and, once, the catalog of devices; about thirty times a second it sends what moves: the clock, playheads, meters, scopes. Nothing of the project is in that. |
| The page | `web/js/main/*.js`, joined into `web/js/main.js` | One canvas, drawn whole every frame. Every control registers the rectangle it was drawn in, so the picture and the controls cannot disagree. |
| The server | `web/server.mjs` | Static files; with `--lan`, HTTPS for the local network, because a browser only allows the audio thread on a secure page. |
| Another engine as the page's | `web/js/remote.js` | Stands in for the audio thread's port when the page finds an engine at `GET ./engine`: the Move, or `fd-host` on a desk. The page sends the same messages either way; here they go over a WebSocket. |
| The engine's server | `plat/net/net.c`, `plat/net/serve.c` | HTTP and the WebSocket at `/ws`, on the Move at port 7730 and in `fd-host` at 7740. Numbered binary messages: 1 to 11 from a page (a command, focus, save, load, listen, the Move's projects, FM-1 bytes), 129 to 141 to it (hello, snapshot, delta, telemetry, refused, a file, MIDI, FM-1 bytes). It keeps its own copy of the project and reaches the engine through the crossing. |
| An FM-1 by the page | `web/js/fm1relay.js`, `plat/fm1/fm1pipe.c` | An FM-1 plugged into the computer, by USB or Bluetooth MIDI, is carried to the Move over the WebSocket. |

The screen is drawn in chunky dots, two points a dot where there is room, and fills the window. The status line at
the bottom says what is under the mouse and what just happened; it is mirrored to a live region for a screen reader.

## What is there

**Views.** Session (tracks, clips, scenes, mixer) and Arrange (the clips along a bar timeline, with a loop). The view
decides nothing heard. Each track (and return, and the master) follows its arrangement or plays its session, Live's way:
a project starts with every one on its arrangement; a clip or a stop launched on a track, or a scene, takes it to its
session, its name grey in the arranger (said once, while the arranger is shown); BACK TO ARRANGEMENT, beside LOOP and
MASTER, lit while any plays its session, brings every one back from the playhead. EDIT has a switch that
writes what the session plays onto the timeline, bar by bar, as it plays.

**The arranger's loop** is drawn in a strip 10 dots tall over its ruler, as Live's: a block from the loop's first to
its last sixteenth, the loop's colour while it is on and grey while it is off, where it was. Each end is a handle 3
dots wide, white while the loop is on and dim while it is off, grabbed 4 dots in from its edge; a block under 10 dots
wide has no handles. On the GRID, a drag where there is no block draws a new loop, on; a drag on an end of the block moves that end, on its middle the whole loop
(while it is off, only where it waits moves: it stays off, and nothing is said); a click on it turns it on or off.
The LOOP switch at the ruler's left, lit while the loop is on, turns it on or off too. A click on the ruler moves the
playhead; the ruler no longer draws the loop. The loop's change is no step of undo, as before (giving `ARR_LOOP` one is
a later engine change).

**The arranger's items.** An item's right-click list begins with RENAME: it names the clip the item plays, in the
session's box of eleven letters. A linked item's clip is the session's, so its slot takes the name too; a timeline-only
clip is named alone. With Alt (Option on a Mac) held as a drag of an item begins, the item stays and a copy is laid
where it is let go, as COPY and PASTE HERE would lay it (a timeline-only clip's copy a new clip of its own, the same
notes); the ghost shows `+ CLIP N` and follows the pointer from row to row, and onto another track's row the copy is a
clip of that track's own, notes and all. One step of undo; PASTE HERE's refusals (an audio clip goes on an
audio track, a note clip on any other). Without Alt, a drag onto another track's row moves the item there, as PASTE HERE lays it, and takes it off
its own row, one step of undo (`ARR_EDIT` 8); its ghost is drawn on the row it would land on.

**An audio clip on another audio track.** Dragged, dragged with Alt, cut, copied and pasted, in the session and on the
timeline, alone or several at once, an audio clip goes to another audio track as a note clip goes to another track, and
its sound goes with it: into a place of that track's sixteen that holds the same sound already, else an empty place,
else one nothing there plays. The clip keeps its stretch and its LOOP values, so it is heard as it was (through the
other track's effects and mix). One step of undo. With all sixteen in use it is refused: `That track's sixteen sounds
are all in use. Empty a clip there`. Between an audio track and a track of notes: `Audio clips go on audio tracks, note
clips on the others` (docs/M0-AUDIT.md 604).

**Another project opened meanwhile.** When a project is opened on the Move or by another page, an open list or name box
here is shut, and says so. An edit sent in the moment before this page has heard of it is refused by the Move: `Another
project was opened. Nothing was changed in it` (docs/M0-AUDIT.md 605).

**The returns and the master on the arranger.** Under the eight tracks, three rows: RETURN A, RETURN B and MASTER, each
with its items and, unfolded, its lanes, in the strip's own colour. A strip's row is headed as the session's column is:
its name with no number box, that header's words as its tip, a click showing its devices and clips below; a return has
its mute, and no strip row has solo or arm. Every gesture on a track's row works on a strip's: laying one of the strip's
clips (its C button chooses which), moving, trimming, splitting, copying, deleting, making an item its own, LINK, the
lanes' points (a return's level, pan and mute, the master's level), folding. An item is never moved, copied or pasted
between a track's row and a strip's: refused in the words a clip has, `Clips move between tracks, or between returns
and master` (or `paste`). Between the returns and the master it is, as a clip is.

**Lanes of any value.** A track's or strip's lanes on the timeline are its mixer's values or any value of its devices
that a step can lock: up to 16, 2,048 points together. The first shown lane's name has a `+` that opens ADD A LANE: the
mixer's values without a lane, then each device's values under the device's name; with none shown, the lanes button's
right-click list begins with it. A value's right-click in its device's panel begins with ADD AN AUTOMATION LANE (SHOW ITS
AUTOMATION LANE when it has one), which shows it on the timeline and the arranger with it. A lane of a device's value is
named by both, `FILTER CUTOFF`, its points in the value's own units; its device taken out, the lane stays asleep, named
as last seen with ` (GONE)`. A lane's right-click has DELETE THE LANE. A lane is 18 to 432 dots tall; the wheel over the
track list scrolls the arranger's rows up and down when they are taller than the room. Double-clicked, a strip's
timeline-only item opens its clip in the clip editor, as a strip's session clip opens.

**Taller rows** (beta 20, audits 560 and 561). The lower edge of a row in the track list, a track's, a return's or the master's, is a
handle: dragged, the row is that tall, up to 432 dots, kept with the project; double-clicked, it is small again. Small is
the one height the page works out for every row from the room there is (14 to 30 dots); a tall row does not change it. From
40 dots an item shows its clip under its name: a note clip's notes as small bars, time across and pitch up, the clip's
loop repeated from the item's offset, its lowest note at the foot and its highest at the top, an octave at least; a kit's,
a row for each pad that has notes, the lowest pad at the foot. An audio clip's is its sound, as its LOOP plays it: the
stretch over the clip's length, round after round, backwards with REV, in FREE at its own speed and then nothing. The page
asks the engine for a clip's 128 peaks when it first draws it so, keeps them, and asks again when the clip's sound or its
track's sounds change. A clip with nothing to show, and a return's or the master's, has its tint, as every item has under
40 dots.

**Recording knob moves into the lanes.** Beside KNOB MOVES in the top bar, a switch: knob moves go into the timeline's
lanes (a lane's line with points) or into the playing clip as locks (a step with a lock's diamond, the start). It is the
project's, and the Move's knobs follow it. Into the lanes, with Record on: a value of a track that follows its
arrangement is written into its lane (made for it) where the playhead is, a point each sixteenth, by Touch: the lane's
points are replaced only while the knob is held (the mouse button down on it); let go, the lane plays what it had. No clip
and no lock is written. A track that plays its session records locks into its clip, as before.

**Drawing and choosing points.** Over a lane, with Cmd (Mac) or Ctrl held, the pointer is a pencil: a drag draws, a point
at the start of each grid step passed at the pointer's height, the points already in those steps taken out, one step of
undo for the stroke. A drag on an empty place of a lane draws a box: the points in it are chosen, drawn in a white box;
Shift and a box adds to the choice. A click on an empty place still puts a point, and drops the choice. Delete or
Backspace, or DELETE THE POINTS in a chosen point's right-click, takes the chosen out, one step of undo.

**The lanes on the timeline** are read as the engine keeps them (format 5): a timeline's `alanes` (each lane a device's
id, 0 for the mixer, and a value's id; whether it shows; its height), `alfold`, and `apts` (sixteenth, lane, value). The
page names a lane by its number among them and sends `ARR_LANE` and `ARR_VIEW` with it in `pad`. A row's own height is `"ah"` in the same place, dots, there
only while it is not small (`ARR_VIEW` 3, audit 550).

**Zoom.** On the arranger's ruler (the bar numbers) and the clip editor's (the step numbers over its notes), a drag
up with the left or the middle button zooms in and down zooms out; sideways it moves along the time; the time under
the pointer stays under it. The wheel over a ruler zooms too (sideways, it moves along), and with Cmd (Mac) or Ctrl
held it zooms anywhere over the arranger's timeline or the clip editor's notes; without, over the notes it scrolls, and
over the timeline it scrolls the rows up and down, with Shift, or turned sideways, it moves along the time (Live's way,
557). The middle button dragged over the timeline or the track list, or two fingers there, carry both ways; over the
ruler the middle button zooms and moves along. On the desk's layout two fingers pinched over the timeline (its rows,
lanes, ruler or loop strip) or over the notes or their ruler zoom that time, what is under the fingers staying under
them, also as they move along; pinched anywhere else, the track list and the notes' keys included, they zoom the whole
screen. What a pinch zooms is settled where it begins, until both fingers are up; two fingers tapped twice put the
screen back (700). A finger's rulers say so in the Info box. Another project opened begins at the top of the rows. A
click on a ruler does what it did, and the clip editor's loop marks are still dragged where they stand. The arranger:
a bar any whole number of dots wide from 12 until one bar fills the timeline (never under 96), kept by the page; `-` and
`+` go to the next of 12, 24, 48 and 96, and past 96 `+` goes to the bar that fills the view; the project keeps the nearest of those, from which a project opened or a page loaded starts. The clip editor: a
step 2 to 48 dots wide, one width for every clip, kept as the page keeps its layout; it starts as the clip's steps
fitted into the room (8 to 28 dots), and a double-click on its ruler goes back to that. Only the note editor zooms,
not a kit's LANES nor an audio clip's. Each zoom says, when it ends, `A BAR IS N DOTS WIDE.` or `A STEP IS N DOTS
WIDE.` (a wheel's once it has been still 300 ms).

**The arranger's grid lines and its playhead** (beta 20, audit 556). Down the rows, a line every four bars, and from 48
dots a bar at every bar, from 24 dots a beat at every beat, from 12 dots a sixteenth at every sixteenth, each fainter than the one before; the ruler
numbers the beats (`5.2`) from 32 dots a beat. While it plays, the playhead leaving the view turns the page: the view
moves so the playhead is at its left eighth (in its middle while the session is being written there); not while a hand
drags or two fingers are down.

**The clip's loop by step or by bar** (beta 19, audit 541). The clip editor's two loop marks follow its zoom: with a
step drawn under 8 dots wide they land on bar lines (a page, 16 steps), at 8 dots or wider on any step; with Shift,
on any step at every zoom. The start keeps the loop's end where it is, the end keeps the start (by bar, the end lands
on a bar line after the start). Both are sent as `CLIP_LOOP` (`w_cliploop`): the loop's first step and its length.
Their tips are `The loop's start: step N. Drag it; with Shift, by single steps at any zoom` and `The loop's end: step N.
Drag it; with Shift, by single steps at any zoom`; a start dragged says `THE LOOP'S START: STEP N.`. The page reads a
loop's first step as `la * 16 + lo` (`clipStart`, the clip's `"lo"` absent when 0): the note editor, the clip's length,
the step page's pages and end handle, the tools over the loop and `web/js/view.js`. LENGTH keeps a loop's `lo` unless
its cut reaches the loop's start (then the loop is from the first step of the new last page); a drag on the pages
that moves the loop's first page sends whole pages (`lo` 0), one that moves only its end keeps `lo`.

**The arranger's lists** (beta 28, audits 730 to 734). A right-click on the loop strip, or a finger held on it: ADD n BARS
HERE and CUT THESE n BARS, on every row; RENDER TO AN AUDIO TRACK (one channel, before the master's effects, up to four
minutes) and RENDER TO A WAV FILE (stereo, after them), as long as the loop exactly; the loop brought to the playhead. With
the loop off the first four are dim. On the ruler: BARS or MIN:SEC, how the song's places read, kept with the project and
one with the Move's TIME; ADD BARS AT THE PLAYHEAD, at its bar's start, with or without a loop; and the two shifting
pastes there. An empty place and a clip have PASTE HERE, PASTE AND SHIFT TRACK (TRACKS) and PASTE AND SHIFT ALL: what is
copied goes in at the grid line under the pointer, and everything from there goes later by its length in whole bars, on
the rows it lands on or on every row. A row under a mouse's pointer shows over the rows what it would do.

**The loop's list** (beta 19, audit 542). A right-click on the clip editor's ruler between the loop's marks (a track's
note clip: the editor draws no marks on an audio clip, a return's or the master's, or a kit under LANES) opens a list
titled `{CLIP} OF {TRACK}`: CROP TO THE LOOP (`CLIP_OP` 4, tip `Keep only what is in the loop, the loop now the whole
clip. Undo brings back the rest`) and THE LOOP INTO A NEW CLIP (`CLIP_OP` 5 with the slot in `b`, tip `A new clip in the
next empty slot of this track, holding what is in the loop. This clip stays as it is`). The slot is the next empty one
after the clip's, wrapping, by the `used` bit, as DUPLICATE THE CLIP; a timeline's own clip takes the first empty one;
none empty: `NO EMPTY SLOT ON {TRACK}: DELETE A CLIP FIRST`, nothing sent. Once the engine has done it the page says
`{CLIP} OF {TRACK} CROPPED TO ITS LOOP.` or `THE LOOP OF {CLIP} IS NOW CLIP n OF {TRACK}.` and chooses the new clip,
shown in the editor and not played (`landSay`'s `then`); a refusal says the engine's words.

**The lower part** has two tabs: the chosen track's devices, and the chosen clip's notes. The browser is down the
left. The browser, the mixer and the lower part are resized by dragging their edges.

**Tab** switches what was last worked in. The page keeps which half that was: the upper half (the session's clips,
the arranger's timeline, the mixer, the top bar's SESSION, ARRANGE and MIX) or the lower half (the device bar, the
devices, the clip tab and its editors, the routes tab). A press or a wheel turn in a half makes it the last one; the
browser, the Info box and the top bar's other buttons change nothing, and a page just opened counts the lower half.
In the lower half Tab swaps DEVICES and CLIP; in the upper half it swaps SESSION and ARRANGE, and from MIX it goes to
ARRANGE, then back to whichever of SESSION or MIX was shown last.

**Devices** are separate things in a chain: a sequencer, an instrument, up to four effects, the mix. Each has fold,
swap and power in its header. A device's kind is changed by swapping it or dragging another in from the browser,
never by tabs inside it. Effects are reordered by dragging their headers.

| Kind | Devices |
|---|---|
| Sequencers | STEP, LANES (a kit's lanes, each with its own length, rate and direction), TUMBLE (notes bouncing in a turning polygon) |
| Instruments | SUB, FM, PLUCK; on a kit track a DRUM RACK of sixteen pads, each a drum sampler or a drum synth; on a sampler track a SAMPLER; on an audio track LOOP |
| Effects | DRIVE, CRUSH, FILTER, COMP, EQ, TREMOLO, CHORUS, GATE (a pulse gate, in time), DELAY, REVERB |
| Returns and master | DELAY, REVERB, CHORUS, MASTER (drive and glue) |

**The clip editor** is step based. Notes sit on steps; a note's length is whole steps. Under the notes are three
lanes, each showing one thing about every step: velocity, chance, condition, ratchet, function or function amount.
A kit under LANES opens as the lane editor instead. A clip also has a chain of live functions (quantize, strum,
humanize, swing, transpose, velocity, length) that change its notes as they play and leave them as written.

**Audio tracks.** EDIT > KIND OF TRACK makes the chosen track a synth, a sampler, a kit or an audio track (its clips
and effects are kept, its sound is replaced, and it cannot be undone). An audio track's clips hold sound: drop a
sound file on the page, or load a sample from the browser, and it goes into the chosen clip, which is made the
whole bars nearest its length. LOOP's MODE says how it follows the tempo: REPITCH (its pitch moves), SLICE (cut on
a grid, each piece on its beat), FREE (its own speed) or WARP (it keeps its pitch). The CLIP tab shows the sound
large, with the stretch that plays and how long it lasts.

**Step locks.** In the devices tab the chosen clip's steps run under the devices. Choose a step's tab and every
lockable control above writes its value on that step.

**Files.** The project is kept in the browser a moment after every change, with the sound files loaded into it, and
comes back on the next visit. FILE saves and opens the project as a file in the core's own format (the Move build
reads the same file), and exports the song as a WAV.

**A project's sounds.** A saved project points at its sounds; they are not inside it. EXPORT WITH ITS SOUNDS makes
the project's folder as a zip with every sound it plays inside, and OPEN takes that zip. A sound the engine cannot
find is marked on its pad and counted in the status line; FIND MISSING SOUNDS takes sound files and puts each where
a sound of its name is missing. CLEAN OUT UNUSED SOUNDS lets go of the sounds nothing plays.

**A track's colour** (beta 20, audits 558 and 559). The tracks' colours are the Move's eight: ORANGE, AMBER, YELLOW,
CHARTREUSE, TURQUOISE, SKY, PERIWINKLE and PURPLE, track n's its nth until it is given another. A right-click on a track's
name, in the session or in the arranger, has COLOUR: the colours as swatches, four a row, DEFAULT (the track's own) first,
each named on hover, the one in use marked. The choice is the project's (`col` in the track, there only when it is not its
default; `TRACK_COLOUR`), a step of undo, and the Move shows it too. Everything on the page in a track's colour asks
`tcol(t)`.

**Routes.** The ROUTES tab has a row for each track (a right-click on a track's header opens it). Where its sound
goes: the master or another track. Which other tracks its notes also play. MIDI OUT: its notes sent out as MIDI
on a channel, through the browser's MIDI outputs or the Move's USB port. KEYS: whether a keyboard from outside
plays it only while it is the chosen track, or always, on one channel or all. INPUT: whether it hears the sound
coming in, through its effects. Use headphones for that: a speaker near a microphone howls.

**Recording sound.** On an audio track, REC in the CLIP tab (or the record button, or R) records into the chosen
clip: the input, one side of it, or THE MIX, which is what Feverdream itself plays. Choose which from the button
above the picture. While it plays, a recording begins at the next bar and ends at a bar, and the clip plays on;
stopped, it begins and ends when you press. The browser asks once whether the page may hear the input, and the
input is let go again when the recording ends. Nothing of the input is played back out.

**Right-click.** A right-click on a track's header, a scene or a clip opens a list that begins with RENAME. On a
device's header it begins with SAVE AS A PRESET (SAVE THE KIT on the Drum Rack) and then lists your own presets
that fit that device. At the foot of each track's column, just above its meter, is its stop button, and at the foot of the scenes STOP
ALL. Under the last scene, ADD shows one more row of clips, up to sixteen; when they do not all fit they scroll. Play picks up
the clips that were playing when it stopped, and no others.

**Your presets and kits.** EDIT > SAVE AS A PRESET, or a right-click on a device, keeps the settings of an effect, a
synth, a sampler or a kit's pad under a name; SAVE THE KIT keeps a kit track's pads, their routing and its effects. They are yours, not the
project's: the browser lists them first, under YOUR PRESETS and YOUR KITS, in whatever project is open. Double-click
one or drag it to a track. A kit replaces the track's pads and cannot be undone, so it asks first. FILE > EXPORT
YOUR PRESETS AND KITS makes one zip of them all, and TAKE IN PRESETS AND KITS reads one. EDIT > FORGET deletes one.

**On a phone held upright** the page has its own layout: the transport, and four pages along the bottom. CLIPS has every
clip, the scenes and the mixer. ARRANGE has the timeline, its tools in a row of their own, the whole song as a map to
drag along, and the chosen track's buttons at the foot; the arrow over the tracks makes their names whole. SOUND has a
map of the track's devices, the devices, the steps, and pads or keys: isomorphic or a piano, in the key or every note,
played by as many fingers as you like. NOTES is the clip editor. A tap on a part's name folds it away and gives its room
to the others.

**Playing it.** The keys A to K, MIDI keyboards (under the MOVE button, where the browser has Web MIDI), record,
a metronome, undo and redo for clip edits.

**On an iPad's Home Screen.** Added there from Safari and opened from it, the page has no browser round it, and iPadOS
draws its status bar over the top. The page then begins just below the bar, and a strip of the page's own colour lies
behind it (701). In a browser's tab, on the desk and on a phone nothing is different.

## What is not there yet

- A tablet layout of its own: a tablet gets the desk's layout, which works by touch. There touch plays one
  note at a time (several beside the pitch bend's strip), and the phone layout has no browser and no step-lock tabs.
- Stereo sounds (a sound is folded to one channel) and sounds longer than a minute. An audio track holds sixteen
  sounds. Automation beyond step locks.
- Conditions, step functions and micro timing on a kit lane that runs on its own playhead. Chance and ratchet are
  per step number and so shared by every lane.
- A list of projects in the page's own engine. Opened from the Move, the page lists and opens the Move's projects.
