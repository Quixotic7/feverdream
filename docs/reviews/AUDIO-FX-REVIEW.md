# Fever Dream's 33 audio effects, reviewed

*By Thaddeus Nettle, "the internet's loudest effects pedant". Thaddeus is a made-up critic. Any likeness to a real reviewer is a matter of tone only.*

## Opening

Hi, everyone. Thaddeus Nettle here, and today I am reviewing every audio effect in Fever Dream. All 33. Nobody asked me to stop at ten.

First, the shape of the pile. Sixteen of these are the engine's own. Seventeen came over from Elasticat. Nobody merged the two families, so the list has four delays, four bit-crushers, three reverbs, three EQs, two choruses, two compressors and three boxes that wobble the level. Some twins are fine. One pair is the same device twice, to the last bit. I measured it.

What I look for: does it do what its name says, does it do it cleanly, does it have the controls the job needs, and would I miss it if it were gone. A number out of 10 for each. A 5 is "works, I would pick something else". Praise is rationed.

The reviews are in the order of the device list. Under each one is a line of what was measured. The rankings come after.

## The reviews

### BLACKHOLE — 6.5/10

A drone machine filed under reverb: four drifting all-pass delays a side in a loop, held in check by a limiter. It cannot be short, whatever the help says about a GRAVITY of 0 fading "fairly quickly". The two sides never meet, so a sound on the left rings only on the left, and with MOD at 0 a centred sound gets a mono tail. For ambient people it is an 8; as the list's big reverb it is a 5. Let the sides feed each other and give GRAVITY a short end.

*Measured:* shortest tail (SIZE 0, GRAVITY 0) takes about 8 s to fall 60 dB; the defaults about 20 s; GRAVITY 100 falls 0.25 dB a second; separate echoes for the first 100 ms, smooth after 0.5 to 2 s; a left-only hit leaves the right at -98 dBFS; MOD 0 with a centred sound: left and right identical; first sound 20 ms late at PREDELAY 0.

### CASSETTE — 6/10

Wow, flutter, hiss, crackle, drop-outs and a tone filter, and the parts are right. But the whole sound comes out late even with every control at zero, which the help does not say, so MIX under 100% combs. The hiss never stops, even on a silent track. DROP at full rarely drops far. For lo-fi beat makers who leave MIX at 100%.

*Measured:* 12 ms late; MIX 50% cuts a 22 dB hole at 135 Hz; hiss on silence -79 dBFS at the defaults, -56 dBFS at NOISE 100; WOW 100 bends 1 kHz by 26 cents either way, the same on both sides; lows -3 dB at 60 Hz, -12 dB at 30 Hz; DROP 100: the lowest level in 13 s was -26 dB.

### CAT CHOR — 5.5/10

The better of the two choruses: one delayed copy a side with WIDTH, a TONE filter and a smooth read of the delay line. It is still one voice and one sine with no feedback, so it shimmers but never gets thick. Like every Elasticat effect its MIX is an equal-power crossfade, so at this one's default of 50% the dry sound drops 3 dB the moment you add it. For pads. Give it a second voice.

*Measured:* the copy sits at 15 ms, give or take up to 12 ms, at 0.05 to 8 Hz; it is 1.9 dB down at 15 kHz at full depth (CHORUS: 3.0); WIDTH 0 keeps a mono sound exactly mono.

### CAT COMP — 4/10

It has the two controls COMP lacks, ATTACK and a MIX for parallel compression, and then wastes them. It listens to half of left plus right, so a sound that is out of phase between the sides is not compressed at all, and a hard-panned one reads too quiet. The gain is worked out only once every 16 frames. At the default MIX anything under the threshold just comes out louder. Move ATTACK and MIX to COMP and retire this one.

*Measured:* same settings: in phase -11.6 dB, left the opposite of right 0.00 dB, hard left -5.9 dB; 50 Hz sine at the fastest attack and release: 8% distortion; default MIX 50%, under the threshold: +3.0 dB.

### CAT DELAY — 2.5/10

I set this and ECHO to the same values and compared the output: the largest difference was zero. It is ECHO with OFFSET, MODE and WOBBLE taken off. The one thing of its own is that TONE reaches down to 220 Hz where ECHO stops at 300. It works, which is why it is not a 1. Make it a preset of ECHO.

*Measured:* against ECHO at OFFSET 0, STEREO, WOBBLE 0, TONE 100%: maximum difference 0.

### CAT LOFI — 2/10

