<!-- SPDX-License-Identifier: MPL-2.0 -->
# The Move's arranger: a clip moved, bars, paste and shift, render

A mock-up to play with (`index.html`, made by `build.py` from `page.html`, `page.js`, `move.js`). Approved by the owner on 22 December 2026 and
built: docs/M0-AUDIT.md 802 to 805.
What the page has since audits 730 to 734 and the Move has not. Nothing that is there today changes its gesture.

The owner, 22 December: "Would be good if holding and moving a clip you could see the whole arrangement on the move otherwise
it's not super clear with just the pads where you are moving the clip too." and "Adding new bars is clear on the move UI".

The owner then, of a first try that drew the whole song small: "I would like it to keep the look of this UI view when holding a
clip and turning the Johwheel to move it. This latest iteration is an improvement, but still confusing." (with a picture of the
arranger at rest). So the arranger's own view stays.

The owner on that: "Holding a clip and moving it with the Jogwheel is excellent now in the mockup! Well done. For the features like
cut, copy, undo or anything that is manipulating the clips on the timeline, it would be good to keep the full view of the clips
but show the copy/ cut/undo action message another way so that it is clear the action you performed, but you can clearly and
immediately see the effect it has on the arranger timeline. Showing a full screen popup message for these things breaks the flow".

## The rule for all of it: nothing that changes the timeline covers it

**The strip.** In the arranger no message takes the screen. `toast` there draws a filled strip in the lines 0 to 8, line 9 dark,
the four rows under it untouched. Two places: at the left what was done, at the right to which clip or where; the right one is
cut to what fits. The face is the one of the clips' names. It stands for 1.5 s, or until the next one.

**The timeline shows it**, for the same 1.5 s, on the screen and the pads together:
- What came, came back or was copied **blinks**: filled and not, 200 ms each, for 1.2 s. In front of the playhead. White on the pads.
- What is gone stays **in dots** (`arr_ghost`) where it was; grey on the pads.
- What only goes later or earlier **slides** there in 250 ms and does not blink. A **dashed line** through the rows where bars
  went in or out.
- Nothing of it on the screen: the view goes to it, sliding, 250 ms, then the blinking starts. Something of it on the screen: the
  view stands. Of an undone move, where the clip is again counts, not where it was.

**While something is held**, the same two places say what it would do, not filled, and the timeline shows it as it would be. Let
go: the same words stand filled. Not filled is a proposal, filled is done.

| What | Held, not filled | Done, filled |
|---|---|---|
| Copy + a clip, or + the wheel's press | | COPIED / CHORDS (3 CLIPS) |
| Delete + a clip, or + the wheel's press | | CUT / SUB 1 (3 CLIPS) |
| Copy + an empty pad | | PASTED / BAR 1 |
| Copy + a step | PASTE / ALL TRACKS, ITS TRACK | PASTED / BAR 9 |
| A step held + the wheel | ADD 4 BARS / BAR 9; CUT 4 BARS / BAR 9 | ADDED 4 BARS / BAR 9; CUT 4 BARS / BAR 9 |
| A clip held and moved | BAR 35 / T2, the map stays | nothing: it is where it was shown |
| A clip held + a second pad | 6 BARS / T2; its start: BAR 1 / T2 | nothing |
| A clip held + a step | | SPLIT / BAR 9 |
| RENDER | RENDER TO / 6 VOX; then RENDER / BAR 3/8 | RENDERED / 6 VOX |
| Undo, Shift + Undo | | UNDO MOVE / SUB 1; REDO CUT BARS / BAR 9 |
| Back in a hold | | NOT MOVED, NOT CHANGED, NOT PASTED |
| Nothing to do it with | | NOTHING COPIED, NOTHING TO UNDO, NO LOOP YET |

- **An undo says the word its action said:** MOVE, LENGTH, START, SPLIT, CUT, PASTE, ADD BARS, CUT BARS, RENDER, DUPLICATE. The
  engine has the names (`u_was_what`: MOVE ITEM, DELETE CLIPS); the strip leaves ITEM and CLIPS off and says CUT for DELETE.
- What blinks after an undo: the arrangement before and after it compared, row by row. After bars or a shifting paste the old one
  is shifted first, or everything behind it would blink.
- **On the Move also so,** though this mock-up has not got them: DUPLICATED, ITS OWN, LINKED (the clip blinks), laying a clip on an
  empty pad (the clip in dots where it would be, its name and length on top, in place of `AC_CLIP`), the knobs of a chosen clip
  (START, LENGTH, LEFT EDGE, CLIP) and of the loop (LOOP FROM, LOOP LEN): the value on top, the clip or the loop changing under it.
  Refusals and what the recording says (RECORDING, REC ENDS) stand in the strip too.
- **Still full screen:** TEMPO, ZOOM, the lanes' values and BEND, and the lists. None of them moves a clip.
- The words that are spoken stay as they are. Undo says what it undid: "Undo move, Sub 1".

## 0. A clip held and moved: in the arranger view

