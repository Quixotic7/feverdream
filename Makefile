# Feverdream for Ableton Move: a standalone Schwung tool.
#
#   make sim        build/sim/fd-sim, the headless simulator for this machine
#   make test       every script in tests/ through the simulator (pictures into build/shots)
#   make move       build/move/feverdream-host and feverdream-heal for the Move (aarch64, in Docker)
#   make package    dist/feverdream-module.tar.gz, what Schwung Manager installs
#   make golden     the engine's sound against the recording in tests/golden (make golden-update re-records)
#   make bench      how long a block of sound takes here (make bench-move builds the same for the Move)
#   make cmd-test   the command layer: replay, no hidden state, refusals
#   make check      all of the checks above, one after another
TARGET ?= sim
B := build/$(TARGET)
CC ?= cc
OPT ?= -O2 -g

CORE_SRC := $(wildcard core/*.c)
PLAT_SRC := $(if $(filter move,$(TARGET)),plat/move/plat_move.c plat/move/voice.c plat/net/net.c plat/net/serve.c,plat/sim/plat_sim.c)
BIN := $(if $(filter move,$(TARGET)),feverdream-host,fd-sim)
# The Move's program is linked the ordinary way, not as one self-contained file: it loads devices from outside as
# libraries while it runs, and that is only safe against the Move's own C library (docs/M0-AUDIT.md 24, 25)
LIBS := -lm -lpthread $(if $(filter move,$(TARGET)),-lrt -ldl,)
OBJ := $(addprefix $(B)/,$(notdir $(CORE_SRC:.c=.o) $(PLAT_SRC:.c=.o)))
vpath %.c core plat/move plat/sim plat/net

.PHONY: sim test move package clean web serve serve-lan web-test golden golden-update golden-wav bench bench-devices bench-move cmd-test seq-test audio-test rec-test route-test res-test lofi-test voice-test power-test dev-test sounds-test lib-test multi-test tone-test elasti-test check host host-test move-check
sim:
	$(MAKE) TARGET=sim build/sim/fd-sim

test: sim
	@mkdir -p build/shots
	@fail=0; for t in tests/*.txt; do echo "== $$t"; case $$t in *keep2*|*projects2*) ;; *) rm -rf build/data;; esac; \
	    case $$t in *tone102*) mkdir -p build/data/presets/FM_TONE && cp tests/fixtures/fizz/*.fizzsnd build/data/presets/FM_TONE/;; esac; \
	    FD_DATA=build/data FD_SAMPLES=tests/lib/mine FD_CORELIB=tests/lib/core FD_COREKITS=tests/lib/kits FD_MULTILIB=tests/lib/sfz build/sim/fd-sim $$t build/shots || fail=1; done; exit $$fail

# the Move: the cross compiler from Schwung's own build image (debian bookworm, gcc-aarch64-linux-gnu), linked static
DOCKER_IMAGE ?= feverdream-move-build
move:
	docker build -q -t $(DOCKER_IMAGE) docker
	docker run --rm -v "$(abspath .)":/w -w /w $(DOCKER_IMAGE) \
	    make TARGET=move CC=aarch64-linux-gnu-gcc build/move/feverdream-host build/move/feverdream-heal

package: move
	scripts/package.sh

$(B)/$(BIN): $(OBJ)
	$(CC) -o $@ $^ $(LIBS)

build/move/feverdream-heal: plat/move/heal.c | $(B)
	$(CC) -O2 -Wall -Wextra -std=gnu11 -static $< -o $@

$(B):
	mkdir -p $@
$(B)/%.o: %.c $(wildcard core/*.h) $(wildcard plat/net/*.h) core/cmd.def Makefile | $(B)
	$(CC) $(OPT) -std=gnu11 -Wall -Wextra -Icore -Iplat/net -c $< -o $@

clean:
	rm -rf build dist

# ---- the page (web/): fd.wasm and the font from the core, then a server on this computer
web:
	node web/build.mjs
serve: web
	node web/server.mjs

# the same, and to the local network over HTTPS on port 7731
serve-lan: web
	node web/server.mjs --lan

# the engine the page runs, tested through the calls the page makes: no browser, no sound
web-test: web
	node web/test.mjs

# ---- the safety net (docs/M0-AUDIT.md, M0b): the engine as the page runs it, built for this machine and played
# through the page's own calls. No browser, no sound card.
ENGINE_SRC := plat/web/web.c core/cmd.c core/view.c core/demo.c core/model.c core/mod.c core/devices.c core/registry.c core/dsp.c core/synths.c core/fx.c core/pool.c core/multi.c core/tone.c core/tone_voice.c core/tone_pool.c core/elasti.c core/elasti_eng.c core/elasti_fx.c core/seq.c core/tumble.c core/store.c core/rec.c core/meter.c
# -ffp-contract=off: no fused multiply-adds, so the same arithmetic gives the same numbers however the compiler
# arranges the code round it. Without it a change that only moved code could shift a recorded render by a hair.
TOOL_CC = $(CC) -O2 -ffp-contract=off -std=gnu11 -Wall -Wextra -DFD_NO_FS -Icore -Itools

build/tools/fd-golden: tools/golden.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h)
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/golden.c $(ENGINE_SRC) -lm
build/tools/fd-bench: tools/bench.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h)
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/bench.c $(ENGINE_SRC) -lm

build/tools/fd-cmdtest: tools/cmdtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/cmdtest.c $(ENGINE_SRC) -lm
# the command layer: replay gives the same project, no command leans on hidden state, refusals change nothing
cmd-test: build/tools/fd-cmdtest
	@build/tools/fd-cmdtest
build/tools/fd-seqtest: tools/seqtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/seqtest.c $(ENGINE_SRC) -lm
# the sequencers and their host: swapping, lanes of odd lengths for ten minutes, the event cap, silence, TUMBLE, the step tools
seq-test: build/tools/fd-seqtest
	@build/tools/fd-seqtest
build/tools/fd-audiotest: tools/audiotest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/audiotest.c $(ENGINE_SRC) -lm
# audio tracks and the pulse gate: speed, beats, seams, drift from the clock, the project file (docs/M0-AUDIT.md 20)
audio-test: build/tools/fd-audiotest
	@build/tools/fd-audiotest
build/tools/fd-smptest: tools/smptest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/smptest.c $(ENGINE_SRC) -lm
# the sampler: its start and end, its modes, its loop, its filter, backwards, and an older one read as it sounded (docs/M0-AUDIT.md 69)
smp-test: build/tools/fd-smptest
	@build/tools/fd-smptest
build/tools/fd-tonetest: tools/tonetest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) $(wildcard core/third_party/fmtone/*/*.[ch]) $(wildcard core/third_party/fmtone/*/*/*.[ch]) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/tonetest.c $(ENGINE_SRC) -lm
# FM TONE, FIZZ's voice as an instrument here (docs/M0-AUDIT.md 102): its values against the engine's own, every factory
# sound, a step's locks, the voice pool, the project file and a .fizzsnd file
tone-test: build/tools/fd-tonetest
	@build/tools/fd-tonetest
