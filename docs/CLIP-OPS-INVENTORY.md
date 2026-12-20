# The clip operations: an inventory

What `CLIP_MOVE`, `CLIP_COPY`, `CLIP_PUT` (with `CLIP_HOLD`), a clip's delete (`CLIP_OP` 0) and the scene row commands
(`SCENE_OP`) do in the engine as it is at `43157ba` (beta 18 and the document fixes). Written for refactor phase 0.4
(docs/REFACTOR-SPEC.md); phase 2 is written from it. `tools/cliptest.c` (`make clip-test`) pins what is written here,
right or wrong. Nothing was changed to write it. What looks wrong is under "Questions", each with a check in
`clip-test` whose name begins with its number.

Line numbers are of `43157ba`. A track is 0 to 7; a strip (return A, return B, the master) is `FD_NT + s` at `t`.
`FD_NC` is 16 (the session's slots, which are also the scenes), `FD_NCA` 80 (the session's and 64 own clips of the
timeline). A clip is an `fd_clip` (`core/core.h:323`).

## Common to all of them

- **The gate before the command** (`fd_cmd_apply2`, `core/cmd.c:1196`): the commands that need a track and a clip
  (`NTC`: `CLIP_MOVE`, `CLIP_COPY`, `CLIP_HOLD`, `CLIP_PUT`, `CLIP_OP`) are refused "No such track" when `t` is no track
  and no strip, "No such clip" when `c` is outside `0..FD_NCA-1` (outside `0..FD_NC-1` for a strip). `SCENE_OP` needs
  neither (`N0`).
- **REC_BUSY** (`rec_busy`, `core/cmd.c:417`) refuses none of these commands: its list holds none of them. Each that
  refuses a slot being recorded into does it with words of its own (Q2).
- **A refusal** changes nothing: every refusal below comes before the first write.
- **The kept mark** (`mark`, `core/cmd.c:219`): a clip is kept for undo (`u_push`, a step named `g_name` or "EDIT")
  only when its hash differs from the hash it had when it was last kept (`g_markh`); otherwise, with a name, the newest
  step is renamed (`u_rename`). `marks_forget` clears every mark after an undo, a redo, a scene row command and a project
  opened.
- **Dirty marks** (`g_dirty`, read by `fd_dirty_take`): `touch_clip(t, c)` a clip's bit (a strip's clip marks the
  project's head), `touch_track(t)`, `touch_arr(t)` (the timeline, and an own clip's `used` mark set to whether an item
  plays it), `touch_project()`, `touch_all()`. A command that touched anything moves the revision on.
- **The journal** (`U[]`, `core/model.c:2342`): twelve steps (`NUNDO`). A step with `j` set is joined to the one before
  it: undo and redo take them together. When a step is pushed onto a full journal the oldest step leaves, and the steps
  joined to it leave with it (`u_room`, `core/model.c:2441`): never half a move. A push forgets every step that could be
  redone.

## CLIP_MOVE (127): `core/cmd.c:4487`

`t c` the clip, `a b` the slot it goes to.

**Refusals, in the order they are tested:**