Bits, sample rate, mix: the fourth bit-crusher of four, and the worst. The top half of RATE does nothing (the help admits it), and even there it is not clean. At 1 bit it rounds most sounds to silence. As it comes, its whole effect is 3 dB more level. LOFI does all of this better; remove it.

*Measured:* RATE at the top, MIX 100%: a 10 kHz sine is 3.8 dB down with a false tone at 14 kHz only 6.5 dB under it; 1 bit: a sine at -6 dBFS or lower comes out silent; defaults: a 1 kHz sine +3.0 dB.

### CAT VERB — 5/10

Eight combs and four all-passes a side, fed the two sides summed to mono, with three controls. SIZE is misnamed: the delay lines never change length, it only sets the feedback, so it is a decay knob. No predelay and no low cut. I put it above REVERB for one reason: its tail measures much denser. A fine quick room on a snare.

*Measured:* tail 0.65 s to about 11 s at DAMP 0; graininess 7 to 9 (REVERB 25 to 36; smooth noise is 3).

### CHORUS — 4.5/10

Rate, depth, mix. One copy a side, a quarter cycle apart; the help's "two drifting copies" means one left and one right. It reads its delay line in straight-line steps, which dulls the copy, and there is no tone, width or feedback. The dry sound always stays at full, so there is no vibrato. It is the returns' chorus, which is the only reason to keep it apart from CAT CHOR.

*Measured:* the copy sweeps 9 to 23 ms; 3.0 dB down at 15 kHz at full depth; MIX 100% is 2.2 dB louder; a left-only sound gets nothing on the right.

### COMP — 6/10

The honest compressor: it reads the louder side, holds both back together, works the gain out every frame, and its curve is right. The attack is fixed at 4 ms with no look-ahead, so the front of a hit passes untouched. No attack knob, no mix, no soft knee, no way to listen to another track. Fine for holding a drum bus down. It needs CAT COMP's two extra knobs.

*Measured:* -6 dB sine, threshold -24 dB, 4:1: -13.0 dB (13.5 by the sum); at 20:1 the first 2 ms of a 0.9 burst pass at 0.90; 50 Hz sine: 2.9% distortion at the shortest release, 0.8% at the default.

### CRUSH — 3.5/10

Bits, rate, mix, and a bad way of rounding: it rounds to the nearest level, and one of the levels is zero. So it is also a gate, and every reverb tail or fade that passes through is cut off dead. LOFI rounds the other way and keeps quiet sound. In its favour it is clean at zero, leaves the level alone at its defaults, and has the MIX that LOFI lacks. Give it LOFI's rounding, or give LOFI its MIX and delete it.

*Measured:* BITS 100%: a -6 dBFS sine comes out at -7.8 dBFS, a -12 dBFS sine comes out silent; BITS 75%: a -40 dBFS sine comes out silent.

### DELAY — 4/10

The returns' delay, and it has a real bug: at WIDTH 100% the right input is never written to the delay line. A sound on the right gets no echoes at all, and at the default WIDTH its echoes are much quieter than a left-side sound's. It also reads its line at whole frames, so moving TIME under a held note makes hash. A centred sound does get a proper ping-pong and the tone filter in the loop is right, but TIME stops at a half note where the other three delays go to two bars. Write the right input, read the line smoothly, lengthen the list.

*Measured:* WIDTH 100%, right-only burst: silence on both sides; WIDTH 70%: right-only echoes about 10 dB under left-only ones; TIME moved under a 200 Hz sine: hash above 4 kHz at -47 dB (ECHO: -96 dB).

### DESTROY — 5.5/10

Eight stages in a row, from warble through drive, fold, saturation and crushing to a soft clip, each blended in by its amount, and it is fun. It also leaks DC: the drive stage has an offset and nothing after it takes it out, so the device puts out a steady level with silence going in. It is always late (the help says so) and much louder at its defaults. For industrial and noise people. One DC filter and a level that stays put would make it a 7.

*Measured:* silence in: -32 dBFS of DC at the defaults, -15 dBFS at DRIVE 100; in the page's engine a silent track with DESTROY on it put -34 dBFS of DC on the master; 6 ms late; the defaults make a -12 dB sine 10.2 dB louder; FOLD 100% on a 5 kHz sine: false tones at half the note's level.

### DJ EQ — 4/10

"A band all the way down is killed." No. Flat, it is perfect, but each band is made by taking a 12 dB filter's output away from the sound, and what is left falls off far too slowly. Kill the lows and a kick drum sails through; only the MID kill works. It needs steep crossovers whose three bands add back to the input; then the name will be true.

