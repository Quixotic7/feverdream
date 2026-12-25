# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# Feverdream for Ableton Move: a standalone Schwung tool.
#
#   make sim        build/sim/fd-sim, the headless simulator for this machine
#   make test       every script in tests/ through the simulator (pictures into build/shots)
#   make move       build/move/feverdream-host and feverdream-heal for the Move (aarch64, in Docker)
#   make package    dist/feverdream-module.tar.gz, what Schwung Manager installs
#   make golden     the engine's sound against the recording in tests/golden (make golden-update re-records)
#   make june-same  JUNE against the JUNE it was, bit for bit (docs/M0-AUDIT.md 814)
#   make bench      how long a block of sound takes here (make bench-move builds the same for the Move)
#   make cmd-test   the command layer: replay, no hidden state, refusals
#   make clip-test  the clip operations as they are today (docs/CLIP-OPS-INVENTORY.md)
#   make clip-fuzz  the clip commands in random order: the rules every step keeps (docs/REFACTOR-SPEC.md 2.6)
#   make clock-fuzz every note struck once a round, whatever is launched, looped, followed or stopped (docs/M0-AUDIT.md 812)
#   make value-test what moves a value under a sounding note, against its knob turned (docs/M0-AUDIT.md 811)
#   make check      all of the checks above, one after another
TARGET ?= sim
B := build/$(TARGET)
CC ?= cc
OPT ?= -O2 -g

