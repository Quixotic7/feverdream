# Refactor, phases 0 to 3b: the spec

The owner's decision of 16 December 2026: **contracts first**. Phases 0, 1 and 2 of the refactor plan come before beta 19's
items. The plan, and the two reviews it was merged from, are in the design session's architecture map
(`docs/architecture-map.html`, the section "Refactor plan"). This document is what the builders build from. The owner approved it, words included, on 16 December 2026.

Baseline: `engine-rework` at `43157ba` (beta 18 and the document fixes).

## Rules for every builder

- **No behaviour changes** except those this spec names. A player hears and sees what beta 18 does, apart from the changes
  listed under "What changes for a player".
- **Build to this spec.** Any gap in behaviour, wording, speech, message layout or file names: stop and ask the design
  session. Do not decide it.
- Each step lands only when `make check` exits 0 on a still tree, `make golden` matches, and the page self-tests pass
  (`?fresh&vol=0&selftest`). A test that fails before the change and passes after it goes with every change that fixes
  something.
- One audit entry in `docs/M0-AUDIT.md` per step, as before.
- Commits and pushes on your own branch only. Merging into `engine-rework` needs the owner's word. After the merge, one
  read across all branches together.
- The Move: check what runs before launching; never `FD_FORCE=1`; back up first; tests silent and only on PROJECT_2; end
  every `--test` with `scripts/deploy.sh --leave`, and confirm the log shows no "test hook: on". `deploy.sh` has no
  `--help`: any unknown option deploys.
