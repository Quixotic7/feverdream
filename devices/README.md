# Devices made outside the engine

Feverdream loads devices it was not built with. A device is one C or C++ file that needs nothing of the engine but
[core/device.h](../core/device.h) and the C maths library. It is built by itself into a library, put in a folder,
and loaded when Feverdream starts. From then on it is in every list a built-in device is in: the browser's list,
a track's chain, the project file.

**This is a draft.** The interface is `FD_DEVICE_API 1`, draft 1, and stays a draft until the first device written
outside the engine runs on it; after that it is kept stable and `FD_DEVICE_API` says when it changes. A library made
for another draft is not loaded. What works today:

| | |
|---|---|
| Kinds of device | Effects (up to 16 values), instruments (up to 128) and, from beta 29 on, MIDI effects (up to 16). An instrument goes on a synth track, beside SUB, FM and PLUCK, with one sound of its own; a person's saved presets work with it as with any synth. An instrument that says so (`FD_DEV_PAD`) may also be a kit pad's sound, one of it a pad, or a layer of a pad. A MIDI effect stands before a track's instrument, in its four MIDI effect places. |
| Languages | C, or C++17 with no exceptions, no RTTI and nothing of the C++ library (below). |
| Where it runs | Everywhere, from the one source. On the Move and the desk host it is a native library. In the page's own engine (a browser with no Move behind it) it is a WebAssembly module. |
| Its picture in the page | A plain panel: a knob for each value. A device cannot bring a picture of its own yet. |
| Safety | On the Move, none: a loaded device is machine code inside the engine, and a faulty one can stall the sound or end the program. In a browser a device has its own memory and cannot write over the engine's, but it can still make the sound stutter. Load only what you trust. |

## Writing one

There are four examples. [wobble/wobble.c](wobble/wobble.c) is an effect in sixty lines: a filter whose cutoff
swings in time with the clock. [ping/ping.c](ping/ping.c) is an instrument in ninety: a struck tone, eight notes
at once. [modal/modal.cpp](modal/modal.cpp) is an instrument in C++ with forty values that may also be a kit pad's
sound: six modes of a struck body, a bend, noise and a click. [notedelay/notedelay.c](notedelay/notedelay.c) is a MIDI
effect in seventy: each note again after a while, softer. An effect has three parts.

1. **Its state**, a plain struct. All zeros must be a fresh one: the engine clears the memory and never calls a
   constructor. It may be large (a delay line); the engine takes that memory on a thread that may take the time.
2. **Its call**, `process`: `n` frames of left and right, changed where they lie. It is handed its state, its
   values as a row of numbers, and a small context: the rate, the tempo, the clock in quarter notes. It is called
   by the thread that makes the sound, so it takes no lock, takes no memory and reads no file.
3. **Its description**, `fd_devdesc`: a `uid` that a project file will call it by (`yourname.thing`: small
   letters, digits, dots and dashes), a name of at most twelve capitals, its values, its own `version` and its
   `flags`. A value has an id (its place in the row: 0 to 15 for an effect or a MIDI effect, 0 to 127 for an instrument; kept in
   project files, so never renumber), a name that is spoken, a label of at most ten capitals, a kind, what its
   range means, and what it starts at. The values are shown eight to a page, in the order the description gives
   them: an instrument of 128 values has sixteen pages.

An instrument has four calls where an effect has one: a note begins, a note ends, all notes end, and `render`,
which adds `n` frames of its sound to what is there and says how many voices are sounding. A note comes with
whatever a step locked on the instrument already found for it: `lockw`, a bit for each of its values (bit `i` of
`lockw[i / 32]`), and `lockv`, what each is locked at. (`lockmask` is the first word alone, enough for 32 values.)
The note keeps those for as long as it sounds; see how `ping.c` does it in one line (`VAL`), and `modal.cpp` for
every word. Two more calls are optional: `lockw` (or `lock`, for 32 values), a step that locks values and plays no
note, which the notes sounding take; and `peek`, for a picture, which the page does not use yet.

