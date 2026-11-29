# Feverdream for Ableton Move: a standalone Schwung tool.
#
#   make sim        build/sim/fd-sim, the headless simulator for this machine
#   make test       every script in tests/ through the simulator (pictures into build/shots)
#   make move       build/move/feverdream-host and feverdream-heal for the Move (aarch64, in Docker)
#   make package    dist/feverdream-module.tar.gz, what Schwung Manager installs
TARGET ?= sim
B := build/$(TARGET)
CC ?= cc
OPT ?= -O2 -g

CORE_SRC := $(wildcard core/*.c)
PLAT_SRC := $(if $(filter move,$(TARGET)),plat/move/plat_move.c,plat/sim/plat_sim.c)
BIN := $(if $(filter move,$(TARGET)),feverdream-host,fd-sim)
LIBS := -lm -lpthread $(if $(filter move,$(TARGET)),-lrt -static,)
OBJ := $(addprefix $(B)/,$(notdir $(CORE_SRC:.c=.o) $(PLAT_SRC:.c=.o)))
vpath %.c core plat/move plat/sim

.PHONY: sim test move package clean web serve serve-lan web-test
sim:
	$(MAKE) TARGET=sim build/sim/fd-sim

test: sim
	@mkdir -p build/shots
	@fail=0; for t in tests/*.txt; do echo "== $$t"; case $$t in *keep2*) ;; *) rm -rf build/data;; esac; \
	    FD_DATA=build/data build/sim/fd-sim $$t build/shots || fail=1; done; exit $$fail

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
$(B)/%.o: %.c $(wildcard core/*.h) Makefile | $(B)
	$(CC) $(OPT) -std=gnu11 -Wall -Wextra -Icore -c $< -o $@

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
