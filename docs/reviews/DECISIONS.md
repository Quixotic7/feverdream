# What to build from the reviews

The owner's decisions of 12 December 2026 on the reviews in this folder (instruments, MIDI effects, sequencers,
session and arranger). The audio effects have their own notes: `docs/mockups/fx/NOTES.md`.

Already done from these reviews: the sampler's reading between samples, PLUCK's tuning, DRUM's edges and restrike,
FM's stray tones, STRUM's level (audit 173); RAKE's WIND and CHIMES, RANDOM NOTE's DELAY (audit 174).

## Build now (no picture needed)

| What | Decision |
|---|---|
| MONO | When the newest note ends, the note still held sounds again. Always; no new control. |
| SCALE | A note outside the scale goes to the nearest note in it, up or down; a tie goes down. An old project keeps pulling down. |
| TUMBLE | A snap-to-grid choice (off and note values), strengths that reach down to soft, and a small push when every note has come to rest. |
| LOOP | WARP gets a DRUMS / TONES button for the grain size, as PITCH has. |
| JUNE, QUARTET | INIT answers how hard a key is played, a little. Saved sounds do not change. |

TRANSPOSE dropping a note pushed past the range: left as it is.

## Mock-up first

**Session**
- A fill button in the page that can be clicked. Fill is global: it applies wherever a FILL condition is used.
- A project launch setting (at once, next beat, next bar), and each clip's own launch settings: quantize, follow
  actions (what happens when the clip ends), and launch modes (trigger, gate, toggle).
- Scene copy, insert and delete.

**Arranger**
- An item starts as a linked copy of its session clip. Selected, opened and changed, it becomes a clip of its own
  that belongs to the arranger's lane.
- An item entered part way plays from where the song is, not from the clip's first bar.
- Item copy, split and left-edge trim. Lane points drawn and moved by hand. The timeline can be watched while the
  session is written to it. Items and recorded launches placed finer than whole bars.

**Sequencers**
- LANES: each pad's step has its own ratchet, chance and condition. STEP stays one set a step.

**MIDI effects**
- Notes after the effects can be kept: a bake of a clip through its chain, or one track's MIDI sent to another
  track, which records the full output.
- RAKE's WIND redesigned so a slow pick gives a gentle start. The behaviour is proposed before it is built.

**Instruments**
- FM is folded into FM TONE: an old project's FM opens as FM TONE with an equal sound.
- PLUCK: a hard key is brighter; the second string spread for stereo.
- SUB: a stereo spread, a filter that can ring, an LFO a voice.
- DRUM: a click, and a sweep that can go up.

## Not taken up

CHANCE as it is; EVIL GENIUS' chip grit and top pitch; the voice budgets of a kit; ELASTICAT's matrix places;
per-note ratchet and chance in STEP.
