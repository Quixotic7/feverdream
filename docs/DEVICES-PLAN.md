# The missing devices: MIDI effects, modulators, racks, a multisampler and five synths

Built, groups 1 to 11 (docs/M0-AUDIT.md); section 7 is what the owner found on playing it. It follows docs/DESIGN.md section 6 (the rack's zones: SEQ, MIDI effects, INSTRUMENT,
audio effects, MIX) and keeps what docs/M0-AUDIT.md has settled. Where a rule is not restated here, the memory
rules and DESIGN.md hold: every value is spoken on the Move, no small text on its screen, a label over its knob in
the page, each device its own picture to drag on and few knobs, no instruction sentences on a device (they are its
help in the Info box), modifier and target in different hands, the Move does what the page does.

The owner's decisions (5 December 2026):

- Modulators live in **slots on the track** and reach every value on that track.
- **The track is the rack**: no nesting. A rack preset is the whole track.
- The guitar is **strummed on a row of pads**, the other rows choosing the chord.
- Built **one group at a time**: the first group is reviewed by the owner before the rest, then the build carries
  on through every group.

**The mockups** (approved by the owner, 5 December 2026) are in `docs/mockups/devices/`, and are the model for
every panel and large view below. Each is the page as it would be drawn: the Info box, the device rack at its
real height, and where EXPAND is pressed the large view above the rack.

| Picture | Shows |
|---|---|
| `01-midi-rack` | MONITOR, ARP, CHORD, REPEAT in the MIDI effect zone |
| `02-arp-large`, `03-monitor-large` | their large views |
| `04-midi-small` | TRANSPOSE, SCALE, HARMONIZE, RANDOM NOTE, CHANCE, MONO, SELECT |
| `05-perform-rack` | CHORALROOT, RAKE, GRIII in the rack |
| `06-rake-large`, `07-griii-large`, `08-choralroot-large` | their large views |
| `09-june-lfo` | JUNE with its PLAY section (added 5 December after the manual check, 5.1); the side bar on MODULATORS with MAP pressed on an LFO |
| `10-quartet-envelope`, `10b-quartet-flip`, `11-quartet-large` | QUARTET's front with an ENVELOPE modulator, its patch side in the rack, the patch side large |
| `12-waves-random`, `13-waves-large` | WAVES with a RANDOM modulator, and its large view |
| `14-strum-macros`, `15-strum-large` | STRUM with the side bar on MACROS, and its large view |
| `16-zones`, `17-zones-large` | ZONES and its zone map |
| `18-evil-genius`, `19-evil-genius-large` | EVIL GENIUS (5.5) with its brain and its PAL section, and its large view. Added 5 December 2026 at the owner's word, after the others, and **approved by the owner the same day** |

How to read them:

- They are drawn by `docs/mockups/devices/render/`, a port of the page's own drawing calls (`rect`, `section`,
  `knob`, `button`, the two faces) into Python, at one dot a unit as `web/js/main.js` counts. `midi.py`, `perf.py`
  and `synths.py` hold one function a device; the numbers in them are the layout, in dots, and carry over to
  `main.js` almost call for call. `python3 gen.py` redraws every picture.
- **For layout the picture wins; for values, ranges and behaviour this text wins.** A knob's value or a name in
  a picture is an example.
- The words in each picture's Info box are a first draft of that device's help.
- They are the page only. There is no picture of the Move's screen or pads; those follow DESIGN.md and the
  Move rules, and each device's "Move" line below.

What the mockups settled that the first draft of this plan had otherwise:

