# MIDI effects after the review: notes for the build

Pictures, in this folder at 2x: `01-track-to-track.png`, `02-bake.png`. Drawn by `render/gen.py`; picture 1 is over
the page as it draws itself today. A lime bar marks what is new; it is mark-up and is not built.

Decided by the owner on 12 Dec 2026 (`docs/reviews/DECISIONS.md`): notes after the effects can be kept, by a bake of
a clip through its chain, or by sending one track's MIDI to another track, which records the full output. RAKE's
WIND is redesigned so a slow pick gives a gentle start, its behaviour proposed before it is built.
**Approved as drawn by the owner on 13 Dec 2026**, what is marked PROPOSED and the three answers at the end included.

## 1. Bake through the MIDI effects (picture 2)

BAKE TO STEPS exists (docs/M0-AUDIT.md 52): what the sequencer plays of a clip becomes the clip's notes. It stops
before the MIDI effects.

- The bake's list gets one bar of two parts over its rows: WHAT STEP PLAYS (today's bake; the sequencer's name
  stands there) and AFTER THE MIDI EFFECTS. The part last used is the one lit when the list opens.
- AFTER THE MIDI EFFECTS plays the clip without sound for the bars chosen through the sequencer and then through
  every MIDI effect on the track that is switched on, and writes what comes out as the clip's notes: pitch, start,
  length and strength, on the sixteenth nearest where each began.
- PROPOSED: the MIDI effects are then switched off, not removed, so the baked notes are not played through them a
  second time. The page says so: "BAKED 4 BARS AFTER THE MIDI EFFECTS INTO CLIP 1 OF SYNTH: 37 NOTES. ARP AND
  CHORD ARE SWITCHED OFF." One step of undo takes back the notes and switches them on again.
- PROPOSED: an effect that needs held keys to do anything (an ARP on a clip of long notes) is fed the clip's notes
  as the held keys, which is what it hears when the clip plays.
- Refused, with words, when the track has no MIDI effect switched on: there is nothing after to bake.
- An effect with chance in it (RANDOM NOTE, CHANCE) is baked as it fell that once.

## 2. One track's notes recorded by another (picture 1)

ROUTES already has ITS NOTES ALSO PLAY: a track's notes can play other tracks.

- What is sent is what leaves the track's MIDI effects: the full output. (The builder reports whether that is so
  today or the notes leave before the effects.)
- A track that records writes the notes that arrive from another track into its clip, as it writes played notes:
  record into an empty slot, or over a playing clip. In the picture SYNTH's notes also play KEYS, and KEYS records
  them into its fourth slot.
- Nothing new is drawn in ROUTES: the lit square and the recording slot are the page's own.
- The notes arrive before the receiving track's own MIDI effects, as played notes do.

## 3. RAKE's WIND: the behaviour proposed (no picture)

Today (docs/M0-AUDIT.md 174): in WIND the pick sounds nothing itself. It knocks each note's pendulum as it passes,
and two pendulums that meet both sound. A slow pick knocks them so little that they seldom meet: nothing, then a
burst once it is spun fast. The LFO alone, at full depth, gives nothing in ten seconds.

PROPOSED:
- A pendulum sounds by itself each time it swings through its place of rest, at a strength set by how far it is
  swinging. Two that meet still both sound.
- A pendulum swinging less than a small amount is silent, so WIND falls quiet and does not tick for ever.
- To be measured by the builder against these aims, by the same count as audit 174:
  - half a turn a second: 1 to 3 notes a second, none stronger than 45;
  - 2 turns a second: 7 to 11 notes a second (9 today);
  - 8 turns a second: 25 to 35 a second (30 today), the strongest at 127;
  - the pick stopped: the notes thin out and end within 4 seconds;
  - the LFO alone at full depth, no push: at least 1 note a second.
- CHIMES is not changed. An old project's WIND sounds different: that is the point of the change.

## Answered by the owner, 13 Dec 2026

1. After a bake through the effects, the effects are switched off (kept, not removed).
2. The bake writes into this clip only. No choice of a new clip now.
3. WIND: a pendulum sounds by itself, as proposed. The pick does not sound the notes.