*Measured:* flat: zero difference; LOW killed, crossover at its default 138 Hz: 60 Hz -4 dB, 30 Hz -10 dB, 200 Hz +2 dB; HIGH killed at 4.3 kHz: 8 kHz -2.9 dB, 16 kHz -13.7 dB; MID killed: 800 Hz -24 dB.

### DRIVE — 5/10

One tanh curve, pushed up to 41 times, and never clean: at DRIVE 0 it still lifts quiet sounds, bends loud ones and dulls the top. The defaults make everything much louder, so each time you add it you reach for the fader. There is no oversampling, one curve, no bias and no filter before it. Fine for quick grit on a bass. It is the first effect most people will try, and it deserves a second curve and a level that holds.

*Measured:* DRIVE 0, LEVEL 80%: a -12 dB sine +2.2 dB, a full-scale sine 6.7% distortion; default TONE: -2.7 dB at 10 kHz; defaults: a -12 dB sine +10.6 dB; DRIVE 100%: a 5 kHz sine's false tones are 11 dB under it.

### DUCK — 3/10

A ducker that cannot hear the kick: the help says "It hears only its own track". So it is a compressor with odd knobs, and turned all the way up a steady sound switches itself off, which made me laugh. The one job the name promises, dipping the bass under the kick, it cannot do. The machine underneath takes a separate sound to listen to; here it is handed the track itself. Let it listen to another track and it jumps to a 7.

*Measured:* defaults, steady sine: at -6 dBFS it loses 7.6 dB, at -12 dBFS 3.0 dB, at -20 dBFS 1.1 dB; AMOUNT 100 and SENS 100: a -6 dBFS sine comes out silent.

### ECHO — 7.5/10

The delay to use: stereo, the right side's time from half to double the left's, ping-pong, wobble, a tone filter and a soft clip in the loop, times to two bars. It reads its line smoothly, so moving TIME bends cleanly. One real catch: PING does nothing to a centred sound at OFFSET 0, because both sides get the same sound and swap the same echoes. FEEDBACK tops out at 95% and there is no freeze. Feed PING's input to one side and this is an 8.5.

*Measured:* TIME moved under a 200 Hz sine: nothing above 4 kHz (-96 dB); PING, centred sound, OFFSET 0: left and right identical; a left-only note in PING: echoes go left, right, left; FEEDBACK 100%: the tail falls 0.9 dB a second at a quarter note.

### EQ — 6.5/10

Low shelf at 150 Hz, a bell from 200 Hz to 6 kHz, high shelf at 5 kHz, 15 dB each way. Flat, it passes the sound bit for bit, and the curves measure right. The shelf corners and the bell's width are fixed and there is no low cut, which is fine for four knobs on the Move. EQ 8 does all of it and more, so this one lives on speed alone.

*Measured:* flat: zero difference; LOW at full: +14.9 dB at 40 Hz; bell at -15 dB: -5.7 dB an octave either side.

### EQ 8 — 9/10

The best effect here that makes a sound. Eight bands of cuts, shelves, bells and a notch; stereo, left/right or mid/side with a set for each; ADAPT Q; the spectrum drawn behind; bands that glide when moved. OVERSAMPLE measurably fixes the squeezed shapes near the top, at a price: it rolls the very top off and makes the sound a little late. There is no 24 dB cut, only 12 or 48. Everyone will use this.

*Measured:* flat: bit-exact; LOW CUT 48 at 100 Hz: -48.2 dB at 50 Hz; a +12 dB bell at 12 kHz reads +2.9 dB at 15 kHz, and +5.7 dB with OVERSAMPLE; flat with OVERSAMPLE: -1.2 dB at 18 kHz, -5.3 dB at 20 kHz, 15 frames late.

### FILTER — 6/10

A 12 dB low-pass, band-pass or high-pass from 30 Hz to 18 kHz that stays stable when swept. Nothing turns the level down as RESONANCE rises, so a resonant sweep gets loud fast, and it does not self-oscillate. There is no 24 dB slope, no notch and no drive. It does not move by itself; you need a modulator device for a sweep. A decent filter, one mode short of interesting.

*Measured:* at the cutoff: -6.0 dB at RESONANCE 0, +24.4 dB at 100%; full resonance, noise peaking 0.25 in: 0.51 out.

### FLANGER — 5/10

