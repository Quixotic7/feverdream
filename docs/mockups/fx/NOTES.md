# Audio FX after the review: notes for the build

Pictures: `<name>-before.png` (today) and `<name>-after.png` (to build), `new-<name>.png` for the four new effects, all in this folder at 2x.
Drawn by `render/gen.py` then `render/fill.py`; exact positions and sizes are in those scripts, in dots. A lime bar in a picture marks what is new or changed; it is mark-up and is not built.
Every device stays 156 dots tall. No AFTER panel is wider than the device is today, except CHORUS (156, was 130).

Decided by the user on 12 Dec 2026: DRIVE and COMP panels approved; CRUSH stays; LOFI gets no new knobs; DESTROY has its picture at the left and its knobs in a grid; lower controls sit under upper ones; TAPE ECHO, ECHO and CASSETTE follow pictures the user sent.

## Delays

### DELAY (`delay`), review 4 of 10, IN THE BUILD, PROPOSED
- Review: At WIDTH 100% the right input is never written to the line. Moving TIME under a held note makes hash. TIME stops at a half note where the other delays go to two bars.
- In the build: A right-only sound echoes like a left-only one (was silence; at WIDTH 70% it was 10.5 dB under, now 2.5 dB). TIME turned under a note: hash 92 dB under it (was 49 dB).
- To build: TIME's list goes on to two bars. No new control: the panel is the same.

### ECHO (`echo`), review 7.5 of 10, IN THE BUILD, PROPOSED
- Review: The delay to use. PING does nothing to a centred sound, FEEDBACK tops out at 95% and there is no freeze.
- In the build: PING: a sound in the middle now echoes left first, then right (was the same echo on both sides).
- To build: FREEZE holds what is in the line and shuts the input. PRESETS in the header: CAT DELAY becomes one of them. After the picture sent on 12 Dec: a lane for each side with its tag, so PING is seen; TIME and FREEZE set off by rules.

### CAT DELAY (`cat-delay`), review 2.5 of 10, RETIRE
- Review: Set to the same values as ECHO its output is the same, to the last bit. Make it a preset of ECHO.
- To build: Retired. It becomes a preset of ECHO (OFFSET 0, STEREO, WOBBLE 0). An old project opens it as ECHO.
- Open: Its TONE reaches 220 Hz where ECHO's stops at 300: ECHO's TONE would have to go down to 220 for the swap to be exact.

### TAPE ECHO (`tape-echo`), review 7 of 10, PROPOSED
- Review: The most character of the four. The trap: saturation pushes the loop's gain past one, so in the top quarter of FEEDBACK the repeats grow, and nothing marks where.
- In the build: Words only: FEEDBACK's help now says the echoes feed themselves up there. The sound is as it was.
- To build: A red end on FEEDBACK's arc where the echoes feed themselves. A LOOP bar that shows the loop's gain against X1 and moves with SAT. Laid out after the mock-up sent on 12 Dec: a deck with full spools over the echoes, LOOP and TIME in a column beside it, six knobs spread below.
- Open: The runaway itself stays: the review calls it character.

## Reverbs

### REVERB (`reverb`), review 4.5 of 10, IN THE BUILD, PROPOSED
- Review: The main reverb and the weakest of the three: the grainiest tail, SIZE clicks when moved while it rings, no low cut, no movement in the tail.
- In the build: SIZE turned under a held note: clicks 85 dB under it (was 38 dB). At rest it is bit for bit the reverb it was.
- To build: LOCUT and MOD knobs. A denser tail (more all-passes): the picture shows it filling sooner.
- Open: The denser tail changes the sound of every project that uses REVERB. It needs a listen before it is built.

### CAT VERB (`cat-verb`), review 5 of 10, PROPOSED
- Review: A fine quick room. SIZE is misnamed: the lines never change length, it only sets the feedback. No predelay and no low cut.
- To build: SIZE is renamed DECAY, which is what it does. PRE and LOCUT knobs added.

### BLACKHOLE (`blackhole`), review 6.5 of 10, PROPOSED
- Review: A drone machine filed under reverb. It cannot be short (8 s at the least), and the two sides never meet: a sound on the left rings only on the left.
- To build: CROSS: how much each side feeds the other. GRAVITY gets a short end: about 1 s at 0 (8 s today).
- Open: The 1 s is a first guess to be set by ear.

## Dynamics

