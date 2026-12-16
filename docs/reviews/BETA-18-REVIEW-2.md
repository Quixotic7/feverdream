# Second review before beta 18: the fixes of 064e0c0..0d07401

15 Dec 2026, the design session. Two readers who had not seen the first review read the fix commits (engine and Move
controls; the page). Nothing was run by them. Line numbers are those of commit `0d07401`. Certainty: READ = the path was
followed end to end; CHECKED = the design session read the cited lines too and agrees; MAYBE = one link not verified (named).

## What holds

- `make check` on the pushed head: all passed, the sound as recorded (run while 301's edits began, so it is repeated on the
  final head).
- No way is left for an effects rack to reach `kitPut`; every reader of `library.kits` filters by `chain`/`kitRack`.
- The save path is sized by `FD_NPINST` everywhere it is read and written; both compile-time checks hold.
- `marks_forget` replaces every whole-table clear; tracks behave as before.
- The rack save outside the audio lock: one lock pair, no early return, the scratch project private, freed once.
- Strip flags: every opener of a track's list clears them, every strip opener sets flag and list in one event; nothing is
  cleared early. Session Mode among the returns misroutes nothing for ordinary tracks.
- `FC_CLIP_COPY`'s lane modes are bounded and zeroed. MIDI in still sounds the track with a return shown.
- Cmd+C / Cmd+V on clips and whole returns refuse across kinds before anything is sent.
- The self-test cannot touch the browser's saved data with or without `?fresh`.

## R: must be fixed before the beta

Each is the first review's disease (a hidden track acted on, or a return's state lost) or a fault the fixes added.

- **R1. The EDIT menu reads the chosen track with a return shown. CHECKED.** `web/js/main.js` 3090 COPY THE CLIP, 3094-3098
  DUPLICATE THE CLIP, 3099 COPY THE TRACK, 3103-3106 the SAVE rows, 3107 LOAD A RACK, 3111 BAKE, 3112 KIND OF TRACK, 3113
  EMPTY THE CLIP, 3114 DOUBLE THE CLIP all use `sel.t`/`sel.c`; 3093 and 3101 go through `pasteChosen` to the return. With
  return A shown, EMPTY THE CLIP empties the hidden track's clip; COPY THE CLIP then PASTE INTO THIS SLOT refuses "A CLIP
  OF A TRACK HOLDS NOTES"; SAVE AS A PRESET with a return's effect chosen saves the hidden track's instrument. Audit 287's
  search covered the key handler only. Wanted: every row asks what is shown, as Cmd+C does; a row a return cannot do is
  not in the list (KIND OF TRACK, BAKE, SAVE THE KIT) and no row names a hidden track.
- **R2. A kit clicked in the browser with a return shown is tried on the hidden kit track. READ.** `kitTryOn` 2473
  (`t = sel.t`, no test of what is shown), `hearChoose` 4945, `kitTryWatch` 2513, `send1` 454, `setPar` 769. PREVIEW on,
  one click: `kitPut` clears that track's `userSamples` and puts the kit on it; a knob of the return then ends the trial as
  kept ("KIT X KEPT ON KIT: IT WAS CHANGED"). Wanted: with a return shown a kit is not tried (words as for a track that is
  not a kit track), and a return's knob is not the kit track's.
