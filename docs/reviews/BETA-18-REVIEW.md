# Review before beta 18 (15 December 2026)

What was reviewed: everything since the tag `beta-17` up to commit `064e0c0` (audits 187 to 283, about 16,000 changed
lines). Three independent readers took the engine, the Move's controls and the page; the design session ran the
checks and confirmed the worst findings. Line numbers are those of `064e0c0`.

Verdict: **not ready**. The checks pass, and the findings below are faults the checks do not reach.

How sure each finding is:

- **RUN**: reproduced by running it.
- **READ**: confirmed by the design session reading the code path.
- **READER**: a reader's finding, confirmed by that reader reading the path end to end, not checked again.
- **MAYBE**: a reader thinks it plausible; not confirmed.

## What passed

- `make check` on `064e0c0`: exit 0, "all passed"; the reference sound (`tests/golden`) is unchanged since beta 17
  and still plays as recorded.
- The owner's project files from before beta 17 and before audit 187 are all read by the current engine
  (`fd-check`): the old return DELAY and REVERB are read and written back as the chain's kinds (types 48 and 49
  become 40 and 41), which `fd-check` reports as "left out" though nothing is lost.
- Privacy check over the whole change: no hits. The QA report and the builders' handoff are not tracked.
- `make bench` on the development computer: the worst scene's p99 is 3.8% of a block.
- Readers found nothing in: array sizes for a strip's address (engine and Move), the audio path of `core/fx.c` and
  `core/seq.c`, `plat/net/serve.c`, crashes on old or malformed files, the library's merge and save paths (no
  overwrite between a kit, a kit rack and an effects rack of one name; no write to the factory library), text
  fitting the Move's screen, the undo kinds -11 to -14.

## Not measured, not checked

- Block time on the Move itself with the returns' sequencers playing (`make bench-move`).
- Speech on the device for audits 280 to 283; loading an effects rack with the Move's own buttons on the device.
- The readers ran nothing. Areas they did not reach are listed at the end.

## A. Blockers

A1. **RUN. Move: a track's effect list acts on a return.** `core/ctl.c` 5454 (Shift + step 7 opens `OV_FX`), with
`ov_open` 3049-3050 and 4665: `C.fx_sx` stays set after a return's list is left with Back; only `wheel_press` (7933)
clears it. Steps: among the returns, Shift + press on return A's effect (its options list), Back, Shift + Note (the
tracks), a track with an effect, wheel on that effect, Shift + step 7, pick a kind. Result in the simulator: the
track's DRIVE stays, return A's DELAY becomes LOFI ("LOFI IN ITS PLACE"). The same stale state reaches the FM-1's
device list (`c_fm1_dev_list` 9467, 9474, 9476): `lib_open` loads a preset into the return, and `ov_open(OV_MOD)`
with a stale `C.mod_sx` (set at 7447, cleared only at 4709) adds a modulator to the return.

A2. **READ. Engine: a save drops the returns' and the master's modulators.** `core/store.c` 245-246 (`write_head`):
`fd_inst in[16]; r_list(p, -1, in, 16)`. The project's own list can hold 37 devices now (2 returns' first places,
the master, 10 further places, 24 modulators; `core/registry.c` 42-62) and `put()` drops what is past `max`, in the
order returns, master, further places, then modulators by strip: the master's modulators go first. The same writer
feeds `st_to_text` and the deltas, so a page never sees them either.

A3. **READ. Page: an effects rack in the browser is treated as a kit.** `web/js/main.js` 4753: the row carries
`kit: () => k`. With a kit track chosen and PREVIEW on, one click runs `kitTryOn` then `kitPut(k, t, false)` (2415),
which deletes every `userSamples` entry of the track and calls `keepSamples()`, while the engine (`core/cmd.c` 2004)
replaces the track's effects; it says "HEARING YOUR KIT X". With a return shown and a kit track behind it the click
previews on the hidden track, the double click loads on the return, and `w_kittryback` no longer undoes the first.
On any other track every click says "CHOOSE A KIT TRACK TO HEAR IT THERE".