### COMP (`comp`), review 6 of 10, PROPOSED
- Review: The honest compressor. Attack fixed at 4 ms with no look-ahead, no mix, no soft knee, no way to listen to another track.
- To build: ATK, KNEE and MIX knobs (ATK and MIX come from CAT COMP). KEY chooses what it listens to: this track, another track or a return. LOOK turns look-ahead on. LOOK sits under the held-back readout. This panel was approved on 12 Dec.
- Open: Seven knobs is past the few-knobs rule: KNEE is the one to drop. KEY needs new routing in the engine.

### CAT COMP (`cat-comp`), review 4 of 10, RETIRE
- Review: It has ATTACK and MIX, and wastes them: blind to a sound that is out of phase between the sides, gain worked out every 16 frames, +3 dB at its default MIX.
- To build: Retired. ATTACK and MIX move to COMP. An old project opens it as COMP with the same settings.

### DUCK (`duck`), review 3 of 10, PROPOSED
- Review: A ducker that hears only its own track, so it cannot do the one job its name promises: dip the bass under the kick.
- To build: KEY chooses the track or return it listens to. HEAR plays the key by itself. The picture marks each hit of the key under the dip it makes.
- Open: The largest piece of work on this board: an effect that reads another track's sound is new routing in the engine and on the Move.

### LIMIT (`limit`), review 5 of 10, IN THE BUILD, SAME CONTROLS
- Review: The ceiling is exact, but the sound comes out late by twice RELEASE, each side is limited by itself, and turning RELEASE restarts it with a dip.
- In the build: 1.5 ms late at any RELEASE (was up to 200 ms). The right falls with a loud left. A turn of RELEASE: 0.1 dB (was a 12.6 dB dip). The ceiling is still exact.

### GATE (`gate`), review 7 of 10, PROPOSED
- Review: Locked to the song's clock, done properly. The limit: every pulse is the same. No pattern, no swing, no shift off the beat, no dotted rates.
- To build: The picture becomes 16 steps to click on and off. SWING and SHIFT knobs. RATE's list gains dotted lengths (not seen in a still).

## Dirt

### DRIVE (`drive`), review 5 of 10, PROPOSED
- Review: One curve, never clean, no oversampling, and the defaults make everything 10.6 dB louder, so each time you add it you reach for the fader.
- To build: A curve chooser: SOFT, HARD, FOLD. The chooser, AUTO and 2X sit in the band under the knobs; MIX stays beside the curve. This panel was approved on 12 Dec. AUTO holds the output level as DRIVE rises (on as it comes). 2X turns oversampling on.
- Open: AUTO changes how loud DRIVE is in old projects unless it is off for them.

### CRUSH (`crush`), review 3.5 of 10, IN THE BUILD, SAME CONTROLS
- Review: A bad way of rounding: one of its levels is zero, so it is also a gate and cuts every tail and fade dead.
- In the build: It rounds as LOFI does. A -12 dBFS sine at full BITS: 0.249 out (was silence). Silence in is still silence out.
- Open: Decided 12 Dec: CRUSH stays, and this look is approved.

### LOFI (`lofi`), review 8 of 10, PROPOSED
- Review: The crusher the other three should have been. Missing: a MIX, an output level, a tone filter after the damage. The defaults add 7.6 dB.
- To build: Decided 12 Dec: no new knobs. LOFI keeps its eight, and the picture grows so the device fills its height.
- Open: Not taken up: the review's MIX, output level and tone filter.

### CAT LOFI (`cat-lofi`), review 2 of 10, RETIRE
- Review: The fourth bit-crusher of four, and the worst: never clean, the top half of RATE does nothing, and at 1 bit it rounds most sounds to silence.
- To build: Retired. LOFI does all of it. An old project opens it as LOFI with BITS, RATE and MIX carried over.

### DESTROY (`destroy`), review 5.5 of 10, IN THE BUILD, PROPOSED
- Review: Eight stages in a row, and fun. It leaks DC with silence going in, and its defaults make a sound 10.2 dB louder.
- In the build: Silence in gives silence out (was a steady 0.048, and 0.36 at full DRIVE).
- To build: AUTO holds the output level as the stages are turned up. Laid out as asked on 12 Dec: a picture nearer square at the left, the knobs in a grid at its right; 52 dots narrower than today.

