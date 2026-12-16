# The page's clips: drag, cut and paste, recording's end, length and loop

From the owner's testing of the page, 16 December. Four items, in the owner's words, each followed by what the code does today
(read, not run; line numbers are `web/js/main.js` at `e3c5c78` unless a file is named) and the rule to build. Calls marked
**(design)** are the design session's and open to the owner's change; everything else is the owner's.

The four are independent. Each is its own audit with a test that starts from the ordinary case. The page only, unless a rule
says the engine. The Move's own buttons are not changed by this spec.

## 1. A clip dragged to another slot

> "you should be able to click a clip and drag it to a different slot just like in Ableton."

**Today.** A slot's hit has `click`, `dbl` and `menu` and no `drag` (track slots 3634-3636, a return's 3481-3482), so a press that
moves does nothing at all. No clip move exists anywhere: the page has COPY and PASTE HERE (`clipMenu` 3845, `w_clipcopy`), and
the engine has `CLIP_COPY` (`core/cmd.c` 4142) and `CLIP_OP` 0, each its own undo step.

**Rule.**
1. A press on a slot that holds a clip, moved more than the drag distance (2 dots with a mouse, 8 with a finger), carries the
   clip. A press that does not move still chooses the slot. The play button on the slot is not a handle: a press there is a
   press on the button, as today.
2. While carried: the tag at the pointer is the clip's name; the slot under the pointer, and only that slot, is framed in the
   carried clip's track colour. No column is framed.
3. Let go on another slot: the clip **moves** there. The slot it left is empty. It is one undo step: one Cmd+Z puts both slots
   back as they were.
4. Alt held at the let-go: a **copy**; the tag reads "+ " and the name, as a carried pad's does. **(design)**
5. A slot that already holds a clip takes the carried one in its place, as PASTE HERE does today ("replacing what is there").
   **(design)**
6. Another track's slot is allowed wherever PASTE HERE is allowed today, with the same refusals in the same words (a track's
   clip onto a return, and the reverse, refused). Locks that do not fit the other track are dropped and counted in the words,
   as a paste says today.
7. Let go on the slot it came from, outside the slots, or after Escape: nothing changes.
8. A clip that is playing, moved within its own track, plays on without a break from its new slot. Moved to another track, it
   stops on the track it left and does not start on the other. A clip moved onto a slot that is playing: that track plays on,
   now with the new clip, as a paste there does today. **(design)**
9. Not carried: an empty slot, a slot that is recording.
10. Among the returns and the master the same, between their own slots.
11. Words for every change: "CLIP 2 OF BASS MOVED TO SLOT 5." / "… TO SLOT 5 OF LEAD." / "… COPIED TO …", with ", n LOCKS DID
    NOT FIT" where a paste says so. The slot's tip gains "Drag it to another slot to move it; with Alt, to copy it."
12. The session only. The timeline's items move as they do today.

The engine needs a move that is one undo step (the copy and the emptying marked together), and a player that follows a clip
moved within its track.

## 2. Cut, copy and paste of a clip by the keys

> "you also cannot use keyboard shortcuts to cut and paste clips."

**Today.** With a slot chosen, Cmd+C calls `copyChosen` (2730) and Cmd+V `pasteChosen` (2741), which should copy and paste a
clip; Cmd+X cuts steps only and otherwise says "CUTS THE CHOSEN STEPS…" (16266). The clipboard is a pointer to the slot
(`{ kind: "clip", t, c }`, 2648), not a copy: a clip copied and then changed, or deleted, pastes as it is at the paste.

**Rule.**
1. With a slot chosen (the slots last pressed, as Delete's rule): Cmd+X cuts the clip, Cmd+C copies it, Cmd+V pastes onto the
   chosen slot. Ctrl on Windows and Linux, as the page's other shortcuts.
2. Cut: the slot is empty at once, and it is one undo step.
3. What is cut or copied is the clip as it was at that moment. It pastes as often as wanted, and stays the same whatever
   happens to its slot afterwards (changed, deleted, its row deleted). This holds for COPY in the right-click list and in EDIT
   too.
4. The right-click list gains CUT between COPY and PASTE HERE; EDIT gains CUT THE CLIP. **(design)**
5. Paste keeps today's rules and words (replacing what is there; a track's clip refused on a return).
6. First find why the owner could not paste by the keys: do Cmd+C on a clip chosen by a click, click another slot, Cmd+V, as
   the owner does. If that fails today, the cause is part of this audit.
7. Words: "CLIP 2 OF BASS CUT." and the existing words for copy and paste.

The engine needs a place that holds one clip's copy, outside the project and its undo.

## 3. A recording clip's button

> "if I press record button on a clip slot to start recording a clip, that clip that is recording has icon that shows as playing
> and hovering over it gives a stop option, if I click stop it stops and deletes the clip. I would expect it to just like ableton
> when a clip is recording give a play button on hover and pressing it should end recording on next bar and start playing the
> clip."

