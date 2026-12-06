# Devices plan: all eleven groups built. The final report for the owner

Every group in docs/DEVICES-PLAN.md section 6 is built, checked and installed on the Move. Each has:
- an audit section in docs/M0-AUDIT.md (sections 140 to 152);
- a *Changed in group N* note in the plan;
- a report in this folder (group1-report.md to group11-report.md).

**Nothing is committed or pushed.** The Move was backed up before each install. The last backup is
BackupSets/feverdream-move-20261205-before-152.

Below are the questions left open, one group at a time. Each has a default: what is built now, which stays unless you
say otherwise. You can answer "defaults" to keep them all.

## Group 1: the MIDI effect zone, MONITOR, TRANSPOSE, SCALE, CHANCE, MONO, HARMONIZE

1. **Two `+` boxes on the belt:** one left of the sound for MIDI effects, one right for audio effects. A MIDI effect
   has no swap button in the page; SWAP FOR is in its right-click list. *Default: keep.*

## Group 2: ARP, REPEAT, CHORD, RANDOM NOTE, SELECT

2. **Firmware slips not copied:** the arp keeps no place when keys change, and MOD PAT's reset does not move the
   transpose pattern. CHORD's DEGREE adds to the note's degree instead of doing nothing. Chords play at the note's
   velocity, not always at 100. *Default: keep the fixes.*
3. **Shift + Step 11** switches the track's first ARP or REPEAT on and off. *Default: keep.*

## Group 3: modulators and mapping

4. **A mapping's depth change is not a step of undo**; adding, moving or removing a modulator is. *Default: keep.*
5. **A modulator's own values cannot be locked to a step.** *Default: keep for now.*

## Group 4: macros and racks

6. **Macros on every track kind**, 2 to 16 in steps of two. *Default: keep.*
7. **A modulator cannot move a macro yet.** *Default: leave it for a later group.*
8. **The rack folders keep their old names** (`chains/`, `synth-chains/`) so saved chains stay where they are; the
   lists call them RACKS. *Default: keep.*

## Group 5: CHORALROOT, RAKE, GRIII

9. **GRIII's licence:** built with the Euclid engine only, with no Grids maps copied. *Default: Euclid only until
   the licence is settled.*
10. **CHORALROOT's modes share RATE, DIV, ORDER, RANGE and GATE.** The SECRET chords and the twelve PATTERNs are my
    own; Strum 2 and Arp 2 are left out (cr_move.c was not here). *Default: keep; send cr_move.c to check against.*
11. **CHORALROOT's pad layout on the Move is not built.** Its chord keys are on steps 1 to 8. *Default: build it
    next.*
12. **RAKE:** no fade on a chord change, no LFO sync, and a push is not a step of undo. *Default: keep.*
13. **ARP CHORD and PWR CHORD steps go up by OCT DIST each pass**, by the plan's pitch rule. *Default: keep.*

## Group 6: ZONES

14. **Sounds are read whole up to 6 seconds**; a loop past that plays once through. *Default: keep.*
15. **On the Move, a sound is added on the key its name ends in** (or past the highest zone), without waiting for a
    pad. OPEN AS ZONES and DUPLICATE are in the page only. *Default: keep.*
16. **FILTER ENV follows the level's envelope** (one envelope, not two). *Default: keep.*

## Group 7: JUNE

17. **The ranges chosen by ear** (filter ENV ±9 octaves, LFO ±4 octaves, HPF steps, the chorus speeds).
    *Default: keep; tell me any that feel wrong.*
18. **The `.syx` import is not built.** *Default: leave it out until a real dump can check the bits.*
19. **A pad's pressure is now the track's pressure** (the most of its pads held). *Default: keep.*

## Group 8: QUARTET

20. **A cable is read one sample late**, so any output can go anywhere with no order to settle. *Default: keep.*
21. **What full strength means** (an octave into a pitch, five octaves into a cutoff, and so on), chosen by ear.
    *Default: keep.*
22. **The TUNE page** (FINE, SYNC, GLIDE) was added on the Move, since OSC had no room. *Default: keep.*

## Group 9: WAVES

23. **Six voices and 16 unison readers**, not eight and 32, so it stays near 10 % of a block. *Default: keep.*
24. **The page makes tables on the audio thread.** A first use, or a TABLE CUT change with many sounds, can glitch
    (about 0.8 s for sixteen). *Default: move it to a worker in a later step.*
25. **The forty tables and their names.** *Default: keep.*

## Group 10: STRUM

26. **Chord shapes are found by a search, not taken from a table**, and can be edited in the large view.
    *Default: keep.*
27. **Chord pads latch.** Their rows are triads, sevenths, and sus4 (sus2 where the fourth is not perfect).
    *Default: keep.*
28. **A lock on CHORD holds until the next lock or the end of the pass.** *Default: keep.*
29. **In the page a click plucks at PICK POSITION**, not where it lands, and a finger goes on the neck with a click.
    *Default: keep.*

## Group 11: EVIL GENIUS (built as approved, speech left out)

30. **Flat pages:** twelve pages (PAL 1 to 3, OSC 1 to 3, FILTER, FILTER ENV, ENV 1 to 3, VOICE), not five that
    change when pressed again. *Default: keep.*
31. **OWN's LENGTH and LOOP are knobs 1 and 2 while a step is held**, not knobs of the page. *Default: keep.*
32. **Not carried over from the firmware:** the modulation slots, DRIVE, CRUSH and PAN (the plan said so; no
    stand-in). *Default: keep.*
33. **OWN takes in what was playing** the first time it is chosen, at DEPTH 100 %. A shape at DEPTH 0 is taken at a
    quarter (chords), a half (pitch) or whole. Turning WAVE on past OWN gives DEPTH back. *Default: keep.*
34. **OWN on a pitch is whole semitones within two octaves.** A vibrato under half a semitone seeds as nothing, and
    RANGE 3 chord notes above 24 semitones are held at 24. *Default: keep.*
35. **No playing-step light for OWN on the Move.** The steps show the shape, not where it plays. *Default: keep.*
36. **The large view draws the machine at one dot a cell** unless the window is very wide (about 790 dots: wider
    than an 1800-pixel window). The plan said two dots. *Default: keep. Or: two dots always, with the frames
    narrower.*
37. **The level's range is −24 to +12 dB**, as the other synths have it, and **S&H changes once a cycle** (eight
    steps), as the firmware's does. *Default: keep.*
38. **The filter's ENV at 100 % sweeps the whole cutoff range** (0 to 2047 on the chip) over the envelope.
    *Default: keep; say if it should reach less.*

## Not done, and known

- Speech (SAM) for EVIL GENIUS: left out at your word; it has no licence.
- CHORALROOT's pad layout on the Move (question 11).
- The page's tables off the audio thread (question 24).
