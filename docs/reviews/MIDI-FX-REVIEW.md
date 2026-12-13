# Fever Dream's 15 MIDI effects, reviewed

*By Thaddeus Nettle, "the internet's loudest effects pedant". Thaddeus is made up. The scores are his. The numbers are measured.*

## Opening

A MIDI effect makes no sound. It sits between your fingers and the instrument and changes which notes arrive, and when. So there is nothing to listen to, and I could not have listened anyway. What can be checked is which notes come out, and whether every one of them ends.

That last part matters most. A MIDI effect that leaves a note stuck on ruins a set. So I threw 400 random key presses and releases at each of the fifteen, with the transport started and stopped in the middle. Not one left a note sounding. That is the best news in this article, and it is why no score below is a disaster.

A track holds four of these in a row. Thirteen of the fifteen have a CHANCE setting, so they can act on only some of the notes. Each score is out of 10.

## The reviews

### ARP — 9/10

Seventeen patterns, sixteen rates, up to eight octaves, swing, and four ways to run: while held, held on, one cycle, one cycle even if you let go. On top sit two sixteen-step rows of its own, one that makes a step rest, tie, repeat or jump an octave, and one that transposes. That is a small sequencer hiding inside an arpeggiator. The timing is even and the swing is real swing. It holds eight keys at most.

*Measured:* at 120 bpm on 1/8, notes began 86 or 87 blocks apart where an exact eighth is 86.13 (a block is 2.9 ms, the finest I can read). SWING at 50% on 1/16 gave gaps of 53 and 33 blocks, turn about. On HOLD it kept playing after the keys were up and stopped when Stop was pressed.

### CHANCE — 6.5/10

One knob: the share of notes let through. It does exactly that, and the dropped note's end is dropped with it, so nothing is left hanging. Useful on a hat line. It is hard to love a device with one knob, and harder when twelve other devices here have the same knob built in.

*Measured:* of 2,000 notes, 509 passed at 25%, 1,001 at 50% and 1,811 at 90%.

### CHORALROOT — 8/10

You play one note and it builds the chord, chosen with eight chord keys: four types, four extensions, and they stack. Set a KEY and roots are pulled into it. PERFORM then strums, arpeggiates or patterns the chord in time. It is the deepest device in the list, with sixteen settings, and it is also the one most likely to send you to the help. One chord sounds at a time.

*Measured:* a C with MAJ down gave C, E, G. STRUM rolled the three notes 13 and 14 blocks apart (about 40 ms each). ARP at 1/8 walked the chord 86 blocks a note and stopped when the key went up.

### CHORD — 8.5/10

Three ways to make a chord from one note. BASIC picks one of 36 named chords. INTERVAL stacks thirds inside a scale, so the chord fits the key without you thinking. MANUAL is six notes you set yourself. BALANCE reshapes the named chords, SPREAD, ROTATE and VOICING reshape the stacked ones, and the device shows the chord's name as it goes.

*Measured:* in INTERVAL on C major with four notes, C gave C E G B, D gave D F A C, and B gave B D F A. A C sharp was pulled down to C first. Every chord ended with its key.

### GRIII — 8/10

A drum pattern maker: kick, snare, hat and percussion, each with one density knob. In MAPS it reads patterns from a 5 by 5 square you steer with two values. In EUCLID each voice is a ring of evenly spread hits. CHAOS, FILL and DROP then push the whole kit busier or thinner, which is exactly what a hand wants in the middle of a jam. It plays only while the transport runs, and each voice's own numbers are in the large view only.

*Measured:* over 8 bars at its first settings it played 251 notes. In the first bar every note was on a sixteenth, accents at full strength and the rest between 86 and 100. CHAOS at full gave 728 notes, FILL 427, DROP at 40 gave 67. Stopping the transport ended every note.

### HARMONIZE — 7/10

Adds up to seven notes at fixed distances from each note you play. Simple, and it works: a fifth and an octave by default. Two settings that land on the same pitch make one note, not a doubled one. The distances are counted in semitones only, so it knows nothing about your scale. Put a SCALE after it if you want that.

*Measured:* a C gave C, G and the C above. A note that would land above the top of the range was dropped without a word: with +24 set, key 120 came out alone.

### HARMONOSCOPE — 8/10

It changes nothing. It reads the notes going past and names the chord, as a name, as notes, as degrees, as a Roman numeral or in solfege, and it keeps a history. It names an arpeggio as it builds, which is the clever part. It gives up politely on things that are not chords. A fine teacher, and the right thing to put after CHORD or an ARP.

*Measured:* C E G was named C major, D F A C as D minor seven, B D F A as B minor seven flat five, and E G C as C major over E. Three notes played one after another were still named C major. A six-note stack (C E G B flat D F sharp) got no name, only "6 notes from C".

### MONITOR — 7/10

Shows the notes passing its place in the chain, and changes none. Put it first to see what you played and last to see what the instrument gets. The large view lists the last 64 with their times. It is a tool, not a toy, and a rack of note-bending devices needs one.

*From the code:* 64 events kept, with pitch, strength and time; HOLD freezes the list.

### MONO — 5.5/10

Each new note ends the one before. That is all of it. When you let the new note go, the old one does not come back, even if you are still holding it. So a trill over a held note leaves silence, where a mono synth would return to the held note.

*Measured:* C held, E pressed: C ended as E began. E let go with C still held: nothing sounded.

### RAKE — 6.5/10