**Today.** The recording slot draws a filled square, the same picture a playing clip's stop button has (3643, 3652). Its click
(`recordEnd`, 2175) turns Record off and cuts the length **at once**, not at a bar. Nothing in the engine deletes the clip, but
a clip with no notes and no name is drawn as an empty slot (`T.used`, `core/view.c` 64-65; `madeOf` 3823), so a recording ended
before a note landed looks deleted. When the page has lost track of the recording (`recNew` null: Record pressed on the
transport or on the Move, the page loaded again), the slot is an ordinary playing clip whose button stops it. An audio track's
recording already ends at the coming bar and plays on (`rc_stop`, `core/rec.c` 70-85).

**Rule.**
1. A slot that is recording shows the record mark (the round dot of the empty slot's record button, lit), never the stop
   square. Under the pointer its button is a play triangle. **(design: the mark at rest)**
2. A click on it: the recording ends **at the next bar line**, timed by the engine, not by the page; the clip is as long as the
   whole bars recorded; it plays on from that bar line with no gap; Record goes off. Until the bar line the slot blinks as a
   queued clip does. A note clip and an audio clip behave alike.
3. A recorded clip is kept as a clip even when nothing was played: it shows as a clip of the bars it ran, named as a new clip
   is, and plays on, silent. The owner deletes it if it is not wanted. **(design)**
4. Any other way a recording ends keeps today's timing and words (the transport's Record, the clock stopped, another clip
   started), and rule 3 holds for them too.
5. A recording the page did not start itself (the transport's Record, the Move) is shown the same way: whether a slot is
   recording comes from the engine, as an audio track's does, not from a note the page keeps.
6. First reproduce the owner's case and write down what happens today: record, play three notes, click the slot's button;
   record, play nothing, click it.
7. Tip: "Recording into clip 3 of BASS. Click: the recording ends at the next bar and the clip plays on". Words at the click:
   "THE RECORDING ENDS AT THE COMING BAR, AND ITS CLIP PLAYS ON." (the audio recorder's, 2143).

## 4. A clip's length, and its loop on the ruler

> "in the clip editor for seq sequencer you cannot change the length to be less pages. This is probably due to the page system. I
> think in the clip view at the top where the ruler is we should show a start and an end loop point which represents the start and
> end of the loop and matches with the pages. You should be able to easily drag these to change what is looping."

**Today.** A clip has `pages` (how many it has), `la` (the loop's first page) and `len` (the loop's length in steps)
(`core/core.h` 323-327). LENGTH's "-", number and "+" in the CLIP tab (15092-15095) send `w_cliplen`, which sets `len` only;
`m_clip_fit` (`core/model.c` 2164) can raise `pages` and never lowers it; and the page shows the length as the larger of the
loop's end and `pages * 16` (`web/js/view.js` 24). So with 4 pages, "-" makes the loop 48 steps, the number still reads 64, and
the next "-" sends 48 again: stuck. The only control that lowers `pages` is a 2-dot mark at the end of the SEQ's page strip
(13449-13455). The CLIP tab's ruler (15157-15161: page numbers, beat ticks, the playing step) takes no press and shows no loop.

**Rule, the length.**
1. LENGTH is the clip's end. "-" takes a page away, "+" adds one, the number dragged sets it in steps; all three change how
   many pages the clip has, down as well as up, from 1 step to 16 pages.
2. The loop goes with the end when it reached the end before the change (the usual clip: all of it loops). Otherwise the loop
   stays where it is, and is cut back only if the new end is inside it. The loop is never empty and never past the end.
3. Steps on pages taken away are kept, unseen and unheard, and are there again when the pages come back. **(design: nothing is
   deleted by a shorter length)**
4. The same for a return's and the master's clip, and for LOOP LEN's knob where it lowers the loop below a page line: the
   number shown is never stuck.

**Rule, the loop on the ruler.**
5. The CLIP tab's ruler draws the loop: a bar along the ruler from the loop's first step to its last, in the track's colour,
   with a mark at each end. Steps outside the loop are drawn dimmer in the grid below, as hollow pages are in the page strip.
6. The start mark is dragged along the ruler and lands on page lines only (the loop begins on a page).
7. The end mark is dragged along the ruler and lands on page lines; with Shift held, on any step. **(design)**
8. The start never passes the end, and the end never comes before the start: the smallest loop is one step with Shift, one page
   without. The end dragged past the clip's last page makes the clip longer, to 16 pages at most.
9. Each mark is at least 9 dots wide to press, shows the left-right cursor, and has a tip: "The loop's start: page 2. Drag it
   to another page" / "The loop's end: step 48. Drag it; with Shift, by single steps". While a mark is dragged, the Info box
   and the spoken words name the page or step it would land on.
10. The page strip, the step row's end handle and the Move's Loop mode go on working as they do, and all of them and the ruler
    always show the same loop.
11. Words at the let-go: "LOOP: PAGES 2 TO 3." / "LOOP: STEPS 17 TO 44." / "CLIP 2 OF BASS: 3 PAGES."
12. One undo step for each let-go, not one for each step passed on the way.

No engine change is expected: `w_clipspan(t, c, first page, steps, pages)` sets all three.

## Tests
Each rule gets a row in the page's self-tests, made by presses and drags as the owner makes them. Ordinary case first:
a click still chooses a slot; a playing clip's button still stops it; Cmd+X with steps chosen still cuts steps; LENGTH "+" still
adds a page. Then the new case. Then undo. Then the same among the returns where the rule says so.
