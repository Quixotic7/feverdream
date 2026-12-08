#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# Builds the loading test (docs/M0-AUDIT.md 24) for this machine into build/loadspike.
#   tools/loadspike/build.sh [WASM3_SOURCE_DIR]
# With the folder of wasm3's source (github.com/wasm3/wasm3, its source/ folder; it is not kept in this repository)
# the test can also run a WebAssembly module. emcc makes the module if it is on the path.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-$HERE/../../build/loadspike}"
CC="${CC:-cc}"
mkdir -p "$OUT"
M3=()
DEF=(-DBUILT_IN)
if [[ -n "${1:-}" ]]; then
    for f in "$1"/m3_*.c; do case "$f" in *m3_api_*) ;; *) M3+=("$f") ;; esac; done
    DEF+=(-DWITH_WASM3 "-I$1")
fi
"$CC" -O2 -std=gnu11 -w ${LDSTATIC:-} "${DEF[@]}" -o "$OUT/loadtest${SUFFIX:-}" "$HERE/loadtest.c" "$HERE/devs.c" ${M3[@]+"${M3[@]}"} -lm ${LDDL:-}
"$CC" -O2 -std=gnu11 -Wall -shared -fPIC -o "$OUT/devs${SUFFIX:-}.so" "$HERE/devs.c" -lm
if command -v emcc >/dev/null; then
    emcc -O2 --no-entry -sSTANDALONE_WASM=1 -sINITIAL_MEMORY=4194304 -o "$OUT/devs.wasm" "$HERE/devs.c" "$HERE/wasm_shim.c"
fi
ls -l "$OUT"