| Words | When |
|---|---|
| No such place to move to | `a` outside `0..FD_NT+2`, `b` outside `0..15`, or `c` outside `0..15` (an own clip is never moved) |
| Clips move between tracks, or between returns and master | one of `t`, `a` is a strip and the other a track. Words of the owner's since audit 490 (Q7): whole |
| That slot holds no clip to move | the clip's `used` is 0 |
| Audio clips go on audio tracks, note clips on the others | one of the two tracks is an audio track and the other is not (since audit 604; until then, either). Between two audio tracks the clip's sound goes with it, and these are refused too: `That track's sixteen sounds are all in use. Empty a clip there`; `That recording is still being put away. Try again in a moment`; `There was no memory to copy that sound`; a paste of a clip held from a track that is no audio track now: `The track that sound was on is no longer an audio track` |
| That slot is being recorded into. Nothing moves to or from it | `q_rec_slot(t) == c` or `q_rec_slot(a) == b`: a `REC_CLIP` recording's slot, **or the playing clip the transport's Record writes into** (Q1). Words of the owner's since audit 490 (Q7): whole |

`a == t && b == c`: taken, nothing done, no step.

**What it writes:**

- the slot it goes to: the whole clip (`clip_into`, `core/cmd.c:315`): `*cl = *src`, `used` 1; across tracks each lock
  and each lane's play mode carried onto the same kind of device there (`r_lock_carry`) or dropped, `nl` and `nlm`
  lowered. `result` is the count of locks dropped (lane modes are not counted).
- the slot it leaves: `m_clip_init` (every field to a new clip's, `used` 0).
- **within its track** (`a == t`):
  - the player `Q.tr[t]` (a strip's `Q.sx[s]`): `clip` and `queued` that were `c` become `b`; its step and start are
    kept: it plays on.
  - the chosen clip `clip_sel` (a strip's `P.ssel[s]`): `c` becomes `b`.
  - the timeline's items `arr[i].clip == c` become `b`; each own clip whose `src` is `c` gets `src = b`.
  - the items and own clips that were on `b` are not changed: they play the moved clip now.
- **to another track** (`a != t`): a launch waiting on `c` is dropped (`queued = -1`); if the track plays `c` and
  nothing else waits, it is stopped at its launch time (`launch_at(t, -1, q_when(t, -1))`). Its `clip_sel`, its items
  and its own clips' `src` still name `c`, which is now empty (Q3, Q6). The track it goes to: nothing but the slot; a
  player on `b` plays the new clip.
- `RN[]`: nothing (a recording's slot is refused).
- **undo records:** a track's: `u_push` of `(a, b)` and of `(t, c)`, the second joined, both named `g_name` or
  "MOVE CLIP", their marks set to the clips as kept. Within the track, if an item or an own clip names `c`, a third
  joined step: the timeline (`u_push_arr`, `c = -10`: items, points and every own clip's `src`). Within the track the
  steps carry the move (`u_mark_move`: track, from, to, the chosen clip before and after). A strip's: two `sx_keep`
  steps, joined.
- **dirty:** `touch_clip` of both slots; within a track `touch_track(t)` if the chosen clip moved, `touch_clip` of each
  own clip whose `src` changed, `touch_arr(t)` if an item did; a strip's chosen clip `touch_project()`.

**Undo and redo:** both clips (and the timeline, when kept) swapped back whole. Within a track, `FC_UNDO`
(`core/cmd.c:2680`) moves the player and a waiting launch from the slot the clip leaves to the one it returns to, with
no restart, and puts back the chosen clip as the move found it (redo: as the move left it), or lets it follow the clip.
Across tracks nothing restarts the track that was stopped. The `used` marks come back with the clips. `touch_all`.

Pinned in `clip-test`: within a track (with the chosen clip, the player and an item), across tracks (with the player),
onto a full slot, onto and from a slot being recorded into, the transport's Record, an audio clip each way and within
its track, locks onto a kit (2 dropped) and onto a synth (none), every refusal, onto itself.

## CLIP_COPY (54): `core/cmd.c:4442`

`t c` the clip, `a b` the slot it goes to. The Move's copy and cut (`core/ctl.c:6043`, cut then `CLIP_OP` 0 on the
source, `:6055`).

**Refusals, in order:**

| Words | When |
|---|---|
| No such place to copy to | `a` outside `0..FD_NT+2`, `b` outside `0..15`, or `t` a strip and `c` outside `0..15` |
| Clips paste between tracks, or between returns and master | one a strip, the other a track. Words of the owner's since audit 490 (Q7): whole |
| Audio clips go on audio tracks, note clips on the others | one of the two tracks is an audio track and the other is not (since audit 604; until then, either). Between two audio tracks the clip's sound goes with it, and these are refused too: `That track's sixteen sounds are all in use. Empty a clip there`; `That recording is still being put away. Try again in a moment`; `There was no memory to copy that sound`; a paste of a clip held from a track that is no audio track now: `The track that sound was on is no longer an audio track` |
| Nothing is copied from or onto a slot being recorded into | `q_rec_clip(t) == c` or `q_rec_clip(a) == b`: a `REC_CLIP` recording only; the transport's Record's clip is copied (Q1) |