- Do not run the page's preview server while `make check` runs (host-test needs port 7741).
- Before committing: grep new text for `quixotic|gmail|/Users/|/private/tmp`.
- QA finding F1 (the Move's network exposure) was held through these phases; it was taken up after them, in beta 21 and beta 23 (audits 569, 597, 599).

## Phase 0: safety net and inventory

Two builders, in parallel.

### Builder E (engine): 0.1 one file list, 0.4 inventory

**0.1 One list of the engine's files.**
- New file `core/engine.list`: the 31 files of today's `ENGINE_SRC` (`Makefile`), one path a line, in today's order.
- `Makefile`: `ENGINE_SRC := $(shell cat core/engine.list)`.
- `web/build.mjs`: read the same file instead of its own list.
- Done when: `make web` gives an `fd.wasm` that passes `make web-test` and the self-tests; `make check` exits 0; the two
  old lists are gone.

**0.4 Inventory of the clip operations, and tests that pin them.**
- Write `docs/CLIP-OPS-INVENTORY.md`. For each of `CLIP_MOVE`, `CLIP_COPY`, `CLIP_PUT` (paste), clip delete and the scene
  row commands, list:
  - what it writes: which `fd_clip` fields, which slots, timeline items (`items`), players and queued launches in `Q`, the
    new-clip recording state (`RN[]`), the chosen clip (`clip_sel`), undo records (`U[]`), dirty marks;
  - every refusal it can give, with its words and the condition;
  - what undo and redo restore;
  - every other place in `core/` that writes the same fields (grep `->n =`, `->len`, `loop`, `RN[`, `clip_sel`, and the
    `m_clip_*` helpers).
- New test program `tools/cliptest.c`, added to `make check` as `clip-test`. It pins today's behaviour, right or wrong:
  - move within a track, across tracks, onto a full slot, onto the slot being recorded into (REC_BUSY), an audio clip
    across tracks (refused), a clip with locks onto a track whose devices differ (the lock-drop count);
  - copy and paste the same cases;
  - each followed by undo, then redo, comparing the project to its state before and after;
  - the history limit: 12 steps, with a joined move at the edge.
- If something looks wrong, **do not fix it**: write it in the inventory under "Questions" with a test that shows it.
- Done when: the inventory covers every listed command; `clip-test` passes on the unchanged engine.

### Builder M (Move and release): 0.2 tests before a release, 0.3 the lock meter

**0.2 Tests before a release.**
- `.github/workflows/release.yml`, job `build`: after "The page (make web)" and before "make package", add a step
  "The checks (make check)" that runs `make check`. If it fails, it runs `make check` once more; a second failure fails
  the job.
- Done when: a push of a test tag to a fork, or `act`, or a careful reading if neither is available, shows the step runs
  before packaging. Do not push a `beta-*` tag to `origin`.

**0.3 Meter the lock on the Move.**
- In `core/app.c`, time how long the control thread holds `g_mu`, with `CLOCK_MONOTONIC`, in three kinds:
  - `step`: `fd_ui_step`'s hold;
  - `draw`: `fd_frame`'s hold (screen and LEDs);
  - `fm1`: `fd_fm1`'s hold (its events and its 240x240 draw);
  - `other`: every other taking by the control thread (toasts, applying a recording or a grab, the save copy, a project
    switch).
- One hold is one unbroken taking: where a function gives the lock back in the middle (`fd_ctl_cmd`'s heavy path,
  `fd_frame`'s pictures), each part is timed on its own and the longest is kept. Both of `fd_frame`'s holds are `draw`.
- Keep, for each kind, the longest hold in the current second and the longest since launch. Also count, per second, the
  audio blocks that came late (the existing late test in `plat/move/plat_move.c`, more than 2,902 + 400 µs). The audio
  thread adds each late block to `g_late` as it happens (single writer), instead of every 10 s; the 10 s log line stays.
- Nothing is measured or written on the audio thread except incrementing the existing late count.
- Report them:
  - in a new file `/dev/shm/fd-lock` (test hook on), written whenever `fd-state` is, two lines: `lock step=<µs>
    draw=<µs> fm1=<µs> other=<µs> late=<n>` for the last whole second, then `lockmax step=<µs> draw=<µs> fm1=<µs>
    other=<µs>` since launch. `fd-state` itself is not changed: six readers (`scripts/unit.sh`, `web/move-check.mjs`,
    `move-soak.mjs`, `move-lofi.mjs`, `move-voice.mjs`, `june-knobs-move.mjs`) split it on spaces into one map, and a
    second line or a second `late=` would break them. `scripts/deploy.sh` removes `fd-lock` where it removes `fd-state`;
  - in the log, once a minute, the same two lines, only when any value changed;
  - in SAVE REPORT's file, after `"host"`: `"lockmax": {"step": <µs>, "draw": <µs>, "fm1": <µs>, "other": <µs>}`,
    numbers.
- `fd-sim` and `fd-host` build the meter too; `make check` must still exit 0.
- A test in `tools/locktest.c`: a draw that takes known time shows up in `draw`.
- **The run on the Move** (after the code is merged and installed by the owner's word):
  1. Check what runs on the Move; back up; PROJECT_2; `scripts/deploy.sh --test 0`.
  2. Play `tests/smoke.txt` through `scripts/unit.sh`, then 60 seconds idle, then 60 seconds of knob turns on a device
     page, then the same with the FM-1 linked (the owner turns it on: ask, and wait).
  3. Read `fd-lock` each phase; write the numbers into the audit entry.
  4. `scripts/deploy.sh --leave`; the log shows no "test hook: on".
- Done when: the audit entry has the four phases' numbers. Phase 4 of the plan is decided from them by the owner.

### Builder M: 0.5 the project list read outside the lock

Added on 17 December 2026 at the owner's word ("Yes, fix it"). This one step is a behaviour fix: the audio thread no
longer waits for a disk read.

- Today `fd_proj_page(0, ...)` (`core/app.c`), called on the server thread when a page asks for the Move's projects,
  holds `g_mu` while `st_project_list` reads the projects folder (`opendir`, `readdir`, `stat` for each project).
- After: the folder is read with the lock not held. The lock is held only to copy what the control thread changes:
  the open project's name, `g_pj` and `C.proj_ask`. Anything `st_project_list` reads that the control thread writes
  (such as the open project's name) is copied under the lock first and passed in, or read after under the lock: no
  torn read.
- The JSON a page receives (message 139) is the same, byte for byte, for the same folder and state.
- A test that fails before and passes after: the folder is not read while `g_mu` is held (for example, a check that
  another thread can take `g_mu` while the list is being read).
- Audit 483. `make check`, `make golden` and `make bench` as for 0.3.

### Builder M: 0.6 the Move's Projects screen read outside the lock

Added on 17 December 2026 at the owner's word ("Yes, approve all"). The same fix as 0.5, for the Move's own Projects
list: `core/ctl.c` calls `st_project_list` inside `fd_ui_step`'s hold, so the control thread reads the projects folder
from disk while holding `g_mu`. After: the folder is read with the lock not held (for example in `app.c`, before
`fd_ui_step` takes the lock, when the list is asked for), and the list the screen shows, its words and its order are
the same. A test that fails before and passes after, as 0.5's. Audit 484. Same gates.

## Phase 1: every command gets an answer

Two builders, in parallel, after phase 0 is merged. The formats below are fixed so neither waits for the other.

### The interaction table

| Situation | Today | After phase 1 |
|---|---|---|
| A paste is refused while another paste waits | the first waiting paste's words are dropped (audit 445) | the refused paste's own entry is dropped, by its id |
| A paste lands | its words come after up to 1,050 ms, judged by comparing the clip | its words come when its answer arrives and the page's copy has reached the answer's revision |
| A paste lands but its clip looks unchanged | said after 1 s "as it is, no count" | said from the answer; the lock count from the answer's `result` where the command gives one |
| REC_BUSY | recognised by its words (`cmd.c:371`, `main.js:1887`) | recognised by code 2 |
| "The kit stays on" | recognised by its words (`main.js:1891`) | recognised by code 3 |
| A project opened or made new at the Move | reaches the page as a whole snapshot, like an undo (audit 449) | the snapshot carries a new epoch; the page treats it as a replaced project |
| A page left open across an update of the Move | undefined | the hello's `proto` differs: the page says it must be reloaded and sends nothing |
| A command while the link is down | refused locally with words | the same words, as an answer with code 4 |

### The answer (both builders)

Every command posted by the page gets exactly one answer.

- **Id.** The page gives each command an `id`, a counter from 1 that wraps at 2^32. The worklet and `RemotePort` put it
  in the record's `seq` (bytes 4 to 7) instead of their own counters. The engine already returns `seq` in `fd_reply`.
- **Codes**, a new `enum` in `core/cmd.h`, beside the words:

| Code | Name | When |
|---|---|---|
| 0 | `FD_OK` | done |
| 1 | `FD_E_REFUSED` | refused; the words say why (every refusal not below) |
| 2 | `FD_E_REC_BUSY` | a clip or slot is being recorded into: `REC_BUSY`'s four sites and the three recorded-slot refusals of move, copy and paste (`CLIP_MOVE`, `CLIP_COPY`, `CLIP_PUT`), each keeping its own words |
| 3 | `FD_E_KIT_STAYS` | "The kit stays on: something was changed after it was put on" |
| 4 | `FD_E_NO_ENGINE` | the page has no engine (link down); made by the page itself |
| 5 | `FD_E_NOT_ANSWERING` | the server could not queue it (`serve.c`'s two "The engine is not answering" sites) |
| 6 | `FD_E_HELD_BY_MACRO` | "A macro holds that value: turn the macro" (`cmd.c`'s two sites), and `m_map_why`'s "A macro reaches the instrument, ..." (`FC_MAP`), which the Move showed the same way (HELD BY / A MACRO): kept as it was; whether a MAP refusal should show that is a question for the owner after phase 1 |
| 7 | `FD_E_NO_ROOM` | `NO_ROOM`, "More than the Move can play at once: take a device out first" (every site that refuses with it) |
| 8 | `FD_E_NOTHING_CAPTURED` | "Nothing was played to capture" (`FC_CAPTURE`) |

Codes 6 to 8 were added on 17 December after the first reading of the combined branch: the Move's `ctl.c` told these three
apart by their first words (`strncmp(R.err, "A macro"|"More than"|"Nothing")`, six places), which "Done when" rules out.

- `fd_reply` becomes, in this order: `uint32_t seq; uint32_t rev; int32_t result; int32_t code; char err[64];`
  (88 bytes, little-endian). Read through `w_reply()`: `seq` at +0, `rev` at +4, `result` at +8, `code` at +12, the
  words at +16 (NUL-ended). `refuse(r, words)` sets code 1; a new `refuse_code(r, code, words)` sets the others.
  The words of every refusal stay exactly as they are.
- `fd_cmd_rec_busy` reads the code, not the words.

### Order of work and branches

- Builder E works on `claude/p1-engine-*`, Builder P on `claude/p1-page-*`, both from `engine-rework` at `eae3c0b`.
- Builder E does the engine's part first (codes, `fd_reply`'s layout, `web.c`, `w_epoch`) and commits it as its own
  step, so `fd.wasm` can be built from it. The design session then tells Builder P, who merges Builder E's branch into
  its own to test the page end to end. Until then Builder P builds against this spec and tests with faked answers.
- Audit numbers: Builder E 488 to 491, Builder P 492 to 495, one a step.
- Builder E also brings the clip inventory's pinned checks in `tools/cliptest.c` in line: Q2's (the three recorded-slot
  refusals now answer code 2) and Q7's (the new words), and nothing else in it.

### Builder E (engine and server)

- `core/cmd.h`, `core/cmd.c`: the codes, `fd_reply.code`, `refuse_code`, REC_BUSY's four sites and the kit's site.
- `plat/web/web.c`: a `w_reply` layout that includes the code; say the byte offsets in a comment and in the audit.
- `plat/net/serve.c`:
  - `PROTO` becomes 4.
  - New message **142 ANSWER**, to the client whose command it was, for every command, done or refused:
    `seq u32, code u16, result i32, rev u32, words` (the rest of the message, UTF-8, empty when done). Little-endian.
  - Message 133 is no longer sent. Its number is not reused.
  - The two local refusals of a command (`refuse_cl` in `send_cmd`) become 142 answers with code 5 and seq of the
    command.
  - A refusal that answers no command (today `refuse_cl` for message 4, "The engine is not answering. The project
    could not be read") becomes a 142 with **seq 0**, code 5 and its words. The page never gives a command id 0, so
    seq 0 means "no command": the page says the words and matches no pending entry.
  - Message 5 (a project file loaded from a page) keeps its 135 reply and sends no 142: it is not a command.
- **Epoch.** A counter `fd_epoch()`, starting at 1 at launch, increased by one each time the project is replaced:
  opened, made new, the demo, a project file loaded from a page (message 5). Undo does not change it.
  - On the Move and `fd-host`: in the hello JSON as `"epoch":N`, and in message 130 (snapshot): today the body is
    the revision (`u32`) then the file's text; after, the revision (`u32`), the epoch (`u32`), then the text. The
    text therefore starts at byte 8 of the body (`remote.js` today slices at 4).
  - In the worklet's engine (`web.c`): `w_epoch()`; the worklet puts it on every `{snapshot}` it posts.
- `core/ctl.c`: where `refused()` tests for REC_BUSY, test the code. Its six other word tests (`refused_say`, the two
  knob turns, CAPTURE's answer, `c_lib_done`) test codes 6, 7 and 8. `c_lib_done` is told the code: `app.c`'s
  `lib_step` passes the refused command's `code` beside its words (0 where the failure is not a command's, a file not
  read or written). What the Move shows and says is unchanged.
- Tests: `tools/cmdtest.c` checks the code of each code-2 and code-3 site; `web/host-test.mjs` (Builder E's) has the
  epoch case: page A opens a project at the server while page B is connected; B receives a snapshot with a higher
  epoch, on raw WebSocket messages.

### Builder P (page)

- `web/js/worklet.js`: take `id` from the message as `seq`. After every `w_cmd`, post
  `{answer: {id, ok, code, result, rev, words}}`, also for quiet commands. One exception: the `PROJECT_LOAD` the worklet runs itself for `{load}` (a file opened, the
  browser's restore) has no page id and is answered by `{loaded}` alone, as message 5 is by 135: no `{answer}` for it. Stop posting `{refused}`. Put `epoch` on every
  `{snapshot}`.
- `web/js/remote.js`: take `id` as `seq` (drop `this.seq`); turn message 142 into the same `{answer}`; read `epoch`
  from the hello and from 130. A command while the link is down gives `{answer: {id, ok: false, code: 4, words: "The
  engine is not connected. Nothing was changed"}}`. If the hello's `proto` is not 4: no command is sent, and the page
  says the words below.
- `web/js/main.js`:
  - `send1` gives each command its id and keeps `pending.set(id, {name, k, ...})`.
  - An answer whose id is 0, or matches no pending command, is not a command's: if refused, its words are said as
    any refusal's are, and no pending entry is touched.
  - The answer handler: refused → say the words as today (upper case, a full stop), drop the pending entry, run what
    today runs for `e.data.refused`, deciding REC_BUSY by code 2 and the kit by code 3.
  - `landSay` keys its entry by the command's id. `landWatch` says an entry's words when its answer is done **and**
    `model.rev` has reached the answer's `rev`; its lock count is worked out as today, from the model. A refused answer
    drops that entry only. The 1,050 ms timer and the "not landed in its second" branch go.
  - Epoch: a snapshot whose epoch differs from the last one seen runs `projectReplaced`'s forgetting part
    (`projectGone`). It forgets: the pending map, `landWaits`, `recNews`, the kit's take-off and try (`kitBack`,
    `kitTry`) without saying anything, and a drag in progress (`drag`, `loopDrag`: dropped, its end not sent); and it
    calls `gest.begin()`, so the next edit is an undo step of its own. Notes held on keys are left alone. A snapshot
    with the same epoch is handled as today.
  - Every snapshot carries the revision it stands at: the worklet puts `rev: w_rev()` on `{snapshot}` beside `epoch`;
    `remote.js` passes on the revision message 130 already carries; `main.js` sets `model.rev` from it, so a waiting
    entry can tell when the copy has reached its answer's revision. No engine change.
  - The kit's take-off is decided by its answer, not by a timer: `kitWatch`'s 3-second "THE ENGINE IS NOT ANSWERING"
    goes. Done: the take-off ends when the copy reaches the answer's revision, as today's `kitGone` test reads it;
    refused with code 3: the kit stays on, as today; refused with code 4 or 5: those words are said, as any refusal's,
    and the take-off ends.
  - `sendBack`, which posts to the port itself, takes its id from the same counter. A message with no id (a node
    client's) is sent with seq 0 and answered with id 0.
  - When the WebSocket closes, `RemotePort` answers every command it sent and has not heard back on with code 4 and
    the link-down words ("The engine is not connected. Nothing was changed"), so no waiting entry waits for ever.
  - A hello whose `proto` is not 4: `RemotePort` gives `{link: "old"}` and never `up`; `main.js` says the approved
    words in place of CONNECTED. Every command then gets `{answer: {ok: false, code: 4, words}}` with the same words in
    sentence case, and they are not said again.
  - The kit's take-off keeps its own command's id: only that id's refused answer ends it; "the kit stays on" is code 3.
  - `web/js/cmds.js` `sender()` reads the words at +16 and also returns `code` and `seq`.
  - `bakeWatch`'s 3-second wait goes too: a bake is decided by its answer, as the kit's take-off is (done and the copy
    at its revision: checked as today; refused: its words said, the wait dropped).
  - Left as they are in phase 1, written down for phase 2: `layFor`'s 2.5 s, `pendingKit`'s and `pendingFit`'s
    `until`. They wait for what the engine reports after a command (a layer's device, the missing sounds, a sound's
    length), not for whether the command landed.
  - The node clients of `RemotePort` read `{answer}` instead of `{refused}`: `web/sounds-test.mjs`,
    `web/move-check.mjs`, `move-lofi.mjs` and `move-soak.mjs` (Builder P's). `web/host-test.mjs` is Builder E's: its
    epoch case speaks raw WebSocket, and its `client()` counts both `{refused}` and a refused `{answer}`.
  - Self-tests: `land445` and the paste tests that fake `{refused}` fake `{answer}` instead. New self-test `answer1`:
    two pastes sent together, the first refused by a faked answer, the second's words still said.
- `web/test.mjs`: every command through the worklet path gets one answer with the right id; REC_BUSY's code is 2.

### Words

| Where | Words | Status |
|---|---|---|
| The page, when the hello's `proto` differs | `THIS PAGE IS OLDER THAN THE ENGINE IT FOUND. RELOAD THE PAGE.` | approved by the owner, 16 December 2026 |

| Engine, `CLIP_MOVE`'s recorded-slot refusal (`cmd.c:4499`) | `That slot is being recorded into. Nothing moves to or from it` | approved by the owner, 17 December 2026 |
| Engine, `CLIP_MOVE`'s return/master refusal (`cmd.c:4493`) | `Clips move between tracks, or between returns and master` | approved by the owner, 17 December 2026 |
| Engine, `CLIP_COPY`'s and `CLIP_PUT`'s return/master refusals (`cmd.c:4446`, `:4478`) | `Clips paste between tracks, or between returns and master` | approved by the owner, 17 December 2026 |

These replace words that were longer than a reply's 63 characters and arrived cut (inventory question 7). Every
other refusal keeps its words. The Move speaks these as it speaks any refusal; any test that matches the old words
follows.

### What changes for a player

- A paste's or a move's words come as soon as the engine has answered and the page shows the result, instead of after
  about a second.
- A refused paste no longer silences another paste's words.
- A project opened at the Move clears what the page was waiting on, as it already does for a project opened in the page.
- A page left open across an update asks to be reloaded.

### Done when

- Every command posted by the page gets exactly one answer, by id, through both the worklet and the WebSocket.
- No code in `core/`, `plat/` or `web/` recognises a refusal by its words.
- No timer decides whether a command landed or was refused (`landWatch`, `kitWatch`, `bakeWatch`).
- Audit 445's and 449's cases have tests that pass.
- `make check` exits 0, `make golden` matches, the self-tests pass, and `make host-test` covers the epoch case.

## The owner's answers to the clip inventory's questions (17 December 2026)

From `docs/CLIP-OPS-INVENTORY.md` (Builder E, audit 480). The owner approved all eight as proposed. Questions 2 and 7
belong to phase 1 (above); the others are phase 2's, and are behaviour changes it makes on purpose.

| Q | Answer |
|---|---|
| 1 | One recording rule: copying **from** a clip being recorded into (by REC_CLIP or the transport's Record) is taken; moving it, or pasting or moving **onto** any slot being recorded into, is refused. |
| 2 | Every recording refusal answers code 2 and keeps its own words (phase 1). |
| 3 | A track's chosen clip is always one of its clips. After a delete, or a move of its chosen clip to another track, the track's chosen clip becomes the nearest clip above the emptied slot, else the nearest below; a track left with no clips is as a track with no clips is today. |
| 4 | Deleting the clip that is playing stops its track, as a move to another track does. |
| 5 | Putting in or taking out a scene row moves an own clip's `src` with its row, as everything else on the row moves. |
| 6 | When a clip moves to another track, or is deleted, the timeline's items and own clips that name it become own clips holding the notes they had, so the song does not change. |
| 7 | The three new words (phase 1). |
| 8 | A copied scene is forgotten when the project is replaced, as a held clip already is. |

## Phase 2: one home for clips, recording and undo

Written on 17 December 2026 from `docs/CLIP-OPS-INVENTORY.md` (audit 480) and the owner's eight answers above, on
`engine-rework` at `f0fb6f0` (phases 0 and 1 merged). Approved by the owner, words included, on 17 December 2026.

What it is for: today a clip's move, copy, paste and delete each keep a clip's slot, its player, its chosen mark, its
timeline items, its recording and its undo in step by code of their own, and the recording rules sit in four places
(`rec_busy`, the three clip refusals, `CLIP_OP`'s `rec_end_on`, the rows' `row_rec_end`). After phase 2 each clip
command checks everything before it changes anything, changes the whole of what it touches as one undo group, and
gives one answer; and the recording rules are one function that every command declares itself against.

### What changes for a player (the owner's answers 1, 3, 4, 5, 6, 8)

| Situation | Today (pinned in `cliptest`) | After phase 2 |
|---|---|---|
| Copy **from** a clip `REC_CLIP` is recording into | refused, "Nothing is copied from or onto a slot being recorded into" | taken: the clip as it is at that moment (Q1) |
| Copy or paste **onto** the playing clip the transport's Record is writing into | taken | refused, code 2, as onto a `REC_CLIP` slot (Q1) |
| Move from or onto either kind of recorded slot | refused (as today) | refused, code 2 (as today) |
| Delete or move to another track of the track's chosen clip | the chosen clip stays on the emptied slot | the chosen clip becomes the nearest clip above, else below; a track with no clip left keeps its chosen slot, marked as a clip, as `row_chosen` does today (Q3) |
| Delete the clip that is playing | the track plays on, on an empty slot | its track stops at its launch time, and a launch waiting on it is dropped, as a move to another track does (Q4) |
| Insert or delete a scene row | an own clip's `src` stays on the old row | it moves with its row, as the row's clips do (Q5) |
| Move a clip to another track, or delete it, while timeline items play it | the items play the empty slot | the items play one new own clip holding the notes the clip had; own clips whose `src` named it keep their notes, their `src` set to none (Q6) |
| LINK IT TO ITS CLIP AGAIN on an own clip whose `src` is none | (cannot happen today) | refused, code 1, with the words below; the page does not offer the row |
| A copied scene, then a project opened or made new | it pastes into the new project | it is forgotten, as a held clip is (Q8) |

Everything else is unchanged: sound, timing, the Move's and FM-1's gestures, the words of every other refusal, saved
projects (an own clip's `src` "none" is written and read as 255).

### Words

| Where | Words | Status |
|---|---|---|
| `CLIP_COPY`'s recorded-slot refusal (was "from or onto") | `Nothing is copied onto a slot being recorded into` (49) | approved by the owner, 17 December 2026 |
| A move or delete that must make an own clip for its items and finds none of the 64 free | `No room on the timeline for its copy: take an own clip out` (58) | approved by the owner, 17 December 2026 |
| LINK IT TO ITS CLIP AGAIN on an own clip with no session clip | `Its session clip is gone: there is nothing to link it to` (56) | approved by the owner, 17 December 2026 |

### Builders and order

Two builders, in parallel, from `engine-rework` at `f0fb6f0`. Audit numbers: Builder E 497 to 501, Builder T 502 to
504.

- **Builder E (engine):** `core/`, `plat/web/web.c` (one export), `tools/cliptest.c`, `tools/cmdtest.c`.
- **Builder T (tests and the page's side):** a new `tools/clipfuzz.c` and its Makefile target, `web/test.mjs`,
  `web/js/cmds.js` (`busyClip`), and in `web/js/main.js` only the LINK row (below).
- Builder T merges Builder E's branch when told, as in phase 1.

### Builder E

**2.1 The recording rules in one place (audit 497).** No behaviour change but Q1.
- `core/cmd.def`: every `FD_CMD` gets a fifth field, its recording class. The X-macro makes a missing one a build
  error, so a new command must declare it. Classes:
  - `RC_NONE`: never refused for a recording (every command not below; their behaviour today);
  - `RC_CLIP`: refused with code 2 when its clip is the one `REC_CLIP` records into (today's `rec_busy` list, with its
    field conditions: `LANE_SET` b ≠ 4, `CAPTURE` a ≠ 1);
  - `RC_SHAPE`: `CLIP_SPAN`, `CLIP_LEN`: refused unless the shape stays as it is (then taken, nothing done);
  - `RC_PARAM`: `PARAM_SET`, with its three sites' conditions as today (a lock on a step of the clip, and the clip's
    own SPEED, FEEL, LENGTH and DIRECTION);
  - `RC_MOVE`, `RC_COPY`, `RC_PUT`: the clip commands, with Q1's rule (source and destination);
  - `RC_ENDS`: ends a `REC_CLIP` recording first, with today's conditions: `CLIP_OP` (any `a`), `SCENE_OP` b 1 and 3
    (b 2 shifts it, as today), `REC_CLIP` on another slot, `UNDO` reaching the clip, and the commands that end it on the
    whole track (`rec_end_on(t, -1)`): `TRACK_CLEAR`, `TRACK_COPY`, `SEQ_TYPE`, `TRACK_TYPE`, `BAKE` and
    `track_keep`'s callers (`KIT_LOAD`, `PRESET_LOAD` and the like). `CLIP_HOLD` is `RC_NONE`: copying from is always
    taken.
- One function, `rec_rule(const fd_cmd *k)` in a new `core/rec_rule.c`, returns allow, refuse (code 2, the
  command's own words), nothing-to-do, or end-first, from the class and `q_rec_clip` / `q_rec_slot`. `rec_busy`, the
  three clip refusals, `rec_end_on` and `row_rec_end` call it instead of testing for themselves. "Being recorded into"
  is `q_rec_slot` (either kind) for `RC_MOVE`, `RC_COPY`'s and `RC_PUT`'s destination; `q_rec_clip` (`REC_CLIP`
  alone) for every other class, as today.
- `plat/web/web.c`: `w_rec_rule()` for the command at `w_cmdbuf()`: 0 allow, 1 refuse, 2 nothing to do, 3 end first.
  It changes nothing.
- The new copy refusal words (table above).
- `cliptest`: Q1's and Q2's pins follow the rule; `cmdtest`: every class has a case.

**2.2 `CLIP_MOVE` as one operation (audit 498).**
- New `core/cmd_clip.c`. `CLIP_MOVE` leaves `apply()` for `clip_move(k, r)`: first it checks every refusal and works
  out the whole write set (both slots, the player and a waiting launch, the chosen clips, items and own clips, the
  undo steps it will need, the free own slot Q6 needs); only then does it write, all of it; then the answer. A refusal
  found after the first write is a fault: none can be.
- **Undo groups.** `u_group_begin(name)` and `u_group_end()` in `core/model.c`: every step pushed between them is one
  group (the first unjoined, the rest joined, as `j` does today). Undo, redo and the journal's limit take a group
  whole, as they do joined steps today. A group holds at most 4 steps; `clip_move` knows its count before writing.
- Q3, Q6 for a move to another track (table above). Q6's items become **one** new own clip (`m_own_copy` of the clip
  before it leaves) that all of them play; with no free own slot, refused before anything changes (the words above).
  An own clip whose `src` named it gets `src` 255.
- Within a track, the move does exactly what it does today.
- Undo of a move to another track, or of a delete, gives the track's chosen clip back as it was before the command;
  redo as the command left it (as `u_mark_move` does within a track).
- Q3 and Q4 are for a track's clips. A return's or the master's clip (`P.ssel`, `Q.sx`) is deleted as today.
- Q6 is for session clips (0 to 15). Deleting an own clip (16 and up) that timeline items play empties its notes and
  keeps it a clip (`used` stays 1, as `CLIP_OP` a 3 does), so the items play an empty clip: the owner's choice (b),
  17 December 2026. An own clip that no item plays is deleted as today.
- Q3 with no clip left: the emptied slot stays chosen and gets `used` 1 again, an empty clip, as `row_chosen` does.
- `cliptest`: Q3's and Q6's pins follow the answers; the journal-limit pins still pass.

**2.3 Copy, paste and delete (audit 499).** `CLIP_COPY`, `CLIP_HOLD`/`CLIP_PUT` and `CLIP_OP` (all its `a`) move to
`cmd_clip.c` the same way. Delete gets Q3, Q4 and Q6. `cliptest`: Q4's pins follow.

**2.4 The rows and the held scene (audit 500).** `SCENE_OP` 2 and 3 move each own clip's `src` with its row (Q5); a
`src` of a row taken out becomes 255. `halt` forgets the copied scene (`g_rowcb.has = 0`, Q8). LINK (`ARR_EDIT` b 7,
the page's `w_arredit`) on an own clip with `src` 255 is refused with the words above; today it would link to slot 16
(`src % FD_NC`). `store.c`: `src` 255 written and read back. `cliptest`: Q5's and Q8's pins follow.

In 2.4 also, from `clip-fuzz`'s finding F1: a session slot that a scene paste (`SCENE_OP` b 1) empties while
timeline items play it stays a clip, empty (`used` 1), as the owner's choice (b) for own clips; the items play an
empty clip. A slot the paste fills with another clip is as today: the items play that clip.

**2.5 Undo and redo made exact (audit 501)**, from `clip-fuzz`'s findings:
- F3: after a clip `REC_CLIP` recorded, UNDO then REDO gives the track's chosen clip back as the recording left it
  (today REDO leaves it at the one chosen before the recording).
- F4: UNDO then REDO of a row put in (`SCENE_OP` b 2), with the chosen clip on that row, gives the project back
  exactly: the chosen clip, and the empty clip `row_chosen` made on that row; also when a `LAUNCH` made an empty clip
  on the inserted row and the chosen clip moved off it before the undo (finding H3).
- H1: a `REC_CLIP` ended before it began leaves the track's player as it was just before the `REC_CLIP`, the wait
  included: a stop or a launch waiting (a move or delete of its playing clip) is not lost, and no player is left on
  an emptied slot with nothing waiting.
- H2: an `UNDO` (or `REDO`) that empties a slot a launch waits on drops that wait, as a move or delete of the clip
  does. If that slot is the track's chosen clip: when it was also the chosen clip before the command undone (answer B),
  it stays chosen and is kept as an empty clip (`used` 1), so the Move shows what it shows today (`tests/sampling.txt`,
  an audio recording undone); otherwise the choice moves as Q3 says (nearest above, else below, else kept as an empty
  clip), as a delete's does (clip-fuzz seed 179).

### Builder T

**2.6 Random sequences (audit 502).** `tools/clipfuzz.c`, target `clip-fuzz` in `make check`, built like `cliptest`.
- From fixed seeds (at least 200, each 60 steps; under 10 s in all), a random sequence of: `REC_CLIP` (start, end at
  the bar, end now), the transport's Record on and off, `LAUNCH`, stop, `CLIP_MOVE`, `CLIP_COPY`, `CLIP_HOLD` and
  `CLIP_PUT`, `CLIP_OP` 0, `SCENE_OP` 0-3, `UNDO`, `REDO`, and time passing (blocks of `q_process`), on the demo
  project with timeline items laid on two tracks by the test.
- After every step: every track's player's `clip` and `queued` is -1 or a used slot, or its `clip` is an emptied slot
  while anything waits on its launch time (`queued` not -1: a stop, -2, or another clip; a move to another track, a
  delete or a paste lets the track play on to that time, by design);
  the strips' players are not checked (a strip's player holds its chosen clip, used or not, as today); every track's `clip_sel` is a used slot;
  every item names a used clip; every own clip's `src` is a session slot or 255; the recording's slot is a slot of
  the session; a **refused** command changed nothing (the project's bytes, the journal's depth, `RN[]`, the players);
  an `UNDO` then `REDO` gives the project's text back exactly (checked while no `REC_CLIP` recording runs). One
  exception, by design: undo and redo give a track's chosen clip back as the command found or left it (`u_mark_move`,
  audit 454, and answer B), so where a command that only chooses (a `LAUNCH`, a choice) came after the step undone,
  the chosen clips are left out of that comparison; with no such command between, they are compared too. The
  project is compared as its text (`st_to_text`), the recording through `q_rec_*`, the players byte for byte, the
  journal by its depths.
- On a failure: the seed, and the shortest sequence that still fails (steps taken out one at a time while it fails).
- Before Builder E's 2.2 to 2.4 are merged, the invariants that today's engine breaks on purpose (Q3, Q4, Q6) are
  listed in the file as expected failures, by name, and so are F1, F3 and F4 (Builder E's 2.4 and 2.5) and the
  own-clip delete; the merge removes them from the list. Nothing else is skipped. While the list stands, a let-pass
  failure that a later command breaks again on the same track and slot counts as expected too (finding G2: a
  recording into a slot F1 left empty); after the merge, nothing is let pass. Each run first copies row 16, so a
  copied scene never reaches the next run.

**2.7 The page's copy of the rule (audit 503).** `web/test.mjs`: for every command name and the field values that
matter (`LANE_SET` b, `CAPTURE` a, `PARAM_SET` lock and `dv`/`a`), with a `REC_CLIP` recording running in the
page's engine, `cmds.js`' `busyClip` and `w_rec_rule()` agree. Where they do not, `busyClip` is made to follow the
engine (it is the copy). Then the LINK row in `main.js` (about line 4461) is not offered for an own clip whose `src`
is 255, and its words are said from the answer, not before it (phase 1's rule).

Decided with Builder T on 17 December: `busyClip` covers the classes `RC_CLIP`, `RC_SHAPE` and `RC_PARAM`, and the
parity test checks those. Move, copy and paste (`RC_MOVE`, `RC_COPY`, `RC_PUT`) are left to the engine's answer
(code 2, its words), as `pasteClip` and `cutClip` already guard the page's own recording slot. `busyClip` follows the
engine where it says "nothing to do" (a span, length or SPEED/FEEL/LENGTH/DIRECTION set to what the clip has) and for a
`PARAM_SET` with `c` -1 (the track's chosen clip): for that it is given the clip as the page's copy has it, the one
change to `main.js`'s `send1` call. A `PARAM_SET` is a lock when `b` is a step (0 to 255), as in the engine.

**2.8 After Builder E's merge (audit 504):** the page self-tests that pinned today's Q3/Q4/Q6 behaviour follow the
answers; `clip-fuzz` with its expected failures removed passes.

### Done when

- Every command in `cmd.def` declares a recording class; the four places that tested for recordings call `rec_rule`.
- `CLIP_MOVE`, `CLIP_COPY`, `CLIP_HOLD`, `CLIP_PUT` and `CLIP_OP` live in `cmd_clip.c`, each checking everything
  before changing anything, each one undo group, each one answer.
- The owner's answers 1, 3, 4, 5, 6 and 8 hold, each pinned in `cliptest`; `clip-fuzz` passes with nothing skipped.
- `busyClip` agrees with `w_rec_rule()` for every case.
- `make check` exits 0, `make golden` matches, the page self-tests pass but for the three that fail on the baseline
  in the full ordered run (`sel430`, `keys423`, `kitname`).

### Not in phase 2

`layFor`, `pendingKit` and `pendingFit`'s deadlines (phase 1's note); the self-test suite's state left between tests;
the Move's MAP refusal showing HELD BY (audit 496); the lock work (phase 4, after the meter's run on the Move).

## Phase 3: the two largest files in pieces

Written on 18 December 2026, on `engine-rework` at `e7db46c` (phases 0 to 2 merged). **Approved by the owner on 18
December 2026**: B (real modules) is where the page goes in the long run, reached in steps that each stand alone.
Phase 3 is steps 1 and 2 below, with `ctl.c`'s split beside them; steps 3 (the shared variables into one `app`
object, a few at a time, `sel` first) and 4 (each part a real module, panels first, self-tests last) are phase 3b,
specified after phase 3 lands.

What it is for: parallel builders keep editing the same two files, `web/js/main.js` (18,721 lines) and `core/ctl.c`
(9,785). After phase 3 each is a set of files of at most about 2,000 lines, so builders in different areas touch
different files. **Nothing changes for a player**, and the proof is mechanical, not a reading: see "Done when".

### `core/ctl.c`: split, the same code in more files

Measured: 374 static functions and 43 static variables; 28 section banners already mark its parts. Only two of its
static names are also names in another file of the engine (`pad_off`, `step_fill`).

- Builder C cuts `ctl.c` along its banners into about ten files `core/ctl_*.c` of at most about 2,000 lines each (for
  example `ctl_steps.c`, `ctl_session.c`, `ctl_browser.c`, `ctl_sampling.c`, `ctl_strips.c`, `ctl_pads.c`,
  `ctl_buttons.c`, `ctl_fm1.c`), and `core/ctl_int.h`: the shared variables as `extern`, and the prototypes of the
  functions used across the new files. `static` stays wherever a function or variable is used in one file only.
- The two clashing names become `ctl_pad_off` and `ctl_step_fill`. No other name changes; no line of logic changes;
  no comment is rewritten.
- The Makefile builds `core/*.c` already; the page's engine does not build `ctl`, so `core/engine.list` and
  `web/build.mjs` do not change.

### `web/js/main.js`: the owner's choice

`main.js` is one ES module of 1,919 top-level names, 162 of them shared variables (`let`). An ES module cannot assign
another module's variables, so moving any part into a module of its own means first gathering the shared variables
into one object and rewriting every use of them. The self-tests alone use 410 of the names and assign 64 of the shared
variables.

| | A. Parts joined at build (recommended) | B. Real modules | C. Leave it |
|---|---|---|---|
| What | `main.js` cut along its 55 section banners into `web/js/main/NN-name.js`; `make web` joins them in order into `main.js`, which stays the one file the page loads | the shared variables gathered into one `app` object; each part a module importing it | only `ctl.c` is split |
| Code changed | none: the joined file is today's, byte for byte | every use of 162 shared variables, thousands of lines | none |
| Proof nothing changed | the joined `main.js` is identical to today's | the self-tests and a reading | — |
| Builders' collisions | gone: each edits its own part | gone | stay |
| Cost | about 1 to 2 days | weeks, and a real risk of new faults | none |
| What it costs later | a console error's line is in the joined file; `node tools/mainline.mjs N` names the part and line | — | the collisions phases 1 and 2 met |

With A, `main.js` stays in the repository and is written by `make web`. GitHub's release build already fails if
`make web` changes a file in the repository, so a part edited without `make web` cannot reach a release. The parts are
in `web/js/main/`, which `scripts/package.sh` does not copy: the Move gets the joined file only, as today.

### Step 1 for the page: option A, parts joined at build

- `web/js/main/NN-name.js`: `main.js` cut at its 55 section banners (`// ----`), each part beginning with its banner,
  numbered in order (`01-drawing.js`, `02-controls.js`, ...). Several short neighbouring sections may share a part;
  a part is at most about 2,000 lines (the device panels cut at their own `// ---- NAME` banners).
- Every part begins with the three-line licence notice every source file carries (the SPDX line and the MPL notice),
  then its banner. `web/build.mjs` joins them, in name order, into `web/js/main.js`, taking out only that notice from
  every part but the first: nothing else added or taken out, so `main.js` stays byte for byte as it was and each part
  is a licensed source file on its own (and a module's file in phase 3b). `node
  web/build.mjs --main` joins them alone, without the engine's build, for the quick round of editing a part and
  reloading. `make serve` joins them as `make web` does.
- `tools/mainline.mjs N`: the part and line of the joined file's line `N`.
- `docs/WEB.md` and the README: the page's source is `web/js/main/`; `main.js` is made from it; edit a part, never
  `main.js`.

### Step 2 for the page: the self-tests leave nothing behind

Today, in one ordered run of all 52 at 1600x1000, `sel430` (`stillChosen`, `chosenLanded`), `keys423` (`recRefused`)
and `kitname` (`offTaken`) fail, and `strips()` reads false at the end; each passes alone. Something an earlier test
leaves behind changes them.
- Find, for each, what is left behind and by which test. Each self-test puts back what it changed (the project, the
  chosen track, clip and device, the shown strip, held keys and gestures, menus, the undo journal, retained sounds),
  also when it fails or throws (`finally`), and its result says whether the putting back succeeded.
- **If the cause is in the page's or the engine's own code, not in a test, stop and report it with the shortest
  sequence of tests that shows it. Do not fix it:** that is a behaviour change.
- Done when one ordered run of all 52 passes, `strips()` included, twice running on a freshly loaded page.

### Builders and order

Two builders, in parallel, from `engine-rework` at `e7db46c`:
- **Builder C**: `core/ctl*.c`, `core/ctl_int.h`, the Makefile only if a target needs it. Audits 506 and 507.
- **Builder J**: step 1, then step 2, one after the other (step 2 edits the self-test part step 1 makes):
  `web/js/main/`, `web/js/main.js` (made by the join), `web/build.mjs`, `tools/mainline.mjs`, the Makefile's `web` and
  `serve` lines, `docs/WEB.md`, `README.md`. Audits 508 to 510.

### Done when

- `ctl.c`: `make check` exits 0 and `make golden` matches; **every screen picture `make test` writes into
  `build/shots` is byte for byte the one it wrote before the split** (the scripts' own `said` checks pass as part of
  `make test`); `make move` builds the Move's program with no new warning.
- `main.js` step 1: `make web` writes a `main.js` byte for byte identical to `e7db46c`'s; `make check` exits 0; the
  page self-tests at 1600x1000 give the same 49 of 52.
- `main.js` step 2: one ordered run of all 52 self-tests passes, `strips()` included, twice running; nothing but
  self-test code changed.
- No file in `core/ctl*.c` or `web/js/main/` over about 2,000 lines, but one: the self-tests' part (about 3,600
  lines), which is one object literal (`window.fdSelfTest = {...}`) and is cut whole, out of QUARTET's section at its
  own top-level comments; a cut inside the literal would leave a part that is not JavaScript on its own; `docs/WEB.md` and the README say where the parts
  are and that `main.js` is made by `make web`.

### Not in phase 3

Behaviour of any kind; steps 3 and 4 (phase 3b); the focus and target helper the Codex review suggested (it changes how targets are chosen: a
spec of its own); the lock (phase 4).

## Phase 3b: every shared variable has one home

Written on 19 December 2026, on `engine-rework` at `cf5f64a` (beta 23), and changed the same day after the earlier design session read it. **Approved by the
owner the same day**: steps 0, 1, 2 and the first group of step 3; the other groups are decided after those. It takes the place of
phase 3's steps 3 and 4 as they were sketched; what is different, and why, is under "What the measurement changed".

What it is for: a fault in one part of the page that comes from another part. The review of beta 22 found two kinds that the shared
variables make easy: a wait, a choice or a copy that outlived its project (599, finding 18), and a press that was taken by what another part had
left set (598).

### What changes for a player

Step 0 only, which is a fix and is done first, by itself. Steps 1 to 3 change nothing.

### What was measured

The page's 18 parts read with a parser (Emscripten's own copy of acorn), every name followed through its scopes:

| | |
|---|---|
| Top-level names | 2,096, of them 353 variables (`let`) |
| Variables that another part reads or writes (the self-tests aside) | 197 |
| Variables that another part **writes** | **155**, in 458 places |
| .. written by one other part only, and never by the part that declares them | 75, in 122 places |
| .. the rest | 80, in 336 places; ten of them hold 189 |
| Reads of a variable from another part | 4,152 |
| Uses of the variables in all | 10,175, of them 3,025 in the self-tests, which write 75 of them in 655 places |
| Parts that use each other in a circle | all 17 (the self-tests aside) |

The ten: `FG` (41 writes from outside), `seldev` (31), `lastPitch` (25), `clip` (21), `carry` (20), `trig` (13), `bsel` (11), `dirty`, `clipboard`
and `selArr` (9 each).

### What the measurement changed

Phase 3 sketched two steps more: every shared variable gathered into one `app` object, then each part a real module. Measured, the first
is over ten thousand changed places, and it buys little: any part could still change any variable, now as `app.seldev`. The trouble
is not where a variable is read, but that many parts write it.

So the writes are what this phase takes on, 458 places and not ten thousand. A part may read another's variable as it does today. Only the part that is a
variable's home changes it; others ask the home to. That is also what real modules need: a module may read another's variable as it is, and may not
write it. So nothing here is lost if modules are wanted later.

### Step 0: what another project lets go, put right first

Three places say it today, and they differ: `projectGone()` (`04-library.js`), a list of its own where the page loads a project (`03-boot.js`, line 206), and
`projectReplaced()` (`04-library.js`, a new project or the demo), which calls the first. When the project is changed at the Move, or the page finds the Move with another one open:

- **Let go from now on, and kept today**: the points chosen in a lane (`selPt`, `selPts`), the key pressed in the piano roll (`rollKey`), each track's clip chosen for
  laying down (`arrClip`), and how many missing sounds have been told of (`missTold`: the new project's are said); and three waits of a few seconds that neither
  list names, whoever opens the project: a kit's or a preset's sounds on their way (`pendingKit`, 4 s), a clip about to be fitted to its sound (`pendingFit`, 2 s) and a pad's recording asked for
  (`padRecAsk`). The first two waits can change the project just opened: a kit's sounds put on its track, a clip's length set.
- **Stays as it is**: `select(0, 0)` and the `fixPitch` that goes with it, only where the page itself loads or makes a project. Someone who opens one at the Move has not asked the page to
  go to another track.
- **Work already begun for the project before.** Emptying the lists does not stop an `await`, a timer or an answer that was on its way: it comes back and writes into the new project's. Each keeps
  which project it began with, and does nothing to the project or the page's choices if that is no longer the one open: a count, `projNo`, one more at every `projectGone()`. A first reading by
  text names eight functions to look at: `layStrip`, `findSounds`, `audioRec`, `kitTryOn`, `manyCopy`, `padRecMenu`, `notesPaste`, `filesToLib`. The builder goes through every `await`, `then`, `setTimeout` and
  answer's callback that writes to the project or to what is named in step 3's first group, and lists them in the audit entry, each with what was done. One that only finishes for
  itself (a file kept in My Samples) goes on.
- Tests: a self-test that changes the project while a kit's sounds, a fit and a pasted sound are on their way, and finds the new project as it was opened. It fails before.

### Step 1: the gate

- `web/partcheck.mjs`, run by `make check` as `make part-check`: reads `web/js/main/*.js` with acorn (found by `em-config EMSCRIPTEN_ROOT`, in its
  `node_modules`: no new dependency, and nothing of it goes into a build) and follows names through their scopes.
- It fails when
  1. a part writes a variable of another part more often than `web/partcheck-baseline.json` allows (a count for each variable and part, as
     `selcheck`'s baseline is kept);
  2. a name is used or written that nothing declares and the browser does not give;
  3. while the page loads, a part uses a `const`, `let` or `class` of a later part outside any function.
- The self-tests' part is not held to rule 1: it sets the page up on purpose. Its writes are counted and said.
- `--write` writes the baseline anew, and only ever lower: a higher count needs `--allow NAME` and the design session's yes. `--map` prints the
  table above, and for each variable its home, who writes it and who reads it.
- Done when: on `cf5f64a`'s parts it says 155 variables and 458 places; a write put in by hand from another part fails it, and so do a misspelt name
  and a use of a later part's constant while loading.

### Step 2: the variables that only lack the right home

- The 75 that one other part writes, and their own part never: the declaration moves to the part that writes it, with its comment. 18 go from `01` to
  `02` (the catalog's: `CAT`, `ENGINES`, `DRUMS` ...), 12 from `01` to `03` (what the start and the engine give: `model`, `S`, `node`, `link` ...), 8 from `01` to
  `18` (the frame's: `W`, `H`, `now`, `mouse` ...), the rest in twos and threes; `--map` lists them.
- A declaration that something uses while the page loads, before its new place, stays where it is and is named in the audit entry (rule 3 finds it).
- Nothing but declarations moves. Proof: a script takes the 75 declarations out of `main.js` before and after; what is left is the same, byte for byte.
- Done when: the baseline holds 80 variables and 336 places, or that and the ones left, named.

### Step 3: a door for the rest, the open project's first

- For each of the 80, one or more small functions in its home part, named for what is asked and not for the variable: `chooseDevice(key)`, not
  `setSeldev`. The writes from other parts become calls. Two that change the same things for the same reason become one function.
- In this order, each group a commit of its own. **The first group is part of what is asked for now. Groups 2 to 5 wait**: no fault of beta 22's is laid to them one by one, and the gate keeps them
  from growing meanwhile. After the first, 58 variables and 296 places are left; the owner decides then whether, and which:
  1. **What belongs to the open project.** The lists of step 0 become one object, `proj`, made by `freshProj()`; another project is `proj = freshProj()`. **No list is left that the
     next variable can be forgotten in.** Work that goes on later keeps the `proj` it began with and asks whether it is still the one (`projNo` is gone again). To the gate, a field of `proj` is a
     variable like the others: its home alone writes it, and the 40 writes from other parts become calls. In it:
     - what is chosen on the timeline and in the clip: `selArr`, `arrMany`, `selPt`, `selPts`, `selNote`, `noteMany`, and the boxes being drawn, `itemBox`, `manyGhost`, `noteBox`;
     - what is waited for: `layWaits`, `landWaits`, `arrWait`, `doneWaits`, `recLand`, `recSeen`, `recNews`, `ownTo`, `auLast`, `pendingFit`, `pendingKit`, `padRecAsk`;
     - the timeline's and the clip view's copies, `arrCopy` and `noteCopy`; the kit being tried, `kitBack`, `kitOff`, `kitTry`; `arrY`, `rollKey`, `arrClip`, `missTold`.

     What `projectGone()` does beside that stays in it, in its order: the kit's waiter told, the drag let go, the gesture begun anew, `peaksKept` and `pending` emptied. `clipboard`
     stays outside: a copied track, device or kit is kept for the next project, a copied clip is let go where it is today. `selMode` stays outside: SELECT is a tool.
  2. **What is chosen**: `seldev`, `bsel`, `focusKind`, `strip`, `showMaster`, `sel`.
  3. **What the hand holds**: `drag`, `carry`, `bigKey`, `stepsHeld`, `loopDrag`.
  4. **Drawing**: `FG` and `clip` are set, drawn with and put back, 62 writes. `const was = inkTo(c)` ... `inkTo(was)`, and the same for the clip: no function is made for it in every
     frame. The time of a frame is measured before and after, the middle of 300 in the session, the arranger and a kit, with the processor slowed four times as a phone's: no more than 3 in 100 longer,
     or the group is taken back.
  5. What is left: the note last played and its flash (`lastPitch`, `trig`: one function, since many places write both), `dirty`, and the rest.
- **Any fault met on the way is written down, not fixed here.** The design session decides it, and it is a commit of its own with its own test and its line
  in the release notes.
- `proj`'s thirty variables are read as `proj.selArr` and so on: about 750 uses, a third of them in the self-tests. They are the only reads this phase changes.
- Done when, for the first group: no list of things to let go is left in the page, and step 0's self-test passes without `projNo`. For the whole, if it is done: the baseline is empty but for
  those named in the audit entry with the reason.

### Step 4: real modules, decided after step 3 and not before

With the baseline empty a part can become a module by adding its imports and exports. What it would give: a name used without being imported is
found by the browser itself, which rule 2 finds already. What it costs:
- all 17 parts use each other, so the order in which modules start is no longer the order of their names. 36 places that use another part's name while
  the page loads would have to wait for a start function; what is reached through functions called while loading has not been counted;
- the Move serves 18 files where it serves one, or the parts are still joined and the modules are for reading only;
- the self-tests write 75 variables of other parts, 655 places, and would need a door for each.

The design session's advice today: leave it. The owner decides it after step 3, with the numbers as they are.

### Builder and order

One builder, steps 0 to 3 one after the other: they touch every part, so two would collide. Its own worktree and branch from `engine-rework`.
Each step, and each group of step 3, is merged when it passes, so that nothing waits for the whole. While a group is being worked on, a
fix for the owner comes first: it lands on `engine-rework`, and the builder takes it in before going on. Rules for every builder, above, hold. Audits from
600, a step each.

What it costs, guessed from what beta 23's rounds took: four merges (steps 0, 1, 2 and the first group), an hour or so each, about half of it the checks running; GitHub's build comes on top, once, with the beta.
Groups 2 to 5 together are about as much again. Nothing is asked of the owner but a few minutes on an iPad with the beta they go out in.

### Done when, for each merge

- `make check` exits 0 on a still tree, and `make golden` matches (neither the engine nor the sound is touched: `core/` does not change).
- The page's 83 self-tests at 1600 x 1000, in order, twice running: 83 of 83. A self-test may change only where it uses a variable that moved into `proj`.
- Twelve pictures of the page, before and after, dot for dot: the session, the arranger, the clip with notes and with sound, the browser, a kit, a synth, a
  return, the master, the large view, the phone's width and the iPad's. Each is drawn at a fixed time; one that differs between two runs of the
  same build is left out, and named.
- On an iPad or a phone: a drag of a clip, a box around several, a pinch. The self-tests press with a mouse. The design session does it in the browser with touch on; the
  owner's hand is the last word, with the next beta.

### What could go wrong

- A write that becomes a call runs at the same moment as before: no door waits, and none is `async`.
- `FG` and `clip` in the middle of a picture: a picture that leaves one changed on purpose for the next. The pictures above are there to find it.
- A variable moved to a later part and used before its line has run stops the page from starting. Rule 3 finds what is used directly; the
  self-tests start the page and find the rest.
- If a step cannot be proved, it is taken back whole: each merge stands alone, and the page works after any of them.

### Not in phase 3b

Behaviour beyond step 0's; the engine; the focus and target helper (a spec of its own); splitting the self-tests; the lock (phase 4: the meter on the Move shows a
longest hold of 1.2 ms against 2.9 ms a block and nothing late; one reading with the FM-1 linked is still to be taken).
