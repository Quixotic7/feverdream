# Sixth review before beta 18: the work of 7c43240..3d12b29

Three independent readers (the clip engine; the FM-1 and the Move's controls; the page) read the range without building
or running anything. Line numbers are those of commit `3d12b29`. The fifth read has no file of its own: its lists are
audits 349-360 and 370-379 in `docs/M0-AUDIT.md`.

Certainty: CHECKED = the design session read the cited lines too and agrees. READ = a reader followed the path end to
end. PLAUSIBLE = one link of the path was not followed: prove it with a test before changing anything.

Verdict: **not ready.** The recording slot (365), the clip move (369), the pad sound files (382) and the FM-1 round
(370-379) each brought faults of their own. Nothing was found wrong on the Move's own buttons.

## What holds

- `make check` on `3d12b29`, a still tree, run by the design session: EXIT 0, all passed, 1971 ok rows, the sound as
  recorded. `make bench`: the busiest scene's p99 is 3.3 % of a block, the longest block 233 of 2902 us, none over 70 %.
  Twelve backed-up projects all read (ten with the known notes: the returns' DELAY and REVERB, CHORUS's mix). The first
  review's A1 run in the simulator: the return's DELAY is untouched.
- The Move's own Record: RECORD 0/1, `q_play(0)` and `q_process` are unchanged when no REC_CLIP or RECORD 2 was sent.
- Saved projects: no saved struct changed; older projects load as before.
- The audio thread: no allocation, nothing read mid-change.
- CLIP_HOLD, CLIP_PUT and CLIP_MOVE check track, strip, slot and kind before any change; every refusal of the four new
  commands comes before any push or write (but see Q11c).
- The Move's own controls (`core/ctl.c`): every new clearing of `C.mix_from` sits on a line that also shuts the mixer; a
  mixer opened from Session Mode still closes back to its clips by Back and by Shift + step 12. No side effect found for
  a Move with no FM-1.
- The page: cut, LENGTH and the loop marks use the shown track or return; no drag state left stuck apart from S1; the
  rename and search fields keep the clip keys out; `ownFollow` (367) clears and keeps the link rightly.

## The engine: recording and clips (Q)

The recording code has the most faults, from two causes: the recording slot is a bare index (`RN[t].c1`) that nothing
else keeps in step, and the bar count is taken from the player's `t0`, which a launch overwrites.

**Q1. CHECKED. A new clip's recording ended by a launch or stop on its track is cut to 1 bar.** `core/seq.c` 1656-1661
(`rn_bars` counts from `Q.tr[t].t0`), 326-336 (`start_head` sets `t0` on every launch), 1735-1740. Three bars recorded,
then another clip launched, a scene, STOP ALL or the track stopped: `len` 16, `pages` 1. Variant: a second REC_CLIP on
the same track overwrites `RN[t]`; the first clip is never cut.
*Rule:* the bars of a recording are counted from the tick the recording clip itself began, kept with the recording, never
from the player's `t0`. A recording ended by anything is cut to the bars it had begun. A second REC_CLIP on a track that
is recording ends the first at once, cut to its bars, then starts the new one.

**Q2. CHECKED (no row command touches `RN`). A scene row inserted, deleted or pasted during a recording makes the engine
cut or wipe another clip.** `core/cmd.c` 1171-1192, 1377-1416; `core/seq.c` 1735-1740. The clips and the player shift,
`RN[t].c1` does not; the next chunk ends the recording on the slot's new tenant: its length is overwritten, or it is
wiped (`m_clip_init`), outside the undo journal.
*Rule:* the recording is tied to its clip, not to an index. Every command that moves, replaces or removes clips (the row
commands, TRACK_COPY, TRACK_TYPE, BAKE, UNDO and REDO, CLIP_MOVE, CLIP_OP, CLIP_PUT, CLIP_COPY) either takes the
recording with its clip or ends it at once, rightly cut, before it acts. Nothing but the recording clip is ever cut or
emptied by a recording's end. List which commands follow and which end it.

**Q3. READ. A recording ended before it began empties the slot but leaves its launch waiting.** `core/seq.c` 1662-1673,
1724-1733; `core/cmd.c` 1520-1531. At the bar the playing clip stops and the head sits on an empty slot.
*Rule:* with the slot emptied its wait is withdrawn and what was playing plays on; the chosen clip is one the track's
rule for a chosen clip allows. A REC_CLIP sent while a RECORD 2 end waits is refused, with words on the page ("A
RECORDING IS ENDING AT THE BAR.").

**Q4. READ, narrow. A project made or opened during a count-in leaves `RN[]` alive into the next project.**
`core/seq.c` 520-523, `core/cmd.c` 331-341. The new project's clip c of track t is wiped, or grown a bar per bar.
*Rule:* `halt` forgets every recording, whatever the clock is doing.

**Q5. READ. RECORD a=2 with the clock stopped does not end Record.** `core/cmd.c` 1521-1525; `core/seq.c` 1686-1696.
*Rule:* with the clock stopped it ends Record at once, as `cmd.def` says; in a count-in the count is called off.

**Q6. READ. Undo and REC_CLIP.** (a) UNDO while the recording runs takes back REC_CLIP's own step: the slot is unused
and unnamed while it goes on recording and sounding. (b) REC_CLIP, called off, then REC_CLIP on the same slot pushes no
step, so the next undo takes back an unrelated edit.
*Rule:* an undo or redo that reaches the recording clip ends the recording first. REC_CLIP always leaves its own step.

**Q7. READ. Undo of a move within a track or return does not put the chosen clip back.** `core/cmd.c` 4294-4299,
2479-2487. The chosen clip is left on the emptied slot.
*Rule:* undo and redo take the chosen clip with the move, as they take the player and the wait (380).

**Q8. CHECKED. A playing clip moved to another track replaces a waiting launch with a stop.** `core/cmd.c` 4310-4313.
*Rule:* the track stops only if nothing else waits on it; another clip's wait is kept.

**Q9. READ. Two more wrong bar counts.** (a) REC_CLIP on an empty slot the head already runs on, ended before the bar:
up to 16 pages of silence kept. (b) LAUNCH AT set to once or beat: Record ends mid-bar of the clip.
*Rule:* as Q1, and "the next bar" of a recording's end is the recording clip's own bar line.

**Q10. READ. The undo history's limit splits a move's joined steps.** `core/model.c` 2417-2430 (`u_room` evicts `U[0]`
alone; `NUNDO` 12, a move takes 2 or 3). The bottom undo then restores half a move.
*Rule:* joined steps leave the history together.

**Q11. The held clip.** (a) READ: CLIP_PUT carries locks through the source track as it is at paste time: a device
swapped since the cut loses its locks on another track, and keeps locks naming a dead device on the same track. *Rule:*
a lock naming a device the destination does not hold is not pasted, and is counted in "n LOCKS DID NOT FIT". (b)
PLAUSIBLE: AUDIO_REC may record over the sound of a held audio clip. *Rule:* a held clip's sound is in use. (c) READ:
PROJECT_LOAD of a bad file calls `halt()` before refusing: the held clip is forgotten and a recording ended, though the
reply says nothing changed. *Rule:* a refused load changes nothing; if the check cannot come before `halt`, report.

**Q12. Lower.** (a) READ: REC_CLIP accepts slots 16 to 79 (an own clip's). *Rule:* refused. (b) READ: REC_CLIP wipes a
used but silent clip (its name, length, launch settings). *Rule:* refused. (c) PLAUSIBLE: `rn_after` (`core/seq.c` 1754)
grows `len` to 256 whatever `la` is. *Rule:* the same limit as CLIP_SPAN. (d) PLAUSIBLE: `apply()` holds a clip-sized
local (`core/cmd.c` 4230, 4266) and re-enters itself. *Rule:* as the file's other temporaries; say the frame size before
and after. (e) PLAUSIBLE: a move pushes three journal steps on or under the audio path: measure it in the bench, report.
(f) READ: the engine's own cut and growth never mark the project for saving. *Rule:* they do.

**Tests to add (engine):** a launch ending a recording; RECORD 2 with the clock stopped and in a count-in; the wait
withdrawn; a move onto a recording slot; lock counts of a cross-track move; redo of items and `src`; the chosen clip
after undo; a move at the history's limit.

## The FM-1 (R)

All of these need an FM-1 linked; none is reachable without one.

**R1. CHECKED. LFO pressed in the FX view indexes strip -1.** `core/fm1.c` 1618-1623, `go()` 442-461. In FX
`fm1_sx() >= 0` always (`bus_show`); `go(TRACK)` puts the Move back on a track, then `sx_box_show(-1, ..)` writes
`C.sxsel[-1]` (that is `C.sxin[2]`) and `C.sxin[-1]` (that is `C.sview`): the Move is thrown among the returns. New.
*Rule:* ask who is shown after `go()`, as ENV does. List every other use of `fm1_sx()` reachable in the FX view.

**R2. CHECKED. The refusal words of 378 never reach the Move's voice.** `core/ctl.c` 9668-9673; `plat/move/voice.c`
299-303. A text with a colon is a value; the next event clears it, the next value replaces it, in the same poll.
*Rule:* a refusal is always spoken. The test asks what the voice keeps, not the queue.

**R3. CHECKED. PRESETS in the FX view says a return's name and changes nothing.** `core/fm1.c` 1647-1657.
*Rule:* 379's walk of RETURN A, RETURN B, MASTER is for the views that show a return as a track (TRACK, STEPS, KEYS,
TRANSPORT, BROWSE). In FX, MIX and SESSION, PRESETS and SELECT do what they did before 379 (this is R8's SELECT too).

**R4. READ. The link dropping while FX is shown.** `core/fm1.c` 1113-1117. The Move is not put back as leaving FX puts
it, `C.mix_from` is not cleared, and after relinking the first button out of FX writes a stale snapshot over the Move.
*Rule:* a dropped link leaves FX as its button would, then forgets the snapshot.

**R5. READ, older. A device key held across a view change stays held.** `core/fm1.c` 1420-1479, 1281-1289.
*Rule:* a view change lets go of a held device key; its later release does nothing.

**R6. READ. GLO + white key 12.** `core/fm1.c` 1205-1206. `note_mode()` runs before the Move's Shift + step.
*Rule:* GLO + a white key is the Move's Shift + step in the Move's present state: no `note_mode()` before it.

**R7. PLAUSIBLE, older. A step a white key holds stays held when a list opens other than through BROWSE.**
*Rule:* any list opened from the FM-1 lets go of held steps first, as BROWSE does (372).

**R8. READ. The MIX view among the returns.** SELECT now walks the returns (see R3); the rest (K1-K4, B1-B8, SESSION's
black keys act on the tracks) is the known gap and stays.

**R9. READ. SELECT on a tracks' mixer page walks off the low end onto the clips' page and cannot walk back.**
`core/fm1.c` 649-662. *Rule:* SELECT stops at the first half of the first tracks' mixer page. ALGORITHM on a mixer page
does not touch `C.indev`.

**R10. READ. A white key's release can call `note_mode()`.** `core/fm1.c` 1512 into 1205.
*Rule:* a release never calls `note_mode()`.

**Tests to add (FM-1):** LFO and ENV from FX; what the voice keeps after a refusal; F6's "back as it was" for the mode
and page; F1's block ends where it began; 379 on a strip's mixer page, in Session Mode, and in FX, MIX, KEYS; a black
key across a view change; a held step with a list opened; the link dropped in FX.

## The page (S)

**S1. CHECKED. Escape during a clip drag does not hold.** `web/js/main.js` 17434, `clipCarry` 3960. Escape clears
`carry`, the press lives on, the next pointer move carries the clip again and the let-go moves it.
*Rule:* after Escape nothing is carried again in that press.

**S2. CHECKED. 382 hands out a kept sound file by its bare name.** `samplesFollow` 2011-2029 (`nameOf` drops folder,
extension and the hash). A place with no kept file gets any kept or set-aside file of the same name: two different
KICK.wav, and a reload or EXPORT WITH ITS SOUNDS carries the wrong sound.
*Rule:* a kept file belongs to the exact reference the project names it by. A place gets a file only when it is that
file. Prove first what identity a kept file carries today, and report if it carries none.

**S3. CHECKED. A key pressed during a loop-mark or LENGTH drag splits the undo.** keydown 17403 calls `gest.begin()`
first. Shift pressed part-way (the end mark's own fine step) leaves two steps.
*Rule:* one press to let-go is one step of undo whatever keys or other pointers go down meanwhile.

**S4. READ, older. Delete after an undo deletes a timeline item or point not shown as chosen.** 17437-17438.
*Rule:* Delete takes only what is drawn as chosen; the "chosen last" mark is dropped when its thing is gone.

**S5. READ. With a return shown, dragging the hidden track's chosen clip closes the return.** `clipDrop` 3970,
`selSync` 543, `select` 507. *Rule:* a change of a hidden track's chosen clip never changes what is shown.

**S6. READ. Record on a second empty slot while the first records: the page says an end that has not happened.**
`recordClip` 2210, `recordEnd` 2225. *Rule:* what the page says and draws of a recording comes from the engine's own
state of each slot. On another track both record, and each end is said when it happens. On the same track the first is
ended (Q1) and said so truly.

**S7. READ. Files set aside (382) are released only by a new or opened project.** 2003-2029; CLEAN UNUSED leaves them.
*Rule:* CLEAN UNUSED releases them too. They never reach a saved project or an export (holds today).

**S8. PLAUSIBLE. EDIT > CUT THE CLIP with an item's own clip chosen empties the clip under its item.** `editMenu` 3212.
*Rule:* the row is for a session clip; with an own clip chosen it is not offered.

**S9. PLAUSIBLE. "n LOCKS DID NOT FIT" can be counted wrongly, or a drop's words lost.** `landSay`/`landWatch`
2729-2745. *Rule:* the count is the engine's own answer; two drops in a second are both said.

**S10. READ / PLAUSIBLE. The clip keys disagree with their sibling routes.** Cmd+C refuses a named empty clip that Cmd+X
cuts (2831, 2721). A paste onto a slot being recorded into is not refused by the page or by CLIP_PUT / CLIP_COPY, where
the drag is. An audio track's clip dragged or pasted to another track is unchecked (prove first).
*Rule:* copy takes what cut takes; a paste is refused wherever a drop is, in the drop's words.

**S11. PLAUSIBLE, older. Cmd+V after the item list's COPY, with a return shown, lays the item on the hidden track.**
`pasteChosen` 2836. *Rule:* an item is never laid on a track that is not shown; refused in words.

**S12. PLAUSIBLE. The first loop-mark drag on a linked timeline item loses the edge hold.** `drawClip` 16287.
*Rule:* the drag follows the item to its own clip, as the chosen note does (362).

**S13. PLAUSIBLE; the missing words READ. Hearing a kit.** `kitWatch` 2560-2580. The 3-second wait is only looked at
when a state message comes; `kitHear.own` is taken before the kit is read; one branch ends the hearing with no words.
*Rule:* the wait runs on its own clock; every end of a hearing has words.

**Tests to change (page):** `smp382` undoes by the real Cmd+Z route; `drag1` moves the pointer after Escape; `loop4` and
`edge368` press a key during a drag; `rec3` records on two tracks; tests leave the undo history and the held clip as
they found them where they can.

## To know, not to build

- The MIX and SESSION views of the FM-1 among the returns act on the tracks (R8).
- `cmdtest` places REC_CLIP last so nothing ends it, and skips CLIP_PUT in its "nothing hidden" pass: say so in the
  audit, add a check where it is cheap.
- The phone layout, the touch handlers and a project replaced in the middle of a drag were not read.