build/tools/fd-elastitest: tools/elastitest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) $(wildcard core/third_party/elasticat/*.[ch]) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/elastitest.c $(ENGINE_SRC) -lm
# ELASTICAT, Elasticat's engine as an instrument here (docs/M0-AUDIT.md 103): each machine played, every warp, values,
# a step's lock, the project file
elasti-test: build/tools/fd-elastitest
	@build/tools/fd-elastitest
# MULTI, the multisample player (docs/M0-AUDIT.md 101): an SFZ library and a DecentSampler preset written into a folder,
# read from the disk, played and measured. multi.c is built here with its files and its disk reading, as the Move has it
build/tools/fd-multitest: tools/multitest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(CC) -O2 -ffp-contract=off -std=gnu11 -Wall -Wextra -Icore -c core/multi.c -o build/tools/multi-fs.o
	$(TOOL_CC) -o $@ tools/multitest.c $(filter-out core/multi.c,$(ENGINE_SRC)) build/tools/multi-fs.o -lm
multi-test: build/tools/fd-multitest
	@d=build/multitest-$$$$; mkdir -p $$d && build/tools/fd-multitest $$d tests/multi/tone660.flac
build/tools/fd-laytest: tools/laytest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/laytest.c $(ENGINE_SRC) -lm
# a kit pad's layers: the five modes, a layer's own values, locks and macros on MORPH, the limits, the files (docs/M0-AUDIT.md 82)
lay-test: build/tools/fd-laytest
	@build/tools/fd-laytest

# the recorder: what is recorded against what went in and what came out, frame for frame
build/tools/fd-rectest: tools/rectest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/rectest.c $(ENGINE_SRC) -lm
rec-test: build/tools/fd-rectest
	@build/tools/fd-rectest

# routes to and from outside: notes out as MIDI, notes in, the input into a track
build/tools/fd-routetest: tools/routetest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/routetest.c $(ENGINE_SRC) -lm
route-test: build/tools/fd-routetest
	@build/tools/fd-routetest

# what the engine costs: the meter's figures, the project's reckoned cost, the budget's refusals
build/tools/fd-restest: tools/restest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/restest.c $(ENGINE_SRC) -lm
res-test: build/tools/fd-restest
	@build/tools/fd-restest

# LOFI: what each of its eight values does to a steady wave (docs/M0-AUDIT.md 35)
build/tools/fd-lofitest: tools/lofitest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/lofitest.c $(ENGINE_SRC) -lm
lofi-test: build/tools/fd-lofitest
	@build/tools/fd-lofitest

# the Move host's voice, against a stand-in for Schwung's speech program (docs/M0-AUDIT.md 34)
build/tools/fd-faketts: tools/faketts.c plat/move/tts_shm.h
	@mkdir -p build/tools
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Iplat/move -o $@ tools/faketts.c
build/tools/fd-voicetest: tools/voicetest.c plat/move/voice.c plat/move/voice.h plat/move/tts_shm.h
	@mkdir -p build/tools
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Iplat/move -o $@ tools/voicetest.c plat/move/voice.c
voice-test: build/tools/fd-voicetest build/tools/fd-faketts
	@build/tools/fd-voicetest build/tools/fd-faketts

# does a project survive the power going: a file cut short, gone, spoiled; the program killed while it saves
power-test: sim
	@scripts/powerloss.sh

# the sound against its recording: fails when a window's level, peak or zero crossings have moved
golden: build/tools/fd-golden
	@build/tools/fd-golden check tests/golden
# only after a change that was MEANT to change the sound, and after listening to it (make golden-wav)
golden-update: build/tools/fd-golden
	@mkdir -p tests/golden
	@build/tools/fd-golden write tests/golden
golden-wav: build/tools/fd-golden
	@mkdir -p build/golden
	@build/tools/fd-golden wav build/golden

# how long each block of 128 frames takes to make, against the 2902 microseconds it lasts
bench: build/tools/fd-bench
	@build/tools/fd-bench
# what one of each kind of device costs, scaled from this machine to about the Move's speed
bench-devices: build/tools/fd-bench
	@build/tools/fd-bench --devices --scale 15
# the same for the Move (aarch64, static): copy build/move/fd-bench to the unit and run it there
build/move/fd-bench: tools/bench.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h)
	@mkdir -p build/move
	$(TOOL_CC) -static -o $@ tools/bench.c $(ENGINE_SRC) -lm
bench-move:
	docker build -q -t $(DOCKER_IMAGE) docker
	docker run --rm -v "$(abspath .)":/w -w /w $(DOCKER_IMAGE) make CC=aarch64-linux-gnu-gcc build/move/fd-bench

# ---- the engine behind a socket (docs/M0-AUDIT.md 5.9, M2a): the same engine, headless, with the server the Move uses
HOST_SRC := tools/host.c plat/net/net.c plat/net/serve.c core/cross.c core/sounds.c core/load.c core/listen.c
build/tools/fd-host: $(HOST_SRC) plat/net/net.h plat/net/serve.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -Iplat/net -o $@ $(HOST_SRC) $(ENGINE_SRC) -lm -lpthread
# a headless engine on this machine, with the page at http://localhost:7740/ (no sound: it is for the protocol)
host: build/tools/fd-host web
	build/tools/fd-host --www web
# the socket checked with the page's own client code: two clients, a refusal, playing on alone, coming back
host-test: build/tools/fd-host build/devices/all web
	@node web/host-test.mjs

# everything that can be checked without a browser or the unit
# the engine ON THE MOVE, over the network, after `scripts/deploy.sh --test 0` has started it there silent
move-check:
	node web/move-check.mjs

# an example of a device made outside the engine, as a library for this machine (devices/README.md)
build/devices/wobble.so build/devices/ping.so: core/device.h $(wildcard devices/*/*.c)
	@mkdir -p build/devices
	$(CC) -O2 -std=gnu11 -Wall -Wextra -shared -fPIC -Icore -o $@ devices/$(basename $(notdir $@))/$(basename $(notdir $@)).c -lm