CORE_SRC := $(wildcard core/*.c)
# What a build says it is (docs/DEVICES-PLAN.md 8): the commit it was made from, with "+" after it when the tree had
# changes not committed. Worked out here, on this computer, and handed to the Move's build in Docker as it is.
FD_COMMIT ?= $(shell git rev-parse --short=7 HEAD 2>/dev/null || echo unknown)$(shell git rev-parse -q HEAD >/dev/null 2>&1 && ! git diff --quiet HEAD -- 2>/dev/null && echo +)
# .. and the beta it is: the newest beta-N tag at or before this commit, "N" built from the tag itself, "N+" with
# changes after it (or not committed), empty before any beta. Shown under the version in the Move's settings
FD_BETA ?= $(shell sh scripts/beta.sh)
PLAT_SRC := $(if $(filter move,$(TARGET)),plat/move/plat_move.c plat/move/voice.c plat/net/net.c plat/net/serve.c plat/fm1/fm1link.c plat/fm1/fm1pipe.c plat/fm1/rfm_wire.c,plat/sim/plat_sim.c)
BIN := $(if $(filter move,$(TARGET)),feverdream-host,fd-sim)
# The Move's program is linked the ordinary way, not as one self-contained file: it loads devices from outside as
# libraries while it runs, and that is only safe against the Move's own C library (docs/M0-AUDIT.md 24, 25)
LIBS := -lm -lpthread $(if $(filter move,$(TARGET)),-lrt -ldl,)
OBJ := $(addprefix $(B)/,$(notdir $(CORE_SRC:.c=.o) $(PLAT_SRC:.c=.o)))
vpath %.c core plat/move plat/sim plat/net plat/fm1

# GRIII's maps (docs/DEVICES-PLAN.md 11.6): the table is exactly what tools/griii_maps.py makes
griii-maps-test:
	@python3 tools/griii_maps.py | cmp -s - core/griii_maps.h && echo "ok   GRIII's maps are what tools/griii_maps.py makes" || (echo "FAIL core/griii_maps.h is not what tools/griii_maps.py makes"; exit 1)

.PHONY: fm1-wire-test fm1-test fm1-link-test fm1-relay-test sel-test griii-maps-test lock-test FORCE sim test move package clean web serve serve-lan web-test golden golden-update golden-wav bench bench-devices bench-move strum-test brackish-test badrec-test evil-test bend-test shape-test value-test cmd-test clip-test clip-fuzz clock-fuzz seq-test audio-test rec-test route-test res-test lofi-test basics-test fxfix-test fxfix-move ecfx-test fxctl-test newfx-test inst-test inst-move voice-test power-test dev-test extmidi-test sounds-test lib-test multi-test tone-test elasti-test june-test quartet-test waves-test mfx-test mod-test live-test report-test notice-test same-test check host host-test move-check verb-test june-same june-same-long june-same-time june-same-move june-same-web june-same-cover june-same-teeth
sim:
	$(MAKE) TARGET=sim build/sim/fd-sim

test: sim build/devices/ping.so build/devices/notedelay.so build/devices/test/each.so
	@mkdir -p build/shots
	@fail=0; for t in tests/*.txt; do echo "== $$t"; case $$t in *keep2*|*projects2*) ;; *) rm -rf build/data;; esac; \
	    case $$t in *tone102*) mkdir -p build/data/presets/FM_TONE && cp tests/fixtures/fizz/*.fizzsnd build/data/presets/FM_TONE/;; esac; \
	    case $$t in *bend793c*) mkdir -p build/data/devices && cp build/devices/ping.so build/data/devices/;; esac; \
	    case $$t in *extmidi806*) mkdir -p build/data/devices && cp build/devices/notedelay.so build/data/devices/;; esac; \
	    case $$t in *each807*) mkdir -p build/data/devices && cp build/devices/test/each.so build/data/devices/;; esac; \
	    FD_DATA=build/data FD_SAMPLES=tests/lib/mine FD_CORELIB=tests/lib/core FD_COREKITS=tests/lib/kits FD_MULTILIB=tests/lib/sfz build/sim/fd-sim $$t build/shots || fail=1; done; exit $$fail

# the Move: the cross compiler from Schwung's own build image (debian bookworm, gcc-aarch64-linux-gnu), linked static
DOCKER_IMAGE ?= feverdream-move-build
move:
	docker build -q -t $(DOCKER_IMAGE) docker
	docker run --rm -v "$(abspath .)":/w -w /w $(DOCKER_IMAGE) \
	    make TARGET=move CC=aarch64-linux-gnu-gcc FD_COMMIT='$(FD_COMMIT)' FD_BETA='$(FD_BETA)' build/move/feverdream-host build/move/feverdream-heal

package: move
	FD_COMMIT='$(FD_COMMIT)' scripts/package.sh

$(B)/$(BIN): $(OBJ)
	$(CC) -o $@ $^ $(LIBS)

build/move/feverdream-heal: plat/move/heal.c | $(B)
	$(CC) -O2 -Wall -Wextra -std=gnu11 -static $< -o $@

$(B):
	mkdir -p $@
$(B)/%.o: %.c $(wildcard core/*.h) $(wildcard plat/net/*.h) core/cmd.def Makefile | $(B)
	$(CC) $(OPT) -std=gnu11 -Wall -Wextra -Icore -Iplat/net -Iplat/fm1 -c $< -o $@

# the version and the commit, in one small file made again only when the commit changes
$(B)/commit.txt: FORCE | $(B)
	@echo '$(FD_COMMIT) $(FD_BETA)' | cmp -s - $@ || echo '$(FD_COMMIT) $(FD_BETA)' > $@
$(B)/version.o: core/version.c core/core.h $(B)/commit.txt Makefile | $(B)
	$(CC) $(OPT) -std=gnu11 -Wall -Wextra -Icore -DFD_COMMIT='"$(FD_COMMIT)"' -DFD_BETA='"$(FD_BETA)"' -c $< -o $@
FORCE:

clean:
	rm -rf build dist

# ---- the page (web/): fd.wasm and the font from the core, then a server on this computer
web:
	FD_COMMIT='$(FD_COMMIT)' node web/build.mjs
serve: web
	node web/server.mjs

# the same, and to the local network over HTTPS on port 7731
serve-lan: web
	node web/server.mjs --lan

# the page's actions never name the hidden track by sel.t / sel.c unless marked so (web/selcheck.mjs, docs/M0-AUDIT.md 428)
sel-test:
	node web/selcheck.mjs

# the engine the page runs, tested through the calls the page makes: no browser, no sound
web-test: web build/devices/test/each.wasm
	node web/test.mjs
# two devices for the checks alone (tests/fixtures/each.c, docs/M0-AUDIT.md 807), as devices/build.sh builds one: for the page's engine, and for this machine
build/devices/test/each.wasm: tests/fixtures/each.c core/device.h
	@mkdir -p $(dir $@)
	emcc -O2 -std=gnu11 -Wall -Wextra --no-entry -sSTANDALONE_WASM=1 -sEXPORTED_FUNCTIONS=_fd_device,_malloc,_free -Wl,--export-table -Icore -o $@ $<
build/devices/test/each.so: tests/fixtures/each.c core/device.h
	@mkdir -p $(dir $@)
	$(CC) -O2 -std=gnu11 -Wall -Wextra -shared -fPIC -Icore -o $@ $< -lm

# ---- the safety net (docs/M0-AUDIT.md, M0b): the engine as the page runs it, built for this machine and played
# through the page's own calls. No browser, no sound card.
# the engine's files, one a line: the same list web/build.mjs builds fd.wasm from
ENGINE_SRC := $(shell cat core/engine.list)
# -ffp-contract=off: no fused multiply-adds, so the same arithmetic gives the same numbers however the compiler
# arranges the code round it. Without it a change that only moved code could shift a recorded render by a hair.
TOOL_CC = $(CC) -O2 -ffp-contract=off -std=gnu11 -Wall -Wextra -DFD_NO_FS -Icore -Itools

# The FM-1 control surface (core/fm1.c) as a host drives it: its views, lights and words against the engine
build/tools/fd-fm1test: tools/fm1test.c $(CORE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Icore -Itools -o $@ tools/fm1test.c $(CORE_SRC) -lm -lpthread -lz
fm1-test: build/tools/fd-fm1test
	./build/tools/fd-fm1test

# The FM-1 link (plat/fm1/fm1link.c) against a stand-in FM-1 on this computer: found, linked, played, dropped, back
build/tools/fd-fm1linktest: tools/fm1linktest.c plat/fm1/fm1link.c plat/fm1/fm1pipe.c plat/fm1/rfm_wire.c $(CORE_SRC) $(wildcard core/*.h) $(wildcard plat/fm1/*.h) core/cmd.def
	@mkdir -p build/tools
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Icore -Itools -o $@ tools/fm1linktest.c plat/fm1/fm1link.c plat/fm1/fm1pipe.c plat/fm1/rfm_wire.c $(CORE_SRC) -lm -lpthread
# The page's side of an FM-1 on its computer (web/js/fm1relay.js): stand-in MIDI ports, no browser
fm1-relay-test:
	node web/fm1relay-test.mjs

fm1-link-test: build/tools/fd-fm1linktest
	./build/tools/fd-fm1linktest 2>/dev/null

# The FM-1 control surface's wire layer (plat/fm1/rfm_wire.c, RemoteFM1 protocol 2): no engine, no sockets.
build/tools/fd-fm1wiretest: tools/fm1wiretest.c plat/fm1/rfm_wire.c plat/fm1/rfm_wire.h
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/fm1wiretest.c plat/fm1/rfm_wire.c
fm1-wire-test: build/tools/fd-fm1wiretest
	./build/tools/fd-fm1wiretest

build/tools/fd-golden: tools/golden.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h)
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/golden.c $(ENGINE_SRC) -lm
build/tools/fd-bench: tools/bench.c tools/scenes.h tools/evilhash.h $(ENGINE_SRC) $(wildcard core/*.h)
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/bench.c $(ENGINE_SRC) -lm

build/tools/fd-cmdtest: tools/cmdtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/cmdtest.c $(ENGINE_SRC) -lm
# the command layer: replay gives the same project, no command leans on hidden state, refusals change nothing
cmd-test: build/tools/fd-cmdtest
	@build/tools/fd-cmdtest
build/tools/fd-cliptest: tools/cliptest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/cliptest.c $(ENGINE_SRC) -lm
# the clip operations as they are: move, copy, paste, delete and the scene rows, with undo and redo (docs/CLIP-OPS-INVENTORY.md)
clip-test: build/tools/fd-cliptest
	@build/tools/fd-cliptest
build/tools/fd-clipfuzz: tools/clipfuzz.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/clipfuzz.c $(ENGINE_SRC) -lm
# the clip commands in random order from fixed seeds: the rules every step keeps (docs/REFACTOR-SPEC.md, phase 2, 2.6)
clip-fuzz: build/tools/fd-clipfuzz
	@build/tools/fd-clipfuzz
build/tools/fd-clockfuzz: tools/clockfuzz.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/clockfuzz.c $(ENGINE_SRC) -lm
# the clock against a simple reference, from fixed seeds: every note once a round, whatever is launched, looped, followed or stopped (812). 300 of them, four lots at once:
# two of its faults were found by one seed each, the 83rd and the 283rd. More: build/tools/fd-clockfuzz 1000 1
clock-fuzz: build/tools/fd-clockfuzz
	@d=$(CURDIR)/build/clockfuzz-$$$$; mkdir -p $$d; \
	for i in 1 76 151 226; do (build/tools/fd-clockfuzz 75 $$i > $$d/$$i.out 2>&1 || echo "$$i" >> $$d/failed) & done; wait; \
	cat $$d/1.out $$d/76.out $$d/151.out $$d/226.out; [ ! -e $$d/failed ]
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
build/tools/fd-junetest: tools/junetest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/junetest.c $(ENGINE_SRC) -lm
# JUNE, the six-voice DCO synth (docs/DEVICES-PLAN.md 5.1): its pitches, filter, envelope, chorus, the hand, how the
# six voices are given out, every preset, a step's lock, the project file
june-test: build/tools/fd-junetest
	@build/tools/fd-junetest
# JUNE against the JUNE it was (docs/M0-AUDIT.md 814): core/june.c may be made lighter only if that does not change its sound. The old one is kept
# (tools/june_old.c), and both live the same life of chance: every sample and every answer the same to the last bit. In one program JUNE is there six
# times: the old, the present and the present with its loops one by one (-DJU_PLAIN, as the browser has them), each with no fused multiply-adds
# (_s, as every tool here) and as the app itself is built (_f, where a difference of rounding is let through and only measured: --db)
#   make june-same                       in check: some seconds
#   make june-same-long                  as many lives as LIVES says, and how loud a fused build's difference is. SEED=, SONGS= as well
#   make june-same-time                  what a block costs, the old and the present in turns
#   make june-same-move                  build/move/fd-junesame, all of this for the Move (aarch64, static): copy it there and run it
#   make june-same-web                   the same check, and its times with ARGS=--time, as the browser's engine (WebAssembly, under node)
#   make june-same-cover                 the lines and branches of core/june.c the check in `check` has been through, and those it has not
#   make june-same-teeth                 the old one spoiled in one small place at a time: the check must find each (tests/june-teeth.mjs; ONLY=words of its name: that one)
# JUNE_SRC=path: another june.c than the present one. It is known by its text, so nothing has to be cleaned between two
JUNE_SRC ?= core/june.c
JUNE_FLAGS ?=
JUNE_FLAGS += $(if $(filter core/june.c,$(JUNE_SRC)),,-I$(dir $(JUNE_SRC)))
SEED ?= 814
LIVES ?= 9000
SONGS ?= 20
june_as = $(foreach n,E_JUNE ju_bind ju_held ju_preset ju_preset_n ju_preset_name,-D$(n)=$(n)_$(1))
JUNE_F = $(CC) $(OPT) -std=gnu11 -Wall -Wextra -DFD_NO_FS -Icore
define june_rules
$(1)/june/src.c: FORCE
	@mkdir -p $(1)/june
	@cmp -s $$(JUNE_SRC) $$@ || cp $$(JUNE_SRC) $$@
$(1)/june/old_s.o: tools/june_old.c core/june.h core/core.h core/device.h Makefile
	@mkdir -p $(1)/june
	$$(TOOL_CC) $$(call june_as,old_s) -c -o $$@ $$<
$(1)/june/old_f.o: tools/june_old.c core/june.h core/core.h core/device.h Makefile
	@mkdir -p $(1)/june
	$$(JUNE_F) $$(call june_as,old_f) -c -o $$@ $$<
$(1)/june/new_s.o: $(1)/june/src.c $$(wildcard core/*.h) Makefile
	$$(TOOL_CC) $$(JUNE_FLAGS) $$(call june_as,new_s) -c -o $$@ $$<
$(1)/june/plain_s.o: $(1)/june/src.c $$(wildcard core/*.h) Makefile
	$$(TOOL_CC) $$(JUNE_FLAGS) -DJU_PLAIN $$(call june_as,plain_s) -c -o $$@ $$<
$(1)/june/new_f.o: $(1)/june/src.c $$(wildcard core/*.h) Makefile
	$$(JUNE_F) $$(JUNE_FLAGS) $$(call june_as,new_f) -c -o $$@ $$<
$(1)/june/plain_f.o: $(1)/june/src.c $$(wildcard core/*.h) Makefile
	$$(JUNE_F) $$(JUNE_FLAGS) -DJU_PLAIN $$(call june_as,plain_f) -c -o $$@ $$<
$(1)/june/engine.o: $$(filter-out core/june.c,$$(ENGINE_SRC)) $$(wildcard core/*.h) core/cmd.def Makefile
	@mkdir -p $(1)/june
	$$(TOOL_CC) -r -nostdlib -o $$@ $$(filter-out core/june.c,$$(ENGINE_SRC))
$(1)/june/main.o: tools/junesame.c tools/scenes.h $$(wildcard core/*.h) core/cmd.def Makefile
	@mkdir -p $(1)/june
	$$(TOOL_CC) -c -o $$@ $$<
$(1)/fd-junesame: $$(foreach k,main old_s new_s plain_s old_f new_f plain_f engine,$(1)/june/$$(k).o)
	$$(CC) $(2) -o $$@ $$^ -lm
endef
$(eval $(call june_rules,build/tools,))
$(eval $(call june_rules,build/move,-static))
june-same: build/tools/fd-junesame
	@build/tools/fd-junesame
june-same-long: build/tools/fd-junesame
	@build/tools/fd-junesame $(SEED) --lives $(LIVES) --songs $(SONGS)
	@build/tools/fd-junesame $(SEED) --db --lives $(LIVES) --songs $(SONGS)
june-same-time: build/tools/fd-junesame
	@build/tools/fd-junesame --time $(ARGS)
june-same-move:
	docker build -q -t $(DOCKER_IMAGE) docker
	docker run --rm -v "$(abspath .)":/w -w /w $(DOCKER_IMAGE) make CC=aarch64-linux-gnu-gcc build/move/fd-junesame
JUNE_WEB = emcc -O2 -DFD_NO_FS -Icore -Itools
june-same-web:
	@mkdir -p build/web/june
	@for k in s f; do $(JUNE_WEB) $(call june_as,old_$$k) -c -o build/web/june/old_$$k.o tools/june_old.c && $(JUNE_WEB) $(call june_as,new_$$k) -c -o build/web/june/new_$$k.o $(JUNE_SRC) && \
	    $(JUNE_WEB) -DJU_PLAIN $(call june_as,plain_$$k) -c -o build/web/june/plain_$$k.o $(JUNE_SRC) || exit 1; done
	@$(JUNE_WEB) -sINITIAL_MEMORY=268435456 -sEXIT_RUNTIME=1 -sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0 -o build/web/june/junesame.js tools/junesame.c $(foreach k,old_s new_s plain_s old_f new_f plain_f,build/web/june/$(k).o) $(filter-out core/june.c,$(ENGINE_SRC)) -lm
	@node build/web/june/junesame.js $(ARGS)
june-same-cover: build/tools/fd-junesame
	@node tests/june-cover.mjs $(ARGS)
june-same-teeth: build/tools/fd-junesame
	@node tests/june-teeth.mjs
build/tools/fd-quartettest: tools/quartettest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/quartettest.c $(ENGINE_SRC) -lm
# QUARTET, four oscillators, semi-modular (docs/DEVICES-PLAN.md 5.2): its modes, filters, cables, presets, the project file
quartet-test: build/tools/fd-quartettest
	@build/tools/fd-quartettest
build/tools/fd-wavestest: tools/wavestest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/wavestest.c $(ENGINE_SRC) -lm
waves-test: build/tools/fd-wavestest
	@build/tools/fd-wavestest
# STRUM, six strings plucked and strummed (docs/DEVICES-PLAN.md 5.4): tuning, shapes, the strum row, notes in, the body
build/tools/fd-strumtest: tools/strumtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/strumtest.c $(ENGINE_SRC) -lm
strum-test: build/tools/fd-strumtest
	@build/tools/fd-strumtest
# BRACKISH, eight tanks of water (docs/M0-AUDIT.md 750 on): its values' words, its name, its pads, its pictures, and its sound against the approved mockup's (node)
build/tools/fd-brackishtest: tools/brackishtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/brackishtest.c $(ENGINE_SRC) -lm
# the same with its inner loops one by one, as the browser has them
build/tools/fd-brackishtest-plain: tools/brackishtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -DBK_PLAIN -o $@ tools/brackishtest.c $(ENGINE_SRC) -lm
brackish-test: build/tools/fd-brackishtest build/tools/fd-brackishtest-plain
	@node tests/brackish-tables.mjs --check
	@mkdir -p build/brackish && node tests/brackish-words.mjs > build/brackish/words.txt
	@node tests/brackish/ref.mjs throws build/brackish/throws.txt && node tests/brackish/ref.mjs hash build/brackish/hash.txt
	@node tests/brackish/ref.mjs cases build/brackish/cases > /dev/null
	@build/tools/fd-brackishtest --cases build/brackish/cases
	@build/tools/fd-brackishtest --export build/brackish/one.wav & build/tools/fd-brackishtest --export build/brackish/two.wav; wait; cmp build/brackish/one.wav build/brackish/two.wav && echo "ok   an export made twice is the same file"
	@node tests/brackish-check.mjs build/brackish/cases & a=$$!; build/tools/fd-brackishtest-plain --same build/brackish/cases & b=$$!; build/tools/fd-brackishtest build/brackish; c=$$?; wait $$a && wait $$b && exit $$c
build/tools/fd-badrectest: tools/badrectest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/badrectest.c $(ENGINE_SRC) -lm
# BAD RECEPTION (docs/M0-AUDIT.md 808): the approved mockup's choices one for one, its sound at most a hundredth off, any block size; its stations, their hits, NOTES and the project's file
badrec-test: build/tools/fd-badrectest
	@node tests/badrec-tables.mjs --check
	@mkdir -p build/badrec && node tests/badrec-words.mjs > build/badrec/words.txt && node tests/badrec/ref.mjs choices build/badrec && node tests/badrec/ref.mjs cases build/badrec
	@build/tools/fd-badrectest --cases build/badrec && node tests/badrec/ref.mjs compare build/badrec
	@build/tools/fd-badrectest --export build/badrec/one.wav & build/tools/fd-badrectest --export build/badrec/two.wav; wait; cmp build/badrec/one.wav build/badrec/two.wav && echo "ok   an export made twice is the same file"
	@build/tools/fd-badrectest build/badrec
build/tools/fd-eviltest: tools/eviltest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) $(wildcard core/third_party/sid/*.[ch]) tools/evilhash.h core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/eviltest.c $(ENGINE_SRC) -lm
# EVIL GENIUS (docs/DEVICES-PLAN.md 5.5): its chip in tune, PAL's frames, its own shapes, the bits, any block size, its presets
evil-test: build/tools/fd-eviltest
	@build/tools/fd-eviltest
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
	@d=$(CURDIR)/build/multitest-$$$$; mkdir -p $$d && build/tools/fd-multitest $$d tests/multi/tone660.flac     # (an absolute folder, as the Move's: docs/M0-AUDIT.md 485)
# The pitch bend (docs/M0-AUDIT.md 793 on): every instrument in tune when bent, smooth, back again, and the bend kept in a clip
build/tools/fd-bendtest: tools/bendtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(CC) -O2 -ffp-contract=off -std=gnu11 -Wall -Wextra -Icore -c core/multi.c -o build/tools/bend-multi-fs.o
	$(TOOL_CC) -o $@ tools/bendtest.c $(filter-out core/multi.c,$(ENGINE_SRC)) build/tools/bend-multi-fs.o -lm
bend-test: build/tools/fd-bendtest
	@d=$(CURDIR)/build/bendtest-$$$$; mkdir -p $$d && build/tools/fd-bendtest $$d
# The notes that bend and glide (docs/M0-AUDIT.md 809): the mock-up's own sums, every instrument, glides round and round, everything that can happen in the middle of one
build/tools/fd-shapetest: tools/shapetest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(CC) -O2 -ffp-contract=off -std=gnu11 -Wall -Wextra -Icore -c core/multi.c -o build/tools/shape-multi-fs.o
	$(TOOL_CC) -o $@ tools/shapetest.c $(filter-out core/multi.c,$(ENGINE_SRC)) build/tools/shape-multi-fs.o -lm
shape-test: build/tools/fd-shapetest
	@d=$(CURDIR)/build/shapetest-$$$$; mkdir -p $$d && node tools/shapemodel.mjs 2000 > $$d/model.txt || exit 1; \
	for p in "model loop" lands chance airs airchance dies1 dies2 dies3 dies4 rest; do (build/tools/fd-shapetest $$d $$p < $$d/model.txt > "$$d/$$p.out" 2>&1 || echo "$$p" >> $$d/failed) & done; wait; \
	cat $$d/*.out; [ ! -e $$d/failed ]
# What moves a value under a sounding note (docs/M0-AUDIT.md 811): lanes, the hand, pressure, modulators, on every value of every instrument, against its knob turned
build/tools/fd-valuetest: tools/valuetest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(CC) -O2 -ffp-contract=off -std=gnu11 -Wall -Wextra -Icore -c core/multi.c -o build/tools/value-multi-fs.o
	$(TOOL_CC) -o $@ tools/valuetest.c $(filter-out core/multi.c,$(ENGINE_SRC)) build/tools/value-multi-fs.o -lm
value-test: build/tools/fd-valuetest
	@d=$(CURDIR)/build/valuetest-$$$$; mkdir -p $$d; \
	for p in lanes press over notes pads places storm own; do mkdir -p $$d/$$p; (build/tools/fd-valuetest $$d/$$p $$p > $$d/$$p.out 2>&1 || echo "$$p" >> $$d/failed) & done; wait; \
	cat $$d/*.out; [ ! -e $$d/failed ]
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

build/tools/fd-mfxtest: tools/mfxtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/mfxtest.c $(ENGINE_SRC) -lm

mfx-test: build/tools/fd-mfxtest
	@build/tools/fd-mfxtest
build/tools/fd-cleantest: tools/cleantest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/cleantest.c $(ENGINE_SRC) -lm

clean-test: build/tools/fd-cleantest
	@build/tools/fd-cleantest
build/tools/fd-heldtest: tools/heldtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/heldtest.c $(ENGINE_SRC) -lm

held-test: build/tools/fd-heldtest
	@build/tools/fd-heldtest
# every picture moves with its value (docs/DEVICES-PLAN.md 7.2)
build/tools/fd-livetest: tools/livetest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/livetest.c $(ENGINE_SRC) -lm

live-test: build/tools/fd-livetest
	@build/tools/fd-livetest
# SAVE REPORT on the Move (docs/DEVICES-PLAN.md 8): the settings' rows said, and the file written read back as one JSON
# with the build's version and commit, the project whole and the log's place
report-test: sim
	@mkdir -p build/report-data/reports build/shots && rm -f build/report-data/reports/REPORT-*.json build/report-data/project.json*
	@FD_DATA=build/report-data build/sim/fd-sim tests/report8.txt build/shots
	@python3 tools/notices.py --report build/report-data/reports '$(FD_COMMIT)'
# the same input gives the same output: each instrument, the first thing a process plays and the same after a new project
build/tools/fd-sametest: tools/sametest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/sametest.c $(ENGINE_SRC) -lm
same-test: build/tools/fd-sametest
	@build/tools/fd-sametest
# the licence on every file of the project's own, the notices, the content licence, and what the package carries
notice-test:
	@python3 tools/notices.py
build/tools/fd-modtest: tools/modtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/modtest.c $(ENGINE_SRC) -lm

mod-test: build/tools/fd-modtest
	@build/tools/fd-modtest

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

# the basics: UTILITY, WIDTH, SCOPE, SPECTRUM, each run alone on waves (docs/DEVICES-PLAN.md 10)
build/tools/fd-basicstest: tools/basicstest.c $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/basicstest.c $(ENGINE_SRC) -lm
basics-test: build/tools/fd-basicstest
	@build/tools/fd-basicstest

# the effects' faults a review found, and their mending: each effect run alone on waves (docs/M0-AUDIT.md 172)
build/tools/fd-fxfixtest: tools/fxfixtest.c $(ENGINE_SRC) $(wildcard core/*.h) $(wildcard core/third_party/elasticat/*.[ch]) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/fxfixtest.c $(ENGINE_SRC) -lm
fxfix-test: build/tools/fd-fxfixtest
	@build/tools/fd-fxfixtest
# the Elasticat effects' controls added after the review of the effects (docs/mockups/fx/NOTES.md), measured, and an
# old project's effects read back to sound as they did
build/tools/fd-ecfxtest: tools/ecfxtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) $(wildcard core/third_party/elasticat/*.[ch]) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/ecfxtest.c $(ENGINE_SRC) -lm
ecfx-test: build/tools/fd-ecfxtest
	@build/tools/fd-ecfxtest
# REVERB's rooms (docs/M0-AUDIT.md 780): how long, how even, how wide and how loud they are, what is heard as a knob is swept, and an old project's reverb as it was
build/tools/fd-verbtest: tools/verbtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/verbtest.c $(ENGINE_SRC) -lm
verb-test: build/tools/fd-verbtest
	@build/tools/fd-verbtest
# the engine's own effects' controls added after the review of the effects (docs/mockups/fx/NOTES.md), and the Elasticat
# ones' second round, measured; an old project's read back and played against the code that played it. With "cost": what they cost
build/tools/fd-fxctltest: tools/fxctltest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) $(wildcard core/third_party/elasticat/*.[ch]) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/fxctltest.c $(ENGINE_SRC) -lm
fxctl-test: build/tools/fd-fxctltest
	@build/tools/fd-fxctltest
# the four new effects (docs/mockups/fx/NOTES.md, New effects): GATE, STUTTER, RESONATOR, PITCH, measured, and what each costs
build/tools/fd-newfxtest: tools/newfxtest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/newfxtest.c $(ENGINE_SRC) -lm
newfx-test: build/tools/fd-newfxtest
	@build/tools/fd-newfxtest
# the instruments' faults a review found (docs/M0-AUDIT.md 173): the sampler's reading, the string's tuning, the drum
# synth's edges and its pad struck again, FM's stray tones, STRUM's level
build/tools/fd-insttest: tools/insttest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/insttest.c $(ENGINE_SRC) -lm
inst-test: build/tools/fd-insttest
	@build/tools/fd-insttest
# can FM TONE play FM's five sounds the same? each converted to the nearest FM TONE sound, both measured (not in check)
build/tools/fd-fmtonetest: tools/fmtonetest.c $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/fmtonetest.c $(ENGINE_SRC) -lm
fmtone-test: build/tools/fd-fmtonetest
	@build/tools/fd-fmtonetest
build/move/fd-insttest: tools/insttest.c tools/scenes.h $(ENGINE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/move
	$(TOOL_CC) -static -o $@ tools/insttest.c $(ENGINE_SRC) -lm
inst-move:
	docker build -q -t $(DOCKER_IMAGE) docker
	docker run --rm -v "$(abspath .)":/w -w /w $(DOCKER_IMAGE) make CC=aarch64-linux-gnu-gcc build/move/fd-insttest
# the same for the Move (aarch64, static): copy build/move/fd-fxfixtest to the unit and run it there; it makes no sound
build/move/fd-fxfixtest: tools/fxfixtest.c $(ENGINE_SRC) $(wildcard core/*.h) $(wildcard core/third_party/elasticat/*.[ch]) core/cmd.def
	@mkdir -p build/move
	$(TOOL_CC) -static -o $@ tools/fxfixtest.c $(ENGINE_SRC) -lm
fxfix-move:
	docker build -q -t $(DOCKER_IMAGE) docker
	docker run --rm -v "$(abspath .)":/w -w /w $(DOCKER_IMAGE) make CC=aarch64-linux-gnu-gcc build/move/fd-fxfixtest

# the Move host's voice, against a stand-in for Schwung's speech program (docs/M0-AUDIT.md 34)
build/tools/fd-faketts: tools/faketts.c plat/move/tts_shm.h
	@mkdir -p build/tools
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Iplat/move -o $@ tools/faketts.c
build/tools/fd-voicetest: tools/voicetest.c plat/move/voice.c plat/move/voice.h plat/move/tts_shm.h
	@mkdir -p build/tools
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Iplat/move -o $@ tools/voicetest.c plat/move/voice.c
voice-test: build/tools/fd-voicetest build/tools/fd-faketts
	@build/tools/fd-voicetest build/tools/fd-faketts

# how long the sound is kept waiting (docs/M0-AUDIT.md 159): the app as the Move runs it, with its threads; the Move's
# own heavy commands, and a page's pictures of the devices
build/sim/fd-locktest: tools/locktest.c sim
	$(CC) $(OPT) -std=gnu11 -Wall -Wextra -Icore -Iplat/net -o $@ tools/locktest.c $(filter-out build/sim/plat_sim.o,$(OBJ)) $(LIBS)
lock-test: build/sim/fd-locktest
	@mkdir -p build/lockdata
	@FD_SAMPLES=tests/lib/mine FD_CORELIB=tests/lib/core FD_COREKITS=tests/lib/kits FD_MULTILIB=tests/lib/sfz build/sim/fd-locktest build/lockdata

# the projects kept on the Move, as a page changes them (docs/M0-AUDIT.md 606): the app with its disk, its threads and its server
build/sim/fd-apphost: tools/apphost.c plat/net/net.c plat/net/serve.c plat/net/net.h plat/net/serve.h sim
	$(CC) $(OPT) -std=gnu11 -Wall -Wextra -Icore -Iplat/net -o $@ tools/apphost.c plat/net/net.c plat/net/serve.c $(filter-out build/sim/plat_sim.o,$(OBJ)) $(LIBS)
app-test: build/sim/fd-apphost web
	@node web/app-test.mjs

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
build/move/fd-bench: tools/bench.c tools/scenes.h tools/evilhash.h $(ENGINE_SRC) $(wildcard core/*.h)
	@mkdir -p build/move
	$(TOOL_CC) -static -o $@ tools/bench.c $(ENGINE_SRC) -lm
bench-move:
	docker build -q -t $(DOCKER_IMAGE) docker
	docker run --rm -v "$(abspath .)":/w -w /w $(DOCKER_IMAGE) make CC=aarch64-linux-gnu-gcc build/move/fd-bench

# ---- the engine behind a socket (docs/M0-AUDIT.md 5.9, M2a): the same engine, headless, with the server the Move uses
HOST_SRC := tools/host.c plat/net/net.c plat/net/serve.c core/cross.c core/sounds.c core/load.c core/listen.c core/version.c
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
	node web/move-check.mjs; s=$$?; scripts/deploy.sh --status || true; exit $$s

# an example of a device made outside the engine, as a library for this machine (devices/README.md)
build/devices/wobble.so build/devices/ping.so build/devices/notedelay.so: core/device.h $(wildcard devices/*/*.c)
	@mkdir -p build/devices
	$(CC) -O2 -std=gnu11 -Wall -Wextra -shared -fPIC -Icore -o $@ devices/$(basename $(notdir $@))/$(basename $(notdir $@)).c -lm
