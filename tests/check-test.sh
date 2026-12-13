#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# fd-check (tools/check.c): an empty project is read whole; one past the limits says what was left out and clamped;
# devices not loaded are named, with their version and name; a device loaded with --devices is not missing; text that
# is not a project is refused; the Move says what a track or pad needs. make check-test
set -u
C=build/tools/fd-check
D=build/check-test
rm -rf "$D" && mkdir -p "$D"
fail=0
ok() { if [ "$2" = 0 ]; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi; }
has() { grep -qF -- "$2" "$1"; echo $?; }

$C --empty > "$D/empty.json"
ok "fd-check --empty writes the empty project" $?
$C "$D/empty.json" > "$D/empty.out"
ok "the empty project is read whole (exit 0)" $?

python3 - "$D" <<'EOF'
import json, sys, copy
d = sys.argv[1]
e = json.load(open(d + "/empty.json"))
# past the limits: 801 notes (768 kept, one past the clip's 256 steps), 260 locks (256 kept), 70 arrangement items
# (64 kept), a value past what it can be, and a key the engine does not read
p = copy.deepcopy(e)
t = p["tracks"][1]
src = next(x for x in t["devices"] if x["role"] == "src")
c = t["clips"][0]
c["notes"] = [[i % 256, 0, 60, 100, 1] for i in range(800)] + [[300, 0, 60, 100, 1]]
c["locks"] = [[0, src["id"], 1, 99.0]] + [[i, src["id"], 0, 0.5] if i < 256 else [i - 255, src["id"], 1, 0.5] for i in range(259)]
src["p"]["0"] = 99.0
t["arr"] = sum(([b * 4, 4, 0] for b in range(70)), [])
t.pop("items", None)                                    # (the way a file before the timeline went by sixteenths writes its items: bars)
t["comment"] = "made by hand"
json.dump(p, open(d + "/over.json", "w"))
# devices not loaded: an outside instrument on track 3 and on the kit's pad 3, a later version's own kind on track 4
p = copy.deepcopy(e)
myc = {"id": 900, "role": "src", "at": 0, "type": 1000, "ver": 1, "on": 1, "uid": "mycelium.engine", "name": "MYCELIUM", "p": {"0": 0.5, "100": 0.25}}
t = p["tracks"][2]
t["devices"] = [x for x in t["devices"] if x["role"] != "src"] + [myc]
pad = dict(myc, id=901, role="pad", at=2)
p["tracks"][0]["devices"].append(pad)
p["tracks"][3]["devices"].append({"id": 902, "role": "ins", "at": 0, "type": 990, "ver": 3, "on": 1, "p": {}})
json.dump(p, open(d + "/missing.json", "w"))
# MODAL (devices/modal) on track 3: missing without its library, there with it
p = copy.deepcopy(e)
t = p["tracks"][2]
t["devices"] = [x for x in t["devices"] if x["role"] != "src"] + [{"id": 903, "role": "src", "at": 0, "type": 1000, "ver": 1, "on": 1, "uid": "feverdream.modal", "p": {"38": 0.25}}]
json.dump(p, open(d + "/modal.json", "w"))
open(d + "/not.json", "w").write("{\"hello\":1}")
EOF

$C "$D/over.json" > "$D/over.out"; st=$?
ok "a project past the limits: exit 1" $([ $st = 1 ]; echo $?)
ok "  the notes past 768 a clip and past its steps are counted" $(has "$D/over.out" "tracks[1].clips[i=0].notes: 33 of 801 not kept as written")
ok "  the locks past 256 a clip, and one clamped, are counted" $(has "$D/over.out" "tracks[1].clips[i=0].locks: 5 of 260 not kept as written, the first [0, ")
ok "  a value past what it can be is clamped" $(has "$D/over.out" "changed: tracks[1].devices[src 0 type 16].p.0: 99.0 in the file")
ok "  the arrangement past 64 items is counted" $(has "$D/over.out" "tracks[1].arr: 6 of 70 items as written")
ok "  a key the engine does not read is named" $(has "$D/over.out" "not read: tracks[1].comment")

$C "$D/missing.json" > "$D/missing.out"; st=$?
ok "a project naming devices not loaded: exit 1" $([ $st = 1 ]; echo $?)
ok "  the outside instrument on track 3, with its name, uid and version" $(has "$D/missing.out" "missing device: track 3, src 0: MYCELIUM (mycelium.engine v1)")
ok "  .. and on the kit's pad 3" $(has "$D/missing.out" "missing device: track 1, pad 2: MYCELIUM (mycelium.engine v1)")
ok "  a later version's own kind, by its number" $(has "$D/missing.out" "missing device: track 4, ins 0: A DEVICE OF A LATER VERSION (type 990 v3)")
ok "  each kept as text: nothing of them is left out" $([ "$(grep -c "^left out\|^changed:" "$D/missing.out")" = 0 ]; echo $?)

$C "$D/modal.json" > "$D/modal.out"; st=$?
ok "MODAL without its library is missing (exit 1)" $([ $st = 1 ] && grep -qF "MODAL" "$D/modal.out" || grep -qF "feverdream.modal v1" "$D/modal.out"; echo $?)
$C --quiet --devices build/devices "$D/modal.json" > "$D/modal2.out"; st=$?
ok "MODAL with --devices build/devices: read whole (exit 0)" $st

$C "$D/not.json" > "$D/not.out"; st=$?
ok "text that is not a project: exit 2" $([ $st = 2 ]; echo $?)

# the label, on the Move (the simulator): the project above opened from the data folder, track 3's instrument and the
# kit's pad 3 said with what they need
mkdir -p "$D/data" && cp "$D/missing.json" "$D/data/project.json"
cat > "$D/needs.txt" <<'EOS'
speech 1
wait 2500
page track 3
wait 800
said NEEDS MYCELIUM (mycelium.engine v1), not loaded here
page track 1
wait 500
tap 3
wait 500
pad 3 100
pad 3 0
wait 300
said NEEDS MYCELIUM (mycelium.engine v1)
EOS
FD_DATA="$D/data" build/sim/fd-sim "$D/needs.txt" "$D" > "$D/needs.out" 2>&1
ok "on the Move, track 3's instrument and the kit's pad 3 are said as what they need" $?

if [ $fail = 0 ]; then echo "all passed"; else echo "check-test FAILED (the reports are in $D)"; exit 1; fi
