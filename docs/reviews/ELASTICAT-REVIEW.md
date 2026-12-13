# ELASTICAT, reviewed

*By Thaddeus Nettle, "the internet's loudest sampler pedant". Thaddeus is a made-up critic. Any likeness to a real reviewer is a matter of tone only. The scores are his. The numbers are measured.*

## Opening

ELASTICAT is not one device. It is six, stacked: a sound reader with four machines and fourteen ways to warp, a filter with six models, a modulation block, sixteen sound slots, seventeen effects that came along with it, and a panel to run it all. I reviewed each part on its own and then the whole. An earlier short review of mine gave ELASTICAT an 8. That was from reading the code. This time I played notes through it and measured, and I have changed my mind.

What I look for: does it do what its name says, does it do it cleanly, does it have the parts the job needs, and would I miss it if it were gone. A 5 is "works, I would pick something else". A 7 is "I would use it". Praise is rationed.

The overall score is the plain average of the six part scores, rounded to the nearest half. The parts are in the order of the signal path, then ranked at the end.

## The reviews

### SOURCES: four machines, fourteen warps — 8/10

This is the reason to own it. LOOP, TRIG, SLICE and S.POLY decide what a key does. Fourteen warps decide how the sound is read. All fourteen make sound. The clean stretch (STRTCH) is the star: change the tempo and the length changes, move PITCH and the pitch moves, and neither touches the other. The catch is the keys. Three warps, VARI, OLA and HARM, play the same pitch on every key, so a keyboard line on them is one note. A held chord stops adding voices at nine keys. And a held note on the dearest warp costs more than twice the cheapest.

*Measured:* a 220 Hz sound on middle C and the C above: TAPE, PITCH and STRTCH gave 220.0 and 440.0 Hz; VARI, OLA and HARM gave 220.0 at both. STRTCH over two seconds matched TAPE at correlation 1.00000 and a 7-semitone shift came out 0.01% from a true fifth. All 14 of 14 warps sounded. Note off to silence: 16 ms, with no step larger than the steady wave's. First sound 2.0 ms after the key. TRIG chord: loudness rose with each key and stopped at nine. S.POLY with 12 keys held: 8 voices. Cost of one held note, scaled for the Move: 1.62% (VARI) to 3.56% (GRAIN), 2.0% typical. Not timed on a Move.

### FILTER: six models — 5.5/10

Six filters is a long list, and a long list is not the same as a good default. Out of the box the filter is CLASSC with CUTOFF at 20 kHz, which is the knob's top. It is not open. It takes 8.7 dB off a 5 kHz tone and 15.5 dB off a 10 kHz tone. A hi-hat loaded into a fresh ELASTICAT comes out dull before you touch anything. The other models are better behaved: LADDER, COMB and SVF pass 10 kHz at about the level of 220 Hz. Then there is the MIX knob, which does nothing on four of the six models, and TYPE, which does nothing on the same four. The help says so, plainly, which I admit is more than most manuals do.

*Measured:* a sine of the same size at each pitch, default filter: 220 Hz 0.1167, 2 kHz 0.0843, 5 kHz 0.0429, 10 kHz 0.0196, 15 kHz 0.0094 (rms). With MIX at 0 the 10 kHz tone stayed 0.0196. At 10 kHz, default settings, by model: CLASSC 0.0196, MORPH 0.0192, LADDER 0.1047, COMB 0.1189, FORMNT 0.1002, SVF 0.1200. On white noise, LP, HP, BP and NOTCH gave the same level on MORPH, LADDER, COMB and FORMNT. With RESONANCE at 100% nothing blew up: highest peak 0.64, no bad numbers.

### MODULATION: two LFOs, envelope, velocity, four macros, eight slots — 6.5/10

It works, and it is not shy. Eight slots, each a source, a destination and an amount. Every working source reaches every destination. That is the good news. The bad news has two parts. Three of the eleven sources, AT, MW and EXPR, are listed and fed nothing: pick one and the sound does not change. And there are five destinations only: pitch, cutoff, resonance, level and pan. For a device with fourteen warps, none of the warp controls can be moved by the matrix. You can wobble the filter but not the grain size.

