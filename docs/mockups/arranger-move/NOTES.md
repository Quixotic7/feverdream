# The arranger on the Move: notes for the build

Drawn 20 December 2026. **Approved by the owner to build, 20 December 2026** ("The arranger design is good to build now"), with the answers in the last section.

The artboard is `index.html` beside this file: one page, opened from disk. `render/gen.py` writes it
(`python3 docs/mockups/arranger-move/render/gen.py`); `render/draw.py` has the example song, the screens and the
surface. The screens are 128 x 64 dots in the Move's 5 x 7 face, from `design/tools/gfx.py`. Lime rings with L and R
are mark-up for the left and the right hand and are not built. A pad drawn half and half comes and goes between its two
colours. The owner answered every open question on 20 December 2026 (the last section). The builder builds what this says.

## The design: A, the map

- **Pads:** a row is a track, time runs left to right, a pad is two steps of time.
- **Steps:** the ruler under the pads. Each pad has its two steps below it.
- **Screen:** the same four rows, so a pad column is 16 dots and a step is 8.
- **Shortcut:** Shift + a double click of Session goes to the arranger from anywhere, and again back where you were. Shift + a single click stays the returns and the master.
- **Track buttons:** the rows' names, as in Note Mode, in the same banks, with a third for the returns and the master.
- **Everything lands on a step.** The zoom is the grid and names what a pad is: 8 bars, 4, 2 (the start), 1 bar, 1/2,
  1/4, 1/8, 1/16, out to 1/32 (owner's comment: from 1 bar a pad in to 1/32). A step is half a pad. The Move keeps its own; the page's GRID and zoom (`ARR_GRID`) are not touched.

Why not B (columns): four places in time are too few to arrange in, time runs down while the page and the steps run
across, and the steps stay mute and arm, so the loop and the playhead have no place. Why not C (steps): two tracks are
never seen together in the lights.

## Rules the drawing follows

1. **One hand each** (the lap grip). Right holds an item, left turns the wheel. Shift for a right-hand target is the
   Session button, for the wheel it is Shift. Copy and Delete held + a wheel press work on what is chosen. Two pads, or
   two steps, are two fingers of one hand.
2. **Nothing shows before the hold window** (300 ms). A click on an item chooses it at once, for the double click (its
   notes) starts with the same choice. A step's click acts at its release, and its double click starts with the same.
3. **Blue on a pad is the arrangement.** The pad under the playhead comes and goes blue while its track follows. A row
   whose track plays its session is grey, with no blue. A soloed track's button stays blue, as in Note Mode.
4. **An item moves when it is let go.** While it is held the lights and the screen show where it would land; the command
   goes at the release, so it is one step of undo. Back before that calls it off.
5. **Words for everything.** Each picture has its spoken line. At rest, the wheel touched says "Arranger, tracks 1 to 4,
   bars 1 to 16", the chosen item if there is one, and how many tracks play their session.

## What the screen shows

| When | The screen |
|---|---|
| At rest | A header like the other pages': eight dots high, the small 3 x 5 face, a dotted rule. At its left the playhead's place (`6.3`: bar 6, beat 3); at its right the chosen track's clips over the whole song, 50 dots wide, with a frame round the bars on the pads and the playhead marked (owner's comment: a bar filled by every track's clips would be solid). The loop is drawn on the rule. Below it, four rows 12 dots high (the small header gives them the room), each item a box with its clip's name, cut to what fits (a 2-bar clip at the default zoom shows one letter) |
| An item chosen | Its name in the header in place of the place, for a second; the item stays solid |
| A knob touched | The card: name, picture, value (`START` / `BAR 17`). A place off the bar line reads `17.3`, or `17.3.2` at the finest |
| An item or an empty pad held | The same card: the item's or the clip's name, its picture, the value the wheel turns |
| Loop held | The song whole, eleven rows, the part on the pads framed, its bars in words |

The chosen row's empty part is a whole line, the others are dots. A chosen item is filled, its name cut out. A clip's left side is square with a tab 4 dots wide that shows its track's kind: solid for a synth, a fine checker for a sampler, steps for a kit, a wave for recorded sound (`TY_*`). The right side is round. A muted row is dithered. The knob cards draw the item the same way, a box with its name (owner's comment on the first version: names, not notes).

