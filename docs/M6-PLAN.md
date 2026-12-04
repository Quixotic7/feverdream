# M6: the Move's own interface. Proposal

1 December 2026. For review. Stage 1 is the only part being built before you answer.

## Where the Move stands

`docs/DESIGN.md` (draft 36) is still the design. The Move runs its first phase: the chain belt with SEQ, the
sound and MIX; steps, held steps, the TRIG page and locks of the sound; Loop Mode; Copy and Delete; Session
Mode with clips, scenes and the mix pages; Setup, Tempo, track type and the sample browser.

The engine rework went past it. What a page can do and the Move's buttons cannot:

| The engine has | On the Move today | DESIGN.md already gives it a place? |
|---|---|---|
| Every change as a command, reported to pages | The Move changes the project directly, in 38 places, and tells pages "everything changed" | not a layout matter |
| Words for every change | Made, but only written to the log. **Nothing is spoken on the unit** | 3.4: yes, Schwung's voice |
| Four effects a track | None on the belt | 6: yes. A + on the belt, a press to add, Mute + press to switch off |
| Effect values locked on a step | Only the sound's values | 7.2: yes |
| A refusal past the budget | Nothing | no: see below |
| Two returns, A and B | The mix pages say SEND 1, 2, 3 | 8.2: yes, renamed |
| Effects on the returns and the master | No way | 8.3 says **open** |
| STEP, LANES, TUMBLE | STEP only | 7.6: partly. TUMBLE on the unit is not designed |
| Step tools (Euclid, rotate, shift, reverse, invert, density) | None | 11: yes. Tools, Shift + Step 13 |
| A kit pad's source, level, pan, sends, way in, choke | The pad's sound only | **no** |
| Routes: track to track, MIDI out and in, the input into a track | None | 6: MIX knobs 7 and 8 are output and input. Not detailed |
| Audio tracks: a sound into a clip | No way, and a step writes a stray note | 10: yes. Sampling Mode |
| Recording sound | No way | 10: yes |
| Presets and kits | Samples only | 6.8 and 6.2: yes |
| More than one project | One | 5.1: yes |

## Stage 1: under the hood (no layout change)

1. **Every change the Move makes becomes a command**, the same record a page sends. The page beside the Move
   then sees each press as it happens, refusals come back in words, and undo is the engine's one journal.
2. **The words are spoken**, through Schwung's voice, in the three modes (Off, On, Jog).

**The tradeoff in it.** The Move's control thread and the audio thread share a lock today. Two ways to go:

- *Keep the lock; the control thread applies its commands under it.* A small change. The screen keeps reading
  the project as it does now. The lock's cost is already inside every figure measured on the unit (99th
  percentile 40% at the budget, nothing late in 413,400 blocks).
- *Drop the lock; the screen draws from a copy of its own, kept up by deltas as a page's is.* No shared lock
  at all, for about 1 MB more memory and a larger rewrite of the screen and light code.

I am taking the first. The second is worth its cost only if a measurement shows the lock making a block late,
and none has.

**Done when:** the five simulator scripts show what they show today; a page connected to the Move sees a
step, a knob and a clip launch made on the Move as single changes; a refused command shows and says why.
Speech needs a run on the unit that can be heard, so it waits for your word.

## Later stages, in the order I propose

| Stage | What you can do on the Move after it |
|---|---|
| 2. The chain grows | Add, swap, remove, move and switch off effects on the belt; turn their pages; lock their values on a held step; be told when the budget refuses one |
| 3. Session catches up | SEND A and B, sixteen scenes, the returns' and master's effects |
| 4. Sequencers | Swap STEP, LANES and TUMBLE; the Tools belt |
| 5. Drum Rack | A pad's own page; its source and its routing |
| 6. Sound in | Sampling Mode on the recorder; a sound into an audio clip; hearing the input; the howl warning on the screen |
| 7. Keeping | Presets, kits, projects |
| 8. Routes | A track's output and input, MIDI channel in and out |

Each stage ends with its simulator script, its words, and a silent run on the unit.

### Stage 2, as built (1 December 2026; `docs/M0-AUDIT.md` 36)

