# Third review before beta 18: the fixes of 2d049a6..dba1cd2

16 Dec 2026, the design session. Two readers who had not seen the earlier reviews read builder 7's fix commits (engine and
Move controls; the page). Nothing was run by them. Line numbers are those of commit `dba1cd2`. Certainty: READ = the path
was followed end to end; CHECKED = the design session read the cited lines too and agrees; MAYBE = one link not verified.

## What holds

- `make check` on `dba1cd2`, a still tree: all passed, the sound as recorded. The first review's A1 run in the simulator
  is still fixed. Twelve backed-up projects all read; the notes are the designed conversions. `make bench`: worst scene
  6.1 % of a block, none over 70 %.
- 308 `u_of_devices`: every kind of undo step was listed; only -1, -2, -4 and -6 write into a track's devices.
- 314: every index of `P.sclip` by a play head's clip is masked or bounded.
- 311, 312, 315, 316, 317: a track's held step, Left and Right among tracks, a track's mapping view and held steps are
  as before; nothing ends too early.
- 304 with a track shown: every EDIT row acts as before. 306: a track's own values lock on its step as before; a
  return's own effect, level and pan become the return's lock before the owner rule is asked (`send1` 429).
- 305, 318, 319, 321, 323: sound on the page side.

## U: must be fixed before the beta

Each was added by a fix of the second round, or is the one item of the first review still open.

- **U1. Stop mode: scene 1's button says "Scene 1 stops" and launches nothing. CHECKED. NEW (310).** `core/ctl.c`
  6076-6085 with `lo_clip` 8236. Every strip sits on its chosen clip from the start (`q_sx_home`), an empty one too, so
  `lo_clip(lo) == sc` is true for the three strips on row 1 in any project. Play, clips of scene 2 launched, stop mode
  on, scene 1's button: before 310 the scene was launched; now the strips are sent a stop and it is said to stop. A
  second press launches it. Wanted: a lane owner counts as playing the scene only if it has a clip there
  (`lo_has(lo, sc)`), and the test starts from a project that never touched a return's clip.
- **U2. Delete takes out a return's effect after its clip slot was clicked. CHECKED. NEW (309).** `web/js/main.js` 3426
  with the Delete rule at 15688 (`seldev.startsWith("sfx") && ui.tab === 0 && showMaster && strip >= 0`, no test of what
  was last pressed, ahead of every other Delete rule). RETURN A shown, DELAY's title clicked, then one of return A's
  slots, then Delete: DELAY is taken out. Before 309 the slot click cleared `seldev`. A track is protected by 15701
  (`gridFocus && focusKind === "clip" && !sxOn`), which leaves a return's clip with no Delete at all. Wanted, as a
  track: the slots last pressed, Delete deletes the return's chosen clip; the lane last pressed, its chosen effect.
- **U3. EDIT > SAVE AS A PRESET never works with a return or the master shown. CHECKED. NEW (304).** `main.js` 2266
  tests `seldev.startsWith("sfx:")`; the key the page makes is `"sfx" + s + ":" + i` (3553, 3588), e.g. `sfx0:0`. It
  always says "CHOOSE ONE OF RETURN A'S EFFECTS FIRST…". The tests hide it: `edit304` (6601) and `drop309` (6668, 6671)
  set `seldev = "sfx:0"` by hand, a key the page never makes. Wanted: one function that answers "the shown return's
  chosen effect, or -1", used by 2266, 2340, 2647 and 15688; the tests choose the effect by its header.