- **R3. With a return's step chosen, the chosen track's fader, pan or send writes a lock into the hidden track's clip. READ
  on the page; the engine's handling of the lock not read.** `main.js` 3649, 3657, 774, 14953; `send1` 439;
  `web/js/cmds.js` 82 (`dv === DV_MIX && x.sel.t === t` with `lock.step` = the return's step). Wanted: the lock context
  names its owner; a return's chosen step locks only what is the return's.
- **R4. A scene row deleted while its return's clip plays leaves the return playing. CHECKED. NEW (292).** `core/cmd.c`
  1196-1197: `q_slaunch(t, -1, LAT_ONCE), Q.sx[t].queued = -1;`. With the transport running `q_launch_at` only queues the
  stop (`queued = -2`) and the second half of the line cancels it; `Q.sx[t].clip` stays K and plays the clip that moved
  up. Tracks are stopped outright two lines above. The 292 tests never run the transport. Also: with only `queued == K`
  and another clip playing, a stopped transport stops the playing clip too.
- **R5. A track's change of kind, or a rack loaded on it, voids a return's steps of undo, and tempo's, LAUNCH AT's and
  scene rows'. CHECKED.** `core/model.c` 2631-2640 `u_track_devices_gone`: `U[i].t == t && U[i].c < 0 && U[i].c != -5`.
  Strip steps are kept with `t` = strip 0..2 (-12, -13, -14) and tempo (-7), LAUNCH AT (-8), scene rows (-9) with `t` = 0.
  Track 1 voids return A's and all of the `t` = 0 kinds, track 2 return B's, track 3 the master's. Partly older than beta
  17 (tempo); the returns' part is since.
- **R6. A preset dragged onto the shown return's lane no longer goes into the chosen effect. CHECKED. NEW (297).**
  `browserDrop` 4987 calls `selectStrip(s)`, which sets `seldev = ""` and `scrollX = 0` (3414) before `loadOn`;
  `loadPresetStrip` 2337 then never finds the chosen effect. A second DELAY is added; with four effects it is refused with
  advice a drag cannot follow, and the lane jumps left. Double-click, Enter and LOAD ON still work.

## S: next

- **S1. A return's held step is said only at chain level (B3 half-fixed). READ.** `core/ui.c` 4416 sits after 4385, 4391,
  4402, 4409, which return first when `C.sxin[strip] == 2`: exactly where a value is locked. On the mixer's return page
  the words are "Return A, Delay"; on Session Mode's return page nothing is said (`core/ctl.c` 9390 `C.mode == MODE_NOTE`).
- **S2. A return's modulator preset saves but cannot be loaded on a return (B13 half-fixed). READ.** `loadPresetStrip`
  2335 refuses "RETURN A HOLDS EFFECTS ONLY: LFO IS NOT ONE", untrue of a return now. Design: it loads as on a track, into
  the chosen modulator of that kind or as one more; the refusal words name what a return really cannot hold.
- **S3. Session Mode among the returns: Left and Right move the hidden track. READ.** `core/ctl.c` 8238-8241: `C.trk`
  moves and "Track N, name" is said under a screen of returns.
- **S4. A strip's play head past the last clip. MAYBE** (whether a strip can be left playing its unused clip 16).
  `core/cmd.c` 1130-1133 `row_sindex` by +1: `Q.sx[s].clip` becomes 16; `core/seq.c` 605 indexes `P.sclip[s][p->clip]`
  unmasked: the next strip's clip 1, or past the array for the master. Bound it whether or not it is reached.
- **S5. The Move's scene launch may leave the returns' clips where they were. MAYBE** (which command `scene_launch`,
  `core/ctl.c` 5900, finally sends). The engine's `FC_SCENE` launches the strips' clips of the row; the Move's loop is
  over the eight tracks. Find out by a test; if true it is an R.

## T: lower

- **T1. MAYBE.** `core/cmd.c` 2165, 2180, 2188, 2236, 2275, 2287 push a strip clip's step without touching `g_markhs`;
  an edit that returns the clip to the last marked state makes the next marked edit push no step (B1's residue).
- **T2. MAYBE.** `core/ctl.c` 5507-5515, 7733-7741: the mapping view open on a mixer's return page is not ended when the
  mixer is closed with Shift + step 12 or the wheel leaves the page (`C.mapv`); more reachable since 293.
- **T3. MAYBE.** A step held on a mixer's return page while the mixer is left with Back or Shift + step 12
  (`core/ctl.c` 8166-8168, 5507): no `view_reset`; the held step becomes the track's.
- **T4. MAYBE.** `main.js` 4993 into `loadPreset` 2364: `SQS` is stale between `select()` and the next frame, so a
  modulator preset dropped on a track's column with a return shown counts the return's modulators.
- **T5. MAYBE.** `pasteSteps` 2696, `web/js/view.js` 165: copied steps of a track pasted on a return send `w_noteput`
  with the track's pitches on the strip's address.
- **T6. MAYBE.** `KIT_HEAR_OK` 379, 454, `loadFxRack` 3912, `core/cmd.c` 2375: an effects rack loaded on a track while
  a kit is tried there neither keeps nor ends the trial; the later cancel is refused by the engine but said as done.
- **T7. READ, words.** 4594: after a rename `bsel` is "your kit" + name, the row's key "your effects rack" + name (kit
  racks the same, older). 2730: FORGET lists an effects rack as "RACK" and says "FORGOT YOUR KIT".
- **T8. READ, look.** 14851-14852: no drop mark over a return's or the master's column; over a shown return's lane the
  frame is the hidden track's colour.
- **T9. MAYBE.** 7452-7453: the self-test guard asks for `?fresh` only; on a page served by the Move or the desk host,
  `?fresh&selftest` would send every test's commands to that host's live project. Refuse there too.

## Not re-reported

E1 (a return's effect change on the Move keeps no undo step) and the S1/S2 lights among the returns: in the working tree
as audit 301 when this was written.