The context a call is handed (`fd_inctx`, `fd_fxctx`) has the rate the engine runs at, which is the rate of the
sound the device makes (44100 today, on the Move, the desk and in a page; read it, do not assume it), the tempo,
the clock in quarter notes and whether the song is playing. An instrument's has `press` too: how hard the track's
pads are pressed now, 0 to 1 (pressure that comes in by MIDI as well), from the beta after 22 on; an earlier
Feverdream does not give it, and what is read there means nothing: a device that cannot do without it puts
`FD_DEV_PRESS` in its `flags`, and an earlier Feverdream then does not load it. It, and the values it points at, are good for that
call only.

**A MIDI effect** is given a track's notes before its instrument hears them, and what it gives back goes on: to the next
MIDI effect, the instrument, and out as MIDI where the track's notes go out. It has no sound in or out. Its `flags` hold
`FD_DEV_MIDI`, its calls are in `mi`, at the end of its description, and `fx` and `in` are 0. See `notedelay.c`. Two calls:

- `run`, once a stretch of 32 frames (0.7 ms; read `n`) for as long as it is switched on, whether or not anything came.
  `in` is what came in that stretch, oldest first, as MIDI writes it with the channel always 0; what it writes to `out` is
  heard at once, `cap` messages at most. A message has no time of its own inside the stretch. A note for later stays in the
  device's state until the stretch it is due in: `beats` is the clock, in quarter notes, `bpm` and `rate` are there too.
  When the song starts `beats` goes back to 0, so a wait is best counted by a clock of its own (`notedelay.c` does that).
- `reset`, when its notes have been ended for it (stopped, switched off, swapped, another project): let go of what is held
  or waits. Without one its state is cleared instead, which a state of more than 64 kilobytes may not ask for.

What it is given, and what it may give back:

| Message | Given | It gives it back |
|---|---|---|
| `90` a note, `80` its end | Always | To the instrument and out. The end of every note it began is its own to give, once for each time it began it |
| `E0` the pitch bend, `D0` pressure | If `takes` has `FD_TAKE_BEND`, `FD_TAKE_PRESS`. The track's, one value for all its notes; the pressure is the hardest pad's | The same |
| `E0` and `D0` on channel 1 to 15: one note's own | If `takes` has `FD_TAKE_EACH` (below) | To that note alone, and out |
| `B0` a controller, 0 to 119 | If `takes` has `FD_TAKE_CC`: those that come in by MIDI, the mod wheel (1) and expression (11) too | 1 and 11 to the instrument, every one out |
| `FA` play, `F8` a clock pulse, 24 a quarter note while it plays, `FC` stop | If `takes` has `FD_TAKE_CLOCK` | Never |

What it did not ask for goes past it unchanged; what it asked for goes on only if it gives it back. Anything else it
writes is dropped. `tag` says where a note came from: a step, a hand, another track. A note made from another is given that
one's `tag`: what the step locks on the instrument then comes with it, and a note another track sent here is played here
and goes no further, as without the device. 0 is for a note the device made up itself. (Notes with 0 do not go to a track
that would send them round to this one again.) A kit's sounds do not bend, and an instrument from outside only where it says
it does (`FD_DEV_EACH`, below).

It is never told of a pitch twice without its end between. A value may be turned, or locked on a step, while a note is held:
an end has to follow its own beginning, so keep with each note what was done to it (`notedelay.c` keeps how long it waits),
and keep room for its end before its beginning is taken on. On a track it is one state, kept when the device is moved.
Until its memory has come notes pass it: a few milliseconds, or some more where a song opens with many of them. It is counted as its author's `cost` says, a
class less than an effect of the same word: a light one costs the track nothing.

**Each note's own bend and pressure**, as MPE has them, from beta 30 on. A MIDI effect puts `FD_TAKE_EACH` in its
`takes` and `FD_DEV_EACH` in its `flags`. The low four bits of `st` are then a channel, both ways: 1 to 15 is a note's own, 0
the track's.

- **Given:** every note comes on a channel of its own (with more than fifteen at once, the one longest unused is shared).
  `D0` on that channel is how hard that note's own pad or key is pressed; `E0` on it is its bend, where a device before
  this one bent it. The track's own pressure is then that of the controllers alone: a pad presses its note, not the track.
- **Put out:** a note put out on channel 1 to 15 follows the bend and the pressure put out on that channel, for as long as
  it sounds. They stay as they are until changed, so put them out before the note, or it begins with the last one's.