## Beats or seconds (testers' request)

TIME, the last row of the list that Shift + wheel press opens with nothing chosen, switches every reading between
bars and beats (`6.3`, `BAR 17`) and minutes and seconds (`0:11`, `0:32.0`, `16.0 SEC`). It is one setting of the
project, the same on the page. Decided: readings only. The grid stays in steps and bars, so items still land on the
beat, and the engine needs nothing new: one tempo for the song (`TEMPO`) turns sixteenths into seconds. A grid in
seconds would need places finer than a sixteenth. The page's own switch needs a design of its own.

## Back, one thing at a time

A hold under way; a paste that waits; what is chosen; the lanes; then out to SESSION, the clips.

## What the engine already does

| In the design | Command |
|---|---|
| Play from here, from the top | `ARR_SEEK` (d 1), `PLAY` |
| The loop, on and off | `ARR_LOOP` (d 1; 0 is off) |
| Move, length, left edge, split, duplicate, delete, own, link again, another row | `ARR_EDIT` 0 to 8 |
| Several at once, copy, cut, paste | `ARR_GROUP` 0 to 4 |
| Lay a clip, another track's too | `ARR_LAY` |
| Lanes: points, adding, clearing, knob moves recorded | `ARR_LANE`, `ARR_ALANE`, `ARR_SPAN`, `REC_LANES`, `LANE_TOUCH` |
| Sound onto an audio track's timeline | `AUDIO_REC` with clip -1 (audit 593) |
| The session written to the timeline | `ARR_REC` |
| Every track back | `ARR_BACK` |

## What needs new engine work

1. **Notes recorded over an empty place.** `REC_CLIP` takes a session slot only. A new clip of the timeline's own must
   grow there, as `AUDIO_REC` -1 does for sound. This is the largest piece.
2. **Notes recorded over a linked item** go into the session clip today, so every item linked to it changes. The design
   says the item becomes its own first, as an edit from the page makes it.
3. **One track back to the arrangement.** `ARR_BACK` takes all of them. It needs a track.
4. **A new empty clip laid on the timeline** (NEW CLIP, and Shift + Step 14), one step of undo.
5. **The loop's change is no step of undo** today, from either side. Not needed for this, but felt more here.
6. **Places finer than a sixteenth.** The timeline counts in sixteenths (`ARR_EDIT`, `ARR_LAY`, `ARR_SEEK`). At 1/32 a pad a step is 1/64, so the two finest zooms need finer places. Until then they snap to the sixteenth and say so.
7. **Bars added or cut across every row** (ADD BARS, CUT BARS): items, lanes' points and the loop moved with them, one step of undo. No command does this today; `ARR_GROUP` moves items only.

On the Move's side, not the engine's: the Session Mode belt's CLIP box is renamed SESSION, on the screen and in the
spoken words, so its two boxes match the page's two views (owner's comment on the first version). Its clip pages reach a track's 16 session clips only. Opening an item's notes needs
them to reach the timeline's own clips (16 to 79) as well. The last loop's bars are kept by the page itself while the
loop is off; the Move needs to keep them too.

## Automation lanes: the first version