A short delay swept by a sine, feedback either way to 90%, a tone filter. The feedback is strong enough to clip a hot sound. But it is mono: one sweep drives both sides. There is no control for where the sweep sits, no offset between the sides and no sync to the tempo. Put the right side a quarter cycle behind and it wakes up.

*Measured:* delay 0.6 ms plus up to 6 ms; centred sound: left and right identical; FEEDBACK +90%: +19.9 dB at the ringing frequency.

### GATE — 7/10

A pulse gate that reads the song's clock, and does it properly: started late, it still opens on the grid. Rates from a quarter to a thirty-second with two triplets; depth, width and soft or sharp edges; a bar that shows what passes. The limit is that every pulse is the same: no pattern, no swing, no shift off the beat, no dotted rates. Ready for trance chords and chopped pads. A 16-step pattern would make it an 8.5.

*Measured:* begun 0.37 beats into the song, it opens within 0.005 of a sixteenth of the grid.

### LIMIT — 5/10

The ceiling is real and exact. But the sound comes out late by twice the RELEASE time, and nothing I found in the engine makes up for it, so a limited drum track plays behind the others. The two sides are limited apart, so a hit on one side shifts the picture. Turning RELEASE restarts it with a dip. Fine where everything passes through it; a problem on one track among eight.

*Measured:* +18 dB of gain into a -6 dB ceiling: peak exactly -6.0 dB; late by 4 ms (shortest RELEASE), 13 ms (default), 200 ms (longest); a hit on the left changes the right by 0.00 dB; RELEASE turned once: the level dips 12.8 dB for a moment; shortest RELEASE, +9 dB of gain, 60 Hz sine: 3.5% distortion.

### LOFI — 8/10

The crusher the other three should have been: bits, drive, sample-hold, ring modulation, random holes, and a freeze that catches a piece in time with the tempo and repeats it. The chance is seeded, so a project plays the same way twice. Its 1-bit setting is done right, and with everything off it is bit-exact. What is missing: a MIX, an output level, and a tone filter after the damage. The defaults also make things a lot louder.

*Measured:* 1 bit: the output stays between -6.0 and -7.3 dBFS for inputs from -6 down to -46 dBFS, and silence stays silent; MOD DEPTH 100%: the original tone is gone (-122 dB); defaults: a -12 dB sine +7.6 dB.

### MOTION — 5.5/10

Tremolo, auto-pan and width in one box, from a thirty-second note to four bars, in sine, triangle or square. It says "in time with the tempo", and that is exactly as far as it goes: it takes the tempo and never the song's place. So it pulses at the right speed, somewhere off the beat, and somewhere else the next time. GATE reads the clock and gets this right. Lock it to the song and it is a 7.5, and TREMOLO can go.

*Measured:* begun 0.37 beats into the song, its dip fell at 0.62 of the beat (0.25 when begun on the beat); square edges are spread over 16 frames, no click. By the code, not measured: the middle of a full pan is 3 dB down.

### PHASER — 5.5/10

One to eight all-pass stages around a centre from 100 Hz to 4 kHz, with feedback. STAGES 1 is not a phaser at all: it has no notch and works as a low-pass, and by the code the other odd counts dull the top the same way. As it comes the notches are shallow, because the dry sound is mixed in twice; set MIX to 100% for the real thing. One sweep drives both sides, so it is mono, like FLANGER. Offer even stage counts only, default MIX to 100%, split the sides.

*Measured:* notches: 2 stages 1, 4 stages 2, 8 stages 4; 1 stage: none, and 37 dB down at 17.7 kHz; defaults (4 stages, MIX 50%): +3 dB between the notches, -3 dB in them; centred sound: left and right identical.

### REVERB — 4.5/10

The main reverb, and the weakest of the three. Eight combs into two all-passes a side, fed the two sides summed to mono. It has what CAT VERB lacks, a real SIZE and a predelay, but its tail is the grainiest here by my number. And SIZE cannot be moved while it rings: the lines change length at once, which is clicks. No low cut, no movement in the tail.

*Measured:* tail 0.66 s to about 14 s; graininess 25 to 36 from 50 ms to 0.6 s (CAT VERB 7 to 9; smooth noise is 3); SIZE turned under a held note: the jumps between frames get ten times larger (0.051 against 0.0047); a left-only hit rings equally on both sides.

### RINGS — 8.5/10

A ring modulator and a frequency shifter, and the shifter is the real kind: the unwanted side stays far down. FREQ runs from 0 out to 2 kHz either way with a FINE of 20 Hz for slow beats, and feedback makes rising and falling spirals. Complaints: feedback at full can overshoot, 2 kHz is a low ceiling for a ring modulator, and the tone cannot follow the notes played. The most fun per knob on the list.