*Measured:* each source into each of the five destinations, at 100%, against the same note with no routing (the run-to-run difference was 0.09 of the signal): LFO1, LFO2, ENV, VEL and M1 to M4 all changed the sound by 0.12 to 1.58 of it. AT, MW and EXPR changed it by 0.02 to 0.09, which is the run-to-run difference. *From the code:* nothing outside the engine's own file calls the function that would feed AT, MW and EXPR (`ec_dsp_mod_live`), and the site's help says they stay at zero.

### SOUND SLOTS: sixteen sounds — 7/10

Sixteen sounds, and a step can lock which one it plays. That is a small sample bank with no extra device. A slot you never filled keeps playing the last sound, which is kind. A project saves all sixteen. The weak spots are two. A new ELASTICAT is silent until a file is loaded, and it comes with one preset, called INIT. And each ELASTICAT takes about 13 MB, so a project of eight of them asks for roughly 107 MB.

*Measured:* with no sound it is silent (rms 0.00000). SAMPLE 1 gave 220.0 Hz, 2 gave 440.0 Hz, an empty place 5 left it on 440.0, and a step locked to sound 2 played 440.0 Hz while the next step went back to 220.0. A project file named the second sound. *From the code:* the engine asks 13,159,344 bytes and a state holds 13,404,432; the sound is kept as 16-bit numbers, a stereo pair even for a mono file; one preset (`m_preset_n`).

### EFFECTS: seventeen machines — 5.5/10

These are the seventeen that came over with it, from DELAY to LIMIT. They all work. I ran the project's checks again and they pass, including the controls added after my last review: ECHO's freeze, BLACKHOLE's cross and the rest. With MIX at nothing each gives the sound back as it came. They are cheap. But five of them, CAT DELAY, CAT VERB, CAT LOFI, CAT COMP and CAT CHOR, have a twin in the engine's own effects, and my earlier review scored those five between 2 and 5.5. I did not measure the twins again this time, so that part is the earlier review's word, not today's. The best of the seventeen, RINGS at 8.5 and ECHO at 7.5, are worth having. The mean of all seventeen from that review was 5.2.

*Measured:* 17 of 17 are in the effects list, make sound and change it; MIX at 0 returns the dry level for all 17; four in one chain take their memory and give it back. The project's effect checks: all passed. Cost, scaled for the Move, over two runs (the figures move a little between runs): about 0.2% (LOFI, MOTION) to 2.0% (BLACKHOLE).

### PANEL: the picture, the tabs, the large view — 7.5/10

Judged from the code, not seen. The panel is built around the sound itself: the stretch between two posts you drag, a tick for every slice, a bar where it reads, and grains drawn while a grain warp runs. Slice lines can be dragged by their foot. The big view turns the picture into the keys. The part I like best is that each warp shows only the controls it reads. Of the 40 warp controls, TAPE shows one. That is the right answer to a device with 116 values, and the Move version puts them on 18 pages with labels of nine letters at most. The help is honest about what is dead. It could say more about the three warps that ignore the key.

