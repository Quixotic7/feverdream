# Fever Dream's 16 instruments, reviewed

*By Thaddeus Nettle, "the internet's loudest effects pedant", back by request. Thaddeus is made up. The scores are his. The numbers are measured.*

## Opening

They asked me back. I trashed ten of their effects and they asked me back, which tells you these people either have thick skin or no other friends.

So: the instruments. Fifteen things a track can play, plus the drum synth that lives on a kit pad. SAMPLER and DRUM SAMPLER are the same device in two places, so they share one review. That makes 16.

The short version: the big synths are better than the effects were. The small starter synths are exactly that. And the sampler, the thing every kit in this box is built from, reads its samples the cheap way. I have numbers. Let's go.

Each score is out of 10. "Cost" is the share of one sound block the project's own benchmark gives, on its scale for the Move.

## The reviews

### DRUM RACK — 8/10

Thirty-two pads in two banks, and each pad can hold up to eight layers: stacked, split by velocity, cycled, picked at random, morphed or fired one after another. Each pad has a choke group, its own two sends and its own way into the track's effects, and a right-click bakes a layered pad down to one sound. That is a serious kit, laid out the way people already know. The catch is the voice budget: one track gets 12 sampler voices and 8 drum synth voices in total, so a pad with eight sample layers eats two thirds of the kit on every hit. The extra layers also come from one pool of 32 for the whole kit.

*From the code, not measured:* 32 pads, 8 layers a pad, 32 spare layer places a kit, 12 sampler voices and 8 drum synth voices a track.

### ELASTICAT — 8/10

A sample mangler with four machines (LOOP, TRIG, SLICE, S.POLY), fourteen ways to warp, six filter models, two LFOs and an eight-row matrix, over up to 16 sounds. It is the deepest thing in the list and it knows it: 99 controls on the panel. The matrix reaches only five places (pitch, cutoff, resonance, level, pan), which is thin for a device with this much inside. A step's lock also belongs to the whole track until the next note, so two overlapping notes cannot hold different values. Each one asks for about 13 MB of memory.

*From the code and the benchmark, sound not measured:* cost 1.6% to 3.4% depending on the warp; GRAIN is the dearest, DOMINO the cheapest.

### EVIL GENIUS — 8/10

Eight voices, and every voice is a whole 8-bit home computer sound chip with its three oscillators, its filter and three modulators that step once a television frame. That last part is the clever bit: a chord wave on a modulator makes one voice jump through the notes the way old game music did. 73 sounds come with it. The weak spot is how the chip is read: once per output sample, with nothing smoothing the edges, so its pulse wave carries stray tones at -23 dB on middle C and -14 dB at C7. And every key above A#7 plays the same pitch, because the chip runs out of range.