### CASSETTE (`cassette`), review 6 of 10, IN THE BUILD, PROPOSED
- Review: The parts are right. But the sound comes out 12 ms late, so MIX under 100% combs; the hiss never stops, even on a silent track; DROP at full rarely drops far.
- In the build: At MIX 50% there is no hole (was -19.8 dB at 215 Hz): the dry sound now waits the same 12 ms.
- To build: HISS GATE: hiss only while sound passes (on as it comes). DROP at full reaches silence. Drawn after the picture sent on 12 Dec: one cassette in line over the hiss, HISS as a list.

## Tone

### FILTER (`filter`), review 6 of 10, PROPOSED
- Review: A decent filter, one mode short of interesting: no 24 dB slope, no notch, no drive, and nothing turns the level down as RESONANCE rises.
- To build: NOTCH joins the modes. A 12 / 24 slope switch. A DRIVE knob. Not seen in a still: the level is held as RES rises.

### EQ (`eq`), review 6.5 of 10, SAME CONTROLS
- Review: Flat, it passes the sound bit for bit, and the curves measure right. Fixed corners are fine for four knobs on the Move. It lives on speed.

### EQ 8 (`eq-8`), review 9 of 10, PROPOSED
- Review: The best effect here that makes a sound. There is no 24 dB cut, only 12 or 48.
- To build: LOW CUT 24 and HIGH CUT 24 join a band's kinds, between 12 and 48. The panel is the same.

### DJ EQ (`dj-eq`), review 4 of 10, IN THE BUILD, SAME CONTROLS
- Review: "A band all the way down is killed." No: kill the lows and a kick drum sails through. It needs steep crossovers whose bands add back to the input.
- In the build: 24 dB crossovers that add back to the sound. LOW killed: 60 Hz is 29 dB down (was 4). HIGH killed: 8 kHz is 25 dB down (was 3). Flat, it still passes the sound as it came.
- Open: It costs 2.9 us a block where it cost 0.6.

## Movement

### CHORUS (`chorus`), review 4.5 of 10, PROPOSED
- Review: Three knobs, one copy a side, a straight-line read that dulls the copy, no tone, width or feedback. Merge it with CAT CHOR into one chorus with a second voice.
- To build: One chorus: RATE, DEPTH, VOICE (1 to 3), FDBK, TONE, WIDTH, MIX, a smooth read of the line, and a picture (it has none today). 26 dots wider than today: seven knobs do not fit its width.
- Open: Seven knobs. This is also the returns' chorus: the return would get the new one.

### CAT CHOR (`cat-chor`), review 5.5 of 10, RETIRE
- Review: The better of the two choruses, still one voice and one sine with no feedback, so it shimmers but never gets thick.
- To build: Retired into CHORUS: its TONE, WIDTH and smooth read move there. An old project opens it as CHORUS.

### FLANGER (`flanger`), review 5 of 10, PROPOSED
- Review: It is mono: one sweep drives both sides. No control for where the sweep sits, no offset between the sides, no sync to the tempo.
- To build: CNTR sets where the sweep sits. SPREAD puts the right side behind the left. SYNC ties RATE to the tempo. The picture draws both sides' sweeps.

### PHASER (`phaser`), review 5.5 of 10, PROPOSED
- Review: STAGES 1 is not a phaser, and odd counts dull the top. The notches are shallow as it comes (MIX 50%). One sweep drives both sides.
- To build: STAGES is a bar of 2, 4, 6, 8. SPREAD splits the sides. MIX comes at 100%.

### TREMOLO (`tremolo`), review 3.5 of 10, RETIRE
- Review: One shape, no sync, no picture, and its cycle lands somewhere else every time you play.
- To build: Retired. MOTION does tremolo in time. SPREAD moves to MOTION, and MOTION's FREE gives the rate in Hz that TREMOLO had.

### MOTION (`motion`), review 5.5 of 10, IN THE BUILD, PROPOSED
- Review: It takes the tempo and never the song's place, so it pulses at the right speed, somewhere off the beat, and somewhere else the next time.
- In the build: Locked to the song: its dip falls at 0.25 of the beat every time (was 0.25, 0.62 or 0.06 by where it began).
- To build: SPREAD (from TREMOLO). FREE lets RATE run in Hz, off the clock. The picture marks the beats.

### RINGS (`rings`), review 8.5 of 10, PROPOSED
- Review: The most fun per knob on the list. 2 kHz is a low ceiling for a ring modulator, the tone cannot follow the notes played, and feedback at full can overshoot.
- To build: KEYS: FREQ follows the notes played. FREQ runs out to 8 kHz. Not seen in a still: feedback is held under full level.