- **No card.** `AC_MOVE` goes: from the hold (300 ms) until the let go the screen stays `draw_arr`, four rows with their
  names. `arr_grid` draws the rest today, under the card: the held clip filled where it would be, and where it was in dots.
- The gestures are today's: the wheel and Left / Right a step, Plus / Minus a row, Back calls it off.
- **On top, at the left,** in place of the small 5.1: where the clip starts, in the face of the names (BAR 35, or BAR 35.3),
  and its row (T1 to T8, A, B, M) before the small map. No dots of the ruler right under the letters. Let go: 5.1 again.
- The small map at the right is the clip's row, the frame on it goes along. The whole line is on the clip's row.
- **The view follows,** the screen, the pads and the steps together. It stands while the clip has two steps of room on the
  side it moves to; from there on it goes a step a click, so the clip stands on the screen and the song passes by. A clip
  longer than ten steps counts as ten. Its start is always on the screen. To another four rows: the bank changes with it.
  Today `arr_at` is never touched by a move.
- Let go: the view stays exactly there, or it would look as if the clip had moved once more. It can be an odd step then; the
  next turn at rest (or Left / Right) brings it back to whole pads. Back: the clip and the view go back.
- The held clip is drawn in front of the playhead, whose line would cut it in two.
- **A filled clip keeps its left side:** today the kind's tab is cut out of it from the very edge, so a chosen clip looks as
  if it began half a bar late. The tab is cut out one dot in from the left, the top and the bottom. At rest too.
- What it would cover is shown covered. Several chosen clips moved together: all filled, the place is the held one's.
- The pad under the finger shows what is on it in the new view. Lit for being held, it would look like a second clip.
- Its length and its left edge show the same way (the table above). The words stay as they are.

## 1. Bars in or out, anywhere

- **A step held (300 ms) + the wheel.** Right: 1, 2, … 32 empty bars go in at that step's bar, on every track, the
  returns and the master with their lanes. Left: 1, 2, … 32 bars from there on are cut out of every track.
- While it is held the lights show it: bars going in are grey pads and white steps, with what comes after already moved;
  bars going out are red. The screen shows the same: the place they take, empty, between two dashed lines; bars going out are
  hatched, their clips still to be seen under it. (A card of its own at first; the rule above took it away.)
- It is done at let go, as one step of undo. Back calls it off. Turned back to 0 it does nothing.
- A step's click (playhead), double click (play from there) and two steps (the loop) stay as they are.
- ADD BARS and CUT BARS in the song's list stay as they are, over the loop.
- Words: "Bars, at bar 9"; "Add 4 bars"; "Cut 4 bars, bars 9 to 12"; "Added 4 bars at bar 9"; "Not changed".
- Engine: `ARR_BARS` a 0 takes a place and a length already. **New work:** cutting with a place and a length is refused
  today; it is needed, with the rule for a clip across the cut kept (it is one again, shorter).

## 2. Paste and shift

- **Copy held + a step's click:** what is copied is laid at that step's time on the tracks it came from, and everything
  from there on goes later by the copy's length, made up to whole bars.
- **The step kept held:** the song as it would be, a dashed line at the step, and on top PASTE / ALL TRACKS, ITS TRACK or ITS TRACKS. The wheel picks: left all, right
  its own. What was picked last is kept (a setting of the Move, not of the song). It starts as ALL TRACKS.
- It is done at the step's let go, as one step of undo. Back calls it off.
- Copy + an empty pad stays the plain paste that covers what is there. With Copy held the steps are lit, to say they
  take a paste.
- Nothing copied: NOTHING / COPIED, "Nothing copied yet. Hold Copy and press a clip".
- Engine: `ARR_GROUP` 6 does it already (v 0 its tracks, v 1 all).

## 3. Render the loop to an audio track

- **RENDER**, a new row in the song's list (Shift + the wheel's press with nothing chosen) after CUT BARS, with the
  sign of a row that opens. Then the arranger with that
  track's row, the clip to come in dots at the loop with its name, and on top RENDER TO / 6 VOX. The wheel picks the audio track.
  A press starts.
- The song plays the loop once from its start and what is heard is recorded: mutes and solos count, before the master's
  level, in one channel. On top it counts BAR 3/8, and the new clip grows on its row. Its pads turn red as it goes.
- At the loop's end the clip is laid at the loop's start, as one step of undo, with the name BARS 17-24. The song stands
  or plays on as before.
- Back or Play calls it off; nothing is changed. Every other control waits.
- The loop is off: NO LOOP / YET, as TAKE LOOP says today.
- Engine: `AUDIO_REC` c -1, source 3, ended by the loop's end.
- No audio track in the song: the wheel has NEW TRACK as its last choice when a track is empty, else NO AUDIO TRACK.

## Choices made here, approved with it

1. The wheel to the left cuts, so one gesture does both.
2. A paste shifts all tracks at first.
3. The render plays the loop out loud once. Silent, as in the page, would take a second copy of the engine on the Move.
