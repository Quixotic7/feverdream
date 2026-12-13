# Fever Dream's 3 sequencers, reviewed

*By Thaddeus Nettle, "the internet's loudest effects pedant". Thaddeus is made up. The scores are his. The numbers are measured.*

## Opening

Three. After 33 effects and 16 instruments, they hand me three sequencers. Fine. A short list means nobody gets to hide.

A sequencer has one job: put the right note at the right moment, every time. So I checked the moments. Then I checked what each one lets you do to a step, because that is where a groovebox earns its keep.

Each score is out of 10.

## The reviews

### STEP — 8.5/10

This is the real one. A clip holds 16 pages of 16 steps, up to 768 notes and 256 locks. Each step has micro timing, a ratchet up to 8, a chance, a condition (43 of them: 1:2 up to 8:8, fill, first time round, and more) and one of ten functions that throw the playhead around. Each clip also has eight speeds, a triplet feel, four directions and a chain of live functions (swing, strum, humanise, quantise, transpose) that change how the notes play without rewriting them. Timing is tight. The catch is that ratchet, chance, condition and function belong to the step, not the note, so one note of a chord cannot have its own chance, and a ratchet is equal hits, evenly spaced, with no ramp.

*Measured:* at 97, 120 and 133 bpm every note landed within 0.36 ms of an even grid (a spread of 0.7 ms, which is the 32 frames between the clock's looks). *From the code:* micro timing reaches 23/24 of a step either way; the NEI condition looks at the track before, so on the first track it always passes.

### LANES — 7/10

STEP's engine drawn as a drum grid: a row for each pad, a block for each step, eight pads on show. Its own trick is good. A lane can be set free with its own length, rate and direction, and lanes of different lengths then drift against each other. But the step values are still one set a step, shared by every pad on it. You cannot ratchet the hat on step 5 without ratcheting the kick on step 5. And a lane set free gives things up: it takes its chance and ratchet from the clip's step of the same number, and its condition, function and micro timing are not followed at all.

*From the code, not measured separately:* it plays through the same clock as STEP; one set of ratchet, chance, condition and function a step; 32 lanes, one a pad.

### TUMBLE — 6.5/10

Up to twelve notes are dropped into a turning polygon, and each one sounds when it hits a wall hard enough. Four controls: SIDES, SPIN, GRAVITY, BOUNCE. Nothing in it is left to chance, so the same notes, shape and seed play the same run every time, and a run can be baked into steps for STEP to play. That is a toy with a way out, which is the right kind of toy. But it does not follow the tempo at all, it never plays softly, and at some settings the notes settle and it goes silent for good.

*Measured, five notes, two minutes each:* the same 662 notes at 60, 120 and 180 bpm; about 55 notes every 10 seconds at its first settings; strengths only from 61 to 127. With SPIN at 0 rpm it fell silent after 30 seconds, with GRAVITY at 0 after 40 seconds, and with SPIN at -30 rpm after 20 seconds. *From the code:* every note lasts about 116 ms, and a ball cannot sound again for 70 ms.

## The ranking

1. **STEP — 8.5.** Conditions, functions, ratchets, live functions, and timing inside a third of a millisecond.
2. **LANES — 7.** Free lanes that drift are a real feature. Shared step values hold it back.
3. **TUMBLE — 6.5.** A fun, repeatable toy that can be baked to steps. It ignores the tempo and can stop.

## What would lift each

- **STEP:** ratchet and chance for a single note, and a ratchet with a shape (louder, softer, faster).
- **LANES:** a pad's own ratchet, chance and condition on a step. Then micro timing and conditions for lanes set free.
- **TUMBLE:** an option to snap strikes to the grid, strengths that reach down to soft, and a small kick when everything has come to rest.

## How this was made

This part is not Thaddeus. I am an AI. I cannot hear. The verdicts come from reading the code and from measurements.

**What I did**

1. Read `core/seq.c` and `core/tumble.c`, the step and clip values in `core/devices.c`, and the help words in `site/data/devices.json`.
2. Built the engine's C natively in a scratch folder, as the project's test tools do.
3. For STEP: put a short blip on all 16 steps, played six bars, and found where each blip began in the sound.
4. For TUMBLE: dropped five notes in, ran two minutes of sound, and counted the notes the sequencer started in each 10 seconds.

**What was not judged**

- How anything sounds or feels to play.
- The editing tools in the page (Gen, Tools, the dice, copy and paste) and the pictures in motion. I looked at two still pictures.
- Recording by hand, and anything on the Move.
- LANES was not timed by itself; it shares STEP's clock in the code.