`a == t && b == c`: taken, nothing done. A track's own clip (16 and up) may be the source. An empty source is copied:
the slot it goes to becomes an empty clip with `used` 1.

**What it writes:** the slot it goes to, as `CLIP_MOVE`'s `clip_into` (`result`: locks dropped). Nothing else: no
player, no chosen clip, no item, no `RN[]`.
**Undo records:** `mark(a, b)`: one step if that slot changed since it was last kept. A copy that gives the slot what it
holds already is still a step when the slot changed since it was kept (pinned). **Dirty:** `touch_clip(a, b)`.
**Undo and redo:** the slot's clip swapped back whole.

## CLIP_HOLD (125) and CLIP_PUT (126), the keys' copy, cut and paste: `core/cmd.c:4461`, `:4472`

`CLIP_HOLD t c` copies the clip into `g_held` (outside the project and its undo), with `g_held_t` the track it came
from, `g_held_au` whether that was an audio track, and the kind of device of each lock and lane mode as they were then
(`g_held_kl`, `g_held_km`). Refused "No such clip" (`c` outside the track's or strip's clips) and "That slot holds no
clip to copy" (`used` 0). It writes nothing of the project: no step, no dirty mark. A new or opened project forgets it
(`halt`, `g_held_t = -1`).

**CLIP_PUT t c** pastes `g_held` into slot `c` of `t`. **Refusals, in order:**

