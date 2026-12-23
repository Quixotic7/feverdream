# Fourth review before beta 18: the fixes of dba1cd2..3451cb8

16 Dec 2026, the design session. Two readers who had not seen the earlier reviews read builder 8's fix commits (engine,
Move controls and the FM-1; the page). Nothing was run by them. Line numbers are those of the tree at `3ce83e1`.
Certainty: READ = the path was followed end to end; CHECKED = the design session read the cited lines too and agrees.

## What holds

- `make check` on `3ce83e1`, a still tree: all passed (1856 rows), the sound as recorded and its files unchanged since
  beta 17. The first review's A1 run in the simulator is still fixed. Twelve backed-up projects all read. `make bench`:
  worst scene 4.9 % of a block, none over 70 %.
- Rows (327, 329, 330): insert, delete, undo of each and redo were followed with the row's clip playing, waiting, another
  row waiting above and below, an own clip, and rows 1 and 16: no wait is left on a deleted index.
- The stop-mode scene press (324) and the scene lights (331) in every ordinary case; 338 closed the recording case.
- `sx_unhold` (335): the key-off is sent once, only when a key was down, only for a strip.
- The FM-1's STEPS with a track as lane owner: equivalent to before. No `P.t[]` index can be 8..10.
- `shownFx()` (325): no direct read of `seldev` for a return's effect is left; `sfx0:1` cannot be taken for B's.
- Delete with a track shown, and a return's ordinary cases (326); a slot's RENAME (334); a browser row's mark and drop.

## X: must be fixed before the beta

- **X1. Delete in a large view deletes the whole clip, not the chosen steps. CHECKED. NEW for a return (326); a track's
  was there before.** `web/js/main.js` 15849 (the clip rule: `gridFocus && focusKind === "clip"`) runs before the
  `stepsOn()` rule at 15858, and `gridFocus`/`focusKind` (15628-15629) go by the press's height alone: they do not know
  a large view lies over the session (`drawBig`, `bigKey`). RETURN A shown, EXPAND on its SEQ STEP, a step clicked,
  Delete: "CLIP n OF RETURN A DELETED", every lock gone and the return stopped. The same after a press in the large
  view of an effect. Wanted: a press inside a large view is a press on the device lane (what `stepsOn`'s `|| !!bigKey`
  already says), for a track and a return alike; the test presses in the large view.

## Y: the FM-1 among the returns (328's new ground)

One cause: the FM-1's views now DRAW by the lane owner, but several of its presses still act by the chosen track, or
leave the returns before they act. Wanted for all: one function in `core/fm1.c` that answers "whose is this view now",
asked by the drawing and by every press of that view.

- **Y1. A white key lands in the hidden track's clip while a return's steps are shown. READ. NEW mismatch (328).**
  `core/fm1.c` 1030 (`steps_key` calls `note_mode()`, 316-320) against the display at 1893 and 2525. The Move in
  Session Mode with its knob page on RETURN A: the FM-1 says "RETURN A STEPS" and lights its steps; a white key clicks
  the mode button (`core/ctl.c` 8907-8912), the lane owner becomes the chosen track, and its step is toggled; the Move
  is thrown out of Session Mode. The same with the FM-1 in FX (`bus_show` sets `C.mixer = 1`), first press only.
- **Y2. TRACK view among the returns: F2 + a device key removes the return's effect while naming the track's device.
  READ, there before.** `core/fm1.c` 1065-1077, then `core/ctl.c` 7982-7984 and `sx_press` 7573-7584. Lesser, same
  root: F1 + device key copies the return's effect; ALGORITHM and a held device key + SELECT walk the return's chain;
  K1-K4 turn the return's values under the track's device name.
- **Y3. B11 held + a white key with a kit behind a return picks the hidden kit's pad. READ. NEW mismatch (328).**
  `core/fm1.c` 1231 (`P.t[C.trk].type == TY_KIT`) against 2320 and 2575 (`lo_kit(c_lo())`).
- **Y4. A black key held across a switch to the returns leaves its note sounding. READ. NEW (328).** `core/fm1.c`
  1194-1198: the return branch returns before `pad_off(k)`; the white keys have the guard (1259).
- **Y5. Look. READ.** `core/fm1.c` 1921-1934, 652, 848: a return's lane picture still draws VEL bars, and a refused
  NOTES knob still switches the picture to pitch; 1573, 2219: TRANSPORT's SWING edits the return's clip under the
  chosen track's chip.

## Z: lower

- **Z1. The transport stopped in the middle of a held step leaves a return's modulators' key held. READ, there before;
  335 fixed the clip's stop only.** `core/seq.c` 550-568 (`q_play(0)`) never calls `sx_unhold`; the envelope sits at
  sustain until the next Play. The 335 test stops the clip, never the transport.
- **Z2. A second kit clicked after a refused take-off. READ, 332 half-fixed.** `main.js` 2487 (`kitTryOn` calls
  `kitTryUndo()` with no `kitBack`), 2491, 1855-1856: the engine refuses to take kit A off, the page puts kit B on
  over it; Escape then says "HAS ITS OWN PADS AGAIN" with kit A's pads on.
- **Z3. READ, rare.** `main.js` 2506-2507 with `remote.js` 22, 46-48: `kitBack` is set after the answer when the
  engine is out of reach; any command's refusal clears it (1855).
- **Z4. Look. READ. NEW (336).** `main.js` 15242-15247 with `dropTrack` 5037: a return's effect dragged along its own
  lane is framed in the hidden track's colour (before: the return's).
- **Z5. READ. NEW order (326).** `main.js` 15850 before 15859: in the arrange view, with a lane point chosen earlier,
  Delete takes the point, not the effect whose title was pressed last. A title press clears `selArr`, not `selPt`.
- **Z6. READ, low. NEW (333).** `main.js` 3326-3327, 3803: `rowsWanted` counts returns' rows with the MST columns
  hidden, and TAKE EMPTY ROWS AWAY says done while a return's chosen empty slot keeps them.
- **Z7. Tests (337).** `v456` leaves `ui.bopen`/`ui.bcat` changed; `u23` ends with an unconditional empty of return
  A's clip and leaves return A stopped; `v4Said` passes if nothing is said; `v6NamesSlot` enters no name.
- **Z8. To know, from 338.** With Record on, the chosen track's head on any empty clip counts as playing that row,
  for the scene lights too. And from 335: a lock-only step inside a long held step now lets the key go at that step.
