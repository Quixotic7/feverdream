#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# dist/feverdream-module.tar.gz: one feverdream/ folder, as Schwung Manager expects (schwung docs/MODULES.md).
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$DIR"
for f in build/move/feverdream-host build/move/feverdream-heal; do
    [[ -x "$f" ]] || { echo "ERROR: $f is missing: run make move" >&2; exit 1; }
done
rm -rf dist/feverdream
mkdir -p dist/feverdream
cp module/module.json module/standalone build/move/feverdream-host build/move/feverdream-heal THIRD_PARTY_LICENSES.md dist/feverdream/
chmod 755 dist/feverdream/{standalone,feverdream-host,feverdream-heal}
# the picture shown at launch (tools/intro.py makes it from a sheet of frames)
[[ -f module/intro.fdl ]] && cp module/intro.fdl dist/feverdream/ || true
# the page the host serves: its files, and the engine as WebAssembly for the page's own WAV export, if it was built
mkdir -p dist/feverdream/web/js
cp web/index.html dist/feverdream/web/
cp web/js/*.js dist/feverdream/web/js/
[[ -f web/fd.wasm ]] && cp web/fd.wasm dist/feverdream/web/ || true
# devices from outside as WebAssembly, for that same engine of the page's own
[[ -d web/devices ]] && cp -R web/devices dist/feverdream/web/ || true
# COPYFILE_DISABLE: no macOS ._ files in the archive
COPYFILE_DISABLE=1 tar -C dist -czf dist/feverdream-module.tar.gz feverdream
ls -l dist/feverdream-module.tar.gz
