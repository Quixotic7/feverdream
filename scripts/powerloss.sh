#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# Does a project survive the power going? (docs/M0-AUDIT.md 32). On this computer, with the simulator, which saves
# through the same code as the Move (core/store.c):
#   1. the project's file cut short, as a write the power interrupted would leave it: the one kept from the save
#      before must open instead
#   2. the file gone altogether: the same
#   3. both spoiled: a new project, not a crash
#   4. the program killed outright at forty moments while it edits and saves: afterwards the file, or the one kept
#      before it, must be a whole project every time
# What this cannot show is a real loss of power on the Move's own storage: that a file made to reach the disk is
# there afterwards is the system's promise, and is taken on trust.
set -u
DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$DIR"
SIM=build/sim/fd-sim
D=build/powerloss
P="$D/projects/default"
FAILED=0
[[ -x "$SIM" ]] || { echo "ERROR: run make sim first" >&2; exit 1; }
ok() { if [[ "$2" == 0 ]]; then echo "ok   $1  $3"; else echo "FAIL $1  $3"; FAILED=$((FAILED + 1)); fi; }
clean() { mkdir -p "$P" build/shots; rm -f "$P/project.json" "$P/project.json.bak" "$P/project.json.tmp" "$D/project.json" "$P"/project.json.unread* "$P"/project.json.format*; }
whole() { node -e 'const fs=require("fs");let n=0;for(const f of process.argv.slice(1)){try{const j=JSON.parse(fs.readFileSync(f,"latin1"));if(j.tracks&&j.tracks.length===8)n++}catch{}}process.exit(n?0:1)' "$@"; }
size() { wc -c < "$1" | tr -d ' '; }

clean
FD_DATA="$D" "$SIM" tests/keep.txt build/shots > /dev/null 2>&1          # a project, saved
FD_DATA="$D" "$SIM" tests/keep2.txt build/shots > /dev/null 2>&1; A=$?    # opened, found as it was left, changed, saved again
[[ -f "$P/project.json" && -f "$P/project.json.bak" ]]; B=$?
ok "a save keeps the file that was there before it" $((A + B)) "project.json $(size "$P/project.json") bytes, project.json.bak $(size "$P/project.json.bak") bytes"

head -c 700 "$P/project.json" > "$P/cut" && mv "$P/cut" "$P/project.json"   # the newest file, cut short
FD_DATA="$D" "$SIM" tests/keep2.txt build/shots > /dev/null 2>&1; A=$?
ok "a project file cut short: the one from the save before opens, as it was left then" $A "the checks of tests/keep2.txt passed on what opened"
whole "$P/project.json"; A=$?
ok "and the next save puts a whole file in its place" $A "project.json is $(size "$P/project.json") bytes and reads as a project"
[[ -f "$P/project.json.unread1" && "$(size "$P/project.json.unread1")" == 700 ]]; A=$?
ok "the file that would not open is kept beside it, as it was (docs/M0-AUDIT.md 596)" $A "project.json.unread1 $(size "$P/project.json.unread1" 2>/dev/null) bytes"

printf '{"feverdream": 7, "name": "MADE BY A LATER ONE"}' > "$P/project.json"      # a project of a version this one does not know
FD_DATA="$D" "$SIM" tests/keep2.txt build/shots > /dev/null 2>&1
grep -q "MADE BY A LATER ONE" "$P/project.json.unread2"; A=$?
whole "$P/project.json"; B=$?
ok "a project made by a later version is not written over: it is kept beside the one saved" $((A + B)) ""

sed 's/"feverdream":6/"feverdream":5/' "$P/project.json" > "$P/five" && mv "$P/five" "$P/project.json"      # a project of the format before
FD_DATA="$D" "$SIM" tests/keep2.txt build/shots > /dev/null 2>&1; FD_DATA="$D" "$SIM" tests/keep2.txt build/shots > /dev/null 2>&1
grep -q '"feverdream":5' "$P/project.json.format5" && grep -q '"feverdream":6' "$P/project.json"; A=$?
ok "a project an earlier version made: its file is kept as it was, however often it is saved after (599)" $A ""

rm -f "$P/project.json"
FD_DATA="$D" "$SIM" tests/keep2.txt build/shots > /dev/null 2>&1; A=$?
ok "the project file gone: the one from the save before opens" $A ""

printf 'not a project' > "$P/project.json"; printf '{"tracks":' > "$P/project.json.bak"
FD_DATA="$D" "$SIM" tests/smoke.txt build/shots > /dev/null 2>&1; A=$?
whole "$P/project.json"; B=$?
ok "both spoiled: it starts with a new project, and saves a whole one" $((A + B)) "tests/smoke.txt ran to its end on a new project"

clean
FD_DATA="$D" "$SIM" tests/keep.txt build/shots > /dev/null 2>&1
BAD=0; KILLED=0; N=40
for i in $(seq 1 $N); do
    FD_DATA="$D" "$SIM" tests/session.txt build/shots > /dev/null 2>&1 &
    PID=$!
    sleep "0.0$((RANDOM % 9))$((RANDOM % 10))"                          # somewhere in its first ninety milliseconds
    if kill -9 "$PID" 2> /dev/null; then KILLED=$((KILLED + 1)); fi
    wait "$PID" 2> /dev/null
    whole "$P/project.json" "$P/project.json.bak" || BAD=$((BAD + 1))
done
ok "killed outright at $N moments while it edited and saved: a whole project was there every time" $BAD "$KILLED of $N runs were still going when they were killed; $BAD times neither file was whole"

rm -f "$P/project.json" "$P/project.json.bak" "$P/project.json.tmp" "$P"/project.json.unread* "$P"/project.json.format*
if [[ "$FAILED" == 0 ]]; then echo "all passed"; else echo "$FAILED FAILED"; fi
exit "$FAILED"
