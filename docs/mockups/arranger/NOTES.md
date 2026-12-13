# The arranger after the review: notes for the build

Pictures, in this folder at 2x: `01-arrange.png`, `02-arrange-writing.png`, `03-lists.png`, `04-lane-in-lower-view.png`.
Drawn by `render/gen.py` over the page as it draws itself today (800 by 450 dots, made 36 dots taller for the lane
shown); exact positions are in that script, in dots. A lime bar marks what is new; it is mark-up and is not built.

Decided by the owner on 12 Dec 2026 (`docs/reviews/DECISIONS.md`): an item starts as a linked copy of its session
clip and becomes its own when selected, opened and changed; an item entered part way plays from where the song is;
item copy, split and left-edge trim; lane points drawn and moved by hand; the timeline watched while the session is
written to it; items and recorded launches finer than whole bars.
**Approved as drawn by the owner on 12 Dec 2026**, the behaviour marked PROPOSED and the seven answers at the end
included. The builder builds it and brings gaps back as questions.

## 1. Linked items and their own clips (picture 1)

- An item laid down or recorded is **linked**: it plays its session clip, and a change to that clip is heard in
  every item linked to it. It carries the chain sign before its name, in its track's colour.
- **Its own**: the first change made to a linked item's notes, opened from the timeline, makes a copy of the clip
  that belongs to that item alone. The change goes into the copy; the session clip and the other items are as they
  were. The sign goes. The page says "SUB 2 ON THE TIMELINE IS NOW ITS OWN CLIP." It is one step of undo with the
  change that caused it. In the picture SUB 2 is its own; every other item is linked.
- Choosing or opening an item changes nothing by itself. Only a change does.
- MAKE IT ITS OWN in the item's right-click does the same without a change.
- An item's own clip keeps the name it had, can be renamed, and is not in any session slot. Deleting the item
  deletes it; undo brings both back. A copy or a split of an own item has a clip of its own too.
- PROPOSED: with an item chosen, the lower panel's corner reads the item's name and LINKED or OWN where it reads
  "SYNTH CLIP 1" today.

## 2. An item entered part way (no picture)

An item plays its clip from where the song is: the clip is counted from the item's start, so a start or a loop in
the middle of an item is heard as that part of the clip. A clip shorter than its item goes round inside it, counted
from the item's start.

## 3. Finer than whole bars (picture 1)

- **GRID**, at the right end of the ruler, over it: BAR, HALF BAR, BEAT, 1/8, 1/16. A new project is at BAR.
  Laying, moving, trimming, splitting, the loop, the playhead's click and a lane's points all land on the grid.
- **− and +** beside it: a bar's width, 12, 24 (today's), 48 or 96 dots. The ruler numbers every bar it has room
  for; from 48 dots a bar it marks the beats.
- The session written to the timeline keeps each launch where it happened, to the sixteenth, whatever GRID says.
  In the picture BEAT FILL begins half way through bar 10.

## 4. Copy, split and the left edge (pictures 1 and 3)

- An item's right-click: ITS NOTES, COPY, DUPLICATE, SPLIT HERE, MAKE IT ITS OWN (a linked item only), DELETE.
- COPY remembers the item; the page's copy key does the same for the chosen item. PASTE HERE, in the right-click of
  an empty place and by the paste key at the playhead on the chosen track, lays it there, trimming what it covers
  as laying an item does today. A linked item's copy is linked.
- DUPLICATE lays a copy straight after the item.
- SPLIT HERE cuts the item in two at the grid line nearest the pointer. Nothing heard changes.
- **The left edge** is a handle like the right one (white under the pointer in picture 1). Dragging it moves the
  item's start and leaves what is heard at every bar as it was: the clip stays counted from where the item began
  before the trim. So an item holds a start within its clip; a split's second half holds one too.

## 5. Lanes: drawn by hand, folded, resized, and in the lower view (pictures 1, 3 and 4)

Asked for by the owner on 12 Dec 2026 after the first drawing: lanes edited in the lower view with the clip; lanes
collapsed and shown in the arrange; lanes resized vertically.

- **Fold.** The track list is 14 dots wider (122) for an arrow on every track after S. It points down while the
  track's lanes show and right while they are folded away; a click folds or shows them. It is a block of the track's
  colour when the track has any lane point, so a folded lane is not forgotten. Unfolding a track that shows no lane
  shows LEVEL. Its right-click is the list of the five lanes, LEVEL, PAN, SEND A, SEND B, MUTE, each marked when it
  is shown. Folding hides lanes; it deletes nothing and they still play.
- **Height.** A lane's lower edge is a handle (white, as the mixer's): a drag sets that lane's height, 18 dots
  (today's) to 72; a double click returns it to 18. In the pictures LEVEL has been dragged to 36. The heights and
  what is folded are kept with the project.
- **By hand, in the arrange.** A click on an empty place in a lane puts a point there, on the grid in time, at the
  pointer's height in value. A drag moves a point, in time between its neighbours and in value. The point under the
  pointer is in a white box and the Info box reads its value and place. A double click, the Delete key, or DELETE
  THE POINT in its right-click takes it out. MUTE's points are on or off only.
- **In the lower view (picture 4).** With an item chosen on the timeline and the CLIP tab open, a lower lane's list
  gains the track's five timeline lanes after its own (TL LEVEL, TL PAN, TL SEND A, TL SEND B, TL MUTE). Chosen,
  that lane shows the timeline's lane over the item's bars, bar numbers along its top, and is worked on with the
  same clicks and drags as in the arrange. It is the same lane: a point put in one place is in the other. Under the
  list the column says whose bars they are. With a session clip open and no item chosen, the list has no TL lanes.
- Each change is a step of undo. CLEAR THE LANE and CLEAR ALL ITS LANES stay.

## 6. Watching the session being written (picture 2)

- With the session being written to the timeline, ARRANGE can be opened and the writing goes on: the session still
  drives the tracks. Today opening it ends the writing and hands the tracks to the timeline.
- The playhead is red, items grow behind it as they are written, the timeline follows it, and the corner reads
  WRITING with a red square where it reads the loop.
- PROPOSED: while writing, the timeline is for looking: items and lanes cannot be edited, and a click on one says
  why. Ending the writing there (its button in the top bar) hands the tracks to the timeline, as opening it does
  today.

## Answered by the owner, 12 Dec 2026

1. Own clips: the aim is as many as there are items, 64 a track. The builder reports what an own clip costs in the
   engine before it is built, and brings back a limit if that cannot be had.
2. An own item has a way back: LINK IT TO ITS CLIP AGAIN in its right-click, which throws its own clip away. Undo
   brings it back.
3. GRID and the zoom sit over the ruler's right end.
4. The left edge keeps what is heard at every bar.
5. The Move: none of this is designed for the Move and it is not built there from this. A later mock-up.
6. In the lower view, with an item chosen, the notes show the item's whole length: the clip's first round as
   today, its later rounds drawn dim, so the notes and the TL lane line up bar for bar. Picture 4 shows one bar of
   notes over four bars of lane and is wrong in this.
7. A lower lane has the same handle on its lower edge and can be resized.