A4. **READ. Page: an effects rack's LOAD ON row loads it as a kit.** `web/js/main.js` 4580 (`keptMenu`): every
`kind === "kit"` row calls `loadKit(one, sel.t, ...)`. With a return shown the row reads "LOAD ON RETURN A" and
loads on the hidden track. For an effects rack it never calls `loadFxRack`: on a synth, sampler or audio track it
asks CONVERT, and on yes `kitPut` clears that track's `userSamples`.

A5. **READ. Page: Cmd+C and Cmd+V ignore the return shown.** `web/js/main.js` 2685-2708. Copy: `copyClip(sel.t,
sel.c)` or `copyTrack(sel.t)`, the hidden track's. Paste of a clip: `cb.kind === "clip"` is tested before the
return, so `w_clipcopy(cb.t, cb.c, sel.t, sel.c)` overwrites the hidden track's slot. Paste of a track:
`pasteTrack(sel.t)` makes the hidden track a copy. Paste of a return: always answers "A RETURN IS COPIED OVER THE
OTHER RETURN ONLY".

A6. **READER. Page: a MIDI note writes into the hidden track's clip.** `web/js/main.js` 2806, 12080, 12176 (`onMidi`,
`handDown`, `stepKey`). The computer's keys are blocked with a return shown (about 15393); MIDI in is not. With
return A shown and step 5 chosen, a key on a MIDI keyboard sends `w_noteput` on the hidden track's clip at step 5.

A7. **READER. Move: in Session Mode among the returns, gestures act on the hidden track.**
- `core/ctl.c` 5384 with `tool_apply` 3321: Shift + step 16 and a tool changes the hidden track's clip. 5380: Shift +
  step 15 doubles the return's loop and says the track's clip length.
- 5791-5794 (`mix_step_down`): in the mixer's second bank, Mute held + the step under column 1 mutes track 1, not
  return A (`mix_step_up` checks the bank, `mix_step_down` does not).
- MAYBE: among the returns in Session Mode the step buttons mute, solo, arm and stop tracks 1 to 8 while the pads
  and screen show the returns; a knob touch at `SP_CLIP` (9074-9076) chooses a hidden track; Delete + Play (8803)
  clears the hidden track's clip.

## B. Next tier

B1. **READ (the cause) / READER (the effect). Engine: undo skips a step on a return's clip.** `core/cmd.c` 187-195:
`g_markhs` is never cleared (`g_markh` is, after `FC_UNDO` at 2336 and on project open at 1700, 1713). Page edits on
a strip's address: lock step 1, lock step 2, undo, lock step 3: nothing is pushed, the next undo loses two edits and
redo puts back a stale state. Also the first edit after a project is opened has no undo step.

B2. **READER. Engine: the returns' clips do not move with scene rows.** `core/cmd.c` 1355-1356 (`FC_SCENE`) against
the row operations 1083-1300: `rowsnap` holds `clip[FD_NT]` only; `row_open` and `row_index` never touch `sclip`,
`ssel` or `Q.sx`. Insert a scene above row 3: the tracks' clips shift, the returns' stay.

B3. **READER. Move: a held step on a return is not said.** `core/ctl.c` 9305 (`say_view` is inside the
`c_lo() < FD_NT` guard) and `core/ui.c` 4411 (`ui_words`' `c_sview` branch returns before the held-step words at
about 4485). The screen changes to STEP n and nothing is spoken.

B4. **MAYBE. App: saving a return's rack on the Move may stall the sound.** `core/store.c` 766-770
(`fx_rack_text`) called from `core/app.c` 750-751: `malloc(sizeof(fd_project))`, `m_project_init` and
`m_track_init` while `g_mu` is held; `fd_audio` waits on that lock (`app.c` 405). Not measured.