In: see one lane large, put a point on a step (hold it, turn knob 1), take a point out (Delete held + the step), clear a
lane (Delete held + a wheel press), and record knob moves, which works today with KNOBS on LANES.
Curves (the owner's answer): **a ramp between two steps.** Hold a step, press a later one: a ramp from the first
point to the second, a point made at each end if there is none, the steps between lit dim in the track's colour. Knob 1
sets the end value, knob 2 is BEND, -100 (rises late) through 0 (straight) to +100 (rises early). One step of undo on
letting go. **The pads as a drawing surface.** While a lane is open, a pad column is that pad's time and a row a height
(top high, bottom low: each row a quarter of the range, how hard the press sets the height inside it). A press puts a point there; hold one and press another for a
ramp that knob 2 bends. The pads light the lane as columns filled up to its height, the top one bright. The exact value
is still a held step + knob 1.

Out, for the page: moving several points, heights and folding. A lane for a device's value is made by recording
that knob; the mixer's five (LEVEL, PAN, SEND A, SEND B, MUTE) are always on the wheel, with points or without.

## Clashes with today, each marked on the control map

1. The steps are mute and arm in Session Mode; here they are the ruler.
2. The wheel with a step held is the note's length; with an item held it moves the item.
3. The Session button returns to the arranger when that is where you were, not to the clips.
4. Loop opens the clip's pages in Note Mode and is the stop mode in Session Mode; here it switches the song's loop.
5. Tracks are columns in Session Mode and rows here.
6. Shift + a click of Session still opens the returns and the master, but only once the double-click window has passed, since Shift + a double click goes to the arranger.
7. Track buttons launch scenes in Session Mode, ignore Shift, and mute is Mute + the S1 step there. Here, as in Note Mode, they choose a row, Shift swaps the banks and Mute + the button mutes.

Also: Shift + steps 14 and 15 replace today's jobs here (a new clip in the first empty slot; the loop doubled). On the TRACK to SEND B boxes a Session click flips the mixer's columns today; Shift + a double click there must still go to the arranger. "Two steps set the loop" is Loop Mode's gesture; in plain Note Mode a held step + a later step sets the note's length.

## Decided by the owner (20 December 2026)

1. The main view: A, the map.
2. The way in: ARRANGE left of SESSION on the Session wheel; inside, the Session button flips between a track's pads
   and the arranger; Shift + a double click of Session goes there from anywhere.
3. A held clip and the wheel: it moves. Length is a second pad.
4. An empty pad: hold, turn the wheel to pick, let go to lay.
5. Lanes: the first version above, with curves: a ramp between two steps (knob 2 bends it) and the pads as a drawing
   surface.
6. Seconds: readings only.
7. Returns and master: Shift + a click of Session, as today. The arranger takes Shift + a double click.
8. Zoom: 8 bars a pad in to 1/32, the wide levels kept; places finer than a sixteenth are engine work (item 6 above).
9. The playhead over a clip's name: a solid line in front, as drawn.

After the review (Thaddeus Nettle audit, same day; the owner chose):

10. Linked or own: an item with a clip of its own has its first pad tinted halfway to white (never as white as chosen) and a
    folded top-right corner on the screen, whose name makes room for it. Linked items look as before.
11. Two ways to one thing: knob 7 SONG goes, knob 7 is TEMPO. Left / Right, knob 1 START, hold + Left / Right and the
    double click for notes all stay.
12. A step clicked while playing: the jump lands on the project's launch quantize; the step blinks until then.
13. A second click of a chosen track button still brings it back to the arrangement.
14. SONG: WRITE writes only what it covers; later items on a row stay, untouched tracks stay.
15. Names cut to fit, as drawn; the whole name shows in the header when the item is chosen.
16. Bars added or cut on every row: set the loop over them, Shift + wheel press with nothing chosen, ADD BARS or CUT BARS
    (before TIME in that list). Engine work 7.
17. Drawing on the pads: the row picks the quarter of the range, how hard you press the height inside it.

After the review of the build (the owner, 20 December 2026, for beta 26):

18. Record on an audio track's row while Record is on switches Record off. With it off, a press starts recording sound.
19. A held item moved with the wheel, then a second pad before it is let go: the item ends at that pad (or starts there, for a pad
    before it), measured from where it is shown. The move and the new length are one step of undo; Back calls off both.
20. The shortcut works everywhere: with a list, a question or a name open (it closes as Back closes it), on every mixer page
    and in Sampling. Not in Sampling while sound is being recorded.
21. Shift + Step 14 lays the new clip on the step the playhead is in, not between steps.
22. Pasting repeats while Copy is held and ends when Copy is let go. A copy let go before any paste still waits for one pad.
23. Words too long for the screen are made shorter, never smaller: `113-128` without BARS where it does not fit, RELINK CLIP.
    The spoken words stay whole.
24. A lane with more points than lights or dots shows the line's shape from all its points; a step is lit if any point is in it.
25. The page gets the five things only the Move can do (adding and cutting bars, recording notes onto the timeline, a new
    empty clip, bent ramps, minutes and seconds), by a mockup of its own first.

## Not checked

- Nothing has been tried on the unit: not the reach of two fingers on one pad row, nor how well the dim colour of an
  item's later pads is told from its first pad in daylight.
- The cost of drawing a full timeline on the Move is not measured.
- Not designed: copying or inserting bars of every track at once, names for parts of the song, and a tempo that changes.