*From the code:* the warp table (`EL_WARP` in `web/js/main.js`), the six tabs, and the help text for TYPE, MIX and AT, MW, EXPR, each of which matched what I measured. The 116 values are each on a page once (the project's check).

## The ranking

1. **SOURCES** — 8
2. **PANEL** — 7.5
3. **SOUND SLOTS** — 7
4. **MODULATION** — 6.5
5. **EFFECTS** — 5.5
6. **FILTER** — 5.5

Equal scores are in A to Z order.

**ELASTICAT overall: 6.5/10.** The six scores average 6.67, rounded to the nearest half. That is a drop from my earlier 8. The sound source is as good as the 8 said. The filter's default and the three dead sources are what the code reading missed.

The three that matter most:
1. The default filter is not open. It takes 15.5 dB off 10 kHz.
2. AT, MW and EXPR are on the list and do nothing.
3. Three warps, VARI, OLA and HARM, ignore the key's pitch.

## What would lift each

1. **FILTER, 10 minutes.** In `core/elasti.c`, in `EL_BASE`, change the default of `EL_FMACH` from 0 (CLASSC) to 5 (SVF). SVF passed 10 kHz at 0.1200 against CLASSC's 0.0196. Or bypass CLASSC when CUTOFF sits at its top. Old projects keep the value they saved. (+1 on FILTER)
2. **MODULATION, 20 minutes.** Take AT, MW and EXPR out of `W_MSRC` in `core/elasti.c`, or feed them by calling `ec_dsp_mod_live`. Three dead choices in a list of eleven is more than a quarter of the list.
3. **MODULATION, an afternoon.** Add destinations past five: warp MACRO, START and END, grain size. The bus is five wide in the engine's own file (`EC_MOD_NDEST`), so this is a change in the third-party code, not only the list.
4. **SOUND SLOTS, 30 minutes.** Add presets. `m_preset_n` returns 1 for ELASTICAT, so a new one has INIT and nothing else. Six presets, one per machine, would show the instrument off.
5. **SOURCES, 10 minutes.** Say in the WARP tab's tips that VARI, OLA and HARM play one pitch on every key, so nobody hunts for a bug.

Two more: chord notes top out at nine keys and the manual does not say so; and the 13 MB state could be shared if two tracks read the same sound (I did not check how hard that is).

Next: try fix 1. It is one number, and the filter is the first thing everyone hears.

## How this was made

Thaddeus Nettle is made up. An AI wrote this review, using the skill that sets his voice and method. The scores are opinions. The numbers come from running the code.

**What I did**

1. Read the instrument's code (`core/elasti.c`, `core/elasti.h`, `core/elasti_fx.c`, the filter and modulation files under `core/third_party/elasticat/`), its values and ranges in `core/devices.c`, the site's help in `site/data/devices.json`, and the panel code in `web/js/main.js`.
2. Built the engine natively in a scratch folder and ran the project's own ELASTICAT test (`tools/elastitest.c`) and effects test (`tools/ecfxtest.c`). All passed.
3. Wrote my own programs, loaded test sounds (a 220 Hz sine, white noise, sines at set pitches, a short drum-like sound), played notes through the engine the way the page does, and measured: pitch on two keys for all 14 warps; level against frequency through the default filter; the six filter models on noise and at full resonance; each modulation source into each destination; chord and slice voice counts; note-on delay, release time and any click at note-off; stereo and level.
4. Ran the project's benchmark (`--devices` and `--stretch`, scale 15). It times on this computer and multiplies by 15 to stand for the Move. I did not time anything on a Move.

**What I only read**

- The panel: the warp table, the tabs and the large view are from the code. I did not open the page.
- That a step's lock holds until the next note (so two overlapping notes cannot hold different values), the 16-bit copy of each sound, the 13 MB figure's arithmetic for eight tracks, and that nothing feeds AT, MW and EXPR (I did measure that they change nothing).
- The effects' twin findings and their scores are from the earlier review of the audio effects. I did not repeat them.

**What I did not judge**

- How anything sounds. I cannot hear. "Dull" here means a measured drop in level, nothing more.
- The grain and random warps beyond "they make sound": their output is random, and my method of comparing runs could not tell a live control from a dead one. I left out the per-warp control count for that reason.
- Pitch of DOMINO, FREEZE, FORMNT, CHOP and WTBL on a keyboard. They gave tones that were off the key's pitch (428.6, 398.0, 400.8, 392.7 Hz where 440 was asked, and WTBL at 523 and 1048 Hz from its own cycle width), but my pitch counter is rough for sounds that are not simple tones, so I did not call it a fault.
- Loading real sound files, long sounds, and a project of eight ELASTICATs at once.
- Anything on the Move.