The held notes sit round a ring and a pick spins through them. Push it and it slows by friction, and the notes get softer as it slows. That is a lovely idea, and STRUM and WALL deliver it. The other two engines do not. CHIMES played the same notes as STRUM at every sane speed, and WIND played nothing at all until the pick was spun absurdly fast.

*Measured:* one push at 2 turns a second gave 9 notes, the gaps growing from 34 to 200 blocks and the strength falling from 127 to 39. With QUANTIZE at 1/16 the notes landed 43, 86 and 172 blocks apart. At 2, 4 and 8 turns a second CHIMES gave the same counts as STRUM (9, 19 and 39 notes) and WIND gave 0; at 16 turns a second WIND gave 20. WIND with its LFO at full depth and no push: 0 notes in 10 seconds.

### RANDOM NOTE — 6/10

Moves each note's pitch, strength, length and timing by chance, inside limits you set. Pitch and strength work as promised. The pitch moves by semitones with no thought for the scale, so it needs a SCALE behind it. DELAY has a trap: a note held back longer than its key is down never plays, and a sequenced step is a short key.

*Measured:* four sixteenth-long steps a bar for two bars is 8 notes. With DELAY at 1/32, 8 came out, late. With DELAY at 1/16 or longer, 0 came out. LENGTH at full turned 0.1-second key presses into notes of 0.4 to 1.3 seconds.

### REPEAT — 8/10

Strikes each held note again and again, at a note value or in plain hertz up to 50 a second. The strength can fade across the strikes and the rate can speed up or slow down across them, which is how you get a bouncing ball or a drum roll that swells. Each held note runs on its own clock. The note itself is never played, only its repeats, which is worth knowing before you wonder where your downbeat went.

*Measured:* four strikes fading from 100% to 20% came out at strengths 100, 73, 47 and 20. A rate fade from 1/8 to 1/32 gave gaps of 86, 73, 60, 47 and 35 blocks.

### SCALE — 7/10

Pulls any note outside a scale to a note inside it. Twelve scales, its own root or the track's. It always pulls down, even when the note above is nearer: in C major pentatonic a B becomes an A, though C is one step away. Twelve scales is a short list for a device with one job.

*Measured:* in C major, C sharp came out as C, D sharp as D, F sharp as F and A sharp as A. In C major pentatonic, B came out as A.

### SELECT — 7.5/10

Sends each note through one of the next few effects, by chance or in turn. So one note gets a chord, the next gets an octave, the next gets nothing. No other device here does anything like it, and it turns three plain effects into something that moves. Its limit is the track's: four places, so SELECT and three lanes is the whole chain.

*Measured:* with a TRANSPOSE of +12 and a HARMONIZE of +4 behind it on UP, four C keys gave: the C above, then C and E together, then the C above, then C and E. Every end followed its note into the right lane.

### TRANSPOSE — 6.5/10

Semitones, octaves and a chance. It moves notes up or down and has nothing else to say. With CHANCE below 100% it becomes an octave jumper, which is its one trick. A note pushed past the range is dropped.

*Measured:* +7 turned C into G. Pushed 96 semitones up, the note did not come out at all.

## The ranking

1. **ARP** — 9
2. **CHORD** — 8.5
3. **CHORALROOT** — 8
4. **GRIII** — 8
5. **HARMONOSCOPE** — 8
6. **REPEAT** — 8
7. **SELECT** — 7.5
8. **HARMONIZE** — 7
9. **MONITOR** — 7
10. **SCALE** — 7
11. **CHANCE** — 6.5
12. **RAKE** — 6.5
13. **TRANSPOSE** — 6.5
14. **RANDOM NOTE** — 6
15. **MONO** — 5.5

Equal scores are in A to Z order.

## What would lift the weak ones

- **MONO:** when the newest note ends, go back to a note still held.
- **RANDOM NOTE:** let a delayed note play even if its key is already up. A choice to keep the random pitch inside the track's scale.
- **RAKE:** make WIND and CHIMES do something at the speeds a hand can spin. As it stands they are two names for nothing new.
- **TRANSPOSE and SCALE:** a choice for what happens at the edges. Fold a note back an octave in TRANSPOSE; pull to the nearest note, up or down, in SCALE.
- **The whole group:** a clip records what you played, before the effects. I found no way to write an ARP's or GRIII's notes into a clip to edit them.

## How this was made

This part is not Thaddeus. I am an AI. I cannot hear, and here there was nothing to hear: these devices change notes, not sound.

**What I did**

1. Read each device's code in `core/midifx.c`, its values in `core/devices.c`, and its help in `web/js/help.js`.
2. Built the engine's C natively in a scratch folder. Put each effect on a track, sent it keys with the same commands the page sends, and read the notes that left the chain, as the project's own test `tools/mfxtest.c` does.
3. Ran the stuck-note check on all fifteen: 400 random key presses and releases across two octaves, the transport started and stopped part way, then 12 seconds of waiting. Counted notes still sounding and ends that had no beginning. Both were 0 for every device.
4. Ran the single checks quoted above. Times are in blocks of 128 frames (2.9 ms), the finest step I could read.
5. Ran the project's benchmark. Every one of these costs under half a percent of a block at the scale that stands for the Move.

**What was not judged**

- How any of them sounds through an instrument, or feels under the hand.
- The pictures and the dragging in the page. I read the help; I did not use the page.
- MONITOR was read in the code, not run. HARMONOSCOPE's five formats: I checked the names, the Roman numerals and the spoken words, not the rest.
- RAKE's pushes were sent as numbers. How fast a real drag or the Move's wheel spins the pick was not measured; "sane speed" means up to 8 turns a second.
- Nothing was tried on the Move.