B5. **READER. Move: macro mapping from the mixer's return page does nothing.** `core/ctl.c` 6822, 7828, 9077,
`core/leds.c` 562, `core/ui.c` 4330-4348: mapping can be entered from a mixer strip page, but the turn, the touch
and next-source need `MODE_NOTE && !C.mixer`, and `ui_draw` returns `draw_session` before `draw_map`. The voice says
"Mapping", the screen does not change, the knob moves the effect's own value, the first Back is swallowed.

B6. **READER. Move: a return's held step + knob is refused by the hidden track's state.** `core/ctl.c` 6694 with
`c_macs()` 1052 (reads `C.dev[C.trk]`): with the hidden track's wheel on MACROS, a return's lock is refused "Macros
take no step locks". MAYBE, same shape: 6678 and 6686 (`c_ev_own(C.trk)`, `c_arp_front(C.trk)`) send knobs 1 and 2
to the hidden track's EVIL GENIUS or ARP step.

B7. **READER. Move: a held return button draws a track's popup.** `core/ui.c` 4325-4328:
`track_pop(s, C.bank * 4 + i)`. Hold return B's button 300 ms: TRACK 2's popup.

B8. **READER. Move: "held by" names the hidden track's macro.** `core/ui.c` 2739, 2744; `core/ctl.c` 844
(`m_mac_name(T(), g_heldby)`), 9133 (`c_mac_said(g.track, ...)`). A return's macro index, the track's name and
position.

B9. **READER. Engine: lane play modes are not carried with a copied clip's locks.** `core/cmd.c` 4083-4095
(`FC_CLIP_COPY`): only `cl->l[]` goes through `r_lock_carry`; `cl->lm[]` still names the source's ids (`m_sx_copy`,
`core/model.c` 1183-1188, does remap it). A recorded glide copied to another track or return plays as step locks.

B10. **READER. Page: "smm" is not cleared when absent from the head.** `web/js/model.js` 16 (`applyDelta`);
`core/store.c` 285-301 writes "smm" only while a strip has a mapping. Take a return's macro mapping away: the row
still shows and `setPar` refuses the knob ("MACRO 1 HOLDS TIME") until a full snapshot. (`sclips` and `ssel` have
this fix.)

B11. **READER. Page: View > DEVICES and View > ROUTES leave the return's state.** `web/js/main.js` 3163, 3165:
`showMaster = false` without `lockNone()`, `seldev = ""`, `strip = -1`. With a return's step 5 chosen, the next
knob turned writes a lock on step 5 of the track's clip.

B12. **READER. Page: an action on the chosen track's own column goes to the return shown.** `web/js/main.js` about
3747-3748 (`trackMenu` PASTE OVER IT) and 5113-5118 with 2538 (a browser drop, `loadOn`): both test `t === sel.t`
then `showMaster && strip >= 0`. MAYBE, same handler: `padRects` and `layRects` are stale while a return is drawn.

B13. **READER. Page: a return's modulator saved as a preset saves the hidden track's.** `web/js/main.js` 1112
(`modSlotMenu` SAVE AS A PRESET) and about 1222 (a modulator dragged to the browser): `savePresetAsk(96 + i)` reads
`model.tracks[sel.t]`.

## C. Lower

C1. READER. `core/cmd.c` 3035 (`FC_PARAM_SET`): a strip modulator's value calls `touch_track(t)`, not
`touch_project()`; pages keep the old value until the head is touched.

C2. MAYBE. `core/model.c` 975-978, 1054: `m_dw_convert`'s scratch statics (`g_dwt`, `g_ndwt`, `g_dwr`) are shared by
the audio thread (`cmd.c` 1693), the control thread (`fx_rack_text`) and the parse outside the lock.

C3. MAYBE. `core/fx.c` 2659 with `core/model.c` 936-972 (`dw_ret`): an outside device (kind >= `IN_N`) on a return's
first place in an old project now also passes its input; `dw_ret` compensates only the engine's own kinds.

C4. MAYBE. `core/registry.c` 74-76 (`r_list`, strip branch): `if (n) o[n - 1].blob = ...` runs even when `put()`
added nothing; the `t < 0` branch checks the id first. Same function, 69-78: `static smix[2]` filled in two
statements.