*Measured:* tuning within 0.1 cent from C4 up, 1.6 cents flat at E1 (the chip's own steps); stray tones -23 dB at C4, -17 at C6, -14 at C7; B7 and up all sound 3848 Hz. Cost: 4.8% for eight keys, 8.2% at its worst.

### FM — 5/10

Two sine modulators into a sine carrier, eight voices, 18 controls. It works and it is cheap to understand. But the carrier is stuck at ratio 1, the only wobble is vibrato, the output is mono, and nothing holds back the stray tones when you push it: at INDEX 100% a C7 is -18 dB of junk and a G7 is mostly junk. With FM TONE sitting two slots down the list, this is the one you outgrow in a week.

*Measured:* tuning exact; stray tones at INDEX 100%: -70 dB at C4, -50 at C6, -18 at C7, -4 at G7; at INDEX 70% clean to C6 (-69). With FEEDBACK at 100% too: -26 dB at C4. Cost: 0.56% a key.

### FM TONE — 8/10

The grown-up FM: four operators, a filter with seven kinds, drive, a bit crusher, unison, glide, an eight-row matrix and 110 sounds. That sound count alone beats every other instrument here. It costs almost nothing, about a third of a percent a key. Like FM it has no guard against stray tones on bright sounds high up, and its INIT sound is a bare sine at -20.5 dBFS, which is an honest start and a dull one. 99 controls is a lot to face on a small screen.

*Measured:* tuning exact; stray tones on SQUARE LEAD -69 dB at C4, -21 at C6, -15 at C7; on BRASS -58 at C6, -40 at C7. Cost: 0.32% a key.

### JUNE — 8.5/10

Six voices of saw, pulse, sub and noise into a four-pole ladder filter, then a chorus with modes I, II and I+II. It is the cleanest synth in the box: the oscillators and filter run at twice the rate, and high notes come out with stray tones at -64 dB or lower. The chorus makes it the only synth here that is stereo from its first sound. It is also the heaviest instrument by a wide margin, about 31% of a block for a full chord. And the chorus hisses on purpose at -74 dBFS with no key held, until you turn HISS to 0; INIT also ignores how hard you play.

*Measured:* tuning exact; stray tones -68 dB at C6, -64 at C7; left and right 0.36 alike with chorus I; idle hiss -73.8 dBFS at HISS 20%, -60.4 at 100%, silent at 0 or with the chorus off; hard and soft keys the same level at INIT. Cost: 3.9% a key.

### LOOP — 6.5/10

It plays an audio track's clip in time: REPITCH, SLICE, FREE and WARP. Six controls, and every seam and new slice is crossfaded over a couple of milliseconds, which is more care than some loopers take. WARP keeps the pitch while following the tempo, using two overlapping grains of 35 ms that hunt for a matching spot in the wave. That grain length is fixed. There is no control to shorten it for drums or lengthen it for pads, so one size has to fit every loop.

*From the code and the benchmark, sound not measured:* grains of 1536 frames, a search 6 ms either side. Cost: WARP 0.5%, the other modes under 0.12%.

### MULTI — 7.5/10

It plays SFZ and DecentSampler instruments: key and velocity ranges, round robin, key switches, release samples, loops, groups that cut each other. It reads between samples with four points, which is a class above the SAMPLER, and on the Move it streams long recordings from disk instead of filling memory. Up to 24 voices. The eight knobs act on every region at once, so there is no way to fix one bad note from here. And the engine has no sounds built in for it; it is as good as the library you feed it.

*From the code, not measured:* 4-point reading, 16-bit storage, the first 0.74 seconds of each recording held in memory, 32 MB an instrument in the page.

### PLUCK — 6/10

One plucked string with a second beside it for thickness, ten controls, five sounds. POSITION really does comb out the harmonics a pick would kill at that spot, and DRIVE gives it teeth. It costs next to nothing. But it is mono, a hard key is louder and not brighter, and the top octave drifts sharp. Next to STRUM this is the sketch, not the painting.

*Measured:* within 1 cent up to A6, then +1.5 cents at C7, +6.5 at D#7, +17 at C8; a hard key 3.9 dB louder than a soft one. Cost: 0.18% a key.

### QUARTET — 9/10

Four oscillators, two ladder filters in series, parallel or stereo, two envelopes, two LFOs, a stereo delay, an arpeggiator and sequencer, and sixteen patch cables between 23 outputs and 44 inputs. Any output can feed any input, loops included. It is clean too: stray tones sit at -63 dB or lower right up the keyboard. This is the one I would lose an evening to. What holds it back from a ten: it is one voice (MONO, DUO or four notes sharing one filter path), INIT ignores velocity until you patch it, and 110 controls will scare off anyone who wanted a bass sound in ten seconds.

*Measured:* tuning exact; stray tones -66 dB at C4, -64 at C7; INIT is mono and the same level soft or hard. Cost: 4.3% bare, 5.9% with all sixteen cables at audio rate.

### SAMPLER and DRUM SAMPLER — 6.5/10

One device in two places: a track's sampler and a kit pad's. On paper it has plenty: 1-SHOT and CLASSIC modes, a crossfaded loop, a filter, an LFO, a pitch envelope, and one of nine voice effects (STRETCH, PUNCH, 8-BIT, RING MOD and more) that a step can lock. But it reads between samples in a straight line, so a bright sound played a few semitones off its own pitch grows stray tones at -26 dB and loses 1.5 dB at 10 kHz. Every kit in Fever Dream goes through this code. MULTI, three slots away, already does it properly.

*Measured, on a test sound of equal tones at 1, 5 and 10 kHz:* stray tones -73 dB at its own pitch, -51 an octave up, -26 at +3, +7 and -5 semitones, -22 an octave down. Cost: 0.49% a key, 0.24% a pad.

### STRUM — 9/10

Six modelled guitar strings with a body and an amp. A pluck is added to what the string is already doing, so strumming a ringing chord sounds like a strum and not six restarts. There are eight tunings, a capo, 121 chord shapes, sympathetic ringing between strings and three bodies. It stays in tune across its whole range and it is cheap. My one real complaint is the level: it is the quietest instrument here, a C4 peaking at -27 dBFS where the others land between -13 and -23, so the first thing every user does is reach for a gain.

*Measured:* plays E2 to C6 in standard tuning, within 0.3 cents everywhere; a single note peaks between -24 and -35 dBFS, six keys at full strength -15.8 dBFS; a hard key 6.4 dB louder than a soft one. Cost: 0.8% as it comes, 1.1% at its worst.

### SUB — 6/10

Two oscillators, a sub, noise, a 12 dB low-pass, one LFO, eight voices. It is the cheapest synth in the box, and the saw and pulse are smoothed, so the junk stays low where the ear is sharpest. But it is mono, the one LFO is shared by every voice, there is no sync and no pitch envelope, and the filter stops short of ringing by itself. Four sounds come with it. A fine first bass, and then you move on.

*Measured:* tuning exact; saw stray tones -45 dB at C4 and -35 at C7 overall, but under 5 kHz never above -63; a hard key 4.6 dB louder than a soft one. Cost: 0.13% a key.

### WAVES — 8.5/10

Two wavetable oscillators with 40 built-in tables, plus tables cut from your own sounds, each with six warps and up to five unison readers. Then a sub, two filters (a comb among the types), three envelopes, two LFOs and an eight-row matrix. Each table is kept in ten versions with fewer and fewer harmonics, so high notes stay clean, and the numbers show it. It has six voices because, in the code's own words, eight cost the Move too much. INIT is mono and plain, and a table is silent until it has been built the first time.

*Measured:* tuning exact; stray tones -55 dB at C4, -49 at C6, -63 at C7; a hard key 2 dB louder than a soft one at INIT. Cost: 5.2% for eight keys as it comes, 12.5% at its worst.

### ZONES — 7/10

A multisample you build by hand: drop sounds on keys, drag the zone edges, and a file whose name ends in a note goes to that key by itself. It runs on MULTI's player, so it gets the good four-point reading, and it adds what MULTI lacks: decay and sustain, a filter envelope, glide and an LFO. Up to 16 voices. The limits are that one envelope drives both level and filter, and the LFO is one shape to pitch and filter only. It is a builder's tool, and a decent one.

*From the code, not measured:* shares MULTI's reading and voices; 15 controls.

### DRUM — 5.5/10

The kit's own drum synth: a tone that sweeps down in pitch, with shaped noise over it, eleven controls, eight sounds. A kick, a tom and a zap fall out of it in seconds. But the sweep only goes down, and the SQUARE and METAL waves have hard edges with nothing smoothing them; METAL is six of those at once, which is where the hats live. There is no click, no filter on the tone and one knob for the noise's colour. A pad struck again restarts its voice with no fade, so a long kick hit twice can tick.

*From the code, not measured:* waves SINE, TRIANGLE, SQUARE, METAL; a sweep of up to four octaves; 8 voices a rack. Cost: 0.35% a pad.

## The top 10

1. **QUARTET — 9.** Sixteen cables, two filters, clean right up the keys. The deepest synth here.
2. **STRUM — 9.** A strum that sounds like a strum, in tune everywhere. Just turn it up.
3. **JUNE — 8.5.** The cleanest sound and the only one stereo from the start. Also the dearest.
4. **WAVES — 8.5.** Forty tables, your own sounds as tables, and high notes that stay clean.
5. **EVIL GENIUS — 8.** A whole chip a voice and modulators on the frame. Gritty by design and by accident.
6. **FM TONE — 8.** 110 sounds and four operators for a third of a percent a key.
7. **DRUM RACK — 8.** Eight layers a pad, chokes, sends, bake. Watch the voice count.
8. **ELASTICAT — 8.** Fourteen warps and four machines. Deep, heavy on memory, thin on mod targets.
9. **MULTI — 7.5.** Reads real sample libraries and reads them well. No sounds built in.
10. **ZONES — 7.** MULTI's player with the envelope, glide and LFO that MULTI lacks.

## The other six, and what would lift each

- **SAMPLER and DRUM SAMPLER — 6.5.** Read between samples with four points, as MULTI does. This lifts every kit at once.
- **LOOP — 6.5.** A grain size control for WARP, or a drums and a tones setting.
- **SUB — 6.** A stereo spread or unison, an LFO a voice, and a filter that can ring.
- **PLUCK — 6.** Velocity to brightness, a stereo spread for the second string, a tuning fix above A6.
- **DRUM — 5.5.** Smoothed edges on SQUARE and METAL, a short fade when a pad is struck again, a click, an upward sweep.
- **FM — 5.** A ratio for the carrier and a guard against stray tones at high INDEX. Or fold it into FM TONE as a simple page.

## How this was made

This part is not Thaddeus. I am an AI. I cannot hear. Every verdict above comes from reading the code and from measurements, not from listening.

**What I did**

1. Read each instrument's sound code in `core/` and its help words and control list in `site/data/devices.json`.
2. Built the engine's C natively in a scratch folder, as the project's test tools do, and played notes through it the way the page does: a new project, the instrument on a track with its first sound, the result taken at the master.
3. Measured tuning (cents off, key by key), level, how alike left and right are, the response to velocity, and "stray tones": everything in a held note that is not a harmonic of it, against the whole, on a plain bright sound.
4. Ran the project's own benchmark for cost. It times each device on a desktop and multiplies by 15 to stand for the Move. I did not time anything on a Move.

**What was not judged**

- How anything sounds.
- ELASTICAT, MULTI, ZONES, LOOP, DRUM RACK and DRUM were judged from their code, help and benchmark figures only. I did not render sound through them. MULTI and ZONES need sample libraries I did not load.
- The pictures: I looked at four panels (QUARTET, EVIL GENIUS, STRUM, SUB) as still images, none in motion.
- Nothing was tried on the Move.
- The factory sounds beyond the first of each instrument, apart from two of FM TONE's.

**Claims that rest on code or arithmetic, not a measurement**

- DRUM's unsmoothed SQUARE and METAL edges and its restart with no fade.
- SUB's filter stopping short of ringing.
- The DRUM RACK's voice and layer counts.
- JUNE's 31% for a full chord is the benchmark's 3.9% a key times the eight keys it holds, six of which sound.