*Measured:* SHIFT +100 Hz on a 1 kHz sine: 1100 Hz at -0.5 dB with 900 Hz 56 dB under it (57 dB for 60 Hz in, 44 dB for 12 kHz in); RING: the two new tones come out level, -6 dB each; SHIFT with FEEDBACK 100%: noise peaking 0.5 in, 1.25 out.

### SCOPE — 9.5/10

It changes nothing in the sound and it is the best device here. As a scope it has what a scope needs: a time base in milliseconds or note lengths, triggers on a crossing or on the track's newest note, six channel views, XY and freeze. Then it keeps going: a fractal, a tunnel, stars, plasma, bars, FEVER DREAM's 29 scenes, LIGHTHOUSE, and ZOETROPE's 19 loops. My faults: the same knobs mean other things in other kinds (in ZOETROPE, GAIN is PIXEL, CHANNEL is MORPH and TRIGGER is HITS), LIGHTHOUSE has one film, and the trigger has no single shot. An effect with no sound beat every effect with one; think about that, and then think about the 4s.

*Measured:* sound in against sound out: zero difference. The pictures themselves I could not judge.

### SPECTRUM — 8/10

A proper analyser that passes the sound untouched. Block sizes from 1024 to 16384, five channel views, averaging, a held maximum, three frequency scales, and a slope so pink noise reads flat. Pointing at it gives frequency, note and level. What it lacks is a second trace: you cannot see left against right, or before against after. Boring, correct, needed.

*Measured:* sound in against sound out: zero difference. Judged from the code; I did not see it draw.

### TAPE ECHO — 7/10

Character, with a trap. Wow, flutter and saturation on each repeat give it the most personality of the four delays. The trap is that saturation pushes the loop's gain past one, so with FEEDBACK high the repeats grow instead of wearing down as the help says. Real tape echoes run away too, and this one stops at a safe level, but here it starts in the top quarter of the knob with no mark. Both sides share one time.

*Measured:* default SAT, one short note in, FEEDBACK 75%: -16.5 dBFS after 2 s, -13.3 dBFS after 12 s; FEEDBACK 65%: still fades; SAT 100% with FEEDBACK 50%: never fades; the runaway settles near -10 dBFS; WOW 100% bends a quarter-note echo 53 cents either way. By the maths, not measured: longer times bend further.

### TREMOLO — 3.5/10

A sine on the level, 0.2 to 24 Hz. It never syncs to the tempo and its cycle never restarts, so it lands somewhere else every time you play. Sine is the only shape, and its panel is three knobs and no picture. MOTION does synced tremolo and pan with three shapes, and GATE chops on the grid; this is what is left over. Give it sync and shapes, or fold SPREAD into MOTION and let it go.

*Measured:* full DEPTH and full SPREAD: the two sides' power together swings 3 dB.

### UTILITY — 8/10

Phase flips, channel pick and swap, width, mono, bass made mono with a button to hear only those lows, a smoothed gain, balance, mute, a DC filter, meters in and out. As it comes it changes nothing. There is nothing clever here and nothing wrong. It has a balance but no true pan, and no small delay for lining tracks up, which would have fixed LIMIT's lateness by hand. The dull device every chain ends up needing.

*Measured:* defaults: difference from the input under 0.0000001.

### WIDTH — 8.5/10

A widener that keeps its promise: whatever you do, left plus right is still the input. SPREAD makes width from a mono sound with a short all-pass chain, SIDE TONE tilts the sides, BASS MONO takes width away at the bottom, and a bar shows how well it folds to mono. One caution: at full spread each side gets louder while the sum does not, so watch the peaks. I cannot tell you what the all-pass chain does to a snare. On paper this is how a widener should be built.

*Measured:* SPREAD 100%, WIDTH 200%, mono noise: the two sides fully unrelated (0.00), their sum within 0.00000006 of the input, each side 3.5 dB louder.

## The top 10

