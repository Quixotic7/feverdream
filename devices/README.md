# Devices made outside the engine

Feverdream loads devices it was not built with. A device is one C file that needs nothing of the engine but
[core/device.h](../core/device.h) and the C maths library. It is built by itself into a library, put in a folder,
and loaded when Feverdream starts. From then on it is in every list a built-in device is in: the browser's list,
a track's chain, the project file.

**This is a first draft.** The interface is `FD_DEVICE_API 0` and will change. What works today:

| | |
|---|---|
| Kinds of device | Effects and instruments. An instrument goes on a synth track, beside SUB, FM and PLUCK. It has one sound of its own and at most 27 values; a person's saved presets work with it as with any synth. |
| Where it runs | Everywhere, from the one source. On the Move and the desk host it is a native library. In the page's own engine (a browser with no Move behind it) it is a WebAssembly module. |
| Its picture in the page | A plain panel: a knob for each value. A device cannot bring a picture of its own yet. |
| Safety | On the Move, none: a loaded device is machine code inside the engine, and a faulty one can stall the sound or end the program. In a browser a device has its own memory and cannot write over the engine's, but it can still make the sound stutter. Load only what you trust. |

## Writing one

There are two examples. [wobble/wobble.c](wobble/wobble.c) is an effect in sixty lines: a filter whose cutoff
swings in time with the clock. [ping/ping.c](ping/ping.c) is an instrument in ninety: a struck tone, eight notes
at once. An effect has three parts.

1. **Its state**, a plain struct. All zeros must be a fresh one: the engine clears the memory and never calls a
   constructor. It may be large (a delay line); the engine takes that memory on a thread that may take the time.
2. **Its call**, `process`: `n` frames of left and right, changed where they lie. It is handed its state, its
   values as a row of numbers, and a small context: the rate, the tempo, the clock in quarter notes. It is called
   by the thread that makes the sound, so it takes no lock, takes no memory and reads no file.
3. **Its description**, `fd_devdesc`: a `uid` that a project file will call it by (`yourname.thing`: small
   letters, digits, dots and dashes), a name of at most twelve capitals, and its values. A value has an id (its
   place in the row, 0 to 15, kept in project files: never renumber), a name that is spoken, a label of at most
   ten capitals, a kind, what its range means, and what it starts at.

An instrument has four calls where an effect has one: a note begins, a note ends, all notes end, and `render`,
which adds `n` frames of its sound to what is there and says how many voices are sounding. A note comes with
whatever a step locked on the instrument already found for it: a mask of which values, and what each is locked
at. The note keeps those for as long as it sounds; see how `ping.c` does it in one line (`VAL`).

The library gives one symbol, `fd_device(i)`: its devices by number, and 0 past the last. One library may hold
several.

A continuous value is always handed to `process` as 0..1; `min`, `max`, `curve` and `unit` say how it is shown
and spoken. A whole number, a choice or a toggle is handed as the number itself.

## Building and installing

```bash
devices/build.sh wobble          # build/devices/wobble.so, for this computer
devices/build.sh wobble move     # and build/devices/move/wobble.so, for the Move
devices/build.sh wobble wasm     # and build/devices/wasm/wobble.wasm, for the page's own engine
```

In the page, FILE > LOAD A DEVICE takes the `.wasm`; it joins the list of effects until the page is closed. A
device whose folder is in `devices/` is also built by `make web` and loaded by the page when it starts.

On the Move, copy the library into `/data/UserData/feverdream/devices/` and start Feverdream; its log says what
was loaded, or why not. The desk host takes a folder: `build/tools/fd-host --devices build/devices`.

## What a project keeps

A project calls an outside device by its `uid`. Opened where that device is not installed, the project plays
without it, keeps what it knew of it to the letter, and writes it back on saving: install the device, open the
project again, and it is there with its values.