## Tools

### UTILITY (`utility`), review 8 of 10, PROPOSED
- Review: Nothing clever and nothing wrong. It has a balance but no true pan, and no small delay for lining tracks up.
- To build: BAL / PAN chooses what the knob does. A DELAY knob in milliseconds.

### WIDTH (`width`), review 8.5 of 10, PROPOSED
- Review: A widener that keeps its promise. One caution: at full spread each side gets louder while the sum does not, so watch the peaks.
- To build: PEAK reads how much louder each side is than the input (+3.5 dB at full spread).

### SCOPE (`scope`), review 9.5 of 10, PROPOSED
- Review: The best device here. Faults: the same knobs mean other things in other kinds, LIGHTHOUSE has one film, and the trigger has no single shot.
- To build: 1 SHOT: catch one sweep and hold it. Not seen here: a knob's name follows the kind (in ZOETROPE: PIXEL, MORPH, HITS).

### SPECTRUM (`spectrum`), review 8 of 10, PROPOSED
- Review: Boring, correct, needed. What it lacks is a second trace: left against right, or before against after.
- To build: COMPARE draws a second trace: PRE (before the chain) or L / R.
- Open: PRE needs the sound from before the chain: new routing, like DUCK's KEY.

## New effects (`new-<name>.png`)

### STUTTER (`new-stutter`), the reviewer's first of five
- A beat repeat: the biggest gap for a groovebox. Catch the last 1/4 to 1/64 note on the grid and loop it while held, on purpose. LOFI's FREEZE does this only by chance.
- HOLD catches the last LENGTH of sound, on the grid, and loops it for as long as it is held. LATCH keeps it going after one press. LENGTH runs from 1/4 to 1/64. CHANCE lets it catch by itself (0 as it comes). DECAY fades each repeat and PITCH drops each one. The picture shows what came in, the slice caught and its repeats.
- By the reviewer's reading most of the parts exist: LOFI has the buffer that catches sound and GATE reads the song's clock.
- The name: REPEAT is a MIDI effect already, so STUTTER stands in. What holds it on the Move: a pad or a step, since a knob is no thing to hold.
- Catches a slice on the grid and loops it while held
- LOFI's FREEZE, by chance only

### RESONATOR (`new-resonator`), the reviewer's third of five
- A comb or a bank of ringing filters that follows the track's notes, so drums or noise turn into pitched tones. RINGS cannot follow notes.
- KEYS on: it tunes to the track's newest note. CHORD chooses what rings over that note: ONE, OCTAVE, FIFTH, MAJOR, MINOR. TUNE moves it by semitones (with KEYS off, TUNE is the note). DECAY, TONE, MIX. The picture shows the note and what rings over it.
- By the reviewer's reading the engine already hands SCOPE the track's newest note.
- On a kit track, which pad's note does it follow? RINGS' proposed KEYS button also follows notes: RINGS shifts, this one rings.
- Ringing filters tuned to the notes played
- RINGS, which cannot follow notes

### PITCH (`new-pitch`), the reviewer's fourth of five
- Nothing in the list moves pitch by an interval: no octave down, no fifth up, no shimmer into a reverb. It is the heaviest of the five on the Move's processor.
- PITCH: an octave either way, in semitones. FINE in cents. FDBK feeds the shifted sound back in, for spirals that climb or fall. TONE, MIX. FOR chooses the window: DRUMS keeps hits sharp, TONES keeps chords smooth. The picture shows the sound and the shifted one.
- Elasticat's stretch code is in the tree and might serve. The reviewer had not read it, and neither have I.
- Its cost on the Move has to be measured before it is promised. It will come out a little late, by about its window.
- Moves the pitch by an interval; feedback for spirals
- Nothing

### NOISE GATE (`new-noise-gate`), the reviewer's fifth of five
- A gate by level: it opens when the sound is loud and shuts when it is quiet. GATE is a pulse gate only, so there is no way to cut noise or tighten a drum tail. The smallest to build.
- THR is the level that opens it: the dotted line, to drag in the picture. HOLD keeps it open a while after the sound falls under. REL is how fast it shuts. FLOOR is how far it shuts, down to silence. The picture shows the sound, bright where it passes; the meter shows what is held back.
- The name beside GATE: NOISE GATE here, or GATE becomes PULSE GATE and this one takes the plain name.
- Opens when the sound is loud, shuts when it is quiet
- GATE, which only pulses
