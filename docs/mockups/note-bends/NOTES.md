# Note bends: a bend and a pressure for every note of a step

A mock-up, approved to build on 23 December 2026 ("Mockup seems pretty good to build"). The build is audit 809 in `docs/M0-AUDIT.md`. `python3 docs/mockups/note-bends/build.py` writes `index.html`, one file with everything in it.

## What was asked

- "Since we can do Per-note pitchbends now. How could MPE work inside of our main seq step sequencer?"
- "Your MPE suggestion seems cogent. Lets mock it up"

## The design

Every note of a step carries a small shape of its own:

| Knob | Name | What it is |
| --- | --- | --- |
| 1 | START | how far off its pitch it begins, up to 24 semitones each way |
| 2 | IN | how much of the note it takes to come to its pitch |
| 3 | OUT | how much of the note the way to its end takes |
| 4 | END | how far off its pitch it ends; NEXT while TO NEXT is on |
| 5 | TO NEXT | it glides to a note of the next chord |
| 6 | CURVE | slow first, straight, fast first |
| 7 | PRESS START | how hard it is pressed at its start |
| 8 | PRESS END | how hard it is pressed at its end |

With no step held the knobs set the shape new notes get, as TRIG does for its values. Shift turns START and END by tenths. Delete and a knob sets that value back.

**On the Move**

- Step held, wheel pressed: TRIG, as today. Pressed again: BEND. Pressed again: back. The page stays when the step is let go. The wheel's turn stays the notes' length.
- On BEND the pads of the step's notes are lit and all of them are chosen. A tap on a lit pad chooses that note alone, the same again chooses all. A dark pad adds its note, as on every page. Notes are taken away on the other pages.
- The notes a glide will land on are blue.
- The screen shows the notes at their pitches and their lines over time; the next chord stands at the right edge. The line is thicker where the note is pressed harder. A knob touched has the usual card.

**In the browser**

- NOTES and BEND over the roll. In BEND the notes stay where they are; each has a line with an end to drag at either side. Pulled on to the next chord, the right end catches there: TO NEXT.
- The two green dots of a chosen note are IN and OUT. A click chooses a note, a double click its whole chord.
- A lane under the roll has the pressure, a ramp for each note. The chosen notes' eight values stand at the left.

**To next**

- It is worked out when it plays, from the notes the next step has then, going round the loop. No two lines cross and the ways are the shortest there are together.
- The note lasts until it lands. Notes of the next chord that nothing glides to are struck.
- Shapes are kept as distances, so a transposed clip keeps them. The BEND lane still bends the whole track, and a note's own bend is added to it.

## Three choices, settled

1. When a glide lands the voice carries on, as SLIDE does today. The page's switch plays the other way too, the next chord struck; that one is not built.
2. The second press of the wheel opens BEND. A third goes back.
3. A lit pad chooses its note on BEND, and does not take it away there.

## For the build

- Order: shapes by hand on both sides; then recording (pads sense pressure each on its own, none is recorded today); then a controller's own bends coming in.
- The shape is kept in the note itself (`fd_note`, `core/core.h`), so that every copy, move and undo takes it along. An older beta that saves such a project drops the shapes, so say so in the release notes.
- Pressure rests at 0 in the engine, not at the 50 % drawn here: a plain note stays as it is today. Where nothing on the instrument listens to pressure, the first pressure set on a note links it to the filter, as a mapping that can be seen and undone.
- The bends for each note (audit 807) have 64 places, all taken by the MIDI effect slots. The sequencer's notes need places of their own.
- SLIDE today bends only the newest voice, and samplers do not slide. TO NEXT needs every voice that can bend for itself.
- A kit's pads do not bend: the page is not offered there. An instrument without a bend for each note takes the pressure only, or neither; the page has to say which.
- MIDI OUT with MPE on sends the shapes out.
- Words for everything, one undo step for one touch of a knob or one drag.

## Limits of the mock-up

- The sound is a stand-in synth in the page. SEQ's other pages, velocity, micro timing and the knobs outside BEND are pictures of today's screens.
- The clip is one track, 16 steps, four chords. A glide that would need more notes than the step has lets two land on one pitch.
