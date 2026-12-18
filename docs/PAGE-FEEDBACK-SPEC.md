# The page: the owner's feedback of 18 December 2026

Written on 18 December 2026 on `engine-rework` at `0da0d9d` (refactor phase 3 merged: the page's source is
`web/js/main/`, joined by `make web` into `main.js`). Approved by the owner, words included, on 18 December 2026.
The owner's choices already made: the plain wheel over a ruler zooms, and Cmd or Ctrl with the wheel zooms anywhere on
the grid; a loop strip above the arranger's ruler, as Live has; a spec in words, no mock-up; dragging a ruler up and
down zooms and left and right pans, as in Live.

Page only: nothing in `core/` changes. Every rule of `docs/REFACTOR-SPEC.md`'s "Rules for every builder" holds; edit
the parts in `web/js/main/`, never `main.js`. Pixels stay whole dots (a bar or a step is a whole number of dots wide).

## 1. Tab switches what you last worked in

Today Tab always swaps the lower part between DEVICES and CLIP (`18-phone-frame-fingers.js:699`).

- The page keeps which half was last worked in: **the upper half** (the session's clips, the arranger's timeline, the
  mixer, the top bar's SESSION / ARRANGE / MIX) or **the lower half** (the device bar, the devices, the clip tab and
  its editors, the routes tab). Any click, drag, wheel turn or key that acts in a half makes it the last one. The
  browser on the left, the Info box and the top bar's other buttons change nothing. A page just opened counts the lower
  half, so Tab does what it does today until the upper half is touched.
- Tab in the lower half: DEVICES and CLIP swap, as today.
- Tab in the upper half: SESSION and ARRANGE swap. From MIX, Tab goes to ARRANGE; from ARRANGE, Tab goes back to
  whichever of SESSION or MIX was shown last. The words said are the ones each view's own button says today.

## 2. The keys line goes

The line "SPACE PLAY   TAB NOTES OR DEVICES   A TO K KEYS" in the top bar (`04-library.js:1176-1177`) is taken out. The
space it leaves stays empty. The keys still do what they do.

## 3. The arranger's loop strip

Today the loop is drawn by dragging along the ruler, which a drag up and down now takes for zooming (4), and the ruler's
drag did not set a loop when the design session tried it. Live's way:

- **A loop strip** 6 dots tall runs above the arranger's ruler, across the timeline's width; the tracks move down 6 dots.
- **The loop** is drawn in it as a block from its first to its last sixteenth: in the colour the arranger draws its
  loop in today (`HEADC`, now dithered under the ruler) when the loop is on, as a dark block a shade lighter than the
  strip (`GREY`) when it is off. Off, it keeps its place, so it can be turned on again where it was (`lastLoop`, as today).
- In the strip, on the grid the GRID button sets:
  - a drag where there is no loop draws a new one, on;
  - a drag on its left or right end moves that end; a drag on its middle moves the whole loop;
  - a click on it turns it on or off.
- **The LOOP switch:** the box at the left of the ruler that says NO LOOP today says **LOOP**, a block of `HEADC` when the
  loop is on and a dark block when it is off. A click turns it on or off, as a click on the loop does.
- The ruler's drag no longer draws a loop, and its double-click no longer takes it off. A click on the ruler still moves
  the playhead.
- A change of the loop is not an undo step, as it is not today (`ARR_LOOP`, `cmd.c`, keeps no undo record; corrected
  18 December, the spec had it wrong). Making it one is an engine change, left for later. Each change is said in the
  status line.

## 4. Zoom, in the arranger and in the clip editor