- **MIDI effects have their own accent, pink (`#f25fa7`, the palette's seventh colour)**: the device's rim,
  its sections, and the dotted `+` that adds one. The zone reads apart from the cyan of the sound.
- **Modulators and macros are tabs of the side bar** beside the sound, not strips of their own (1.2, 1.3).
- **CHORALROOT** is the eight chord keys, not degree buttons (2.4). **QUARTET** has a patch side (5.2).

Names. EVIL GENIUS (5.5) is the owner's own instrument and keeps its name and its picture. The devices inspired by other makers' instruments have names of their own and no maker's name, panel or
logo: JUNE (a six-voice DCO synth with its chorus), QUARTET (four oscillators, semi-modular), WAVES (wavetables),
STRUM (strings), ZONES (the multisampler). A name is twelve capitals at most.

---

## 1. What changes in the engine, once, for all of them

### 1.1 The MIDI effect zone

Today notes go from `q_emit` and `q_pad` (core/seq.c) through the event queue to `d_note_on`. Nothing stands
between. The zone goes in at that one place.

- **Where.** A track gets `mfx[FD_NMFX]`, FD_NMFX = 4, in order. Every note for the track's instrument, from its
  sequencer, from the pads, from MIDI in and from another track's "notes also play", passes slot 0 to slot 3 and
  then reaches the instrument. What comes out the far end is what "notes also play" and Notes Out As MIDI send on,
  as in Live.
- **Category.** `CAT_MIDI` beside CAT_SEQ and CAT_FX in the `fd_devtype` table (core/devices.c), `ev_in = 1,
  ev_out = 1`, no audio. Values, pages, locks, presets, power, copy and paste as any device has them. Sixteen
  values a device at most, as an effect; the arp's two patterns are kept beside its values (1.1.2).
- **Contract** (core/core.h), the sequencer's contract turned round:

  ```c
  typedef struct { int64_t tick; int32_t len; int16_t step; int8_t clip; uint8_t pitch, vel, slide, from; } fd_znote;
  typedef struct fd_zout fd_zout;  void z_put(fd_zout *o, const fd_znote *n);      /* to the next place, or the far end */
  typedef struct fd_mfxops {
      void (*note)(void *st, const float *v, const fd_znote *in, fd_zout *out);     /* a note on, or its end (vel 0) */
      void (*tick)(void *st, const float *v, int64_t from, int64_t to, fd_zout *out); /* each block: the clock, for what plays by itself */
      void (*reset)(void *st);                                                     /* stop, all notes off, project opened */
  } fd_mfxops;
  ```

  *Changed in group 1:* the note is `fd_znote`, as `fd_note` is already a clip's note in core.h; it carries the
  step and clip it came from (so a step's locks reach the MIDI effects) and `from` (a clip, the pads, MIDI in,
  another track, or an earlier place: MONITOR shows it). `fd_zout` is the next place, or the far end; a device's
  state is a fixed block of FD_ZST (2048) bytes. The zone keeps, for each place, which notes in made which notes
  out (64 pairs), so an input's end ends exactly what it began, whatever a value did meanwhile, as OMX-27's note
  groups do; a device need not remember for its ends. At the far end a count per pitch: a pitch made twice (two
  keys HARMONIZE takes to one note) begins again and ends only with the last. An end the zone has no record of is
  dropped. Any change to a track's zone (added, taken out, moved, switched off, a preset) ends its sounding notes.
  `tick` is in the contract and is called by nothing yet: the arp (group 2) is its first user, and the clock of
  its own for a stopped transport comes with it. A device emits with a tick, so a late note (strum,
  delay, an arp step inside the block) is sample-placed by the queue that is there already. A device that holds
  notes sounding keeps the list itself and ends them on `reset`. Nothing allocates; state is a fixed struct.
- **Clock.** Tick-locked to the transport (96 ticks a quarter, as seq.c counts), not free-running. When the clock
  is stopped the arp and Repeat run from a clock of their own at the project's tempo, so the pads still play
  them. *Changed in group 1:* seq.c counts 4608 ticks a quarter (FD_SPEED_TICKS; 1152 a step at 1X), not 96;
  MONITOR's times and lengths use that. The clock of their own when stopped is built with the arp (group 2),
  its first user.
- **Limits and cost.** The 96 notes a block a track cap (FD_EVCAP) is applied after the zone. Each device has a
  cost class as effects do; all are light. *Group 1:* the six are cost class 0 (nothing counted against the
  Move's budget), as their work is a few comparisons a note; fd-bench on the Move is the check.
- **Notes from another track** pass the receiving track's zone and reach its instrument, but not its MIDI out:
  what a track sends out as MIDI is what its own clip, pads and MIDI in made (as before the zone).
- **Recording.** A clip records what was **played**, before the zone, as Live does, so the arp can be changed
  after. Capture the same.

#### 1.1.1 On the Move

The belt (`c_chain`) becomes SEQ, MIDI effects, sound, effects, `+`, MIX. `+` asks which kind where it is
ambiguous: on the left of the sound it adds a MIDI effect, on the right an effect; the list is the one Shift +
Step 7 opens, with MIDI EFFECTS as a third group. Shift + Step 11 on a track with an arp or a Repeat in it turns
that device on and off (DESIGN.md 7.6); with neither, it does what it does now.

*Changed in group 1:* the belt has two `+` boxes, one each side of the sound (`DV_MADD` left, `DV_ADD` right),
so there is nothing to ask: the left one's list is the MIDI effects alone, and Shift + Step 7 on a MIDI effect
or on that `+` opens the same list (with REPLACE, presets, copy, paste, MONITOR's CLEAR). Shift + the wheel moves
a MIDI effect among the MIDI effects. Shift + Step 11 is left for group 2, with the arp. In the page, a MIDI
effect's header has no swap button (the pictures show none): SWAP FOR is in its right-click list. A MIDI effect's
values cannot yet be given to a modulator, macro or the expression mapper; that comes with group 3's mapping.

#### 1.1.2 Data beside the values

The arp's patterns, the chord device's custom chord and ZONES' zone list do not fit sixteen values. A device type
may declare a block (`blob_size`, 512 bytes at most for a MIDI effect) that the project stores as an array of
numbers under the device, that a preset carries, and that one command `FC_DEV_BLOB (inst, offset, value)` writes
so it is undoable and the Move and the page write it alike.

*Group 1:* not built yet. None of group 1's six needs it, so it would go in untested; it is built with the arp in
group 2, its first user, as written here.

*Changed in group 2:* built as 256 whole numbers (-32768 to 32767) a place (`mblob`, FD_MBLOB) rather than 512
bytes, since every user so far keeps small numbers; a device type says how many it uses (`blob`: the arp 32, CHORD
6). The command is `DEV_BLOB` (102): the place as dv 18 to 21 (as PARAM_SET names a MIDI effect), a the number's
index, b its value; the first of a gesture is a step of undo, the rest go on with it. The file keeps it as
`"blob": [...]` up to the last number that is not 0; presets, copy, move, swap and undo carry it.

### 1.2 Modulator slots

- **Where.** A track gets `mod[FD_NMOD]`, FD_NMOD = 8. A slot holds a modulator device (CAT_MOD) of sixteen
  values at most. It has no audio and no notes out; it makes one number a block, -1 to 1 or 0 to 1.
- **Routing.** The mapping table that is there (`fd_map` in `fd_track.map`, core/mod.c) gets one more layer,
  `ML_MOD`, with `src` the slot. `a` is the depth, in the target's own 0..1 range, `MF_BI` both ways. FD_NMAP
  goes from 64 to 128 a track. A value may have up to four modulators on it; they add, then the value is held in
  its range.
- **Targets.** Any continuous value on the track: the instrument, each effect, each MIDI effect, the mix (level,
  pan, sends), a kit's pads, and another modulator's values (rate, depth, attack). Not itself, and no loop: a
  modulator may only be moved by one in an earlier slot. `m_map_why` says why not, in words, as it does now.
- **What is there already becomes the same thing.** RANDOM and EXPRESSION (layers ML_RND and ML_EXP) keep their
  data and their side bar tabs, and the bar gets one more tab, MODULATORS (pictures 09, 10, 12): the eight
  slots as a list down its left, and beside it the chosen modulator's panel with its MAP button and what it
  reaches. A kit keeps its LAYERS tab as well. In the browser's place
  the map list (`drawMapList`) lists all three. Their reach widens to the same targets as ML_MOD.
- **One voice or all.** Modulators are one signal for the track, read once a block (2.9 ms) and smoothed in the
  value. ENVELOPE and RANDOM start on the track's notes. Per-voice modulation is not in this design; an
  instrument's own envelopes and LFOs stay per voice.
- **Seen** (DESIGN.md rule 9, audit 113): a modulated knob shows its band and the moving value, in the page and
  as the lit amount on the Move's knob light.

#### 1.2.1 Mapping, in the page

Each modulator has a MAP button. Pressed, the page is in mapping mode as it is for RANDOM today (`mapping`,
`mapTurn`, `mapPic`): what can be reached is lit, a drag on a knob sets the depth, Alt + click takes it off,
Escape ends. The modulator's own panel lists what it reaches with a depth each. Right-click on any knob: MODULATE
WITH... lists the track's modulators.

#### 1.2.2 Mapping, on the Move

On a modulator's page, Shift + wheel press opens its list: MAP, MAPPINGS, REPLACE, SWITCH OFF, REMOVE, COPY,
PASTE. MAP says "Mapping LFO 1. Go to a device and turn a knob" and stays on while the belt is walked; a knob
turned on any device is the depth to that value, spoken ("LFO 1 to Cutoff, 35 percent"); Back ends it. MAPPINGS
is the list, name small and depth large, knob 1 the depth, Delete + press takes one off. The belt shows modulators
after MIX as M1 to M8, reached with the wheel; Shift + Step 12 jumps to the first.

*Changed in group 3:* built as above, with these choices.
- **Values.** RATE is two values, Hz and SYNC RATE in note values, SYNC choosing which is used. ENVELOPE's POLARITY
  starts at UP ONLY. A modulator's own values cannot be locked to a step.
- **Mapping.** A modulator moves the instrument, its pads, the effects, the MIDI effects, the mix and any modulator
  below it; never the sequencer, never itself. Four modulators at most on one value. Changing a mapping's depth is not
  a step of undo, but adding, replacing, moving or removing a modulator is, and brings its mappings back with it.
- **Synths.** A synth's values follow a modulator once a block, not frozen at the note's start.
- **Page.** The MODULATORS tab is on instruments' side bars only; an audio track has no side bar yet, so no tab.
- **Move.** Shift + Step 12 stays the mixer, as on the Move; the wheel reaches the modulators past MIX. While MAP is on,
  the wheel walks the devices (skipping the + boxes) and Shift + the wheel turns their pages. MAPPINGS: a press
  switches a value off and on, Delete + a press takes it away, knob 1 is the depth. Removing a modulator leaves the
  wheel on the one now in its slot (the last if it was last, MIX if none is left).
- **Kits and chains.** A kit's or a chain's text keeps no modulator mappings (it holds no modulators); loading one
  keeps what the track's modulators move on the mix, the MIDI effects and the modulators. Rack presets (group 4)
  carry modulators and their mappings together.
- **Audio tracks.** A modulator reaches an audio track's effects and mix, not its player.

### 1.3 The track is the rack: macros and rack presets

- **Macros on every track.** Kit macros (ML_MAC, `m_mac_apply`, FD_NMAC 16) open to synth, sampler and audio
  tracks. Eight to begin with, sixteen in two banks. A macro writes MIN to MAX on each thing it holds, as now; it
  reaches the same targets as a modulator, and a modulator may move a macro. A macro has a name (12 capitals).
- **Rack preset.** `{"feverdream-rack":1, "name", "midi":[...], "device":{...}, "effects":[...], "mods":[...],
  "macros":{n, names, values}, "maps":[...]}`, mappings by place as kit chains store them (FD_MAP_PLACE).
  PRESET_LOAD with b = 2 loads one, undoable. A synth chain (audit 139) and a kit chain (138) load as racks with
  empty zones, and SAVE CHAIN becomes SAVE RACK; the old files stay readable. Folders: `racks/<NAME>/` on the
  Move, RACKS in the page's browser.
- **In the page.** The side bar's MACROS tab that a kit has is on every track (picture 14): eight knobs, label
  on top, right-click for RENAME, MAP, CLEAR, and `+ 8` for the second bank. Track header right-click: SAVE AS A RACK,
  LOAD A RACK.
- **On the Move.** Shift + Step 5 opens MACROS on any track: eight knobs, eight names, the page's own picture of
  eight arcs. Shift + press on a macro: MAP (as 1.2.2), MAPPINGS, RENAME. The sound's Shift + press list gets
  LOAD RACK and SAVE RACK.
- **Grouping.** Since the track is the rack, "group to a rack" is: the track's right-click, SAVE AS A RACK. There
  is no rack inside a chain.

*Changed in group 4* (docs/M0-AUDIT.md 144):

- **Macros on synth, sampler and audio tracks** as on a kit: the same bar at the instrument's left, opened and shut
  with its tab, two more or two fewer at a time from 2 to 16 (not eight and `+ 8`: the kit's count stays as it was,
  so one rule for every track). A kit's bar keeps its pads' layers tab. A macro reaches the instrument, the
  effects, the MIDI effects, the modulators and the mix.
- **A modulator does not move a macro yet.** A macro is not a device with values a mapping can name; that waits
  for a later group. A macro moves a modulator's values.
- **The Move:** Shift + Step 5 stays TEMPO, so a synth's, a sampler's and an audio track's macros open from the
  sound's Shift + press list, MACROS and MACRO MAP, as a kit's do. The eight-knob screen is the kit's macro screen.
- **A rack is the chain's file grown**, not a new `feverdream-rack` root: a kit's text or a synth's preset text with
  `"chain":1,"rack":1`, the track's MIDI effects and modulators among its devices, its macros, and every mapping
  by place (what: 0 the instrument or a pad, 1 a routing, 2 an effect, 3 a layer, 4 a MIDI effect, 5 a modulator,
  6 the mix). An older engine still reads one as a chain. A chain saved before loads as it did: the track's MIDI
  effects and modulators stay. KIT_LOAD and PRESET_LOAD with b = 1 load either; the rack is one step of undo.
- **Folders stay** `chains/` and `synth-chains/` on the Move, so the chains saved before are where they were; the
  Move's lists and the page's browser call them RACKS. SAVE CHAIN and LOAD CHAIN are SAVE RACK and LOAD RACK.
- **Racks are a kit's or an instrument's.** A sampler's and an audio track's racks wait: a sampler is a preset
  today, and an audio track has no instrument to stand for it. The track header's right-click has SAVE AS A RACK
  and LOAD A RACK on kit, synth and empty tracks.

### 1.4 The large view, for more devices

Elasticat's EXPAND (`elBig`, `drawElastiBig`) becomes a thing any device type may have (pictures 02, 03, 06 to
08, 11, 13, 15, 17 show it: the device's icon, name and a line of state at the top left, CLOSE at the top right): a flag on the type and
one `drawBig(dev)` per device, the header's EXPAND / CLOSE button drawn by the frame. The view takes the clips'
and the mixer's place and is not stored. A press or drag in it must keep the view's left edge at draw time (the
fault found in audit 128). On the Move the matching thing is the device's **front** item (`draw_front`): the full
screen picture with the wheel and pads acting on it.

Which devices get one is said in each device below. Those that would gain nothing do not.

### 1.5 Built in, not outside

All of these are built-in types. The outside device format (core/device.h, draft 0) has no notes out, no panel
and 27 values at most; widening it is its own piece of work and not in this plan.

---

## 2. MIDI effects

Ten from the OMX-27 firmware (branch q7-2026-3, `src/midifx/`), which is the owner's own and the model for what
each does, plus MONITOR, CHORALROOT, and RAKE and GRIII from the owner's two arc scripts. Every one has **CHANCE** (0 to 100 %, 100 at first): a note that fails the
roll goes through untouched, except where said.

### 2.1 ARP

The OMX-27 arp, value for value.

| Value | Range | First | Notes |
|---|---|---|---|
| MODE | ON, 1-SHOT, ONCE, HOLD | ON | Power is the device's own, so OFF is not a mode. ONCE stops after one pass of pattern x octaves. 1-SHOT latches and stops after one pass. HOLD latches for good; a new note after all keys are up starts a new set |
| PATTERN | 17, below | UP | |
| RATE | 1/1 1/2 1/3 1/4 1/5 1/6 1/8 1/10 1/12 1/16 1/20 1/24 1/32 1/40 1/48 1/64 | 1/8 | a step is that part of a whole note |
| OCTAVES | 1 to 8 | 2 | |
| OCT DIST | -24 to +24 st | +12 | what each pass adds; not only octaves |
| GATE | 2 to 200 % | 90 | of a step, times the steps tied |
| SWING | 0 to 100 % | 0 | stored but dead in the firmware; here it works, every second step late |
| RESET | NORMAL, NOTE, MOD PAT, TRANSP PAT | NORMAL | when the pattern goes back to its start |
| QUANT | OFF, GLOBAL, or a rate | GLOBAL | a new arp waits for that line of the clock |
| VELOCITY | FIRST, EACH, FIXED | FIRST | FIRST is the firmware's: the first key's for all. EACH, each key's own |
| CHANCE | 0 to 100 % | 100 | a note that fails goes straight through, not into the arp |
| MOD LEN, TRANSP LEN | 1 to 16 | 16 | the two patterns' lengths |

Patterns, for C E G B held: UP (CEGB), DOWN, UP DOWN (CEGBGE, ends once), DOWN UP, UP & DOWN (CEGBBGEC, ends
twice), DOWN & UP, CONVERGE (CBEG), DIVERGE (GEBC), CON-DIV (CBEGEB), HI-UP (BGBEBC), HI-UP DOWN (BGBEBCBE),
LOW-UP (CECGCB), LOW-UP DOWN (CECGCBCG), RANDOM, RAND OTHER (never the same twice running), RAND ONCE (shuffled,
again each octave), AS PLAYED. Eight keys held at most.

The two patterns (in the device's block, 1.1.2), one step of each an arp step, each wrapping at its own length:

- **Mod pattern**, a step is one of: AS PLAYED, REST, TIE (the note before runs on), REPEAT (the last note or
  chord again), LO -OCT (the lowest key an octave down), HI +OCT, PWR CHORD (lowest and highest together), CHORD
  (all keys), NOTE 1 to NOTE 6 (that key in the order played, silent if there are fewer).
- **Transpose pattern**, a step is -48 to +48 semitones.

Pitch played = the key + the transpose step + the pass x OCT DIST; a note outside 0 to 127 is not played. When
keys are added or lifted the place in the pattern is kept by finding the note last played in the new order.

- **Panel (page):** the sixteen steps as two rows of cells over each other, the mod row drawn as glyphs (a dot,
  a gap, a bar joined to the one before, a stack for a chord), the transpose row as bars up and down from a
  centre line; the step being played is lit. Drag a transpose bar; click a mod cell for its list. To the left
  the pattern's shape drawn as the path the notes take, which is the PATTERN control (drag across it).
- **Large view:** yes. The two rows at full width with the keys held shown as a small keyboard and the order
  they will play in, numbered.
- **Move:** pages ARP (MODE, PATTERN, RATE, OCTAVES, GATE, SWING, CHANCE, VELOCITY), MORE (OCT DIST, RESET,
  QUANT, MOD LEN, TRANSP LEN), and the front item: the sixteen steps on the step buttons, lit by kind; hold a
  step and turn the wheel for its mod kind (spoken: "Step 3, tie"), hold it and turn knob 1 for its transpose
  ("Step 3, up 7"). Screen: the path picture large; a step held shows its kind and its semitones, large.

*Changed in group 2:* built as above, with these choices. VELOCITY FIXED plays at 100. SWING works (every second
step late, as written). REST and TIE use up an arp note, as the firmware's do. QUANT GLOBAL is the next 1/16 of
the clock. Two slips of the firmware are not copied: the place kept when keys change, and MOD PAT's reset moving
the transpose pattern too. The arp runs from its own clock when the transport is stopped. On the Move, knob 1 is
one semitone every three clicks; Shift + Step 11 switches the track's first ARP or REPEAT on and off and is lit
while it is on (with neither it powers the chosen device, as before); a press on the front does nothing (its steps
are the step buttons). The page's mod cells are clicked for a list of the fourteen kinds, as written; the large
view adds MODE beside the values.

### 2.2 REPEAT

Each held note struck again at a rate. MODE (ON, 1-SHOT, ONCE, HOLD), RATE (the arp's list, or HZ), RATE HZ (0.1
to 50), REPEATS (1 to 64, 3 at first), GATE (2 to 200 %), QUANT, FADE VEL (off, on) with VEL START and VEL END
(0 to 100 % of the note's own), FADE RATE (off, on) with RATE START and RATE END, CHANCE. Panel: the repeats as
bars along a line, their heights the fade, their spacing the rate fade; drag the first and the last bar. No large
view.

*Changed in group 2:* REPEATS is 4 at first (the firmware's shown value). The fades go exactly from START to END
(the firmware's are a step off). In the panel a drag across the bars is REPEATS and, with FADE VEL on, up and down
is VEL END; the starts and ends are numbers under it.

### 2.3 CHORD

A note becomes a chord. TYPE (BASIC, INTERVAL), CHANCE.

- BASIC: CHORD (the firmware's 37, Major to Fifth and CUSTOM, same order), BALANCE (0 to 22: how loud each tone
  is, from the root alone through a power chord and a triad to four notes, inversions and tilts), and CUSTOM's
  six offsets of -48 to +48 in the device's block.
- INTERVAL: built on the note's degree in the scale. SCALE FROM (TRACK, which is the track's Scale From setting,
  or OWN with ROOT and SCALE), NOTES (1 to 4), DEGREE (0 to 7), OCTAVE (-2 to 2), TRANSPOSE (-7 to 7), SPREAD
  (-2 to 2), ROTATE (0 to 4), VOICING (NONE, POWER, SUS2, SUS4, SUS24, +6, +6+9, KB11), SPREAD UP DOWN, QUARTAL.

Panel: one octave and a half of keys with the chord's tones lit, taller where louder; in BASIC a drag across the
keys' tops is BALANCE. Large view: none.

*Changed in group 2:* the chord's velocity is the note's own times the balance (the firmware plays every chord at
100). BALANCE is 0 to 220: the firmware's 23 rows in tenths, so a turn goes smoothly from one row to the next. DEGREE
is added to the note's own degree (in the firmware the note's degree overwrites it, so DEGREE did nothing). In the
panel a drag across the keys is CHORD and BALANCE is a number beside it; INTERVAL's picture is the last chord made,
since it depends on the note played. CUSTOM's six offsets are dragged as numbers under it.

### 2.4 CHORALROOT

The owner's chord player, laid out as his grid script lays it out (Quixotic7/choralroot, MIT) and as DESIGN.md 6.4
already has it for the pads: **eight chord keys, four types over four extensions**. A note that comes in is a
root; the chord keys that are down or locked say what chord is built on it. The mockup (board page "CHORALROOT,
RAKE, GRIII") is the model for the panel. An earlier draft of this section had degree buttons, a colour row and a
progression; that was wrong and is gone. Progressions stay a layout of their own (DESIGN.md 6.5).

**Chord keys.** Top row DIM (3 and 6 semitones above the root), MIN (3, 7), MAJ (4, 7), SUS (5, 7). Bottom row
6 (adds 9), m7 (10), M7 (11), 9 (14). Extensions stack. With two types down the last pressed counts, unless
SECRET allows the pair: DIM + SUS a power chord, MAJ + SUS augmented, MIN + SUS a minor fourth chord, with the
script's notes. Because the page's face has capitals only, the two sevenths are written M7 (minor) and MAJ7.

| Value | Range | First | Notes |
|---|---|---|---|
| LOCK | off, on | on | On: a chord key clicked stays down until clicked again; a type replaces the type. Off: a key counts only while held (pads, or the computer's keys) |
| VOICING | -12 to +12 | 0 | each step moves the lowest note up an octave, or the highest down |
| BASS | off, on; -2 to +4 octaves | off, 0 | the root again, low, into the same sound. The script's second MIDI channel is not carried over |
| KEY | off, on; tonic C to B; MAJ, MIN | off, the project's key | On: roots snap to the scale, and a root with no chord key plays the chord that belongs on it. Off: a root alone is a single note |
| STYLE | SIMPLE, ADVANCED, FREE | SIMPLE | what a chord key does while a root is down: nothing, replays the chord, also sounds the last root again |
| EXT | ADD NOTE, PLAY CHORD | ADD NOTE | an extension pressed late adds its note, or strikes the whole chord |
| 6TH | AS PLAYED, OCTAVE UP | AS PLAYED | with a seventh, the sixth as a thirteenth |
| SECRET | OFF, SIMPLE, ALL | OFF | the three type pairs above; SIMPLE allows them only in the SIMPLE style |
| PERFORM | off, on; STRUM, SLOP, ARP, PATTERN, HARP | off, STRUM | how the chord's notes are played, each mode keeping its own values |
| CHANCE | 0 to 100 % | 100 | a note that fails goes through as a single note |

Perform values, from the script's tables:

| Mode | Values |
|---|---|
| STRUM | RATE (5 to 500 ms between notes, 12 steps, first 40), DIR (UP, DOWN, UP DOWN, RANDOM), RANGE (1 to 4 octaves) |
| SLOP | as STRUM, and AMOUNT (0 to 100 %, first 30): how uneven |
| ARP | DIV (2/1 to 1/32T, first 1/8), ORDER (UP, DOWN, UP DOWN, DOWN UP, PLAYED, RANDOM), RANGE, GATE (10 to 120 %, first 70), SWING (50 to 75 %), HOLD, RETRIG |
| PATTERN | DIV, PATTERN (1 to 12, the script's), RANGE, GATE, ROTATE (-5 to +6), SWING, RETRIG |
| HARP | RATE (1 to 100 ms, first 8), DIR, RANGE (first 3), GATE (first 100) |

DESIGN.md 6.4 lists the firmware's modes as Off, Strum, Strum 2, Slop, Arp, Arp 2, Pattern, Harp. The builder
reads `ChoralRootFM1 firmware/src/cr_move.c` for what Strum 2 and Arp 2 are; if they are a mode above with other
values they are dropped, and if not the builder says so before leaving them out.

**Chord pads.** Eight to a bank, eight banks, kept in the device's block. With a chord sounding, a click on a pad
keeps it there (type, extensions, root and voicing); a click on a kept pad plays it. Right-click: clear, copy.

Not carried over from the script: its looper (clips record what was played before the zone, 1.1), its tempo, and
its three MIDI streams.

- **Panel (page):** three sections. CHORD: the eight keys, types violet over extensions orange, their names
  above and below, dim when up and full when down; VOICING and BASS knobs, BASS and LOCK. KEY: the chord's name
  and notes with a strip of keys, ON, MAJ / MIN, the tonic as one octave of a piano, the eight chord pads in teal
  with BANK. PERFORM: ON, the five modes down the left, the chosen mode's values as knobs, then STYLE, EXT, SECRET.
- **Large view:** yes: the same three parts at a size to play. The chord keys large with VOICING and BASS beside
  them; the chord's name large, KEY, and the chord pads with their names; **every perform mode in view at once**
  with its values, the one in use lit; along the bottom a keyboard showing the chord as voiced, extension notes
  in orange, the bass note, and a bar under each range.
- **Move:** the Chords pad layout of DESIGN.md 6.4 is this device's layout, and is listed under Shift + Step 8
  while the device is on the track: chord keys on the left half of the top two rows, chord pads on the right
  half, roots on the two lower rows; violet, orange and teal as on the page. Shift + a chord key locks. The
  encoders are 6.4's PADS page. The chord's name is spoken and drawn large. A page more, PLAY, holds the perform
  modes' own numbers (AMOUNT, SWING, PATTERN, ROTATE, HOLD, RETRIG); a number the chosen mode does not use says
  NOT USED (docs/M0-AUDIT.md 153).

### 2.5 The smaller ones

| Device | Values | Panel |
|---|---|---|
| TRANSPOSE | SEMIS -24 to 24, OCTAVE -6 to 6, CHANCE. A note pushed outside 0 to 127 is dropped | a note and where it lands, on a strip of keys; drag it |
| SCALE | FROM (TRACK, OWN), ROOT, SCALE (*group 1:* the project's twelve, the same list a track's scale uses; the firmware's 37 are not in this repository), CHANCE. A note not in the scale goes down to the nearest that is | twelve cells, in and out of the scale |
| HARMONIZE | ORIGINAL (on, off), seven intervals NOTE 2 to NOTE 8, each OFF or -24 to +24 (the firmware allows more; two octaves is what a knob can do), CHANCE. *Group 1:* a new one has NOTE 2 at +7 and NOTE 3 at +12, the rest OFF, so it is heard at once. A note that fails CHANCE plays alone | the intervals as marks over a strip of keys; drag a mark, drag one off to remove |
| RANDOM NOTE | NOTE - and NOTE + (0 to 12), OCT - and OCT + (0 to 4), VEL - and VEL + (0 to 127), LENGTH (0 to 100 %), DELAY MIN and DELAY MAX (OFF, 1/64 to 1/1), CHANCE. The firmware's channel spread is left out: a track has one instrument | a cloud of dots round a note, as wide and tall as the ranges; drag its edges |
| CHANCE | CHANCE only. Here a note that fails is dropped | a row of sixteen dots, that share of them lit |
| MONO | CHANCE only. A new note ends the one before | two notes, the first cut by the second |
| SELECT | MODE (RANDOM, UP, DOWN), COUNT (1 to 3), CHANCE. Each note goes through **one** of the next COUNT devices, then on past them all. With four slots a track, it and three after it is the most | the slots after it as lanes, the one just taken lit |

*Changed in group 2:* RANDOM NOTE's LENGTH holds every note longer (up to 16 times), not only the sequencer's, and it
plays what it makes itself, so a delayed or lengthened note ends when it should whatever comes after it. Its
panel's ranges are numbers under the cloud, not edges dragged. SELECT's COUNT is 2 at first; a note that fails its
CHANCE passes all of the lanes.

### 2.6 MONITOR

Shows what passes; changes nothing. Values: SHOW (NOTES, ALL), HOLD (off, on: stop the list to read it).

- **Panel:** the last eight events, newest at the top: note name and number, velocity, length when it ended.
  Notes that are sounding now are lit on a strip of keys beneath.
- **Large view:** yes: the last 64, with the time in bars, beats and ticks, a CLEAR button, and a count of notes
  a second. This is the page's tool for the others.
- **Move:** the note sounding, drawn large with its velocity under it as a bar; up to four at once side by side.
  It does not speak each note (it would talk over the music). The wheel touched says the last one: "Last note,
  D 3, velocity 96". Put first in the zone it shows what is played, last what the instrument gets.

### 2.7 RAKE

The owner's arc script (Quixotic7/rake, MIT): a pick with momentum goes round a ring, and each note marker it
crosses sounds. Nothing plays by itself; every note is from the spin. Here the ring is spun by the Move's wheel,
by a drag in the page, or by its own LFO.

- **Where the chord comes from.** The notes held into it are the chord, so a clip, the pads, CHORD or CHORALROOT
  before it choose what is strummed. The script's own eight chord slots and morph are not carried over: those
  two devices are that part, and one thing does one job. With no note held the last chord stays on the ring
  (LATCH on) or the ring is empty (off).
- **The ring.** The chord's notes in the order STYLE gives, again an octave up for each step of RANGE (32 markers
  at most), spread evenly round. STYLE: UP, DOWN, UP DOWN, DOWN UP, UP & DOWN, DOWN & UP, CONVERGE, DIVERGE,
  CON & DIVERGE, PINKY UP, PINKY UP DOWN, THUMB UP, THUMB UP DOWN, CHORD (all at one place a range step), RANDOM.
  The first thirteen are the arp's orders and share its code.
- **The pick.** Its place moves by its speed each tick; a turn of the wheel adds speed, FRICTION (0 = it turns
  for ever) takes it away. A marker crossed sounds once, either way round. Velocity is from the pick's speed
  (about 22 + 11 x speed, held to 20 to 127). GATE is the note's length, 60 to 900 ms.
- **Values:** ENGINE (STRUM; WALL, the script's Strum Reset: a flick turns back at the wall and a soft one
  sounds only the first few; CHIMES, each note a pendulum by its pitch and two that meet both sound; WIND, the
  same with a silent pick), STYLE, RANGE (1 to 4), FRICTION, GATE, LATCH, LFO SHAPE (SINE, TRIANGLE, SAW UP, SAW
  DOWN, SAW UP CHORD, SAW DOWN CHORD, SQUARE; the two CHORD shapes rake every note as they snap back), LFO RATE
  (0.1 to 9 Hz, or with the clock), LFO DEPTH (0 = off; up to a quarter of the ring), QUANTIZE (OFF, 1/32, 1/16,
  1/8, 1/4, BAR) with AMOUNT (0 to 100 %; notes in one cell become one, the loudest), CHANCE.
- **A change of chord** fades the old markers out and the new in, as the script does with its three banks, so a
  strum across a chord change does not stop.
- **Panel (page):** the ring, its markers by pitch height, the pick as a comet with a tail. Drag round it to
  spin; a flick keeps turning. **Large view:** yes: the ring large enough to play, with the chimes drawn
  swinging in those engines.
- **Move:** the front item is the ring on the screen and **the wheel is the pick**: turn to strum, a fast turn
  keeps going. Wheel press stops it dead. The other hand holds the chord on the pads. Pages RAKE (ENGINE, STYLE,
  RANGE, FRICTION, GATE, LATCH, QUANTIZE, AMOUNT) and LFO. The spin is not spoken; the engine and style are.

### 2.8 GRIII

The owner's arc script (Quixotic7/griii): four drum voices from two pattern engines, the topographic drum maps
and Euclid. In the MIDI effect zone it is a **generator**: it plays with the transport, and notes that come in go
through beside it, so a clip's hits and its own can be layered. It is at home on a kit track, each voice a pad.

- **Licence, to be settled before it is built.** The 25 drum maps (2400 bytes) and the method are from Mutable
  Instruments Grids, GPL version 3, and griii is GPL-3.0 for that reason. Code that carries the maps makes what it
  is linked into GPL-3.0. The builder does not copy the table in until the owner has said which: (a) Feverdream
  as a whole is GPL-3.0 or compatible, and the maps are built in with their notice; or (b) GRIII is built with
  the Euclid engine alone, and the maps come later as a separate outside device file under its own licence once
  that format can carry a MIDI effect. Everything below except the map engine is the same either way.
- **A voice** (four): DENSITY (0 to 255), RATE (1/4, 1/3, 1/2, 1/1, 2/1, 3/1, 4/1, 6/1, 8/1 of the 32 steps a
  bar), ROTATE, LENGTH (1 to 32, Euclid), NOTE (on a kit, a pad; first 36, 38, 42, 37), LAYER (BD, SD, HH: which
  of a map's three parts it reads), VEL MIN and VEL MAX. These are in the device's block; the sixteen values a
  device has are the four DENSITIES and the global ones.
- **Global:** MODE (MAPS, EUCLID), MAP X, MAP Y, CHAOS (a lift drawn once a bar for each voice), HUMANIZE (0 to
  100 %: velocity and up to half a step late), SWING (0 to 75 %), FILL (held: density up by half), DROP (0 to 80
  in five stages of 16, each fading one group out: percussion, snare, hats, kick, then the hats back), SCENE
  (A to B: map, chaos, humanize, swing and each voice's density, rotation and length slid between two kept
  sets). Tempo and start and stop are the project's, not its own.
- **How a step is decided.** MAPS: the level at step + rotation is the blend of the four nearest maps round X and
  Y in the 5 x 5 table, plus the bar's chaos; it sounds when the level is over 255 less the density, is an accent
  over 192, and its velocity runs from VEL MIN to VEL MAX by the level. EUCLID: hits = density's share of the
  length, spread evenly; the downbeat is the accent at VEL MAX. A hit is a short trigger; a kit pad plays its own
  length.
- **Panel (page):** four rings, one a voice, the pattern round each with a playhead, steps that are there only by
  chaos drawn faint; in the middle the 5 x 5 map as a square to drag a dot on (X, Y). **Large view:** yes: the
  rings large, each voice's values under its ring as numbers, the scene slider, DROP and FILL as things to hold.
- **Move:** pages DENSITY (four, with X, Y, CHAOS, SCENE on knobs 5 to 8), VOICE (the chosen voice's values),
  FEEL. The step buttons show the chosen voice's 32 steps as two halves, lit where it hits; the top pad row is
  the four voices (press to choose, hold to mute), FILL, DROP down, DROP up, and STORE SCENE with a hold.
  Screen: the chosen voice's ring large.

*Changed in group 5* (docs/M0-AUDIT.md 145, built while the owner was away; each is in the final report to be
confirmed or turned back):

- **GRIII is built with the Euclid engine alone**, choice (b) above: no Grids maps are copied, so MODE, MAP X and
  MAP Y are not there, and its knobs 5 to 8 are CHAOS, SCENE, HUMANIZE and SWING. The licence question stays open
  for the owner. RATE's 1/1 is a sixteenth (sixteen steps a bar), so the first LENGTH of 16 is one bar. SCENE B is
  kept by KEEP B in the page (what is set now); there is no store with a hold on the Move yet. CHAOS's extra hits
  are drawn faint on the rings.
- **CHORALROOT's perform modes share RATE, DIV, ORDER, RANGE and GATE**: sixteen values have no room for each
  mode's own. What has no room is in its data: SLOP's AMOUNT, SWING, PATTERN, ROTATE, HOLD and RETRIG. STRUM's
  DIR is ORDER. The script's Strum 2 and Arp 2 are not checked against cr_move.c, which is not in this checkout,
  and are left out. The three SECRET pairs' notes (a power chord 0 7 12, augmented 0 4 8, a minor fourth chord
  0 3 5 7) and PATTERN's twelve patterns are the builder's, not the script's. One chord sounds at a time: a new
  root ends the one before.
- **CHORALROOT on the Move** is its eight chord keys on steps 1 to 8 at its front (types blue, extensions amber),
  the chord's name large on the screen and spoken; the Chords pad layout under Shift + Step 8 (keys, pads and
  roots on the pads) is not built yet, nor the chord pads on the Move.
- **RAKE**: a chord change replaces the markers at once, without a fade; the LFO has no clock sync. A push of the
  pick is the device's data (a count, how much, whether it sets the speed or adds to it) and makes no step of
  undo. In the page a drag sets the pick's speed; on the Move each turn of the wheel adds to it.
- **GRIII on the Move**: its steps show the chosen voice's first sixteen steps; the wheel chooses the voice and a
  press mutes it. A voice's own numbers (RATE, ROTATE, LENGTH, NOTE, velocities) and FILL, DROP and the scene on
  the pads are the page's for now.

---

## 3. Modulators

All are CAT_MOD devices in the track's slots (1.2). Each shows what it reaches and each depth.

### 3.1 LFO

| Value | Range | First |
|---|---|---|
| SHAPE | SINE, TRIANGLE, SAW, RAMP, SQUARE, S&H, SMOOTH | SINE |
| SYNC | FREE, CLOCK | CLOCK |
| RATE | 0.02 to 40 Hz, or 8 bars to 1/64 with dotted and triplet | 1/4 |
| PHASE | 0 to 360 | 0 |
| DEPTH | 0 to 100 % | 100 |
| SHAPE BEND | -100 to 100 % (pulls the wave early or late; a square's width) | 0 |
| RETRIGGER | FREE, NOTE, BAR | FREE |
| FADE IN | 0 to 8 s | 0 |
| POLARITY | BOTH WAYS, UP ONLY | BOTH WAYS |

Panel: one cycle of the wave drawn large with a dot riding it; drag left and right for RATE, up and down for
DEPTH; SHAPE as a row of small pictures under it. Move: the wave across the screen, moving; knob light pulses
with it. No large view.

### 3.2 RANDOM

The side bar's RANDOM (four sources that roll again on each note) stays as it is. This device is the one that
moves in time: MODE (STEP, a new value each beat of its rate; GLIDE, sliding between them; DRIFT, a slow walk;
NOTE, a new value on each note of the track), RATE (as the LFO's), SMOOTH (0 to 100 %), DEPTH, SPREAD (how far
from the middle it may go), SEED (0 = a new run every time, 1 to 99 = the same run every play), POLARITY. Panel:
the last two bars of what it made, scrolling, drawn as the stepped or sliding line it is. No large view.

### 3.3 ENVELOPE

TYPE chooses the stages, and the values not in use are not drawn:

- **ADSR:** ATTACK, DECAY, SUSTAIN, RELEASE.
- **AHR:** ATTACK, HOLD, RELEASE. No sustain: it runs through whatever the key does.
- **ADHSR** (the owner's name; attack, decay, hold at the sustain level for a set time, then release):
  ATTACK, DECAY, HOLD, SUSTAIN, RELEASE. With HOLD at its top (HELD) it waits for the key, which is ADSR.

And: CURVE (-100 to 100 %, the bend of every slope), DEPTH, VEL (0 to 100 %, how much the note's velocity scales
it), TRIGGER (NOTE: each note; LEGATO: only a note after silence; LOOP: it starts again when it ends, a shaped
LFO), POLARITY. Times 1 ms to 20 s.

Panel: the envelope drawn with a handle at each corner to drag, as the instruments' envelopes are, and a dot that
runs along it when a note plays. Large view: none; the panel is the picture.

### 3.4 Later, same slots

FOLLOWER (the level of the track's audio or another's as a signal), STEPS (sixteen drawn values) and KEYTRACK fit
the same slots. Not in this plan; named so the slot's list has room for them.

---

## 4. ZONES, the multisampler

A sampler instrument built by hand from samples. The reader for other makers' instruments (MULTI, core/multi.c)
stays as it is; ZONES uses its voices and its streaming, and a MULTI instrument can be opened as ZONES to edit.

- **A zone** (64 at most, in the device's block): a sample, a key range LOW to HIGH with a ROOT key, a velocity
  range, a GROUP (1 to 8), TUNE, LEVEL, PAN, START, END, LOOP (off, on, with its points), and WHEN: ON PRESS or
  **ON RELEASE**. A release zone plays when the key comes up, at a level that falls the longer the key was held
  (RELEASE FADE, 0 to 10 s, on the group).
- **A group** says how its zones are chosen when more than one fits the key and velocity:

  | TRIGGER | What plays |
  |---|---|
  | STACK | all of them together |
  | VELOCITY | the one whose velocity range holds the note; XFADE (0 to 100 %) blends neighbours |
  | ROUND ROBIN | the next each time, in order |
  | RANDOM | any, never the same twice running |
  | CYCLE | the next each time, and back to the first when a bar starts |

  These are the pad layer kinds a kit pad has (audit 82), by the same names where they match.
- **The instrument's own values:** an amp envelope and a filter with its envelope, PITCH, GLIDE, VOICES (1 to 16),
  one LFO. Everything else is a modulator's work.
- **Panel:** the keyboard along the bottom and the zones as blocks over it, as wide as their keys and as tall as
  their velocity range, coloured by group. Drop samples from the browser onto it: one lands on the key it is
  dropped on, several spread across from there, and names ending in a note name or a number are placed by it.
- **Large view:** yes, and this is where it is built: the same map at full width, edges of a block dragged to set
  its ranges, the chosen zone's wave under it with START, END and loop points as numbers (not knobs), groups as
  tabs with their TRIGGER. Right-click a zone: SET ROOT FROM THE KEY, ON RELEASE, DUPLICATE, REMOVE; right-click
  the map: SPREAD EVENLY, ONE ZONE A KEY, VELOCITY LAYERS FROM THE CHOSEN.
- **Move:** pages SOUND, FILTER, ENVELOPE, ZONE (the chosen zone's LOW, HIGH, ROOT, VEL LOW, VEL HIGH, TUNE,
  LEVEL, WHEN). Front item: the map drawn large. A zone is chosen by playing it (the last zone that sounded);
  LOW and HIGH can be set by holding the knob's touch and pressing a pad. Shift + press on the front: ADD A
  SAMPLE (the sound browser; it lands on the pad pressed next), REMOVE THE ZONE, GROUP TRIGGER. Sampling into
  it: the pad sampling that is there, recording into a new zone at the pad held.
- **Samples** follow the sample rule: zones point at their source; only what is recorded or changed is kept in
  the project.

*Changed in group 6:* ZONES is an instrument of its own (its own engine number and device) that plays through
MULTI's voices and reads its sounds as MULTI does. Its zones are kept in the track: zone n's sound is named in the
track's place n (the 64 a kit has for its pads and layers), its numbers beside it, its group's settings with the
track. A zone's numbers (keys, velocities, root, tune, level, pan, start, end, loop, WHEN, group) are read at each
note, so a change is heard at the next note with nothing read again; only a new or changed sound is read. Its own
values are MULTI's eight with DECAY, SUSTAIN, FILTER ENV (the level's envelope moving the cutoff), GLIDE, and one
LFO with RATE and two depths (PITCH and FILTER). A MULTI instrument opened as ZONES brings its first 64 regions.
What waits past this group, said so it is not read as done: sampling into ZONES on the Move, setting LOW and HIGH by
a knob's touch and a pad, and RELEASE FADE's curve beyond a straight fall.

Further choices made while building it (docs/M0-AUDIT.md 147):

- **Sounds are read whole up to 32 MB an instrument** (the Move's MU_PAGE_BYTES), as the page reads them; past that
  each sound is six seconds, the rest streamed, and the page says how many zones it leaves silent (docs/M0-AUDIT.md 153).
  A new, changed or removed sound reads every zone's sound again (in the background; what plays goes on meanwhile).
- **FILTER ENV follows the level's envelope** (one envelope, not a second). LFO PITCH reaches ±2 semitones, LFO
  FILTER ±3 octaves. GLIDE runs from the last note played. CYCLE starts again on each bar of the clock.
- **The Move's pages:** ZONE holds LOW, HIGH, ROOT, TUNE, LEVEL, VEL LOW, VEL HIGH and PAN; WHEN moves to a fifth
  page, PLAY, with GROUP, LOOP, and the zone's group's TRIGGER, XFADE and REL FADE. So GROUP TRIGGER is a knob there,
  not a row of the Shift + press list. A sixth page, POINTS, holds START, END, LOOP START and LOOP END, so the
  Move does what the page can (docs/M0-AUDIT.md 153).
- **Adding a sound on the Move:** a press on the front opens the sound browser, and a press there adds the sound
  as a zone on the key its name ends in (as the page places a drop), else on the key past the highest zone. It does
  not wait for a pad. Shift + press on the front: ADD SOUND and REMOVE ZONE, then the synth's usual rows. Delete +
  press on the front takes the chosen zone out at once. The starter sounds cannot be zones (they live in the
  program, not in files): the browser opens at the places, and pressing one says so.
- **The chosen zone follows the hand:** only a zone a note played by hand makes sound becomes the chosen one (a pad
  on the Move; a pad, the keys or MIDI in the page), so a knob turned while a clip plays stays on its zone.
- **In the page:** with the page's own engine, dropped files are kept in the browser (as `page:NAME`); with the
  Move's or the host's engine, a dropped file is refused with words saying to copy it to MY SAMPLES first, since
  the engine cannot read the computer's files. A sound from the browser's places works with either.
- **A preset, a rack and a device copied carry the zones** beside the device's values, as an ELASTICAT's carries its
  sixteen sounds. A release zone plays once through, whatever its LOOP says.
- **The Move lacks two of the page's:** OPEN AS ZONES and DUPLICATE are the page's only, for now.

---

## 5. The synths

Each is built in, eight voices unless said, with a value table inside the 128 an instrument has, a preset list
of at least twelve sounds made by ear, and a cost measured with `fd-bench` on the Move before its class is set.
None may take more than 12 % of a block with all voices sounding; if one does, voices come down before quality.

### 5.1 JUNE

The six-voice DCO sound: one oscillator a voice with a saw and a pulse that can sound together, a sub an octave
down, noise, one low-pass filter that will sing by itself, one envelope, one LFO, and the two-button chorus that
is most of the sound.

Checked on 5 December 2026 against the instrument's owner's manual
(`feverdream-design/manuals/Roland_Juno106_Owners_Manual.pdf`; a scan with no text in it, so it is read as
pictures; "p." below is the manual's own page number). Where JUNE differs from the instrument it is said.

- **Values** (30). Levels and amounts are 0 to 100 % unless a range is given; the times and rates are the manual's
  (p. 32).

  | Section | Value | Range | At rest | What it does |
  |---|---|---|---|---|
  | LFO | RATE | 0.1 to 30 Hz | 4 Hz | A triangle, the only shape it has (p. 17, 21) |
  | | DELAY | 0 to 3 s | 0 | How long after a key before the LFO is felt |
  | DCO | RANGE | 16', 8', 4' | 8' | |
  | | LFO | | 0 | Vibrato depth |
  | | PWM | | 50 % | With PWM BY at MAN, the width itself: 0 is a square, the top the narrowest pulse. At LFO or ENV, how far that source moves the width (p. 16, 17) |
  | | PWM BY | LFO, ENV, MAN | LFO | The 106 has LFO and MAN only. ENV is the older model's, kept |
  | | PULSE | off, on | on | Both waves may sound at once; with both off the sub and the noise are left |
  | | SAW | off, on | on | |
  | | SUB | | 0 | A square an octave down |
  | | NOISE | | 0 | |
  | HPF | HPF | 0, 1, 2, 3 | 1 | 0 lifts the bass, 1 passes everything, 2 and 3 cut from higher up (p. 18) |
  | VCF | FREQ | | | |
  | | RES | 0 to singing | | At its top the filter sounds by itself (p. 18) |
  | | ENV | -100 to 100 % | 0 | The instrument's ENV slider and its polarity switch as one value: left of the middle is the turned-over envelope (p. 19) |
  | | LFO | | 0 | |
  | | KEY | | 100 % | How far the cutoff follows the key (p. 18) |
  | VCA | VCA BY | ENV, GATE | ENV | GATE: full while the key is down, nothing after (p. 20) |
  | | LEVEL | -12 to 12 dB | 0 | The preset's own volume, there so presets can be matched (p. 20). The manual gives no figure for its -5 to +5: 12 dB each way to start, set by ear |
  | ENV | A | 1.5 ms to 3 s | | |
  | | D | 1.5 ms to 12 s | | |
  | | S | | | |
  | | R | 1.5 ms to 12 s | | |
  | CHORUS | CHORUS | OFF, I, II, I+II | I | II is the stronger. The 106 cannot have both (p. 29); I+II is the older model's, kept as the fourth step |
  | | HISS | | 20 % | The chorus's own noise; 0 is none |
  | PLAY | ASSIGN | POLY 1, POLY 2, UNISON | POLY 1 | Below |
  | | PORTA | OFF, then a time | OFF | The instrument's switch and its knob as one value (p. 23) |
  | | BEND | 0 to 12 semitones | 2 | Pitch wheel to pitch; an octave is the instrument's most (p. 23) |
  | | BEND VCF | | 0 | Pitch wheel to the cutoff, both ways (p. 23) |
  | | MOD LFO | | 30 % | How much vibrato the mod wheel brings: the lever pushed back (p. 21, 23) |
  | | VEL | | 0 | The 106 neither sends nor hears how hard a key is struck (p. 34). 0 is the instrument. Above it, velocity scales the VCA's level |

- **ASSIGN** (p. 22). POLY 1: each key takes a voice and keeps its whole release; for everyday playing. POLY 2:
  only the last note, or the notes struck together, keep their release; a new note cuts short the releases
  still sounding, and voices are handed on in order so PORTA slides from the note before. The manual gives it
  for portamento playing. UNISON (both buttons at once on the instrument): one key at a time with all six
  voices on it. Last key wins: the manual does not say which.
- **The lever** (p. 21, 23). Side to side it is the pitch wheel, feeding BEND and BEND VCF. Pushed back it
  brings the LFO onto the pitch at MOD LFO's depth, at the LFO's own RATE. Over MIDI the instrument sends that
  push as the mod wheel at nothing or full, and hears the mod wheel across its whole range as the depth (p. 35):
  JUNE hears the whole range. The Move has no wheels: there MOD LFO answers a pad's pressure. JUNE reads the
  pitch wheel, the mod wheel and pressure itself every block (`md_expr`), not through expression mappings: a
  bend has to move a held note, and a preset has to keep its lever amounts, which mappings are not saved with.
- **What the manual has that is the engine's, not JUNE's:**
  - Key transpose, an octave either way by key (p. 24): the TRANSPOSE device (2.1) and the track.
  - The hold pedal, CC 64 (p. 24, 27). The engine hears no hold pedal today, for any instrument. It is a gap
    in the engine and belongs to every instrument, so it is noted here for the owner and not built in group 7.
  - Tune, a quarter tone either way (p. 5, 33): the project's tuning when it has one.
- **Not carried over:** the 128-patch memory with its groups and banks, MANUAL, WRITE and memory protect, the
  tape save, verify and load, the patch-shift pedal, the MIDI channel button and the rear function switch.
  Feverdream's preset list and right-click lists do that work. Nor the limits of its keyboard (above its top C
  the saw drops and the pulse stops, p. 22).
- **106 patches, last in the group and the owner's to strike:** the manual gives the form its patches travel
  in (p. 35). A `.syx` of them dropped on the device becomes presets in the user's own presets, each read into
  the values above: straight lines first, then the curves fitted by ear, as the manual gives none. A patch
  holds only what is "under the red belt" (p. 7): ASSIGN, PORTA, the bend amounts and MOD LFO are not in it
  and stay where they stand.
  - One patch: `F0 41 30 0n pp`, 18 values, `F7` (n the channel, pp the patch number). The manual button's is
    `F0 41 31 0n 00`, 18 values, `F7`. One control moved: `F0 41 32 0n` number value `F7`.
  - Values 0 to 15, each 0 to 127: LFO RATE, LFO DELAY, DCO LFO, PWM, NOISE, FREQ, RES, VCF ENV, VCF LFO, KEY,
    VCA LEVEL, A, D, S, R, SUB.
  - Value 16, switches: bits 0 to 2 RANGE (001 16', 010 8', 100 4'), bit 3 PULSE on, bit 4 SAW on, bit 5
    chorus (1 off, 0 on), bit 6 which chorus (1 I, 0 II).
  - Value 17, switches: bit 0 PWM BY (1 MAN, 0 LFO), bit 1 ENV's sign (1 turned over, 0 as it is), bit 2 VCA
    BY (1 GATE, 0 ENV), bits 3 and 4 HPF (11 is 0, 10 is 1, 01 is 2, 00 is 3).
  - The scan is small on that page. Check the bits against a real dump before trusting them.
- **How it is made:** the saw and pulse from one phase so they stay locked (`blep`, `osc` in core/dsp.c), a
  four-pole ladder modelled with its drive and resonance loss rather than the SVF the SUB uses, the chorus as two
  short modulated delay lines at fixed rates and depths with the slight noise the real one has (HISS), stereo
  out as the instrument's is (p. 33). LEVEL near its top overdrives gently, as the manual warns it will (p. 20).
  With KEY at 100 % the singing filter plays in tune; the manual says the real one does not (p. 18), ours may.
  Four things the manual does not say, known of the instrument, to be checked against a recording before they
  are fixed: there is one LFO for all six voices, so a chord's vibrato and pulse width move together; DELAY
  starts again only when a key is struck with none held; the HPF is one filter after the voices are mixed, not
  one a voice; and the voices are never quite alike (cutoff, envelope times, where each wave starts), which is
  what makes UNISON thick. JUNE gives each voice a small fixed difference of its own and has no detune value,
  as the instrument has none.
- **Panel** (picture `09-june-lfo`, redrawn after this check: the owner has not seen the PLAY section). Left to
  right: the wave being made (saw, pulse and sub added, the pulse width moving), the filter's curve, the
  envelope with its four handles, the LFO, the chorus as two buttons, and PLAY: ASSIGN as three buttons over
  PORTA, BEND, BEND VCF, MOD LFO, VEL and LEVEL. Few knobs: what a picture can be dragged for has no knob.
- **Large view:** none. The panel is whole.
- **Move:** pages DCO, FILTER, ENV, LFO, CHORUS, PLAY; the screen's picture by page (wave, curve, envelope).
  The two chorus buttons are one stepped value, and so are ASSIGN and PORTA's OFF. Every one is spoken:
  "Assign, poly 2", "Porta, off".

*Changed in group 7* (docs/M0-AUDIT.md 148, built while the owner was away; each is in the final report):

- Where the table gives no figure, chosen by ear: FREQ 20 Hz to 18 kHz; the filter's ENV ±9 octaves at its ends; the
  filter's LFO ±4 octaves; BEND VCF ±4 octaves at the wheel's end; the DCO's LFO and MOD LFO up to an octave each way,
  by the square of the value (MOD LFO's 30 % is about a semitone). DECAY and RELEASE leave a hundredth at their time.
- LFO DELAY: nothing for the first half of it, then the LFO comes in over the second half.
- HPF: 0 a shelf lifting below 120 Hz by about 5 dB; 2 a high-pass from 240 Hz, 3 from 720 Hz (one pole each).
- The chorus: I at 0.51 Hz, II at 0.86 Hz, both reaching 1.7 to 5.4 ms; I+II fast (9.75 Hz) and shallow. HISS is
  heard only while voices sound, and fades after them, so a silent track is silent.
- POLY 2: every release still sounding is cut short (about 20 ms) at the next key, and PORTA slides from the key struck
  last. POLY 1: PORTA slides from what that voice played last. UNISON: the last key wins; letting it go goes back to a
  key still held, with no new attack.
- Each voice's own difference: its tuning by up to 3.4 cents, its cutoff by up to 0.017 octave, its envelope's speed
  by up to 7 %. (A first spread of 0.05 octave put the singing filter a semitone out between voices: narrowed.)
- PORTA's OFF is a word for the value's bottom (`PF_BOT`, as `PF_TOP` is for a top): OFF, then 5 ms to 3 s.
- The Move sent no pressure: a pad's pressure is now the track's pressure (the most of its pads held), heard by JUNE's
  MOD LFO and by every hand map that reads PRESSURE.
- Fifteen presets, INIT first (the table's "at rest"). On the Move they come after the person's own in LOAD, as FM
  TONE's factory sounds do. JUNE has no front item on the Move; the DCO page's picture draws its own sum of saw, pulse
  and sub.
- A step's lock on a value the six share (LFO RATE and DELAY, HPF, LEVEL, CHORUS, HISS) is heard as the newest note's,
  until a newer note comes. A slide bends in 60 ms even with PORTA off, as SUB's does.
- The `.syx` import is not built: the plan gives it last and the owner's to strike, and its bits are to be checked
  against a real dump first. It is a question in the final report.

### 5.2 QUARTET

Four oscillators, paraphonic, semi-modular: the big-knob four-voice sound.

- **Sound path, patched this way with nothing plugged in:** four oscillators (each TRIANGLE, SAW, SQUARE, NARROW
  PULSE; an octave switch; fine tune on 2, 3 and 4; SYNC of 2 to 1, 3 to 2, 4 to 3) into a mixer with NOISE,
  whose levels drive the filters when pushed; two ladder filters with one CUTOFF and a SPACING between them, in
  SERIES, PARALLEL or STEREO (one a side); two envelopes (filter, amp), each ADSR; LFO 1, with its own amounts
  to pitch and cutoff, and LFO 2, which reaches nothing until it is patched; a stereo analog DELAY (TIME,
  SPACING between the two sides, FEEDBACK, MIX, SYNC) at the end.
- **MODE:** MONO (four oscillators one note, the big unison), DUO (two and two), PARA (each key takes the next
  oscillator, four notes through the one pair of filters). Eight of these would cost too much and is not what it
  is; QUARTET is one voice of four oscillators.
- **The modular part: a patch side.** The device turns over (FLIP) to its back, laid out as the instrument it
  is modelled on is patched (the owner's copy of the manual is `feverdream-design/manuals/`; the mockup is board
  page "Synths, modulators, macros"): **a section for each module, holding that module's patch points**, and
  cables between them. 67 points, **sixteen cables**.

  | Module | Inputs | Outputs |
  |---|---|---|
  | KEYS | | PITCH, GATE, VEL, PRESS |
  | LFO 1 | RATE, SYNC | WAVE, S&H, NOISE |
  | OSCILLATORS, each of the four | PITCH, LIN FM, PWM | WAVE |
  | MIXER | OSC 1, OSC 2, OSC 3, OSC 4, NOISE | OUT |
  | FILTERS | IN 1, IN 2, CUT 1, CUT 2, AMT (the envelope amount) | OUT 1, OUT 2 |
  | ENVELOPES, filter and amp | TRIG | ENV, END (high once the envelope has run out) |
  | OUTPUT, the two amplifiers | IN 1, IN 2, CV 1, CV 2 | |
  | DELAY | IN 1, IN 2, TIME 1, TIME 2, FB 1, FB 2, MIX | |
  | ATTENUATORS, three | IN, CV | OUT |
  | LFO 2 | RATE | TRI, SQR |

  **Joined inside with nothing plugged in**, and what a cable does to it:
  - PITCH: the keys reach oscillator 1, and each oscillator's PITCH passes on to the next. A cable into PITCH 1
    reaches all four; a cable into PITCH 2 reaches 2, 3 and 4 and cuts them off from 1's.
  - Each oscillator's WAVE and LFO 1's NOISE are on their mixer channels. A cable into a mixer input takes
    that source's place, and the channel's level then sets the new source.
  - The mixer's OUT is on FILTERS IN 1, and on IN 2 or after filter 1 as SERIES, PARALLEL or STEREO says. A
    cable into either takes its place. CUT 1 passes on to CUT 2; a cable into CUT 2 moves filter 2 alone.
  - The filters are on the amplifiers' INs as the filter mode says; the amp envelope is on both CVs (in SPLIT,
    the filter envelope on 1 and the amp envelope on 2). The amplifiers are on the delay's INs. FB 1 passes on
    to FB 2.
  - GATE is on both envelopes' TRIG; a cable there takes its place. END into the same envelope's TRIG loops it.
  - An audio input's cable **replaces** what was joined; a control input's cable is **added** to its knob.
  - An attenuator's knob runs from the signal turned over (full left) through nothing (centre) to the signal
    as it is (full right). With nothing in IN it gives a steady level; with a cable in CV it is a ring
    modulator. With nothing in ATT 1's OUT, ATT 1 is added into ATT 2's OUT.

  A cable is full strength, as a real one is; dragging along it turns it down, which is the page's one addition
  (the instrument's two mults are not needed: an output takes any number of cables). Any output may go to any
  input, audio into control and back. Cables are in the device's value table (sixteen sources, sixteen targets,
  sixteen depths), so a preset carries its patch and a step may lock a depth. The track's modulators (section 3)
  reach its values as they do any device's; the cables are for what must be per note or at audio rate.
- **Panel, front:** the four oscillators' waves, the mixer's five levels, the two filter curves with the space
  between them, the two envelopes, the delay, LFO 1, and PATCH: the cables in use as a list.
- **Panel, patch side (FLIP):** the ten sections with their points at the rack's height. An output's name is on
  a filled chip. A cable is made by dragging from one point to another and is drawn hanging between the rows,
  behind the names; drag an end off to pull it. FRONT turns it back.
- **Large view:** yes: the patch side at a size to work on, with what is joined inside drawn dotted, and the
  cables in use as a row of chips under it, each with its depth.
- **Move:** pages OSC, MIX, FILTER, ENVS, LFO, DELAY, ATTEN, and PATCH: sixteen cables as a list (name small,
  depth large), knob 1 the depth, wheel press on a cable opens FROM then TO as two lists, each grouped by
  module. Spoken: "Cable 3, Filter envelope to Attenuator 1 in, 100 percent".
- **Cost, to be measured in group 8 before the count is kept:** sixteen cables any of which may be at audio
  rate. If the Move cannot hold sixteen, the builder says what it can and asks.

*Changed in group 8* (docs/M0-AUDIT.md 149, built while the owner was away; each is in the final report):

- A cable is read one frame late: each module's outputs as they were the frame before. So any output can go to any
  input, a loop included, with no order to settle, at the cost of one sample's delay.
- What a cable's full strength means where it lands: into a pitch, an octave; into a cutoff, five octaves; LIN FM,
  the oscillator's speed doubled at the top; PWM, the width from 5 % to 95 %; a delay's time, two octaves either way;
  an LFO's rate, four octaves. Into a sound's input it is the sound, as the plan says.
- TRIG with a cable in it is struck, not held: a rise starts the envelope, its attack always runs to the top, it holds
  while TRIG stays high and falls when it is low. END is high once the envelope has run out. So END into the same
  TRIG loops it, as the plan wants; with the keys' GATE it is the usual envelope.
- The ranges the plan left open, chosen by ear: CUTOFF 20 Hz to 20 kHz, SPACING ±3 octaves, the envelopes 1 ms to
  10 s, LFO 1 0.05 to 100 Hz, LFO 2 0.05 to 20 Hz, the delay 20 ms to 1 s (SYNC: a 32nd to a bar, at most 1.45 s),
  GLIDE up to 2 s. A slide bends in 60 ms when GLIDE is shorter, as SUB's and JUNE's do. The mixer's levels drive the
  filters by their square, bent softly when pushed.
- On the Move: pages OSC, TUNE (FINE and SYNC of 2, 3 and 4, and GLIDE: the plan's OSC had no room for them), MIX
  (with MODE and LEVEL), FILTER (with SPLIT), ENVS, LFO, DELAY, ATTEN, PATCH. PATCH's knobs are cables 1 to 8's
  depths; a press opens the sixteen as a list, as the plan has it. A cable made on the Move is full strength.
- QUARTET rests once what it makes (the delay's tail too) has fallen away, unless a cable goes into a TRIG, an
  amplifier's IN or CV, or the delay's IN: any of those may make it sound with no key (an END loop, DRONE).
- PITCH, the keys' output, is the newest key as it glides and bends, kept when the key is let go. A cable into PITCH n
  takes n and those after it off the key, as above; patching PITCH back in beside another cable keeps them on it.
- What comes into an input, and an attenuator's output, are held within eight, and the sound within about four, so
  a loop that feeds itself stays a sound. PARA from silence starts all four on the key.
- The large view's patch side folds into two rows when the page is narrower than one row needs.
- Thirteen presets, INIT first, six of them patched.

### 5.3 WAVES

Two wavetable oscillators, a sub, two filters.

- **Tables:** 256 frames of 2048 samples at most, mip-mapped at build or load so they do not alias. About 40
  built in, made by code at build time (additive series, PWM sweeps, formants, FM sweeps, folded sines, bit
  patterns), which keeps the page's download and the Move's package small. **User tables:** a WAV dropped on an
  oscillator is cut into frames of 2048 (or by the length its header gives), and any sample can be made a table
  (`MAKE A WAVETABLE`: 64 slices through it, each fitted to one cycle). User tables are kept by the sample rule.
- **An oscillator:** TABLE, POSITION, and a WARP of the read (NONE, BEND, MIRROR, SYNC, FOLD, PWM, FM FROM THE
  OTHER) with its AMOUNT; OCTAVE, SEMI, FINE; UNISON (1 to 5) with DETUNE and SPREAD; LEVEL, PAN. The SUB: SINE,
  TRIANGLE, SQUARE, octave, level.
- **After:** two filters (LOW, BAND, HIGH, NOTCH, COMB, each 12 or 24 dB, DRIVE) in SERIES or PARALLEL with each
  oscillator's share to each; three envelopes (amp, and two free) and two LFOs of its own, per voice, in a
  matrix of eight rows (source, target, depth) like Elasticat's; the track's modulators on top.
- **Cost:** unison is what costs. Eight voices x two oscillators x five unison is 80 readers; the cap is 32
  readers sounding, and UNISON comes down per voice as notes are added, said in the device's help.
- **Panel:** each oscillator's table drawn as the stack of its frames seen from the side, the frame being read
  bright, moving as POSITION is moved by hand or by anything else. Drag up and down on it for POSITION, across
  for AMOUNT. Filters as their curves, envelopes with handles.
- **Large view:** yes: one oscillator's table at full size, the frames as a surface, the single cycle being read
  under it, the table browser beside it with each table's picture, and the drop target for a file.
- **Move:** pages OSC A, OSC B, SUB + MIX, FILTERS, ENVS, LFOS, MATRIX. Screen: the cycle being read, large,
  changing as POSITION is turned. Tables are chosen from a list with the name large.

*Changed in group 9* (docs/M0-AUDIT.md 150, built while the owner was away; each is in the final report):

- Forty tables built in, 64 frames each, made from their spectra in ten copies a table (the top one with 512
  harmonics, each next one half as many), so a note reads the copy that cannot fold back. A note below about 40 Hz
  loses what lies above 512 times its pitch. A table is made the first time something names it (on the Move by the
  thread that loads sounds, in the page at the next command), not at build time, so neither the package nor the
  page's download carries them; a table named only by a step's lock is made at the next command in the page.
- User tables are the track's sixteen sounds, as ELASTICAT's are: TABLE lists the forty, then SOUND 1 to SOUND 16.
  A sound file dropped on an oscillator in the page goes into one of the sixteen (the place its table already reads,
  else the first empty one) and becomes its table. `MAKE A WAVETABLE` is one device-wide value, TABLE CUT: FRAMES
  (frames of 2048, at most 256, spread through a longer sound) or CYCLES (64 places through the sound, one cycle found
  at each by its own period and fitted to a frame). A WAV header's own frame length is not read. The starter sound a
  synth track's places are given counts as nothing, in the first place too.
- The Move's pages: OSC A, OSC B, UNISON, SUB + MIX, FILTER 1, FILTER 2, ENVS 1-2, ENV 3, LFOS and the matrix on four
  (MATRIX 1-2 to 7-8, a row's source, target and depth as ELASTICAT's are). UNISON and ENV 3 got pages of their own;
  ENV 3's page also has SUB TO F2. On OSC A or OSC B a press of the wheel opens the 56 tables as a list, the name
  large; a press puts one on and the list stays, to try the next.
- The two filters' routing: SERIES sends 1 into 2 (A TO F2, B TO F2 and SUB TO F2 send that much past filter 1
  straight into 2); PARALLEL gives each source's share to filter 2 and the rest to 1. COMB's SLOPE at 24 means its
  feedback is negative (the comb an octave down, hollow). KEY follows the key on both cutoffs.
- ENV 1 is the level's; ENV 2 and ENV 3 are free, for the matrix. An LFO at FREE runs on its own and a new voice
  starts at its phase; at KEY each voice starts it again.
- Six voices, not eight, and the reader cap is 16, not 32. Measured on the Move, eight voices could not keep under
  12 % of a block at their worst (both oscillators, FM and FOLD, filter 1 at 24 dB with DRIVE, the comb, the matrix
  busy): 573 µs at first, 400 µs with the cap at 24 and the per-step work done once a block. Six voices with 16 readers
  is 301 µs, 10.4 %; as it comes, 134 µs. As 5. says, the voices came down, not the sound. With more readers asked for
  than 16, every voice's UNISON comes down by the same share; one left in the middle is made as loud on each side as
  the spread ones it stands for.
- The page: the stack of frames is drawn from the side, the cycle being read bright (white while a note sounds); its
  name above it with arrows for the table before and after, a click opening the large view. The rest is on five tabs
  (FILTERS, ENVS, LFOS, MATRIX, PLAY), as ELASTICAT's are. The large view's table browser scrolls with the wheel; each
  table's picture is its middle frame.
- Sixteen presets, INIT first.
- After the second reading: tables are matched by loudness (RMS), not peak, and pictures are drawn by their own peak;
  the reader cap counts a step's locks and only the oscillators heard; on the Move one table is made per call of the
  loading thread, under the bin's hold. In the page, tables are still made on the audio thread at the next command, so
  the first use of a table, or a TABLE CUT change with many sounds, can glitch: a known limit, a question in the
  final report.

### 5.4 STRUM

Six strings that are plucked, struck and strummed, with the physics in the strings.

- **A string:** a waveguide (the PLUCK's delay line made longer: two-way, with a fractional delay for tuning, a
  loss filter for damping, an all-pass for stiffness so thick strings are a little sharp in their partials) and
  a pick: POSITION along the string, HARDNESS, and FORCE from velocity or pressure. A string that is ringing and
  is plucked again is plucked **into what it is doing**, which is what makes a strum sound like one. A finger laid
  on it (MUTE) damps it; pressure on its pad after the pluck damps it by how hard.
- **The body:** the six strings feed each other a little (SYMPATHY) and feed a body, a bank of eight resonances
  with three sets (WOOD, STEEL, BOX) and its SIZE, then an optional AMP (drive and a speaker's curve) for the
  electric end.
- **Values:** TUNING (STANDARD, DROP D, OPEN G, OPEN D, DADGAD, BARITONE, BASS (four strings), OWN with six
  notes), CAPO (0 to 12), DECAY, DAMPING, STIFFNESS, PICK POSITION, PICK HARDNESS, SYMPATHY, BODY, SIZE, AMP,
  DRIVE, and for notes that are not strummed by hand: STRUM TIME (0 to 200 ms across the six), DIRECTION (DOWN,
  UP, ALTERNATE), HUMAN (0 to 100 %, uneven timing and force).
- **Played three ways:**
  1. **Notes in** (a clip, another layout, MIDI): each note is given to the string that can play it nearest the
     hand's position, as a guitarist would; a chord arriving together is strummed over STRUM TIME. A note's
     string can be locked on a step.
  2. **The strum row.** With STRUM chosen the pads have a layout of their own (listed under Shift + Step 8): the
     **bottom row is the strings**, the six middle pads low string to high and the two end pads MUTE ALL and
     STRUM ALL; a finger dragged along the row plucks each string as it reaches it, its pressure the force, in
     either direction. The **three rows above choose the chord**: 24 pads, seven degrees of the track's scale
     across and major, minor/seventh and sus/add colours by row, the other pads CAPO up and down and a free
     "open strings". A chord pad held frets the strings to that chord's shape (real shapes, from a table of
     fingerings by chord and position, so the voicing is a guitar's); the strings sound when strummed. Chord in
     the left hand, strum in the right: different hands.
  3. **The page:** the six strings drawn across the panel. Drag the pointer across them to strum, with the
     speed of the drag as force; click one to pluck it where it is clicked (which is its PICK POSITION for that
     pluck); the strings are drawn vibrating from the model's own state. The chord is chosen from a row of
     chord cells beneath, or by keys 1 to 7.
- **Large view:** yes: the neck with the frets, the fingers of the chord shown on it, the six strings long
  enough to strum with care, and the chord table to edit a shape (drag a finger to another fret).
- **Move screen:** six lines across, each shaking as it sounds; the chord's name large when it changes; the
  chord and each strum are not spoken while playing, the chord's name is on the wheel's touch.
- **Cost:** six waveguides and a body is a little over the PLUCK's six notes; measured, not guessed.

*Changed in group 10* (docs/M0-AUDIT.md 151, built while the owner was away; each is in the final report):

- Shapes are found, not looked up: of every way to fret the chord within four frets of HAND, the one kept sounds the
  most strings, has every note (a seventh's fifth may go), the root in the bass, no gap and at most four fingers or a
  barre. The common open and barre shapes come out as a guitarist plays them (tools/strumtest.c checks eight). A shape
  edited by hand (the large view) is kept for that chord, tuning and capo, up to 31, in the track's instrument blob
  (1.1.2), the first instrument to keep one.
- The chord pads latch: a press frets the strings and they stay so, the chord in the left hand free to leave the pad.
  Their rows are triads, sevenths, and sus4 (sus2 where the scale's fourth is not perfect); the last column OPEN,
  CAPO down, CAPO up. Ten colours in all (major, minor, diminished, seventh, major seventh, minor seventh, minor
  seventh flat five, sus4, sus2, add9) are on CHORD, the page and the large view.
- STRUM puts its own pad layout on when it is chosen, and IN KEY back when it goes; the other layouts stay listed.
- A lock on CHORD holds from its step until the next lock on CHORD or a change of the value, as a chord change in a
  song does; without that, each strum after the locked step went back.
- A note's off lets go a fretted string (damped) and leaves an open one ringing; the strum row's strings ring on when
  their pads are let go. Pressure damps the strum row's strings only (a note in has no pad under a finger).
- Notes below 12 are the strum row's (0 to 5 the strings, 6 MUTE ALL, 7 STRUM ALL), so a clip keeps them as notes.
- In the page a click plucks the string at its PICK POSITION, not where the string is clicked: a pluck carries no
  position of its own. A finger is put on the neck with a click, not dragged.
- A front item on the Move draws the strings; the wheel's touch, or a press on it, says the chord string by string.
- A page more on the Move, SHAPE, edits the chord's shape as the page's neck does: a knob a string (X, OPEN, fret 1
  to 19), and SHAPE, YOURS while an edit is kept, FOUND to forget it (docs/M0-AUDIT.md 153).
- Measured on the Move: 42 µs as it comes, 51 µs at its worst, 1.76 % of a block, medium.
- A step's lock on CHORD holds until the next lock or the end of the pass: each pass of a loop begins on CHORD.
- After the second reading: shapes reach fret 19, a note pressed and let go in one block is played then let go, the
  strum row's pressure damps only the strings whose pads are held, and the strings stay in tune with DAMPING high.
- Twelve presets: ACOUSTIC, NYLON, STEEL BRIGHT, CLEAN AMP, CRUNCH, BASS, TIN BOX, OPEN G SLIDE, DADGAD DRONE,
  BARITONE, MUTED FUNK, HARP.

### 5.5 EVIL GENIUS

*Added 5 December 2026 at the owner's word ("a new instrument device based on evil genius. It should include the
SID chip computer brain art, and also have built in PAL Modulation"). **Approved by the owner on 5 December 2026**
as drawn, with speech left out for now; what was decided is at the end.*

The owner's EvilGenius (github.com/Quixotic7/evilgenius, a SID groovebox for the M-VAVE FM-1; its Move port is
the source of `plat/move/`) as one instrument: **a whole SID chip a voice**, with the chip's three oscillators,
its three envelopes and its filter, and **PAL**, three modulators inside the device that move once a frame as a
C64 tune's player does. Its face is the Evil Genius itself: the SID chip's brain in a jar of green liquid on its
computer.

Read for this: EvilGenius 0.1.2's `core/voice/quad/quad_voice.h` (SID TONE's values and ranges),
`core/voice/sid/sidsynth.h` (how a C64 player drives the chip a frame at a time), `core/ui/ui_snd.c` (its sound
pages), `core/ui/ui_idle.c` and `px_art.h` (the brain), and PLAYING.md's ARP waves.

- **A voice** is one chip (`sid.c`: the 6581 or the 8580, clocked 985 248 times a second in batches, about 22
  chip cycles a sample). Its three oscillators are one note: a main one and two partners at their own intervals,
  detuned, or silent as sync and ring sources. Eight voices, so eight chips and 24 oscillators.
- **The chip's bits are buttons.** An oscillator's WAVE is the chip's four wave bits, TRI, SAW, PUL and NOI:
  light more than one and the chip combines them as the real one does (the firmware's nine: OFF, the four, TRI+SAW,
  PUL+TRI, PUL+SAW, all three; NOI does not combine and puts the others out). The filter's MODE is its three
  bits, LP, BP and HP (LP+HP is the notch, none is off), and IN is the three bits that send each oscillator
  through the filter or round it. SYNC and RING are two bits an oscillator, each by the oscillator before it
  (1 by 3, 2 by 1, 3 by 2).

- **Values** (72).

  | Section | Value | Range | At rest | What it does |
  |---|---|---|---|---|
  | PAL | CLOCK | 50, X2, X4 | 50 | Frames a second: 50 (PAL), 100 or 200, the "multispeed" of later C64 tunes. One clock for the device |
  | PAL 1, 2, 3 | WAVE | TRI, SIN, SAW, SQR, S&H, EXP, RMP, OWN; then the chords OCT, 5TH, MAJ, MIN, SUS, 7, MI7, MA7, DIM | 1 TRI, 2 TRI, 3 MAJ | A shape, or a chord: the chord's notes one after another. OWN is a shape drawn by hand (below) |
  | | TO | OFF, PITCH, PITCH 1, PITCH 2, PITCH 3, WIDTH 1, WIDTH 2, WIDTH 3, WIDTH ALL, FREQ, RES, FILTER ENV, DETUNE, LEVEL | 1 PITCH, 2 WIDTH ALL, 3 PITCH | What it moves |
  | | SPEED | 1 to 16 frames a step, then 1/64 to 1 BAR a step | | For a chord, how long each note lasts. A shape's cycle is eight times as long and is read every frame: at 1 frame it is 8 frames round, the 6 Hz vibrato at CLOCK 50; at 4, the 32-frame sweep |
  | | DEPTH | -100 to 100 % | 0 | With a chord on a pitch it is named RANGE and reads DOWN 3, DOWN 2, DOWN 1, OFF, UP 1, UP 2, UP 3: the direction, and how many octaves the chord climbs. The notes are the chord's semitones exactly |
  | | PHASE | 0 to 100 % | 0 | Where in the shape or the chord it starts |
  | | FADE | IN 5 s to 0 to OUT 5 s | 0 | The depth growing after the note, or dying away: the delayed vibrato |
  | | TRIG | FREE, NOTE, ONCE, HOLD | NOTE | FREE: every note of the track in step. NOTE: starts again with each note. ONCE: runs through and stays on the last. HOLD: keeps the value it had when the key went down |
  | OSC 1, 2, 3 | WAVE | the four bits | 1 PUL, 2 and 3 off | |
  | | COARSE | -24 to 24 semitones | 0 | |
  | | FINE | -100 to 100 cents | 0 | |
  | | WIDTH | 0 to 100 % | 50 | The pulse's width |
  | | MOD | SYNC, RING: two bits | off | By the oscillator before it. An oscillator with no wave lit still syncs and rings the next |
  | OSC | DETUNE | 0 to 100 % | 0 | Spreads 2 and 3 apart from 1 |
  | ENV 1, 2, 3 | A, D, S, R | 0 to 15 each | | The chip's own envelopes with the chip's own sixteen times (attack 2 ms to 8 s, decay and release 6 ms to 24 s) |
  | ENV 2, 3 | LINK | off, on | on | Follows ENV 1 |
  | ENV | RESTART | 0 to 127 ms | 2 | Hard restart: a struck voice's gate is held off this long first, so an attack is always sharp |
  | FILTER | FREQ | 0 to 2047 | 2047 | The chip's own register, shown as its number: what it is in Hz depends on the chip |
  | | RES | 0 to 15 | 0 | |
  | | MODE | LP, BP, HP: three bits | off | |
  | | IN | 1, 2, 3: three bits | all | |
  | | ENV | -100 to 100 % | 0 | The filter envelope's reach |
  | | KEY | 0 to 100 % | 0 | Key tracking |
  | FILTER ENV | A, D, S, R | 0 to 100 % | | A software envelope, the fourth tab of ENV: the chip has none for its filter |
  | FILTER | CHIP | 6581, 8580 | 6581 | The old chip's dirty filter or the new one's clean one |
  | VOICE | MODE | POLY, MONO | POLY | |
  | | UNISON | 1 to 8 | 1 | Chips stacked on one note; the notes that can sound come down to match |
  | | DETUNE, SPREAD | 0 to 100 % | | The stack's tuning and its width left to right |
  | | PORTA | OFF, then 5 ms to 5 s | OFF | |
  | | GLIDE | ALL, LEGATO | ALL | |
  | | VEL | 0 to 100 % | 50 | Velocity's reach on level |
  | | LEVEL | -24 to 12 dB | 0 | |

- **PAL, and why it is inside the device.** A C64 tune's player runs once a television frame, 50 times a second
  on a PAL machine, and writes the chip's registers then and at no other time. So its vibrato, its pulse-width
  sweep and its chords all move in steps of a fiftieth of a second, and a chord is one voice jumping through its
  notes a frame at a time: the buzzing chord of the old games. The track's own modulators (1.2) are smooth, one
  value a track, and cannot do this: PAL is **stepped on the frame and separate in every voice**, so each note of
  a chord played on the pads has its own arpeggio and its own fading-in vibrato.
  - A PAL modulator's value changes only on a frame. FREE counts the device's one frame clock, so every note is
    in step; NOTE, ONCE and HOLD count frames from the note itself, so a chord's first note is always a whole
    frame long.
  - A chord at SPEED 1 frame, CLOCK 50 is the classic: three notes in 60 ms. At X4 the steps are too fast to
    hear apart and a shape is near smooth.
  - **A shape of your own** (the owner, 5 December: "maybe a create your own shape"). OWN, last in the SHAPE
    list, is up to 16 steps drawn by hand, one for each of the three modulators: each step -100 to 100 %, or
    -24 to 24 semitones when TO is a pitch, which makes it an arpeggio of your own; a LENGTH (1 to 16); and a
    LOOP step it goes back to after the last (1 plays it all round; a later step plays the start once, then
    the rest round and round: the C64 player's table with its loop point, for a struck start and a held tail).
    SPEED is frames a step, as for a chord; DEPTH scales it; ONCE stops on the last step. In the rack it is
    drawn on the stairs: drag in a column for that step, and the stairs show LENGTH and LOOP as two marks to
    drag. The 54 numbers are data beside the values (1.1.2), so presets, copy and undo carry them; choosing OWN
    for the first time copies in the shape or chord that was sounding, so there is something to bend.
  - **This is wider than the firmware,** where only the chords step by frames and the other shapes are smooth
    LFOs (a question for the owner below).
  - The track's modulators, the expression mapper and macros reach EVIL GENIUS's values as any device's, PAL's
    SPEED and DEPTH included. The firmware's eight modulation slots are not carried over for that reason.
- **Panel** (`18-evil-genius`): PAL, OSC, FILTER, ENV, VOICE.
  - **PAL** is first and the widest, with the picture: the machine, 100 by 88 dots at one dot a cell, in the C64's
    sixteen colours as EvilGenius draws it (`docs/mockups/devices/render/genius_art.py` holds both pictures as
    rectangles, read out of the firmware's `px_art.h`). It is alive: **the liquid boils by the frame clock** (a
    bubble climbs a dot a frame, so X2 and X4 are seen), **the brain laughs while a note sounds** (its second
    picture, shaking), the spark between its pylons jumps on each new note, the left monitor shows the wave
    leaving the chip and the right one the chosen modulator's stairs. It is the device's face and is not dragged
    on. CLOCK is under it.
  - Beside it: the modulator's tab (1, 2, 3), TO as a list, **the stairs** (its next frames as steps, a tick a
    frame, the frame being played bright; drag across for SPEED, up and down for DEPTH), then **SHAPE and CHORD,
    two buttons that each open a list** (the owner, 5 December: lists, not rows of buttons): the eight shapes
    and the nine chords. The one in use is lit with its name; the other shows a dash. WAVE is still one value.
    Then SPEED, DEPTH (RANGE), PHASE, FADE, and TRIG. TO is a list in the same way.
  - **OSC**: the three oscillators' waves side by side, the chosen one framed, an S or an R and an arrow where
    one syncs or rings the next. Click one to choose it; drag on it across for WIDTH, up and down for COARSE.
    Under them the chosen oscillator's wave bits, its SYNC and RING, and COARSE, FINE, WIDTH, DETUNE.
  - **FILTER**: the curve (drag across for FREQ, up and down for RES), the mode bits, the IN bits, FREQ, RES,
    ENV, KEY, CHIP. **ENV**: tabs 1, 2, 3 and FILTER, the envelope with a handle a corner, A D S R, RESTART,
    LINK. **VOICE**: as the table.
- **Large view** (`19-evil-genius-large`): yes. The machine at two dots a cell, laughing. **The frames**: a row
  for each PAL modulator, 48 frames across, a column a frame, the frame being played bright in all three, a
  chord's notes named over its steps; drag in a row for its SPEED and DEPTH. A row on OWN is where a shape is
  drawn with room: a handle a step, a LOOP flag to drag, a line where the steps end. **The chip**: the three oscillators,
  which of them pass through the filter and which go round it, the volume; and the chip's registers as the
  newest voice last wrote them (each oscillator's FREQ, PW, CTL, AD, SR; the filter's CUT, RES, IN, MODE, VOL),
  a number bright in the frame it changed. It is the monitor's place for this device: it shows PAL working.
- **Move.** Pages PAL (CLOCK and the chosen modulator's seven; the page pressed again is the next modulator),
  OSC (again: the next oscillator), FILTER, ENV (again: the next of the four), VOICE. Screen at rest: **the brain
  in its jar in one ink**, as EvilGenius for Move already draws it at this screen's size
  (`evilgeniusmove/src/screens.c`, the intro's brain), its liquid boiling by the frame clock and the brain
  laughing while a note sounds; no words. A knob touched: its name small and its value large, with its moving
  picture: the stairs for a PAL value, the wave for an oscillator's, the curve for the filter's. The bits are
  stepped knobs: WAVE turns through the nine, MODE through the eight. **OWN on the Move:** on the PAL page with
  OWN chosen the sixteen step buttons are its steps, lit to LENGTH, the LOOP step in another colour; hold a
  step and turn the wheel for its value (step in one hand, wheel in the other), spoken as "step 5, plus 7";
  LENGTH and LOOP are two knobs of that page. The screen shows the stairs large. Every change is spoken ("PAL 1, chord
  major", "oscillator 2 wave, saw and pulse", "filter in, 1 and 2").
- **Sounds.** At least twenty-four, brought from the firmware's own (its 83 that are not speech: HERO LEAD, PWM
  STRINGS, CLAVI PULSE, DOM7 STAB, MAJ7 DREAM, DUET ARP, SQUARE KICK, LASER GUN and the rest), each checked by
  ear here: an LFO there is a PAL modulator here.
- **How it is made.**
  - The chip model and the voice round it are ported, not written again: `core/voice/sid/sid.c` and `sid.h` (from
    FM-1 SID, Joakim Eriksson, **BSD-2-Clause**: its notice goes into THIRD_PARTY_LICENSES.md) and the owner's
    own SID TONE (`core/voice/quad/quad_voice.c`, MPL-2.0 in EvilGenius, here by the owner as its author).
  - The chip is given the engine's sample rate and the frame is counted in samples (882 at 44.1 kHz and CLOCK
    50), so two runs give the same samples at any block size. Notes start on the sample they are played; only
    PAL waits for the frame.
  - **Cost** is the question: eight chips, each stepped about 22 times a sample. Measured with `fd-bench` on the
    Move before its class is set; over 12 % of a block and the voices come down before the chip is made coarser.
    UNISON spends voices, it does not add chips.
  - Tests: a note's samples the same in the page and on the Move; a chord on PITCH gives the chord's semitones
    exactly at each frame; FREE keeps two notes' frames together; ONCE ends on the last note; HOLD holds; X2 and
    X4 halve and quarter a step; an OWN shape plays its steps, loops from LOOP, ends at LENGTH, and is in a saved
    preset; the wave, mode and IN bits each change the sound and survive save and load.
- **Not carried over:** the firmware's sequencer, step locks, effects tower and mix (Feverdream has its own);
  DRIVE and CRUSH inside the sound (they are audio effects here); the modulation slots (above); voice priority
  and the glide's slope; MIDI tracks.
- **Decided by the owner** (5 December 2026: "Approve", to EVIL GENIUS as drawn with speech left out for now,
  after asking for CHORD and SHAPE as lists and for a shape of one's own, which are in the pictures).
  1. **Speech is left out for now.** The firmware's VOX words and SAY are SAM, the Software Automatic Mouth,
     which has **no licence** (EvilGenius's LICENSING.md; the Move port already builds without it,
     `say_stub.c`), and the stored words are SAM's output. Feverdream's repository is public. If it is wanted
     later it is a step of its own: a WORD section, the word as a fourth bit of the filter's IN, and the licence
     settled first.
  2. **Every PAL shape steps on the frame**, as drawn, not the chords alone as in the firmware.
  3. **The name** EVIL GENIUS, and the brain as the PAL section's picture and not a thing to drag on.
  4. **The order** was not changed: it is group 11, after STRUM. It is a port of working code and can be moved
     up at the owner's word.

*Changed in group 11* (docs/M0-AUDIT.md 152, built while the owner was away; each is in the final report):

- **The pages are flat**, twelve of them (PAL 1, 2, 3, OSC 1, 2, 3, FILTER, FILTER ENV, ENV 1, 2, 3, VOICE), and
  not five pages each pressed again for the next modulator, oscillator or envelope: the wheel already walks the
  pages, and a page that changes what it is under the same press would need its own words and its own light.
- **LENGTH and LOOP are knobs 1 and 2 while a step is held**, not two knobs of the page, which has its seven PAL
  values on them: the hand holding the step and the hand on the knobs stay apart.
- **OWN is seeded in the engine**, from what the modulator was doing, the first time OWN is chosen, by hand or in
  a preset; a shape at DEPTH 0 is taken in at a quarter (chords), a half (pitch) or whole, DEPTH set to match. The
  seed, like the value set that brings it, is not a step of undo; a step drawn after it is.
- **The Move's right monitor shows the first modulator in use**, the left the wave; the plan did not say.
- **The large view draws the machine at one dot a cell when the room is short.** The machine at two dots, the
  frames and the chip need about 790 dots across; a window of 1800 gives about 740, so most windows get the machine
  at one dot, and the frames and the chip whole.
- **The firmware's modulation slots, DRIVE, CRUSH and PAN are not carried over**, as the list above says; no
  stand-in was added.
- **OWN on a pitch is whole semitones within two octaves**, as the Move's wheel turns it: a vibrato under half a
  semitone seeds as nothing, and a chord's notes past 24 semitones (RANGE 3) are held at 24.
- **Turning WAVE on past OWN gives DEPTH back**: a stepped knob passes OWN between RMP and OCT, and its seed set DEPTH
  to 100 %; DEPTH now returns to what it was when WAVE leaves OWN, unless it was turned meanwhile.

---

## 6. How it is built: the groups

A group ends with: its tests written and passing with all that were there (`make check`, `make test`,
`make web-test`), each device tried by hand in the page, a figure from `fd-bench` on the Move for anything that
sounds, an audit section in docs/M0-AUDIT.md in the usual form, the Move backed up and the build installed, and
a short report: what was built, what was not, what was found, and what the owner must decide.

Before each group the builder reads this section's design again against the code as it then is, and where they
disagree writes the change into this file first.

| Group | What | Why here |
|---|---|---|
| **1** | The MIDI effect zone (1.1, 1.1.1, 1.1.2), MONITOR, TRANSPOSE, SCALE, CHANCE, MONO, HARMONIZE, and the large view opened to any device (1.4) with MONITOR's as the first | The zone is the one engine change everything in section 2 needs, and MONITOR is the tool that shows it working. Small devices prove the zone, the belt, the page's panels, presets and speech before the arp leans on them |
| | **Stop. The owner reviews group 1**: the zone's place in the belt and the page, how a MIDI effect is added and heard, the words. What is changed there is changed before anything is built on it | |
| **2** | ARP with its two patterns and its large view, REPEAT, CHORD, RANDOM NOTE, SELECT | The rest of the OMX-27 set |
| **3** | Modulator slots (1.2), LFO, RANDOM, ENVELOPE, the side bar's MODULATORS tab, mapping on the Move | |
| **4** | Macros on every track and rack presets (1.3) | After modulators, so a rack preset has all its zones from its first version |
| **5** | CHORALROOT, its pad layout and large view; RAKE; GRIII (its licence question, 2.8, asked at the start of this group) | Need the zone (1); RAKE shares the arp's orders (2) and is fed by CHORD and CHORALROOT; CHORALROOT's values are 2.4's, checked against the firmware first |
| **6** | ZONES | |
| **7** | JUNE | The smallest synth; it sets the pattern for the three after: table, voices, panel, Move pages, presets, bench |
| **8** | QUARTET | |
| **9** | WAVES | |
| **10** | STRUM, its pad layout and large view | The most new physics and the only new way of playing |
| **11** | EVIL GENIUS (5.5), its PAL modulators, its picture and its large view | Added 5 December 2026. Last so the groups before it keep their numbers; a port of the owner's working code, so it may be moved up at the owner's word. Approved by the owner on 5 December 2026 |

After the owner's review of group 1 the build goes on through groups 2 to 10 without waiting, and then group 11, one group at a
time, each ended as above. A group is not begun while the one before has a failing test. Between groups the
builder has a second reader go over the group's diff for faults before it is installed. If a group turns up a
choice that is the owner's (a layout on the Move, a name, a thing that cannot be done as written), the builder
asks, and goes on with the next group's parts that do not depend on the answer.

Not in this plan, and said so the plan is not read as promising them: per-voice modulators, racks inside chains,
the outside device format widened to MIDI effects and panels, FOLLOWER / STEPS / KEYTRACK modulators, automation
recording of macro moves.

## 7. The owner's notes after playing it (5 December 2026)

Four things the owner found on playing what groups 1 to 11 built. They come before any new device. Each gets a
check that fails before its fix. The two probes named are in `tools/probes/` (built as the tests are, against the
whole engine).

### 7.1 A held note hears every value

**The rule.** A value turned while a note sounds changes that note within a block, on every instrument, whoever
turns it: the hand, a macro, a modulator, a step lock on a step with no note. Excused are only values that by
their nature act at a note's start (a stage of an envelope already passed, a trigger or reset mode, the voice
count and its priority, a strum's time and direction), and each instrument's excused values are listed by name
in its test, so that nothing is excused by being forgotten.

**Found** (`tools/probes/held-note.c`: a pad held, each value sent to its top and to its bottom by PARAM_SET,
the second half second compared with an untouched run). Unheard on a held note at defaults: FM TONE 85 of 115
(RATIO A, RATIO B, DETUNE, FEEDBACK and MIX among them), ELASTICAT 95 of 116, QUARTET 72 of 98, WAVES 67 of
89, EVIL GENIUS 58 of 72 (CHIP, MODE, FREQ, RES, IN, UNISON), STRUM 16 of 27, PLUCK 8 of 10, JUNE 7 of 30, SUB 7
of 27, FM 3 of 18. Many of these are a value whose part is silent at defaults (a second oscillator at level 0, a
mod slot with no depth), so the count is a ceiling, not the fault's size: the test first sets what a value
depends on (its part's level up, its routing on, its slot's depth), then judges it.

### 7.2 Every picture moves with its value

DESIGN.md rule 9 and the owner's screen rules: a picture shows the value as the sound is using it, and moves
while it is modulated; the hand's value holds still. Today only an instrument with a `peek` is read back
(`d_live`, core/dsp.c 1797): MULTI, JUNE, QUARTET and WAVES have one, FM, PLUCK, FM TONE, ELASTICAT, STRUM and
EVIL GENIUS have none, and the page's panels read the sub synth's newest voice alone (`S.live`).

- **Every instrument gives `peek`**: any value as its newest voice has it (locks, modulators, macros and its own
  LFOs and envelopes applied), and its filter and level envelopes' stage and level.
- **Effects, MIDI effects and the mix** show the modulated value too: the value a modulator or macro has put it
  at this block, read where the engine applies it.
- **The page**: every panel's picture, every knob's arc and band draw from that live value, on every device, as
  the sub synth's does. `S.live` grows to carry it for the device shown.
- **The Move**: the knob card's icon and the eight icons of a page move with it, and the knob's light is as bright
  as the live value (this is review item B, "the knob light does not show a modulated value").
- **The test**: for every device and every value with a picture, a modulator mapped to it makes the picture's
  input change frame to frame, in the page's view and the Move's.

### 7.3 EVIL GENIUS: the whole of the brain's animation, and the runner

The device shows the firmware's own animations, from `evilgenius/core/ui/ui_idle.c`, `ui_room.c` and
`px_art.h` (the owner's, MPL-2.0, as the brain already is), not a still with a laugh over it.

- **The machine** (ui_idle.c): the spark between the pylons and under the feet coming and going; the liquid
  boiling by PAL's frame clock; the monitors stepping with the beat; the laugh (GENIUS_HA, shaking) on each beat
  while it plays and for as long as a note sounds; a bolt thrown from under the computer on each new note, a
  burst where it lands.
- **The runner** (ui_room.c's agent, sprites PXS_AGENT_STAND, RUN1 to RUN3, FLIP): a girder under the machine,
  the width of the picture. He lands on each note as it sounds, at a height by its pitch across the notes lately
  played; runs for as long as it is held; somersaults the gap to the next, the longer the gap the higher; a
  bolt that catches him flashes him to the bone. Nothing sounding, he waits by the lift at the right. A chord:
  he takes its top note, the others thin lines under him, as the room draws them.
- **Where**: the device's picture in the page (the girder under the brain, in the room the picture has), the
  large view at twice the size with the robots patrolling as well, and the Move's instrument screen in one ink
  (`evilgeniusmove/src/screens.c` already draws the brain so): brain at the left, girder and runner along the
  bottom, no text over them.
- **Spoken**: nothing new; the animation is the picture of what is already said.
- The engine tells the page and the Move what they need (`w_evil`): the newest notes' pitches, their starts and
  ends in frames, the frame clock, the beat.

### 7.4 Macros are the track's, and a rack goes on any track

The engine already keeps macros for the track and maps them onto the instrument, the effects, the MIDI effects,
the modulators and the mix (1.3). The owner could not do it: the bar sits against the instrument and reads as
the instrument's.

- **The macro bar is the track's**, at the chain's far left, before the MIDI effects, as a rack's macros are in
  Live; its title is the track's name and MACROS. It does not close or change when another device is chosen.
- **Mapping reaches everything on the track.** With MAP on, every smooth value of every device on the track is
  lit, in every panel: knobs, numbers, and a panel's picture where a drag on it sets a value. A panel whose
  controls do not light is a fault. Right-click on any knob of any device: MAP TO MACRO lists the track's
  macros. The mappings list says the device as well as the value ("DELAY: TIME").
- **A macro keeps its hold** on a value through undo and through a preset loaded into the device (review item
  A4).
- **A rack carries all of it**: instrument or kit, MIDI effects, effects, modulators, macros with their names
  and values, every mapping. Loading an instrument's own preset leaves the track's macros and their mappings onto
  the other devices as they were.
- **A rack on a track of another type asks.** Page: a box, "TRACK 3 IS A KIT. YOUR RACK WARM PAD IS A SYNTH.
  CONVERT THE TRACK? ITS CLIPS STAY; A KIT'S NOTES PLAY THE SYNTH'S KEYS." with CONVERT and CANCEL. Move: the
  same question on the screen and spoken, the wheel's press for CONVERT, Back for no. The conversion and the
  load are one step of undo. Dragged or double-clicked from the browser alike. An audio track asks the same and
  says its recordings stay in the project but are not played. An empty track converts without asking.
- **The test**: in the page and on the Move, a synth track with a delay and an arp: one macro mapped to the
  synth's cutoff, the delay's time and the arp's rate; turned, all three move and are heard and seen; saved as a
  rack, loaded onto a kit track through the question, and the macro still moves all three.

### 7.5 Crackle, and a sound that is not clear

Not yet found; what is known and what to do.

- **Measured** (`tools/probes/cost-and-peak.c`, six notes held ten seconds on each instrument): FM's output
  sits at full scale for 958 samples, FM TONE peaks at 0.98, PLUCK 0.95. A track of chords clips at the master
  with nothing in the way. The engine's cost on a desktop is under 1 % of a block for every instrument, so in
  the page the cost of the engine is not the cause.
- **Do first**: a DC blocker at each instrument's output (review item A6); six-note headroom at each
  instrument's default level; a soft limiter at the master in place of the hard edge, its work shown on the
  master's meter.
- **Then find the rest where it is heard**: on the Move, count late blocks and the worst block's time per
  instrument with eight notes (the device's log, a line a second while it is over), and say which instrument is
  over its budget; in the page, count the worklet's late blocks and what the page posts to it a second. Every
  click at a note's start or end, a value's jump with no smoothing (7.1 will make more of these: a value turned
  on a held note is smoothed over the block), and every aliasing figure the review lists (QUARTET's sync, WAVES'
  fold-back) are part of this.
- **The owner, the same day**: heard in the page and on the Move, and "some clicks with voice switching". So:
  a voice taken for a new note (the oldest stolen, a key struck again, MONO and LEGATO changes, unison stacks) is
  faded out over 2 to 5 ms before it starts again, or the new note starts from the old one's level and phase,
  on every instrument. The test: on each instrument, more notes than it has voices and one key struck fast, and
  no step between two samples larger than the sound's own steepest.
- **JUNE's HISS** is decided in 7.6, not here (the turn-down first written here was withdrawn the same day).

### 7.6 JUNE against a reference (the owner's, 5 December)

The owner played a GPL-3.0 emulation of the 106 and heard much hiss with the chorus on. **Clean room:** that
source is never opened by whoever writes JUNE. A reader wrote its behaviour as facts and numbers, with no code:
`../kr106-facts.md`, beside this checkout and outside the repository. JUNE is changed from that list alone; where
this section and that list differ, this section holds. In the order they are heard:

1. **No saturator on the mix** (june.c 370): the sum of the voices is not shaped. A single saturation stays in
   the filter, on its feedback and each stage's in-minus-out, not on its input (338).
2. **DC is removed**: a one-pole high-pass at 1.6 Hz before and after each voice's filter and one at 0.35 Hz on
   the mix; the pulse is centred at every width. (This is review item A6 for JUNE.)
3. **Controls are smooth**: cutoff a sample at a time through a smoother of about 0.5 ms, the amplifier through
   about 0.7 ms; pitch and pulse width no longer step every 16 frames.
4. **Voices**: the voice longest free takes a new note; a voice taken or struck again keeps its oscillator's and
   filter's state and glides its pitch, cutoff and gain over the smoothers; a seventh held key is not sounded
   (the six held are not stolen). This is 7.5's voice-switch rule for JUNE.
5. **The filter opens**: FREQ reaches about 40 kHz at its top so that the audio band is flat with it open; the
   filter runs at twice the rate; resonance takes about 2.5 dB of bass at 50 % and 3.3 dB at full, not 7.5 and 10.
6. **Oscillators** without aliasing at the top octaves (band-limited saw and pulse, the list's figures).
7. **The chorus**: dry 0.86 and wet 1.26; I+II a 7.85 Hz sine; a third-order low-pass near 9.7 kHz before and
   after the line; cubic reading; a change of mode or on and off cross-faded over 5 ms.
8. **HISS as the machine's.** At 20 %, the default, it is the list's: independent noise on each side, bright (a
   6 dB shelf from 3 kHz under the line's low-pass), in the delayed paths only, at one level for as long as the
   chorus is on, notes or none; and the swish, a second band of noise 800 Hz to 4 kHz that swells with each
   line's delay, left and right in turn, once a chorus cycle (I: about 12 dB of swell; II 2 dB less; I+II
   steady). Against one full saw: I 46 dB under on average, II 48, I+II 54. HISS scales all of it; 0 is none.
   The thumps, ring and mains hum of the list are not built.
9. **Level**: after 1 to 7, a JUNE note's level is set again so six notes keep 7.5's headroom, and every JUNE
   preset is listened through its golden hash being made anew.

The test for each is its number from the list, measured on JUNE's output as the probes in `tools/probes/` do.

## 8. The licence, and the first beta (the owner's, 5 December 2026)

- **The core is MPL-2.0.** `LICENSE` at the top is the licence's text. Every source file of the project's own
  (core, plat, web/js, tools, scripts, the page's html and css) begins with the SPDX line and the three-line
  notice that the files which have one already carry; 27 of core's files had it, the rest did not. A file taken
  from elsewhere keeps its own notice.
- **THIRD_PARTY_LICENSES.md** names every part that is not the owner's, with its licence and where it is used,
  and is packed in every build: the SID chip model (BSD-2-Clause, Joakim Eriksson), the fonts, and anything else a
  search of the tree finds. A part with no licence that allows giving it on is not in a build: SAM's speech is out.
  Nothing read from a GPL work is in the tree; `../kr106-facts.md` stays outside it.
- **Samples and presets are content, not code**, with their own terms in `CONTENT-LICENSE.md`. The owner's
  decision (5 December): the factory sounds and presets may be used freely in music and may not be given on or sold as a pack. Every
  bundled sample's source and right to be given on is listed; one that cannot be shown is taken out.
- **Outside contributions** are not taken until there is a contributor agreement; README says so.
- **A build says what it is**: its version and commit on the Move's settings screen (spoken) and in the page's
  about box; a tag `beta-N` on the commit it was built from, pushed with the owner's word; no build on GitHub.
  The tarball is what Schwung's manager installs, with LICENSE, the notices and the content licence inside, and
  a line saying where the source is (the repository at that tag).
- **Before the first beta**: review items A1 to A3 (work lost, the crash), section 7.5 (crackle) and 7.1, and
  SAVE REPORT: one file of the project and the log to attach to a report, in the page and on the Move.

## 9. The owner's notes on beta 1 (6 December 2026)

Found on commit 4b413f4, in the page unless said. Each is confirmed by you in the code before it is changed; say
which were not as described.

### 9.1 LISTEN plays on when the page is not in front

`web/js/main.js` stops listening on `visibilitychange` when the page is hidden. That line goes: LISTEN stops only
when the owner turns it off, the link is lost, or the page is closed (`pagehide` stays). A browser slows a hidden
page's timers, so the once-a-second "this page still listens" must not hang on `setInterval` alone: send it from
the player's own report (the worklet says how it stands four times a second from the sound thread), and check the
host's let-go time against the slowest a hidden page can be. Test: listen, hide the tab for six minutes, sound is
unbroken and the host has not let go. Coming back to the tab needs no click.

### 9.2 The track bar holds what is the track's

The bar at the chain's far left is the track. It holds, top to bottom: MACROS, MODULATORS, EXPRESSION, RANDOM.
Each folds out beside the bar as MACROS does now, one open at a time. They leave every instrument's side bar: an
instrument's side bar keeps only what is that device's own.

- The pads' LAYERS button is the kit's. It goes on the DRUM RACK, with the pad it shows, not on the track bar.
- EXPRESSION, RANDOM and the modulators reach every value of every device on the track, as macros do since 7.4:
  the instrument, each effect, each MIDI effect, the mix. RANDOM's hold marks and EXPRESSION's rows name the device
  as well as the value.
- All of it is in the rack that is saved, and comes back with it.
- The Move: the same four are the track's in its lists, reached from any device on the track, spoken as the
  track's.

### 9.3 The bar is the rack: select it, drag it, drop on it

- A click on the track bar selects the whole track as a rack: the bar and every device on it show selected.
- Dragged from the bar into the browser's presets it is saved as a rack there (in My Samples' side of the library,
  by the library's own write rule), asking a name.
- A rack dragged from the browser onto the bar, or onto the track's header, loads it onto that track, with 7.4's
  CONVERT question when the kind differs. One undo step.
- Right-click on the bar: SAVE RACK, LOAD RACK, RENAME, as the right-click rule has it.
- The Move: SAVE RACK and LOAD RACK in the track's list, spoken.
- **Any device the same way** (the owner's, 6 December): a device dragged by its title bar into the browser is
  saved as a preset of that device, asking a name, by the library's own write rule. Every instrument, effect,
  MIDI effect and modulator. A drag inside the chain still moves the device; the browser is the other place to
  drop it. The Move: SAVE PRESET in each device's list, spoken.
- The drop-to-load above is the lead's addition, not the owner's words: build it, and name it in the owner report.

### 9.4 EVIL GENIUS's picture is alive at rest

The device's picture in the chain was a still sprite for the owner. With nothing playing it still lives: the jar
boils, the spark comes and goes, the monitors flicker, the brain blinks or scowls now and then, the runner stands
and looks about. With notes it does all of 7.3. Find why the owner saw it still (not animating at rest, not
animating in the folded view, or only with Play) and say which. The Move's rest picture the same, in one ink.

### 9.5 Envelopes and filters move, on every device, as SUB's do

SUB is the model. On every instrument and effect that draws one:
- a filter's curve is drawn from the value as it is now, so it morphs with its envelope, LFO, modulators, macros
  and locks, at the frame rate;
- an envelope shows where the newest voice is on it, through attack, decay, sustain and the whole of the release.

Fault on SUB itself: the envelope's mark stops the moment the key is let go. It follows the release to its end.
EVIL GENIUS's FILTER and ENV panels have neither: build both. List every device panel with a filter or an envelope
in the report with yes or no for each of the two.

### 9.6 An LFO shows its phase

Every LFO picture (an instrument's own, a modulator, EVIL's PAL) shows where it is now, moving at its rate, and
starts again in the picture when the newest voice starts it. A free LFO just runs. `live-test` gains this.

### 9.7 EVIL GENIUS: the frames follow SHAPE and CHORD

The PAL row of frames is redrawn for every SHAPE and for CHORD as the mock-ups show (pictures 18 and 19), not
only for OWN: the frames show what will be played, whatever made it. SPEED, DEPTH, PHASE and FADE change it too.

### 9.8 A macro's depth on a stepped value

A macro mapped onto a stepped value (a synced time, a choice) sets its depth with the same gesture as on a smooth
one. The depth is a span of steps: the drag moves the far end one step at a time, and the picture and the words
give both ends in the value's own words ("1/4 TO 1/16"). The Move: the same in MACRO MAP, spoken.

### 9.9 QUARTET: patching that shows what it will do (the owner's, 6 December)

The owner: nothing shows where a cable can go, a cable lands on a point other than the one aimed at, and the cable
is a straight line. In the code (`web/js/main.js`, `drawQuartetBack` and `qtDrop`): the drop takes the last point
whose box holds the pointer, not the nearest, and it is worked out apart from anything drawn; a drag begun on an
input that has a cable picks that cable up instead of starting one, and dropped on an output it is pulled out;
the cable being drawn is one `line` to the pointer. The lead did not reproduce the wrong point: reproduce it first
(the panel's back, the large view in one row and in two) and say what it was.

- **One answer for "where would it go"**: while a cable is held, one function gives the point it would take: the
  nearest point of the other kind within reach (about 14 px), or none. The picture and the drop both use it, so
  what lights is what is made, always.
- **What can take it shows**: with a cable held, every point of the other kind shows an open ring; points of the
  same kind, and inputs that cannot take it, go dim. The one it would take is filled and its name bright.
- **The plug**: the held end is a plug, drawn (barrel and tip), not a line's end. Within reach of a point it
  leaves the pointer and seats itself: it moves to the point and pushes in over about 120 ms, and the point's
  ring flashes. Moved away again before letting go, it pops back out to the pointer. Let go seated: connected,
  and spoken as now. Let go in the open: it falls away and is gone (a picked-up cable is pulled out, spoken).
- **The cable is a rope**: Verlet points (16 or so) with gravity, a length a little over the distance between
  its ends, drawn two pixels thick in its colour. While held, one end is the plug and it swings as it is moved.
  Once patched it is the same rope pinned at both points: it settles, and it stirs when a neighbour is moved or
  the panel is turned over. It never hangs below the panel. A rope at rest stops being worked out. The depth
  handle is the rope's lowest point.
- **Either end can be picked up**: drag a patched cable's plug at the output or at the input to move that end
  or pull it out. A new cable is begun from a free point of either kind; from an input that already has one, the
  first drag picks its cable up, as now, and the Info box says so.
- **Check**: a page test drags from every output to every input in each layout and wants the cable made to be
  the pair that was lit; and that a rope's ends are on their points.
- The Move's patch page is not changed by this.

### 9.10 QUARTET expanded: one panel, module by module (the owner's, 6 December)

The owner, with pictures of the hardware QUARTET is modelled on: EXPAND shows the instrument as that panel is
laid out, each module with its knobs, sliders, switches and patch points together. No FRONT and FLIP in the
expanded view: the controls and the points are on one face, and cables are patched across it (9.9's ropes and
plugs).

- **QUARTET's own modules, left to right, each where the hardware has its like**: KEYS (where the hardware has
  its arpeggiator; QUARTET's arpeggio is the ARP device), LFO 1 (the modulation module), ATTEN (the first
  utilities), OSCILLATORS (four columns), MIXER, FILTERS, LFO 2 (the second utilities), ENVELOPES (filter and
  amp), DELAY, OUTPUT. A module is a column: its points in rows
  at the top, its controls under them in the places they have on the hardware (the big CUTOFF in the middle of
  FILTERS with RESONANCE either side, SPACING and ENVELOPE AMT under, KB TRACKING at the foot; an oscillator's
  OCTAVE over FREQUENCY over WAVEFORM; ATTACK, DECAY, RELEASE down the side of each envelope with SUSTAIN as a
  slider; and so on). Every value QUARTET has is on it; a control of the hardware that QUARTET has no value for
  is left out, not drawn dead, and the report lists them.
- **What follows the hardware is the arrangement only.** The look is Feverdream's own (docs/DESIGN-LOOK.md): its
  panels, its knob (cap and arc), Silkscreen, its section colours. No maker's name, model name, logo, typeface or
  colour scheme of the hardware anywhere, in the picture, the Info box or the words. The instrument is QUARTET.
- **Size**: the large view, one row when the page is wide enough, two rows (to MIXER, then the rest) when it is
  not, as the patch side does now. Labels above knobs. Nothing smaller than the look's smallest text.
- **Alive**: 9.5 and 9.6 hold here: the filter picture, the envelopes and the LFO's light move; a point's ring
  shows a signal passing where that is cheap to know.
- The folded device in the chain keeps its front as now; its FLIP stays for patching without expanding.
- The Move is not changed by this.
- First a mock-up picture in docs/mockups (the mock tools), put in the report for the owner; then built.

## 10. The basics: five audio effects (the owner's, 6 December 2026)

The owner asked for an oscilloscope, a spectrum picture, a stereo widener, a channel utility, and a fuller
stereo and mid/side equaliser with the spectrum in it, with Live's Utility, Tuner and Spectrum as the pictures
to follow. They are audio effects like the ten there are: any effect slot of a track, a return or the master,
separate and swappable, a preset each, every value a macro and a modulator can reach, every change spoken. The
two that only look pass the sound through untouched, sample for sample. Live is followed where this is silent;
the look is Feverdream's own.

What they share: one analysis tap in the engine, per device, read by the page and the Move through the view as
the scopes are now (no sound thread work for a picture nobody is showing: a device whose panel is not on any
screen does no analysis). Costs go in `fd-bench` with the others.

### 10.1 SCOPE

The wave, drawn. Passes sound through.
- TIME (1 ms to 1 s across the picture, and beat lengths when SYNC is on), GAIN (the picture's height only),
  CHANNEL (L, R, L+R, L and R one over the other, MID, SIDE), TRIGGER (FREE, RISING, FALLING, NOTE: the picture
  starts at the track's newest note, so a held note stands still), LEVEL (the trigger's), FREEZE.
- XY: left across, right up, the stereo picture; a mono sound is a line leaning right.
- Panel: the wave fills it, the controls in one strip under it. Large view: the same, bigger, with a grid and
  the time and level of the point under the pointer.
- The Move: the wave on the screen, big; knobs TIME, GAIN, CHANNEL, TRIGGER, LEVEL, FREEZE, XY. Spoken: the peak
  and the level in dB on a press, since a wave cannot be said.

### 10.2 SPECTRUM

The frequencies, drawn. Passes sound through.
- BLOCK (1024 to 16384), CHANNEL (L, R, L+R, MID, SIDE), REFRESH, AVERAGE, GRAPH (LINE, BARS), MAX (the peak
  held behind the live line, as Live's), SCALE (LIN, LOG, SEMITONES), RANGE (AUTO, or top and bottom in dB),
  SLOPE (0, 3, 4.5 dB an octave, so a balanced mix reads flat), FREEZE.
- Panel: controls down the left, the graph filling the rest. The pointer over the graph gives frequency, note
  name with cents, and level. Large view: the same at size.
- The Move: bars on the screen (it is one ink and small: 32 bands); the wheel moves a marker along them and the
  voice says its frequency, note and level. Knobs for CHANNEL, AVERAGE, MAX, SLOPE, FREEZE.

### 10.3 WIDTH

A stereo widener that stays safe in mono.
- WIDTH (0 % mono, 100 % as it came, to 200 %: the side against the mid), BASS MONO (off, or a frequency under
  which the side is removed, 40 to 400 Hz), SPREAD (0 to 100 %: makes width where there is none, from a mono
  sound, by a short all-pass network on the side only, so it sums back to the mono it came from), SIDE TONE (a
  shelf on the side alone, for width in the highs only), LEVEL.
- Panel: a stereo picture (the XY dots of 10.1) that fattens as WIDTH is turned and a small meter that shows
  how well it folds to mono; drag across the picture for WIDTH, up and down for SPREAD.
- Checked: at any setting L+R is within 0.1 dB of the input's L+R, except by LEVEL.

### 10.4 UTILITY

The channel tool, as Live's Utility.
- Input side: PHASE L, PHASE R (invert), CHANNEL (STEREO, LEFT, RIGHT, SWAP), WIDTH (0 to 200 %, the plain
  mid/side kind; WIDTH the device is the fuller one), MONO, BASS MONO with its frequency and an audition of
  what is being made mono.
- Output side: GAIN (-inf, then -35 to +35 dB, smoothed so automation does not zip), BALANCE, MUTE, DC (a 5 Hz
  high-pass).
- Panel: two columns, INPUT and OUTPUT, as the picture the owner gave, in Feverdream's look; switches are lit
  buttons. No picture to animate but the meters in and out either side.

### 10.5 EQ 8, with the spectrum behind it

The fuller equaliser; the four-knob EQ stays as the quick one.
- Eight bands. Each: ON, TYPE (low cut 12 and 48 dB, low shelf, bell, notch, high shelf, high cut 12 and 48 dB),
  FREQ, GAIN, Q.
- MODE: STEREO, L/R, M/S. In L/R and M/S there are two sets of eight bands; EDIT chooses which set the picture
  and the knobs show (L or R, M or S), and the other is drawn faint behind it.
- SCALE (all gains together, -200 to 200 %), OUT gain, ADAPT Q (a bell narrows as it is raised), OVERSAMPLE
  (so the highs' curves are not cramped at 44.1 kHz).
- The spectrum of 10.2 is drawn behind the curve: PRE, POST or both, of the channel being edited, off to save
  the processor.
- Panel: the graph is the device. Each band is a numbered dot: drag for frequency and gain, the wheel or Shift
  drag for Q, double click to make or reset one, right-click for its type. The curve is the sum, drawn from the
  filters' real response, moving with modulation (9.5). The chosen band's values are in a strip under the graph.
  Large view: the same at size, with the note name of the pointer.
- The Move: a page a band (FREQ, GAIN, Q, TYPE, ON), the curve on the screen with the chosen band's dot
  marked, MODE and EDIT on a first page. Spoken as "band 3, bell, 2.4 kilohertz, plus 3 dB".
- Checked: each type's measured response against its formula; M/S with both sets flat is the input, sample for
  sample; a band swept under a held note makes no zip or click.

### 10.6 Order and where they go

UTILITY and WIDTH first (small, and wanted on every mix), then SCOPE and SPECTRUM (the shared tap), then EQ 8.
Each: its table in `core/devices.c`, its sound in `core/fx.c`, its panel, its Move pages, its preset, its test
(as `june-test` and the rest), a line in held-test and live-test, and its picture in docs/mockups first.

### 9.11 JUNE: clicks while a value is turned, and a filter that steps on purpose (the owner's, 6 December)

The owner: JUNE clicks and pops while its values are adjusted, perhaps as voices are taken; and some of the old
machines of its family have a filter that is heard to step as it is turned, which would be good to have.

What the lead measured on 4b413f4 (tools/probes/june-sweep.c and june-switches.c; desktop engine, one and two
notes held):
- HIGH PASS moved a step under a held note clicks: a jump 3.2 times the largest in the note untouched. The
  other switches (RANGE, PULSE, SAW, LEVEL BY, CHORUS, ASSIGN) stay within 1.4 times.
- Eight keys onto six voices made no jump at the seventh and eighth.
- The smooth values showed no step that the probe could tell from the sound getting brighter. So the clicks
  the owner hears are **not reproduced** but for HIGH PASS. Reproduce them before changing anything: on the Move
  and in the page, six notes held and one playing over them, each value turned by the knob and by a drag, the
  output recorded and searched for breaks, with the late-block count beside it. JUNE is the heaviest instrument
  (7.5): a late block while the screen redraws for a turning knob is a pop, and is the lead's first guess. The
  second: the cutoff's and the gain's smoothers are 0.52 and 0.69 ms (7.6 item 3, the machine's own), so a
  knob's steps reach the sound almost as steps.

What to build:
- **HIGH PASS** changes by a cross-fade of about 5 ms, as the chorus modes do.
- **Two smoothers, not one.** The machine's 0.5 ms stays where the facts list has it. In front of it, every
  smooth value of JUNE that comes from a knob, a macro, a modulator's slow move or a lock passes a control
  smoother of about 15 ms, so a turned knob is a glide and never a stair. Envelope, LFO and key follow do not
  pass it: they are the voice's own.
- **FILTER STEPS**, a new switch in the FILTER section: OFF (as above) and ON. ON: the cutoff knob's value is
  held to 128 places and the control smoother is taken out for it, so a sweep is the staircase the old machines
  give, each stair landing through the machine's own 0.5 ms. The envelope, the LFO and key follow still move
  smoothly over the stairs. Resonance the same when ON. Default OFF; its own word in the Info box; spoken; on
  the Move's FILTER page. Presets made before it load as OFF.
- **A voice taken for a new note** (7.5's rule) is checked for JUNE by the recording above, not only by the
  probe: say what the largest break at a steal is.
- Checks: held note, every smooth value swept by steps of a knob at 60 a second with FILTER STEPS off: no break
  over twice the untouched note's; with it on, the cutoff's spectrum shows the stairs (the check wants them);
  HIGH PASS stepped: no click. Cost on the Move again after, with the late-block count.
- The clean-room rule holds: nothing here is taken from the reference; the 128 places are the common knowledge
  of how those machines store a slider.

### 9.12 QUARTET's own arpeggiator and sequencer (the owner's decision, 6 December)

The owner: add them; the arpeggiator is patchable and part of what gives the instrument its character. So
QUARTET has an ARP / SEQ module of its own, inside the instrument, as the mock-up (docs/mockups/20-quartet-panel.png)
lays it out, beside the track's ARP device and the step sequencer, not in place of them.

- **Points**: RATE IN (a cable moves the rate, so an LFO or an envelope can push the clock), CV, VEL and GATE
  out (the notes it plays, as signals to patch anywhere). With nothing patched they are joined inside as the
  keys were: CV to the oscillators' pitch, GATE to both envelopes.
- **Values**: RATE / DIV (free in Hz, or a division of the song's clock when it runs; the light blinks with it),
  MODE (ARP, SEQ, REC), DIRECTION (ORD in the order played, FW/BW, RND), OCT / BANK (1 to 3 octaves in ARP; the
  bank in SEQ), SEQUENCE (1 to 4), and the keys REST, TIE, RATCHET; in KEYS, PLAY, HOLD and TAP (tap sets the
  rate).
- **SEQ**: twelve sequences (four a bank, three banks), up to 256 steps each, a step a note or the chord held,
  with its velocity. REC: keys add steps in order; REST adds a silent step, TIE lengthens the last, RATCHET
  repeats it (2, 3, 4). A key played while a sequence runs transposes it. In PARA and DUO a step's chord goes to
  the oscillators as held keys do.
- **Where it sits**: after the track's MIDI effects and the step sequencer: notes that reach QUARTET are its
  held keys. Off (PLAY not lit), QUARTET plays as it does now. The sequences are in the preset and the rack.
- **To settle in the builder's plan before building, and for the owner report**: how PLAY follows the song's
  Play; whether sequences are editable as steps in the large view or only recorded; the Move's pages and what
  the pads show in REC; how many of the hardware's finer behaviours (swing, the order of a held chord) are kept.
- Clean room: built from the instrument's published manual and behaviour, no other maker's code.

### 9.13 QUARTET: the back of the instrument (the owner's, 6 December)

The owner: "There are some back panel patch points and parameters we should also have access to." In the
expanded panel they are a strip under the modules, marked BACK (docs/mockups/20-quartet-panel.png). They are
patch points like any other: 9.9's one function, ropes, lit targets and the page test cover them.

- **FINE TUNE**: one knob, cents either side of 0, the whole instrument. Spoken, on the Move, in the preset.
- **AUDIO**: INST IN (in the hardware an outside instrument; here the track's audio input, so another track or
  the Move's input can be sent through the filters and the delay), OUT L and OUT R (the instrument's own output
  as points, to patch back in).
- **DELAY**: OUT L and OUT R (the delay alone, as points), SYNC (a clock input for the delay's time), FB 2 (CV
  for the second line's feedback; the panel's FB input then is the first line's when this one is patched, as on
  the hardware: check against the manual).
- **KEYBOARD**: EXP (Feverdream's expression, 9.2), MOD WHL, KB CV, KB VEL, PRESS (pressure; it was drawn in
  KEYS and has moved here), KB GATE. All outputs.
- **ARP / SEQ**: CLK IN, ON/OFF, RESET (inputs), CLK OUT (output). With nothing in CLK IN the clock is the
  song's, as 9.12 says.
- Left out, because the track and the Move already do them: main and phones outputs and the phones level, the
  two pedal sockets (sustain is MIDI's; the expression pedal is EXP above), MIDI and USB.
- INST IN taking the track's audio input is settled by the owner (6 December).
- For the owner report: how that input is chosen in the build, and any point above the engine cannot honour yet.

### 9.14 JUNE expanded: one panel in the instrument's order (the owner's, 6 December)

The owner: the JUNE device "doesn't really feel like" the instrument it is modelled on; it should have "a similar
expand in which we match the layout of real panel". Mock-up: docs/mockups/21-june-panel.png. As 9.10 for QUARTET:
the arrangement only, Feverdream's look, no maker's or model's name, typeface or colours. Every value already
exists in the engine; this is a page view (and EXPAND on the device), no new sound.

- **Order, left to right**: PLAY (what is beside the keys), LFO, DCO, HPF, VCF, VCA, ENV, CHORUS.
- **Sliders, not knobs**, for every smooth value the instrument has on a slider; drag anywhere on the track; the
  value under it; right-click and macro mapping as on a knob (a mapped span drawn along the track).
- **Keys with a light over them**: RANGE 16' 8' 4', PULSE and SAW (each on or off), CHORUS OFF, I, II (I and II lit
  together is I+II; pressing one while holding the other gives it), ASSIGN POLY 1, POLY 2, UNISON.
- **Slide switches**, their places one over the other: PWM BY (LFO, ENV, MAN), VCA BY (ENV, GATE), and the VCF
  envelope's direction (UP, DOWN): that switch is the sign of the one Filter Envelope value and the ENV slider
  is its size, so the engine's -100..100 stays one value for locks, macros and the Move.
- **HPF** is a slider of four places.
- **PLAY**: PORTA and VEL as knobs, the bender's three amounts as short sliders (DCO = Bend Range, VCF = Bend
  Filter, LFO = Mod Wheel Vibrato), ASSIGN.
- **JUNE's own**: STEPS (9.11) as a key in VCF, HISS as a knob in CHORUS.
- **Pictures** stay, above the controls, and move as 9.5 and 9.6 say (LFO phase, the wave, the filter morphing,
  the envelope of the newest voice, the chorus).
- Left out: the instrument's volume (the track's), its memory, bank, tape and MIDI keys (the browser's presets).
- The folded device in the rack stays as it is. The Move's pages are unchanged.

### 9.15 Everything in the two mock-ups is built (the owner's, 6 December)

The owner approved docs/mockups/20-quartet-panel.png and 21-june-panel.png, and on hearing that features such
as MULT would be left out: "I want everything that is in the mockup including mult." Nothing drawn is optional:
both MULTs, the attenuators, LFO 2, the sync keys, ARP / SEQ, VCA MODE, MULTI TRIG, PING PONG, SYNC / TAP and
every point on the BACK strip. 9.13's allowance for points "the engine cannot honour yet" is withdrawn. A thing
that cannot be built is reported with its cause, never dropped quietly.

### 9.16 The builder builds to the spec (the owner's standing rule, 6 December)

The owner: "The builder should not make creative design decisions, they should build to the spec." This plan
and the approved mock-ups are the spec. Nothing a user sees or hears (layout, names, wording, colours,
behaviour, what a control does, what is spoken) is added, dropped, renamed, rearranged or restyled on the
builder's judgment. Where the spec is silent, unclear or contradicts itself, the builder stops on that item,
asks the lead the exact question with the choices, and carries on with what is specified. Engineering choices
nobody sees or hears stay the builder's. Every earlier line in this plan that leaves a seen or heard choice
"to the builder" or asks it to "report what it decided" now means: ask first.

## 11. Back to the mock-ups (the owner's decision, 6 December 2026)

An audit of the page's code against docs/mockups/devices/01 to 19 (their sources are in
docs/mockups/devices/render/*.py, the exact list of what each picture holds) found the built devices departing
from the approved pictures. The owner's decision: build them to the mock-ups, keeping only the additions in
11.1. This section is the spec; 9.16 applies. The audit read code only, so where a line here is wrong about
what the page does, say so and leave that item.

### 11.1 Kept: approved additions (do not remove)

1. STRUM's CHORD section (12 roots by 10 colours, OPEN), beside the seven quick chords that 11.4 brings back.
2. WAVES' second filter, routing, both LFOs and the matrix as values. Their place on the device waits for a
   new mock-up from the lead (11.3).
3. WAVES large: the tables as a grid of thumbnails.
4. ZONES large: PAN, XFADE, REL FADE, LOOP, DUPLICATE, REMOVE and the root line on each block.
5. QUARTET: a SYNC key on each of oscillators 2, 3 and 4.
6. EVIL GENIUS: the room, the agent and the robots.
Also not departures: the track bar at the left with macros first (9.2), QUARTET's large view (being rebuilt to
9.10), JUNE's STEPS key (9.11), ropes and seating plugs (9.9).

### 11.2 The rules for all of it

- Everything the mock-up's source draws is on the device: every section as a titled box in the mock-up's
  colour, every picture, every control with the mock-up's name, of the mock-up's kind (kc/kr = knob, brow = a
  row of keys, button, num = number cell, lbtn = popup list), in the mock-up's arrangement.
- A value drawn as a knob is a knob (cap and arc). Number cells only where the mock-up draws num.
- An interaction the picture's Info text in gen.py promises has code behind it and a page test.
- A control the page has that no mock-up draws, and that is not in 11.1: leave it where it is unless it stands
  in the place of a mock-up element, and send the lead one list of every such control with the engine value it
  sets. The lead rules on each. Do not remove or move them on your own judgment.
- No engine value is lost: if restoring the picture leaves a value with no control, it goes on that list.

### 11.3 WAVES (12, 13): held

Do not rebuild WAVES yet. The tab column (FILTERS, ENVS, LFOS, MATRIX, PLAY) goes: no type tabs on a device.
The lead draws a new mock-up giving the second filter, routing, LFOs, matrix and sub a place; build from that
once the owner approves it.

The new mock-up, **approved by the owner on 6 December** (build it; WAVES is no longer held): docs/mockups/22-waves.png and
23-waves-large.png. On one face: OSC A and OSC B (table picture, the table's name and the warp kind as popup
lists, knobs POS, WARP, UNISON, DETUNE, numbers OCT, SEMI, FINE, SPREAD, PAN); MIX (knobs A, B, SUB, lists SUB
WAVE and SUB OCT); FILTERS (two curves; each a type list, 12 / 24 keys, knobs CUTOFF, RES, DRIVE; under them
SERIES / PARALLEL and numbers KEY, A>2, B>2, SUB>2); ENVELOPES as mock-up 12 (AMP / ENV 2 / ENV 3 keys, one
picture, A D S R); LFOS (two, each a picture with its phase line, a wave list, FREE / KEY, RATE knob); MATRIX
(eight rows: source > target, depth; a name opens its list, the number is dragged); PLAY (MODE list, GLIDE,
VEL, LEVEL). Large: as mock-up 13 with the tables as pictures and TABLE CUT added.

### 11.4 STRUM (14, 15)

- Rack: the seven chord keys under the strings (synths.py strum); the TUNING / CAPO / SHAPE number row; PICK
  and STRUM as their own titled sections with the mock-up's names (PLACE, TIME); FORCE BY: VEL / PRESS (a new
  value: what the pick's force follows); the strings in a framed well.
- Large: the right-hand strings well, strummed by dragging and plucked where a string is clicked; fingers
  dragged along the neck; the seven chords with MAJOR/MINOR, 7TH, SUS/ADD; TUNING and CAPO values; fingers
  numbered; string letters; frets scaled and numbered 0 to 12.

### 11.5 ZONES (16, 17)

- Rack: four titled boxes as drawn: the map (280 by 70) with the GROUP keys (1, 2, 3 REL), TRIGGER and XFADE
  under it; ZONE with its eight numbers LOW HIGH ROOT VEL TUNE LEVEL WHEN LOOP; AMP with the envelope picture
  and A D S R; FILTER with the curve and FREQ RES ENV VOICES. Title "ZONES  10".
- Large: group tabs and TRIGGER above the map, wave and numbers at its right; tabs only for groups that exist,
  "GROUP 3 RELEASE" wording, and a "+"; "127" and "1" on the velocity axis; LOOP / TO and START / END in
  seconds; WHEN as a number cell; TUNE as "0 CT"; the wave titled by the sample's name alone.

### 11.6 GRIII (05, 07)

- The MAP well with its grid, the dot dragged, and "MAP X.. Y.."; the MAPS / EUCLID choice; DROP as a button;
  the "SCENE A" readout and, in the large view, the A-to-B slider; CHAOS, SWING, HUMAN, SCENE as knobs.
- Large: per voice NOTE, RATE, LAYER, VEL; "FILL (HOLD)" held, not latched; the head's "MAPS".
- **The maps: settled by the owner, 6 December: "Go with B on GRIII or lets generate our own maps."** Feverdream
  has its own maps, so MAPS works in every build and no build carries another instrument's table. They are
  core/griii_maps.h (GR_MAPS[y * 5 + x][part][step]: 25 maps, parts BD, SD, HH, 32 steps a bar, levels 0..255),
  made by tools/griii_maps.py, both the lead's. Change the generator, never the table, and only at the lead's
  word. X is the style (four on the floor, straight rock, funk, broken beat, dotted), Y how busy.
- The MAPS engine is written here from 2.8's "How a step is decided" and nothing else. The builder does not open,
  search for or copy from any other instrument's map table or pattern code, the original griii script's map
  data included. 2.8's (a) is refused; its (b), the original maps as an outside device, may come later and is
  not part of this work.
- MAPS is the real engine from its first build: there is no state where MAPS is shown and Euclid plays. The
  help text loses its licence sentence. A test (make mfx-test or its own) plays MAPS at three places on the
  square and three densities and checks the hits against the table.
- THIRD_PARTY_LICENSES.md says of GRIII: the maps are Feverdream's own, made by tools/griii_maps.py.

### 11.7 RAKE (05, 06)

- RANGE, FRICT, GATE, LFO as knobs; "LATCH ON" as the mock-up writes it.
- Large: the ring in the centre with "DRAG ROUND / TO STRUM", controls along the bottom, PICK SPEED, the head's
  chord line.

### 11.8 CHORALROOT (05, 08)

- Rack: PERFORM's values as knobs; the tonic as a two-row piano with letters; the pads numbered.
- Large: STYLE, EXT, SECRET as rows of keys; the BASS key, with VOICING and BASS stacked beside the chord
  keys; the tonic piano and MAJ / MIN keys; bank keys 1 to 8; PERFORM's modes as the list of rows with dots;
  PATTERN's twelve keys; HOLD and RETRIG as ON / OFF values; the "BASS F1" line; C0 to C6 labels; a colour a
  zone for the notes; the head's chord line.

### 11.9 The smaller MIDI effects (01, 02, 04)

- CHORD: BALANCE as a knob; ROOT "FROM NOTE" in BASIC.
- REPEAT: 132 wide, picture 56 high, "VEL END".
- RANDOM NOTE: six knobs NOTE, OCT, VEL, LENGTH, DELAY, CHANCE, 126 wide.
- ARP: head "ARP > INIT" with PRESETS; PATTERN, STEPS, PLAY as titled boxes (and CHORALROOT's CHORD, KEY,
  PERFORM).
- MONITOR large: SHOW and HOLD drawn as keys.

### 11.10 QUARTET front and patch side (10, 10b)

- Front: order OSCILLATORS, MIX, FILTERS, ENVELOPES, DELAY, LFO 1, PATCH with those titles and the mock-up's
  colours (DELAY pink, LFO and PATCH violet); MIX as five faders 1 2 3 4 N; FILTERS with CUTOFF, SPACE, RES
  knobs and the mode row under them (SERIES, STEREO, PAR); octave as text under the wave key; TUNE; MODE in
  OSCILLATORS; LFO WAVE as a knob with SINE among its waves (a new wave if the engine has none); PATCH titled
  "PATCH  n OF 16" with two-line cards; DELAY's SPACE and FDBK; FRONT / FLIP in the header beside EXPAND.
- Patch side: the matrix of row names by column heads as PM in synths.py lays it out, with PM's names (LIN FM,
  WAVE, OSC 1 to 4, TRIG / ENV / END by FILT / AMP, ATTENUATORS); one row an attenuator: AMT knob, IN, CV,
  OUT; a colour a module; "PATCH SIDE" in the title; the dotted lines for what is joined inside (QJOIN is
  defined and never drawn).
- The sockets stay round and the ropes stay (9.9).

### 11.11 EVIL GENIUS (18, 19)

- Rack: CLOCK under the machine; RESTART and LINK both on ENV tab 1.
- Large: the bottom row PAL 1, TO, SPEED, RANGE, TRIG, FADE; the OWN row as 48 frames of stairs with the
  played column bright, a handle a step, the "LOOP" flag at the top and the dotted played-through line; the
  frame numbers 0 8 16 .. 40; the row captions as the mock-up words them (frames a note, range, loop point,
  fade); the arrow out of VOLUME; PW as four digits and the filter mode as "LP"; "50 HZ".

### 11.12 Modulators and macros (09, 12, 14)

- RANDOM: knobs RATE, SMOOTH, DEPTH and SEED with "NEW". ENVELOPE: the word "NOTE" beside the type row.
- Macros: the "+ 8" key in the header; a plain label above each knob, a bare number, four columns.
- While MAP is pressed, every knob the modulator can reach has a white box (check it is so; fix if not).

### 11.13 Order and report

STRUM, ZONES, GRIII, CHORALROOT, QUARTET front and patch side, EVIL GENIUS, the smaller ones, modulators and
macros; WAVES when its mock-up is approved. This comes after 9.15's panels unless the lead says otherwise. The
report lists every item above as built and tested or not, and nothing else changed.

### 9.17 QUARTET panel: what each new control does (the lead's answers to the builder, 6 December)

The rule behind every answer: as the instrument QUARTET is modelled on does it, which is what the owner asked for.

1. **FILTERS MODE**: as the approved picture words it. SERIES: filter 1 is a high-pass into filter 2, a low-pass.
   STEREO: both low-pass, one a side. PARALLEL: filter 1 high-pass and filter 2 low-pass side by side, summed.
   This changes how existing sounds in SERIES and PARALLEL are heard; the report lists every factory preset
   in those modes so the lead can re-voice them. No old behaviour is kept beside it.
2. **RES 2**: in presets and projects from before it existed it takes RES's value.
3. **VCA MODE**: AMP ENV = both amplifiers by the amp envelope (today's split off). SPLIT = amplifier 1 by the
   filter envelope, amplifier 2 by the amp envelope (today's split on). DRONE = both open, no envelope.
4. **MULTI TRIG**: on = every new key restarts both envelopes, overlapping or not. Off = envelopes start only
   when a key is pressed with none held.
5. **PING PONG**: on = the two lines feed each other crosswise, so repeats go side to side.
6. **SYNC / TAP**: one key, by the owner's press terms. A quick click is a tap: three or more taps in a row set
   TIME from their spacing. A hold (300 ms) turns SYNC on or off. The key is lit while SYNC is on. Both spoken.
7. **DELAY SYNC point**: the gap between the last two rising edges is the delay's clock; with SYNC on, TIME's
   division is of that clock in place of the song's.
8. **SYNC ENABLE**: a master switch. Off: none of the three syncs act, and each keeps its setting.
9. **LFO 1's PITCH, CUTOFF and PULSE W** are amounts: how far LFO 1 moves the oscillators' pitch, the filters'
   cutoff and the oscillators' pulse width. PULSE W is not the LFO's own wave. SINE is first in LFO 1's WAVE
   list; old values keep their waves.
10. **MULT**: four joined points. A cable from an output into any of them makes that one the input; the other
    three give the sum of all that comes in. A MULT cannot feed itself.
11. **KEYS PITCH and MOD**: the track's own pitch and mod wheels, shown and draggable; PITCH springs back.
12. **HOLD**: latches the keys held for the ARP / SEQ until new keys are pressed or HOLD goes off.
13. **ARP / SEQ (9.12's open items)**: PLAY lit runs it whenever keys are held, free of the song; with a division
    of the song it locks to the song's clock while the song runs. Sequences are recorded only (REC, REST, TIE,
    RATCHET), not edited as steps. Nothing of the hardware beyond the picture: no swing, a held chord in the
    order played. On the Move: a page ARP / SEQ with PLAY, MODE, DIRECTION, OCT / BANK, SEQUENCE, RATE / DIV on
    knobs; where REST, TIE and RATCHET go while REC waits for the lead (the builder sends what the pads and the
    step buttons do on a QUARTET track's device page today).
14. **EXP**: MIDI expression (controller 11) arriving on the track; nothing arriving reads as zero.
15. A loop from QUARTET's own outputs to its inputs is one sample late.

### 11.14 The lead's rulings on the controls no mock-up draws (6 December)

The builder's list is extra-controls-list.md in its notes. No engine value is lost. The pattern for a kept
extra, wherever "MORE" is written below: a titled box **MORE** in the device's colour holding the named values
in the order given, each of the kind its value is (smooth = knob cell, a choice of up to four = a row of keys,
a longer choice = popup list, on/off = a key), in cells 37 wide, two rows at most. A device with a large view
has its MORE box in the large view, as the last thing at the lower right; a device without one has it in the
rack, to the right of everything the mock-up draws. The mock-up's own layout is not squeezed to make room.

- **HARMONIZE**: CHANCE stays, a knob after the drawn ones.
- **ARP**: VEL stays in PLAY as a knob; MODE stays among the large view's values.
- **REPEAT**: the rack as drawn (132, three controls); MORE in the rack: QUANT, HZ, V START, R START, R END.
- **CHORD**: INTERVAL mode stays whole as built, its smooth values as knobs; CUSTOM N1 to N6 stay.
- **RANDOM NOTE**: the six drawn knobs are the upper ends (NOTE +, OCT +, VEL +) and LENGTH, DELAY (its
  upper end, today's TO), CHANCE. MORE in the rack: NOTE -, OCT -, VEL -, DELAY FROM (today's DELAY).
- **CHORALROOT**: 6TH stays, a key beside the other extension keys. TONIC and SCALE as numbers go: they are
  the drawn piano and the MAJ / MIN keys.
- **RAKE**: the drawn LFO knob is LFO DEPTH. MORE in the large view: SHAPE, LFO RATE, AMOUNT, CHANCE. LATCH as
  drawn in both views.
- **GRIII**: double-click to mute stays. The chosen voice's row leaves the rack. Large: each voice's numbers
  are NOTE, RATE, LAYER, VEL (LOW to HIGH), then ROTATE, LENGTH; the four density knobs stay; KEEP B stays,
  a key beside the scene slider.
- **STRUM**: MUTE ALL and STRUM ALL stay, at the right end of the chord keys' row. BODY's MIX and DRIVE stay in
  BODY as knobs. MORE in the large view: HAND, STRING, VEL, LEVEL, and S1 to S6 while TUNING is OWN. FORGET
  stays. The 12 by 10 grid is 11.1's CHORD section and stays, beside the seven chords.
- **ZONES**: the right-click lists stay. MORE in the large view: LEVEL, TUNE, GLIDE, VELOCITY, LFO RATE, LFO
  PITCH, LFO FILT. VOICES, DECAY and SUSTAIN are in the rack as 11.5 draws them and not twice. Group tabs as 11.5.
- **QUARTET front**: OCT is the drawn text, dragged. GLIDE, MIXER LEVEL, ENV AMT, KEY, SPLIT and LFO 2 leave
  the front: the panel (9.10) holds each. Dragging a PATCH row for its depth stays.
- **EVIL GENIUS**: the second ENV knob on the FILTER tab, OWN's LENGTH handle and the LOOP flag in the rack stay.
- **Modulators**: SEED is the drawn knob with NEW. Under the drawn row, one more row in each kind, as built
  but smooth values as knobs: LFO: SYNC, BEND, RETRIG, POL. RANDOM: SPREAD, SYNC, POLARITY. ENVELOPE: DEPTH,
  CURVE, VEL, POL (TRIG is the drawn word NOTE, clicked for its list). The "what it reaches" rows and the
  slot's right-click list stay.
- **Macros**: "-" stays, beside "+ 8".
- **RANDOM and EXPRESSION tabs, and every device with no mock-up** (SUB, FM, PLUCK, SAMPLER, the drum rack,
  MULTI, FM TONE, ELASTICAT, TUMBLE, master, the audio effects): untouched by section 11.

16. **INST IN** (added to 9.17): the socket is where an instrument is plugged in, and the track's audio input
    is what is plugged in when no cable is. With no cable it enters the mixer as a sixth channel at full level,
    after the mixer's five knobs. A cable into INST IN takes its place (the track's input is then not heard
    through QUARTET), as a plug in a socket does.
17. **FINE TUNE** (added to 9.17): 100 cents either side of 0, in cents, 0 at the middle with a detent. On the
    Move it is the TUNE page's eighth knob.

### 11.15 GRIII's MAPS engine: what 2.8 left unstated (the lead's answers, 6 December)

1. MODE, MAP X, MAP Y are new values. Projects and presets from before them load as EUCLID and play as before.
   A new GRIII starts in MAPS. MAP X and MAP Y run 0..255, shown as numbers ("MAP X128 Y128"), and start at
   128, 128, the middle of the square.
2. **Steps in MAPS.** The map's 32 columns are one bar of thirty-seconds: at RATE 1/1 a voice reads all 32
   columns in one bar, the even columns falling on the sixteenths. Other rates scale that as they scale Euclid.
   LENGTH in MAPS is counted in sixteenths, as in EUCLID: the voice starts the map again after LENGTH
   sixteenths, and 16 or more is the whole bar. ROTATE turns by sixteenths (two columns).
3. **Velocity** runs from VEL MIN at the threshold (255 less the density, with the bar's chaos) to VEL MAX at
   255. A level over 192 is an accent: it plays at VEL MAX and is marked on the ring.
4. A new GRIII's layers: KICK BD, SNARE SD, HAT HH, PERC HH.
5. The Move's DENSITY page has X, Y, CHAOS, SCENE on knobs 5 to 8; HUMANIZE and SWING go to the FEEL page
   beside FILL and DROP.
6. The catalogue's long name is "GRIII", not another instrument's name. What the screen reader says for it
   stays as it is today until the owner says how the name is spoken.

9.17 item 1, made exact (6 December, checked against the maker's published description of the modes): CUTOFF
is filter 2's cutoff; SPACING moves filter 1 above or below it. SERIES is a band-pass whose width SPACING
sets; PARALLEL is a notch that SPACING tunes; in STEREO, SPACING moves one side's cutoff from the other's.

9.17 item 1 is confirmed by the owner (6 December): "Yes I want it to match how it's done on hardware."

11.15 item 6, settled by the owner (6 December): GRIII is spoken "gree" (the owner: "Like GREE"). The screen reader says it so everywhere the name is spoken; the name on screen stays GRIII.

9.14, two answers from the lead (6 December). CHORUS: I and II are each a key that goes on and off by a click;
both lit is I+II; OFF puts both out and is lit when neither is. The line "pressing one while holding the other"
is withdrawn. A page too narrow for an expanded panel: the panel stays one row and scrolls sideways (the wheel,
or a drag on its empty ground), as the device rack does; it never wraps. The same for QUARTET's panel (9.10).

9.17, two more answers from the lead (6 December, the owner away; marked * for the owner to confirm).
- CUTOFF and SPACING change over as item 1 says. Sounds from before are carried so they are heard as they
  were where the filters' kinds allow: on loading an old preset or project, new CUTOFF = old CUTOFF times
  2^(old SPACING), held to its range, and new SPACING = minus the old SPACING. The factory presets are
  rewritten the same way. A test loads an old STEREO preset and compares its render with the old one.
- * REST, TIE and RATCHET on the Move. While QUARTET's ARP / SEQ page is showing and REC is lit, the step
  buttons leave the clip, as they do for an ARP device's front: step 14 is REST, 15 is TIE, 16 is RATCHET,
  lit dim yellow and bright while pressed, the other thirteen dark and doing nothing. The pads go on playing
  notes, which is how steps are entered. Each press is spoken with the step's number ("rest, step 5"). The
  screen shows the sequence's number and how many steps it has. REC off, or another page, gives the step
  buttons back to the clip.

11.15 item 5, added by the lead (6 December): on the Move, GRIII's MODE (MAPS / EUCLID) is the FEEL page's first knob, a stepped value, spoken; HUMANIZE, SWING, FILL and DROP follow it.

9.12 / 9.17 item 13, made exact by the lead (6 December; * for the owner to confirm). RATE / DIV is always a
division of the project's tempo, 1/32 to 1 bar, the same list as the delay's SYNC: with the song stopped it
runs free at that division of the tempo, with the song running it locks to the song's clock. There is no Hz
range; 9.12's "free in Hz" is withdrawn. A cable in RATE IN shifts the division up or down the list. * TAP
sets the project's tempo: three or more taps in a row, from their spacing, spoken, and one undo step.

9.17 item 1, the old SERIES and PARALLEL sounds (the lead, 6 December). Before the change both filters were
low-pass, so an old SERIES or PARALLEL sound is carried like this, in factory presets and on loading an old
preset or project alike: new CUTOFF = the lower of the two old cutoffs, new SPACING = 4 octaves down (or the
bottom of its range if that is less), so the high-pass sits far under the low-pass and the sound is near what
it was. This replaces the CUTOFF and SPACING carry-over rule above for those two modes; STEREO keeps that rule.
The eleven factory presets in SERIES are carried this way and must pass "every preset sounds". Re-voicing them
to use the band-pass on purpose is left for the owner's ear.

11.4 / 11.14, STRUM's rack placements (the lead, 6 December). MUTE ALL and STRUM ALL sit at the right end of
the TUNING / CAPO / SHAPE line, STRINGS unchanged in width and the seven chord keys at the mock-up's size. The
CHORD box (12 roots by 10 colours, OPEN) is in the rack at the right end, after STRUM, so the mock-up's order
is untouched; it is also in the large view beside the seven chords. BODY's MIX and DRIVE are a second knob row
under SIZE and AMP.

11.4, STRUM FORCE BY (the lead, 6 December; * for the owner to confirm). VEL: the strike's force is the note's velocity, as today. * PRESS: the strike is still by velocity, with no wait, and while the key is held its pressure feeds the string so it swells and sustains (like a bowed string); no pressure, no swell.

Phase 1 looked at by the lead (6 December, night): both panels opened in the page and compared with pictures 20
and 21 by eye, module by module; they match in arrangement. Not checked by the lead: sound, cables made by
hand, the Move. Rulings that follow from it:
- **An expanded panel gets its whole height.** The large view is as tall as the panel (QUARTET with its BACK
  strip and chips, JUNE), and the device rack under it gives way: it is pushed down and, where the window is
  too short for both, covered, coming back with CLOSE. The panel scrolls up and down only when the window is
  shorter than the panel itself. This holds for 9.10 and 9.14.
- Undo of a preset load brings the sequences back too: the snapshot holds a track's sequences when it has any.
- The builder's thirteen choices in its Phase 1 report are confirmed as built, with one change: RATCHET is
  spoken with its count ("Ratchet 2, step 5").

11.6, GRIII DROP and FILL (the lead, 6 December). The DROP knob stays as drawn and is the value. The DROP key is held: while down DROP is at 80, and on release it is back at the knob's value. FILL is held, not latched, in the rack and in the large view.

11.11, corrected by the lead (6 December): the line "RESTART and LINK both on ENV tab 1" is withdrawn; the audit misread the picture. RESTART is on tab 1 and LINK on tabs 2 and 3, each where it has a meaning, as built.

Section 11 looked at by the lead (6 December, night): STRUM, ZONES (empty), WAVES and QUARTET's front opened in
the page and compared with their pictures by eye; they match in arrangement. Not looked at: GRIII, CHORALROOT,
EVIL GENIUS, the smaller MIDI effects, the modulators, any large view, the patch side. Rulings:
- A GRIII ring in MAPS shows the map's own pattern at the present X, Y and density, stopped or running; it never
  shows Euclid's spread in MAPS.
- The builder's placements are confirmed: MUTE ALL and STRUM ALL just under the TUNING line; CHORALROOT's 6TH
  above BASS / LOCK; ARP's PLAY box a column wider for VEL; the patch side with 10b's points only.
- WAVES' MIX: the three knobs keep the picture's spacing so that B's value and SUB's name do not touch.

### 10.7 The five pictures (6 December 2026, drawn by the architect; the owner has not yet looked at them)

`docs/mockups/24-fx-utility-width-scope.png` and `25-fx-spectrum-eq8.png`. Build the panels from these, at the device height every device has. Effects use the effects' accent. Sizes below are the page's device widths in the mock-up's own pixels (half the picture's).

- **UTILITY, 232 wide.** A two-bar meter down each side: input at the left, output at the right. Two framed columns. INPUT: PHASE L and PHASE R keys side by side; CHANNEL as a list button (STEREO, LEFT, RIGHT, SWAP); WIDTH knob with the MONO key beside it; BASS MONO key with HEAR beside it (HEAR lets through only what is being made mono, while held on); BELOW as a number under them. OUTPUT: GAIN and BALANCE as the two large knobs; MUTE and DC keys under them. PRESETS in the header, no EXPAND.
- **WIDTH, 230 wide.** Left: the STEREO picture, a square well with a cross, L and R at its top corners, the sound drawn as dots (left against right, turned so mono is a vertical line); dragging across it turns WIDTH, up and down turns SPREAD. Under it the MONO bar and two words, FOLDS WELL / FOLDS THIN / CANCELS, in the meter's green, amber, red. Right, framed WIDTH: WIDTH and SPREAD, BASS MONO and SIDE TONE, LEVEL alone under them. No EXPAND.
- **SCOPE, 306 wide.** The wave fills a well across the top with a faint time grid, the centre line, the trigger level as a short tick at the left edge, the time across at top left and the peak at top right. One row beneath: TIME, GAIN knobs; CHANNEL and TRIGGER list buttons; LEVEL knob; SYNC, FREEZE, XY keys stacked at the right. EXPAND gives the same with the well taking the room.
- **SPECTRUM, 408 wide.** Two narrow columns at the left: BLOCK, CHANNEL, SCALE, SLOPE, RANGE as list buttons with MAX and FRZ keys under them; then GRAPH (LINE / BARS) with REFRESH and AVERAGE knobs. The graph fills the rest: frequency lines at 100, 1 K, 10 K with their labels at the bottom, the spectrum filled in the accent, the held peak as a thin grey line above it, and the pointer's line with frequency, note and cents, and level written at the top beside it. EXPAND as SCOPE.
- **EQ 8, 520 wide.** The graph across the top: frequency lines, the 0 dB line, the spectrum faint behind, the summed curve in white, each band that is on as a numbered square on the curve (the chosen one white, the others accent; a band that is off is not drawn). Under it one row: BAND n with its ON key and type list button; FREQ, GAIN, Q knobs for the chosen band; a divider; MODE (STEREO, L/R, M/S) with EDIT under it (LEFT / RIGHT or MID / SIDE; hidden in STEREO); SCALE and OUT knobs; ADAPT Q and OVERSAMPLE keys stacked; SPECTRUM list button (OFF, PRE, POST). EXPAND gives the graph the room, with the same row.

**EQ 8 and the sixteen values.** A band's values live in the device's own block, as GRIII's voices do, and are saved with the device and its presets. The sixteen values macros and modulators can reach are the eight FREQs and eight GAINs of the first set of bands (the only set in STEREO; LEFT or MID otherwise). Q, type, ON, the second set and the device's switches are set by hand and are not targets. On the Move: page 1 is the chosen band (BAND, ON, TYPE, FREQ, GAIN, Q, and SCALE, OUT), page 2 the eight GAINs, page 3 the eight FREQs, the switches in the Shift list. To put to the owner: whether sixteen reachable values is enough.

In every one of the five, anything the owner's rules decide is as elsewhere: label above knob, every knob cap and arc, no sentence on the device (the sentences in the pictures' Info box are each device's help), every change spoken on the Move.

### 10.8 SCOPE and SPECTRUM on the Move: the wheel press (architect's ruling, 6 December 2026; for the owner to confirm)

On these two devices' pages a quick click of the wheel is "read it to me". The wheel turned keeps walking devices and pages as everywhere else.
- **SCOPE:** a quick click of the wheel speaks the peak and the level in dB.
- **SPECTRUM:** a quick click of the wheel turns the marker on and speaks "Marker", then the marked bar's frequency, note and level. While the marker is on, the wheel moves it along the 32 bars and each bar is spoken as it is reached; the screen shows the marker and its frequency and level large. A second click of the wheel, or Back, turns the marker off and speaks "Marker off"; the wheel walks pages again. Leaving the device turns it off. The wheel's light shows the marker is on.

### 10.9 Three more rulings for section 10 (architect, 6 December 2026)

- **SPECTRUM RANGE** is one list and nothing else: AUTO, 48 DB, 72 DB, 96 DB, 120 DB. A number is the height of the graph: its top is 0 dB and its bottom is that many dB below. This replaces "top and bottom in dB" in 10.2; TOP and BOTTOM are not controls and are not separate saved values. On the Move it is one stepped value, spoken "Range auto" / "Range 72 dB".
- **The wheel has no light** on the Move, so 10.8's line about it is withdrawn. The marker on the screen and its spoken "Marker" / "Marker off" are the sign.
- **The swap icon** stays in the header of these five as on every other effect; the pictures left it out by mistake.

### 10.10 The owner's answers (6 December 2026)

Settled by the owner; these replace the "for the owner to confirm" marks:
- QUARTET on the Move: REST, TIE and RATCHET on step buttons 14, 15, 16 while REC is on. Yes.
- QUARTET TAP sets the project's tempo. Yes.
- STRUM FORCE BY PRESS: pressure swells the string. Yes.
- The 11 QUARTET presets that used SERIES are to be re-voiced for the band-pass.
- EQ 8: sixteen reachable values (eight FREQs, eight GAINs) is enough.
- **The wheel's quick click (replaces 10.8's speech):** nothing is a "speak this" key. Speech is the global screen reader setting and nothing else. On SPECTRUM the quick click only turns the marker on and off; what is spoken as the marker moves follows the global setting like any other change. On SCOPE the quick click does nothing.
- UTILITY, WIDTH, SPECTRUM, EQ 8 pictures: no change asked for.
- **SCOPE is to be redrawn:** the picture takes the whole device box, its options are in a tab that folds away, and it switches between kinds of picture: WAVE, XY, FRACTAL, TUNNEL, STARFIELD, PLASMA, BARS. The last five are for looks and move with the sound. A new mock-up comes first; nothing of this is built until the owner approves it.
- The MORE box: not decided; the owner will say after using the real thing.

### 10.11 SCOPE, redrawn (approved by the owner for a first pass, 6 December 2026)

Pictures: `docs/mockups/26-scope-kinds-a.png`, `27-scope-kinds-b.png`. This replaces SCOPE's panel in 10.1 and picture 24; SCOPE's engine tap stays.

**The device.** Folded tab: 315 wide. The picture is a well 300 by 124 filling the body. At its right edge a tab 9 wide, the word OPTIONS written downward and an arrow at its foot; a click on the tab opens or shuts a column 78 wide to its right (device 393 wide). Whether the tab is open is saved with the device. EXPAND gives the picture the large view's room, with the same tab and column.

**The column**, top to bottom: KIND (list button), then two knobs side by side, two list buttons, two keys side by side.
- KIND: WAVE, XY, FRACTAL, TUNNEL, STARFIELD, PLASMA, BARS.
- For WAVE and XY: TIME, GAIN; CHANNEL; TRIGGER; FREEZE, SYNC. LEVEL (the trigger's level) is set by dragging the tick at the picture's left edge up and down. XY has no TRIGGER or CHANNEL: those two buttons are drawn dim and do nothing.
- For the other five: SPEED (0 to 100 %, how fast it moves by itself), REACT (0 to 100 %, how much the sound moves it); FOLLOWS (LEVEL, BASS, HIGHS, NOTE); SHAPE (a list that belongs to the kind, below); FREEZE, SYNC (its motion keeps to the beat: one cycle a bar).

**The kinds.** One ink, the effects' accent, with the page's dithers; white only where said. Each is worked out from the engine's tap in the page and on the Move alike, so both show the same thing.
- WAVE: as 10.1's wave. Time at top left, peak at top right.
- XY: left against right as dots, turned so mono is a vertical line.
- FRACTAL: a Julia set. SHAPE: JULIA, DRAGON, DUST, each a fixed starting constant; the constant turns slowly round a small circle at SPEED, and what FOLLOWS hears widens the circle by REACT.
- TUNNEL: twelve nested rectangles that grow toward the viewer at SPEED; what FOLLOWS hears pushes the centre and the growth by REACT. SHAPE: SQUARE, ROUND, DIAMOND.
- STARFIELD: sixty white stars flying outward from the centre at SPEED; REACT adds speed with the sound. SHAPE: OUT, IN, ACROSS.
- PLASMA: four summed sines in five dither levels, drifting at SPEED; REACT moves the fourth sine's centre with the sound. SHAPE: SOFT, BANDS, RINGS.
- BARS: 24 bars from the spectrum in blocks 3 high with a gap of 2, each bar's top two blocks white. SPEED is how fast a bar falls; REACT its height. SHAPE: BLOCKS, SOLID, MIRROR.
FOLLOWS: LEVEL is the tap's level; BASS below 200 Hz; HIGHS above 4 kHz; NOTE jumps at each new note on the track.

**Values.** KIND, TIME, GAIN, CHANNEL, TRIGGER, LEVEL, FREEZE, SYNC, SPEED, REACT, FOLLOWS, SHAPE: twelve, within the sixteen. SHAPE is one stepped value 0 to 2 read by the kind.

**The Move.** The screen at rest shows the kind's picture, whole screen. Page 1: KIND, TIME, GAIN, CHANNEL, TRIGGER, LEVEL, FREEZE, SYNC. Page 2: KIND, SPEED, REACT, FOLLOWS, SHAPE. Every change is spoken as the global setting says ("Kind fractal", "Shape dragon"). The wheel's quick click does nothing (10.10).

**Cost.** The pictures are drawn only while the device is on screen; none of them may add to the audio block's time. FRACTAL in the page is worked out at half size and doubled if it cannot hold the page's frame rate; on the Move it is worked out at the screen's own size.

Presets: one for each kind. The Info box text: the first two sentences under picture 26.

### 10.12 SCOPE: four points settled (architect, 6 December 2026)

1. On the Move the wheel walks pages on SCOPE as on every other device; KIND is the first knob of both pages. Picture 27's sentence about the wheel is wrong and is not the Info text.
2. TUNNEL is the twelve rectangles alone. The stars in picture 27 only show what STARFIELD's stars look like.
3. With SYNC on, TIME itself is a beat division (1/32 to 1 bar, the delay's list) and the sweep starts on the beat; with SYNC off it is in ms. One value, shown and spoken in whichever it is; each keeps its own last setting. No separate BEAT value.
4. The Info box text is: "SCOPE: the picture takes the whole device. OPTIONS at its right edge folds a column of settings in and out; folded, there is only the picture. KIND chooses the picture: WAVE and XY are for looking at the sound. FRACTAL, TUNNEL, STARFIELD, PLASMA and BARS are for looks and move with it."

5. (10.12, added) "Presets: one for each kind" in 10.11 is withdrawn. No effect has factory presets and SCOPE gets none; KIND reaches every kind. SCOPE's PRESETS key lists the user's own as on every effect.