- **The range** of a note's bend is 48 semitones either way: `8192 + semitones / 48 * 8191`. It is added to the track's.
- An end ends its pitch, whatever its channel. A pitch sounds once a track: the same key twice is one note after the other.

```c
/* a note comes to its pitch from an octave below */
static void put(fd_midiev *e, int st, int d1, int d2) { memset(e, 0, sizeof *e), e->st = (uint8_t)st, e->d1 = (uint8_t)d1, e->d2 = (uint8_t)d2; }
static int run(void *state, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap)
{
    float *bend = state;                                /* sixteen of them, one a channel, in semitones */
    int i, c, o = 0;
    for (i = 0; i < nin; i++)
        if ((in[i].st & 0xF0) == 0x90)
            bend[in[i].st & 15] = -12;
    for (c = 1; c < 16 && o < cap; c++)
        if (bend[c] < 0) {
            const int b = 8192 + (int)(bend[c] / 48 * 8191);
            put(&out[o++], 0xE0 | c, b & 127, b >> 7);  /* before the note, below */
            bend[c] += 24 * (float)x->n / x->rate;      /* there in half a second */
            if (bend[c] >= 0)
                bend[c] = 0;
        }
    for (i = 0; i < nin && o < cap; i++)
        out[o++] = in[i];                               /* on the channel it came on */
    return o;
}
static const fd_miclass CLASS = { 16 * sizeof(float), FD_TAKE_EACH, run, 0 };
```

(It stops a hair short of rest: a real one puts out 8192 once at the end.) The engine's instruments all bend a note by
itself, a string, a tank or an oscillator each; ELASTICAT, one loop at one pitch, follows its newest. The engine's own MIDI
effects keep a note's bend with what they make of it: a chord, an echo, an arpeggio's octaves. **Out as MIDI,** a track's
MIDI OUT has MPE after its sixteen channels: notes go out on channels 2 to 16, the track's own bend on 1, over its BEND RANGE. On one ordinary
channel a note's pressure goes out as its key's (`A0`), and its bend stays in.

An **instrument** from outside that reads them puts `FD_DEV_EACH` in its `flags`. `fd_noteon` then has `chan`, the note's
place, and `fd_inctx` has `bend`, the track's in semitones, and two rows, `nbend` and `npress`, to be read at that place each
time it renders: a voice sounds at `pitch + bend + nbend[chan]`, pressed as hard as the harder of `press` and `npress[chan]`.
The rows are `FD_NEACH` long. That number went from 64 to 80 after beta 31, so read only the place a note came on, and
never size a device's own memory by it.
One without the flag is told the hardest of them in `press`, and does not bend.

**A note with a shape** (a bend or a pressure drawn on it in the clip) comes on one of the places 64 to 79. Only an
instrument that puts `FD_DEV_SHAPE` in its `flags` too is sent those: say it if you read whatever place a note came on.
One that says `FD_DEV_EACH` alone was made for 64 places and works as it did: a shaped note reaches it with `chan` 0, at
its written pitch, pressed as `press` says, and one that would glide on to the next chord ends there, and the next is struck.
A note that glides on is carried by its voice only while the instrument sounds: `render` returning 0 says it does not.

**On a kit's pad.** An instrument whose `flags` hold `FD_DEV_PAD` is offered for a pad as well as for a synth track:
in the page, the pad's swap button lists it beside DRUM SAMPLER and DRUM SYNTH. On a pad it is a state of its own a
pad (each pad that holds it is another one, as each track is), and the pad's note is a note on it: pitch 60 moved
by the pad's PITCH, struck as hard as the pad was; it ends when the pad's note ends; a choke group or a pad muted
lets it go (`all_off`). What it makes goes the pad's way: its layer's level, the pad's sends and where the pad
enters the track's effects. Its values and a step's locks on them are the pad's own, by the pad device's id, as a
drum synth's are. So several drum voices of one song can be one kit track, a lane each.

The library gives one symbol, `fd_device(i)`: its devices by number, and 0 past the last. One library may hold
several. In C++ it is `extern "C"` (`device.h` declares it so when it is included from C++).

A continuous value is always handed to `process` as 0..1; `min`, `max`, `curve` and `unit` say how it is shown
and spoken. A whole number, a choice or a toggle is handed as the number itself.

## Building and installing