build/devices/all: build/devices/wobble.so build/devices/ping.so
	@touch $@
build/tools/fd-devtest: tools/devtest.c tools/scenes.h $(ENGINE_SRC) core/load.c $(wildcard core/*.h) core/cmd.def build/devices/all
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/devtest.c $(ENGINE_SRC) core/load.c -lm
# devices with state of their own: moved, doubled, taken out, memory from another thread (docs/M0-AUDIT.md 22)
dev-test: build/tools/fd-devtest
	@build/tools/fd-devtest
# a project's sounds: pointed at, stored, missing, found, cleaned, exported (docs/M0-AUDIT.md 21)
sounds-test: web build/tools/fd-host
	node web/sounds-test.mjs
# the person's own presets and kits on a host's disk (docs/M0-AUDIT.md 44): the whole core, with files, and no surface
build/tools/fd-libtest: tools/libtest.c $(CORE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Icore -Itools -o $@ tools/libtest.c $(CORE_SRC) -lm -lpthread
lib-test: build/tools/fd-libtest
	@FD_SAMPLES=tests/lib/mine FD_CORELIB=tests/lib/core FD_COREKITS=tests/lib/kits build/tools/fd-libtest
check: test web-test golden cmd-test seq-test audio-test smp-test multi-test tone-test elasti-test lay-test rec-test route-test res-test lofi-test voice-test power-test dev-test host-test sounds-test lib-test