C5. MAYBE. `core/ctl.c` 7365 (`sx_turn`, `pl = C.sxsel[s] - 1`) and the same index in `draw_strip`: inside a
return's modulator that an undo removed, the effect branch runs with `pl` up to 18 (`C.sxpg` is `[3][4]`).
`chain_fix` (661-678) repairs tracks only.

C6. READER. `core/leds.c` 562, 609: a return's mapping view's lights read the hidden track's `C.indev[t]`.

C7. READER. `core/ui.c` 2680: the LANES step label lacks the `c_lo() < FD_NT` guard `ctl.c` 7019 has; a return's
banner shows the hidden kit's pad name.

C8. MAYBE. `core/ctl.c` 8764-8766 (Shift + Note): the switch does not clear `C.step[]`, `C.loop_latch` or
`C.fx_sx`, does not check `C.sampling` or `C.grab`, and sets `C.ov = OV_NONE` without `OV_LAYOUT`'s restore. A step
held on a track through the switch becomes the return's.

C9. READER. `web/js/main.js` 3396 (`selectStrip`): `lockNone()` runs only when the strip changes, not when another
clip of the same strip is chosen.

C10. MAYBE. `web/js/main.js` 664 against 14900 and 1163-1167: a faulted frame ("PART OF THE SCREEN COULD NOT BE
DRAWN") when the lane owner changes with MODULATORS open; the same race existed between two tracks.

C11. MAYBE. `web/js/main.js` 14902-14904: the return's SEQ row is swapped into `ui.seqKind` and a `keep()` stores
it; after a reload the track's SEQ row comes back as the return's.

C12. READER. `web/js/main.js` 4967 (`dropTrack`): `x < 8 * CW ? ... : -1`: a browser item dropped on a return's or
the master's column does nothing and says nothing.

C13. Minor, Move: `sx_press`' modulator delete (about 7429) lands the mark on MACROS, not the neighbour. `core/fm1.c`
648, 1842: the FM-1 uses `c_held_steps` with `c_trk_clip()` (MAYBE). Copy released on a Session strip page never
arms `C.cb_armed`.

C14. `fdSelfTest.strips()` without `?fresh` saves, replaces and deletes an effects rack named "ST FX" in the
owner's library and edits the project.

## D. By design, to be said in the beta's notes

D1. Mute locks are removed (the owner: "Mutes should only be available as an arranger lane"). `core/store.c`
1598-1615 drops them at load and `core/fx.c` 1701, 1726 no longer plays them: a beta 17 project that muted steps by
lock sounds those steps.

## Not reached by the readers

- Engine: `core/view.c`, `core/dsp.c`, `core/cross.c` beyond offsets, `core/meter.c`; `st_delta_text`,
  `write_clip`'s body, `retire_refs` and `place_pack` with effects racks; the track branch of `FC_TRACK_COPY`,
  `fd_cmd_prepare`, `FC_PROJECT`, `rm_park` after a rack load on a strip, capture and record;
  `m_tool_span`, `m_fn_*`, `m_clip_double` on strip clips; the real `sizeof(fd_project)`.
- Move: `chain_fix` and `sel_sync` repair of strip state beyond C5; `c_proj_done`'s reset of `sview`, `sxin`,
  `strk`, `cb_armed`, `fx_sx`; pixel layout of `draw_map`, `draw_modz`, `draw_macros_of`; EQ 8 on strips; the rack
  library paths end to end (`lib_open_fx`, `lib_save_fx`, `c_lib_done`).
- Page: the "used" bit of a named, empty strip clip; `PARAM_SET` for a strip modulator with Record armed; old
  projects whose return holds the legacy delay, reverb or chorus in `stripPlaces`; a page newer than the engine on
  the Move (188 against 212 floats of telemetry, unknown commands); the sign of the MIX id in "smm" maps
  (`===` against `>>> 0`); `seqGen` and `seqCard` on a strip; `drawLaneEd`; the arrangement with a return shown;
  the phone layout.