The gestures are `DESIGN.md` section 6's; these are the decisions under them.

- **The belt's boxes** are worked out from the project each time: SEQ, the sound, the track's effects in order,
  a `+` while there is room for one more (four a track), MIX. Where the wheel stands is kept as the device it
  stands on, and is put right when a page, or Undo, takes that device away.
- **On the `+`** the eight knobs are dark and dead and the screen is a large plus. A press lists the effects by
  name; a press on one adds it there. (`DESIGN.md` 3.5 has a belt of kinds before the list. With ten effects one
  list is enough; the belt of kinds can come when there are too many to scroll.)
- **On an effect:** a press enters it for its pages, as on any device. Shift + turn moves it along the chain.
  Mute + press switches it off and on, its box struck through while off. Delete + press takes it out; Undo
  brings it back. Shift + press lists REPLACE, SWITCH OFF / ON, REMOVE.
- **A held step** locks the values of whichever device the wheel is on, an effect included.
- **Every effect needs a box of its own** for the belt, 18 dots square: ten to draw, and one for a device from
  outside.
- **Refused by the budget:** `TOO MUCH` / `TAKE ONE OUT`, the sentence spoken.
- **Checks:** a simulator script; the simulator gains a way to set a budget.

### Stage 5, as built (1 December 2026; `docs/M0-AUDIT.md` 42)

- **A pad's own page** is the last page of a kit's sound, `PAD`, named with the pad's number: knob 1 its level,
  2 its pan, 3 and 4 its sends to returns A and B, 5 where it joins the track's effects, 6 its choke group.
  Strike a pad and the page is that pad's. Level and pan are the pad's device's own values and can be locked on
  a held step; the other four are the pad's routing and cannot.
- **Where it joins** goes no further than the effects there are, and says so.
- **What a pad holds:** at the chain, Shift + a press on a kit's sound lists `SAMPLE` and the drum synth's
  sounds, opened on what the pad holds. `SAMPLE` where a sample is leaves it alone.
- **Not built:** a swap of what a pad holds cannot be undone, on the Move or in a page. The engine keeps no
  step of undo for a pad's device; a sample swapped away is put back by loading it again.

### Stage 6, as built (1 December 2026; `docs/M0-AUDIT.md` 43)

- **Sampling Mode** is on an audio track only: the engine records into an audio track's clip and nowhere else.
  On any other track the button says so and does nothing.
- **In it** the left sixteen pads are the track's sixteen clips, the first at the top left, pink; the chosen one
  white; the one being recorded into red. A pad records into its clip; any pad ends it; a pad held past the
  hold window ends it when let go. The wheel chooses what is recorded: the input, its left, its right, the mix.
  Delete + a pad drops a recording. Sampling or Back leaves, ending a recording and keeping it. The steps, the
  knobs and the right sixteen pads have no job there and are dark.
- **The input heard:** a press of the wheel lets the input into the track, or takes it away. With the Move's
  own speaker playing and no line known to be plugged in, the first press only warns (`HOWL RISK`), and a
  second within four seconds does it.
- **An audio track outside the mode:** its steps and its pads have no job and are dark. Its sound, LOOP, has a
  front item as the sampler has: the sound the chosen clip plays. A press opens the browser, and the sound
  chosen goes into that clip.
- **Not built, of `DESIGN.md` 10:** a kit pad or a sampler taking a recording; gain; a threshold; a set number
  of bars; Grab; Bounce; the trim card; a single track or a send as what is recorded.

### Stage 7, first half, as built (1 December 2026; `docs/M0-AUDIT.md` 44)

Presets and kits. Projects are the second half, below.

- **Where they are kept:** on the Move's own disk, belonging to no project: `presets/<DEVICE>/<NAME>.json` and
  `kits/<NAME>/kit.json` under the data folder, each the preset's or the kit's own text.
- **The sheet:** at the chain, Shift + a press on a synth's sound lists `LOAD` and `SAVE AS`. On a kit's sound it
  lists `PAD SOURCE`, `LOAD KIT`, `SAVE KIT`. On an effect the two join its options, after `REMOVE`.
