# Feverdream M0: audit, architecture proposal and plan

29 November 2026. Written against `feverdream-design/FEVERDREAM_Design_Spec_v0.1.md` (called "the spec" below).
Status: a proposal. Nothing in sections 4 to 7 is built. No code was changed to write this.

How to read the status words used throughout:

| Word | Means |
|---|---|
| WORKS | Built, and passes an automated check (`make web-test`, 30 checks in Node, or `make test`, 5 simulator scripts) or was exercised by hand in the browser with the sound off. Nothing has been judged by ear. |
| PARTIAL | Built, but short of what the spec asks. The gap is named. |
| DESK ONLY | Works in the browser build and cannot work on the Move as built. |
| ABSENT | Not built. |

## 1. Summary

1. There is one engine, in portable C (`core/`), and it already builds three ways: for the Move, for a headless
   simulator, and as WebAssembly for the browser. That is the right base and nothing below asks for a rewrite of it.
2. The browser version today **hosts** the engine (WebAssembly in the page's audio thread). The spec says the
   browser **controls** an engine running on the Move. There is no network control layer at all: no server on the
   Move, no protocol, no revisions. This is the largest gap.
3. There are two separate ways of changing the project, and neither is a command layer: the Move's control code
   (`core/ctl.c`, 46 direct writes to the model) and the browser shim (`plat/web/web.c`, 77 exported functions, 90
   direct writes). The spec's invariant, that the web and the hardware use the same commands, is not met.
4. Devices are not instances. A track is a fixed C struct with one slot of each kind; devices are addressed by
   position; a parameter lock names only a parameter number of the track's sound. A lock on an effect, a mixer
   value or a named drum pad cannot be expressed.
5. The sound path is hard-wired: sound, then up to four effects, then fader, then three fixed returns. There is no
   routing between tracks, no per-pad routing, no audio tracks, no audio input and no MIDI output.
6. The sequencer is not a device with a contract. STEP and LANES are branches inside `core/seq.c`. The third,
   TUMBLE, runs in the browser's JavaScript, is not saved, and could never run on the Move.
7. The audio thread and the control thread share the model under one mutex. The spec forbids locks on the audio
   thread. The mutex is held while the whole project (935 KB) is copied for each autosave.
8. The Move build was last packaged on 25 November. Everything added since through the browser work (four-effect
   chain, compressor, EQ, lanes, live functions, arrangement) has compiled for the simulator and never run on the
   unit as an instrument. How much of the current engine one Move core can carry was unmeasured when this was
   written; section 11 has the first measurement.

The existing `docs/ARCHITECTURE.md` (draft 6) already asks for most of what the spec asks: device instance ids,
lock-free queues, a module interface, sequencers that write one event stream, a web process with a remote
protocol. The code took shortcuts around it to get a playable browser build quickly. So the proposal below is
mostly "build what both documents already agree on, in an order that keeps the browser build working".

## 2. Repository map

| Path | Lines | What it is | Status |
|---|---|---|---|
| `core/core.h` | 391 | The model, limits and every interface of the core | WORKS |
| `core/model.c` | 578 | Clips, notes, locks, lanes, live functions, arrangement items, presets, undo (12 clip snapshots) | WORKS |
| `core/seq.c` | 647 | Clock (1152 ticks a 16th), bar-quantized launch, per-track playheads, STEP and LANES, arrangement, a 256-event timed queue | WORKS |
| `core/dsp.c` | 739 | SUB synth (8 voices a track), sampler and kit (12 voices), track mix, meters, scopes, sample loading | WORKS |
| `core/synths.c` | 273 | FM, plucked string, drum synth (8 voices a track between them) | WORKS |
| `core/fx.c` | 250 | Inserts (drive, crush, filter, compressor, EQ), returns (delay, reverb, chorus), master | WORKS |
| `core/devices.c` | 523 | A parameter table and pages for each device: stable ids, range, curve, unit, lockable flag, words | WORKS |
| `core/store.c` | 524 | Project as JSON, to a file or to memory; a tolerant reader | WORKS (round trip tested) |
| `core/ctl.c`, `ui.c`, `leds.c`, `icons.c`, `gfx.c`, `say.c` | 3,600 | The Move's own interface: gestures, 128x64 screen, lights, screen-reader words | WORKS in the simulator for the earlier, smaller device model |
| `core/app.c` | 223 | Joins the parts; the mutex; autosave | WORKS, with the lock problem above |
| `plat/move/` | 529 | Standalone Schwung tool: owns the SPI link, one real-time audio thread on core 3, a root helper for real-time priority, a test hook over ssh | Last packaged 25 Nov; not run with the current core |
| `plat/sim/` | 175 | Headless simulator driven by scripts of presses and turns | WORKS |
| `plat/web/web.c` | 742 | The browser shim: 77 `w_...` functions and the demo project | WORKS, DESK ONLY |
| `web/js/main.js` | 2,024 | The page: one canvas, redrawn each frame; session, arrange, browser, device chain, clip editor, mixer, phone layout | WORKS, DESK ONLY |
| `web/js/worklet.js` | 147 | Runs the engine in the page's audio thread; holds TUMBLE | WORKS, DESK ONLY |
| `web/server.mjs`, `build.mjs`, `test.mjs` | 223 | Node static server, Emscripten build, the 30 engine checks | WORKS (development tools, not for the Move) |
| `tests/*.txt` | 5 scripts | Simulator scripts for the Move interface | WORKS |
| `scripts/deploy.sh`, `package.sh`, `unit.sh`, `module/` | | Package and install on the Move through Schwung; start silent or at a given volume | Existed and was used on 24 to 25 Nov |
| `docs/DESIGN.md`, `ARCHITECTURE.md`, `WEB.md`, `design/` | | The Move interface design (1,713 lines), the earlier architecture, the browser notes, the design site | DESIGN.md is current for the hardware; ARCHITECTURE.md says "nothing is built" and is out of date |

Git: one repository, public remote. Almost all of the above is **untracked**: only the design documents are
committed. A structural change with no commit to return to is a risk in itself (section 8).

How the Move is taken over and given back (spec 12, "audit current takeover"): Feverdream is a Schwung standalone
tool. Schwung's `launch-standalone.sh` stops Ableton's software, runs `module/standalone`, and starts Ableton's
software again when the process exits. Feverdream opens the SPI device exclusively, so it cannot run beside Move.
It changes no boot or system file. The only privileged piece is `feverdream-heal`, a setuid helper that gives one
named thread of one named process real-time priority and does nothing else. Recovery is: leave from Setup, or kill
the process over ssh, or power-cycle; in each case the stock software returns. The power-loss path has not been
tested.

## 3. What exists against the spec

| Spec | Requirement | Status | Detail |
|---|---|---|---|
| 2 | Eight tracks | WORKS on the desk | `FD_NT 8`. On the Move: unmeasured |
| 2, 4 | Track types incl. audio and MIDI | PARTIAL | Synth, sampler, kit. No audio track, no external MIDI track |
| 2, 4 | Chain of enabled, swappable devices | PARTIAL | Fold, swap, power, reorder work in the page. Underneath it is fixed slots, not instances |
| 4 | Device contract: type id, version, ports, instance id, typed parameters, cost | PARTIAL | Parameter tables are good and reusable. No type id, version, ports, instance id, cost, or module functions |
| 6.1 | 16 pages x 16 steps | WORKS | 256 steps, 768 notes and 256 locks a clip (96 until section 154) |
| 6.1 | Notes, length, velocity, ratchet, micro timing, slide | WORKS | Notes are events on steps with a micro offset |
| 6.1 | Conditions, chance | WORKS | 44 conditions (ratios, fill, previous, neighbour, first) and a percent |
| 6.1 | Directions, per-clip rate | WORKS | Forward, reverse, pendulum, random; 8 rates and a triplet feel |
| 6.1 | Step maths (jump, skip, repeat, branch) | PARTIAL | Ten step functions with an amount. A loop guard of 64 steps a block exists. No conditional branch |
| 6.1 | Creation tools (Euclid, rotate, randomize ...) | PARTIAL | Euclid exists for lanes only; clip double and clear. Rotate, shift, reverse, invert, density are absent |
| 6.2 | Drum lanes with own length, rate, direction | PARTIAL | Works and stays in phase. Chance and ratchet are shared by step number; conditions, functions and micro timing are not followed on a lane with its own playhead. Length goes to 64, the spec says 16 |
| 6.3 | Physics sequencer | DESK ONLY | TUMBLE is JavaScript in the page. Not saved, not deterministic, not in the engine |
| 6.4 | Sequencer host lifecycle | ABSENT | No contract; see section 4.5 |
| 7 | One shared lock system on any device parameter | PARTIAL | A lock is `{step, parameter number, value}` and reaches only the track's sound. No device or pad in the address |
| 7 | Precedence, slide, copy and paste of locks | PARTIAL | Locks are absolute and per voice. Step copy carries them on the Move side. No stated precedence |
| 8 | Drum Rack, 16 pads, sampler or synth each | PARTIAL | Works as a device with a pad grid. One bank. No choke groups, pad mute or solo, or velocity curve |
| 8 | Per-pad routing to insert entry points and sends | ABSENT | Every pad enters before the first effect and shares the track's sends |
| 9 | Typed routing, two returns, matrix view | ABSENT | Fixed path. Three fixed returns, not two swappable ones |
| 10 | Tier A instruments | PARTIAL | Drum sampler, drum synth, sampler, drum rack exist. No MIDI output device, no loop player |
| 10 | Initial effects | PARTIAL | Filter, EQ, drive, crush, compressor, chorus, delay, reverb exist. No pulse gate. Delay, reverb and chorus exist only as returns |
| 11 | Web layout | WORKS, DESK ONLY | Session, arrange, browser, devices, clip editor, mixer, resizable. No routing view |
| 11 | Per-sequencer clip editors | PARTIAL | Step grid and piano roll, lane editor, and the Tumble picture all exist, switched by `if`, not by a registry |
| 12 | Engine on the Move at 44.1 kHz | PARTIAL | The host exists (blocks of 128 frames, 2.9 ms). Current core not run on it |
| 12 | Web served from the Move, control API | ABSENT | |
| 12 | Hardware modes | PARTIAL | Note and Session modes, a four-device chain, step edit, locks, mixer, in the simulator |
| 13 | Real-time safety | PARTIAL | No allocation or file access on the audio thread. One mutex shared with control |
| 13 | Resource meter and limits | PARTIAL | The page shows CPU of the browser's audio thread and a voice count. No budget, no refusal |
| 14 | Versioned project, schema migration, unknown-device preservation | PARTIAL | One version number. Unknown fields are dropped, not kept. No ids. Loaded sample files are not in the project |
| 14 | Commands, revisions, snapshots, deltas, reconnect | ABSENT | The page polls a 176-number state block and several byte tables 30 times a second |

## 4. Conflicts

**Between the code and the spec**

1. *Where the engine runs.* Covered in the summary. Resolved by section 5.1.
2. *Sequencing in browser JavaScript* (TUMBLE). Breaks the spec's critical invariant. Resolved by 5.5.
3. *Three returns* (delay, reverb, chorus) against the spec's confirmed two. Decision 3 in section 6.
4. *Four insert slots* against the spec's proposed two for the Move. Not a real conflict: make it a profile number.
5. *One clip payload shared by STEP and LANES* against "each sequencer owns its clip data". Decision 5.
6. *Hidden state in the shim.* `w_lockstep` sets "the step being locked" as a global that later `w_set` calls
   depend on, and `w_mark` sets "the clip to snapshot". With two clients (web and hardware) these would collide.
   Commands must carry everything they need.
7. *The look.* The spec proposes a background colour for each zone (violet browser, amber clip editor, teal
   devices). The page was restyled yesterday to your navy and neon reference. The spec marks its colours as
   adjustable, so I have left the page alone. Decision 6.

**Between the existing documents and the spec**

1. `ARCHITECTURE.md` section 12 builds the hardware interface first and the web last. The spec reverses that. The
   spec wins; the hardware interface that exists is kept compiling and tested but gets no new features until M6.
2. `ARCHITECTURE.md` has seven track types and Lua-scripted sequencers. The spec has three track classes and does
   not mention scripting. Neither blocks the other; scripting stays a later option the sequencer contract allows.
3. `ARCHITECTURE.md` puts conditions and chance on the note; the code and the spec put them on the step (trig).
   The code stays as it is.

**Inside the code**

1. `ctl.c` and `web.c` each implement the same edits (toggle a note, set a lock, launch) separately, with separate
   undo handling. They will drift. Resolved by 5.2.
2. The device ids are not contiguous (effects 3 and 4 were appended as ids 10 and 11), with macros to convert.
   Goes away with instance ids.

## 5. Proposed architecture

```
   browser page            Move surface             test scripts
   (web/js)                (core/ctl.c)             (sim, Node)
       |                        |                        |
       | commands               | commands               | commands
       v                        v                        v
  +-----------------------------------------------------------------+
  | transport: in-page (WASM)  |  WebSocket  |  direct call          |
  +-----------------------------------------------------------------+
  | core/cmd      the only code that changes the project; undo;     |
  |               words for the screen reader; revision counter      |
  +-----------------------------------------------------------------+
  | core/model    project, tracks, clips, device instances, routes   |
  | core/registry device types: parameters, ports, cost, functions   |
  +-----------------------------------------------------------------+
  |        plan: compiled off the audio thread, swapped at a block   |
  +---------------------------+-------------------------------------+
  | sequencer host            | graph: sources, inserts, pads,       |
  | devices emit timed events | buses, master                        |
  +---------------------------+-------------------------------------+
  | plat/move (SPI, real time)   plat/web (WASM)   plat/sim (desk)   |
  +-----------------------------------------------------------------+
```

### 5.1 One protocol, two transports

The page talks to an `Engine` object with three operations: send a command, receive state, receive telemetry.
Behind it is one of two transports carrying **the same bytes**:

| Transport | Engine runs | Use |
|---|---|---|
| WebSocket to `feverdream-host` | on the Move (or a headless desk host) | the product |
| Messages to the page's audio thread | in the browser, as WebAssembly | the desk harness the spec's section 3 allows; always labelled on screen as "ENGINE: THIS BROWSER" |

Keeping the in-browser engine is the main way this plan preserves working functionality: every later milestone
can be developed and tested on the desk, in Node, without the unit, and the page stays usable with no Move at all.
The cost is discipline: no feature may exist in one transport only.

Messages from the engine:

| Message | Carries | Rate |
|---|---|---|
| `hello` | protocol version, the command table, the device catalog (every type's parameters, pages, ports, cost class, editor id), limits of this profile | once |
| `snapshot` | the whole project in the project file's own format, and its revision | on connect, on load, on a revision gap |
| `delta` | one changed object (a clip, a device instance, a track's mix, a route) in the same format, with the new revision | per command |
| `ack` | the sender's sequence number, the revision, or an error with words | per command |
| `telemetry` | binary: transport position, each track's playhead, meter and queued clip, live values of the device in focus, load and voice counts; scopes and waveforms on subscription | 20 to 30 a second |

The page keeps no state of its own that matters: on reconnect it sends its last revision and gets a snapshot if it
is behind. Two clients need no merging: the engine applies commands in the order they arrive and tells everyone.

*Why object-sized deltas and not field-sized ones:* a clip is at most 7 KB, edits arrive at human speed, and
re-sending the object reuses the project writer that already exists. Knob drags are the exception: they are
coalesced by the sender and answered with a single value.

### 5.2 The command layer

A command is one fixed record, the same in C, in WebAssembly and on the wire:

```c
typedef struct {
    uint16_t op;        /* from core/cmd.def: a stable number, never reused */
    uint16_t flags;     /* starts or ends a gesture (undo grouping); may be coalesced */
    uint32_t seq;       /* the sender's count, echoed in the ack */
    uint32_t target;    /* an object id: track, clip, device instance, pad, route */
    int32_t  a, b, c;   /* step, pitch, parameter id, index */
    float    v;
} fd_cmd;               /* a few ops carry a blob after it: a name, a project, a sample */
```

`core/cmd.def` is one table (name, argument meanings, undo scope, words). From it come the C dispatcher, the
table sent in `hello`, the JavaScript encoder, and the documentation. `fd_cmd_apply()` becomes the only function
that changes the project. Undo moves inside it, and so do the screen reader's words, which gives every change
words by construction (your rule that every change is spoken).

The 77 `w_...` functions map onto roughly 45 commands. The read-only ones (`w_state`, `w_steps`, `w_roll` ...) are
replaced by snapshot, delta and telemetry.

### 5.3 Ids

Tracks, clips, device instances, pads and routes get a 32-bit id from a counter saved in the project. An id is
given once and never reused. *Why not UUID strings as the spec's sketch suggests:* a fixed-size number can live in
a lock and cross to the audio thread; uniqueness matters only inside one project. The project itself gets a random
64-bit id. Locks, routes and the page's selection all name ids, never positions.

### 5.4 Device registry and instances

```c
typedef struct fd_devtype {
    uint16_t type_id;  uint8_t version, category;     /* SEQ, INSTRUMENT, AUDIO_FX, MIDI_FX, UTILITY */
    const char *name, *say;
    const fd_param *par; int npar;                     /* today's tables, unchanged */
    const fd_page *page; int npage;
    uint8_t ev_in, ev_out, audio_in, audio_out;        /* ports */
    uint8_t cost_class, voices;  uint32_t state_bytes;
    void (*init)(void *st, const float *p);
    void (*event)(void *st, const fd_ev *e, const float *p);
    void (*render)(void *st, const float *p, fd_buf *io, int n);
    void (*reset)(void *st);                           /* bypass, swap: no hanging notes or tails */
    const fd_seqops *seq;                              /* only for sequencers: 5.5 */
    const char *editor;                                /* which clip editor or custom panel the page uses */
} fd_devtype;

typedef struct { uint32_t id; uint16_t type; uint8_t version, enabled; float p[FD_NPAR]; void *state; } fd_inst;
```

A track becomes typed slots holding instance ids: one sequencer, one source, N inserts, the mix. Slots, not a
free graph, are what stop a sequencer landing after an audio effect; the free graph is between tracks (5.6).

This is brought in without rewriting the sound code:

1. First the registry describes the devices that exist and points at today's functions through small adapters.
   Ids, locks, the catalog and the generic page panel can all be built on that.
2. Then each device's per-track static state (`SYN[track]`, `EV[track][voice]`, `INS[track][slot]`) moves into its
   instance's state block, one device at a time, each checked against a recorded render. That is what later lets
   the same device sit on a pad, on a return, or twice on one track.

A lock becomes `{step, instance id, parameter id, value}`. Old projects' locks are pointed at their track's source
on load. A lock whose instance is gone is kept and shown as unresolved, never retargeted.

Proposed precedence, lowest to highest: preset value, hand-set value, (later) automation, (later) modulation, lock.
A lock is absolute. On a per-voice parameter it lasts for the voice it starts, as now. On a shared parameter (an
effect, a send, a mix value) it holds until the track's next trig, which restores the set value unless it carries
its own lock. That is Elektron's rule.

The Drum Rack becomes a container: 16 pads a bank, each pad an instance (drum sampler or drum synth) with level,
pan, choke group, an **entry point** and two send levels. The rack renders its pads into one stereo buffer per
entry point (before insert 1, between, after the last) and adds to the send buses itself. The track's chain mixes
each buffer in at its point. Different pads take different paths through the same effects with no extra effect
instances, which is what the spec asks for first.

### 5.5 Sequencer contract

```c
typedef struct fd_seqops {
    uint16_t clip_schema;  uint32_t clip_bytes, run_bytes;
    void (*clip_init)(void *clip);
    void (*launch)(void *run, const void *clip, const fd_seqctx *x);         /* reset rules, seed */
    void (*advance)(void *run, const void *clip, const fd_seqctx *x,
                    int64_t t0, int64_t t1, fd_evsink *out);                 /* events with ticks in [t0, t1) */
    int  (*edit)(void *clip, const fd_cmd *c);                               /* its own clip commands */
    void (*save)(const void *clip, fd_writer *w);
    int  (*load)(void *clip, fd_reader *r, int version);
    int  (*convert)(uint16_t from_schema, const void *from, void *to, char *lost, int cap);   /* optional */
    void (*view)(const void *run, const void *clip, fd_view *v);             /* playheads for the editor */
} fd_seqops;
```

An event is `{tick, kind, instance id, a, b, value, length, flags}`: note on, note off, pad trigger, parameter,
and a bounded set of transport actions. The queue and its `push()` in `seq.c` are already nearly this. The **host**
owns note-offs: it records every note it delivered and ends them on stop, launch, mute, bypass and swap, so a
sequencer cannot leave a note hanging whatever it does. The host also caps events per block per track.

A clip becomes a common header (id, name, colour, launch settings, seed) and a payload tagged with a schema id.
When a track's sequencer is swapped, payloads of other schemas stay in the clip, parked. Unknown schemas from a
newer file are kept as opaque text and written back unchanged.

- **STEP** is today's `do_step` and `sched` moved behind `advance`, unchanged in behaviour.
- **LANES** is today's `lanes_run`, extended so a lane with its own playhead has its own conditions and chance.
- **TUMBLE** is ported from JavaScript to C (about 40 lines of physics) with a seed and a fixed time step. It is
  the first non-step device and the proof that the contract does not assume steps. Twelve bodies cost almost
  nothing, so it runs inside `advance`; the contract also allows a sequencer to be filled ahead of time from
  another thread for heavier simulations later.

### 5.6 Routing

Every track has four ports: events in, events out (after its sequencer), audio in, audio out. The project has
ports for the master, Send A, Send B, and later audio input and MIDI out. A route is
`{id, source port, destination port, gain, tap (pre or post fader)}`. Adding a route is a command that is refused,
with words, if the types differ or it would close a loop. The valid graph is compiled on the control thread into a
**plan**: the order to render tracks in, which buffers feed which, which instance pointers to call. The audio
thread picks up a new plan at a block boundary and hands the old one back to be freed.

The returns become two buses, each with one effect slot from the registry, so delay, reverb and chorus turn into
ordinary effects that can also be inserts.

### 5.7 Threads

Proposed in two stages, because the second is only worth doing once the plan (5.6) exists:

1. **With M1:** all changes go through `fd_cmd_apply`, still under today's mutex, with the two long holds removed
   (the autosave copy becomes per-object and incremental).
2. **With M3:** the audio thread reads only the plan, instance parameter blocks and immutable clip payloads. An
   edit copies the one clip it touches (7 KB) on the control thread and swaps a pointer; notes and parameter
   changes cross in a bounded queue. The mutex leaves the audio path.

### 5.8 The page

`main.js` stays a canvas drawn every frame; no framework is added. Three seams are cut into it:

1. `engine.js`: the transport of 5.1. The page stops calling `w_...` functions.
2. A panel registry keyed by device type. A type with no custom panel gets a generated one (its pages as rows of
   knobs with its parameter pictures). Today's `drawSub`, `drawFM` and the rest become the custom panels. A new
   device therefore works in the page on the day it exists and gets its own animated picture when one is drawn.
3. An editor registry keyed by the sequencer's `editor` name, inside one shared editor shell.

### 5.9 The Move host

A low-priority thread in `feverdream-host` serves the page's files over HTTP and the protocol over a WebSocket
(a small server written here: no third-party library, so no licence question). It only reads and writes the
command and state queues; it never touches engine memory. The same code runs in a headless desk host
(`plat/sim` plus the socket) so the protocol can be developed without the unit.

## 6. Tradeoffs that need your decision

| # | Decision | Options | My recommendation and why |
|---|---|---|---|
| 1 | The in-browser engine | Keep it as a labelled desk harness / remove it so there is only the Move's | **Keep.** It is the only place most work can be tested without the unit, and the spec allows it. The cost is that every feature must work over both transports |
| 2 | When the Move starts hosting | Right after the protocol (M2a) / after devices and sequencers are restructured | **Right after.** It proves the central invariant early and gives the first real CPU numbers, which decide voice counts and effect limits for everything after. It is also the first step that needs your Move |
| 3 | Returns | Two swappable buses as the spec confirms / keep three fixed | **Two.** The demo is re-voiced. An old project that uses the third send gets its chorus as an insert and a message saying so |
| 4 | Web server on the Move | A thread in the host / a second process as `ARCHITECTURE.md` says | **A thread first.** One binary, one launch contract. Written so that moving it to a process later is mechanical. The cost: a crash in it stops the sound |
| 5 | STEP and LANES clip data | Stay one shared payload / separate payloads with a converter | **Shared.** Swapping between them loses nothing today. Both declare the same schema; other sequencers get their own |
| 6 | The look | Keep yesterday's navy and neon / adopt the spec's zone colours | **Keep**, and make the zone colours design tokens so they can be tried in one place |
| 7 | Wire format | Fixed binary records from one table / JSON commands | **Binary records.** The same bytes in C, WebAssembly and the socket; no JSON parsing between a knob and the engine. The cost: unreadable in the browser's network tab, so the page gets a command log |

## 7. Foundational changes, most important first

1. **A command layer with revisions** (5.2). Everything else hangs from it: the network, two clients, undo, the
   hardware port.
2. **Ids and device instances** (5.3, 5.4). Without them locks, routing and the catalog cannot be right.
3. **The engine hosted on the Move behind the protocol** (5.1, 5.9), with measurement built in.
4. **The sequencer contract and TUMBLE in the engine** (5.5).
5. **Pad routing, two buses, the routing graph and the plan** (5.4, 5.6).
6. **The mutex off the audio thread** (5.7).
7. **Project format 2**: ids, instances with type and version, parameters by id, payloads by schema, an asset
   table, unknown data preserved. Format 1 stays readable for ever through one migration function.

## 8. Plan

Numbered after the spec's milestones. Complexity is relative size (S, M, L), not a promise of time. Every
milestone keeps `make test` and `make web-test` passing and the page usable.

| Step | Builds | Depends on | Size |
|---|---|---|---|
| M0b | Safety net: commit the tree; a recorded-render check; a block-time benchmark | your go-ahead to commit | S |
| M1 | Commands, revisions, snapshot, delta, telemetry, `engine.js`; the page off the `w_...` calls | M0b | L |
| M2a | The protocol over a socket: desk host, then the Move serving the page | M1; your Move | M |
| M2b | Registry, instance ids, locks on any parameter, generated panels, project format 2 | M1 | L |
| M2c | Sequencer contract; STEP and LANES behind it; TUMBLE in C; step tools (Euclid, rotate, shift, reverse, invert, density) | M2b | L |
| M3a | Drum Rack as a container: pad instances, choke, entry points, pad sends | M2b | M |
| M3b | Two buses, typed routes, validation, the plan, routing matrix in the page; mutex off the audio thread | M2b, M3a | L |
| M4 | Audio tracks and a loop player, audio input, MIDI out track, pulse gate, delay and reverb as inserts, presets and kits as files, samples in the project | M3b | L |
| M5 | Resource manager and meter, voice budget, stress and power-loss tests, a larger generative sequencer | M2a, M3b | M |
| M6 | The Move's interface on commands and the registry: modes, pages from the catalog, pad banks | all above | L |

**M0b. Safety net.**
Acceptance: the tree is committed. `make golden` renders the demo for 16 bars and compares it with a stored
recording within a small tolerance; it fails when I deliberately change a filter coefficient. `fd-bench` renders
fixed worst-case sessions offline and prints the median, 99th percentile and longest block time.
Hardware: `fd-bench` is built for the Move too and run over ssh, so there is a CPU figure before anything changes.

**M1. Commands and state.**
Acceptance: (1) the 30 web checks pass, rewritten to send commands; (2) a recorded command log replayed into a
fresh engine produces a byte-identical project file; (3) discarding all page state and rebuilding it from a
snapshot shows the same screen; (4) two clients on one engine see each other's edits; (5) the recorded render is
unchanged; (6) no command depends on an earlier command's hidden state.
Hardware: the snapshot and delta writers run on the control thread only. Telemetry is a fixed-size block filled on
the audio thread with no allocation. The autosave no longer copies 935 KB under the lock.

**M2a. The Move hosts.**
Acceptance (spec tests 1 and 8): the page served from the Move plays the demo through the Move's output; closing
the browser changes nothing; reopening shows the true state; with Wi-Fi off the Move keeps playing. A banner names
which engine the page is connected to.
Hardware: the server thread is kept off core 3. Measured and written down: late blocks over 30 minutes of the
demo, with a client connected, and during a sample upload. Flush-to-zero for tiny floating-point values is set on
the audio thread if it is not already. Open: which ports Schwung uses, and how the page is protected on a LAN
(I propose a pairing code shown on the Move's screen).

**M2b. Instances and locks.**
Acceptance (spec test 3): lock a drum pad's pitch and a filter's cutoff on one step, reorder another effect, save,
reload, and both locks still play. Removing the filter shows its lock as unresolved; undo brings both back. A
device type added to the registry with no page code appears in the browser list and gets a working panel. A
format 1 project loads and renders as before.
Hardware: instance state comes from a fixed pool sized by the profile; nothing is allocated when a device is added
while playing. Each type records a cost class from `fd-bench`.

**M2c. Sequencers.**
Acceptance (spec tests 2, 5, 6): swap STEP to TUMBLE and back with clips intact; kick 16 steps, hat 7 at double
rate and snare 13 at half rate stay correct for 10 minutes of offline render, checked by counting onsets; random
jump patterns and 100% ratchets never exceed the event cap or stall a block; stop, mute, swap and bypass each
leave zero sounding voices. TUMBLE with a fixed seed renders the same twice.
Hardware: a per-track cap on events a block; `advance` for every sequencer is bounded by construction.

**M3a and M3b. Drum Rack routing and the graph.**
Acceptance (spec tests 4, 7): kick before insert 1, snare between, hat after, clap to Send A; an offline render
with a distortion on insert 1 and a filter on insert 2 shows each pad's signal took its own path and nothing is
doubled (checked by nulling against a reference). A MIDI-to-audio route and a loop are refused with a sentence
and the sound carries on. Route changes while playing do not click above a set threshold.
Hardware: the plan swap is one pointer at a block boundary. The number of buffers is fixed by the profile.

**M4, M5, M6** follow the spec's exits. M5 adopts the spec's proposed gate: 99th-percentile block time under 70%
of 2.9 ms and no late blocks in a long run, on the Move, for a named set of sessions.

## 9. Risks

| Risk | Likelihood | Effect | What reduces it |
|---|---|---|---|
| One Move core cannot carry eight tracks of the current engine | Unknown | Limits on voices or effects; or tracks spread over cores | Measure in M0b and M2a, before the device work fixes the limits |
| Nothing is committed | Certain today | A bad refactor cannot be undone | M0b, first |
| Nothing has been heard | Certain today | Sound faults survive every numeric check | You listen at M0b; recorded renders catch later changes, not existing faults |
| The page and the engine drift during the move to commands | Medium | Features that work in one transport only | The Node checks drive the engine only through commands from M1 on |
| Network or server work disturbs the audio thread | Medium | Late blocks when a browser connects or uploads | Server off core 3; measured in M2a; a separate process remains possible |
| Converting static per-track state to instances changes the sound | Medium | Subtle regressions | One device at a time against the recorded render |
| The hardware interface rots while frozen | Medium | M6 is larger than planned | Its five simulator scripts stay in `make test` throughout |
| Schwung or Move firmware changes the SPI or launch contract | Low | The host stops starting | The host is small and follows Schwung's published layout; recovery never depends on Feverdream |

## 10. Open decisions carried from the spec

Left open, not answered here: the number of Drum Rack banks and the 32-pad layout; whether a track may hold two
sequencers; what a sequencer means on an audio track; what happens when a sequencer is swapped while playing (I
propose: at the next bar, with all notes ended); polyphony and voice priorities; pre or post fader as the send
default (I propose post); route locks; feedback loops; which third-party DSP to reuse and its licences; Live
import and export; the repository's own licence.

## 11. M0b results: the safety net (29 November 2026)

Built on the branch `engine-rework`, on top of a commit of the whole tree as it stood.

**The recorded-render check.** `make golden` plays three scenes through the engine, by the page's own calls, and
compares each with a recording in `tests/golden`. A scene's recording is its outline: for every 2048 frames, the
level of each side, the peak and the number of zero crossings. A window fails if a level is more than 0.05% off.

| Scene | What it is |
|---|---|
| `demo` | The demo's arrangement: twelve bars, then four of tail |
| `everything` | All eight tracks, every engine, four effects a track, all three sends, locks and ratchets |
| `tail` | `everything` for two bars, then stopped: releases and effect tails |

What was tried against it:

| Change | Result |
|---|---|
| The same code built without optimisation | Passes, identical |
| The same code built by the Move's compiler (gcc, aarch64 Linux) | Passes, at most 0.01% off: one recording serves both |
| Insert filter's top frequency 18000 to 17000 Hz | Fails: 316 of 323 windows of `everything` |
| Insert filter's resonance factor 1.94 to 1.90 | Fails: 197 of 323 windows |
| Delay's tone range 18000 to 16000 Hz | Fails, in `tail` only: 53 of 301 windows |
| Built with `-ffast-math` | Fails (up to 0.56% off). The recording stands for the ordinary build flags |

Its limits: it compares outlines, not samples, so a change that keeps every window's level, peak and crossings
would pass. It does not cover the Move's own interface (`make test` does) or the page. `make golden-wav` writes
the three scenes as WAV files into `build/golden`, which is the quickest way to hear what the engine plays.
`make golden-update` re-records, and is only for a change that was meant to change the sound.

**The block-time benchmark.** `make bench` times every 128-frame block of the same scenes on this machine.
`make bench-move` builds it for the Move and `scripts/bench-move.sh` runs it there. A block lasts 2902
microseconds; the figures are microseconds a block.

On the Move, 29 November, 20 seconds a scene, beside whatever the Move was running at the time (load 3.5 on
four cores; I did not record what it was) and at ordinary priority:

| Scene | Median | 99th percentile | Longest | Median as a share of a block | Blocks over 70% | Over 100% |
|---|---|---|---|---|---|---|
| `demo` | 126 | 757 | 4310 | 4% | 4 of 6546 | 1 |
| `everything` | 747 | 1590 | 2835 | 26% | 50 of 6546 | 0 |
| `tail` | 321 | 1310 | 2427 | 11% | 9 of 4479 | 0 |

On the development Mac the same scenes take 9, 49 and 27 microseconds at the median: the Move is about fifteen
times slower for this code.

How to read it:

- The median is the engine's own cost. The heaviest honest session takes about a quarter of one core.
- The 99th percentile and the longest block include whatever else was running taking the processor away,
  because the benchmark ran beside it at ordinary priority. On the Mac, where nothing competes, the 99th
  percentile is 1.4 times the median and the longest block about twice it; by that ratio the engine's own 99th
  percentile on the Move would be near 1050 microseconds, 36% of a block. That is an estimate, not a measurement.
- So eight tracks with four effects each fit in one core with room to spare, as far as the arithmetic goes. Not
  yet measured: the real host at real-time priority on its own core, with the SPI transfer and the screen. That
  is M2a's job, and it is the figure the 70% gate applies to.
- Asking the processor to flush tiny numbers to zero made no clear difference on the Move; the tail scene costs
  the same either way.

## 12. M1 progress: commands and state (29 November 2026)

On the branch `engine-rework`. `make check` runs every suite named here.

**Done**

| Piece | Where | How it is checked |
|---|---|---|
| The command table: 46 commands, each a 32-byte record with a stable number | `core/cmd.def`, `core/cmd.h` | |
| One function that changes the project, answering with the new revision or a refusal in words | `core/cmd.c` | `make cmd-test` |
| A recorded session of 281 commands replays to the same project, byte for byte | `tools/cmdtest.c` | `make cmd-test` |
| Nothing hidden: every command gives the same result when given again from nothing but the saved project before it | `tools/cmdtest.c` | `make cmd-test` |
| The page, its audio thread, the WAV export and the web checks send commands; the shim's 48 old calls are gone | `web/js/cmds.js`, `plat/web/web.c` | `make web-test`, and by hand in the browser |
| The lock step and the chosen clip ride in the command; names, project files and sounds travel as a command's blob | `web/js/cmds.js` | `make web-test` |
| Undo by gesture: the first change a press or key makes to a clip is that clip's step for undo | `core/cmd.c`, `web/js/cmds.js` | both suites; undo and redo tried in the browser |
| Values are kept inside their range by the command, whoever sent them | `core/cmd.c` | random commands in `make web-test` |
| What changed: each command names the pieces it touched; the engine writes them as a delta in the file's own form | `core/cmd.c`, `core/store.c` | `make web-test` |
| A client's copy of the project kept by deltas alone stays equal to the project over 1500 random commands | `web/js/model.js` | `make web-test`; fails when a command is made to forget what it changed |
| The recorded render is unchanged throughout, and the project file is byte for byte what it was | | `make golden`, and a comparison with the earlier writer |

What the "nothing hidden" check found: loading a project forgot the name of a pad's sound that the engine did not
hold, replacing it with the built-in one. It now keeps the name and plays the built-in sound, which is the
behaviour the design asks for when a file is missing.

**The page holds the project (added the same day)**

The page now keeps its own copy of the project. The audio thread sends it the whole project once, as its file's
text, and after that only the pieces that changed; `web/js/view.js` makes what the drawing code reads (a clip's
steps, notes, trigs, lanes and functions, the clip and scene names, the arrangement, each track's kind, mix and
devices) out of that copy. Nine of the engine's read-back calls are gone from the shim.

Before they were removed, `view.js` was compared with them over 6000 random commands: 8580 comparisons, byte for
byte the same. That comparison found one more thing the engine held outside the project: a clip nothing had been
put in could still be doubled, given a function or a direction, and the project file did not keep it. A command
that changes a clip now marks it as the project's, so it is saved.

Tried in the browser, silently: session, clip editor (lanes and piano roll), arrange view, adding a step,
selecting clips, undo. No console errors.

**Not done**

1. **The chosen track's device values still come from the engine as words** (`w_params`, `w_sound`), about
   thirty times a second, with the sample outline, the scopes and the meters. Meters, scopes and playheads are
   rightly the engine's to send. The device values are the project's, and the page should make them from its
   copy and a catalog of parameter descriptions. That is left for M2b, because M2b changes how a device's values
   are stored (by instance and parameter id), and writing the page's side twice would be waste.
   (Done in M2b: section 14. So is item 3 below.)
2. **Two clients on one engine** cannot be tried until there is a second transport (M2a).
3. **A kit pad's values** are still set on the pad the engine has chosen, because that is the pad whose values the
   page is shown. The command can name the pad; the page will once it holds the project.
4. **The Move's own interface** (`core/ctl.c`) still changes the project directly and does not report what it
   changed. That is M6, with an interim rule for M2a: anything it does marks the whole project as changed.
5. **The words** for each change are still made by the page; the command table has room for them but they are
   not there.

## 13. M2a progress: the engine behind a socket (29 November 2026)

**Done and checked on the desk**

| Piece | Where | How it is checked |
|---|---|---|
| A small HTTP and WebSocket server, one thread, no library | `plat/net/net.c` | `make host-test` |
| The protocol: commands in; the whole project, deltas, refusals and telemetry out; each client shown the track it chose | `plat/net/serve.c` | `make host-test` |
| What a client is shown that is not the project, moved out of the browser shim so any host can serve it | `core/view.c` | every suite |
| A headless engine for a desk, with the server the Move uses | `tools/host.c`, `make host` | `make host-test` |
| The page's side: a port to an engine elsewhere, which the page uses exactly as it uses its own audio thread | `web/js/remote.js` | `make host-test`, and in the browser |
| The page says which engine it is talking to, and holds changes while the engine is out of reach | `web/js/main.js` | in the browser against the desk host |

`make host-test` uses the page's own client code against a running host: two clients see each other's changes as
deltas; a refusal goes only to the one who asked; with every client gone it plays on and shows a new one where it
has got to; a project is saved and opened over the socket; a 240 KB sound travels as one command; rubbish from a
client or a stranger does not stop it.

In the browser, with the page served by the desk host: it starts, says "THE ENGINE IS ON THE DESK HOST", plays
when a clip is launched, shows "LOST" when the host is stopped and refuses changes with a sentence until it is
back.

**Built for the Move, not verified on it**

The same server is wired into the Move's host (`plat/move/plat_move.c`): it serves the page from the module's
`web` folder on port 7730 and reports how busy the sound is. Loading sounds after a whole new project is done by
the control thread, outside the lock. Anything the Move's own controls change marks the whole project as changed,
so clients take it again. It builds and is packaged, and the files were copied to the unit.

It was started on the unit once, at 13:54, and that start was a mistake: another standalone tool
(`remotefm1-host`) was running on the Move, and I had only checked that Feverdream itself was not. Feverdream
opened the SPI device beside it, ran for about a second and left. The other tool kept running. `scripts/deploy.sh`
now refuses to start Feverdream while another tool holds the device.

(Since met, short of hearing it and of Wi-Fi off: section 18.) So none of M2a's acceptance on the unit had been met at that point: playing through the Move's output from a page it
serves, closing and reopening the page, late blocks with a client connected, and Wi-Fi off.

**Open**

- The port has no password. Anyone on the local network who finds it can change the project. The desk host
  listens to this machine only unless `--lan` is given; the Move has to listen to the network to be of any use.
- Tumble cannot be chosen when the engine is elsewhere: it still lives in the browser's audio thread (M2c).
- A project opened over the socket is read inside the lock, which will make a gap in the sound. Opening stops
  playback anyway.

## 14. M2b: devices as instances, and locks that name them (29 November 2026)

Checked on the desk only. Nothing here was run on the Move; its host builds with it.

**Done**

1. **The registry** (`core/devices.c`, the table `TYPES`). One row a kind of device: a type id that is never
   reused, a version, a category, its parameters and pages (today's tables, unchanged), ports, a cost class, how
   many voices it sounds, whether its values can be locked, and the name of the page's picture of it. Twenty kinds:
   two sequencers, five instruments (the drum rack is one, holding pads), two pad devices, six effects, three
   returns, the master and the mix. The sound code was not rewritten: a row points at the tables and the track
   fields that were already there.
2. **Instances** (`core/registry.c`). Every device in a project has an instance id, given once and never again
   in that project (`next_id`). A track keeps its devices' values where it always has; `r_list` and `r_find` give
   a view of each: its id, its kind, where it sits, where its values are. A device that is moved keeps its id.
   Another kind of device in the same place (another instrument, another effect, a pad swapped between sampler
   and drum synth) is another device with a new id.
3. **Locks name a device.** A lock is step, instance id, parameter id, value (`fd_lock`). A note takes the locks
   of its own device only: on a kit, a lock on one pad no longer falls on every pad of the step. An effect's
   values can be locked: a trig's locks hold until the track's next trig, which puts the set values back unless
   it has locks of its own (`x_locks` in `core/fx.c`). A lock whose device is gone is kept, plays nothing, and is
   shown as unresolved.
4. **Commands name a device by its id** (`PARAM_SET`, `PARAM_UNLOCK`, field `d`). The older form, a place on the
   track, still works. A kit pad's value goes to the pad that is named, not the pad the engine last chose.
5. **Undo covers the chain.** Adding, taking out, swapping or moving an effect, changing a track's instrument or
   sequencer are each a step for undo, which brings a device back with the id it had, so its locks mean something
   again.
6. **Project format 2** (`core/store.c`). A track's devices are a list, each with id, role, place, type, version,
   on or off, and values by parameter id. A device of a kind this version does not know is kept as the text it
   was read as and written back unchanged (up to 4 KB a project; past that the opener is told some were lost).
   Format 1 is still read and turned into format 2 on the way in. The file is about half the size it was: a pad's
   values for the kind of device it does not hold are no longer written.
7. **The catalog** (`r_catalog`). The registry as JSON, sent to a client once: in the page's first message from
   its audio thread, and as message 136 over the socket. With it and its own copy of the project the page words
   every device's values itself (`web/js/devices.js`). The engine no longer sends any of that as text: the
   socket's telemetry is a fixed 5.5 KB of numbers, down from that plus eleven texts.
8. **The panel registry** (`PANELS` in `web/js/main.js`). A device's picture is found by the name its type gives.
   A type with no picture gets a plain panel made from the catalog: a knob a value, marked PLAIN PANEL.
9. **A device added with no page code**: TREMOLO, a sixth effect (rate, depth, stereo spread). It is a row in the
   registry and fifteen lines in `core/fx.c`. The page lists it in the browser and in the effect menus, gives it
   the plain panel, and its values can be locked, with nothing written for it in the page.
10. **Cost classes** from `make bench-devices` (`fd-bench --devices --scale 15`): the time one device adds to a
    block on this machine, multiplied by 15 (about what the Move was slower by in section 11), as a share of a
    block. Light is under 0.5%, medium under 2%. FM and the equaliser are medium; every other instrument, pad
    and effect is light. These are estimates of the Move, not measurements on it, and the three returns and the
    master are not yet measured apart from each other.

**Checked** (`make check`: 84 checks, none failing)

- The recorded renders are unchanged (`make golden`), and two more were added: a format 1 project of the
  "everything" scene, and the same with two locks on kit steps. Both files and both recordings were written by
  the build before this one, so the check is that the new build plays an old project as the old build did.
- Spec test 3 (`web/test.mjs`): a drum pad's pitch and a filter's cutoff locked on one step; the filter moved in
  the chain; saved; opened in a fresh engine; the sound is the same, and taking either lock off changes it.
- The filter taken out: its lock is reported unresolved and is still in the file. Undo: the filter is back with
  its id, the lock resolves, the sound is as before. Redo takes it out again.
- The page words 828 values of the 20 kinds of device exactly as the core's own `par_text` does.
- A device of an unknown kind in a file is written back byte for byte, and a new device's id is past it.
- Two clients on one engine: one moves an effect while the other turns that effect's knob by its id; the value
  lands on the right device (`web/host-test.mjs`).
- Adding a device while playing takes no new memory (the engine's memory does not grow).
- In the browser, silently: TREMOLO added from the browser shows its plain panel; a step chosen and its rate knob
  turned shows the lock; the effect deleted leaves a red mark on the step and the words "1 is unresolved: its
  device is gone. Undo brings it back"; undo brings both back. The same page served by the desk host shows the
  project and DESK ON.

**Changed behaviour, on purpose**

- On a kit, a lock belongs to one pad. A format 1 lock, which fell on every pad sounding on its step, becomes one
  lock for each of those pads, so an old project sounds the same.
- Changing a synth track's instrument leaves the locks made for the old one unresolved. Before, they stayed and
  were read as whatever parameter of the new instrument had the same number.
- A pad swapped from drum synth to sampler starts from a sampler's first values. Before, it took up whatever
  sampler values the pad had last held, which were not visible anywhere.
- `PAD_SOURCE` is refused on a track that is not a kit, and a sampler track's sound always goes in its one place.

**Found on the way** (a fault from M1, which only a build with files has, so the desk checks never met it):
`fd_cmd_apply` let go of its "a command is running" flag before it marked the project for saving, so on the Move
and in the simulator every command would have told every client to take the whole project again. Fixed.

**Not done**

- **A device's sound state is still kept by track and place**, not by instance (`SYN[track]`, `INS[track][slot]`).
  That is the second stage of 5.4. Until it is done the same device cannot sit twice on a track or on a pad and a
  return, and moving an effect clears the chain's tails.
- **The Move's own screen** still locks only the sound's values, and shows no effects (M6).
- **Mix values and the returns cannot be locked.** The lock itself could hold them; nothing applies them yet.
- **A lane that runs on its own playhead** applies effect locks by its own step numbers, so two lanes can undo
  each other's. Effect locks on a kit are only dependable when its lanes follow the clip.
- **The sample outline** a client is shown is still of the pad the engine last chose, so two clients looking at
  different pads of one kit see the same outline.
- **Unknown parameters of a known kind** in a file are dropped, not kept. Only whole devices of unknown kinds are.
- **Taking a kit pad's device out or swapping it is not a step for undo.** The chain's undo does not hold pads,
  because a pad's sound file is not the project's to bring back.
- The plain panel is rows of knobs. That is against the rule that every device has its own picture; it is there
  so that a new device can be played with the day it exists, and it says what it is.

## 15. M2c: the sequencer contract, TUMBLE in the engine, the step tools (29 November 2026)

Checked on the desk only. Nothing here was run on the Move; its host builds with it.

**Done**

1. **The contract** (`fd_seqops` in `core/core.h`). A sequencer is a device that turns a clip into notes: three
   functions, `launch`, `advance` and `step`, named in its row of the registry. The host (`core/seq.c`) owns the
   clock, launching, the queue of notes and every note's end. A sequencer only says which notes start, through
   `q_emit`. This is smaller than the sketch in 5.5: a clip's payload is not yet tagged with a schema, and a
   sequencer's editing, saving and loading are still the command layer's and the store's, not its own functions.
2. **STEP and LANES are behind it.** They are the code that was there, called through the contract. The
   recorded renders are unchanged.
3. **TUMBLE is in the engine** (`core/tumble.c`). It was the page's own, in its audio thread, so it was not
   saved and a Move would not have had it. Now:
   - Its shape (sides, spin, gravity, bounce) is its device's four values, saved with the track.
   - Which notes are in the polygon is the clip's, with a seed. A clip holds both its steps and its polygon, so
     swapping a track's sequencer loses neither. Launching a clip on a TUMBLE track drops that clip's notes.
   - It is deterministic: the same clip, shape and seed play the same notes at the same moments.
   - Its picture (the angle and each note's place) goes out with what moves, 50 numbers.
4. **What no sequencer can break** (the host's rules):
   - A track's sequencer starts at most 96 notes in a block (`FD_EVCAP`). Past that, or past the queue of 1024,
     a note is dropped whole and counted (`Q.dropped`): it never starts, so it never hangs.
   - A track that is muted, out-soloed or whose instrument is off starts no notes at all, and the notes it holds
     end when that happens (`q_hush`). The same when its sequencer is swapped or switched off.
   - A call to `advance` is bounded: STEP moves at most 64 steps, a lane 64 of its own, TUMBLE twelve notes
     against eight walls.
5. **The step tools** (`m_tool`, command `STEP_TOOL`): euclid, rotate, shift, reverse, invert, density. With a
   pitch they work on one row of notes (a kit's lane, over the lane's own length when it has one). Without, whole
   steps move, their trigs and locks with them. Each is one step of undo. Density draws from the clip itself, so
   replaying the commands gives the same clip.
6. **The page**: TUMBLE's panel reads the engine's picture and turns its knobs through the device; the old
   Tumble code is gone from the audio thread. An editor registry (`EDITORS` in `web/js/main.js`) finds a
   sequencer's editor by the name its type gives, as panels are found; one with no editor gets the plain panel.
   EDIT has a STEP TOOLS list, which works on the chosen pad's lane on a kit and on the whole clip elsewhere.

**Checked** (`make check`: 108 checks, none failing; the new ones are `make seq-test`, `tools/seqtest.c`)

- Spec test 2: STEP plays its 16 notes in four bars; swapped to TUMBLE the track plays only the polygon's
  notes; swapped back, STEP plays its 16 again. The clips are the same to the byte throughout. Undoing both swaps
  brings back the first sequencer as the same device.
- Spec test 5: a kick lane of 16 steps, a hat of 7 at double rate and a snare of 13 at half rate, for ten minutes
  of offline render: 1200, 5486 and 369 notes started, exactly the numbers their lengths and rates give, and
  every one on its own step's tick.
- Spec test 6: eight tracks at 300 beats a minute and double rate, eight notes a step, each ratcheted eight
  times, a function on every step: the most one track started in a block was 64 (cap 96), 65 notes were
  dropped at the queue, the longest block took 274 microseconds on this Mac, and ten seconds after stop no
  voice sounded. That block time is this machine's; it says the work is bounded, not that the Move keeps up
  with such a clip.
- A track holding a chord, then stopped, muted, out-soloed, its sequencer swapped, or its instrument switched
  off: no voice left and no note started in the six seconds after, each of the five ways. Heard again, it plays
  from its clip's next notes.
- TUMBLE with the same seed twice: the same 162 notes and the same sound, bit for bit. Another seed: different.
- The tools: euclid 5 and 4 in 16; rotate with trigs and locks, and back; reverse twice; invert twice; shift
  losing what passes the end; density thinning and filling; a kit lane of 7 worked over 7.
- Over the socket: one client swaps a track to TUMBLE and drops a note in; its picture reaches that client and
  the note is in the other client's copy of the project.
- In the browser, silently: TUMBLE loaded on a track, three notes dropped in with the keys, the clip launched,
  the polygon turning with the notes in it; STEP TOOLS on the kit rotating the kick's lane.

**Changed behaviour, on purpose**

- **Mute cuts notes.** A muted track used to play on unheard, holding voices. Now its notes end and none starts
  until it is heard again, so unmuting in the middle of a long note gives silence until the next one.
- **TUMBLE plays a clip.** It used to run whenever the transport ran, with the track's clips at rest, and to
  forget its notes when the page closed. Now the notes are a clip's: launch the clip to hear them, stop the
  track to stop them, and they are saved.
- LANES is refused on a track that is not a kit, and an unknown sequencer number is refused.

**Not done**

- **TUMBLE's notes have no velocity, length or place of their own**: a note is a pitch. They are dropped from
  fixed places.
- **Recording into a TUMBLE clip** does nothing; the keys drop notes in instead.
- **The Move's own screen and pads know nothing of TUMBLE or the step tools** (M6).
- **Step tools in the page are a menu.** They act by one step or a fixed amount; there is no dialog for "rotate
  by n" or "density n percent", though the command takes any amount.
- **The clip tab under TUMBLE** shows a line of words, not an editor of its own.
- **A sequencer's own clip commands, saving and view are not behind the contract** (see 1). TUMBLE's are in
  `cmd.c` and `store.c` like everyone else's. A fourth sequencer would need a row, its three functions, and its
  own lines in those two files.
- **The cap and the queue are not tuned on the Move.** 96 and 1024 are sized from the desk storm above.

## 16. M3a: the Drum Rack routes its pads (29 November 2026)

Checked on the desk only. Nothing here was run on the Move; its host builds with it.

**Done**

1. **A pad's routing is a device of its own** (type `DT_PADSTRIP`, role `strip`, one a pad, beside the sampler or
   drum synth the pad holds). Five values: its choke group, where it enters the track's effects, and three sends
   of its own. It has an instance id, is in the catalog, is saved in the project's device list, and is set by
   `PARAM_SET` with that id like any device. Swapping what a pad holds leaves its routing alone.
2. **Entry points** (`d_pad_out` and `d_render` in `core/dsp.c`). A kit's voices are each made by themselves and
   added to the buffer of their pad's entry point. The track's chain runs once and lets each buffer in at its
   place: before the first effect, after the first, and so on; the last place passes every effect. Pads share the
   track's effects with no effect made twice, and no pad is heard twice. The spec names three places because it
   has two effects a track; here a track has up to four, so there are five.
3. **A pad's own sends.** Taken after the pad's level and pan, before any effect, and scaled by the track's
   fader, so pulling the track down or muting it takes its pads' sends with it. The track's own sends still
   carry the whole track as before.
4. **Choke groups**, eight of them. A pad that sounds lets go of the group's other pads within a few
   milliseconds, without a click, whether they hold samples or drum synths.
5. **The page**: beside the pad's device, a PAD ROUTING panel. Its picture is the track's chain with a node
   before each effect and one past the last; the bright node is where the pad comes in. Under it the choke group
   and the pad's three sends. A pad in the rack shows its choke group's number and a mark when it does not take
   the whole chain or sends by itself; the words for each pad say the same.

**Checked** (`make check`: 116 checks, none failing)

- Spec test 4, by nulling (`web/test.mjs`). A drive then a filter on the track; the kick enters before the drive,
  the snare between the two, the hat past both. That render is compared, sample by sample, with the sum of three
  others, each one pad alone through exactly the effects its path should pass: the kick through both, the snare
  through the filter only, the hat through none. They differ by 0.0000 percent of the peak. Against every pad
  through the whole chain the routed render differs by 70 percent, so the check can tell.
- A pad's send: before the first echo the output is the same as without the send; after it, the echoes are
  there. With the track's fader down, nothing comes out at all.
- Choke: 40 ms after the second pad of a group sounds, 0.03 percent of a sampled pad is left and none of a drum
  synth; without the group, more than half is still there. Pads of different groups leave each other alone.
- A pad's routing survives saving and opening. A project saved before pads had routing opens with every pad on
  the whole chain.
- The recorded renders (`make golden`) are unchanged in their arithmetic: see below.
- In the browser, silently: the snare sent in after the drive and put in a choke group, the hat sent past both
  effects with a send of its own; the panel, the rack's marks and the words follow.

**The recorded renders, and a change to how the checks are built**

Moving the kit's voices through `d_pad_out` changed no arithmetic, but it changed where the compiler chose to
fuse a multiply and an add, and one window of one render moved by 0.053 percent, over the 0.05 percent limit.
The check tools are now built with `-ffp-contract=off`, which forbids that fusing, so the same arithmetic gives
the same numbers however the code round it is arranged. Built that way, the code before this change and the code
after it give the same renders to the last digit recorded. The five references were re-recorded from the code
*before* this change, built that way. The Move's build and the page's are not affected.

**Found on the way**: the way out of the engine always bends the sound a little (`1.5x - 0.5x^3` after the
ceiling), even when it is nowhere near the ceiling. So no two loud sounds sum exactly, which is why the nulling
check plays very quietly. Whether that curve should be there below the ceiling is a question about the sound,
not about routing, and is left alone here.

**Not done**

- **Pad mute and solo**, a pad level and pan apart from its instrument's, a velocity curve, a pad's name and
  colour: the spec lists them; a pad's level and pan are still its sampler's or drum synth's own.
- **Send A and B.** There are three returns today, so a pad has three sends. M3b makes it two.
- **Pre-fader pad sends.** A pad's send is after the pad's level, and that is the only choice.
- **Routing cannot be locked on a step**, and changing it is not a step for undo.
- **The Move's own screen and pads** know nothing of any of this (M6).
- **More than sixteen pads**: one bank.
- **A device's sound state is still kept by track and place** (the second stage of 5.4). M3b's graph needs it.

## 17. M3b, first part: two returns, and routes between tracks (29 November 2026)

Checked on the desk only. Nothing here was run on the Move; its host builds with it.

**Done**

1. **Two returns, each holding one effect.** Return A and return B each hold the delay, the reverb or the chorus,
   never the same one twice (`RETURN_SET`; default A the delay, B the reverb). A track and a kit pad each have two
   sends, A and B. The master is as it was.
2. **The chorus is also an ordinary effect** for a track's chain (`IN_CHORUS`: rate, depth, mix), with its own
   picture in the page. A return's chorus and a track's are the same code with their own state.
3. **Project format 3.** A file from when there were three returns is still read. A track's send to the old
   third return becomes a chorus of that track's own, last in its chain, with the return's rate and depth and a mix
   that gives the same loudness. A track with four effects already has no room and loses it; so does a kit pad's
   own third send. The opener is told which happened.
4. **Routes between tracks** (`ROUTE`, between ports: a track's notes in, notes out, sound in, sound out; the
   master).
   - A track's sound goes to the master, or into another track's sound input, before that track's effects. One
     place: making a route moves it, taking it away sends it back to the master. Its sends are as before.
   - A track's notes can also play one other track's instrument. Only its own notes are sent on, so notes cannot
     go round in a ring.
   - Refused, in words: a route between kinds that differ (notes into sound, sound into notes), a track into
     itself, a route to a return, and a sound route that would close a loop, naming the tracks.
5. **The order tracks are made in follows the routes** (`order_make` in `core/dsp.c`): a track before the one it
   feeds. A route changed while playing is let down over 128 samples where it is, moved, and let up again.
   Everything is fixed in size: eight tracks, eight input buffers.
6. **Mute and solo follow routes.** A muted track silences what passes through it. A soloed track is heard
   through the track it feeds, without that track's own notes; soloing a track that others feed lets them be heard.
7. **The page**: a ROUTES tab beside DEVICES and CLIP, a grid with a row a track: where its sound goes, and which
   track's instrument its notes also play. The master view shows return A, return B and the master, each return
   with a swap button. The mixer's rows are A, B and pan, each send named by what its return holds.

**Checked** (`make check`: 125 checks, none failing)

- The recorded renders. Four of the five scenes are unchanged against recordings made by the build before this
  one (the "everything" scene and the format 1 fixtures, each now without sends to the third return, which the
  earlier build was made to play the same way). A new fixture, a format 2 project whose tracks send only to the
  third return, plays through the new build within 0.005 percent of how the earlier build played it: the
  chorus as a track's own effect is the same sound as the chorus return was.
- **The demo's recording was replaced on purpose.** Its keys sent to the chorus and to the reverb. Their chorus
  is now on the track, so the reverb is sent the chorused keys, where before it was sent the plain ones. About
  half its windows changed, by up to 5 percent in level. I have not listened to it.
- Routes (`tools/seqtest.c`): the five refusals and their words; a tone routed into another track comes out at
  that track's fader's level (0.81 of what it was, exactly), silent with that fader down, and as before when the
  route is taken away; the biggest step between samples while a route changes is no bigger than while playing
  steadily; solo and mute through a route; a track with its instrument off playing another track's sampler by
  its notes, with no voice left when the route goes.
- Returns: one swapped for the chorus and back; the same effect in both refused.
- Files (`web/test.mjs`): the third return's sends becoming choruses with the right mix and place; a full chain
  losing its chorus and saying so; routes and what the returns hold saved and opened; a loop and a doubled return
  refused.
- In the browser, silently: the routes grid, a route made, a loop refused with its sentence in the status line,
  notes sent to another track, the two returns and the master.

**Not done: the rest of M3b**

- **The mutex is still on the audio thread.** The plan in 5.6 and 5.7 (the audio thread reading only a compiled
  plan and immutable clips, edits crossing in a queue) is not built. What stands in for the plan is small: the
  audio thread works out the order of eight tracks itself when a route has moved.
- **A device's sound state is still by track and place.** So the two returns cannot hold the same effect, and no
  effect that keeps a long memory (the delay, the reverb) can be put on a track.
- **Routes are two choices a track**, not a free list of edges: one place for its sound, one other track for its
  notes. There is no gain or pre/post choice on a route, no route from a track's sound before its fader, no
  external MIDI or audio in or out, and no note filtering.
- **Changing a route or a return is not a step for undo.**
- **The Move's own screen** knows nothing of routes or returns (M6). Its mix page lists two sends now.

## 18. On the Move: what M2a to M3b do on the unit (30 November 2026, by the Move's clock)

The first time any of this ran on the Move. Feverdream was started there silent (`scripts/deploy.sh --test 0`:
its output at 0 percent), with nothing else holding the surface, and driven over the network with the page's own
client code (`web/move-check.mjs`, `make move-check`). Nobody was at the unit: nothing was heard by ear, and its
pads, screen and lights were not looked at.

**A fault found, and fixed**

The first run froze the Move's Feverdream. A sound sent up from a page is a command; a command is applied under
the engine's lock; putting a sound in a pad (`d_sample_set`, `d_sample_builtin`) takes that lock for itself; the
lock was a plain one, so the second taking never came back. The server's thread stopped there holding it, and the
audio thread and the control thread waited on it for ever. `TERM` could not end it; it was ended outright, and the
Move's own software came back by itself. The Move was frozen for about two minutes, silent.

- Fixed in `core/app.c`: the lock may be taken again by the thread that holds it.
- Why the desk never saw it: the desk host's lock and the core's own were two different things, the core's doing
  nothing. They are one now (`tools/host.c` supplies the core's lock, as the Move's host does), and with the plain
  lock put back the desk check hangs exactly as the Move did. `web/host-test.mjs` now fails after 100 seconds
  instead of hanging.
- What is still wrong there, known: a sound is copied (240 KB) while the lock is held, so the audio thread can be
  kept waiting for that long. No late transfer came of it in these runs. Taking the lock off the audio thread is
  the unbuilt part of M3b.

**Checked on the unit, after the fix** (all eleven checks of `web/move-check.mjs`)

- The Move serves the page and says who it is: `GET /engine` answers `"host":"move"`. The page in the browser
  says THE ENGINE IS ON THE MOVE and shows MOVE ON and the Move's own project.
- The project arrives whole (format 3; the project saved on the unit was format 1 and was taken in as it
  opened), with the catalog of 23 kinds of device.
- A change made from the desk reaches the Move and comes back as a delta; a refusal comes back in words.
- A scene launched from the desk plays on the Move: the unit's own state says playing, with level on its own
  output (before the test's 0 percent) and voices sounding. This is M2a's "the page served from the Move plays
  through the Move's output", short of anyone hearing it.
- What moves arrives 32 times a second.
- The newer commands all take on the unit: a lock on an effect, a pad's routing, a route between tracks, TUMBLE,
  a step tool.
- With the page closed the Move plays on (it said so itself, with no page open), and a new page is shown the
  bar it has got to and the same project.
- A 240 KB sound goes up as one command.
- Stopped from the desk, no voice is left sounding.

**Measured on the unit**

- Late transfers: none in 180 seconds of playing the demo's second scene with a page connected and through the
  upload. None in the 84 minutes the second run stayed up (most of it idle, no page connected). One, at start-up,
  in the first run. The 30 minutes of playing with a client that section 9 asks for was not done.
- The audio thread's own load, as the host measures it: 4 to 5 percent of a block, playing the demo.
- `fd-bench` on the unit, beside the Move's own software (load average 2.5):

  | Scene | Median | 99th percentile | Longest | Over a block |
  |---|---|---|---|---|
  | demo | 112 us | 503 us (17%) | 743 us | 0 |
  | everything | 770 us | 1409 us (49%) | 2963 us | 1 of 3790 |
  | tail | 284 us | 1231 us (42%) | 1802 us | 0 |

  With tiny numbers flushed to zero the longest block of "everything" was 1658 us and none ran over. Against
  section 11 (median 747, 99th percentile 1590) the heaviest scene costs the same as before the registry,
  instances, routing and the rack were built.
- What one device costs, on the unit (`fd-bench --devices`), which is where the registry's cost classes now come
  from. In microseconds a block: the drum synth 16.5 and the drive 16.6 (medium, both for their `tanh`); FM 13.0
  a voice, the chorus 12.9, the equaliser 8.4, the compressor 7.2, the tremolo 6.2, the sub synth 5.8 a voice, the
  filter 5.4, the sampler 5.4, the string 5.0, a drum sampler 3.0, the crusher 1.5. An empty project costs 68.5:
  the two returns and the master. The desk figures times fifteen had the drive and the drum synth too cheap.

**Not checked on the unit**

- **By ear.** Every run was silent.
- **With Wi-Fi off.** It cannot be tried from the other end of the Wi-Fi.
- **The Move's own pads, screen and lights** with any of the new work, and a page and the pads changing the
  project at once.
- **Thirty minutes of playing** with a client connected.
- **Starting it from the Move's Tools menu**: it was started over ssh, through the same launcher.

**Left on the Move**: the build of this commit, in its module folder. Started from the Tools menu it serves the
page on port 7730 to the local network with no password. The project saved there is the one from before the
checks (the checks' own was replaced by the copy kept first).

## 19. The server off the audio thread's lock: the crossing (30 November 2026, by the Move's clock)

The rest of M3b's threads work, in part. Checked on the desk and on the Move.

**What changed**

Before, three threads took one lock: the one that makes the sound, the Move's own control thread, and the server.
The server held it to apply a command, to copy the whole project, to write a delta's text and to read what moves.
Section 18's freeze was that lock taken twice.

Now the server takes no lock the audio thread takes and never touches the engine. It hands the audio thread
**jobs** (`core/cross.h`, `core/cross.c`), and the audio thread does the jobs waiting, in order, before it makes
each block (`fd_cross_run`):

- **A command.** Whatever of it takes time or memory is done by the server first (`fd_cmd_prepare`): a project's
  text is parsed into a project of its own, a sound's memory is taken and filled. The audio thread only makes the
  change (`fd_cmd_apply2`). A sound that a pad no longer holds is put by and freed later, off the audio thread.
- **A copy.** The server keeps its own copy of the project. Thirty times a second a job copies into it the pieces
  that changed since the last one, and says which. The text for clients (the whole project, a delta, a saved file)
  is written by the server, from its copy.
- **What moves.** The audio thread fills a block of numbers for each client (`w_tele`). No other thread looks at
  the sequencer, the meters or a sound's memory.

What the audio thread does for jobs in one block is bounded: 16 commands, 64 KB copied, 4 blocks of numbers. A
long copy carries on over the next blocks and what is behind it waits, so a copy is always of one moment.
Commands cross without waiting for each one's answer; a refusal is sent to its client when it comes back.

`fd_cmd_apply`, for where one thread does everything (the page's audio thread, the checks), is the same three
steps in a row: there is one path, not two.

**What did not change: the Move's own control thread.** The pads, the screen and the lights (`ctl.c`, `ui.c`)
still read and change the engine directly, under the old lock, which the audio thread still takes with them. That
goes when the Move's interface works by commands (M6). So on the Move the audio thread now shares a lock with one
other thread, not two, and that one holds it only for short, fixed work.

**Checked on the desk** (`make check`: 128 checks, none failing)

- All the socket checks as before.
- Six hundred changes sent at once all arrive, in order.
- The desk host's audio thread made to stop for three seconds: the server goes on answering (5 ms for a
  request), and what was asked of the engine meanwhile is done when it comes back.
- The desk host counts every taking of the engine's lock by a thread that is not the audio thread: none.

**Checked on the Move** (`make move-check`: 13 checks, none failing; silent, nobody at the unit)

- Everything of section 18 again, through the crossing.
- Six hundred changes at once, then the project saved from the unit and opened on it again, while it plays.
- **No late transfer** in any run: 91 seconds and 46 seconds of playing with a page connected, through a 240 KB
  upload, the flood and the project opened.
- **The longest the audio thread spent on the server's jobs before any one block: 1081 microseconds**, of a
  block's 2902. That was a whole project being replaced (the demo loaded, or a file opened): a megabyte set or
  copied in one go, by a command that stops the sound anyway. Everything else stayed far under it.

**Not done**

- The Move's control thread, as above.
- **A whole project replaced still costs about a millisecond in one block.** It could be spread over several.
- **The plan** of 5.6 (a compiled order of work the audio thread only reads) and clips as things that are swapped
  whole rather than edited in place: not built. The audio thread still owns and edits the one project.
- **Taking a sound in while the queue is full**, or with the audio thread stopped, is refused with "The engine is
  not answering"; a project being opened waits three seconds, then says it could not.
- **By ear, and with Wi-Fi off**: still not checked on the unit.

## 20. M4, first part: audio tracks, LOOP, and the pulse gate (29 November 2026)

M4's row in section 8 is large. This is the part of it that needed nothing the engine does not have yet: a fourth
kind of track whose clips are sound, a player for them, a way to turn a track into another kind, and one new
effect. What M4 still owes is listed at the end.

**An audio track** (`TY_AUDIO`). It has no notes and no sequencer device. Its chain is one source device, LOOP,
then the same effects, mix, sends and routes as any track. It holds sixteen sounds, in the same sixteen places a
kit's pads use, loaded and kept the same way. A clip of an audio track names one of those places and a stretch of
the sound between two points; the clip's length in steps is how long that stretch lasts.

**LOOP** (`core/dsp.c`, device type 24) plays the launched clip in one of three ways:

| MODE | What it does | Its pitch |
|---|---|---|
| REPITCH | The stretch lasts exactly the clip's length, whatever the tempo | follows the tempo |
| SLICE | The stretch is cut on a grid (1/4 to 1/32); each piece starts on its beat at the sound's own speed | its own, moved by PITCH |
| FREE | The stretch starts with the clip and runs at its own speed, once each time round | its own, moved by PITCH |

There is no time-stretch that keeps both tempo and pitch on sustained sound: the spec asks for that only "once
benchmarked", and it is not built. SLICE is the cheap answer for drums and anything percussive.

**How it stays in time.** LOOP keeps no clock of its own. Before each stretch of 32 frames the host tells it where
the clock will be at the stretch's end, counted from the clip's launch, in ticks and the fraction of a tick
(`d_loop_drive`). REPITCH works out where in the sound that is and bends its speed by a hair to land there; SLICE
and FREE start a reading head at the frame their beat falls on. So a tempo change, an hour of playing or a
relaunch cannot leave it out of step, and a muted or switched-off audio track costs nothing and comes back in at
the clock's place.

**Seams and clicks.** Two heads read at once at most: the one that plays and the one before it on its way down
(2 ms down, a third of a millisecond up, so a drum's front is kept). At the end of a REPITCH stretch there are
three cases, chosen when the head starts:

1. The sound goes on past the stretch: the old head reads on into it while it goes down under the new one.
2. Nothing lies past it and the end meets the start (a loop cut to loop): the head goes round untouched. No fade,
   no dip.
3. Nothing lies past it and the two do not meet: the head is let down over its last 64 frames, so there is no
   click, at the cost of a dip a millisecond and a half long.

**A track's kind** is now a command (`TRACK_TYPE`). The track keeps its clips, effects, mix and routes; its
sequencer and its sound are new devices with new ids; a kit or a sampler gets the starter sounds. It cannot be
undone, and it empties the undo journal, because the journal's steps name the devices the track had. The page asks
once more before doing it. The Move's own type list goes through the same function.

**The pulse gate** (GATE, device type 39): the sound is let through in pulses in time with the clock. RATE (1/4
to 1/32, with triplets), DEPTH, WIDTH, SMOOTH; all four can be locked on a step. It reads the clock each stretch,
so it cannot drift either.

**The project file** stays format 3, with additions an older reader skips: a track of type 3 has `sounds`, its
sixteen places' paths; a clip that holds sound has `au`: `[place + 1, start, end]`.

**Commands added**: `TRACK_TYPE` 47, `AUDIO_CLIP` 59. `PAD_SAMPLE` and `PAD_BUILTIN` put a sound into an audio
track's place. How long a clip should be for its sound is worked out by the client, which then sends `CLIP_LEN`:
the engine's command does not look at the sound, so that a command still depends on nothing but the project.

**The page.** EDIT > KIND OF TRACK, or the kind icon in a track's header where there is room. LOOP has a picture
of its own: the clip's sound, the stretch lit, a tick where each slice begins, a white line where it is reading;
drag the left half for the start, the right for the end. In REPITCH it says how many semitones the sound is being
moved. The CLIP tab shows the same picture large, with the length (halve, double, FIT) and the beats under it. A
sound file dropped on the page while an audio track is chosen goes into the chosen clip, and the clip is made the
whole bars nearest the sound's length. GATE's picture is one quarter note of its pulses, dragged on for width and
depth, with a bar for what it lets through now. Everything has words in the status line.

**Tradeoffs taken, and why**

- *Sounds live in the track's sixteen places, not in a pool of the project's.* Nothing new had to be built for
  loading, keeping or sending a sound, and it works on the Move as it is. The cost: sixteen sounds a track, a
  sound used on two tracks is held twice, and a clip cannot be copied to another audio track with its sound. A
  project-wide pool belongs with "samples in the project", below.
- *The whole sound is in memory, one channel, at most a minute.* The same limits the sampler has. Stereo sounds
  and reading long sound from the card are not built.
- *How LOOP plays is the track's, not the clip's.* MODE, GRID, PITCH, LENGTH, REVERSE and LEVEL are LOOP's own
  values, so they get knobs, words and the catalog for nothing. Live keeps them with the clip. A drum loop and a
  one-shot want different modes, so they want different tracks for now.
- *SLICE cuts on the grid, not where the sound's own hits are.* Good for loops cut to the bar; a loose recording
  needs its hits found, which is not built.

**Checked on the desk** (`make check`: 164 checks, none failing)

- `make audio-test`, new, 28 checks, each measured on what came out: REPITCH at the sound's own tempo gives a
  wave every 100.000 frames where it was recorded at 100, and at 90 beats a minute one every 133.333; ten minutes
  at 133.7 then a change to 71.3 leaves LOOP 0.00 frames from the clock; a loop cut to loop crosses its seam
  with no step and no dip; one that is not is crossed with a largest step of 0.076 of the level, where a straight cut would be 1.84; SLICE
  keeps the pitch at another tempo and starts every piece within 3 frames of its beat; FREE plays once and
  waits; the stretch's two points; stopping, launching, muting and switching off without a click; scenes; the
  file; a track's kind; the gate's 64 pulses in 8 seconds, each within 75 frames of its 16th (measured with a
  100-frame rule), and its following a tempo change.
- A fault put in on purpose (the sound's own speed off by 0.4 percent) fails both `audio-test` and `golden`.
- `make golden` has a seventh scene, `audio`: three audio tracks, one in each mode, with a gate, a reverse and a
  send. The six older recordings are untouched and still match.
- `make cmd-test`: the session reaches the two new commands; replay is still byte for byte, and no command leans
  on anything outside the project.
- `make web-test`: by the page's own command table and its own copy of the project.
- `fd-bench --devices`, on this machine scaled to about the Move's speed: LOOP in SLICE at 1/32 costs 0.19
  percent of a block a track, GATE 0.24 percent: both light.
- **In the browser**, silent, with nothing kept: a track made an audio track, a built-in sound and a made-up
  four-second WAV put into a clip ("LOADED TEST LOOP INTO CLIP 1: 4.00 SECONDS, 2 BARS."), launched, shown in
  the devices and in the clip tab, SLICE chosen, a GATE added. No error in the console.

**Found on the way**: a scene, and the first press of play, took a clip with sound and no notes for an empty one
and would not start it (`m_clip_empty`). The recorded scene found it; fixed, and checked.

**Checked on the Move** (30 November 2026 by the Move's clock; silent, nobody at the unit, its own software
stopped for two and a half minutes and running again after; its saved project put back, byte for byte)

- `make move-check`: 16 checks, none failing. The three new ones: a track made an audio track from a page, a
  350 KB sound sent up into it, a clip playing it in SLICE through a GATE; LOOP read from 0.00 to 0.97 of the
  2.00 s sound, the gate went from 0.00 to 1.00, the track had level and the unit counted its voice.
- **No late transfer** in 141 seconds, through both uploads, the flood and the project opened. The longest the
  audio thread spent on the server's jobs before one block: 1098 microseconds, as before (a whole project
  replaced).
- `fd-bench --devices` on the unit, beside the Move's own software: LOOP 5.0 microseconds a track (0.17 percent
  of a block), GATE 2.2 (0.07 percent). Both light, as the registry says.
- `fd-bench audio` there (the recorded scene, three audio tracks): a block takes 86 microseconds at the middle,
  466 at the 99th percentile, 1011 at the longest, of 2902. The heaviest scene is where it was: 777 and 1401.
- The Move's own controls on the audio track, pressed through the test hook: chosen with Shift and a track
  button, pads, steps, a knob, the wheel, play and stop. Nothing broke; its screen shows LOOP's six values with
  their pictures; pads make no sound. **One wart:** a step button still writes a note into an audio track's clip.
  The note is never played, but it should not be there. M6's.

**Not checked**

- **By ear.** Every check is a measurement.
- **Putting a sound into a clip from the Move itself.** There is no way there yet. That is M6's.
- **An audio track's sounds after the Move restarts.** A sound sent up from a page is not kept on the unit, so the
  clip would come back with a starter sound in its place: this is "samples in the project", below.
- **The page on a phone**, and keeping an audio track's sounds over a reload (the same code as a kit's sounds,
  not tried for this).
- **Dragging the stretch's ends with the mouse**: the commands are checked; the drag itself I did not do.

**Not done: what M4 still owes**

- **Audio input and recording** into a clip, on the page and from the Move's line in.
- **A MIDI out track.**
- **Delay and reverb as inserts.** They need a device's sound state kept by instance, not by track and place,
  which M3b left undone. That is the next structural change, and it also lets a device sit twice and both
  returns hold the same effect.
- **Presets and kits as files, and samples in the project**: a sound named by what it is rather than where it
  sits, missing files shown and found again, a kit saved with its sounds.
- Time-stretch, stereo sounds, slices at the sound's own hits, locks on an audio track (it has no trigs to carry
  them), mode by clip.

## 21. M4, second part: a project's sounds, and the project as a folder (29 November 2026)

The owner's rule, given on this day, in their words: "Samples in a project should point to their original source
unless you modify them or record or resample, then samples should get bundled with the project. You should have an
option to clean a project of unused samples, and also an export feature to export a project which bundles any
externally referenced samples in the project." And: "projects should be a single folder with everything unique to
the project inside it."

**A project is a folder.** On a host with files it is `project.json` and `sounds/`, and nothing of the project is
kept anywhere else. On the Move that folder is `/data/UserData/feverdream/projects/default/`: one project for now,
so one folder; a list of projects will be a folder each beside it. The older single file,
`/data/UserData/feverdream/project.json`, is read if the folder has none, and is left where it is.
`/data/UserData/feverdream/samples/` stays what it was: sounds to choose from, shared, pointed at.

**What a project says of a sound** is a reference, in a pad's path or an audio track's place:

| Reference | What it is | Copied into the project? |
|---|---|---|
| `builtin:N` | one of the engine's starter sounds | no |
| `/some/where/kick.wav` | a file elsewhere: the original | no: pointed at, never copied, never deleted |
| `proj:NAME-1a2b3c4d.wav` | a file in the project's `sounds/` | it is the project's own |
| `page:NAME` | held by a browser page (the page's engine has no files) | the page keeps it |

**When a sound is stored with the project.** Only when it has no source to point at. Today that is one case: a
sound sent up to a host from a page. The file that was dropped is on another computer, so the host stores it
(`core/sounds.c`, `fd_host_keep`): one channel, 32-bit float, named for what it is called and for what it holds,
so the same sound kept twice is one file. Recording, resampling and changing a sound do not exist yet; when they
do, they store their result the same way. A file chosen on the Move itself is pointed at, as before.

**In a browser** the rule cannot be kept to the letter: a page cannot open a file on your computer again by its
path. So the page's own kept copy stands in for the original, and the project calls it `page:NAME`. A project
saved from a browser therefore names sounds that only that browser holds; anywhere else they are missing until
found, unless the project was exported with them.

**Missing sounds.** The engine says, a bit a place, which sounds it could not find (the last of a track's twenty
numbers in what moves). A starter sound plays there meanwhile and the project goes on naming the missing one. The
page marks the pad, says how many are missing when a project opens, and FILE > FIND MISSING SOUNDS takes sound
files and puts each into every place that misses a sound of its name.

**Clean** (`SOUNDS_CLEAN`, 28; FILE > CLEAN OUT UNUSED SOUNDS). The places nothing plays are emptied: an audio
track's that no clip names, a sampler's past its first, a synth track's all. Then the host deletes the files in
`sounds/` that nothing names. A file the project only points at is never touched: the deleting looks in that one
folder and nowhere else. It cannot be undone and empties the undo journal; the page asks first.

**Export** (FILE > EXPORT WITH ITS SOUNDS). The project as its folder, zipped: `project.json` and, in `sounds/`,
every sound it plays, whether it was stored or only pointed at, with the project pointing at those copies. A
sound the page holds is written out; one the host holds as a file is asked of the host (`GET /sound/T/S`). A
sound that cannot be had stays a pointer, and the export says which. FILE > OPEN takes that zip (written here, or
by a computer's own compress) and puts the sounds back where the project names them. Plain SAVE is unchanged: the
project's text alone, pointing at its sounds.

**Checked on the desk** (`make check`: 186 checks, none failing)

- `make sounds-test`, new, 22 checks. With the page's engine and the page's bundle code: a zip and a WAV go out
  and come back the same; a project opened without its sounds says which are missing, still names them, and
  takes one back; an export holds the project and exactly the sounds it plays; it opens as a project in a fresh
  engine and, apart from where its sounds are, is the same project; cleaning empties the one unused place and
  nothing else.
- With the desk host and a project folder of its own: a sound sent up is stored, sample for sample, under the
  name the page's code would give it; the same sound twice is one file; a project pointing at a file elsewhere
  plays it and copies nothing; after the host is started again the stored sound is read from the folder; with
  its file deleted it is missing, and sent again it is found; an unused stored file stays until the project is
  cleaned, then goes, a named one stays, and the file elsewhere is never touched.
- **The host hands out only sounds.** `/sound/T/S` gave the stored sound and the pointed-at one; it refused a
  starter sound, `/etc/hosts`, a path leading out of the folder, a file of the page's, and a track that does not
  exist. It gives a file only if the project names it, the host can find it, and it is a WAV by name and by its
  first bytes.
- The simulator's two keeping checks pass with the project in its folder.
- **In the browser**, silent, nothing kept: a project naming a sound the page does not hold opened with the pad
  marked and "1 SOUND IS MISSING: GONE. FILE > FIND MISSING SOUNDS." said; a file of the wrong name was refused
  in words; the right one gave "FOUND 1 SOUND. NOTHING IS MISSING NOW."; a zip of the project's folder opened
  with "OPENED WITH 1 SOUND FROM ITS OWN FOLDER." No error in the console.

**Checked on the Move** (30 November 2026 by the Move's clock; silent, nobody at the unit; only its own software
was running before, and it is running again)

- `make move-check`: 21 checks, none failing, run twice. The five new ones: a sound sent up from a page is stored
  in `projects/default/sounds/` on the unit under the name the page's own code gives it (104044 bytes for 26000
  frames); the Move hands it back sample for sample and refuses a starter sound; the project is exported from the
  Move with the page's bundle code as one folder with all three of its sounds inside (696 KB); cleaning deletes
  the one stored file nothing names and keeps the three that are named; no transfer was late through any of it.
- **Stopped and started again**, Feverdream read the project from its folder and found both stored sounds: the
  kit pad's (26000 frames, not missing) and the audio track's.
- **No late transfer** in 148 seconds; the longest the audio thread spent on the server's jobs before one block
  was 1137 microseconds, a whole project replaced, as before.
- The first run read the project from the old single file, as meant, and left that file as it was (the same
  bytes before and after).
- Afterwards the three test sounds were taken out of the folder and the owner's own project copied into
  `projects/default/project.json`, so the folder now holds their project and no sounds.

**Not checked**

- **The export and the clean clicked in a real browser.** Their code is checked through Node; I did not press
  EXPORT in the pane, because that downloads a file, nor CLEAN.
- **By ear.**

**Not done**

- **A list of projects**: new, open and save-as by folder, on the Move and from a page. There is one folder.
- **Kits and presets as files.** They will name their sounds by the same references.
- **Pointing, from a page, at a file that is already on the Move.** The page cannot browse the Move's disk yet,
  so from a page every sound is sent up and stored.
- **Noticing that a pointed-at file has changed**, and finding a moved file by what it holds, not by its name.
- **The Move's own screen** does not say a sound is missing, and has no clean or export.
- **The desk host reads a sound's file on its audio thread** when a project is opened. The Move does not: it
  reads on its control thread, as it always has. The desk host is for checks.
- **No password on the port**, still. `/sound` adds to what an unknown device on the network could ask for: the
  WAV files a project names.

## 22. The device foundation, first part: effects with state of their own (29 November 2026)

The owner asked for a modular device format: devices written by others, run inside Feverdream without building
Feverdream again. That needs three things in order: every device run through one fixed set of calls and keeping
its own state; a way for a device to carry its own description; and a loader. This is the first of the three, for
effects. Nothing is loaded from outside yet.

**The interface** is `core/device.h`, draft 0. A kind of effect is a size of state and a call:

```c
typedef struct fd_fxclass {
    uint16_t type;                 /* its kind */
    uint32_t state_size;           /* bytes of state one of it needs; all zeros is a fresh one */
    void (*process)(void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n);
    float (*meter)(const void *state);      /* 0, or what it shows of itself */
} fd_fxclass;
```

It is handed its state, its values as a row of numbers, and a small context (the rate, the tempo, the clock, and
whether it sits on a return). It is told nothing of tracks, projects, files or threads. All ten built-in effects
are written to it (`core/fx.c`), which is the test of it: the recorded sound did not move.

**State belongs to the device.** It is found by the device's instance id, not by "track 3, place 2". The audio
thread reads a plan: for each of the 34 places an effect can sit (four a track, and the two returns), which kind
is there and where its state is. The plan is looked over at the start of every stretch, which is 34 comparisons
when nothing has changed, and a device that is no longer anywhere gives its state back. So:

- an effect moved in its chain keeps what was ringing in it (before, the whole track's effects were cleared);
- two of a kind anywhere are two;
- **the delay and the reverb work in a track's chain** (device types 40 and 41), as well as on a return. They are
  the same two kinds of effect in both places: one piece of code each.

**Memory.** A small state (a filter's, a compressor's: under 128 bytes) is kept ready for every place. A large
one (a delay's 2.1 MB, a reverb's 210 KB, a chorus's 16 KB) is taken when the device is made, by a thread that
may take the time (`x_provide`: the server's thread, the Move's control thread), and handed to the audio thread,
which takes nothing and frees nothing. One of each large kind is always kept ready. Until its memory has come an
effect lets the sound pass. Where one thread does everything (the page's engine, the checks) every device has its
state before the next sound (`x_settle`).

**A place holds sixteen values**, where it held four: a delay has five, and devices from outside will have more.
A step can lock any of them.

**Tradeoffs taken**

- *Reserving nothing up front.* A delay for every place would be 68 MB that almost no project uses. The cost is
  the moment of passing sound described above, and that nothing yet limits how many delays a project asks for:
  thirty-two of them are 67 MB. The resource manager (M5) must count this.
- *One interface for a return and an insert*, told apart by one flag, so there is one delay, not two. The cost: a
  kind that sits in both places has two tables of values (its last value is RETURN in one and MIX in the other).
- *The returns still keep their values by kind*, in one row. So the two returns still cannot hold the same
  effect. Changing that reaches the page and the Move's screens, and is its own step.
- *The master is not a device of this shape yet*, nor are the instruments or the sequencers.

**Checked on the desk** (`make check`: 201 checks, none failing)

- **The recorded sound is unchanged**: all seven scenes of `make golden`, the same to the last digit as before
  the rewrite.
- `make dev-test`, new, 13 checks, measured on the sound: a delay in a chain echoes 22050 frames after the
  strike, a quarter note at 120; with its MIX at nothing a delay, and a reverb, leave the sound exactly as it
  was, frame for frame; a reverb rings on; two delays in one chain give the strike, each one's echo and the echo
  of the echo at 11025, 22050 and 33075 frames; an effect moved in its chain keeps its second echo at the same
  level; one taken out gives its state back and undo brings a working one back; three hundred large effects put
  in and taken out leave nothing behind; a step locks an effect's fifth value; a delay and a reverb are saved
  and opened with all their values.
- **Memory from another thread, by hand**: six delays made the way a host with two threads makes them. One had
  memory at the first block and five waited; the sound passed meanwhile; all six had it after two turns of the
  other thread.
- **Memory from another thread, for real** (`make host-test`, the desk host): sixteen large effects made at once
  while it played (eight delays and eight reverbs, 18 MB) all had their memory 33 ms after the first command. No
  thread but the audio thread took the engine's lock, and its longest turn on the server's jobs before one block
  was 71 microseconds. Taken out, their memory was given back.
- Cost, on this machine scaled to about the Move's speed: a delay in a chain 0.24 percent of a block, light; a
  reverb 1.04 percent, medium. An empty project costs what it did.
- **In the browser**, silent, nothing kept: a DELAY and a REVERB added to the bass's chain from the list, each
  with its own picture and five knobs. No error in the console.

**Found on the way**

- A fresh engine did not put its faders back to nothing, so the same thing played twice in one process differed
  in its first 31 frames. Fixed (`d_init`); the recordings, each made by a process of its own, are as they were.
- A note or a lock entered while nothing plays is sounded once, to be heard. If play is pressed in the same
  instant, that sounding and the clip's first step can fall in either order, and a lock's hold can outlast the
  first step. Not fixed: it needs the sounding ended when play begins.

**Checked on the Move** (30 November 2026 by the Move's clock; silent, nobody at the unit; only its own software
was running before, and it is running again; its project put back, byte for byte)

- `make move-check`: 24 checks, none failing. The three new ones: twelve large effects (six delays and six
  reverbs, 14 MB) made at once while a scene played all had their memory 142 ms after the first command, taken by
  the Move's other threads; with all twelve in the tracks' chains and the scene playing for ten seconds no
  transfer was late, at a load of 13 percent of a block; taken out, their memory was given back.
- **No late transfer** in the whole run of 86 seconds. The audio thread's longest turn on the server's jobs
  before one block: 1078 microseconds, a whole project replaced, as before.
- **The heaviest scene costs what it did.** `fd-bench everything` on the unit, the engine from before this change
  and the one after, turn about, twice each, under the same load: the middle block 784 and 783 microseconds
  before, 798 and 788 after; the 99th percentile 1442 and 1461 before, 1496 and 1447 after. The difference is
  inside what one run differs from the next.
- One block of 11 milliseconds was seen in the first of five runs of that benchmark and in none after. The
  benchmark runs as an ordinary process beside the Move's own software, whose load was higher this day (4.5 to
  5.0, where it was 3.6 to 4.0 for section 18): it was put aside by the machine, and the engine run for real, at
  its own priority, was late in nothing.

**Not checked**

- **By ear.**

**Not done: what the modular format still needs**

1. **Instruments and sequencers through an interface of the same kind**, with their state by device. The synths,
   the sampler and the drum rack still keep their voices by track.
2. **A device that carries its own description.** A kind's name, values and pages are tables inside the engine
   (`core/devices.c`). A device from outside must bring them, and its picture for the page.
3. **The loader**, and the choice it rests on: native code built for each platform, or WebAssembly everywhere
   (not chosen yet: native is the fastest and is how Schwung's own modules are made, but a faulty device can stall
   the engine and authors build it twice; WebAssembly is one file and cannot crash the engine, but the Move would
   need a runtime for it, whose cost there is not measured).
4. Both returns holding the same effect; the master as a device; a limit on memory asked for.

## 23. The device foundation, second part: the synths are devices (29 November 2026)

**What changed.** The three synths (SUB, FM, PLUCK) are instruments written to the device interface. An instrument
is, like an effect, a size of state and calls that are handed it (`core/device.h`):

```c
typedef struct fd_inclass {
    uint16_t type;
    uint32_t state_size;
    void (*note_on)(void *state, const fd_inctx *x, const fd_noteon *n);
    void (*note_off)(void *state, const fd_inctx *x, int pitch);
    void (*all_off)(void *state);
    int (*render)(void *state, const fd_inctx *x, float *l, float *r, int n);
    void (*lock)(void *state, uint32_t lockmask, const float *lockv);          /* optional */
    int (*peek)(const void *state, const fd_inctx *x, int what, float *out);   /* optional */
} fd_inclass;
```

A note comes with the step's locks on that instrument already found for it, as a mask and a row of values: an
instrument never looks at a clip. Its values come as a row of up to 32 numbers. It is told nothing of tracks.

Each synth keeps its own voices in its own state, found by the device's id. Before, the sub synth's voices were a
track's, and FM, the string and the drum synth shared one pool of eight voices a track.

**Memory** is taken as for the large effects, and now through one small module both use (`core/pool.c`): blocks
of a size, kept ready by threads that may take the time, taken by the audio thread with one atomic swap. A synth
track with no memory yet for its instrument is silent until it comes.

**Tradeoffs taken**

- **The Drum Rack is still one instrument that owns all its voices** (twelve sampled, eight drum-synth), kept a
  track each as before. Giving each pad voices of its own would change which notes are cut short in a busy kit,
  and the recorded sound would move. The cost: a pad cannot hold a device from outside yet.
- **The sampler, the rack and the loop player are still the engine's own**, not written to the interface. They
  play the track's loaded sounds, which the engine holds and can replace at any moment. A device from outside that
  plays samples needs a way to be handed sound memory safely; that interface is not designed.
- **An instrument swapped for another loses what was ringing at once.** Before, the old voices rang on, read
  through the new instrument's values, which was wrong.
- **The random numbers the built-in synths use are still the engine's**, shared, in the order they always were.
  That is what keeps the recordings the same. A device from outside brings its own.

**Checked on the desk** (`make check`: 205 checks, none failing)

- **The recorded sound is unchanged**: all seven scenes, to the same last digit.
- `make dev-test` has three more (16 in all): a synth swapped for another is another device with its own voices,
  and undo brings the first back with its id; instruments swapped three hundred times, and a track made a kit and
  back, leave nothing behind; five instruments made at once the way a host with two threads makes them: one had
  memory when its note was due and one voice sounded, all had it after one turn of the other thread, and when the
  bar came round all five sounded.
- **With real threads** (`make host-test`): every synth swapped for a string at once while it played; all five
  had their memory in 31 ms; no thread but the audio thread took the engine's lock.
- Cost on this machine, scaled: SUB, FM and PLUCK cost what they did.
- **In the browser**, silent: the bass's clip launched, its pictures following the playing voice; no error.

**Checked on the Move** (30 November 2026 by the Move's clock; silent, nobody at the unit; only its own software
was running before, and it is running again; its project put back, byte for byte)

- `make move-check`: 26 checks, none failing, run four times over two starts. The two new ones: every synth on
  the unit swapped for a string at once while a scene played, each with its memory 83 to 128 ms after the first
  command and the sound going on; swapped back, nothing waits and nothing is left over.
- **Nothing was late while it played**: 205 seconds in the last start, through both uploads, the flood, the
  project opened, twelve large effects and the instruments swapped. The engine's longest block in that time was
  1290 microseconds of 2902.
- **The heaviest scene costs what it did.** `fd-bench everything` on the unit, the engine before this change and
  after, turn about, five times each: the middle block 787 microseconds before and 790 after on average (771 to
  802, and 775 to 798); the 99th percentile 1448 before and 1490 after (1424 to 1480, and 1442 to 1571). Blocks
  of several milliseconds turned up once or twice in both, old engine and new: the benchmark is an ordinary
  process, put aside by a busy machine.
- **One late transfer at every start, found and explained.** This build counts one late transfer in its first
  ten seconds, with nothing connected, where earlier builds counted none. I added three readings to the Move's
  test line to find it (`blk`, the longest the engine took over one block; `lateblk`, how many blocks had been
  made when a transfer was last late; `lategap`, how long that gap was). It is the gap between the audio thread's
  first and second transfers: 3352 microseconds, where the count begins at 3302. That is before the thread has
  been given its priority (the helper does that a moment later) and before any sound. The engine's own longest
  block at that point was 199 microseconds. It is a start-up gap fifty microseconds longer than it was, not a
  late block of sound. The count is left honest: it still counts it.

**Not checked**

- **By ear.**

**Not done: what the modular format still needs**

1. The sampler, the rack (with pads that hold any instrument) and the loop player through the interface, which
   needs the interface for sound memory.
2. Sequencers: they are behind a contract already (section 15), but it is the engine's own, not one a device
   from outside could be written to.
3. A device that carries its own description, then the loader and the choice it rests on.

## 24. How to load a device from outside: both ways measured (30 November 2026, by the Move's clock)

The question the loader rests on: native code built for each platform, or WebAssembly everywhere. Both were tried
on the Move with a throwaway test, not with Feverdream. The test is in `tools/loadspike/`: three devices written
against `core/device.h` and the C maths library and nothing else of the engine (which is what an outside author
would have), and a program that runs each of them a block of 128 frames at a time and times every block.

| Test device | What it loads the machine with |
|---|---|
| DRIVE | a maths call for every sample (`tanhf`), then two filters |
| DELAY | a second of delay a side, feedback, a filter: memory |
| SYNTH | eight voices of a saw through a filter with an envelope |

**On the Move** (beside its own software, load 3.5 to 4.5; the middle of 6000 blocks; a block of sound is 2902
microseconds)

| | DRIVE | DELAY | SYNTH, 8 voices |
|---|---|---|---|
| Built into the program | 27.5 us | 1.7 us | 22.7 us |
| A native library, loaded while it runs | 27.5 us | 1.7 us | 22.7 us |
| WebAssembly, run by an interpreter (wasm3) | 201 us | 36.4 us | 351 us |
| The interpreter against native | 7.3 times | 21.5 times | 15.5 times |
| The interpreter, of one block | 6.9 % | 1.3 % | 12.1 % |

All three ways gave the same sound (the same running sum of samples, to the sixth digit).

**What this says**

- **A native library costs nothing.** Loaded while the program runs, a device is exactly as fast as one built in.
  Loading took 0.3 ms.
- **An interpreter costs too much on the Move.** One small eight-voice instrument took 12 percent of a block, and
  one effect 7 percent. The heaviest scene the engine plays today is forty devices at half a block.
- **The worry about the Move build was unfounded, with one caution.** Feverdream on the Move is linked as one
  self-contained program. Such a program did load the library and run it. But the linker warns that this leans on
  the Move's own C library being the version the program was built with, and it is not (2.36 against the Move's
  2.35): it worked here, and is not something to rely on. The safe form is the program linked the ordinary way,
  and that works too: a test program linked so ran on the Move, and Feverdream itself links so and asks for
  nothing newer than the C library of version 2.34. **Feverdream linked that way has not been run on the Move.**
- **In a browser WebAssembly is not interpreted.** The same module under Node's engine, which is Chrome's, took
  2.3, 1.3 and 3.2 microseconds a block on this machine, counting the filling-in of the block, where the same
  devices built into a native program took 1.1, 0.5 and 4.3. So in the page a device as WebAssembly costs about
  what a built-in one does.

**Where that points.** One source for a device, built twice by one script: a native library for the Move, a
WebAssembly module for the page. The engine on each side hands it the same calls (`core/device.h`). What that
costs, and it is the owner's to weigh:

- A device made for the Move is real machine code inside the engine. A faulty one can stall or crash it; nothing
  walls it off. WebAssembly would wall it off, at seven to twenty times the cost.
- An author needs the cross compiler for the Move as well as one for WebAssembly. The test devices built with the
  same image Feverdream and Schwung use, and the library asks for nothing newer than the C library of 2.27.
- WebAssembly turned into machine code ahead of time (not by an interpreter) would be near native speed and still
  walled off. It needs a much larger runtime in the engine, or a compile step on someone's computer that the Move
  cannot do itself. Not measured.

**Not measured**

- A runtime that compiles ahead of time, as above.
- Feverdream itself linked the ordinary way and run on the Move; a device loaded into the real engine on either
  side; many devices at once.
- The interpreter was wasm3 (github.com/wasm3/wasm3, at its commit 28ecb9a, MIT licence), built from its source
  for the test only. It is not in this repository and not in Feverdream. The test was copied to the Move, run,
  and removed.

## 25. Devices from outside the engine: effects, as native libraries (30 November 2026, by the Move's clock)

The owner chose the format: one source for a device, built as a native library for the Move and as WebAssembly
for the page (section 24 has the measurements that choice rests on). This is the first of it working: an effect
that Feverdream was not built with, loaded when it starts, on a host that can load a library.

**A device describes itself** (`core/device.h`, `fd_devdesc`): the name a project file will call it by (its
`uid`, like `feverdream.wobble`), its name, the words said for it, and its values, each with what it is called,
how its range is shown, and what it starts at. A library gives one symbol, `fd_device(i)`. The engine no longer
needs a table of its own for such a device.

**The registry takes devices while the engine starts** (`core/devices.c`, `r_register`). A registered device is a
kind like any other: it is in the catalog a page is sent, in the browser's list, in a track's chain; its values
are worded, locked and saved by the same code. Up to 24 of them. A description that will not do is refused, in
words, and nothing is registered.

**The loader** (`core/load.c`) opens every library in a folder, in the order of their names, and registers what
each gives. On the Move the folder is `/data/UserData/feverdream/devices/`; the desk host takes
`--devices FOLDER`. A library is never unloaded.

**A project calls an outside device by its uid**, not by a number: a number is given when the device is
registered and is good for that run only. Opened where the device is not installed, a project plays without it,
keeps what it knew of it to the letter, and writes it back.

**The Move's program is now linked the ordinary way**, not as one self-contained file: that is what loading a
library safely needs (section 24).

**For authors**: `devices/README.md`, `devices/build.sh`, and a whole example in sixty lines,
`devices/wobble/wobble.c`: a low-pass filter whose cutoff swings in time with the clock.

**Tradeoffs, as chosen and as taken**

- *Nothing walls a device off.* It is machine code inside the engine. Only its description is checked.
- *Devices live in one folder shared by every project*, not in a project's own folder: they are not the
  project's. A project that needs one says so by its uid.
- *A device from outside gets a plain panel* in the page: a knob for each value. It cannot bring a picture yet.
- *Two authors' uids can still clash*, as two files of one name can. The first loaded wins; the second is refused
  with words that say so.

**Checked on the desk** (`make check`: 213 checks, none failing)

- The recorded sound is unchanged.
- `make dev-test` has six more (22 in all). The example is loaded from its library and is a kind of effect like
  any other; a saw through it is at level 0.094 with it wide open and 0.019 nearly shut; handed the clock, it
  showed itself open from 0.00 to 0.90 over two seconds, and that reached the engine; a project keeps it by its
  uid and opens with it; the same project where that device is not installed opens without it, keeps its 132
  bytes to the letter, and is stable when opened and saved again; five descriptions that will not do are each
  refused in words; a device with 273 KB of state, six of it made, gets its memory like the engine's own.
- `make host-test`: the desk host, started with the folder, sends a page a catalog with WOBBLE in it, and the page's
  own code words its values: RATE 1/4, DEPTH 70 %, CUTOFF 5.75 KHZ, RESONANCE 40 %.
- **In the browser**, controlling the desk host (which makes no sound): WOBBLE is in the list of effects, was
  added to the bass's chain, and is drawn as a plain panel with its four values. No error in the console.
- The author's script builds the example for this computer and for the Move.

**Checked on the Move** (30 November 2026 by the Move's clock; silent, nobody at the unit; only its own software
was running before, and it is running again; its project put back, byte for byte)

- **Before it was started**, the Move's own loader was asked whether the newly linked program and the example
  device find their libraries there: both do, needing only the Move's C and maths libraries.
- **Feverdream linked the ordinary way runs on the Move.** Its log: `devices: wobble.so: WOBBLE
  (feverdream.wobble) is loaded`.
- `make move-check`: 29 checks, none failing. The three new ones: the Move loaded the example from its library
  when it started, and it is in the catalog a page is sent; put into the bass's chain while a scene played it ran
  in time with the clock (it showed itself open up to 0.80 and shut again, over three seconds) and nothing was
  late; the project saved from the Move calls it by its uid, and opened again it is still in the chain.
- **Nothing was late while it played** in 116 seconds. The engine's longest block was 1253 microseconds of 2902.
  The one late transfer counted is the start-up gap of section 23, 3319 microseconds this time.
- Afterwards the example device and the folder made for it were taken off the Move again, with the test sounds.

**Not checked**

- **A project naming a device that is not installed, on the Move** (checked on the desk).
- **By ear.**

**Not done**

- **Instruments from outside**: the interface is there (section 23) but a track's values are still a synth's
  twenty-seven, and presets are the engine's own tables.
- **The page's own engine**: devices as WebAssembly, loaded beside the engine in the browser.
- **A device's own picture** for the page.
- Unloading, loading while it runs, a device made for an older draft.

## 26. Devices from outside in the page's own engine: WebAssembly (30 November 2026, by the Move's clock)

The other half of the chosen format. The same device source that is a native library on the Move is built as a
WebAssembly module, and the page's own engine (a browser with no Move behind it) loads it beside itself.

**How.** A device's module is whole in itself: its own memory, its own maths, nothing taken from outside. The
engine cannot call into another module, so it holds a stand-in for each outside device, an effect whose whole
state is a handle, and it now takes four calls from the page (`web/js/extdev.js`): make a state, let one go, run
a stretch of sound, read what the device shows of itself. For each stretch the page copies the sound and the
values into the device's memory, calls it, and copies the sound back. The device describes itself exactly as it
does to the Move (`fd_devdesc`); the page reads that out of the module's memory and hands it to the engine as
text (`w_ext_add`), and from there it is registered by the same code (section 25).

**Where a device comes from.** The page's server lists what it has (`web/devices/index.json`, made by
`web/build.mjs` from every `devices/NAME/NAME.c`), and those are loaded when the page starts. FILE > LOAD A DEVICE
takes a `.wasm` from this computer while the page runs; it lasts until the page is closed. With the engine on the
Move or the desk host none of this is used: that engine loads its own devices as libraries.

**What changed underneath.** The engine's module took nothing from outside; it now takes those four calls, and
nothing else (a check says so). So everything that starts an engine supplies them through one function,
`startEngine`: the audio thread, the WAV export's second engine (which gets the same devices, so an export holds
them), and the checks.

**Tradeoffs**

- *A copy for every stretch of sound.* Measured below: small.
- *In a browser a device is walled off.* Its memory is its own, so a faulty one cannot write over the engine's.
  It can still take too long and make the sound stutter.
- *The audio thread's code now imports a module* (`extdev.js`), where it used to stand alone because I did not
  trust every browser to allow that. It works in the Chromium this was tried in. **Not tried in Safari or
  Firefox.**
- *A device loaded from a file is not kept* over a reload, and a project that uses one will find it missing
  until it is loaded again. Keeping it belongs with a proper place for a person's devices.

**Checked on the desk** (`make check`: 221 checks, none failing)

- The recorded sound is unchanged.
- `make web-test` has eight more. The description is read out of the module's own memory: WOBBLE, its four
  values, its choices, a state of 20 bytes, in a module of 14760 bytes that takes nothing from outside. Loaded
  beside the engine it is a kind of effect with its uid. **A saw through it is at level 0.0941 wide open and
  0.0190 nearly shut: as a native library on the desk it was 0.0941 and 0.0191.** It follows the clock (open from
  0.00 to 0.90 over two seconds). A project keeps it by its uid: opened in an engine without the device it is
  kept aside and still named in the file; opened with it, it is in the chain with its values. Three hundred put
  in and taken out leave no state behind in the device's memory. A device added while the engine runs joins the
  catalog; the engine's own module offered as a device, and the same device twice, are refused in words.
- **Cost**, in Node on this machine: a block with no effects takes 10.2 microseconds; each built-in FILTER adds
  0.86, each WOBBLE from outside 1.76. It is called four times a block and the sound is copied across and back
  each time.
- **In the browser**, silent, nothing kept, the page's own engine: WOBBLE is in the list of effects; added to the
  bass's chain and the clip launched, it plays with the device in the chain; the picker refused the same device
  again and a file that is not WebAssembly, each in words. No error in the console.

**Not checked**

- Safari and Firefox; a phone.
- By ear.
- Many outside devices at once in a browser, and one with a large state.

**Not done**

- Instruments from outside, on either side.
- A device's own picture for the page.
- Keeping a loaded device, and a place a person's devices live in the browser.

## 27. Instruments from outside the engine (30 November 2026)

A library, or a WebAssembly module, may now describe an instrument as well as an effect. It is registered by the
same code, and is then one more instrument a synth track can hold, beside SUB, FM and PLUCK.

**What it took**

- The registry gives an instrument from outside an engine's number past the engine's own three, and `ENGINE`
  takes that number. Its values start where its description says. It has one sound, called INIT: presets of its
  own are not there yet.
- An instrument has room for 27 values (what a synth track holds), shown to the Move's screen eight to a page.
- In the page's engine the bridge has two more calls, six in all: a note (begins, ends, all end) and a stretch of
  sound. A note's values and its step's locks are copied into the device's memory with it; the sound it makes is
  added to what is there.
- `devices/ping/ping.c` is the second example, an instrument in ninety lines: a struck tone, a sine and one
  partial above it dying away, eight notes at once.

**Limits taken**

- *Twenty-seven values*, and *no presets*.
- *A plain panel* in the page, as for an effect from outside.
- *In the page's engine an instrument from outside is not handed locks on a step with no note* (the built-in sub
  synth is), *and shows nothing of its newest voice*: the two optional calls are not carried across the bridge.
  As a native library it may have both.

**Checked on the desk** (`make check`: 232 checks, none failing)

- The recorded sound is unchanged.
- `make dev-test` has five more (27 in all). PING is loaded from its library as a kind of instrument. Put on a
  track it plays the A below middle C with **a wave every 200.45 frames, which is 220 Hz**, at level 0.1180 at
  the strike and 0.0032 a third of a second on, and is silent after it is let go; it is another device than the
  one the track had. A second note whose step locks LEVEL at nothing is silent. A project keeps it by its uid;
  where it is not installed the track gets the engine's own SUB and the other is kept aside and still named in
  the file. Undo puts the engine's own instrument back with its id.
- `make web-test` has five more, **with the same figures in the page's engine: a wave every 200.45 frames,
  0.1180 and 0.0032.** The step's lock crosses with the note; an instrument and an effect from outside hold
  their states in one chain at once; swapped in and out a hundred times it leaves no state behind in its memory.
  The engine's module takes the six calls and nothing else.
- `make host-test`: the desk host loads both examples; a page is sent PING as an instrument with the one preset
  INIT, and words its values: DECAY in milliseconds, PARTIAL BELL.
- **In the browser**, silent, the page's own engine: PING is in the lists of sounds and of instruments; loaded on
  the bass ("BASS IS NOW PING INIT") and the clip launched, it plays, drawn as a plain panel with its five
  values. No error in the console. A narrow panel's header had its preset arrows over its name: fixed, and an
  instrument with one sound shows no arrows.

**Checked on the Move** (30 November 2026; silent, nobody at the unit; only its own software was running before,
and it is running again; its project put back, byte for byte, and both examples taken off again)

- Its log at the start: `devices: ping.so: PING (feverdream.ping) is loaded` and the same for WOBBLE.
- `make move-check`: 32 checks, none failing. The three new ones: the Move loaded the example instrument from its
  library; put on the bass while a scene played it sounded (the bass's level through it reached 0.293, six voices
  on the unit) and nothing was late; the project saved from the Move calls it by its uid, and opened again the
  bass still holds it.
- **Nothing was late while it played** in 120 seconds, with an instrument and an effect from outside both used.
  The engine's longest block was 1216 microseconds of 2902. The one late transfer counted is the start-up gap of
  section 23.

**Not checked**

- **By ear.**
- Safari and Firefox.

**Not done**

- Presets for an instrument from outside; more than 27 values.
- A device's own picture for the page.
- The sampler, the Drum Rack and the loop player through the interface, so that a pad can hold a device from
  outside: that needs the interface for sound memory.

## 28. Presets and kits (30 November 2026)

A person can now keep a device's settings under a name and put them into any project. Two kinds of thing:

- A **preset** is one synth's or one effect's values. It says which device it is for, by type, and by uid when
  the device came from outside the engine.
- A **kit** is a Drum Rack as one thing: its sixteen pads, each pad's routing and the track's effects. Its clips,
  its sequencer and its mix are not part of it.

Neither belongs to a project. They are the person's own.

**How it is built**

- Both are text. A device in a preset or a kit is written exactly as a project file writes it, so the engine
  reads it with the code that opens projects, and devices it does not know are handled as they are there.
  `{"feverdream-preset":1,"name":..,"device":{..}}` and `{"feverdream-kit":1,"name":..,"devices":[..]}`.
- Two commands put them in: `PRESET_LOAD` and `KIT_LOAD` (core/cmd.def). The text is read on the thread that may
  take the time, as a project's is. So the same text works in the page's engine, on the desk host and on the
  Move, and any client that can send a command can load one.
- A synth's preset makes its device the track's instrument and sets its values. An effect's goes into the effect
  at a place, or is added past the last. A return's goes into whichever return holds that effect. Loading a
  preset is a step of undo, but for a return's.
- A kit replaces the pads, routing and effects of a kit track. A pad that holds the same kind of device as before
  keeps its id, so a step's lock on it still finds it. **A kit cannot be undone**: the journal is emptied, as it
  is when a track is made another kind.
- A kit's sounds follow the rule for a project's (section 21). A pad that points at a file goes on pointing at
  it. A sound that only the page or the project's own folder holds would be lost with the project, so the page
  puts a copy in the kit, as a WAV beside its text. On loading, the engine says which pads it found no sound for,
  and the page hands those the kit's copies.
- The page makes the text from its own copy of the project (web/js/library.js) and keeps the library in the
  browser, apart from the project: it is there whichever project is open and wherever the engine runs. EDIT has
  SAVE AS A PRESET (the chosen effect, else the track's synth), SAVE THE KIT and FORGET A PRESET OR KIT. The
  browser lists them first, under YOUR PRESETS and YOUR KITS: double-click or drag to a track. FILE hands the
  whole library out as one zip (`presets/NAME.json`, `kits/NAME/kit.json`, `kits/NAME/sounds/..wav`) and takes
  one in, or one preset's own file.

**Tradeoffs taken**

- *The library lives in the browser, not on the Move.* A Move with no page beside it cannot list or load a preset
  yet. The commands are there for it; the folders and the Move's own screens are not.
- *An effect's preset is added at the end of the chain*, or goes into the chosen effect if that is the same kind.
  It cannot be dropped between two effects.
- *A preset keeps values only*: no locks, no power switch. An instrument from outside now has presets this way,
  though still none of its own.
- *The page says "loaded" before the engine has answered*; a refusal follows it in the status line.

**Checked on the desk** (`make check`: 252 checks, none failing)

- The recorded sound is unchanged.
- `make dev-test` has nine more. A synth's preset puts its values on the track's instrument and keeps the device;
  a preset of another instrument makes that the track's instrument; one undo puts the old one back; PING, from
  outside, takes a preset found by its uid; a preset for a device not installed is refused naming it; an effect's
  preset is added and a return's goes into the return; a kit puts a drum synth, a tuned sampler pad with its
  choke group and routing, and an effect on a kit track, leaves the clips alone, keeps the id of a pad whose
  kind did not change, and marks a pad whose file is gone as missing; wrong tracks and wrong text are refused in
  words.
- `make web-test` has eleven more, by the page's own code: a preset and a kit made from the page's copy of the
  project go into other tracks and the devices are the same, value for value; a kit names the sound only the page
  holds, the engine marks that pad missing, and handed the kit's copy nothing is missing; the library goes out as
  one file and comes back the same, a kit's sound with it, sample for sample.
- **In the browser**, silent, the page's own engine: the bass's SUB saved as DEEP ONE and loaded on KEYS, which
  was FM and became SUB with those values; the kit saved as HOUSE, a pad changed to a drum synth, the kit loaded
  again after its question, and the pad held its sample again; a CHORUS saved as WIDE and added to another track
  with its values. Each was said in the status line. No error in the console. The naming box, drawn in the lower
  part, was hidden behind it: fixed (the same fault hid NAME THE CLIP in the arrangement).

**Checked on the Move** (30 November 2026; silent, nobody at the unit; only its own software was running before,
and it is running again; its project put back, byte for byte, and the test sounds and both examples taken off)

- `make move-check`: 38 checks, none failing. Six are new, their text made on the desk by the page's own code and
  sent to the unit while a scene played:
  - A PLUCK preset made track 3, which held SUB, a PLUCK with the same ten values, as another device. One undo
    put the SUB back, the same device.
  - A preset for a device the Move does not have was refused by its name.
  - A kit made of the first track's rack made another track that rack: 32 devices the same.
  - **The Move found the kit's stored sound by itself**: the pad that names a sound in the project's folder
    handed it back sample for sample, with nothing sent from the desk. A pad pointed at a file that is not there
    was marked missing, and only that one.
  - **Nothing was late** through any of it. The engine's longest block was 1343 microseconds of 2902. The one
    late transfer counted in the whole run is the start-up gap of section 23.
- The first run of these failed one check, and the fault was the check's: both tracks already held SUB, so the
  preset rightly kept the device and there was no swap to see. The check now makes the source another synth.

**Not checked**

- **By ear.** Nothing here makes sound of its own, but nobody has listened.
- On the Move, a kit whose sound only a page holds: there the page must hand the sound over, and that path was
  run only against the page's own engine in Node.
- A kit with a sound file of the person's own, in a real browser: choosing a file cannot be done from the
  checking browser. The parts are checked in Node.
- EXPORT YOUR PRESETS AND KITS and TAKE IN clicked in a real browser: the first downloads a file.
- A library kept across a visit: every look was with `?fresh`, which keeps nothing.
- Safari and Firefox.

**Not done**

- Presets and kits on the Move's own storage, and a way to reach them from the Move's screen.
- A save button on a device's own header, as Live has; saving a return's preset from the page.
- Folders or tags in the library; more than twenty-four listed under FORGET.

## 29. Recording sound (30 November 2026)

An audio track's clip can now be recorded into: from the input, or from the engine's own mix (resampling). This is
the first sound the project makes for itself, so it is the first real use of the rule of section 21: a recording
has no source to point at, and is stored with the project.

**What it does**

- It records one of four things into the chosen clip of an audio track: the input with both sides as one, the
  input's left alone, its right alone, or the mix as it stands before the master's level. One channel, like every
  sound here.
- **While the clock runs it begins on the next bar and ends on a bar, and the clip plays on from that very bar.**
  While the clock stands it begins and ends when it is told, and the clip is made the nearest whole number of
  steps long.
- It ends by itself after sixteen bars (as long as a clip is) or a minute (as long as a sound is).
- An input arrives late, by the way out and the way in. The asker says by how many frames; the recording runs
  that much past its end and the clip begins that far into the sound.
- It takes a place among the track's sixteen sounds that no clip plays, never one a clip plays, so one undo puts
  the clip back as it was. The sound itself stays until the project is cleaned.

**How it is built** (`core/rec.c`, and AUDIO_REC in `core/cmd.def`)

- The recorder runs on the thread that makes the sound and takes no memory there. Beginning a recording is a
  command; its memory, a minute of it, is taken by the thread that asks.
- **The land.** When the bar comes, the thread that makes the sound hands the memory to the sampler where it lies
  and launches the clip, in the same stretch of 32 frames the bar falls in. That is a command the engine gives
  itself, so the change is kept for undo, counted as a revision and sent to every client like any other. It is
  the second thing the clock writes into the project (the first is the session written into the arrangement).
- **The settle.** Afterwards a thread that may take the time makes a copy just the recording's size, stores it
  (`fd_host_keep`, the project's folder), and a second command swaps it for the long memory. The player reads on
  across the swap: the frames are the same. Until then the long memory is the recorder's, lent to the sampler,
  and nobody else lets it go.
- The host hands the input over before each block: the page's audio thread from the browser, the Move from the
  converter's place in the shared page (128 frames at 2304, beside the output's at 256).
- The page opens the computer's input when a recording of it begins and lets it go when it ends, so the
  browser's microphone sign is lit only while recording. With its own engine the page then fetches the sound out
  of the engine and keeps it with the project's other sounds.

**Tradeoffs taken**

- *No listening to the input through the track.* The Move has a speaker and a microphone side by side, and a
  page has no way to know what is plugged in. Monitoring, with a clear switch, is its own step.
- *One channel.* The sampler holds one; a stereo recording is its two sides as one, or one side.
- *One recording at a time*, and a clip's old sound is not overdubbed: a recording replaces what the clip plays.
- *The input's lateness is a figure nobody has measured.* The page uses the browser's own (output latency, base
  latency, the input's latency). The Move's is taken as nothing. A recording made against the metronome will sit
  late by whatever the true figure is, until it is measured with a cable from out to in.
- *The engine's timing is in stretches of 32 frames* (0.7 ms), for recording as for everything it plays: a
  recording begins up to 32 frames before its bar's exact frame, as a note on that bar does.
- *In a page's own engine there is one thread.* Taking the minute of memory and, afterwards, copying the
  recording happen between blocks on the thread that makes the sound. Taking it measured 0.04 ms on the desk
  (the system hands over silent memory without touching it); the copy is not measured.
- *The Move's own buttons do not record sound yet.* A page beside the Move does. The buttons come with the
  Move's screens (M6).

**Checked on the desk** (`make check`: 277 checks, none failing)

- The recorded sound of the seven scenes is unchanged.
- `make rec-test` is new: 21 checks.
  - **A bar of the mix is recorded frame for frame.** The check undoes the master's level and ceiling on what was
    played and compares: of 88192 frames none differs, the furthest by 1.5e-08. It began at frame 88192, where
    the bar is at 88200 and the engine looks every 32. Its clip was playing at step 0 on the bar it ended on.
  - Put away, it is the same sound in memory its own size, and the player went on reading: from 0.0013 of the
    sound to 0.1507 over the swap.
  - Heard alone, the clip plays 0.9995 of the recording at its track's fader. One undo takes it out of its clip.
  - **The input is recorded exactly as it was given**, both sides as one, the left alone and the right alone:
    22016 frames, none different. Ended by hand it is made 4 steps long, the rest silence.
  - An input said to be 441 frames late is recorded 441 frames past its end, and its clip begins at frame 441.0.
  - The clock stopped before the bar: nothing is recorded. Stopped under a recording: it ends there, 8 steps for
    44160 frames, playing [0, 0.9986] of the sound.
  - After sixteen bars it ends by itself (564480 frames at 300, 256 steps); after a minute its memory is full
    (2646000 frames).
  - Six refusals in words. A recording takes the one place no clip plays; dropped, its clip is as it was. A new
    project under a recording, and over one that has just landed, lets the memory go once.
- `make web-test` has four more, by the page's own commands and the calls its audio thread makes: the mix from
  bar to bar (88192 frames), put away between blocks, the input's left side handed over a block at a time and
  recorded exactly, and a refusal.
- `make cmd-test`: a recording begun and dropped is in the session. What a recording holds comes by the clock,
  not by a command, so a replay of commands cannot make one: it is left out of that check, as writing the session
  into the arrangement is.
- **In the browser**, silent, the page's own engine: a track made an audio track; THE MIX chosen from the list
  above the picture; a scene launched; REC pressed ("RECORDING THE MIX INTO CLIP 1 OF AUDIO FROM THE NEXT BAR"),
  the panel showing RECORDING and its seconds; REC again; "RECORDED 2 BARS INTO CLIP 1 OF AUDIO", the sound REC 1
  drawn, 4.00 seconds, the clip playing with its playhead and the track's meter moving. No error in the console.

**Checked on the Move** (30 November 2026; silent, nobody at the unit; only its own software was running before,
and it is running again; its project put back, byte for byte, and the test sounds and both examples taken off)

- `make move-check`: 41 checks, none failing, at the first run. The three new ones, with a scene playing:
  - **The Move recorded its own mix from a bar to a bar**: 88192 frames, the same count as on the desk, loudest
    0.763, into a clip of 16 steps that the track was playing straight after.
  - **It stored the recording in the project's folder by itself**, as `REC_1-751ff92c.wav`, and the project
    named that file. The check fetched it back from the Move to count its frames.
  - **Nothing was late** while it recorded, landed and was put away. The engine's longest block was 1242
    microseconds of 2902. The one late transfer of the run is the start-up gap of section 23.
- The Move's input was looked at and not recorded: its level read 0.0041, which is something small and real at
  the converter's place in the shared page, not the zeros of a wrong place. Nothing of the room was kept.
- A refusal's words ran past the 63 letters a reply holds (the compiler for the Move said so); shortened.

**Not checked**

- **By ear.**
- **A real input, anywhere.** The browser's question about the microphone cannot be answered from the checking
  browser, so opening the input, its lateness figure and letting it go were never run. On the desk every input
  was a wave made by the check; on the Move the input was only measured.
- The page keeping a recording across a reload (every look was with `?fresh`).
- Safari and Firefox.

**Not done**

- Listening through the track; a count-in; overdubbing; recording one track's sound alone.
- The Move's own buttons.
- Measuring the lateness of the Move's and a browser's input.

## 30. From the first hands on the page (30 November 2026)

The page was tried by its owner, and seven things came back. All are done here. Nothing in them changes the
sound: the seven recordings are as they were.

**The session**

- **A stop row.** Under each track's clips is a stop button, and under the scenes one that stops every clip, as
  Live has them. They left the mixer's row of buttons, which now holds mute, solo and arm.
- **Play picks up what was playing.** PLAY used to start the chosen clip on every track that was silent, so a
  stop and a play brought the first scene in. Now it starts the clock and nothing else: the clips that were
  playing when it stopped play again, and a silent track stays silent. With nothing launched, Play runs the
  clock in silence, as Live's does. The Move's own Play button was already so.
- **A scene's button** flashes while its clips wait for their bar, and is lit while every track that has a clip
  in its row plays that clip.
- **A right-click** opens a list for the thing under it: a track's header (rename, kind of track, mute, solo,
  stop), a scene (rename, launch), a clip (rename, play, copy, paste). Control-click does the same on a Mac.

**Devices**

- **The power is at the far right** of a device's header, the same place on every device, with the meter beside
  it. They were the other way round.
- **A kit's pads light when struck, whatever struck them.** The page used to work out a pad's strikes from the
  step sequencer's rows, so TUMBLE, another track's notes and a keyboard lit nothing. The engine now counts each
  pad's strikes (a byte a pad, in the numbers a page is sent already) and the page lights a pad when its count
  moves.
- **Presets for drums, and for a sampler.** A preset may now be a kit pad's device, a sampler pad or a drum
  synth, or a sampler track's. `PRESET_LOAD` puts it on a pad (the one named, or the chosen one) and leaves the
  pad's routing alone; the host then finds the sound it names, or marks it missing. A sound only the page holds
  travels with the preset, as a kit's do.
- **A right-click on a device's header** saves it: SAVE AS A PRESET on a synth, a sampler, a pad or an effect,
  SAVE THE KIT on the Drum Rack. Under that the list holds your own presets that fit that device, and the swap
  button's list holds them too, so the instrument on a pad or a track is swapped for one of yours from where it
  sits.

**Tradeoffs taken**

- *A pad's or a sampler's preset is not a step of undo*, as swapping a pad's device is not.
- *The scene's light is strict*: one track of its row playing another clip puts it out.
- *A page used by its owner was reloaded by a check.* The checks now use a tab of their own.

**Checked on the desk** (`make check`: 286 checks, none failing)

- The recorded sound is unchanged.
- `make dev-test` has two more: a drum synth's preset onto a named pad (another device, its choke group kept), a
  sampler pad's onto the chosen pad (the same device, playing RIM tuned 0.58), one whose file is gone marked
  missing; a sampler's preset onto a sampler track; each kind refused where it does not belong.
- `make web-test` has seven more: a pad pressed is counted once, and two bars of TUMBLE on a kit move the counts
  of the two pads it strikes and no others; one clip launched, then stop and play, plays that clip alone, and
  after it is stopped, stop and play leaves every track silent with the clock running; pad and sampler presets
  made by the page's code go onto other tracks value for value; a preset carries its sound out in the library
  file and back.
- **In the browser**, silent, a tab of the check's own: the stop row drawn under the clips and the scenes;
  three scenes launched one after another, the last lit; a track stopped from its stop button, then Stop and
  Play: the other two came back and it stayed silent; a track renamed and a scene renamed from a right-click;
  the power at the far right of each header; a pad's preset saved from a right-click on its header, listed
  under the next pad's right-click, and loaded onto that pad. No error in the console.

**Not checked**

- **By ear**, and by the owner's hands.
- The scene's flash while it waits: the pictures the check takes are too slow to catch it.
- Pads lighting under TUMBLE on the screen: the counts are checked, the drawing was not seen.
- Control-click on a Mac, a touch screen (it has no right-click), Safari and Firefox.
- The Move: its engine has the pad presets and the strike counts (the same code), not sent to the unit.

**More from the same hands, the same day: the rows**

- **The stop row is fixed just above the meters**, whatever the window's height, with STOP ALL level with it at
  the foot of the scenes. It used to sit under the eighth row and float there on a tall window.
- **ADD, under the last scene, adds a row of clips**, up to the sixteen a track has room for. The page shows
  eight, more when asked, and always enough for every clip that holds something and for the chosen one. A
  right-click on a scene takes the empty rows away again. Nothing in the project changes: a row is shown or not.
- **When the rows do not all fit they scroll** (the wheel, with a mark at the right edge), and the stop row stays
  where it is. Before that the rows grow shorter, down to thirteen dots, and a mixer left to size itself gives
  them its height.
- How many rows are shown is the page's own setting, kept with the rest of its layout in the browser, not in the
  project: another browser shows eight again, plus whatever rows hold clips.
- **A look with `?fresh` no longer reads or writes the layout the browser keeps.** It read and wrote it until
  now, so the checks' looks had changed the owner's stored layout: ten rows shown, and THE MIX as what REC
  records. Both are harmless and two clicks to undo (right-click a scene; the FROM button), and were left for
  the owner to undo: changing stored data from a check was, rightly, not allowed.

Checked in the browser, silent, a tab of the check's own: eight rows with ADD under them and the stops against the
meters on a tall and on a short window; rows added one at a time to sixteen, growing shorter and the mixer giving
way; with a mixer of fixed height the rows scrolled and the first went out of sight. No error in the console.
Not seen in the last version: the wheel moving the rows, and the mark at the edge.

## 31. Routes to and from outside: MIDI out, MIDI in, and the input into a track (30 November 2026)

A track's notes and sound could already be routed to another track (section 17, the ROUTES tab). The same model
now has three ends outside the engine, so any track can send its notes out as MIDI, take notes from outside, and
hear the sound coming in. With these the last piece of M4 is in.

**What it does**

- **MIDI out.** Any track's notes can also go out as MIDI, on a channel of its own choosing: what its sequencer
  plays and what is played on it by hand. There is no separate kind of track for it: a synth track with its
  instrument switched off and its notes sent out is a track that only plays something outside.
- **MIDI in.** A note from outside is played by the chosen track, as before, and now by every track that has
  been told to listen always: for one channel, or for all. What a track plays goes on wherever its notes go.
- **The input into a track.** The sound coming in can be let into a track before its effects, both sides or one
  side as both, and is then heard through that track: its effects, its fader, its sends. **It is off until it is
  switched on**, a track at a time, and the page says to use headphones when it is.
- **Between tracks**, as before: a track's sound into another track, and its notes to another track's instrument.

**How it is built**

- Three ports were added to the route command's list: 35 notes out, 36 notes in, 37 sound in. `ROUTE` makes and
  takes away routes to them like any other, with a channel or a side in its number, and refuses in words what
  cannot be (an audio track has no notes). A track keeps them as three small numbers, saved in the project only
  where there are any, so a project without them is the file it always was.
- Notes out are a queue in the sequencer (`core/seq.c`), filled wherever a note is started or ended for the
  track's own instrument, each with the frame of its block. The host empties it after every block. A note that
  begins is refused when the queue is three quarters full and one that ends is taken until it is quite full, so
  a flood drops notes whole. Stopping, muting, moving to another channel and taking the route away end what
  sounds out there: each known note, then the message that ends all notes on the channel.
- Notes in are a command, `MIDI_IN`, carrying the note and which track the host's player has chosen. The engine
  decides who plays it, so the same routes work whether the keys are plugged into the browser or the Move.
- The page sends notes out through the browser's MIDI outputs, each timed to when its frame is heard. The Move
  sends them from its USB port (cable 2 of the shared page) in the room the lights leave, and takes notes from
  that port.
- The page opens the computer's input when a track is told to hear it, keeps it while one does, and lets it go
  when none does and nothing is recording.

**Tradeoffs taken**

- *Notes only.* No controllers, pitch bend, program changes or clock go out or come in yet.
- *One MIDI output, all of them.* The page sends to every output the browser shows; the Move to its one port. A
  track cannot choose among several.
- *What comes in is passed on* where a track's notes go, out as MIDI too. A device that echoes what it is sent
  would make a loop; that is the ordinary MIDI thru hazard and is left to the person.
- *Hearing the input in a browser is late*, by the browser's way in and out: tens of milliseconds. It is for
  hearing an effect on what is played, not for tight playing. On the Move it is two blocks and the converters.
- *The engine cannot tell a microphone from a line.* The Move's surface says which is plugged (its mic-in
  detect); nothing reads that yet, so the only guard against a howl is that the route is off until asked for.
- *On a mute or solo, a track that only sends has its sounding notes cut*, as its notes to another track were.

**Checked on the desk** (`make check`: 308 checks, none failing)

- The recorded sound of the seven scenes is unchanged.
- `make route-test` is new: 17 checks.
  - Two bars of a clip send 8 notes on the track's channel and end each; the furthest is 14 frames from its
    quarter note (the engine looks at its clock every 32). Nothing goes out on another channel.
  - Stopping sends the message that ends every note. A muted track sends nothing; one with its instrument off
    sends its notes while the engine itself is silent. Moved to another channel while playing, the old channel
    is ended and the new one plays; taken away, nothing more goes out.
  - A note from outside plays the chosen track and goes on out of that track's channel. A track that listens
    for a channel plays it whether chosen or not; one that listens for all plays all; the chosen track alone
    plays other channels; an audio track plays none.
  - **The input comes out through the track that hears it at exactly that track's fader**: 0.8099 of the input
    against a fader of 0.8100, the furthest frame 3e-05 off, for both sides, the left and the right. With no
    route, and with the track muted, nothing of it comes out. A drive on the track changes it.
  - Four refusals in words. With no routes the project file is the same 11545 bytes as before; with them they
    are saved and read back. A track made an audio track lets go of its notes' routes.
  - 300 notes with nobody taking them: 144 beginnings and 48 endings kept of room for 192, the rest counted.
- `make web-test` has five more, by the page's own commands and the calls its audio thread makes: notes out on
  the channel the project names, 44096 frames apart for half a bar; the end-all message on stopping; a note in
  played by the chosen track and by a listener; the input heard only through a track told to hear it.
- `make cmd-test`: the three routes and a note from outside are in the session, which replays to the same
  project.
- **In the browser**, silent, a tab of the check's own: the ROUTES tab drawn with its new columns (MIDI OUT, and
  FROM OUTSIDE: KEYS and INPUT), every track OFF, CHOSEN and OFF; the list of channels and the list of sides
  opened. No error in the console.

**Checked on the Move** (1 December 2026, in the night; silent, the output at nothing, nobody at the unit; only
its own software was running before, and it is running again; its project put back, byte for byte, and the test
sounds and both examples taken off)

- `make move-check`: 46 checks, none failing, at the first run. Five are new:
  - A pad's preset made on the desk went onto a pad of another kit on the Move, value for value (section 30).
  - The Move counts each pad's strikes: in four seconds of a scene the counts of pads 1, 2 and 3 moved and no
    others (section 30).
  - A note sent in as from outside played the chosen track: its level went from 0.0000 to 0.1556.
  - **The Move let its input into a track**: that track's meter rose from 0.00000 to 0.00371 while it heard the
    input (which read 0.00375) and fell back when the route was taken away. Nothing was recorded.
  - A track's notes sent out of the USB port for four seconds while a scene played, and the input let in, made
    nothing late. The engine's longest block was 1228 microseconds of 2902.
- Nothing was plugged into the Move's USB port, so that the notes arrived anywhere is still not known.

**Not checked**

- **Any real MIDI device, in or out, anywhere.** No browser MIDI port and no USB device was there. In the
  browser the lists were opened and nothing chosen from them: choosing asks the browser for MIDI, or for the
  microphone, which the check cannot answer.
- That the Move's USB port's notes arrive as cable 2 in the page Feverdream reads, and leave by it, is from
  Schwung's documents: the run above sent them with nothing plugged in to take them.
- **A real input heard through a track**, and how late it is.
- **By ear.**

**Not done**

- Controllers, pitch bend and clock; choosing among several MIDI ports.
- Reading which input is plugged on the Move, to warn before a howl.
- The Move's own screens for any of this.

## 32. M5, first part: what the engine costs, a budget, and the power going (1 December 2026, in the night)

M4 is done (section 31 was its last piece). M5 in the plan is a resource manager and meter, a voice budget, stress
and power-loss tests, and a larger generative sequencer. This is the first three, measured on the Move.

**Measured on the Move first**

- `scripts/bench-move.sh`, twenty seconds a scene, beside the Move's own software at ordinary priority:

  | Scene | Middle block | 99th of a hundred | Longest | 99th as a share of a block | Past 70% |
  |---|---|---|---|---|---|
  | demo | 133 us | 577 us | 999 us | 19.9% | 0 |
  | everything | 788 us | 1458 us | 1886 us | 50.2% | 0 |
  | tail | 267 us | 1385 us | 1680 us | 47.7% | 0 |
  | audio | 88 us | 491 us | 906 us | 16.9% | 0 |

  The heaviest honest scene is inside the design's gate (the 99th under 70%) with room to spare.
- `fd-bench --devices` on the Move itself, one of each kind. An empty project costs 71 us a block (2.4%). The
  dearest light device is FM holding eight notes, 0.46% of a block; the dearest medium one is the reverb as an
  insert, 1.31%. A sampled pad struck every time is 0.10%, a drum synth 0.57%. The chorus as an insert measured
  0.52%, which is medium: the registry had it light, and now has it medium. Every other class stood.

**What was built**

- **A meter** (`core/meter.c`). The host says how long each block took. Over windows of ten seconds the engine
  keeps the middle block, the 99th of a hundred and the longest, each as a share of a block, with the longest
  ever, the blocks past 70% and past all of their time, the most voices, the megabytes of sound held and the
  notes dropped. It costs one count a block and takes no memory. A page is sent it with what moves; CPU in the
  top bar opens it. A browser's own engine cannot time its blocks finely, and says so there.
- **A project's reckoned cost.** The cost classes of the devices it has switched on, added up, in tenths of a
  percent of a block on the Move: a light device 0.5, a medium one 2.0, a heavy one 4.0, a kit's pad a quarter of
  its class (it costs only while it sounds), and 3.0 for what always runs. Each class is reckoned at its upper
  edge, so the sum errs on the dear side.
- **A budget.** A host may set one. The Move's is 70.0. A command that would add a device past it (an effect
  added or swapped for a dearer one, an instrument swapped, a return changed, a device switched on again, a
  preset that adds one) is refused in words: "More than the Move can play at once: take a device out first". A
  refused command changes nothing. The page's own engine and the desk host set none: they take everything, and
  the meter says when a project is more than a Move can play.
- **Saving that survives the power going** (`core/store.c`). The project is written beside its file and made to
  reach the disk (fsync) before anything is renamed. The file that was there is kept as `project.json.bak`,
  then the new one takes its name. Loading reads the file, and the one before it if the file is missing or will
  not parse, and the host's log says when that happened. A spoiled file is never put over a good backup.
- Making a file reach the disk can hold a thread up, and copying the project to save it was a megabyte copied
  under the lock the sound's thread takes every block. On the Move neither happens on those threads now: the
  server's thread, which already keeps its own copy of the project (brought across 64 KB a block), writes the
  file from that copy. The thread that reads the pads only says that a save is due.
- **What is plugged in.** The Move's surface says when a jack goes into its way out (controller 115) or its way
  in (114). The engine keeps both, a page is told them with the transport, and the page warns in plain words
  when a track is told to hear the input while the Move is on its own speaker with its own microphone beside it.
  It warns and does not refuse: whether the surface says these things to a program that has taken the Move over
  has not been seen yet, and a guard that might never open would be worse than none. Before the surface speaks,
  the way out is taken from the note Schwung keeps of it; the way in is not known.

**Tradeoffs taken**

- *The reckoning is a sum of classes, not a measurement of this project.* It is dear on purpose. On the unit the
  fullest project the budget took was reckoned at 69.8% and measured far under (below), so the budget refuses
  earlier than the Move strictly needs. Tightening it wants more runs than one night's.
- *What comes whole is not refused, it is fitted.* A project opened, or a kit put on a track, may be more than
  the host can play. Nothing of it is thrown away: its effects are switched off, the last track's last effect
  first, until it fits, and the page (or the Move's log) says so. They stay in the project with their values.
  Undo, redo and a track made another kind are not looked at: the meter says when the project is past the budget.
- *No voice budget across tracks.* Each instrument already has its own cap and takes the oldest voice. Measured,
  thirty-six voices at once (the `everything` scene) fit; a cap across tracks is not needed yet and not built.
- *One backup.* Two saves spoiled in a row would lose the project. The second is made to reach the disk before
  the first is renamed, so that would take a fault in the storage, not a loss of power.
- *What a real loss of power does on the Move's own storage was not tried.* It would mean cutting the power to
  the unit. The checks cut the file short, take it away, spoil it, and kill the program outright.

**Checked on the desk** (`make check`: 322 checks, none failing)

- The recorded sound of the seven scenes is unchanged.
- `make res-test` is new, 8 checks. A window of made-up block times gives the figures expected of it: the middle
  at 17.5%, the 99th at 52.5%, the longest at 86.2%, five past 70%. A project is reckoned from its devices (a
  reverb adds 2.0, a filter 0.5, a switched-off one nothing); the `everything` scene is reckoned at 45.2%, and
  measured on the Move its 99th percentile was 50.2% beside the Move's own software. With the Move's budget, 27
  reverbs are taken one after another and the next is refused in words; eight more are all refused and the
  project's file and revision do not move; taking one out or switching one off makes room. With no budget all 32
  are taken and the project is reckoned at 79.4%. That project opened where the budget is set comes whole, all
  32 reverbs still in it and 27 of them switched on, reckoned at 69.4%, the first tracks' effects untouched.
- `make power-test` is new, 6 checks, by the simulator, which saves through the same code as the Move. A save
  keeps the file before it. The file cut to 700 bytes: the one from the save before opens, with everything the
  earlier check expects of it, and the next save puts a whole file back. The file gone: the same. Both spoiled:
  a new project, no crash. Killed outright at forty moments while editing and saving: a whole project was there
  every time.
- `make web-test` has one more: a page is told the project's cost, that its engine sets no budget, and that it
  cannot time its blocks.
- **In the browser**, silent, a tab of the check's own: CPU opens the meter, which reads BUSY 1%, NOT TIMED HERE
  twice, THE PROJECT 20% OF A MOVE, NOTHING IS REFUSED HERE. No error in the console.

**Checked on the Move** (1 December 2026, in the night; silent, the output at nothing, nobody at the unit; only
its own software was running before, and it is running again; its project put back, byte for byte, and every
test file taken off)

- **The long run** (`web/move-soak.mjs`). The demo with a reverb in every place until the budget refused one:
  25 were taken, the 26th refused in words on the unit, the project reckoned at 69.8% of the budget's 70. It then
  played for twenty minutes, 413,400 blocks:
  - the 99th block of a hundred took **40.0%** of a block in every window of ten seconds (the gate is 70%);
  - the middle block 35%; the longest block of the whole run **64.0%**; none past 70%, none past all of its time;
  - **no transfer was late.**
  So the reckoning is dear by about three quarters: 69.8 reckoned against 40.0 measured. It refuses earlier than
  the Move needs, which is the safe way to be wrong.
- `make move-check`: **49 checks, none failing**, on the last build. Three are new. The Move times its own
  blocks and says what the project is reckoned at (the demo's second scene: the middle block 3.8%, the 99th 6.3
  to 8.8%, reckoned at 21.6%). The Move saves a change by itself within seconds, keeps the file before it, and
  nothing is late for it. The Move says what it knows of its jacks: its own speaker plays (from Schwung's note),
  the way in not known.
- **A long block, and what was done about it.** The first run of the build that made saves reach the disk had
  one block of 2274 microseconds, 78.4% of its time: the longest seen on the unit in any run of these checks,
  where 1221 to 1343 is usual. The save then still copied the whole project under the sound's lock. With the
  save made from the server's own copy, two runs gave 1221 and 1332 microseconds (42.1% and 45.9%). That is one
  run against two, so it is not shown that the copy was the cause; the copy is gone either way.
- One of the three runs failed a check, and the fault was the check's company, not the engine: test sounds left
  from the run before were still in the folder, and cleaning rightly deleted that leftover too. With the folder
  cleared first, all 49 passed.

**Not checked**

- **By ear.**
- **A real loss of power on the Move.**
- The page's warning before a howl on a real Move, and whether the surface tells a program that has taken the
  Move over when a jack goes in or out: nobody was there to move a plug. The log line and the page's bits say
  what was known at the start only.
- A project past the budget opened on the Move itself (the fitting is checked on the desk).
- More voices than the scenes here use: the long run had seven at once, the benchmark thirty-six.

**Not done** (of M5)

- A cap on voices across tracks; a larger generative sequencer.
- Guarding undo, redo and a track's change of kind against the budget.
- Tightening the reckoning toward what was measured.

## 33. M6, first part: the Move's own controls send commands (1 December 2026)

M6 is the Move's interface on commands and the registry. `docs/M6-PLAN.md` is the proposal for the whole of it:
what the Move cannot reach today, the stages, and four layout questions `DESIGN.md` leaves open. This section is
its first stage, which changes nothing a player sees.

**What was wrong.** `core/ctl.c` wrote the project itself, in 38 places, and called the model, the sequencer and
the sound directly. So a page beside the Move was told "everything changed" after every press (section 12, item
4), nothing the Move did could be refused, and there were two ways into the project.

**What it does now.** `ctl.c` reads the project and the sequencer and writes neither. Every change is the record
a page sends for the same change, made through `fd_ctl_cmd` (`core/app.c`).

**The tradeoff: the lock stays.** The Move's control thread and the audio thread share one lock, and the audio
thread holds it for the whole block. Two ways were open:

- *Keep the lock; the control thread applies its commands under it.* Taken. The change is made at once, nothing
  else is changing the project meanwhile, and the screen goes on reading the project as it did. What a command
  leaves to be freed waits until the lock is given back, so no memory is freed and no file touched while the
  sound waits.
- *Drop the lock; the screen draws from a copy of its own, kept up by deltas as a page's is.* Not taken. It costs
  about a megabyte and a rewrite of the screen and light code, and is worth that only if a measurement shows the
  lock making a block late. None has: every figure in section 32 was measured with this lock in place.

**Commands added**, because the Move's edits are finer than the page's were. A page can send them too.

| Command | Does |
|---|---|
| `NOTE_PUT` | a note onto a step with its velocity and length; a new step takes the track's own trig values |
| `NOTE_DEL` | notes out, by step, by pitch, or a pitch out of the whole clip |
| `NOTE_EDIT` | one note's velocity, length, pitch or timing |
| `STEP_CLEAR` | a step emptied: notes, locks, trig values |
| `CLIP_SPAN` | the loop's first page, its length, and how many pages the clip has |
| `PAD_FILE` | a pad told its sound by name; the host reads it |
| `FILL`, `AUDITION`, `SPEECH` | Fill held; a step sounded once; what a host with a voice says |

Widened: `LAUNCH` (at once; the clock left as it is; only chosen), `PLAY` (2: retrigger), `TRIG_SET` (slide,
mute), `CLIP_OP` (quantize; emptied and kept).

**Undo.** One journal, the engine's. The first command of a gesture keeps the clip, the rest go on from it
(`FD_CF_CONT`), as the page's do. The Move's screen says what an undo undid, so a sender in the same program
may name the step (`fd_cmd_undo_name`); the name does not cross a wire.

**What a player could notice.** Little, and none of it layout:

- A refused change says why, aloud, and the screen shows `NOT DONE`. Before, a ninth note on a step was
  dropped in silence.
- A sound loaded into a pad that held a drum synth makes it a sample pad. Before, the sound was read and the
  pad went on playing the drum synth.
- A file that cannot be read leaves the pad its own sound and marks it missing. Before, the pad was left as it
  was. `CANNOT READ SAMPLE` is shown either way.
- Muting a track ends its held notes at once.
- A change that changes nothing no longer takes a place in the undo journal.

**Checked on the desk** (`make check`: 333 checks, none failing; the recorded sound of seven scenes unchanged)

- **Old against new.** The simulator was built from the commit before and from this one. `tests/edits.txt`, some
  330 lines that make every kind of change the controls can make, was run on both: every line printed was the
  same, and the project each saved was the same 21,418 bytes. The five scripts that were there before gave the
  same 25 screens, the same printed lines and the same five saved projects.
- The script made the controls send every command they can send, 515 in all, none refused. One is not reached:
  a note from a keyboard on the Move's USB port, which the simulator cannot send.
- `tests/changes.txt`, 15 checks: a step, a held step's velocity and chance mark that one clip; a knob marks
  its track; the master volume and the metronome mark the project; selecting a track, playing a pad and
  Play mark nothing; Undo marks everything, as it does from a page.
- `make cmd-test`, 8 new checks of the new commands, and they are in the session that is replayed byte for
  byte.
- The Move's package builds.

**Checked on the Move** (silent; the project put back byte for byte afterwards)

- `make move-check`: **51 checks, none failing.** Two are new. A step clicked on the unit reached a page as
  that one clip (11 notes, 12, 11 again: two small changes and no whole project). The Volume knob turned on the
  unit reached a page as the project's own values (0.80, 0.81, 0.80). Nothing was late for either.
- The engine's longest block in the run was 1216 microseconds of 2902 (41.9%), where it was before. The one
  late transfer counted is the start-up gap of section 23.
- The controls there were pressed through the test hook, not by a hand.

**Not checked**

- **By ear**, and by a hand on the unit.
- A note from a keyboard on the Move's USB port, now a command too.

**Found, and left as it was**

- **Solo cannot be reached from the Move.** In Note Mode, Shift with a track button switches bank before Mute
  is looked at. In Session Mode, Shift with a step is the Shift map. It was so before this change.
- Launching a clip on the Move does not start the clock; from a page it does. `DESIGN.md` 8.1 marks the pad as
  Move's own behaviour, and Move starts. Kept as it was, to change nothing in this stage.

**Not done** (of this stage)

- **The words are still not spoken on the unit.** They are made for every view and change and written to the
  log. Schwung's voice is a program of its own (`schwung-tts`) reached through shared memory: a request block,
  and a ring of sound the asker mixes into its own output. Feverdream has to start it, ask it, and mix it. That
  needs a run on the unit that can be heard.

## 34. M6, first part: the words are spoken on the Move (1 December 2026)

Section 33 left the words made and only logged. They are spoken now, through Schwung's own voice.

**How.** Schwung's screen reader is a program of its own, `schwung-tts`, that Schwung's shim starts and that
leaves with its parent. Move's software, and the shim with it, is stopped while a standalone tool runs. So
Feverdream does the shim's part (`plat/move/voice.c`): it makes the shared memory, starts the program as its
child, writes what is to be said into the request block, and mixes the ring of sound the program fills into the
Move's output, on the thread that makes the sound. This is RemoteFM1's `announce.c`, by the same owner, cut to
what Feverdream needs. Feverdream links none of the speech program.

**What decides when words come.** Feverdream's own Speech setting, as before: Off, On, Jog. In Jog mode words
come only while the wheel is touched, and letting it go cuts them off at once. A change of the setting is said
in every mode. Words wait a moment before they are spoken (Schwung's own Speak Delay: 50 ms on this unit), so a
turned knob says its last value and several things at once are one utterance. A new utterance cuts the one
still playing.

**Schwung's own settings are left alone.** The voice, its speed, pitch and volume are the ones the player
chose in Schwung, restated and never changed. One file needs care: asking the program to speak while Schwung's
own screen reader is off makes it save that setting as on. The file is put back as it was once the program has
acted, and again at the end.

**A test's volume applies to the words too.** `scripts/deploy.sh --test 0` is silent, speech included; the
words are still asked for and their sound still taken from the ring, so a silent run can check the whole path.

**Small changes with it.** `fd_say_take` says when words are to be said whatever the setting;
`fd_speech_open` says whether words may be said now; a page can set the Speech setting (`w_speech`).

**Checked on the desk** (`make check`: 344 checks, none failing; the recorded sound unchanged)

- `make voice-test`, 11 checks, against a stand-in for the speech program (`tools/faketts.c`) that keeps
  Schwung's contract and makes a tone where that makes speech: the program started and waited for; nothing
  sent while speech is closed; words held back and joined, the newest value only; their sound in the output at
  its own level; one utterance cut by the next; closing speech cutting what plays; the setting's own change
  said while closed; a silent test silent with the words still taken, and at 10 percent a tenth as loud;
  stopping ending the program; Schwung's file as it was after each; a program that never answers never sent to.

**Checked on the Move**

- Silent: `make move-check`, **53 checks, none failing.** Two are new. The real program started and answered
  with the player's own voice (eSpeak, volume 65, pitch 95; Schwung's own screen reader off). Two things said
  on the unit were sent and acted on, 4.3 seconds of speech were taken into the output (loudest sample 13,295
  of 32,767), and nothing was late. The engine's longest block in the run: 1229 microseconds of 2902.
- At 10 percent of the output, `node web/move-voice.mjs`, run twice: seven utterances with Speech on (two
  tracks, a knob touched and turned, the metronome on and off), all acted on, 11 seconds of speech, and no late
  transfer but the one at the start. In Jog mode nothing was sent until the wheel was touched; 0.8 seconds were
  heard while it was, and no frame in the 0.8 seconds after it was let go.
- Schwung's `tts.json`, `shadow_config.json` and `screen_reader_state.txt` had the same checksums after the
  runs as before them. With Feverdream stopped, Move's software came back and started its own speech program
  again. The project was put back byte for byte.

**Not checked**

- **By ear.** Nobody listened. That the words are understandable, loud enough beside the instrument, and
  cut where it feels right, is not known. Words in capitals (`METRONOME ON`) may be read oddly by the voice.
- The Speech setting changed from the Move's own Setup, by a hand. It was set from a page here.
- A Schwung whose own screen reader is on, or one that keeps its settings only in the older `tts.json`.
- Speech while a full project plays: the runs spoke over silence. The speech program is kept off the sound's
  core, and the block times above are from a run that also played, but the two were not measured together.

**Not done**

- What is said is what was written for the log: every view and change has words, but none of them has been
  heard and edited for the ear.

## 35. LOFI: an effect that spoils a sound eight ways (1 December 2026)

Asked for by the owner while M6 was under way: an effect in the manner of Elektron's Degrader for the Tonverk
(bit reduction, overdrive, sample rate reduction, drop-outs, ring modulation by a sine, random stutters and
their length). This is Feverdream's own, written from that list of what it does. It is called LOFI here; the
name is one word in `core/devices.c`.

**What it is.** A track effect like the others (`core/fx.c`, `lofi_run`; a row in the registry), with eight
values on one page, which is also the Move's eight knobs. The sound passes them in this order:

| Value | Does |
|---|---|
| FREEZE | now and then plays the piece that just went by again, several times over; more often as it is turned up |
| FRZ TIME | how long that piece is, by the clock: 1/64 to 1/4, triplets between, or RAND for a length by chance each time |
| DRIVE | overdrive |
| REDUX | keeps fewer samples, down to one in a hundred, and holds each |
| BITS | 16 down to 1: fewer levels for the sound to be at |
| MOD RATE, MOD DEPTH | multiplies the sound by a sine of 1 Hz to 4 kHz |
| DROP | cuts holes in the sound, more and longer as it is turned up |

Every value can be locked on a step, as any effect's can.

**Choices made**

- *At rest it is audible, mildly:* 10 bits, a little drive, some sample reduction; holes, sine and freeze at
  nothing. With all at nothing and 16 bits it passes the sound exactly: no frame differs.
- *One bit is a square, not silence.* Rounding to the nearest level made a quiet sound vanish below 4 bits or
  so, which the first check showed. Each level is the middle of its step instead, and what is all but nothing
  stays nothing so that silence does not hiss.
- *Chance is the device's own, from a fixed beginning.* When a piece freezes, how often it repeats and where a
  hole falls come from numbers it makes for itself, so the same project plays the same twice.
- *A frozen piece begins and ends each turn at nothing* (32 frames), so the joins do not click. A hole closes and
  opens over a millisecond and a half.
- *Its state is large* (a second and a half of sound a side, 524 KB, for the piece to be taken from): it comes
  from the pool, by a thread that may take the time, like a delay's.
- *Its cost class is a guess:* medium, 2% of a block, the dear side. It is not measured on the Move.

**In the page** it has a picture of its own (`drawLofi`), three wells to drag on and the eight values as knobs
under them: the wave as it leaves (across for REDUX, up and down for BITS); the sine it is multiplied by (across
for MOD RATE, up and down for MOD DEPTH); and a tape of what the device has just done, a block every tenth of a
second, from the device's own meter: the sound passing, a hole, or a piece played again (across for FREEZE, up
and down for DROP).

**Checked on the desk** (`make check`: 353 checks, none failing; the recorded sound of seven scenes unchanged)

- `make lofi-test`, 9 checks, a steady wave let into a track that holds one: nothing changed with all at
  nothing; 4 bits leaves 7 values and 1 bit a square; REDUX at half holds a value 10 frames, at full 100;
  DRIVE takes a sine's peak from 1.41 times its level to 1.02; a 200 Hz sine moves the wave's pitch to 200 Hz
  below and above and leaves none where it was; DROP at half cut 6 holes in four seconds, silent 14% of the
  time, at full 12 holes and 42%; FREEZE at full replays sixteenths 75% of the time and does so identically
  twice; RAND gave pieces of 5 lengths; it is reckoned at 2%.
- In a browser, silent, in a tab of my own: LOFI is in the list under AUDIO FX, a double click put it on a
  track, the three pictures drew, dragging two of them moved the four values they say they move, and with the
  clock running the tape showed holes and a frozen piece as the device reported them.

**Not checked**

- **By ear.** Whether it sounds good, whether the ranges are the useful ones, whether the holes and freezes
  come too often or too seldom, is not known.
- **On the Move.** Not installed; its cost there is not measured.
- Its pictograms on the Move's screen are the plain ones the other effects have. They come with the belt work
  (M6, stage 2), where an effect is first seen on that screen.

## 36. M6, second part: a track's effects on the Move's belt (1 December 2026)

Stage 2 of `docs/M6-PLAN.md`. Until now the Move's belt was SEQ, the sound and MIX, and a track's effects
could only be reached from a page. The gestures are `DESIGN.md` section 6's.

![The belt with effects](img/m6-belt.png)

**What the Move can do now**

| Gesture, at the chain | Does |
|---|---|
| Wheel | walks SEQ, the sound, the track's effects in order, a `+` while there is room (four a track), MIX |
| Press on the `+` | lists the effects by name; a press on one adds it there and the wheel stands on it |
| Press on an effect | enters it for its pages, as on any device |
| Knobs on an effect | its main page, as on any device; on the `+` they are dark and dead |
| A step held, a knob turned | locks that value of the effect on the step |
| Shift + wheel | moves the effect along the chain, the wheel with it |
| Mute + press | switches the device off, or on; its box is struck through while off. The sound and SEQ too |
| Delete + press | takes the effect out; Undo brings it back |
| Shift + press | the effect's own list: REPLACE, SWITCH OFF or ON, REMOVE |

Every one is said: where the wheel stands (`Reverb`, `Filter, off`, `Add an effect`), what was done
(`REVERB ADDED`, `FILTER OFF`, `LOFI IN ITS PLACE`, `LOFI REMOVED`), where a moved effect now is
(`Filter, place 1 of 2`).

**How**

- *The belt is worked out from the project each time* (`c_chain`), so an effect a page adds is on it at once.
  Where the wheel stands is kept as the device it stands on. When that device goes (a page took it out, or
  Undo did), the wheel is put on the box before MIX.
- *Each of these is a command a page already sends:* `INSERT_ADD`, `INSERT_SET`, `INSERT_MOVE`,
  `DEVICE_POWER`, and `PARAM_SET` with a step for a lock. Nothing was added to the engine for the belt.
- *A lock follows its device.* Moving an effect, or taking out the one before it, leaves its locks on it: they
  name the device by its id.
- *The budget's refusal* shows `TOO MUCH` / `TAKE ONE OUT` for a second and says the sentence.

**Boxes and pictures drawn**

- A box for the belt for each of the eleven effects (18 dots square), one for a device from outside (a plug),
  and the `+`.
- Five pictures for effects' values, where a plain bar stood: a wave on fewer levels (BITS), a wave with each
  sample held (REDUX, the crusher's RATE), a wave with its tops flattened (DRIVE), a line with holes (DROP),
  and pieces repeated (FREEZE).

**Put right on the way**

- *A message, or the card of a knob the hand had left, could cover what the wheel shows.* The belt after a
  move showed `FILTER ADDED` for the rest of its second, and a list opened under `FILTER ON`. The wheel
  clears both now. Seen in the simulator's screens, not on a unit.
- *Two lists were said by the wrong names.* The track types were announced as `SAMPLE` and the sample list as
  `PAGES`: the table of titles was one entry out. It was so before M6.

**Checked on the desk** (`make check`: 354 checks, none failing; the recorded sound unchanged)

- `tests/belt.txt`, 45 checks and 12 screens, all looked at: the `+` and its dead knobs; REVERB added from the
  list; a value turned and one locked on a step; FILTER added, and moved before the reverb with Shift, the
  reverb's lock still on the reverb; switched off and on with Mute, the box struck through; the effect's own
  list; replaced by LOFI; entered for its page; taken out with Delete and brought back with Undo; refused by
  a budget; and with four effects no `+`, MIX after the last.
- The first script's wheel now passes the `+` on its way to MIX, and says so.

**Not checked**

- **On the Move.** Not installed. `make move-check` has one new check for it (54 in all): an effect added
  with the unit's own wheel and taken out with Delete and a press, each reaching a page as its track alone.
- **By a hand**, and by ear. Whether Shift + wheel and Mute + press sit well in the lap is for the unit.

**Not done** (of `DESIGN.md` section 6)

- Copy + press to copy a device; Move, Copy and Save Preset in the effect's list; an effect's own front item
  with Load, Save and Init.
- A belt of kinds before the list of effects. With eleven, one list is used.
- Pictures for the rest of the effects' values: the compressor's, the equaliser's, the gate's, the delay's and
  the reverb's are still plain bars. A device switched off looks the same at rest as one that is on; only the
  belt and the words say it.
- MIDI effects, macros and the rack's own item, which the engine does not have.

## 37. LOFI and the belt, on the Move (1 December 2026)

Sections 35 and 36 were checked on the desk only. This is the unit: silent throughout, the project put back
byte for byte afterwards, Schwung's three settings files with the checksums they had before.

- `make move-check`: **54 checks, none failing.** One is new: with the unit's own wheel, from the `+`, a press
  and a press added DRIVE to track 1, and Delete and a press took it out; a page saw each as that track alone
  (two small changes, no whole project), and nothing was late. The engine's longest block in the run: 1223
  microseconds of 2902.
- `node web/move-lofi.mjs` (new): LOFI is in the Move's catalog with its eight values. Twenty-five of them
  were taken, each with everything in it at work (4 bits, full drive, half the samples, holes, the sine at
  full, freezes of a length by chance); the twenty-sixth was refused by the budget, in words. A scene played
  through them for thirty seconds: the 99th block of a hundred 22.5% of a block at most, the longest 23.1%,
  none past 70%, nothing late.
- `fd-bench --devices` on the Move, beside its own software: **one LOFI with everything at work is 16.8
  microseconds a block, 0.58%.** That is a medium device (half a percent to two), which is what the registry
  had guessed; it is reckoned at 2%, as every medium one is. The benchmark now times it that way: as it comes
  it does the least it can.

**Not checked**

- **By ear**, either of them.
- **By a hand** on the unit: the belt's gestures were pressed through the test hook.
- LOFI's picture on the Move's own screen, and the belt's boxes, on the real panel: they were looked at in the
  simulator's screens only.

## 38. M6, third part: Session Mode's belt carries the sends, the returns and the master (1 December 2026)

Stage 3 of `docs/M6-PLAN.md`. `DESIGN.md` 8.3 left open where the returns' and the master's effects are reached;
the owner chose Session Mode's belt, after the sends.

![Session Mode's belt](img/m6-buses.png)

**What changed**

- **The belt is now nine boxes:** CLIP, TRACK, LEVEL, PAN, SEND A, SEND B, RETURN A, RETURN B, MASTER. It was
  seven and ended in SEND 1, 2 and 3, from when there were three returns. The mixer over Note Mode (Shift +
  Step 12) is the same belt.
- **SEND A and SEND B** are a knob a track, as LEVEL and PAN are. A send's picture names its return by letter.
- **RETURN A and RETURN B:** as the box reaches the middle the knobs are that return's effect, the delay's five
  values, the reverb's five or the chorus's three, and the screen is their pictures with the return's letter
  and what it holds in the line (`A: DELAY`). A press lists what a return can hold, opened on what it holds; a
  press on another puts it there. The other return may hold it already: that is refused in words.
- **MASTER:** its drive and glue on the first two knobs, and what the project costs (section 32): a bar a whole
  block wide, filled as far as the project is reckoned at, a post where this machine's budget stands, and a mark
  for the 99th block of a hundred as timed. A touch of the wheel says it: `Master. The project is reckoned at 15
  percent of a block. This machine's limit is 70`.
- **Sixteen scenes** were reachable already: Plus and Minus move the four shown.

**How it differs from `DESIGN.md` 8.3.** There a return is a chain of none to four effects, entered like a
track's. In the engine a return holds one effect, of three kinds, and the two never hold the same. So a press
on a return's box does not enter a chain: it lists the three. The values a return's effect has are the
project's, one set a kind, so the delay keeps its values whichever return holds it.

**Put right on the way.** The third send's page read a value past the end of the mix's table: there were four
values and it asked for the fifth. It went with SEND 3.

**Checked on the desk** (`make check`: 355 checks, none failing; the recorded sound unchanged)

- `tests/buses.txt`, 19 checks and 9 screens, all looked at: SEND A on the belt and a track's send turned,
  which marks that track alone; RETURN A with the delay's values and one turned, which marks the project; its
  knob's card; the list of three; REVERB refused because return B holds it; CHORUS put there; RETURN B; MASTER
  with its bar and what the wheel says; its drive.

**Checked on the Move** (silent; the project put back byte for byte, Schwung's settings files as they were)

- `make move-check`: **55 checks, none failing**, from a clean start. One is new: in Session Mode, six clicks
  past CLIP, return A's second knob took its value from 0.450 to 0.470 and back; a page saw each as the
  project's own values (two small changes, no whole project), and nothing was late. The engine's longest block
  in the run: 1332 microseconds of 2902.
- Two runs before that one failed a check each, and neither was the engine's fault. The new check turned a
  stepped value three clicks, which is half a step: on the unit the knob and the page did what they should when
  watched directly, and the check now turns a value that moves by the click. Then the rerun found the first
  run's test sounds still in the project's folder, which the check of cleaning cannot have there. The check now
  refuses to start on a folder that is not clean, and says what to take out.

**Not checked**

- **By ear, and by a hand.**

**Not done**

- A return or the master switched off from the unit. The engine has no such switch for them.
- Locks on a return's values (the engine does not apply them; section 14).
- Pictures for the delay's, the reverb's and the master's values: plain bars still.
- More than one effect on a return, which would be the engine's to add first.

## 39. M6, fourth part: the sequencers and the tools on the Move (1 December 2026)

Stage 4 of `docs/M6-PLAN.md`. The engine has had three sequencers and six step tools since section 15; the Move
knew STEP only, and no tools.

![The sequencers and the tools](img/m6-seqs.png)

**Swapping the sequencer.** At the chain, Shift + a press on SEQ lists the sequencers the track can have, opened
on the one it has: STEP and TUMBLE, and on a kit LANES between them. A press swaps it (`SEQ_TYPE`); Undo brings
the old one back. The clip keeps what each sequencer plays of it, so nothing is lost by swapping. SEQ's box on
the belt is the sequencer's own: steps, rows of different lengths, or a five-sided thing with notes in it.

**LANES** is what a kit has from the start, which the Move had not been told: its box said `SEQ`. It says
`LANES` now, and inside it, after TRIG and CLIP, is a page LANE: the length (1 to 64 steps), speed and
direction of the chosen pad's lane, each beginning at `CLIP`, which is "as the clip has it". The steps past a
lane's own end are dark and have no job.

**TUMBLE**, as proposed in the plan and agreed:

- A pad played is a note dropped into the polygon, and sounds as it is played. The polygon holds twelve; the
  thirteenth is refused as `THE POLYGON` / `IS FULL`. A note dropped into a stopped track starts its clip, as a
  step put in does.
- Delete + a pad takes that pitch's notes out.
- The sixteen steps are dark and have no job (R3), and no steps row is drawn.
- With the wheel on it the screen is the polygon: turning, its notes moving, while the clock runs; standing
  still with its notes in rows when it does not. Its four values are on the knobs: SIDES, SPIN, GRAVITY, BOUNCE.
- A touch of the wheel says how many notes are in it, or that it is empty and how to fill it.

**Tools** are on Shift + Step 13, whose printed star lights with Shift, as a belt (`DESIGN.md` 3.5): EUCLID,
ROTATE, SHIFT, REVERSE, INVERT, DENSITY, a picture each. The wheel chooses; knob 1 is how much, lit where the
tool has a how much and dark where it has none; a press does it, once, and the belt stays for another press;
Back leaves. Each is one step for Undo, under the tool's name. On a kit a tool works on the chosen pad's row.
On another track ROTATE, SHIFT, REVERSE and thinning work on every note, and EUCLID and INVERT, which need
one row, take the note played last. Under TUMBLE they say `TOOLS WORK` / `ON STEPS`.

**How.** `SEQ_TYPE`, `LANE_SET`, `TUMBLE`, `STEP_TOOL` and `PARAM_SET` by a device's id are the commands a
page sends; nothing was added to the engine. A lane's three values are no device's, so the page LANE is
described in `core/ctl.c`.

**Checked on the desk** (`make check`: 356 checks, none failing; the recorded sound unchanged)

- `tests/seqs.txt`, 35 checks and 10 screens, all looked at: the Tools belt with knob 1 lit and knob 2 dark;
  EUCLID spreading four hits on a kit's row; ROTATE by three after its knob; REVERSE with knob 1 dark; Undo
  naming the tool; the list of sequencers on a kit; the LANE page, a lane six steps long, the seventh step's
  light off and its press doing nothing; a synth swapped to TUMBLE; three notes dropped in by pads; a step
  doing nothing; SIDES turned; the polygon turning and sounding; a pitch taken out with Delete; its page; and
  the tools refusing under TUMBLE.

**Checked on the Move** (silent; the project put back byte for byte, Schwung's settings files as they were)

- `make move-check`: **56 checks, none failing**, at the first run. One is new: on track 1, a kit with LANES,
  Shift and a press on SEQ, the wheel and a press made its sequencer TUMBLE; the first pad dropped one note
  into the polygon; Delete and that pad took it out; the list again put LANES back. A page saw each as a small
  change (four in all, no whole project), and nothing was late. The engine's longest block in the run: 1247
  microseconds of 2902.

**Not checked**

- **By ear, and by a hand.** In particular whether a pad always dropping a note is right in play: there is no
  way to try a note under TUMBLE without putting it in.

**Not done**

- `DESIGN.md`'s other tools (transpose, randomize, humanize, regrid, locks to automation, Bounce) and its other
  generators (Turing, Chords, Random Walk): the engine does not have them. Capture of what a generator played.
- A lane's hits spread evenly from the LANE page; EUCLID on the Tools belt does it for the chosen pad's row.
- TUMBLE's four values have plain bars for pictures.

## 40. From more hands on the page: the middle button, and a knob's words (1 December 2026)

Three things the owner found using the page.

- **A knob's value did not change in words until the knob was let go.** While anything was dragged the page did
  not read the devices' values again from its copy of the project, so that a knob would stay where the hand put
  it; the knob moved, and its words waited. It reads them at every tick now. A value being dragged stands where
  the hand has put it at once, and its words are the engine's own, a tick later.
- **Dragging the device rack with the middle button jumped about.** Not reproduced: a drag made of the browser's
  own pointer events follows the pointer dot for dot. What a real mouse does and those events do not is roll
  its wheel a little while its wheel is the button held down, and a roll moved the rack by itself, to be put
  back by the next move of the pointer. While anything is dragged a roll of the wheel now does nothing. With
  rolls put into such a drag the rack still follows dot for dot. **Whether this was the cause on the owner's
  mouse is not known until it is tried there.**
- **The clips could not be dragged with the middle button.** They scrolled by the wheel only. Everything that
  scrolls now also drags: the clips, the arrangement, the browser's list, the device rack, the notes, the lanes.
  The pointer shows a closed hand while a view is held.

Checked in a browser, silent, in a tab of my own: a knob held half way through a drag reads its new value
(the attack, 1 ms to 10 ms); the clips follow a middle-button drag; a wheel roll during a drag moves nothing and
after it moves the view. `make web-test` passes.


## 41. The rack's jump, found: drawn past its end for a frame (1 December 2026)

Section 40's guess was wrong. The owner said the rack still jumped, then that it jumped at the ends of its range.

- **What a real drag sent.** A recorder put in the owner's page for one drag showed a clean one: one press of
  the middle button, some 230 moves, one release; no roll of the wheel, no button let go, the canvas where it
  was. So the wheel was never the cause, and the mouse was not at fault.
- **The cause.** The rack laid its devices out from its place first and kept that place inside its range last.
  A drag past an end sets the place past the end; the frame that followed drew the rack past its end and then
  put the place right; the next frame with no move of the pointer in it drew the rack at its end. A move, and
  it was drawn past the end again. So at either end the rack sprang out and back for as long as the drag went
  on. The other views that scroll (the clips, the arrangement, the browser, the notes, the lanes) keep their
  place inside its range before they draw, and did not do it.
- **Why it was not found sooner.** My checks read the rack's place after the frame, where it had been put
  right, and not the picture. A check has to look at what was drawn.
- **The fix.** The rack's place is kept inside its range before anything is laid out from it, by the width it
  had the frame before, and again after for a rack that has just changed.

Found on the way, on the owner's display (one pixel a point, a window 1266 points wide): a dot was 1.98 pixels,
which the browser made by drawing most columns two pixels wide and some one, so a picture that slid shook a
little as its lines crossed the narrow columns; at 1.3 pixels a dot, much. Where a dot is not a whole number of
the display's pixels the screen is now drawn at the next whole number and the browser smooths it down to size:
every dot the same width, its edges a little soft. Where a dot is a whole number of pixels nothing is changed.

Checked in a browser, silent, in a tab of my own: before the fix, a row of the rack's picture read differently
on a frame with a move past the end than on the frame after it; after it, five frames in a row read the same at
the left end and at the right, and a drag inside the range still moves the rack. With the smoothing, every dot
of the screen is one even block of the canvas (264 320 of 264 320), and a press lands where it is made.
`make web-test` passes. The owner tried the rack after a reload: it holds still at its ends. **Not said: how the
smoothed dots look on the owner's display.**

## 42. M6, fifth part: a kit pad's own page on the Move (1 December 2026)

Stage 5 of `docs/M6-PLAN.md`. A page has had a pad's routing since section 16: its choke group, where it joins
the track's effects, its own sends. On the Move a pad had its sound's pages and nothing else.

![A pad's page, and what a pad holds](img/m6-pads.png)

**The page.** A kit's sound gains a last page, `PAD`, which is the chosen pad's strip: its level, its pan, its
sends to returns A and B, where it joins the effects, its choke group, on knobs 1 to 6. The name line says which
pad, `PAD 3`, since the six knobs are that pad's and no other's. Striking a pad chooses it, as before, and the
page is then that pad's. This is the plan's "select, then turn": pad and knobs are both under the right hand, so
holding one to turn the other was never possible.

The page is made of two devices. Level and pan are the pad's sampler's or drum synth's own values, so they are
live on the picture, and a held step locks them. The other four are the pad's routing, kept with the pad
whatever it holds; they go to the engine as a page sends them, by the routing's own id (`PARAM_SET`), and no
step can lock them: their knobs are dark and dead while a step is held.

**Where it joins** is a choice of five in the engine, whatever the track holds. On the Move the knob goes no
further than past the last effect there is, and says why it stopped: `The track has no effects to join after`,
or `That is past the last effect`. Its picture is the track's way to the mix with its four places on it: an
effect the pad passes solid, one it goes round outlined, an empty place a dot, and an arrow down where the pad
joins. The choke group's picture is a pad, struck through when it is in a group, with the group's number.

**What a pad holds.** At the chain, Shift + a press on a kit's sound lists `SAMPLE` and the drum synth's eight
sounds, opened on what the pad holds (`PAD_SOURCE`). The same gesture lists the sequencers on SEQ and an
effect's options on an effect. `SAMPLE` chosen where a sample is leaves the pad as it is. The pad's routing
stays through a swap.

**Found, and put right.** A pad chosen was said by its sample's name even when it held a drum synth; it is said
by what it holds. A pad that held a sample and now holds a drum synth could be left on the sample's front
item, which a drum synth has not got; it is put on the first page.

**Found, and left.** A swap of what a pad holds cannot be undone, here or in a page: undo keeps a track's
devices and a clip's notes, not a pad's device or its sound. A sample swapped away is not lost from the disk,
and is put back by loading it again. Giving a pad's device a step of undo is engine work of its own.

Checked on the desk: `tests/pads.txt`, 46 expectations (the page reached, each knob's value and words, the lit
knobs, another pad's own routing, a lock of the level and none of a send, the way in held to the effects there
are, the list and both swaps, the routing kept through them). `make check`: 357 ok, the recordings unchanged.
The Move's package builds. `web/move-check.mjs` gains a check, its 57th.

**On the Move** (1 December 2026, silent, `scripts/deploy.sh --test 0`): 57 of 57. The new one, with the unit's
own controls through the test hook: on track 1, a kit, a press and the wheel reach the third page of the sound;
knob 3 takes pad 1's send to return A from 0.000 to 0.020 and back; a page beside it is sent two small changes
and no whole project; no transfer is late for it. Over the whole run one transfer was late, counted before the
first check that watches for them began, as at each start; the longest block was 1227 microseconds of 2902. The
unit was put back as it was: its project byte for byte, the test's sounds and devices taken away by name, its
own software running, Schwung's three files unchanged. **Not checked: by ear or by hand on the unit, and what
the two new pictures look like on its screen.**

## 43. M6, sixth part: sound in, on the Move (1 December 2026)

Stage 6 of `docs/M6-PLAN.md`. The engine has recorded sound since section 29 and let the input into a track
since section 31, both from a page. The Move's own buttons did neither, and on an audio track a step wrote a
note that nothing played.

![An audio track, and Sampling Mode](img/m6-sampling.png)

**What the engine has decides what the mode is.** `DESIGN.md` 10 has every kind of track take a sample. The
engine records into an audio track's clip and nowhere else (section 29), so Sampling Mode is an audio track's.
On any other track the button says `AUDIO` / `TRACK ONLY`, with the sentence, and does nothing. A kit pad or a
sampler taking a recording is engine work first.

**Sampling Mode** (the Sampling button). A layer in the sense of R3: it takes the pads, the steps and the eight
knobs, and what has no job in it is dark and dead.

- The left sixteen pads are the track's sixteen clips, the first at the top left as Session Mode has its
  scenes. Pink: it can take a recording. White: the chosen clip. Red: the clip being recorded into, pulsing
  while it waits for its bar.
- A press on a pad chooses its clip and records into it (`AUDIO_REC`): at once while the clock stands, from the
  next bar while it runs. Any pad ends it, at once or at the coming bar. A pad held past the hold window ends
  it when let go (`DESIGN.md` 1.1). Delete + a pad drops it, and nothing of it is kept.
- The wheel chooses what is recorded: the input with both sides as one, its left, its right, or the mix. Not
  while a recording runs.
- Sampling again, Back, the mode button, or another track that is no audio track leaves the mode. A recording
  under way is ended and kept, not dropped.
- When a recording is over the screen says `RECORDED` and how long, in bars or steps, and the sentence is
  spoken, whoever began it: a page's recording is told on the unit as well. Undo is named for it:
  `UNDO RECORDING`.
- The screen is a tape recorder: two reels that turn while a recording runs, the sixteen clips as the pads lie
  (one that holds sound solid, the chosen one framed, the one being recorded into blinking), a speaker while
  the track hears the input, the level of what would be recorded, and in the name line what it is recorded
  from, `WAIT`, or the seconds recorded.

**The input heard, and the howl.** A press of the wheel in the mode lets the input into the track before its
effects (`ROUTE`, section 31), or takes it away; the side is the one chosen to record. The Move has a speaker
beside a microphone. Where the surface (or Schwung's note of it) says the Move's own speaker is playing, and a
line is not known to be plugged into the way in, the first press only warns, `HOWL RISK` / `PRESS AGAIN`, with
the sentence spoken, and nothing changes; a second press within four seconds does it. It warns and does not
refuse, for section 32's reason: what is plugged in may be more than the surface has said. Where the way out
is not known at all there is no warning.

**The recording's memory is not taken under the sound's lock.** Beginning a recording takes a minute of memory
and makes it silent: ten megabytes written. The Move's controls give their commands under the lock the sound
is made under (section 33), where that would hold up blocks. So the pad only asks; the control thread takes
and clears the memory after it has let the lock go, and gives the command under the lock afterwards
(`core/app.c`). In the simulator, which has no server beside it, the same step puts a finished recording away.

**An audio track outside the mode.** It has no notes: its steps and its pads are dark and dead, and its screen
has no row of steps. Its sound on the belt is LOOP, which gains a front item as the sampler has: the sound the
chosen clip plays, as its waveform and its name, or `NO SOUND`. A press there opens the browser. The sound
chosen goes into a place of the track's sixteen that no clip plays, as a recording does, and the chosen clip
plays it (`PAD_FILE`, then `AUDIO_CLIP`); Undo gives the clip back what it played, `UNDO CLIP SOUND`.

**Tradeoffs taken**

- *An audio track only*, as above.
- *Not built, of `DESIGN.md` 10:* gain, a threshold, a set number of bars, Grab (Shift + Sampling says
  `GRAB` / `NOT YET`), Bounce, the trim card, a single track or a send as what is recorded. Each wants something
  of the engine first.
- *The input's lateness on the Move is still taken as nothing* (section 29): a recording of the input made
  against the metronome sits late by a figure nobody has measured.
- *The warning needs the surface's word.* With the way out not known there is none; with it known wrongly the
  warning is wrong the same way.
- *An audio track's belt still has SEQ on it*, with a step sequencer's pages, though it has no steps. The clip's
  page there (its length, its speed) is an audio clip's too, so it was left; the TRIG page has no job.
- *A hold-to-record with the clock running ends at the coming bar*, not at the release, as every recording
  under the clock does.

**Checked on the desk**

- `tests/sampling.txt`, 66 expectations: the refusal on a synth track; an audio track's dark steps and pads; the
  front item, the browser, a sound into the clip and its undo; the mode's lights (pink, white, red, the
  button); the wheel's four choices; the warning, the second press, and no warning with a jack in; a recording
  begun and ended with the clock standing (8 steps for a second at 120), one held and let go, one dropped, one
  from a bar to a bar with its clip playing on, one ended by Back and kept; `UNDO RECORDING`.
- `make check`: 358 ok, the recordings of the seven scenes unchanged. The Move's package builds.
- `web/move-check.mjs` gains a check, its 58th.

**On the Move** (1 December 2026, silent, `scripts/deploy.sh --test 0`): 58 of 58. The new one, with the unit's
own buttons through the test hook, on track 8, which the checks before it had made an audio track: Shift and a
track button chose it; Sampling opened the mode; a press of the wheel warned, `HOWL RISK`, the Move's own
speaker being its way out, and let nothing through; the wheel chose the mix; a pad began a recording and the
same pad ended it, from a bar to a bar, the clock running: clip 7 is 16 steps and plays a sound the Move
stored in the project's folder itself. A page beside it was sent small changes and no whole project. No
transfer was late in the whole run, the memory's taking included, and the longest block was 1228 microseconds
of 2902. The unit was put back as it was: its project byte for byte, the test's sounds (both recordings among
them) and devices taken away by name, its own software running, Schwung's three files unchanged. **Not
checked: by ear or by hand. No real input has been recorded with the Move's own buttons, the input has not
been heard through a track on the unit, and the second press past the warning has not been tried there.**

## 44. M6, seventh part: presets and kits on the Move (1 December 2026)

Stage 7 of `docs/M6-PLAN.md`, its first half. Section 28 gave the engine presets and kits and left them in the
browser: "A Move with no page beside it cannot list or load a preset yet. The commands are there for it; the
folders and the Move's own screens are not." These are the folders and the screens. Projects are the second
half, proposed in the plan and not built.

![The sheet, the list, and a kit's question](img/m6-keeping.png)

**The engine writes what it reads.** Until now only the page made a preset's or a kit's text, from its own copy
of the project. The core does it too (`st_preset_text`, `st_kit_text`, `core/store.c`), with the code that
writes a device into a project's file. So the text is the same text, and `PRESET_LOAD` and `KIT_LOAD` read it
as they read a page's.

**Where they are kept.** Under the host's data folder, belonging to no project:
`presets/<DEVICE>/<NAME>.json`, a preset's own text, which a page takes in as it is; and
`kits/<NAME>/kit.json`, a kit's own text, with `sounds/` beside it. A preset is filed by its device's kind, so
the list for a device is the presets that fit it. In a file's name a space is an underscore, and nothing but
letters, figures, the underscore and the dash is let into one: a name cannot lead out of its folder.

**A kit's sounds** follow section 21's rule as a page's kits do. A pad that points at a file goes on pointing
at it. A sound the project stores (`proj:NAME`) would be lost to any other project, so it is copied beside the
kit when the kit is kept, and copied into the open project's `sounds/` before the kit is loaded there. A stored
sound's file is named for what it holds, so one of that name already there is that sound.

**No file under the sound's lock.** The controls ask (`C.lib_ask`), and the control thread does it after it has
let the lock go (`core/app.c`, `lib_step`): the folder read for a free name, the file written or read, the
text read into a preset or a kit. Only the project is looked at, and the command given, under the lock. The
list itself is a folder's names read where the sample browser reads its own, which is under the lock, as that
one is.

**On the unit** (`DESIGN.md` 6.8, as far as it goes):

- At the chain, Shift + a press on a synth's sound opens its sheet: `LOAD`, `SAVE AS`. On a kit's sound:
  `PAD SOURCE` (stage 5's list, now a step further in), `LOAD KIT`, `SAVE KIT`. On an effect the two join its
  options after `REMOVE`.
- `SAVE AS` and `SAVE KIT` make the name themselves, as Move does: the device's name, or `KIT`, and the first
  number not taken. `SAVED` / `SUB 1`.
- `LOAD` lists the presets of that device. A press loads one (`PRESET_LOAD`), which is a step of undo:
  `UNDO PRESET`. With none to list it says so, and how one is made.
- `LOAD KIT` lists the kits. A kit's loading empties the undo journal (section 28), so the first press only
  says `NO UNDO` / `PRESS AGAIN`, with the sentence, and a second within four seconds loads it.
- Delete + a press in either list forgets the one under the wheel: `FORGET IT?` / `PRESS AGAIN`, then gone, a
  kit with its sounds.
- The words on the sheet are the design's own, `LOAD` and `SAVE AS`. `LOAD PRESET` is eleven characters and the
  list's line holds ten at its full size.

**Tradeoffs taken**

- *No name of one's own.* There is no keyboard on the unit yet (`DESIGN.md` 5.1 means Move's wheel keyboard).
- *Of the sheet's five entries, two.* Save over the preset it came from, Init and Revert want the device to know
  which preset it came from, which nothing records yet. So there is no front item with the preset's name either.
- *A synth's list is its own kind's.* A preset of another synth would make that the track's instrument, which
  the command does; the list does not offer it.
- *No preset of a sampler or of one pad*, which carry a sound; no rack; no bus chain.
- *Two libraries.* A page keeps its own in the browser; the Move's is on the Move. A preset's file from the
  Move goes into a page by FILE > TAKE IN. A kit's does not yet: the page takes kits in a zip.
- *A list reads its folder under the lock*, as the sample browser does. With hundreds of presets of one device
  that would want moving.

**Checked on the desk**

- `tests/keeping.txt`, 47 expectations: a synth's sheet; no presets yet, said; a value turned, saved as
  `SUB 1`, turned further, the preset loaded and the value back, Undo and it is as before the load; an effect's
  preset the same way, into the effect that is there; a kit kept, its pad's choke group changed, the kit loaded
  on the second press and the group back; the kit forgotten on the second press; no kits, said.
- `make lib-test` is new, 9 checks, the whole core with files and no surface: a synth's preset and a kit as
  the core writes them are read back value for value; an audio track has none; a name made ready, a file
  written, listed, read back the same, the next name, forgotten; `presets/../../elsewhere` and a preset called
  `../../evil` stay inside the folder; a stored sound copied beside a kit, brought into another project once
  and not twice; a kit forgotten with its sound and its folder.
- `tests/pads.txt` follows `PAD SOURCE` one step further in. `make check`: 368 ok, the recordings unchanged.
  The Move's package builds.
- `web/move-check.mjs` gains a check, its 59th.

**On the Move** (1 December 2026, silent, `scripts/deploy.sh --test 0`): 59 of 59. RemoteFM1 was running on the
unit and holding its surface; the owner said to close it, and it was asked to stop (it catches that signal),
was gone in 750 milliseconds, and the Move's own software came back before anything of Feverdream's was
started. The new check, with the unit's own buttons through the test hook:

- Track 1's kit was kept as `KIT 1`: `kits/KIT_1/kit.json` on the Move's disk, and beside it **the two sounds
  the project stored for that kit's pads**, which earlier checks had sent up from the desk. That is the first
  time a kit's stored sounds were copied by the unit itself.
- A pad's send was turned; the kit loaded again, asked twice, put it back as a page beside the unit saw it.
- The kit was forgotten, asked twice, and its folder was gone.
- Track 2's synth, a PLUCK by then, was kept as `PLUCK 1` (`presets/PLUCK/PLUCK_1.json`) and forgotten.
- No transfer was late for any of it. One was counted in the whole run, at the start as before; the longest
  block was 1241 microseconds of 2902.

The unit was put back as it was: its project byte for byte, the test's sounds and devices taken away by name,
the library's two empty folders taken away, its own software running, Schwung's three files unchanged.
RemoteFM1 was left closed. **Not checked: by hand. A preset loaded on the unit was not checked there (the
simulator's script does it); nor a kit taken into another project on the unit.**

## 45. M6, seventh part, second half: projects on the Move (1 December 2026)

The second half of stage 7 of `docs/M6-PLAN.md`. Section 21 made a project a folder and left one of them.
There can now be as many as the disk holds.

![The projects, and forgetting one](img/m6-projects.png)

**On disk.** A folder each under the data folder's `projects/`, holding `project.json` and `sounds/`, as
`default` always did. A one-line file, `projects/.open`, names the open one; at the start that is the project
read, and with the file missing, or naming a folder that is gone, it is `default`. A unit that has never
switched has no such file and starts exactly as before. A folder's name is letters, figures, the underscore
and the dash; nothing else is taken as a project's name, so none leads out of `projects/`.

**Opening another** (`core/app.c`, `proj_step`). In this order, and the order is the point:

1. The other project's file is read and made a project, outside every lock. If it is not one, nothing more
   happens.
2. With the file's lock held from here to the end: the project being left is copied and saved whole into its
   own folder. If that fails, it is not left.
3. The host is pointed at the other folder and the note of the open one is written.
4. The project is put in by `PROJECT_LOAD`, under the sound's lock, as a page's opening does it. The sounds
   follow, each project's stored sounds being in its own folder.
5. If the engine refuses, the host is pointed back.

`NEW` is the same with the engine's own empty project. Nothing of it happens while a recording is under way or
waiting to be put away.

**The fault this had to be built against.** On the Move two threads save: the control thread says a save is
due, and the server's thread writes the file from its own copy of the project, brought across a little at a
time (section 32). Just after another project is opened that copy is still the project that was left. Written
then, it would go into the folder of the one just opened, over that project's file. So an opening sets a hold:
nothing is saved from a copy until the copy is at least as new as the opening, by the engine's revision, which
the server's thread now passes with its copy (`fd_save_pending_at`). The hold is set and looked at under the
file's own lock, so a save that was already waiting for that lock when the opening began sees it too.

**On the unit** (`DESIGN.md` 5.1 is Move's Set Overview on the pads; this is a first cut on the wheel):

- Setup, on Shift + Step 2, gains `PROJECTS` after its two entries.
- The list is the projects by name, a space where the folder has an underscore, then `NEW` and `SAVE COPY`. It
  opens on the open one, and the voice says so: `DEFAULT, open`.
- A press on a project opens it: `OPENED` / its name. On the open one: `ALREADY` / `OPEN`. Nothing is asked,
  since the one being left is saved first.
- `NEW` makes `PROJECT 1` (the first number not taken) and opens it, empty.
- `SAVE COPY` saves the open project and copies its folder, its stored sounds too, as `PROJECT 2`, and stays
  in the one it was in: `COPY KEPT`.
- Delete + a press forgets the project under the wheel: `FORGET IT?` / `PRESS: YES`, with the sentence, and a
  second press within four seconds takes its file, the one before it, its sounds and its folder. On the open
  one it says that it cannot be.
- The controls start afresh in a project opened: the wheel on the sound, no page turned, no mode left on.
- **How the unit speaks goes with the person.** Speech is kept in the project's file, so a new project came up
  silent. An opening now carries the mode across.

The second line of the asked-twice messages was `PRESS AGAIN`, eleven characters, which the screen drew small.
It is `PRESS: YES` now, in the four places it is used (the howl, a kit, forgetting a preset or a kit, forgetting
a project).

**Tradeoffs taken**

- *A megabyte is copied under the sound's lock at an opening*, to save the project being left. That is the
  hitch section 32 took out of ordinary saving. An opening stops the sound anyway.
- *The folder the host points at is changed while other threads may be reading its name*: a sound being
  fetched by a page, or put away, in that instant could look in the wrong folder and not find it. An opening is
  refused while a recording is about; nothing guards a page's upload.
- *A copy is of what is saved.* It is saved first, so that is the project as it stands.
- *No name of one's own*, no colours, no pads: the list on the wheel.
- *A page cannot list or switch projects.* It sees the whole project change when the unit switches.

**Checked on the desk**

- `tests/projects.txt` and `tests/projects2.txt`, 43 expectations, the second run on the first's data folder:
  the list and what the voice says of the open one; a new project, empty; steps put in it; the open one
  pressed; the first opened again with what it held; a copy kept; the open one not forgotten; another
  forgotten on the second press; the copy opened, holding what the first held, and a step added to it alone.
  Started again, Feverdream is in the copy with that step, and the first project still holds what it held.
- `make lib-test` has three more, 12 in all: a copy is a project of its own with its stored sound; the open
  one is never forgotten and `..`, `a/b`, `.open` and `../presets` are no project's name; the project that was
  open is the one opened at the next start, and a note naming a folder that is gone falls back to `default`.
- `make check`: 373 ok, the recordings unchanged. The Move's package builds.
- `web/move-check.mjs` gains a check, its 60th, and it is the one that matters: on the unit the two threads
  are real. It gives each project a tempo of its own and reads both files seconds after each opening.


**On the Move** (1 December 2026, silent, `scripts/deploy.sh --test 0`): 60 of 60. The new one, with the unit's
own buttons through the test hook and a page beside it:

- The first project's tempo was set to 137 and its file held 137.
- `NEW` made `PROJECT_1` and opened it, empty, at 120; the page was sent the whole new project. Its tempo was
  set to 99, and its file held 99.
- **Seconds later the two files held 137 and 99.** The first was opened again, at 137, and seconds after that
  they still held 137 and 99. So with both threads saving, neither project's file took the other's.
- The new one was forgotten, asked twice; the projects' folder held `default` and the note of the open one.
- No transfer was late for it. One was counted in the whole run, at the start as before; the longest block was
  1224 microseconds of 2902.

The unit was put back as it was: its project byte for byte, the test's sounds and devices taken away by name,
the note of the open project and the library's empty folders taken away, its own software running, Schwung's
three files unchanged. **Not checked: by hand; `SAVE COPY` on the unit (the desk's checks do it); a power cut
in the middle of an opening.**

## 46. Speech is the host's own setting, not a project's (1 December 2026)

The owner's word, on reading section 45: how the unit speaks "should be a global non project setting". It was
kept in the project's file, which is why a new project came up silent, and section 45 only carried the mode
across at an opening.

- **Where it is kept.** `<data>/settings.json`, beside the projects: `{"feverdream-settings":1,"speech":N}`.
  The control thread writes it whenever the mode changes, whoever changed it (the unit's Setup, or a page's
  command), where files may be written.
- **A project leaves it alone.** `PROJECT_NEW`, `PROJECT_DEMO` and `PROJECT_LOAD` keep the mode that is set. A
  project's file may still name one, from before; it is not taken. The command is the same `SPEECH`, and its
  description says whose it is.
- **Coming across from before.** Until the setting has been kept once, the mode at the start is what the
  project's file says, as it always was, and that is then kept. So a person's mode is not lost by this change.
- **What is left as it was.** The project's text still has the field, since that is how a page beside a host
  is told the mode. It says the host's mode at the time, and is not read back.
- Section 45's carrying of the mode across an opening is taken out again: it is not needed.

Checked on the desk: `make lib-test` has one more, 13 in all: with nothing kept the setting reads as not kept;
kept as 2 it reads 2; with the mode at 2, a new project leaves it 2, and a project opened whose file says 0
leaves it 2. `tests/projects.txt` goes on being spoken to through a new project and the first opened again.
`make check`: 374 ok, the recordings unchanged. The Move's package builds. **Not checked: on the unit.** A run
there will write `settings.json` into the Move's data folder, a file it has not had; the check's clearing up
has to take it away again.

## 47. M6, eighth part: routes on the Move (1 December 2026)

Stage 8 of `docs/M6-PLAN.md`, and its last. The engine has had routes between tracks since section 17 and
routes to and from outside since section 31, set from a page's ROUTES tab. The Move's own controls had none.

![The ROUTES page, unrouted and routed](img/m6-routes.png)

**Where.** `DESIGN.md` 6 puts a track's output and input on MIX. MIX on the belt gains a second page, `ROUTES`:
a press on MIX enters it, the wheel turns to the page. Five routes on five knobs; an audio track, which has no
notes, has two.

| Knob | Is | Its choices |
|---|---|---|
| 1 `OUTPUT` | where the track's sound goes | `MASTER`, or into a track before that track's effects |
| 2 `NOTES TO` | which other track's instrument its notes also play | `NONE`, a track |
| 3 `MIDI OUT` | its notes out of the Move as MIDI | `OFF`, a channel 1 to 16 |
| 4 `MIDI IN` | which notes from outside it plays | `CHOSEN` (those meant for the chosen track, while it is), a channel always, `ALL` |
| 5 `INPUT` | the sound coming in, heard through the track | `OFF`, `BOTH`, `LEFT`, `RIGHT` |

**They are no device's values.** Each is made and taken away by `ROUTE`, the command a page sends. On the Move
they are numbered apart from MIX's own values and their knobs have a target of their own (`DV_ROUTE`), as a
pad's routing has, so a held step cannot lock one.

**What the engine would refuse is stepped over.** A track cannot feed itself, and a route that would make a
loop is refused (`m_route_why`). A knob that stopped dead at the first refusal could not reach what lies past
it, so a turn goes on to the next choice the engine would take. When there is none further that way, nothing
changes and the engine's own sentence is said: `A track cannot feed itself`.

**The input beside the speaker.** Turning `INPUT` on where the Move's own speaker is playing and no line is
known to be plugged in warns first, `HOWL RISK` / `TURN AGAIN`, and a second turn within four seconds does it:
section 43's guard, on a knob.

**The pictures.** What travels is at one end, a wave for sound and a note for notes. Where it goes to or comes
from is at the other: a square with a track's number, or `M`; a round plug for MIDI, with its pins while a
channel is set; a jack for the sound coming in, with `L` or `R` over the arrow for one side. The arrow is there
when the route is. Notes played from outside only while the track is chosen have a broken arrow.

**Tradeoffs taken**

- *A route is no step of undo*, here as in a page: the engine keeps none for one.
- *Tracks are named by number in the choices*, `TRACK 3`, not by their names: the names are the project's and
  change, and a choice's words are fixed.
- *MIDI in and out are the Move's USB port*, as section 31 has them. Which port is not a choice.
- *Returns are not routes.* What a track sends to A and B is on MIX's first page, and in Session Mode.

**Checked on the desk**

- `tests/routes.txt`, 39 expectations: the page and its lit knobs; the sound into track 1, then past itself to
  track 3, and back over itself to the master; notes to a track and to none; MIDI out on a channel; MIDI in on
  a channel and back to the chosen; the input warned of, then let in, then one side; the kit's sound into
  track 2, after which track 2's sound into the kit would be a loop and is stepped over; on track 8 the knob
  at track 7 has only itself above it, and says so; Undo leaves a route as it is.
- `make check`: 375 ok, the recordings unchanged. The Move's package builds.
- `web/move-check.mjs` gains a check, its 61st.

**On the Move** (1 December 2026, silent, `scripts/deploy.sh --test 0`): 61 of 61.

- The new check, with the unit's own wheel and knob through the test hook: on track 1 the wheel went to MIX, a
  press entered it, the wheel turned to ROUTES; knob 2 made the track's notes also play track 2 (itself stepped
  over; the unit's state read `0/2/0/0/0`), and turned back they played no other. A page beside it was sent two
  small changes and no whole project. No transfer was late for it.
- **Section 46's setting on the unit.** The Move had no `settings.json`. Two seconds after the start it held
  `{"feverdream-settings":1,"speech":0}`: the mode the project's file named, kept as the host's own. Through
  the run the speech check set the mode and put it back, and the file ended as it began.
- One transfer was late in the whole run, at the start as before; the longest block was 1215 microseconds of
  2902.

The unit was put back as it was: its project byte for byte, the test's sounds and devices taken away by name,
the settings file, the note of the open project and the library's empty folders taken away, its own software
running, Schwung's three files unchanged. **Not checked: by hand; the other four routes on the unit (the desk's
script does them); the speech mode kept across a restart on the unit (the desk's check does it).**

**M6, as it stands.** All eight stages of `docs/M6-PLAN.md` are built: the controls on commands, speech, the
belt with effects, Session's belt with the returns and the master, the sequencers and the tools, a pad's own
page, sound in, keeping (presets, kits and projects), and routes. What `DESIGN.md` has and the Move still has
not is listed under each stage's "Not built" in the plan: among them a name of one's own (there is no keyboard),
recording into a kit pad or a sampler, Grab and Bounce, undo for a pad's device and for a route, Move's Set
Overview on the pads, and everything the plan left out from the start (macros, MIDI effects, chords,
automation recording). Nothing in M6 has been tried by ear or by hand on the unit by me: every check on the
Move was silent, through its test hook.

## 48. From the owner's hands on the Move: a kit's pads, lit (1 December 2026)

The first two things the owner found, running it on the unit: a kit's pads did not light as they were triggered,
and the chosen pad's colour was not obvious. The owner pointed at the kit in RemoteFM1 for Move as the one to
learn from.

**What that kit does** (its `docs/design/KIT-SPEC.md`, "the pads' lights", and `rfmv_kit_leds`): a pad with a
sound is its colour, dim; bright while it sounds, for 150 milliseconds after its note; the chosen pad white; a
pad held white; an empty pad dark. Dim is a third of bright. It can be a third because it gives each light an
exact colour, as red, green and blue, by the surface's own message.

**Why Feverdream's were hard to read.** It lit pads from the surface's palette of 128 colours: the chosen pad
the track's colour, the others the palette's dimmer one of that hue. On the unit those two are close. And
nothing lit a pad when it sounded, though the engine has counted each pad's strikes for the page since
section 28.

**What changed**

- **Exact colours** (`led_rgb`, `core/app.c`): `F0 00 21 1D 01 01 3B <0 a note's light, 0x10 a controller's>
  <number> <red, green, blue: each its low seven bits, then its high bit> F7`, the message RemoteFM1 for Move
  sends. Sixteen bytes, six packets, queued whole or not at all. What is taken for a transfer never cuts a
  message of several packets in two. The palette still lights everything else, and a pad goes from one to the
  other as the view changes.
- **A kit's pads in Note Mode** (`core/leds.c`): a pad that holds a sound is the track's colour at 80 parts of
  256; bright, at the track's full colour, for 150 milliseconds after it is struck, by the sequencer, a pad, a
  key or another track's notes (`d_pad_hits`); the chosen pad white; a pad held white; a pad on a held step
  white; a sampler pad with no sound dark. The right sixteen, which are the chosen pad at sixteen strengths,
  are white from dim to bright, the harder the brighter.
- A track's colour is kept as red, green and blue beside its palette number (`FD_TRACK_RGB`).

**Tradeoffs taken**

- *The chosen pad stays white while it sounds*, as in RemoteFM1's kit: its hits are seen on the sixteen steps
  below, which are its own. If that is missed on the pad, white could give way to the track's colour for the
  150 milliseconds.
- *One colour a kit, not one a row.* RemoteFM1's four rows are four tracks, each with its colour. A Feverdream
  kit is one track, and a pad's colour says whose it is.
- *Only a kit's pads are exact so far.* The steps, the session's clips and a synth's pads are still the
  palette's.

**Checked on the desk**: `tests/kitpads.txt`, 19 expectations, in exact colours: the chosen pad white and the
others the track's orange at a third; the right sixteen from `242424` to `BABABA`; a pad held white, and chosen
when let go; a pad on a held step white; with the clock running, pad 1 bright at its hit, dim 250 milliseconds
later, bright again at its next; Setup and Session Mode back on the palette, and the kit's colours again after.
The simulator has `rgb` beside `led`. `make check`: 376 ok, the recordings unchanged. The Move's package builds.
**Not checked: on the unit.** Whether a third reads as dim enough there, and whether six packets a pad keeps up
when a busy kit lights many at once, are for the unit to say.

## 49. From the owner's hands, second round: what is chosen, in step; and four smaller things (1 December 2026)

Five things the owner found with the unit and the page side by side.

**1. What is chosen was each side's own.** A pad chosen in the page was chosen on the Move, but not the other
way; a track or a device chosen on one was not chosen on the other. The owner: "Select a track or device in the
DAW, it should update and be selected on my Move. Select a device or track on the Move, it should be selected
in the DAW."

- **The choice is the project's now**, as a kit's chosen pad and a track's chosen clip already were: the chosen
  track (`trk` in the project's file) and each track's chosen device (`dev`: 0 the sequencer, 1 the sound, 2 to
  5 the effect in that place, 6 MIX). Two commands set them, `TRACK_CHOOSE` and `DEVICE_CHOOSE`. So a choice
  reaches every client as any change does, and is there when the project is opened again.
- **Whichever side moved since the two last agreed wins.** The Move's controls and the page each remember what
  was last agreed. A move of their own is sent; another's is taken up. The Move's commands are applied at once,
  so it cannot mistake its own for another's. A page's take a moment to come back in its copy of the project,
  and until one has (or a second and a half have passed) the page does not take the old value for somebody
  else's choice. Without that a page chose a track and sprang back: found with two pages on one engine.
- **On the unit** a track chosen elsewhere is shown and said as its own track button would; a device chosen
  elsewhere brings the belt up on that box and says it. The `+` on the belt is the unit's alone. A device in a
  place that holds no effect is left unchosen.
- **In the page** a kit's rack, its pad's device and the pad's routing are all "the sound" to the Move. The
  returns' and the master's devices are the page's own view.
- **A fault found on the way.** The two commands were written above the last line of `core/cmd.def`, and the
  count of commands is one more than the last line's number. They were past the count, so the list of commands
  a host gives a page left them out and no page could send them. They are the last lines now.

**2. A kit's chosen pad did not flash when it sounded** (section 48 kept it white, as RemoteFM1's kit does). It
is white at rest and its track's colour, bright, for the 150 milliseconds after it is struck.

**3. An envelope's card showed an envelope the sound did not have.** A knob of an envelope shows the whole
envelope with its own part drawn heavy; the other three parts were a fixed shape. They are the device's own
values now, read from the same device (`env_said`, `core/ui.c`): the filter's four or the amplifier's four.

**4. Session Mode on the Move lit slots that hold nothing.** Opening a project marks each track's chosen clip
as in use, and the Move lit every slot in use; the page shows a clip only where there is something in it. The
Move asks the page's question now (`c_clip_has`): notes, locks, a polygon's notes or a sound. An empty slot is
dark, cannot be copied or deleted, and pressed it is chosen and its track stops.

**5. Its name in Schwung's list of tools** is `Fever Dream`.

**Checked on the desk**

- `tests/chosen.txt`, 22 expectations, with the simulator acting as a page beside the unit (`page track`,
  `page device`, `page pad`): the unit's track, wheel and pad are sent; a page's track (and one in the other
  bank), device and pad are taken up; an effect's place with no effect is left; the `+` sends nothing.
- **Two pages of my own on the desk host**, in a browser: a track chosen in one was chosen in the other, with
  its devices shown; a third client's choice of a device, of a track and of a kit's pad was taken up by a page.
- `tests/kitpads.txt` has the chosen pad's flash. An envelope's card was drawn with two different envelopes
  set and differs as they do.
- `make check`: 377 ok, the recordings unchanged. `make cmd-test` sends both new commands. The Move's package
  builds. `web/move-check.mjs` gains a check, its 62nd.
- **Not checked: on the unit, and by the owner's eye.**

## 50. The Drum Rack, dialled in: two banks, empty pads, pads moved by hand (1 December 2026)

The owner asked for the Drum Rack to work as Ableton Live's does: banks at the left, pads that start empty, a
pad dragged to another to move or swap it, Alt to copy, Delete to empty, and the rack drawn glued to what its
pad holds. They chose **two banks, 32 pads** (Live has eight banks; sixteen pads were too few), the Move's Plus
and Minus to go between the banks, and a layout on the Move in which both halves of the pads are the kit's.

**What was built**

- **Thirty-two pads** (`FD_NPAD`, `core/core.h`), notes 36 to 67. A new kit has its sixteen starter sounds in
  bank 1 and bank 2 empty. A pad that holds nothing is a sampler with no sound named (`m_pad_empty`). An empty
  pad of bank 2 is not in the project's list of devices (`m_pad_listed`), so a kit made before this has the
  same devices, the same ids, the same file and the same reckoned cost as it had. Bank 1's pads are always
  listed, empty or not.
- **Three commands** (`core/cmd.def`, the last lines): `PAD_CLEAR`, `PAD_SWAP`, `PAD_COPY`. A swap exchanges
  two pads whole (what each holds, its settings, its routing, its ids, its loaded sound); a copy makes the
  target a second pad like the first, with ids of its own. The clip's notes stay on their pitches, as in Live:
  a pad moved is played by whatever notes are at its new place.
- **The page's rack** (`drawRack`, `web/js/main.js`). Two bank tiles at the left, the lower notes below, each a
  small picture of its sixteen pads: which hold a sound, which is chosen, which is sounding. A click shows a
  bank. An empty pad is dark with its note's name. A pad dragged onto another changes places with it (so onto
  an empty pad it has moved); held over the other bank's tile for a third of a second, that bank's pads come
  up under it; with Alt held it is copied instead, and the tag under the pointer gains a `+`. Delete, with the
  rack or the pad's device chosen, empties the chosen pad. The computer's keys play the bank shown. The sounds
  a page keeps for pads follow a swap, a copy and an emptying.
- **Glued** (`gluedPanel`). The rack, the chosen pad's device and that pad's routing are one run: the sides
  that meet are square and share one line, the outer corners round. An empty pad's device says how to fill it
  and offers a drum synth.
- **The rest of the page for 32**: the step strip, the LANES panel (the eight lanes the chosen pad is among),
  the note editor's rows, the lane editor, the pads struck, a kit's loading.
- **The Move.** Plus and Minus go between the banks: the chosen pad goes to the same place in the other bank,
  and the left sixteen pads show the chosen pad's bank. So the bank is not a thing of its own to keep in step:
  it follows from the chosen pad, which the page and the unit already share (section 49). Plus is lit when
  there is a bank above, Minus when there is one below. The pads' own page (Shift + step 8), dead for a kit
  until now, has the kit's two layouts on knob 1: `16 PADS` (the bank shown, and the chosen pad at sixteen
  strengths on the right, as before) and `32 PADS` (bank 1 on the left, bank 2 on the right). The layout is
  kept with the track in the project. An empty pad is dark, and chosen it is white; its name is said as empty.

**Tradeoffs taken**

- **Emptying, swapping and copying a pad are no step of undo**, as a pad's source, a kit's loading and a
  route are not. The page says so where it loses something (a copy over a sound, an emptying).
- **Memory.** A project in memory grew from 996,388 to 1,037,348 bytes (4.1 percent) for the second bank.
- **The bank is the chosen pad's.** Looking at the other bank on the unit chooses a pad there. On the page a
  bank can be looked at without choosing anything; the next pad chosen anywhere brings its bank back.
- **In `32 PADS` there are no strength pads**: a pad plays as hard as it is struck.
- **A track changed to a kit, or from one, starts with the first layout** of its new kind, since the two
  kinds' layouts share one number.
- **Not built**: a pad's own mute and solo (the M and S on a filled pad in Live). They need the engine.

**Checked on the desk**

- `tests/banks.txt`, 36 expectations in the simulator: Plus and Minus and their lights, the chosen pad's place
  kept across banks, no third bank, an empty pad dark and a chosen empty pad white in exact colours, the
  layout page's words, both layouts' pads and lights, a step entered for a pad of bank 2.
- `make dev-test` (6 checks of the pads' listing), `make cmd-test` (sends the three commands).
- **In a browser, a page of my own, silent**: a pad dragged onto another (the two changed places, and the
  words said so); a pad carried over the other bank's tile and let go on an empty pad there; Alt-drag made a
  copy; Delete emptied the chosen pad; a drum synth put on an empty pad; a key played the bank shown; the
  glued corners looked at enlarged.
- `make check`: 384 ok, the recordings unchanged.
- **Not checked: on the unit; a sound file of the page's own moved between pads and the page reloaded; a kit
  saved with pads in bank 2 and loaded again from the page's library; by the owner's hand and eye.**

## 51. A clip recorded where there was none; the step views page (1 December 2026)

The owner found no way to record a clip, and pointed at Live: an armed track's empty slots carry a record
button, and a click on one records a new clip there.

**What was there.** The record button wrote played notes into the chosen track's *playing* clip, and on an
audio track recorded sound into the chosen clip. An empty slot could not be made to play, so nothing could be
recorded into one. On the Move it was the same: Play started the chosen clip only if it held something.

**What was built**

- **The page.** The armed track is the chosen one, as before. Its empty slots carry a round record button.
  On an audio track it begins the recording of sound the record button begins, into that slot. On any other
  it launches the empty clip and switches record on (`recordClip`, `web/js/main.js`): what is played is
  written into it, and the clip grows a bar at a time while the recording goes on, one bar always ready ahead
  of the playhead, to sixteen bars. The slot is red and pulses, with the bars so far. Its button, the record
  button, the clock stopping or another clip of the track starting ends it: the clip is cut to the bar it had
  reached and plays on. Under TUMBLE, which has no steps, it says so and records nothing.
- **No new command.** The page sends `CLIP_LEN`, `LAUNCH` and `RECORD`, and watches the playhead it is sent.
  The tradeoff: the growing is the page's, so a page that is not being sent the playhead in time (a hidden
  tab) lets the clip loop at the length it has, and the Move's own controls do not grow a clip.
- **The Move.** With record on, Play starts the chosen clip though it is empty; and Record switched on while
  the clock runs and the track in hand plays nothing starts its chosen clip at the next bar, and says so. The
  clip keeps its length there.
- **The step views page.** The LANES and STEP panels and the step strip showed a clip's first sixteen steps
  only, so most of a recorded clip was out of sight (the owner's report: a kit's recording "not seen" under
  LANES. One bar recorded did show; the bars after it did not, under either sequencer). They show one bar of
  the clip now, follow the playhead while the clip plays, and the strip has the bar's number with a way to the
  others; a bar asked for by hand stays until the number is clicked or another clip is chosen.

**Checked on the desk**

- `tests/record.txt`, 17 expectations in the simulator: record then Play into an empty clip and a note played
  is in it; record switched on while the clock runs starts the chosen clip at the bar; with record off, Play
  starts no empty clip.
- **In a browser, a page of my own, silent**: a new clip recorded on the sampler track (4 bars, 13 notes, cut
  to the bar reached, playing on) and on the kit under LANES (3 bars, the panel and the strip on bar 3 of 3).
- **Not checked: an audio track's slot button with a real input (it calls what the record button calls); on
  the unit; a recording ended by the clock stopping or by another clip; by the owner's hand.**

## 52. Baking: what a sequencer plays, written out as steps (1 December 2026)

The owner asked for a way to bake a generative sequencer out to steps: TUMBLE, say, over eight bars.

**What was built**

- **A command, `BAKE`** (`core/cmd.def`, the last line): what track t's sequencer plays of clip c over 1 to 16
  bars becomes the clip's own notes. The engine runs the sequencer over the clip with no sound and no clock
  (`q_bake`, `core/seq.c`): the same code that plays, with the notes it would start caught instead, at the
  project's tempo. They are written as sixteenth steps with each note's own timing inside its step and its
  length. Chance, ratchets, conditions, step functions and the clip's live functions are played into the
  notes and taken off the clip, so nothing is played twice; a kit's lanes follow the clip again. Under TUMBLE
  the track's sequencer becomes STEP, which plays the result; the polygon is kept in the clip.
- **The playing is left as it was.** The track's playhead, its lanes, its polygon and the chance's own number
  are put aside and brought back.
- **The page**: Edit > Bake to steps, and the same in the sequencer device's swap list: 1, 2, 4, 8 or 16 bars.
  It says how many notes were written.
- **TUMBLE costs less**: a wall's direction was worked out for every note on every step of the polygon; it is
  worked out once a step now, the same numbers. Playing it live is cheaper by the same amount.

**Tradeoffs taken**

- **It is done at once, on the thread that makes the sound.** The sequencers keep their state per track, not
  per run, so a bake cannot be worked out beside the sound. The longest there is (sixteen bars of a full
  polygon at 60 beats a minute) took 2.0 ms on this computer, and a block is 2.9 ms. **On the Move it is not
  measured**, and that longest one may make a few blocks late, once, when the bake is asked for. A bake of
  STEP or LANES is a few hundredths of that.
- **Undo is two steps under TUMBLE**: the sequencer and the clip are kept separately.
- **A clip's locks are left on their steps**, and are right for its first pass only if it was baked from
  steps of the same speed.
- **Two notes of one pitch that fall on one step are one note**, and a step holds eight notes.
- **No way to it on the Move's own controls yet.**

**Checked on the desk** (`make seq-test`, six new checks)

- A bar of four steps baked to two bars is the same four, twice, on their steps.
- A bake of another clip while the track plays: the sound's hash is the same with it as without.
- Eight bars of TUMBLE: 89 notes heard, 89 baked, 89 again from the same start; the sequencer is STEP, the
  clip 128 steps, the polygon still there; STEP then starts 89 notes in eight bars. Two undos take it back.
- The longest bake timed (above). A clip that plays nothing is refused in words.
- **In a browser, a page of my own, silent**: the kit's clip under LANES baked to two bars from the Edit menu
  (20 notes), shown by the step views as bar 1 of 2.
- `make check`: 391 ok, the recordings unchanged (TUMBLE's scene among them).
- **Not checked: TUMBLE baked from the page by hand; on the Move, where its cost is not known; by ear.**

## 53. An Info box, and meters that hold their peak (1 December 2026)

Two things the owner asked for while trying the page.

- **The Info box**, as Live's Info View (`drawInfo`, `web/js/main.js`). A `?` at the left of the status line
  opens and shuts a frame at the lower left, under the browser and as tall as the devices. It says in full
  what the thing under the pointer is and does: the same words the status line has always had room for one
  line of. A device's own explanation is its `help`, shown there while the pointer is on the device and on
  nothing of its own, and is no longer written on the device: the STEP and LANES panels, the Drum Rack and
  an empty pad lost their instruction lines. It is open the first time; the choice is kept in the browser.
- **The mixer's meters** (`mixMeter`). In decibels now, from 48 under full level to 6 over. The highest
  reading is held as a line for a second and a half and then falls. A light at the meter's end goes red when
  the level has been over 0 dB and stays red until the meter is clicked; the tip gives the peak in decibels.
  The master's meter read the sound after the soft ceiling, which never lets more than full level through, so
  it could not have shown an over: it reads what arrives at the ceiling now (`core/dsp.c`). The sound is
  unchanged.

**Tradeoff.** A track's over is read by the page from the meter it is sent, which falls slowly (half in about
130 ms): an over shorter than the gap between two readings can be missed. The engine keeps no count of overs.

**Checked**: in a browser, a page of my own, silent: the Info box with a step's words and with the LANES
device's help; the meters with the demo's first scene playing, a held peak above the level. `make golden`,
`make audio-test`, `make web-test`: unchanged, passing. **Not checked: a level over 0 dB lighting the light
(nothing in the demo is that loud), the short mixer's sideways meter, by the owner's eye.**

## 54. The step tools in the clip editor (1 December 2026)

The owner asked for the step tools, a list under the Edit menu, to be a thing switched on inside the clip
editor. The editor's left column has a TOOLS switch beside LENGTH: on, the column shows the tools as buttons
(rotate and shift each way, reverse, invert, thin out, fill in, spread 3, 4, 5 or 7) and Bake to steps, in
place of the clip's live functions; off, the functions are back. The Edit menu's entry opens the Clip tab
with the tools shown. On a kit they work on the chosen pad's lane, as before. The choice is kept in the
browser. **Checked** in a browser, a page of my own: the column drawn with the tools, a tool's words in the
Info box. **Not checked: each tool pressed from there (they send what the list sent), and a column too short
for all six rows, which leaves the last ones out.**

## 55. A lane's end dragged, a lane's right-click list; and a fault of section 50 found (1 December 2026)

The owner asked, of the lane editor: drag at a lane's end to set its length, and a right-click to clear a lane
or put it back to its defaults.

- **The end of a lane is a handle** (`drawLaneEd`, `web/js/main.js`): the line where the lane's own steps end
  is taken hold of within three dots either side and dragged along, a step at a time, 1 to 64. A double-click
  gives it the clip's length again. The LEN cell is still dragged up and down.
- **A lane's right-click list**, on its name, its cells, its steps and its end: clear the lane (its notes out
  of the clip, `NOTE_DEL`, which the page had no sender for), reset to defaults (its length, rate and
  direction the clip's again), or both. Each is one step of undo.
- **A fault found on the way, mine, from section 50.** The page keeps a copy of a kit's lanes made from the
  project (`web/js/view.js`), and it still made sixteen while everything read thirty-two. The lane editor's
  grid was blank and its words said "step NaN", and the Drum Rack's pads did not light as they sounded: that
  copy also left out the engine's count of a pad's strikes, which the lights are read from. Both are put
  right. Section 50's check of the page did not open the lane editor, and no check draws it.

**Checked** in a browser, a page of my own, silent: the lane editor's grid drawn; KICK's end dragged from 16
to 12 steps; SNARE cleared from the list (2 notes out); KICK reset (16 again, its 4 hits back).
`make web-test`, `make host-test`: passing. **Not checked: the rack's pads lighting, by eye; undo of the list's
entries.**

## 56. The note editor: a note taken hold of (1 December 2026)

The owner asked for the Clip tab's notes to work as a piano roll does: a note dragged to another step or
pitch, a press and release that does not delete it, its length changed by dragging either end, a grid finer
than a step, the sequencer's rate chosen, and timing off the grid shown and kept.

**What was there already, in the engine.** A note has always had how far off its step it starts (23 parts of
24 either way) and a length in 24ths of a step, and a note played while recording is written with both. A
clip has always had eight rates. The page showed none of it: it drew every note on its step, whole steps
long, and a click on a note took it out.

**What was built**

- **`NOTE_MOVE`** (`core/cmd.def`, the last line): a note goes to another place and pitch with its velocity
  and length. The place is counted in 24ths of a step from the clip's start, so a move can be off the grid.
  And **`NOTE_EDIT`'s fifth value**: where a note starts, its end staying. Both refuse a place where a note of
  that pitch already is. A note that starts within a quarter of a step before a step is that step's note,
  early; any later and it is the step's it starts in, late.
- **The editor** (`drawClip`, `web/js/main.js`). Notes are drawn where they start and as long as they are. A
  press and release on a note chooses it (a white edge). Dragged by its body it moves along the steps and up
  and down the pitches, keeping how far off the grid it was; dragged by its end it is longer or shorter;
  dragged by its start, its start moves and its end stays. It is drawn where it would land and lands when it
  is let go: one command, one step of undo. A double-click or Delete takes the chosen note out. A click on
  nothing puts a note there, as before.
- **A grid**: sixteenths, thirty-seconds, or off (a 24th of a step), on a button beside the length.
- **The clip's rate** on a button beside PLAY: 1/16x to 2x, the engine's eight. Sixteen steps are still a page.

**Tradeoffs taken**

- **The finest timing is a 24th of a step**, about 5 ms at 120: what the engine keeps. With the grid off,
  that is the grid.
- **Two notes of one pitch cannot be on one step**, however far apart inside it: the engine names a note by
  its step and pitch.
- **A note cannot start more than 23 parts before its step**, so one moved to the very start of the clip
  starts on it.
- **The kit's lane editor is as it was**: a block a step, on or off.

**Checked**

- `make seq-test`, four new checks: a note moved keeps its velocity and length; a move onto another note is
  refused; a start pulled back leaves the end; a thirty-second long, and a little early of its step.
- **In a browser, a page of my own, silent**, on the demo's bass clip: a press and release left the note; a
  drag took it two steps on and two semitones up; an end dragged made a note three steps from two; with the
  grid at thirty-seconds a note was put half a step in, half a step long, and moved half a step; Delete and a
  double-click each took a note out; the rate set to 1/2x.
- `make check`: 395 ok, the recordings unchanged.
- **Not checked: a recording played off the grid seen in the editor; a drag of a note's start; the grid off;
  a kit's notes under STEP; a real mouse in the owner's hand.**

## 57. The browser in two columns, with marks to narrow by and a player (1 December 2026)

The owner asked for the browser to be split as Live's is: the kinds of thing on the left, the things on the
right with ways to filter them, and, for a sample, a small player with its wave under the list and a switch to
turn previewing on and off. They also asked for the Move's own samples and their User Library to be listed, and
for the Move's own browsing to be RemoteFM1's: those two are not in this section (see "Left for the next").

**What was built** (`web/js/main.js`)

- **Two columns.** Down the left: PRESETS and KITS (the person's own), SOUNDS, INSTRUMENTS, DRUM SYNTHS,
  SAMPLES, AUDIO FX, SEQUENCERS. On the right, the things of the chosen kind. The folding list is gone. The
  browser is wider (244 dots unless dragged, 190 to 330), and the kind shown is kept in the browser.
- **A box to find by name**: click it and type; it narrows the list as the letters go in, an X clears it,
  Escape clears it and leaves. It stays as the kind is changed.
- **Marks to narrow by**, as rows of small switches, shown only where a kind has more than one: what device a
  thing is for (a sound's synth, a preset's device) and what sort it is (a sound: bass, lead, pad, pluck, keys,
  bell, brass; a sample or a drum synth: kick, snare, clap, hat, tom, cymbal, perc; an effect: dirt, tone,
  dynamics, movement, space; a preset: instrument, effect, pad, sampler). The sort is also written at the
  right of each row where there is room. The sorts are worked out from the names by tables in the page.
- **A player** under the list when the chosen thing can be heard: its wave, its length, a button to play and
  stop, and the place the playing has reached. Three kinds can be heard: a starter sample as it is, a drum
  synth struck once, and a synth's sound playing one note (C3 for half a second). A second engine in the page,
  away from the speakers, makes the sound the first time (`hearPcm`); it is kept after that.
- **PREVIEW**, a switch at the browser's head: on, a thing is heard when it is chosen; off, only when its
  player's button is pressed. Kept in the browser. On by default.
- A preview is played through the page's own way out at the master's level, so a page started silent
  (`?vol=0`) previews silent.

**Tradeoffs taken**

- **A preview is heard on this computer**, also when the page controls an engine on the Move: the page plays
  it, not the engine. Hearing it from the Move needs either a command for it or the Move's sound streamed to
  the page (the owner has asked for that too).
- **A preview plays whether or not the clock runs.** The owner's rule, a preview only while playback is
  stopped, was given for the Move's own browsing, and is left for it.
- **The sorts are a table of names**: a thing whose name the table does not know has no sort (an effect is
  OTHER). A device from outside brings no sort of its own yet.
- **Effects, sequencers, a person's presets and kits have no player.**

**Left for the next**

- The Move's stock samples and the User Library in the SAMPLES list (the host has to list and serve those
  folders, read only, on a port with no password), with their previews.
- The Move's own browsing as RemoteFM1's, a preview only while playback is stopped.
- The Move's sound streamed to the page.

**Checked** in a browser, a page of my own, silent: the two columns; SAMPLES narrowed to KICK (two) and found
by `TOM` (three); a sample, a drum synth and a synth's sound each chosen and drawn in the player with its
length (0.35 s, 1.22 s, 0.50 s); the PREVIEW switch's words both ways. `make web-test`, `make host-test`:
passing. **Not checked: any preview by ear (every one was played at a master of nothing); a thing dragged
from the new list to a track or a pad; the browser dragged wider; a person's presets and kits in their kinds.**

## 58. The Move's own samples and the User Library, in the page's browser (1 December 2026)

The second part of what section 57 left: the owner's "there are a lot of samples that already come with the
Move as well as a User Library of samples. I'd like to be able to browse all these."

**What is on the unit** (looked at, read only, 1 December): the factory library `/data/CoreLibrary/Samples`
holds 1,022 WAV and 369 AIFF files in Chords, Drums, FX, Loops, Notes, Stabs, Texture and Vocals; the User
Library `/data/UserData/UserLibrary/Samples` holds 51 WAV files in three folders. No FLAC on this unit, so no
decoder from outside was needed: RemoteFM1's notes speak of FLAC in the factory library, which a later
firmware may bring.

**What was built**

- **The engine reads AIFF** (`load_aiff`, `core/dsp.c`): PCM of 8 to 32 bits, AIFF-C with no compression, with
  its bytes the other way round (`sowt`) or as 32-bit float; any channels folded to one, a minute at most, as
  a WAV is.
- **A host lists its two libraries and hands their files out, read only** (`core/sounds.c`, `plat/net/`):
  `GET /lib/P/folders` is a folder's listing (its folders, and the sound files the engine reads, by name);
  `GET /libfile/P/folders/name` is a file itself. P is 0 for the person's own samples and 1 for the Move's.
  Elsewhere than the Move the two folders are named by `FD_SAMPLES` and `FD_CORELIB`, or there are none. A
  path asked for is taken apart: a part that is hidden, `.` or `..` is refused, and what the whole comes to on
  the disk must lie inside the library. Nothing is written.
- **The page's SAMPLES** has places where the engine's host has libraries: STARTER, MY SAMPLES, MOVE LIBRARY.
  A library is walked folder by folder, with the way back at the top and the folder's path above the list;
  the find box narrows the folder shown. A file chosen is fetched and drawn in the player (the page reads WAV
  and AIFF itself: a browser does not read AIFF everywhere), and heard if PREVIEW is on. Loaded, by a
  double-click or a drag, it goes onto the chosen pad, a sampler, or an audio track's chosen clip **by its
  path on the host**: the project points at the file where it is, as its rule for a sound says.
- **A fault found on the way**: the host kept only 64 letters of a name sent beside a command, so a file's
  path longer than that never arrived. It keeps 200; a pad keeps 159.

**Tradeoffs taken**

- **The port has no password** (a known limit), and now anyone on the local network who finds it can list
  and fetch the sounds of these two folders. Only sounds, only those folders, only reading.
- **A path of 160 letters or more cannot be kept by a project**: the page says so and does not load it.
- **The find box looks in the folder shown**, not below it: a library is not indexed.
- **A file is heard on this computer**, fetched whole (its first thirty seconds are drawn and played).
- **The Move's own browser still lists WAV files only**, flat: its turn is next (RemoteFM1's browser).

**Checked on the desk**

- `make sounds-test`, four new checks against the desk host with two libraries made for it: a folder's
  listing; nine askings for what must not be given (above a library, encoded dots, a hidden file, a file
  that is not a sound, a third place) each refused; a file handed out whole; five files loaded onto pads by
  path (an AIFF, a 24-bit AIFF of two channels, a `sowt` AIFF-C, a WAV, and a text file named `.aif`, which
  is named missing).
- **In a browser, a page of my own on the desk host**: the three places; the Move's library walked to
  `Drums/Kick`, its AIFF drawn in the player and loaded onto the kit's chosen pad (the rack, the lanes and
  the pad's device took its name and its wave); a 24-bit WAV of two channels and one at 48,000 a second drawn
  with the right lengths.
- `make check`: 399 ok, the recordings unchanged. The Move's package builds.
- **A slip of mine while checking**: the page asked to be silent (`?vol=0`) was controlling the desk host,
  whose own level was up, and a preview followed that level: three short previews may have sounded from this
  computer. A preview obeys `?vol` now, whatever engine the page controls.
- **Not checked: on the Move, with its real libraries (it has not been installed there); a library file
  dragged to a track; a file into an audio clip; names with letters outside ASCII.**

**Checked on the Move, 1 December** (the owner's go-ahead; this build, commit 23f0f23, installed and started
there; their project and settings copied off first to `build/m6/movebak-20261201-install/`, and Schwung's
three files the same after as before):

- Through the Move's own host, from this computer: My Samples lists 49 sound files in 17 folders (0.9 s for
  all of it), the Move Library 1,391 in 26 folders (1.5 s): 1,022 WAV and 369 AIFF. The longest path is 97
  letters, none is 160 or more, none has a letter outside ASCII.
- All 49 of the owner's files and a spread of 61 of the factory's (43 WAV, 18 AIFF) were fetched whole and
  read by the page's own reader: every one.
- Sixteen of the factory's AIFF files, fetched the same way, were loaded onto pads by the desk host's engine:
  every one read, none named missing.
- Seven askings for what must not be given (above a library, the engine's own settings, a third place):
  each refused. No thread but the audio thread took the engine's lock.
- **Not done there: a sound loaded onto a pad on the Move itself** (it would have changed the owner's
  project), **and the browser used by hand in a page on the Move.**

## 59. Listening: the host's sound heard on its page (1 December 2026)

The owner asked for what RemoteFM1 for Move has: the Move's audio streamed to the browser. The design is that
one's (its README, "Listening on the page", and `listen.c`), in code of Feverdream's own.

**What was built**

- **A tap on the way out** (`core/listen.c`). The thread that makes the sound hands each finished block, as
  it goes to the host's own output (on the Move: after the level, the effects, the master and the screen
  reader's words), to `fd_listen_tap`. While a page listens the block is copied into a ring of 16,384 frames
  that only this thread writes and only the server's thread reads, whole blocks or none; with nobody
  listening it costs the reading of one number. No lock.
- **The host is quiet while a page listens**, let down and up over 256 frames, unless a listener asks it to
  play on. It is quiet if any listener wants it quiet.
- **On the socket** (`plat/net/serve.c`): a page says "let me hear" (message 6, with whether the host plays
  on), and says it again every second; the host sends the sound in pieces of 882 frames, twenty milliseconds
  (message 137: the piece's number, its frames, the rate, two 16-bit channels). A listener with more than
  48 KB unread is sent nothing until it has caught up. **One not heard from for three seconds is let go**, so a
  page frozen in the background cannot leave the host silent. `GET /engine` says how many listen, whether the
  host is quiet, and how many blocks were handed over and how many could not be.
- **The page** (`web/js/main.js`): a LISTEN button in the top bar when the engine is elsewhere, and SPK beside
  it while listening (the host plays on too; kept in the browser). The sound is played through a store that
  rides out the network (`ListenStore`): 150 ms kept back before it starts, 50 ms more after each time it runs
  dry, to half a second, a little less again after twenty calm seconds; a fiftieth faster when too much has
  gathered, a jump when far too much; brought to the computer's own rate. It runs off the page's thread where
  the browser allows (a secure page: localhost), and on the page's thread where it does not (the Move's own
  plain `http` page). Hiding or leaving the page ends the listening. The button's light is green while it
  plays and amber while it waits or has just run dry; its tip gives the milliseconds in store.
- The desk host, which has no sound card, feeds the same tap, so its engine can be heard on its page too.

**Tradeoffs taken**

- **About a quarter of a second from the host to the ear**: for listening, not for playing in time.
- **On the Move's own page the store runs on the page's thread**, which also draws the page: a busy page may
  make it run dry more often than a secure page would.
- **Sound is sent as it is, not packed**: about 176 KB a second to each listener.
- **Any page on the port can listen**, and, listening, makes the Move quiet: the port has no password.
- **A test run of the Move at no volume streams no sound**: the tap is after the test's own level.

**Checked on the desk**

- `make host-test`, two new checks: a client that asks is sent 99 pieces in two seconds (100 are due), in
  order, each 882 frames, with a struck drum in them (its loudest sample 19,284 of 32,767), none unhanded, the
  host saying one listener and itself quiet; a listener that asks the host to play on leaves it not quiet;
  one that stops saying so is let go after three seconds and is sent nothing more.
- **In a browser, a page of my own on the desk host, at no volume**: LISTEN switched on with the first scene
  playing: 155 ms in store, nothing unhanded; it ended by itself when the tab was hidden. The other way of
  running the store (`?sp`): listening, SPK (the host no longer quiet), and off (no listener), each as the host
  then said.
- `make check`: 401 ok, the recordings unchanged. The Move's package builds.
- **Not checked: by ear, anywhere (every run was at no volume); on the Move, where the page is plain http and
  the network is Wi-Fi; a long listen; two listeners; a phone.**

**Checked on the Move, 1 December** (the owner's go-ahead; commit 87be326 installed and started there; their
project and settings copied off first to `build/m6/movebak-20261201-listen/`; Schwung's three files the same
after as before):

- A client on this computer listened through the Move's own host over Wi-Fi for four seconds, asking the
  Move to be quiet meanwhile, and struck one note on a kit and one on a synth to have something to hear:
  200 pieces arrived of the 200 due, in order and whole; the loudest sample 16,764 of 32,767; the longest wait
  between two pieces 36 ms, none over 60; no block the host could not hand over, of 1,619; no thread but the
  audio thread took the engine's lock. The host said one listener and itself quiet while it lasted, and
  neither after.
- The Move's log has one line, `audio: 1 late transfer(s) in the last 10 s`, written after this start. Whether
  it was the start itself or the listening is not known.
- **Not done there: the page's own LISTEN, by hand and by ear** (the page there is plain http, so the store
  runs on the page's thread). That is the owner's to try.

## 60. The pointer over a resize handle (1 December 2026)

The owner: "when you hover over a resizable panel the mouse pointer change is quite glitchy, toggling on and
off". A handle was a hit like any other, so whatever was drawn after it covered part of it: the browser's edge
was three dots wide beside the clip slots and six elsewhere, and the mixer's handle five dots tall. A hand
crossing in and out of so thin a strip flips the pointer. The handles are a kind of their own now (`grip`,
`web/js/main.js`), laid over everything drawn in the frame; the browser's edge is eight dots wide at every
height and the mixer's seven tall. **Checked** in a browser, a page of my own: the pointer's shape read at
every dot across the browser's edge at thirteen heights and down the mixer's handle at three places (the same
width everywhere, where it had holes), and the edge still drags. At a fixed place the pointer never flickered
before or after: if the owner sees it change with the mouse held still, this was not the cause. **Not checked:
by the owner's hand.**

## 61. Listening that says when it is not: a watch on every link (1 December 2026)

The owner, after listening on the Move had worked by ear: "the audio streaming to browser is not working when
I click on pads. But it did then work again after clicking listen again. I guess it got disconnected but still
showed I was in the listen mode."

**What is not known: which link stopped.** Switching LISTEN off and on does three things at once (the host is
asked afresh, the store is emptied, the browser's own sound is paused and woken), so that it cured it does not
say which was needed. Two things were found that would look like this: the button's light was set by the
player's last report and never looked at whether pieces were still arriving; and a browser that pauses its own
sound (an output device changed, say) stops the player without the page being told.

**What was built** (`listenWatch`, `web/js/main.js`), once a second while listening:

- the host is told again that this page listens (as before);
- the browser's own sound not running: it is woken;
- the player not reporting for two and a half seconds: it is made again;
- no piece from the host for two seconds: the light goes amber and the tip says nothing is heard; for five:
  the asking is stopped and begun afresh, and the page says so;
- the button's tip gives the pieces arriving a second (50 are due), the milliseconds in store, how often it
  has run dry, the state of the browser's sound, and how often the watch has had to put something right, and
  why the last time.

**Checked** in a browser, a page of my own on the desk host, at no volume: the tip's numbers while listening
(50 pieces a second, 138 ms in store, the browser's sound running); the desk host stopped and started again
under the listening page: the page was listening again by itself within seconds (49 a second, run dry once).
**Not checked: the fault the owner saw, which I could not make happen; the waking of a paused browser's
sound; on the Move.** If it happens again, the tip of the LISTEN button says which link it was.

## 62. The Move's own sound browser, after RemoteFM1's (1 December 2026)

The owner: "When browsing on the Move, I implemented a very nice sound browsing feature in RemoteFM1 which we
should reuse. Browsing on the move should also follow a rule of only playing an audio preview when playback is
stopped." What was there was one flat list: the seventeen starter sounds, then every WAV found under two
folders, by path; a press loaded one.

**What RemoteFM1's is** (its KIT-SPEC, read 1 December): places at the top; a folder walked a row at a time
with Back as its first row; three rows on the screen, the chosen one fixed in the middle with a picture at its
left and no row inverted; a turn slides the rows under the picture; a long chosen name runs along; a sound is
put on the pad as the wheel rests on it; a press keeps it and leaves; a pad pressed while browsing makes the
browser that pad's.

**What was built** (`core/ctl.c`, the `br_` functions; `draw_browse`, `core/ui.c`)

- **Places**: STARTER (the engine's own seventeen), USER LIB (the User Library's Samples) and MOVE LIB (the
  Move's factory sounds), the last two where the host has them; spoken by their whole names. Folders and
  sounds are read a folder at a time (`so_lib_dir`): folders first, then WAV and AIFF files, each A to Z.
- **It opens on the sound the pad holds**: its place, its folder, its row.
- **The screen**: three rows, the chosen one in the middle; at its left Back's triangle, a folder's triangle,
  or a sound's own small wave once the pad holds it. Rows not chosen show nine letters. The chosen name, if
  longer, stands a second, runs along at 25 dots a second, stands a second, and starts again. A turn slides
  the rows a place in a tenth of a second.
- **A sound is the pad's 120 ms after the wheel rests on it** (or when a folder is entered and it rests on
  the first). So it is heard as the pad is heard: played by the sequencer while the clock runs.
- **A preview only while playback is stopped**: then, and only then, the browser strikes the pad once when
  the sound has been put on it. While the clock runs it strikes nothing.
- **A press** on a sound keeps it and leaves (and loads it there and then if the wheel had not yet rested);
  on a folder goes in; on Back goes up.
- **The Back button** goes up a folder, then to the places, then leaves, **and gives the pad back what it
  held** when the browser was opened.
- **A pad of the kit pressed while browsing** plays, and the browser becomes that pad's, on its sound; what
  the first pad took, it keeps.
- A sampler track is browsed the same way. An audio track's clip takes a sound only at a press, as before.
- Every row is spoken as it is landed on: a sound by name, a folder as a folder, Back as Back.

**Where it leaves RemoteFM1's, and why**

- **Back, from the top, gives the pad its sound back.** RemoteFM1 keeps the sound and relies on undo, one step
  for the whole browse. Here a pad's sound is no step of undo, so the way out is the way back.
- **A preview at all.** RemoteFM1 ended with none ("nothing plays by itself"); the owner's rule for Feverdream
  is one while stopped.
- **No index of the Move's library**: RemoteFM1 walks all of it once on a thread of its own. Here a folder is
  read when it is entered, on the control thread; the fullest on the owner's Move holds 192 rows.

**Tradeoffs taken**

- **A sound landed on is loaded**, so resting on a row changes the project (it is saved pointing at that
  file) until Back gives the first one back. A long file is read whole (a minute at most) on the control
  thread, which draws the screen: the screen waits that long.
- **A folder shows 399 rows at the most**; a path of 160 letters or more is refused in words.
- **A pad that holds a drum synth has no sound browser**, as before: its list is its own.

**Checked on the desk**

- `tests/browse.txt`, 33 expectations in the simulator, against two small libraries in `tests/lib` (WAV and
  AIFF): the browser opens on the pad's sound; a turn lands, and 120 ms later the pad holds the sound and it
  was struck once; Back twice gives the pad its first sound back; the places, a folder in a folder, an AIFF
  read; a press keeps; opened again it stands on that sound in its folder; a press before the wheel has
  rested; with the clock running a sound landed on is the pad's and nothing is struck; another pad pressed
  takes the browser; a long name. `tests/edits.txt` and `tests/sampling.txt`, which used the old list, pass
  as they are.
- Its six screens looked at (docs/img/m6-browse.png).
- `make check`: 402 ok, the recordings unchanged. The Move's package builds.
- **Not checked: on the Move, with its real libraries and the owner's hands; a preview by ear; the slide and
  the running name seen moving; a long file's wait.**

**Installed on the Move, 1 December** (the owner's go-ahead; commit 905be19; their project and settings copied
off first to `build/m6/movebak-20261201-browser/`; Schwung's three files the same after as before). It runs,
serves the new page and lists the Move's library. The browser was not worked on the unit by me: resting on a
row changes the pad, and the pads are the owner's. The log's one `late transfer` line is there again straight
after this start, with nobody listening: it is the start's own, not the listening's (section 59 left that open).

**Section 60 again: it was the tab row** (1 December). The owner, after the handles were widened: "still
glitchy moving over resizable panel edges, it flashes on/off between normal pointer and the pointer that shows
you can resize." What section 60 put right was real but was not this. Read at a fixed place, on frames and on
real mouse moves, the pointer's shape never changed; read at every dot along each edge, the mixer's and the
browser's were one unbroken run. The bottom part's handle was the whole row of its tabs: twelve dots tall,
with the tabs and the label lying on it, so the pointer was a resizing one in the two-dot gaps between the tabs
and everywhere beside them, and flashed as the hand went along the row to press a tab. Its handle is the line
along the part's top now, four dots tall. **Checked** in a browser, a page of my own: along the tab row the
pointer is the plain one at every dot; along the line above it, the resizing one at every dot right of the
browser. **Not checked: by the owner's hand, again.** I had tested section 60 only where I had guessed the
fault to be.

## 63. The Move's samples from a page whose engine is in the browser (1 December 2026)

The owner, of the page run from a computer (`localhost:7730`, its engine in the browser): "I would also expect
to be able to browse and load samples from the Move's files." Section 58 gave the libraries only to a page the
Move itself serves.

**What was built**

- **A host lets a page of the same computer read its libraries** (`plat/net/net.c`): an answer to `/lib/...`
  or `/libfile/...` carries leave for the asking page to read it when that page comes from `http://localhost`
  or `http://127.0.0.1`, at any port. No other page is given leave, and nothing else of the host is opened:
  not the engine's own line, not the page, not the socket.
- **The page** looks for libraries on its own host if that is an engine's, and otherwise on the Move
  (`move.local:7730`, or `?move=name:port`). SAMPLES then has MY SAMPLES and MOVE LIBRARY as before. A file
  chosen is fetched and heard; loaded, it is fetched and **put into this page's engine**, as a file of this
  computer's is (the engine being in the browser, it cannot point at a file on the Move). The page keeps it,
  as it keeps any sound it loads.
- **The page reads AIFF when the browser does not** (`decodeSound`): a sound file loaded from this computer or
  the Move that the browser will not decode is read by the page itself and brought to the engine's rate.

**Tradeoffs taken**

- **Any page served from this computer can read the Move's sounds** through this computer's browser, not only
  Feverdream's. A page from anywhere else cannot.
- **A sound loaded this way is a copy in the page**, not a pointer at its file: a project made in the browser
  and later opened on the Move will name it missing until it is loaded there.
- **The Move is looked for by name** (`move.local`); if it is not on the network the two places are simply
  absent, after a wait of four seconds that nothing is held up by.

**Checked on the desk**

- `make sounds-test`, one new check: leave to read is given to `http://localhost:7730` and
  `http://127.0.0.1:8080`, and not to another site, a site whose name merely begins with `localhost`, an
  `https` page, or for the engine's own line.
- **In a browser, a page of my own from the page server, its engine in the browser, with a desk host standing
  in for the Move**: the two places; the far library walked to `Drums/Kick`; its AIFF heard in the player
  (0.45 s) and loaded onto the kit's chosen pad, the rack and the pad's device taking its name and wave.
- `make check`: 402 ok, the recordings unchanged. The Move's package builds.
- **Not checked: against the Move itself (it needs this build installed); in the owner's own browser.**

**Checked against the Move, 1 December** (the owner's go-ahead; commit 86e4f01 installed and started there;
their project and settings copied off first to `build/m6/movebak-20261201-far/`; Schwung's three files the same
after as before). The Move gives `http://localhost:7730` leave to read a library and gives another site none.
In a browser, a page of my own from the page server on this computer, its engine in the browser, at no volume:
SAMPLES showed the Move's two places; the Move's library was walked to `Drums/Kick` (its real files, WAV and
AIFF, with the marks to narrow by either); `Kick 030` was fetched and drawn in the player (3.76 s) and, at a
double-click, fetched and put on the kit's chosen pad, the rack, the lanes and the pad's device taking its
name. Nothing on the Move was changed by it: the sound went into the browser's engine. **Not checked: an AIFF
of the Move's loaded this way (the desk stand-in's was); by the owner's hand.**

## 64. Marks on samples, names for what is kept, and the Move's own kits (1 December 2026)

The owner, of the page's browser: "Can you make the filter tags more visually different and separated from the
library filter? I'd also like the ability to tag and rate (0-5 stars) samples as well as create my own tags.
Maybe add a tag editor selection on the left side. Also for saving kits or presets you should be able to save
multiple presets and rename them. And you should be able to rename the kit device and presets. This system
needs some work." And then: "the Move itself comes with a bunch of assembled kits, it would be cool to have
kits already created from these." (The owner also said, of sections 59 and 62, that the sound stream "works
well" by ear and that the "browser on the Move works well" by hand.)

**What was built**

- **The rows that narrow the list are three kinds, drawn three ways.** Where things are from (STARTER, MY
  SAMPLES, MOVE LIBRARY; YOURS, MOVE KITS) and what device they are for: boxes joined in a strip, in the
  browser's colour. Under a line, what sort a thing is and the tags a person made: separate rounded marks in
  yellow after a `#`. Stars: in orange after a star (`ANY 1+ 2+ 3+ 4+ 5`).
- **Stars and tags on samples.** A sample's player has five stars to click (the same star again takes them
  off) and its tags with a `#TAG` button; a right-click on a sample has the same. Marks are kept by what the
  sample is (a starter sound, or a library file by its place and path), in the browser's kept library beside
  the presets and kits. A tag of your own or a number of stars chosen shows **every marked sample that fits,
  from every place**; a row shows its stars, and a small mark if it carries a tag.
- **A tag editor at the left**, TAGS, under a line: `+ NEW TAG`, and each tag with how many samples carry it;
  a click shows them, a right-click renames or forgets it (asked first).
- **Presets and kits kept by you**: saving offers the next free name (`BASS`, `BASS 2`), so several of one
  device are kept without one replacing another; a right-click on one has LOAD, RENAME, MAKE A COPY and FORGET
  (asked first). A name another of the same kind has is refused, in words.
- **A name for what a track's instrument holds** (`dname` in a track, eleven letters, kept in the project;
  `DEVICE_NAME`, command 80): a Drum Rack, a synth and a sampler are renamed from their header's right-click
  list. A kit or a preset loaded gives it its name, and one saved is called what it was saved as; choosing one
  of the engine's own sounds or another kind of track clears it. The rack's title reads `DRUM RACK  NAME`.
- **A kit's second bank is loaded with it.** `KIT_LOAD` copied sixteen pads: the second bank of a kit saved
  since section 48 was left behind. It copies all thirty-two now.
- **The Move's own kits** (80 of them: 12 acoustic, 23 electronic, 45 hybrid). Each is a file among the Move's
  Track Presets: a drum rack of sixteen pads, a pad one sample of the factory library with a few values. A host
  reads one and writes it as a kit of this engine's (`st_movekit_text` in `core/store.c`, the file found by
  `so_movekit_read` in `core/sounds.c`), which loads as any kit does. **Nothing of the Move's is copied,
  changed or put in this repository**: a pad names the sample where it lies, and the kit is made from the
  Move's own file each time it is asked for. Taken over: the sample, where it starts and how much of it plays,
  tuning, attack, decay (with the hold before it), whether it plays out or only while held, a lowpass
  filter's frequency, left and right, the choke group, and how loud each pad is beside the others (the loudest
  at nine tenths, the rest as many decibels under it as they were: a pad's level here is squared).
  - On the page, KITS has `YOURS | MOVE KITS` when the host has them, the kits marked ACOUSTIC, ELECTRONIC or
    HYBRID so the `#` row narrows them. `GET /lib/2/...` lists them and `GET /lib/kit/2/folder/name` hands one
    out as a kit; a kit's own file is never handed out as it is. A page whose engine is in the browser fetches
    the kit's sixteen samples from the Move and keeps them, as it does one sample (section 63).
  - On the Move, the kit list (Shift + a press on a kit's sound, LOAD KIT) shows the Move's kits after the
    person's own, folder by folder. One is said as "808, a Move kit", is loaded on a second press as any kit,
    and cannot be forgotten.

**Tradeoffs**

- **Marks live in one browser at one address.** Stars and tags are kept where the page keeps its presets: a
  page from the Move and a page from the desk do not share them, and the Move's own screen knows nothing of
  them. Sharing them means keeping them on the host, which is a decision of its own.
- **What a Move kit loses.** This engine has nothing for a pad's own effect (stretch, punch, FM, sub and the
  rest: every pad of the Move's has one switched on), for a highpass or peak filter (111 pads of 1,280), for
  what velocity does to loudness, for the rack's saturator or filter (80 kits) and its reverb or delay with
  each pad's send. A tuning beyond two octaves is held at two. So a kit sounds like its samples balanced as
  the Move balanced them, not like the Move's kit exactly. Pads that sound only while held (233) need notes
  with a length: a one-step note is short.
- **Read at the time, not kept.** A kit of the Move's is not a file of Feverdream's until it is saved as one.
  It costs a read of some 60 kB and a parse at each loading (on the Move, off the audio thread).
- **A rack's or an instrument's name is no step of undo**, and undoing a change of preset does not put the
  older name back. Effects have no names of their own.
- **The Move's own screen does not show a rack's name yet**, and has no stars or tags.
- **`log`, `log10` and `pow` are declared by hand in `core/store.c`**: `math.h` has a function called `jn`,
  which is that file's name for a node of its reader.

**Checked**

- `make check`: 409 checks, none failing; the recorded sound unchanged. New among them: a kit in the Move's
  shape (made for the checks, in `tests/lib/kits`) listed, read and its values compared (`make lib-test`);
  the host's routes for it, their refusals, and the kit loaded with its sounds found and the rack named
  (`make sounds-test`); the Move's list in the simulator: the kit said, not forgotten, asked first, loaded
  (`tests/keeping.txt`); `DEVICE_NAME` in the command check.
- **All 80 of the Move's kits**, copied from the unit to a desk and never into the repository, read through a
  desk host against a stand-in library holding the Move's 2,782 file names: 80 kits, 1,280 pads, none left
  out, no two of one name; 233 held pads and 188 in choke groups, as the files have them.
- In a browser, at no volume: the rack renamed; kits saved as DUSTY and DUSTY 2, one renamed, one loaded and
  the rack taking its name; presets saved as BASS and BASS 2; a star rating and a tag made and shown; the
  small kit loaded from a host across the network with its three sounds fetched.

**Not checked**

- **On the Move, nothing of this section.** The kits have not been listed or loaded on the unit, by the page
  or by its screen, and **no kit of the Move's has been heard**: how close one sounds to the Move's own is
  unknown. The levels in particular are reckoned, not listened to.
- A page served by the host loading a Move kit was checked through the socket, not walked in a browser.
- Two things read at one instant (a kit from a page and one from the Move's screen) share the reader's one
  store of nodes, as presets and kits did before this section: unlikely, and not guarded.

## 65. The picture at launch (1 December 2026)

The owner made an animated logo, a sheet of 320 frames each the Move's screen (128 x 64, black and white), and
asked for it "to be shown on the Move's screen when you initially launch the Fever Dream app".

**What was built**

- **`tools/intro.py`** makes the sheet into the file the host plays, `module/intro.fdl`: a short head (its
  size, how many frames, milliseconds a frame) and every frame a bit a dot, 327,696 bytes. Thirty frames a
  second, which is how often the Move's screen is drawn: 10.6 seconds. Only Python is needed. The sheet itself
  is the owner's and stays outside the repository; the file made from it is in it, and in the package.
- **The engine** (`core/app.c`, `fd_intro_file`) shows the frames one after another from the first frame the
  host asks for, in place of the screen's own drawing, and goes back to that when they run out.
- **The first thing pressed, turned or touched closes it and is consumed.** The owner, of a first version in
  which the press also did what it does: "your first interaction with the move while the logo is [showing]
  should get consumed, not do whatever it would normally do, and then close the intro logo." So that press
  does nothing else; nor does anything done with the controls until the picture is quite gone; nor the
  letting go, afterwards, of anything pressed meanwhile (a button's quick click fires on its release). A
  control let go of does not close it. The engine, the lights, the page and the voice run under it as always,
  and the power button is never consumed. The voice says "Fever Dream" as it closes by a control, so that a
  press that did nothing is not a silence.
- **Closing, it dissolves into the screen under it**, by a control or by running out ("it should dissolve away
  in an animation style that fits with the logo"). Over 0.8 seconds, in the logo's own two manners: its rows
  are torn sideways in bands of three, one band in four far and the rest a little, further as it goes and
  jumping every other frame as the name's own tears do; and its dots are thinned out in an ordered dither, the
  bands going at different moments, the screen's own drawing showing where a dot has gone. The logo goes on
  moving under this.
- The Move's host reads the file from beside its program at each start. With no such file, or one that is not
  such a file, nothing is shown and the host starts as before. A test run on the unit (`deploy.sh --test`) does
  not show it, so the unit's checks see the screen they expect.

**Tradeoffs**

- **Ten and a half seconds is long for something seen at every launch.** That is why any control closes it and
  nothing in the engine waits for it.
- **A press under the picture is lost on purpose**, a second one within the 0.8 seconds of dissolving too. Shortening it is a matter of the sheet, or of the frames a second given to the tool.
- **Kept as it is, not packed**: 328 kB in the repository and about 100 kB more in the package. Packed against
  the frame before it would be about half that, for a reader of its own in the engine.
- **A message that takes the whole screen** (a sample that cannot be read, say) is under the picture while it
  shows. It is still spoken.
- Left alone, nothing is said for it: it is a picture at the start.

**Checked**

- `make check`: 410 checks, none failing; the recorded sound unchanged. New: `tests/intro.txt` in the
  simulator: the picture starts dark, shows the board, the creature, the swirl and the name at their times
  (pictures looked at: the right way up, the name readable); run out, its last frame dissolves and is gone 0.8
  seconds later; Play pressed under it closes it, says "Fever Dream" and does not play; let go of while it
  dissolves, and a pad pressed while it dissolves and let go of after, do nothing; then Play plays and the pad
  is chosen as always; a control let go of does not close it, and the wheel turned closes it and opens
  nothing. Three pictures of the dissolving looked at: torn rows, thinning dots, the track's screen through.
- The frames in the file are, bit for bit, those of a second reading of the sheet.

**Not checked**

- **On the Move.** How it looks on the panel, whether thirty a second is kept there, and whether something the
  surface sends by itself at the start ends it early.

## 66. The page's boot screen, after the owner's mockup (1 December 2026)

The owner made a mockup of the screen a browser sees before the sound starts ("Fever Dream terminal boot",
version 2, a page of its own outside the repository) and asked for it in place of the page's boot screen.

**What was built**

- **The moving picture** (`web/js/boot.js`): the mockup's own drawing code, taken as it was written. A one-bit
  picture 256 dots across, dithered: dark tentacles rise and lift monitors with eyes in them, carry them into
  the face of a great creature, whose third eye opens and turns into a spiral that goes on turning; a band of
  torn rows travels down it. Thirty frames a second.
- **The screen round it** (`drawBoot` in `web/js/main.js`), laid out as the mockup lays it: a grey frame, the
  dark screen, the picture darker towards its edges, the tube's lines over everything. The two lines of the
  heading; the lines of a home computer starting, at the mockup's moments, the LOAD line typed a letter at a
  time; the name in the mockup's square letters, FEVER then DREAM falling into place with a dithered trail,
  dust and sparks, the screen shuddering as each lands; then RUN, what to do and a blinking mark, and the line
  that says where the engine is. A picture dot is two of the page's dots across, which gives the mockup's
  proportions; the words are in the page's own letters, with a dark edge so they read over the picture.
- **A click anywhere, or Return, runs it at any moment**, as before; run early, the screen is at once as it is
  when finished. Run, the button reads ONLINE, a line in orange says `SYS 49152` and what is happening, and
  the spiral turns faster until the page is there.
- **The sound of starting**, as the mockup has it (a low note falling, six square notes running up): only
  where the engine is in the page, and as loud as the page was asked to be (`?vol=0`: none).
- **`?bootframe=N`** holds the screen at one frame, for looking at it.
- A window too small for all that (under 544 x 352 points) gets the same screen with picture dots of one page
  dot, and a shorter last line.

**Tradeoffs**

- **What was the mockup's own page is left out**: its strip of buttons for trying things (replay, the torn
  band and the tube's lines on and off, four colour themes) and the name of the stage. The screen has the
  mockup's first theme, the band and the lines.
- **Words changed where the mockup's would not be true.** Run, the mockup says "MOVE LINK ESTABLISHED" and
  "WAITING FOR ABLETON MOVE" whatever the page is joined to; the page says what it is doing: starting its own
  engine, or linking to the Move or the desk host. The last line says where the engine is, as it did.
- **The words are not the mockup's typeface** (Courier there): they are the page's own letters, as everywhere
  in the page.
- **It takes four and a half seconds to reach RUN**, where the old screen took under two. Nothing waits for
  it: Return or a click runs at once.
- **A page that controls an engine elsewhere makes no starting sound**: it has no sound of its own to make
  until it is asked to listen.
- `web/js/boot.js` is a thousand lines not written here and kept as they were, for the next version of the
  mockup to replace them whole.

**Checked**

- In a browser at no volume, the screen held at frames 30, 70, 100, 124 and 150 and looked at beside the
  mockup: the monitors lifted, the change, the creature with its eyes, FEVER landed with its dust and the
  screen moved, and the finished screen. RUN clicked: the button, the orange line and the words while it
  starts, then the page. A window of 420 x 300: everything inside the screen.
- The picture takes 3 ms a frame on this desk, 10 at the most (of 33).
- `make check`: 410, none failing (none of them draws the page).

**Not checked**

- The screen as the Move serves it (an engine elsewhere: its words while linking), in a browser.
- The starting sound, by ear: every look was at no volume.
- Safari and Firefox; a phone; a slow computer.

## 67. The boot screen's words (1 December 2026)

The owner gave new words for the page's boot screen: twenty-seven lines, from "DISK IMAGE DETECTED.... OK"
through a warning that "THE MOVE CORE HAS BECOME SELF-AWARE", a heading ("**** FEVER DREAM RESEARCH TERMINAL
V0.1 ****") and what is being made ready, to "THE MACHINE IS DREAMING. YOU MAY BEGIN."

**What was built**

- **The words are the owner's, as given** (`BOOT_TEXT` in `web/js/main.js`), in place of the mockup's seven
  lines and its fixed heading.
- **A terminal that prints and scrolls.** Twenty-seven lines do not fit over the name, so the part of the
  screen above it prints a line at a time and scrolls. Fourteen lines show where there is room, which is what
  is left from the heading on: once the last line is out, the heading is at the top. A line that waits on
  something ("CHECKING TENTACLE ARRAY.............") gets its answer a moment later; a mark blinks where the
  next letter will be.
- **Timed to the picture behind them.** The tentacles are checked as they rise; the warning comes as the
  creature takes shape; "SIGNAL ACQUIRED." as its third eye opens; the heading as that eye fills the screen,
  with the name landing under it at the mockup's own moment. RUN is there 6.5 seconds in, where it was 4.5.
  A click or Return still runs at any moment, and then every line is there at once.
- The three lines of the heading are set in the middle, as the heading was; the three of the warning are in
  orange.

**Tradeoffs**

- **One phrase follows where the engine is.** The heading says "LOCAL ENGINE LINKED"; on a page that controls
  the Move it says "MOVE ENGINE LINKED" (a desk host: "DESK ENGINE"), since the line under the screen says
  where the engine is and the two would disagree. The rest is said as given whatever the page is joined to:
  a page with no Move still links with the Move core.
- **The orange of the warning and the middle of the heading are choices made here**, not asked for.
- On a window too small for fourteen lines the heading scrolls away with the rest; lines too long for it lose
  dots, or the heading its stars, or go on to a second line.

**Checked**

- In a browser at no volume, held at frames 46, 100, 126 and 215: the first lines with an answer still to
  come; the warning in orange over the creature; the heading with FEVER landed; the finished screen, heading
  at the top, every line inside the screen. Return at frame 60: every line at once, the orange line of
  starting, then the page. A window of 420 x 300: lines made to fit.
- The checks were not run again: none of them draws the page, and nothing else changed.

**Not checked**

- A page that controls the Move ("MOVE ENGINE LINKED"), in a browser. The pace of it, watched in real time
  from start to end: every look was at a held frame.

## 68. The device page on the Move, after the owner's mockup (1 December 2026)

The owner made a mockup of how a device should be drawn on the Move's screen (a page of its own outside the
repository: four layouts, six ways to draw the knobs, and a view for a touched knob) and asked for it in place
of the pages there were. The mockup opens on its first layout, "split stage", with the first knob style, a
fader with a slit cap: that pair is what was built.

**What was built** (`core/ui.c`, `core/gfx.c`; pictures in `docs/img/m6-device-pages.png`)

- **The page**: a header eight dots high (the device, the page, a block a page with the shown one solid; a
  dotted line under it); a picture of what the page's values do, 31 dots high; and **the eight knobs as
  faders**, a column a knob as the knobs lie: a dotted rail, a cap with a slit where the value is, a tick at
  the middle of one that goes both ways, a dotted line between the two fours. A knob with no job has no rail.
- **The pictures**, drawn as the mockup draws them: the two oscillators, sub and noise as the one wave they
  make, moving and tinted; a filter as bars two dots wide; an envelope as a line with a hollow square at each
  corner, the newest note's place riding it; the LFO's wave moving; a track's strip as two pillars and what
  it sends. Added here in the same manner: a sample's wave, solid where it is played and dotted where it is
  not; and beside an envelope, the level it rises to.
- **A picture belongs to values, not to a device.** It is made from a device's values by what they are (their
  pictograms): any device with a pair of oscillators, a filter with its resonance, three or more of an
  envelope's four parts, an LFO that is sent somewhere, a sample's start, or a mix strip gets that picture. A
  page shows the pictures two or more of its knobs belong to, the first two as the knobs lie, side by side;
  one alone has the width. So SUB's FILTER page is the filter and its envelope as the mockup has it, FM's AMP
  page is its envelope and its vibrato, and the FILTER effect is a filter. **A page with no such picture shows
  its eight pictograms**, as before, in the new frame.
- **A knob touched or turned has the whole screen**: its name on a banner with which knob it is (K1 to K8);
  the picture it belongs to, with its own part marked (an envelope's corner gets a broken line to the floor;
  with the envelope's amount under the hand the filter is drawn where the envelope takes it, and a broken
  line stands where the knob has it; a wave under the hand is drawn thick); its value large; a bar of how far
  along it is (a box a choice for four or fewer, from the middle for one that goes both ways); and the eight
  knobs as marks, its own solid. A value with no such picture has its own pictogram large beside its value;
  one with no pictogram, the mockup's arc.
- **At the chain and inside a device.** At the chain the wheel goes from device to device, so the header
  names the device alone and its marks are the chain's boxes, small. Inside, it is the mockup's header.
- **The steps are on the sequencer's page only**, as the mockup says: there they lie along the bottom where
  another device has its knobs. A device's page no longer has the row of steps under it at the chain.
- **A second face**, 3 x 5 (`g_tiny`), the mockup's, with a dozen marks added for what values hold; a dot of
  a tint in the mockup's seven patterns (`g_shade`); a line of dashes (`g_dash`).

**Tradeoffs**

- **This goes back on two things the owner said of an earlier mockup** (24 November, recorded in
  `docs/DESIGN.md` 3.1): that small text is hard to read on that panel, and that a knob touched over
  pictograms should not take the whole screen. The new mockup is the owner's own and later, and has both: a
  small face in the header and the banner, and a full-screen view at a touch. It was followed. **Whether the
  small face reads on the panel itself is not known here**; everything it says is also spoken.
- **A device's pages are as they were.** The mockup lays SUB out in four full pages (it joins AMP and LFO,
  moves pulse width to the oscillators, and has a fourth of glide, velocity, level, a drive and the track's
  mix). SUB keeps its five (MAIN, OSC, FILTER, AMP, LFO): the knobs under the hand stay where they were, and
  a synth's page cannot hold the track's mix without a new kind of page. The drive is not a value SUB has.
- **Left out of the mockup**: its other three layouts (the filter that shows left and right apart needs a
  value no device has), its other five knob styles, its page of the track's mix inside a synth.
- **An envelope's times are drawn by their root**, as the page before drew them and not as the mockup does:
  with the engine's times, short ones would be a few dots.
- **The mark in the corner** (recording, Shift held, a fill) is where it was, over the picture's right end and
  the top of the eighth knob.
- The sequencer's page and a page with no picture are pictograms in the new frame, not new pictures. The page
  of a held step, the pad layouts, TUMBLE, Session Mode and the cards for tempo and volume are as they were.
- `docs/DESIGN.md` 3.1 still describes the pages there were: this section is the record of the change.

**Checked**

- In the simulator, pictures looked at beside the mockup: SUB at the chain and its five pages; WAVE 1, the
  envelope's amount, the filter's decay, the LFO's rate and GLIDE under the hand; a reverb (pictograms) and
  its decay under the hand; a kit's sample, its PLAY page and its pad's page; a track's MIX page; the
  sequencer's page with its steps. `tests/devpage.txt` walks them in `make check`, with what the controls do
  under them checked as it was.
- `make check`: 411 checks, none failing; the recorded sound unchanged.

**Not checked**

- **On the Move's panel, anything**: whether the small face and the two-dot bars read at that size, how the
  moving pictures look at thirty frames a second, what drawing them costs there.
- FM's and PLUCK's pages, an audio track's, a sampler track's, the returns' and the master's: drawn by the
  same code, not looked at.
- The mark in the corner over the new page.

## 69. The sampler: its ends, its modes, its loop, its filter (1 December 2026)

The owner: "I'd like to improve the drum sampler, it should have similarities and inspiration to Ableton Live's
drum sampler with different modes like Classic and 1-shot, an optional filter. I would also like to be able to
individually adjust the start and end position, not start and length like ableton. I would then like to also
have a loop feature you can turn on which then lets you adjust the start loop and end loop positions. Those
should be a percentage between the main start and end. Also within the browser you should be able to click
inside waveform and drag up/down to zoom in/out and drag left/right to pan. And you should also be able to
click and drag the start and end points as well as the loop points. The sampler should also have a feature to
be able to reverse the sample."

The sampler is one device in three places: a kit's pad, a sampler track, and the Move's pages of either. All
three have what follows.

**What was built**

- **A start and an end, each a place in the sound** (`SM_START`, `SM_END`): the second value was a length.
- **Two modes.** `1-SHOT` plays the sound out whatever the hand does, with its attack and its decay, as it
  did. `CLASSIC` sounds while the note is held: attack, decay to a **sustain**, and a **release** when let go.
- **A loop**, for CLASSIC: switched on, the sound goes round between the loop's two ends for as long as it
  sounds. **Each end is a place between the start and the end**, so moving the start or the end takes the loop
  with it. The seam is faded over eight milliseconds (a quarter of the loop if that is less) into the sound on
  the other side of it, so a loop that does not meet makes no click. 1-SHOT has no loop: it would never end.
- **A filter that is not there until a kind is chosen**: off, low-pass, high-pass or band-pass, with a
  frequency and a resonance (a state variable filter). A low-pass with no resonance is the two plain stages
  the sampler always had.
- **Backwards** was there (REVERSE) and stays; a loop goes round the other way, its seam faded the same.
- **The page's panel** (`drawSampler`): the sound's outline with the part that plays lit. **Dragged up it is
  drawn closer, down further off; dragged sideways it moves along the sound**; a double click shows the whole
  again; a bar under it shows where the stretch shown lies. The start and the end are each dragged where they
  stand, and so are the loop's two ends, which stand over the outline with a bar between them. Under it: the
  mode, the direction, LOOP, the filter's kind, and nine knobs. What to do with it is in the Info box.
- **An outline drawn close needs more of the sound than 128 columns of the whole.** A page tells its engine
  the stretch it is looking at (with the track and clip it looks at, in the same message, two numbers that were
  spare), and the outline sent is of that stretch: in the page's own engine, and across the socket to a host.
- **On the Move**, three pages where there were two: MAIN (start, end, tune, attack, decay, frequency, pan,
  level: the knobs where they were), PLAY (mode, backwards, loop, its start, its end), SHAPE (attack, decay,
  sustain, release, the filter's kind, frequency, resonance). The new device page (section 68) draws them: the
  sound with the loop's ends over it, the envelope, the filter. Four pictograms for the new values.

**A sampler written before this sounds as it did** (`m_sampler_old`, on reading a device whose file says
version 1; the sampler's types say 2 now). Its length becomes an end; its filter is on if its frequency was
turned down; its second mode (GATE, at full while held, falling by its decay when let go) is CLASSIC with a
full sustain and that release. This holds for projects, kits and presets, the page's kept ones too. The
recorded sound of the seven scenes is unchanged.

**The Move's own kits** (section 64) carry more for it: a pad that sounds only while held is CLASSIC with its
release; a high-pass filter and a filter's resonance are carried.

**Tradeoffs**

- **The filter's frequency does nothing until a kind is chosen**, on the page and on the Move's MAIN page
  alike. That is what "optional" was taken to mean; a knob that seems dead is its cost.
- **A step's lock on the old length** is read as a lock on the end. With a start of nothing they are the same;
  with a start further in, that step plays a little longer than it did.
- **The loop is for CLASSIC only.** Switched on in 1-SHOT it waits, and the page says so.
- **The Move's kit pad page moved**: it is the fourth of four on a sampler pad (the third of three on a drum
  synth, where it was), and stays shown when the pad chosen holds the other kind.
- **One outline window an engine**, in the page's own; a host keeps one a page.
- Zooming is by the page asking again: the outline lags the hand by a thirtieth of a second or so.
- A kit pad's device had room for sixteen values; the sampler has seventeen and the routing four. It has room
  for twenty-eight now (it would have written past its end).

**Checked**

- `make smp-test` (new, 16 checks, sound measured in memory): both modes, the sustain, the start and end, an
  end before the start, the loop held three times the sound's length with the largest step at its seam no
  larger than the wave's own, the loop's ends measured between start and end, no loop in 1-SHOT, backwards with
  and without a loop, the three filters each against a low, a middle and a high tone, resonance, no filtering
  with none chosen, a kit written now read back, and one written as version 1 read as it sounded.
- `make check`: 429, none failing; the recorded sound unchanged. In it: the Move's three pages walked
  (`tests/sampler.txt`), the outline of a stretch asked of a host and the whole again (`make host-test`).
- In a browser at no volume: CLASSIC, LOOP and the low-pass chosen; the start, the end and both of the loop's
  ends dragged; the outline dragged up (drawn close, in more detail) and sideways. Pictures of the Move's pages
  looked at (`docs/img/m6-sampler-pages.png`).

**Not checked**

- **By ear, anything**: how the loop's seam, the filters and the release sound; whether the Move's kits sound
  nearer to the Move's with what is now carried.
- On the Move. A sampler track (the same code as a pad's). A page that controls the Move, by hand.
- The cost of the ringing filter on the Move with many pads sounding (a few multiplications a frame a voice).

## 70. The sampler's modes have their own knobs; idle knobs are grey; a pad's send into the effects (1 December 2026)

The owner, of section 69's sampler: "I'd do a column with the modes on the left side of the waveform. The
parameters for each mode should be different. Classic has an envelope, 1-shot should have fade in/fade out. The
start/end loop start/loop end, fade in, fade out should all be step lockable parameters. If a feature like the
filter is disabled, the knobs should also be greyed out or something. Also it would be nice if you could set a
send level to the track FX per drum pad, not just route pass it."

**What was built**

- **Each mode has its own values.** 1-SHOT has a **fade in** and a **fade out** (`SM_FIN`, `SM_FOUT`: the
  fade out is over the last of what plays, by its place in the sound, so it ends at nothing whatever the
  tuning). CLASSIC has the envelope: attack, decay, sustain, release. The envelope does nothing to 1-SHOT and
  the fades nothing to CLASSIC.
- **The page**: a column at the left of the picture with the two modes, REVERSE and LOOP; the picture; the
  filter's kind under it; then the knobs: the tuning, **the mode's own** (two fades, or the envelope's four),
  the filter's two, pan and level. In 1-SHOT the fades are drawn on the picture as slopes, as far along as each
  lasts.
- **On the Move** the knobs follow the mode too (`smp_pages` in `core/ctl.c`): the fourth and fifth knobs of
  MAIN, and the first two of SHAPE, are the fades in 1-SHOT and the attack and decay in CLASSIC. Everything
  else keeps its knob.
- **A value that does nothing as things stand is grey** (`c_idle`): the filter's frequency and resonance with
  no filter chosen; the loop and its two ends in 1-SHOT, and the ends with the loop off; the sustain and the
  release in 1-SHOT. On the page its knob and words are grey and its tip says why; it can still be turned. On
  the Move its fader's cap is hollow, its light is at its dimmest, a touch shows why under the value (FILTER
  OFF) and **says why** ("Filter Frequency: 20.00 kilohertz. The filter is off").
- **Locks.** The start, the end, the loop's two ends and the two fades can each be locked on a step: they are
  the device's own values and were made lockable with it. On the page, with a step chosen for locks, dragging
  an end of the picture locks it on that step, as turning a knob does; on the Move, a step held and the knob
  turned.
- **A pad's send into the track's effects** (`PS_FX`, on the pad's routing): how much of the pad goes into
  the effects where it enters them; **the rest goes past them all**. At all of it (as every pad was) nothing
  is changed. It is a knob on the page's routing panel and the seventh on the Move's PAD page, grey where the
  track has no effects or the pad already goes past them.

**Older samplers still sound as they did** (versions 1 and 2 to 3). A sound that played out with a decay is
read as CLASSIC with no sustain and a release as long as its decay: it falls away at the one rate whether the
note is held or let go, which is what it did, frame for frame. One with only an attack stays 1-SHOT, its
attack its fade in (the same rise). The Move's own kits are read the same way.

**Tradeoffs**

- **A split, not a send beside the dry sound**: what is sent into the effects is taken from what goes past
  them. With all of it sent a pad is as it was; a send that left the dry sound whole would double anything
  the effects let through unchanged.
- **Drum sounds that had a decay are shown as CLASSIC now**, most of the Move's own kits among them. They
  sound the same; the name is the cost of the modes having their own values.
- **One case is not the same**: a sound that had both a slow attack and a decay, with its note let go while
  it was still rising, now begins to fall from there. Before, it rose to the top first.
- A grey knob can still be turned, so that a value can be set before its feature is switched on.
- The fade out is a straight slope; the fade in is the attack's own curve.

**Checked**

- `make smp-test`, 20 checks now: a fade in and a fade out measured, and the envelope's values doing nothing
  to 1-SHOT; versions 1 and 2 read (decay to CLASSIC, attack to fade in); the migrated sound the same frames
  whether let go at once or held; a pad's send at all, none and half through a filter shut below the tone.
- `make check`: 433, none failing; the recorded sound unchanged. In it `tests/sampler.txt`: the mode's knobs
  on MAIN in both modes, locks of the start and of the fade out on a held step, the idle filter frequency and
  the idle loop said with why, the pad's send said with why.
- In a browser at no volume: the column, both modes' knobs, the fades turned and drawn, the filter's knobs
  grey and then lit, the pad's send grey on a track with no effects. Pictures of the Move's pages looked at
  (`docs/img/m6-sampler-modes.png`).

**Not checked**

- By ear, anything. On the Move. A lock made by dragging an end of the picture on the page (the knobs' own
  way of locking is what it uses). The pad's send with effects on the track, in a browser.

## 71. The sampler, from the owner's hands again: the playhead, what is disabled, the fades, the two ends (1 December 2026)

The owner, of sections 69 and 70 on the page and on the unit: "Playhead does not show on browser for the classic
mode. Disabled parameters should be communicated somehow on the Move's screen when disabled. Fade in/ fade out
should not be able to cross each other on the top. Fade In has priority over fade out. When adjusting the start
and end on the move each is drawn as a different type of dashed line. I would draw the one your adjusting as a
solid line and the one you are not adjusting as a dashed line in the same style as the end point".

**What was built**

- **The playhead is the engine's own.** The page drew a line where it reckoned the sound had got to, from the
  time of the last hit, and drew none where the sound loops. The engine now says where the newest note of the
  chosen pad is reading its sound (`d_smp_pos`, the first of the live values on a kit or a sampler track), and
  the page draws that: in both modes, round the loop, backwards, at any tuning, gone when the sound is. The
  Move's picture of the sample has the same line.
- **What is disabled is shown plainly on the Move.** Section 70 gave an idle knob a hollow cap and a small
  word under the value; that was not enough. Now: its fader is **struck through**, as a device switched off
  is on the belt; **a picture all of whose knobs are idle is greyed and struck through** (the filter's bars
  with no filter chosen, the envelope in 1-SHOT); and an idle knob touched has **why in a dark box on the
  banner** (FILTER OFF), with its picture struck through and its value and bar greyed. It is still said.
- **The fades do not cross.** The fade in comes first; the fade out has what is left of the sound after it, and
  no more: in the sound (the engine shortens the fade out), and in both pictures, where the two slopes meet at
  the top at the most. The Move's slopes are now as long as the fades last against the sound, as the page's are.
- **The two ends on the Move** are each a broken line of the one kind (the end's); **the one under the hand
  is a whole line**. The same for the loop's two ends: the one under the hand runs the height of the picture.

**Tradeoffs**

- A playhead that tells the truth is short-lived in CLASSIC: a pad clicked and let go sounds for its release
  and no longer, and the line is there for as long. Held, or looping, it stays.
- A page joined to a host older than this draws the playhead at the sound's start, always: that host's first
  live value is something else.
- Greyed is every other dot taken out: on this panel there is no grey.

**Checked**

- `make smp-test`, 23 checks: a fade out longer than what the fade in leaves begins where the fade in ends; the
  reading place while silent, through a sound, and after it; a looping sound's reading place staying between
  the loop's two ends.
- `make check`: 436, none failing; the recorded sound unchanged.
- In the simulator, pictures looked at (`docs/img/m6-sampler-idle.png`): the start and the end each under the
  hand, whole against broken; the loop's start under the hand; the filter's frequency touched with no filter
  (banner, greyed, struck); SHAPE in both modes with the idle picture greyed; the idle faders struck; two long
  fades meeting at the top; the reading place a line through the wave.
- In a browser at no volume: nothing drawn while silent; a pad held in CLASSIC with the loop on, the line
  inside the loop.

**Not checked**

- On the Move's panel: whether struck and greyed read at that size. By ear, anything.

## 72. Longer envelope times; the Move's pages tidied (1 December 2026)

The owner, with the unit in hand: "Attack should go up to 20seconds, Decay and release up to 60 seconds.
Adjusting level on the Move does not need to show the bar since the triangular bar communicates everything.
Disabled cuttoff diagonal line not needed, the dithered rendering is enough to communicate. I'd also nix the
diagonal lines on the little param sliders. I should be able to on the same page be able to adjust start/end and
loop start and loop end. On the send page with 8 icons for each parameter there is no need to show the 8 knob
sliders, nix those then use the additional vertical space to improve those icons."

**What was built**

- **The sampler's attack goes to twenty seconds, its decay and its release to sixty** (they ended at four and
  at eight). A value kept before this is **moved along its knob to where the same time lies** (the sampler's
  types say version 4; `m_sampler_old`), so a project, a kit or a preset sounds as it did. The fades' knobs are
  as they were.
- **The start, the end and the loop's two ends are on one page of the Move**: PLAY is the mode, backwards,
  the loop, the start, the end, the loop's start and its end. MAIN keeps the start and the end where they were.
- **Greyed says disabled; nothing is drawn through it.** The lines through an idle picture, through an idle
  knob's card and through an idle fader are gone. An idle fader's cap is greyed.
- **The level under the hand has no bar**: its wedge says how far along it is.
- **A page with no picture of its own has no faders.** Its pictograms have the room: two rows of four, each
  taller, **each with its name under it** in the small face; one that does nothing as things stand is greyed.
  This is the kit pad's own page, every effect's, the drum synth's, and any page whose values belong to no
  picture. Each pictogram already shows its value, which the fader said again.

**Tradeoffs**

- **The sampler's alone.** The synths' envelopes end where they did (8 s); the owner's words were said of the
  sampler, and the synths' values are in every recorded scene.
- **The names under the pictograms were not asked for**: "improve those icons" was taken to mean bigger and
  told apart. They are eight letters at the most, so PREDELAY fits and RESONANCE does not.
- With the faders gone from those pages, which knobs are dark is seen by which places have no pictogram.
- A long time is a small turn at the top of its knob: the last tenth of the release's knob is 23 s to 60 s.

**Checked**

- `make smp-test`, 24 checks: an attack, a decay and a release set half way along the old knobs read back as
  the same times (63 ms, 200 ms, 200 ms); versions 1 and 2 still read as before, their times moved the same.
- `make check`: 437, none failing; the recorded sound unchanged (its sampler track's release is the same
  time, reckoned on the new knob).
- In the simulator, pictures looked at (`docs/img/m6-sampler-72.png`): MAIN with the idle fader's cap greyed;
  the idle frequency's card with no line through it; the level's card with no bar; PLAY with the seven
  faders and the loop's bracket; SHAPE with the filter's picture greyed; the attack at 381 ms on its new
  knob; the pad's own page and a reverb as large pictograms with their names.

**Not checked**

- On the Move's panel, any of it. By ear, a long attack or release.

## 73. The Move draws in close about a point under the hand; snap (1 December 2026)

The owner: "On the move's screen for longer samples it would be nice if the waveform would zoom in while
adjusting the start and end points. Ableton's own drum sampler also has a setting for snap which will place
markers on zero crossings".

**What it is now**

- **The picture draws in close.** While the knob of the start, the end, the loop's start or the loop's end is
  under the hand, the Move's picture shows **an eighth of the sound** about that point, and never less than a
  quarter of a second. A sound too short for that to be closer than the whole is drawn whole, as before.
  The point stays in the middle while it is turned, except at the sound's own ends, where the window stops.
  **A line along the bottom** is the whole sound, and its solid part is what the picture shows.
  What is drawn in the window is what was drawn before: the part that plays lit, the rest dotted, the point
  under the hand a solid line and the other a dashed one, the loop's bracket, the fades, the playhead.
  At rest, and under any other knob, the picture is the whole sound.
- **SNAP**, a switch of the sampler's, off unless switched on. With it on, the start, the end and the loop's
  two ends are each **played from the nearest place where the sound comes up through nothing**, looked for
  23 ms either way; with none that near, the place is as set. It is the eighth knob of PLAY on the Move, with
  a pictogram of its own, and a button under LOOP in the page's mode column. Spoken: "Snap: on".

**Tradeoffs**

- **The markers do not move.** Live moves the marker itself to the crossing. Here the value stays what the
  knob says, and the sound is played from the crossing: a point can then be locked on a step, or turned by
  a hundredth, without jumping, and switching snap off gives back exactly what was set. What is drawn is
  where the point is set, which with snap on can be up to 23 ms from where it plays. Not what was asked for
  to the letter; said to the owner.
- Only crossings going up are taken, so that a loop's two ends meet going the same way.
- Snap is not lockable on a step, and is one switch for all four points.
- An eighth, and a quarter of a second, are choices made here; nothing chooses them on the unit.
- The page was left as it is: its picture is already dragged closer by hand.
- A sampler stored before this has no snap in its file, and reads with it off: nothing sounds different.

**Checked**

- `make smp-test`, 25 checks. The new one: with snap on a sound that began at 0.0135 begins at 0.00000, and a
  loop's seam steps 0.063 where it stepped 0.075.
- `tests/sampler.txt`: knob 8 of PLAY says "Snap: on"; the start touched on PLAY says "Sample Start".
- `make check`: 438, none failing. `make golden`: the sound is as recorded.
- In the simulator, with a sound three seconds long made for it (bursts a quarter of a second apart),
  pictures looked at (`docs/img/m6-sampler-73.png`): MAIN at rest, the whole sound; the start touched, one
  burst and the solid line; the start turned, the window moved with it; the end touched; the loop's start
  touched, with its bracket; SNAP touched, the whole sound again.
- In the page, in a tab of its own with no sound: SNAP under LOOP lights when clicked.

**Not checked**

- On the Move's panel, any of it. By ear, that snap takes a click away.
- The page's SNAP by ear, and its help text beyond reading it.

## 74. The page's knobs: the label above; a sample's points as numbers; large and big knobs (1 December 2026)

The owner, with two pictures of Live's Drum Sampler: "We should have the label up top above the knob. Also I like
how in Ableton's drum sampler things like start position are not shown as knobs." Four mockups were drawn in the
page's own dots, live to drag (the artifact "Feverdream Knob Mockups"). Chosen from them: "I like B for knobs then
from A I like how start and end are done", and for the two larger sizes asked for, "Cap and arc".

**What it is now** (`web/js/main.js`; the Move's screen is not touched)

- **Every knob in the page has its label above it**, in the labels' ink, then the knob, then its value. A cell is
  the height it was, so no device moved. The label goes white under the pointer.
- **The sampler's start, end, loop start and loop end are each a number under the picture**, in its marker's
  colour, dragged up and down; the loop's are grey while there is no loop. The markers on the picture are still
  dragged where they stand. A number sets the same value with the same limits, and locks on a chosen step as the
  marker does. The picture gave ten dots of its height to them; the device is as tall as the drum synth's.
- **A knob has three sizes**: 13 dots, the ring it was; 19, large; 27, big. The two larger are a dark cap with a
  notch, and the value as a thinner arc standing off the cap.

**Tradeoffs, and what was chosen here and not by the owner**

- **Where the larger knobs are used.** The owner chose their look, not their places. Two places were given them
  here, where a panel had the room and one value is plainly the played one: the filter effect's frequency and
  resonance are large, and the drive's mix is big. Every other knob is 13 dots. Said to the owner.
- The 13-dot knob stays a ring, as chosen (B); at that size a cap and its arc are three dots of difference.
- A number is dragged up and down only, as Live's are; a marker is dragged sideways.
- A label is the labels' grey, as in the mockup chosen; before, a knob's label and value were the same ink.

**Not done, and still open**

- **The font.** Five were drawn for the owner (today's, the same with each letter as wide as it is, Silkscreen,
  Tiny5, Bitcount Single; in capitals or mixed case). None is chosen; the page's face is as it was.
- **The device randomizer**, drawn as a live mockup and not built: a strip at a device's right with random sources;
  MAP, then a drag on a value makes a mapping and sets how far, one way by default; a click switches it; Escape
  ends it. What the mockup assumed (four sources, one roll a note, one source a value) is not yet confirmed.

**Checked**

- In the page, in a tab of its own with no sound: the sampler with its four numbers, the start's number dragged
  (0 % to 9 %, its marker moving with it); the sub synth, the FM synth, the mix, a chorus, a kit pad's routing, each
  with labels above and nothing overlapping; the filter effect with two large knobs and the drive with a big one.
- `node --check web/js/main.js`. `make check`: 438, none failing (none of them draws the page).

**Not checked**

- Every device's panel: the drum synth, the pluck, the audio track's loop, the returns, the master and TUMBLE's
  own knobs were not opened. A number locked on a step. Safari and Firefox.

## 75. The page's two faces: Silkscreen on a device, 5 by 7 without serifs elsewhere (1 December 2026)

**What was asked**

From the font board of the knob mockups (eight faces by the end: today's, the same with each letter as wide as it
is, the same without serifs, Silkscreen, Tiny5, Micro 5, Pixelify Sans, Bitcount Single) the owner said: "I like
Tiny5 but it's a bit too small to read. I don't like the serifs in some of the other fonts. Silkscreen is nice and
clear", chose "Silkscreen capitals", and then: "other places like track names or presets we can use 5 x 7 without
serifs when we want to support cases. But I think the text on the devices looks nicest with Silkscreen".

**What was built** (`web/js/main.js`, `web/js/silk.js`; the Move's screen is not touched)

- **Three faces, one `text()`.** A face is its glyphs' columns, how far each moves the pen, and the gap it leaves
  after a letter. `FACE` is the one in use; `inFace(F, fn)` draws something in another.
  - `SANS`, the page's own: the core's 5 by 7 with the feet and caps taken off I, J, T, 1, i and l, each letter as
    wide as it is, the figures all one width so a number does not shift as it changes. It is made in the page from
    `font5.js`; `core/font5.h` is as it was.
  - `SILKF`, for the devices' row (`drawBar`, in the wide page and the phone's): Silkscreen, five dots tall, on dots
    1 to 5 of the seven-dot line, with the font's own two dots between letters.
  - `MONO`, for the screen the page starts on: the 5 by 7 as before, six dots a letter.
- **Silkscreen as a table.** `web/js/silk.js` is the font's 8 px size read out dot by dot in a browser (each glyph
  drawn on a canvas and its dots taken where the ink is; at that size the font's dots are the canvas's). The font
  gives its small letters the capitals' shapes, so they are not stored. Its licence, the SIL Open Font License 1.1,
  names no reserved font name and allows a modified version bundled with software if the notice and licence go with
  it: both are in that file in full, and `THIRD_PARTY_LICENSES.md` says so.
- **Words are measured, not counted.** `tw()` adds up the letters' widths; `fitw(s, w)` cuts words to a width. The
  seventeen places that cut a name to `floor(width / 6)` letters now call `fitw`, as do a knob's label, a pad's name
  and a lane's. The Info box and TUMBLE's note break their lines by width. The name being typed puts its mark and
  its chosen letters where the letters are. A knob's value that does not fit is closed up to its unit, then keeps
  the unit's first letter, then loses it (`fitv`): before, 1.10 HZ in a six-letter cell read "1.10 H".

**A fault found on the way, and mended**

The list of effects to add, and the list a device's swap button opens, were made straight from `INSERTS`, which has
an empty place wherever an outside device that is not an effect holds a number (PING, between LOFI and WOBBLE).
With one in it the add list's width could not be reckoned and the list was not drawn, though it was open and the
next click shut it; the swap list, by the code, would have stopped the page's drawing (not tried). Both are now made from `effectKinds()`,
which leaves the empty places out. This was there before this change (it is in the commit before).

**Tradeoffs, and what was chosen here and not by the owner**

- **What counts as "on a device".** Everything `drawBar` draws: each device's title, its labels, values and
  buttons, the kit's pad grid and its lanes' names, the empty place for an effect. The tabs over the row, the
  sixteen steps under it, lists opened from a device, and the Info box are the page's and are in the other face.
- **The other face is the one without serifs and with each letter as wide as it is,** as on the board. Nothing in
  the page relies on six dots a letter now but the start screen.
- **Capitals everywhere still.** `text()` writes in capitals as before, and names are still kept in capitals. The
  5 by 7 has small letters, so names in mixed case are possible; that is a change to how names are typed and kept
  (and to what the Move shows), and is not made here.
- Silkscreen's letters are 3 to 7 dots apart (I to M), 6 for most, so a device's words take about the room they
  did; a word of many M, N, W takes a dot more a letter and is cut by `fitw` where it would not fit.

**Checked**

- In the page, in a tab of its own with no sound, 1400 by 900: the start screen; the session; the browser's list;
  the kit (lanes, rack, pad routing), the sub synth, the FM synth, the sampler, the pluck; a filter, a comp, an EQ
  and a drive added from the list (the list drawn, each effect added); the mix; the two returns and the master; the
  CLIP tab, the ROUTES tab, the arrangement, the FILE list; a name typed with two letters chosen, then left; the
  phone's layout, its clips and its SOUND tab. No error in the console but the page's usual question to `/engine`.
- `node --check web/js/main.js`. `make check`: all passed (none of it draws the page).

**Not checked**

- The drum synth, the audio track's loop, TUMBLE, the crush, tremolo, gate, lofi and the outside devices' panels;
  a device folded shut; the browser's stars and tags at narrow widths; a clip's lanes with words in them (CONDITION,
  FUNCTION); a long status line. Safari and Firefox. The page as the Move serves it.

## 76. Names keep their small letters in the page (1 December 2026)

**What was asked**

After section 75 the owner was asked whether track and preset names should keep small letters next, and said
"Yes, mixed case". (Before: "other places like track names or presets we can use 5 x 7 without serifs when we want
to support cases".)

**What was found first**

The engine already keeps a name as the bytes it is given (`name_from` in `core/cmd.c`), and a project file writes
them as they are. The Move's screen writes every letter as a capital when it draws (`g_text` in `core/gfx.c`), so
it shows capitals whatever a name holds. Only the page made capitals of a name: where it was typed, and again
wherever anything was drawn. So this is a change to the page alone; nothing in `core/` or `plat/` is touched.

**What was built** (`web/js/main.js`, `web/js/library.js`)

- **A name is kept as typed.** The field a name is typed into no longer makes capitals of it, for a track, a clip,
  a scene, a device's own name, and a preset or kit of yours (`tidy()` keeps both cases). On a phone the keyboard
  offers a capital at the start of each word, not on every letter.
- **A name is drawn as typed, everything else in capitals as before.** `text()` and `tw()` still make capitals,
  unless called inside `cased()`; `ntext()` draws a name that way, cut to a width if given one. It is used for: a
  track's header, a clip's cell and a scene's in the session; the name being typed; a track's row and an item's
  clip in the arrangement; the browser's list; a track's row in ROUTES; the clip tab's title; the chosen track and
  clip at the right of the tabs; and the phone's tracks, clips and scenes.
- **Two names that differ only in case are one name** (`sameName()`): a preset saved as Bass replaces BASS, a free
  name is looked for without regard to case, and no two files of an exported library differ only in case, which a
  disk that ignores case could not hold.

**Tradeoffs, and what was chosen here and not by the owner**

- **Where a name still reads in capitals.** On a device (Silkscreen has no small letters), so a device's title
  shows GLASS PAD for Glass Pad. In the status line and the Info box, which are sentences in capitals. In lists
  opened by a click, whose lines are the page's words with a name in them. On the Move's screen. Said to the owner.
- **Clips, scenes and kits too**, though the owner named tracks and presets: they are typed into the same field.
- **Tags stay in capitals**: a tag is a word of the page's, and the ones it comes with are capitals.
- **Nothing that exists is changed.** Names typed before are capitals and stay so until typed again; the built-in
  presets and sounds are named in capitals by the engine. A sound file's name is still made capitals where it is
  loaded: not asked for, and it would show only in the browser.
- The browser's list draws every line as it is written, not only your own things; every other line in it is
  written in capitals already.

**Checked**

- In the page, in a tab of its own with no sound, opened so that nothing is kept: track 4 named Glass Pad: its
  header (cut to the room), its row in ROUTES and in the arrangement, the right of the tabs, each with small
  letters; the status line and its device's title in capitals. A sampler preset saved as Soft Keys: in the
  browser under PRESETS as typed.
- `make check`: all passed, 439 with one added (`web/test.mjs`: a name keeps its small letters; one that differs
  only in case replaces; two such go out as two files). Three of its checks expected capitals from `presetOf` and
  `kitOf` and now expect the name as given.

**Not checked**

- A clip's and a scene's name typed in small letters; a preset renamed to the same name in another case; a kit
  saved; the phone's layout with such names. A project with such names saved and opened again in the page, and on
  the Move: by the code the bytes go through and the Move draws capitals, but neither was run. What the Move's
  screen reader says for a name in small letters.

## 77. A knob turned under a sounding note is heard; a kit's pads muted and soloed (1 December 2026)

Asked for: "while playing notes in the kit if I adjusted a parameter like cuttoff, or the loop starts/ends they
don't take effect until I retrigger the sample", and "We should be able to mute/solo pads."

**A value turned while its note sounds**

- The fault: a sampler's voice worked everything out from its sound's values once, as the note started
  (`smp_on`), and never looked again. A kit's drum synth copied its values the same way (`e_drum`).
- Now a voice keeps what it was last set from, and at each stretch compares that with the sound's values as they
  stand; where one has been turned it is set again (`smp_set`, `core/dsp.c`). The drum synth's voice takes its
  pad's values at each stretch (`e_render`, `core/synths.c`).
- A value its step locked stays the step's for the life of that note: the voice keeps a bit for each (as the sub
  synth's voices do), and the knob does not take a lock back under the note.
- Taken under the note: the filter's kind, frequency and resonance; tuning; level and pan; the envelope's times
  and sustain, the two fades; the start, the end, the loop's switch and its two ends; snap. Not taken under the
  note: its mode (1-SHOT or CLASSIC) and REVERSE, which are how the note was begun.
- Level and pan are come to over about six milliseconds, not stepped to. The filter is set at each stretch (64
  frames at most), as the sub synth's is.
- The loop moved off the place a sound is reading: that place is brought round into the new loop at once. This
  is a jump in the sound and can click; it was chosen over waiting for the old loop to come round.
- The end moved back past the place a sound is reading (or the start past it, played backwards): the note is let
  go over a few milliseconds, as a choked pad is. The start moved under a forward note changes nothing heard
  until the next note, but for the loop's ends, which are measured from it.
- Tradeoff: twenty comparisons a voice a stretch, and three more multiplications a frame for the level and the
  two sides. With nothing turned the sound is the same frame for frame: `make golden` is as recorded.

**A pad muted, a pad soloed**

- Kept in the track as two sets of bits, a bit a pad (`fd_track.pmute`, `psolo`); in the project file as
  `pmute` and `psolo`, written only where either is set, so a file without them is as it always was.
- A muted pad's notes play nothing; with any pad soloed, only the soloed pads play (`m_pad_heard`). What a pad
  was sounding when it stops being heard is let go in a few milliseconds (`d_pad_hush`). The notes stay written.
  A pad that is not heard chokes nothing and does not light as struck.
- Commands `PAD_MUTE` (81) and `PAD_SOLO` (82): the pad, and 1 or 0. Only a kit takes them.
- A pad moved to another place takes its mute and solo with it (`PAD_SWAP`); a pad emptied loses them. A copy does
  not take them. A kit saved to the library does not carry them: they are the mixer's, like a track's own.
- The page: M and S on each pad of the Drum Rack, at its lower right, as Live's Drum Rack has them. A pad not
  heard is sunk dark and its lane's name is grey. The choke group's number and the missing-sound mark moved up to
  the pad's right edge to make room. Each click is said in the status line.
- The Move: Mute held and a pad pressed mutes that pad or lets it be heard; with Shift also held it is soloed.
  Said and shown: "PAD 3 MUTED", "PAD 3 UNMUTED", "PAD 3 SOLO", "PAD 3 SOLO OFF". A pad not heard is barely lit
  (its track's colour at a quarter of the dim level); the chosen pad stays white.
- Not built: a muted pad's notes still go out as MIDI where the track sends its notes out, and still reach a
  track its notes are also sent to. Mute and solo are not steps for undo, as a track's are not.

**Checked**

- `make smp-test`: 34 with 7 added. A low-pass turned down under a held note is heard (0.0846 to 0.0015); level
  halved under it comes to a quarter with no step larger than the sound's own; a loop moved under it is where it
  reads from then on (0.250 to 0.500); a locked frequency stays while the knob is opened, and the unlocked level
  still follows; an end moved back past the reading place lets the note go with no click; a muted pad plays
  nothing and is let go without a click; solo, the project read back, a pad moved, a synth track refused.
- `make golden`: as recorded. `tests/kitpads.txt`: Mute and a pad, with and without Shift, the words said and
  the pads' exact colours.
- In the page, silent, in a tab of its own: M clicked on a pad sinks it, lights M and greys its lane's name.

**Not checked**

- By ear: none of this was listened to. The click when a loop is moved off the reading place was not measured.
- S clicked in the page (only M was); a second bank's pads; the drum synth's values turned under its note (by
  the code, not by a test).
- On the Move itself: not installed.

## 78. Every knob in the page is a cap and an arc (1 December 2026)

Told: "The knobs on http://localhost:7730/ are also still using the Ring design and I liked the Cap and arc
design better." Section 74 built the cap and arc for the large and big sizes only and left the 13-dot knob a
ring, because the mockup's size board had shown only the two larger sizes both ways. That was a wrong reading of
the choice.

- `knob()` (`web/js/main.js`) now draws all three sizes one way: a dark cap with a grey rim and a notch, and the
  value as an arc standing off it. At 13 dots the arc is about a dot and a half thick, the cap seven dots across,
  and the notch runs from the middle to the rim.
- Seen in the page on the sub synth's knobs, enlarged. Not seen: every device's knobs one by one; a knob greyed
  as idle; the phone's layout.


## 79. The sampler's own effect, its LFO and its pitch envelope (1 December 2026)

Told, with pictures of Live's Drum Sampler and of Simpler's Controls tab: "Ableton has another Drum sampler
which has a section with various effects you can apply. I think we should add this to our drum sampler, and
the FX type should be step lockable", and "Ableton's simpler also has this second tab for controls which Is
nice in that it shows the filter settings, has a LFO you can turn on, and a pitch envelope".

**What was built**

- Eleven values more on the sampler (`SM_FX` to `SM_PDEC` in `core/core.h`; rows in `core/devices.c`), which
  now has 31 of the 32 a device may have. A project from before reads as it did: the new values take their
  defaults, which change nothing (`make golden`: as recorded).
- **The effect** (`SM_FX`, `SM_FXA`, `SM_FXB`): one of nine kinds, or none, worked out in the voice itself
  (`smp_set` and `smp_render` in `core/dsp.c`), so each note has its own. The kind is a choice a step can lock;
  its two values can be locked too. The kinds are the ones in the picture of Live's list:

  | Kind | First value | Second value |
  |---|---|---|
  | STRETCH | FACTOR: up to eight times as long, at the same pitch (two grains, overlapped) | GRAIN: 5 to 200 ms |
  | LOOP | OFFSET: where along the sound a short loop begins | LENGTH: 4 to 500 ms |
  | PITCH ENV | AMOUNT: from two octaves under to two over | DECAY: 5 ms to 2 s |
  | PUNCH | AMOUNT: the front up to four times as loud | TIME: 5 to 300 ms |
  | 8-BIT | RATE: frames read a second, down to 400 | BITS: from eight bits down to two |
  | FM | AMOUNT: how far a sine bends the pitch | FREQ: 1 Hz to 4 kHz |
  | RING MOD | AMOUNT: how much of the sound times a sine | FREQ: 20 Hz to 5 kHz |
  | SUB OSC | AMOUNT: a low sine as loud as the sound is | FREQ: 30 to 200 Hz |
  | NOISE | AMOUNT: noise as loud as the sound is | COLOR: how bright |

- **The LFO** (`SM_LRATE`, `SM_LWAVE`, and four amounts): 0.1 to 30 Hz; sine, triangle, saw, square or random;
  it begins afresh with each note and moves the level, the pitch (up to an octave), the pan and the filter's
  frequency, each by its own amount.
- **The pitch envelope** (`SM_PENV`, `SM_PDEC`): the note begins up to four octaves off its pitch and comes
  home over 5 ms to 5 s.
- **The page** (`drawSmpControls`, `drawSmpFx` in `web/js/main.js`): SAMPLE and CONTROLS over the sampler's
  picture. CONTROLS shows the filter's shape, the LFO's wave and the pitch envelope's curve, each with its
  values as numbers under it, dragged up and down. A box FX at the right has the kind (a list), a picture of
  what that kind does to a sound, and two knobs named for the kind. With a step chosen, picking a kind locks it
  on that step, and a mark shows on the name. The panel is 96 dots wider.
- **The Move**: two pages more on the sampler, FX (the kind, its two values, the pitch envelope's two) and LFO
  (six values), between SHAPE and the pad's own page, which stays the last: a kit's sampler pad has six pages
  now where it had four. The effect's two knobs are drawn and said under their kind's names ("Stretch Factor",
  "Loop Length").

**Choices of mine, to be told otherwise**

- The names of the two knobs, beyond Stretch's FACTOR and GRAIN which the picture shows, are from memory of
  Live and from what each value does; they were not checked against Live.
- The two values are shared by all kinds: changing the kind keeps where the knobs stand. Live keeps a pair for
  each kind.
- The LFO has no switch. It is on when one of its four amounts is above nothing, which costs no value; there is
  room for one value more on the sampler and a switch would take it.
- The pitch envelope is an amount and a decay, not Simpler's four-stage envelope.
- Every amount is shown as a percentage, also where a truer unit exists (the stretch's factor, the frequencies).
- On the Move the new values use pictures that were there already; none was drawn for them.
- The pad's own page staying last puts it five turns of the wheel from MAIN rather than three.
- LOOP in 1-SHOT lasts as long as the sound would have lasted, then ends.

**Checked**

- `make smp-test`: eleven checks more, one for each kind, one for the LFO and one that a step's lock of the
  kind is heard on that step only and that the effect is kept with the kit. They measure the sound: PUNCH
  0.3252 in the first 5 ms against 0.0846 plain; RING MOD of a 441 Hz tone by 1 kHz leaves 0.0004 at 441 Hz
  and 0.0424 at 1441 Hz; STRETCH makes half a second 2.75 times as long and comes up through nothing 41 times
  in a tenth of a second against 44 plain; SUB OSC and NOISE are silent once the sound has ended.
- `make check`: all passed, 433 checks. `tests/sampler.txt` turns to the FX and the LFO pages on the simulated
  Move and hears their names said; `tests/pads.txt` and `tests/keeping.txt` reach the pad's page two turns
  further on.
- In the page, silent, in a tab of its own: the list of kinds; PUNCH, 8-BIT and STRETCH chosen, each with its
  picture and its knobs' names; 8-BIT locked on step 5, the mark shown, and OFF again with the step let go;
  the CONTROLS tab with a low-pass drawn, the LFO's wave changed to square, the LFO's level and the pitch
  envelope's amount dragged.
- The two new pages as the simulated Move draws them (`build/shots/j6-smp-fx.pgm`, `j7-smp-lfo.pgm`): two
  labels were cut off at eight letters and were shortened to P ENV and P DECAY.

**Not checked**

- By ear: none of it was listened to. Whether the kinds sound like Live's was not compared, and STRETCH with
  two grains will not be as smooth as Live's.
- What the engine's load is with many notes each stretching: not measured.
- A sampler track that is not a kit, in the page and on the Move, beyond the tests' own.
- On the Move itself: not installed.

## 80. Values that follow a source: random, expression, a kit's macros (1 December 2026)

Told, over a day of mockups (the artifact "Feverdream Knob Mockups", nine versions): a strip at a device's
right that randomizes its knobs, "a convenient optional feature that comes with a device", which can also
"subtly randomize a pads timing so it gets played a bit off grid" and "modulate a pads velocity"; "a vertical
bar on right side of the device with buttons that work as tabs to open the randomizer, expression mapping and
such"; "an expression mapper that works similar to the randomizer for mappings but allows you to map velocity,
pitchbend, modwheel, aftertouch"; "a macro rack for the kit up to 16 macros that you can macro map to anything
inside the kit, including FX sends", with the macros "on left side similar to how it's done in Ableton Live";
while mapping, "a list of them should take over the left side browser so you can edit ranges"; "+ button
always adds two macros"; and, asked whether a mapped knob stays turnable or is taken over as in Live: "Take it
over". Asked whether to build what the mockup shows: "Yes, build it".

**What was built**

- **Mappings in the project** (`fd_map` in `core/core.h`, the functions `m_map_*` in `core/model.c`). A track
  keeps up to 64. Each names a device by its instance id, as a lock does, a value of it, a layer, a source and
  two numbers. Three layers:

  | Layer | Sources | What the numbers are | What it does to the value |
  |---|---|---|---|
  | Random | four a device, each given a new number by every note | how far, -1 to 1; one way (UNI) or both (BI) | adds to where the knob stands, for that note |
  | Expression | how hard the note was struck, the pitch wheel, the mod wheel, pressure | how far, -1 to 1; the pitch wheel reaches both ways | adds to where the knob stands |
  | Macro | a kit's macros, 2 to 16 | a MIN and a MAX | writes the value: it stands between MIN and MAX as the macro is turned |

  A value follows one source a layer. Only a value that turns smoothly can be mapped. Random and expression
  reach the instrument's own values (a synth, a sampler, a kit's pad); a macro reaches anything inside the kit
  with values: a pad, its routing and sends, an effect, the mix. The random layer has two values of its own
  that are not a device's: how hard the note is struck (from nothing to twice as hard) and how late it sounds
  (up to 40 ms).
- **Three commands** (`core/cmd.def`): `MAP` (make, change how far, MIN, MAX, on and off, take away, a random
  source one way or both), `MACRO` (turn one, how many there are, a name) and `EXPR` (the wheels and pressure
  moved from a page). `MIDI_IN` now also takes the pitch wheel, controller 1 and both kinds of pressure.
- **A macro holds what it is mapped to**, as Live's does. `m_mac_apply` writes the value, so voices, the file,
  the page and the Move all see a knob that has been turned. `PARAM_SET` on a held value is refused ("A macro
  holds that value: turn the macro"), for a lock too. Switched off or taken away, the mapping lets go and the
  value is back at its MIN, which is where it stood when it was mapped.
- **What a note does with them** (`core/mod.c`, new; called from `core/dsp.c`, `core/synths.c` and
  `core/seq.c`). As a note starts the device's four sources are rolled, the velocity mapping is applied, and
  the offsets go in beside the step's locks. The sampler's voice also follows the wheels and pressure while it
  sounds. A note the sequencer plays is pushed late by the timing mapping before it is queued.
- **Kept**: in the project (`"maps"`, and for a kit `"nmac"`, `"mac"`, `"macn"`), in the deltas a page gets,
  and in a kit, where a mapping names its device by its place (pad, routing or effect, and which) so it lands
  on the new rack's own devices. Copying a pad copies its mappings. The page's own kit text
  (`kitOf` in `web/js/library.js`) carries them the same way.
- **The page** (`web/js/main.js`, the part headed "values that follow a source"):
  - An instrument has a bar of two icon tabs glued to its right edge, a die and a press. One strip is open at
    a time beyond it. Put away, a tab that has something working shows a white dot.
  - RANDOM: four sources, each with MAP, UNI or BI, and a bar showing the number its newest note gave it;
    beside them EACH NOTE, with VELOCITY and TIMING as lines to drag on.
  - EXPRESSION: the four sources, each with MAP, what it reads now, and a bar. The wheels and pressure can be
    dragged there by hand; the pitch wheel springs back.
  - A kit has a bar at its far left with the macros' tab and, under it, + and -, which change the count by two.
    Open, the macros stand between the bar and the pads in two rows that fill the kit's height: a name to
    click for mapping (right-click to rename), a knob, a value.
  - Mapping is the same for all three: press MAP or a macro's name, drag a knob for how far, click the knob to
    switch that off and on, Escape or DONE to end. While it lasts, the browser's place holds the list of that
    layer's mappings on the track: on and off, the source, where, the value, MIN and MAX to drag, X.
  - A mapped knob shows its reach as a band outside it in the source's colour, with a white mark where the
    value stands now. A knob a macro holds is the macro's green with the macro's number, whether the macros
    are open or not, and cannot be turned.
  - Where a device, its bar and a strip meet they share one straight line, with no rounded corner.
  - Every control has its words in the Info box and says what it did in the status line.
- **The Move**: no surface for any of it yet. A knob a macro holds is refused there with a toast HELD BY A MACRO
  and the engine's words spoken. What was mapped in the page is heard on the Move.

**Choices of mine, not asked for**

- Only macros take a knob over. Random and expression add to where the knob stands. "Take it over" answered a
  question about macros.
- A new macro mapping starts with MIN where the knob stands and the drag sets MAX. Live maps the whole range.
- A value let go by its macro returns to its MIN.
- On a synth and on a drum synth, random and expression are read as the note starts; only the sampler follows
  a wheel while a note sounds.
- Timing throws late only, and only notes a clip plays. A pad struck by hand sounds at once, and a throw the
  early way lands on time.
- Velocity reaches from nothing to twice as hard, timing 40 ms.
- A kit carries its macros and mappings. A device's preset does not carry its random and expression mappings.
- A mapping whose device is gone is kept and does nothing; such ones are cleared when the table is full.
- The side bar's open tab is one choice for the whole page, not one a track.
- The list is 282 dots wide. Where the browser is narrower the page's right part moves over as mapping begins.
- UNI or BI is a random source's, kept in each of its mappings. The page remembers it for a source that has
  nothing mapped yet; that memory is lost when the page is loaded again.
- The telemetry's live block grew from 12 numbers to 20 with no new message number: a page and an engine of
  different versions would misread each other. They are always served together.

**Checked**

- `make smp-test`: six checks more. Velocity moves the level; the pitch wheel moves the pitch under a sounding
  note; a random source gives different values to different notes; random velocity and timing; a macro takes
  a value over, through a project saved and read, a kit saved and loaded; what may be mapped, and a copied pad.
- `make cmd-test`: the three commands are in the session it replays.
- `make web-test`: three checks more, through the page's own calls: a macro holds a value and a turn by hand
  is refused; the kit the page makes carries macros and mappings onto another track's own devices; macros
  taken away let go.
- `make check`: all passed, 466 checks.
- In the page, silent, in a tab of its own: the macros' bar and strip at 8, 12 and 16; a macro mapped to a
  pad's level, its delay send and the mix's pan, then turned, and all three moved; a held knob clicked, and
  the words that say whose it is; a macro renamed; the list's MAX and MIN dragged and a row switched off; the
  randomizer opened, two sources mapped to a knob, velocity and timing, one set to BI, and the sources seen
  to change while a clip played; the expression strip, the mod wheel mapped and moved by hand; a synth track
  with its bar and strip.

**Not checked**

- By ear: none of it was listened to.
- With a MIDI keyboard: the wheels and pressure coming in were not tried, in the page or on the Move.
- Undo and redo of a mapping, in the page.
- The list with more rows than fit, and the list's drags for a random or an expression mapping.
- The macro's number beside a held knob was moved three dots after the last look, and not looked at again.
- A phone-sized page.
- On the Move itself: not installed.

## 81. A sample's points, and a picture's handles, follow a source too (1 December 2026)

Told, after trying section 80 in the page: "I was unable to assign macros or random to the non-knob parameters
like Start, End, Loop Start and Loop End. These should all be mappable and step lockable."

**What was wrong**

The engine took such a mapping all along: a sample's start, its end and its loop's two ends are values that
turn smoothly, and section 80's rules let them be mapped. The page did not offer it. A knob asks, as it is
drawn, whether a source is being mapped, and gives its drag to the source; the numbers under the sampler's
picture and the handles on it had drags of their own, which never asked. While a source was being mapped they
did nothing at all. The same was true of every handle and picture on a synth (an envelope's corners, a
filter's dot).

**What changed (the page only, `web/js/main.js`)**

- `claimed()`: the one question a value asks before it takes a drag of its own. A source is being mapped: the
  drag is the source's reach. A macro holds the value: it cannot be moved by hand, and says whose it is.
  Otherwise the value's own drag stands. A knob (`turn()`), the sampler's four numbers and its four handles
  all ask it.
- `mapPic()`: the same for a picture or a handle that stands for two values, one across and one up and down
  (`pad2()`, `grab()`). The first direction of the drag chooses which of the two the source takes.
- A handle on the sampler's picture maps as far as it is dragged: across the picture for the start and the
  end, across the lit part for the loop's ends.
- What shows: a mapped point's number reads how far the source moves it, in the source's colour, while that
  source is being mapped; a line along the picture's foot (start, end) or its head (the loop's ends) shows
  the reach; a point a macro holds is in the macro's green with its number. A synth's handle has a line
  through it for its reach, a picture three dots in its corner.
- The list in the browser's place is eight dots wider, so "LOOP START" is not cut short.

**Locking on a step** was there already for all four (they carry the lock flag in `core/devices.c`): a step is
chosen for locks with the small tab under it in the step row, not by clicking the step, which switches its
note. With a step chosen, the number or the handle dragged is that step's lock. A value a macro holds refuses
a lock, as it refuses the hand (section 80).

**Tradeoffs and limits**

- While a source is being mapped and a step is chosen for locks, a drag locks; it does not map. That was the
  knobs' rule and is now everybody's.
- A handle's reach on a synth picture is one drag across the picture for the whole range, so it is coarser
  than a knob's; the list's MIN and MAX set it finely.
- The tab that chooses a step for locks is small and dim. It was not changed here.

**Checked**

- `make check`: all passed, 466 checks. None of them covers the page's drags: no check was added.
- In the page, silent, in a tab of its own. A macro mapped to a pad's START and END by their numbers, then
  turned: both moved between MIN and MAX and read in the macro's colour with its number. A random source
  mapped to START and LOOP START by their numbers and to END and LOOP END by their handles, on a pad set to
  CLASSIC with its loop on: four rows in the list, the reach lines on the picture. On a synth track, a random
  source mapped to an envelope's decay and to an index envelope's sustain by their handles. LOOP END locked
  on step 5 with a random source still mapped to it; START locked on a step before that.

**Not checked**

- By ear: none of it was listened to.
- Expression mapped to these points: it takes the same path as random, and was not tried on its own.
- A two-value picture (`pad2()`) while mapping: the synth looked at had none; only handles were dragged.
- A sound drawn in close (zoomed) while its handle is mapped.
- On the Move: it has no surface for mapping yet, and nothing was installed.

## 82. Layers on a kit's pad (2 December 2026)

Proposed by the owner with a picture of Live's Drum Rack and its chain list: "each pad could stack several
different samplers or synths with options for: Stack, Velocity, Cycle, Random, Morph. On the Move itself you
could use the right side grid to select sample layers on bottom two rows and audition on top two rows", and "A
list of devices per layer could show up between the pads and the pad device". Mocked up first (the first board
of the "Feverdream Knob Mockups" artifact, versions 10 to 13); three comments there changed the drawing: the
mode is one list button over the layer rows, not five buttons; the box keeps no empty room for a value only
some modes have, and MORPH must be mappable by a macro and lockable on a step; the layers are a second icon
tab on the kit's left bar, put away by default, every pad starting with one layer. Then: "This looks good,
lets build it please".

**What a layer is (the engine)**

- A pad holds up to eight layers (`FD_NLAY`), each a device of its own: a sampler or a drum synth, with its
  own values, locks and mappings. The first is the pad's own place, `slot[pad]`, as before. Further layers
  live in thirty-two more places a track (`slot[32..63]`, `FD_NSLOT` 64), shared by the kit's pads: a kit
  holds 32 layers past its pads' first, and says so when they are used up. `fd_track.lay[pad][7]` names a
  pad's further places, `fd_slot.of` a place's pad, `fd_track.lay_sel` the layer shown of the chosen pad.
- A layer's own values (`fd_slot.lay[]`): level (0.8 is as it comes), the low and high end of its velocity
  range, its chance, mute and solo.
- The pad's mode and the mode's own values are on the pad's routing strip, so they are the pad's and are
  kept, locked and mapped as the strip's others are: `PS_MODE` (STACK, VELOCITY, CYCLE, RANDOM, MORPH),
  `PS_MORPH`, `PS_FADE` (both lockable and mappable), `PS_NOREP` (on by default).
- A hit (`core/dsp.c`): STACK sounds every layer; VELOCITY the layers whose range the hit falls in, crossing
  over where two ranges meet by as much as FADE says; CYCLE one a hit, in order, from the first again when
  the transport starts; RANDOM one a hit drawn by the layers' chances, never the same twice running with NO
  REPEAT on; MORPH the two layers the knob stands between, each as loud as it is near. An empty or muted
  layer is passed over. A soloed layer sounds on every hit, whatever the mode.
- The routing stays the pad's: level, pan, sends, choke group, the place it joins the effects, the pad's mute.
- In the project's text a further layer is a device of role `"layer"` (`"at"` its place, `"pad"` its pad,
  `"lay"` its six values when they are not as they come), and the track says `"laysel"`. A project with no
  further layers says nothing of layers and reads as before. A kit's text carries them too.
- One new command, `LAYER` (86): a layer added, taken away, shown, its six values set, and one layer heard
  by itself (nothing is written; strength 0 lets the pad's held sounds go). The commands that take a pad take
  a place: a pad, a layer's place, or 64 more than a pad for one more layer made by the command itself.
  Swapping, copying and clearing a pad take its layers along.

**The page (`web/js/main.js`)**

- The kit's left bar has a second tab, a stack of sheets, under the macros' knob. The two open independently
  (a macro mapped to MORPH needs both). Put away, the kit is pads and device as it was, and the layers go on
  sounding; a pad with more than one layer shows a mark for each in place of SMP or SYN.
- Shown, a box stands between the pads and the device: `PAD n > NAME`, how many of eight, the mode's list
  button, a row a layer (its number, lit when it sounded; its name; a ring for a drum synth; the mode's cell:
  a velocity range to drag in VELOCITY, a chance in RANDOM, the next in CYCLE, a share in MORPH; its level
  in decibels, dragged; M and S), a "+ DROP A SOUND HERE" row, and a line of status. The mode's own value is
  at the right of the rows and the box is wider only then: FADE, NO REPEAT, MORPH. MORPH is an ordinary knob
  of the strip: a macro maps to it, a step locks it.
- A click on a row shows that layer's device at the right, titled `LAYER n > NAME`; a press on its number
  plays it alone; a right-click lists HEAR IT ALONE, MUTE, TAKE THE LAYER AWAY. A sound dragged from the
  browser onto a row replaces that layer's; onto the + row it is one more layer. The + row's own list: DRUM
  SYNTH, A SOUND FILE.
- Loading, saving, presets, kits, the library, bundling and the missing-sound marks all go by the place of
  the layer shown, so each works on a layer as on a pad.
- Every change is said (`say()`), and the box's help is in the Info box.

**The Move**

- A third pad layout for a kit, LAYERS, beside 16 PADS and 32 PADS (Shift + step 8, knob 1). The left
  sixteen pads stay the kit's. On the right, the lower two rows choose a layer of the chosen pad (1 to 4,
  then 5 to 8) and the upper two play one alone, each two pads straight above its own. The chosen layer is
  white, the others the track's colour, a muted or empty one barely lit, no layer dark.
- Mute held and a choosing pad mutes that layer. Shift and the first free choosing pad makes an empty layer;
  Delete and a choosing pad takes one away. Its sound is given as a pad's is: the sheet's PAD SOURCE, or the
  browser, which follows the layer shown.
- A press among the layers puts a picture on the screen for a little under two seconds: the pad's name and
  the mode on top, the layer's name large, "LAYER n OF m", and eight boxes (filled: shown; a bar: muted; a
  dot: it just sounded). Each press is said.
- The pad's sound has one more knob page, LAYERS, after PAD: MODE, MORPH, FADE, NO REP. MORPH and FADE lock
  on a held step.
- The kit's sound, its picture and the browser follow the layer shown.

**Found on the way**

- `LAYER` was first written into `core/cmd.def` before `MACRO`, so the list's end stood one short and the
  page was never told the command existed: adding a layer from the page did nothing. It is last now, and
  `tools/cmdtest.c` sends it, so a command left out of the list is caught.
- `SOUNDS_CLEAN` made room for the names of sixteen places a track; a kit has had thirty-two since the
  second bank. It makes room for all sixty-four.
- `page_title()` wrote a pad's number past 19 with a sign for its second figure.

**Tradeoffs and choices (mine unless the owner's words are quoted above)**

- Thirty-two further layers a kit, shared, not eight for every pad: 32 pads of 8 would be 256 devices a
  track. The Move's memory with this was not measured.
- Voices are as they were, 12 sampler and 8 drum a track: a stack of layers uses a voice a layer and can
  steal sooner.
- Layer commands are not steps of undo; the page says so when a layer is taken away.
- VELOCITY's fade and MORPH share a hit by equal power; the page's cells show plain proportions.
- Solo passes the mode over. NO REPEAT is on by default. CYCLE begins again at the transport's start.
- A layer's missing sound marks its pad as missing; the page then lists that pad's sounds.
- Every kit's strip writes four more values.
- Random sources do not reach the strip, so MORPH follows a macro or a lock, not a random source.
- A pad copied where the kit has no room left is copied without the layers that do not fit.
- The page: the macros' + and - moved under the layers' tab; the name column is 58 dots wide, so the box is
  184 dots (236 with a mode's own value) where the mockup's was 151 and 207; a sound dropped on a pad's tile
  goes to its first layer; the tile shows the first layer that holds something.
- The Move: the layers' picture is a pop-up, not a standing screen, and uses the small 5 x 7 letters for its
  top line as the mockup did; a layer's level, range and chance cannot be set there yet; the LAYERS knobs
  are a page of their own, not part of PAD; Shift to add and Delete to take away are mine.
- Still asked and not answered: whether FADE and NO REPEAT should stand where MORPH does.

**Checked**

- `make check`: all passed, 506 checks. New: `make lay-test` (32 checks of the engine: each mode's sharing,
  measured layer by layer; level, mute, solo; locks and a macro on MORPH; swap, copy, clear; the limits; the
  project's and a kit's text), seven checks in `web/test.mjs` by the page's own commands, and
  `tests/layers.txt` for the Move (the layout, choosing, adding, hearing alone, the knob page, a lock on
  MORPH, mute, taking away; the words said each time; six pictures of the screen).
- In the page, silent, in a tab of its own: the tab opened and put away; layers added from the + row and by
  dragging a drum synth from the browser onto it; a sound dragged onto a row replaced that layer's; each of
  the five modes chosen from the list, the box wider only with a value of its own; a velocity range, a
  chance, FADE and MORPH dragged; MORPH locked on a step; a level dragged to -2.5 dB; mute, solo, NO REPEAT
  off; a layer taken away by its right-click list; another pad chosen (one layer); the count marks on the
  pad's tile.

**Not checked**

- By ear: none of it was listened to.
- On the Move itself: nothing was installed. The pads' colours, the pop-up and the words are from the
  simulator only, and what layers cost the Move's processor and memory is not known.
- In the page: a sound file loaded as a new layer from the computer (it needs a file chooser), a kit or a
  preset saved and loaded with layers through the page's own lists (the texts are checked in Node), a
  bundle exported with layers' sounds, a layer's sound missing, the Delete key on a layer, the Mapping
  list's row for a layer.
- A project with layers opened on an older build.


## 83. Nine points after the layers were tried (2 December 2026)

The owner tried the layers on the Move and in the page and sent nine points with two pictures. In their words
and what was done for each.

**1. "Browser sound previews only ever play audio through the computer. The preview should go through same
audio path as everywhere else"**

- A new command, `FC_PREVIEW` (87): a = 1 with a blob of mono floats at 44100 plays it once into the master,
  after the recorder's tap (so a preview is never recorded or resampled); a = 0 stops it with a short fade.
  At most twenty seconds are taken. `d_preview` in `core/dsp.c`.
- The page sends what it would have played (`w_preview`) whenever an engine is running, its own or the
  Move's, so the preview comes out wherever the rest does: the Move's speaker and phones, and the computer
  when Listen is on. The player in the browser still shows its line moving and its stop.
- Mine: the twenty seconds; that it plays at the master's level; that with `?vol=` asked for and a Move's
  engine the preview stays in the page (so a silent test stays silent).

**2. "design of the mute solo buttons on the pads does not look great. We can also drop the SMP"**

- A pad's tile: its name, a line, and under it M at the left, S at the right, plain letters that become a
  block when on. Between them a mark: a tick for each layer past the first, a ring for a drum synth. No SMP
  or SYN. The drawing is mine and has not been approved.

**3. "The layers on the move have no way to add a new layer ... lower 8 layer pads should select and also
preview that layer when stopped. The upper 8 layer pads should do 8 pitches of the selected pad"**

- Lower two rows: a press chooses that layer and, with the transport stopped, plays it alone. The first free
  place is barely lit; a press there makes a layer and opens the list of what it can hold. A place past it
  says which comes first.
- Upper two rows: the whole pad at its own pitch and seven semitones up (`FC_LAYER` b = 10, `fd_kit_semis`,
  `d_pad_pitched`). The screen reader says "KICK, up 3".
- Mute + a layer's pad and Delete + a layer's pad as before; Shift is no longer needed to add.
- Mine: semitones (not a scale), upward only, by hand only: these hits are not recorded into a clip.

**4. "I should be able to drop to any empty slot"** Every empty row of the layer box takes a drop, and a click
on one opens the same short list (drum synth, a sound file). The layer goes in the next free place, whichever
empty row was used.

**5. "you should be able to use the bar as a slider"** In STACK the bar is the layer's level: drag along it.
A tick marks 0 dB. The number still takes a drag.

**6. "clicking to add a step on a lane is previewing the whole column"** `q_audition` takes a pitch;
`FC_NOTE_TOGGLE` on a kit plays only the note set down, and `FC_AUDITION` with b plays one pad of a step.

**7. "no good way to step lock parameters to steps in the browser"**

- A step is picked by holding it (300 ms), or by a click with Shift, or with Cmd (Ctrl elsewhere). Picked, it
  is outlined; any value turned is locked on that step. Escape, or UNLOCK, lets go. This works in the lanes
  and on the strip of sixteen under the devices.
- A lane's step with a lock shows a small diamond; a lock on a step with no note of that pad (a ghost step)
  shows the diamond alone. The words are in the Info box, not on the device.

**8. "holding should never disable a step ... a ghost step"**

- On the Move a step that is on is cleared only by a click shorter than 180 ms (`FD_CLEAR_MS`); a press of
  300 ms was already a hold. In the simulator I could not make a hold of 300 ms or more clear a step; a
  press between 180 and 300 ms did, which is what I take the owner to have met. That reading is mine.
- An empty step held and a knob turned keeps the lock and gets no note. On a kit the lock is now heard
  (`d_trigless` has a kit branch: the lock is put on that pad's sounding voices), also when the step holds
  another pad's note.
- Not built: the "trig lane in the clip view" the owner said could be added. Not covered: ghost steps on a
  lane with its own playhead.

**9. "Devices should have one main height ... fill the bottom second row"** A device is 156 dots high whatever
the panel's height; macros no longer stretch. When the panel is tall enough for two (or more) rows, a device
or glued group that would run past the right edge starts the next row. A group wider than the panel still
scrolls.

**A test that was passing by accident.** `seq-test`'s storm asked for some notes dropped. They were dropped
only because every note set down used to play its whole step, which filled the queue before the first block.
With point 6 the storm drops nothing, which is the truth of it. The check now asks the storm for no stall and
the cap, and a separate one fills the queue by hand and asks that notes are then dropped whole and counted.

**Checked.** `make check`: 512 checks, all pass (the simulator's script `tests/layers.txt` rewritten for the
pads' new jobs; `web/test.mjs` has a block for this section: preview, a lane's step heard alone, a ghost step
kept and heard on a kit, a pad pitched). In the page, silent, in a tab of my own: the tiles, the level bar
dragged, an empty row clicked and a drum synth put there, a step picked with Shift and a knob locked on it,
an empty step picked without a note appearing, Escape, the devices keeping their height and wrapping to a
second row, the preview player.

**Not checked.** Nothing here is installed on the Move, so the previews have not been heard from it, nor the
pitch rows or the press timing felt on its pads. Nothing was listened to. Hold-to-pick with a real mouse held
still (the test used Shift). A drop from the browser onto a lower empty row (a click was used).

## 84. MULT, a pad dropped onto a pad, SEQUENCE, and Bake (2 December 2026)

Four things the owner asked for after section 83, in their words.

**"If a pad has more than 1 layer, pad text should show MULT"** In the page a pad's tile reads MULT when it
holds more than one layer, as a Drum Rack's pad reads Multi. The layers' box, the lanes and the pad's tip keep
the name of what it holds. Mine: that it is the tile's name that changes, and nothing on the Move's screen.

**"while holding command or control ... drop the pad on to another pad ... add the pad you're dragging to the
target pad as a new layer, or bring in the additional layers if dragging and dropping a multi pad"**

- `FC_PAD_STACK` (88): pad b gets a copy of every layer of pad a that holds something, in order, each a device
  of its own with its values, level, sound and what follows its sources. A pad b that holds nothing takes the
  first as its first. The result says how many found no room (eight a pad, thirty-two further places a kit).
- The page: a pad carried and let go over another with Cmd or Ctrl held. The tag at the pointer reads
  "+ LAYER". The layers' box opens.
- Mine: the carried pad stays as it was (a copy, not a move); the target keeps its own mode and routing; a
  layer's wait (below) comes along, the source pad's mode does not.

**"another layer mode for Sequence in which each layer gets played but each can be offset in time"**

- `PM_SEQ`, the sixth mode, SEQUENCE. A layer has one more value, `LA_AFTER` (`FC_LAYER` b = 11): 0 with the
  hit, 1 two seconds after. In SEQUENCE every layer sounds, each after its own wait; the other modes pass the
  value over. In the file it is a value of its own beside the layer's six (`"after"`), so an older build reads
  the project and loses only this.
- The waiting layers are a short queue in `core/dsp.c` (48 at once). One sounds at the block its time falls in
  (64 frames, a millisecond and a half). A pad muted, choked by its group, or its track let go takes its
  waiting layers with it. A step's locks and the pitch of a pad played off its pitch hold for the late layers.
- The page: the mode's list has SEQUENCE; a layer's bar is then its wait, dragged across (10 ms a dot),
  double-click for none, the milliseconds written in the bar.
- The Move: SEQUENCE is the last choice of the MODE knob and is said. A layer's wait cannot be set there; nor
  can a layer's level, range or chance, which were already the page's alone.
- Mine: milliseconds and not steps of the tempo; two seconds at the most; a wait under a block is none.

**"right click on a pad and run a Bake function ... Bake, just bakes the pad, and Bake + FX, bakes the sample
running through full master FX"**

- `FC_PAD_BAKE` (89). The engine strikes the pad once, as hard as can be, and writes down what sounds until it
  has been silent four tenths of a second with no layer still to come, fifteen seconds at the most. b = 0: the
  pad's own voices as they leave for the effects, summed to one channel. b = 1: the mix before the master's
  level, so the track's effects, the returns and the master's effects are in it.
- The host then puts it away (b = 2, the settle, given the way a recording's is: `fd_rec_settle`, and the
  server's thread on the Move): a copy just its size, its end let down over 256 frames, stored with the
  project as a recording is. The pad's further layers go; the pad holds a new sampler with that sound, named
  for what it held and "BK". Its routing, choke and mute stay.
- A new sampler plays a sound at 0.8 x 0.8 x 0.9 of what it holds, so the sound is written that much hotter:
  a hit on the baked pad is as loud as a hit on the pad was (checked: 0.1313 against 0.1314).
- After BAKE + FX the pad enters past the track's effects and sends nothing to the returns. The master's
  effects and the track's fader still act on it again; nothing can take those off one pad.
- BAKE + FX is refused while the transport runs (everything that sounds is written down) and on a track that
  is not heard. A pad that holds nothing is refused. A sound that lasts as long as it is held is held a second.
- The page: right-click a pad, BAKE or BAKE + FX. It is heard as it is baked, takes as long as the sound, and
  says when it is done. With the engine in the page the page fetches the sound to keep it.
- Not undone: like the other pad and layer changes this is no step of undo, and the menu says so.
- Mine: struck at full strength; one channel (a pad's pan is not in the bake); the name; that the pad's
  layers are replaced rather than kept beside the new sound.

**Not on the Move.** Baking, stacking a pad onto a pad and a layer's wait have no gesture on the Move yet.
The owner counts that a fault (section 83, point 3), so it is owed.

**Checked.** `make check`: 519 checks, all pass. New in `web/test.mjs`: SEQUENCE sounds a layer at its time
and STACK with the hit; a pad stacked onto a pad, onto an empty pad, and an empty one refused; a pad baked
sounds as it did; BAKE + FX refused while playing and, stopped, leaving the pad past the effects. `cmd-test`
gives the new commands. In the page, silent, in a tab of my own: a pad dropped on another with Cmd held
(the events made by hand, since the browser tool's drag carries no keys), MULT on the tile, SEQUENCE chosen
and a wait dragged, the right-click list, a pad baked and renamed.

**Not checked.** Nothing was listened to. Nothing of this is installed on the Move. Ctrl on a real keyboard,
and Cmd held on a real drag. A bake on the Move's engine from the page (the settle through the server's
thread is written and compiled, not run). A project with a baked pad saved, closed and opened again in the
browser.

## 85. Bake's options and undo, five seconds, and sounds of two channels (2 December 2026)

The owner answered the four choices of section 84 and asked for one thing more: "Maybe top out at 5
seconds"; Bake "Should have stereo or mono option and a selectable velocity that defaults to 100 in 0-127
scale"; "This should be undoable"; of BAKE + FX acting twice, "That's to be expected, we might want a
setting for recording a tail though"; "Guessing for Bake it should pop-up a bake window with all the
options"; and "our sampler should also support stereo samples".

**SEQUENCE.** A layer's wait reaches five seconds (`FD_LAY_AFTER_S`). The value in the file is still 0 to 1
of the whole, so a project saved under section 84 plays its waits two and a half times as long. Nothing but
that day's tests had one. In the page the bar is dragged at 10 ms a dot, as before.

**Sounds of two channels.**
- A sound in the sampler is one channel or two (`fd_samp`: `r`, the right, lies after the left in the same
  memory). A voice reads both at one place and takes each through its effect, its filter and its envelope by
  itself; the pan weighs the two sides. A sound of one channel plays as it always did.
- WAV and AIFF files of two channels are kept as two for a sampler and a kit; more than two are made one. An
  audio track's clips play one channel still: two are made one as they are loaded there.
- `PAD_SAMPLE` with d = 2 takes two channels, the left's frames and then the right's. The page decodes a
  file of two channels as two, keeps it so, sends it so and writes it out so (`wavFloat`, `wavRead`), and
  says IN STEREO when one is loaded. A recording kept with the project is written of two channels when it
  has two (`fd_host_keep2`).
- Mine: an AIFF this browser cannot decode itself is read by the page's own reader, which still makes one
  channel of it.

**Bake.**
- `PAD_BAKE` d: how hard the pad is struck, 1 to 127, 0 meaning 100; 256 more for two channels. The sound is
  written hotter by the square of 127 over that, so a hit that hard on the baked pad is as loud as it was
  (checked at 50: 0.0180 against 0.0180), and a harder hit is louder.
- Two channels: the pad's pan and anything wide is in it. One: the two as one, as before.
- v, for BAKE + FX: how many seconds are kept after the pad's own sound has ended, up to 20 (the page offers
  10); under 0, until everything has been silent, as before. A set tail is kept whole, silent stretches and
  all, since an echo may come after one; what still rings at its end is let down over 256 frames. The pad's
  own sound is reckoned ended when what the pad hands the rack falls under 0.0001.
- At most thirty seconds now, not fifteen.
- The page: BAKE... in a pad's right-click list opens a window: PAD ALONE or WITH FX, VELOCITY (dragged;
  double-click for 100), MONO or STEREO, and with the effects TAIL (AUTO, or dragged to a length), then BAKE
  and CANCEL. A click away or Escape shuts it. What was chosen is kept while the page is open. Every change
  is said.
- Mine: STEREO is what the window starts with; AUTO for the tail; the tail's row is there only with the
  effects; the ten seconds.

**Undo.** A bake is a step of undo. The journal (`core/model.c`) has a kind for a kit's pad: what the pad
held, its layers with their devices, values and ids, and the sounds themselves, is taken out of the sampler
and kept by `core/cmd.c` (`pad_take`, `pad_put`), four at once; undo puts it back and keeps the baked sound
for redo, which does not play the pad again. A fifth bake gives up the oldest: that pad stays baked. What is
kept is let go when its step leaves the journal. The page keeps its own copies of those sounds aside and
changes them over when it sees the pad as it was (`bakeKeptWatch`).
The other pad and layer changes are still no steps of undo.

**Not on the Move.** As in section 84: baking, with these options or without, has no gesture on the Move.

**Checked.** `make check`: 526 checks, all pass. New in `web/test.mjs`: a sound of two channels plays each
on its side and one of one on both; a file of two channels written and read back; a stereo bake keeps its
sides and a mono one does not; a bake at 50 is as loud at 50 as the pad was; a bake undone, redone and
undone, the layers and their loudness as they were; a tail of a second is a second longer than none; five
bakes and five undos leave the first baked. In the page, silent, in a tab of my own: the window opened from
a pad, WITH FX, velocity and tail dragged, MONO, baked, the pad renamed, and Command Z bringing KICK back.

**Not checked.** Nothing was listened to. Nothing of this is installed on the Move. A real file of two
channels loaded through the page's picker or dropped on it (the decoding of one by the browser), and one
loaded from the Move's own folders by the host. A stereo sound through each of the sampler's effects by ear.
A page reloaded after a bake was undone. A bake on the Move's engine driven from the page.

## 86. A pad's mute, play and solo as a column (2 December 2026)

The owner drew a pad: its name at the left, a word a line, and at the right, set off by a line, three small
buttons one over the other: M, a play triangle, S. "I'd do the mute play solo buttons on a pad like this."

- The page's Drum Rack pads are drawn so (`web/js/main.js`, the rack's tiles). M and S were at the foot of
  the tile, with what the pad is made of between them; there was no play button.
- Play sounds the pad for as long as it is held. The engine chooses a pad that is played, so it is chosen
  too, as when the tile itself is pressed.
- Mine: the name has three lines; a pad with something more to say of it (several layers, a drum synth, a
  choke group, an entry past effects, sends of its own, a missing sound) has two, and those are small marks
  in a row under the name. The name's lines are about four letters wide.

**Checked.** In the page, silent, in a tab of my own: the tiles drawn, a pad muted by its M, a pad sounded
by its triangle and what the Info box says of it. The page's script parses.

**Not checked.** S was not clicked (my clicks fell on the triangle). `make check` was not run again: nothing
it runs draws the page. Not installed on the Move, whose own screen and pads this does not change.

## 87. A pad moved, swapped, copied or emptied can be undone (2 December 2026)

The owner: "After moving a pad it is not not undoable. I swapped to pads and could not undo."

- `PAD_SWAP` (a move is a swap with an empty pad) is a step of undo of its own kind: changing the two pads
  again undoes it, and again redoes it (`u_pads_swap`, `u_push_swap`).
- `PAD_COPY` keeps what the pad copied over held, and `PAD_CLEAR` what the pad held, the way a bake does
  (section 85): layers, devices, values, sounds, and now the pad's mute and solo. Undo puts it back. They
  share the four places a bake's steps have; a fifth such step gives up the oldest.
- Emptying a pad that holds nothing is no step.
- The page no longer says these cannot be undone. With the engine in the page, 300 ms after an undo or a
  redo it fetches the kits' own sounds from the engine again and lets go the copies of places that hold
  none (`padsResync`), so what it would send again on a reload is what the pads hold. This replaces the
  keeping aside written for a bake in section 85.
- `w_soundlen` reckoned a layer's place as a pad's (it kept five bits of six): put right.

**Still no steps of undo.** A pad added to another as layers, a layer added or taken away, a layer's values,
a pad's source changed, a sound loaded onto a pad. The page still says so where it did.

**Checked.** `make check`: 531 checks, all pass. New in `web/test.mjs`: two pads swapped, undone, redone,
with a muted layer and a muted pad; a move to an empty pad; a copy over a pad of two layers; a pad emptied;
an empty pad emptied. In the page, silent, in a tab of my own: KICK dragged onto SNARE, and Command Z
putting them back.

**Not checked.** Nothing was listened to. The page's own copies after an undo (a sound loaded from a file
onto a pad, the pad moved, undone, the page reloaded). Not installed on the Move.

## 88. Bake onto a new pad; a sound trimmed, made louder, carried out; your own samples written to (2 December 2026)

The owner: "Bake popup should add an option to bake to a new pad instead of replacing the current one, then
it will assign to next unassigned pad once baked. Right clicking a sample in the sampler I'd love options to
find the sample in the browser, and also an option to trim the sample based on it's start/end points, and
also normalize a sample. Modified samples should get saved with the project folder and not destroy or modify
the original sample. I'd also like to be able to then drag the sample from a sampler either into an audio
clip or drag in to the browser to save it to a specific folder. You should then be able to right click and
create new folders in the browser and also rename samples. For write access, maybe limit it to the "My
Samples" library." And: "On the pads clicking the pad in browser should not trigger the sound, you would
click play button. But maybe a quick icon on top of device to turn on Pad Preview would be nice feature. On
the move, a pad selection will trigger, shift + a pad to silently select. I don't like the little box around
the Mute/Play/Solo buttons, I would instead just highlight the background, no bordered box."

**Bake onto a new pad.** `PAD_BAKE`'s d takes 512 more: the sound goes onto the first pad that holds
nothing, the pad struck stays as it was, and the new pad takes that pad's strip (level, pan, sends, output)
but not its choke group. The new pad is chosen when the bake is done. No pad free: refused before anything
sounds. One step of undo, which empties the new pad. The Bake window has an ONTO row, THIS PAD or NEW PAD.

**A sound trimmed or made louder.** `SAMPLE_EDIT` (90): b 0 keeps the part between the sampler's start and
end, which are then 0 and 100 %; b 1 scales it so its loudest moment is at full level. The result is a new
sound of the project's own (NAME TRIM, NAME NORM: `fd_host_keep2` on a host, the page's own copy in the
page); the file it came from is not written to. Each is a step of undo (one place's sound, values and
path kept: `padsnap` used 2). Refused where there is nothing to do. In the page: right-click the waveform,
with FIND IN BROWSER, which opens the browser at the sound's folder with it chosen, or says the sound is
kept with the project.

**A sound carried out of its sampler.** A name chip beside the sampler's tabs is dragged: onto an audio
track's clip (the clip plays it; a file of the engine's computer is pointed at, any other is copied), or
into MY SAMPLES in the browser, onto a folder or the folder shown, where it is kept as a WAV file.

**Your own samples written to.** The host takes POST for three things, in place 0 only: `/libmk/0/PATH` a
folder, `/libmv/0/PATH` a new name (the body; the extension stays), `/libput/0/PATH.wav` a WAV file. Nothing
is written over (409) and nothing is taken away; names with `..`, a leading dot or a slash are refused; a
page from another site is refused (403: the Origin must be this host or localhost). The browser has NEW
FOLDER... at the top of MY SAMPLES and in the right-click lists, RENAME... on a folder and a sample. My
choices, not the owner's words: no delete; no move between folders; WAV only; a renamed sample is not
followed by projects that pointed at its old name, and the page says so.

**Pads.** In the page a press on a pad chooses it and is silent; its triangle plays it. A loudspeaker in
the Drum Rack's header switches Pad Preview on, and then a press sounds (kept with the page's settings). On
the Move a pad sounds as it is chosen, as before; Shift held and a pad chooses it silently and says its
name. The mute, play and solo cells light their background under the pointer; the box is gone.

**Found on the way.**
- Since the page learned to listen to a host's sound (`87be326`), it handed every sound its own engine sent
  back to the listener and dropped it: a recording or a bake made with the engine in the page was not
  kept by the page for its next save. Put right (a piece of listened sound has a number; these have none).
- A list that reached down over the Info box was drawn under it: it is painted again over the box.
- `tools/host.c`: a field left out of an initializer, which the compiler warned of.

**Checked.** `make check`, all pass. New in `web/test.mjs`: a bake onto a new pad (the struck pad as it was,
pad 17 holding KICK BK as loud, undo emptying it); trim (length, start and end, as loud, a second trim
refused); normalize (peak 1.0); undo and redo of both; a starter sound made the project's own; an empty pad
refused. New in `web/sounds-test.mjs`: a folder made, a file put and read back, both renamed, each refusal
(taken name, not a WAV, place 1 and 2, `..`, a hidden name, another site's Origin). `tests/layers.txt`:
Shift and a pad. In the page, silent, in a tab of my own: a pad pressed with Pad Preview off and on; the
hover on M; the Bake window's ONTO row and a bake landing on pad 17; the waveform's list; KICK carried onto
an audio track's clip; and, against a host started on a scratch folder (`?move=localhost:PORT`), a folder
made, KICK carried into it (the file was there on disk), and it renamed.

**Not checked.** Nothing was listened to: that a pressed pad is silent and sounds with Pad Preview on rests
on reading the code. Trim and normalize were not clicked through in the page with a moved start (normalize
on a full-level kick was refused, rightly). The page as a host's own page (the engine on the host). The
name being typed for a folder or a sample appears at the top of the browser, not on its row. Not installed
on the Move: there Shift and a pad, and the POSTs (its build is 85's, which answers them with 404; the page
then says its engine is an older one).

**Still owed.** Bake, trim and normalize have no gesture on the Move.

## 89. The Shift map as the owner laid it out; lists with a cursor; pad layouts for each kind of track (2 December 2026)

**Asked.** The owner drew a new Shift map in Move Designer (`StandardShiftShortcuts.movedesign.json`), had each
shortcut mocked up, asked for the wheel's lists to be drawn as the sound browser is, with a cursor that changes
shape, and for pad layouts that differ by the track's kind (a kit: pitches, velocities, layers, chop; a synth:
isomorphic in and out of scale, two stacked octaves, four octaves in key, ChoralRoot). Then: build it.

**Built, in the core (the Move and the simulator).**

- *The map* (`core/ctl.c`, `shift_step`; docs/DESIGN.md 11 has the table): 1 projects, 2 settings, 3 the track's
  settings, 4 its type, 5 tempo, 6 metronome, 7 another device in the chosen one's place, 8 pad layout, 9 scale,
  11 the chosen device's power, 12 mixer, 13 tools, 14 new clip, 15 double loop, 16 clip tools. A shortcut pressed
  while another list is open leaves that one as Back would and opens its own; the same one again closes it. A
  step's icon stays lit while what it opened is open (`c_shift_open`).
- *Lists* (`draw_browse` draws them all; `c_ov_cur`): three rows, the chosen one in the middle, never inverted,
  sliding under a cursor at the left: a triangle left (back), a triangle right (leads further), a plus (new), a
  tick (in use), a diamond (done at once), a switch (a choice changed where it stands), a wave (a sound). The
  one in use is also said ("SUB, in use"). The inverted-bar list and the Tools belt are gone.
- *Pad layouts* (`OV_LAYOUT`, `LY_OCT4`, `LK_PITCH`): a list for the track's kind, one layout a screen with the
  pads drawn as it lays them out (a root whole, a note of the scale a frame, others a dot) and "2 OF 4". The pads
  are laid out so as the wheel turns and stay playable; a press keeps it, Back puts the old one back. Kit:
  PITCHES (new: the right sixteen are the chosen pad eight semitones under its own pitch to seven over, its own on
  the third row's first pad), VELOCITY (was 16 PADS), LAYERS, 32 PADS (kept, though not in the owner's list:
  nothing else reaches bank 2 at once). Synth and sampler: ISO KEY (was IN KEY), ISO CHROM (was CHROMATIC),
  2 OCTAVES (was KEYBOARD), 4 OCTAVES (new: a row an octave of the scale). The names changed everywhere, the page
  included, since they are the device's.
- *Change device* (step 7): by what the wheel stands on. An effect: the kinds of effect, on the one it is. A
  synth's sound: the instruments (`OV_ENGINE`, new; ENGINE is a step of undo). A kit's: what the chosen pad can
  hold. A sampler's or an audio track's: the sound browser. SEQ: the sequencers. MIX: "MIX STAYS".
- *Track settings* (step 3, `C.tset`): one page over any view: OUTPUT, INPUT, MIDI OUT, MIDI IN, NOTES TO, LEVEL,
  PAN (an audio track: the four that are sound). The track buttons show another track's without leaving.
- *Tools* (step 13, `OV_PTOOLS`): BAKE, BAKE TO NEW (a kit's chosen pad), TRIM, NORMALIZE (the chosen layer's
  sound, or a sampler's). The list stays for another. A bake is said when it starts and when it is put away. This
  is the gesture 88 owed.
- *Clip tools* (step 16): the old belt as a list, with QUANTIZE (which was step 16 itself) the last of them.
- *Track type* asks first: the command empties the undo journal, so the first press says so and a second within
  four seconds does it.
- *Settings* (step 2) lost its PROJECTS row: step 1 opens the projects.

**Checked.** `tests/shiftmap.txt` (new) walks every built shortcut in the simulator: the layouts of a kit and a
synth, the pad at three pitches, Back and a press, the same shortcut closing, the icon lit while open, the three
tools and a bake to its end, change device with undo, power, the track's page and a route set from it, the type
asked, QUANTIZE from the list, the cursor's kind on each. The older scripts were moved to the new shortcuts
(banks, layers, edits, projects, projects2, sampling, seqs). `make check` passes. Six screens were looked at.

**Not checked.** Not on the Move: nothing here has been pressed or heard on the unit. The page was not opened;
it shows the layouts' new names from the device's table and has no part in the rest. That 4 OCTAVES sounds the
pitches intended rests on the code (`c_pad_pitch`) and the picture drawn from it.

**Not built, of the mockups.** Step 10 (pad functions: fixed velocity, sensitivity, curve) says NOT BUILT YET:
they are a host's settings and want a place to be kept. CHOP: the engine cannot start a pad's sound at a place
given by the note. ChoralRoot: the owner has not said whether it is a layout or a MIDI effect, and its layout was
a guess. PITCHES is played by hand only: nothing records it or writes it to a step (LAYER 10 is so). A scale of
a track's own, or none; groove; the metronome's level on a hold; a track's name, colour and voices; brightness,
Wi-Fi, MIDI and workflow in Settings; projects on the pads; humanize, transpose, randomize and a tool's result
shown on the steps before it is kept; the wheel walking a page's knobs for one hand; bounce and freeze.
Repeat / Arp has no shortcut in the map.

**Decided by the owner afterwards (2 December 2026), not built yet.**

- *ChoralRoot* is a MIDI effect, not a layout: it wants voicing values, a bass, and a way to send to another
  channel. It takes the pads while it is on the track.
- *MIDI effects* become devices of their own, and Repeat / Arp is one of them: no shortcut. On a kit, either an
  effect a pad, or the track's effects with each pad routed through them or past them (the owner named both; not
  settled).
- *CHOP* is a kit layout: the right sixteen pads play sixteen slices of the chosen pad's sound, cut evenly
  between its start and its end (a loop or a one-shot), and a slice can be locked on a step.
- *PITCHES* plays sixteen pitches upward, and Up and Down move the range, as on Move's own drum kits. (Built
  here as eight under to seven over, fixed: to be changed.)
- *Pad functions* (step 10) are the device's settings, kept as Speech is, the same for every project.
- *32 PADS* stays among a kit's layouts.
- *A track's scale source* (none, global, its own): the layouts follow it. With none the in-key layouts play
  every semitone; with its own they use the track's root and scale. Clips are not changed.
- *Track type* is to be made a step of undo, with no question asked.

**Installed.** On the Move the same day, uncommitted: the host's checksum on the unit matched the build's, it
was running, and Schwung's three files were as before. The backup is `feverdream-move-20261202-before-89`.

**Built next, the same day, from those decisions.**

- *Track type is a step of undo* (`core/cmd.c` TSN, `u_push_type`; `core/model.c`). The whole track as it was is
  kept, with the sounds the change replaces, and undo and redo change it with the live one. One such step is
  kept: a later type change, of any track, lets the earlier one go. The journal's older steps of that track's
  devices (its chain, its pads) do nothing afterwards; its clips' steps stay. Neither the Move nor the page asks
  any more. Not put back by the undo: another track's NOTES TO that pointed at a track made audio.
- *PITCHES* is sixteen semitones upward from a lowest one, the pad's own pitch at first. Plus and Minus move the
  sixteen an octave (-48 to +24 for the lowest; the engine's LAYER 10 now takes -48 to 48), also while the layout
  list is open. Shift with Plus or Minus is the banks there. The range is the controls' own, a track each, and is
  not kept in the project. Still by hand only: nothing records it.
- *Pad functions* (step 10, `OV_PADFN`): VEL PLAYED / VEL FIXED and CURVE and SENS change where they stand;
  FIXED opens for the wheel, and knob 1 sets it from any row. Step 10 twice within the double-click window
  changes fixed and played at once. Kept in the host's `settings.json` beside Speech (`"pads"`), read at start.
  They shape a pad's strength on its way in (`pf_vel`); a kit's VELOCITY pads keep their sixteen strengths.
- *Scale source* (`fd_track.ssrc`, `sroot`, `sscale`; `m_t_*`): knob 5 of the pads' page, SCALE OF: GLOBAL, NONE,
  TRACK. With TRACK the key and scale knobs are the track's own, begun from the project's; with any other they
  are the project's. The pads' pitches, their lights and the layout's picture follow. Written to the project
  only where it is not GLOBAL.

**Checked.** `tests/shiftmap.txt` has each: a kit made of a synth and undone, redone and undone, with its note
and its instrument back; the pitches' range and the banks under Shift; the four pad settings and the double
press; the scale's source, the track's own key leaving the project's as it was. The settings file was read back
by a second run of the simulator. `make check` passes.

**Not checked.** Not on the Move (the unit has the build before these four). The curve and sensitivity were not
played: their arithmetic is read, not felt. In the page, track 2 was made a kit from its right-click list, with no
question, and Cmd+Z brought the synth back with its sound and its steps. The page's own keyboard and scale display still follow the project's scale for every track.

**Installed again, with these four**, the same day: the host's md5 `a3a38d34930b15ee2e5f1342b54f59e8`, on the unit
and here alike. Backed up first to `BackupSets/feverdream-move-20261202-before-89b/` (`move.tar.gz`,
`projects.tar.gz`). Schwung's three files are as they were. Started and running; no control was pressed on it.

## 90. The pad's buttons under the pointer (2 December 2026)

**The owner:** the highlight of a pad's M in the page "looks bad": "the black box completely blanks out the M".

**The cause.** A button of a pad under the pointer was filled with `fade(PAPER, 0.3)`. `fade` sinks a colour
towards the page, so the page's own colour sunk is the page's colour: a black tile, and the mark on it drawn in
the same black.

**Now** (`web/js/main.js`, `tint`, `drawRack`): the tile is the pad's own colour lifted towards the ink, 45 parts
in a hundred, and the mark stays dark on it. A pad that is not to be heard keeps its pale tile.

**Checked.** In the page, the pointer on KICK's M and then its S: a 16 by 16 tile of the lifted colour, with the
mark's dark pixels inside it (40 and 52 of them), read from the canvas. **Not checked:** not looked at at full
size, as the test pane was small; the owner's eye on it is the check that counts.

## 91. The Shift menus after a day on the unit (2 December 2026)

**The owner, on the Move:** the step lights should not show while Shift is held, and a mode that is active should
be lit; no "Left as was" on leaving a shortcut menu; in a menu of settings knob 1 should edit the chosen one with
no click, its light showing the value, in a colour that is not the device's knobs'; the first option should be at
the top with the cursor beside it, not in the middle; a parameter should be read without waiting for its text to
run along, in a smaller face if need be, the value right-aligned; Plus and Minus for the octave should look as
the octave of the scale page does; a device switched off needs a better sign than a line through its icon; and
being inside a device's pages should be seen, perhaps by an inverted header.

**Built** (`core/ctl.c`, `core/ui.c`, `core/leds.c`).

- *Steps under Shift.* While Shift is held a step's light is dark, but for a step whose list or page stands open
  and for step 6 while the metronome is on: those are white. The icons under the steps are lit as before.
- *No LEFT AS IT WAS*, from the layouts or from the sound browser. The view comes back and is said as any view is.
- *Lists begin at the top.* The first row is the top one with the cursor beside it, the last the bottom one;
  between them the chosen row is the middle one and the rows slide. The sound browser keeps its middle row (not
  asked for either way: it is RemoteFM1's own picture).
- *A setting's row* is its name in the face at its drawn size at the left and its value at twice that at the
  right edge, both whole: VEL PLAYED, LEVEL 100, CURVE LINEAR, SENS MEDIUM, SPEECH ON. Any other row too long for
  the large face is drawn whole in the small one (EXIT TO MOVE) and does not run along. This sets aside "no small
  text" for these rows, at the owner's word.
- *Knob 1 is the chosen row's value* in Pad Functions and for Speech: a level by ones, a choice a place in six
  clicks, said as it changes. A click still changes a choice and still opens the level for the wheel. Knob 1 no
  longer sets the fixed level from every row.
- *Knob lights in a list or on a shortcut's page* (track settings, the scale's page, the mixer) are blue, four
  strengths by the value, sent as an exact colour (`led_rgb` on a control). In a list only knob 1 is lit, and
  only where the row has a value.
- *The octave by Plus and Minus* raises the card the pads' page shows for its octave knob (`ENC_OCT`, a target
  that is no knob), with no knob's number on it.
- *A device switched off* is a lamp put out: on the belt its picture keeps every other dot, the chosen one's tile
  is a dashed frame, not lit, and OFF stands large in the corner. On its page, at the chain, OFF is a lit tag
  beside its name.
- *Inside a device* the header is lit, dark words on it. At the chain it is words on the dark over a dotted line.

**Checked.** `make check` passes. `tests/shiftmap.txt` has the steps dark under Shift and step 3 lit while its
page is open, knob 1's blue light and its setting of a row. The screens were looked at from the simulator: the
octave card, the lit header, the off belt and page, lists at their first, second and last rows, the settings
rows.

**Not checked.** Nothing on the Move. Whether its knob lights take an exact colour is not known: until now only
the pads were sent one, and if the knobs do not, they will be dark or wrong in these menus. Inside a device
that is switched off, the header does not say OFF. The sampler's front view and TUMBLE have no header to light.

**Installed** the same day: the host's md5 `2e183867262e7e7721b2ec50d963372e`, on the unit and here alike. Backed
up first to `BackupSets/feverdream-move-20261202-before-91/`. Schwung's three files are as they were. Running; no
control was pressed on it.

## 92. Pitches and strengths on the steps, the Loop pads, the project's list (2 December 2026)

**The owner, on the Move:** a held step should light the pad that is on it, pitch or strength; a step put in
should take the last pad and the last pitch or strength used; a held step's should be changed with the sixteen
pads; playing them should be recorded; Shift + Step 7 should say what it is for; under LANES, Loop should set
one lane or all, and the direction; the projects need Save, Save Incremental, Save As, Rename, New, Load, with
the open one's name at the top; the track's settings page gives no feedback, and should save the kit, the
instrument or the rack. **In the page:** several steps chosen at once for locks; the kit's name field opens over
the sequencer. **And while it was built:** a new project keeps the track settings of the one before; a new project
should have empty tracks with Add Device, and an instrument should be deleted whole.

**Built.**

- *A pad's pitch is a value of the pad* (`PS_PITCH`, "Pad Pitch", -48 to 48 semitones, on the pad's routing page).
  Every layer of the pad moves by it (`kit_on`, `pad_semis` in `core/dsp.c`), and a step can lock it: that lock is
  how a step holds one of the sixteen pitches. Nothing in a note's own record changed, so projects read as before.
- *PITCHES and VELOCITY on the steps* (`core/ctl.c`, `core/leds.c`). A step held: the right sixteen show what the
  chosen pad has on it, that one white, the others dim. A pad of the sixteen pressed under a held step puts the
  chosen pad on it at that pitch or that strength, or sets the one it has; it no longer takes the note out. A step
  put in takes the chosen pad as hard and as far off its pitch as it was last struck; the pad itself struck on
  the left is its own pitch again. A pitch played while Record is on is written with its lock (`q_pad_semis`,
  and LAYER 10 goes through the recorder now). A strength always was: it is a note's own.
- *Shift + Step 7* shows CHANGE over the list's name for a second (CHANGE / EFFECT, INSTRUMENT, SEQUENCER, PAD
  SOURCE).
- *The Loop pads.* The top row's first four are the direction, amber, the one in use white: the clip's, on any
  track. On a kit under LANES every Loop pad is the lane's: the lower two rows its length on the page shown, the
  third its speed, the top its direction, and the top row's fifth and sixth choose whom they set, ONE LANE (the
  chosen pad's) or ALL LANES. The feel stays the clip's.
- *The project's list* (Shift + Step 1, `OV_PMENU`): the open project's name, ticked, then SAVE, SAVE INCREMENTAL
  (kept as the next of its name, NIGHT 1, NIGHT 2, which is then the open one), SAVE AS and RENAME (a name written
  with the wheel), NEW, LOAD (the projects there are; Delete with a press still forgets one). SAVE COPY is gone:
  SAVE INCREMENTAL and SAVE AS are it.
- *A name written with the wheel* (`OV_NAME`, `draw_name`): the wheel is the letter (done, A to Z, 0 to 9, a
  space), a press adds it, Back takes one away, a press on done keeps the name. Ten letters. Every turn and
  press is said.
- *The track's settings page* now shows a turned knob's card: it was drawn before the card was looked for, so it
  showed nothing. A press of the wheel there opens what can be kept and brought back: a kit whole (its pads,
  routing and effects) and its pad's source; a synth's instrument.
- *A new or opened project* also closes the settings page and forgets where the pitches stood and the last
  notes. The engine's side of a new project was looked at: it is made from nothing (`m_project_init`), and no
  route, level, layout or scale of the one before is in it. What it does have is the same eight starter tracks
  every time, which is what the owner asks to be empty.
- *In the page:* a click with Shift, Cmd or Ctrl on a step adds it to the steps chosen for locks, or takes it out;
  a hold or the step's tab chooses one alone. A value turned is locked on each (`lockSet`, `send`), UNLOCK takes
  the locks off each, and the step row says how many are chosen. A device's name field (rename, save as a preset,
  save the kit) opens where its menu was opened, on the device.

**Checked.** `make check` passes. New `tests/kitsteps.txt`: the strength and the pitch set under a held step and
their pads' lights, a step put in with the last of each, a pitch recorded while playing, the Loop pads under
LANES for one lane and for all, the CHANGE message, the settings page's card and its press. `tests/projects.txt`
is written anew for the list: new, load, save incremental, save, save as and rename by the wheel, forget; and the
second run finds the project it was left in. In the page: steps 3 and 5 chosen with Shift, the filter's resonance
turned, both steps locked; the Drum Rack's RENAME opened its field on the rack's header.

**Not built, and why.**
- *Empty tracks, Add Device on one, an instrument deleted whole.* A track with no instrument is a kind of track
  the engine does not have: it touches the model, the file, both surfaces. It is the next piece, not a part of
  this one.
- *CHOP* is still not built, so nothing of the above is done for it.
- *A synth track's whole rack as a preset* (instrument with its effects): the library keeps a kit whole and a
  device alone, nothing between.
- Saving a kit or a preset on the Move still names it by itself (KIT 1, SUB 1); the wheel's name is the projects'
  only so far.

**Not checked.** Nothing on the Move. The pitched hits were not listened to. The page was not tried with a kit's
lanes grid for several steps, only the step row.

## 93. Tracks with no instrument: Add Device, and an instrument deleted whole (2 December 2026)

**The owner:** "You should be able to have tracks that are empty that start with a new project, then you click
Add Device; likewise I should be able to select the kit device or a synth as a whole and delete it."

**Built.**

- *A fifth kind of track, EMPTY* (`TY_EMPTY`, 4). It has its sequencer, its effects and its mix, and no instrument:
  the device list has nothing between the sequencer and the effects (`r_list`), and it has no instrument's id. Its
  notes play nothing here (`d_note_on`), but they are still written, recorded, sent to another track and sent out
  as MIDI, and other tracks' sound still passes through its effects. So an empty track is also what a MIDI track
  or a bus would be. It names no sounds and loads none.
- *Adding a device is the track becoming a kind* (`FC_TRACK_TYPE`, as before), and taking the instrument out is the
  track becoming EMPTY. For a synth the command now also says which (`b`: one more than the engine), so one step
  adds FM and not SUB-then-FM. Clips, effects, mix and routes are kept both ways.
- *Undo keeps several such changes, not one.* It kept one track aside (section 89), so "take the kit out, add a
  synth, undo, undo" did nothing at the second undo. Four are kept now (`TSNS`), each step of the journal naming
  its own; a fifth lets the earliest go. The steps are called ADD DEVICE, REMOVE DEVICE and TRACK TYPE.
- *A new project is eight empty tracks*, named TRACK 1 to TRACK 8 (`m_project_blank`; `FC_PROJECT_NEW` with a 1).
  With a 0 it is the starter tracks as before, which is what the first start, the demo and every test use.
- *On the Move.* On an empty track the instrument's place on the belt is a +; a press of the wheel, or Shift +
  Step 7, lists what it can be given: KIT, SAMPLER, each synth, AUDIO (`OV_ADDI`, said ADD DEVICE; picked: SUB
  ADDED). Delete + a press of the wheel on the instrument takes it out whole (KIT REMOVED). Shift + Step 4, the
  track's type, lists EMPTY too. The track's card says EMPTY, and the view in words: "No instrument yet".
- *In the page.* An empty track shows a NO INSTRUMENT device with one button, ADD DEVICE, which lists DRUM RACK,
  SAMPLER, the synths and AUDIO; what the place is for is in the Info box. A right-click on a synth's, a
  sampler's, the audio player's or the Drum Rack's header has DELETE; the Delete key takes out a chosen synth,
  sampler or player (on a kit it still empties the chosen pad, as in Live). The track's type list has EMPTY. FILE >
  NEW PROJECT makes the empty one (`w_newempty`). A sound dropped on an empty track is refused in words.

**Checked.** `make check` passes. New `tests/empty.txt` (the simulator): the kit taken out with Delete and its
note kept, the + and its list, SUB added, undo twice back to the kit with its sounds, EMPTY from the type list,
SAMPLER from Shift + Step 7, a new project from the project's list with tracks 1 and 2 empty. New in
`web/test.mjs`: a new project is eight empty tracks with a sequencer and a mix and no instrument, silent with a
note playing; the second synth added sounds; taken out, its clip stays; undo brings it back, and two more leave
both tracks empty; the file read again has the same kinds. In the page by hand: FILE > NEW PROJECT, ADD DEVICE >
FM, its menu's DELETE, undo twice, ADD DEVICE > DRUM RACK, the rack's menu with DELETE.

**Not built.** A whole empty track cannot be removed or added, and their number is still eight. Dropping a
sound on an empty track does not make it a sampler; it says to add a device first. The Move's Delete on a kit's
place takes the kit out whole only at the belt, not inside the kit's pages.

**Not checked.** Nothing on the Move itself. The page's Delete key on a chosen instrument, and DELETE on the audio
player, were not pressed. Notes of an empty track sent to another track or out as MIDI were not listened to.

## 94. A list's rows are one size (2 December 2026)

**The owner:** "I don't like in a menu if an option is a different font size compared to the other options. For
example Save Incremental is a small font."

Section 91 drew a row too long for the large face whole in the small one, so that nothing had to run along. That
is taken out (`draw_browse`, `core/ui.c`): every row of a list is in the large face. A name too long for it shows
its first nine letters, and while it is the chosen row it stands a second, runs along to its end, and starts
again, as a sound's name does in the browser. A setting's row (its name small, its value large) is as it was: every
row of such a list is made the same way.

**Checked.** `make check` passes. Looked at: the project's list with SAVE INCREMENTAL above, on and below the
cursor. **Not checked:** on the Move.

## 95. The Loop screen shows the steps and the playhead, and says STEPS (2 December 2026)

**The owner:** the Loop screen "would benefit also showing the steps with the playhead on this screen since you can
change the play direction"; and "changing the length with lower pads says Lane, that's confusing. Should say steps."

- The Loop screen's bottom row is the shown page's sixteen steps as the note view draws them, with the playhead
  (`steps_row_at`, `draw_loop` in `core/ui.c`). It replaces the row of squares that showed the last page's length:
  a dot is a step inside the loop, so where the loop ends is still read there. Under LANES the playhead is the
  chosen pad's lane's own.
- A Loop pad pressed no longer puts a card over the whole screen (LANE over a number, SPEED, DIRECTION, FEEL): the
  card hid the playhead for the second after the direction was changed. The Loop screen itself shows what was set
  (`loop_show`). Its small line is now the speed, the direction and the feel (1X REVERSE TRIPLET).
- Under LANES the large line is the chosen pad's lane's length, "12 STEPS", and the small line whose it is, its
  speed and its direction: KICK 1X REVERSE, or ALL when the pads set every lane. The word LANE over a bare number
  is gone. What is said is as it was ("KICK: 12 steps", "Every lane: FORWARD"). The one card left is whom the pads set, and
  it reads TARGET over SINGLE or ALL LANES (the owner: "Loop Sets is confusing"), said "Target: all lanes".

**Checked.** `make check` passes. Looked at: a kit playing with Loop held, forward and reverse (the playhead in two
shots a quarter second apart, moving left), and a synth's. **Not checked:** on the Move.

## 96. Loop Mode: pads bright over notes, pages heard under LANES, the page's direction (2 December 2026)

**The owner:** in Loop Mode the step keys are pages and the pads are the last page's steps, so "the pads should
render with brighter hue for the steps slots that have" notes. Under LANES "using loop mode pages has no effect,
the pages never changes even though the step keys for selecting pages does work". And in the page a step
sequencer's direction cannot be set, though the Move's Loop pads set it.

- *Length pads against what is written* (`core/leds.c`). A length pad is the track's colour bright where its step
  holds a note and dim where it holds none; the last step white as before; past the end light grey over a note,
  dark grey over none. On a kit it is the chosen pad's notes. The same under LANES, for the page shown.
- *Why the pages did nothing under LANES.* A length pad there gives the lane a length of its own (section 92), and a
  lane with its own length does not follow the clip: the page keys went on setting the clip's loop, which that lane
  no longer heard. Now, when the pages are set in Loop Mode (a page held and another pressed, a double click, new
  pages confirmed), the lanes the pads are set to (TARGET: the chosen pad's, or all) give up their own length and
  run the clip's again (`lanes_follow`), in the same step of undo. The pads then set the steps as before.
- *The wheel under LANES* in Loop Mode sets the lane's length a step, a page with Shift, where it set the clip's.
- *In the page* the sequencer device's header has the chosen clip's direction (FORWARD, REVERSE, THERE AND BACK,
  RANDOM): a click lists them. STEP and LANES have it; TUMBLE has no steps to run. A lane's own direction was there
  already, in the lanes' table.

**Checked.** `make check` passes. New `tests/looplanes.txt`: bright and dim length pads over steps with and without
a note, a lane made twelve steps, two pages set with the page keys and the lane following again, the wheel. In the
page: REVERSE chosen on a synth's sequencer, the header saying so. **Not checked:** on the Move; the reversed clip
was not listened to in the page.

**Added the same day.** The owner did not find the direction: it was only on the sequencer device's header, in the
DEVICES tab. The CLIP tab, where a clip's rate and length are, has it too now: a button the width of the panel
under PLAY and the rate, saying FORWARD, REVERSE, THERE AND BACK or RANDOM, lit when it is not FORWARD; a click
lists them. LENGTH, TOOLS and the functions moved down a row for it. Checked in the page: REVERSE chosen there on
a synth's clip, the button saying so.
And the Loop screen's shown page: it had a frame around its box and a line under it, which read as several white
boxes. It is one line over the box now (`draw_loop`).


## 97. A walk of every screen: six faults put right

2 December 2026. Every mode, list and device page was walked in the simulator with the voice on, and the control
code read beside it. The findings that are choices (one page style or two, titles on lists, names on the mixer's pages,
what the Move cannot yet do) are the owner's to weigh and are not acted on here. Six were plain faults, and are fixed
(`tests/qafix.txt`):

- **Undo reached into another project.** Neither a new project nor one opened cleared the journal, so Undo after NEW
  said UNDO ADD STEP and changed the new project. Both clear it now (`core/cmd.c`).
- **Names under pictures ran together or were cut.** A cell is 32 dots and eight small letters fill it: NOTES TOMIDI
  OUT read as one word, and CONDITION lost its last letter. A name is brought to seven letters, its space first, then
  vowels from the right (`lab_fit`, `core/ui.c`).
- **A message in two sizes.** A line too long for the large face was drawn small beside a large one. Both lines are
  one size now, and PLAY A NOTE / FIRST is worded to fit the large face.
- **An empty line was spoken** when a name began to be written.
- **A step on an audio track was silent.** It says NO STEPS ON AUDIO.
- **A knob with no job showed the last knob's card** for the rest of that card's second.

Not checked: none of this on the unit; the pads of an audio track are still silent.

## 98. The Move's screens after the walk: eight changes built (3 December 2026)

The walk of section 97 was drawn as nine proposed screens on a design board, and the owner marked each one in
comments. Eight are built here as agreed. The ninth (a control with no job says so) was dropped: "No need for this".

- **A list says what it is.** Every list has a lit bar along the top with its name in the small face, as a device's
  page has, and three rows under it 17 dots apart (`draw_browse`, `core/ui.c`). Rows that were cut are reworded to
  nine letters or fewer: SAVE NEXT (was SAVE INCREMENTAL), EXIT (was EXIT TO MOVE; the voice still says all of it),
  BAKE NEW, PAD SOUND, TURN ON and TURN OFF.
- **A page of the mixer says which it is.** MIXER: LEVEL, PAN, SEND A, SEND B or TRACK n on a bar with a block a
  page; a number under every track, the chosen one's lit; PAN is a row of dials. The row of sixteen scenes under the
  bars is gone from these pages.
- **A page of pictures has names over them.** `icons_named`: a name over each picture, the picture 24 dots of its
  cell's 32. Used by the track's settings (now titled TRACK n: SETTINGS), the scale page, TRIG, the sequencer's page
  and every device page with no picture of its own. A track's level there is the wedge. NOTES TO is shown as ALSO
  TO, CONDITION as COND, FUNCTION as FUNC.
- **A held step has the screen** (`draw_held`). No step number and no row of knob pictures. Its notes large (a kit's
  by the pad's name, which the voice now says too, not P1); how hard, a number and a bar; a ruler of steps with the
  note's bar, as long as the note and as early or late as its micro timing; a tag for each thing set: repeats,
  chance, a condition, the function as a sign, slide, mute, locks. A step with no note of its own shows the note a
  click would put there greyed and its bar an outline with a tint.
- **What a press did is shown.** STEP n COPIED, PASTED, CUT and PAGE n PASTED for a second; PAGE n and PAGE n NEW
  for 0.6 s, shorter than the board said, because the page's steps are what was asked for.
- **Clips from Note Mode.** Shift + Left and Right choose the track's clip before or after the chosen one, of those
  that hold something; while the track plays a clip it is queued for the bar. A card shows the number and the
  sixteen places as boxes with play marks. First and last page moved to Back + Left and Back + Right.
- **A name.** The wheel moves a mark along the name; a press opens the mark's letter for the wheel; knob 1 changes
  it with no press; knob 8 makes names up, and goes back through them. The pads type: A to X on the upper three rows,
  Y, Z and the space along the bottom; Shift held, 1 to 8, then 9, 0 and the dash. Delete takes the letter before
  the mark, Capture keeps the name, Back leaves with nothing saved, Right chooses the tick for a press of the wheel.
  A pad at the mark writes over the letter there.
- **A kit's pad takes a recording.** Sampling on a kit track: a pad pressed is recorded into, any pad ends it. The
  engine's AUDIO_REC begins on a kit with the pad in the command's `pad`; such a recording keeps no bars
  (`rc_free`), and its land makes the sound the pad's own, under the name the pad had. The screen is a tape deck,
  the input's level and the pad's name.

Where the build differs from the board, or is not what it seems:

- The Shift pads of a name have only figures and the dash. A project's folder may hold letters, figures, a dash and
  an underscore and nothing else (`st_project_named`), so the other symbols drawn on the board are not there.
- The made-up names are two words from two lists of sixteen. The owner's generator (FIZZ, for the FM-1) was not
  found in the folders here, so this is a stand-in.
- The Capture button's sign beside the tick is drawn from memory and has not been held against the unit.
- NO LOOP IN SESSION, which stood on the board's picture of shown results, is not built: it is an answer from a
  dead control, which was dropped.
- An audio track's Sampling screen is as it was; the new deck is the kit's only.
- A pad's recording cannot be undone, and its input's lateness is not trimmed from its start.

Checked by `tests/screens98.txt` and `make check`. Not checked: any of it on the unit.

## 99. What the Move's controls were missing: Capture, Grab, tracks, projects, settings, mappings (3 December 2026)

Asked for by the owner: Grab and Capture; a track copied, cleared, added, removed and named; a project duplicated
and given a colour; more settings; and the page's features that the Move could not reach. Then, while it was being
built: a kit heard on the pads before it is loaded, and a kit's load that can be undone.

Six commands are new in `core/cmd.def`: GRAB 91, CAPTURE 92, TRACK_COPY 93, TRACK_CLEAR 94, PROJECT_COLOUR 95 and
HOST_SET 96. KIT_LOAD keeps the track before it loads, and is a step of undo; it emptied the journal before.

- **Capture.** Notes played by hand and not recorded are kept by the sequencer, 128 of them (`seq.c`, `CP`). The
  Capture button writes them into the chosen clip: those played over a running clip where they were played, those
  played with the clock stopped as far apart as they were played. Shift + Capture lets go of what is held. The
  button is lit while there is something to capture. Undo takes the notes out.
- **Grab.** The host keeps the last 31 seconds of what the engine played, in stereo (`rec.c`, `rc_ring`). Shift +
  Sampling opens Grab; the wheel chooses 1, 2, 4 or 8 bars; a pad of a kit takes them as its sound, an audio track's
  pad takes them as that clip's sound. While the clock runs the grab ends on the last bar line. The sound is kept
  with the project as GRAB n. Undo gives the pad back what it held.
- **A track.** In Track Settings (Shift + Step 3) a press of the wheel opens the track's list: NAME, COPY TO, CLEAR,
  REMOVE (ADD on an empty track) and PRESETS. A name is written as a project's is. COPY TO lists the other tracks.
  CLEAR empties the clips and keeps the sound; REMOVE leaves the track empty; ADD opens the track's type. Copy held
  with a track button, then another track button, copies the first onto the second. Each is a step of undo.
- **A project.** The project's list has COPY, which keeps the project under a new name, and COLOUR, one of the
  colours a pad can have; the pads show it while the row is chosen. The colour is in the project's file as `col`,
  and is left out of the file when there is none, so older files read and write as they did.
- **Settings.** SPEECH, METRO (the metronome's level: soft, normal, loud), REC QUANT (notes recorded land on the
  step), GRAB (how many bars) and EXIT. They are the host's, kept beside the projects (`st_setting_more`), not in a
  project.
- **Macros and mappings.** A kit's and a sampler's Shift + wheel press list gained MACROS, RANDOM, HAND MAP and
  MACRO MAP; an effect's gained the three maps. MACROS puts the kit's macros on the knobs. A map view shows the
  device's eight values as bars that go either way from the middle: a knob sets how far the value follows the
  source, the wheel's press goes to the next source, Shift + press to the one before, Delete + a knob's touch takes
  the mapping off.
- **A kit before it is loaded.** In LOAD KIT's list the kit the wheel rests on for 350 ms is put on the pads, and
  the pads play. A press keeps it; Back, or any other way out, puts the track back as it was. The warning that
  asked for a second press is gone, since Undo now brings the old kit back.

Where the build differs from what was asked, or is not what it seems:

- **Pad layers could already be added on the Move.** The LAYERS pad layout adds a layer on the first unlit layer
  pad (`lay_pad`). The earlier note that they could not was wrong; nothing was built for it here.
- The page has no ring, so GRAB is refused there. The page has no control for a project's colour either, though it
  keeps one that the Move set.
- Capture's notes are the engine's own, as the undo journal is: they are not in the project. `tools/cmdtest.c`
  leaves CAPTURE out of the check that a command leans on the saved project alone, for that reason.
- How many macros a kit has, and their names, cannot be set from the Move.
- There is no count-in, and no settings for the lights' brightness, Wi-Fi or MIDI.
- The macro view is a row of small sliders with small names, the same for every macro. It does not yet follow the
  rule that a screen is big and simple.
- A kit heard before loading is a real load that is undone: with a large kit the pads answer after the samples are
  read, not at once.

Checked by `tests/more99.txt`, the scripts changed with it (`keeping`, `kitsteps`, `projects`, `sampling`,
`screens98`, `shiftmap`) and `make check`. Not checked: any of it on the unit; a track copied from the page; how
Grab sounds, since the simulator plays nothing to hear.

## 100. What section 99 left rough (3 December 2026)

Asked for by the owner, from the list section 99 ended on.

- **Capture carries its notes.** CAPTURE with no blob takes the notes played and not recorded out of the engine's
  buffer (`q_capture_take`), as records of eight bytes worked out against the clip, and writes them
  (`q_capture_write`). A listener is told the command with those records as its blob, and a CAPTURE that comes with
  a blob writes the blob's notes and touches nothing kept. So the command as it is passed on leans on the project
  alone, and `tools/cmdtest.c` no longer leaves it out of that check. Record quantize is applied when the notes are
  taken, so it is in the records too.
- **A kit's files are read ahead.** While the kits' list is open the host reads through the files of the kit the
  wheel is on, and then of the next one the way the wheel is going, one file a step of the control thread
  (`warm_step` in `core/app.c`). Nothing is kept by the engine: the files are then in the system's memory, and the
  load that puts the kit on the pads 350 ms later does not wait for the card.
- **The macros' screen.** Eight tanks in a row, one under each knob, each filled as far as its macro stands: solid
  if the macro holds values, dithered if it holds none yet, a dotted mark where the kit has no macro. A short bar
  over the one turned last. No words at rest; a knob touched has the screen for its name and value, as anywhere.
- **A macro's name, and how many there are.** A press of the wheel in the macros' view opens a list: NAME, for the
  macro turned last, written as a track's name is; and COUNT, 2 to 16 by twos, by a press or knob 1. Fewer are
  refused while a macro that would go holds a value, since what it holds is let go with it and Undo does not bring
  that back.
- **Settings.** COUNT IN (off, 1 or 2 bars): with Record on, Play is answered by that many bars of the metronome,
  the screen counts the beats, and then the clock starts; Play again while it counts starts nothing. CLOCK OUT: the
  clock goes out as MIDI, twenty-four to the quarter note, with a Start and a Stop. PAGE: a press shows and says
  where the browser's page is served. HOST_SET took `a` 2 and 3 for the first two. The list is now SPEECH, METRO,
  REC QUANT, GRAB, COUNT IN, CLOCK OUT, PAGE, EXIT.
- **The page: Grab.** The page's engine keeps the last sixteen seconds it played (`plat/web/web.c`). A right-click
  on a kit's pad has GRAB..., which asks for 1, 2, 4 or 8 bars.
- **The page: a project's colour.** FILE has PROJECT COLOUR, a list of the sixteen. The mark at the top left takes
  the colour. It reaches the page as 256 times the colour on the flags number of the state (`core/view.c`).

Not built, and why:

- **Brightness.** Most lights are sent as a number of the Move's own palette (`led_send`), and no table here says
  what colour each number is. Dimming them means sending every light as red, green and blue, from a table that has
  to be measured on the unit first; a guessed table would change every colour. The screen's brightness has no
  message known here.
- **Wi-Fi.** The Move's own software owns the network. Feverdream only shows where its page is.
- **Clock in.** Feverdream does not follow a clock from outside; CLOCK OUT is one way.

Where the build is not what it seems:

- The read-ahead has not been timed on the unit. It cannot help the first kit the list opens on, if that one is
  loaded before its files are read through.
- The page keeps sixteen seconds, the Move thirty-one: eight bars are whole on the page only at 120 beats a minute
  or faster. Fewer bars are taken when that many are not kept.
- GRAB still leans on what the engine kept: the bars are not in the command. Nothing listens to commands yet but
  the test, where a Grab is refused.
- The count-in and the clock keep time by the engine's blocks of frames, so a pulse can be a few milliseconds off
  its place.
- On the page Grab is for a kit's pad only; an audio track's clip and a sampler take a Grab from the Move alone.

Checked by `tests/more100.txt`, the scripts changed with it (`more99`, `screens98`, `shiftmap`) and `make check`.
The page's Grab and colour were tried once in a browser, silent: a pad became GRAB 1 and the mark turned cyan. Not
checked: any of it on the unit; the clock out against a real instrument; how a Grab sounds.

## 101. MULTI, a multisample player (3 December 2026)

Asked for: the Schwung module `schwung-sfz` ("Multisampler") as a device of Feverdream's own, fitted to the page's
devices and to the Move's screens.

**What could not be taken.** The module is LGPL-3.0 and is built on a Rust sampler. Feverdream's core is MPL-2.0 C
that is also compiled into the page, and a library under the LGPL cannot be built into either. So no code of the
module's is here. MULTI is written new (`core/multi.c`), and reads the same instruments the module reads.

**What it is.** A fourth instrument for a synth track, beside SUB, FM and PLUCK (`EN_MULTI`, device type 25). It
plays an instrument made of recordings laid over the keys and the strengths: an SFZ file, or a DecentSampler preset
(`.dspreset`). Recordings may be WAV, AIFF or FLAC (FLAC by `dr_flac`, public domain, in `core/third_party`). Eight
values: LEVEL, TUNE, ATTACK, RELEASE, CUTOFF, RESONANCE, VELOCITY, VOICES (4 to 24). The project keeps the
instrument's path, as it keeps a sample's; naming one is undone like any change.

**Reading and memory.** The first 32768 frames of each recording are kept in memory. A longer one is read from the
disk as it plays, through one of 32 rings fed by a thread of its own, never by the one that makes the sound. A voice
the disk has not fed in time is silent and is counted. An instrument is read in the background and put in place
whole; the old one plays until then.

**What of SFZ is read.** Headers `control`, `global`, `master`, `group`, `region`; `#include` and `#define`;
`default_path`, `note_offset`, `octave_offset`; `sample`, `key`, `lokey`, `hikey`, `pitch_keycenter`, `lovel`,
`hivel`, `tune`, `transpose`, `pitch_keytrack`, `volume`, `pan`, `amp_veltrack`, `lorand`, `hirand`, `offset`,
`end`, `loop_start`, `loop_end`, `loop_mode`, `trigger=release`, `seq_length`, `seq_position`, `group`, `off_by`,
the five `ampeg_` times, `cutoff`, `resonance`, `fil_type`, the `sw_` key switches; a WAV's own loop. Of a
DecentSampler preset: its groups and samples with their notes, strengths, tuning, volume, pan, envelope, loop,
trigger and round robin.

**Not read.** Filter and pitch envelopes, LFOs, crossfades, controller bindings, the sustain pedal; a
DecentSampler preset's effects, knobs and tags. A 24-bit recording is kept as 16-bit.

**On the Move.** MULTI is in the list of instruments (Shift + Step 7). Its front item shows the keys the instrument
covers; a key that sounds stands tall. A press opens the instruments this host has, in two places: USER LIB (your own
library) and SFZ LIB (the Multisampler module's `instruments` folder, read only). Nothing is read while the wheel
passes; a press loads. It says "Loading", then "Loaded NAME on track N: R regions", with how many recordings could
not be found, or why it could not be read.

**In the page.** MULTI has its own panel: the keys, the instrument's name, how many regions and recordings, a bar
while it loads, eight knobs with their names above. A click on the keys opens the browser's new MULTISAMPLE list; a
right-click has the same and LOAD A FOLDER. Its help is in the Info box.
- Engine on the Move or the desk host: the list shows that host's two places (`GET /lib/inst/0`, `/lib/inst/3`) and
  an instrument is loaded by its path there.
- Engine in the browser: it has no files, so the page hands the instrument over (`web/js/multi.js`): the text, then
  each recording as frames at its own rate. From a folder of this computer, or fetched from the Move. What was
  handed over is kept in this browser under the name the project points at (`page:NAME.sfz`), so a reload, an undo
  or the project opened again finds it. 32 MB of recordings at the most; nothing is streamed there.

**Where the build is not what it seems.**
- MULTI's cost class is a guess; it has not been measured on the unit.
- The disk reading has not been timed on the Move's storage.
- In the page a WAV's own loop points are not handed over, and an AIFF the browser cannot decode is read as one
  channel, thirty seconds at the most.
- A page whose engine is in the browser finds a recording on the Move only if its name is written in the same case.
- USER LIB shows an instrument's sample folders too.

Checked by `make multi-test` (30 checks: both formats, FLAC at 48 kHz, streaming without gaps, loops, release
triggers, groups, undo, the page's hand-over), `tests/multi101.txt` and `make check`. The page was tried once in a
browser, silent, with a made-up instrument of two tones: loaded, keys drawn and lit, one missing recording counted,
undo and redo. Not checked: anything on the unit; a real, large instrument; the page against a host's library; the
folder picker itself (the test put the files in by script).

## 102. FM TONE, FIZZ's FM voice (3 December 2026)

Asked for: the FM-Tone engine of FIZZ as a native device. Chosen: all of its values, laid out as FIZZ's pages; the
name FM TONE; FIZZ's factory sounds as its sounds, and FIZZ's own sound files loadable.

**What was taken.** FIZZ is MPL-2.0, as Feverdream's core is, so its code is here unchanged
(`core/third_party/fmtone/`, from FIZZ at commit 7647770: `core/voice/quad/*`, `core/voice/pool.c/.h`,
`seq/qd_div.h`), each file with its licence line. Only `qd_config.h` is written for this build. `core/tone.c`,
`tone_voice.c` and `tone_pool.c` fit it to Feverdream's instrument interface. It is integer DSP at 44.1 kHz in
blocks of 32 samples; eight voices.

**What it is.** A fifth instrument for a synth track (`EN_TONE`, device type 26): four operators (C, A, B1, B2) in
eight algorithms, two operator envelopes, a filter with its own envelope (LP12, HP12, LP24, MULTI, two combs, EQ)
and a base-width pair, drive and bit crushing with their places in the chain, an amp envelope, three LFOs, eight
mod slots, and voice modes (POLY, MONO, LEGATO, unison with detune and spread, portamento).

**The limit of 32 values is lifted.** FM TONE has 115. A synth device may now have 128 (`FD_NSYNV`, `FD_NINSTV`),
and a step's locks are four words wide, so any of them can be locked on a step. A project file keeps all 115.
Ratios are whole numbers shown with FIZZ's words ("2.00"); the values FIZZ keeps in hundredths are shown to the
hundredth (`U_HUND`). A whole number with words now sends its words to the page (`"texts"` in the catalog).

**Sounds.** FIZZ's 17 factory sounds (INIT and sixteen) are in the engine. A FIZZ sound file (`.fizzsnd`, FIZZ's
JSON with its patch as a blob, versions 5 and 6) is read as a preset of FM TONE through the path every preset
takes, so loading one is undone like any preset, and loading one onto another synth brings FM TONE with it. A file
that holds no FM TONE patch is refused in words. On the Move they go in `presets/FM_TONE/`. The page also takes a
`.fizzlib` (a zip of them): FIZZ's own pack of 93 came in as 93 presets.

**On the Move.** FM TONE is in the list of instruments (Shift + Step 7). Its front item draws the four operators
as boxes, filled where heard, with the lines of the algorithm, and the sound's name; it is spoken as "F M Tone,
sound, NAME, algorithm N". A press opens its sounds: your own files first, then the factory sounds ("NAME, a
factory sound"; Delete on one says it stays). Then seventeen pages of knobs, in FIZZ's order, each spoken.

**In the page.** A panel of its own, 602 wide: the algorithm at the left (boxes show the ratios and are dragged
to turn them, dots flow while it sounds, buttons 1 to 8), seven groups in the middle (TONE, ENV, FILTER, AMP, LFO,
MOD, VOICE), and at the right that group's pictures and values: a scope, envelopes with handles, the filter's
curve, LFO waves, the eight mod rows, the voices' spread. Its help is in the Info box. Presets can be taken in
from `.fizzsnd` and `.fizzlib` files, picked or dropped.

**A fault found on the way.** On a synth track the Move greyed every value whose number was 32 or more: a rule
meant for a kit's pad values (`c_target`). It now holds for kit tracks only.

**Where the build is not what it seems.**
- FIZZ's mod sources MW, AT, PB and BR get nothing: Feverdream's instruments are not given bend or pressure. VEL,
  KEY, RAND and F ENV work.
- Feverdream's own randomizer and expression mapping did not reach FM TONE. They do since section 104.
- MONO does not return to a key still held when a newer one is let go. FIZZ has no note stack.
- Its loudness against SUB, FM and PLUCK is not tuned (`TN_GAIN`), and its cost class is a guess.
- The Move does not read a `.fizzlib`; unzip it into `presets/FM_TONE/`.
- The panel is wider than a narrow window; it scrolls.

Checked by `make tone-test` (22 checks: the catalog, pitch, every factory sound, values past 31 set, undone and
kept in the file, step locks, MONO, unison, voice stealing, the blob both ways, a `.fizzsnd` loaded, undone and
refused), `tests/tone102.txt`, seven checks in `make web-test`, and `make check`. The page was tried once in a
browser, silent: the seven groups drawn, the algorithm moving while a factory sound played. Not checked: anything
on the unit, by ear or by time; the page's drags and handles by hand.

## 103. ELASTICAT, Elasticat's engine, and its seventeen effects (3 December 2026)

Asked for: Elasticat FM-1 as a sampler option. Chosen with the owner: an instrument of its own beside MULTI and
FM TONE (not a mode of the sampler), with its source, filter, amp and modulation, and its effect machines as effect
devices.

**What was taken, and on whose word.** Elasticat FM-1's repository carries GPL-3.0 lines. Its author, who is this
project's owner, said the code is all theirs and may come into Feverdream under the MPL-2.0. On that word its sound
engine is here (`core/third_party/elasticat/`, 22 files of `src/dsp` at commit 99c0207), each file with an MPL line
and a line saying where it is from and that its author gives it. Two changes only: those two lines, and
`EC_TRACKS` in `ec_dsp.h` may now be set from outside. Nothing of its sequencer, screens or project files was
taken; the tables of values here (`core/elasti.c`, `core/elasti_fx.c`) are written for Feverdream from what the
engine's own headers say and the defaults Elasticat uses.

**The instrument.** `EN_ELASTI` (instrument 5, device type 27). `core/elasti_eng.c` builds the engine as one unit
with `EC_TRACKS 1`; two names that clashed in that unit are renamed around their files. One engine per track, 13.4 MB
of state from the pool, set up the first time it runs (on the thread that makes the sound: about 0.8 ms on the Mac,
not measured on the Move). The engine's own effect slots and sends are left at rest: Feverdream's chain follows.
It reads the sound in the track's first place, the place a sampler reads, so every way a sampler gets a sound gives
ELASTICAT one (the Move's sound browser, the page's LOAD, a dropped file, the browser column). The engine wants
16-bit stereo, and the copy is made off the thread that makes the sound without that thread's lock: the sound's
thread asks when its track's sound is not the one its copy is of, `el_serve` (where the pools are topped up) makes
the copy and leaves it, and the sound's thread takes it and puts the old one by. While `el_serve` reads a sound,
nothing put by is freed (`d_trash_hold`). The first version took the engine's lock from the serving thread;
`make host-test` refused that (three checks failed), which is why it is as it is. Where one thread does everything
(the page, the checks) `el_settle` does both halves after each command.

**What a note does** depends on MACHINE. LOOP: the sound runs with the transport once a note has opened it; a note
above middle C holds one division of it; with the transport stopped a held note auditions. TRIG: the first held note
plays the stretch at its pitch, more held notes are a chord (up to eight), and key-up ends it (where the envelope
would hold for ever, a one-step ghost trigger shuts it). SLICE and S.POLY: middle C is the first slice, each key up
the next, round again past the last. All thirteen warps are there. Step locks are the track's values from a note
until the next note.

**Values.** 115, on 17 Move pages (SOURCE, WARP, GRAIN, CHOP, SLICE, HARMONY, SPECTRAL, FILTER, F ENV, AMP, LFO,
MOD ENV, MACRO, four of MOD). Slice Rate's lowest value is 0.10, not Elasticat's 0.125, so that the Move and the
page word it alike.

**The Move.** In the list of instruments; a front item that draws the sound, the stretch, the slices and the
playheads and says the sound, machine and warp; a press opens the sound browser.

**The page.** A panel of its own (`drawElasti`): at the left the sound with the stretch's two ends to drag, slice
ticks, the playhead and the grains as the engine reports them (62 numbers a frame, `w_elasti`); the four machines;
six groups (WARP with the chosen warp's own values, PLAY, FILTER, AMP, LFO, MOD). LOAD at its head. Its help is in
the Info box. The page's engine now starts with 192 MB (was 64): each ELASTICAT is 13.4 MB and each of its effects
1.5 MB.

**The side bar.** (Changed in section 104: the bar is drawn for both, and reaches them.) As this section left it,
the randomizer and expression mapper were not drawn for ELASTICAT, nor for FM TONE. Section 102
said the page hid that bar for FM TONE; it did not until now (the check sat in a branch a synth track never
reached). `smpLike` in the page answers "does this track read one sound" for both records of a track the page has.

**The effects.** Elasticat's seventeen machines (all but NONE) are seventeen kinds of effect (`IN_ECF` and up,
device types 80 to 96): CAT DELAY, CAT VERB, CAT LOFI, CAT COMP, DESTROY, ECHO, BLACKHOLE, CAT CHOR, FLANGER, PHASER,
DJ EQ, DUCK, TAPE ECHO, CASSETTE, MOTION, RINGS, LIMIT. The five that share a name with one of Feverdream's own
have CAT before it. Each holds one of Elasticat's slots and its 1.5 MB of delay memory, whatever the machine needs,
taken from one pool (`NPOOL` is 16 now). Each has the machine's values in Elasticat's INSERT order and MIX last; for
DESTROY, DJ EQ, DUCK, MOTION and LIMIT, MIX is Elasticat's WET. On the Move: in the list of effects, a picture each
on the belt (the five namesakes use the engine's own pictures), one page, two for DESTROY. In the page: a picture
each to drag on (`drawEcf`), and a tag in the browser.

**Not what it seems.**
- DESTROY's DRIVE starts at 30 % and MOTION's PAN at 50 %, where Elasticat starts both at nothing: with
  Elasticat's own defaults a newly added one would do nothing that is heard.
- Elasticat shows some effect values in real units (dB, ms, Hz). Here all but LOFI's two are percentages.
- DUCK listens to the sound coming into it, since an insert here has nothing else to listen to: it ducks its own
  track when that is loud. Ducking one track from another is not there.
- The mod matrix reaches the five things the engine moves fast (pitch, cutoff, resonance, level, pan). Aftertouch,
  mod wheel and expression are in the list of sources and do nothing: nothing feeds them.
- Left out: the RAZOR, NEIGHBOR and INPUT machines.
- A new synth track's first place holds the starter sound KEYS, so a new ELASTICAT plays KEYS, not silence.
- After an undo that changes which sound the track names, the host does not load the other sound again.
- Back in the Move's sound browser, with no sound before, leaves the one being tried.
- Cost classes (3 for the instrument, 2 for each effect) are guesses; so is its loudness (`EL_GAIN` 0.8).
- If sixty-three sounds are put by and none collected, the next is freed at once (as before this change); a
  copy being made of it just then would read freed memory. Not seen; not ruled out.
- An effect's meter reads "nothing held back" when nothing comes in; the limiter's own word then is "everything".

Checked by `make elasti-test` (18 checks: the device and its values, silence without a sound, TRIG's pitch and
key-up, a chord, SLICE and S.POLY, LOOP with the transport and stopped, all 13 warps sounding, LEVEL, PITCH and
CUTOFF, a value past 31 set, undone and redone, a step lock, the project file; then the effects: all seventeen
listed and named in nine letters, each changing the sound, each giving the dry sound back with MIX at nothing, four
in a chain taking and returning their memory, one kept by a project), `tests/elasti103.txt` and
`tests/elastifx103.txt` on the simulator with their screens looked at, four checks in `make web-test`, and
`make check`. In a browser, silent: the instrument's six groups, its playhead and grains moving in LOOP with the
GRAIN warp, and all seventeen effect panels drawn. Not checked: anything on the unit, by ear or by time; the page's
drags by hand; what the first run of an engine or an effect costs on the Move's sound thread.

## 104. The side bar on FM TONE and ELASTICAT; the sampler among the instruments (3 December 2026)

Asked for: "Please include the randomizer and expression side bar. Also noticed the sampler is not shown as a
device you can drag on and if you try to drag an instrument on to a sampler to replace it does not work."

**The side bar.** Section 102 gave as the reason for leaving it out that FM TONE's values are not all kept 0..1.
That was wrong where it matters: only a value that turns smoothly can be mapped (`m_map_why`), and both instruments
keep those 0..1 like every other device. What stopped a mapping was the count: `md_offs` and `md_live` tell what
they moved in one word of 32 bits, and these instruments have 115 values. `md_wide` (mod.c) does both with a bit
for every value, `FD_NINSTV` of them, and `d_note_on` uses it for these two engines; the moved values go to the
note as a step's locks do (`lockw`), a step's own lock first. The other synths keep the 32-bit path unchanged. The
page draws the bar for every synth again. On the Move the mapping view offered these instruments all along and now
does something.

What it means for each: FM TONE takes the values for that note alone, as it takes locks. ELASTICAT's locks are
the track's values until the next note, so a mapped value holds until the next note there too; its level and
filter glide to a new value, so a note thrown to a far value is heard arriving. As with the other synths, the
hand's sources (wheels, pressure) are read when a note begins, not while it sounds.

**The sampler is an instrument in the list.** The browser's INSTRUMENTS begins with SAMPLER, and an instrument's
header lists SAMPLER with the synths as what can take its place (a sampler's header has that list now too). One
call in the page, `putInst`, puts an instrument on a track: a synth's engine is changed where it stands
(`w_engine`), and a sampler, a kit or a track with no instrument becomes a synth of that kind (`w_tracktype` with
the instrument, as ADD DEVICE does). So an instrument or a built-in sound dropped on a sampler replaces it, as in
Live; clips, effects and mix are kept and undo brings the sampler back. An audio track refuses, and says why.

**Left as it was.** A preset of your own for a synth, and a multisample, still ask for a synth track. A built-in
sound other than an instrument's first, put on a sampler or kit, is two undo steps (the instrument, then the
sound). SAMPLER has no player under the list.

**Checked.** `make web-test`: the mod wheel mapped to ELASTICAT's LEVEL (value 71) silences a note and lets the
next sound; an instrument takes a sampler's place and undo brings it back. `make check`. In a browser, silent:
SAMPLER in the list, FM TONE dragged onto the sampler track, the bar at its right, the randomizer opened and RND 1
mapped to HARM by a drag. Not checked: ELASTICAT's bar by eye (it is the same branch), the Move's mapping view on
these two, anything on the unit.

## 105. FM TONE's panel: the Digitone's diagrams, one RATIO B, MIX and a wave beside them; presets in the browser (3 December 2026)

Asked for, in four messages: the algorithms drawn as the Digitone presents them; RATIO B one value for both B
operators, as in FIZZ; the preset arrows were drawn over the device's box, and instead a preset button that opens
the presets in the browser, with all presets shown there as in Live; MIX shown with the algorithm; the algorithm
chosen by a number that is dragged, not eight buttons; a wave the algorithm, ratios, MIX, harmonics and filter
make; the filter's type chosen from a list that pops up.

**The picture.** `TN_LAY` (main.js) stands each operator where the Digitone's diagrams do: what shapes stands above
what it shapes, a line down into its head, carriers at the foot with X or Y under them. The eight layouts are mine,
drawn from the routing table in FIZZ's engine (`QUAD_ALGO`), not copied from the manual's page, which I could not
look at here; a layout that differs from the Digitone's own is a mistake in that table and nothing else. The boxes
hold names now, not ratios.

**Under it.** ALGO, a number dragged; RATIO C; RATIO A; RATIO B; and MIX across the foot with what is heard at X
and at Y at its ends. The eight buttons and the sentence under them are gone (the sentence is in the device's help).

**RATIO B.** FIZZ keeps two steps (B1, B2: values 3 and 71) and gives the hand one value, B1 x 19 + B2, B2 the
fast hand. The same here: the page's RATIO B and the B boxes drag that pair, and write whichever of the two values
changed. On the Move the fourth knob of the first page is RATIO B (it was RATIO B1): `c_tone_pair` (ctl.c) words
it "1.00 2.00" on its card and says both, and a turn steps the pair. RATIO B2 keeps its own knob on its later
page. A lock held on a step is still B1's alone. The card's arc and bar follow B1.

**The wave.** A section of its own beside the algorithm, always in view, with HARM, FEEDBACK and DETUNE under it.
While the track sounds it is the sound; at rest `toneWave` works one out in the page from the algorithm, the four
ratios, HARM, FEEDBACK, the two envelope levels (how deep A and B shape), MIX and the filter's kind and frequency.
It is a likeness: HARM's 26 waves are stood in for by a run of harmonics, the filter by one or two plain poles
with no resonance, DETUNE and the offsets are left out.

**Lists.** `listCell`: a value that is one of a few words shows the word with a small arrowhead, and a click opens
the list. F TYPE and PHASE RESET use it. The other worded values of FM TONE are still dragged.

**Presets.** The two arrows on a synth's header are one button, PRESETS, for every synth with more than one sound.
(I could not see the overlap in the picture sent; the arrows are gone either way.) It opens the browser at
INSTRUMENTS with that instrument unfolded and the sound in use chosen and in view. An instrument with sounds has a
triangle in the list and a count; unfolded it shows the sounds it comes with and then your own presets for it, as
a device does in Live's browser. SOUNDS still lists them all flat.

**Not done.** The Move's own picture of the algorithm (`draw_tone`) is the row of four it was: four rows of boxes
do not fit its screen at a size that can be read. The panel is 132 wider (734), and the TONE group leaves room
empty. A step through the presets without the browser is gone from the page.

**Checked.** `tests/tone105.txt` on the simulator, its card looked at; `make web-test`; `make check`. In a browser,
silent: algorithms 1, 4 and 6 drawn, ALGO dragged, the browser's triangles and counts, PRESETS opening FM TONE's
seventeen with INIT chosen. Not checked: the RATIO B drag and the lists by hand in the page, the wave against the
sound by ear, anything on the unit.

**Afterwards, the same day.** "On Digitone and FIZZ, op B is rendered with one of the operators on top, the other
on the bottom and the one on top cycles first." The page's RATIO B is two lines now, B2 on top and B1 under it
(FIZZ's own note: B2 is the fast hand, drawn first), and the Move's card and voice give B2 first: "0.25 2.00",
"Ratio B, B 2 0.25, B 1 2.00". MIX moved down four dots to make the room.

## 106. FM TONE's width, header buttons, presets onto any track, renaming in place (3 December 2026)

"I don't like how depending on the tab there's a big empty space in the device... The presets button overlaps on
the device header when device is selected, we're also missing the preset arrows... The ones in the library are not
properly tagged... Dragging a preset I saved from my presets to an empty device does nothing and there's no way of
linking these presets to know what device they are for. The tag manager is all rendered overlapping. Renaming a
preset is popping up the text field on the device rack? You should be able to rename things by clicking then
clicking a second time like you can do in ableton live or with a control/command r shortcut."

Page only (`web/js/main.js`); the engine and the Move are as they were.

- **Width.** FM TONE is as wide as the tab shown needs (`TN_TABW`), so no tab leaves a half of the device empty.
- **Header.** A header's buttons are 9 high and start 2 down, inside the rim a chosen device is drawn with. A
  synth's header has `<` and `>` again beside PRESETS: the sound before and the sound after, of the instrument's own.
- **Tags.** FM TONE's sixteen sounds have tags (KEYS, PAD, LEAD, BELL, PLUCK, BASS, FX). A preset of yours made
  from a FIZZ sound shows the first tag the sound came with; any other shows YOURS.
- **What a preset is for.** PRESETS shows each preset's device at the right of its row. A preset of yours is also
  listed under its instrument in INSTRUMENTS (it was; not seen to fail here).
- **Onto any track.** An instrument's preset double-clicked or dropped on a track with no instrument, a sampler or
  a kit makes the track that instrument first, as the instrument dropped there does, then loads; an audio track
  says why not. A sampler's preset on a track with no instrument makes it a sampler first.
- **The tag list.** "NONE LIKE THAT." was drawn over the list whenever it held only its heading and + NEW TAG.
- **Renaming.** The name is typed where the row is, not on the devices. A click on a row already chosen starts it
  (a second click soon after is still a double-click and loads); so does RENAME in its list, and Cmd/Ctrl+R with
  the pointer over the browser. Cmd/Ctrl+R elsewhere renames the chosen track, as F2 does.

**Not done.** The 128 FIZZ presets: not on this machine. What was found is FIZZ's sixteen (in already) and one
library of nine. A `.fizzlib` exported from FIZZ is taken in by FILE > TAKE IN PRESETS AND KITS. The Move has no
part of this section. `<` and `>` step the instrument's own sounds only, not your presets.

**Checked.** `make web-test`, `make check`. In a browser, silent: a rename by second click, by Cmd+R; TAGS with no
tags; a SUB preset double-clicked onto a kit track; FM TONE chosen, its header, and the TONE, ENV, FILTER and MOD
tabs. Not checked: a drag of a preset by hand, a FIZZ library's tags (none taken in), ELASTICAT's header.

## 107. FM TONE comes with a FIZZ library's sounds (3 December 2026)

"FIZZ has like 128 presets I made for it which are not included." The library given holds ninety-three, and they
are FM TONE's own sounds now, after INIT and FIZZ's sixteen: 110 in all. Drums are forty-nine of them (DUST, 808,
TAPE, ZAP, WOOD, LATIN), then pads, leads, keys, basses, plucks and FX.

- `tools/fizzlib2c.py LIBRARY.fizzlib` writes `core/tone_fizz.h`: each sound's name, its first tag and its patch as
  FIZZ packs it (128 bytes, version 6). `core/tone.c` counts them after the factory ones (`tn_preset_n`,
  `tn_preset_name`, `tn_preset`, and `tn_preset_tag`), so a project's kept sound numbers mean what they did.
- The catalog has `ptags`, each FM TONE sound's kind, and the page's browser shows it as the row's tag: DRUMS,
  KEYS, PAD, LEAD, BASS, PLUCK, FX. The factory sixteen keep the tags the page gave them (106).
- On the Move they are in FM TONE's list of sounds with the rest, after the person's own.

**Not done.** A FIZZ sound's drive, pan and sends are not FM TONE's values and are left behind, as they are when a
`.fizzsnd` is taken in. The drums are sounds of a synth track; a kit's pad cannot hold FM TONE.

**Checked.** `make check` (`tone-test` plays three notes of all 110: none silent, none far too loud; a pad that
comes in slowly is given three seconds more). `tests/tone102.txt` counts 111 in the Move's list. In a browser,
silent: FM TONE shows 110 and unfolds with DRUMS among its tags. Not checked: any of them by ear, anything on the unit.

## 108. FM TONE is one width again (3 December 2026)

"I don't like the device now changing width every time you change a tab. I would prefer devices to keep a
consistant width. I think we can keep a consistant width while still not having a large blank space."

FM TONE is 734 wide whatever is shown (106's width by tab is taken back). The group that left half the device empty,
TONE, is gone: its operator offsets and PHASE RESET are a narrow OPERATORS part at the left of VOICE, the offsets as
numbers to drag, and VOICES and GLIDE are drawn narrower beside it. VEL was on AMP already. Six groups, ENV first,
each 336 to 364 wide. Page only.

**Checked.** `make web-test`, `make check`. In a browser, silent: ENV and VOICE at the one width. Not checked: the
other four groups after the change (they are as they were), a drag on the new numbers.

## 109. A name is typed over what it names; tags on presets and kits; room in the tag buttons (3 December 2026)

"Text rename boxes are still popping up in wrong place. These should always pop up over the section you're
renaming. Please go through app and fix any places that have these. Also I created a tag but there is no way to tag
my presets. Also on the buttons for the tag filters the text is right against the borders."

Page only (`web/js/main.js`).

- **Where a name is typed.** Seven places asked for a name at the left end of the devices, or at one fixed spot in
  the browser, whatever was being named: a new tag, a tag renamed, a kit or preset whose row was not found, a clip
  named while its row is out of sight or the arrangement is up, a new folder and a renamed sample or folder of MY
  SAMPLES, and a preset or kit saved from the menus at the top. Now `spotAt()` gives the place: a browser row at
  its name (`browAt`), else the thing that was pressed or right-clicked to ask (`nameSpot`, kept at the press, not
  taken from the rows of a list that was open). A save asked for from the top menus is typed on the chosen
  device's header (`devHeadAt`). Track, scene, clip and macro names were over their own things already.
- **Tags on presets and kits.** A right-click on a preset or a kit of yours has TAGS...: your tags, each put on or
  taken off, and NEW TAG. They are kept on the preset or kit (`tags`). PRESETS, KITS and an instrument's own list
  show your tags among the tag buttons, and a tag chosen shows only what carries it. TAGS counts presets and kits
  with samples; a click on a tag goes to where it is used; renaming or forgetting one reaches presets and kits too.
- **Tag buttons.** Two dots taller and three wider: the word stands two dots clear of the rim on every side.

**Not done.** A library sent out as a file does not carry a preset's tags. The built-in sounds cannot be tagged.

**Checked.** `make web-test`, `make check`. In a browser, silent: a new tag typed on its row; a preset saved from a
device's header, typed on that header; TAGS... on it, FOO put on, the FOO button showing it, TAGS counting 1; a tag
renamed on its row. Not checked: MY SAMPLES' folder and sample names (no library in the test page), a clip named
from the arrangement, a save from the top menus, tags on a kit.

## 110. What half an hour of jamming asked for (4 December 2026)

A list from a session in the browser, most of it with ELASTICAT: no zoom on its sound, no copy and paste of tracks
or devices, no Cmd+C and Cmd+V, returns limited to three effects, its presets saved without the sound, a setting
for how many steps the sound is stretched over, a pool of about sixteen sounds a step can lock, a way to show a
sound in the browser, recording locks instead of writing each by hand, taking one lock off a step (Alt), double
click for a value's default, Cmd while dragging to snap, a warp that stretches well with pitch and speed apart, and
the playing part of the sound lit as on the FM-1.

**Every knob (page).**
- **Double click** puts a value back where a new device has it (`resetPar`; `params()` now carries `def`). With a
  step chosen it locks the step at that value. The mixer's faders, pans and sends do the same (`mixReset`).
- **Cmd or Ctrl while dragging** snaps (`snapV`): eighths of the range and the value's default; a value in whole
  semitones snaps to octaves.
- **Alt and a click, or Alt while dragging,** with a step chosen: that one value's lock comes off the step
  (`unlockPar`), and nothing is turned.

**Locks recorded (engine and page).** With Record on and the clip playing, a value that can be locked and is turned
is written as a lock on the step that plays (`PARAM_SET` in `core/cmd.c`): on a step with a note it is that note's
lock, a lock already there for that value is replaced, and on an empty step it is a lock with no note, which the
engine already played (`lockw`). The move is heard at once, and the value's own setting is put back when the hand
lets go (`LOCK_REC_END`, command 97) or Record goes off: `g_rl` holds up to sixteen values and what each stood at.
The Move sends the same when a knob's touch ends while Record is on (`core/ctl.c`).

**Copy and paste (page).** Cmd/Ctrl+C and Cmd/Ctrl+V act on what was last pressed: a clip, a track (its header or
mixer strip) or a device. A track pasted over another makes it a copy with devices of its own (`TRACK_COPY`, which
the engine had; one step of undo). A device is copied as a preset of itself and pasted as one: an effect into the
chain, an instrument over the track's. A kit's pad too. The same are in the right-click lists and the EDIT menu.

**ELASTICAT.**
- **The picture** zooms as a sampler's does: drag up and down, the wheel, double click for the whole; a bar under
  it shows where the part in view lies. The bright part is what the engine is playing (`el_view` 2 and 3): the
  whole stretch, or while a loop key is held the division it holds, with a bar over and under it, as Elasticat's
  own screen has it (`ec_screens.c`: the ends stay put, the playing span is lit). A sounding slice is a block of
  light. Z and X move the computer's keys an octave, so the loop keys above middle C can be reached.
- **STEPS** (`EL_STEPS`, which was only on the PLAY group) stands with START, END and RANGE under the picture.
- **BROWSE**, and a click on the sound's name, show the sound's file in the browser (`soundFind`).
- **Its preset carries its sound**: the preset names the file (`presetOf`), and loading it sets the track's first
  place and has the host read it (`PRESET_LOAD`).
- **Sixteen sounds.** One more value, SAMPLE (`EL_SAMPLE`, id 115, 1 to 16, lockable; 116 values on 18 pages, the
  new page POOL). The track's first sixteen places hold the sounds; `core/elasti.c` keeps a copy of each in the
  engine's form (asked for and made as before, a place at a time; a block of sound looks at the place wanted and
  one more in turn) and gives the engine the one SAMPLE names, at a note before the note starts. A place past the
  first that holds the starter sound (`builtin:16`) holds nothing, and a step locked to it plays what was playing.
  A project writes the sixteen as the track's `sounds`, as an audio track's are; SOUNDS_CLEAN leaves them (it used
  to take an ELASTICAT's one sound for unused too). In the page a row of sixteen cells under the picture: a click
  chooses, which with a step chosen locks the step; a load fills the chosen place; a right-click has FIND IN
  BROWSER, EMPTY THIS PLACE and LOAD A FILE HERE. Exporting a project now takes an ELASTICAT's sounds along
  (`refsOf` had no case for it at all). On the Move the sound browser fills the chosen place, and the device's
  front and its spoken name show it ("sound 3 of 16").

**Returns hold any effect.** `RETURN_SET` takes `16 + kind` for any effect a chain can hold (`ret_ins`, `retp`,
devices 16 and 17). It runs on the bus with only what it makes of the sends heard. The page's SWAP list on a return
has the delay, reverb and chorus and then every effect, and the return shows that effect's own panel. On the Move
the return list has them all, spoken. Details the helper reported: an effect with no MIX (FILTER, COMP, EQ and
such) replaces the bus's sound; swapping cuts a tail; only an effect's first page of values is on the Move's return
page; no presets, locks or mappings for a return's effect; no undo, as before.

**A fourteenth warp, STRTCH (CLEAN STRETCH).** None of the thirteen kept pitch and speed apart cleanly. This one
is written for Feverdream (`core/third_party/elasticat/ec_stretch.c`): the sound is read at the pitch's rate while
a clock runs through it at the tempo's, and every half window a head that has drifted is crossfaded to one nearer
the clock, placed where it matches what was playing (WSOLA). Hits are found (a block three times louder than the
36 ms before it) and never faded across, played twice or skipped: a head is put on each to the sample. At the
sound's own speed and pitch it joins nothing and is TAPE. It reads OLA WIN (the window, 20 to 120 ms) and WANDER
(the search), which the page shows as its own values. Measured, not heard: seven semitones up keeps the length to
0.00 % and the pitch to 0.01 %; twice the tempo halves the length to 0.10 % with the pitch unmoved; eight clicks
come out as eight at half and at one and a half times the speed (PITCH gives 57 and 21). Its known limits: a chord
of unrelated notes is not clean (-22 to -31 dB of what does not belong), long noisy tails stretched far repeat a
little, hits closer than 36 ms are not told apart, and its thresholds were set on made sounds, not recordings. Its
cost on the Move is an estimate (2 to 3 % of a core a voice), not a measurement.

**Not done.** Locks recorded from the page are not spoken on the Move (the Move's own are just written). A preset
carries only the first of the sixteen sounds. Snap values are the same for every kind of value but semitones. The
picture shows the sound SAMPLE names for the track, not the one a chosen step locks. A kit's pad strip does not
record locks. The Move has no copy and paste of tracks or devices.

**Checked.** `make check`; new checks in `web/test.mjs` (locks recorded and replaced, the value put back; a track
copied and undone; a preset with its sound; the part playing reported; a step locked to the second sound plays it
and the next step the first; a return holding DRIVE, set by id, the delay back), `tools/elastitest.c` (SAMPLE
chooses, an empty place keeps what played, a step's lock, the project names the sounds and a clean leaves them),
`tools/cmdtest.c` and `tools/routetest.c` (returns), `tests/returns.txt`. In a browser, silent: double click, Cmd
snap, a lock and Alt taking it off, Cmd+C and Cmd+V of a track and of a device, the picture zoomed by drag and by
wheel, the held division lit, the sixteen cells (one chosen, a sound loaded into the third, the right-click list),
CAT VERB put on return A and its SIZE turned. Not checked: recording locks by hand in a browser, a kit pad copied,
the mixer's double click, a lock chosen by clicking a cell with a step chosen, anything by ear, anything on the
unit.


## 111. What 110 left, and what the next hour of use asked for (4 December 2026)

**Left by 110, now done.**

- *A preset of ELASTICAT's carries all sixteen sounds.* The preset names the first as before and the rest in a
  `pool` list; loading it fills the other places (a place the preset has empty is emptied). The page's preset, its
  copy of a device and the library's export carry the files too (`core/store.c` `st_preset_pool`, `core/cmd.c`,
  `web/js/library.js`, `web/js/main.js`).
- *The picture shows the sound a chosen step is locked to*, not the track's own: the page asks for that place's
  wave (`w_wave_place`; over the network in the focus message's high byte).
- *A kit pad's routing strip records locks* as the other devices do: the strip's branch of PARAM_SET used the
  command's own clip and step and never the playing one.
- *A return's effect has all its pages on the Move.* Shift and the wheel step through them on a return's strip,
  said ("Return A, Destroy, MIX, page 2 of 2"); marks under the knobs say which (`tests/returns111.txt`).

**Recording locks "did nothing".** Reported twice, on ELASTICAT, with a clip playing. Every path was driven and
every one made locks: the engine (`web/test.mjs`, ELASTICAT's PITCH), the Move's knobs in the simulator
(`tests/reclock111.txt`), the page by a slow drag in a browser. The cause of the report was not found. What was
wrong and is changed: nothing said whether a turn was being recorded or why not, a knob held still locked only the
steps it moved on, and the locks went into the playing clip while the steps shown were the chosen clip's.
Now the page says "RECORDING PITCH AS LOCKS INTO CLIP 1 OF BASS" as the turn begins, or why it is only a turn
(nothing plays; the track plays no clip; the value cannot be locked); a value held still is locked again on each
step that plays; when the hand lets go the clip recorded into is the one shown. The Move says "Recording lock,
Pitch: 3 semitones".

**Asked for while this was being done.**

- *ELASTICAT's picture.* The box is the range, all four sides, with a flag in each top corner to drag. The loop is
  the lit part inside it, and what is held of it is lit more; the bars over and under are gone. The loop's two ends
  are dragged by their edge of the lit part anywhere down the picture; before, only an 11-point square at the top.
- *Arrows by what is in hand.* With a step chosen for locks, left and right choose the step before and after
  (Shift adds). Else in the session they move the chosen slot, and Enter launches it or stops it.
- *Delete deletes the chosen clip* when the slots were what was last pressed (also DELETE in its right-click
  list); a playing one is stopped first. *A double click on an empty slot makes a clip*: a bar, named, shown as a
  clip though nothing is in it (the engine counts a clip with nothing in it as an empty slot, and still does).
- *STEPS is how long the range lasts.* It was the whole sound's count, as in Elasticat FM-1, so a narrowed range
  played faster. `core/elasti.c` divides by the range's share. RATE multiplies every warp that keeps time and was
  shown only for TAPE and VARI: it is now beside MODE FADE for the rest. The report was of STRTCH needing STEPS 4
  for a bar; measured, STRTCH at 16 with RATE 1.00 plays the range once a bar (`web/test.mjs`), so a RATE left at
  0.25 by another warp is the likely cause, not proven.

**Not done.** A device copied and pasted on the Move (a track is, since 99: Copy and two track buttons). The
stretch warp's cost measured on the Move. Not checked: the return's page marks by eye, a kit strip's recorded
locks in a browser, anything by ear.

## 112. A value shows what is played, not where its knob stands (4 December 2026)

Asked for: with ELASTICAT's range locked on steps, the box in its picture did not move while the clip played (the
loop's lit part did); and every device's values and pictures (a filter's curve, an envelope) should show where they
are being played while the clock runs, unless a step is chosen: step locks, LFOs, macros, expression.

**What is played is the engine's to say** (`core.h`, `d_now_note`, `d_now_view`; `core/dsp.c`). Each note that
starts leaves a record for its device: what its step locks, and what its own sources (the random ones, how hard
it was struck) add. A step with locks and no note adds to what holds. Sixteen devices a track are kept; a note
that moves nothing takes no place. The view adds what the last trig holds on the track's effects, what the hand
is doing now (the wheels, pressure) to every value mapped to them, and ELASTICAT's own matrix (its two LFOs, its
envelope) on pitch, cutoff, resonance, level and pan, in each value's own measure. It travels with the rest of
what moves (`w_now`; `w_tele` is 1156 bytes longer).

**The page shows it** (`web/js/main.js`, `fromModel`; `web/js/devices.js`, `params`). With no step chosen and the
clock running, a value on a panel is the played one, marked as a lock is; every picture is drawn from the same
values, so a filter's curve, an envelope and ELASTICAT's range box move with them. A knob in the hand stands
where the hand put it. With a step chosen, the panel shows that step's locks, as before. Stopped, the knobs.

**Checked**

- `make check`: 19 suites, none failing; one new check: ELASTICAT's PITCH locked on two steps is told as played at
  both, the panel words them (+7 ST, +12 ST), and the knob itself still stands at 0. `make test` passes.
- In a browser, silent: the bass's cutoff locked at 9.34 kHz on step 9 over a knob at 164 Hz. Playing, the filter's
  picture and its resonance read the lock on steps 9 to 11 and the knob on the others.

**Not done**

- **LFOs inside the other instruments** (SUB, FM, TONE, MULTI) are made inside each voice and are not told. Only
  ELASTICAT's matrix is.
- **ELASTICAT's matrix was not seen by eye**, nor its range box moving in a browser: both rest on the same values
  the check and the bass's filter showed.
- **The Move's screen** still shows where the knobs stand.
- A kit's macros write the values they hold, so they show already; that was not checked again here.

## 113. An instrument's own LFO shows on what it moves; a value in the hand shows the hand (4 December 2026)

Asked for: the LFOs 112 left out, and that a value being changed (a knob turned on the Move, a drag in the page)
shows the value it is being given, not go on moving with what is played.

**LFOs** (`core/dsp.c`, `d_now_view`; `core/tone.c`, `tn_moved`). Told with the rest of what is played:

- **SUB**: its LFO on the cutoff, while a note sounds.
- **A sampler and a kit's pads**: each sound's newest voice, on tune, level, pan and filter.
- **FM TONE**: its three LFOs, each on the value its DEST names, by FIZZ's own rule for showing them
  (`qd_quad_lfo_value`).
- **ELASTICAT**: its matrix, from 112.
- **Not shown, having no knob to show on**: SUB's and FM's LFO to pitch (neither has a tune value). MULTI and PLUCK
  have no LFO.

**A value in the hand** (`web/js/main.js`, `fromModel`). A played value whose knob is being moved shows where the
knob is being put: for as long as a drag lasts, and for a second and a half after its last change, from this page,
another page or the Move. Then it shows what is played again.

**Checked**: `make check`, 19 suites, none failing, three new checks: SUB's cutoff told moving a third of its travel
either way and nothing told while the LFO is sent nowhere; a sampler's pan told across its whole width; FM TONE's
first LFO moving the value its DEST names. `make test` passes.

**Not done**: none of 113 was seen in a browser or on the Move; it rests on the checks above and on the path 112
showed in a browser. A drag on a moving value starts from where the value is shown, not from where its knob
stood. The Move's own screen shows where the knobs stand, as before.

**A drag has the pointer to itself** (`web/js/main.js`, `hit`). Asked for while 113 was made: a value dragged across
the page lit every knob and button the pointer passed over. While something is dragged, a thing is lit only where
the press began; a thing carried to be dropped (a sound, a device, a clip in the arrangement) still shows where it
would land. The page drew a drag across three knobs with no error; that only the held one stayed lit was not made
out in the picture taken, which was too small to read.

## 114. The mappings take the browser's place at the browser's width (4 December 2026)

Asked for: the list of mappings that opens at the left while a source is mapped was a width of its own (290) and
could not be resized. It is now drawn at the browser's width and resized by the same edge, and the width is the one
the browser keeps (`web/js/main.js`, `drawMapList`); its five columns share whatever width that is. Seen in a
browser: opened at the browser's width, dragged narrower, and the browser came back at that width. At the narrowest
(190) a column's heading and long values are cut short.

## 115. A line along the envelopes; SUB's filter moves as ELASTICAT's does; ELASTICAT trims to its range (4 December 2026)

**A line that follows an envelope** (`web/js/main.js`, `envPic`). Every envelope picture now has a line down it
where the track's newest note is, and a dot where the line meets the curve. SUB's goes by what the engine says of
the envelope itself, as its dot did. The others go by time: the engine tells how long ago a synth track's newest
note began and was let go (`core/dsp.c`, `d_note_age`; `w_live` 30 and 31), and the page lays that along the
picture by the times the knobs read. FM, ELASTICAT's amp, filter and mod envelopes have it. **FM TONE's do not:**
its times are steps of FIZZ's own, 0 to 127, and what a step is in seconds is not told. ELASTICAT's attack, hold
and release picture (AHR) has none either.

**SUB's filter** (`filterPic`). The dashed line that showed where a sounding note had the cutoff is gone: the curve
itself is drawn there, as ELASTICAT's is, and the handle stays where the knob stands.

**ELASTICAT: TRIM TO RANGE** (`core/cmd.c`, SAMPLE_EDIT; `core/dsp.c`, `d_sample_points`). TRIM read a sampler's
start and end, which an ELASTICAT's sound does not have, so it found nothing to trim and said so. It now cuts to the
range (the box), which is then the whole of the new sound; the loop stays where it was inside it. The list's item
reads TRIM TO RANGE on an ELASTICAT. Undo did nothing for a synth track's sound, trimmed or normalized: it now
brings back an ELASTICAT's sound and its range.

**Checked**: `make check`, 19 suites, none failing, two new checks: two seconds with a range of a quarter to three
quarters is trimmed to one second with a range of the whole, undo brings back both, and a whole range is refused;
a note is told one second after it began, and half a second after it was let go. `make test` passes.

**Not seen**: the line and SUB's curve were not made out in a browser: the picture taken was too small to read.

## 116. ELASTICAT's slices: the count where the machine is chosen, and lines moved, cut and taken out by hand

Asked for: "Elasticat Slice has no way to set number of slices or to manually slice. Slice points should be
adjustable inside the waveform box."

What was there: the count was a knob (COUNT) on the PLAY tab only, and every slice was the same length.

Now:

- The count shows as SLICES beside STEPS in the MACHINE section whenever SLICE or S.POLY is chosen.
- A track keeps up to 31 lines (`fd_track.cut`, `FD_NCUT`), each 0..1 along the loop; 0 means "where the count puts
  it". `el_cut_at` (core/elasti.c) is the one rule for where line k lies; a slice with a moved line is played by its
  own start and end (`EC_EV_SLICE_ON` with `start` and `end`), any other as before.
- One command, `EL_CUT` (98): a line moved (kept 0.004 inside its neighbours), put back, all put back (a = -1), a new
  line cut at v (b = 1: one more slice, every other line where it lay) or line a taken out (b = 2).
- Setting another count by hand clears the lines: they were lines of the old count.
- The page: a line is dragged by its foot at the bottom of the picture; a moved line stands taller on a foot.
  Double-click a foot to put it back, double-click the foot of the picture between lines to cut a new slice,
  right-click a foot to take the line out or put one or all back.
- The project file keeps them as `"cuts"` on the track, written only when one is set.

Limits, as built: like a knob turn these are not undoable; a preset does not carry the lines; the Move has no
control for them yet (it plays them); a step that locks COUNT to another number plays against lines of the track's
own count.

Tests: web/test.mjs (a moved line moves where the second slice begins; kept by the project; clamped; put back; cut
and taken out; cleared by another count), tools/cmdtest.c (the command is in the every-command session).

## 117. ELASTICAT's sixteen sounds stand down the left

Asked for: "add the sample slot buttons stacked vertically on the left side so the sample view is larger".

The sixteen cells are two columns of eight down the device's left edge (1 to 8, then 9 to 16), the full height of
the device. The picture takes the row they stood in: 44 dots tall, from 34. The device is 30 dots wider (664).
A single column of sixteen would have left each cell seven dots tall, less than a number needs.

## 118. ELASTICAT's large view

Asked for: a button in the device's header that opens a large view of the sample over the clips and the mixer, as
Live's Wavetable opens, with the slicing controls and the loop keys.

- EXPAND on the header (CLOSE while open; CLOSE also in the view's corner). The view is the page's, not the
  project's: it is not kept, and it shows only while an ELASTICAT's track is chosen.
- The picture is the device's own (`elWave`, one function for both sizes), as wide as the page: the same drags,
  flags, slice feet, zoom and right-click list. Slices are numbered.
- Under it a row of keys that lie under what they play: a key under each slice (pressed, it plays that slice: the
  note 60 + its number), or for LOOP a LOOP key that holds middle C until clicked again and a key under each
  division (61 and up), or for TRIG one PLAY key.
- Under that: MACHINE, START, END, RANGE, TO; for slices SLICES, PLAY, EVEN (every line back), REVERSE, SYNC; for
  LOOP DIVISION, RETURN, STEPS. They wrap onto a second row on a narrow page.

Limits: the outline is still the engine's 128 columns, so at this width each is several dots wide until the picture
is drawn in closer; the Move has no such view.

## 119. PROJECTS in the sample browser

Asked for: after a trim, Find in Browser no longer found the sound ("it should have saved in the project; the
browser needs a filter for browsing the samples inside the project"), and "You should also be able to browse
samples inside of other projects".

- SAMPLES has a fourth place, PROJECTS. THIS PROJECT lists the sounds the open project keeps itself (references
  that begin `page:` or `proj:`), each once, from the page's own copy of the project: it needs no host. One can be
  heard there and loaded onto another track (it is fetched from whoever holds it and loaded as a file is).
- Find in Browser on such a sound opens PROJECTS > THIS PROJECT with it chosen.
- Other projects: the host lists `<data>/projects` as library place 4 (`lib_root`, read only, the same path checks
  as the other places), so each project is a folder and its `sounds` are inside. The page skips the `sounds` level.
  A sound loaded from another project is always fetched and kept by the project that loads it (a copy): pointing
  at a file inside another project would break when that project cleans up or is forgotten.
- Where the host has no projects folder (the page running its own engine with no host) only THIS PROJECT shows.

Tests: tools/libtest.c (both projects listed, the copy's sound inside, paths that lead out refused).
Not checked by eye: other projects' listing against a real Move (the page side of it), and loading from one.

## 120. Sound files dropped on the browser are copied to MY SAMPLES

Asked for: "I should also be able to drag in samples and drop them in the sample browser to copy them to my Move".

Files dropped from the computer on the browser while it shows SAMPLES are copied into MY SAMPLES on the engine's
host (the Move when the page is joined to it): into the folder shown when MY SAMPLES is the place shown, or the
folder they are let go on; otherwise into its top. Several at once are taken. A WAV goes as it is; AIFF, MP3, M4A,
FLAC or OGG is read by the browser and written as a WAV (the host takes only WAV). Nothing is written over: a name
that is there gets a number. Dropped anywhere else a file loads onto the chosen track, as before.

Not tested against a real host from the browser: a drop of files cannot be made by the test tools. The write is
the same call a sampler's sound carried to MY SAMPLES already uses.

## 121. An audio clip's sound trimmed and normalized

Asked for: "Audio clips should have similar tools to trim the audio, normalize".

`SAMPLE_EDIT` now takes an audio track: t and c name the clip, b 0 trims to the stretch the clip plays, b 1
normalizes. Unlike a sampler's, the new sound does not take the old one's place: it goes into a place of the
track's sixteen that no clip names, and the clip is pointed at it (trimmed: its stretch is then the whole of it).
So other clips that play the old sound are left alone, and undo has only the clip to put back; the edit is always
a step of undo of its own. Refused when every place is in use, when the clip already plays the whole sound (trim),
or when it is as loud as it can be (normalize).

The page: SOUND... at the left of the clip editor, and a right-click on the picture, open the list. The Move: the
sound tools list (Shift + step 12) does the same for the chosen clip of an audio track, and says so.

The old sound stays in its place until FILE > CLEAN lets it go, as any unused sound does.

Tests: web/test.mjs (trimmed length, a place of its own, the other clip untouched, a second trim refused,
normalized into another place, two undos back to the start).

## 122. An audio clip sliced onto a kit

Asked for: "a feature to slice to kit".

- The engine: `AUDIO_SLICE` (99) puts one slice of a clip's stretch (slice i of n equal ones) on one pad of a kit
  on another track, as a sound of the project's own named "<SOUND> <number>". It is refused for a track that is no
  kit and a clip with no sound. It writes no notes: whoever sends it does.
- The page: SOUND... > SLICE TO KIT asks how many slices (2, 4, 8, 16 or 32, those that divide the clip's length so
  every slice starts on a step), then which track: a kit (its first pads are replaced) or a track with no
  instrument (it becomes a kit). It then sends a slice a pad, and writes a clip on the kit's track, the same
  length, with a note a slice in order, each as long as its slice. The notes go in the row of the audio clip if
  that clip of the kit is empty, else its first empty one.

Limits, as built: the slices are equal, not at the sound's own hits; putting a sound on a pad is not a step of undo
(as loading one never was), though the notes are; the Move has the engine command and no control for it yet.

Tests: web/test.mjs (four slices of half a second are an eighth each, named and numbered, one a pad; the refusals),
tools/cmdtest.c (in the every-command session).
Not checked by eye in the browser: the two lists and the clip the page writes.

## 123. WARP: an audio clip at the clip's length and its own pitch

Asked for: "a solid warp algorithm that allowed for independent pitch and time stretching".

LOOP has a fourth mode, WARP. The stretch lasts the clip's length, as REPITCH's does, and keeps its own pitch;
PITCH then moves the pitch by semitones without moving the time. So time is the clip's length (and the tempo), pitch
is PITCH, and neither moves the other.

How (core/dsp.c, `lp_render`): waveform similarity overlap-add. Two grains of 35 ms, half a grain apart, each under
a raised cosine so the two always sum to one. A grain reads the sound at the pitch's speed, starting near where the
clock says the stretch should be; of the places within 6 ms of that, it starts at the one whose wave is most like
what the grain before would have gone on to play (`wp_find`). At the sound's own tempo and pitch that place is the
very next frame, so the sound comes out as it went in. The first grain of a clip starts whole, so the first hit is
not faded in. It was written here rather than taken from ELASTICAT's engine: that engine is bound to a synth
track's voices and its cost on the Move is still unmeasured, and this is about a hundred lines with a known cost
(about 50 thousand multiplies a grain, 57 grains a second).

Measured (tools/audiotest.c): a 441 Hz tone recorded at 120 and played at 90 keeps a wave every 100.000 frames with
a level that does not move; PITCH +12 gives a wave every 50.000; at its own tempo the sound is as it was; bursts a
beat apart land within 95 frames (2 ms) of the clip's beats at 90.

Limits: one grain size for every sound, so far from the sound's own tempo drums can smear or double and long notes
can flutter; not heard by me, only measured; its cost on the Move is reckoned, not measured there.


## 124. ELASTICAT's keys: C2 is the first, loop keys as its own row, and the large view's picture is the keys

Asked for: slice 1 "should always start on like C2"; a slice played lit the one before it first; the loop keys of
the large view could not be locked on a step and did not behave on LOOP or TRIG as Elasticat's white row does;
several loop keys at once; the large view cropped to the range, not zoomable, its sections the keys (as Samplr).

Which note does what (core/elasti.c, `el_on`):

- SLICE and S.POLY: C2 (36) is slice 1, each key up the next, round again past the last. Before, slices were counted
  from middle C and wrapped downward, so with 16 slices C3 was slice 5 and with 12 it was slice 1. Up to 24 slices
  middle C is slice 1 as well, so notes written from there play as they did.
- LOOP and TRIG: the keys from C2 are the loop keys, one for each DIVISION of the range (2 to 32), as Elasticat's
  row is (norns source, lib/elasticat.lua; the engine's `ev_loop_key`). Held, the loop is that division; several
  held, from the lowest to the highest. A key does not start the loop again. While the clock stands a key plays its
  division for as long as it is held; on TRIG it plays it from its start. Keys above the last loop key do what they
  did: start the loop, or on TRIG play the stretch at the note's pitch.
- So on TRIG the pitches from C2 up to the last division are no longer pitched notes, and LOOP's old loop keys
  (above middle C) are now plain notes. Clips written for either play differently.

The slice lit before the one played was the last slice's voice, fading out under the new one and reported as
playing. A voice another took the place of is now reported nowhere (third_party/elasticat/ec_dsp.c, one line).

The large view (web/js/main.js, `drawElastiBig`): the picture shows the range and nothing else, with an outline of
its own (512 columns, web/js/worklet.js `wave2`); it is not drawn closer or further, and the device's picture is as
it was. The row of keys under it is gone: each slice, or each division, is the part of the picture it plays.
Pressed, it plays. Dragged across: on LOOP and TRIG everything from the first key to where the hand is; on the
slice machines the next slice. With Shift or Cmd (Ctrl elsewhere) a key stays held until clicked again, and several
can be; a plain press lets them go. With a step chosen, a loop key pressed locks that step's START and END to its
division (dragged, to the span), and a slice pressed puts that slice's note on the step. The loop's two edges and
the slice lines' feet are dragged as before. The LOOP button is gone: a loop key starts the sound by itself.

On ELASTICAT the computer's A key is C2. A key played with Record on while the track's clip plays is written into
the clip (web/test.mjs); with no clip playing on that track nothing is written, as for any instrument.

Checked: web/test.mjs (keys from C2, two held, stopped, recorded; which slice a key plays for 5, 16 and 32; a slice
after another shows alone); in the browser the held keys, the drag across with a step chosen, and slices held.
Not done: the Move has no large view; Elasticat's "same key again locks the start only" is not here.

## 125. An audio clip on FREE takes a change at once

Reported: on FREE another PITCH was not heard until the clip came round, and FREE chosen while the clip played was
silent until then. FREE's head was started only on the clip's first beat. Now its own head takes another pitch where
it is, and a turn of the clip that has no head of FREE's yet is given one at once: where the head before it had
reached, or with none where the clock puts it (core/dsp.c, `lp_render`). A sound that has played to its end on
FREE still waits for the clip to come round. Checked in tools/audiotest.c: the wave is 100 frames long before PITCH
+12 and 50 in the half second after; REPITCH for half a second then FREE plays on at the sound's own pitch.

## 126. A track's In and Out, as Live has them: Audio From, Monitor, Audio To

Reported: a bass track was sent to audio track 5 and record pressed on a clip there; something was recorded, but
not track 5. The clip's recording had its own source (the outside input by default), which had nothing to do with
what was sent into the track, and nothing on the screen said so. Asked for: routing laid out as Live lays it out.

The model (core/core.h, core/dsp.c):

- Every track has **Audio To** (as before: MASTER or a track), and an audio track has **Audio From** (`afrom`: the
  outside input, its left or right alone, the whole mix, or another track as it leaves its fader) and **Monitor**
  (`mon`: IN, AUTO, OFF).
- **A clip on an audio track records what comes into the track** (`RS_TRACK`): its Audio From, plus every track
  whose Audio To is this track. The record source of old is no longer asked for.
- A track sent in with Audio To is always heard, through this track's effects and fader. Audio From is heard on
  IN, and on AUTO while the track records. The mix is never heard through a track.
- Where other tracks are sent in and Monitor is OFF, the outside sound is left out of the recording: a track sent
  here to be recorded is recorded alone, with no microphone under it. Set Monitor to IN or AUTO to have both.
- Monitor begins OFF. The Move's microphone sits beside its speaker; a new audio track must not howl.
- A track cannot take its sound from itself, nor from a track it feeds, however far round (`io_reaches`); both
  commands refuse. A track another takes from is rendered before it (`order_make`).
- Old projects: `ain` of old loads as Monitor IN with that side of the input.

The page: an **IO** button beside MASTER opens an In/Out section over the mixer, as Live's. An audio track shows
AUDIO FROM, MONITOR (IN / AUTO / OFF) and AUDIO TO; the others MIDI FROM, AUDIO TO and MIDI TO. A record button's
words say what will be recorded ("BASS, FROM THE NEXT BAR"). The microphone is asked for only when the outside
sound is part of it. The clip editor's FROM button opens the same Audio From list.

The Move: ROUTES and the track's settings (Shift + Step 3) have Audio From and Monitor knobs, spoken; turning
Monitor up from OFF with the outside input warns of the howl. A new clip on a track that is fed, or that takes a
track, records the track's input.

Found on the way: the monitor's gain stepped between 1 and 127/128 once up (heard as nothing, measured by
tools/routetest.c as 0.4 % low); and it was not put back to nothing when the engine began again.

Checked: tools/rectest.c (the outside sound recorded whole; a track sent in recorded with 0.011 of the input
under it and Monitor OFF; a track taken with Audio From, Monitor OFF and IN; the refusals), web/test.mjs (the
round trip), tests/routes.txt and tests/shiftmap.txt, and by hand in the page: BASS sent to track 5, record on
its second slot, six bars of the bass in the clip, no microphone asked for.

Not done here, done in 127: the ROUTES tab's INPUT cell, "No Input", the In/Out section on tracks that are not
audio, tracks on the Move's sampling wheel, MIDI From another track.

## 127. What 126 and 124 left: No Input, every track's In/Out, tracks to sample from, and three things on the Move

Asked: the items left undone, with four answers from the owner: Audio From and Monitor on every track; the pad
sampling wheel kept, with the tracks added to it; MIDI From to offer another track; and of the older leftovers,
device copy and paste on the Move, Elasticat's slices on the Move, and "the same key again locks the start only".

Routing:

- **NO INPUT** (`AF_NONE`, the last choice of Audio From): the track has no input of its own. What is sent into it
  is still heard and recorded. It is a choice, not the default: a new audio track still takes the outside sound.
- **Every track's In/Out** (web/js/main.js, `drawIO`): five rows at the same height on every track: MIDI FROM,
  AUDIO FROM, MONITOR, AUDIO TO, MIDI TO. An audio track has no notes, so its first and last are bare. A track that
  is not audio has no AUTO (it never records): IN and OFF. Its input is heard through its effects on IN.
- **The ROUTES tab**: the INPUT cell of old is two, AUDIO FROM and MON, which open the In/Out section's own lists.
  The one-knob list (`routeInMenu`) and the record-source list nothing used are gone.
- **MIDI FROM a track**: the list begins with the tracks that have notes. Choosing one is that track's "notes also
  play" set to this one: the same link from the other end, so a track's notes still go to one other track.
- **A recording made from a track** (`RS_OF(n)`, core/rec.c, core/dsp.c): track n as it leaves its fader, whatever
  the recording track's own input is. On the Move the Sampling wheel goes on past THE MIX to each track that holds
  something (not the track itself), for a kit's pad and for a clip; the level bar shows that track.

The Move:

- **Device copy and paste** (core/ctl.c, `dev_copy`, `dev_paste`), as the page does it: the device is written as a
  preset's text and kept; pasting loads it. Copy + a press of the wheel copies the chosen device (an instrument, a
  kit's chosen pad, an effect). COPY and PASTE are the last two rows of every device's list (Shift + a press); an
  audio track's player has PASTE alone. An instrument pasted on a track with another instrument, or none, makes it
  that instrument first; an effect goes into the effect the list was opened on when that is its kind, else at the
  end of the chain; a pad goes on a kit's chosen pad. Opening another project lets the copy go.
- **SLICE TO KIT** (`slice_to_kit`): an audio track's Clip Tools (Shift + Step 16) is that one tool. Knob 1 is how
  many (2 to 32); a press cuts the chosen clip onto the pads of a new kit on the first track that holds nothing,
  with a clip of notes there in the same row. A kit that is there already is not written over from the Move.
- **Elasticat's slice lines** (core/ui.c, `draw_elasti`): each line where it lies, by hand or by the count,
  dotted from top to bottom up to 16 slices, with a foot that is taller when the hand placed it.

The page: on LOOP and TRIG, with a step chosen, the loop key pressed a second time takes the lock off the END, so
the step is locked to that key's start alone; pressed again it locks both.

Found on the way: none in old code.

Checked: tools/rectest.c (NO INPUT records silence; a recording from a track holds that track and 0.007 of the
input), web/test.mjs (NO INPUT and an instrument's Audio From kept in the file; two tracks cannot take each
other), tests/devcopy.txt (an instrument and an effect copied and pasted), tests/sampling.txt (the wheel's tracks,
a clip recorded from track 1, SLICE TO KIT), tests/keeping.txt; in the browser the five rows, the ROUTES cells,
MIDI FROM a track and NO INPUT.

Not checked by hand: the start-alone lock in the large view (written, not pressed); the slice lines' look on the
Move's own screen. Not done: the Move cannot move a slice line; SLICE TO KIT from the Move does not choose the
track; the page has no pad sampling of its own to add the tracks to; STRTCH and WARP's cost on the Move is
unmeasured (not asked for this round).

## 128. What 127 left: the Move's slice line and target track, the page's pad sampling, and what warping costs

Asked for: the pieces 127 listed as not done.

- **SLICE TO KIT asks which track** (core/ctl.c, `slice_ok`, `slice_to_kit(n, to)`): the press opens the track list
  (OV_TRKTO, titled SLICE ONTO) on the first track that holds nothing. An empty track becomes a kit; a kit that is
  there has its first pads replaced, which undo puts back; a synth, a sampler or an audio track is refused in
  words. The notes go in the clip's own row there when it is free, the first free row when it is not.
- **A slice line moved from the Move** (`slice_held`, `slice_line`): on Elasticat's SLICE and S.POLY, with a pad
  held, the wheel moves the line that pad starts at (half a percent a click, a tenth with Shift) and says where it
  is; the wheel pressed puts it back where the count has it. The screen draws the moved line solid for a moment.
  Pad and wheel are in different hands.
- **Pad sampling in the page** (web/js/main.js, `padRecMenu`, `padRecAsk`; `w_padrec`): a pad's right-click list
  begins RECORD INTO..., with the input, its sides, the mix and every track that holds something. The record
  button or R ends it, as does END THE RECORDING in the same list.
- **The cost of warping, measured** (tools/bench.c, `fd-bench --stretch`): on the Move a block is 2902 us and an
  empty project takes 75. An audio clip costs, mean, 6.4 us at REPITCH, 3.8 SLICE, 3.4 FREE, 8.9 WARP. An Elasticat
  voice costs 45 to 98 us by warp: TAPE 54, STRTCH 60 (2.1 % of a block, worst 268), GRAIN 98 (3.4 %). Nothing
  there needs a limit.
- **WARP's splice search made cheaper** (core/dsp.c, `wp_dot`, `wp_find`, `wp_run`): the mean was small but the
  worst block was not: eight warped clips splicing in one block took 1263 us. The correlation is now NEON on the
  Move (the same four sums in C elsewhere, so the page and the tests hear the same), the energy is kept running
  rather than summed again, and the reads between splices step without a modulo each. Worst block: 548 us.

Found on the way:

- **Elasticat kept freed state over a second `d_init`** (core/elasti.c): `fd-bench --devices` crashed on the Move.
  The address checker showed `sound()` reading a state freed when the engine was set up again. `el_forget()` clears
  the table in `d_init`. The host sets up once, so the unit itself was not at risk; the bench and any test that
  sets up twice were.
- **The large view's keys were pressed some keys to the right** (web/js/main.js, `drawElastiBig`): the press and
  the drag read the pointer against the full page, the picture against the part right of the Info column, so key
  3 pressed was key 8 played and locked. From 124. The view's own left edge is kept for both now.

Checked: tests/sampling.txt (the track list, an empty track becoming a kit, the clip of notes),
tests/elasti103.txt (a pad held and the wheel: the line at 51.0 percent, the press that puts it back, and the
picture), web/test.mjs (a kit pad sampled from a track: 7680 frames, loudest 0.177), all 19 suites and the Move
scripts after the dsp change. By hand in the browser: RECORD INTO on a pad; in the large view, step 1 chosen, key
3 pressed (START 12 %, END 19 %) and pressed again (START 12 % alone, END 100 %).

Not done: the page's pad shows no mark of its own while it records (the record button and the status line do);
the splice searches of several warped clips are not spread over blocks, so the worst case grows with the count
(eight is 19 % of a block); `fd-bench` leaks what a second set-up leaves, which is the tool's alone. Not tried on
the unit by hand: the slice line under a real finger and the SLICE ONTO list, which the simulator scripts cover.

## 129. What 128 left: WARP's searches spread over blocks, a pad that shows it is recording, and the bench's leak

Asked for: the three pieces 128 left, in this order.

- **WARP's splice searches spread over blocks** (core/dsp.c, `wp_ahead`, `wp_next`, `d_block`): a WARP clip starts a
  grain every 768 frames, six blocks, and clips launched together searched for their grains in the same block, with
  nothing to do in the five after. Where a grain will start is known before it is due: the clock's place then, and
  where the grain before will have read to. So a clip whose next grain falls in a later block searches for it at
  once, if the block has not done two such searches already, and keeps what it found as a distance from the
  clock's place. When the grain is due, the kept search is used if the tempo, the pitch and the stretch are as they
  were and the clock's place is within a frame of the one foreseen; anything else is searched there and then, as
  before. The count is per whole block of 128 frames (`d_block`, from `q_process`), not per piece of it the clock
  cuts. Eight warped clips now search at most two a block, and sound to the last bit as they did. On the Move,
  eight warped clips, the same build run both ways twice (`fd-bench --stretch --spread 0` and `2`): the engine's
  slowest block in a hundred 571 and 537 us searching when due, 254 and 256 spread; the slowest of all 697 and 593,
  333 and 460 (that one is the machine's noise as much as the engine's: REPITCH's own reads 242 to 378). The bench's
  "us" column for WARP reads 7.6 one way and 14.7 the other. It is the mean of the quicker four fifths of blocks,
  and the searches used to fall in the slow fifth. The work is the same. It is now spread out where the mean can see it.
- **A pad being recorded into is red** (web/js/main.js, `padRecording`, `drawRack`): from the moment RECORD INTO's
  track is chosen until the recording ends, the pad is filled with the record colour and pulses, as a clip slot
  being recorded into does; an empty pad also gets the round record dot. Its little square in the bank's picture
  pulses the same way, so it shows when the other bank is open. Its tip begins RECORDING INTO IT.
- **`fd-bench` leaked a second set-up's sounds** (core/elasti.c, `el_forget`; core/dsp.c, `d_init`): each
  ELASTICAT holds an engine copy of its sound (432 KB for the bench's), and `d_init` freed the states without them.
  `el_forget` now frees each state's copies and any made and never taken, and runs before the states are freed.
  `leaks` finds nothing left by `fd-bench --stretch` or `--devices` (13 blocks, 5.7 MB, before). The host sets up
  once, so the unit never had it.

Found on the way:

- **An empty pad had no right-click list** (web/js/main.js, `padMenu`), so RECORD INTO and GRAB could only replace a
  sound, never fill an empty pad, which is where sampling usually goes. An empty pad's list now has RECORD INTO...
  and GRAB...; BAKE is left out, as there is nothing to bake. Its tip says so.
- `fd-bench --stretch` now has a WORST column beside the 99th percentile, and `--spread N` to set how many
  searches a block does early.

Checked: tools/audiotest.c (eight WARP clips: at most 8 searches in a block when each searches when due, at most 2
spread, the two outputs identical), all 19 suites, the Move scripts, `leaks` over the bench. By hand in the browser:
KICK LONG recorded from BASS (red and pulsing while it recorded, still red after two seconds; R ended it and the
page said RECORDED INTO PAD 15), and the empty pad 17 recorded from KIT through its new list (red with the dot, then REC 2).

Not done: nothing of what 128 left. Still not tried on the unit by hand: the slice line under a real finger and the
SLICE ONTO list.

## 130. Grab on the page, as the Move has it

Asked for: Grab in the page wherever the Move has it (100 left it on a kit's pad alone, with sixteen seconds kept).

- **A sampler and an audio track's clip** (web/js/main.js, `grabMenu`, `grabWatch`): the sampler's right-click list
  and an audio track's clip slot's right-click list have GRAB..., with the pad's list of 1, 2, 4 or 8 bars. On an
  audio track the bars go into a place of the track's sixteen that no clip plays (`grabPlace`, the Move's rule), and
  once they have arrived the clip is given that place and made as long as the sound (`pendingFit`). Every sound of
  the track played by a clip: refused in words before anything is sent.
- **What is said waits for the sound** (`grabWait`): the words used to be said when the menu was clicked, before the
  engine had done or refused anything. Now they come when the place's sound has changed: "THE LAST 2 BARS ARE IN
  CLIP 2 OF AUDIO", "GRABBED THE LAST BAR ONTO THE SAMPLER OF SAMPLE". A refusal is the engine's own sentence, as
  before.
- **The grabbed sound is kept with the project**: with the engine in the page nothing fetched a grabbed sound, so
  a pad grabbed in the browser was in the engine and in no saved project. It is fetched as a recording's is.
- **35 seconds kept, on the Move and in the page** (core/app.c, plat/web/web.c): a grab ends on the bar line last
  passed, so eight bars need up to a ninth behind them. The Move's 31 seconds held eight bars for certain only from
  about 70 beats a minute, not the 64 the comment promised; the page's sixteen from about 137. Both keep 35 now (12.3 MB on the Move), which
  is eight bars at 64 wherever in the bar the grab comes. The page counts the bars it will get the same way
  (`grabFits`) for what it says.

Found on the way: none in old code beyond the two above (the fetch, and the length). A pad's list opened in the same
moment its track was chosen read the track before's pads and could say EMPTY; it is right a frame later, and was left.

Checked: web/test.mjs (at 70 beats a minute with the master at nothing, as a quiet page has it: eight bars onto a
sampler and onto an audio track's place, 1209600 frames each, loudest 0.177, every column of the sampler's picture
lit; the clip given the place; undo takes it back out of the clip), all 19 suites and the Move scripts. By hand in
the browser, silent: the sampler of SAMPLE took the last bar (GRAB 3, its picture the song); track 8 made an audio
track, clip 2 took the last 2 bars, 4.00 seconds, the clip two bars long, at its own speed and pitch; Cmd+Z twice
took the clip's sound out and made the track BELL again. A first grab with the transport running and no clip
launched was silence, which is right.

Not done here, done in 131: a sampler's grab could not be undone. Not tried on the unit by hand: a grab of eight bars
at a slow tempo.

## 131. A sampler's grab is a step of undo

Asked for: a grab onto a sampler undone as a pad's is.

- **The sampler's sound and values kept before a grab** (core/cmd.c, `FC_GRAB`): the step that keeps a place's sound
  when it is trimmed or made louder (`slot_keep`, undone by `u_pad_swap`) now keeps the sampler's before a grab
  replaces it. Undo puts back the sound and the place's values (start, end, loop), redo the grab. It is the
  engine's, so the Move's Undo does it as the page's does. In the page the sampler's sound is fetched again after an
  undo, as a kit's pads are (`padsResync`).
- The sampler's GRAB tip and the words after a grab say that undo brings the sound back.

Not changed: an audio track's grab goes into a place no clip plays, so undo there is the clip's own step, which gives
the clip back what it played; the grabbed sound stays in its place, unplayed, until CLEAN OUT UNUSED SOUNDS.

Checked: web/test.mjs (a sampler's grab of eight bars at 70, undone: 110250 frames again, as before; redone: the
1209600 of the grab; the audio clip beside it unchanged), all 19 suites and the Move scripts. By hand in the browser,
silent: SAMPLE's sampler held KEYS, took the last bar (GRAB 1, its picture the song), Cmd+Z showed KEYS again with
its own picture, Cmd+Shift+Z GRAB 1. Not tried on the unit by hand.

## 132. Every place's sound is a step of undo

Asked for: undo for the other places, audio tracks' too, as a sampler's grab has it since 131.

- **A sound into any place keeps what the place held** (core/cmd.c, `place_keep`): a built-in sound, a sound sent
  from a page, a file named, a drum synth or a sample chosen for a pad (PAD_BUILTIN, PAD_SAMPLE, PAD_FILE,
  PAD_SOURCE) and a grab onto a sampler or an audio track (GRAB) now keep the place's sound and values first, as a
  trim does (`slot_keep`, undone by `u_pad_swap`). That is every kind of track with places: a kit's pads and layers,
  a sampler, an ELASTICAT's sixteen (its range goes with its sound) and an audio track's sixteen, which `u_pad_swap`
  turned away until now. A kit's grab keeps the whole pad, as before. It is the engine's, so the Move's Undo does it
  as the page's does.
- **Sounds loaded one after another into one place are one step** (`u_place_newest`): while the newest step is that
  place's, a further load keeps nothing more, so a browser that loads each sound it rests on (the Move's, the drum
  synth's arrows) makes one step, and undo gives back what the place had before the browsing.
- **An audio track's place and the clip given its sound are one step** (core/model.c, `u_join_clip`, a step of kind
  -6; `FC_AUDIO_CLIP`): a clip given the sound of the place the newest step is of joins that step, which keeps the
  clip as it was too. One undo gives the clip back what it played and the place what it held; redo both. The step
  takes the clip's name where the Move gives one (UNDO CLIP SOUND). When undo forgets the step, or the track becomes
  another kind, the clip's part stays, as a clip's step.
- **A sound put back makes no step** (core/cmd.h, `FD_CF_BACK`; web/js/main.js, `sendBack`): the sounds a page gives
  its engine at start, a project's own sounds when it is opened with them, a kit's or a preset's sounds and missing
  sounds found again are what the places already name, so they go with the new flag and keep nothing.
- **The Move's sound browser gives the pad back by undo** (core/ctl.c, `br_back`): leaving with Back undoes the step
  the browsing made, so the pad has the very sound it had, trimmed as it was, where the file was read again before.
  If the newest step was already that place's when the browser opened, it reads the file again, as before.
- In the page, after undo or redo, an audio track's sounds that the page holds are fetched again, as a kit's and a
  sampler's are (`padsResync`). The words after an audio track's grab say one undo gives back both.

Found on the way: an unused variable in `wp_find` (129) warned in the build.

Checked: web/test.mjs (an audio track's place and clip undone in one step, redone; three loads onto a sampler one
step; a kit's pad loaded undone; a sound put back left alone by undo; the test of an emptied pad given its pads as a
project opened has them), all 19 suites and the Move scripts (sampling.txt's UNDO CLIP SOUND now undoes the place
too). By hand in the browser, silent: STRING made an audio track, the last 2 bars grabbed onto its clip 1 (GRAB 1),
Cmd+Z once left the clip with no sound and the track still AUDIO, Cmd+Shift+Z brought GRAB 1 back with its picture.

Not done: two sounds dropped one after another onto the same place in the page are one step too, as a browser's
are. Not tried on the unit by hand.

## 133. A kit loads without asking, is undone, and is tried by a click

Asked for: in the browser, a kit loaded and undone with no warning first, and a kit clicked heard at once, playing
with the sequencer as it is.

- **No question before a kit** (web/js/main.js, `loadKit`, `kitPut`): the page asked LOAD ... ON ...? with YES. THIS
  CANNOT BE UNDONE, which was no longer so: the engine keeps the track as it was, its sounds too, as one step of undo
  since 99 (`FC_KIT_LOAD`, LOAD KIT). A double-click, LOAD ON, a drag, a paste or the rack's own list now load it at
  once, and the words say undo brings back the pads it had. Undo does it; the page fetches the old pads' own sounds
  again (`padsResync`). The sounds a kit brings with it go in as sounds put back (132), so they are no further steps.
- **A kit is tried by a click** (`kitTryOn`, `kitTryOff`, `kitTryWatch`), as the Move's list of kits does it (99): a
  kit chosen in the browser, yours or the Move's, is put on the chosen kit track and heard there with the track's
  own clip and the song around it. If the track plays no clip its chosen one is launched, which starts the clock if
  it was stopped. Another kit chosen takes this one off first; a double-click keeps it; anything else chosen in the
  browser, the browser shut or another track chosen takes it off, and stops what was started for it. With PREVIEW
  off a click only chooses, as for sounds. A Move kit read for trying is not read again when it is kept
  (`fetchMoveKit`).
- **An undo only for a kit tried** (core/cmd.c, `FC_UNDO` with b 1; core/model.c, `u_newest_is`; web/js/cmds.js,
  `w_kittryback`): taking a kit off is an undo the engine does only while the newest step is that track's LOAD KIT
  with nothing to redo, so a step put in a clip while trying keeps the kit on rather than undoing the step.

Checked: web/test.mjs (a kit tried and taken off gives the pads back; after an edit of its own the same undo does
nothing and the kit stays; two undos then give the pads back), all 19 suites and the Move scripts. By hand in the
browser, silent: the demo's rack kept as ORIG, its kick made a drum synth and kept as SYNKICK. A click on ORIG put
ORIG on KIT and started its clip; SYNKICK chosen, then SOUNDS: SYNKICK's pads again, the clock stopped. ORIG tried
again and double-clicked: kept with no question, still there after leaving the list; Cmd+Z (after a step I had put
in by mistake) gave back SYNKICK's pads.

Not done: when an edit made while trying keeps the kit on, the page still says the track has its own pads again.
Not tried on the unit by hand.

## 134. Kits tried one after another, by click and by arrow keys

Asked for: clicking the next kit hears that kit, where playback stopped; the kit being heard clicked again gives the
track back as it was; once something in the browser is chosen, up and down arrows move through the list and hear
each, Escape gives back what the track had; a kit is kept by a double-click, a drag onto a device or a change made
to it while heard; the device shows that it is being heard.

- **One time of hearing for any number of kits** (web/js/main.js, `kitHear`, `kitTryOn`, `kitTryEnd`): each kit tried
  stopped what it had started before the next began, so the second click found the clock stopping. A time of
  hearing now remembers once whether it started the clock or launched a clip, and only its end (Escape, a second
  click, leaving the list) stops them; kits tried in between each replace the one before on a track that keeps
  playing. A stale fetch of a Move kit is dropped (`kitSeq`), and the last four read are kept (`fetchMoveKit`).
- **The kit being heard, clicked again, is taken off** (`kitTryCancel`): after a short wait, so a double-click still
  keeps it. The track gets back its own pads and the clock is as it was.
- **Arrow keys in the browser** (`browKey`): a row clicked gives the browser the keys; up and down choose the row
  above or below, keep it in view and hear it as a click does (kits on the track, sounds and presets by their own
  preview), Enter loads it, Escape gives back the kit the track had or stops the sound heard.
- **A change keeps the kit** (`send1`, `KIT_HEAR_OK`): any change to the track being tried, other than its mute and
  solo, keeps the kit on and says so, with undo still giving back the pads it had (133's not done).
- **PREVIEW on the device** (`device`, `o.preview`): while a kit is being heard the rack's title reads PREVIEW, its
  frame pulses in the accent colour, and its tip says how to keep it or give it back.

Checked: web/test.mjs, all 19 suites and the Move scripts. By hand in the browser, silent: ORIG clicked and heard
with its clip; Arrow Down to SYNKICK, still playing, SYNKICK's pads; SYNKICK clicked again: SYN SNARE's own pads
back, the clock stopped; tried again and Escape: the same. CLASSIC chosen on the rack while ORIG was heard: ORIG
kept, with the words. Arrow keys on SOUNDS heard each sound in turn.

Not done: the Move's kit list already hears each kit as it is turned to (99); nothing changed there. Not tried on the
unit by hand.

## 135. A muted track's meter still moves, in grey

Asked for: a track muted, or silent because another is soloed, still shows its meter, greyed, so it can be seen to
play.

- **A track silenced still plays** (core/seq.c, `q_plays`; core/dsp.c): mute and solo used to stop a track's
  sequencer starting notes at all. Now a track plays whenever its instrument is on; the gate (`q_open`) only lets its
  fader down to nothing, so it is unheard but its voices sound and are measured. The meter takes the level it would
  have at its fader and pan (`ml`, `mr`), so it reads as it would if heard. Muted and soloed tracks therefore cost
  what playing tracks do.
- **The meter is drawn grey and striped while unheard**: on the Move (core/ui.c, `meter_fill`, every other line when
  not `q_heard`) and in the page (web/js/main.js, `unheard`, `meter`, `mixMeter`), in the track's strip, the mixer and
  its small pan meter. The page's `unheard` follows the engine's gate, routes and all (136).
- Layers of a pad heard (`q_pad`) and notes sent on to another track follow `q_plays` too.

Checked: tools/seqtest.c and tools/audiotest.c changed from "a muted track starts no voices" to "a muted track plays
on unheard: voices, its meter moves, the master silent"; web/test.mjs (a muted track's meter moves while the master is
silent); all 19 suites. By hand in the browser, silent: track 1 muted while playing, its meter moving in grey beside
the coloured ones.

Not done: not tried on the unit by hand.

## 136. A track's sound and notes go to several places at once

Asked for: in ROUTES, route a track's sound and notes to several places, for example the kit on track 1 into all the
other seven tracks.

- **Routes are sets** (core/core.h, `fd_track.outs`, `nomst`, `evs`): a track's sound goes into any of the other
  tracks (a bit a track) and to the master unless that is taken away (`nomst`, only while it goes somewhere else); its
  notes go to any of the others (`evs`). `out_to` and `ev_to` are gone.
- **ROUTE takes d 2 for "as well"** (core/cmd.c, `FC_ROUTE`; core/cmd.def): d 1 makes a route the only one, as the
  Move's knob does; d 2 adds it; d 0 takes it away. Taking the last track away gives the master back (`m_route_fix`);
  taking the master from a track that goes nowhere else is refused in words. Notes sounding are ended before their
  places change (`q_hush`, before the change, where it used to run after and miss the place taken away).
- **Loops looked for over every way** (core/model.c, `m_route_why`; core/cmd.c, `io_reaches`): from the far track,
  every track its sound reaches by any route; a track's input from another is followed the same way.
- **Each route its own level** (core/dsp.c, `g_rg`, `g_live`, `want_outs`, `order_make`): a track's sound is added to
  the master and to each track it goes into, each route let up and down over a few milliseconds, so routes made and
  taken away while playing do not click; the tracks are made in an order where each comes before every track it
  feeds.
- **Mute and solo over every way** (core/seq.c, `below`, `open_out`, `gate`): a track is silent when every way to the
  master has something muted on it; a soloed track is heard through every track it feeds. Notes go to every track in
  `evs` (`note_off`, `q_hush`, the sequencer, `q_pad`).
- **Saved as sets, older files read** (core/store.c): "outs", "nomst" and "evs" are written beside "out" and "evto"
  (the first of each, so an older engine opens the file with one route); a file without them gets its one route. A
  route that would loop, or notes to or from an audio track, are dropped on opening.
- **The matrix toggles** (web/js/main.js, `drawRoutes`, `routeSound`, `outsOf`, `toMaster`, `evsOf`): each cell is a
  place of its own, the master among them; a click adds or takes it away and says so. The In/Out section's AUDIO TO
  and MIDI FROM lists toggle the same way and name all places (M+2+3). The words under the matrix say sound and notes
  can go to several places.
- The Move (core/ctl.c): its ROUTES knobs show the first place, and turning one makes that the only place, as before.

Checked: tools/seqtest.c (a track's sound into all seven others: each meter moves, the master louder; a loop refused;
the master taken away and still heard through the seven; all taken away: back at the master alone; the master not
taken from a track with nowhere else; notes to two tracks, one taken away), web/test.mjs (saved and opened, an older
file's one route, one taken away leaves the rest), all 19 suites and the Move scripts. By hand in the browser,
silent: KIT into 2 to 8 by seven clicks, then the master taken away; KEYS into KIT refused ("THAT WOULD MAKE A LOOP:
KIT ALREADY FEEDS KEYS"); BASS's notes to 3 and 4; the master taken from KEYS refused in words.

Not done: on the Move a track's sound and notes still go to one place at a time (137 adds the rest). Not tried on the
unit by hand.

## 137. Several places on the Move too

Asked for: the Move's ROUTES able to add a second place, as the page does (136).

- **A wheel press on ROUTES opens the places** (core/ctl.c, `wheel_press`, `OV_ROUTE`, `rt_on`, `rt_set`): the
  places a track's sound goes, the master first, then every other track that holds something; with the Notes Also
  Play knob touched, the tracks whose instruments its notes also play. Each row is a setting, as SETTINGS and PAD
  FUNCTIONS have them: the track's number and name small, ON or OFF large at the right. The wheel walks the rows, a
  press or knob 1 (right on, left off, six clicks) puts the chosen one on or off, Back leaves. Each change is said
  (KIT also goes into track 3, LEAD; KIT no longer goes to the master: it is heard through the tracks it goes into).
  The engine's refusals are said as they are: a loop, the master taken from a track that goes nowhere else.
- **The knob shows all of them** (`c_route_text`, called where the knob's card is drawn and said): with several places
  the card reads M+3+4 and says "Sound Goes To: the master and tracks 3 and 4". Turning the knob still makes one place
  the only one, as before.
- The ROUTES page says, when reached, that a wheel press sends to several places (core/ui.c).
- The Move's state line for the scripts gives the sets (rts=outs/nomst/evs).
- The engine's words for the master taken from a track with nowhere else are shorter, so they are not cut at 64
  characters.

Checked: tests/routes137.txt (the list opened, tracks 2, 3 and 4 put on by press and by knob 1, the master taken away,
track 2 off; the knob card saying tracks 3 and 4; turning the knob back to one place and the master; the notes list
with the notes knob touched, two tracks on; the master refused), all suites and the Move scripts, web/test.mjs.

Not done: not tried on the unit by hand.

## 138. A kit alone, and a chain with its effects

Asked for: device presets and whole-rack presets told apart, so that a kit can be swapped without losing the
track's effects. Chosen: Live's way. A kit is the drum rack alone (its pads, their layers and routing, its macros);
loaded, the track's effects stay. A chain is the kit with the track's effects after it, saved and listed apart.
Also asked: whether a muted track's meter could stay while costing less. Chosen: left as it is (below).

- **The engine** (core/cmd.c, `FC_KIT_LOAD`): b 1 loads a chain, whose effects and what reaches them take the place
  of the track's, as every kit did before. Without it the track's effects, their values, their ids and on/off stay,
  and so do the mappings that reach them; the kit's own mappings into effects are left out. Undo is one step either
  way.
- **What is written** (core/store.c, `st_kit_text` with `chain`, `write_maps` mode 2): a kit holds no effects and no
  mappings into them; a chain says `"chain":1` and holds both. The Move kits converted for the page are kits.
- **The page** (web/js/library.js `kitOf(..., chain)`, `kitKind`; web/js/main.js `saveKitAsk`, `kitPut`, `loadKit`):
  the browser has CHAINS under KITS. EDIT and the rack's right-click menu have SAVE THE KIT and SAVE THE CHAIN. A
  click hears a chain as it hears a kit (134); loaded, it says "WITH ITS EFFECTS", a kit "ITS EFFECTS STAYED". A kit
  saved before this that holds effects is listed under CHAINS, so nothing it held is lost.
- **The Move** (core/ctl.c, core/app.c `lib_step`): the kit sheet (Shift + press on a kit track) has LOAD CHAIN and
  SAVE CHAIN after LOAD KIT and SAVE KIT, each spoken as what it keeps. Chains are kept in `<data>/chains/<NAME>/`.
- The Move scripts that walk the kit sheet by count go two rows further (tests/keeping.txt, more99.txt,
  more100.txt).
- **A muted track's cost, left as it is.** A muted track keeps playing silently so its meter moves (135). The CPU
  budget always counted every track as playing, so muting never freed room for more, and the busiest moment
  (everything unmuted) costs the same. Stopping a muted track's sound would lose its meter and its effect tails, and
  Live does the same as this.

Checked: tests/chains138.txt (a reverb added, a chain and a kit saved, the reverb removed, the chain loaded: the
reverb back; the kit loaded: the reverb stays; undo), tools/devtest.c (the same text as a chain and as a kit alone:
effects put in, then left as they were), web/test.mjs (a kit holds no effects; a kit alone leaves the track's
effects; a chain onto a track with effects replaces them, none added), all 19 suites and the Move scripts. By hand
in the browser, silent: SAVE THE CHAIN with one reverb; the chain loaded gave one reverb; the kit loaded kept it
("ITS EFFECTS STAYED"); undo brought back each before. The save's words said "1 EFFECTS" and now say "1 EFFECT" and,
with none, "NO EFFECTS" (seen).

Not done: chains for synth tracks (an instrument with its effects): the option chosen named them, and only kit
chains are built. On the Move, a kit saved before this that holds effects is not listed under LOAD CHAIN (the page
lists it). Not tried on the unit by hand.

## 139. A synth's chain

Asked for: the chains of 138 for synth tracks as well, as the option chosen there said ("for kit and synth tracks
alike"): an instrument with the track's effects, saved and loaded as one.

- **What is written** (core/store.c, `synth_chain_text`, reached by `st_kit_text` with chain on a synth track): the
  instrument's preset as it is (`st_preset_text`, an ELASTICAT's sixteen sounds with it), then `"chain":1`, the
  track's effects in `"devices"`, and the mappings that reach the instrument or an effect (`write_maps`: a mapping
  names the instrument as 0, an effect as 2 and its place). An engine that knows no chains reads it as the
  instrument's preset. A synth has no macros (only a kit has), so a synth's chain has none.
- **Read** (core/store.c, `st_chain_parse`): its effects and mappings into a track of a project of its own, as a kit
  is read.
- **Loaded** (core/cmd.c, `FC_PRESET_LOAD` with b 1): the instrument as a preset puts it, then the chain's effects in
  place of the track's, as new devices, and its mappings onto the instrument and the effects. The track as it was,
  with its mappings and (for an ELASTICAT) its sounds, is one step of undo, LOAD CHAIN (`track_keep`). A chain is
  refused on a kit and on any track that is not a synth, in words.
- **The Move** (core/ctl.c, core/app.c `lib_step`): a synth's sheet (Shift + press on its sound) has LOAD CHAIN and
  SAVE CHAIN after LOAD and SAVE AS, each said as what it keeps. A synth's chains are kept in
  `<data>/synth-chains/<NAME>/`, apart from the kits' chains, so each list holds only what goes on the track. As with a
  kit's chains, the one the wheel rests on is heard on the pads before a press keeps it.
- **The page** (web/js/library.js `chainOf`; web/js/main.js `saveChainAsk`, `saveChain`, `loadChain`): the synth's
  right-click menu and EDIT have SAVE THE CHAIN. A synth's chain is kept among your presets, marked a chain: it is
  listed under CHAINS (tagged INSTRUMENT, the kits' chains tagged KIT), not under PRESETS, and in the instrument's
  SWAP FOR list as YOUR CHAIN. Its library file and export are a preset's. A preset and a chain may share a name.
- The Move scripts that walk a synth's sheet by count go two rows further (tests/keeping.txt, devcopy.txt).

Checked: tests/synthchains139.txt (a reverb on track 2, a chain saved, the reverb taken out, the chain loaded: the
reverb back; undo; on the kit, LOAD CHAIN finds none, as the synth's are apart), tools/devtest.c (a chain of SUB with a
reverb and a velocity mapping, loaded over FM with two effects: SUB, its cutoff, the reverb alone, the mapping on the
new instrument; undo gives back FM and its two effects; read as a preset, the instrument alone; refused on a kit),
web/test.mjs (the same from the page's copy, and the merge of a preset and a chain of one name), all 19 suites and the
Move scripts. By hand in the browser, silent: REVERB on BASS, SAVE THE CHAIN from the instrument's menu ("SAVED YOUR
CHAIN WARM: SUB WITH 1 EFFECT"), the reverb undone, the chain loaded from CHAINS: the reverb back; undo took it off.

Not done: a click in the page's CHAINS list hears a kit's chain on the track (134) but not a synth's, which loads on a
double-click; on the Move both are heard on the wheel. On the Move, a kit saved before 138 that holds effects is still
not listed under LOAD CHAIN. Not tried on the unit by hand.

## 140. MIDI effects (devices group 1)

Asked for: group 1 of docs/DEVICES-PLAN.md, from the approved pictures 01, 03 and 04 in docs/mockups/devices/: the MIDI
effect zone (plan 1.1, 1.1.1, 1.1.2), MONITOR, TRANSPOSE, SCALE, CHANCE, MONO and HARMONIZE, and the large view
open to any device (1.4) with MONITOR's the first. The plan was read against the code first; where it could not be
done as written it now says so in place, marked *Changed in group 1* or *Group 1*.

- **The zone** (core/midifx.c, new). Every note for a track's instrument passes its MIDI effects in order: from its
  sequencer, the pads, MIDI in and other tracks whose notes also play it (`z_on`, `z_off`, from seq.c's `q_pad`,
  the step player and MIDI in). Four places a track (`FD_NMFX`), each a kind, its values (`mfxp`, sixteen, as an
  effect's), an id, and on or off (`moff`). A place keeps which notes in made which notes out (64 pairs), so an
  input's end ends exactly what it began whatever a value did meanwhile; the far end keeps a count per pitch, so a
  pitch made twice sounds once more and ends when the last of its makers ends (a re-arrival ends the old note
  first, "-72 +72"). An end the zone does not know is dropped. A track with no MIDI effect on (`z_active`) goes
  straight to the instrument, as before. A clip records what was played, before the zone (as Live); what goes out
  as MIDI is what the track's own clip, pads and MIDI in made, as before. Any change to the zone (add, take out,
  move, swap, on or off) ends the track's sounding notes (`z_hush`); stop and a project opened clear it
  (`z_reset`); seq.c's `silence` no longer sends a stray MIDI end for a track with a zone. A device is a
  `fd_mfxops` (note, tick, reset) with a fixed state of FD_ZST (2048) bytes; the note is `fd_znote` (the plan's
  `fd_note` is a clip's note already). The tick op is in the contract but none of the six needs it; the arp
  (group 2) is its first user, with the clock of its own when stopped.
- **The six** (core/midifx.c, core/devices.c `MFX_DEV`, category `CAT_MIDI`, catalog "midi"): MONITOR (SHOW
  NOTES/ALL, HOLD; keeps the last 64 events and what sounds; `z_monitor` reads them out as FD_ZMON bytes,
  `z_monitor_clear`), TRANSPOSE (SEMIS -24..24, OCTAVE -6..6, CHANCE; a note pushed past 0..127 is dropped), SCALE
  (FROM TRACK/OWN, ROOT, SCALE from the project's twelve, CHANCE; a note out of the scale goes down to the nearest
  in it), CHANCE (a note that fails is dropped), MONO (a new note ends the one before), HARMONIZE (ORIGINAL, NOTE 2
  to NOTE 8 each OFF or -24..24, CHANCE; a new one has +7 and +12 so it is heard at once; a note that fails CHANCE
  plays alone). Every value but MONITOR's can be locked on a step.
- **Command and file** (core/cmd.def MIDI_FX 101, core/cmd.c): set or take out, add at a place, move, on/off,
  MONITOR's clear; each but the clear one step of undo. PARAM_SET reaches the values by id or dv 18 to 21. The
  project file keeps them under the track as devices of their own (core/store.c); presets of a MIDI effect use
  place 64 + n (`FD_PLACE_MFX`). The cost class is 0 for all six (fd-bench below).
- **The page** (web/js/main.js, cmds.js, library.js, remote.js, worklet.js; core/view.c `w_monitor`). The MIDI
  effects sit after the sequencer and before the instrument, pink, each with its own picture from 01, 03 and 04:
  MONITOR's list of the last eight and its sounding keys, TRANSPOSE's strip (drag a key a semitone), SCALE's twelve
  cells, CHANCE's sixteen dots, MONO's two notes, HARMONIZE's marks over keys (drag a mark; drag one up and out for
  OFF). A dotted pink + after them lists the six. A header drag moves a MIDI effect among the MIDI effects; power,
  Delete, right-click (SWAP FOR, copy, paste, presets, save) as the effects have. The Info box carries each one's
  help. The browser has a MIDI FX group. MONITOR's events reach a remote page in the telemetry (`mon`).
- **The large view** (web/js/main.js `BIGS`, `bigDev`, `drawBig`): any device type may have one, opened by EXPAND
  in its header and shut by CLOSE, drawn in the clips' and the mixer's place and not stored. ELASTICAT's moved onto
  it. MONITOR's is the first: the last 64 with time in bars, beats and 96ths, length, from where, SOUNDING NOW on
  a strip of keys, notes a second, SHOW and HOLD, and CLEAR. Its columns scale with the width.
- **The Move** (core/ctl.c, core/ui.c). The belt is SEQ, the MIDI effects, a + of their own (`DV_MADD`), the
  sound, the effects, the +, MIX (not on an audio track). The left + lists the six; Shift + Step 7 on a MIDI effect
  or on that + gives the list with REPLACE, LOAD/SAVE PRESET, COPY, PASTE and (MONITOR) CLEAR. Mute + press switches
  one off, Delete + press takes it out, Shift + the wheel moves it among the MIDI effects ("Transpose, MIDI effect 1
  of 2"). Each kind has its own box on the belt (a screen with a note, a note and an arrow up, steps with one left
  out, a die, two notes the first cut short, a chord). Its values are a page of knobs as an effect's. MONITOR, at
  the chain and on its front, draws the notes sounding large with each one's velocity as a bar under it, up to
  four side by side; nothing sounding, the last one greyed; none yet, its box. It does not speak each note; the
  page's words (the wheel touched, the track pressed) say "MIDI effect 2 of 2, Monitor. Last note, C1, velocity 96".
- The plan's clock was 96 ticks a quarter; seq.c counts 4608 (corrected in the plan). The plan's 1.1.2 (data beside
  the values) is left for group 2, its first user, the arp. The plan's one + that asks which kind is two + boxes on
  the Move, one each side of the sound, so nothing needs asking.
- The Move scripts that walk from the sound to SEQ by count go one step further (tests/chosen.txt, devpage.txt,
  seqs.txt).

Checked: tools/mfxtest.c (new, `make mfx-test`, in the check: each device's notes out through MIDI out, pairs and
counts, unknown ends, locks, chance, power, move, swap, undo, store and read back, presets), tools/cmdtest.c (the
six MIDI_FX forms), tests/midifx140.txt (on the Move: the left + lists them, TRANSPOSE then MONITOR added, the
place spoken, a pad shown large on MONITOR with its velocity, a knob on TRANSPOSE, Delete and undo, Mute), web
tests, all 20 suites and the Move scripts. By hand in the browser, silent: each of the six added from the + and from
the browser, dragged in its picture, moved, switched off, swapped and deleted; MONITOR's large view with notes from
the pads and the clip, CLEAR, HOLD; TRANSPOSE saved as a preset at +6, swapped away, and loaded back from PRESETS at
+6; with Record on and BEAT A playing, a drag on TRANSPOSE recorded as locks on the steps that played, its own value
back after. That last needed a fix found here: the page's list of what a turn may record (`LOCKDV`, and
`mapOfDv`) left the MIDI effects out, so it said "SEMIS IS NOT A VALUE A STEP CAN LOCK" though the engine locks it.

fd-bench on the Move (`--devices`, its device table now times the MIDI effects too: four of a kind before a SUB
holding four notes, HARMONIZE with its intervals OFF so the synth's extra notes are not counted): all six 0.00 us a
block, under the noise of the measure; class none, as registered. On this machine CHANCE 0.04 us at most.

Not done: the arp and the rest of group 2; the clock of its own when stopped; 1.1.2's data block; Shift + Step 11
(DESIGN.md 7.6) for an arp or Repeat. A MIDI effect's values cannot yet be given to a modulator, macro, random or
the expression mapper (group 3). In the page a MIDI effect dropped from the browser goes to the end, not to where
it is dropped. Not tried on the unit by hand.

## 141. The zone, read a second time

Asked for: the owner, "do initial review and keep building all the groups". A second reader went over 140's MIDI
effect zone before group 2 leaned on it. What it found, each fixed in core/midifx.c and core/seq.c and each with a
check in tools/mfxtest.c:

- The first MIDI effect added while a note sounded on a track whose notes also play another left that note
  stuck: its end went into the new zone, which did not know it. Every note now passes `fin` at the far end, even
  with no MIDI effect on, so the zone knows every note sounding; an end it does not know is dropped.
- Undo of a change to the zone (add, take out, move, swap) did not hush the track: `cmd.c` now calls `q_hush` when
  a chain was undone.
- A pitched kit pad's release never ended its note (`g_pitched`: such a release goes straight to `d_note_off`).
- A slide left the zone holding the slid note's old record (`z_slid` clears it).
- Two sources reaching one pitch shared its targets, so the first end ended the other's note: the far end keeps
  the union of targets for each pitch and a count, and ends a pitch when its last maker ends.
- The same pitch made twice at a later place merged into one pair: pairs count (`n`), each event has a serial
  (`ev`) so one note is never counted twice, and a device's restart happens only where the note enters.
- A place whose kind changed kept the old kind's state; `z_reset` was never called. The state is reset when the
  kind changes, and `z_reset` runs when a project is opened or a new one made.
- A track receiving another's notes sent a stray MIDI end (`q_deliver` sends MIDI out only for its own).

tools/routetest.c's flood check counted every note-on and off; with one key one note it now checks the property
(no more ons than keys, every on ended, the rest dropped). All checks pass.

## 142. The arp and the other MIDI effects (devices group 2)

Asked for: group 2 of docs/DEVICES-PLAN.md from the approved pictures 01, 02 and 04: ARP with its two patterns and
large view (2.1), REPEAT (2.2), CHORD (2.3), RANDOM NOTE and SELECT (2.5), the data beside the values (1.1.2), and
Shift + Step 11 for an arp or Repeat (DESIGN.md 7.6). Where the plan could not be done as written, or a choice was
made, it now says so in place, marked *Changed in group 2*.

- **Data beside the values** (1.1.2): each MIDI effect place keeps 256 numbers (`mblob`); a type says how many it
  uses (the arp 32: sixteen mod steps, sixteen transpose steps; CHORD 6, CUSTOM's offsets). Command `DEV_BLOB`
  (102) writes one, a step of undo at the start of a gesture. The file stores it under the device as `"blob"`;
  presets, copy, move, swap and undo carry it.
- **The clock for MIDI effects**: each device that plays by itself has a tick (`z_tick`, every 32 frames after
  the sequencer has fired), on the transport's grid when it runs and on a clock of its own when it is stopped, so
  an arp plays from the pads with the transport stopped. Notes a device plays itself are marked `ZIN_SELF` and end
  through the zone like any other.
- **ARP** (core/midifx.c `ar_*`): the OMX-27 arp's seventeen patterns, OCTAVES and OCT DIST, RATE, GATE, SWING,
  RESET, QUANT, VELOCITY, the modes ON, 1-SHOT, ONCE and HOLD, and the two patterns (mod: PLAY, REST, TIE, REPEAT,
  an octave down or up, POWER, CHORD, NOTE 1 to 6; transpose: -48 to +48), each with its own length.
- **REPEAT** (`rp_*`): each held note struck at its own clock, at a rate of the arp's list or in Hz, REPEATS times
  in ONCE and 1-SHOT, on and on in ON and HOLD; velocity and rate fades from START to END.
- **CHORD** (`cd_*`): the firmware's 37 chords with its BALANCE table, CUSTOM from the data; INTERVAL's thirds
  stacked from the note's degree in a scale, with voicings, quartal, up-down, spread, rotate and transpose.
- **RANDOM NOTE** (`rn_*`): a note moved by chance within its ranges, held back (DELAY) and held longer
  (LENGTH); it plays what it makes itself. **SELECT** (`se_*`): each note down one of the next COUNT MIDI effects,
  in turn or by chance, then past them all.
- **What each is doing** reaches the page and the Move through `z_view` (32 bytes a place; `w_zview`, and the
  telemetry after MONITOR's lists): the arp's step in each pattern, the keys it holds and their order; REPEAT's
  strikes; CHORD's last chord; RANDOM NOTE's notes sounding; SELECT's lane.
- **The page** (web/js/main.js): ARP's panel from 01 (the pattern as the path its notes take, dragged across for
  another; ON, 1-SHOT, ONCE, HOLD; RESET, QUANT, VELOCITY; the mod row's glyphs, clicked for a list of the kinds;
  the transpose bars, dragged; each length; the PLAY knobs) and its large view from 02 (both patterns at full
  width, the keys held numbered in the order they play, fitted to the height there is). REPEAT's strikes as bars,
  CHORD's keys with the chord on C (BASIC) or the last chord (INTERVAL), RANDOM NOTE's cloud, SELECT's lanes, from
  01 and 04. Each has its help in the Info box. `w_mblob` sends DEV_BLOB.
- **The Move** (core/ctl.c, leds.c, ui.c): the ARP has a front item: its sixteen mod steps on the step buttons,
  each lit by its kind (pink a note, blue a note transposed, dim a rest, grey a tie, amber the rest, green the one
  playing, dark past the length). Hold a step: the wheel is its kind ("Step 3, tie"), knob 1 its semitones, one
  every three clicks ("Step 3, tie, up 7"); one hold is one step of undo. The screen draws the keys the arp is
  walking as a path, or its pattern's name with its box when no key is held, and its sixteen steps along the
  bottom; a step held fills it with that step's kind and semitones. Shift + Step 11 switches the track's first ARP
  or REPEAT on and off and is lit while it is on. The five have boxes of their own on the belt.

Checked: tools/mfxtest.c (the arp's patterns over two passes, rate, VELOCITY FIRST, ON stopping, REST with a
transpose, HOLD and a new set, ONCE, UP DOWN; the data stored and read back, carried by a preset, undone, refused
on a device without data; REPEAT ON, ONCE and FADE VEL; CHORD major, m7, balance 0, CUSTOM, INTERVAL; RANDOM NOTE's
octave and delay; SELECT's lanes), tools/cmdtest.c (DEV_BLOB), all suites, web/test.mjs and the page engine tests.
By hand in the browser, silent: each of the five added from the browser, the arp's mod step set from its list and
a transpose bar dragged, the arp run from a clip with its step lit, its large view opened, CHORD switched to
INTERVAL showing the chord the clip made, RANDOM NOTE's box following its ranges.

fd-bench on the Move (`--devices`, 10 s; CHORD timed with BALANCE 0 so the synth's extra notes are not counted), in
µs for one device and its share of a 2902 µs block: MONITOR 0.72 (0.02%), TRANSPOSE 1.25 (0.04%), REPEAT 4.90 (0.17%),
CHORD 0.93 (0.03%), RANDOM NOTE 3.19 (0.11%), SELECT 1.01 (0.03%), ARP 0.00. Each is timed as four of a kind before
the sub synth's four notes, less the four notes alone, so the figure is mostly the synth's notes each makes: four
arps in a row play one note at a time where the chord plays four, so ARP is under nothing; REPEAT's and RANDOM
NOTE's are the strikes and octaves they add. None is near a cost of its own.

A second reader went over the group before it went on the unit. What it found, each fixed, most with a check in
tools/mfxtest.c:

- A slide left notes hanging where the voice did not slide: MIDI out, the tracks a track's notes go to, a sampler's
  voice, and a slide onto a pitch another note held. The far end now counts every note-on, a slid-from note ends
  after the new one begins (`z_slid`, in turn, through the zone), and a slide onto a pitch sounding is one more
  maker of it, not a second beginning. Checks: a slide out as MIDI, through RANDOM NOTE, from a chord to one that
  shares a note.
- ARP RATE turned while it ran burst or stalled: its steps were counted from where it began. They now count again
  from the step to come.
- The notes a device plays by itself (an arp, a repeat, a note held back) in a SELECT's lane went on into the next
  lane: they now go on past the SELECT's lanes like the notes it was given.
- An arp turned from HOLD to ON (or ONCE) with no key down played on for ever: it stops at its next step, and a
  mode or pattern turned to makes its list again from the keys it now reads.
- What a step locks on a MIDI effect lasted only the note's beginning: its end and the device's own clock read the
  unlocked values. The zone keeps the last note's clip and step for both.
- SELECT's turn wrapped at 64 notes, playing one lane twice when COUNT did not divide 64; it is counted within its
  lanes.
- A preset with no patterns put into an arp kept the old ones; it now has a new arp's.
- On the Move, a step let go while a list was open stayed held for the arp front, and a clip's held step counted as
  the arp's: the front keeps its own held steps (`arp_down`), and a release always counts.
- The telemetry's size check left out the MIDI effects' views (not reachable: the buffer is larger).

tests/arp142.txt drives the arp front on the simulated Move: an ARP added from the left +, its front, a step held and
turned to a tie and up one, its lights, one hold one undo step, Shift + Step 11 off and on, a pad played into it.

Not done: the five's values cannot yet be given to a modulator, macro or the expression mapper (group 3). The
page's mod cells are chosen from a list, not dragged through. Installed on the unit and started; not played there by
hand.

## 143. Modulators (devices group 3)

Asked for: group 3 of docs/DEVICES-PLAN.md (1.2 to 1.2.2), from the approved pictures 09, 10 and 12: eight
modulator slots on a track, LFO, RANDOM and ENVELOPE, the side bar's MODULATORS tab, and mapping on the Move. Where
the plan could not be done as written, or a choice was made, it now says so in place, marked *Changed in group 3*.

- **The slots** (core/core.h, model.c): each track has eight (`mod`, `modp`, `id_mod`, `modoff`), packed from the
  top. Command `MOD` (103) adds, replaces, removes, moves and switches one off; each but the last is a step of
  undo, which brings back the modulator with what it moved. The file stores them as devices of role `"mod"`; a
  modulator's preset loads into its slot or after the others, on any track.
- **Mapping** (layer `ML_MOD`): a mapping names its modulator by slot, and a value may have up to four. A modulator
  reaches the instrument, a kit's pads and their routing, the effects, the MIDI effects, the mix and any modulator
  below it; never the sequencer, never itself, never an audio track's player. Slots moved, added or removed carry
  their mappings, and what each modulator was doing (its phase, its stage). FD_NMAP is now 128.
- **The three** (core/modz.c, in the audio thread every 32 frames, only on a track with a mapping on): LFO
  (seven shapes, BEND, PHASE, FADE IN, RETRIGGER free, by note or by bar, Hz or on the clock); RANDOM (STEP, GLIDE,
  DRIFT, a new value each NOTE; SMOOTH, SPREAD, a SEED that repeats from Play); ENVELOPE (ADSR, AHR, ADHSR, CURVE,
  VEL, each note, LEGATO, or LOOP; HOLD at its top is HELD). Each has DEPTH and POLARITY.
- **Where the values move**: a synth's values once a block; a sampler's and a drum's at the note's start and each
  block; the effects, the MIDI effects (at each note) and the mix each block. A value moved is what its knob says
  plus the depth times the modulator, kept within its range.
- **What each is doing** reaches the page and the Move (`mods_view`, four bytes a slot after the zone's view in the
  telemetry): the number now, an envelope's stage and level, an LFO's phase.
- **The page**: the side bar's third tab, MODULATORS, on an instrument (pictures 09, 10, 12): the eight slots down
  the left, a + to add one, right-click for MAP, SWITCH OFF, REPLACE, MOVE, REMOVE; beside them the chosen one's
  picture (the LFO's wave with a dot, RANDOM's line scrolling, the ENVELOPE's corners to drag with a dot), its
  shapes, knobs and values, MAP, and what it moves with how far (click switches one off, right-click takes it
  away). Any knob's right-click has MODULATE WITH, which lists the track's modulators.
- **The Move**: the modulators ride the belt past MIX, then a +. The + lists the three; a press on one goes into
  its pages; Copy, Mute and Delete with a press copy, switch off and remove it; Shift and a press opens its list:
  MAP, MAPPINGS, REPLACE, SWITCH OFF, REMOVE, COPY, PASTE. MAP ("Mapping LFO 1. Go to a device and turn a
  knob ..."): the wheel walks the devices and the mapping stays, each knob is how far its value follows ("LFO 1 to
  Track Level, 6 percent"), a press of the wheel is the next modulator, Back ends it. MAPPINGS lists what it moves,
  name small and how far large; knob 1 the depth, a press off and on, Delete and a press takes one away. At the
  chain the screen shows the modulator's shape and where it is now, and says which it is and how much it moves.

Checked: tools/modtest.c (new: slots and their limit; the LFO's range, polarity, depth, the clock, square, off,
retrigger; a fader following it through silence; a synth's cutoff, an effect's value, the sequencer refused;
modulator to modulator, moved, removed, undone, four to a value; ADSR, AHR, a note let go as soon as struck under
ADHSR HELD, LEGATO, LOOP, VEL; RANDOM's steps, spread, seed and NOTE; the file and a preset; undo and a kit loaded
keeping the right mappings), tools/cmdtest.c (MOD), tests/mods143.txt (the belt's +, adding, the list, MAP walking
to MIX and setting a depth, MAPPINGS, off, taken away, removed, undone), all suites, the page's tests. By hand in
the browser, silent: the tab opened, an LFO, a RANDOM and an ENVELOPE added, MAP and a drag on PAN, the dot running
with the transport, MODULATE WITH on LEVEL, the three pictures.

fd-bench on the Move (`--devices`, 10 s; eight of a kind on the sub synth's track, each moving the next one's depth
and the last the cutoff), in µs for one modulator and its share of a 2902 µs block: LFO 0.66 (0.02%), RANDOM 0.13
(0.00%), ENVELOPE 1.34 (0.05%).

A second reader went over the group before it went on the unit. What it found, each fixed, most with a check:
- Undoing any change of the chain put back every mapping as it was then, losing a random source's or a macro's
  mapping made since. Now only the modulators' mappings go back, and only when the step changed the modulators.
- Loading a kit or a synth chain dropped what the modulators moved on the mix and the MIDI effects; a kit's text
  carried modulator mappings to tracks without modulators. Now a kit's or a chain's text holds none, and a load
  keeps those on the devices that stay.
- ADHSR with HOLD at its top stayed at its sustain after a note let go in the same moment it was struck.
- An audio track's player took a modulator that did nothing; now refused, in the engine and the page.
- The Move's MAPPINGS rows could point at another mapping after the page changed them; rows are worked out afresh
  each time. Its words now say which pad, effect or modulator a value is of; HOLD's top reads HELD.
- After a move or a removal: the page's mapping follows the modulator moved, the page's choice and the Move's source
  and wheel follow the one removed; each modulator's running state moves with its slot.

On the Move: backed up to BackupSets/feverdream-move-20261205-before-143, installed, running.

## 144. Macros on every track, and racks (devices group 4)

Asked for: group 4 of docs/DEVICES-PLAN.md (1.3, "the track is the rack"): a kit's macros on every track, and rack
presets. Where the plan could not be done as written, or a choice was made, it now says so in place, marked
*Changed in group 4*.

- **Macros on every track** (core/model.c, cmd.c, store.c): `MACRO`, the macro layer (`ML_MAC`) and the file's
  `nmac`/`mac`/`macn` are open to synth, sampler and audio tracks; only an empty track has none. A macro reaches
  any smooth value of the track but its sequencer's: the instrument, a kit's pads and routing, the effects, the
  MIDI effects, the modulators and the mix.
- **The page**: the macro bar and its eight (to sixteen) knobs at the left of every track's instrument, as a
  kit's; the kit's bar keeps its pads' layers tab. Mapping, holding and the words say "track" where they said
  "kit".
- **The Move**: the sound's Shift + press list has MACROS and MACRO MAP on every track (Shift + Step 5 stays
  TEMPO); the macro screen says "Macros 1 to 8 of 8".
- **Racks** (core/store.c, cmd.c; web/js/library.js): a kit's chain and a synth's chain are racks: their text says
  `"rack":1` and holds the track's MIDI effects (with their data, the arp's patterns, a chord) and modulators,
  its macros, and every mapping by place (what 0 to 6: instrument or pad, routing, effect, layer, MIDI effect,
  modulator, mix; `FD_MAP_WHAT`). Loaded (KIT_LOAD or PRESET_LOAD with b = 1), all of it takes the place of the
  track's, as one step of undo; the modulators start afresh. A chain saved before loads as it did, and leaves the
  track's MIDI effects, modulators and macros with what they hold on the devices that stay. A device of a kind not
  installed here is left out, and the rest close up with their mappings.
- **Names**: SAVE CHAIN and LOAD CHAIN are SAVE RACK and LOAD RACK, on the Move and in the page; the page's browser
  has RACKS; the track header's right-click has SAVE AS A RACK and LOAD A RACK. The folders on the Move stay
  `chains/` and `synth-chains/`.

Checked: tools/modtest.c (new: a synth's rack onto another synth track brings its MIDI effect and its data,
modulators, macros and their mappings; undo takes it off whole; an older chain keeps the track's modulators, MIDI
effects and macro mappings; a kit's rack brings its modulator and what it moves on a pad), tools/smptest.c (a
synth has macros), the Move's tests for the longer sound list and the new words (devcopy, keeping, more99,
more100, chains138, synthchains139), all suites, the page's tests. By hand in the browser, silent: a synth's,
a sampler's, a kit's and an audio track's macro bar; a synth's macro mapped to PULSE W and turned (51 % put it at
62 %, between 50 and 73); SAVE AS A RACK from the track header, LOAD A RACK onto another synth track, undo.
Also tests/macros144.txt: a synth's macros opened from its Shift + press list, a knob turning one.

fd-bench on the Move (10 s; no new device in this group, so the scenes as a whole, with flush-to-zero): the demo
135 µs a block on average (7.4 %), everything 767 µs (30.8 %); a macro costs nothing until it is turned.

A second reader went over the group before it went on the unit. What it found, each fixed:
- A rack's MIDI effects lost their own data (the arp's patterns, a chord) in the engine, and the page's racks
  never wrote it; now both carry it, with a check.
- The page drew no macros on an audio track, which the engine and the Move allowed; now it does.
- Loading an older synth chain dropped the track's own macros' mappings on the mix, MIDI effects and modulators;
  now kept, with a check. Loading a kit alone no longer keeps the old macros' mappings on the effects, since the
  kit's macros take their place.
- A device of a kind not installed here left a gap among a rack's MIDI effects or modulators; now they close up,
  and the mappings by place follow (an effect's did not before either).
- The page's words for a refused macro mapping were the kit's.
Left as they are: loading a synth's rack onto an empty track is two steps of undo (the track's kind, then the
rack), as loading an instrument's preset there always was.


## 145. CHORALROOT, RAKE and GRIII (devices group 5)

Three MIDI effects that play notes of their own (docs/DEVICES-PLAN.md 2.4, 2.7, 2.8; what was done otherwise is
its *Changed in group 5* note). All three keep what they play themselves in a list with its end and what they
mean to play later in a queue (core/midifx.c, `pv_*`, `pq_*`), so every note they begin they also end: on the
key going up, at its length, on the transport stopping, on a reset.

- **CHORALROOT** (core/midifx.c `cr_*`): a note in is a root; the eight chord keys in its data (DIM, MIN, MAJ,
  SUS over 6, M7, MAJ7, 9) build the chord. VOICING, BASS, KEY (snapping roots to the scale; a root with no key
  plays the chord that belongs on it), STYLE, EXT, 6TH, SECRET (the three type pairs), and PERFORM: STRUM, SLOP,
  HARP one note after another, ARP and PATTERN on the clock at DIV with GATE, SWING, HOLD and RETRIG. Sixty-four
  chord pads in eight banks are in its data (keys, root, voicing). A note that fails CHANCE goes through alone.
- **RAKE** (`rk_*`): the held chord round a ring in STYLE's order over RANGE octaves (32 markers at most); a pick
  with momentum, slowed by FRICTION and swung by its LFO, sounds each marker it crosses as hard as it goes; WALL
  turns it back, CHIMES and WIND hang each marker as a pendulum that sounds when two meet; QUANTIZE pulls each
  note toward the grid by AMOUNT; LATCH keeps the chord. The hand pushes it through its data (a count, how much,
  whether the push sets the speed or adds to it, a stop count); those four numbers make no step of undo
  (core/cmd.c), and a count that goes back (by undo) is no push.
- **GRIII** (`gr_*`), the Euclid engine alone: four voices, each a ring of LENGTH steps with its density's share
  hit, turned by ROTATE, at RATE times the sixteenths; CHAOS, HUMANIZE, SWING, FILL, DROP (its five stages) and
  SCENE (toward a kept B). It plays with the transport; notes that come in go through.
- **The page** (web/js/main.js): each a panel after the mockup (CHORALROOT's three parts, RAKE's ring dragged to
  spin, GRIII's four rings), each a large view, and a help text in the Info box.
- **The Move**: CHORALROOT's front is its chord keys on steps 1 to 8 with the chord's name large and spoken;
  RAKE's front makes the wheel the pick and a press stops it, the ring on the screen; GRIII's front shows the
  chosen voice's steps and ring, the wheel choosing the voice and a press muting it. Each has its icon.

Checked: tools/mfxtest.c (new: CHORALROOT's major, minor seventh, VOICING, BASS, KEY with no key and a root
outside the scale, SECRET's augmented, CHANCE, STRUM, ARP; RAKE silent until pushed, a push sounding what it
crosses, a stop ending all; GRIII silent while stopped, 8, 5 and 11 hits in a bar, DROP's stages), tests/
perform145.txt (CHORALROOT's keys on the steps with their lights, spoken, and undone; RAKE spun with the wheel and
stopped; GRIII's voice and mute; their screens looked at), web/test.mjs (the three added with their data; a chord
key is a step of undo, a push of RAKE's is not), all suites. By hand in the browser, silent: the three panels and
large views, RAKE dragged and spinning, GRIII's playhead going round with the transport, CHORALROOT's keys,
modes and pads.

fd-bench on the Move (`--devices`, 10 s, with flush-to-zero; four of a kind before the sub synth's four notes, less
the notes alone), in µs for one device and its share of a 2902 µs block: CHORALROOT 0.97 (0.03%), RAKE 0.00 (it
plays nothing until pushed), GRIII 6.08 (0.21%). GRIII's figure is mostly the synth's notes it plays itself, as
REPEAT's 5.63 is; both stay registered at class none, as group 2 left REPEAT.

A second reader went over the group before it went on the unit. What it found, each fixed, with a check that fails
on the code as it was (the engine's in tools/mfxtest.c; the Move's in tests/perform145.txt):
- RAKE's UP DOWN and DOWN UP orders wrote past the end of their list with many keys over four octaves (sixteen
  keys, RANGE 4: 94 places in room for 64). Now bounded; AddressSanitizer found it on the old code.
- RAKE's and GRIII's fronts kept the wheel for themselves, so there was no way to their pages by the wheel, and
  it came before a held step's length and the loop's. Now the wheel is theirs only without Shift, and only after
  those; Shift and the wheel turns their pages, as the spoken description says.
- GRIII counted its steps by number, so after a change of RATE from fast to slow a voice waited for its count to
  catch up (eight bars from 1/128 to 1/16). Now it keeps the time of its last step.
- CHORALROOT's ARP with HOLD played on for ever once HOLD was let go with no key down. Now it ends.
- CHORALROOT's STRUM, SLOP and HARP with UP DOWN played up and down in one strum. Now each strum goes one way, the
  next the other: UP DOWN up first, DOWN UP down first.
- A chord key held with LOCK off and let go after leaving CHORALROOT's front stayed down. Now it comes up on the
  CHORALROOT it was pressed on, wherever the Move is.
- Smaller: a BASS that an ARP's step lands on was ended at the step's length although the root was still down
  (now it stays held); RAKE took a seventeenth key into its chord but not into what it held, so letting go left
  it on the ring (now not taken); GRIII's large view and the Move's screen took its "just struck" flags from each
  other (now each stroke shows for a step to every reader).
Left as they are: a RAKE push marks the track as changed (it is saved with it, as a knob's turn is); a push undone
and redone is not played again.

## 146. Groups 1 and 2, read again by the lead

The lead session read devices groups 1 and 2 (140, 142) again and sent eight findings at the owner's word. Each is
fixed. Where the engine was wrong the check fails on the code as it was and passes now (tools/mfxtest.c, web/
test.mjs, tests/arp142.txt); what is only drawn in the page was looked at in the browser, silent, after the fix (the
fault as the lead found it), since the page's drawing has no tests of its own.

- **REPEAT went on for ever** when its MODE went from HOLD to ON or ONCE with no key down: ON and ONCE stop strikes
  when the key goes up, and no key went up. Now each tick stops what ON or ONCE would have stopped by then: in ON
  every strike whose key is not down, in ONCE all of them once no key is (core/midifx.c `rp_tick`). Checks: HOLD
  to ON and HOLD to ONCE, each with no key down, strike no more.
- **ARP's HI-UP and HI-UP DOWN** walked from the bottom up after each top note (B C B E B G); the plan has them from
  the top down (B G B E B C, and B G B E B C B E). Now as the plan has them; LOW-UP is unchanged (C E C G C B). With
  no firmware to listen to in this checkout, the plan decides; it is a question for the owner in the final report.
- **ARP's CHORD and PWR CHORD steps** went up an octave each pass whatever OCT DIST said; every other step goes up by
  OCT DIST. Now they do too, as the plan's rule has it (the pitch is the key, the transpose step and the pass times
  OCT DIST). The same owner question goes with it. Checks: a mod pattern of CHORD steps, then of PWR CHORD steps,
  two passes at OCT DIST 7: 67 and 71 on the second pass, never 72 and 76.
- **Cut labels**: RANDOM NOTE's LENGTH and CHANCE showed as LENGT and CHANC, REPEAT's V START and R START as V STAR
  and R STAR. Their cells are wider now (RANDOM NOTE 36 dots, REPEAT 42; the panels 150 and 176 wide), REPEAT's
  buttons and knobs spread to match. Seen whole in the browser.
- **The lit choice** of SCALE (TRACK, OWN), MONITOR (NOTES, ALL), CHORD (BASIC, INTERVAL) and SELECT (RND, UP, DOWN)
  was in the track's colour; a MIDI effect's own colour is pink. `choice()` takes the colour now, and those four
  give theirs. Seen in the browser.
- **MIDI_FX's words** in core/cmd.def named kinds 1 to 6; now all fourteen. Check: each kind's number and name is in
  them (the old words lack "7 ARP").
- **A device's fold** was kept by its place alone, so folding the first MIDI effect on one track folded the first on
  every track. Now it is kept by track and place (the master's apart), and moving a device carries its fold within
  its track. Seen in the browser: track 2's SCALE folded, track 3's CHORD at the same place open, track 2's still
  folded on going back.
- **tests/arp142.txt's last shot** caught the "ARP ON" message rather than the arp playing. It waits for the message
  to go now, and says so: `expect toast=-/-` fails on the wait it had.
- **The page's song place** (the lead's cheap extra): after Play it did not start at 1.1.1, since the engine sent the
  clock's place and the clock runs on while stopped. Now it counts from where Play began (core/view.c). Check in
  web/test.mjs: after a stop of more than half a bar, Play reads 1.1.1, and a bar on 2.1 (it read 1.3.2 and 2.3).

Noted and left, as the lead said: `z_slid` does what `z_off` does and `quiet` is never set; the arp and REPEAT step
on 32-frame chunks.

## 147. Devices group 6: ZONES, the multisampler built by hand

docs/DEVICES-PLAN.md 4. ZONES is an instrument of its own (EN_ZONES, DT_ZONES, panel "zones") that plays through
MULTI's voices (core/multi.c) and reads its sounds as MULTI reads an instrument's.

**Where the zones are kept.** In the track, beside its 64 places: `nzone`, `zsel`, `zone[64][ZF_N]` and
`zgrp[8][ZG_N]`. Zone n's sound is named in the track's place n (as a kit's pad's is), so the sample rule holds
unchanged: a zone points at its source. A project keeps them in the instrument's entry (`"zones"`, `"groups"`,
`"zsel"`, core/store.c); a copied track and undo keep them with the track. Presets and racks do not yet.

**One command, ZONE** (core/cmd.def 104): 0 a zone's number set (a range's other end goes with it rather than pass
it, so LOW never stands above HIGH), 1 a zone added with a sound, 2 one taken out, 3 a group's setting, 4 one
copied, 5 one chosen (no step of undo), 6 the track's MULTI opened as ZONES (its first 64 regions). Every op but 5
is a step of undo; 0 and 3 not again within one gesture.

**How it plays.** The zones become SFZ text, one region each, with `fd_zone=n`; only a change of the sounds reads it
again (a mark over the zones' paths). Every other number of a zone is read at each note from the project, so a
change is heard at the next note with nothing read. Each group chooses among the zones that fit by its TRIGGER:
STACK all; VELOCITY the one whose range holds the note, XFADE blending neighbours at their inner edges; ROUND ROBIN
in turn; RANDOM never the same twice running; CYCLE in turn, from the first again on each bar of the clock. A zone
ON RELEASE plays when the key comes up, quieter the longer it was held (RELEASE FADE, a straight fall). Its own
values: MULTI's eight with DECAY, SUSTAIN, FILTER ENV (the level's envelope moving the cutoff, ±6 octaves), GLIDE
(from the last note), and an LFO with RATE, PITCH (±2 semitones) and FILTER (±3 octaves). Sounds are read whole up to
6 seconds; a loop ending past that is dropped and the sound plays once through.

**The page.** A panel with the zones' map (blocks as wide as their keys, as tall as their velocities, coloured by
group), the chosen zone's line and eight knobs; the large view with the map at full width (block edges dragged for
ranges, the middle dragged to move), group tabs with TRIGGER, XFADE and REL FADE, the chosen zone's wave with START,
END and loop points as numbers, and the seven knobs the panel lacks. Right-click a zone: SET ROOT FROM THE KEY, ON
RELEASE / ON PRESS, LOOP, INTO GROUP n, DUPLICATE, REMOVE; right-click the map: ADD A SAMPLE, SPREAD EVENLY (roots
kept), ONE ZONE A KEY, VELOCITY LAYERS FROM THE CHOSEN. Sounds dropped from the browser land on the key under the
pointer, or by a note name or key number their name ends in. Files from the computer are kept in the browser
(`page:NAME`) when the page's own engine plays; with the Move's or the host's engine they are refused with words
saying to copy them to MY SAMPLES first. The chosen zone follows the one that last sounded. A MULTI's menu has OPEN AS
ZONES.

**The Move.** ZONES' pages are SOUND, FILTER, ENVELOPE, then ZONE (the chosen zone's LOW KEY, HIGH KEY, ROOT, TUNE,
LEVEL, VEL LOW, VEL HIGH, PAN) and PLAY (its GROUP, PLAYS on press or release, LOOP, and its group's TRIGGER, XFADE,
REL FADE). These are no device's values: their knobs' target is DV_ZONE, each turn begun is a step of undo, and no
step can lock them. Keys are shown and said by name (C4); LEVEL in decibels (a new unit, U_DBV, as U_DB is a gain).
The front item draws the zones as blocks over the octaves they cover, the chosen one filled and a sounding one
ringed, and its sound's name under it; touched, it says how many zones there are and the chosen one's sound, keys
and root. A press opens the sound browser (at the places: a starter sound lives in the program and cannot be a zone,
and pressing one says so); a press there adds the sound as a zone on the key its name ends in, else past the highest
zone. Shift + press on the front: ADD SOUND and REMOVE ZONE before the synth's rows; Delete + press takes the chosen
zone out. The chosen zone follows a zone that a pad pressed by hand made sound (MULTI counts each start, so the same
zone again is seen), not the clock's notes, so a knob turned while a clip plays stays on its zone. A sound that
cannot be found is said once its reading is done; a reading that finds them all says nothing.

**Checks.** tools/multitest.c: fourteen for ZONES (silent with no zones; a zone at its root; outside its keys; ROOT
changed with nothing read again; LEVEL in decibels; ROUND ROBIN, STACK, RANDOM; VELOCITY with XFADE; a release
zone and RELEASE FADE; GLIDE; saved and read back; removed and undone; a MULTI opened as ZONES plays). tools/
cmdtest.c's session has ZONE lines. web/test.mjs: zones added, set, grouped, kept. tests/zones147.txt on the Move:
the instrument put on, the front with none, a starter sound refused, two sounds added from the user library with
their keys, a pad sounding one and a pad with none, HIGH and LOW moved together, undo, LEVEL in decibels, the chosen
zone following the hand, TRIGGER, the sheet's rows, remove, undo, Delete + press.

**The second reader** found these; each is fixed, the sound and data ones with a check that fails on the code as it
was (tools/multitest.c, tests/zones147.txt):

- **A zone ON RELEASE with LOOP on never stopped**: no key is held to end it. A release zone now plays once through
  whatever LOOP says. Check: 2.5 s after a tap it is silent.
- **LOOP did nothing with a new zone's loop points** (the whole sound): the voice reached the sound's end, and
  stopped, a frame before the loop would have wrapped. The loop now ends a frame before the end. Check: held, it
  sounds on past the sound's length, and stops when let go.
- **Presets, racks and COPY / PASTE lost every zone.** A ZONES preset's text now has its zones and groups beside the
  device (as an ELASTICAT's pool is), and loading one brings them, in one step of undo. Check: a preset of the
  track loaded on another synth track has the same zones, sounds and groups.
- **OPEN AS ZONES named sounds the engine could not open**: a library may name a file in other capitals or folders
  up, which MULTI finds and ZONES did not look for. On the Move a zone now names the file MULTI found. In the page,
  an instrument kept in the browser names its zones' sounds under itself (`page:X.sfz/…`), where the page finds them.
- **The key from a sound's name** differed: "hat_b3" was B3 in the page and no key on the Move (the `b` read as a
  flat). The Move now tries the letter without the flat too; eleven names give the same key in both.
- **In the page the chosen zone followed the clock's notes**, and choosing could take the gesture's step of undo.
  The page now counts zone starts as the Move does (the view's fifth number) and follows only within 300 ms of a note
  played by hand; choosing a zone is no edit to a gesture.
- **Taking out a zone below the chosen one** chose the next. The same zone stays chosen now. Check.
- **START, END and the loop points were saved to four figures**, up to 13 frames off on a 6 s sound; seven now. Check.
- Smaller: a ZONES sheet filled its list exactly (room for sixteen rows now); ADD SOUND shows the cursor of a list
  that opens; MACRO MAP on a zone's knob says a zone's numbers cannot follow a source; with no zones, a ZONE or PLAY
  knob says so when touched or turned (Move test); a refused REMOVE leaves no step of undo waiting.

Left, and said: the Move has no OPEN AS ZONES or DUPLICATE (the page has both); a page that plays on the Move's
engine does not follow the Move's zone starts (its view has no ZONES numbers); each sound is kept whole up to 6 s,
so 64 long stereo zones hold about 68 MB on one track.

## 148. Devices group 7: JUNE, the six-voice DCO synth

docs/DEVICES-PLAN.md 5.1. JUNE is an instrument of the engine's own (EN_JUNE, DT_JUNE 29, panel "june"), written to
the device interface (core/device.h) in core/june.c: one block of state with six voices, the LFO they share, the
high-pass after them and the chorus. Its thirty values are core/june.h's `JU_*`, with their ranges there too, so the
engine, its description (core/devices.c) and its presets read the same figures.

**A voice.** A saw and a pulse from one phase, so they stay locked; a square an octave down that flips at each turn of
that phase; noise. Each jump is smoothed (polyBLEP), the sub's too. Then a four-pole ladder: four one-poles with the
feedback around them solved for each frame, and the drive into it bent (a cheap tanh) so that at the top of RES it
sings by itself without running away; a breath of noise (-100 dB) is always there for it to sing from. One envelope
moves the filter and the level; VCA BY GATE takes the level from the key instead (a 1 ms edge). Each voice has a
small difference of its own: its tuning (up to 3.4 cents), its cutoff (up to 0.017 octave), its envelope's speed (up
to 7 %), where its wave starts.

**The six.** POLY 1: a voice at rest (the one that has rested longest), else the oldest let go, else the oldest; PORTA
slides from what that voice played last. POLY 2: every release still sounding is cut short (about 20 ms) at the next
key, voices are taken in turn, and PORTA slides from the key struck last. UNISON: all six on the last key, the keys
held kept in order; letting the last go returns to one still held with no new attack. A slide (a step's SLIDE) moves
the newest held voice to the new key with no attack.

**One for all.** The LFO is a triangle shared by the six: DELAY begins again only from a key struck with none held,
lets nothing through for its first half and brings the LFO in over the second. The high-pass is one filter after the
voices (0 a shelf lifting the bass, 1 nothing, 2 and 3 high-passes from 240 and 720 Hz), then LEVEL (±12 dB, with a
gentle overdrive near its top), then the chorus: one line read at two places moving opposite ways, I slow, II a little
faster, I+II fast and shallow, with its own hiss while there is sound. A JUNE that has been silent a quarter of a
second does no work.

**The hand.** JUNE reads the pitch wheel, the mod wheel and pressure itself (`md_expr`, bound to its track as MULTI
and ELASTICAT are): BEND in semitones, BEND VCF up to ±4 octaves, MOD LFO the vibrato the mod wheel or pressure
brings, whichever is more. The Move sent no pressure until now: a pad's pressure is now the pressure of the track it
plays (the most of the pads held there), so JUNE's MOD LFO and every hand map's PRESSURE answer the pads.

**Presets.** Fifteen, made by ear, INIT first: INIT, JUNE PAD, BRASS, HOOVER, SUB BASS, PWM STRINGS, ORGAN, PLUCK,
LEAD, WHISTLE (the filter alone, singing), WIND (noise), CLAV, WARM KEYS, SWEEP PAD, UNISON BASS. In the page they are
in the browser by the engine's name, as every engine's are; on the Move they come after the person's own in LOAD, as
FM TONE's factory sounds do (the list is now any engine from JUNE on that has presets of its own).

**Words.** PORTA's bottom is OFF: a new flag, `PF_BOT`, a word for a continuous value's bottom as `PF_TOP` is for its
top, in the Move's words, the registry and the page's (`bot`). LEVEL is in decibels; the page had no words for that
unit (U_DBV, ZONES' zone level) and has now. The chorus's steps are OFF, I, II, I+II; ASSIGN's POLY 1, POLY 2, UNISON.

**The page.** A panel as the picture 09-june-lfo has it: DCO (the wave being made, saw and pulse and sub added, the
pulse's width moving with its LFO or envelope; PULSE and SAW as buttons, RANGE as 16' 8' 4', PWM, SUB, NOISE, LFO,
PWM BY), VCF (the curve, dragged for FREQ and RES; ENV, LFO, KEY, HPF 0 to 3), ENV (the envelope with its handles and
the newest voice on it; VCA ENV or GATE), LFO (RATE, DELAY, a dot going to and fro), CHORUS (I and II as two large
buttons: both on is I+II), PLAY (ASSIGN as three buttons; PORTA, BEND, BEND VCF, MOD LFO, VEL, LEVEL). Its words are in
the Info box. No large view: the panel is whole.

**The Move.** Pages DCO, FILTER, ENV, LFO, CHORUS, PLAY; no front item. The pictures come from each value's pictogram
as for every device: the DCO page draws JUNE's own sum of saw, pulse and sub, FILTER the curve, ENV the envelope.
Every value is spoken ("Range: 8'", "Portamento: off", "Assign: POLY 2", "Chorus: I+II").

**Checks.** tools/junetest.c (make june-test, in make check): thirty values each on a page once and fifteen presets;
the words; RANGE and SUB in tune; the pitch wheel by BEND, vibrato from the mod wheel and from pressure; LFO DELAY;
FREQ, and the filter singing alone and following the key; ATTACK, RELEASE, VCA GATE; the chorus's sides; HPF 3 and 0;
PORTA off and on; six voices at most, UNISON on one key and back, POLY 2 cutting and POLY 1 keeping a release; every
preset sounding a chord under full scale and falling silent; a step's lock; the project file. tests/june148.txt on
the Move: put on from the list, its pages, stepped values in six clicks, the words, a pad's pressure, LOAD with the
factory sounds after the person's own, a factory sound loaded.

**Measured** (fd-bench --devices on the Move, build/bench148.log): 11.5 µs a block for each note held, so about 92 µs,
3 % of a block, with all six voices sounding; the plan allows 12 %. Its class is light. (SUB 5.3, FM TONE 8.3, ELASTICAT
6.7 in the same run.)

**Left, and said:** the `.syx` import of the instrument's own patches (5.1's last item, the owner's to strike) is not
built: its bits are to be checked against a real dump first. The hold pedal is still the engine's gap for every
instrument (5.1).

**A second reader** went over the group before it went on the Move, and found six things, all mended:
- Six values the six voices share (LFO RATE and DELAY, HPF, LEVEL, CHORUS, HISS) could be locked on a step and shown
  locked, but the lock was not heard. Now they follow the newest note's lock, as the page and the Move show.
- A mapping on JUNE's last three values (BEND VCF, MOD LFO, VEL) was never applied: the note's mappings stopped at
  SUB's twenty-seven. Every engine from JUNE on now takes the wide path FM TONE and ELASTICAT take.
- The keys held were kept in order only while ASSIGN was UNISON, so turning ASSIGN while a key was held could leave
  all six droning on a key long let go. The order is now kept whatever ASSIGN is.
- WHISTLE was 79 cents flat; it is in tune.
- A slide with PORTA off jumped; it now bends in 60 ms, as SUB's does.
- Smaller: a pad's pressure is sent again when another hand (a keyboard, a recording) changed the track's pressure
  since; the tail no longer runs into numbers so small they cost time.
june-test has five checks more for these (twenty in all).

## 149. Devices group 8: QUARTET, four oscillators, semi-modular

docs/DEVICES-PLAN.md 5.2. QUARTET is an instrument of the engine's own (EN_QUARTET, DT_QUARTET 30, panel "quartet"),
written to the device interface (core/device.h) in core/quartet.c: one voice of four oscillators, a mixer, two
ladder filters, two envelopes, two LFOs, three attenuators, two amplifiers and a stereo delay, joined inside as the
plan's table says, and sixteen cables between its 23 outputs and 44 inputs (67 points). Its fifty values and the
cables' 48 are core/quartet.h's `QT_*`; its points are `QO_*` and `QI_*`, with their names, their spoken names and
their module beside them, so the engine, the Move and the page read the same words.

**A cable.** Each is three values: where from, where to (both choices by the points' names) and a depth from -100 to
+100 %. So a preset carries its patch, a step can lock a depth (QUARTET has 98 values: its locks go by `lockw`, as FM
TONE's do) and a project keeps it. A cable is read one frame late, every module's outputs as they were the frame
before, so any output can go to any input, a loop included, with nothing to put in order. Into a sound's input it
takes the place of what was joined there; into a control it is added to the knob. Full strength is an octave into a
pitch, five octaves into a cutoff, the speed doubled into LIN FM, the width from 5 to 95 % into PWM, two octaves
into a delay's time, four into an LFO's rate.

**Joined inside.** As 5.2 says: the keys' pitch into oscillator 1, passed on down the four (a cable into PITCH 2
takes 2, 3 and 4 off the key); each oscillator and LFO 1's noise on their mixer channels; the mixer into filter 1,
and into filter 2 as SERIES, PARALLEL or STEREO says; CUT 1 on to CUT 2; the filters into the two amplifiers, the amp
envelope on both CVs (SPLIT: the filter envelope on 1); the amplifiers into the delay, FB 1 on to FB 2; GATE into
both envelopes' TRIG. An attenuator with nothing in IN gives a steady level, with a cable in CV rings; with nothing
taken from ATT 1, it is added into ATT 2. TRIG with a cable is struck: a rise starts the envelope and its attack runs
to the top; END, high once it has run out, loops it when patched into its own TRIG.

**The sound.** Four oscillators, each TRIANGLE, SAW, SQUARE or NARROW, smoothed at their jumps (polyBLEP), with an
octave switch from 32' to 2', FINE on 2 to 4 (±7 semitones) and SYNC of each to the one before. MONO puts all four on
the last key; DUO 3 and 4 on the key before; PARA gives each new key the next oscillator, all four through the one
pair of filters and envelopes. GLIDE slides from where each was; a slide bends in 60 ms even with GLIDE off. The
mixer's levels drive the filters by their square, bent softly when pushed. The two ladders are JUNE's, one cutoff
for both and the second SPACING from it (±3 octaves). The delay: two sides, SPACING between their times, FEEDBACK
through a gentle low-pass, MIX, SYNC to a 32nd up to a bar; a time that moves glides there, as tape does. A QUARTET
with no cable rests three seconds after its amp envelope ends; with a cable it never rests (an END loop may be going).

**Presets.** Thirteen, INIT first, six of them patched: INIT, BIG UNISON, PARA STRINGS, DUO LEAD, SYNC SWEEP (the
filter envelope into PITCH 2), SERIES BASS, STEREO SPACE, RING BELL (two triangles ringing in ATT 1), LOOPING PULSE
(END into TRIG), PWM PAD (LFO 2 on all four widths), FM GROWL, S&H BURBLE, DRONE.

**The Move.** Pages OSC, TUNE, MIX, FILTER, ENVS, LFO, DELAY, ATTEN and PATCH. The wave knobs draw QUARTET's own four
waves (a new pictogram, `PIC_QWAVE`). On PATCH the knobs are cables 1 to 8's depths, and a press opens the sixteen as
a list (`OV_PATCH`): each row the cable's ends small and its depth large, knob 1 the depth, Delete and a press pulls
it out. A press on a cable opens FROM, the 23 outputs grouped by module (the module small, the point large; the first
row pulls the cable out), then TO, the 44 inputs the same way; Back goes back a list. Spoken: "Cable 1, filter
envelope to attenuator 1 in, 100 percent". Its factory sounds come after the person's own in LOAD.

**The page.** The front, as 5.2 lists it: the four oscillators (the wave drawn at its octave, a click for the next
wave, OCT, FINE, SYNC; GLIDE under oscillator 1), the mixer with MODE and LEVEL, the two filter curves with the
space between them (dragged for the cutoff and resonance), the two envelopes with their handles, LFO 1 with a dot
going round and LFO 2's rate, the delay, and PATCH: the cables in use, each dragged up or down for its depth. FLIP
turns it to its back: ten sections with their points, outputs' names on filled chips, cables hanging between them in
their colours (the stronger, the brighter), never below the panel. A cable is made by dragging from a point to one
of the other kind, pulled out by dragging its input end away, moved by dragging that end to another input; the
middle of a cable is dragged for its depth. EXPAND opens the back large, what is joined inside drawn dotted (gone
where a cable takes its place), the cables in use as a row of chips under it; narrower than one row needs, it folds
into two.

**Checks.** tools/quartettest.c (make quartet-test, in make check), sixteen at first (twenty with the second reading's): the device (98 values, each of the fifty
on a page once, 67 points); a cable's words; middle C, the octave switch and FINE; MONO, DUO and PARA with two keys;
CUTOFF and SPACING; PITCH passed down, cut by a cable into PITCH 2; a cable into a mixer input; LFO 2 silent until
patched; END into TRIG looping; ring modulation in an attenuator; a step's lock on a cable's depth (a value past 32)
heard; a slide with GLIDE off; sixteen cables fed back on themselves staying a sound; every preset sounding and falling
silent, the delay's tail too; the project file. tests/quartet149.txt on the Move: put on from the list, its pages, the
PATCH list, a cable made from FROM and TO, its depth by knob 1, pulled out by Delete, a factory sound loaded.

**Measured** (fd-bench --devices on the Move, build/bench149.log; QUARTET is timed whole, as the one voice it is, four
keys held in PARA, after the second reading's mending, build/bench149b.log): 88 µs a block with no cable, 126 µs (4.3 %
of a block) with all sixteen cables at audio rate,
feeding filters, FM, PWM, the delay and the attenuators. The plan allows 12 %: the Move holds sixteen, so the count
is kept. Its class is heavy, as measured. Most of it is the per-frame work every voice of four does whatever is
patched (four oscillators' pitches, two ladders' cutoffs, the delay's two times); a cable adds little.

**A second reading** (an agent of its own, reading the code against the plan and trying it with programs of its own)
found thirteen things, each now mended:
- A loop that fed itself (ATT 1 into its own IN, into AMP IN 1) grew until it was no number at all, and the guard
  against that missed an infinite one and came after the sample was heard. Now what comes into an input, and what
  an attenuator gives, is held within eight; the sound is bent softly so it is never louder than about four; a
  wrong number is caught before it is heard, and everything that moves is put back to rest. Checked.
- PARA from silence left oscillators 2 to 4 where they had been: from nothing, all four now start on the key, and a
  new key takes an oscillator whose key is let go before one still held. Checked.
- QUARTET rested three seconds after its amp envelope, cutting a long delay's tail. It now rests once what it makes
  has fallen away (and with a cable into a TRIG, an amplifier's CV or IN, or a delay's IN, it never does). Checked.
  So a patched QUARTET with nothing of those (PWM PAD) rests too, which the first build did not.
- PITCH fell to middle C when the key was let go. It is now the newest key as it glides and bends, kept after it
  is let go. Checked. A cable into PITCH n still takes the oscillators from n on off the key, as 5.2 says; SYNC
  SWEEP patches PITCH back in beside its envelope, so it follows the keys.
- A slide in PARA bent only if oscillators 1 and 4 moved: all four are looked at.
- A key started the envelopes again even when a cable into its TRIG drives them: it no longer does.
- DRONE's and FM GROWL's cables did nothing (an attenuator left at nothing; an output that went nowhere). Both
  patched again. DRONE now goes on sounding with no key, ATT 3 holding the amplifiers a little open: a drone.
- FB 1 passes on to side 2 only when FB 2 has no cable, as TIME does; a new delay starts at its time instead of
  sweeping up from nothing; at MIX nothing, with nothing patched into it, the delay is skipped.
- The page: the dotted joins in the large view follow FILT MODE and SPLIT; an input's cable picked up and dropped
  on an output is pulled out (a second cable into a used input is drawn from an output, as its tip says).
Four new checks (twenty in all): the loop held, PARA from silence, PITCH kept, the delay's tail.

## 150. Devices group 9: WAVES, two wavetable oscillators

docs/DEVICES-PLAN.md 5.3. WAVES is an instrument of the engine's own (EN_WAVES, DT_WAVES 31, panel "waves"), written
to the device interface in core/waves.c: six voices (see Measured), each two wavetable oscillators with UNISON up to five, a sub,
two filters in SERIES or PARALLEL, three envelopes, two LFOs and a matrix of eight rows. Its 89 values are
core/waves.h's `WV_*`: an oscillator's twelve from 0 (A) and 12 (B), the sub, the filters, routing, the envelopes,
the LFOs, MODE, GLIDE, LEVEL, VEL, TABLE CUT, then the matrix's 24. More than 32 values: its locks go by `lockw`.

**Tables.** Forty built in (BASIC, SINE TO SAW, PWM, the syncs, folds, FM ratios, VOWELS, FORMANT, harmonic series,
BELL, GLASS, COMB, PHASE DIST, the resonant ones, bit patterns, NOISE CYCLES, CHEBYSHEV ... RIPPLE), each 64 frames
made by code from a spectrum. A table is kept in ten copies, the first with 512 harmonics in 2048 samples and each
next with half as many (never fewer than 64 samples), whole numbers with one scale; a note reads the copy whose top
harmonic stays under half the sample rate, so it does not fold back. A built-in table is made the first time
anything names it: on the Move by the thread that loads sounds (`wv_serve`, from x_provide), in the page and the
tests at the next command (`wv_settle`). Made tables are never let go. The track's sixteen sounds are its other
sixteen tables (SOUND 1 to 16): each is cut as TABLE CUT says, FRAMES (frames of 2048, at most 256) or CYCLES (64
places, a cycle found at each by its period and fitted to a frame), on the same thread, and handed to the voice the
way ELASTICAT's sounds are (asked, made, swapped in, the old one put in the bin). A place holding the starter sound
is nothing. A project lists the sounds (store.c "sounds"), as ELASTICAT's do.

**A voice.** Each oscillator reads its table at POSITION between two frames, through a WARP (BEND, MIRROR, SYNC,
FOLD, PWM, FM from the other oscillator) by AMOUNT; OCT, SEMI, FINE; UNISON 1 to 5 spread by DETUNE in pitch and
SPREAD across the stereo; LEVEL, PAN. The sub (SINE, TRI, SQUARE, an octave or two down). Two filters (LOW, BAND,
HIGH, NOTCH as a state-variable filter, 12 or 24 dB, DRIVE; COMB as a delay line tuned by CUTOFF, its SLOPE the sign of
its feedback). ENV 1 is the level's; ENV 2, ENV 3, LFO 1 and LFO 2 (SINE, TRI, SAW, SQUARE, S&H; FREE or KEY), the
velocity, the key, the mod wheel, pressure and a random value per note go through the matrix to 18 targets (each
oscillator's position, amount, pitch and level, the pitch, the sub, both cutoffs and resonances, pan, level, the LFOs'
rates). The track's modulators move any value on top. POLY, MONO, LEGATO, GLIDE.

**The Move.** Pages OSC A, OSC B, UNISON, SUB + MIX, FILTER 1, FILTER 2, ENVS 1-2, ENV 3, LFOS, MATRIX 1-2, 3-4, 5-6,
7-8. TABLE and POSITION draw the cycle being read (new pictograms `PIC_WCYCA`, `PIC_WCYCB`): the newest voice's while
one sounds, else the track's values; a table not made yet is a dashed line. On OSC A or OSC B a press of the wheel
opens the 56 tables as a list (`OV_WTAB`), the name large, opening on the one in use; a press puts one on, the list
stays, Back leaves. Spoken: "Table A. 56 tables, BASIC now", then each name; a sound's "Made from pad sound 1".

**The page.** The two oscillators always in sight: each table drawn from the side as a stack of twelve frames, the
cycle being read bright where it is read (white while a note sounds), dragged up and down for POSITION and across for
AMOUNT; its name above with arrows for the table before and after, a click opening the large view; WARP, AMOUNT, OCT,
SEMI, FINE, LEVEL, UNISON, DETUNE, SPREAD and PAN under it. Five tabs for the rest: FILTERS (both curves, the comb as
its teeth, ROUTING with the shares), ENVS (three, with handles), LFOS (the wave with a dot going round), MATRIX (eight
rows; a click on a source or target opens its list, the depth dragged) and PLAY (the sub, MODE, GLIDE, LEVEL, VEL,
TABLE CUT). The large view: one oscillator's table at full size, the cycle being read under it, every table as a
cell with its picture (its middle frame, drawn from its spectrum without making the table, `w_wthumbs`), scrolled by
the wheel, a click putting it on the oscillator shown; and the place to drop a sound file. A sound file dropped on an
oscillator, or on the large view, goes into the place its table reads or the first empty one and becomes its table.
Cleaning unused sounds keeps a WAVES track's.

**Checks.** tools/wavestest.c (make waves-test, in make check), fourteen: the device (89 values on 13 pages, 16
presets); forty tables made; middle C, OCT, SEMI, FINE; no folding back high up (the energy off the harmonics); POSITION
and WARP brighten; every warp sounds; UNISON spreads and the cap holds; the filters (a C5 saw through each, the comb
ringing at C5 on a C2 saw); the matrix; MONO; a step's lock on a matrix depth heard; a sound made a table both ways,
played at the key; every preset sounding, under full scale and falling silent; the project file. tests/waves150.txt
on the Move: put on from the list, its pages, the table list opened from OSC A and OSC B, VOWELS put on and kept, a
sound's table found, a press on another page opening nothing, a factory sound loaded.

**Measured** (fd-bench --devices on the Move; WAVES is timed with eight keys struck, as it comes, then at its worst:
both oscillators at UNISON 5, A's warp FM and B's FOLD, PARALLEL with B into filter 2, filter 1 at 24 dB with DRIVE,
filter 2 the comb at 24, all eight matrix rows busy). The first build, eight voices and a cap of 32 readers: 238 µs as
it comes, 573 µs at its worst, 19.7 % of a block, over the plan's 12 %. Each voice worked out its envelopes', LFOs',
glide's, tuning's and level's exp and pow at every 16 samples: those are now done once a block (the values a voice
plays with do not change inside one), 539 µs. FOLD's sinf for each reader is now a polynomial (within 0.1 %), the cap
24: 400 µs, 13.8 %. Below that the cap no longer helps eight voices (two readers a voice is the least), and what is
left is the work a voice does each sample (two readers, two stereo filters, the comb). So, as 5. says, the voices came
down before the sound: six voices and 16 readers, 134 µs as it comes and 301 µs at its worst, 10.4 % of a block. Its
class is medium, as the registry had it. When the cap holds a voice's UNISON to one reader in the middle, that one is
made as loud on each side as the spread ones it stands for (it was 1.8 dB louder).

While measuring: the comb's write place counted up for ever and was read as a float, which stops being exact after
about six minutes of one note (and the count would overflow after thirteen hours); it now wraps round the line.


**Second reading** (a second reader went through the engine, the Move and the page before install). Fixed: in MONO or
LEGATO a note let go while an older voice of the same key still sounded left that one hanging (`wv_off` now lets every
voice of the key go); a step's lock on UNISON went round the reader cap (the cap is now worked out from each sounding
voice's own values, locks in, and counts only an oscillator that is heard, its LEVEL or a matrix row on it); on the
Move both the sound-loading thread and a command could make the same table at once (making now goes under the bin's
hold, and the loading thread makes one table a call); CYCLES read before the start of a sound when a cycle was found
in its first samples; MIRROR at a high AMOUNT folded back (its speed is now bounded both ways). Tables are now matched
by loudness (RMS 0.5 over the top copy) rather than by peak, so a narrow pulse and a sine sound alike; FORMANT PLUCK,
quieter that way, gained 6 dB. Pictures are drawn by their own peak (the Move's cycle, the page's stack, cycle and
thumbnails). The Move's pictograms for the LFO's wave, the filter's type and its slope were QUARTET's or the synth's
and drew the wrong choices: WAVES has its own now (`PIC_WLWAVE`, `PIC_WFTYPE`, `PIC_WSLOPE`), and the page's LFO
picture draws TRI and SAW the way the engine makes them. The table list says "Pad sound 1, which holds nothing yet"
for an empty place.

Not fixed, a known limit: in the page, tables are made on the audio thread at the next command, as ELASTICAT's
sounds' slices are there. The first touch of a built-in table, or a TABLE CUT change with many sounds (about 0.8 s
for sixteen), can drop a block or several. On the Move they are made off the audio thread. Moving the page's making
into a worker is in the final report as a question.
Measured again on the Move after the second reading: 133 µs as it comes, 301 µs at its worst, as before.

## 151. Devices group 10: STRUM, six plucked strings

docs/DEVICES-PLAN.md 5.4. STRUM is an instrument of the engine's own (EN_STRUM, DT_STRUM 43, panel "strum"), written
to the device interface in core/strum.c: one neck of six strings (four for BASS), a body and a small amp. Its 27
values are core/strum.h's `ST_*`: TUNING, CAPO, DECAY, DAMPING, STIFFNESS, PICK POSITION, PICK HARDNESS, SYMPATHY,
BODY, SIZE, BODY MIX, AMP, DRIVE, STRUM TIME, DIRECTION, HUMAN, CHORD, HAND, STRING, VEL, LEVEL and OWN's six notes.

**A string.** A waveguide: a delay line of up to 2048 samples read with a fractional delay for tuning, a one-pole
loss filter (DAMPING, and more when a hand lies on it), a first-order all-pass for STIFFNESS (thick strings a little
sharp in their partials), the delay corrected for both. DECAY is its time to fall 60 dB at 110 Hz, shorter higher up.
A pluck adds a triangle at PICK POSITION (from near the bridge to the middle), smoothed by PICK HARDNESS, with a
little scratch of the pick, onto what the string is already doing (it keeps 55 % of it): a string plucked while it
rings is plucked into its motion, which is what makes a strum sound like one. SYMPATHY feeds each string what the
bridge carries from the others; a string not plucked rests at its open note, so it rings along with notes it shares.

**The body and the amp.** The strings, panned low to the left, feed a body of eight resonances in three sets (WOOD,
STEEL, BOX) scaled by SIZE and mixed by BODY MIX; then, at AMP ON, a drive, a high-pass at 90 Hz and a speaker's
roll-off at 3.8 kHz.

**Chords and shapes.** CHORD is 0 (the open strings) or one of 120: twelve roots in ten colours (major, minor,
diminished, seventh, major seventh, minor seventh, minor seventh flat five, sus4, sus2, add9). Its shape is not looked
up in a table: it is found on the neck near HAND, as a guitarist finds one. Of every way to fret frets HAND to HAND + 4
(open strings when the hand is at the nut), the one kept sounds the most strings, has every note of the chord (a
seventh's fifth may go), the root in the bass, no string left out between two that sound and at most four fingers
(more needs a barre: one finger across the lowest fret with no open string under it). A shape edited by hand is kept
for that chord in that tuning and capo, up to 31 of them, in the track's instrument blob (the first instrument to use
one; DEVICES-PLAN.md 1.1.2): `int16_t sblob[FD_MBLOB]` on the track, saved as the src device's "blob", carried by
presets, by undo and by the chain. A strummed chord goes across STRUM TIME, low first going DOWN, high first going UP,
each in turn at ALTERNATE, HUMAN making it uneven in time and force; the gap counts only between the strings it plays.

**Played three ways.** Notes in (a clip, another layout, MIDI) go to the string nearest the hand that can play them,
or to STRING when it is set (a step can lock it). A note's off lets a fretted string go (it is damped); an open string
rings on. Notes below 12 are the strum row's: 0 to 5 pluck a string at its fret in the chord, 6 is MUTE ALL (a hand
across all six while held), 7 is STRUM ALL. A clip keeps them as notes. A lock on CHORD holds from its step until the
next lock or a change of CHORD, as a chord change does.

**The Move.** STRUM sets its own pad layout when it is put on (`LY_STRUM`, listed fifth under Shift + Step 8); leaving
STRUM goes back to IN KEY. The bottom row: MUTE ALL, the six strings, STRUM ALL. The three rows above: the scale's seven
degrees across, triads on the first row, sevenths on the second, sus4 on the third (sus2 where the scale's fourth is
not perfect); the last column OPEN, CAPO down, CAPO up. A chord pad frets the strings and stays (it latches; on a held
step it is locked there, "STEP CHORD"). Pressure on a strum-row pad damps that string. LEDs: MUTE ALL red, STRUM ALL
light grey, the strings in the track's colour (white while ringing, dark where the chord leaves them out); the chosen
chord white, triads in the track's colour, sevenths blue, sus amber, OPEN green. A front item draws the six strings
shaking as they sound, dashed where the chord leaves them out, the chord's name large in a box for a second and a half
after it changes, its name and CAPO under them. The wheel's touch, or a press on the front item, says the chord string
by string ("C minor. not played, 3, 1, open, 1, 3"); a chord pad speaks only when nothing plays. Pages STRINGS (TUNING,
CAPO, CHORD, HAND, DECAY, DAMPING, STIFFNESS, LEVEL), PICK, BODY, OWN TUNING. New pictograms: the chord as a chord
chart (`PIC_SCHORD`), the pick pulling the string (`PIC_SPICK`), the tuning's strings spaced by their notes
(`PIC_STUNE`), the string chosen (`PIC_SSTRING`), the capo clamped on the neck (`PIC_SCAPO`) and the hand's four frets
(`PIC_SHAND`).

**The page.** The six strings across the panel, as the engine moves them (`w_strum`), each with the note it plays: a
click plucks one, a drag across strums, each string as the pointer crosses it, harder the faster. MUTE ALL (held) and
STRUM ALL under them, with DIRECTION. The chord: its chart, its name large, the twelve roots and ten colours, OPEN; the
keys 1 to 7 fret the triad on that degree of the project's scale. NECK (TUNING as a list, CAPO, HAND, STRING, VEL,
STRUM TIME, HUMAN, LEVEL; OWN's six notes when TUNING is OWN), STRING & PICK, BODY & AMP. The large view: the neck with
thirteen frets and the chord's fingers, the capo; a click on a string at a fret puts a finger there (again takes it
off), at the nut leaves the string out or puts it back; the edit is kept for that chord, tuning and capo, FORGET puts
back the shape found; beside it every chord as a cell, those with a kept shape marked (`w_stshapes`).

**Checks.** tools/strumtest.c (make strum-test, in make check), fifteen: the device; the tunings; shapes (C x32010,
G 320003, Am x02210, E 022100, D xx0232, F 133211, Bm x20402, A5 577655); every chord found, root in the bass in at
least nine of ten; in tune (with the capo, with a bend); the nearest string; a chord strummed down and up; the strum
row and MUTE ALL; a string plucked into its ringing and a chord change while it rings; note off; sympathy; the body and
the amp; a step's lock on CHORD; an edited shape kept in the project and undone; every preset sounding.
tests/strum151.txt on the Move: put on from the list, its LEDs, a chord pad and its words, STRUM ALL heard, the front
item, MUTE ALL stopping them in about a tenth of a second, the wheel's touch, a seventh, the capo pads, a string alone,
its pages and cards, the layout list.

**Measured** (fd-bench --devices on the Move; STRUM timed whole, a C major seventh strummed again every 32 blocks):
42 µs as it comes, 51 µs at its worst (SYMPATHY, BODY MIX, AMP, DRIVE, STIFFNESS and DECAY full), 1.76 % of a block:
medium, as its row says. Once one string rings with SYMPATHY up all six are worked, so the cost hardly depends on how
many sound; it is a little under nine PLUCK voices.

**Found on the way.** The pool of state memory (core/pool.c) kept at most sixteen sizes of block; STRUM's state was
the sixteenth, and a device from outside asked for its size and quietly got none (tools/devtest.c caught it: six
effects of 273 KB made no state). It now keeps 32, and a device from outside whose size finds no room is refused, in
words, when it is registered.

**The second reading** found nine faults, each fixed and most now checked. An edited shape was clipped at fret 15
while the search reaches 19 (HAND 12, three more, a span of four): now 19, and the large view's neck moves up to show
a shape that high. A note pressed and let go in one block (a MIDI trig of no length) went wrong: MUTE ALL stayed on
for good, a note in rang on; a let-go now finds its press still waiting and is played after it. The page's table of
shapes was made again whenever any value moved, 121 searches at each look while a knob was dragged: now only when
TUNING, CAPO, HAND, OWN or the edits change. A fresh STRUM on WOOD at SIZE 0 had no body (its key matched the zeroed
one). Stopping half way through a strum still played the rest. A step's lock on CHORD carried over the clip's end,
so the second pass began on the last lock: it now ends when the clip comes round to its first step (seq.c, st_top).
Pressure damped every strum-row string, STRUM ALL's own strum too: now only the strings whose pads are held. STRUM's
layout was not put on when STRUM was added to an empty track, nor put back by undo: both now. With DAMPING high the
strings went sharp high up (the loss filter's delay at DC was taken off the loop, not its delay at the note): E5 at
full DAMPING was 23 cents sharp, now 4 flat; a very short string still takes the pick. Smaller: the body's and the
amp's states are cleared when they ring down to nothing (no very small numbers in the page), the shape's key is
unsigned, the chord name a size smaller where it would not fit, OWN's tuning picture kept inside its box, and the
page's keys 1 to 7 read the track's scale and colour a chord as its pads do.

## 152. Devices group 11: EVIL GENIUS, a SID chip a voice

docs/DEVICES-PLAN.md 5.5. EVIL GENIUS is an instrument of the engine's own (EN_EVIL, DT_EVIL 44, panel "evil"),
written to the device interface in core/evil.c: eight voices, each a whole SID chip (core/third_party/sid, FM-1 SID's
model of the 6581 and the 8580, BSD-2-Clause, named in THIRD_PARTY_LICENSES.md) with its three oscillators, its three
envelopes and its filter, and three PAL modulators inside each voice. It is a port of the owner's SID TONE from
EvilGenius for Move: how a voice writes its chip, its gate edge and hard restart, its software filter envelope, its
chords and shapes. Its 72 values are core/evil.h's `EV_*`; its blob of 54 holds OWN, a shape of one's own for each
of the three modulators (sixteen steps, LENGTH, LOOP). Speech (SAM) is left out, at the owner's word.

**The frames.** A C64 tune's player runs once a television frame and writes the chip then and at no other time; every
PAL modulator here steps on that frame, so a chord is one voice jumping through its notes a frame at a time. CLOCK is
50 frames a second, X2 or X4. Time is counted in samples (a frame is 882 at 44.1 kHz), so two runs give the same
samples whatever the blocks. A modulator's WAVE is one of seven shapes, OWN, or one of nine chords; TO is what it
moves (a pitch, a width, the filter, the level); SPEED is 1 to 16 frames a step or a step of the tempo; TRIG is FREE
(the device's frames, every note in step), NOTE, ONCE (ends on its last step) or HOLD.

**OWN.** Chosen the first time, by hand or by the engine, OWN takes in what the modulator was doing: a chord's notes
as semitones, a shape's steps, at DEPTH 100 % (a shape at DEPTH 0 is taken at a quarter for a chord, a half for a
pitch, whole otherwise, and DEPTH set to match). This is done in the engine (ev_own_seed, in cmd.c's FC_PARAM_SET),
so the page and the Move seed alike; like the value set that brings it, the seed is not a step of undo. Chosen again, it keeps what is there.

**The Move.** Put on from the list of instruments. Its front item is the brain in its jar, drawn from the owner's
art: the bubbles rise with the frames, the jaw opens and the lightning plays while a note sounds, a spark for a
quarter of a second at each new note; the left monitor is the wave, the right the first modulator in use. No words on
it. Its twelve pages are flat (PAL 1 to 3, OSC 1 to 3, FILTER, FILTER ENV, ENV 1 to 3, VOICE). New pictograms: a PAL
modulator's frames as stairs (dotted where its shape is flat), an oscillator's wave bits drawn over one another, its
SYNC and RING, the filter's curve (rough on the 6581), its IN as three boxes, LINK, VOICE MODE, HARD RESTART and
UNISON. On a page whose WAVE is OWN, the step buttons are its sixteen steps: a held step's value turns on the wheel
(in semitones on a pitch, else 5 %, 1 % with Shift), and with a step held knob 1 is LENGTH and knob 2 is LOOP, one
value in three clicks. Their LEDs: held white, a step with a value blue, at 0 dim blue, the LOOP step amber, past
LENGTH off. Every change is spoken ("Step 3, minus 1", "Length: 10 steps", "Loop: from step 2").

**The page.** The panel as the mockup draws it: PAL with the machine and its stairs, OSC, FILTER, ENV and VOICE.
OWN's steps are dragged by column, LENGTH and LOOP marked at their foot. The large view: the machine, then the frames
(a row a modulator, 48 across, OWN drawn with room), then the chip (its oscillators, which pass the filter, its
volume) and its registers as the newest voice last wrote them, a number bright in the frame it changed. The page
reads the engine's picture of it (`w_evil`, 278 numbers).

**Checks.** tools/eviltest.c (make evil-test, in make check): the device and its values; a note in tune; a chord on
PITCH giving its semitones a frame each; FREE and NOTE; ONCE and HOLD; X2 and X4; OWN's steps, LOOP and LENGTH, kept
and undone; OWN seeded from the chord sounding, and by hand only the first time; the wave, mode and IN bits; the same
samples whatever the blocks; a note's samples hashed (tools/evilhash.h) for the page and the Move to give the same;
every preset sounding. tests/evil152.txt on the Move: put on from the list, its front item and its laugh, the cards of
PAL WAVE, an oscillator's WAVE and the filter's MODE, OWN chosen and spoken, its step LEDs, a step held and turned,
LENGTH and LOOP.

**Measured** (fd-bench --devices on the Move, eight keys pressed again every 32 blocks): 130 µs as it comes, 162 µs
at its worst (UNISON 8 so every chip runs whatever is held, all three oscillators on PULSE + TRIANGLE + SAW with SYNC
and RING, the filter on all three as the notch, the 8580, CLOCK X4 with all three PAL modulators moving every frame),
5.6 % of a block: about 20 µs a voice, medium, as its row says, and well under the 12 % at which the plan would have
taken voices away. The bench also runs the self-test on the Move: its two hashes are the build's (eea0e075, 6a384d43),
so the Move sounds as the page and the Mac do.

**The second reading** found three faults that mattered, four smaller ones and a few slight; all are fixed but the two said at the end. The page's OWN
editor read the pointer against the wrong edge when the browser or the Info box was open (OX is 0 when a press
arrives; it is now kept from the drawing, as QUARTET does), and it drew an even LOOP one step late (`| 1` for `|| 1`).
A step of the tempo (1/64 to 1 bar) went at 120 on NOTE, ONCE and HOLD, whatever the tempo: the voice now steps by the
block's tempo, the picture too, and tools/eviltest.c checks a 1/16 at 150 on NOTE and on FREE. That check found one more:
steps summed a frame at a time came out a hair short of whole (60 / 150 is not exact), so FREE's step was a frame long;
the step is now floored with an allowance of 10⁻⁷, far under a frame's share. A shape never drawn (LENGTH 0) was read
three ways (sixteen steps by the engine, none by the lights, one by the knob and the page): one rule now, in
core/evil.h, sixteen. Turning WAVE on past OWN (a stepped knob passes it between RMP and OCT) seeded it and left DEPTH at
100 %: DEPTH now comes back as it was when WAVE leaves OWN, unless it was turned in the meantime. S&H was seeded flat
(one value a cycle): now a cycle a step. A chord's DEPTH on a pitch is said and shown as its RANGE ("PAL 1 Range: up 2
octaves", "UP 2"), on the Move and in the page. Left as they are, and said here: OWN on a pitch is whole semitones
within two octaves, so a vibrato under half a semitone seeds as nothing and a chord's notes above 24 semitones (RANGE 3)
are held at 24; a step pressed on OWN speaks at once, as the ARP's steps do. Smaller: the picture's wave counters are
unsigned, and the registry's cost notes are right again for STRUM and EVIL GENIUS.

## 153. The review of the eleven device groups, fixed

A review of groups 1 to 11 (sections 142 to 152) found faults in each, lettered A to H. Each fault fixed has a check
in `make check` that fails on the code before it and passes after (the C tests in tools/, the Move scripts
tests/review153*.txt, web/test.mjs). Where a fix needed a choice the plan did not make, it is Live's, and is listed
in the owner's report.

**A, the rack and its files.** A step's lock read from a file is held to what its value can be, as a value turned by
hand is, and QUARTET's TIME to its table (A3). What the track's macros hold stays where they hold it through a
device added, removed, moved or swapped, and through undo: a macro is not a step of undo (A4). A mapping turned on
the Move stops at one percent and steps over nothing to the other side, as the page's does (A5). JUNE, QUARTET,
WAVES and STRUM pass a high-pass at 5 Hz, as an analog synth's output capacitor, so the steady offset of a pulse not at
a half, or of STRUM's soft pick, is not let through (A6). Exporting with
sounds bundles a ZONES' sounds too (A2). Not faults: undo after CLEAN (CLEAN clears undo on purpose, A1), and the
page's mapping drag taking a mapping away at nothing (A5).

**B, modulators and macros.** A modulator's bars are counted from where Play began, though the clock runs on while
stopped (B1); a duplicated track's modulators get ids of their own, and its locks and mappings follow them (B2); a modulator's steps do not hang on the size of the blocks
(B3); a mapping onto a modulator comes and goes with it (B4). A knob's light shows the value as it is heard,
modulation included, and Shift on a modulator moves among the modulators keeping what it moves (B5). B6: CLEAR in a
macro's list lets go of everything it holds, each back at its MIN; a macro's name is twelve capitals; RANDOM and the
hand reach a device no note carries (the track's newest note's numbers); a mapping read from a file is held to what
one made here may be.

**C, ZONES.** ELASTICAT's places past the first keep their sounds (C1); release zones take their own round-robin
turns (C2); a loop that ends at the last frame wraps there (C3). The Move holds an instrument's sounds whole up to
32 MB, as the page does, and the page says how many zones it leaves silent (C4). OPEN AS ZONES keeps the values
MULTI shares with ZONES, and puts round-robin regions in group 2, random ones in group 3 (C5). A voice taken for
another note fades in a few milliseconds instead of clicking (C6). START and END stay 64 frames apart; past a loop's
end is its start, however short; a zone name too long is refused with words; a range read the wrong way round is put
in order; a region whose zone has moved on is silent (C7). The Move gains a sixth page, POINTS (C8).

**D, QUARTET and JUNE.** QUARTET's voices glide from where they were (D1); FM doubles at the top, as the plan says,
not triples (D2); a QUARTET never run is quiet (D3); its delay keeps a steady offset out of its loop (D4); TIME with
SYNC is a part of a beat, named and said (D5); a synced oscillator's reset is smoothed (D6). JUNE's LFO DELAY holds
the LFO back from the pulse's width too (D7); a new JUNE is its INIT preset (D8); SUSTAIN 0 falls to nothing and
stays there, not on denormal numbers (D9).

**E, WAVES and STRUM.** WAVES' FM from B takes B as it is read, before B's LEVEL (E1); the comb's peak is no louder
than what comes in (E2); the voice cap fades a voice out, not off (E3); tables are read through their corners, not a
line through two, whose corners fold back as noise (E4); a table keeps its file's rate (E5). STRUM finds whole
shapes first and the best that leaves one note out after (E6: every ADD9 in STANDARD lacked its third); a key no
string can play is shown and said (E7); a page more on the Move, SHAPE, edits the chord's shape (E8).

**F, EVIL GENIUS.** An edge that falls on a frame lands on it (F1). FADE is IN over a time, OFF, or OUT over a time,
shown and said so, not a percent (F2). A voice fades in over 64 samples and out over 256, so neither its start nor
its end is a step (F3). FREE moves on the device's frames alone, its FADE with it (F4). F5: UNISON takes chips a
whole note at a time, as Live steals a whole voice; what is left of a stolen note's stack fades (tools/eviltest.c: a
part stack rang at 0.075 after its key was let go, now nothing). F6: RESTART 0 is the SID's own ADSR fault, modelled
on purpose; a new EVIL's RESTART is now 2 ms, as the firmware rests it. OWN chosen draws the shape in and sets DEPTH
to 100 %, said (F7).

**G, the MIDI effects.** RAKE: STYLE and RANGE change the ring at once; LATCH off empties it to what is held, and
letting go empties it; Stop keeps it, as an arpeggiator keeps its notes; CHORD plays every note of the chord at each
octave; a note past 127 is no marker; CON & DIV, PINKY and THUMB walk as the arp's styles; QUANTIZE merges a cell's
notes into one, the loudest. CHORALROOT: FREE with LOCK sounds a beat (a click has no letting go); SLOP's first note
is at once; a strum of seven notes over four octaves (28, and its bass) all sound (lists of 40); ADD NOTE ends a held
note the new chord no longer has; VOICING and KEY stop at 0 and 127. Chords are named by one rule on the Move and in
the page (`z_chord_name`, `chordName`: MAJ left off under an extension, 7 the minor seventh, MAJ7 the major), checked
against one table; KEY ON brings back the tonic it had. On the Move a PLAY page holds the perform modes' numbers
(AMOUNT, SWING, PATTERN, ROTATE, HOLD, RETRIG), NOT USED where the chosen mode has no use for one. GRIII: DROP's
fifth stage fades the hats back in; stopped, its rings show SCENE as it will play. MIDI out: a note dropped because
the queue was full sends no end either (core/seq.c), so a flood of CHORALROOT into two HARMONIZEs leaves nothing on.
Not faults: the BASS labels (the plan's 0 is the bass's home, an octave under the root), GRIII's SWING 0 to 75 %
(the plan's; CHORALROOT's 50 to 75 % is a pair's share, a different scale). The reviewer's "three notes left on" in
the flood did not come back; the flood itself is real from about six keys and is handled.

**H, words.** On the Move a long knob name is written in its short form (FILTER ENV as FLT ENV, ATTACK as ATK,
SUB LEVEL as SUB LVL) before any letter is dropped, keeping the space between words (`lab_fit`); a device of many
pages (WAVES has 13) draws smaller page marks, and gives up its own name in the header before the page's (they were
"SU" for SUB + MIX; tests/review153h.txt reads what the screen drew, with the simulator's new `drew` and `nodrew`).
In the page: a time with no room is written in seconds ("0.30S", "1.00S"), not cut to "300M" or "1000"; STRUM's
STRING has room for NEAREST; CHORALROOT's perform values are named whole (CHANCE, PATTERN, AMOUNT); RAKE's STYLE and
QUANT stand apart from their values; GRIII's KEEP B is inside its panel (web/test.mjs measures each in Silkscreen).
EVIL's registers and QUARTET's PATCH draw no instruction: it is in the Info box.

Left: other instruction sentences still drawn in the page (ZONES with no zone chosen, ARP with none, MONITOR, MAP,
TUMBLE); DUO LEAD's sound differs a little with the size of the blocks; GRIII's voice numbers (RATE, ROTATE,
LENGTH, NOTE, V LOW, V HIGH) cannot be set on the Move.

## 154. The sequencer boards: lanes that play by themselves, locks on the mixer, lanes on the timeline

The engine part of the owner's sequencer drawings (docs/mockups/32-seq-automation.png and 33-seq-record-buttons.png);
the page part of the six boards (28 to 33) is in web/js/main.js beside the drawings it names.

**A lane's way of playing.** The locks of one value of one device in a clip are its lane, and a lane plays one of
four ways (core.h, `LANE_*`; `fd_lmode`, sixteen a clip, only those not TRIG are kept). TRIG is what locks were: read
when a note or a ghost step fires. STEP holds the value for its own step and lets go; HOLD holds it to the next lock;
GLIDE moves in a line from lock to lock, round the loop. The three play by themselves, with no note: `m_lanes_at`
gives each lane's value at the playhead, `q_process` calls `d_lanes` for every stretch of 32 frames, and it goes to
the inserts and the mixer (`x_lanes`) and to the voices that sound (a synth's `lockw`, a kit's sampler voices). Every
reader of locks goes through `m_locks_at`. GLIDE moves between steps only when the clip plays forward; other
directions move a step at a time. A lane plays by itself only on the step sequencer. `LANE_MODE` (108) sets it; the
project file keeps `"lmodes"`. A knob moved while recording sets its lane to GLIDE (HOLD for a stepped value), one
lock a step, as the owner chose.

**Locks on the mixer.** Level, pan and the two sends are lockable (`PF_LOCK`; the mixer's device type has `lock`),
under the mixer's own id, and `MX_LMUTE` is a mute that is only ever a lock. `FD_NL` is 256 (was 96).

**Lanes on the timeline.** A track has points along the arrangement (`fd_apt`, 512 a track: a sixteenth, which of
the mixer's five, a value). While the arrangement plays, a value moves in a line from point to point and the mute
jumps (`m_apt_all`, `x_mix_arr`), under a clip's own locks and lanes. While the session is recorded into the
arrangement, a move of the mixer or of the mute puts a point where the timeline's clock is, and takes out the older
points the take passes over (`arr_write`); it is not written into the clip. `ARR_LANE` (109) puts, takes out and
clears; the project file keeps `"alane"`. In the page each lane that has points is a row under its track in the
arrange view; a right-click clears it.

Checked: tools/seqtest.c (`test_locklanes`, `test_timeline`), web/test.mjs (a lane from the page's commands; a
timeline lane from the page's commands), and in the page by hand, silent. Not heard by ear.

Left: the Move has no place to choose a lane's way of playing or to see a timeline lane (it plays both); a point on
the timeline cannot be drawn or dragged in the page, only recorded and cleared; on a kit only sampler pads follow a
lane between notes; pressing Mute while a clip records is not written into the clip.

## 155. A drag is a knob's turn, both ways; the step's card opens from a tall bar

The owner's rule: every knob and number in the page takes a drag up or right for more, down or left for less
(`upOf`, web/js/main.js). The knob itself (`turn`) took up and down only, as did the number boxes (tempo, clip
length, lane length, zone numbers, effect numbers, a trig's fields); the small bars (a layer's level, chance and
delay, a mixer's pan and sends, BAKE's velocity and tail, TRANSPOSE) took a drag across only. All take both now.
What follows the pointer is left as it was: faders, markers on a waveform, X-Y pictures, bars of steps.

The step's card (velocity, length, nudge, chance, ratchet): a picture was the place under the pointer; it is now
turned as a knob is, from the value it has, and a double-click is its first value (`asKnob`). The card is opened and
shut by a bar as tall as the device, at the right of the notes in hand (`seqCardBar`, the owner's sketch): dark with
its arrow to the right when shut, the track's colour with its arrow back when open. The notes in hand stay where
they are with the card open; the card no longer has a fold mark of its own.

Checked in the page by hand, silent: tempo, a sampler's TUNE, and the card's five pictures, each way.

In the large view every step is one colour: no lighter cell on the first step of each four, no box round a chosen
step's cells. A bar two pixels high over a column says what it is: grey over the first of each four, bright over a
chosen step (`seqTopMarks`), over the rows and again over the lanes. The device in the rack is as it was.

## 156. The step device: ghost values, a step moved by a drag, pages that loop, the dice

All the owner's, asked for one after another while the page was in hand. The page only: the Move has no screen for
any of it yet, and its engine part (ghost values) is ready for one.

**Step Preview.** An icon alone on the device's title (the loudspeaker Pad Preview has), off at first. With it on, a
step chosen is heard once as it would play, as a step held on the Move is (`FC_AUDITION`, `w_audition`).

**A value is drawn straight in, on any step.** In a row of bars (velocity, length, nudge, chance) a drag sets what it
passes and chooses nothing. On a step with no note the value is the step's own: a ghost step. It plays nothing, it is
drawn dimmer, and a note put on the step later takes it. The engine keeps three more values with a step's trig
(`fd_trig`: `gvel`, `glen`, `gmicro`, 0 for none); `NOTE_EDIT` with pitch -1 sets them; `NOTE_TOGGLE` and `NOTE_PUT`
give them to the note they add (on a kit, to the first note of an empty step); a note's own value edited takes the
step's ghost of it away. `NOTE_PUT` no longer puts the track's first trig over a trig value set on the empty step.
The project file has them as `"ghosts":[[step,velocity,length,offset],..]` in a clip, written only when there are
some: a file without the key reads as before, and an older build reads a file with it and drops the key. The step's
card shows and turns them too. Tests: `test_ghost` (tools/seqtest.c), and web/test.mjs for the page's copy.

**A step dragged up or down in the NOTE row moves its notes**, a semitone every four points. With SCALE lit (Scale
Lock, beside the row's names, shown in that row only) it moves a place of the track's scale a notch, so C E G in C
major goes to D F A; a note outside the scale is taken as the scale's note under it. A click still fills or clears,
a hold still chooses. With a finger a drag across still chooses steps, and up or down moves.

**Pages as the Move's Loop button has them.** A click shows a page; a double-click loops it alone, and again loops the
whole clip; a drag across pages loops just those (`CLIP_SPAN`, `w_clipspan`). A page outside the loop is drawn hollow:
kept, written, not played. For this the page takes a clip's steps as far as they reach (js/view.js, `len`), where it
took the loop's length; with the loop the whole clip, as every clip is made, the two are the same. On the clip's last
page, when its loop ends there, the end under the steps' numbers is dragged: the page is that many steps long.
Not changed: the clip editor's length box still sets the loop's length from where the loop begins.

**Direction** is four pictures under the notes in hand (forward, reverse, there and back, random), the one in use lit;
its word is gone from the step sequencer's title. A kit's lanes keep theirs where it was.

**In a tall column the blocks of a condition and of a ratchet stand one over another** (`sqStack`), the first on top.
A function has two buttons: its picture, and under it (beside it in the large view, where there is room) its amount
when it takes one. Each is dragged as a knob; the amount's click is one more, its double-click 1.

**The dice.** An icon on the title: a click rolls the row shown over the page of steps shown, a hold rolls every row,
and the dice tumble while held. Only steps with notes; the notes move through the track's scale about where the
page's notes are, a chord keeping its shape; a kit's notes are its pads and stay. One press is one step of undo. The
large view shows every row, so its ROLL rolls every row.

Checked in the page by hand, silent: each of the above once, on a bass track. Not checked: a kit track, a finger,
anything by ear.

## 157. The step device: what a drag is changing, the dice's two rolls, a keyboard that is played, GEN and TOOLS

The owner's, on the device of 156, built as asked. Page only (web/js/main.js); nothing in the engine.

**What a drag is changing is shown large** (`seqLive`): the step, what of it, and its value now, in the notes' box at
the right of the steps and on the card's top line, while the hand is on it. Every row and every lane sets it. A step
moved by a drag in the NOTE row is chosen by that drag, and the box shows how far: `+5 SEMITONES`, `-2 IN SCALE`. No
outline is drawn round a column as it is painted.

**In the rack every column is one colour**; every fourth step has the 2-point bar over it that the large view has
(`seqTopMarks`), and a chosen step's bar is white.

**Direction** is a row of its own, under the device's title and over the notes' box, which is that much shorter.

**The dice's two rolls are told apart.** A click tumbles them for a third of a second in the track's colour. A hold
rolls every row once: the dice turn white, a bright band crosses the steps, the notes' box says EVERY ROW, ALL,
ROLLED, and the dice stop by themselves though the button is still held. The large view has a dice at the left of
each row's name: a click rolls that row, a hold every row, with the same band over all the rows.

**The little keyboard in the notes' box** is seven white keys and five black, every key a plain rectangle (`sqPiano`),
and it is played: a key is heard through the engine and is the note in hand; with Shift it joins the chord in hand, or
leaves it. With a step chosen a key goes into it or comes out, as any key does.

**The card has three tabs** (mock-up 34, approved but for the keyboard): STEP, the card as it was; GEN; TOOLS. One bar
at the card's top left; the chosen step's name is at the right end of the same line.

GEN draws a shape over the page's steps and writes it to the row shown over the steps (`seqGen`, `genWrite`). Six
shapes: RAMP (low, high, curve), WAVE (low, high, cycles, phase), STAIR (low, high, stairs, cycles), RANDOM (low,
high), WALK (low, high, stride), EUCLID (hits, rotate). The picture in the middle is dragged, up and down for HIGH
(Euclid: the hits), across for the shape's own turn; a click on it writes it as shown. What is turned is written at
once; a press is one step of undo; a tab or a shape chosen writes nothing. EMPTY TOO writes steps with no note as
ghost steps. The dice draw RANDOM and WALK again. On the NOTE row LOW and HIGH are notes and a step's chord is moved
through the track's scale, keeping its shape; EUCLID is that row's alone and puts the notes in hand on each hit in
place of the page's notes (a kit: the chosen pad's). FN takes RANDOM only.

Read into the mock-up, where it did not say: across the picture is PHASE for the wave, CURVE for the ramp, STAIRS for
the stair, STRIDE for the walk and nothing for RANDOM; EMPTY TOO is dark on the NOTE row (a step has no ghost note);
a condition's LOW may be NONE; a kit's pad is not moved by a shape. Euclid on the page is done by the page with
`NOTE_DEL` and `NOTE_PUT`, since the engine's own tool spreads one pitch over the whole loop and has no turn.

TOOLS is the engine's `STEP_TOOL` over the clip's loop (`seqTools`), six cells, each with the page as it was in grey
over the page as the tool leaves it: ROTATE and SHIFT (dragged, a step a notch), DENSITY (dragged: up fills, down
thins, its value the share of steps with the note), EUCLID (dragged: so many notes), REVERSE and INVERT (a click, the
lower row showing what the click will leave). Rotate, shift and reverse move whole steps; the others work on the last
note played, or a kit's chosen pad.

Checked in the page by hand, silent, on a bass track: a transpose's +5 and its chosen step, a painted velocity's
readout, both rolls of the dice, the keyboard (a note, then a second with Shift, put on a step), a wave written to
velocity from the picture and from two knobs, Euclid on the note row, each of the six tools, a row's dice and the GEN
tab in the large view. Not checked: a kit track, a finger, anything by ear, the shapes other than the wave and Euclid
on any row, the lanes' readout. The Move has none of this: it has no screen for it.

## 158. A step's length to 32 steps; GEN and TOOLS on the page shown or on every page

The owner's, on 157.

**A step's length goes to 32 steps.** The engine always took it (`NOTE_EDIT` keeps a length up to the clip's own); the
page stopped at four. A length now has 44 places (`LENS`, `lenIx`, web/js/main.js): a quarter of a step to four steps
by quarters, then whole steps to 32. The LEN row's columns, the card's LEN picture and the generator's LOW and HIGH go
by the place, so a short note is not lost at the foot of a long scale. The card's picture lays the note across four
steps, and across eight, sixteen or 32 as it grows past them. The card's double-click now gives one step (it gave a
sixth of one: the default went by the knob's own count).

**The scope: PAGE or ALL**, one bar beside the card's tabs, shown on GEN and TOOLS and kept for both (`ui.seqScope`,
`seqSpan`). PAGE is the page of steps shown. ALL: GEN lays its shape once over every step the clip has (cycles are
then to the clip, hits and turn go as far as its steps), and its picture shows them all side by side, the page shown
marked white over them; TOOLS works over the clip's loop, as the engine's tools always did.

For TOOLS on one page the engine's tool takes a page: `STEP_TOOL`'s v, 0 the loop, 1 and up that page of the clip
alone (`m_tool_span`, core/model.c): its sixteen steps, or as far as the clip goes on it. A page turned keeps its notes
on the page. A page the clip does not have is refused. Tests: tools/seqtest.c, three under `test_tools`.

Checked in the page by hand, silent, on a bass track of four pages: a wave over all four, REVERSE on page 1 alone,
ROTATE over the loop, a length of 31 steps drawn on a step. Not checked: by ear that a note of 32 steps sounds that
long, a kit track, a finger. The Move's Tools belt still works over the loop alone.

## 159. Five faults from the review of 11 December, each seen before it was mended

The review (docs/QA-REPORT-2026-12-11.md) named eight things to fix first. Its first, the socket anyone on the
network can reach, is held back at the user's word. F2 to F6 are mended here; each was made to happen first, and the
check that showed it is kept.

**F5. A rack onto a kit left a second step of undo that spoiled the track.** `PRESET_LOAD` kept the track for undo
(LOAD RACK) and then pushed a PRESET step as well, a synth's chain written over what was now a kit. Seen: a test in
tools/devtest.c, a rack loaded onto a kit and undo twice, failed (the second undo undid the rack again, not the step
before it). Now the PRESET step is pushed only for a preset that is not a chain (core/cmd.c). The test passes.

**F6. A note that stuck, three ways.**
- The page, a key held as the window loses focus: `blur` cleared its list of held keys and sent no note off. Seen in
  the page: the key's note went out, no release followed, the track's meter stayed up. Now every held key is released
  first (web/js/main.js).
- The page, two fingers put down together: the second finger's arrival dropped the first's press without ending it.
  Seen the same way, with two touch events at once. Now the first is ended as a press broken off is (`release(true)`).
  Left as it is: a second finger later than a quarter second is the Cmd finger, so two notes cannot be played by
  touch at all. That is the design, not this fault.
- The Move, a pad held as Sample is pressed: in Sampling the pad's release went to Sampling alone, and its note never
  ended. Seen on the simulator: tests/qa159.txt failed twice (a voice left sounding; the next step's press read as a
  hold). Now the release is the pad's as well (core/ctl.c).

**F2. One error while drawing froze the page for good.** The frame was drawn with nothing around it: an error left
the canvas clipped and transformed, the frame half done, and the same error came again on every frame after. Seen: a
library file whose preset had a number where its kind's name belongs; the browser's list threw on it at every frame
and no click did anything again. Two changes. A library's `kind` and `of` are taken only as words
(web/js/library.js; a check in web/test.mjs). And the frame is drawn inside a guard (`draw` around `drawAll`): an
error is written to the page's log once, the canvas is put right, a line across the foot says part of the screen
could not be drawn and that Cmd+S still saves, and the next frame is tried as usual. Seen with an error forced into
the canvas's own calls: the line is spoken, and when the error stops the page goes on. The line's wording and its red
foot are the builder's reading: there is no mock-up for them.

**F4. The Move's own controls made the sound wait for a file.** `fd_ctl_cmd` prepared every command under the lock
the sound is made under, and preparing TRIM, NORMALIZE, a slice, a bake put away or a track's copy copies the sound,
and for the first four works it out anew and writes its file. Seen: tools/locktest.c runs the app with its two
threads and times every block; NORMALIZE of a minute of sound from the Move's Tools list kept one block waiting
125 ms on a desk computer (a block is 2.9 ms). Now a command whose preparing does work (`fd_cmd_heavy`, kept beside
`fd_cmd_prepare`) is prepared with the lock given back. The project stands still meanwhile: the commands of a page,
which the sound's thread applies between blocks, wait until this one has been (`fd_cross_hold`). After: 0.2 to 1 ms.

**F3. A page's pictures were worked out by the sound's thread.** With a page beside the Move, the sound's thread
worked out each effect's picture between two blocks: SPECTRUM's transform (to 16384 points), EQ 8's, SCOPE's kinds.
Seen: the same test, a SPECTRUM at its largest block, 0.5 to 1 ms of the sound's thread for each picture on a desk
computer, a third of a block; the Move is several times slower. Now the sound's thread hands the job back marked
`held` and the server works the pictures out in its own thread (plat/net/serve.c). Two things make that safe:
- no command is applied while a held job's pictures are worked out (`fd_cross_pics`), so no device is changed or
  taken away under the one reading it. The Move's own side, which applies commands under the lock itself, waits for
  it with the lock given back (`fd_ctl_cmd`, `cmd_lock` in core/app.c). The commands of playing do not wait
  (`fd_cmd_plays`: a note, the clock, a clip launched, a value turned): they can change no device, and a pad is
  never kept from sounding by a picture. An asker that never says it is done is given up on after 128 blocks, a
  third of a second.
- a job is handed back held only when the effects' states are the project's as it stands (`x_plan_current`): not in
  a block where a device was just taken out and its state is about to be given back. And while the server works the
  pictures out it holds the trash (`d_trash_hold`), so nothing given back is freed under it whatever else goes wrong.
- what the asking moves (the averages, the kinds' motion) and the room it is worked out in are one for each who asks
  (`VA`, `x_view_asker`): the Move's screen and the server no longer share them, so neither spoils the other's.
The test runs the three together for three seconds, pictures, a page's commands and the Move's own changes of the very
device the picture is of, and was also run once built with the address and undefined-behaviour checkers: clean.

**Not mended, and known.**
- The Move's own screen still worked its pictures out under the lock: mended next, 160.
- In the browser the engine's pictures are still made inside the worklet's `process` (web/js/worklet.js).
- A sound's memory read by a command being prepared is not guarded against another thread letting go of that same
  sound at that moment (a page replacing a pad's sound while the Move trims it): as it was for a page's commands.
- A command from the Move's controls that is not one of playing (an effect added, a preset loaded, undo) waits, at
  the most the time a picture takes, while a page shows such pictures.

Checked: `make check` (1382 ok, none failed), `make lock-test`, the page by hand, silent. On the Move, installed
and silent: it runs, a page linked to it is sent the project and its pictures move, and no transfer came late after
the three at launch, with the page or without. Not checked: any of it by ear; the times on the Move itself (those
above are a desk computer's); NORMALIZE of a long sound, the held pad in Sampling, or a SPECTRUM shown by a page, on
the Move (its project is the owner's, its chosen track a synth: nothing was added to it).

## 160. The Move's own screen: its pictures no longer keep the sound waiting

Left open by 159, and asked for by the owner the same day, with the Move given over to testing. All the figures here
are the Move's own: the longest block and the 99th of a hundred, as shares of a block's 2.9 ms, read from the test
hook's state line over ten-second windows, silent, on a new project (the owner's data set aside and put back after).

**Seen first, on the Move, with the build of 159.**
- A SPECTRUM at its largest block (16384) and fastest REFRESH open on the Move's screen, nothing playing: the 99th
  went from 13% to 63%, the longest from 15-18% to 86%, and 28 blocks past 70% were counted in three quarters of a minute.
- By chance, a second thing of the same family: a kit pad holding a sound of 16 seconds, chosen, nothing playing: the
  99th 48%, the longest 55%, against 14% and 17% with the kick chosen.

**The pictures (core/fx.c, core/app.c).** The Move's side draws its screen, and runs its controls, holding the lock
the sound is made under. While it does it is frozen (`x_view_freeze`): a SCOPE's picture asked for is the one last
worked out, a SPECTRUM's or EQ 8's is made from the last transform's reading, and what was asked for is noted. At the
start of the next frame those are worked out afresh with the lock given back (`x_view_prime`, in `fd_frame`), guarded
as a page's pictures are in 159: no page's command is applied meanwhile, the devices' states are the project's as it
stands, and nothing given back is freed. Where one of those does not hold, the last picture stays a frame. Nothing is
frozen where one thread does everything, so the page's own engine and the checks are as they were.

**A sound's waveform (core/dsp.c).** `d_sample_peak_in` gives a picture one column, reading up to 64 frames spread
over that column's part of the sound; a screen asks for 124 or 128 columns thirty times a second, and for a long
sound none of that is in the processor's cache. The columns are now kept, for the last four pictures asked for: made
whole the first time, then a sixteenth of the columns afresh each time, so a sound still being recorded or baked is
all new again within half a second. The page's outline from a host (`w_tele`, worked out by the sound's thread) is
the same function, and gains the same.

**Measured after, on the Move.**

| On the Move's screen or the page | 99th before | longest before | 99th after | longest after |
|---|---|---|---|---|
| SPECTRUM, 16384, nothing playing | 63% | 86% | 24% | 26-29% |
| the same, two notes held | | | 24% | 26% |
| a kit pad of 16 seconds chosen | 48% | 55% | 15% | 15-19% |
| a page beside it showing that SPECTRUM and a SCOPE's FRACTAL, four notes held | | | 15% | 18% |
| at rest, kick chosen | 14% | 15-18% | 11-14% | 13-17% |

(With that SPECTRUM track chosen and the effects' list shown instead, the rest figure was 21-24% and 22-25%: the
SPECTRUM on the screen now adds next to nothing to it.) No transfer came late in any of it after the one at launch.

Also done on the Move, for 159, now that it could be: NORMALIZE of a grabbed sound of 16 seconds from the Tools
list (5.6 MB written; no block past 70%, the longest 57% with that long pad still chosen, before the waveform was
mended); the pad held as Sample is pressed (tests/qa159.txt, played on the Move: every expectation met); a page
linked to the Move drawing the SPECTRUM's picture live from the server's thread.

Checks: tools/locktest.c has one more, the Move's screen showing a live SPECTRUM (711 dots with nothing playing,
2565 with two notes held) with its transform worked out with the lock given back. The screens' pictures in the
simulator's scripts are dot for dot what they were.

**Not mended, and known.**
- The rest of the screen is still drawn under the lock, and EQ 8's curve (not its transform) is still worked out
  there: small beside what is gone, not measured apart.
- A picture's first frame, and a sound's waveform the first time it is shown, are worked out as before: once.
- A sound being recorded or baked is drawn up to half a second behind.
- In the browser the engine's pictures are still made inside the worklet's `process`.
- Seen and left: after the Move starts again, the state line names a grabbed sound by its file
  (`proj:GRAB_1_NORM-...`), not by its name. Whether the screen or the voice says it so was not looked at.

Not checked: any of it by ear; EQ 8 and the SCOPE's kinds on the Move's screen, measured (they go the same way as
SPECTRUM, and their pictures are checked in the simulator); a sound longer than 16 seconds.

## 161. Lists by name, a value's locks off every step, and the last page's length kept

Three things the owner asked for, after 160.

**Devices and effects by name (web/js/main.js).** The browser's INSTRUMENTS (the sampler among them, each with its
sounds under it), AUDIO FX and MIDI FX, and the lists a device's swap button and the add buttons open (an instrument's,
an effect's, a MIDI effect's, ADD DEVICE) are in the order of their names: `byName`, and `effectKinds` and `mfxKinds`
give them so. The drum synths and the sequencers were asked about after, and are by name too (the browser's DRUM
SYNTHS and SEQUENCERS, a sequencer's swap list, a pad's swap list). Left as they were: the Move's own lists, the
< and > on a drum synth's header (the next and the one before, in the engine's order), and a return's swap list,
whose own three (DELAY, REVERB, CHORUS) stay first because three insert effects have the same names; the effects
after them are by name.

**A value's locks off every step.** With no step chosen, a right-click on a value that is locked somewhere in the
chosen clip has REMOVE ALL LOCKS first in its list (`parLane`, `unlockAll`): the lock goes from every step of that
clip, its lane with it, in one step of undo, and it is said with the count. With a step chosen the list is as it was
(REMOVE LOCK, that step's). The Move has no way to take one value's lock off, by step or by clip, bar the pitch's: not
added.

**The last page's length is the clip's, and kept.** How many steps the loop's last page has (`m_clip_tail`, 1 to 16,
read from the loop's length: nothing new is stored) now goes with the loop wherever it is put. Four pages with a last
page of 3: page 2 looped alone plays 3 steps, the whole clip again ends on a page 4 of 3, pages 2 to 3 are 19 steps.
- The Move (core/ctl.c): `loop_set` takes pages, so a page double-clicked, pages held together and TRIM all keep it;
  a step put on a page past the loop reaches that page for as many steps. The two lower rows of pads in Loop Mode
  already set the length of the loop's last page, whichever it is.
- The page: the pages' strip (double-click, drag across, the clip's end dragged) keeps it, and says it; the handle
  that is dragged under the steps is now on the loop's last page wherever that is, where it was only on the clip's.
  On a page looped alone the steps past the handle are still drawn and can be written: they are kept, and play when
  the loop is longer. Whether they should be drawn another way was not asked.
- TRIM keeps it too, so a step on the last page past that length is outside the loop after a trim: the rule as
  given, and worth a word if it is not what is wanted.

Checks: tests/tail161.txt (the owner's case on the Move's controls, and the length set while a page loops alone),
tests/pages.txt with the lengths the rule now gives, and in the page by hand: the same case through the strip and the
handle (0/51 -> 1/3 -> 1/6 -> 0/54 -> 1/22), three locks of RESONANCE taken off at once and put back by one undo,
and the lists read back in order. `make check`: 1384 ok, and again with the drum synths and sequencers sorted.

## 162. A playhead held on one step; Shift and a click on a page

The owner, after 161: playing with the step device's GEN and its tools while a clip plays, notes freeze, hold and
repeat fast; and a run of pages can no longer be set to loop by a drag.

**The freeze, seen first.** Nothing of it is in the edits: a clip rewritten while it plays, the way the generator does
it (notes taken out, put in, moved in pitch, length and nudge, ratchets and chances set, a change every seventh
block for sixteen bars), then emptied, leaves no note sounding on any of the twelve engines tried but two that sound the
same with no edit at all (ELASTICAT, peak 0.23, and JUNE, 0.001: their own, not looked into here). It is in what the
dice write on the FN row (a quarter of the steps one of the ten functions, as `seqRoll` has it). Of 200 such rolls in
the engine, the playhead ended on ONE step for good in 15 and went round four steps or fewer in 64: RESTART on the
first step, a JUMP or JUMP PG to where it stands. With a ratchet rolled on that step it is a note repeated fast, for
good.

**Mended (core/seq.c, `do_step`).** RESTART, JUMP or JUMP PG that would put the playhead on the step it is on plays
the step and goes on. After: 0 of the same 200 rolls hold on one step. RESTART on step 4 still loops four steps:
web/test.mjs has both.

**Not mended, and the owner's to say.** 53 of the 200 rolls still keep the playhead on four steps or fewer: a
RESTART or a JUMP back early in the page, two steps that send it to each other. That is what those functions do when
they are put there by hand. Whether the dice and GEN should go on writing them is a question of the design, asked.

**The pages.** The drag was not seen to fail: a drag across pages of the strip sets the loop to those pages by events
made in the page and by the pointer itself, stopped and playing, with a whole last page and a short one (0/64 ->
1/32 -> 0/64 -> 1/48). What the owner sees is not yet known. Shift or Cmd and a click on a page was never there; it
is now: the loop reaches that page too, with every page between, since a loop is one run of pages.

## 163. The dice held for a second and a half; FN rolled only when shown; SET ONLY

The owner, on 162's question and after: the dice's hold "works too fast" (it rolled every row at the 300 ms hold
window, so a slow click rewrote the page: the likeliest source of the functions and ratchets of 162); FN is not to be
rolled with the rest unless it is the row in view; and Gen wants a scope of only the steps that have the row's value.
Two questions were asked and answered: the scope is a switch of its own beside PAGE | ALL, and a roll of FN made on
purpose may write any function.

**The hold (web/js/main.js, `seqDiceBtn`, `seqCharge`, `seqChargeTick`, `seqDiceFx`).** A click still rolls the row
shown, on the release. A hold shows nothing for the hold window, then builds until a second and a half after the
press (`DICE_MS`), and only then rolls every row. Let go before, and nothing is rolled; it is said. While it builds:
the dice fills from its foot in the track's colour and tumbles faster; the steps that will be rolled (those with
notes) fill from the foot, restless; the well beside the steps says HOLD over a bar that fills. As it rolls (the
owner, on the first version's band crossing the steps: "weak"; it "should be something flashy, quick, powerful"): the
whole block of steps is solid white, the track's colour, white again, inside an eighth of a second, with a ring going
out from it; then nothing. (A second version had every column split and leave after the flash; the owner: the bars
"should be gone in an instant". They are not drawn.) The well says ROLLED. In the large view every dice whose row
will be rolled fills, and the build stops above the FN row when FN is left.

**FN.** A roll of every row leaves FN unless FN is the row shown; in the large view, unless the dice held is FN's
own. Its ROLL button rolls every row but FN. A click on the dice with FN shown, and Gen on the FN row, write any of
the ten functions, RESTART and the JUMPs too: the owner's choice, made knowing 162's count of short loops.

**SET ONLY (`genIsSet`, `genSetAt`).** A switch beside PAGE | ALL, on the GEN tab alone. On, Gen writes only the
steps of the page (or of every page) where the row shown has a value: a note for NOTE, VEL and LEN; a nudge off the
grid; a chance under 100; a condition; a ratchet over 1; a function. A value on a step with no note counts. The
steps are read as a press begins, so a function turned through NONE does not drop its step from the press. EMPTY TOO
is dark while it is on; it is dark itself for EUCLID, which places notes. The pad draws the steps it leaves in grey.
Tools do not take it, and the dice do not: they roll the page's steps with notes, as before.

**Seen in the page** (track 2 of a new project, six steps with notes). A hold let go at 1.1 s: the clip unchanged,
"LET GO EARLY". A hold kept: rolled 1.52 s and 1.55 s after the press. VEL shown: "EVERY ROW BUT FN", every function
still NONE. FN shown: functions written. The build read from the page's own pixels at 0.6, 1.0 and 1.45 s: only the
six columns with notes filled, higher each time. The roll, frame by frame with the clock held: the block solid in the
track's colour at 55 ms with the ring round it (looked at); and by its pixels, the block filled from 10 to 100 ms after
the roll was seen and nothing of it left from 118 ms on. Large view: VEL's own dice held leaves FN, FN's own takes it. SET ONLY with a function on two of the six
steps: those two written, the four left; off: six. A row with nothing set: nothing written, and said so.

**Not done.** The Move has no dice and no Gen yet: nothing of this is there.

## 164. A step's value cleared, a step cleared, steps cut, copied and pasted in the page

The owner: off the NOTE row there was no way to take a value off a step again, and no way to empty a step whole,
since a click only takes its notes and keeps the rest (a ghost step). Asked what could be done; three things were
chosen: a double-click clears a value, a right-click clears, and steps are cut, copied and pasted by the keys. A click
that takes a step's notes goes on keeping its values: the owner's word.

**What "cleared" is: one new command, STEP_UNSET (core/cmd.def 110, core/cmd.c).** One value of a step back to the
track's own, as a step never set has it: chance, condition, ratchet, function (with its amount), amount, slide, mute
from the track's default trig; velocity 100, the track's own length, no offset on the step's notes (one pitch alone
for a kit's pad). A step with no note loses its own of the three. The page had no way to say this: the track's own
values are the engine's.

**In the page (web/js/main.js).**
- A double-click on a step in a value's row clears that value (`seqTap` makes two clicks on two steps two clicks).
  A bar dragged out below its row clears too, and painted across clears each step it passes.
- A right-click on a step opens its list from every row and from the numbers, no longer the NOTE row alone. In it:
  CLEAR and the row's name (in a value's row), CLEAR NOTES (as CLEAR was), CLEAR STEP (the engine's STEP_CLEAR, which
  the page had never sent: notes, values, locks), CUT, COPY, PASTE. One of several chosen steps: all of them.
- Steps chosen, then Cmd or Ctrl with C, X, V, and Delete or Backspace. A step is taken whole (web/js/view.js,
  `stepsTake`, `stepsPut`: as the Move's cb_take and cb_put): notes with their offset, trig values, a noteless step's
  own values, locks. Several keep their places from the first and are pasted from the first chosen step on, over
  what is there; one past the clip's end is left; on another track the locks stay behind, and it is said.
- Which thing the keys mean: steps, while they were what was last chosen (`stepsHeld`); a device's header or body
  pressed after takes the keys back, and Escape lets the steps go.

**Found on the way.** STEP_CLEAR and STEP_UNSET were not in the page's list of clip edits (web/js/cmds.js, `EDITS`),
so each went on with the undo step before it: Delete after a paste was undone together with the paste. Both are in
the list now.

**Tests.** web/test.mjs: steps copied and pasted are the same steps (notes, offset, trig, own values, a lock), the one
past the end left; each value let go is the track's own again and a noteless step is empty after; a step cleared holds
nothing; the two commands begin a step of undo. In the page (track 2 of a new project): a velocity dragged to 116 and
double-clicked back to 100; a ghost velocity drawn and dragged out below, gone; a chance and a function set and
double-clicked away; two clicks on two FN steps set both; copy, paste, cut, Delete and undo by the keys, Delete undone
by itself; two steps copied and pasted three apart; the list opened from the VEL row and from the numbers, CLEAR VEL
and CLEAR STEP picked.

**Cut did nothing (the owner, the same day: "Cutting a step does not work, the step still exists").** Reproduced on
the kit of a new project: a step chosen in the strip under the rack by Shift and a click, then Cmd+X: "CHOOSE A STEP
FIRST", and the step as it was. Only the numbers' row (`seqPick`) had said that steps were what was chosen; the strip
under the rack, the lanes, the large view and the arrow keys choose through `lockPick` alone. `stepsHeld` is set in
`lockPick` now, and the large view counts though it lies over the session (`bigKey`). Seen after: Shift-click and
Cmd+X cuts in the strip and in the large view, undo puts it back; a hold, the arrows, copy, paste and Delete; CUT in
the strip's right-click list.

**A kit: for the chosen pad alone (asked; the owner: "on both move and the GUI it should take only the pad").** Until
then a kit's step was taken with every pad's notes, in the page and by the Move's Copy and Delete with a step. The
rule, the same in both (web/js/view.js `stepsTake`, `stepsCut`, `stepsPut` with a pad; core/ctl.c `cb_take_here`,
`pad_off`, `cb_put`):
- Taken: the chosen pad's note, the step's trig values, and the locks of the pad's own devices (what it holds, its
  layers, its routing).
- Cut, and in the page Delete and CLEAR STEP: the pad's note and those locks come off. Another pad on the step keeps
  its note, its locks and the step's values, which are every pad's there. No other pad there: the step is cleared whole.
- Pasted: onto the pad chosen now, at the step, over that pad's own. The step's values come along only where no other
  pad has a note. The locks are pasted only onto the pad they were taken from: they name its devices.
- On the Move, Copy or Delete with a step pastes when the chosen pad has nothing there, though another pad may.
- A page of steps copied or moved (Loop Mode) is still every pad's.
Mine to say, not asked: Delete and CLEAR STEP follow the same rule, so a kit has no gesture that empties every pad
of a step at once. Tests: web/test.mjs (a kick taken beside a snare, pasted beside one, alone, and onto another pad;
cut beside one and alone), tests/kitclip164.txt on the Move's simulator, and in the page: Cmd+X on step 5 of the new
project's kit leaves pad 2's note and the step's chance, Cmd+V on step 6 puts the kick there, undo twice puts both back.

**A click-off in the page still keeps the step's values.** The owner thought of having it clear the step whole, as the
Move does and as Elektron's machines do (there a trig taken off loses its locks; a trig mute or a lock trig is their
way to keep them), and decided: "Lets keep as a toggle for now". (Changed the next day: 171.)

**Not the same on the Move, and left so.** There a click on a filled synth step sends STEP_CLEAR: it empties the step
whole, where the page keeps its values. Asked; the owner: "Leave the Move". The Move has no single-value clear;
STEP_UNSET is there for it.

## 165. FEVER DREAM: the owner's visualizer as SCOPE's eighth kind

Asked: the owner's own visualizer (a page of his, made with ChatGPT: `fever_dream_visualizer_v6.html`, 15.6 MB, its
paintings inside it) "implemented and working with our scope device under a new 'Fever Dream' mode". His answers to
four questions: "a dropdown to select the art direction", "either audio reactive or midi reactive to respond to the
notes in the track", "a living psychedelic demoscene engine. Not a collection of Winamp-style visualizer presets, but
an interconnected universe of hallucinations where the imagery has its own autonomous behavior and the music influences
its consciousness"; beside SPEED and REACT a MADNESS knob, an EVOLVE knob and the colour palettes (not the buttons for
its fits: those stay its own); on the Move "Painted pictures too"; "All four styles".

**The engine (core).** SCOPE's KIND has an eighth word, FEVER DREAM (`SC_FEVER`), and SCOPE four more values, its
sixteen now (all an effect has room for): MADNESS (0..100%, 45), EVOLVE (0..200%, 100), ART (ONEIRIC, HYBRID, CINEMA,
PROCEDURAL: the file's own ART DIRECTION list) and PALETTE (AMBER, MONO, GOLD, GREEN, BONE, RED: its PHOSPHOR list).
The first values are the file's. A project from before reads the four at those (tools/basicstest.c). The engine draws
nothing of it. `x_scope_art` gives what moves it: the level and three bands as a browser's analyser gave them to the
file (`sc_fever_hear`: 35..180, 180..2400, 2400..12000 Hz, each bin in dB on -100..-30, the band's RMS; the level the
RMS times 2.6), the track's newest note (`d_note_last`: how many there have been, pitch, how hard, held; any track's,
a kit's hits too), the song's beat and tempo, and 256 of the newest frames of the sound.

**The page: the file itself.** Nothing of the visualizer is rewritten. It is copied as it is to `web/fever/dream.html`
and run out of sight in a frame of its own (web/js/fever.js), loaded when a FEVER DREAM is first shown and let go a
minute after the last. Its own loop is stopped and a frame is asked for each time SCOPE draws; its analyser is one of
ours, so its own code reads the track; the track's notes are given to it as MIDI; its controls are set from SCOPE's
(SPEED 0..250%, REACT as its SENSITIVITY 25..250%, MADNESS, EVOLVE, ART, PALETTE; FREEZE is its PAUSE); the song's
beat is its clock while the song plays, so its scenes change on the bar. Its picture is made at the size it is shown
(its own shape, 256 by 136, at most 512 across) and copied into SCOPE's well. A newer file of his goes in by replacing
that one, if it keeps the names fever.js looks for (`frame`, `getLevels`, `pulse`, `readControls`, `midiMessage`).
- FOLLOWS is "audio or MIDI": LEVEL gives it all three bands and the wave, BASS the bass alone, HIGHS the highs alone,
  NOTE no sound at all, the notes only.
- The settings column: KIND, SPEED, REACT, FOLLOWS, ART; a second column, only in this kind, MADNESS, EVOLVE, PALETTE.
  No SHAPE and no SYNC in this kind. The device is 479 wide open (393 for the other kinds).
- There is one of it in the page. A device and its large view in sight at once are the same dream, moved once a frame
  at the larger size; two FEVER DREAMs in sight at once are one dream too, the first's.
- The Move's own server sends files up to 32 MB, so it serves this one to a page opened from the Move.

**The Move: its paintings, walked (core/fever.c).** The Move cannot run the file. tools/fever_bake.py takes the fifty
paintings the file's ONEIRIC way walks between, and the 116 pairs it may walk along, and writes core/fever_art.h: each
at 128 by 68, sixteen levels a dot (636 KB of source, 218 KB in the program; not in the page's engine). The Move's
screen dithers them four by four in one colour, as the file dithers its own. What is kept of the file's behaviour: it
walks by itself along the pairs, melting one painting into the next; every eight bars it leaves for another part of
the dream; it bends all the time, further with MADNESS; the bass and level push it; a note (FOLLOWS NOTE) or a hard
hit sends a ring out and turns its look to the note's pitch; on the fifth beat of every eight it may have a fit (a
third eye opens, it shakes, it folds into its mirror). ART on the Move: ONEIRIC walks the pairs, HYBRID holds one of
the fourteen first paintings at a time, CINEMA loops the twelve frames of one of the three moving paintings.
MOTION, SCOPE's second page, is KIND, SPEED, REACT, FOLLOWS, SHAPE, MADNESS, EVOLVE, ART; each is said.

**Not the same on the Move, mine to say:**
- PROCEDURAL has no painting: the file draws it by code (about 3,000 lines, its two older engines), which is not on
  the Move. There it walks as ONEIRIC does.
- The walk melts by a warped fade. The file's ONEIRIC morphs along stored flow maps and grows a reaction pattern over
  the picture; neither is on the Move.
- PALETTE is not on the Move's pages: its screen has one colour.
- MADNESS, EVOLVE and ART are on MOTION in every kind, and do nothing outside FEVER DREAM (the Move's pages have no
  way to hide a value by kind; SHAPE is the same for WAVE and XY).

**Size.** The page grows by 15.6 MB (the file, read only when FEVER DREAM is shown), the Move's program by 218 KB.

**Seen.** The page's own check (`fdSelfTest.fever()`, on a fresh silent page): the file loads, draws and moves by
itself; the sound's level reaches it and a note is counted, held and let go; each ART draws and moves; the six
palettes are six colours; FREEZE holds it; 315 folded, 479 open, the four new settings in the column. By eye: the
device, the large view in each ART, the notes moving it, and the device and large view together. The other seven
kinds' check passes as before. The engine: tools/basicstest.c (the four values, the bands for 441 and 80 Hz, the note,
an older project). The Move's simulator: tests/fever165.txt (KIND steps to FEVER DREAM and stops there, MOTION's eight
said, a shot quiet, with a note, and in each ART).
Not seen: on the Move itself, in a page opened from the Move, in a browser without WebGL 2 (the file has its own
fallback), on a phone.

## 166. SCOPE's values locked on steps, and FEVER DREAM's SCENE

The owner: "Also on the scope can you add a lockable option for forcing a scene change, and also a dropdown option to
select a scene. All these should be step lockable. Also I locked the pallete and Follows parameters and while playing
back the colors never change." And: "All the scope parameters should be lockable so you could use them to help drive
a visual sequence."

**The fault, found by doing it.** A lock put on a step through the page (step chosen, PALETTE picked from its list)
was written, and the engine played it. What did not follow was the picture, in two ways:
- In the page a step stays chosen after a value is locked on it, and with a step chosen the page shows that step's
  values on a device's controls. FEVER DREAM's picture read the same values, so for as long as a step was chosen it
  stood at that step's PALETTE and FOLLOWS however the song played: 44 readings in 44 one colour. With Escape pressed
  first the same locks did play.
- In the engine SCOPE's picture numbers (the wave, the looks, what FEVER DREAM is given, the Move's own drawing) were
  made from where the values stand, never from what a lock holds: a lock on KIND, SHAPE, SPEED, REACT, FOLLOWS, FREEZE,
  TIME, GAIN, CHANNEL or TRIGGER changed no picture anywhere.

**Now.** Every one of SCOPE's sixteen values, locked on a step, reaches the picture while the lock holds.
- The engine: `x_ins_now(track, place)` gives an effect's values as they play (what a step's lock or a lane holds,
  over where they stand). SCOPE's two picture makers, the choice between them (KIND), and the Move's FEVER DREAM read
  that. A lock on KIND draws that kind for as long as it holds.
- The page: SCOPE's picture reads what plays (locks, lanes, the track's modulators) while the song runs, a step chosen
  or not. The song stopped, it reads the controls, so a chosen step shows what it will look like. Its KIND is the
  engine's at every moment (the engine draws the other kinds).
- A lock holds as every effect lock does: from its step to the track's next trig (a note, or another step with locks).
  The page was told an effect's lock from a note-less step for as long as the song ran, after the engine had let it
  go (a control stood at RED while the sound and picture were back at AMBER): it is told what holds now.

**SCENE.** SCOPE has sixteen values, which is all an effect holds, and FEVER DREAM uses none for SHAPE. So in FEVER
DREAM SHAPE's value is SCENE, one list for both things asked: AUTO, NEXT, then the visualizer's twenty-nine scenes by
their own names, THE AWAKENING to IMPOSSIBLE FOLD.
- AUTO: it wanders by itself, a new scene every eight bars (as before).
- A scene by name: it goes there and stays (in the page this is a click on that scene in the visualizer's own bank,
  which ends its AUTO there too).
- NEXT: it leaves for another scene, once each time NEXT comes: picked from the list or pressed on the NEXT key, or a
  step's lock playing. Two steps running locked to NEXT are two changes (the engine counts each, `SC_FNEXT`). At NEXT
  it goes on wandering as AUTO does.
- Locked on a step: NEXT changes the scene each time that step plays; a name goes to that scene there. When the lock
  lets go the value is the stored one again (AUTO wanders on from where it is; a stored name is gone back to).
- The page: SCENE's list under PALETTE, a NEXT key beside FREEZE (with a step chosen it locks NEXT there). The scene
  it is in now is named in the picture's help.
- The Move: knob 5 of MOTION is labelled and said SCENE in this kind ("Scene: THE HUNGER"). A third page, DREAM,
  holds FEVER DREAM's own together: KIND, SCENE, ART, PALETTE, MADNESS, EVOLVE, FOLLOWS, FREEZE. PALETTE is there so
  it can be locked from the Move (its own screen has one colour; a page shows it).
- In the other kinds SHAPE has its three as before; out of FEVER DREAM with a scene chosen it is the new kind's first.

**Mine to say.**
- "A lockable option for forcing a scene change" and "a dropdown to select a scene" are one list here, not two
  values: there is no seventeenth value to give (an effect's values are sixteen in the project file, the locks' mask
  and the outside devices' ABI).
- On the Move a scene by name begins at the painting the visualizer begins it at. Its first eleven have their own;
  the other eighteen begin at the face there too, and what sets them apart in the file is drawn by code, which is not
  on the Move. They look alike on its screen.
- The scenes' names are written in the engine and the page (`FD_SCSCENE`, `SC_SCENEW`). A newer file of the owner's
  with other scenes needs both lists changed with it.
- NEXT in the page is the file's own next (it has SHUFFLE on, so the next is another at random); on the Move it is a
  painting of another part of the dream.
- Seen and left: a lane that plays by itself reaches an effect's picture and what the page is told, and does not
  reach its sound (`x_insert_one` reads a trig's hold only). Not looked into here.

**Seen.** The engine (tools/basicstest.c, eleven checks): PALETTE, FOLLOWS and MADNESS locked are the values while the
step holds and are let go at the next trig; the page is told once, then not at all; KIND locked draws PLASMA and its
third shape, then FEVER DREAM again; thirty-one scenes by name, three shapes in another kind; NEXT by hand counts
each time, NEXT on two steps running counts twice, a name counts none. The page (`fdSelfTest.scopeLocks()`, a fresh
silent page, every lock made by presses on the step row, the lists and the key): three PALETTE locks with the last
step still chosen play as six colour readings, not one; stopped, the chosen step's BONE is shown; SCENE's list has
thirty-one; THE HUNGER by name; NEXT twice gives two other scenes; NEXT locked on steps 1 and 9 gives six scenes in
two bars; names locked on steps 3 and 11 give those two. The Move's simulator (tests/scopelock166.txt): "Scene:" said
on MOTION, a scene by name shot, DREAM's eight, three locks made with a step held ("Lock, Palette: MONO", "Lock,
Scene: NEXT", "Lock, Scene: THOUSAND EYES"), played.
Not seen: on the Move itself, in a page opened from the Move, a lock made on the Move showing its colour in a page.

## 167. A lock is shown on every kind of control, a step chosen or not

The owner: "If I lock a button or enum it needs to visually communicate that it is locked, otherwise there's no way
to tell to the end user." And: "knobs are good at presenting that they have a lock on a step, but if you have no
steps selected, there's no visual communication to say that a knob has a lock on one of the steps in the current
clip which would also be helpful."

**Before.** A knob locked on the chosen step had a small square in the track's colour beside it and its value in
that colour. A key (FREEZE) or a list (PALETTE) locked on the chosen step looked as it always does. With no step
chosen nothing in a device said that any of its values was locked anywhere in the clip.

**Now, one sign for all of them** (docs/shots167/lock-signs.png): a square four dots a side, in the track's colour.
- FILLED: the value shown is a lock's: the chosen step's, or with no step chosen the one playing at this moment.
- HOLLOW: the value is locked on some step of this clip, and what is shown is where it stands. So with no step
  chosen every locked control has the hollow sign, and with a step chosen the ones locked elsewhere have it.
- Where: beside a knob (as before), at a slider's top, in the top right corner of a key or a list. Of a row of keys
  the lit one has it; a switch has it lit or not. On a lit key it has a corner of the paper's colour under it.
- Said, in the control's help in the Info box: "Locked on step 3: Alt-click or REMOVE LOCK takes it off", "Set it to
  lock it on step 5", "Locked in this clip on step 3", and with no step chosen "Locked on steps 3 and 11 of this
  clip. Choose a step to see or change its lock". Knobs say the same.
- Alt-click on a key or a list takes its lock off the chosen step, as it does on a knob (REMOVE LOCK in the
  right-click list was there already).
- How: a control's right-click list now says whose it is (`pmenu`), and the page's two shared drawers (`hit`,
  `button`) show and say the lock from that: forty-three keys and lists across the devices in one place, with the
  seven lists that draw themselves. `params` gives each value the steps that lock it (`at`).

**Mine to say.**
- A device's own drawn controls that are neither a knob, a slider, a key nor a list (a picture dragged on, EQ8's
  bands, GRIII's XY) have no sign yet where they had none before.
- The Move's screen marks a step that holds locks (a triangle, a tick, their count) and has no sign on a value.
  Not changed here: what the Move's knob row should show is the owner's to say.

**Seen.** The page's own check (`fdSelfTest.lockSigns()`, a fresh silent page, a SCOPE's PALETTE list, FREEZE key and
MADNESS knob locked on step 3 by presses): none before; filled on all three with step 3 chosen; hollow on all three
with step 5 chosen and with none chosen; the three helps say where; Alt-click on PALETTE takes its lock off and
opens no list. KIND, not locked, has no sign throughout. `fdSelfTest.scopeLocks()`, `fever()` and `scope()` pass as
before. Not seen: each of the forty-three sites by eye (they share the two drawers), a phone.

## 168. The lock sign is faint, but for a lock on the chosen step

The owner, of 167's signs: "can you make it a different color when I don't have a step selected, make it maybe 30 %
transparent so it doesn't pop out and theres an obvious difference when I do have a step selected". And then: "when I
have a step selected, the parameter lock icon should remain faint unless it has a lock on the selected step".

**Now** (docs/shots168/lock-signs-faint.png: step 3 chosen, where the three are locked; step 5 chosen; none chosen).
A lock sign has all of its colour in one case only: a step is chosen and this value is locked on it (the filled
sign). In every other case, locked on other steps with a step chosen, or no step chosen, it is drawn with three
tenths of its colour, the rest the panel showing through. Filled and hollow mean what they meant. One number
(`LOCK_FAINT`).

**Mine to say.** "30 % transparent" read to the letter is seven tenths of the colour left. Both were drawn and looked
at: at seven tenths the sign is nearly as bright as the full one, which is not the "obvious difference" asked for, so
three tenths was taken; the owner on seeing it: "That's good". `fdSelfTest.lockFaint(0.7)` shows the other on a
running page.

**Seen.** `fdSelfTest.lockSigns()` on a fresh silent page: all of 167's readings, and the sign's dot both with step 5
chosen and with no step chosen under seven tenths as bright as with step 3 chosen.

## 169. LIGHTHOUSE: a film of the owner's as SCOPE's ninth kind

The owner, of a film he made with his Dreamloop (a journey down a tunnel of pictures that become one another, in two
tones): "I created this evolving morphing animation which I would like to turn into a visualizer for the scope device.
It should react to audio or notes, and also be able to morph between colors. The whole animation is two tones." Asked
how it should react: "I want you to get creative, takes this imagery and use it to create something new and dynamic."
Colours: a palette that glides when changed by hand or by a step's lock, and one entry that goes through them all by
itself. Its name: LIGHTHOUSE. "I will have more of these", this one film for now. "Pixel resolution should be 512×272".

**Now** (docs/shots169/lighthouse-page.png: the large view, BEAM in MONO, RINGS in GREEN, STORM in RED, BEAM in AMBER;
docs/shots169/lighthouse-move.png: the Move's screen, tests/lighthouse169.txt's five shots).
SCOPE's KIND has a ninth, LIGHTHOUSE. The film is not played back: it is travelled and lit.
- **The journey.** It goes forward by itself at SPEED. What FOLLOWS hears (the level, the bass, the highs, or the
  track's notes) pushes it on, by REACT; a hit sends it forward in a rush. The film's end is joined to its start.
- **LIGHT** (in SHAPE's place): BEAM, two beams turning about the middle, once every two bars while the song plays;
  RINGS, a ring of light sent out from the middle by each hit; STORM, dark, each hit lightning, a hard one turning ink
  and paper about for a moment. With nothing heard for two and a half seconds it makes a light of its own.
- **MADNESS** bends it: a hit pulls the picture nearer, it breathes, past a fifth it ripples outward, and past two
  thirds it folds into its own mirror every other two bars.
- **PALETTE**: its two tones are a pair, AMBER, MONO (the film's own, from his look), GOLD, GREEN, BONE, RED. Changed,
  by hand or by a step's lock (166), the picture glides from one pair to the next, EVOLVE setting how fast. A seventh,
  CYCLE, goes through them all by itself, a pair every four bars. Only LIGHTHOUSE has CYCLE: put into FEVER DREAM the
  palette is its first again.
- **FILM** (in ART's place): TUNNEL WHITE, the one film; the list is there for the next.
- It stays two tones whatever is done to it: the film is kept grey, with the look he chose in Dreamloop baked in, and
  is dithered last, four by four, at the size it is shown.
- **Its size.** It fills the room it is given, in the device's well and in the large view (below, "It fills").
- **The Move** draws the same journey, lamp and bending from a small copy of its own (128 by 68, sixteen greys, six
  pictures a second, crossfaded), lifted in brightness for a screen of few dots. PALETTE is said and kept, and shows
  nothing on a screen of one colour. Without its film file the screen says NO FILM.
- The Info box says what it is doing, and every change is spoken: "Light: RINGS", "Film: TUNNEL WHITE", "Palette:
  CYCLE".

**How a film is brought in.** `python3 tools/film_bake.py CLIP_FOLDER NAME` reads a Dreamloop clip folder (its grey
frames, its look) and writes `web/film/NAME.mp4` for the page (every frame, grey, 512 by 272, shown by seeking, never
played) and `web/film/NAME.fdm` for the Move. One line then in the engine's table (`FD_SCFILM`, `FD_SCFILMFILE`,
`SC_FILMS`) and one in the page's (`SC_FILMW`, `LIGHT_FILMS`). This film: 768 frames at 12 a second, 9.2 MB and 1.7 MB.

**Mine to say.** The owner left how it reacts to me: the journey, the three lights, what MADNESS does, a light of its
own in silence, are mine, and his to change. So are: LIGHT in SHAPE's place and FILM in ART's; the name TUNNEL WHITE,
from the file's; CYCLE's four bars a pair; the brightness lift on the Move (1.7 times). The film is his own work; what
terms it goes out under is his to say, as FEVER DREAM's paintings are (165), and no licence text was written for it.
The package grows by about 11 MB.

**Seen.** `fdSelfTest.lighthouse()` on a fresh silent page: the film loads (768 frames); every dot of the picture is
one of two colours, MONO's being his look's ink and paper to the number; it goes forward by itself and stands under
FREEZE; with FOLLOWS at NOTE four notes are five hits and the journey 48 frames in the time it went 14 alone; each
LIGHT draws and moves; the six pairs are six colours and a change is seen part way; CYCLE is PALETTE's seventh of
seven; KIND has nine; the device is 479 wide open. `fdSelfTest.fever()` after it, on a fresh page: passes, six
palettes. `tools/basicstest.c`: six lines on the kind, its words, its limits, what moves it, a lock.
`tests/lighthouse169.txt` in the simulator: the kind reached and said, past the last it stays, the film drawn (the
new `lit` check: 2048 dots; with the film taken away 845 and the check fails), each LIGHT said and shot, PALETTE to
CYCLE, MADNESS, a lock of PALETTE on a step. Not seen: an iPhone or iPad (a film's frames are given to a picture
there only once it has been started, which the page does, silent; untried), and Safari.
`make check`: 1416 ok, all passed.

**It fills** (docs/shots169/lighthouse-fill.png: the large view; the device's well, twice its size; the well under an
open large view. lighthouse-page.png is of before this). First it was shown whole, in the film's own shape, 512 by
272 in the large view, with dark at its sides. The owner: "When expanding, the image should fill up the space, it's
fine if it gets cropped a bit", and: "the image doesn't fill in the device. Let me know if there's a better resolution
I could render these at so it fills the device box." Now the film covers its place, in both: its middle is kept and
what is over at the top and bottom is left out. Each place gets a picture of its own, made and dithered at that
place's size, of the one journey (a dithered picture made smaller is no longer one: the well under an open large
view was such, and is its own now).
- What is left out of this film, 512 by 272 (1.88 to 1): in the device's well, 298 by 122 dots (2.44 to 1), 23
  hundredths of its height; in the large view, 274 dots high and as wide as the window gives, 21 hundredths with
  OPTIONS open and 37 with it folded, in a window 1100 dots wide.
- The answer given him: a film made at 640 by 264 (2.42 to 1, both numbers whole eights) fills the device's well
  with two of its rows left out, and nearly fills the Move's picture (128 by 51, 2.51 to 1). The large view is as
  wide as the window, so no one size fills it at every width.
- `tools/film_bake.py` took only a film that came down to 128 by 68 by whole dots. It takes any size now (the
  Move's copy 128 across, brought down by area): a 640 by 264 clip of eight frames, made for the purpose, baked to a
  640 by 264 film and a 128 by 53 one; both then removed.

`fdSelfTest.lighthouse()` again on a fresh page, filled: passes, two colours and no more. `make check`: 1416 ok, all
passed.

**FADE, in place of CYCLE.** The owner: "Can you add an option where it will auto fade the pallete over some amount of
bars?" CYCLE went from pair to pair every four bars, the number fixed, each change a glide at EVOLVE's speed. In its
place PALETTE has five entries after the six: FADE 1 BAR, FADE 2 BARS, FADE 4 BARS, FADE 8 BARS, FADE 16 BARS. In
one of them the two tones go through all six pairs by themselves, evenly from each pair to the next in that many
bars: by the song's place while it plays, at its tempo while it stands. It is still two tones at every moment. Being
PALETTE's values they are locked on a step as any is, and said ("Palette: FADE 4 BARS"). Wherever CYCLE is written
above, read these. Mine to say: that the bars are entries of PALETTE and not a control of their own (SCOPE's sixteen
values are all taken; `FD_INSP` is 16), the five lengths, a bar counted as four beats, and that it goes through all
six in their order and not between two chosen ones.
Seen: `fdSelfTest.lighthouse()` on a fresh page: in FADE 1 BAR, the song standing at 120, the ink a third of a
second, a second and 1.6 seconds in is 248,183,96, then 241,205,151, then 233,226,214, on its way from AMBER to
MONO, and every dot still one of two colours; PALETTE's list has eleven, the last FADE 16 BARS, which fits its
button. `tests/lighthouse169.txt`: each of the five said in turn, FADE 8 BARS locked on a step.
`tools/basicstest.c`: eleven in LIGHTHOUSE and six in FEVER DREAM, a FADE put into FEVER DREAM is its first palette.
`make check`: 1416 ok, all passed.

## 170. ZOETROPE: the owner's loops as SCOPE's tenth kind

The owner, of nineteen clips he made with his Dreamloop: "I have a number of short 2 or 4 bar loops rendered at
640×264 in the sega genesis palette using full colors with a pixel size of 2x. I'd like to add another scope mode that
reacts to audio and notes, in which case it should change randomly change which loop is playing. Also maybe provide
options to remap to other palettes. And also maybe options to change the speed of the loops. Please get creative with
this and have fun."

**Now** (docs/shots170/zoetrope-loops.png: the nineteen; zoetrope-page.png: the device; zoetrope-palettes.png: two
loops in their own colours, then one in AMBER, HEAT, ICE, NEON, NEGATIVE and HUE SPIN; zoetrope-large.png: the large
view; zoetrope-move.png: the Move's screen, tests/zoetrope170.txt's five shots).
SCOPE's KIND has a tenth, ZOETROPE. One loop plays at a time, round and round, in colour, and fills its place as
LIGHTHOUSE does (169).
- **LOOP** (in SHAPE's place): AUTO, NEXT, then each loop by name. In AUTO a hit of what FOLLOWS hears (the level,
  the bass, the highs, or the track's notes) changes the loop for another, by chance, none coming twice before all
  have come. NEXT goes to the one after, each time NEXT comes: by hand (the list, or the NEXT button), or a step's
  lock, which changes the loop each time that step plays (as FEVER DREAM's scene, 166). A loop named stays, whatever
  is heard; a step's lock on a name shows that loop while the step holds.
- **REACT** is how readily a hit changes it: at 100 % every hit, lower a hit only after the loop has played a while
  (at 70 %, as first set, most of a beat; at 50 %, two beats), at 0 % never.
- **EVOLVE** changes it by itself: OFF, or every 16, 8, 4 (as first set), 2 or 1 bars, by the song's place while it
  plays and at its tempo while it stands.
- **SPEED** is one of five rates: 1/4X, 1/2X, 1X (as first set: as he made it), 2X, 4X.
- **SYNC** keeps a loop's bars the song's, at any tempo: where the song is says where the loop is. Off, a loop plays
  at its own twelve frames a second. A loop's bars are its length at 120 beats a minute: 1, 2, 4 or 8.
- **CUT** (in ART's place) is how one loop gives way to the next: CUT at once, DISSOLVE dot by dot, BLINDS in upright
  strips, SCATTER in blocks; the three in a fifth of a second.
- **MADNESS**: a hit pulls the picture nearer, tears rows of it sideways and pulls its red and blue apart; past 40 %
  a hit may turn the loop to run backward (the next such turns it back); past two thirds a hard hit shows it in
  negative for a moment.
- **PALETTE**, its own twelve: OWN, the loops' colours as he made them; AMBER, MONO, GOLD, GREEN, BONE, RED, the six
  pairs, in two tones by how light a dot is; HEAT, ICE, NEON, a run of colours from dark to light; NEGATIVE; HUE SPIN,
  the colours turned round the wheel, once in eight bars, a hit pushing it on.
- **FREEZE** holds it.
- **The Move** plays the same loops from a small copy of its own (128 across, sixteen greys, six pictures a second,
  crossfaded), each loop's greys spread over dark to light for a screen of one colour. The loop, the cut, the speed,
  SYNC, the tearing, the run backward are the same; of PALETTE it shows NEGATIVE. Its own choice of loop is its own:
  the page and the Move each take their chances. Without the loops' file the screen says NO LOOPS.
- The Info box says which loop is playing and what each setting is doing. Every change is spoken: "Loop: SKULL",
  "Cut: DISSOLVE", "Speed: double", "Evolve: every 4 bars", "Palette: HEAT".

**His look, kept.** His export does three things to a picture: makes its pixels (size 2), changes its tone, and puts
each channel to eight levels through a four by four pattern. The loops' film has the first two in it and is kept in
smooth colour (one film of all nineteen, 320 by 132, 2016 frames); the page does the third itself, at the size it
shows, after PALETTE has changed the colours. So every palette but the six pairs is in the machine's eight levels a
channel, as his own is, and a picture is patterned in the page's own dots at any size. Compared with his export of
the same frame, the page's OWN differs only in which of two neighbouring levels a dot near a threshold falls to (the
film is compressed): seen side by side, not told apart.

**How loops are brought in.** `tools/loops.json` lists the clips and their names, in order. `python3
tools/loops_bake.py CLIPS_FOLDER` (it needs numpy and PIL) reads each clip's frames and look and writes
`web/loops/loops.mp4` (the page's, 8.9 MB), `web/loops/loops.fdz` (the Move's, 3.3 MB), `web/js/zoetab.js` and
`core/zoe_tab.h` (the loops' table for each). A loop is whole bars of 24 frames; a clip made at another pixel size
keeps its larger blocks. To add or take away a loop: change the list, bake, build. Thirty-one names is the most
(`SC_SHAPEMAX`); nineteen are in.

**Mine to say.** He left the design to me ("get creative"), so all of this is his to change: the name ZOETROPE; the
loops' names (from what each shows; his files are named by time and motion); LOOP in SHAPE's place and CUT in ART's;
what REACT, EVOLVE and MADNESS mean here; the four cuts; the five rates and that SPEED is steps; SYNC; a loop's bars
taken from its length at 120 and not from the bars written in the clip (some were made at 240, where two bars are
two seconds); the twelve palettes and their order; that no machine's name is in the product (his own colours are
OWN); the levelling of the Move's greys. The loops are his own work; what terms they go out under is his to say, as
the film's (169), and no licence text was written for them. The package grows by about 12 MB.
Not done: SPEED has no setting that runs backward by choice (MADNESS does it by chance); palettes do not fade from
one to the next as LIGHTHOUSE's do.

**Seen.** `fdSelfTest.zoetrope()` on a fresh silent page, all passing: the loops load (2016 frames); VINYL named is
the loop in the picture; every dot of OWN is one of the eight levels in each channel; it plays at 12 frames a second,
48 at 4X and 3 at 1/4X, and stands under FREEZE; each of the six pairs is two colours and no more, the other six in
the eight levels, NEGATIVE as light as OWN is dark; a loop named stays under four notes (four hits); in AUTO with
REACT at 100 % four notes are four changes to four other loops, and with REACT at 0 % none; NEXT goes to the one
after; DISSOLVE is seen part way and ends on the new loop; EVOLVE at 1 BAR changes it by itself in two and a half
seconds; SYNC on, it moves; the lists have 21, 12, 4 and 10; the device is 479 wide open. The pictures above were
taken from that page and looked at. `tools/basicstest.c`: six lines on the kind, its words, its limits, the rates and
bars, NEXT counted twice, a loop not carried into FEVER DREAM nor a scene into ZOETROPE. `tests/zoetrope170.txt` in
the simulator: the kind reached and said, past the last it stays, a loop drawn (`lit`), a note changes it, LOOP to
NEXT, STATION and SKULL, CUT, SPEED and EVOLVE said in their own words, PALETTE to NEGATIVE (shot) and HUE SPIN, a
lock of PALETTE on a step. `tests/lighthouse169.txt` no longer turns KIND past LIGHTHOUSE: ZOETROPE is there.
Not seen: on the Move's own screen (the simulator's only); an iPhone or iPad; Safari; a long session's memory.
`make check`: 1423 ok, all passed.

### 170b. More of it, the owner's asks the same night

The owner, of the first build: "There should be an option to randomly select the cut mode and also some morphing
palette modes, differentiating the 1-bit modes and the hue modes. Also options so like a note would cause color change
and a chord would cause the loop to jump. There should also be a random loop mode so it plays them randomly instead of
just cycling. There should also be a mode that both tracks notes and frequency." Then: "The options label should be an
icon which would look more nice." And: "When using the own pallete, it looks like there may be some anti-aliasing,
blurring on the video, the video should use a nearest neighbor algo to keep it looking chunky pixeling. And maybe offer
option to make more chunky pixely."

What was built. SCOPE has sixteen values and no room for more, so three of WAVE's, which ZOETROPE had no use for, are
its own in this kind (their ranges were already right): TRIGGER is HITS, CHANNEL is MORPH, GAIN is PIXEL.

- **CUT** has a fifth, RANDOM: each change takes one of the four by chance.
- **LOOP** has a third, RANDOM (after AUTO and NEXT, before the names): as AUTO, and each time the loop has played its
  length another plays by chance. A loop saved by name in the build of a few hours before is now the loop one before it
  (the list grew by one in front of the names; no project of that build is known to exist but the owner's own tries).
- **HITS** (COLOUR, LOOP, BOTH, CHORD; LOOP is as it was): what a hit changes. In CHORD the track's notes are heard
  whatever FOLLOWS says and are waited on a twentieth of a second: one note changes the colour, two or more together
  the loop; the sound's hits then change nothing (they still bend the picture).
- A **change of colour**: a two-tone palette goes to the next pair, a colour palette is turned a sixth of the way round
  the wheel, both glided. On the Move's one colour, light and dark turn about. Choosing a palette, or HITS put back to
  LOOP, lets those changes go: OWN is his colours again.
- **PALETTE** has two more: MORPH 1 BIT (through the six pairs) and MORPH HUE (through OWN, HEAT, ICE, NEON), each to
  the next in **MORPH**'s bars (1 to 32, 4 as first set). HUE SPIN turns once in twice MORPH's bars (eight as before, at
  4). A strip under the two lists shows the colours as they are now.
- **FOLLOWS** has a fifth in this kind only, ALL: the notes are hits, and the bass and the highs are each watched for
  hits by themselves; the bass pulls the picture nearer and the highs tear it and pull its colours apart.
- **PIXEL** (1X, 2X, 4X, 8X; on the Move 1 to 4 dots): how large the pixels are. Each is one colour, hard-edged, and
  the pattern is by pixel, so on the Move a pixel is all lit or all dark.
- **Hard pixels.** The blur he saw was real and had two causes: the film was 320 by 132, where a film keeps colour at
  half its size, and the page drew it at whatever size the box was, smoothed. Now the film is each of the loops'
  pixels two by two (640 by 264; 18 MB where it was 9), the page reads it back to 320 by 132, does the palette and the
  pattern pixel by pixel, and draws each pixel as a whole number of dots, never smoothed: one dot a pixel in the device
  at 1X, the middle kept and the edges left out where the room is not a whole number of them.
- **OPTIONS** is three small sliders and the fold arrow, in every SCOPE kind, where the word was written downward.
- The settings are three columns under five knobs (what is heard and what a hit does; the loops; the colours); the
  device is 543 wide open, which is what fits beside a sound's devices in the page as tested.

A fault found by its own test and mended: with the loop running backward (MADNESS), RANDOM changed the loop every
frame; a round is now the loop's length played, either way.

Mine to say, not asked: HITS, MORPH and PIXEL sit on WAVE's values (a preset or lock of TRIGGER, CHANNEL or GAIN made
in WAVE means something else if KIND is then turned to ZOETROPE); a chord is two or more notes within a twentieth of a
second; a change of colour is let go when a palette is chosen; PIXEL on the Move counts dots (1 to 4), not the page's
1, 2, 4, 8.

Tests: `tools/basicstest.c` `scope_zoe` (seven lines: the new words and counts, HITS, MORPH, PIXEL, FOLLOWS's fifth
here and nowhere else); `tests/zoetrope170.txt` hears HITS, MORPH, PIXEL (and shoots it large), FOLLOWS to ALL, LOOP
RANDOM, CUT RANDOM, PALETTE to MORPH HUE; the page's `fdSelfTest.zoetrope()` adds: COLOUR changes the colour and not
the loop, CHORD tells one note from three, ALL's menu and hits, RANDOM's rounds (a few, not one a frame), RANDOM cut's
ways, both morphs moving, 8X's rows a third as busy and no run under eight dots, the lists and the strip. Pictures:
`docs/shots170/zoetrope-options.png`, `zoetrope-move-pixel.png`.
Not seen: the Move's own screen; an iPhone or iPad; Safari; how the 18 MB film loads over the Move's Wi-Fi.
`make check`: 1424 ok, all passed.

## 171. A step taken off goes whole: its values and its locks with it

The owner, 2026-12-12: "I've decided removing a step should clear the locks instead of a toggle like Elektron which
will make it less confusing for users." This takes back 164's "Lets keep as a toggle for now".

What a click on a step that is on does now, in the page and on the Move alike:

- **A synth, a sampler, an audio track's steps**: the step is emptied whole: its notes, its own values (chance,
  condition, ratchet, function, slide, the velocity, length and offset drawn on it) and every lock on it. A click on it
  again is a new step with the track's own values. The Move did this already (STEP_CLEAR); the page sent NOTE_DEL and
  kept the rest, and now sends STEP_CLEAR.
- **A kit**: the step is the chosen pad's. Its note goes, and the locks of the pad's own devices (what it holds, its
  routing, its layers) with it. Another pad's note on the step stays, with its locks and with the step's values, which
  are every pad's there. The last pad off empties the step. The Move took the note and left the pad's locks while
  another pad was on the step; that is mended.
- **One note of a chord** taken out (the piano roll, a key with the step chosen) leaves the step as it is. The last
  note out by a toggle takes the step with it.

One rule in one place: `core/cmd.c`, NOTE_TOGGLE's taking-off. The page's kit steps, LANES, the clip's lanes, the
phone's steps and a note double-clicked in the piano roll all send it; the Move's kit click sends it now too
(`core/ctl.c`, `step_unfill`). `m_inst_pad` (`core/model.c`) says whose a device is.

Left as they were, each a different act from taking a step off:

- **A ghost step** is still made by holding an empty step and turning a value, and a hold still never clears a step.
- **CLEAR NOTES** in a step's right-click list takes the notes alone and says its values and locks stay.
- **A sliced sample's key pressed with steps chosen** changes which slice the step plays; the step keeps its values
  and locks (it sent two toggles; the first is a NOTE_DEL now).
- **Keys held, then a click** makes the step exactly those notes; in the page its values and locks stay, on the Move
  they go (STEP_CLEAR first), as before.

Mine to say, not asked: he said "the locks"; the step's own values go too, because the Move's click already took them
and a step that came back with an old chance or ratchet on it is the same surprise. On a kit, another pad's lock on a
step with no note of its own (that pad's ghost step) is not taken by a pad toggled off beside it; Delete and CLEAR
STEP still empty such a step whole (164).

The words: the step's tip ("clear it, its values and locks too"; a kit's: "the pad's locks too"), what is said ("STEP
3 OFF: NOTES, VALUES AND LOCKS. UNDO PUTS THEM BACK."), a line each in SEQ's and LANES's help.

Tests: `web/test.mjs` (a synth's step off is empty and undo puts it back; a chord; CLEAR NOTES still leaves a ghost
step; a kit's pad beside another pad; another pad's ghost step beside it), `tests/stepoff171.txt` on the Move's
simulator (it fails on the old code at the pad's lock).

## 172. Nine faults a review of the effects found, mended

`docs/reviews/AUDIO-FX-REVIEW.md` is a review of every audio effect, written in a critic's voice by another session
that measured each device on a native build. Asked: "The review seems to have found some real faults. Can you fix
these and test and verify on the Move?" Each fault below was first measured again here, on the code as it stood
(`tools/fxfixtest.c` built against the last commit: 14 of its 23 checks fail there), then mended.

| Device | What was wrong | Before | Now |
| --- | --- | --- | --- |
| CRUSH | with few levels left a quiet sound was rounded to nothing: a gate | a -12 dBFS sine at full BITS: silence | 0.249 out; silence in is still silence out |
| DELAY | as WIDTH opened the right side's sound was turned down, not crossed | right-only at full WIDTH: no echo; at 70 %: 10.5 dB under the left | the same echo as the left; at 70 %: 2.5 dB |
| DELAY | TIME turned under a held note read the line at whole frames | hash 49 dB under the note | 92 dB under |
| REVERB | SIZE turned jumped every comb's length at once | clicks 38 dB under a held note | 85 dB under (89 at rest) |
| DESTROY | DRIVE's curve is pushed off its middle and the push was left in | silence in: a steady 0.048 out, 0.36 at full DRIVE | 0 |
| DJ EQ | a band was what was left when a 12 dB filter was taken away | LOW killed: 60 Hz -4 dB; HIGH killed: 8 kHz -3 dB | -29 dB and -25 dB; an octave on, -53 and -67 |
| MOTION | took the tempo and not the song's place | its dip at 0.25, 0.62 or 0.06 of the beat by where it began | 0.25 every time |
| LIMIT | looked ahead by RELEASE: late by twice it; each side by itself; a turn of RELEASE restarted it | up to 200 ms late; the right untouched by a loud left; a 12.6 dB dip | 1.5 ms at any RELEASE; the right falls with the left; 0.1 dB |
| ECHO | PING fed each side's sound to its own line | a sound in the middle: the same echo on both sides | first echo left, second right |
| CASSETTE | the tape is 12 ms late and the dry sound it is blended with was not | 50 % MIX: -19.8 dB at 215 Hz | no hole (the dry sound waits 12 ms too) |

How, where it is not plain from the table:

- **CRUSH** (`core/fx.c`, `crush_run`) rounds as LOFI does: the levels lie either side of nothing, and under a small
  floor nothing comes out. This is the one mend that changes the sound at every setting, a little: the recorded
  scenes with CRUSH in them moved by 0.34 % of level at the most (3 % in a dying tail) and were recorded again
  (`make golden-update`). Nobody has listened to the new recording; `make golden-wav` writes it to `build/golden`.
  With CRUSH's old rounding put back for one run every scene was as recorded, to 0.0000 %: nothing else here moves
  a sound at rest.
- **DELAY** (`delay_run`): the left line takes `left * (1 - w/2) + right * w/2`; a sound in the middle goes in as it
  did. A sound hard on the left echoes 6 dB quieter at full WIDTH than it did (it and the right now share the line).
  The time is a double and arrives at whole frames (a float stopped short of a long time).
- **REVERB** (`reverb_run`): each comb is a ring with its length on the way to the one SIZE asks for, read between
  frames on the way, a fifth of a second at the most. At rest it is bit for bit the reverb it was.
- **DJ EQ** (`m_djeq`): three bands by 24 dB crossovers that add back to the sound (all three at half: 6.02 dB down
  at every pitch, to 0.01 dB). With every band at unity the sound passes as it came, and the change between that and
  the split takes 10 ms.
- **MOTION**: `ec_fx_motion_phase` (new, `ec_fx.c`), called from `core/elasti_fx.c` while the clock moves, as GATE
  goes by `x->beats`. With the clock still it runs on by itself.
- **LIMIT** (`m_limit`): the gain asked for falls at once and comes back at RELEASE's rate; the least of it over
  1.5 ms, averaged over the same, is the gain. The ceiling is exact (+18 dB into -6 dB: 0.5012 of 0.5012).

The Elasticat machines (DESTROY, DJ EQ, MOTION, LIMIT, ECHO, CASSETTE) are mended in this repository's copy,
`core/third_party/elasticat/`, each with a comment that says "Feverdream"; the Elasticat repository does not have
these changes.

Words: LIMIT's RELEASE and MIX, ECHO's MODE, CASSETTE's MIX, and TAPE ECHO's FEEDBACK, which now says that in its
top quarter with SAT up the echoes feed themselves (the review's "runaway": left as the device's character, the
words made true).

Not touched, each a decision and not a fault: whether CAT LOFI, CAT DELAY, CAT COMP, CAT CHOR and TREMOLO earn
their place beside the devices that do the same; DUCK keyed from another track (it needs routing and a way to choose
the track); PHASER's stage choices and default MIX; BLACKHOLE's range; REVERB's grain; the loudness of DRIVE, LOFI
and DESTROY as they come; longer times for DELAY.

Tests: `make fxfix-test` (23 checks, in `make check`); `make fxfix-move` builds the same for the Move.

What they cost, a block of 128 frames on this machine, before and now: LIMIT 0.48 and 0.59 us (its look ahead is
searched without looking through it); DJ EQ 0.63 and 2.91 us (twelve filters a side for two; 1.5 % of a block at the
Move's scale, inside the "medium" the registry already gave it); the rest within a tenth.

On the Move: `build/move/fd-fxfixtest` (the same test, built by the Move's compiler) was copied to the unit's memory
disk and run there: 23 of 23, the same numbers as here. Then the build was installed and started plainly
(`scripts/deploy.sh --launch`; backup `BackupSets/feverdream-move-20261212-before-172`); its log shows no "test
hook: on". Not done: nobody has listened to any of it, on the Move or in the page.

Two things met on the way. Most of the Makefile's rules do not name the Elasticat sources, so a change inside
`core/third_party/elasticat/` alone does not rebuild them (`touch core/elasti_fx.c` does); the two rules added here
name them. And the Move's compiler stops with an error of its own on one of the test's measuring loops when it
widens it: the test file's own loops are left narrow by a pragma, the engine is built as always.

## 173. Five faults a review of the instruments found, mended

`docs/reviews/INSTRUMENTS-REVIEW.md` measured the sixteen instruments. Five of what it found were faults and not
choices, and are mended here. `tools/insttest.c` (`make inst-test`, in `make check`) measures each; the figures are its.

| Instrument | What was wrong | Before | Now |
| --- | --- | --- | --- |
| SAMPLER, DRUM SAMPLER | Read between samples by a line between two. A bright sound off its pitch grew tones of its own and lost its top. | -26 dB at +3, +7 and -5 semitones, -22 an octave down; 10 kHz 1.5 dB down | -66 dB at each; 10 kHz within 0.01 dB |
| PLUCK | The line's length allowed for the loop filter's delay at the lowest pitch only, and not for the reading between two places. | A6 +1.1 cents, C7 +1.8, D#7 +3.2, more above and with DAMP down | within 0.25 cents to C8, damped or not |
| DRUM | SQUARE and METAL had bare edges. | SQUARE at G6 -15 dB of tones not its own, METAL at C5 -19 | -31 and -35 |
| DRUM | A pad struck again cut its last hit dead. | a step of 0.35 from one sample to the next | 0.017 (the sound's own is 0.009) |
| FM | Nothing held the index back up high. | INDEX 100%: -18 dB of stray tones at C7, -4 at G7 | -47 and -55; C6 and under as they were |
| STRUM | No trim: by 7.5's own rule (six keys at 127 near -6.5 dB) it was the quietest by far. | -16.4 dBFS | -6.5 dBFS |

How:

- **The sampler** reads by the eight samples around the place, weighed by a windowed sinc (`rd4`, a table of 1024 places
  between two samples, made once in `d_init`). On a sample itself it is that sample to the bit, so a sound at its own
  pitch and rate is unchanged. Its grains (STRETCH) and its loop's seam read the same way.
- **The string's** length is the period less the filter's delay at the note's own pitch, with the place between two
  samples moved to where a line between them delays the note by just what is wanted. Worked out when DAMP or the pitch
  moves, not every stretch.
- **The drum's** squares have their edges smoothed over two samples, as the sub synth's are. A pad's last hit, still
  sounding, is kept to one side (four places a rack) and fades by the choke's own fade.
- **FM's** index, each modulator's, is held to the deepest whose side tones fit under half the rate (`fm_fit`: an index
  of b has about b + 2.4 b^0.27 side tones a side above -40 dB). It changes nothing where they already fit.
- **STRUM** is trimmed +9.9 dB in `out_trim`. A project that used it plays it that much louder.

Costs stay in their classes (`make bench-devices`). The goldens are re-recorded: STRUM's level, and every pitched
sample, string, drum synth hit and high FM note in them.

Left as they are, being choices or another's code: EVIL GENIUS's chip read once a sample and its top pitch (the chip's
own), FM TONE's stray tones (FIZZ's voice, kept as FIZZ has it), JUNE's hiss, the sounds that ignore velocity at INIT.
What the review asks for that is new (a grain size for LOOP's WARP, stereo and a ringing filter for SUB, velocity to
brightness for PLUCK, a click and an upward sweep for DRUM, a carrier ratio for FM) waits for a design.

## 174. Two faults a review of the MIDI effects found, mended

Both measured by the review session and decided by the owner on 12 Dec 2026.

- **RAKE, WIND and CHIMES: the pendulums never met.** A crossing knocked a pendulum by `0.6 * speed / markers`, about
  0.03 of the ring at two turns a second, against 0.167 between neighbours: WIND gave no note under 16 turns a second,
  and CHIMES only the pick's own. Now a knock swings a pendulum by the same share of its room whatever its pitch
  (`RK_KNOCK`, times the pendulum's own speed, no harder than six turns a second's), and how hard two meet is told by
  how far out they swing. Three keys, no friction, 5 s: WIND 0, 46, 94 and 150 notes at 1, 2, 4 and 8 turns a second
  (was 0, 0, 0, 0); CHIMES 30, 106, 214, 390 (the pick alone: 30, 60, 120, 240). Under its LFO alone at full depth,
  WIND gives 44 notes in 10 s (was 0). The start is steep: just under the knock chosen, two and four turns give none.
- **RANDOM NOTE, DELAY: a key let go before its delay was up never sounded.** Eight sixteenth-long steps with DELAY at
  1/16 gave nothing. Now the note begins when its delay is up and lasts as long as its key was down, times LENGTH
  (state 4 in `rn_ent`). Eight short keys: eight notes, each ended.

`tools/mfxtest.c` holds both (`make mfx-test`).

## 175. The audio effects built to the mock-ups, and the review of that build

`docs/mockups/fx/NOTES.md` and its pictures (`<name>-after.png`, `new-*.png`) are the owner's design for every audio
effect after the review of 172. Approved 12 Dec 2026 and built to it: no design decision made here; the gaps were
asked, and the owner's answers are below. The lime bars in the pictures are mark-up and are not built. Every device
is 156 dots tall, no panel wider than its picture; each panel was put beside its picture by screenshot and matched.

**The page.** Every effect's panel laid out as its picture (`web/js/main.js`: `fxGrid`, `fxCell`, `fxSide`,
`fxSwitch`, `gateSteps`; the Elasticat panels by `ECF_LAY`; ECHO, TAPE ECHO, CASSETTE and DESTROY by bodies of their
own). FLANGER and PHASER draw the right side's sweep, BLACKHOLE a cloud, MOTION its beat ticks, DUCK its key's hits,
SPECTRUM a second trace for COMPARE, WIDTH its PEAK. Every new control has its line in the Info box (`web/js/help.js`).

**New controls, in the engine and on the Move** (ids in `core/devices.c`):

- DRIVE: CURVE (SOFT, HARD, FOLD), AUTO (the level held as DRIVE rises), 2X. FILTER: NOTCH, SLOPE 12/24, DRIVE; its
  level held as RESONANCE rises. COMP: ATTACK, KNEE, MIX, LOOK (2 ms), KEY. PULSE GATE (GATE until now): the dotted
  rates, SWING, SHIFT, a 16-step PATTERN, on the Move's step buttons while its page is shown. REVERB (insert): LOCUT,
  MOD, a denser tail (`RV_DENSE 0` in `core/fx.c` brings the old one back). UTILITY: PAN MODE, DELAY. DELAY: TIME on
  to 1 BAR and 2 BAR.
- The Elasticat effects: ECHO FREEZE and TONE down to 220 Hz; CAT VERB PRE and LOCUT; BLACKHOLE CROSS and a 1 s short
  end to GRAVITY; FLANGER CNTR, SPREAD and SYNC (note lengths); PHASER stages 2/4/6/8 and SPREAD; CASSETTE HISS
  (ALWAYS, GATE); MOTION SPREAD and FREE; RINGS to 8 kHz and KEYS (FREQ an offset from the played note, ±2 octaves);
  DESTROY AUTO.
- KEY: DUCK and COMP listen to another track or a return (THIS, T1..T8, R1, R2), taken before that track's fader;
  DUCK's HEAR plays its key alone; SPECTRUM can COMPARE with the sound before the track's effects (PRE).
- CHORUS: seven knobs (VOICE, FDBK, TONE, WIDTH added), the returns' chorus the same.

**New effects:** GATE (a level gate), STUTTER (on the Move a pad held on its page catches and loops; LATCH keeps it),
RESONATOR (a comb per note of CHORD, following the played note; on a kit TUNE alone sets it), PITCH (two windowed
readers, DRUMS or TONES; its worst block estimated at 5.7 % of the Move's processor, not timed there).

**Retired:** CAT DELAY opens as ECHO (to the bit; also ECHO's factory preset, PRESETS on its panel), CAT COMP as
COMP, CAT LOFI as LOFI (its MIX has nowhere to go and is dropped), CAT CHOR as CHORUS, TREMOLO as MOTION
(`retired_into` in `core/store.c`); a lock, a lane or a mapping on their values follows to its equal.

**Old projects** sound as they did: a device of version 1 has what changed its meaning moved as it is read
(`moved_val`), and AUTO and the hiss gate off; a new device comes with them on. `tools/fxctltest.c` measures each
against the code that was (kept there for it), `tools/newfxtest.c` the four new effects, `tools/ecfxtest.c` the
Elasticat ones; `tests/pgate.txt` and `tests/newfx.txt` the Move.

The owner's answers (12 Dec 2026): KEY built now; AUTO and HISS GATE off in old projects; the denser tail built, to
be listened to; ECHO TONE to 220 Hz; CHORUS seven knobs, the returns' too; FLANGER SYNC by note lengths; RINGS FREQ an
offset; GATE + PULSE GATE; STUTTER held by a pad; RESONATOR on a kit by TUNE; PITCH's cost measured first; HISS
ALWAYS / GATE.

### 175b. Five faults the review of the build found, mended

A code review of the build, before it was committed. Each was measured first: the test written for it fails on the
code as it stood and passes now.

| Fault | What happened | The test, and what it measures |
| --- | --- | --- |
| Locks on values whose meaning moved | Only a device's own values were moved on reading a version 1 file. In an old project a lock on PULSE GATE's RATE 3 (1/16) played 1/8, 5 (1/32) played 1/8T; ECHO TONE, BLACKHOLE GRAVITY, RINGS FREQ and PHASER STAGES locks the same. | `fxctltest`: an old project's locks, a lane and a macro's ends: RATE 3 and 5 read as 6 and 8, TONE 0.5 as 0.5357 (the same Hz), GRAVITY 0.2 as 0.40; a random source's amount (a distance) stays; the same project saved now reads back unmoved. |
| PULSE GATE page, a step with no clip's step under it | On an audio track or a dead step the press was kept as a clip step's: held past 300 ms it counted as a held step, and a knob turned then wrote a lock into the clip. | `tests/pgatehold.txt`: on an audio track, a step held 400 ms and knob 1 turned six clicks: the gate's RATE moves (said "Gate Rate: 1/16T"), no lock (nl 0, it was 1), and the step let go leaves the pattern as it was. |
| STUTTER HOLD left on | A pad on another track's STUTTER forgot the first pad, so letting go of it never let the first STUTTER go. | `tests/stutter2.txt`: track 2's STUTTER caught by pad 1, track 3's by pad 2; pad 1 let go: track 2's off; pad 2: track 3's off; back on track 2 a pad catches and lets go again. Each pad now remembers its STUTTER by track and id, so a moved one is found and a removed one is left alone. |
| RESONATOR, a note of the chord coming back | A note left out by the chord kept its line; when a CHORD lock brought it back it replayed old sound at a new length. | `newfxtest`: MAJOR, ONE, MAJOR again with silence in, against ONE then MAJOR: the same to the bit (on the old code 0.344 off, the third 8 times louder). |
| COMP LOOK switched on | The 2 ms line was written only while LOOK was on: switched on again it played what it held from before. | `fxctltest`: a sine with LOOK on, off, then silence in with it on: nothing out (on the old code a peak of 0.758). |

Open, for the owner: CAT LOFI's MIX dropped, or a hidden MIX; CHORUS MIX as a crossfade; returns shown R1/R2, said
"return A/B"; the key taken before the fader; all 32 pads holding STUTTER on its page; where the four new effects sit
in the Move's add list; COMP's RATIO whole numbers; the denser tail, GRAVITY's short end and the hiss gate's -66 dBFS
by ear.

## 176. The FM-1 as a control surface

The owner's design (the canvas "Fever Dream on the FM-1 (RemoteFM1 Wi-Fi)", its sources in `docs/mockups/fm1/` on
the main checkout, and the ten decisions of 12 Dec 2026) built to it: an M-VAVE FM-1 running RemoteFM1's Wi-Fi build
plays Fever Dream on the Move, and the Move draws Fever Dream's views on its 240 x 240 screen in the page's look. It
is optional: Setup's FM-1 row is Off by default, and Off opens nothing. Fever Dream runs no FM-1 firmware.

- **The wire** (`plat/fm1/rfm_wire.c`): RemoteFM1's protocol 2 written from its `docs/PROTOCOL.md` (section 10, the
  Wi-Fi build), not from its host library; the keys' lights by felucca-bsp's FM1_KEYMAP (MPL-2.0).
- **The surface** (`core/fm1.c`): TRACK, KEYS, STEPS, SESSION, MIX (eight strips, the owner), BROWSE, TRANSPORT and
  the Shift map, from the engine as it is; its lights and its words. A control the Move also has (the step keys, the
  knobs, the wheel, Play, Rec, Shift, Copy, Delete) is fed to the Move's own handler, so a held step, a lock and undo
  are the Move's; the rest are commands. Pages of four are halves of the Move's pages for now (the owner); a device
  may carry its own later. The two faces are the page's own tables (`core/fm1_silk.h`, OFL, from `web/js/silk.js`).
- **The link** (`plat/fm1/fm1link.c`, in `plat/move`'s control loop): "RFM1?" every 2 s, the address last linked
  first; an FM-1 busy with another tool is left to it (decision 2); a session with a 10 s keepalive; the changed 16 x
  16 tiles, one frame in flight; the lights at least once a second. A drop lets go of everything held and says "FM-1
  lost"; back, the whole screen.
- **The page**: MENU's FM-1 row when it is served by the Move (`w_fm1`, HOST_SET a 4; the state's spare slot carries
  the link), and FM-1 MIDI IN in a track's MIDI From. The FM-1's jack is heard only by a track that chose it
  (decision 9, `seq.c` hears).

Tested: `make fm1-wire-test`, `fm1-test`, `fm1-link-test` (a stand-in FM-1 found, linked, played, dropped with a step
held, back); on the owner's Move over Wi-Fi against `tools/fm1_standin.py` on a computer: linked, real screens, EDIT,
K1, HOME and a step key played, a drop with the key held let go, linked again 4 s later. Not yet with a real FM-1.

Open: the FX button (the buses' view) says it is not built; TRANSPORT's SWING and QUANT knobs are dark (the engine has
no global swing); BROWSE shows the Move's own list open, not the mock-up's category tabs; long labels are cut to fit
four knobs in a row.

**Round 2** (the owner's first test on a real FM-1, 12 Dec 2026, and the canvas's round-2 boards and answers of
13 Dec): it linked over Wi-Fi and played; the owner asked for a map closer to their own FM-1 firmwares (Fizz,
Elasticat, Evil Genius). Built to it:

- PRESETS picks the track; the black keys are the chain's devices (ten at a time, scrolled with the chosen one;
  without the sequencer, the mixer and the + boxes); a device's key again turns its next page, round; a device's key
  held and SELECT moves it. The panel's top line has the page dots first, then the page's name; a page turned is said
  big in the well for a second. In MIX and SESSION the black keys stay the tracks (MIX: tap selects, a second tap
  solos, held mutes: mute and solo are in MIX only).
- B11 clicked flips the white keys between steps and an in-scale keyboard in every view; held, the step view: the
  clip's pages as a 4 x 2 grid of step boxes, the page's steps at the foot (trigs, locks, ghost steps dithered), B1-B8
  the page; on a kit the white keys pick the pad. No step selection (the owner): a step is edited by holding it. A
  step held, then B11: its locks gone.
- OCT- / OCT+ are F1 / F2: a tap the octave, held the step view with the Move's Copy / Delete on the white keys (copy
  and paste, cut and drop), F1 + black keys copies a device and puts it at another, F2 + a black key pressed twice
  deletes one; both together end every note. Shift + F1 / F2 undo, redo; Shift + SELECT the tempo, + ALGORITHM the
  scale, + PRESETS the root.
- SEL is the layout key: held, a track's layout is chosen (CHROMATIC, DRUM 16 on a kit, CHORAL ROOT where the track has
  that MIDI effect: its chord keys F#3 G#3 A#3, G#3 and A#3 together SUS, extensions F3-B3, roots from C4); clicked, it
  is on or off; each track keeps its own.
- More contrast on the FM-1's screen only (`fm1.h` FM1_LO, FM1_HI); scale names, not numbers; the keys' lights sent as
  they change, not with the screen; two frames in flight when the unit takes two (the owner's Wi-Fi: 75-140 ms a
  frame).
- After trying it (13 Dec): SELECT turns the device's pages and runs on into the device before or after, ALGORITHM
  walks the chain; a device's key held: K4 its power, ALGORITHM the list of what can replace it and PRESETS its
  presets (loaded when the key is let go), SELECT moves it; its key clicked again turns the page on the release. STEPS:
  the knobs named always, SELECT turns banks of four (NOTE, TRIG, FUNC, and LANE on a kit: the chosen pad's lane
  length, rate, direction and the LANES sequencer), the bars are the last knob's; on a kit the black keys are its pads,
  eight at a time, B9 / B10 the bank. B11 + B1-B8 reaches any of the eight pages, a new one past the clip's end. EQ 8's
  whole curve in the well on every page. Not reproduced: a lock-up on SCOPE's KIND (the simulator walks all ten).
- The open items: FX is the buses (return A, return B, the master over B1-B3 or SELECT; their knobs four at a time,
  ALGORITHM the second four; the Move's own mixer pages underneath). TRANSPORT's SWING is the chosen clip's SWING
  function (added on the first turn up: the engine's swing is a clip's) and QUANT the record quantize setting.
  BROWSE has its tabs on PRESETS: SYN (what the instrument can be), KIT, FX and MFX (one more at the end), PRE.

## 177. Five engine changes from the owner's decisions on the reviews

The "Build now" table of `docs/reviews/DECISIONS.md` (12 December 2026), built. Everything under "Mock-up first"
waits for its mock-up. (176 is the FM-1 surface, on its own branch.) Each change has a test with a measured number,
words for the screen reader (each new value is spoken as its name and value, as every value is), help in the Info
box (`web/js/help.js`), a place on the Move's page for its device, and its place on the page's panel.

| What | Built | The test, and what it measures |
| --- | --- | --- |
| MONO | When the newest note ends and a key it took over is still held, that key sounds again, as hard as it was played; the newest still held first. No new control. MONO keeps up to 16 keys held (`core/midifx.c`). | `mfxtest`: C held, E then G played over it: `+60 -60 +64 -64 +60 -60 +67 -67 +60`, C back at velocity 90 as played; C let go ends it; three held and let go from the top, each one under sounds again in turn. Before: E let go with C held, nothing. |
| SCALE | A note outside the scale goes to the nearest note in it, up or down; a tie goes down (`m_scale_near`). A new value PULL: NEAREST (new) or DOWN (as before). A SCALE of version 1 is read with PULL DOWN, so an old project plays as it did; the device is version 2. | `mfxtest`: in C major pentatonic B goes up to C, F down to E, F# up to G, A# down to A; D# in C major (a tie) to D; PULL DOWN B to A; an old project's SCALE (version 1, no PULL) reads PULL DOWN and plays B as A; one added now is NEAREST and plays B as C. |
| TUMBLE | GRID (OFF, then 1/32 to 1 BAR with triplets and dotted values, as answered below): a strike waits for the next line of that note value. Strikes from 12 (the softest that sounds) to 127, where they were 61 to 127; the hardest is as hard as before. When nothing has struck for two seconds, every note is given a push of 0.6 toward the middle, turned by the seed, so the same clip, shape and seed still play the same run (`core/tumble.c`). | `seqtest`, five notes: two minutes at its first settings, 691 notes, strengths 12 to 127. Each GRID, 30 s: 152 to 164 notes, none off its lines. The three settings that fell silent, two minutes each: SPIN 0, 644 notes and 55 in the last ten seconds (without the push: 205 and 0); GRAVITY 0, 237 and 19 (86 and 0); SPIN -30, 2123 and 169 (288 and 0); no silent ten seconds in the second minute. A bake of TUMBLE still the same each time. |
| LOOP | WARP's FOR, DRUMS or TONES, as PITCH has: DRUMS grains of 768 frames (17 ms), TONES 1536 (35 ms, the grain WARP always had, and FOR's default, so a project's LOOP sounds as it did). Each grain keeps the length it began with. On the page FOR shows in WARP only; on the Move it is the 7th value of MAIN (`core/dsp.c`). | `audiotest`: the bursts at 90 bpm (recorded at 120), what is heard of each hit later than 14 ms after it starts: -43.3 dB of the hit with DRUMS, -35.8 dB with TONES. WARP's other tests unchanged, TONES to the bit. |
| JUNE, QUARTET | INIT answers how hard a key is played, a little. JUNE: VELOCITY 30% in INIT and as its default (it was 0). QUARTET: four cables in INIT, the amp envelope times VEL by ATTEN 1 (100%) into both amplifiers' CVs at 0.45, LEVEL -3.2 dB, so the hardest key is as loud as INIT was. Every saved sound keeps the values it was saved with: a JUNE saved with VEL 0 reads back 0. | `junetest`: INIT, chorus off, velocity 127 2.01 dB over 40; VEL 0 -0.01 dB; a JUNE saved with VEL 0 reads back 0 while a new one is 30%. `quartettest`: INIT has 4 cables, velocity 127 2.08 dB over 40, the hardest key +0.03 dB against INIT before, silent after the key. |

Two tests changed with it: QUARTET's plain test sound takes INIT's cables out first, and the check that every preset
sounds holds DRONE to 0.015 (its level held moves from 0.018 to 0.022 with what played before it, whose LFOs run on).
`tests/seqs.txt` turns TUMBLE's GRID on the Move (said "Grid: 1/32").

The owner's answers to the open questions: SCALE's PULL stays a fifth value on the panel and the Move's page; the
softer strikes reach old projects too; the push stays 0.6 after two seconds; LOOP's TONES stays 35 ms; "a little" is
2 dB; QUARTET's INIT answers by level through its four cables. One change came of them: TUMBLE's GRID is OFF, then
1/32, 1/16T, 1/16, 1/8T, 1/16D, 1/8, 1/4T, 1/8D, 1/4, 1/2T, 1/4D, 1/2, 1/2D and 1 BAR, shortest first (T a triplet, D
a dotted note). `seqtest`, 30 s each: 152 to 164 notes, none off its lines. The Move's first GRID click now says
"Grid: 1/32".

## 178. The session after the review: launching, FILL, and a scene's row

`docs/mockups/session/` (approved 12 December 2026), built. Every new value is said when it changes and has its help
in the Info box (the tip under the pointer); the Move's side is the engine's only (answer 4).

| What | Built | The test, and what it measures |
| --- | --- | --- |
| LAUNCH AT, the project's | A button after the metronome: NOW, BEAT or BAR, its list AT ONCE, NEXT BEAT, NEXT BAR. Saved with the project (`launch`; a file without it is NEXT BAR, what the page did), a step of undo (`FD_CMD(LAUNCH_AT)`). It sets when a launched clip, a scene, a track's stop and STOP ALL take effect. NEXT BEAT is new in the engine (`q_launch_at`). | `seqtest`: launched 6447 ticks into the song at NEXT BEAT, the clip's first note at 9216, the next beat (a beat is 4608); at AT ONCE, launched at tick 21426 and its note at 21426; one undo gives NEXT BEAT back. |
| FILL | A button after the position: held, a lit block with a white edge, and `FD_CMD(FILL)` on; let go, off. It lights while fill is held on the Move too (the state's 4096). Said "FILL ON." / "FILL OFF.". | `seqtest`: held, the page's state reads it on; let go, off. |
| A clip's launch | The CLIP tab's column has one bar, CLIP or LAUNCH. LAUNCH: MODE (TRIGGER, GATE, TOGGLE), LAUNCH AT (AS THE PROJECT, AT ONCE, NEXT BEAT, NEXT BAR), FOLLOW (nine), AFTER 1 to 64 times round while FOLLOW does something. The clip's own, saved (`mode`, `lat`, `fol`, `after`, always written), copied with it, a step of undo (`FD_CMD(CLIP_LAUNCH)`). A clip from before reads TOGGLE; a new one is TRIGGER (answer 1). A press is `FD_CMD(LAUNCH)` with 8, a release with 16, and the engine answers by the clip's MODE whichever side pressed: the page's clip buttons and the Move's session pads both send them (the Move's release a GATE's stop). FOLLOW counts from the launch, AFTER times the clip's loop, and starts what follows on that same tick; a launch by hand, a scene or a stop already waiting ends the count; not while the arrangement plays. A scene launches its row at the project's LAUNCH AT. The session's clip carries the follow sign at its right end, its name ten dots shorter. | `seqtest`: FOLLOW NEXT CLIP after 2: clip 1 twice, clip 2 36864 ticks after clip 1's first note, two bars exactly; ANY OTHER CLIP, a minute: 29 clips, none the same as the one before; a clip's own AT ONCE over the project's NEXT BAR waits 0 ticks; a scene then waits 11076 ticks, to its bar line; a press of a playing TOGGLE clip queues a stop, of a TRIGGER clip queues itself again, a GATE plays while held and its release queues a stop; mode, launch at, follow and after read back as written; a file without them opens TOGGLE and NEXT BAR, and a clip made after it TRIGGER. |
| A scene's row | Its right-click: RENAME, LAUNCH, COPY, PASTE OVER IT, INSERT A SCENE, DELETE, then TAKE EMPTY ROWS AWAY where it showed. `FD_CMD(SCENE_OP)`: COPY keeps the row in the engine (its name and every track's slot); the other three are each a step of undo, kept as the row they took away (`u_push_row`, `u_row_swap`). A clip that moves with its row plays on, the arrangement's items, the chosen clip and what waits to play follow it. DELETE stops a clip of the row that plays and takes the arrangement's items of its clips out with it; undo puts both back. INSERT is refused, with words, while row 16 holds a clip, a name or an item. | `seqtest`: row 1 pasted over row 7 (60 there, the kit's slot as copied); an empty row put under row 1: 62 and 64 move down one, the playing clip 64 plays on as clip 4, its item follows to clip 4; row 4 deleted: stopped, its item gone; one undo: both back at bar 5; two more: the insert and the paste undone; with a clip in row 16 the insert is refused and nothing moves. |

Checked on the page (800 and 640 dots): the top bar as drawn; the clip's LAUNCH column, the FOLLOW list, AFTER and the
follow sign; the scene's list, and INSERT A SCENE then undo. At 640 dots with no host the narrow form (FILL as its
square, the key and the scale one button) fits whole.

To build them, the CLIP column's own rows (PLAY, the rate, the direction, LENGTH, TOOLS, FUNCTIONS) are drawn 15 dots
lower, under the new bar; the picture shows only the LAUNCH side.

Open, for the owner:
- Answer 3 measured: at 640 dots with a host attached (the Move, or the desk host), the narrow form does not fit:
  the key-and-scale button starts at 442 and LISTEN at 449 (423 while it listens), so it overlaps by about 15 dots
  (41 while listening).
- FOLLOW while the arrangement plays: the arrangement chooses the clips there, so FOLLOW is not obeyed (as in Live).
- PASTE OVER IT over a playing clip whose copied slot was empty: that track stops.
- Found on the way, not changed: `FD_CMD(LAUNCH)` with 4 (a clip only chosen) on an empty slot leaves the track's
  chosen clip on a slot that is not a clip, which a project read again makes one. `cmdtest` now moves its rows
  where its later commands do not choose such a slot.

`make check`: all passed.

## 179. The arranger after the review: linked and own clips, sixteenths, edits, lanes by hand, watching it written

`docs/mockups/arranger/` (approved 12 December 2026), built. Every new value is said when it changes and has its help
in the Info box (the tip under the pointer). Nothing of it is on the Move (answer 5): the engine obeys it.

What an own clip costs (answer 1), reported before it was built: a clip is 10,548 bytes, so 64 a track is 5.4 MB more
in the project (2.1 MB to 7.5 MB; a project read holds two for a moment), and the four tracks kept for undo grow from
1.0 to 3.8 MB. The Move has 1.6 GB free and the page's engine 192 MB: 64 a track, no limit brought back. A file
holds only the own clips an item plays.

| What | Built | The test, and what it measures |
| --- | --- | --- |
| The timeline by sixteenths | An item is a sixteenth, a length in sixteenths, its clip and where in its clip it starts (`fd_arr`: at, len, off). The file writes `items` in fours and the loop as `loop` in sixteenths; a file before them (`arr`, `loopa`, `loopn` in bars) reads as the same sixteenths. `FD_CMD(ARR_LAY)` and `FD_CMD(ARR_EDIT)` are new; ARR_PUT, ARR_DEL, ARR_MOVE keep their bars; ARR_SEEK and ARR_LOOP take sixteenths with d 1. Every change to an item or a lane point is a step of undo (a track's timeline kept whole, `u_push_arr`). | `seqtest`: a project's items of bar 2 for 2 bars read as sixteenth 16 for 32. `cmdtest`: every new command replayed and from the saved project alone. |
| Played from where the song is | An item entered part way (Play, a seek, the loop) plays its clip counted from the item's start: the steps before are wound on unheard (`start_at`). A clip of a sequencer of its own (TUMBLE, an arp's) starts afresh; an audio clip reads from there. | `seqtest`: sixteen steps, step s playing 60 + s: from sixteenth 22 the first note is 65 (step 6); from the start 60. |
| Copy, duplicate, split, the left edge | The item's right-click: ITS NOTES, COPY, DUPLICATE, SPLIT HERE, MAKE IT ITS OWN or LINK IT TO ITS CLIP AGAIN, DELETE. COPY and the copy key remember it; PASTE HERE (an empty place's right-click) and the paste key at the playhead lay it. The left edge is a handle, white under the pointer, and keeps what is heard. Each lands on the grid. | `seqtest`: the left edge moved to sixteenth 7: the item 6 into its clip, heard at 7 still 66, at 41 still 68; split at 25: two items, heard at 31 still 74, one undo one item; duplicate: the copy at 64, 6 into its clip. |
| GRID and zoom | Over the ruler's right end: GRID (BAR, HALF BAR, BEAT, 1/8, 1/16; a new project at BAR) and − + for a bar of 12, 24, 48 or 96 dots; the ruler numbers what it has room for and marks the beats from 48. Laying, moving, both edges, a split, the loop, the playhead's click and a lane's points land on it. | Checked on the page. |
| The session written by sixteenths | Each sixteenth, what every track plays is laid; a launch goes where it happened, to the nearest sixteenth; the same clip carrying on joins its item. | `seqtest`: launched AT ONCE a bar and ten sixteenths and a little in: its item from sixteenth 26. `web-test`: three bars of clip 1 and two of clip 2 read `0+48:0 48+32:1`. |
| Linked and own clips | An item is linked (the chain sign before its name) until made its own: by MAKE IT ITS OWN, or by the first change to its notes opened from the timeline, which the page sends as one step of undo with the change and says "… ON THE TIMELINE IS NOW ITS OWN CLIP.". An own clip lives in slots 17 to 80 of its track (`FD_NCA`), keeps the name it had, is in no session slot, and is in use exactly while an item plays it: deleting the item lets it go and undo brings both back. A copy, a duplicate or the second half of a split of an own item gets one of its own. The lower panel's corner reads the item, its bars, LINKED or OWN. | `seqtest`: two items of clip 1; the second made its own (slot 17) and a note put in it: heard there; clip 1 and the first item as they were; saved and read: its notes, made from clip 1, named CLIP 1; duplicated: slot 18; that deleted: let go; undone: back with its notes; linked again: clip 1, its own let go. |
| Lanes folded, resized, drawn by hand | The track list is 122 dots, the lanes button after S: down while they show, right while folded, a block of the track's colour while it has a lane point; its right-click lists the five, each marked when shown; unfolding with none shows LEVEL. A lane's lower edge sets its height, 18 to 72 (a double click 18). Which show, folded and the heights are kept with the project (`aview`; a file before: each lane with points shows, 18 dots), by `FD_CMD(ARR_VIEW)`, no step of undo. A click puts a point on the grid at the pointer's height; a drag moves it between its neighbours and in value; a double click, Delete or DELETE THE POINT takes it out; the point under the pointer is boxed and the Info box reads it. A lane the session writes to shows. | `seqtest`: a point put by hand, one undo, gone. Checked on the page: LEVEL shown, two points, "LEVEL 100% AT BAR 11.". |
| In the lower view | With an item chosen and the CLIP tab open, a lane's list adds TL LEVEL to TL MUTE; chosen, the lane shows the timeline's lane over the item's bars with their numbers, worked as in the arrange view; the notes show the item's whole length, the first round as before and the later rounds dim (answer 6). A lower lane's lower edge sets its height, 22 to 72 (answer 7). | Checked on the page: SUB 2 on bars 5-8, its four bars, TL LEVEL numbered 5 to 8, the CHANCE lane made taller. |
| Watching it written | With the session being written, ARRANGE opens and the writing goes on (the session drives the tracks); the corner reads WRITING with a red square, the playhead is red and the timeline follows it; items and lanes cannot be changed there and a click says why. Ending the writing there hands the tracks to the timeline. | Checked on the page. |

Open, for the owner:
- PASTE HERE on another track than the item's: refused with words, since a link cannot cross tracks. Should it lay an
  own copy of the clip there?
- The lower lanes stand on the panel's foot, so a lane's lower edge grows it when dragged up (the edge stays put).
- An item that starts part way into its clip (a left edge moved): the dim later rounds in the lower view are drawn
  from the clip's start, not shifted by that part.
- GRID and the zoom are the page's (kept with it, a new project back at BAR), not the project's.
- An item of a clip played by TUMBLE or an arp's sequencer starts it afresh when entered part way.
- Two checks changed with it: `web/test.mjs` reads the items by sixteenths (three bars of clip 1 and two of clip 2:
  `0+48:0 48+32:1`), and `tests/check-test.sh` writes its file from before as a file then did (no `items`); the file
  checker counts an old file's items, read in sixteenths.

`make check`: all passed.

## 180. LANES: a pad's step has its own ratchet, chance and condition

`docs/mockups/lanes/` (approved 12 December 2026), built. STEP keeps one set a step; FUNCTION and its amount stay the
step's under both.

| What | Built | The test, and what it measures |
| --- | --- | --- |
| A pad's own | Under LANES a pad's RATCHET, CHANCE and CONDITION on a step are kept with its note there (`fd_note`: nch, cond, nrt; a note put takes its step's). Each note asks its own chance and condition and plays its own ratchet (`sched`); a step's MUTE still mutes the step. `FD_CMD(TRIG_SET)` and STEP_UNSET act on the chosen pad's note on that step (the Move's edits too, through the same command; its step page shows the chosen pad's, `m_trig_eff`). Where the chosen pad has no note on the step, the value is the step's, which a note put there takes (as a ghost step's, docs/M0-AUDIT.md 156). | `seqtest`, a kit with pad 1 and pad 2 on step 13: pad 2's RATCHET 3, four times round: pad 1 4 notes, pad 2 12, the step's own ratchet left at 1. Pad 1 CHANCE 50 and pad 2 1:2, a hundred times round: pad 1 51, pad 2 50. |
| A lane set free | Keeps its pad's ratchet, chance and condition on its own steps, its condition counted round its own length (it borrowed the clip's step's chance and ratchet and followed no condition); no micro timing of its own (answer 1). | `seqtest`: pad 2's lane 13 steps long with 1:2, eight of its rounds: 4 notes. |
| The file | A note writes its own three where they are not its step's; a note read without them takes its step's, so an old project plays as it did. | `seqtest`: a project from before, its step 13 at RATCHET 2 and CHANCE 70: both pads read it as their own. |
| STEP and LANES | LANES to STEP: each step keeps the values of the lowest pad with a note there; STEP to LANES: every pad on a step takes the step's. The page says which. | `seqtest`: pad 2 at RATCHET 4, to STEP: the step takes pad 1's 2; the step set to 3, back to LANES: both pads 3. |
| The page | The lanes under the grid show the chosen pad's RATCHET, CHANCE and CONDITION and say whose ("OF SNARE"); in the grid a step shows what is its own: CHANCE under 100 dithered, a RATCHET cut into that many slices (four at most), a CONDITION a notch from its upper right corner (answer 2). | Checked on the page: SNARE chosen, its step 5's chance lowered and its step 13 at 1:2: the lanes read OF SNARE, the grid's step 5 dithered and step 13 notched. |

`cmdtest` needed one rule to keep every command from the saved project alone: a note writes its three where they
differ from its step's, not from a plain step's. And for an old project to sound exactly as it did, a pad whose three
are still its step's falls with the step: one draw of the step's chance for all of them, as before; a pad with values
of its own draws its own. The golden renders of the old project files are as recorded; the "everything" scene, which
sets ratchets on kit steps by command, now gives them to every pad on the step (`w_trig_pads`) and is as recorded.
Three web checks of a kit step's copy, cut and toggle were written for the step's one set of values: they now run
their kit under STEP; a new one checks that under LANES a pad's step pasted carries its own (`FD_CMD(TRIG_SET)` takes
a pad; the page's paste gives each pad's own to its note).

What it costs: a note is 10 bytes (was 6), a clip 13,628 (was 10,548), and with the own clips of 179 the project is
9.5 MB (2.1 MB before 179).
With the project larger, the host's sound-file checks read its report of missing
sounds a moment too soon after a project opened: `web/sounds-test.mjs` now waits for it, as its other checks do.
Two tests that kept a whole project on the stack keep it static (`mfxtest`, `modtest`).

Open, for the owner:
- A swap between STEP and LANES is one step of undo for the sequencer, but the values it copies (the step's to the
  pads, or the lowest pad's to the step) stay copied when it is undone.
- Pads with chances of their own each draw their own; pads still on the step's chance share the step's one draw.
  Should two pads that both have, say, CHANCE 50 of their own fall together or apart? (Apart, as built.)

`make check`: all passed.

## 181. MIDI effects after the review: a bake after them, a track's notes recorded by another, RAKE's WIND

`docs/mockups/midifx/` (approved 13 December 2026), built. Every new value is said when it changes and has its help
in the Info box (the tip under the pointer, and RAKE's ENGINE in `web/js/help.js`).

Reported, as asked: a track's notes that also play another track leave after its MIDI effects, and so did before
this: the far end of a track's MIDI effects (`fin`, `q_deliver`) hands each note to its instrument, to the tracks its
notes also play and out as MIDI. They arrive at the other track before its own MIDI effects (`z_on`, from the track).

| What | Built | The test, and what it measures |
| --- | --- | --- |
| Bake after the MIDI effects | The bake's list (BAKE TO STEPS) has one bar of two parts over its rows: WHAT STEP PLAYS and AFTER THE MIDI EFFECTS, the part last used lit. After them, the clip is played without sound for the bars chosen, through the sequencer and every MIDI effect switched on (`q_bake_fx`: the track's events kept aside, its effects begun afresh, what leaves them caught where it would go to the instrument), and what comes out becomes the clip's notes on the nearest sixteenth (`FD_CMD(BAKE)` with b 1). The effects are then switched off, kept (answer 1); one step of undo takes back both (`u_push_chain_clip`). Into this clip only (answer 2). Refused, with words, with none switched on. An effect that needs held keys hears the clip's notes as held keys, as when it plays; one with chance in it is baked as it fell. The page says "BAKED 1 BAR AFTER THE MIDI EFFECTS INTO CLIP 1 OF SYNTH: 2 NOTES. TRANSPOSE IS SWITCHED OFF.". | `seqtest`: with no effect on: refused; TRANSPOSE +7 on C and E: two notes, G and B, TRANSPOSE off; one undo: C and E and TRANSPOSE on. A C major chord held a bar through an ARP: 8 notes, 60 to 79, each on every other step. |
| A track's notes recorded by another | The track that records (the chosen one, with Record on and its clip playing) writes the notes that arrive from another track into its clip as it writes notes played on it, with their lengths (`rec_take`, `rec_let`: the recording that played notes had, now shared). Nothing new is drawn. | `seqtest`: track 2's C, D and E through TRANSPOSE +7 also play track 3, which records into its fourth slot: 3 notes, every one a fifth up, each with its length. |
| RAKE's WIND | A pendulum sounds by itself each time it swings through its place of rest, as hard as it swings (how far out, against its share of the ring); one swinging less than RK_WMIN of that is silent; two that meet still both sound; the pick sounds nothing (answer 3). CHIMES is not changed. Its pick knocks 1.4 times as hard as CHIMES's, its pendulums are damped 3.5 (CHIMES's 1.5) and one sounds again no sooner than 0.3 s; silent under 0.13 of its share of the ring, as hard as can be from 0.75 (`RK_W*`), found by count against the five aims. An old project's WIND sounds different, which is the point. | `mfxtest`, by the count of audit 174: half a turn a second: 2.0 notes a second, the strongest 39 (aim 1 to 3, none over 45); 2 turns: 10.8 a second (7 to 11; 9 before); 8 turns: 33.0 a second, the strongest 127 (25 to 35; 30 before); stopped dead from 8 turns: 118 notes in the next 4 s and none after; the LFO alone at full depth: 5.9 a second (at least 1; none before). CHIMES as it was. |

Checked on the page: the bake's list with its bar (the parts sized to their words), and AFTER THE MIDI EFFECTS on a
track with none switched on: "NO MIDI EFFECT IS SWITCHED ON: THERE IS NOTHING AFTER TO BAKE.". A list's row of parts is
new to the page's lists (`seg`: a click on a part leaves the list open).

Tests changed with it: `mfxtest`'s WIND check of audit 174 (the pendulums meet, more the faster) gives way to the
five aims; its CHIMES check stays.

Open, for the owner:
- "The track that records" is taken as the chosen track with Record on and its clip playing, as for notes played on
  it. Should any other track that is recording take routed notes too?
- WIND at 8 turns a second is 33 a second and at 2 turns 10.8, both near the top of their aims.

`make check`: all passed.

## 182. FM, PLUCK, SUB and DRUM after the review

`docs/mockups/instruments/` (approved 13 December 2026), built but for FM's retirement, which waits on the owner (see
FM below). Every new value is said as its name and value when it changes, has its help in the Info box
(`web/js/help.js`) and its place on the Move's page for the device; the devices stay 156 dots tall.

| What | Built | The test, and what it measures |
| --- | --- | --- |
| PLUCK | WIDTH after DETUNE (the first string to one side, the second to the other; nothing while UNISON is 0, and drawn dim then) and V>TONE after VEL (a hard key's pick brighter). The device is version 2: one from before reads both 0, and its five sounds keep both 0; a new value's own default is 50 %. The panel is 92 dots wider (388), the string's picture taking the width, its knobs 46 dots apart (answer 1). On the Move's page PLAY: DRIVE, VEL, V>TONE, WIDTH. | `insttest`: the sides apart, WIDTH 0 -226 dB, WIDTH 100 % -0.8 dB, WIDTH 100 % with UNISON 0 -226 dB; the share over 3 kHz at velocity 127 against 40, eight plucks each: V>TONE 0 -0.62 dB, V>TONE 100 % +4.74 dB; a project's PLUCK read as version 1: WIDTH and V>TONE 0. |
| SUB | SPREAD after LEVEL in OSC (the two oscillators apart across the sides, the right through a filter of its own; the sub and the noise in the middle; 0 as before). RESO's last tenth red on its arc: past 90 % the filter's damping falls below nothing and grows with how far it swings, so it rings by itself at its cutoff at a level of its own; at 90 % and under, as before. EACH KEY under the LFO's knobs: on, each key its own LFO begun when it goes down (answer 2); off, one for all. On the Move's page SPREAD on AMP, EACH KEY on LFO. Reported, as asked: none of the four sounds has RESO over 90 % (BASS 25, LEAD 30, PAD 15, PLUCK 35), so none changes. | `insttest`: the sides apart, SPREAD 0 -224 dB, SPREAD 100 % -0.0 dB; the tone at the cutoff (735 Hz), RESO 90 % -40.4 dB, RESO 100 % -25.1 dB; a key struck 0.3 s after the LFO began, its first 30 ms off its note: one LFO -165 cents, EACH KEY -26. The golden renders are as recorded. |
| DRUM | SWEEP DIR, one bar of two parts under WAVE: DOWN as before, UP starts under the note and rises to it over the sweep's time, as far as SWEEP; the picture's pitch line rises. CLICK, a fourth knob after PAN: a pulse of a few milliseconds at the very start of the hit, no tone of its own (answer 3); a thin white bar at SHAPE's left, as tall as it is loud. Both 0 in old projects and the eight sounds. On the Move's page MORE: WAVE, SWEEP DIR, DRIVE, PAN, CLICK. | `insttest`: the first 20 ms, DOWN 600 Hz, UP 75; from 0.5 s both 220 (the note); CLICK at full, the first 3 ms 11.6 dB over CLICK at 0. |

`held-test` excuses three of them, each for its reason: V>TONE and EACH KEY act only when a key goes down, and WIDTH
is heard only with UNISON up, which a new PLUCK has at nothing.

Checked on the page: SUB's SPREAD, RESO's red tenth and EACH KEY; PLUCK's wider panel with NYLON loaded (WIDTH dim,
both 0); DRUM's SWEEP bar and CLICK with SYN KICK on a pad, UP lit and the pitch line rising. The DRUM panel knew a
sampler's values from a drum's by an 11th value; with DRUM's 13 it asks for a 14th.

FM: not retired; it comes back as a question, as the mock-up asks. `make fmtone-test` (new, `tools/fmtonetest.c`, not in
`make check`) converts each of FM's five sounds to FM TONE (algorithm 1: A as FM's first modulator with its feedback,
B1 the second, B2 silent, index as level, two velocity slots, LFO 1 on PITCH), searches 18 values each, and measures
the worst of six renders (C2, C4, C6 at velocities 100 and 40). The test asks -40 dB; none comes near:

| Sound | Difference in time | Difference in spectrum |
| --- | --- | --- |
| E PIANO | -12.4 dB | -21.3 dB |
| BELL | -0.8 dB | -1.9 dB |
| FM BASS | -15.9 dB | -26.4 dB |
| ORGAN | +2.6 dB | -25.4 dB |
| BRASS | +2.8 dB | -27.5 dB |

Why: FM TONE's DC blocker (about 7 degrees at C2, about -18 dB at best even for a sine), its carrier a sample late
(about -16 dB at C6), vibrato drifting apart (ORGAN, BRASS), FM's index cap at high notes which FM TONE has not (BELL),
and envelopes stepped per block against FM's per sample. FM and its sounds are as they were.

Asked of the owner, and answered:
- PLUCK's INIT: answered 13 December 2026, as built is fine (no INIT sound; the new values' own default 50 %, its
  five sounds 0).
- FM: answered 13 December 2026, keep FM. FM and FM TONE both stay; `make fmtone-test` keeps the measurement.

`make check`: all passed.

## 183. The owner's answers to audits 178 to 181

Ten questions from 178 to 181, answered 13 December 2026 and passed on by the lead. Three are kept as built, six
changed, one comes back. On engine-rework from 39678d1 (beta-16); nothing committed.

| Answer | Built | The test, and what it measures |
| --- | --- | --- |
| 1. The narrow top bar (178) | Where the key and the scale do not fit as two buttons, the one button shows the key's note alone, 22 dots wide, so it no longer reaches LISTEN; the scale stays in its list, in the tip and in the words said. | On the page at 480 dots (960 wide): FILL its sign, the key "C" alone. Measured by the layout's own numbers, at 640 dots with the Move attached the button (442 to 464) still reaches LISTEN (from 449) by 15 dots, as the 22-dot key and scale button did: key alone does not make the room. Back as a question (below). |
| 2. FOLLOW while the arrangement plays (178) | Kept as built. FOLLOW's tip now says so: "In the session only: while the arrangement plays the clip, FOLLOW does nothing." | Read on the page. |
| 3. PASTE OVER IT of an empty slot (178) | Kept as built. | |
| 4. PASTE HERE on another track (179) | Laid as an own copy of the clip on that track, notes and all: ARR_LAY's pad names the track the clip is of. An audio track's item is still pasted on its own track only (its clip is a sound of that track), said so. Its tip and words say "its own copy". | `seqtest`: track 2's clip 1 laid on track 3 plays slot 17 there, its notes those of track 2's clip (1 of 1), track 2's clip as it was, and one undo takes item and copy back. On the page: SUB 3 of BASS pasted on LEAD at bar 10, said "SUB 3 OF BASS IS PASTED AT BAR 10, ITS OWN COPY ON LEAD." |
| 5. The lower lanes' height (179) | The handle is the lane's upper edge, the edge that moves as the lane grows upward from the panel's foot. | On the page: lane 1's tip says "Drag its upper edge up for more height"; dragged 20 dots up from its upper edge, that edge followed and the lane is 42 dots tall (was 22). |
| 6. Dim later rounds of an item that starts part way in (179) | Each later round is drawn where it is heard: `off` steps to the left of a whole round, and what would fall over the first round (drawn as ever) is not drawn. | On the page: SUB 1's item split at bar 3 and a half, so its second part starts 8 steps into the one-bar clip and is 24 steps long. Its notes of steps 9 to 16 come round again at columns 17 to 24, each 8 to the right of where the first round draws it (step 9's at column 17); nothing falls over the first round. |
| 7. GRID and zoom (179) | Kept by the project: ARR_GRID (117), a file key `agrid` [grid, zoom], no step of undo; the page reads them from the engine. A project from before opens at BAR and the first zoom (a bar 24 dots wide). GRID's tip says it is kept with the project. | `seqtest`: saved at 1/8 and the third zoom, read back 3 and 2; a file without the key, 0 (BAR) and 1. `web/test.mjs`: a new project gives the page grid 0 and zoom 1; ARR_GRID 1/8 and the third, 3 and 2. On the page: GRID 1/8 and the zoom in hold, said as "THE TIMELINE'S GRID: 1/8." and "A BAR IS 48 DOTS WIDE." |
| 8. TUMBLE / arp items entered part way (179) | Kept as built. | |
| 9. A STEP/LANES swap's undo (180) | One undo takes back the sequencer and every value the swap copied; redo puts them back. The values (each clip's notes' and steps' chance, condition and ratchet, 245 KB a kit) are kept in four places shared by the journal's steps, as QUARTET's sequences are: a fifth swap takes the oldest step's place, and that step then takes back the sequencer alone. | `seqtest`: a note's own ratchet less one under STEP 0, swapped to LANES 2, one undo 0 with the sequencer STEP again, redone 2. |
| 10. Pads with chances of their own (180) | As the owner put it from the Deluge: when exactly two pads on a step have chances of their own that add to 100, one draw chooses which of the two plays, each as often as its chance, and each still by its condition; otherwise each has its own luck. A pad on the step's values, which falls with the step's one draw as before, or on a lane with its own playhead, is not one of the two. Old projects are as they were: no pad had a chance of its own before 180. Said in CHANCE's tip and help under LANES. | `seqtest`, 200 times round: 30 and 70, pad 1 55 and pad 2 145, never both, never neither; 30 and 60, each its own luck, both 34 and neither 51 (expected 36 and 56). The golden renders are as recorded. |
| 11. Which track records routed notes (181) | Not built: it comes back (below). | |

Found while checking it on the page: ARR_GRID's line was put in `core/cmd.def` above ARR_VIEW's, and the commands'
end is one past the file's last line, so the page's list of commands stopped at 116 and its GRID and zoom did
nothing (the C tests, which name the command, passed). It is the file's last line now, and `web/test.mjs` checks it
through the page's own calls.

Back for the owner:
- Answer 1 does not make the room it asks for. At 640 dots with the Move attached, LISTEN starts at dot 449 and the
  key's button, even as one note, runs from 442 to 464: 15 dots over it, as the key and scale button did (it was
  already cut to 22 dots there). Without the Move there is no LISTEN and nothing overlaps; with it nothing overlaps
  from 657 dots (683 while LISTEN is on). What should give way under 657: the key button hidden (the key then only
  in the clip editor), the views' words shorter still, or FILL's sign moved?
- Answer 11 asks for "any track with record armed on the track", as in Live. Feverdream has no record arm on a
  track. Today there is one Record for the project (RECORD, the top bar's button and the Move's): while it is on and
  the clock runs, what is played is written into the chosen track's playing clip, and routed notes are recorded by the
  chosen track only; an audio track records sound into a clip it is told to (AUDIO_REC), which is not an arm. The
  answer needs: an arm on each track (a button in its header and on the mixer, a key on the Move, kept with the
  project or not), what Record does when no track is armed (the chosen one, as now, or nothing), whether arming one
  track lets the others go (Live's arm is exclusive unless several are chosen), and whether MIDI from outside and the
  Move's pads then play the armed tracks or the chosen one. Which of these?
- Answer 10 for more than two pads: the plain reading built pairs exactly two. Three pads whose own chances add to
  100 (as 20, 30 and 50) each have their own luck as built; so do two pairs on one step (as 30 and 70, 40 and 60) and
  two of three that add to 100 (as 30, 70 and 50). Should three or more that add to 100 share one draw (one of them
  plays), and should two pairs each choose one?

`make check`: all passed.

## 184. The owner's answers to audit 183

Three questions from 183, answered 13 December 2026 and passed on by the lead: two built, and the record arm waits
for its mock-up (routed notes stay on the chosen track until then; nothing built for it). Nothing committed.

| Answer | Built | The test, and what it measures |
| --- | --- | --- |
| 1. The narrow top bar | The key's button leaves the bar wherever it would come within 2 dots of what is right of it: LISTEN with the Move attached, under 657 dots (683 while LISTEN is on), or the views without it, under 603 (the page is never narrower than 640, so there it stays). The key and the scale are always in the EDIT menu too: KEY AND SCALE, with the key and scale in its name, opens the same two lists, its tip says what it is, and a choice is said ("THE KEY'S NOTE: C#."). | By the layout's own numbers: with the Move, LISTEN starts at the width less 191 (less 217 while on) and the button ends at 464, so it shows from 657 (683) and not under. On the page at 640 dots: the button "C" in the bar; EDIT, KEY AND SCALE: C MINOR, NOTE, C#: the bar shows C# and it is said. |
| 2. Three or more pads | Any set of pads on one step whose own chances add to exactly 100 shares one draw: exactly one of them plays, as often as its chance; every other pad has its own luck. Where more than one set could add to 100, all have their own luck (not answered; below). A pad on the step's values, on a lane of its own playhead, or at a chance of 0 or 100 is in no set: 0 never plays and 100 always does, whatever the draw. Help and CHANCE's tip say so. | `seqtest`, 200 times round (201 visits): 20, 30 and 50: 39, 63 and 99 plays, exactly one each visit; 30 and 70 with a third at 50: 54 and 146, never both, the third 103 on its own luck; 30, 70, 40 and 60 (two sets): 60, 149, 71, 118, more than one in 142 visits, each its own luck. The two-pad test of 183 is as it was. |
| 3. Record arm | Not built: the lead is drawing a mock-up. | |

A timing test of `seqtest` (eightfold ratchets) once found a block of 7.9 ms while the machine was loaded (load 4.5);
run again, 260 us, as before. Nothing of it changed.

Back for the owner, the case answer 2 leaves:
- Where more than one set of pads on a step could add to 100, which share a draw? As built, none: each has its own
  luck. The cases: two sets apart (30 and 70, 40 and 60: all four add to 200); sets that share a pad (20, 30, 50 and
  50: 20 + 30 + 50 either fifty); and one set inside another (10, 20, 30, 40 and 60: 40 + 60, or 10 + 20 + 30 + 40,
  others too). A rule to ask: "each pad goes with the first set that adds to 100, in the order the pads are numbered,
  and a pad left over has its own luck", or "sets apart each share their own draw; where sets share a pad, own luck".
  Which, or another?

`make check`: all passed.

## 185. Record arm for each track (docs/mockups/arm/NOTES.md)

The mock-up drawn after audit 183's answer on routed notes, approved by the owner on 13 December 2026 ("Record arm
mockup looks good. Approved"), with its four open points decided as recommended: the keys, pads and an outside
keyboard play the chosen track only; an audio track takes no Shift-arm yet, and Shift on its button says why; a track
with no clip playing writes nothing, said once as Record goes on; the Move is not designed, the engine obeys the arms a
project carries and the Move arms the chosen track only. Built in the engine and the page. Nothing committed.

| The mock-up | Built | The test, and what it measures |
| --- | --- | --- |
| The chosen track is always armed; Shift and a click on another track's arm button arms it as well, or takes it off, and chooses nothing; a plain click chooses, as before; an arm stays when another track is chosen | A new command, TRACK_ARM (118): a bit a track in the project (`arm`), no step of undo. The page: the session strip's arm button and the arrangement's (below) take Shift and a click; a plain click chooses the track. The engine tells the page each arm beside the track's mute (its sixth number, 2). | `seqtest`: with track 3 armed as well and track 6 then chosen, tracks 3, 4 and 6 are armed and track 1 (chosen before) is not; track 4 taken off with a 0, it is not. On the page: Shift and a click on KEYS: lit in its green (75,210,107 across the button), "KEYS IS ARMED AS WELL: RECORD WRITES TO IT."; again: "KEYS IS NO LONGER ARMED." |
| While Record is on every armed track writes into its own playing clip the notes played on it and those routed to it; a track not armed writes nothing | The engine's recorder asks whether the track is armed (`q_armed`), for a note played on it and for one that reaches it through ROUTES. Before, a routed note was written by the chosen track only, and a note played on any track with a clip playing was written. | `seqtest`, track 2 playing three notes routed to tracks 3 and 4, track 1 chosen, two bars recorded: chosen only, 0 and 0 notes written; track 3 armed as well, 3 and 0; both armed, 3 and 3. |
| One Record pass is one step of undo, for every track it wrote on | Each clip a pass writes into is kept for undo before its first note (`u_push_rec`), named RECORD; the clips of one pass are joined, so undo and redo take them together. Before, recorded notes were no step of undo of their own. | `seqtest`: both armed, one undo (named RECORD): 0 and 0; one redo: 3 and 3. |
| Armed buttons lit in their track's colour, red while Record is on | The session strip's arm button: lit for the chosen track and every track armed as well, red while Record is on. | On the page, Record on: KIT and KEYS 239,75,63 (red), BASS unlit. |
| The arrangement's track list gets the button after S; the list 13 dots wider (135), the timeline 13 later; GRID and zoom stay right | As drawn: the arm button 12 by 11 after S, the lanes' fold button moved 13 right, the list 135 wide. | On the page, ARRANGE with Record on: KIT and KEYS red after S, the other six their dots, the timeline from 135. |
| Kept with the project; an old project opens with no arm but the chosen track's | Saved as `"arm":n`; a file without it reads 0. | `seqtest`: saved with track 3 armed and read back, 4; the same file without `"arm"`, 0. |
| Words: "KEYS IS ARMED AS WELL: RECORD WRITES TO IT." and "KEYS IS NO LONGER ARMED."; the Info box's help: click to choose and arm, Shift and click to arm as well | As written. The button's tip, shown in the Info box: whether it is armed, then "Click to choose and arm it; Shift and click to arm it as well". Record's tip says a track armed as well writes what reaches it. | On the page, as above. |
| Open 2: an audio track takes no Shift-arm; Shift on its button says why | Refused by the engine ("An audio track is not armed as well yet: it records sound while it is the chosen track"); the page sends nothing and says, with the track's name, "… IS AN AUDIO TRACK: IT IS NOT ARMED AS WELL YET. IT RECORDS SOUND WHILE IT IS THE CHOSEN TRACK." | `seqtest`: refused. `web/test.mjs`: refused, with those words. |
| Open 3: no clip playing, nothing written, said once as Record goes on | Record put on from the page names the armed tracks that play no clip and have none waiting to start. | On the page, the clock stopped, KEYS armed: "RECORD IS ON. KIT AND KEYS PLAY NO CLIP, SO THEY WRITE NOTHING." |
| Open 4: the Move | Nothing on the Move changed: it arms the chosen track only, and the engine there obeys the arms a project carries. | |

`web/test.mjs` has a new test: a track muted and armed reads 3 on its sixth number, both off 0. One older test played
a loop key on a track it had not chosen and expected it recorded: under the rule above only an armed track writes, so
the test now chooses the track first; it passes as before. The page's own copy of a track's sixth number (js/view.js)
now keeps the engine's arm beside its mute. `cmdtest`'s session sends TRACK_ARM, so it still reaches every command.

The owner's answer (13 Dec 2026), on Shift and a click on the chosen track's own arm button: "Do nothing". Built: it
sends nothing and changes nothing, and says, with the track's name, "KIT IS THE CHOSEN TRACK, SO IT IS ALWAYS ARMED."
Its tip in the Info box says "The chosen track is always armed" in place of the Shift help. On another track Shift
and a click arms it as well or takes that off, as before; on an audio track it says why, as before. An arm a track
carries from before it was chosen stays, and is taken off with Shift once another track is chosen. `web/test.mjs` has
a new test that runs the page's own Shift code: on the chosen track, armed as well or not, nothing is sent and the
words are as above; on another track TRACK_ARM is sent with 1; on an audio track nothing is sent.

`make check`: all passed.

## 186. An FM-1 on the page's computer

The owner, 13 December 2026: an FM-1 running RemoteFM1's own build (USB, or Bluetooth MIDI) can play Feverdream on
the Move through the computer whose browser has the page open, since that computer's Wi-Fi is better than the FM-1's.

How it goes:
- The page (`web/js/fm1relay.js`, with MIDI and SysEx) looks for the FM-1 as RemoteFM1's own page does. It sends HELLO
  to each port whose name holds "FM-1" or "RemoteFM1" (and not "update"), and only an answer from RemoteFM1, protocol
  2, counts. No other port is sent a byte. Once it has one, it offers it to the Move every two seconds (socket message
  11).
- The page only carries bytes. The FM-1's SysEx is unpacked and framed as the Wi-Fi build's TCP is. Its panel's plain
  MIDI goes as PANEL_EV, each event at once. What the Move sends back (message 140) goes to the FM-1 as SysEx, 7-in-8
  packed. The page's own MIDI input does not hear that port.
- On the Move, `plat/fm1/fm1pipe.c` is two byte rings under one lock: the server's thread fills and empties them, the
  control thread's link reads and writes them. One page owns the pipe at a time; it is free again when that page
  withdraws, closes, or has not been heard from for six seconds.
- `plat/fm1/fm1link.c` speaks to it as to a Wi-Fi FM-1. A page's FM-1 is taken ahead of one on Wi-Fi, and a Wi-Fi link
  is dropped for it. TILES bodies are kept to SysEx's 1,024 bytes.
- Over Bluetooth (HELLO_R: transports bit4 and at most 256 packets free, as PROTOCOL.md section 1 tells a host):
  - one frame in flight, of at most 1,500 bytes of tiles, ten a second;
  - the lights at most twenty times a second;
  - a change that takes several frames ends each but its last with END + HOLD (caps bit7), so the FM-1 shows it whole.
- The Move's Setup row FM-1 must be On. The page's row FM-1 ON THIS COMPUTER (menu MIDI, and the phone's menu) turns it
  on too. The page's row comes on by itself where the browser already allows MIDI with SysEx, unless it was switched
  off on that page.

The browser only lets a secure page use MIDI. The Move serves plain http, so in Chrome its address goes in
chrome://flags, "Insecure origins treated as secure", as for the page's other MIDI.

Tests:
- `make fm1-link-test` now also covers the page's pipe:
  - a USB unit (no PANEL_EV in its caps) is linked ahead of the Wi-Fi one;
  - its TILES bodies are at most 1,024 bytes, and EDIT plays;
  - withdrawn, the Wi-Fi one comes back;
  - a Bluetooth unit gets frames of at most 1,500 bytes, the first screen held;
  - the page closing drops it.
- `make fm1-relay-test` (new, in `make check`): the page's side against stand-in ports. HELLO goes only to FM-1-named
  ports; a stale name that does not answer is passed over, and the keyboard gets nothing. Messages are cut across
  socket messages, SysEx is packed and unpacked, the panel goes as PANEL_EV in order, and unplugging is told to the
  Move.

Later the same day, from the owner's test of SCOPE on the FM-1:
- The VIEW is SCOPE's and SPECTRUM's first page, not its last. A SCOPE chosen by its black key, or walked into with
  SELECT, opens on it.
- The VIEW uses the whole screen, with no top bar. The Move's picture keeps its shape: it fills the height, and its
  middle 51 of 128 dots across are shown, the sides cut off (the owner's choice: "fits to screen and crops").
- On a page with knobs, the knob's name and value ("KIND FRACTAL") show over the picture only for 1.5 s after a turn.
- The VIEW is drawn at the FM-1's own size, not as the Move's 128 by 51 enlarged (the owner, 13 December). SCOPE's and
  SPECTRUM's drawing (`core/ui.c` sc_paint) takes a size, and paints onto the Move's screen or into the FM-1's dots.
  At 128 by 51 every place it draws is what it was: the Move's picture of all ten kinds was checked byte for byte
  against the build before. For the FM-1 it draws a 301 by 120 picture (the Move's shape at its height) and only its
  middle 120 columns. `fd_artfine` asks FEVER DREAM, LIGHTHOUSE, ZOETROPE and FRACTAL / PLASMA for the same picture
  as the Move's, in finer dots and only those columns. Their caps went to 320 by 128, and LIGHTHOUSE keeps its table
  of angles for two sizes, so the Move and the FM-1 drawing in turn do not rebuild it each time. FEVER DREAM's
  paintings, the film and the loops are 128 dots wide themselves: those come out smoother, not sharper.
- Bluetooth, from the owner's test ("about one frame every 2 seconds"). Frames were acknowledged in about 57 ms, but
  while the screen kept changing every frame left tiles for the next, so every frame went HOLD, and the FM-1 showed only
  what its own 1.5 s timeout let through. Now a screen that takes several frames is latched and sent whole before the
  next is drawn, its last frame END alone, as RemoteFM1's host does. Frames go as soon as the one before is
  acknowledged (20 ms apart at least), with 3,000 bytes of tiles where the unit has the fast radio (caps bit8).
- The link's line every 10 s now says how long the screen took to draw.
- From a review of the branch: the pipe stored part of a page's message when its 16 KB were nearly full, so the link
  read a stream broken mid-message. Now a message that does not fit whole is refused and counted
  (`fm1pipe_refused`); a link that stopped reading is still dropped for its silence. `make fm1-link-test` fills the
  pipe with 600 PANEL_R and checks that only whole ones are in it. (This entry was 183; renumbered 186 to follow
  engine-rework's 183 to 185.)
- Every device, not only SCOPE (the owner, 13 December): the knob's name and value over the well show for 1.5 s after a
  turn, and not at rest, so they no longer cover the device's picture.

## 187. LANES on the Move (docs/mockups/lanes-move/NOTES.md)

The mock-up approved by the owner on 13 December 2026 ("Approve as drawn"), with its open points decided: the three
signs drawn together; the same signs under STEP and on other tracks. Two answers changed it afterwards. The held step's
card: the pictures drew the ARP's step card, which is not the card a held step's knob has; the owner chose to keep
today's card and change only its banner. The header: on the first drawing (the pad's name after LANES) the owner said
"Maybe just show name of the pad, showing Lanes takes up a lot of real estate"; redrawn (the NOTES' last section,
`02-pages-pad-name.png`) and approved ("Approve"): the pad's name in LANES' place. The mock-up's header words, a dot
too low, are the drawing's flaw: the header's text stays where the Move draws it. Built on the Move's screen and voice
(core/ui.c, core/ctl.c). Nothing in the lights, the LANE page or what a control does changes. Nothing committed.

| The mock-up | Built | The test, and what it measures |
| --- | --- | --- |
| 1. (As redrawn) Under LANES the header reads the chosen pad's name where it read LANES: at rest "SNARE", on TRIG "SNARE:TRIG", on LANE "SNARE:LANE"; CLIP stays "LANES:CLIP"; a ten-letter name fits whole; the page marks stay; the belt's card still reads LANES and the voice still says "Lane sequencer" | The header's device name is the pad's, cut to ten letters, never smaller (`lanes_pad`), at rest, on TRIG and on LANE; CLIP keeps LANES. Nothing else in the header moves. A ten-letter name: 39 dots; with three page marks the page's name has 62 dots of room, TRIG and LANE need 15, so "CLOSED HAT:TRIG" is drawn whole (the test kit's longest name is 8 letters, so this is worked from the header's rule, not shot) | `tests/lanesmove187.txt`: at rest KICK is drawn and LANES is not; SNARE chosen, SNARE and not KICK; TRIG: SNARE and TRIG, not LANES; CLIP: LANES and CLIP, not SNARE; LANE: SNARE and LANE, not LANES; the voice still "Lane sequencer, TRIG, page 1 of 3". Shots `b0-lanes-signs` ("KICK"), `b1-lane-page` ("SNARE:LANE") |
| 2. The step row uses the page's three signs, together when a step has more than one; the hollow block goes; the same under STEP and on other tracks | `steps_row_at`, the one row every step row is drawn with: a note solid; a RATCHET of 2 has its middle column out, 3 and more two columns out; a CHANCE under 100 has every other dot out; a CONDITION a 2 by 2 notch at the upper right; the dots of `gen.py`'s `step()` | Shot `b0-lanes-signs`, read dot by dot: step 1 solid, 3 dithered, 5 two slices, 7 three (ratchet 6), 9 notched, 11 all three (as the sheet's ALL THREE), 13 solid |
| 3. A held step's card says whose value it is: RATCHET, CHANCE and CONDITION the step and the pad, "STEP 13 SNARE"; every other value the step's | The owner's answer: today's card, its banner only: "STEP 3 KICK CHANCE", with K3 at the right as before; a step's own value "STEP 13 FUNCTION". The picture, value, bar and knob marks as today. Under LANES with one step held; several held, as today | Banners drawn and shot: `b2-card-pad`, `b3-card-step` |
| 4. A held step where the chosen pad has no note: the value is the step's, the header the step alone | "STEP 13 CHANCE" | `b4-card-no-note`: SNARE chosen, step 13 held where only KICK has a note |
| 5. Swapping the sequencer says what the page says | A kit between STEP and LANES: the toast as before, and the voice "LANES. EVERY PAD ON A STEP TAKES THE STEP'S RATCHET, CHANCE AND CONDITION." or "STEP. EACH STEP KEEPS THE VALUES OF ITS LOWEST PAD." Another swap is said as before | Both said, swapped there and back |
| Words: "SNARE, STEP 13, CHANCE 50 PERCENT."; "STEP 13, FUNCTION TIE."; "SNARE HAS NO NOTE ON STEP 6. STEP 6, CHANCE 100 PERCENT." | As written, from the value's own words ("Chance: 92%" as "CHANCE 92 PERCENT"; a condition keeps its "1:2"). Under LANES with one step held | Said: "KICK, STEP 3, CHANCE 92 PERCENT.", "KICK, STEP 5, RATCHET 2.", "KICK, STEP 9, CONDITION 1:2.", "STEP 13, FUNCTION RESTART.", "SNARE HAS NO NOTE ON STEP 13. STEP 13, CHANCE 92 PERCENT." |

The step's number in the words and the banner is its number on the page shown (1 to 16), as the Move's other words
have it.

`make check`: all passed.

## 188 to 196. The Move's screen and controls, round 1 (docs/mockups/move-screen/NOTES.md)

The owner, 14 December 2026, of the whole round: "I think this round of mockup improvements looks pretty good, lets
build". The nine parts under "Build", in the spec's order, an entry each; nothing under "Held" is built. The shots were
put beside the spec's pictures. Nothing committed.

### 188. The knob card loses its eight marks
The row on rows 57 to 60 is gone from the card (`dv_focus`, which draws it; the spec names `touch_bar`, which draws the
Volume's and the tempo's line and had lost its own marks before). Nothing else on the card moves.
`tests/header189.txt`, shot `hd7-card`.

### 189. One header for every device
`dv_header`: DEVICE:PAGE, from x 1; at the right the page's icon (4 by 5, its left edge 6 dots left of the number) and
its number, ending at x 126; no boxes, no count. FM TONE, ELASTICAT, EVIL GENIUS and WAVES' matrix pages keep their
device's name. One page: no icon and no number. A front item: the icon alone, where it stands before a number of one
figure. The front items of the samplers, MULTI, ZONES, STRUM, FM TONE, ELASTICAT and EVIL GENIUS, EVIL GENIUS's OWN and
TUMBLE's page had page marks on rows 0 to 2 in place of a header: they have the header now, drawn over the picture's
rows 0 to 6 (`head_over`). The view shown when the page is turned under a touched knob keeps the page's name large; its
marks and its row of boxes went, and the header and the strip are there instead.
The strip (`page_strip`), for 600 ms after the wheel turns a page, and when it is turned at the first or last one: a bar
of 6 dots a page with 1 between, centred, on row 63, this page's on 62 and 63; dark from one dot left to one dot right.
On a front item no bar is the thick one.
Not touched: the header at the chain (the chain's own marks); the pages of a return and of the mixer in Session Mode;
the fronts of ARP, CHORALROOT, RAKE, GRIII, HARMONOSCOPE and MONITOR, which had no page marks and whose pictures (or, in
HARMONOSCOPE, a header of its own) use the top rows. Those are back with the owner.
`tests/header189.txt` (FM TONE: rest, strip, after it, last page, the wheel past it, front, under a touched knob) and
`tests/greyed193.txt` (the other instruments): the words drawn, and the number; shots `hd0` to `hd8`, `gr0` to `gr8`.

### 190. The Session grid's clip states
`draw_clips`: the chosen clip (the chosen track's) in brackets, the clip 8 by 7 inside them, with a play mark of three
columns or a dark square of 4 by 3; getting ready: a frame with a lit play mark, then the frame alone; stopping: filled
with a dark square of 6 by 5, then the frame alone, both at the grid's 250 ms blink. The chosen clip's own states stand
still, as the spec draws them. `tests/scenes192.txt`, shots `se0` to `sea`: every state, chosen and not, both halves of
the blink.

### 191. The settings list: three cursors, two faces
A row changed where it stands: the switch and a large value, as before. A row a press does something on (PAGE, SAVE
REPORT, EXIT): the circle with a dot in it, its name in the list's small face. A reading (VERSION, BETA): the dot, its
value small at the right edge. SOUND is a reading, "SOUND ON", while nothing keeps the Move quiet, since a press then
lets nothing go; with the test mode or a listening page it is the circle, with its name whole ("SOUND: TEST 10%").
Every other list keeps its cursors. Two new kinds, CUR_PRESS and CUR_READ; `tests/shiftmap.txt` expects EXIT's. The
FM-1's list is as it was but for VERSION, BETA and SOUND, whose values stand apart from their names there as well.
`tests/settings191.txt`, shots `st0` to `st7`.

### 192. Copy and delete a scene
Session Mode: Copy held and a track button copies that scene; with Copy still held, another track button pastes it
there, and another again; the same button copies it again. Copy let go forgets which was first, so the next press copies.
Delete held and a track button deletes that scene; the ones below move up, as on the page. The engine's SCENE_OP, which
the page uses, a step of undo each. Said: "SCENE 1 COPIED", "SCENE 1 PASTED TO SCENE 3", "SCENE 3 DELETED"; a refusal
says why. Note Mode's Copy and a track button is as it was. `tests/scenes192.txt`: a copy, two pastes, a delete, one
Undo.

### 193. A slot is greyed in its picture, never in its name
`icons_named`: the grey covers the picture's 13 rows; the name stays whole. `tests/greyed193.txt`, shot
`gr0-zones-grey`: ZONES page 4 in a new project.

### 194. One short form a word
`lab_fit`: FEEDBACK is FDBK, PREDELAY is PRE, VELOCITY is VEL, whether or not the whole word would have fitted. Spoken
names and the knob card's full names do not change. `tests/header189.txt`: FDBK drawn and FEEDBCK not, on FM TONE.

### 195. A list choice is not an empty bar
FM TONE's and ELASTICAT's SRC and DEST 1 to 8 have the signs of WAVES' SOURCE and TARGET (PIC_RT_OUT, PIC_RT_IN); DEPTH
is as it was. The knob's card shows the same sign larger. Shots `hd3-tone-mod`, `gr6-elasti-mod`.

### 196. SCOPE fills the screen
Inside SCOPE the picture has all 128 by 64 dots in all ten kinds, with no header. After a page change or a touch of the
wheel the header is over its top 7 rows and the strip over its foot for 1.5 s. A knob's card is as it was; SCOPE at the
chain is as it was. Two pictures had been made for 51 rows: ZOETROPE's loops are 53 high, so on the whole screen they
are drawn 1.2 times nearer, to cover it, with their sides cut (`zoe.c`; the page and the FM-1 as before); and its
pixels' dither and BARS' blocks now go by the screen's own rows. `tests/scope196.txt`: no header at rest in each kind;
the header there at 1.3 s and gone at 1.6 s, after a page change; after a touch, the same. Shots `sf0` to `sfb`.

Asked, and not acted on: which of SCOPE's 17 values each kind reads as it draws (KIND apart). What the Move's picture
reads; in brackets what only the page's picture reads.
- WAVE: TIME, SYNC, GAIN, CHANNEL, TRIGGER, LEVEL (TRIGGER up or down only), FREEZE, 1 SHOT.
- XY: the same; CHANNEL only in what TRIGGER listens to.
- FRACTAL, TUNNEL, STARFIELD, PLASMA: SPEED (not while SYNC is on), SYNC, REACT, FOLLOWS, SHAPE, FREEZE.
- BARS: SPEED, REACT, SHAPE, FREEZE.
- FEVER DREAM: SPEED, REACT, FOLLOWS, SHAPE, MADNESS, EVOLVE, ART, FREEZE (PALETTE).
- LIGHTHOUSE: SPEED, REACT, FOLLOWS, SHAPE, MADNESS, ART, FREEZE (EVOLVE, PALETTE).
- ZOETROPE: SYNC, GAIN, TRIGGER, SPEED, REACT, FOLLOWS, SHAPE, MADNESS, EVOLVE, ART, PALETTE (here only whether it is
  NEGATIVE, and that it was changed), FREEZE (CHANNEL, and PALETTE whole).

`make check`: all passed.

## 197. SCOPE's first page is headed with its kind

The owner's answers of 14 December 2026 to the questions of 188 to 196. Built: SCOPE's first page, "The kind": its
header reads SCOPE: and the name of the kind that is drawn, a step's lock included (SCOPE:WAVE, SCOPE:FEVER DREAM), as
in `21-scope-page-change.png`. The other three pages keep their names, and the spoken words are as they were ("Scope,
SCOPE, page 1 of 4"). `tests/scope196.txt`: each of the ten kinds drawn in the header, and not on page 2; shot
`sfc-kind`.
Decided: the fronts of ARP, CHORALROOT, RAKE, GRIII, HARMONOSCOPE and MONITOR keep no header ("No header"). Held until
they are drawn: EVIL GENIUS's pictures lower, under the header; the page boxes of Session Mode's returns and mixer.

`make check`: all passed.

## 198 to 200. The Move's screen, round 2 (docs/mockups/move-screen/NOTES.md, parts 10 to 12)

The owner, 14 December 2026: "Mockup board is approved.", and of each part on its own picture, "Agreed". One test for
the three, `tests/round198.txt`; its shots were compared with the pictures dot by dot. Nothing committed.

### 198. EVIL GENIUS's front: the jar moves down
The jar with its lid and electrodes, the computer under it with its sparks, the two screens with the beat's light, and
the three stars beside them are 8 rows lower (`EG_Y0`); the floor, the figure, the lift and the stars over it stay. A
new note's bolt starts from under the computer where it stands now. Beside `23-evil-front-new.png` only what moves
differs (sparks, bubbles, the lift), and the header's icon: the picture has it at x 122, the spec's words "as built",
which is x 118, where it stays. Seen when it plays: the computer's feet reach row 55 and a high note's platform row 53,
so at the left they cross, and the figure walks behind the computer's feet there. Shots `ra0` to `ra2`.

### 199. EVIL GENIUS's OWN page: the loop flag comes back
The flag, the columns, the line and the frame of the step held are 3 rows lower, the large name 2: it ends on the last
row, and the strip is drawn over its foot while it shows. Shots `ra3-own-strip`, `ra4-own`.

### 200. A return's page marks in Session Mode
The row of boxes is gone (`marks` with it). An effect of more than one page has the page icon at x 116 to 119, rows 55 to
59, and the page's number ending at x 126; after Shift and the wheel the strip is at the foot for 600 ms, at the first
and last page too, as a device's. One page: neither. The picture has the number one dot further left than the spec's
words; the words are built. A return's name had ten letters, and the tenth stood where the icon is: with an icon it has
nine. So UTILITY gives up the space after the letter (A:UTILITY) and SPECTRUM loses its last letter (A:SPECTRU); back
with the owner. The mixer's pages are as they were: their title has a row of nine small boxes, a box a page, which the
spec says they do not draw; back with the owner too. Shots `rb0` to `rb6`.

`make check`: all passed.

## 201, 202. The Move's screen, round 3 (docs/mockups/move-screen/NOTES.md, parts 13 and 14)

The owner, 14 December 2026, asked whether to build the corrected B1 to B3: "Yes, build B1-B3". Part 15 (MACROS on the
belt) is not built: what the spec leaves open went back as questions. Nothing committed.

### 201. The sign that a device has the steps
Four step buttons, 2 by 3 dots each, on rows 2 to 4. On the fronts of ARP, CHORALROOT and GRIII a lit tag at the top left
with the sign and the device's name; in the header of EVIL GENIUS's OWN page, QUARTET while it records and PULSE GATE's
page, after the title. While an ARP's step is held its screen has a title bar, "STEP 3", so the sign is after that. One
test says when: `c_steps_own`, which is `own_steps` and PULSE GATE's page. PULSE GATE:MAIN and the sign end at x 73, and
the page has no number: there is room. Said after the view's own words: "The steps are ARP's"; the others by the name
they are spoken by ("Choral Root's", "Gree's", "Evil Genius's"). EVIL GENIUS's sentence came to 169 letters, so a spoken
line holds 199 now, not 159. `tests/round201.txt`: the words and the tag on ARP, CHORALROOT, GRIII, PULSE GATE and
QUARTET, not on RAKE, and gone on leaving; shots `sa0` to `sa7`. Beside pictures 35 and 36 the only other dots are the
page strip and the number of steps.

### 202. A value a macro holds
Touched: the card has MACRO, a bar as far as the macro stands, and the macro's name large, as picture 39. A name of more
than ten letters goes through `lab_fit` with ten for its limit (TONE SWEEPER: TONE SWEPR). Two cards have a wider
picture than the one drawn (a pictogram at twice its size, to x 63; a filter, an envelope, a wave, to x 76): there MACRO
and the bar stand where that card's number and bar stood, x 68 and x 80, and the wide one is 4 rows less high, clear of
the name. Turned: HELD BY and the macro's name, in the small face when the name is too long for the large one, as any
message is. Said: "Delay Feedback, 45 percent, held by the macro Tone Sweep" and "The macro Tone Sweep holds that value:
turn the macro"; a macro with no name is "macro 1". `tests/held202.txt`, shots `sb0` to `sb8`.
EQ 8's first page has a card and knobs of its own, and a FREQ or a GAIN a macro holds there neither turns nor says why,
as before this; that is back with the lead. So is a fault found on the way and left alone: the name of a macro that has
one already is not in the editor when it opens (`m_mac_name`'s answer is not used, core/ctl.c, OV_MACRO).

`make check`: all passed.

## 203 to 205. MACROS on the belt, and two fixes (docs/mockups/move-screen/NOTES.md, part 15 and its answers)

The owner, 14 December 2026, of the answers to the six questions that stopped part 15, and of the two fixes: "The
answers seem reasonable". Nothing committed.

### 203. MACROS on the belt
The first box of the belt of every track that is not empty, before its sequencer (`DV_MACS`). Its icon in the middle box
is the picture's, dot for dot, and not lit as a tile; beside the middle it is the same eight bars small. How full the
bars stand is the picture's, not the macros'.
Its page is there at once, as the other boxes' are: the header lit, the track's name and MACROS (MACROS alone for a track
with no name); eight slots with the macro's name as a slot's is brought to seven letters, and a bar; one that holds
no value greyed in its bar; a line of 6 dots over the name of the one turned last. More than eight: page 2 by Shift and
the wheel, with the page icon, the number and the strip. A press opens NAME and COUNT. A step held and a knob turned:
nothing moves and "Macros take no step locks" is said; the step is not set or cleared by its release. The steps and
pads are the clip's and the notes'.
The MACROS row of a list comes here, and the FM-1's macro key; the old KIT MACROS view and its state (`C.macv`,
`C.mac_bank`) are gone. The list a press opens is still headed KIT MACROS on every kind of track; asked.
The wheel's place on it is kept with the project as any other box's: DEVICE_CHOOSE takes 19 (`FD_DEV_MACROS`), refused on
an empty track. A rack loaded from the Move puts the wheel on it if a macro holds a value.
Found on the way and fixed with it, since MACROS could not have been used with a page open: the page answered a box it
has none of (a modulator, and now this) with its own choice, which took the Move's wheel off it. It now sends its choice
only when it changes (`selSync`).
`tests/macros203.txt`, shots `sd0` to `sd5`; `mfxtest`: chosen, kept when a MIDI effect goes, saved and read back,
refused on an empty track; `fm1test`: the FM-1's macro key; `web/test.mjs`: thirty turns of the page's loop with the Move on 19 and on 12 send nothing,
and a device chosen in the page is still sent. `tests/more99.txt` leaves MACROS by the wheel now.

### 204. Part 14 on EQ 8's first page
A FREQ or a GAIN of the band shown that a macro holds has the card, the message and the words of 202; the page's other
knobs, and the same two when nothing holds them, keep their own. `tests/held202.txt`, shots `sc0` to `sc2`.

### 205. Renaming a macro that has a name
The editor opened with whatever was in memory, since the name asked for was not used. It opens with the macro's name.
`tests/held202.txt`: TONE SWEEP, and two letters typed after it.

`make check`: all passed.

## 206. The macros' list, and a return's name uncut

The owner, 14 December 2026, of four answers to what 200 and 203 had asked: "Your answers seem good to send". Built:
the list a press on MACROS opens is headed MACROS on every kind of track; and a return's large name is never cut: the
slot holds ten letters, nine beside the page icon, and where "A: " and the name do not fit it whole the name is drawn
alone. So SPECTRUM, UTILITY, DESTROY and FLANGER stand alone beside the icon, and with one page the names of eight to
ten letters, CAT VERB and PULSE GATE among them, which gave up the space after the letter before. The voice keeps the
letter. Decided as built: MACROS before the sequencer, its icon's fixed bars, and EVIL GENIUS's figure behind the
computer's feet. The mixer's nine small boxes are not decided. `tests/macros203.txt`, shot `sd6-list`;
`tests/round198.txt`, shot `rb5-long`; `tests/returns.txt`, shot `ret-2-catverb`.

`make check`: all passed.

## 207. The mixer's page marks

The owner, 14 December 2026, asked whether to replace the mixer's nine page boxes with the page icon and number, as on
devices: "Yes, replace them". The boxes are gone; the icon and the number stand dark on the mixer's lit bar where a
device's header has them, the number ending at x 126. The number is the page's place among Session's nine (CLIP, TRACK,
LEVEL, PAN, SEND A, SEND B, the two returns, MASTER), which is what the boxes marked: TRACK 2, LEVEL 3, SEND B 6. The
title's words, the bars and the track numbers are as they were.
The strip after a page change is not built: nine bars are 62 dots wide, and with their dark edge they would cover rows
61 to 63 from x 32 to 95, where the numbers of tracks 3 to 6 have their last row and the chosen one's tile its last two.
Back with the owner. `tests/round198.txt`: the number on SEND B, LEVEL and TRACK; shots `rb6-mixer`, `rb7-level`.

`make check`: all passed.

## 208. The mixer's numbers from TRACK, and SCOPE's kind as its large name

Round 4 of docs/mockups/move-screen/NOTES.md, parts 16 to 18, the owner's answers of 14 December 2026.
- 16, "No strip (Recommended)": the mixer has no page strip. Nothing to build; 207's question is settled.
- 17, "TRACK is 1 (Recommended)": the number in the mixer's bar counts from TRACK: TRACK 1, LEVEL 2, PAN 3, SEND A 4,
  SEND B 5. CLIP, the page before them, shows none, as before. The voice names the mixer's pages without a number, so no
  words change. The spec's "the last page shows 8" is MASTER, which has no bar and no number, and the two returns show
  which page of their effect it is: where MASTER's 8 would stand is back with the owner.
- 18, "The kind (Recommended)": when the wheel turns SCOPE's pages with a knob touched, the first page's large name is the
  kind, as its header has it (`sc_kind_name`). Over ten letters it is shortened by part 14's rule: FEVER DREAM, the only
  one, is FEVR DREAM there, and whole in the header. The voice gives the page by its kind too, whole: "Scope, FEVER DREAM,
  page 1 of 4", where it said "Scope, SCOPE".
`tests/round198.txt`, shots `rb6` to `rb9`; `tests/scope196.txt`, shots `sg0` to `sg3`.

What each kind reads when it draws on the Move (asked for SCOPE's pages by kind; nothing built from it). KIND is read by
all; SPEED is not read by 3 to 6 while SYNC is on.
1. WAVE: TIME, SYNC, GAIN, CHANNEL, TRIGGER, LEVEL, FREEZE, 1 SHOT.
2. XY: the same; CHANNEL only says which signal RISING and FALLING watch.
3. FRACTAL: SPEED, SYNC, REACT, FOLLOWS, SHAPE, FREEZE.
4. TUNNEL: as FRACTAL.
5. STARFIELD: as FRACTAL.
6. PLASMA: as FRACTAL.
7. BARS: SPEED, REACT, SHAPE, FREEZE.
8. FEVER DREAM: SPEED, REACT, FOLLOWS, SHAPE, MADNESS, EVOLVE, ART, FREEZE. PALETTE in the page alone.
9. LIGHTHOUSE: SPEED, REACT, FOLLOWS, SHAPE, MADNESS, ART, FREEZE. PALETTE and EVOLVE in the page alone.
10. ZOETROPE: SPEED, SYNC, REACT, FOLLOWS, SHAPE, MADNESS, EVOLVE, ART, PALETTE (on the Move, NEGATIVE alone shows),
    TRIGGER, GAIN, FREEZE. CHANNEL in the page alone.
In WAVE and XY, LEVEL is read while TRIGGER is RISING or FALLING, and SYNC takes over from TRIGGER.

`make check`: all passed.

## 209. The mixer on the pads, and Session Mode's steps

Round 5 of docs/mockups/move-screen/NOTES.md, parts 19 and 20, approved by the owner on 14 December 2026: "I approve the
new mockups".
- 19: on LEVEL, PAN, SEND A and SEND B of the mixer that Shift + Step 12 opens in Note Mode (`c_fad`), a pad held is a
  target for its column's track (`fad_tick`): the whole range in 4 s at no pressure and 0.5 s at the most, in a straight
  line; two pads beside each other are the place between. The value goes the way a knob's does (`param`), so Record
  writes it as locks, and a value a macro holds is refused in the same words, once. A hold is one step of undo: the engine
  kept none for the mixer's values, so there is a new kind (`u_push_mix`), used only where the sender names a step, which
  a knob and the page do not. The lights are `fad_led` and `mix_led`; the meter is `d_meter`, which the lights can read.
- 20: S1 and S2 in Session Mode are the same code (`mix_s1`, `mix_s2`). Loop is the stop mode (`C.stopm`). Shift + a
  double click on a pad opens its track in Note Mode. A knob touched on LEVEL to SEND B chooses its track (`mix_choose`,
  with no popup), in both mixers; it does not leave the mixer.

Not in the spec, and done the nearest way:
1. Two fingers do not leave at once, and the one left alone would pull the value to its own target. After the first is up
   the value waits 0.1 s for the second.
2. Two pads of a column that are not beside each other, or more than two: the last pressed counts, with the pad beside it
   if that is held.
3. S2 on the chosen track changes nothing and says that it is always armed, as the page does (185). On an audio track the
   engine refuses, in its words.
4. A track both muted and soloed is silent (a mute wins), so its S1 is dark red. A double click on a muted track leaves it
   so, since the second click takes back the first one's unmute.
5. S1 and S2 show no message on the screen ("The screen is unchanged"). The stop mode shows one.
6. A scene stopped with the stop mode on is said "Scene 1 stops".
7. Loop's light is dim while the stop mode is off, as it is in Note Mode: a button with a job is lit.
The words for a value are the knob's: "Track 4 Track Level: 3.9 decibels", not a percentage.

`tests/padmixer209.txt`, new. `tests/session.txt`: its double click on a left step, which opened the track, is now Shift + a
double click on the clip; no other test used those steps.

`make check`: all passed.

## 210. The mixer's page number on the belt

Part 21 of docs/mockups/move-screen/NOTES.md, the owner, 14 December 2026: "Yes, on the belt". While the wheel turns the
mixer's pages and the belt shows, the page icon and the number stand right of the large name, rows 55 to 59, the digit
ending at x 126: TRACK 1 to MASTER 8, CLIP none, in Session Mode and in the mixer of Shift + Step 12. At rest nothing
changes and nothing more is said. This settles 208's open question. No name is shortened: the longest, RETURN A and
RETURN B, end short of the icon. `tests/beltnum210.txt`, shots `bn0` to `bn8`.

`make check`: all passed.

## 211. A double click on S1 of a muted track

The owner, 14 December 2026, asked whether a double click on S1 should unmute and solo a track that is muted: "Yes, unmute
and solo". 209 gave the mute back, which left the track muted, soloed and silent. Now the first click's unmute stands and
the second solos (`mix_s1`), in both mixers. On a track neither muted nor soloed, and on a soloed one, it is as it was.
Open, with the owner: a track muted and soloed already. A single click on S1 of a soloed track makes it so, and so can the
page. A double click there is as 209 built it: the solo goes off and the mute stays. `tests/padmixer209.txt`.

`make check`: all passed.

## 212. A double click on S1 of a track muted and soloed: decided

The owner, 14 December 2026, on 211's open case: "Solo off, stay muted". That is what 209 and 211 built, so no code
changed: the solo goes off, the track stays muted and the other tracks are heard again. It is in part 19 of
docs/mockups/move-screen/NOTES.md, under the S1 rules. `tests/padmixer209.txt` now pins it in both mixers: one click on a
soloed track (muted and soloed), a double click (solo off, S1 dark red), one more click (unmuted, S1 blue and not yellow).

`make check`: all passed.

## 213. SOUND OUT, and a relaunch gives the Move its own sound

The owner, 14 December 2026: after a power cycle or relaunch the sound "was still going to the browser, even with my
computer off". They want the Move to have its sound after a relaunch, a way back on the Move itself, and the streaming
kept when they change window or tab. Their answers: "Wait for a click", "SOUND OUT, second row", "Until LISTEN is clicked",
and, of the time it stayed silent, "Shut down, no other device".

**What was found.** Nothing of the streaming is written to a file. A page left open with LISTEN on found the Move again a
second after a relaunch and asked for the sound again, so the Move went quiet. And the settings' SOUND row gave the sound
back only until the page's watch asked afresh.

**Built.**
1. The host keeps its own sound from its launch, whatever page listens, until LISTEN is clicked in one (`g_keep`,
   core/listen.c; message 6 has a byte more, the click). A page loaded before this has no such byte and cannot quiet it.
2. The host's hello says which launch it is (`run`). A page that was listening and finds another launch stops listening and
   says so; the same launch, after a link lost for a moment, is listened to again as before.
3. SOUND OUT is the settings' second row, under SPEECH: MOVE or BROWSER, "Sound out: Move", "Sound out: browser". A press or
   knob 1 gives the Move its sound, until LISTEN is clicked again. SOUND, the twelfth row, is gone.

**Not in the answers, and done the nearest way.**
- BROWSER cannot be chosen on the Move: with no page there it would be silent. The row then is a reading (a dot).
- When MOVE is chosen the page goes on hearing it too, as it did.
- BROWSER has no room in the large face beside its name, so it is in the small one.
- In the test mode the row says TEST and its percent, and a press ends that mode, as SOUND did.

**The silence with the computer off.** Not the streaming: a page not heard from for six seconds is let go, and a launch
starts with no page. The project open on the Move had **track 5 soloed**, set on 13 December between 13:25 and 14:38, saved
with it and so still there after the power cycle of 23:10, with track 1 chosen. On the simulator, with that night's backup,
track 1's pads give a peak of 0; with the solo off, 10871 of 32767. The resting screen is the same in both. That this is what
the owner met is likely, not proved. Nothing was changed for it, nor in their project: a question to them.

`tests/soundout213.txt`, new, with a `listen` command in the simulator; three checks in `web/host-test.mjs`. `settings191`,
`more99`, `more100` and `report8` count the rows anew. In a real page with the desk host, its sound at 0: LISTEN goes on
behind another tab, comes back after a link lost, waits for a click after a relaunch.

`make check`: all passed.

## 214. The page list on a held Capture

Parts 22 to 26 of docs/mockups/move-screen/NOTES.md, the owner, 14 December 2026: "Round 4 mockups also approved". Built as
written: Capture clicks as it is let go and held opens the list (`OV_PAGES`, `pl_*` in core/ctl.c; `draw_pages` in core/ui.c;
`pages_led` in core/leds.c). Pictures 40 to 44 and the simulator's five screens are the same dot for dot.

**A kit is not built**: the spec leaves it open. On a kit track Capture captures as it is pressed, as before, and a hold
opens nothing. So it does in Session Mode, the mixer, Sampling and Grab.

**Not in the spec, and done the nearest way.**
1. Colours: a device on the top row dim grey (40, 40, 40); a page its track's colour at the strength of a kit's pad at rest.
2. The macros' pages have no names. The screen has "1-8", and it is said "Macros, page 1 of 1, 1 to 8".
3. With the wheel on a + there is no such device: the mark opens on the one before it. At the chain, not inside a
   device, the page marked is its first, whose values the knobs have.
4. Going to a device opens it, as a press of the wheel does, and closes a page that stands over the devices (TRIG, the
   pad layout, the track's settings, the mapping view, a latched Loop Mode).
5. Pads 2 and 8 pressed from another device's place begin at SEQ and MIX.
6. While the list is open the knobs, steps and track buttons have no job, as in any list.
7. Words: a device by its own ("Sequencer", "Arpeggiator", where the spec's example has "Arp"); page names with a capital,
   but LFO, DCO and FX whole.

`tests/pagelist214.txt`, new.

`make check`: all passed.

## 215. The pinned page list, a kit's, and MOVE stops the page

The owner's answers of 14 December 2026 (docs/mockups/move-screen/NOTES.md parts 23, 27 and round 7).

1. **Pinned** ("If pinned, selecting a pad should not close the page", "At once, and also if you use the knobs/touch them
   you should see the parameters and be able to change them"): each pad press goes there at once and the list stays.
   The knobs are that page's: a touch shows its card and a turn changes the value; with the hand off, the list shows
   again. A second click of the wheel, Back or a press of Capture closes it where it is, and none of them captures.
2. **A kit** ("Same list, chosen pad's pages"): it opens there too; pad 3 is the chosen pad's sound, its pages ending in
   PAD and LAYERS. This replaces 214's "a kit is not built".
3. **MOVE stops the page** ("Stop the page"): choosing MOVE in SOUND OUT tells every listening page to stop (message 141).
   The page says "THE MOVE HAS ITS SOUND BACK: SOUND OUT, MOVE. CLICK LISTEN TO HEAR IT HERE." A page loaded before this
   does not know the message and goes on listening, with the Move playing too.
4. BROWSER on the Move ("No"): as 213 built it.

Not in the answers, and done the nearest way: while pinned **the wheel** goes at once too, as a pad press does, so the
list never marks a page you are not on.

`tests/pagelist214.txt`: the pinned list's three ways out, its knobs, and a kit.

`make check`: all passed.

## 216. Each effect's icon in the page list's chain

Part 28 of docs/mockups/move-screen/NOTES.md, the owner, 14 December 2026: "Approve". In the page list's chain an effect's
box holds its kind's icon (`PL_FX` in core/ui.c, made from `45-effect-icons.txt` dot for dot, in FD_INSERT_NAME's
order: all 37 kinds have one, and a device made outside the engine has the plug). MACROS, SEQ, the sound and MIX, and a
MIDI effect or modulator reached by pad 2 or 8, keep their icons. The belt is unchanged. `tests/fxicons216.txt`: the
screens of pictures 46 and 47, the same dot for dot. Only DELAY, REVERB and CASSETTE were drawn by a test; the other 34
are the file's rows as they are.

`make check`: all passed.

## 217. A saved solo, shown and said at launch

docs/mockups/move-screen/NOTES.md, round 7, picture 48. The owner, 14 December 2026: "Keep, show and say it", "Sounds
good" to the order, and "Just do one message, if multiple solos just say 3 tracks are soloed", "if 1 track say track 3
is soloed". The solo is kept. When the logo has gone (closed by a press and dissolved, or run out), the TRACK 5 / SOLO
message has the screen for its second and "Track 5 is soloed" is said; with more than one, 3 TRACKS / SOLO and "3 tracks
are soloed". With none, nothing more. `solo_notice` in core/ctl.c; `tests/solo217.txt`, its message the same as
picture 48 dot for dot.

Not in the answers, and done the nearest way:
1. The message waits for the logo's 0.8 s dissolve, so it is seen whole for its second; "Fever Dream" is said at the
   press as before, and the solo's words 0.8 s after.
2. With no logo (the test mode shows none) it comes at the start.
3. "The other tracks are silent" is dropped: the design session's reading of the owner's words.

`make check`: all passed.

## 218. The mixer's pages on a held Capture

Part 29 of docs/mockups/move-screen/NOTES.md, the owner, 14 December 2026: "Approve". In Session Mode and the Shift + step 12
mixer a 300 ms hold of Capture opens the page list for the mixer's nine pages (`mx_*` in core/ctl.c, `draw_mix_pages` in
core/ui.c, its lights in `pages_led`); the six icons and CLIP's glyph are 49-mixer-icons.txt's dot for dot, and a return's
box is its effect's icon of 216. Pictures 50 to 52 and the simulator's three screens are the same dot for dot.

**What a quick click does there today, found:** it captures what the chosen track just played into that track's chosen
clip, or says "Nothing was played to capture", as in Note Mode. It now does so as it is let go, as part 29 says; a hold
past 300 ms opens the list and captures nothing. The same change part 22 made in Note Mode.

Not in the spec, and done the nearest way:
1. CLIP and a return's pages are lit in the chosen track's colour, dim, as a page is in Note Mode.
2. A return holding its own delay, reverb or chorus has one page, as Shift and the wheel find today.
3. Going there is said as the wheel says it today ("Return A, Delay"; "SEND A"); held and let go untouched, the view's
   words as in Note Mode.

`tests/mixpages218.txt`, new; `tests/pagelist214.txt`'s Session Mode lines now click.

`make check`: all passed.

## 219. The owner's notes from the Move: dithered tracks, Capture and Sample lit, levels when stopped

docs/mockups/move-screen/NOTES.md, round 8, the owner's words of 14 December 2026.

1. **"No String F#9" (found, not changed).** It is STRUM's message for a note no string can play (`strum_tick`). In
   WEIRD_DROP, track 5's clip 1 (STRUM) holds a note of pitch 126, F#9, on step 17, velocity 83: in every backup since
   12 December between 09:54 and 13:38, and not before. How it was written is not known from the files. The clip is
   22 steps at 1/2X, 5.5 s a loop, so while track 5 is the chosen track and its clip plays the message comes once a loop:
   once for each key, again for the same key after 3 s. Two notes of pitch 18 (F#0) lie past the clip's end and do not play.
2. **"drop the diagonal slashes"**: the line through a muted track's column is gone. A track not heard, muted or left out
   by another's solo (`q_shut`), has its whole column dithered as a switched-off device is on the belt; its number whole.
3. **"no LEDs lit"**: Capture is dim (124) at rest, bright as before; dark only while another list is open, where it does
   nothing. Sample is dim on an audio track and on a kit, where it opens Sampling Mode, and on a sampler while Shift is
   held, where it is Grab; dark on a synth, an empty track and a sampler without Shift, where a press only says it
   cannot. (Dim is the design session's choice.)
4. **"when stopped ... always show the level values"**: on the LEVEL page's pads, stopped, every column is its level;
   playing, the meters as before. It changes at once either way.
5. A return's effect: not built, asked back. Today the mixer's belt shows the effect's icon and RETURN A, said "Return A,
   Delay"; the page at rest shows "A: DELAY" and its picture; the Capture list shows the icon and RETURN A, said "Return A,
   Delay, page 6".

`tests/owner219.txt`, new; `tests/padmixer209.txt` now plays for its meter lines.

`make check`: all passed.

## 220. A marked return's effect named in the mixer's Capture list

docs/mockups/move-screen/NOTES.md, round 8, item 5. The owner, 14 December 2026, on where the effect's name was missing:
"The Capture list". With RETURN A or B marked in the mixer's page list (218), rows 0 to 4 read the name of the effect it
holds (DELAY, or a chain effect's own name) in place of MIXER; the large name stays RETURN A. Every other page keeps MIXER,
and the belt is unchanged. Where the name goes is the design session's choice. So picture 52, which has MIXER there, is
no longer the screen dot for dot. `tests/mixpages218.txt`: DELAY drawn with a return marked, MIXER with PAN.

`make check`: all passed.

## 221. STRUM's NO STRING message off the screen

docs/mockups/move-screen/NOTES.md, round 8, item 1. The owner, 14 December 2026: "Get rid of the 'No String F#9' device
messages please". A key no string can play is no longer shown, for any note; it is still said ("F#9: no string can play
it"), once a key and again after 3 s, until the owner says whether that goes too. Nothing else on the screen tells of it:
STRUM's picture draws no missed key, and the knob card's NO STRING is for a fret knob past the last string, turned by the
hand. No other device has a message that comes from a clip as it plays; the others answer the player's own press (a bake
done, an instrument loaded, a sound that cannot be read). The stray note in WEIRD_DROP is left. `tests/review153s.txt`.

`make check`: all passed.

## 222. STRUM's no-string line no longer said

docs/mockups/move-screen/NOTES.md, round 8, item 1. The owner, 14 December 2026, asked whether "no string can play it"
should go as well: "Yes, remove it too". A key STRUM's strings cannot play is now neither shown (221) nor said:
`strum_tick` is gone. The engine still counts such keys (ST_VMISS), and nothing reads the count now. The knob card's own
NO STRING, for a fret knob turned past the last string, is unchanged. The stray note in WEIRD_DROP is left.
`tests/review153s.txt`: nothing said and nothing shown for E1 and D#7.

`make check`: all passed.

## 223. The owner's notes on the mixer: TRACK's pads, a solo that lets track 4 through, arming track 4

docs/mockups/move-screen/NOTES.md, round 9, the owner's words of 14 December 2026.

1. **"Track view should use pads and UI and only show the values for what I'm manipulating with the knobs."** In the
   Shift + step 12 mixer, the TRACK page's pads are now the pad faders of part 19 for the value its last touched knob
   turns: level, pan, send A or send B, drawn as that value's page draws them; level until a knob is touched (`C.tpar`,
   `c_fad_pg`). The screen's columns follow the same `C.tpar`, set once a tick, not while drawing. Before, on TRACK the
   pads played the chosen track's notes and the steps were its clip's; the steps are now S1 and S2 there too, as on the
   other four pages (part 19). Session Mode is unchanged. This is the design session's reading of the words.
2. **"if I double click track 3 to solo, every track mutes but track 4 is showing as unmuted"**: not a fault, the routes'
   rule (`gate`, core/seq.c). In WEIRD_DROP track 4 (AUDIO) sends its sound to track 3 (its output, `outs`, holds track 3)
   as well as to the master. With track 3 soloed, a track whose way out passes a soloed track is part of it, and is heard.
   Reproduced on a copy of the project: track 4's column whole, the other six dithered, its S1 blue. Nothing changed.
3. **"Pressing record arm button for track 4 shows 'Not Done'"**: S2 under track 4 in the mixer, and the engine's refusal
   is the rule of the arm (docs/mockups/arm/NOTES.md): "An audio track is not armed as well yet: it records sound while
   it is the chosen track". That sentence is said; the screen's NOT DONE is all `refused` has for it. The words for the
   screen are asked back. Nothing changed.

`tests/trackpads223.txt`, new.

`make check`: all passed.

## 224. A dot over an armed track's number in the mixer

docs/mockups/move-screen/NOTES.md, round 9, item 4. The owner, 14 December 2026: "Dot over its number"; its place, the
columns ending a row higher, is the design session's. On every page of the mixer that has the row of track numbers (LEVEL,
TRACK, PAN, SEND A, SEND B, in the Shift + step 12 mixer and in Session Mode) a record-armed track (`q_armed`: the chosen
track always, and every track armed as well) has a filled dot 3 by 3 in rows 52 to 54, over its number.

What moved with the lost row: a column's box is rows 11 to 51 (it was 11 to 52); its meter and its level's mark are drawn
on 39 rows in place of 40, so the mark can sit a row higher than before at most, and the dither of a track not heard
stops at row 51 so the dot is never dithered. PAN's dials do not move. The dot touches the bottom of its column's box, and
on the chosen track it joins the filled box of its number below it.

`tests/armdot224.txt`: LEVEL, PAN and Session Mode's SEND B, tracks 1, 2 and 4 armed.

`make check`: all passed.

## 225. CLIP out of the mixer's Capture list

docs/mockups/move-screen/NOTES.md, round 9, item 5. The owner, 14 December 2026: "Ok think this adds confusion because it's
not the clip normal mode, we're in the mixer mode, and I can just hit back to get back into the main clip mode." In the
mixer's page list (218) CLIP is gone: the second row's first pad is dark and does nothing, its place on the screen is a
dotted box, "Clips" is never said, and the wheel walks TRACK to MASTER only. Opened on the CLIP page, the list opens with
TRACK marked (the design session's choice). The CLIP page and Back are unchanged. Picture 51 no longer applies.

**What Back does from a mixer page today**, tried on the simulator: in the Shift + step 12 mixer a click of Back closes the
mixer and Note Mode's view comes back. In Session Mode a click of Back on a mixer page (LEVEL, PAN ...) does nothing and
says nothing; held, it says the view and stays on that page. Only the wheel goes back to CLIP there.

`tests/mixpages218.txt`: the dark pad, the wheel stopping at TRACK, and the list opened on CLIP.

`make check`: all passed.

## 226. Round 10: the TRACK page drawn, the pad mixer from Session Mode, the list's wheel by device, WHEEL

docs/mockups/move-screen/NOTES.md, round 10, parts 30 to 33, the owner's words of 14 December 2026.

1. **Part 30, "Mockup is good."** The mixer's TRACK page: no lit bar; "TRACK 3" in the 5 by 7 face, the four values'
   signs at x 47, 58, 69 and 80 with the last touched knob's in a filled box 11 by 9, its name at the right edge, a line
   along row 10. The columns are three rows shorter (rows 14 to 51) and drawn as that value's own page draws them; the
   target track framed from row 12 to the bottom. Said: "Track 3, pan, centre" on a knob, "Track 5, pan" when a pad in
   another column makes it the target. Pictures 53 to 55 show the columns filled; the text's "as its own page shows it"
   was followed (a box, the meter and the value's mark; PAN's dials).
2. **Part 31.** Shift + step 12 in Session Mode opens the pad mixer of part 19 (Note Mode's, the pads faders); Back, or
   Shift + step 12 again, closes it back to Session Mode on CLIP (`C.mix_from`).
3. **Part 32.** In a track's Capture page list the wheel moves the mark device by device along the chain, through each
   MIDI effect and each modulator, with no wrap; a fast turn moves several. Each lands on the page it was left on. The pads
   go on choosing pages. The mixer's list is unchanged.
4. **Part 33.** WHEEL, a row of the settings after FM-1 (its place is mine), ONE DEVICE as shipped or ALL DEVICES, kept
   with the other settings. With ALL DEVICES, past a device's last page the wheel goes to the first page of the next
   device in the chain with pages, and before its first to the last page of the one before, the view said as any page is;
   it stops at the chain's ends. The +, MACROS and a device with no pages are passed over or stop it.

Read only, for the returns and the master: a return today holds one effect, its own delay, reverb or chorus (`P.ret`) or
one effect of the chains' kinds (`P.ret_ins`, its values `P.retp`), fed by the tracks' sends and added whole to the mix,
with no level and no pan of its own. The master is DRIVE and GLUE, then its level, the metronome and the limiter. A chain
of places each would need, for each return and the master, the tracks' arrays (kinds, values, ids, on-off bits), their
own effect states in the engine (one each now, `PLR`), the project file's fields read and written, and the screens and
the page.

`tests/round10.txt`, new; `tests/pagelist214.txt` walks devices with the wheel; the settings tests count one more row.

`make check`: all passed (after `tests/round198.txt` was told of the TRACK page's new line).

## 227. The returns and the master as strips (part 34 A and B)

docs/mockups/move-screen/NOTES.md, part 34, the owner, 14 December 2026: "I approve of it as it stands"; the four answers
of the design session (unity, the master's order, a return heard under a solo, a mute that only silences) are in part 34.

**A, the engine and the file.** Return A, return B and the master each have up to four effect places (`P.xk`, `P.xp`,
`P.xid`, switched off by `P.xoff`), and each return a level, a pan and a mute (`P.rlv`, `P.rpn`, `P.rmute`). A return's first
place is what it held before (`ret`, `ret_ins`, `retp`, `id_fx`), so an old file, and the page, read it as they did; its
other three and the master's four are new. Order: a return's places in turn, then its level and pan by the tracks' laws
(0.8 is unity; the middle of the pan exactly unity), its mute silencing only its output; the master's DRIVE and GLUE,
its four places, then its level and the limiter. An empty return passes nothing. The file writes the new places as
devices of role `sfx` (at strip * 4 + place) and `"strips":[levels, pans, mute, empty]` only where a value is not as a new
project has it, so a project that uses none of it writes the same file as before. FD_NINST and the engine's pool of
places grew to hold them; they count against the budget as any effect. Command `STRIP_FX` (119): add, take out, move,
switch, mute; values by `PARAM_SET` with the new device numbers (DV_SFX, DV_SMIX). No step of undo, as a return's
effect had none.

**B, the Move's mixer pages 6, 7 and 8.** The chain, as pictures 56 to 58 (57 the same dot for dot): MIX, the effects, a
+ while a place is free, the free places dotted, the marked box filled, its name large. The knobs are MIX; a press goes
into the chain, the wheel walks it ("Delay, 2 of 3"), a press on an effect goes into its pages (the wheel walks them), on
the + opens the effects; Delete held with a press takes one out, Mute held switches it, Shift and the wheel move it; Back
comes out a level. Spoken: "Return A. Mix, Delay, Equaliser"; "Return A level, 80 percent". The Capture list on a strip:
its chain on the second row of pads, the marked effect's pages on the third; rows 0 to 4 name the marked box.

**Not in the spec, and done the nearest way; or changed by it.**
1. A return's first place gives only what its effect makes, as before (the sends are its input); its other places are as
   a track's effects, what they are given passes and their MIX is theirs. A first place's MIX starts all wet, the others'
   as on a track. Moving an effect into or out of the first place therefore changes how it mixes.
2. A return's own delay, reverb or chorus becomes the chain's DELAY, REVERB or CHORUS with the same values when it is
   moved or a place before it emptied; the engine plays them with the same code and row, so it sounds the same.
3. EQ 8 on a strip plays its first bands: its bands' numbers are a track's.
4. On the Move a press on a return's page no longer opens the list of what it holds (OV_RET); the page still sets a return's
   first place. The master's page no longer shows the processor's meter and the limiter's: the chain is there now.
5. The mute of a return has no control on the Move yet: part 34 C gives it the second bank's S1.
6. Level and pan are shown as percent and as the tracks' pan; the knobs at the page are level and pan (a return), level,
   DRIVE and GLUE (the master).

**The cost.** `fd-bench --strips`: a synth holding four notes with both sends up, then ten of the dearer kinds put on
(REVERB, TAPE ECHO, PHASER; BLACK HOLE, RINGS, PHASER; COMP, EQ, REVERB, LIMIT). On this Mac, scaled by 15 to the Move:
9.3% of a block more, the 99th percentile 14.5% before and 23.8% after, against the budget of 70%. On the Move itself (`build/move/fd-bench --strips --core 1`, run from /tmp beside the host, which was playing nothing): 217 us a block before, 494 us after, 277 us more, **9.5% of a block**; the 99th percentile 26.4% before and 20.5% after, which the host beside it makes uneven.

**The page.** It is the same engine, so it plays the new places; it finds a project's devices by role and place, so the
new role is passed over. `web/test.mjs`: a project with DRIVE in the master's first place and the strips' values is
opened, rendered with no fault and written back with them.

Tests: `tools/routetest.c` (second place fed by the first, level, pan and mute, the master's four and a fifth refused,
the file, 200 changes leaving nothing behind); `tests/strips227.txt`; `tests/returns.txt` replaced (its list is the
page's now); `tests/round198.txt`, `tests/beltnum210.txt` and `tests/mixpages218.txt` follow the strips.

`make check`: all passed (after `tests/buses.txt` and `tests/returns111.txt` followed the strips, and `tools/cmdtest.c`'s session took STRIP_FX).

## 228. A mixer's second bank: the returns and the master (part 34 C)

docs/mockups/move-screen/NOTES.md, part 34 C, picture 59; the owner's words: "use the hamburger button that normally switches
between clips and session view to switch between mixing tracks and mixing returns/master".

While a mixer is up (the Shift + step 12 mixer, and Session Mode's own pages with columns: TRACK, LEVEL, PAN, SEND A,
SEND B) a click of Note/Session switches between the eight tracks and the returns and master (`C.mixbank`, `c_mixbank`),
said "Returns and master" and "Tracks"; its light is bright in the second bank. Back closes the Shift + step 12 mixer and
its bank with it. In the second bank the first three columns are RETURN A, RETURN B and MASTER, numbered A, B and M, the
other five dotted and dark; the bar reads RETURNS. LEVEL: the three levels; PAN: the two returns' pans; SEND A, SEND B:
empty. On the pads the columns are faders as a track's (`c_mcol` gives a column's value), the meters each return's output
(`x_ret_meter`, new) and the master's; S1 mutes a return ("Return A muted"), dark red while it is; the master's S1 and every
S2 have no job. TRACK: the chosen one of the three (`C.strk`), chosen by a pad in its column or a knob touched, its level
and a return's pan on knobs 1 and 2, its name RET A, RET B or MASTER on the line (RETURN A does not fit beside the signs).

**Found, and asked:** on Session Mode's own pages with columns the button now switches the bank, so Session Mode is left
from them by the wheel to CLIP first; Back there does nothing yet (that is the open question about Back on those pages).
The meters of a muted return show nothing. The strips' faders are white.

`tests/bank228.txt`, new; `tests/padmixer209.txt` and `tests/mixpages218.txt` go to CLIP, or are in Session Mode already,
before they leave it.

`make check`: all passed.

## 229. The returns and the master as tracks, outside a mixer (part 34 D)

docs/mockups/move-screen/NOTES.md, part 34 D; the owner's words: "When not in mixer maybe use Shift + 'Note/Session' button to
switch the banks to the returns and master, and you switch between each using the track buttons and can see and edit
their devices in the same way as any other track."

Shift + a click of Note/Session, outside a mixer, puts the returns and the master in place of the tracks (`C.sview`,
`c_sview`), in Note Mode; again, and the track that was chosen is back. The first three track buttons are RETURN A, RETURN B
and the MASTER, the chosen one white, the others grey, the fourth dark; each says "Return B. Mix, Reverb". The chosen one
is shown as its chain (the page of part 34 B, its name alone on the bar), and edited as a track is: the wheel along the
chain, the knobs the marked box's values (MIX, or an effect's page), a press into an effect's pages, Back out to the chain
and no further, the + opening the effects, Delete or Mute held with a press, Shift and the wheel to move one. A held
Capture opens its page list: its chain on the top row of pads (MIX, then its effects), the marked box's pages below, the
mark, going and the pin as a track's, the wheel along the boxes. Note/Session's light blinks slowly while there; the pads
and the steps are dark and do nothing (part 34 E gives the steps locks); a quick click of Capture says "Nothing to capture
here: the returns and the master keep no notes".

Not in the spec, and done the nearest way: in Session Mode, Shift + Note/Session also goes to Note Mode and the returns
(part 34 E puts their clips in Session Mode); Note/Session alone is the mode's, as before. The Shift + step shortcuts are
the chosen track's as ever, unseen behind the returns.

`tests/sview229.txt`, new.

`make check`: all passed.

## 230. The returns' and the master's clips of locks (part 34 E)

docs/mockups/move-screen/NOTES.md, part 34 E. The owner: "Should work the same as main seq sequencer". Picks 1, 2, 3 and 6
stand (locks as a track's, clip settings through Loop, strip edits undone, a press alone selects); the design session's
calls: the strips stay off the timeline, and Shift + Note/Session in Session Mode stays there.

Each strip (return A, return B, the master) has 16 clips of its own (`P.sclip[3][FD_NC]`, the chosen one `P.ssel`), steps
of locks only: kept in the file as `"sclips"` and `"ssel"`, written only when a strip's clip was edited or another chosen, so
a project without them writes the same file as before. A lock names a strip's device by its id: MIX is `SX_MIX_INST(s)` (0 level, 1 pan or drive, 2 glue,
3 mute), an effect its place's id, a return's first place its `id_fx`. A lock on a return's own delay, reverb or chorus
first makes it the chain's kind of that effect, its values kept, so the lock has a row to hold; it sounds the same.

The engine (`core/seq.c`, `core/fx.c`): a strip's clip launches, queues and advances as a track's does (`q_slaunch`,
`Q.sx[3]`, `Q.sxcur`), at its own speed, length, first page and direction; Play starts the launched ones, Stop clears what
they hold. Its locks are put on its places, its MIX (the return's level, pan and mute; the master's level, DRIVE and GLUE)
and its effects as they play, and taken back when it stops. Recorded moves play stepped.

Commands: `FC_SCLIP` (120): launch, stop, choose, length, speed, first page, direction, clear, clear a step, double; the
edits a step of undo each (`u_push_sclip`, kind -12). `FC_SLOCK` (121): a lock on a step, or on the step playing with
Record on. A scene launches the strips' clips in its row with the tracks'; STOP ALL stops them too.

On the Move, among the returns (part 34 D's view): the steps are the chosen strip's clip, lit white where a step holds
locks, the step playing grey, the loop dim, past it dark. A press alone says the step and its locks. A step held and a
knob turned locks that value; with Record on, a knob turned while its clip plays locks the step playing. Delete and a step
clears it; Copy and a step copies, Copy and another pastes. Loop held: the wheel its length (Shift a page), the third row
of pads its speed, the top row its direction. The arrows its pages. Play starts its clip if it is stopped. In Session
Mode, Shift + Note/Session stays in Session Mode: the three strips' clips on the first three pad columns, launched and
stopped as a track's, the chosen strip's bar on top. This replaces 229's choice of Note Mode.

Shift + step among the returns: 1, 2, 5, 6 and 12 as ever. 11 switches the marked effect on or off. 14 a new clip (the
first empty one), 15 the loop doubled, 16 says the clip tools are for notes. 3, 4, 7, 8, 9, 10 and 13 are dark and say
why.

Not in the spec, and done the nearest way: Shift + 16 on a track opens the clip tools for notes; a strip's clip has none,
so it only says so. Copied locks are kept in the order they lie.

`tests/sclips230.txt`, new. `tools/cmdtest.c`: SCLIP and SLOCK in its session. `tools/routetest.c`: a return's clip of locks holds its level when launched and when its
scene launches it; it is kept in the file and undone.

## 231. A strip's effect drawn as the same effect on a track

The owner, 14 December 2026, after trying part 34: the DELAY on return A was drawn "completely different" from the same
DELAY on a track. The fault: when 227 built the strips' pages, the page inside an effect was drawn by `draw_strip` itself:
the strip's bar, the eight knob signs small (`icons8`) and the effect's name large (`page_name`), the way the old return
page drew its one effect. The knob cards were already the track's (`dv_focus` through `c_target`); the page at rest was not.

Inside an effect in a strip's place (mixer pages 6 to 8, and the returns shown as tracks) the page is now drawn by the
track's own code: `dv_header` (DELAY:MAIN, the pages' sign and number), then `dv_hero` and `dv_strip` or `dv_icons`, as
`dv_page` draws it on a track; the pages' strip along the bottom for a moment after a turn; the corner as in Note Mode. It is
said as a track's ("Delay, MAIN, page 1 of 1"), and with WHEEL set to ALL DEVICES the wheel goes on past a last page to the
next effect's first, as on a track. `lanes_pad` no longer reads the track behind a strip.

Checked for all 31 effect kinds, both ways in, against the same effect on track 2, pixel by pixel: the bar the same for
all; the body the same but for the animated signs (drawn at another moment), except:

1. PULSE GATE: the track's bar has the sign that the steps are its PATTERN; on a strip the steps are its clip of locks, so
   the sign is not drawn.
2. SCOPE, SPECTRUM and EQ 8: on a track their first page is a live picture (`dv_basics`, `sc_paint`), from what the engine
   keeps for a track's place (`x_scope_view`, `x_spectrum_view`, `x_eq8_view` and EQ 8's band settings). The engine keeps
   none of it for a strip's place, so a strip shows their knobs' pictures. Left as a question.
3. A return's own delay, reverb or chorus is another device than the chain's kind: five or seven values with RETURN, not
   the chain's with MIX. Its page is drawn by the same code, but shows its own values. Left as a question.

`tests/stripfx231.txt`, new.

## 232. SCOPE, SPECTRUM and EQ 8 on a return or the master (part 35, piece 1)

docs/mockups/move-screen/NOTES.md, part 35: "Live pictures. SCOPE, SPECTRUM and EQ 8 on a return or the master show their
live picture, and EQ 8's bands are edited there, as on a track." The owner: "1. fix this gap".

Model: every strip place, a return's first too, has its data beside its values (`P.xblob[3][FD_NINS][FD_MBLOB]`, as a
track's `iblob`): made as a new one's when an effect is put there (`x_blob_init`), moved with it, saved with its device
in the file (`registry.c` gives it to the writer; `store.c` reads it back) and given to the effect as it plays (the
context's `blob`, in `fx.c x_mix` and the master's places). EQ 8 on a strip read no bands before: it played as a new one.

Pictures: a strip's place is asked for as `FD_PT_STRIP(s)` and its place (`pic_at` in `fx.c`): `x_ins_now` (its values
with its step's locks), `x_scope_view`, `x_scope_art`, `x_spectrum_view`, `x_eq8_view` and `x_fx_view` take it as they
take a track's. On the Move the strip's effect page draws them with the track's own code (`dv_basics_at`, `sc_paint`);
inside SCOPE its picture has the whole screen and its header comes over it for a moment after a turn, and its first page
is called by the kind it draws, on the screen and in words, as on a track.

EQ 8's bands: its first page's knobs are the chosen band's (`c_sx_e8`, `e8_here`; the track's `e8_knob`, `e8_card`,
`c_e8_text` now take a track's slot or a strip's place), the knob card and words as on a track. `FC_DEV_BLOB` takes a
strip's device: as a strip's values are the project's, it is no step of undo.

Checked against the same effect on track 2, pixel by pixel, both ways in: SCOPE, SPECTRUM and EQ 8 the same.

Found kept for tracks only, not mended here (part 35 asks for them to be reported):
1. Undo: a track's effect edits are steps of undo; a strip's effect values and bands are not (as the returns' were).
2. Macros, modulators and the expression mapper reach a track's effects, not a strip's.
3. A SCOPE's SHAPE brought to NEXT by hand is counted for a track's SCOPE only (`x_scope_next`).
4. STUTTER's pads and PULSE GATE's PATTERN on the steps: a strip's pads are dark and its steps are its clip of locks
   (part 34).

`tests/stripeq232.txt`, new. `tools/routetest.c`: SCOPE and SPECTRUM on return A show the sound that reaches them, EQ 8
on the master draws its curve, reads its own bands (band 4 on the tone, on and off) and keeps them in the file.

## 233. DRY/WET, and a return's places alike (part 35, piece 2)

docs/mockups/move-screen/NOTES.md, part 35. The owner: "Why do we have alternative FX on returns? Use the same FX we have
available on tracks." And, on how the three become fully wet: "I would copy the Ableton Live Dry/Wet knob, when at 100%
that FX is fully wet. if a user adjusts the FX to be more dry, then yes dry signal will pass through adding to the
loudness." Only the behaviour is taken: no code, words or look.

DRY/WET: DELAY's, REVERB's and CHORUS's MIX is now DRY/WET (`fx.c`): the sound at full from 0 to 50 and fading to
nothing at 100; the effect rising to full by 50 and full from there to 100, full being the old MIX 100's on a track. Not a
straight line (the design session's first detail): the owner asked that old tracks open as loud as they were, and with
this law an old MIX m is DRY/WET m^2 / 2 exactly, in level and balance, with no new value; the design session chose it
(part 35). On the screen and in the page DRY/WET; said "Delay Dry Wet". A new one on a track starts at 12.5: the old MIX
50. A new project's returns read 64 (their DELAY and REVERB fully wet are the old MIX 100's, 1.5625 times the old
returns' first setting): the same sound as before.

A return is a track's: every place passes its sound as a track's effect does (`x_mix`: no place gives only its effect;
each gets the return's sound before its chain, as a track's effects get the track's). A new effect on a return, in any
place, comes fully wet (MIX, WET or DRY/WET at 100). The returns' own delay, reverb and chorus are no longer devices: a
new project's returns hold the chain's DELAY and REVERB, fully wet, with the old ones' first values; the page's old list
of three puts the chain's in, fully wet; an old preset of one goes into the return that holds the chain's of its kind.
Both returns may hold the same.

Brought over once (`m_dw_convert`, the file marked `"dw":1`; presets, kits and chains too, the page's own as well):
1. A return's first place goes fully wet, and what it gave is carried into the return's level (DELAY and REVERB: m^2 of
   the full one, the CHORUS 1.5625 m^2, by the returns' law; RESONATOR's and PITCH's MIX straight; the Elasticat effects
   played at full on a return whatever their MIX said, so it is set to full, and a lock or a map on that MIX, which did
   nothing, goes: `g_dw_gone` counts them). Proven for every kind, the three own ones too, at MIX 30, 60 and
   100: what it gives against what it gave, the most apart 3e-8 of the loudest (`tools/routetest.c`).
2. A track's DELAY, REVERB or CHORUS: DRY/WET m^2 / 2 (MIX 25: 3.1, 50: 12.5, 80: 32, 100: 50). Proven exact against
   the old law at MIX 25, 50, 80 and 100, in level and balance: the most apart 2e-7 of the loudest.
3. Locks, lanes and maps on an old RETURN move to the return's level at the nearest value; on an old MIX, to DRY/WET with
   the converted value; on the own ones' other values, to their places in the chain's row.

Presets, kits and chains from before (the file without `"dw"`) and the built-in effect presets are brought over the same
way; an old preset of a return's own delay, reverb or chorus goes into the return that holds the chain's of its kind.
The demo's KEYS chorus is given as its old MIX 30, brought over.

Tests changed with the rules: `tools/cmdtest.c` (the three own come back: now the chain's, fully wet, both may hold
the same), `tools/devtest.c` (a delay's mix given as the old MIX; a return's preset), `tools/fxctltest.c` (an old
chorus, as DRY/WET), `tools/seqtest.c`, `tests/returns.txt`, `web/test.mjs` (its own presets and kits marked
`dw`), and three strip tests in `tools/routetest.c` for the returns' new 64. The goldens are as recorded, all seven.
New: `tests/drywet233.txt`, and in `tools/routetest.c` every kind brought over, the tracks' level and balance, the locks
moved once, an Elasticat MIX's lock gone, and presets old and new.

## 234. The strips' effects as a track's: undo, and SCOPE (part 35, piece 3)

Two of the things 232 found kept for tracks only, mended as the design session asked:

1. Undo: a strip's effect put in, taken out, moved or switched (`FC_STRIP_FX`), a return's effect swapped
   (`FC_RETURN_SET`), EQ 8's bands set (`FC_DEV_BLOB`, the first of a gesture) and a preset put into a return are each a
   step of undo, as on a track (the journal keeps the strips' effects as they were: kind -13, `u_push_strips`; a command
   refused leaves none: `u_strips_hold`, `u_strips_keep`). As on a track, a knob's turn is not; a return's mute is the
   mixer's and is not either.
2. SCOPE on a strip keeps to its KIND as a track's does (SHAPE, ART, PALETTE, FOLLOWS; `scope_set`, shared), and
   FEVER DREAM's SCENE put to NEXT, by hand or by a step's lock, is counted for its picture (`SCNX` at `FD_PT_STRIP`).

Left for a design: macros, modulators and the expression mapper reaching a strip's effects.

`tools/routetest.c`: each kind of edit undone (and one redone); a SCOPE on the master counted twice for two NEXTs and its
SHAPE kept.

## 235. An ELASTICAT's moved slices and its further sounds lost on opening

Found installing 233: opening WEIRD_DROP dropped track 7's four slices moved by hand and its second sound. Not new
with 233: the file had them, but the reader took a track's `"cuts"` and its sixteen `"sounds"` before its devices, when
it did not yet know the track's instrument is an ELASTICAT (or a WAVES), and so left them out; any opening did. They are
read after its devices now (`store.c`). `tools/routetest.c`: an ELASTICAT's two cuts and its second sound come back.

## 236. A lock on a strip's effect from the mixer's pages

The owner, 14 December 2026: "I cannot steplock or sequence FX on the buses." Checked in the build on the Move: among the
returns (Shift + Note/Session) a step held and a knob turned in an effect's page locks it, and the lock is heard. But on
the mixer's pages 6 to 8, the way the returns were reached since 227, the steps were still the mixer's (S1 and S2 of
each track's column) and a knob turned with a step held only set the value: no lock could be made there. A fault against
part 34 E since 230, which gave the steps to the strips only among the returns.

Now on a strip's mixer page the steps are the strip's chosen clip, as among the returns: lit where a step holds locks,
the playing step grey, a press says the step, a step held and a knob turned locks it, Record and a knob lock the step
playing, Delete and Copy as there (`svs`, `c_sx_strip`; `c_mix_steps` leaves those pages). Loop and the arrows stay the
mixer's there; among the returns they are the clip's.

The owner's own path, given later ("Shift + session button, clicked track 1 for bus 1, entered the delay pages and then
used the steps to try and sequence the FX like I would on a track"), checked on the same build:
1. Among the returns, while playing, a step held and a knob turned made the lock, but the strip's clips started with none
   playing (230's choice), so nothing was heard until one was launched. A track's first clip plays from the start; a
   strip's now does too (`q_init`).
2. Its steps were lit unlike a track's: a lock white, the playing step grey. Now as a track's: pressed white, held and a
   lock in the strip's colour (A #7AA5D8, B #B29CF5, the MASTER #EAE6D4: the colours proposed for part 36), the playing step green,
   the loop dim in its colour, past it grey.
3. From Session Mode, Shift + Note/Session stays in Session Mode (230): there the track buttons are the scenes' and the
   steps the mixer's, so that way does not reach the effect's pages.
4. A press alone still only says the step (the owner's pick 4 of part 34 E); on a track it puts a note there. Left as it
   is: a strip has no notes.

Nothing on the screen says the steps are the strip's clip; only their lights do.

`tests/mixlock236.txt`, new. `tools/routetest.c`: return A's DELAY locked to DRY/WET 0 on every step of its clip sounds
as the DELAY set there by hand, and not as it does unlocked.

## 237. The returns and the master in the browser page (part 36, first stage)

docs/mockups/move-screen/NOTES.md, part 36; the owner: "Mockup 15 seems good". The three colours, from the page's own
look: return A #7AA5D8 (the page's FX_STEEL), return B #B29CF5 (track 6's purple toward the page's INK, apart from
track 6), the master #EAE6D4 (INK); the Move's step lights for a strip's clip use the same (236).

The page (web/js/main.js):
1. SESS and MIX: with MST on (as shipped; `ui.strips`) three columns at the right of track 8, before the scenes, as a
   track's: a header (its letter and first effect, "A DELAY"; MASTER), clip slots (launch, stop, choose; double-click for
   the lanes; right-click to rename, copy to the next empty slot, delete), a stop, a fader and a meter, a return's pan and
   its mute (its letter, lit when heard), the master's limiter bar. The master's old place in the scenes column goes
   while they are shown. MST shows or hides them; its old lower view of the returns and the master goes.
2. A strip chosen, the lower part is its own: DEVICES its MIX (a return's LEVEL and PAN, the master's LEVEL, DRIVE and
   GLUE), its effects as the same panels a track's effects have (switched, swapped, taken out, dragged along), a +;
   CLIP its chosen clip's lanes of locks, one lane a value (ADD A LANE; a press or a drag puts a lock, a double-click
   takes it off, a right-click on its name clears or takes away the lane), its length, speed, direction, double; ROUTES
   says a strip has none. The page's DELAY, REVERB and CHORUS panels now say DRY/WET (233 had left them MIX).
3. A strip's effects' live pictures are asked of the strip's place (`fxt`, FD_PT_STRIP).

The engine: `w_state` gives each strip's clip, waiting clip, step, meter, clips that hold something, level, pan and
mute (`core/view.c`); `SLOCK` takes a lock off with pad 1; `SCLIP` copies (10), names (11) and deletes (12) a clip; the
strips' clips are written in the project's head, so a change of them reaches a page's copy (`core/store.c`). The page's
commands: `w_stripfx`, `w_sclip`, `w_slock`, `w_sunlock` (web/js/cmds.js). Help for a strip's MIX (web/js/help.js).

Checked in a page, silent (?fresh&vol=0): the three columns and their mixers; return A chosen, its MIX (LEVEL -3.9 dB,
the new 64) and its DELAY's panel; its CLIP tab, a lane for DELAY FEEDBACK added and locks put on steps 3 and 5, drawn
there and the clip slot then marked as holding something. `web/test.mjs`: an effect put on a strip, locks put and taken
off, a clip named, copied and deleted, each in a client's copy.

Not yet checked in a page: moving a strip's effect by dragging, the MIX view's tall mixer for the strips, a strip effect's
live picture, a lane's value dragged.

## 238. A held step's lock on a strip, on the knob's card

The owner, after 236: "Step locks on the return FX's still do not work. I hold a step and when I turn the knob the knob
parameter is locked and does not change." The lock was made and was heard, and the words said it ("Lock, Delay Feedback:
50%"), but the knob's card, the one thing on the screen while a knob is turned, showed the effect's own value: with a
step held it looked for that step's lock in the chosen track's clip, never in the strip's (`c_target_get`). So the value
stood still under the hand. Since 230, on every strip page. 236's checks listened to the words and to the sound, not to
the card.

Now with a step held on a strip's page the card shows that step's lock in the strip's clip (`c_sx_lock_at`), or the
value itself where the step has none, as a track's does.

`tests/svcard238.txt`, new: step 3 held past the hold time, knob 2 touched and turned a click at a time, the card's
value followed (50%, then 55%), and held again it shows the lock.

## 239. A strip's page follows its locks as they play

The owner, after 238: "The FX parameters were locked now, during playback though the move's screen shows the parameters
and this does not animate as the parameters modulate." A track's page shows its values as they are heard
(`c_target_live`: the engine's `d_live_at` for a track's devices), its knob pictures and knob lights moving with its
clip's locks; a strip's device numbers were not among the ones it asks there, so a strip's page and lights showed the
values as set. Not a second path: the played value never reached what the screen reads. Since 230.

Now a strip's effects are read as they play (`x_ins_now` at the strip's place: its values with the step's locks over
them) and its MIX too (`x_smix_now`): the page's pictures and the knob lights follow, as a track's. As on a track, a
touched knob's card shows the value set, and the mixer's columns and pad faders the value set (a track's do the same).

The browser page: a strip's panels follow its locks while the clock runs, as a track's (`w_snow`, a strip's locked values
now, as `w_now` a track's; the worklet sends it while a strip is chosen). Checked in a page, silent: return A's DELAY
FEEDBACK locked high on every step of its clip by its lane: 45 % stopped, 100 % (in the lock's colour) playing.

`tests/live239.txt`, new: FEEDBACK locked to 100 on every step, first of a track's DELAY, then of return A's; knob 2's
light, the value as heard, is the same for both: its own value stopped, the lock's playing.

## 240. A strip's clips in the page over the link to the Move

docs/mockups/move-screen/NOTES.md, part 37, item 1. The owner: "In browser GUI I am not seeing clips that appear in
session for the returns and master." The page the Move serves reads what moves from the Move over the link (`w_tele`):
its first 188 numbers, the tracks'. 237 put the strips' 24 after them in `w_state` and in the page's own engine, but the
link still sent 188 and the page read 188: over the link a strip had no clips, no meter and its level at nothing. A page
with its own engine (what 237 was checked in) had them. Since 237.

Now the link sends 212 (`core/view.c`) and the page reads 212 (`web/js/remote.js`). A strip chosen in a page over the
link is said to the Move with the pictures it asks for (message 8's last byte, `plat/net/serve.c`), and the Move answers
with that strip's effects' pictures and, after them, its locked values (`w_tele_fx`, `w_snow`), as the page's own
engine gives them.

`tools/routetest.c`: the telemetry holds return A's level and return B's clip that holds a lock.

## 241. MIX last in a strip's chain

Part 37, item 2: "The MIX device should be placed at the end like on tracks." On the Move a strip's chain is its effects,
a + while a place is free, then MIX: on its page, along the wheel, in the words ("Return A. Delay, Mix"; "Delay, 1 of 2"),
in the page list (its effects, then MIX). A box keeps its number (0 MIX), so locks, pages and the rest are as they were
(`c_sx_box_at`, `c_sx_pos_of`, `c_sx_pl_box`, `c_sx_pl_col`). Going into a strip, or choosing one, lands on its first
box. In the page, MIX after its effects and the +.

Thirteen simulator scripts walked the chain with MIX first; their counts and words are moved to the new order.

## 242. A strip's step plays as a track's

docs/mockups/move-screen/NOTES.md, part 37, item 3, the engine. A strip's step is on or off, as a track's: on, it holds a
note the strip does not sound (pitch 60), whose LENGTH is how long its locks hold and whose NUDGE moves it; its CHANCE,
CONDITION, FUNCTION and AMOUNT are the clip's trig for that step, as on a track. An on step plays its locks for its
LENGTH, moved by its NUDGE, when its CHANCE and CONDITION allow, and does its FUNCTION; after its length the values go
back to the strip's own. A step with locks and off is a ghost step, as a track's: its locks hold until the next step
that locks.

`core/seq.c` plays a strip's clip with the track's own step code (`do_step`, `passes`, the functions, the directions):
a play head is a track's (0 to 7) or a strip's (8 to 10). A strip's due steps are held (`ssched`) and let go after their
length (`sx_holds`). `FC_SSTEP` (122): a step on or off, its LENGTH, NUDGE, CHANCE, CONDITION, FUNCTION and AMOUNT, a
step of undo each. A lock put on a step (`FC_SLOCK`) puts it on, as a hold and a knob do on a track. `core/store.c`
reads a strip's clip with the track's clip reader (`read_clip`), so its notes and trigs come back.

`tools/routetest.c`: a strip's step plays its locks for its length, by its chance and its condition, as a track's
(LENGTH 2: off, off, then the lock; CHANCE 0: never; 1:2: every other pass).

## 243. A strip's steps and SEQ on the Move

Part 37, item 3, the Move. A strip's chain begins with its SEQ, as a track's: SEQ, its effects, a + while a place is
free, MIX. Going into a strip still lands on its first effect; SEQ is a turn to the left ("Sequencer, 1 of 3"). In it,
two pages as a track's SEQ, less what needs a note: TRIG (LENGTH, MICRO, CHANCE, CONDITION, FUNCTION, AMOUNT) and CLIP
(SPEED, LOOP LEN, DIRECTION). With a step held, a knob sets that step's value, two clicks a step as on a track; with
none, a TRIG knob says "Hold a step to set its Note Length".

The steps, among the returns and on a strip's mixer page: a quick click puts a step on (white) or takes it off, with its
values and locks (as a track's step clicked off). A step held and the wheel: its LENGTH, a third of a step a click,
Shift a whole step. Held and Left or Right: its NUDGE, a 24th of a step, Shift a quarter. A held step that is off is put
on first. Delete and an on step: cleared, whole. Lights: on white, off with locks the strip's colour, playing green.

Screen and words: SEQ's box drawn as steps in the chain and in the page list; "Sequencer, TRIG, page 1 of 2"; "Step 3,
Chance: 99%"; "Step 3, Note Length: 1.33 steps"; "Step 3, Micro Timing: 1 late"; "Step 3 on" / "off". The page list's
chain counts SEQ ("Return A, Delay, 2 of 3").

`tests/sseq243.txt`, new. Nine scripts moved to the new counts and to a click that puts a step on (strips227, returns,
mixpages218, mixlock236, sclips230, stripfx231, and the rest unchanged in what they test).

## 244. A strip's steps and SEQ > STEP in the page

Part 37, item 3, the browser page. A strip's devices begin with its SEQ > STEP, as a track's: the bar of what the
columns show (LEN, NUDGE, CHANCE, COND, FN; no NOTE, VEL or RATCH), the sixteen columns, its pages and loop, its
DIRECTION as pictures, the dice, and EXPAND: every row at once and the card's GEN and TOOLS (its STEP card is a note's
values, which a strip's step has not). Under the devices, its sixteen steps, as a track's: a click puts one on or off, a
hold or the tab under it chooses it, and a knob of the strip's MIX or effects turned is then locked there.

It is the track's own SEQ code, not a copy. A strip has a track's address below 0 there (-1 - s): `clipOf`
(js/view.js), `tr`, `trigAt`, `ghostAt` and `seqG` read the strip's chosen clip by it, and what that code sends for a
track's step goes to the strip's commands at one place (`sxSend` in `send1`): a note's length and nudge, the trig's
chance, condition, function and amount, a step on or off, a value let go, the loop's pages, the direction, and a SEQ
tool (`FC_SSTEP` op 7, the track's `m_tool_span` on the strip's clip, its steps one row of pitch 60). What a strip's step
has not (velocity, ratchet, slide, a pitch) goes nowhere. The row a strip shows is its own, so a track's comes back.
Info help `ret:seq`. Its trig values (CHANCE to AMOUNT) an off step keeps, as a track's.

Checked in a page, silent (`?fresh&vol=0`): return A's step 3 put on (its clip appears in the session); its LENGTH
dragged up; its CHANCE down to 45 %; step 3 chosen and DELAY's FEEDBACK turned: the lock in the CLIP tab's lane; the
direction RANDOM; EXPAND's TOOLS: REVERSE moved steps 3 and 6 to 11 and 14, said. `web/test.mjs`: a strip's step on,
its six values, a tool, its file, off, and a length refused on an off step.

## 245. A strip's macros and modulators: the shared piece (begun)

Part 37, item 4, first step. A track's mappings, macros and modulators (`nmap`, `nmac`, `map`, `mac`, `macname`, `mod`,
`modoff`, `modp`, `id_mod`) are one piece, `fd_mm` (core.h `FD_MM_FIELDS`), which a track holds as its own fields and as
`mm`, the same memory: no code that reads them changed. A strip is to hold one too, so the track's code for them serves
both. Nothing a person sees has changed yet; `make check` passes and the owner's projects are written back as before.

## 246. The design session's review of the strips (part 37), mended

The design session read and ran the builder's work and found fourteen faults and four lower ones. Each was checked
against the code; what was real is mended, each with a check that a strip does as a track does.

1. **Real.** Session Mode among the returns: a press on an empty slot only chose it, and the strip's clip played on; on a
   track the same press stops the track. Now chosen, and the strip stops ("Return A stops"), playing or not
   (`core/ctl.c` session_pad). `tests/sclips230.txt`: the same press on a strip and on a track.
2. **Real.** A return's first place switched off silenced the return: an empty first place does that by design, a
   switched-off one now passes what it is given, as its other places and a track's effects (`core/fx.c` x_mix).
   `tools/routetest.c`.
3. **Real.** The page: EQ 8's bands and SCOPE's options on a strip read and wrote the chosen track's effect. The
   panel's slot now carries a strip place's device number (`ibSlot`, `iblobDev`, `insDv` in `web/js/main.js`).
4. **Real.** Retrigger began the tracks again and not the strips. Now the strips too (`core/seq.c` q_retrigger).
   `tools/routetest.c`: a track and a strip each where Play would put them.
5. **Real.** The page cut DRY/WET to DRY/WE (DELAY's row and CHORUS's small panel now give it room) and a strip lane's
   name ("DELAY: FEED"): now its device over its value, each whole.
6. **Real.** The page made no strip edit a step of undo (its gestures went on with the step before). STRIP_FX, SLOCK,
   SSTEP and SCLIP's edits are now steps, a gesture one step, as a track's clip's; launching, stopping and choosing
   a clip are not (`web/js/cmds.js`). `web/test.mjs`.
7. **Real.** Opening or making a project left the strips' play heads where the last project had them. Each strip now
   plays its chosen clip, which is saved, from its start (`q_sx_home`, on the Move and in the page). `tools/routetest.c`:
   a project whose locks are in return A's clip 2 opens with clip 2 playing and its lock heard.
8. **Real, three ways.** The DRY/WET conversion converted a source's signed depth as a value (a negative became 0),
   left a modulator's depth as it was, and missed a kit's or a chain's maps that name the effect by place. A macro's
   MIN and MAX are values; a modulator's, the randomizer's and the expression mapper's depth is now the change it
   made, made again from where DRY/WET stands; place-named maps are matched (`core/model.c`). `tools/routetest.c`.
9. **Real.** Over the link a strip's locked values went only when a picture was asked for (`core/cross.c` used the
   track): the job now carries the strip. And the page's MIX of a strip did not follow its locks: they go with its
   effects' (`x_snow`, by SX_MIX_INST), and the MIX knobs read them. `tools/routetest.c`.
10. **Real.** The page's copy kept the strips' clips after the last one that held anything went (the file leaves
    them out then): gone from a delta's head, they are none (`web/js/model.js`). `web/test.mjs`.
11. **Real.** SLOCK took any id and any value: a value the device has not is now refused, and a value held to its
    range; a file's strip locks are held as a track's are (`m_sx_param`, `m_lock_clamp`, `locks_fix`). `tools/routetest.c`.
12. **Real, two ways.** The loader moved a strip place up without its data and its off bit; and return B's own
    effect was changed to another kind when it matched return A's, even with A empty. Both mended (`core/store.c`).
    `tools/routetest.c`.
13. **Real.** The page had no right-click list on a strip's effect and Delete did nothing (every key but Space was
    ignored while a strip is shown); a swap was three commands, and a refused one left the old effect gone. Now a
    right-click list (SWITCH ON/OFF, SWAP FOR ..., DELETE), Delete takes it out, and a swap is one command,
    STRIP_FX op 5, refused whole. `web/test.mjs`; checked in a page, silent.
14. **Not a fault by part 37.** A step stays on when its locks go: a step is on or off on its own, as a track's step
    keeps its note when its locks are taken off. An on step with no lock still plays its FUNCTION.

Lower:
- **Real.** Undo of an effect put on return A took back later turns on return B and the master's DRIVE and GLUE: the
  step now names its strip, and undo puts back that strip's effects alone (`st_put_one`). `tools/routetest.c`.
- **Real.** A step pasted onto another strip pasted nothing and said "pasted". A strip's step is now copied whole (on,
  its six values, its locks and the place of each); on another strip a lock lands on its MIX, or on the place of the
  same kind; what cannot land is said. `tests/sxpaste.txt`. Found on the way: letting go of a step that was never
  pressed put it on; now it does nothing.
- **Not a fault.** Locks naming a removed effect stay, as a track's do (unresolved, so undo brings the effect back
  with them).
- **Real.** The file's format number stayed 3, so a build from before DRY/WET could write a converted file back
  without its mark and have it converted again. Projects are now written as format 4 (format 3 with DRY/WET), read
  as 3; a build from before refuses them. Files of formats 1 to 3 open as before.

## 247. A strip's chosen step shows its locks on the page's panels

The owner, of the page: "selecting a step and locking it does not work or update on the device." A strip's step chosen
(the tab under it, or a hold) and a knob of its effects or MIX turned did make the lock (the CLIP tab's lanes had it),
but the panels went on showing the strip's own values: the turn seemed to do nothing, and a chosen step did not show
what it held. A track's panels read the chosen step's locks (`params`' locked); a strip's did not. Now they do, through
the same call (`sxLockAt`): an effect's panel and the MIX show the chosen step's lock in the lock colour, a knob turned
shows the lock it makes, and letting go shows the strip's own values again.

Checked in a page, silent, with its own engine: return A's step 3 chosen and DELAY's FEEDBACK dragged: 97 % in the lock
colour, step 3 on and marked as holding a lock; let go: 45 %, its own; step 5 chosen and the MIX's LEVEL turned down:
-17.4 dB in the lock colour, step 5 marked. Over the link to the Move: not yet, as the Move was in use.

## 248. A strip's own macros and modulators: the engine and the Move

Part 37, item 4. Each strip (return A, return B, the master) has its own macros, mappings and modulators, as a track
has, through the track's code: the piece `fd_mm` (245) is a track's and `P.sxm[s]` a strip's, and the track's map,
macro and modulator functions now work on the piece (`mm_*`; the `m_*` names stay for a track). A strip is addressed as
FD_NT + s.

- **Engine.** The modulator engine runs the eight tracks and the three strips with the same code (`core/modz.c`). A
  strip's effects and MIX hear its modulators through `md_mod`, as a track's effects do: modulators first, a step's
  lock over that (`sl_vals`, `x_smix_now`). A strip's macros write its effects' values, and its MIX's through
  `dev_set` (its values are not one row). A strip's on step is its note to its modulators: an ENVELOPE runs on it, an
  LFO or RANDOM set to begin again by each note begins again by it.
- **Registry and commands.** `r_list(p, FD_NT + s)` lists a strip's places, its MIX (`RL_SMIX`) and its modulators
  (`RL_SMOD`, device numbers DV_SMOD 64 + 8 s + slot). MAP, MACRO and MOD take a strip's address; a value a strip's
  macro holds is refused to a knob, as a track's.
- **File and undo.** A strip's macros and mappings are in the head as `"smm"` (the track's `write_maps`/`read_maps`),
  written only where a strip has any; its modulators among the project's devices as role `"smod"` (the track's
  `write_dev`). A strip's mapping onto a device it no longer has is let go on loading. A modulator put in, taken out or
  moved is a step of undo with the strip's effects (`fd_strips`, per strip since 246).
- **The Move.** A strip's chain is a track's belt: MACROS, SEQ, its effects, a +, MIX, its modulators, a +. Going in
  still lands on its first effect. MACROS: eight knobs a page, each a macro of the strip. A modulator's page: its
  values and its moving picture (`draw_modz`, the track's). The + after the modulators: the list of them. On a
  modulator: Delete takes it out, Mute switches it, Shift and a press maps it. Shift and a press on an effect or on MIX:
  that device's values mapped to the strip's macros (each knob how far it follows; a press of the wheel the next macro;
  Back ends it). Words for each ("Macros, 1 of 5"; "LFO 1 added to Return A"; "Return A, modulator 1 of 1, LFO ...").
  The chain shows five boxes at a time around the marked one; the page list shows the chain without its + boxes.

What needs notes, on a strip: the expression mapper is left out (nothing plays a strip; mapping to it is refused, and
the Move says so). A note's own velocity and lateness cannot be a strip's random target. The randomizer on strips waits
for the design session's answer (a new value on each on step, or by hand only).

Tests: `tools/routetest.c` (return A's LFO moves its LEVEL as track 2's moves its own; a macro holds DELAY's FEEDBACK;
both kept in the file; a modulator added is undone), `tests/smm248.txt` (the chain, mapping to a macro, the macro
turned, an LFO added and mapped). Nine scripts moved to the counts with MACROS first.

Not yet: the page's side bar for strips (MACROS, MODULATORS, RANDOM tabs), and the page's pictures of a strip's
modulators.

## 249. A strip's macros and modulators in the page

Part 37, item 4, the browser page. A strip's devices begin with the track's bar at the chain's far left, with two tabs:
MACROS and MODULATORS (no EXPRESSION: nothing plays a strip; RANDOM waits on a question). Each opens the track's own
strip of them (`macStrip`, `modStrip`), on the strip's own: the page's accessors read the strip's while one is shown
(`mmOf`, `mapsOf`, `nmacOf`, `macName`, `modDev`, `modp`, `modView`), a modulator's knobs are its device number
(64 + 8 s + slot), and the track's MAP, MACRO and MOD commands go to the strip's address (`send1`, FD_NT + s). Mapping
works as on a track: a macro's or a modulator's MAP, then a drag on any of the strip's knobs (its effects, its MIX, a
modulator below); the mapping list names its rows by the strip's own devices, its MIX worded as a track's mixer.

While a strip is shown its panels follow what plays, its modulators as well as its locks, stopped too (`x_snow` sends
each value as played; 1024 marks a modulator's from a step's lock), and its modulators' pictures move (`w_modview` of
the strip, from the page's own engine and over the link after the strip's values).

Checked in a page, silent: return A's MACROS open, macro 1 mapped to DELAY's FEEDBACK (45 % to 83 %) and to the MIX's
LEVEL (-33 %), the macro turned: FEEDBACK followed in the macro's colour; an LFO added from MODULATORS, mapped to
FEEDBACK: the panel's FEEDBACK moving (37 %, 34 %, 56 % a moment apart). `web/test.mjs`: a strip's macro on its MIX and
its effect, and a modulator on it, from the page's commands, in a client's copy.

## 250. A strip's randomizer

Part 37, item 4, as the design session answered: a strip's four random sources take a new number on each of its on
steps (`md_strip_roll`, from the step's hold in `core/seq.c`), and its own devices read them as a track's devices no note
carries read the track's (`md_mod`, layer RANDOM, MF_BI both ways). Its controls by hand are a track's: each source's
MAP and BI/UNI. What a note's own is (how hard, how late) a strip has not: the page says so where a track's shows EACH
NOTE.

- **Move.** On a strip's effect or MIX, Shift and a press maps to its macros; again, to its random sources ("Mapping,
  Delay. Each knob sets how far its value follows RANDOM 1"), and back. `tests/smr248.txt`.
- **Page.** A third tab, RANDOM, on the strip's bar: the track's `rndStrip` on the strip's own, each source's number now
  from the strip's view (`w_modview(FD_NT + s)`, four more bytes after its modulators', over the link too).
- `tools/routetest.c`: a strip's random source mapped to DELAY's FEEDBACK gives it a new number at step 1 and at step 5,
  each inside its reach.

Checked in a page, silent: RND 1 mapped to return A's DELAY FEEDBACK (45 % to 86 %), steps 1 and 5 on, played: the
panel's FEEDBACK 59, 65, 72, 63 % across the on steps.

## 251. A strip's MACROS header and its mapping screen on the Move

From the design session's review of the installed 248–250.

- **The header.** A strip's MACROS page and a strip modulator's page drew the track's header on top of the strip's own
  white bar, so "RETURN A" came out as broken dots. The strip's bar is now cleared first, and the track's header draws
  as it does on a track. `tests/smm248.txt`: `drew RETURN A` on the MACROS page.
- **Mapping.** Shift and a press on a strip's effect showed the effect's ordinary page until a knob was turned. The
  screen asked for a track's device to be open (`C.indev`), which a strip never has. It now shows the track's mapping
  screen ("FOLLOW: MACRO 1", or "FOLLOW: RANDOM 1", and each knob's amount) on a strip too. `tests/smm248.txt` and
  `tests/smr248.txt`.

Not changed, answered instead: a track's card for a value in steps reads the same "1STEPS" as a strip's SEQ LENGTH
(`dv_value` in `core/ui.c` joins number and unit with no space, and every U_STEPS value says "STEPS" whatever the
number). The page's "EACH ON STEP…" sentence on a strip's RANDOM tab is left as it is until the owner answers.

## 252. A strip's MIX title fits its box; the RANDOM tab's sentences go to its help

The owner's answers, from the design session.

- **The MIX's width.** The title "RETURN A > MIX" ran past the right edge of the strip's MIX box. The box is now as wide
  as its title needs (`28 + tw(title) + 6`) and never narrower than before. RETURN B is the same width. MASTER's three
  knobs are already wider than its title. Nothing is shortened or clipped.
- **RANDOM's sentences.** A strip's RANDOM tab drew "EACH ON STEP GIVES THEM NEW NUMBERS. A STRIP PLAYS NO NOTES: NO
  HOW HARD OR HOW LATE." on the device. Those words are now the tab's help, in the Info box when it is pointed at. With
  no EACH NOTE column left, a strip's panel is only its sources' column (`RNC`, 84 wide) rather than leaving a blank
  half. A track's EACH NOTE side has no sentences, only controls and their labels, so it is unchanged.

Checked in a page, silent: return A's MIX title inside its box; return A's RANDOM tab with no sentences on it, and its
help in the Info box ("THE RANDOMIZER. EACH OF ITS FOUR SOURCES IS GIVEN A NEW NUMBER BY EVERY ON STEP OF THIS STRIP'S
CLIP. A STRIP PLAYS NO NOTES, SO IT HAS NO HOW HARD OR HOW LATE…").

## 253. A step's LENGTH card: always two decimals, STEPS under it

The owner's decision, from the design session. On the Move, the card for a step's LENGTH (Note Length, `U_LEN`) drew
in two forms: a fraction as "5.88" large with "STEPS" small under it, and a whole length as "6STEPS" on one line. It
now always draws the first way: the number with two decimals ("6.00", "5.88", "1.00"), "STEPS" on the line under it,
the bar below. This is the same on a track's step and a strip's, since both use `dv_focus` in `core/ui.c` (`dv_split`).
The spoken words are unchanged, and so is the page.

`tests/sseq243.txt`: a held step's LENGTH card shows "1.00" and "STEPS" apart, never "1STEPS", and "1.33" after the wheel.

Not changed: the other cards counted in steps (`U_STEPS`), which the owner did not speak of.

## 254. The Loop screen's length keeps clear of the corner's mark

The owner reported, and the design session decided. On the Loop screen the length could run under the corner's mark: "1
PAGE + 8" at double size reached x 119, and the mark is at x 115–127. The mark's place is shared with REC, FILL, T and S.

- The length's slot now ends at x 111 (110 dots from x 2) whether loop mode is latched or not, so the number does not
  jump when the mark appears. This applies to a track's Loop screen and a strip's, under LANES too (`LOOP_LEN_ROOM`).
- No spaces round the plus: "1 PAGE+8", "3 PAGES+4", "1 PAGE+15". Whole pages and steps are as before ("2 PAGES",
  "15 STEPS").
- Double size when the length fits in 110 dots (9 letters or fewer), single size when it does not ("10 PAGES+8").
- The spoken words are unchanged.

`tests/loopfit254.txt`, by `ui_test_loop_fit` in `core/ui.c` (the sim's `loopfit`): every length from 1 step to 16 pages
is drawn by the screen's own code, and none has a dot from x 112 on.

## 255. Loop among the strips, by the track's own code (the lane owner)

The owner reported that Loop on a strip's clip did not work as on a track: a quick click did not take, the pads'
shortcuts and the step keys did nothing, and Loop's light did not follow. The design session's direction: no strip
copy of Loop. The track's own code serves a strip.

**The lane owner.** The track's step and Loop code now asks for "the lane owner" rather than the chosen track:
- On the Move: `c_lo()`, the chosen track, or `FD_NT + s` while a strip's steps are shown (among the returns, or on a
  strip's mixer page).
- `c_clip()`, `clip()`, `C.spage[]`, `laning()`, `c_step_on()`, `c_step_dead()` and `q_step()` take it, so a strip's
  clip is worked by the same functions as a track's.
- `C.spage` now has a place for each strip; the separate `C.sspg` is gone.
- The FM-1 reads the chosen track's clip by name (`c_trk_clip()`), whatever the Move shows.

**The engine.** The track's clip commands take a strip's address, `t = FD_NT + s` (`SXCL`, `SXTR`, `sx_clip_op` in
`core/cmd.c`):
- `FC_CLIP_SPAN`, `FC_STEP_CLEAR`, `FC_NOTE_PUT`, `FC_NOTE_EDIT`, `FC_NOTE_DEL`, `FC_TRIG_SET` and `FC_CLIP_OP`.
- `FC_PARAM_SET` for a clip's own values (SPEED, FEEL, LENGTH, DIRECTION) and for a lock on a step by its device's id.
- The same handlers serve both. A strip's undo is its own (`mark` → `u_push_sclip`), and its changes are saved with
  the project's head.

**Loop on a strip now does what it does on a track:**
- a quick click latches loop mode, said ("Loop: 1 PAGE") and lit;
- holding shows the Loop screen;
- the lower two rows of pads set the last page's length, the third row the speed, the top row the direction and FEEL;
- the wheel sets the length a step at a time, Shift and the wheel a page at a time;
- the step keys are the pages: show one, set a range, double-click one, Copy and Delete pages;
- Back and Loop trims to the pages with steps;
- the pads and step keys light as a track's, in the strip's own colour (`lo_send`, `LC_COL`, `LC_DIM` in `core/leds.c`).

**Also changed:**
- A step put on a strip whose clip is stopped starts its clip, as a track's does (`grow`).
- While a strip's steps are shown, the track's device fronts (ARP, CHORALROOT, GRIII, EVIL GENIUS OWN, QUARTET
  recording, PULSE GATE, STUTTER) no longer take the steps or the wheel (`LO_STRIP`).
- The strip copies of Loop are deleted: `sv_loop_turn`, `sv_loop_pad`, the strip's Loop-held pad lights, and the
  `!c_sview()` guards on Loop's hold.

`tests/loopsx255.txt` covers, on return A: quick click, light, the pads (length, speed, direction, feel), the wheel,
Shift and the wheel, undo, a page key, Loop off, Back and Loop with and without steps. It ends on track 1, whose clip
is untouched.

## 256. A strip's steps by the track's own step code

The owner: "I would expect this to work exactly the same as it does on a track." The strips' own step code
(`sv_step_down`, `sv_step_up` and their clipboard `C.svcb*`) is deleted. Among the returns and on a strip's mixer page, a
step key goes to the track's `note_step_down` and `note_step_up` on the lane owner's clip.

- **The lane owner** (`c_lo()`) is now the strip wherever a strip's steps are shown, in Session Mode too (a strip's mixer
  page, 236). Until now it was the strip in Note Mode only, and the strip copy covered Session Mode.
- **The held steps** (`c_held_steps`) are the lane owner's page, so a strip's held step is its own clip's.
- A strip's step put on is one note at pitch 60, velocity 100, as `FC_SSTEP` puts it. A strip keeps no "last notes"
  (`set_last` is a track's only). A held strip step is not auditioned: it plays no note.
- **What a strip's steps now do, as a track's:**
  - a click puts a step on or takes it off; a late release leaves it;
  - a step held and a later one: the held step's length by span;
  - Copy and a step copies it, Copy and an empty step pastes, Copy let go and the next step pastes once;
  - Delete and a step **cuts** it to the clipboard (it used to only clear), Delete and an empty step pastes.
  The clipboard is the track's, so a step copied on a strip pastes on a track and back. A lock whose device the
  target does not have is not pasted (the track's rule). The strip copy used to move it to the same kind of effect in
  the same place, or to the MIX. Both points are put to the design session.
- `c_describe` has two new keys for tests: `bh=` is the chosen track's own clip (notes/locks/length/pages/playing clip),
  whatever the steps show; `sxp=` is each strip's playing clip.

`tests/sxsteps256.txt` covers, on return A: a click on and off, held + later step, Copy/paste, paste after Copy let go,
Delete cut and paste. It checks track 1's clip (`bh=`) is untouched during and after. `tests/sclips230.txt`: Delete and a
step now says "Step 1 cut".

## 257. A strip's held step: the wheel, the arrows, Mute, Plus/Minus, Volume and the Trig page by the track's code

The strip copy `sv_step_edit` is deleted. A held step on a strip is edited by the track's `edit_steps`, through the lane
owner (256):
- **The wheel:** its length, a twelfth of a step a click, Shift a whole step. The strip copy moved it a third of a step.
- **Left/Right:** its micro timing, Shift six at a time. The words are the track's ("Length: 1.08 steps",
  "Micro timing: +1").
- **An off step held:** the wheel and the arrows do nothing, as on a track. The strip copy put the step on first.
- **Mute + held step:** mutes the step (the track's `CC_MUTE` on the strip's clip).
- **Plus/Minus and Volume:** a strip's step has no note and no velocity. They change nothing and say so: "NO NOTE ON A
  STRIP" and "NO VELOCITY ON A STRIP", shown and said as the track's refusals are (part C).
- **Held step + wheel press:** opens the Trig page, as on a track ("Trig page"). On a strip that page is its SEQ's
  TRIG page (the design session's answer to Q3): the knobs are its LENGTH, NUDGE, CHANCE, COND, FUNC and AMOUNT, drawn
  with the SEQ device's header. Back closes it first, before going out of the chain. `ui_words` says "Return A, trig
  page" (`c_sx_trig()`).
- Left/Right with a step held now edit the step before the strip's page arrows are asked.

`tests/sxheld257.txt` covers, on return A: wheel, Right, Plus, Volume, Mute, wheel press to TRIG, Back. It checks track
1's clip is untouched. `tests/sseq243.txt` now expects the track's wheel step and words, and an off step left off.

## 258. A strip's knobs on a held step by the track's knob code; a strip's knob never records into a track's clip

The strip copies `sv_knob`, `sv_seq_knob` and `sv_held` are deleted. A knob among the strips goes through the track's
`enc_turned`.

- **A held step + an effect's knob:** a lock on the strip's own clip, named by the device's id (`sx_inst`), as a pasted
  lock is. It locks the values a track's insert can lock (`PF_LOCK`).
- **A held step + its MIX:** locked too (part 34 E). This differs by design: a track's MIX is not lockable from a held
  step.
- **A macro or a modulator** takes no lock, and its knob is dead while a step is held, as a track's is (`sx_held_ok`).
- **An empty step held + a knob:** writes a ghost step, as on a track (the design session's answer to Q4). The lock
  has no note and the step stays off. Until now a strip's lock put the step on (243). The ghost lock is heard: in
  `tests/sxknob258.txt` the master's level, locked to 0 on step 2 of the master's clip, takes the project's peak from
  9653 to 0 once the loop has come round to step 2.
- **How long a ghost lock holds:**
  - On a track (`x_locks`, `core/seq.c`), from its step until the next step that plays: a step with a note, or another
    ghost step.
  - On a strip (`x_slocks`, `ssched`/`sx_holds`), the same: from its step until the next on step or ghost step.
  - With no other step in the clip, it holds round the loop.
  - An on step's own locks differ: a track's hold until the next step that plays; a strip's hold for the step's LENGTH,
    then the strip's own values come back (part 37).
- **The SEQ on the Trig page (257) or in its pages:** with a step held, its values are the step's trig values,
  through the track's `trig_set`/`trig_get` (`o->trig`, `LT()`). With no step held, its CLIP values are the strip
  clip's (`param` on the lane owner). Its step values say "Hold a step to set its Chance" (part C). The words are now
  the track's ("Chance: 98%"), a step a click. They were "Step 3, Chance: 99%", a step in two clicks.
- **The words on a held step:** the LANES sentence ("KICK HAS NO NOTE ON STEP 3…") now asks the lane owner, so it
  never speaks of the kit behind a strip.
- **Record (a leak, closed):** with Record on, the transport playing and the strip's clip stopped, a strip's knob went
  to the engine as a track's value with no step. It could record a lock into the track's clip. A strip's value is now
  sent as "never record" (`b = -2`) unless the strip's own clip plays. Then it is a lock on the step that plays, in
  the strip's clip (`FC_SLOCK`, as before), said "Recording lock".
- **Two crashes found by the test, mended:** on a strip's MACROS page a knob's target is `FD_NT + s` (248).
  `c_idle`, `c_route_text`, `c_tone_pair` and `c_ev_range` read `P.t[]` past its end with it, and the sim crashed now
  and then on a knob touch or a light. Each now returns at once for a target that is no track.
- `c_describe` has `sxs=`, the step each strip plays.

`tests/sxknob258.txt`: the ghost lock and its sound, undo, the SEQ with no step held, the master's clip stopped from
Session Mode, then Record + a MIX knob, which records nothing. Track 1's clip (four kicks, no locks) is checked
throughout. `tests/sseq243.txt` and `tests/sclips230.txt` now expect the track's words and a ghost step's light.
- **Older tests moved to the track's behaviour:**
  - `tests/mixlock236.txt`: a lock makes a ghost step; a click on it puts it on, as on a track.
  - `tests/svcard238.txt`: the track's knob step, so five clicks from 45% read 47%.
  - `tests/sxpaste.txt`: return A's ghost step pasted onto return B brings nothing, since its only lock is A's MIX
    (Q2: the track's rule).

## 259. Play, Delete + Play, Record and the arrows among the strips, by the track's code

The strip copy `sv_arrows` is deleted. These gestures now act on the lane owner (256), so among the returns they act on
the strip's clip and never on the track behind it:
- **Delete + Play** clears the strip's clip and shows its page 1. Until now it reset the track's page.
- **Play** with the transport stopped starts the strip's chosen clip if it is stopped: when it holds something, or
  with Record on, as a track's. It no longer also starts the track's clip.
- **Record** on, with the clock running and the strip's clip stopped, starts the strip's clip, said as a track's
  ("Record on. Clip 1 from the next bar"). It no longer starts the track's clip.
- **Left/Right:** the strip's pages, by the track's code. Up to a new page past the last ("Page 2, new"); the strip
  copy stopped at the last page.
- **Shift + Left/Right:** the strip's clip before or after (`clip_step` on the lane owner, through the strip's own
  `FC_SCLIP` choose and launch). "Clip 1, the last" when there is none.
- **Back + Left/Right:** the first page, the last.

**What a track does with a step put on a stopped clip,** checked in the sim (the design session's question): the
clip starts at the bar (`grow`, `FC_LAUNCH` mode 2). A strip's does the same (255, kept).

`tests/sxplay259.txt`:
- On track 1, a step put on its stopped clip starts it.
- On the master: a step on its stopped clip starts it; Delete + Play; Record with the master's and the track's clips
  stopped (only the master's starts); Right, Shift + Right, Back + Left.
- Track 1's clip, page and stopped state are checked to stay as they were.

`tests/sxknob258.txt`: its Record check now turns Record on before the master's clip is stopped. Record now starts a
stopped strip clip, as a track's.

## 260. A strip's step lights by the track's code; refusals among the returns; the owner's words

- **The step lights.** The strip block in `leds_update` is deleted. A strip's steps are lit by the track's `step_led` on
  the lane owner, with `LC_COL`/`LC_DIM` (255) for the strip's own colour:
  - pressed white, held in its colour;
  - the step playing green;
  - an on step white, past the loop light grey;
  - a ghost step or a step with a function in its colour;
  - the loop dim, past it and on a new page dark grey;
  - a copied step blinks off.
  A track's steps are lit as before.
- **Refusals with words** (part C), shown and said as a track's refusals are, ending in "ON A RETURN" or "ON THE
  MASTER" (`lo_refuse`, `c_lo_on`):
  - Plus/Minus with no step held: "NO OCTAVE UP" / "NO OCTAVE DOWN" ("It has no pads to play"). Until now it moved the
    track's octave or kit bank.
  - Sampling: "NO SAMPLING", and Shift + Sampling: "NO GRAB" ("It has no pads to put a sound on"). Until now they
    started on the chosen track.
  - A held step's Plus/Minus and Volume (257): "NO NOTE", "NO VELOCITY".
- **The owner's words.** "Strip" is a working word and never reaches the owner. Strings changed:
  - Move: "NO NOTE ON A STRIP" and "NO VELOCITY ON A STRIP" → "… ON A RETURN" / "… ON THE MASTER".
  - Move: "NO EXPRESSION ON A STRIP" → "NO EXPRESSION ON A RETURN" / "ON THE MASTER".
  - Move: "The clip tools work on notes. A strip's clip holds locks only" → "… A return's clip holds locks only" /
    "… The master's clip holds locks only".
  - Engine refusals, said by the Move when refused: "No such value on that strip" → "No such value on that return or
    the master"; "No such thing to do to a strip" → "… to that return or the master"; "No such thing to do to a
    strip's clip" → "No such thing to do to that clip".
  - Page, the RANDOM tab's help: "…every on step of this strip's clip. A strip plays no notes… this strip's effects…" →
    "…of this return's clip. A return plays no notes… this return's effects…" (the master: "the master's clip. The
    master plays no notes… the master's effects").
  - Page, the SEQ help (`ret:seq`): "the values are the strip's own again" → "the return's or the master's own again".

`tests/sxleds260.txt`: return A's step lights (dim, on, held, ghost); Plus, Sampling and Grab on return A; Minus on the
master. Track 1's octave, clip and Sampling are checked to stay as they were. `tests/sxheld257.txt` takes the new words.
Not checked in a page here: the two page strings (`node --check` passes).

## 261. Pasted locks carry to the same kind of device (the owner's rule)

The owner, asked whether pasted locks should carry across to a different track or return when it has the same kind of
device, and always for the MIX: "Yes". The details are the design session's.

- **One rule, in shared code:** `r_lock_carry` in `core/registry.c`, for tracks and strips alike (`FD_NT + s`):
  - A lock whose device the target has (its own track, or one of the project's) stays as it is.
  - Otherwise the source's nth device of a type, counted along its chain (`r_list` order), gives the target's nth of
    that type, with the same value number. The sound counts as a kind too: the same instrument type carries.
  - A MIX lock goes to the target's MIX for a value both have, matched by what each value is: level, pan, mute, send
    A, send B, DRIVE, GLUE. A track's level, pan, sends and mute; a return's level, pan and mute; the master's level,
    DRIVE and GLUE.
  - Anything else is dropped.
- **The Move's step paste** (`cb_put`, a kit pad's paste too) takes it from the lane owner the step was copied or cut
  from (`C.cb_clip`, now set by a cut too). Words: all carried, "Step 5 pasted" as before; any dropped, "Step 5
  pasted, 1 lock dropped" ("2 locks dropped"). The screen's message: "STEP 5 PASTED" over "1 LOCK DROPPED".
- **A clip copied to another track** (`FC_CLIP_COPY`, Copy + a clip pad in Session Mode). It used to copy its locks
  raw, still naming the source track's devices, which then played nothing on the target. It now carries them by the
  same rule and drops the rest. The result is the number dropped, said "Clip pasted, 1 lock dropped". On its own
  track a copied clip keeps its locks as they are. A strip's clips are copied only within the strip (`FC_SCLIP` op
  10), so the rule never applies there.
- A track's MIX cannot yet be locked from a held step (that is 262), so a return's MIX lock pasted onto a track is
  dropped until then.

Tests:
- `tests/carry261.txt`: return A's step with a DELAY lock and a level lock. Pasted onto return B (a REVERB): the level
  carried, shown on B's MIX card at 33%, the DELAY's dropped and said. Pasted onto the master: its level carried.
  Track 1 untouched.
- `tools/cmdtest.c`: a clip of track 5 (DELAY, CHORUS) copied to track 6 (REVERB, DELAY). Its DELAY lock moves to
  track 6's DELAY at its value, and the CHORUS lock is dropped (result 1). Copied on its own track, both locks stay.
- `tests/sxpaste.txt`: return A's level lock now lands on return B's level.

## 262. A track's MIX locked from a held step (the owner's rule)

The owner, asked whether a track's MIX should become lockable from a held step, as a return's is: "Yes".

- **On the Move:** a held step + a knob on a track's MIX (LEVEL, PAN, SEND A, SEND B) locks that value on the step
  (`c_target`, held-step rule), as a return's MIX does:
  - the knob's card and words ("Lock, Track Level: silent"; touched with the step held, the lock's value);
  - a ghost step on an empty step, lit in the track's colour;
  - playback by the engine's own `x_locks`, which already applied a track's mixer locks;
  - one step of undo for a turn;
  - Delete + step or a cut takes the step's locks with it, as for any lock.
- **The sends:** locked too. The engine already plays a lock on send A and send B (`x_locks`, `MX_S1`, `MX_S2`), so it
  needed no new design.
- **The mute:** neither a track's MIX page on the Move nor a return's has a mute knob. A track's has LEVEL, PAN, SEND A
  and SEND B; a return's has LEVEL and PAN. Mute with a held step mutes the step itself. So a mute lock is made in the
  page only (its MUTE lane). A MUTE knob is asked of the design session and will be its own audit.
- **In the page:** nothing to change. A track's MIX knobs already lock on the chosen step (`w_set` in `web/js/cmds.js`:
  level, pan and the sends of the track whose step is chosen), and the CLIP tab's lanes already list MIXER values with
  MUTE.
- With 261, a track's MIX lock pasted onto a return lands on its MIX (level, pan, mute), and back.
- The "differs by design" entry "a track's MIX is not lockable from a held step" (258) no longer stands.

`tests/tmix262.txt`:
- Track 1's four kicks each get a level lock to silent: the peak goes from 9475 to 0 once the loop has come round.
- Touching knob 1 with step 5 held reads the lock.
- An empty step + SEND A makes a ghost step, lit in the track's colour. Undo takes it off.
- Track 2 (a synth): a level lock copied and pasted onto return A lands as a lock on A's MIX ("Step 3 pasted"), and
  track 2 keeps its own.
- Track 1 is a kit: its step copy takes only the chosen pad's own locks (164), so its mixer locks stay behind. That is
  the kit's rule, unchanged.

## 263. Among the returns, a strip's button does what a track's does: Mute + button, held + wheel and Volume

- **Mute + a strip's button:** mutes a return or hears it again. This is the mixer's own mute (`P.rmute`,
  `FC_STRIP_FX` op 4), one state, the one the mixer's S1 sets. Said "Return A muted" / "Return A unmuted". The master
  has no mute (part 34 A): "NO MUTE ON THE MASTER". Until now Mute + a strip's button chose the strip and did nothing
  else.
- **A strip's button held:**
  - The wheel sets a return's pan, as a track's button held sets the track's ("Return B pan: …"). The master has no
    pan: "NO PAN ON THE MASTER".
  - Volume sets the strip's level ("Return B level: …", "Master level: …"), Shift finer, as a track's.
  - Each is sent as never recorded (`b = -2`), as a strip's value is outside its own clip (258).
- `held_track()` now says no track is held among the returns (`held_sx()` says which strip is). Until now a strip's
  button held could not be seen at all, and a track's button held among the returns spoke the track's name.
- Already done in earlier steps, checked again here: the Loop hold popup and Loop held + pads (255); held step + a
  second step (256); Shift and Back + Left/Right (259).
- Not built, asked of the design session: Copy + a press of the wheel on a strip's effect. A track's copy writes the
  device as preset text and pastes it from a device's list; neither takes a strip today.

`tests/sxbtn263.txt`: Mute + return A's button twice, Mute + the master's, return B's button held + wheel and Volume,
the master's held + wheel (refused) and Volume. Then track 1's own button held + wheel still sets track 1's pan.

## 264. A strip's effect has the track's own list; an effect copied and pasted between tracks, returns and the master

The design session's answer (a), under the owner's rule that a return works exactly as a track. One engine path and one
list for both.

- **The engine** (the track's own commands, made to take a strip's place):
  - `st_preset_text(p, FD_NT + s, place, …)` writes a strip's effect as a track's effect is written, the same preset
    text. A preset of an effect is the same on a track or a strip.
  - `FC_PRESET_LOAD` with `t = FD_NT + s` puts an effect's preset into the strip's place `a`, swapping in another
    kind there; past the last place, or `a` under 0, it adds one at the end. Its values and EQ 8's bands come with
    it. One step of the strips' undo, and refused past four effects or past the budget.
  - An instrument, a MIDI effect or a modulator offered to a strip is refused in words: "A return or the master has
    no instrument: its chain is effects", "… takes no notes, so no MIDI effect".
- **On the Move:**
  - Copy + a press of the wheel on a strip's effect copies it into the same device clipboard a track's uses
    ("DELAY copied").
  - Shift + a press of the wheel on a strip's effect opens the track's options list (`OV_FXOPT`): the same rows in the
    same order and words. REPLACE, TURN OFF/ON, REMOVE, LOAD, SAVE AS, RANDOM, HAND MAP, MACRO MAP, MACROS, EQ 8's
    switches on an EQ 8, COPY, PASTE.
  - Each row acts on the strip (`C.fx_sx`):
    - REPLACE opens the effects list on the one there and swaps in its place;
    - TURN OFF/ON and REMOVE are the strip's;
    - LOAD and SAVE AS go to the same preset folders, loaded into or saved from the strip's place (`C.lib_t =
      FD_NT + s`, `app.c`);
    - RANDOM and MACRO MAP enter the strip's mapping on that effect;
    - HAND MAP says why a return has none (no expression);
    - MACROS opens the strip's MACROS page;
    - PASTE puts the copied effect into that effect when it is the same kind, else adds one at the end.
  - An effect copied on a track pastes onto a strip, and the other way round. An instrument copied is refused on a
    strip: "Return A holds effects only: SUB is not one".
- **Audit 248's gesture changed.** Shift + a press on a strip's effect used to map it straight to the macros, and a
  second press to the random sources. It now opens the list, and mapping is reached from its rows, as on a track.
  Shift + a press on a strip's MIX now does what it does on a track's MIX: what a press does (on a track it goes into
  the MIX; on a return, it says what its knobs are).
- `c_describe` has `sxn=`, the number of effects each strip holds.

Tests:
- `tests/fxopt264.txt`: return A's DELAY copied and pasted onto return B through its list; TURN OFF; HAND MAP refused
  with words; REPLACE swapping B's REVERB in its place; track 3's instrument refused on return A.
- `tests/smm248.txt` and `tests/smr248.txt` reach MACRO MAP and RANDOM through the list.
- `tools/cmdtest.c` (four checks): return A's effect onto return B and onto a track with its values; a track's CHORUS
  onto the master; an instrument refused in words.

Not checked: LOAD and SAVE AS on a strip's effect, which read and write preset files (the sim's data folder holds none
for these effects). The code path is the track's with the strip's address.

## 265. A mute is no step lock (the owner's decision)

The owner: "Mutes should only be available as an arranger lane". The design session read all four projects on the Move
(WEIRD_DROP, PROJECT_1, default, PROJECT_2): none holds a mute lock. So a mute lock is no longer a thing, for tracks,
returns and the master alike. The arranger's own mute lane (`ARR_LANE`, parameter 4) is not touched, and comes with
the arranger.

- **The engine refuses to make one** with its usual words ("No such value on that device", "No such value on that
  return or the master"):
  - a track's mute on a step (`PARAM_SET`, the mixer's `MX_LMUTE`, by its place or by its MIX's id);
  - a return's (`FC_SLOCK` or `PARAM_SET` by id, the MIX's value 3; `m_sx_param` now knows a return's MIX as level
    and pan, the master's as level, DRIVE and GLUE).
- **The engine no longer plays one:** `x_locks`/`x_lanes` hold a track's mixer locks below `MX_LMUTE` only; `x_slocks`
  a return's MIX values below 3.
- **An old file's mute locks are dropped as it is read** (`mute_locks_drop` in `locks_fix`, `core/store.c`):
  - a track's: device id = its MIX's, parameter 4;
  - a return's: id `0xFFFFFF00 + s`, parameter 3.
  Saved again, the file is without them. Every other lock stays.
- **The carry rule (261)** carries level, pan, send A and send B, and the master's DRIVE and GLUE; never a mute.
- **The page:** MUTE leaves a track's MIXER lock lanes and their add-lane list (`MUTEQ` is gone), and a return's lane
  list (`stripValues`). No control makes a mute lock.
- **The Move:** nothing made one before, and nothing does.
- **Untouched:** the mixer's own mute (Mute + track button, the mixer pages, the page's mute buttons) and a step's own
  mute (Mute with a held step, `TF_MUTE`).

Tests:
- `tools/cmdtest.c`: a project with a track's mute lock and a return's, written and read back, keeps neither and keeps
  its level locks. A track's mute lock is refused, and so is a return's by `SLOCK` and by its id.
- `web/test.mjs`: the page's lane test no longer locks a mute. It checks the mute lock is refused (two locks, the
  level's) and that step 9 is heard.
- `tools/seqtest.c`: the mixer's lane test now checks that a mute lock is refused and never held. The level's GLIDE
  lane is unchanged.
- The goldens are as recorded ("golden: the sound is as recorded").

## 266. The page among the strips: the track's own step commands on the strip's address; what acted on the hidden track

The page translated a strip's step commands into the strips' own commands (`sxSend`). Those it could not translate
were dropped (`w_lockput`, `w_lockdel`), and several gestures read the chosen track (`sel.t`), the one hidden behind the
strip.

- **One path.** The engine now takes more of the track's clip commands on a strip's address `8 + s`, on the strip's
  clip (`SXCL`, `SXTR`): NOTE_TOGGLE, STEP_UNSET, PARAM_UNLOCK (the device always named; a strip's MIX id `0xFFFFFF00
  + s` comes as a number below 0 and is read as an id) and UNDO_MARK. The page sends its step calls on a strip by
  that address (`SXE` in `send1`): toggle, note put/delete/edit, step clear, trig values, a value back to its own, lock
  put/delete, the clip's span, the undo mark. LANE_MODE is not widened: a strip's lanes play no modes yet (not built).
- **A new command, LOCK_CARRY** (`w_lockcarry`): a lock pasted from another lane owner. The engine applies 261's
  `r_lock_carry` and then sets the lock as `PARAM_SET` does. It is kept and replayed as that `PARAM_SET`.
- **What acted on the hidden track, now the strip's:**
  - Cmd+C / Cmd+X / Cmd+V and clear of steps: copied, cut, pasted and cleared on the lane owner (`loT`, `loC`). A
    paste from another track or strip carries its locks by the shared rule ("ITS LOCKS GO ONTO THE SAME KIND OF DEVICE
    HERE; ONE WHOSE KIND IS NOT HERE IS DROPPED"). The page cannot know at once how many were dropped, so it gives no
    count, where the Move does. Put to the design session.
  - The unlock (Alt-click, REMOVE LOCK) on a strip's knob: `unlockPar` sent the track's `w_unlock`, which looked in
    the track's clip. It now takes the lock off the strip's chosen steps (`w_sunlock`).
  - An effect from the browser, double-clicked, by Enter, by its menu's LOAD ON, or dropped on the device lane: added
    to the strip shown ("ADDED CHORUS TO RETURN A."). An effect's preset of yours loads into the strip's chosen effect
    of that kind, else at the end. Anything else is refused in the Move's words ("RETURN A HOLDS EFFECTS ONLY: SUB IS
    NOT ONE."). The browser's help names the strip.
  - Cmd+C with a strip's effect chosen copies that effect, as a track's effect is copied (`presetOfFx`). Cmd+V with a
    strip shown pastes an effect onto it (`loadPresetStrip`, `FC_PRESET_LOAD` on `8 + s`, 264). A copied instrument
    or kit is refused in words.
  - Cmd+R with a strip shown: a strip's name is its own: "RETURN A KEEPS ITS OWN NAME. ITS CLIPS ARE RENAMED FROM
    THEIR SLOT'S RIGHT-CLICK." It never renames the track behind it (part C).
  - A strip's value turned with Record on and no step chosen: a lock on the playing step of the strip's own clip when
    it plays (`w_slock`, step -1), else never recorded (`arm` off), never into the track's clip. `recCheck` no longer
    speaks of the track for a strip's value.
  - ROLL and the dice on a strip roll only its rows: LEN, NUDGE, CHANCE, COND, FN. A dice of a row it has not says
    "A RETURN'S STEPS PLAY NO NOTES: THAT ROW IS NOT THEIRS TO ROLL." Run in the page: no error.

Checked silently in the page (`?fresh&vol=0`, the preview):
- return A's step 1 on, chosen, Ctrl+C, step 5 chosen, Ctrl+V: step 5 on, "PASTED ONE STEP AT STEP 5 OF CLIP 1",
  track 7 behind it unchanged;
- CHORUS double-clicked in the browser: added to return A;
- return A's DELAY chosen, Ctrl+C, return B, Ctrl+V: "PASTED DELAY ONTO THE END OF RETURN B.";
- ROLL in the large view: rolled, no error in the console.

Seen, not changed: a step chosen among the strips stays chosen when a track is chosen again ("S5 LOCK" on track 7).
Selecting a strip lets a track's chosen steps go (244), but not the other way round.

Tests:
- `web/test.mjs`: the page's own calls on return A by `8`. A step on and off by NOTE_TOGGLE, a value back by
  STEP_UNSET, a MIX lock put and taken off by its id. Track 2's level lock carried onto A's level and its CHORUS lock
  dropped by LOCK_CARRY. A CHORUS preset onto return A by PRESET_LOAD.
- `tools/cmdtest.c`: its "every command" check skips LOCK_CARRY, which is kept as the `PARAM_SET` it becomes.
  Its refusal check used track 9 as "no such track"; 9 is return B's address now, so it uses `FD_NT + 3`.

Not checked: Cmd+R in the page (Control+R reloads the preview); the unlock on a strip's effect knob in the page (a lock
could not be dragged in the preview's narrow view); the Move.

## 267. The page's keys among the strips

Until now every key but Space did nothing while a strip was shown (`if (showMaster && e.key !== " ") return;`), and
"ESCAPE LETS GO" on a strip's chosen step was not true. The early return is gone. Each key does what it does on a
track, on the strip, or says why it has no meaning there (part C):
- **Escape** lets the chosen steps go, closes a menu, ends a mapping, as on a track.
- **Left/Right** with a step chosen choose the step before or after, within the strip's own clip; the words count the
  strip's locks on it.
- **Delete** with steps chosen clears them on the strip's clip ("STEP 1 CLEARED: ITS VALUES AND LOCKS.").
- **Delete** with a strip's effect chosen takes it out (as before, 236).
- **Enter** with the strip's clip slot in hand launches its chosen clip, or stops it if it plays.
- **Tab** switches DEVICES and CLIP, as on a track.
- **No meaning on a strip, said, never acting on the track behind:**
  - the note keys A to K, Z and X, and 1 to 7 (STRUM's chords): "A RETURN PLAYS NO NOTES: THE KEYS PLAY A TRACK.
    CHOOSE ONE TO PLAY IT." ("THE MASTER PLAYS NO NOTES…");
  - R with Record on: "A RETURN'S CLIPS HOLD LOCKS, NOT SOUND: R RECORDS NO SOUND INTO THEM.";
  - F2: "RETURN A KEEPS ITS OWN NAME…", as Cmd+R (266).
- Delete with a clip slot or a note in hand keeps to the track's own: no strip clip is deleted by Delete (its slot's
  right-click deletes it).

Checked silently in the page: on return A,
- "a" says the strip plays no notes, and no note is played;
- step 1 on and chosen, Right and Left move the choice ("STEP 1 CHOSEN FOR LOCKS.");
- Delete clears step 1 ("STEP 1 CLEARED…");
- Escape lets it go ("NO STEP IS CHOSEN FOR LOCKS.").

Not checked: Enter, R and F2 in the page; the wording "ITS VALUES AND LOCKS" (changed after the look).

## 268. The page's not-built list, part 1: a strip's step row by the track's code, its step menu, its effect menu, the large view

- **The step row under the devices is one code** (`drawStrip`, on the lane owner). The strips' second copy
  `drawStripSteps` is deleted. A strip's row now has what a track's has:
  - the UNLOCK button with steps chosen (every lock off the strip's chosen steps, one step of undo, `w_lockdel` on its
    address);
  - the page buttons and the FOLLOW toggle of a clip longer than a bar;
  - the unresolved-lock mark (a lock whose device has gone from the strip), with its words.
  A strip's own words stay: its name and its clip's name at the left, and a step's tip ("Step 1 of return a: on…").
- **A strip step's right-click menu** has CUT, COPY and PASTE, as a track step's has, through the same clipboard
  (266).
- **A strip effect's right-click menu** has the rows a track effect's has:
  - SAVE AS A PRESET (the same preset a track's effect makes, `presetOfFx`, kept as yours);
  - COPY and PASTE (264, 266);
  - the effect's factory presets, and yours for that effect (loaded into it, `FC_PRESET_LOAD` on `8 + s`);
  - beside SWITCH OFF/ON, the swaps, DELETE as before.
- **The large view** on a strip no longer shows SCALE LOCK and PREVIEW, which did nothing there: its steps play no
  notes. ROLL and FOLLOW stay.
- **Same as a track, not a gap:** a modulator's knob with a step chosen is not locked. It is not on a track either
  (cmds.js `LOCKABLE`).

Checked silently in the page, on return A: step 1 on and chosen, "S1 LOCK" and UNLOCK shown; its right-click menu
lists PUT IT OFF, CUT, COPY, PASTE, LET GO.

Not checked in the page: UNLOCK clicked; the effect menu's rows (the effect panel was past the narrow preview's edge);
a factory preset of an effect on a strip, whose values are copied into the preset as the catalog gives them (the
DELAY has none to try).

Still not built in the page, sent to the design session:
- EXPAND on a strip's effects (EQ 8, SPECTRUM);
- the CLIP tab's PLAY/STOP, page buttons, grid, TOOLS and the lanes' play modes;
- the session column's right-click menu and the slot menu's PLAY/STOP, COPY/PASTE, NEW CLIP;
- the phone layout's steps;
- the rack bar.

## 269. Chosen steps let go between a strip and a track; R on a strip; the page's own check of the strips

- **The fault** (the design session): steps chosen on a strip stayed chosen when the track behind it was chosen again
  ("S5 LOCK" on track 7). The track-to-track rule is in `select`: when another track or another clip is chosen, the
  chosen steps are let go (`lockNone`). Choosing a strip already let a track's steps go (`selectStrip`, 244). Going from
  a strip to a track now does the same, even to the track and clip that were chosen before (`select`, `|| showMaster`).
- **R on a strip:**
  - With no sound being recorded: "A RETURN'S CLIPS HOLD LOCKS, NOT SOUND: R RECORDS NO SOUND INTO THEM."
  - With a sound being recorded (the page's recorder, `recOn`), R still stops it, as it does wherever the page
    stands.
  - 267 had this the other way round: it read `recOn` as the sequencer's Record.
- **The page's own check of the strips** (`?selftest`, `fdSelfTest.strips()`), run in the preview by JavaScript, all
  passing:
  - a step chosen on return A is let go when a track is chosen, and a track's when return A is chosen;
  - Enter with the clip slot in hand on return A: "RETURN A STOPS.";
  - F2 and Cmd+R (a `keydown` with `metaKey`, sent by JavaScript in the preview): "RETURN A KEEPS ITS OWN NAME…", and
    the track's name is unchanged;
  - R: the sentence above;
  - a lock put on return A's step 3 is taken off by the knob unlock (`unlockPar`) on the strip's clip;
  - the lane lists: a track's ADD A LANE lists MIXER, whose values are LEVEL, PAN, SEND A and SEND B, no MUTE; return
    A's lane values are MIX: LEVEL, MIX: PAN and its effects' values, no MUTE (265).
- **Known gap, listed:** LANE_MODE on a strip, with the page's lane play modes. The engine does not take it on a
  strip's address: its lanes play no modes yet.

## 270. Two more strip copies gone; the closing lists

- **A held strip step's lock on a knob's card** is read by the track's own `m_lock_get` on the lane owner's clip, by
  the strip device's id (`sx_inst`). The strip copies `c_sx_lock_at`, `c_sx_step_val`, `sv_dv_of`, `svs` and `sv_clip`
  are deleted. `c_sx_step_val` was reached only for a strip's SEQ value on a held step, which the track's `trig_get`
  answers first since 258. It also read the held step as a place on the page shown when it was given the step's place
  in the clip, wrong past page 1. Shift + step 15 among the returns says the doubled loop's length from `c_clip()`.
- **The closing lists** are in the shared notes folder (`strip-closing-lists.md`):
  - every gesture of the handoff's "acts on the track" and "not built" lists, with the audit and test that fixed it,
    or as a known gap;
  - the "differs by design" list with each reason;
  - the strip code that remains, and why each piece stays.

The strip tests (each `tests/*.txt` among the returns) pass after this change.

## 271. A strip's lanes play by themselves, as a track's (item 1, the engine half)

- **LANE_MODE takes a strip's address** (`8 + s`, `sx_clip_op`). Its handler already took the strip's clip (`SXCL`).
  A strip's MIX id `0xFFFFFF00 + s` arrives as a number below 0 and now counts as a device named, as in PARAM_UNLOCK
  (266).
- **They play** (`x_slanes`, `core/fx.c`): every stretch the sequencer puts each strip's lanes where its playhead is
  (`m_lanes_at`, the track's own: TRIG, STEP, HOLD, GLIDE), as `d_lanes` does a track's (`core/seq.c`). What they hold
  is kept beside a step's locks (`SLNM`/`SLNV`, `SMLM`/`SMLV`). A step's lock wins over a lane, which wins over the
  strip's own value and its modulators. This covers its places' values (`sl_vals`) and its MIX (`x_smix_now`), and
  the page is told of them as locks (`x_snow`).
- A strip clip's lane modes are saved with it ("lmodes", the shared `write_clip` and `read_clip`).

`web/test.mjs`: the master's level locked at both ends of its clip's loop, its lane set to GLIDE by the track's own
LANE_MODE on the master's address (`w_lanemode(10, …)`), and the project is heard rising (0.0002 to 0.0163 RMS from the
first quarter to the last).

The page half of item 1 is not done yet: the CLIP tab on a strip as the track's `drawClip` without the note grid, with
the lock lanes and their play-mode menus.

## 272. A return's CLIP tab is the track's (item 1, the page half)

The design session's answer (a): the track's `drawClip` runs on the lane owner (a return or the master: `t` below 0) without
the note grid. The strips' own CLIP part is deleted: `drawStripClip`, `stripValues`, `sLaneAdd`, `stripInstOf`.

- **The left column, as a track's:** the clip's name (double-click names it, `w_sclip` 11), PLAY/STOP, the rate, the
  direction, LENGTH and TOOLS. The page's calls are the track's; `sxSend` says the clip's own ones as the strip's:
  `w_launch` (PLAY/STOP, SCLIP 0/1), `w_cliplen` (SCLIP 3), the rate (`w_set` DV_SEQ 8: SCLIP 4) and the direction (11:
  SCLIP 6), each on the strip's chosen clip, the one the tab shows. The GRID button goes with the note grid.
- **The lanes of locks in the grid's room:** the track's own `seqLanes`, `seqLane` and `laneMenuAdd`, which the large
  SEQ view draws for a track, here for the strip, drawn by `drawClipLanes` with the clip's pages over them (`seqPages`)
  and ADD A LANE under them; the wheel scrolls them when there are more than the room. A lane's TRIG, STEP, HOLD and
  GLIDE are the track's `w_lanemode`, on the strip's address since 271 (`w_lanemode` moved from `SXF` to `SXE`).
  - `laneDevs(t)` / `laneType(d)`: the lane owner's devices as the lanes read them. A track's are its devices; a
    strip's are its places and its MIX, a device of the page's own (id `0xFFFFFF00 + s`) worded as `sxMixType` words it.
    Its LEVEL and PAN are named "Level" and "Pan" now, not the track mixer's "Track level" ("TRACK LEVEL LOCKED" was
    said on a return).
  - ADD A LANE on a strip lists its MIX, then its effects; THE LAST KNOB is the strip's knob last turned. No MUTE (265).
  - A lane's words say "The return's own value" ("The master's") where a track's say "The track's own value".
- **The lower lanes** (the answer to Q1, (a)): the track's `drawStepLanes` under the lanes of locks, as many as the left
  column's room leaves, reading the strip's step values (`sxView(s).trigs`), offering only CHANCE, CONDITION,
  FUNCTION and FN AMOUNT (`SXLANES`). A lane set on a track to VELOCITY or RATCHET shows, on a return, the first of
  those four that no other lane shows.
- **TOOLS** (Q2, (a)): the track's `drawTools` on the strip's steps: ROT, SHIFT, REVERSE, INVERT, THIN, FILL and SPREAD,
  their locks moving with the steps (the strip's SEQ tool, SCLIP 7, as the strip's SEQ card already used); the tools for
  one row of notes take the steps themselves, said as steps ("SPREAD 7 STEPS EVENLY IN CLIP 1 OF RETURN A"). BAKE is
  refused: "BAKE WRITES NOTES: A RETURN'S CLIP HOLDS LOCKS ONLY." (the master: "THE MASTER'S").
- **Not yet:** FUNCTIONS (Q3, last, after items 2 to 4) and the LAUNCH half (Q4, with item 2): on a return the column
  shows neither for now.

Tests:
- `make check`: EXIT 0 on the first part, before 273, and EXIT 0 on the whole with 273.
- The page's own check `fdSelfTest.strips()`, run in the preview, all passing: on return A's CLIP tab its rate, length,
  direction, a lock in a MIX: LEVEL lane and that lane's GLIDE, each by the track's own calls, reach return A's clip; ADD A
  LANE lists MIX; ROT > moves a step's lock one step on and none stays behind; BAKE's words; the first lower lane's
  list is CHANCE, CONDITION, FUNCTION, FN AMOUNT; the track behind return A is unchanged.

Checked silently in the page (`?fresh&vol=0`, the preview widened): every control of the left column acts on return A
(STOP, rate 1X, direction, LENGTH +); a click in the LEVEL lane puts a lock ("LEVEL LOCKED ON STEP 9: -2.5 DB", "THE
RETURN'S OWN VALUE"); STEP and GLIDE; TOOLS: SPREAD 7, BAKE refused; the lower lanes FUNCTION, CHANCE, CONDITION; a track's
CLIP tab as before (its notes, a note put in and taken out, VELOCITY, CHANCE, CONDITION). No error in the console.

The first part (left column and lanes of locks) went onto the Move with the install of 15 December; the lower lanes and
TOOLS have not.

## 273. Three faults the Move showed (after the install of 15 December): a held step among the returns, a paste that waited, the browser's words

Found on the Move with the tree of 271 and 272's first part (PROJECT_2, silent), each mended by the track's own code:

- **A held step among the returns drew nothing of the step.** The screen among the returns is `draw_strip`, which never
  asked whether a step was held; a track's (`draw_note`) draws `draw_held` then. Now, among the returns, a held step's
  screen is the track's `draw_held` while the chain or the Trig page is up (inside an effect's pages the effect stays, as a
  track's device does). A return's step has no note and no velocity: "STEP 3" large where a track's notes are named (the
  number as the screen reader says it, on its page), the velocity's place empty, and under it the track's ruler with the
  length bar and the early/late place, and the tags: chance, condition, function, MUTE, the count of locks (the design
  session's answer (b)). The wheel shows no LENGTH card, as on a track. 257's test checked only the spoken words; the new
  test checks the picture.
- **A paste that waited.** "Copy let go after copying: the next step pastes once" (`C.cb_armed`) stayed armed through a
  paste made with Copy held. Several gestures later a step held on track 1 to lock its MIX's level pasted return A's step
  instead ("Step 4 pasted"), was then no held step, and the knob set the track's level (0.72 to 0.75). Found by replaying
  the whole Move session in the simulator on a copy of PROJECT_2. Any paste now uses it up (`cb_paste`), on tracks and
  returns (the design session accepted it). An EMPTY track's held step + LEVEL always locked: the fault was the paste.
  An audio track has no steps: nothing to lock there, the track's own rule.
- **The browser's Info box** said "LOAD IT ON TRACK 1" with return A shown: the browser's drawing has its own local
  `strip`, so the test for a shown return never saw one. It reads the lane owner (`SQS`): "LOAD IT ON RETURN A".

The simulator has a new word for tests, `drewbig` / `nodrewbig`: the screen shows the words whole in the large face
(`g_text`, recorded as `drew` records the small face's).

Tests:
- `tests/sxheld273.txt`: return A from its chain, step 3 held: "STEP 3" large, no velocity, the chain gone; the wheel,
  Right and Mute (its MUTE tag) keep the step's screen; let go, the chain again; an empty step held: "STEP 5"; inside
  DELAY's pages a held step leaves the effect; the master the same; the track behind untouched.
- `tests/cbarm273.txt`: the Move's sequence (step copied on A, pasted with Copy held on B, an effect copied), then on a
  kit, a synth, a sampler and a track made empty, a held step + knob 1 on the MIX: "Lock, Track Level", nothing pasted.

Checked silently in the page: return A shown, CHORUS chosen in the browser: "DOUBLE-CLICK OR ENTER TO LOAD IT ON RETURN A".

Not checked: the Move (the next install waits for the owner's word).

## 274. A return's clips launched, set and copied by the track's code (item 2, part 1)

The design session's answer to Q4: a return's and the master's clips have the track's MODE, LAUNCH AT, FOLLOW and AFTER,
through the track's launch code; and the track's clip menu.

- **Engine, the track's code on a strip's address `FD_NT + s`** (`sx_clip_op` takes LAUNCH, CLIP_LAUNCH, CLIP_COPY,
  CLIP_NAME, CLIP_LEN):
  - LAUNCH, with its press and release (`a & 24`): TRIGGER, GATE and TOGGLE as on a track; the strip's chosen clip is its
    `ssel` (`launch_at`); a launch with the clock stopped starts it, as a track's does.
  - `q_launch_at` and `q_when` take a strip's play head and its clip's own LAUNCH AT; `q_slaunch` is the track's
    `q_launch_at` now (kept as a one-line name for its callers: FC_SCLIP, SCENE, STOP_ALL).
  - FOLLOW and AFTER: `follow()` runs for each strip as for each track, among the strip's own clips.
  - CLIP_LAUNCH, CLIP_NAME, CLIP_LEN on the strip's clip (`SXCL`).
  - CLIP_COPY between the returns and the master, its locks carried by the 261 rule. A clip is never copied between a
    track and a return or the master (refused in words: a return's clip holds locks only).
- **A fault in the 261 carry rule, found here:** a return's first effect is kept among the project's devices (the old
  return place), so `r_lock_carry` took a lock on it as "one of the project's" and kept it as it was, onto the other
  return's clip, pointing at return A's device. Now a device that is the source strip's own is carried by its kind as the
  others are (`core/registry.c`). The same applied to a step pasted between the returns.
- **Page:**
  - A return's slot right-click is the track's `clipMenu`: RENAME, PLAY/STOP, COPY, PASTE HERE, DELETE or NEW CLIP. A
    track's clip pasted onto a return, or a return's onto a track, is refused in words. The return-only `stripClipMenu`
    is deleted.
  - A double-click on an empty slot of a return makes a new clip there (`newClip`), as on a track.
  - The slot's launch button is the track's `pressOf` / `pressTip`: its MODE decides what a press does.
  - A slot whose FOLLOW does something shows the track's arrow (`folMark`, one drawing for both).
  - The CLIP tab's LAUNCH half (MODE, LAUNCH AT, FOLLOW, AFTER) on a return.
  - `trackName(t)` names a return or the master for an address below 0. The clip commands go to the engine on the strip's
    address (`SXE`: w_launch, w_press, w_cliplaunch, w_cliplen, w_clipname, w_clipop, w_clipcopy, both addresses of a
    copy); `sxSend`'s translations of w_launch and w_cliplen (272) are gone.

Tests:
- `web/test.mjs`: return A's clip in TOGGLE pressed twice plays and stops; FOLLOW NEXT after one time round gives way to
  the next clip; return A's clip copied to return B's slot 4 keeps its MIX lock (onto B's MIX) and drops its DELAY lock;
  copies between a track and a return refused; every track's clips untouched.
- `fdSelfTest.strips()`: the slot menu's rows on return A; a clip pasted onto return B; a return's clip onto a track
  refused in words; MODE TOGGLE by the track's call on its address.
- `make check`: EXIT 0 on a still tree.

Installed on the Move (15 December, 14:20) with 272 and 273; tested on PROJECT_2 (`install-274-report.md` in the notes
folder): the page served by the Move launches a return's clip in TOGGLE, on and off.

Not built yet (item 2, part 2): the column's right-click menu of a return (the design session's answers 1 to 7), and on
the Move a return's clip pad through LAUNCH's press and release (it still uses FC_SCLIP: a press on the playing clip
stops it; no GATE or TOGGLE by MODE). FOLLOW's tips still say "its track" on a return.

## 275. A return's clip pad on the Move by the track's press code (item 1); a new copy ends the waiting paste; FOLLOW names the return

The owner: "I would expect this to work exactly the same as it does on a track." The return-only branch of `session_pad`
(`core/ctl.c`) is deleted. Among the returns in Session Mode, a pad of the first three columns is a clip of the lane owner
`FD_NT + s` and runs the track's own press code there:

- **A press is the clip's MODE** (FC_LAUNCH with its press, `2 | 8`, and a double click `3 | 8`, on the strip's address,
  274's engine): TRIGGER starts it again, TOGGLE stops a playing clip, GATE plays while the pad is held and stops when it
  is let go (the release `2 | 16` from `g_sess_held`, the track's, which now holds a strip's address too).
- **The rest of the track's pad, on the return:** the stop mode; an empty slot chosen and the return stopped; Shift + pad
  chosen and not launched ("Return A clip 2 selected"), Shift + a double click the return in Note Mode; Copy + pad copies
  the clip and Copy + an empty pad pastes it (between the returns and the master, its locks carried by the 261 rule:
  FC_CLIP_COPY on the strip's address, 274); Delete + pad deletes it, with the track's undo name. The words are the
  track's: "Clip 1 queued", "Clip 1 now", with the return's name where a track's says "Track 1" ("Return A stops").
  `sclips230.txt`'s "Return A clip 1" is now the track's "Clip 1".
- **A copy between a track and a return or the master** is refused in the page's words (the design session: the Move
  matches the page): "A clip of Return A holds locks only: it is pasted onto a return or the master", "A clip of a track
  holds notes: it is pasted onto a track. Return A's clips hold locks only", with the refusal's NOT DONE.
- **The pad lights** among the returns show the copied clip while Copy is held and a playing clip about to stop, as a
  track's do (`core/leds.c`).
- **The other Move launches of a strip's clip** now go by the track's FC_LAUNCH on `FD_NT + s` too: a step put into a
  stopped return's clip (`grow`), Shift + Left/Right (`clip_step`: one path for both now), Play and Record among the
  returns, and Shift + step 14's new clip (chosen, `a = 4`). FC_SCLIP stays for the doubled loop (op 9) and the page's
  older calls.

The design session's answers folded in:
- (a) **A new copy of any kind replaces "the next step pastes once" waiting** (`cb_unarm`): an effect or device copied
  (Copy + wheel press, on a track or a return), a clip, a page, a scene or a track copied.
- (b) **FOLLOW's tips name the return** (`folT` in `web/js/main.js`): "the next clip down on Return A starts", "the
  master's first clip starts", where a track's say "its track".

The simulator has a new word, `page trigger|gate|toggle T C`: clip C of T (9 to 11: return A, B, the master) set to that
MODE as the page's MODE list sets it.

Tests:
- `tests/sxpad275.txt`: return A's clip 1 by its pad: TRIGGER (stopped, then playing: started again), TOGGLE (stops,
  starts), GATE (held plays, let go stops, from stopped and from playing), each by the strips' playing clips (`sxp=`);
  Shift + pad, an empty slot; Copy + pad onto return B's slot (lit), Delete + pad (dark); return A's clip onto a track and
  a track's onto return A refused in the page's words; the track behind return A unchanged (`bh=`); on track 1 a step
  copied, then a device copied with Copy + wheel press, Copy let go: the next step is put on, not pasted.
- `fdSelfTest.strips()`: all passing, with `folNamesReturn` (FOLLOW's words on return A, the master and a track).
- Checked silently in the page (`?fresh&vol=0`, widened): return A's CLIP > LAUNCH > FOLLOW, the pointer on FIRST CLIP:
  "RETURN A'S FIRST CLIP STARTS". No error in the console (the `/engine` probe's 404 is the page looking for a Move).

Not verified: the Move itself (no install asked for). Seen in passing, not changed: the Info box over a return's CLIP
tab says "The chosen clip is shown: its notes, or on an audio track its sound" (for the closing lists, item 7).

## 276. The column's menu on a return and the master; a return copied whole over the other (item 2)

The design session's answers: MUTE/UNMUTE on A and B, absent on the master; STOP ITS CLIP on all three; SOLO, KIND OF TRACK,
ROUTES absent; COPY THE TRACK / PASTE OVER IT between the two returns only, a return copied whole, with the track's undo.

- **Page:** a right-click on a return's or the master's header opens the track's `trackMenu` (`stripTrackMenu` for an
  address below 0): "RETURN A DELAY" (as "TRACK 1 KIT") with MUTE, STOP ITS CLIP, COPY THE TRACK, PASTE OVER IT; the
  master's "MASTER" with STOP ITS CLIP. `copyTrack` and `pasteTrack` are the track's, worded for a return ("RETURN B IS NOW
  A COPY OF RETURN A: ITS EFFECTS, MIX, MACROS, MODULATORS AND CLIPS. UNDO BRINGS BACK WHAT IT WAS."). A copied return is
  not offered on a track's menu (its PASTE OVER IT row is left out while a return is what was copied), nor a copied track
  on a return's. PASTE OVER IT with a device copied puts the device on the return, as on a track. `w_trackcopy` goes on
  both strip addresses (`SXE`). The track's paste-over asks nothing, so neither does a return's.
- **Engine:** FC_TRACK_COPY takes a return's address (`sx_clip_op`): return `to` becomes a copy of return `from`
  (`m_sx_copy`, `core/model.c`): its effects with their values, data (`xblob`) and switches, its level, pan and mute, its
  macros, mappings and modulators (`P.sxm`), its sixteen clips and the one chosen. Its devices are its own: each effect and
  modulator gets a new id and the clips' locks, their lanes' ways of playing and the mappings follow (the MIX by
  `SX_MIX_INST`). The master and a track neither give nor take one: "A return is copied over the other return only".
  More than the host can play is refused as one more device is (`NO_ROOM`), the return put back as it was (`u_undo_drop`).
- **Undo:** one step, "COPY TRACK", as a track's: `u_push_strip_whole` (undo kind -14) keeps the return's effects, macros
  and modulators (as -13) and, in one of two places, its clips, chosen clip, level, pan and mute (218 KB a place). A third
  such step lets the oldest one's place go, which then does nothing, as a track's whole copy does (`NTSN`).
- **The Move** (the design session's answer (1), the track's way): among the returns, Copy + a return's button copies it
  whole, Copy + the other return's puts it there, with the track's words ("Return A copied to Return B. Undo brings back
  what Return B held") and undo; the master's button with Copy held is refused in words, and a track copied is never put
  on a return. This was in the "differs by design" list (34 D: "Copy + a strip's button does nothing"): it is no longer.
  **A gesture changed:** a step was pasted across the returns by keeping Copy held and pressing the other return's
  button; that press now copies the return. A step goes across as it does across tracks: copy it, let Copy go, choose
  the other return, press a step (the waiting paste). `tests/sxpaste.txt` follows the new path.

Tests:
- `web/test.mjs`: return A with DRIVE added, a value set, its level and mute, two locks (MIX, DRIVE), a macro mapped on
  DRIVE and an LFO, copied over return B: B's chain and values are A's with ids of its own, B's locks on B's MIX and B's
  DRIVE, its macro and map (on B's DRIVE) and LFO; return A unchanged; undo brings B back whole (chain, clips, level, pan,
  mute), redo the copy; the master and a track refused both ways; every track untouched.
- `tests/sxcopy276.txt`: the Move's Copy + buttons among the returns: B becomes A's DELAY with A's step, Undo brings its
  REVERB and empty step back; the master refused; track 1 copied and pressed onto a return refused; the track behind
  untouched.
- `fdSelfTest.strips()`: the rows of return A's and the master's menus; a copied return absent on a track's menu; return A
  pasted over B by its menu row and taken back by undo.
- Checked silently in the page (`?fresh&vol=0`, widened): return A's header right-clicked, COPY THE TRACK; return B's,
  PASTE OVER IT: B's header reads "B DELA..", the words above; the master's menu holds STOP ITS CLIP only. No error.

SAVE/LOAD A RACK on a return: with item 3.

## 277. EXPAND on a return's and the master's effects (item 3)

- **EXPAND** is on a return's and the master's SCOPE, SPECTRUM and EQ 8, as on a track's: the frame's button opens the
  track's large view (`BIGS.scope`, `.spectrum`, `.eq8`) in the clips' room. Those views read the effect through
  `bigFx()`: a track's insert by its place, or a strip's place (`bigKey` "sfx<s>:<i>") by the same device number and data
  slot its panel uses (`ibSlot`, 232), so a band dragged in the large view moves the strip's own EQ 8 and the panel under
  it follows. `bigDev()` answers for a strip's effect only while that strip is shown; the view then goes with it, as a
  track's does when another track is chosen.
- **Racks:** a rack is always a kit's or an instrument's file (`"chain":1,"rack":1` on a kit's text or a synth preset's:
  docs/DEVICES-PLAN.md 1.3). No rack holds effects alone, so SAVE AS A RACK and LOAD A RACK are not offered on a return
  or the master (the handoff's rule); the design session is told.

Tests:
- `fdSelfTest.strips()`: an EQ 8 put on the master and opened large: the view is the master's (its data slot a strip's),
  its graph's square controls are there, CLOSE shuts it; all passing. (In the preview's narrow pane the EQ 8 is past the
  lane's right edge, so the check opens it by its key when the button is not on screen: `bigBtn`.)
- Checked silently in the page (`?fresh&vol=0`, widened): MASTER chosen, + > EQ 8 ("ADDED EQ 8 TO MASTER."), the lane
  scrolled to it, EXPAND: "LARGE VIEW: EQ 8. ..."; band 3 dragged up in the large view to +12 dB, the panel under it shows
  the same curve; CLOSE. No error in the console.

## 278. The Move's clip tools on a return's and the master's clip, by the track's belt and STEP_TOOL (item 4)

- **Shift + step 16 among the returns** opens the track's Clip Tools belt (`OV_TOOLS`) on the lane owner's clip; it used to
  refuse ("The clip tools work on notes"). The belt is the track's: EUCLID, ROTATE, SHIFT, REVERSE, INVERT, DENSITY,
  QUANTIZE (the Move's own names; the page's TOOLS rows are the page's), the wheel chooses, knob 1 sets how much, a press
  does it, Back leaves, Undo takes the last back. SLICE TO KIT is a clip of sound's alone (`tools_sound`: never a
  return's). The Move has no BAKE row, so it needs no refusal there.
- `tool_apply` reads the lane owner: on a return its steps are one row at the pitch they are put at (60), which EUCLID,
  INVERT and DENSITY take as their row, as the strip SEQ's tools did; the words are the track's ("ROTATE +1, done").
- **Engine:** FC_STEP_TOOL takes a return's or the master's address (`sx_clip_op`), its clip `SXCL`, the steps worked as a
  synth's row (`m_tool_span` with no track, a step a sixteenth long), locks moving with their steps as on a track.
- **A copy gone:** the page's translation of `w_tool` into the strip SEQ's own tool command (`sxSend`'s `w_sstep` op 7) is
  deleted: the page's TOOLS and the SEQ card's ROTATE, SHIFT and DENSITY send the track's `w_tool` on the strip's address
  (`SXE`), the row's pitch set as the engine's strip tool set it. FC_SSTEP op 7 stays in the engine (older pages, the
  tests of 244).

Tests:
- `tests/sxtools278.txt`: return A, steps 1 and 5 and a lock on step 1: Shift + step 16 opens the belt ("EUCLID 4" large on
  the screen), ROTATE +1 keeps two steps and the lock, REVERSE and its undo, QUANTIZE, EUCLID 4 makes four steps; the
  master the same; the track behind return A untouched.
- `fdSelfTest.strips()`: all passing, its ROT > now by the track's STEP_TOOL on return A's address.
- Checked silently in the page (`?fresh&vol=0`, widened): return A's step 1 on, CLIP > TOOLS > ROT >: "ROTATED THE STEPS ONE
  STEP RIGHT IN CLIP 1 OF RETURN A.", the step row shows step 2 lit. No error.
- 277's `make check` failed twice on timing checks alone (a seqtest block of 5.6 ms, a SPECTRUM test's block of 73.8 ms)
  while other programs loaded the computer, and passed on the third run of the same tree.

## 279. The phone layout shows a return and the master as it shows a track (item 5)

The design session's answer (its own, accepted 15 Dec): while MENU > RETURNS AND MASTER is on, every phone view's eight
columns are RETURN A, RETURN B and MASTER, then five empty, as the Move's second bank (part 34 C/D); off, the eight tracks.

- **The top row:** A, B and MASTER in their colours, the chosen one lit and boxed; a tap chooses it, a right-click (a long
  press) is 276's column menu. The other five cells are dark. Leaving RETURNS AND MASTER goes back to the track chosen
  before (the menu's `select(sel.t, sel.c)`, as it was).
- **The second row** is the chosen strip's clips, by the track's code: a tap chooses one, a tap on the chosen one presses it
  by its MODE (`pressOf`, `w_press`), a double tap opens NOTES, a right-click the slot menu (274).
- **SOUND:** its devices as before, then its steps (`phoneSteps` on the lane owner: the strip's chosen clip as `sxView`
  derives it, the track's `w_toggle` on its address, the row's pitch 60). No keys or pads: it plays no notes.
- **NOTES:** the CLIP tab as on the desk (272: lanes, no note grid).
- **CLIPS:** the grid's first three columns are the three strips' clips (`phoneStripCol`: the track's press and slot menu),
  with each one's meter and level, and A's and B's mute; the other five columns empty.

Tests:
- `fdSelfTest.strips()`: the phone's step row drawn for return A, its step 11 tapped: return A's clip gains that step, the
  track behind it unchanged; all passing.
- Checked silently in the page at a phone's size (375 by 812, `?fresh&vol=0`): MENU > RETURNS AND MASTER: the top row A, B,
  MAST, the master chosen, its clips' row and steps; A tapped, its step 1 tapped on (lit in A's colour, its LEN on the SEQ
  card); CLIPS: A's clip, B, MASTER columns with their faders and A/B mutes, five empty; MENU > RETURNS AND MASTER again:
  track 1, the kit's steps and pads. After that look `phoneSteps` was changed to name the strip itself rather than read
  the frame's lane owner (the self-test draws it outside a frame); the self-test passed after it.

## 280. The clip's live functions on a return's and the master's clip, by the track's own code (item 6)

The design session's answer to Q3: QUANTIZE, HUMANIZE, SWING and LENGTH on a return's and the master's clip through the track's own
function code; TRANSPOSE, STRUM and VELOCITY are not there (a return's clip holds locks only: differs by design).

- **Engine:** FC_FN takes a strip's address (`sx_clip_op`), its clip `SXCL`, with the track's own undo (`edit`). TRANSPOSE, STRUM and
  VELOCITY, added or made, are refused on a strip: "That function works on notes. A return's clip holds locks only".
- **Played:** a strip's on step is timed by the track's own `fn_apply` (`ssched`, `core/seq.c`), as a track's note is in `sched`: its
  start (QUANTIZE pulls a nudge in, HUMANIZE moves it by chance, SWING delays an odd step) and its hold (LENGTH). `fn_apply`'s
  TRANSPOSE reads a track's kind only below FD_NT.
- **Page:** the CLIP tab's FUNCTIONS on a return and the master (`drawFns` on the lane owner, reading `sxView(s).fns`); its ADD A
  FUNCTION list and a row's MAKE IT list hold QUANTIZE, HUMANIZE, SWING and LENGTH only (`SXFN`). `w_fn` goes on the strip's address
  (`SXE`; it was in `SXF`, translated to nothing). The add row's tip on a return (the design session's words): "Add a live function.
  It moves the steps and how long their locks hold as they play; the steps stay as written".
- **The Move:** a track's clip functions have no gesture on the Move (no FC_FN in `core/ctl.c`): page-only on a return too, as on a track.

Tests:
- `web/test.mjs`: the master's level locked to nothing on its step 2 silences that step under a playing track; measured in blocks of
  128 from the step's place: plain 1 to 43; SWING 100 starts it at 15; LENGTH 25 ends it at 11; a step nudged half a step late (22)
  is put back at 1 by QUANTIZE 100; HUMANIZE 100 starts it at 1 to 12 over six bars; TRANSPOSE, STRUM, VELOCITY refused added and
  made; the tracks' clips unchanged.
- `fdSelfTest.strips()`: on return A's CLIP tab the add list is QUANTIZE, HUMANIZE, SWING, LENGTH; SWING added by it reaches return A's
  clip ([4,0,40]); its row's list is TAKE IT OUT and the four MAKE IT rows; taken out again; the track behind unchanged. All passing
  (with `bigBtn` false as in 277: the EQ 8 is past the lane's edge in the preview).
- Checked silently in the page (`?fresh&vol=0`, 1400 by 1200: FUNCTIONS needs a tall panel, on a track as on a return): return A's
  CLIP tab, FUNCTIONS +: QUANTIZE, HUMANIZE, SWING, LENGTH; SWING added, its row "SWING 40". No error in the console (the `/engine`
  probe's 404 is the page looking for a Move).

## 281. The effects rack: a track's, a return's and the master's audio effects saved and loaded as one

The owner: "yes" to an effects rack, "Yes" to a track loading one, and: "An FX Rack should carry macros and modulators saved with it.
When applied to a bus, these are loaded, if applied to a track they are ignored and only the FX load." The design session's answers
Q2 to Q6 (15 December).

- **What it is:** a chain of audio effects in order, each with its kind, values, data and on/off, with the macros, modulators and the
  mappings whose target is in it (its effects and its modulators; never the instrument, MIDI effects or the MIX). Nothing that plays
  notes. Its text is the track rack's own ("feverdream-kit":1,"chain":1,"rack":1) with no pads or instrument and the mark
  "effects":1; read by the track rack's own reader (`st_kit_parse`).
- **Written** by the engine for the Move (`st_kit_text` with 3, `fx_rack_text`, `core/store.c`: a return's or the master's effects
  written as a track's through `m_sx_as_track`; `write_maps` with 3 keeps what reaches its effects and modulators) and by the page
  (`fxRackText`, `web/js/library.js`, from the same parts of the page's model).
- **Loaded** by the track's KIT_LOAD with b 4 (or the mark), on any track and on a return's or the master's address (`fx_rack_load`,
  `core/cmd.c`), one step of undo "LOAD RACK":
  - on a track its effects take the place of the track's, new devices there; the track keeps its instrument, MIDI effects, macros,
    modulators, clips and name; the track's mappings onto the effects replaced go, the rest stay; the rack's macros and modulators are
    not loaded (the owner's rule). The track as it was is kept for undo as a full rack's load keeps it (`track_keep`).
  - on a return or the master its effects, macros, modulators and mappings take the place of the strip's (`m_sx_from_track`), each
    mapping finding its device by place, as a full rack's do on a track (`rack_take`); undo as the strip's effects (-13).
  - locks on the effects replaced: as a full rack's load on a track today: they stay in the clips and act on nothing (their device is
    gone); undo brings the effects back and they play again.
  - refused in words before anything changes: more effects than the four places ("That rack holds more effects than a return or the
    master has places for: nothing was changed"); a kit's or a synth's rack on a return or the master ("A return or the master has no
    instrument: its chain is effects"). The page refuses the first itself in its own words.
- **Kept** in the owner's library only: in the page among the kits (`library.kits`), shown in the browser's RACKS tagged EFFECTS; on the
  Move in its own folder `fx-chains`, beside `chains` and `synth-chains`. Never in the factory library.
- **Page rows:**
  - a return's and the master's column menu: SAVE AS A RACK (its effects; shown when it has one; the MIX is not in it) and LOAD A RACK
    (effects racks only).
  - a track: SAVE EFFECTS AS A RACK directly under SAVE AS A RACK in the column menu, the instrument's device menu and EDIT, shown when
    the track has an audio effect; LOAD A RACK on every kind of track, its list holding the track's kind of rack and then the effects
    racks, marked "EFFECTS" (a sampler's and an audio track's: effects racks only). The rack bar's LOAD RACK... list has them too.
  - while a return is shown, a rack with an instrument chosen in the browser is refused: "RETURN A HOLDS EFFECTS ONLY: YOUR RACK X HAS AN
    INSTRUMENT. AN EFFECTS RACK LOADS HERE."
  - `merge` tells an effects rack from a kit's rack of the same name.
- **The Move:**
  - among the returns, Shift + step 3 opens the return's own list (the master's the same), lit as a track's: LOAD RACK and SAVE RACK
    (when it has an effect), both of effects racks; Shift + step 3 again closes it. Its title is the return's name. Words: "Load rack:
    one of your effects racks in place of Return A's effects, macros and modulators", "Save rack: Return A's effects with its macros and
    modulators, kept as an effects rack of yours". This step said "The returns and the master have no track settings" before.
  - a track's list (a wheel press on its settings): LOAD RACK on every kind of track (a sampler's and an audio track's lists effects
    racks alone), its racks then "FX: NAME" rows; SAVE FX RACK last, when the track has an effect, said "Save effects rack: this track's
    audio effects with its macros and modulators, kept as an effects rack of yours". The instrument's sheet (Shift + a press) has SAVE FX
    RACK under SAVE RACK on a synth or a kit with an effect. An effects rack row is said "NAME, an effects rack", is never asked to
    convert the track, and is not put on the pads to be heard first.
  - saved under a name made ready, "FX RACK 1", as a rack is "RACK 1"; "RACK SAVED", "RACK LOADED" as a rack's.

Tests:
- `web/test.mjs`: return A's DELAY and DRIVE with macro 1 at 0.7 on DRIVE and an LFO, saved by the page's writer: its text holds ins 0, ins 1,
  mod 0; loaded on return B: B's effects and values are A's with ids of its own, its macro at 0.7, the map on B's own DRIVE, its LFO; A and
  the tracks unchanged; undo brings B back. Loaded on track 2 (with CRUSH, a macro map on its instrument and one on CRUSH, an LFO): its
  effects are the rack's, its instrument, modulator, macros, clips and name unchanged, only the map on its instrument left, which still
  moves it (3 at macro 0.9, 0 at 0.1); undo brings CRUSH and both maps back. Track 2's rack loaded on the master: CRUSH, its map
  re-pointed to the master's CRUSH, its LFO; the map on the instrument is not in the text; undo. Five effects refused and a kit's rack on
  a return refused, nothing changed.
- `tests/fxrack281.txt` (the Move): track 2's REVERB saved by SAVE FX RACK (its list: 8 rows); among the returns Shift + step 3: return
  A's list (2 rows), its first row said; FX RACK 1 loaded on return A (it holds REVERB now), the track behind untouched; undo (DELAY
  again); return A's saved by SAVE RACK; the list opened and closed by Shift + step 3; track 2's LOAD RACK lists both as effects racks,
  return A's loaded on it, its instrument kept; undo. The engine's own text was read back: "effects":1, its DELAY as ins 0.
- Changed with the new rows: `synthchains139.txt` and `chains138.txt` (one more row on a sheet with an effect), `held202.txt` (the wheel
  one row further to MACROS and the macro map), `sclips230.txt` (Shift + step 3 among the returns opens the list now).
- `fdSelfTest.strips()`: the return's and the master's menus with their new rows; return A's rack saved by the page and loaded on return
  B by its LOAD A RACK row ("ST FX  EFFECTS"), undone; a track with an effect has SAVE EFFECTS AS A RACK; the track's LOAD A RACK lists
  the effects rack. All passing (with `bigBtn` as in 277).
- Checked silently in the page (`?fresh&vol=0`, 1400 by 1200): return A's header, SAVE AS A RACK, Enter: "SAVED YOUR EFFECTS RACK
  RETURN A: 1 EFFECT. ..."; RACKS shows it tagged EFFECTS; track 2's header: no SAVE EFFECTS row (no effect there), LOAD A RACK lists
  "RETURN A  EFFECTS"; loaded: "LOADED YOUR EFFECTS RACK RETURN A ON BASS: ITS EFFECT IN PLACE OF BASS'S. ITS INSTRUMENT, MIDI
  EFFECTS, MACROS AND MODULATORS STAY. UNDO BRINGS BACK WHAT IT HAD." No error in the console. Seen in passing: after the name entry the
  page was scrolled sideways in the widened preview (the track's LOAD A RACK list then opened off the left edge); not looked into.

Differs by design: on a track an effects rack's macros and modulators are not loaded (the owner's rule).

## 282. The closing of the returns' and the master's rework (item 7)

- **The Info box over a return's or the master's CLIP tab** reads "The chosen clip is shown: its lanes of locks" (the design session's
  words), "Show the chosen clip: its lanes of locks. Tab" before it is chosen; a track's as before.
- **Copies the track's code now covers, deleted:** `sxSend`'s cases for a step's length, nudge, chance, condition, function, unset,
  toggle, put, delete, clear and loop, with `SXUN` (never reached: `SXE` sends those on 8 + s first); `SXF` is down to the clip's rate
  and direction and the calls that play notes. A click on a return's step goes by the track's `w_toggle` on its address (it was the
  strip's own `w_sstep`): off, its values and locks go with it, undo brings them back.
- **No SWAP FOR rows on a right-click, the owner's instruction.** The owner, in their words: "right clicking on a device should not
  include swap options since there is a dedicated swap button on devices." Taken out of a return's and the master's effect menu and of a track's MIDI effect menu, the two
  that had them; the device's swap button still swaps (checked on return A).
- **A fault found by mouse:** a factory preset chosen from a return's effect menu threw ("(P0.dev.p || []) is not iterable") and did
  nothing: an effect's values are an object by id. Now "CAT DELAY LOADED ON RETURN A.", one step of undo.
- **The page scrolled sideways after a name was asked for** (seen in 281; the design session asked whether it was the page or the
  preview). It was the page, at a normal window width too (1024 wide): a name asked for near the right edge (return A's SAVE AS A
  RACK) put the hidden name field at 1161 px, past the window's edge; the page became 1282 wide and focusing the field scrolled it
  258 px sideways, so a later list opened off the left. The field is now kept inside the window and focused without scrolling
  (`rename`); the same steps leave the page at 0.
- **A modulator's "REPLACE WITH ..." rows stay:** a modulator's slot has no swap button of its own, so they are the only way to swap
  it (told to the design session).
- **The closing lists** (shared notes folder, `strip-closing-lists-282.md`): differs by design with a reason each, the known gaps, and
  every return-only piece left in `core/` and `web/js/` with why it stays.

Checked by mouse in the page (`?fresh&vol=0`, 1400 by 1200):
- UNLOCK on return A's step row: step 3 on, CHOOSE FOR LOCKS, DELAY's FEEDBK dragged to 72 % (marked locked), UNLOCK: "EVERY LOCK
  TAKEN OFF STEP 3.", FEEDBK 45 % again, the step still on. Locked again and the step clicked off: "STEP 3 OF RETURN A OFF: ITS VALUES
  AND LOCKS WITH IT. UNDO PUTS THEM BACK."
- The effect menu's rows on return A: SAVE AS A PRESET, COPY, PASTE, (factory presets), (yours), SWITCH OFF / ON, DELETE.
- A factory preset on a return's effect: DELAY swapped for ECHO by the swap button; CAT DELAY from the menu: MIX 100 % to 50 %.
- SAVE AS and LOAD on a return's effect: SAVE AS A PRESET, Enter: "SAVED YOUR ECHO PRESET ECHO."; FDBK turned to 65 %; YOURS  ECHO:
  "LOADED YOUR PRESET ECHO INTO THE ECHO OF RETURN A.", FDBK 30 % again.
- The CLIP tab's Info box on return A and on track 1. No new error in the console.

Tests:
- `web/test.mjs`: a return's step clicked off by the track's toggle takes its lock with it; undo brings it back.
- `fdSelfTest.strips()`: a name asked for at return A's SAVE AS A RACK keeps the hidden field inside the window and the page unscrolled;
  return A's effect menu has no SWAP row; CAT DELAY applied from it changes ECHO's values and says so; undone.
  All passing (with `bigBtn` as in 277).

## 283. The left side bar's right-click: save as a rack, on a track, a return and the master

The owner, in their words: "Right clicking left side bar should include option to save as a rack." and "There is no empty space SAVE
RACK I can find"; then, of the returns: "Still unable to click on the left side and save a rack for FX on the Buses. It works on
Tracks, not on buses." (that was the page as installed, before this change).

- **A track's left bar** (MACROS, MODULATORS, EXPRESSION, RANDOMIZER): a right-click on any of its tabs opens the bar's rack list,
  which until now only the bar under the tabs opened, and the tabs cover it (`sideTab` takes a right-click list; `macBar`). The list
  gains SAVE EFFECTS AS A RACK under SAVE RACK when the track has an audio effect (`rackBarMenu`). No tab had a right-click list of its
  own, so nothing was replaced and no divider was needed (the design session's rule).
- **A return's and the master's left bar** (MACROS, MODULATORS, RANDOMIZER): a right-click on a tab or on the bar opens "RETURN A >
  RACK": SAVE AS A RACK (its effects as an effects rack, shown when it has one) and LOAD A RACK (its effects racks), the same list
  everywhere on the bar (`stripRackBarMenu`).
- **Words (the design session's):** the SEQ card over a return's or the master's empty step: "No lock there: draw, and the step keeps
  it" (and its ghost step "a ghost step: no lock there"; the tip's own line "No lock there: the step keeps it"); a return effect's
  SAVE AS A PRESET ends ", UNTIL THIS PAGE IS CLOSED." in a fresh page, as a track's does.

Tests:
- `fdSelfTest.strips()`: a track with an effect, its modulators tab right-clicked: "KEYS > RACK: SAVE RACK|SAVE EFFECTS AS A RACK|LOAD
  RACK...|RENAME"; return A's modulators tab and its bar: "RETURN A > RACK: SAVE AS A RACK|LOAD A RACK". All passing (with `bigBtn` as
  in 277).
- Checked silently in the page (`?fresh&vol=0`): track 1's modulators tab right-clicked: KIT > RACK, SAVE RACK, Enter: "SAVED YOUR RACK
  KIT, WITH NO EFFECTS. ... UNTIL THIS PAGE IS CLOSED."; return A's modulators tab right-clicked: RETURN A > RACK with its two rows; the
  SEQ card over return A's empty step 6: "Length of step 6: No lock there: draw, and the step keeps it. ..."; return A's DELAY, SAVE AS A
  PRESET: "SAVED YOUR DELAY PRESET DELAY. IT IS IN THE BROWSER, UNDER YOUR PRESETS, UNTIL THIS PAGE IS CLOSED." The page not scrolled.

## 284. A return's list target ends with its list; Shift + Note leaves nothing behind (BETA-18-REVIEW A1, C8)

The review before beta 18 (`docs/reviews/BETA-18-REVIEW.md`), A1: among the returns, Shift and a press on return A's effect (its
options list), Back, Shift + Note to the tracks, Shift + step 7 on a track's effect: the kind picked went in place of return A's DELAY,
the track's effect stayed. The same through the FM-1's device lists (ALGORITHM on a track's effect, or on its modulator: return A's
effect replaced, or a modulator added to return A). C8: a step held on a track through Shift + Note became the return's: a knob then
locked return A's step.

- **The cause:** what a return's list acts on (`C.fx_sx` an effect's options list and the lists it opens, `C.mod_sx` the modulators'
  list, `C.trow_sx` the return's own list) was set when the list opened and cleared only by some track gestures (the wheel's press);
  Back closed the list and left it set, so the next track list that keeps it (the kinds list, the library) acted on the return.
- **The fix, in one place:** that target belongs to the list open on it. With no list open there is none: `sx_target_sweep` before
  and after every event from the surface (`c_midi`, which the FM-1's own presses also pass through) and on every tick. A track's
  list about to open clears it too (`trk_lists`: Shift + step 7, the wheel on the +, the FM-1's device lists and BROWSE).
  A return's own chains still reach it: options > REPLACE > the kinds, options > LOAD > the library, options > SAVE AS.
- **Shift + Note** (the tracks, or the returns and the master) now does what the mode's quick click does when it changes side
  (`view_reset`, shared by both): ends Sampling Mode (its recording ended and kept), puts a layout being tried back, closes any list,
  lets go of held steps and Loop, and drops a return's list target.
- **Same pattern searched:** every `ov_open(OV_FX)`, `ov_open(OV_MOD)`, `ov_open(OV_FXOPT)`, `ov_open(OV_TRACK)`, `lib_open(0, …)` and
  `lib_save(0, …)` in `core/ctl.c` and `core/fm1.c`: the track's + (the wheel on DV_ADD) was a further way in (now `trk_lists`);
  the others open from a list already open (theirs) or already cleared the target. `C.lib_fxt` (an effects rack's target) is set each
  time its list opens: not stale.

Found in passing, not in the review, not changed: on the Move a return's effect put in, taken out, replaced or switched leaves no step
of undo. The Move's `cmd()` sends `FC_STRIP_FX` without a step (`FD_CF_CONT`), and the engine keeps one only without that flag; a
track's effect keeps one. Told to the design session.

Tests:
- `tests/stale284.txt`: the review's steps (track 2's CRUSH replaced by FILTER from a list opened on CRUSH; return A's DELAY as it
  was); the track's options > REPLACE > the kinds (track 2's); return A's options > REPLACE > the kinds (return A's REVERB, the
  track behind untouched); return A's options > SAVE AS, then options > LOAD > the library (loaded on return A); track 2's options >
  SAVE AS and LOAD (the track's, return A unchanged); C8: return A's step 5 on, track 2's step 5 held through Shift + Note, three
  knob turns among the returns: no lock on return A's step 5, nothing said of a lock. On the tree before this change the script
  fails 17 times (the review's result, and C8's "Lock, Bit Depth: 9"); now all pass.
- `tools/fm1test.c`: return A's options list left with Back, the tracks; the FM-1's ALGORITHM on the track's effect replaces the
  track's, return A's as it was; return A's modulators' list left with Back; ALGORITHM on the track's modulator replaces the
  track's, return A gains none. Before: four failures; now passing.