- **U4. A scene row put in or taken out stops a track that plays one of its own timeline clips. CHECKED. NEW (314).**
  `core/cmd.c` 1124-1135 `row_head` tests only `p->clip >= from`; a head on an own clip (16 and up, the timeline's)
  qualifies, `p->clip + by` is not below `FD_NC`, and `q_stop_now` cuts it; a waiting own clip is set to -1 the same
  way. `row_index` 1140 has the right guard (`< FD_NC`) for the arrangement's items; the head and the wait have not.
  Deleting scene 16 moves a head on own clip 16 to session clip 15. The 314 test sets `Q.tr[0].clip = 15` only.
- **U5. C13 (b), the first review's last open item: the FM-1's STEPS among the returns.** Reproduced by builder 6: the
  view draws the chosen track's clip while a white key puts a step on the return's. Answer (a): it shows and edits the
  return's clip exactly as the Move's steps do. LENGTH and MICRO work on a return; only pitch and velocity are dark and
  refused in the Move's words ("NO NOTE", "NO VELOCITY"). Sites, from the handoff 0c: the 10 reads of `c_trk_clip()` in
  `core/fm1.c`, and `step_turn`, `step_fill`, `chord_turn`, `lane_turn`, `bank_id`, `draw_steps`' title. Also
  `core/fm1.c` 2038 and 2509 (the scene lights, V3).

## V: next

- **V1. Undo of INSERT SCENE leaves a play head on the row taken out. READ, there before.** `core/cmd.c` 1267
  (`u_row_swap` case 2 calls `row_close(q->k)` with no `row_stop`). Insert a scene, choose the empty slot, Record so it
  starts, Undo: the track or return plays the next row's clip from the middle.
- **V2. A row deleted under a playing clip drops a clip of another row that was waiting. READ, there before, kept by
  307's shared stop.** `core/cmd.c` 1206-1207 into `core/seq.c` 631 (`q_stop_now` sets `queued = -1`). The same in
  `row_head` 1127-1134 when a head falls off row 16.
- **V3. The scene buttons' lights do not know the returns' clips the buttons now launch and stop. READ.**
  `core/leds.c` 591-596, `c_scene_playing` `core/ctl.c` 5921-5933, `core/fm1.c` 2038, 2509: the eight tracks only.
- **V4. A kit being heard: "HAS ITS OWN PADS AGAIN" is said while the kit stays on. READ, T6 half-fixed.** `main.js`
  454, 2467-2471 (`kitTryUndo` never reads the reply), 2498-2503; `core/cmd.c` 2400. A rack loaded on a return's column
  during the trial makes the newest undo step the return's, and the take-off is refused. Wanted: the page says what the
  engine answered.
- **V5. EDIT > DUPLICATE THE CLIP on a return can land in a row the grid does not show. READ.** `main.js` 3105-3108
  with `rowsWanted` 3321-3325, which counts the tracks' used slots and `sel.c` only.
- **V6. A return's slot menu > RENAME names the chosen clip at pick time, not the slot right-clicked. MAYBE** (how soon
  `model.ssel` follows `w_sclip`). `main.js` 3825 with 4002-4003. Smaller: the name box from EDIT > NAME THE CLIP has
  no `rowShown` test for a return.

## W: lower

- **W1. MAYBE.** A strip stopped in the middle of a held step may leave its modulators' key held: `core/seq.c` 611
  (`sx_start` sets `SH[s].on = 0`) against 681-682, the only place that sends `mods_key(FD_NT + s, 0, 0)`.
- **W2. READ, rare.** After a row is put in with a return on its unused clip 16 the return plays nothing and its
  chosen clip is what was row 15's (`core/cmd.c` 1129-1133, 1149).
- **W3. READ, look.** `main.js` 15088-15090: a drop mark over a return for a carried thing that cannot be dropped
  there (a return's effect being moved, a MIDI effect, a device carried to the browser).
- **W4. Tests.** `kit305` (6632) leaves return A's level at 0.5 and `ui.bopen`/`ui.bcat` changed; `t456` (6712, 6719)
  sends eight undos whatever it added; no committed row proves a return's own knob, level and pan lock on its chosen
  step (builder 7 checked it by hand on `dba1cd2`).
- **W5. Known difference, not for this beta unless one path is cheap.** The Move's scene launch (`FC_LAUNCH` a=2 per
  lane owner, each clip's own LAUNCH AT, makes the launched clip the chosen one, does not start a stopped clock) and
  the engine's `FC_SCENE` (the project's LAUNCH AT, leaves a strip's `P.ssel`, starts the clock). Report what one path
  would change before changing it.