1. **SCOPE (9.5)**: a correct scope and a full visualizer, and the sound passes untouched.
2. **EQ 8 (9)**: eight real bands, mid/side, oversampling that measurably works, bit-exact when flat.
3. **RINGS (8.5)**: a true frequency shifter with the unwanted side 56 dB down.
4. **WIDTH (8.5)**: wide, and the mono sum matches the input to seven decimal places.
5. **LOFI (8)**: six kinds of damage, repeatable chance, and the only crusher that handles quiet sound.
6. **UTILITY (8)**: every channel chore in one place, silent when idle, never clicks.
7. **SPECTRUM (8)**: a complete analyser with the slope and scales a mixer wants.
8. **ECHO (7.5)**: the one delay with a time for each side, long times, and clean bends when the time moves.
9. **GATE (7)**: locked to the song's clock, proven by starting it late.
10. **TAPE ECHO (7)**: the most character of the delays, runaway and all.

## The worst 10

From the very worst.

1. **CAT LOFI (2)**: never clean, half of RATE is dead, mutes at 1 bit. *Lift:* remove it; LOFI covers it.
2. **CAT DELAY (2.5)**: output identical to ECHO's at the same settings. *Lift:* make it a preset of ECHO.
3. **DUCK (3)**: a ducker that hears only itself. *Lift:* let it listen to another track or a return.
4. **TREMOLO (3.5)**: one shape, no sync, no picture, lands off the beat. *Lift:* add sync and shapes, or fold it into MOTION.
5. **CRUSH (3.5)**: rounds quiet sound to silence; everything under -12 dBFS is gone at full BITS. *Lift:* use LOFI's rounding, or move its MIX to LOFI and drop it.
6. **DELAY (4)**: throws the right input away at full WIDTH, hash when TIME moves, stops at a half note. *Lift:* write the right input, read the line smoothly, lengthen TIME.
7. **DJ EQ (4)**: the LOW kill takes 4 dB off a kick's 60 Hz. *Lift:* 24 dB crossovers whose bands sum back to the input.
8. **CAT COMP (4)**: blind to out-of-phase stereo, steps its gain, +3 dB at its default MIX. *Lift:* move ATTACK and MIX to COMP and retire it.
9. **CHORUS (4.5)**: three knobs, dull highs, no width. *Lift:* merge with CAT CHOR into one chorus with tone, width and a second voice.
10. **REVERB (4.5)**: the grainiest tail of the three, and SIZE clicks when moved. *Lift:* more all-passes for density, fade between sizes, add a low cut.

Just outside: DRIVE, LIMIT, FLANGER and CAT VERB, all at 5. The cheapest wins in the whole list are a DC filter on DESTROY, the right input on DELAY, and the song's clock on MOTION.

## How this was made

This part is not Thaddeus. He does not exist.

I am an AI. I cannot hear. Nothing above comes from listening.

What I did:

1. Read each effect's code: `core/fx.c`, `core/elasti_fx.c`, `core/third_party/elasticat/ec_fx.c`, the tables in `core/devices.c`, and the heads of `core/zoe.c`, `core/lhouse.c` and `core/fever.c`.
2. Read each effect's summary, help and control words in `site/data/devices.json`.
3. Looked at six of the panel pictures (BLACKHOLE, LOFI, EQ 8, TREMOLO, SCOPE, DJ EQ), as still images.
4. Compiled the engine's C on this Mac and ran each effect alone on test signals (sines, noise, single hits, silence), calling the effect the way `tools/basicstest.c` does. Every number in the reviews is from those runs. The test program is not in the repo.
5. Made one check through the page's engine in Node (`web/fd.wasm`, driven as `web/test.mjs` drives it): DESTROY's DC and CASSETTE's hiss on a silent track.

What that means for the reviews:

- Step 4 departs from what was asked, which was to measure through the wasm in Node. I ran the same C code natively so I could feed exact test signals to one effect at a time. Only the step 5 check went through the wasm, and I did not rebuild it, so it may be older than the working tree.
- The "graininess" number for the reverbs is a statistic (kurtosis of the tail in short windows; 3 is smooth noise). It stands in for an ear and is not one. REVERB's place under CAT VERB rests mostly on it.
- The scores and jokes are opinion in a made-up voice. The measurements are not.

What I could not judge:

- How anything sounds: whether a tail is pleasant, a drive is warm, a chorus is lush.
- The pictures in motion, the widgets' feel under the mouse, and anything on the Move's screen or pads.
- SCOPE's kinds and SPECTRUM's drawing as pictures. I confirmed both pass sound untouched and read what they compute.
- Processor cost.
- The effects on the returns, beyond CHORUS, DELAY and REVERB giving back only their own sound there.
- Three claims are from the code or arithmetic and were not measured: MOTION's 3 dB dip in the middle of its pan, the PHASER's odd stage counts above 1, and TAPE ECHO's wow growing with longer times.