| Words | When |
|---|---|
| No clip is copied: copy or cut one first | nothing held (`g_held_t < 0`) |
| No such place to paste to | `c` outside `0..15` |
| Clips paste between tracks, or between returns and master | the held clip's track and `t`: one a strip, the other a track. Words of the owner's since audit 490 (Q7): whole |
| Audio clips go on audio tracks, note clips on the others | one of the two tracks is an audio track and the other is not (since audit 604; until then, either). Between two audio tracks the clip's sound goes with it, and these are refused too: `That track's sixteen sounds are all in use. Empty a clip there`; `That recording is still being put away. Try again in a moment`; `There was no memory to copy that sound`; a paste of a clip held from a track that is no audio track now: `The track that sound was on is no longer an audio track` |
| Nothing is pasted onto a slot being recorded into | `q_rec_clip(t) == c` (a `REC_CLIP` recording only, Q1) |

**What it writes:** `mark(t, c)`, then `clip_into(&g_held, g_held_t, t, c, g_held_kl, g_held_km)`: the locks placed by
the kinds kept when held (`r_lock_place`), also onto the same track. `result`: locks dropped. Nothing else.
**Undo, redo, dirty:** as `CLIP_COPY`.

## A clip's delete: CLIP_OP a 0 (52): `core/cmd.c:4417`

The page's delete and cut (`w_clipop`), the Move's cut (`core/ctl.c:6055`). `a` 3 empties the clip and keeps it a clip
(`used` kept); 1 doubles it; 2 puts every note on its step. Any other `a` does nothing but the mark and the dirty mark.

- **Refusals:** none of its own (the gate's "No such track", "No such clip" only). A strip's clip `c` 0 to 15; a track's
  own clip (16 and up) may be deleted.
- **What it writes:** a recording by `REC_CLIP` into that slot ends first (`rec_end_on`: cut to its bars, and Record goes
  off, `q_rec_cut(t, 1)`), then `mark(t, c)`, `touch_clip(t, c)`, `m_clip_init` (`used` 0).
  Nothing else: the player is left on the slot (Q4), `clip_sel` is left on it (Q3), items and own clips' `src` that name
  it stay.
- **Undo and redo:** the clip swapped back whole. The recording that was cut is not resumed.

## Crop to the loop, and the loop into a new clip: CLIP_OP a 4 and 5 (52): `core/cmd_clip.c`, `clip_crop` (audit 532)

- Writes: a 4, clip `c` whole (`m_clip_crop`: the notes, locks and step values in the loop moved to the start, the rest
  taken out; a kit lane under LANES with a length of its own left as it is; `la` 0, `lo` 0, `ceil(len / 16)` pages).
  a 5, empty slot `b` of the same track (or strip) with that result, its name empty (the slot's own, CLIP n), `src` 0;
  the source unchanged. Nothing else: no player, wait, chosen clip or timeline item changes; a playing clip keeps its
  place (`pos` counts from the loop's start).
- Refusals, in order: `No such clip`; (5) `No such place to copy to`; `An audio clip is sound: its loop is not cut out`;
  (5) `That slot holds no clip: there is no loop to copy` (533);
  code 2, `That clip is being recorded. Edit it when the recording ends` (either kind of recording, `rec_rule`; nothing
  ends); `In triplet feel the loop must start on a beat to be cropped`; (5) `That slot holds a clip: the loop goes into
  an empty slot`; (4) `That clip is its loop already: there is nothing to crop`.
- Undo: one step, `CROP CLIP` (clip `c`) or `NEW CLIP FROM LOOP` (slot `b`), unless the sender names it.

## The scene row commands: SCENE_OP (111): `core/cmd.c:1520`, `scene_op`

`a` the row `k`, `b` the operation. The Move's COPY, PASTE and DELETE (`core/ctl.c:6123`); the page's `w_sceneop`.

| b | What | Refusals (in order) |
|---|---|---|
| 0 | COPY: the row's clip on every track and strip, and its name, into `g_rowcb` (outside the project). No step, nothing touched | "No such scene" (`k` outside `0..15` or `b` outside `0..3`) |
| 1 | PASTE OVER IT: `g_rowcb` and row `k` change places (`row_swap_in`) | "No such scene"; "No scene is copied yet" (nothing copied in this process, Q8); "No room to keep it for undo" (no free row snapshot) |
| 2 | INSERT A SCENE: an empty row put in at `k + 1`, the rows below moving down one (`row_open`) | "No such scene"; "Scene 16 is not empty: there is no room to put a scene in" (`k` is 15, or row 16 holds a name, a clip of a track or strip, or an item); "No room to keep it for undo" |
| 3 | DELETE: row `k` taken out, its clips and items with it, the rows below moving up one (`row_take`, `row_close`) | "No such scene"; "No room to keep it for undo" |

**What 1 to 3 write:**

- clips: every track's slot `k` (and the strips', `P.sclip`); for 2 and 3 every slot from `k` down, moved by `memmove`,
  the freed slot `m_clip_init`. Row names `P.scene`.
- `RN[]`: a `REC_CLIP` recording into row `k` ends first, cut (`row_rec_end`); for 2 and 3, `q_rec_shift` moves the
  recording's slot, `was` and `sel0` with their rows, and ends one pushed off the session.
- players (`row_head`): `clip` and `queued` from the row on move with their rows; one pushed past row 16 stops. Row
  `k` going (3, or 2 undone): its player stops at once and a wait on it ends (`row_stop`). A paste (1): a track whose
  playing slot is left empty stops.
- the chosen clip: `clip_sel` and `P.ssel` from the row on move with their rows (`row_index`, `row_sindex`). Then
  `row_chosen`: every track's chosen slot is marked `used`.
- items: `arr[i].clip` from the row on move with their rows; 3 takes out the items of row `k` and keeps them. An own
  clip (16 and up) is no row's and does not move; its `src` is not moved either (Q5).
- **undo records:** a row snapshot `RSN[rs]` (13 of them, one more than the journal) holding the op, the row, and what
  it took away (clips, strips' clips, name, items); one step `u_push_row` (`c = -9`) named "PASTE SCENE",
  "INSERT SCENE" or "DELETE SCENE". When the step leaves the journal its snapshot is freed (`u_gone`, `u_row_drop`).
- `marks_forget`, `touch_all`.

**Undo and redo:** `u_row_swap`: a paste swaps again; an insert closes or opens the row again; a delete gives the row
and its items back (`row_give`) or takes them again. Then `row_chosen` and `marks_forget`. The players, chosen clips and
recording follow the rows again by the same code.

## The journal's limit (pinned)

- a note and eleven steps, then a move: the two oldest steps leave, the move stays whole; undo takes the move in one;
- a move and then eleven steps: the move leaves whole when the twelfth step comes; no undo reaches it after;
- one step, a move, ten steps: depth 12; one more step takes the move's two steps together: depth 11;
- a move within a track that carries an item: three joined steps, which leave together (12 to 10).

## Every other place in `core/` that writes the same fields

From the greps the spec names (`->n =`, `->len`, `loop`, `RN[`, `clip_sel`, the `m_clip_*` helpers), and the clip
copies. Only writes of a clip, a chosen clip or the recording's state are listed; the other hits are not clips.

**Not clips** (`->n =` and `.len`/`->len` of other things): `cross.c:140` (a job), `cmd.c:605` (a pad's layers),
`dsp.c`, `fx.c`, `hscope.c`, `midifx.c` (voices, queues, chords), `seq.c:100,244-297,679,848-854,956,1009,1420` (note
events), `model.c:736-769` (timeline items' `len`), `store.c:2518` (a text buffer). A clip's note count is `nn`, not `n`.

**A clip's shape** (`len`, `la`, `pages`):

| Where | What |
|---|---|
| `model.c:138` | `m_clip_init`: a new clip's (speed 5, 1 page, 16 steps) |
| `model.c:2166-2191` | `m_clip_bound`, `m_clip_fit`: the loop within its 256 steps, pages reaching its end |
| `model.c:2306-2328` | `m_clip_double` |
| `model.c:2938` | undo of a step kept while `REC_CLIP` recorded (`rshape`, 453): the shape as it is now |
| `cmd.c:392-407` | `span_do`, `len_do`: `CLIP_SPAN`, `CLIP_LEN` |
| `cmd.c:563` | an audio recording landed into its clip (`rec_land`) |
| `cmd.c:2470-2485` | `SCLIP` 3 to 9: a strip's clip's length, loop page, locks cleared, doubled |
| `cmd.c:3292` | `PARAM_SET` of the clip's own `CL_LEN` |
| `cmd.c:4295` | `BAKE` |
| `devices.c:2005` | a sequencer's LENGTH value |
| `seq.c:1572` | `q_capture_write`: a capture made a clip |
| `seq.c:1683`, `:1878` | `REC_CLIP`'s clip cut to its bars (`rn_cut`) and grown a bar ahead (`rn_after`) |
| `store.c:1739-1743` | a clip read from a file |

**A clip's locks** (`nl`): `cmd.c:339` (`clip_into`), `cmd.c:2474`, `:2476-2479` (`SCLIP` 7 and 8 clear them), `store.c:1342,1578,1622` (read).

**A whole clip** (copied, cleared or swapped): `cmd.c:320` (`clip_into`), `cmd.c:1336-1433` (the rows), `cmd.c:1720`
(`REC_CLIP` empties its slot), `cmd.c:1830` (`TRACK_CLEAR`), `cmd.c:2447,2451` (a strip's clip copied or cleared by
`SCLIP`), `cmd.c:4424,4432,4524` (`CLIP_OP`, `CLIP_MOVE`), `cmd.c:4788` (`ARR_LAY`: an own clip copied from another track), `model.c:802` (`m_own_copy`),
`model.c:1181` (`m_sx_copy`: a strip copied), `:1740` (`m_project_init`), `model.c:2572` (a strip whole swapped by undo), `model.c:2900-2934`
(undo's swaps), `seq.c:1701` (`REC_CLIP` ended before it began: emptied, `used` as before), `store.c:1720`.

**The chosen clip** (`clip_sel`, a strip's `ssel`):

| Where | What |
|---|---|
| `cmd.c:566` | an audio recording landed (`rec_land`) |
| `cmd.c:581-583` | `launch_at`: a launched clip is chosen |
| `cmd.c:1323`, `:1329` | the rows: follows its row |
| `cmd.c:1590`, `:1613-1615` | `LAUNCH` (the recording's clip; choosing only) |
| `cmd.c:1831` | `TRACK_CLEAR` |
| `cmd.c:2434` | `SCLIP` 2 |
| `cmd.c:2673` | undo of `REC_CLIP`'s own step: the clip chosen before |
| `cmd.c:2692-2695` | undo and redo of a move within a track |
| `cmd.c:3404` | `PARAM_SET` naming a clip chooses it |
| `cmd.c:3338,3379,3398,3446` | `PARAM_SET` gives back the choice it borrowed (a refusal, or the end) |
| `cmd.c:4533-4536` | `CLIP_MOVE` within a track |
| `model.c:1195`, `:2573` | `m_sx_copy`; `sxn_swap` (a strip whole, by undo) |
| `seq.c:1709` | `REC_CLIP` ended before it began: the clip chosen before |
| `store.c:1947`, `:2059` | read from a file |

The surfaces read `clip_sel` (`ctl.c`, `ui.c`, `fm1.c`, `leds.c`, `devices.c`, `app.c`) and choose a clip by command.

**The new-clip recording** (`RN[]`, `core/seq.c:1667`): written only in `seq.c`: `q_rec_new` (`:1727`, by `REC_CLIP`),
`rn_end_at` (`:1694`), `rn_reset` (`:1717`, `q_rec_forget` from `halt`), `q_rec_shift` (`:1746`, by the rows),
`rn_began` (`:1773`), `q_rec_end` (`:1785`), `rn_before` (`:1834`). Ended from outside by `q_rec_cut`: `CLIP_OP`
(`rec_end_on`), the rows (`row_rec_end`), `REC_CLIP` on a second slot, undo reaching the clip (`cmd.c:2662`). (`RN` in
`ctl.c:6563` and `elasti.c` is another array of that name: words.)

**Other `m_clip_*` writers outside the commands above:** `m_clip_fit` in `cmd.c:2485` (`SCLIP`), `:2559,2587`
(`SSTEP`), `:3294` (`PARAM_SET`), `:4310` (`BAKE`), `devices.c:2007` (`dev_set`), `seq.c:1573,1879`; `m_clip_bound` in `cmd.c:401,407` (`span_do`, `len_do`), `:564` (`rec_land`), `store.c:1743`; `m_clip_init` in
`cmd.c:447` (a blank clip to compare with), `seq.c:1701`, `store.c:1720`, `model.c:1740`.

## Questions

Each is pinned as it is by a check in `clip-test` named with its number. None was changed.

1. **The transport's Record: a move refuses its clip, a copy and a paste do not.** `CLIP_MOVE` tests `q_rec_slot`,
   which includes the playing clip the transport's Record writes into; `CLIP_COPY` and `CLIP_PUT` test `q_rec_clip`,
   `REC_CLIP`'s alone (`core/cmd.c:4449` says the copy is meant: A, 392). Is the move's wider refusal meant, and which
   rule goes into phase 2's one place for the recording rules?
2. **The three recorded-slot refusals are not REC_BUSY.** Move, copy and paste refuse a slot being recorded into with
   words of their own, so `fd_cmd_rec_busy` is false for them, and phase 1's code 2 (`FD_E_REC_BUSY`, "REC_BUSY's
   sites") would not reach them: they would answer code 1. Is that what phase 1 means?
3. **A chosen clip left on an empty slot.** A move to another track and a delete leave the track's `clip_sel` on the
   slot they emptied, whose `used` is 0. Elsewhere a chosen clip is always one of the track's clips (`row_chosen`,
   `seq.c:1708`, the file reader). Is this meant?
4. **A deleted clip that plays.** `CLIP_OP` 0 on the playing clip leaves the player on the emptied slot (playing
   nothing); a move to another track stops its track. Should a delete stop it as the move does?
5. **An own clip's session clip after a row is put in or taken out.** The rows move items, players and chosen clips
   with their rows, but not an own clip's `src` (`fd_clip.src`), which LINK IT TO ITS CLIP AGAIN goes back to. After a
   scene is put in above, `src` names the slot above the session clip it was made from. `CLIP_MOVE` within a track does
   move `src`.
6. **A move to another track leaves the items of the clip behind.** The timeline's items and own clips' `src` that name
   the clip stay on the emptied slot of the track it left (within a track they follow it). Is that meant, as for a
   delete?
7. **Three refusals are longer than a reply.** A reply holds 63 characters (`fd_reply.err`). "A slot being recorded
   into is not moved, and nothing is moved onto it" (69) and the two "A clip of a return or the master is moved/pasted
   onto a return or the master, a track's onto a track" (93) arrive cut mid-word. Audit 473 shortened copy's and
   paste's recorded-slot words for this; the move's was left. New words need the owner.
8. **A copied scene outlives its project.** `g_rowcb` is not cleared by `halt`: a scene copied in one project is pasted
   into the next one, made or opened. A held clip is forgotten (`g_held_t = -1`, 366). Is that meant?

## The strips' timelines (audit 515, docs/ARRANGER-STRIPS-SPEC.md 2)

Return A, return B and the master (`t` `FD_NT + s`) have timelines as a track has (`P.stl[s]`, an `fd_tline`; a
track's is `fd_track.tl`, the same fields): 64 items, lanes of 512 points, their view; and own clips 16 to 79
(`P.sclip[s][16..79]`). `m_tl(p, t)` and `m_tclips(p, t)` give either kind's.

- A strip's clip `c` is now 0 to 79 for the gate (`NTC`), as a track's; `CLIP_MOVE`, `CLIP_COPY`, `CLIP_HOLD`
  and `CLIP_PUT` still take a strip's session clips only (their own checks, unchanged).
- `CLIP_MOVE` of a strip's clip to another strip, and `CLIP_OP` 0 of a strip's session clip: the owner's answer 6 as
  a track's (`tl_hold_of`, `tl_let_go`): the items that play it become one own clip holding its notes and locks,
  `src` 255, and own clips that named it `src` 255. Within its strip, its items and own clips follow it. The steps
  of undo: the strip's two clips (`sx_keep`), its timeline (`u_push_arr`, `c -10`, `t` `FD_NT + s`) and the own
  clip's slot (`sx_keep`), one group. Answers 3 (the chosen clip) and 4 (the player stops) stay a track's alone.
- `CLIP_OP` 0 of a strip's own clip that items play: emptied, kept a clip (the owner's choice b), as a track's.
- The scene rows (`SCENE_OP` 1 to 3): a strip's items and own clips' `src` follow its rows as a track's
  (`row_tl`); a row taken out takes the strips' items of it with it, and its undo gives them back; a row pasted
  that leaves a slot empty under a strip's items keeps it a clip (F1).
- `ARR_LAY` and `ARR_PUT` refuse an empty session slot, "No such clip, or no length", before anything changes (the
  design session's answer 5), a track's and a strip's. `ARR_LAY` with `pad`: a track's clip onto a strip, or a
  strip's onto a track, refused "Clips paste between tracks, or between returns and master"; a strip's onto another
  strip, a clip of the strip's own with its locks carried as `CLIP_PUT` carries them (answer 1). A copy from
  another row has `src` 255, so LINK is refused for it (answer 6).
- `ARR_EDIT` 8: the item moved to track or strip `pad` from sixteenth `d`, by `ARR_LAY`'s rules and refusals, and
  taken off its row; one group of undo (answer 3).
- A refused `ARR_EDIT` 3 or 4 no longer makes its own clip first (the split's and the length's refusals now come
  before it): before, the refusal left the own clip marked used (found by clip-fuzz).
