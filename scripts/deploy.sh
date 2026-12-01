#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# The built module onto the Move (ableton@move.local, or $MOVE): a running Feverdream is stopped first (Move comes
# back), every file goes up under a temporary name and is moved into place (never written over a file in use).
#   scripts/deploy.sh            copy only
#   scripts/deploy.sh --launch   .. and start it (Move's own software stops until you leave it)
#   scripts/deploy.sh --test [PERCENT]   .. started with the test hook on (scripts/unit.sh). A test is SILENT unless
#                                PERCENT (1..100) of the output is asked for: the speaker is loud; keep it at 10 or less
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${MOVE:-ableton@move.local}"
DEST=/data/UserData/schwung/modules/tools/feverdream
SSH="ssh -o BatchMode=yes -o ConnectTimeout=8 -o LogLevel=ERROR"
[[ -x "$DIR/dist/feverdream/feverdream-host" ]] || { echo "ERROR: run make package first" >&2; exit 1; }
# Starting Feverdream takes the Move's surface and sound. If another standalone tool has them (its process holds the
# SPI device), starting ours on top of it disturbs whoever is playing it: refuse, unless told to go ahead.
if [[ "${1:-}" == --launch || "${1:-}" == --test ]] && [[ "${FD_FORCE:-}" != 1 ]]; then
    BUSY="$($SSH "$HOST" 'for p in /proc/[0-9]*; do if ls -l $p/fd 2>/dev/null | grep -q ablspi; then cat $p/comm; fi; done 2>/dev/null | sort -u | grep -- "-host$" | grep -v "^feverdream-host$" | tr "\n" " "' || true)"
    if [[ -n "${BUSY// /}" ]]; then
        echo "ERROR: another standalone tool is running on the Move: $BUSY" >&2
        echo "       Leave it first (or run with FD_FORCE=1 to start Feverdream anyway). Nothing was copied or started." >&2
        exit 1
    fi
fi
$SSH "$HOST" 'P=$(pidof feverdream-host); if [ -n "$P" ]; then kill -TERM $P; n=0; while [ $n -lt 40 ] && pidof feverdream-host >/dev/null; do sleep 0.25; n=$((n+1)); done; sleep 8; echo "deploy: stopped the running one"; fi; mkdir -p '"$DEST"
for f in feverdream-host feverdream-heal standalone module.json THIRD_PARTY_LICENSES.md intro.fdl; do
    [[ -f "$DIR/dist/feverdream/$f" ]] || continue
    scp -q -o BatchMode=yes -o LogLevel=ERROR "$DIR/dist/feverdream/$f" "$HOST:$DEST/.$f.new"
    $SSH "$HOST" "mv '$DEST/.$f.new' '$DEST/$f'"
done
# the page: the whole folder as one archive, unpacked beside the old one and moved into place
COPYFILE_DISABLE=1 tar -C "$DIR/dist/feverdream" -czf - web | $SSH "$HOST" "rm -rf '$DEST/.web.new' && mkdir -p '$DEST/.web.new' && tar -xzf - -C '$DEST/.web.new' && rm -rf '$DEST/web' && mv '$DEST/.web.new/web' '$DEST/web' && rmdir '$DEST/.web.new'"
$SSH "$HOST" "chmod 755 $DEST/feverdream-host $DEST/feverdream-heal $DEST/standalone; rm -f /dev/shm/fd-test"
echo "deploy: copied to $HOST:$DEST"
MODE="${1:-}"
VOL="${2:-0}"
[[ "$VOL" =~ ^[0-9]+$ ]] || { echo "ERROR: the test volume is a percent, 0..100" >&2; exit 1; }
[[ "$MODE" == --test ]] && $SSH "$HOST" "echo $VOL >/dev/shm/fd-test"
if [[ "$MODE" == --test || "$MODE" == --launch ]]; then
    $SSH "$HOST" "/data/UserData/schwung/launch-standalone.sh $DEST/standalone; sleep 9; cat /data/UserData/schwung/feverdream-host.log; pidof feverdream-host >/dev/null && echo 'deploy: running' || echo 'deploy: NOT running'"
fi
