#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# Builds a device made outside the engine (devices/README.md).
#   devices/build.sh NAME          devices/NAME/NAME.c (or NAME.cpp) into build/devices/NAME.so, for this computer
#   devices/build.sh NAME move     .. and into build/devices/move/NAME.so, for the Move (needs Docker and the image
#                                  `make move` builds)
#   devices/build.sh NAME wasm     .. and into build/devices/wasm/NAME.wasm, for the page's own engine (needs emcc)
# A device needs only core/device.h and the C maths library.
#
# A .cpp device is C++17 with no exceptions and no RTTI, and it is linked by the C compiler's driver, with no C++
# library: a call into the C++ runtime (new, delete, a static with a constructor, a pure virtual, std:: anything that
# allocates) is an unresolved symbol here and the build fails, which is what is meant. fd_device is extern "C" (device.h).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NAME="${1:?which device? devices/build.sh NAME [move|wasm]}"
if [[ -f "$ROOT/devices/$NAME/$NAME.cpp" ]]; then
    REL="devices/$NAME/$NAME.cpp"
    LANG_FLAGS=(-x c++ -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-asynchronous-unwind-tables)
else
    REL="devices/$NAME/$NAME.c"
    LANG_FLAGS=(-std=gnu11)
fi
SRC="$ROOT/$REL"
[[ -f "$SRC" ]] || { echo "ERROR: no $ROOT/devices/$NAME/$NAME.c or .cpp" >&2; exit 1; }
# the shared library must not lean on anything the engine does not give: every symbol resolved now, not when loaded
case "$(uname -s)" in Darwin) UNDEF=() ;; *) UNDEF=(-Wl,--no-undefined) ;; esac      # (macOS's linker refuses one already)
mkdir -p "$ROOT/build/devices"
cc -O2 "${LANG_FLAGS[@]}" -Wall -Wextra -shared -fPIC ${UNDEF[@]+"${UNDEF[@]}"} -I"$ROOT/core" -o "$ROOT/build/devices/$NAME.so" "$SRC" -lm
echo "built build/devices/$NAME.so"
if [[ "${2:-}" == move ]]; then
    mkdir -p "$ROOT/build/devices/move"
    # (C++ needs the image's g++ front end: the Dockerfile installs g++-aarch64-linux-gnu; the link is still the C driver's)
    docker run --rm -v "$ROOT":/w -w /w "${FD_MOVE_IMAGE:-feverdream-move-build}" \
        aarch64-linux-gnu-gcc -O2 "${LANG_FLAGS[@]}" -Wall -Wextra -shared -fPIC -Wl,--no-undefined -Icore -o "build/devices/move/$NAME.so" "$REL" -lm
    echo "built build/devices/move/$NAME.so: copy it to /data/UserData/feverdream/devices/ on the Move"
fi
if [[ "${2:-}" == wasm ]]; then
    mkdir -p "$ROOT/build/devices/wasm"
    # (-nostdlib++: no C++ library linked in, as above; a module that needs one takes it from outside and is refused)
    emcc -O2 "${LANG_FLAGS[@]}" $([[ "$REL" == *.cpp ]] && echo -nostdlib++) --no-entry -sSTANDALONE_WASM=1 -sEXPORTED_FUNCTIONS=_fd_device,_malloc,_free -Wl,--export-table -I"$ROOT/core" \
        -o "$ROOT/build/devices/wasm/$NAME.wasm" "$SRC"
    echo "built build/devices/wasm/$NAME.wasm: in the page, FILE > LOAD A DEVICE"
fi