# .. and one in C++ (devices/build.sh says how it is built: no exceptions, no RTTI, no C++ library)
build/devices/modal.so: core/device.h devices/build.sh $(wildcard devices/modal/*.cpp)
	@devices/build.sh modal >/dev/null
build/devices/all: build/devices/wobble.so build/devices/ping.so build/devices/notedelay.so build/devices/modal.so
	@touch $@
build/tools/fd-devtest: tools/devtest.c tools/scenes.h $(ENGINE_SRC) core/load.c $(wildcard core/*.h) core/cmd.def build/devices/all
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/devtest.c $(ENGINE_SRC) core/load.c -lm
# a project checked without the Move or the page: what the engine leaves out or changes reading it, and the devices
# it names that are not loaded (tools/check.c). Exits 1 when anything was
build/tools/fd-check: tools/check.c $(ENGINE_SRC) core/load.c $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/check.c $(ENGINE_SRC) core/load.c -lm
check-test: build/tools/fd-check build/devices/all sim
	@sh tests/check-test.sh
# devices with state of their own: moved, doubled, taken out, memory from another thread (docs/M0-AUDIT.md 22)
dev-test: build/tools/fd-devtest
	@build/tools/fd-devtest
# MIDI effects made outside the engine (docs/M0-AUDIT.md 806)
build/tools/fd-miditest: tools/miditest.c tools/scenes.h $(ENGINE_SRC) core/load.c $(wildcard core/*.h) core/cmd.def build/devices/all build/devices/test/each.so
	@mkdir -p build/tools
	$(TOOL_CC) -o $@ tools/miditest.c $(ENGINE_SRC) core/load.c -lm
extmidi-test: build/tools/fd-miditest
	@build/tools/fd-miditest
# a project's sounds: pointed at, stored, missing, found, cleaned, exported (docs/M0-AUDIT.md 21)
sounds-test: web build/tools/fd-host
	node web/sounds-test.mjs
# the person's own presets and kits on a host's disk (docs/M0-AUDIT.md 44): the whole core, with files, and no surface
build/tools/fd-libtest: tools/libtest.c $(CORE_SRC) $(wildcard core/*.h) core/cmd.def
	@mkdir -p build/tools
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Icore -Itools -o $@ tools/libtest.c $(CORE_SRC) -lm -lpthread
lib-test: build/tools/fd-libtest
	@FD_SAMPLES=tests/lib/mine FD_CORELIB=tests/lib/core FD_COREKITS=tests/lib/kits build/tools/fd-libtest
# main.js is its parts joined, and not something edited by itself (docs/M0-AUDIT.md 599)
main-check:
	@node web/build.mjs --check
# a variable of the page is changed by the part that declares it, or no more than the baseline allows (web/partcheck.mjs, docs/M0-AUDIT.md 601)
part-check:
	@node web/partcheck-test.mjs
	@node web/partcheck.mjs
check: main-check part-check test web-test sel-test golden cmd-test clip-test clip-fuzz clock-fuzz seq-test audio-test smp-test multi-test tone-test elasti-test june-test june-same quartet-test waves-test strum-test brackish-test badrec-test evil-test bend-test shape-test value-test lay-test rec-test route-test mfx-test clean-test held-test live-test report-test notice-test same-test mod-test res-test lofi-test basics-test fxfix-test ecfx-test fxctl-test newfx-test inst-test voice-test power-test lock-test dev-test extmidi-test host-test app-test sounds-test lib-test griii-maps-test fm1-wire-test fm1-test fm1-link-test fm1-relay-test check-test verb-test
