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
| Kinds of device | Effects (up to 16 values) and instruments (up to 128). An instrument goes on a synth track, beside SUB, FM and PLUCK, with one sound of its own; a person's saved presets work with it as with any synth. An instrument that says so (`FD_DEV_PAD`) may also be a kit pad's sound, one of it a pad, or a layer of a pad. |
| Languages | C, or C++17 with no exceptions, no RTTI and nothing of the C++ library (below). |
| Where it runs | Everywhere, from the one source. On the Move and the desk host it is a native library. In the page's own engine (a browser with no Move behind it) it is a WebAssembly module. |
| Its picture in the page | A plain panel: a knob for each value. A device cannot bring a picture of its own yet. |
| Safety | On the Move, none: a loaded device is machine code inside the engine, and a faulty one can stall the sound or end the program. In a browser a device has its own memory and cannot write over the engine's, but it can still make the sound stutter. Load only what you trust. |

## Writing one

There are three examples. [wobble/wobble.c](wobble/wobble.c) is an effect in sixty lines: a filter whose cutoff
swings in time with the clock. [ping/ping.c](ping/ping.c) is an instrument in ninety: a struck tone, eight notes
at once. [modal/modal.cpp](modal/modal.cpp) is an instrument in C++ with forty values that may also be a kit pad's
sound: six modes of a struck body, a bend, noise and a click. An effect has three parts.

1. **Its state**, a plain struct. All zeros must be a fresh one: the engine clears the memory and never calls a
   constructor. It may be large (a delay line); the engine takes that memory on a thread that may take the time.
2. **Its call**, `process`: `n` frames of left and right, changed where they lie. It is handed its state, its
   values as a row of numbers, and a small context: the rate, the tempo, the clock in quarter notes. It is called
   by the thread that makes the sound, so it takes no lock, takes no memory and reads no file.
3. **Its description**, `fd_devdesc`: a `uid` that a project file will call it by (`yourname.thing`: small
   letters, digits, dots and dashes), a name of at most twelve capitals, its values, its own `version` and its
   `flags`. A value has an id (its place in the row: 0 to 15 for an effect, 0 to 127 for an instrument; kept in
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

In the page, FILE > LOAD A DEVICE takes the `.wasm`; it joins the list of effects until the page is closed. A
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

## What changed from draft 0

- An instrument may have up to 128 values (`FD_NINSTV`), sixteen pages of eight; a note's locks come as `lockw`.
- An instrument may say it can be a kit pad's sound (`flags`, `FD_DEV_PAD`).
- A device says its own `version`; a project keeps it beside the uid.
- A device may be written in C++ (`devices/build.sh`).
- In a page, a device is handed the engine's real rate, the tempo and clock on every call, every value and every lock,
  and a step's locks with no note (`lockw`, `lock`).
- `fd_devdesc` has two fields more at its end, `version` and `flags`: a draft 0 device built again against this
  header gets 0 for both (version 1, no flags) and needs only its `FD_DEVICE_API` to be 1.
