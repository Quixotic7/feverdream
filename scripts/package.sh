#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# dist/feverdream-module.tar.gz: one feverdream/ folder, as Schwung Manager expects (schwung docs/MODULES.md).
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$DIR"
for f in build/move/feverdream-host build/move/feverdream-heal; do
    [[ -x "$f" ]] || { echo "ERROR: $f is missing: run make move" >&2; exit 1; }
done
rm -rf dist/feverdream
mkdir -p dist/feverdream
cp module/module.json module/standalone build/move/feverdream-host build/move/feverdream-heal dist/feverdream/
# the licence, the notices of the parts from elsewhere, the sounds' own terms, and where the source is
# (docs/DEVICES-PLAN.md 8)
cp LICENSE THIRD_PARTY_LICENSES.md CONTENT-LICENSE.md dist/feverdream/
COMMIT="${FD_COMMIT:-$(git rev-parse --short=7 HEAD 2>/dev/null || echo unknown)}"
VERSION="$(sed -n 's/^#define FD_VERSION "\(.*\)"/\1/p' core/core.h)"
TAG="$(git tag --points-at HEAD 2>/dev/null | grep '^beta-' | head -1 || true)"
{
    echo "# Feverdream $VERSION"
    echo
    echo "Built from commit ${COMMIT}${TAG:+ (tag $TAG)}. Its source is the repository"
    echo "https://github.com/Quixotic7/feverdream at ${TAG:-that commit}, under the Mozilla Public License 2.0 (LICENSE)."
    echo "The parts from elsewhere and their licences are in THIRD_PARTY_LICENSES.md; the sounds' and presets' terms"
    echo "are in CONTENT-LICENSE.md."
} > dist/feverdream/SOURCE.md
chmod 755 dist/feverdream/{standalone,feverdream-host,feverdream-heal}
# the picture shown at launch (tools/intro.py makes it from a sheet of frames)
[[ -f module/intro.fdl ]] && cp module/intro.fdl dist/feverdream/ || true
# the page the host serves: its files, and the engine as WebAssembly for the page's own WAV export, if it was built
mkdir -p dist/feverdream/web/js
cp web/index.html dist/feverdream/web/
cp web/js/*.js dist/feverdream/web/js/
# the page says what it is from web/js/version.js, which make web writes: it must be this build's
if ! grep -q "COMMIT = \"$COMMIT\"" web/js/version.js 2>/dev/null; then
    echo "ERROR: web/js/version.js is not of commit $COMMIT: run make web" >&2; exit 1
fi
[[ -f web/fd.wasm ]] && cp web/fd.wasm dist/feverdream/web/ || true
# devices from outside as WebAssembly, for that same engine of the page's own
[[ -d web/devices ]] && cp -R web/devices dist/feverdream/web/ || true
# FEVER DREAM's visualizer, the owner's file as it is (docs/M0-AUDIT.md 165)
[[ -d web/fever ]] && cp -R web/fever dist/feverdream/web/ || true
# LIGHTHOUSE's films (docs/M0-AUDIT.md 169): the page's, and the Move's own small copy of each
[[ -d web/film ]] && cp -R web/film dist/feverdream/web/ || true
# ZOETROPE's loops (170): the page's film of them, and the Move's own small copy
[[ -d web/loops ]] && cp -R web/loops dist/feverdream/web/ || true
# COPYFILE_DISABLE: no macOS ._ files in the archive
COPYFILE_DISABLE=1 tar -C dist -czf dist/feverdream-module.tar.gz feverdream
ls -l dist/feverdream-module.tar.gz