- **Save** makes the name itself, the device's and a number (`SUB 1`), as Move does. There is no keyboard yet.
- **Load** lists the presets of the device the wheel is on. A press loads; Undo brings back what was there. A
  kit's loading cannot be undone, so the first press only says so and a second does it.
- **Delete + a press** in the list forgets the one under the wheel, asked twice.
- **A kit's sounds:** one the project stores for a pad is copied beside the kit when it is kept, and into
  whatever project the kit is loaded in.
- **Not built:** a name of one's own; Save over the one it came from, Init, Revert; the front item with the
  preset's name and its changed mark; a sampler's or a single pad's preset; a rack; a bus chain; the Move's
  library and a page's are two libraries.

### Stage 7, second half, as built: projects (1 December 2026; `docs/M0-AUDIT.md` 45)

- **On disk:** a folder a project under `projects/`, each with its `project.json` and its `sounds/`. A note,
  `projects/.open`, names the open one; Feverdream starts in it.
- **On the unit:** Setup (Shift + Step 2) has `PROJECTS`: the projects by name, then `NEW` and `SAVE COPY`. The
  list opens on the open one, and the voice says which that is.
- **A press on a project opens it.** The one being left is saved first, so nothing is asked. `NEW` makes an
  empty one, `PROJECT 1`, and opens it. `SAVE COPY` keeps a copy of the open one beside it, sounds and all,
  and stays where it is.
- **Delete + a press** forgets a project, asked twice, with the sounds it stores. Never the open one.
- **Speech** is the unit's own setting and no project's (`docs/M0-AUDIT.md` 46).
- **Not built:** Move's Set Overview on the 32 pads, with colours; a name of one's own; a project's level;
  export. A page beside the Move sees the project change but cannot list or switch projects itself.

### Stage 8, as built (1 December 2026; `docs/M0-AUDIT.md` 47)

- **Where:** MIX on the belt has a second page, `ROUTES`. `DESIGN.md` 6 put the output and the input on MIX's
  seventh and eighth knobs; there are five routes, so they have a page.
- **Its knobs:** 1 where the track's sound goes (the master, or into another track before its effects); 2 which
  other track its notes also play; 3 the MIDI channel its notes go out on; 4 which notes from outside it plays
  (the chosen track's, a channel's, every channel's); 5 whether it hears the sound coming in, and which side.
  An audio track, which has no notes, has the first and the last.
- **What the engine would refuse is stepped over:** the track itself, a loop. When there is nothing further
  that way the knob says the engine's own sentence.
- **The input beside the Move's own speaker** is warned of first, as in Sampling Mode; a second turn does it.
- **Not built:** a route is no step of undo, here or in a page.

This is the last of the eight stages. What `DESIGN.md` has and M6 did not build is listed under each stage's
"Not built", and below.

## Four things DESIGN.md does not settle

**1. Where the returns' and master's effects are reached** (8.3 calls it open).
Proposed: Session Mode's belt carries on past SEND B with three more boxes: A, B, MASTER. A press on one
enters its chain, which is a belt like a track's. Back leaves.

**2. A kit pad's own things** (level, pan, Send A, Send B, where it enters the effects, choke, source).
Proposed: *select, then turn.* Striking a pad selects it, as now. The instrument gains a page PAD with those
values for the selected pad. Not "hold a pad and turn": pad and knobs are both under the right hand.

**3. TUMBLE on the unit.**
Proposed: the pads drop a note in, as the page's keys do. Delete + a pad takes that pitch's notes out. The
sixteen steps have no job and are dark and dead (R3). The screen is the tumbler, with its eight values on the
knobs.

**4. Being refused by the budget.**
Proposed: a message on the screen for a second, `TOO MUCH` / `TAKE ONE OUT`, and the full sentence spoken. The
Move's meter goes on a page of MIX's device on the master (stage 3), not on a screen of its own.

## Not in M6

Macros, MIDI effects and the arp, chords and progressions, Grab and Bounce, automation recording. DESIGN.md
has them; the engine does not yet.
