#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# Builds a device made outside the engine (devices/README.md).
#   devices/build.sh NAME          devices/NAME/NAME.c into build/devices/NAME.so, for this computer
#   devices/build.sh NAME move     .. and into build/devices/move/NAME.so, for the Move (needs Docker and the image
#                                  `make move` builds)
#   devices/build.sh NAME wasm     .. and into build/devices/wasm/NAME.wasm, for the page's own engine (needs emcc)
# A device needs only core/device.h and the C maths library.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NAME="${1:?which device? devices/build.sh NAME [move|wasm]}"
SRC="$ROOT/devices/$NAME/$NAME.c"
[[ -f "$SRC" ]] || { echo "ERROR: no $SRC" >&2; exit 1; }
mkdir -p "$ROOT/build/devices"
cc -O2 -std=gnu11 -Wall -Wextra -shared -fPIC -I"$ROOT/core" -o "$ROOT/build/devices/$NAME.so" "$SRC" -lm
echo "built build/devices/$NAME.so"
if [[ "${2:-}" == move ]]; then
    mkdir -p "$ROOT/build/devices/move"
    docker run --rm -v "$ROOT":/w -w /w feverdream-move-build \
        aarch64-linux-gnu-gcc -O2 -std=gnu11 -Wall -Wextra -shared -fPIC -Icore -o "build/devices/move/$NAME.so" "devices/$NAME/$NAME.c" -lm
    echo "built build/devices/move/$NAME.so: copy it to /data/UserData/feverdream/devices/ on the Move"
fi
if [[ "${2:-}" == wasm ]]; then
    mkdir -p "$ROOT/build/devices/wasm"
    emcc -O2 --no-entry -sSTANDALONE_WASM=1 -sEXPORTED_FUNCTIONS=_fd_device,_malloc,_free -Wl,--export-table -I"$ROOT/core" \
        -o "$ROOT/build/devices/wasm/$NAME.wasm" "$SRC"
    echo "built build/devices/wasm/$NAME.wasm: in the page, FILE > LOAD A DEVICE"
fi