```bash
devices/build.sh wobble          # build/devices/wobble.so, for this computer
devices/build.sh wobble move     # and build/devices/move/wobble.so, for the Move
devices/build.sh wobble wasm     # and build/devices/wasm/wobble.wasm, for the page's own engine
```

`build.sh` builds `devices/NAME/NAME.c`, or `devices/NAME/NAME.cpp` when that is there. A `.cpp` is built as
C++17 with `-fno-exceptions -fno-rtti` and linked by the C compiler's driver with no C++ library, so the library
holds nothing of the C++ runtime: `new`, `delete`, a static with a constructor, a pure virtual call or anything of
`std::` that allocates is an unresolved symbol and the build fails. Classes, templates, lambdas, `constexpr` and
header-only maths that does not allocate are all fine. The Move's build needs the image `make move` builds, which
has the C++ front end (`docker/Dockerfile`); `FD_MOVE_IMAGE` names another.

In the page, FILE > LOAD A DEVICE takes the `.wasm`; it joins its list (the instruments, the effects or the MIDI effects)
until the page is closed. A
device whose folder is in `devices/` is also built by `make web` and loaded by the page when it starts. So is one
sent to us already built: its `.wasm` in `devices/prebuilt/`, with its sha256 beside it, loaded only while the two
agree (`devices/prebuilt/README.md`).

On the Move, copy the library into `/data/UserData/feverdream/devices/` and start Feverdream; its log says what
was loaded, or why not. The desk host takes a folder: `build/tools/fd-host --devices build/devices`.

## What a project keeps

A project calls an outside device by its `uid`, and keeps the version the device said it was beside it (`"ver"`),
with its values by id. A later build of the device that renames or moves values can tell from `"ver"` which of its
versions wrote them; for now the engine reads them by id as they are (a call that hands an older version's values to
the device, to carry over, is for a later draft, when a device needs it). Opened where that device is not installed,
the project plays without it, keeps what it knew of it to the letter, and writes it back on saving: install the
device, open the project again, and it is there with its values, on its track or its pad. Meanwhile its place says
what it needs, in the page and on the Move: `NEEDS MYCELIUM (mycelium.engine v1)`, from the file's `"name"`, `"uid"`
and `"ver"`. A project written by Feverdream gives an outside device's `"name"` (since this draft); a project made
elsewhere should too, or the label shows the uid.

To see what Feverdream makes of a project without opening it: `make build/tools/fd-check`, then
`build/tools/fd-check [--devices DIR] project.json`. It reads the file as the engine does, writes it back and compares:
it names every value left out (past a limit: notes, locks, trigs, arrangement items, mappings; a place that does not
exist; a key the engine does not read), every one changed on the way in (clamped to what it can be), and every device
the file names that is not loaded, and exits 1 if there is any (2: not a project). `--devices` loads a folder of
libraries first, as the Move does. `fd-check --empty` writes the empty project as this version saves it.

## Added to draft 1

- MIDI effects (`FD_DEV_MIDI`, `fd_miclass`), from beta 29 on. What was built before loads as it did, with no
  new build. An earlier Feverdream does not load a MIDI effect, and its log says so. Built again against this header, a
  device whose description names every field may be told by the compiler that `mi` is missing at the end: a 0 there.
- Each note's own bend and pressure (`FD_TAKE_EACH`, `FD_DEV_EACH`), from beta 30 on. A device that does not ask
  is given what it was. Beta 29 does not load one that does, and its log says so.
- Notes with a shape (`FD_DEV_SHAPE`), after beta 31. An instrument that does not say it is never sent a place past 63,
  so what was built before plays on with no new build. Beta 31 and before do not load one that does say it.

## What changed from draft 0

- An instrument may have up to 128 values (`FD_NINSTV`), sixteen pages of eight; a note's locks come as `lockw`.
- An instrument may say it can be a kit pad's sound (`flags`, `FD_DEV_PAD`).
- A device says its own `version`; a project keeps it beside the uid.
- A device may be written in C++ (`devices/build.sh`).
- In a page, a device is handed the engine's real rate, the tempo and clock on every call, every value and every lock,
  and a step's locks with no note (`lockw`, `lock`).
- `fd_devdesc` has two fields more at its end, `version` and `flags`: a draft 0 device built again against this
  header gets 0 for both (version 1, no flags) and needs only its `FD_DEVICE_API` to be 1.