The ruler means: the arranger's (the bar numbers over the timeline) and the clip editor's (the step numbers over its
notes, where the loop's two marks stand).

- **On a ruler, with the left button or the middle one:** a drag up zooms in, a drag down zooms out, as ELASTICAT's
  wave does; a drag left or right pans along the time. The time under the pointer stays under it while zooming. A
  click (no drag) does what it does today. The clip editor's loop marks are still dragged sideways where they stand.
- **The wheel:** turned over a ruler, it zooms (up in, down out). With Cmd (Mac) or Ctrl held, turned anywhere over the
  arranger's timeline or the clip editor's notes, it zooms there. Without them, over the grid, it scrolls as it does
  today.
- **How far:**
  - the arranger: a bar any whole number of dots wide from 12 to 96 (today's four steps are 12, 24, 48 and 96); the
    `-` and `+` buttons go to the next of those four steps; it is kept with the project, as the zoom is today;
  - the clip editor: a step any whole number of dots wide from 2 to 48. Today's width, which fits the clip's steps into
    the room (8 to 28 dots), is the start, and a double-click on the clip editor's ruler goes back to it. It is kept as
    the page keeps its other view settings (`ui`), not with the project.

## Words

The status line's tips and what is said. Approved by the owner, 18 December 2026.

| Where | Words |
|---|---|
| Tip of the loop strip, no loop | `The loop. Drag along here to draw it` |
| Tip of the loop strip, over the loop | `The loop, from {start} to the end of {end}. Drag its ends or its middle to change it; click to turn it {off/on}` |
| Tip of the LOOP switch | `The loop is {on/off}. Click to turn it {off/on}` |
| Said when the loop is turned on / off | `THE LOOP IS ON, FROM {START} TO THE END OF {END}.` / `THE LOOP IS OFF.` |
| Tip of the arranger's ruler | `{Bar N}. Click to move the playhead here. Drag up or down to zoom, sideways to move along` |
| Tip of the clip editor's ruler (added to its own) | `Drag up or down to zoom, sideways to move along; double-click to fit the clip` |
| Said when a zoom ends | `A BAR IS {N} DOTS WIDE.` (arranger) / `A STEP IS {N} DOTS WIDE.` (clip editor) |

`{start}`, `{end}` and `{Bar N}` are written as the page writes positions today (`posWords`).

## Builder and checks

One builder, the page's (`web/js/main/` parts, `docs/WEB.md`), audits 510 to 513, one a section above.

- Self-tests, in the self-test part, for each: Tab in each half and from MIX; the keys line gone; the loop strip drawn,
  moved by its ends and middle, turned off and on by a click and by the switch, and undone; zoom by a ruler drag up and
  down with both buttons, by the wheel over a ruler and with Cmd/Ctrl over the grid, the time under the pointer kept,
  the limits, the arranger's buttons and the clip editor's double-click.
- Gates: `make check` exits 0, `make golden` matches, and two ordered runs of every self-test on one page pass, run the
  way `docs/WEB.md` "The page's self-tests" says.
- `docs/WEB.md`: the arranger's loop strip, the zoom, and Tab.

## Answers to the builder's questions (18 December 2026)

1. The arranger's zoom: the page draws any whole width from 12 to 96 dots and keeps it in `ui` (`ui.abwd`); the
   project keeps the nearest of 12, 24, 48 and 96, sent when a zoom ends, as the engine keeps it today (0 to 3). A
   project loaded or a page opened starts from the project's step. No change to `core/`.
2. A drag on the loop's block while the loop is off moves it and leaves it off, as Live's loop brace does: only the
   page's kept loop (`lastLoop`) moves; no undo step, nothing said. A drag where there is no block draws a loop, on.
3. A drag that draws, moves or resizes the loop while it is on says, at let-go, the on words:
   `THE LOOP IS ON, FROM {START} TO THE END OF {END}.`
4. The strip: ground `WELL`; the block the strip's full 6 dots; an end's grab zone 3 dots inside its edge, and only
   on a block 8 dots wide or more (a narrower block is all middle). The strip covers the timeline's width only; the 6
   dots above the tracks' column stay empty; the LOOP switch, MASTER, GRID and `-`/`+` move down 6 with the ruler.
5. The clip editor's zoom is one width for every clip, `ui.cw` (null: today's fit); a double-click on its ruler sets
   it to null; choosing another clip keeps it.
6. Only the note editor (`drawClip`) zooms; the kit's LANES editor and the audio clip's editor do not.
7. The clip editor's ruler's tip is the new sentence alone; the loop marks keep their own tips.
8. A wheel's zoom ends when the wheel has been still for 300 ms, and its words are said then; a drag's zoom ends at
   let-go and is said only if the width changed.
9. `{end}` is the loop's last sixteenth as `posWords` writes it, but a bar's sixteenth 16 is the bar alone: "TO THE END
   OF BAR 12"; a loop ending inside a bar keeps it: "TO THE END OF BAR 12, SIXTEENTH 8". `{start}` likewise: a bar's
   first sixteenth is the bar alone.
10. The loop's change stays outside undo, as today; giving `ARR_LOOP` an undo step is a later engine change. The
    page's loop read-back fault (`web/js/view.js` read `loopa`/`loopn`, which the project no longer has) is fixed in a
    commit of its own, audit 514.
11. A sideways wheel turn (or a trackpad's sideways swipe) over a ruler moves along the time, as a sideways drag on a
    ruler does and as the timeline's own wheel does; only up and down zoom. Taken by the builder without asking and
    accepted by the design session, 18 December.
