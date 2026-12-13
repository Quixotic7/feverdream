#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""The licence on every file (docs/DEVICES-PLAN.md 8): make notice-test.

Every source file of the project's own begins with the SPDX line and the MPL's notice. A file taken from elsewhere
keeps its own licence's SPDX line, and is named in THIRD_PARTY_LICENSES.md. The three licence files are there, and
the package carries them with a line saying where the source is. -v lists every file looked at."""
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
OWN = ["core", "plat", "web", "tools", "scripts", "module", "devices", "docker", "design/tools", "design/site", "Makefile"]
SKIP_DIRS = {"third_party", "node_modules", ".cert", "fixtures"}
EXT = {".c", ".h", ".def", ".js", ".mjs", ".py", ".sh", ".html", ".css"}
NAMED = {"Makefile", "Dockerfile", "standalone"}
NOTICE = "This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0"
# taken from elsewhere, under their own licence (THIRD_PARTY_LICENSES.md names each)
OTHER = {"plat/move/heal.c": "MIT", "plat/move/tts_shm.h": "MIT", "web/js/silk.js": "OFL-1.1", "core/fm1_silk.h": "OFL-1.1"}
# the owner's own work, brought in whole and kept byte for byte, so that a newer one of his replaces it: no line is put
# into it (docs/M0-AUDIT.md 165: FEVER DREAM's visualizer). It is the project's own and goes under the project's terms
AS_MADE = {"web/fever/dream.html"}

verbose = "-v" in sys.argv
if len(sys.argv) == 4 and sys.argv[1] == "--report":    # make report-test: the one report the Move's script wrote, read back
    import glob
    import json
    found = glob.glob(os.path.join(sys.argv[2], "REPORT-*.json"))
    version = re.search(r'#define FD_VERSION "([^"]+)"', open(os.path.join(ROOT, "core/core.h")).read()).group(1)
    try:
        j = json.load(open(found[0])) if len(found) == 1 else {}
    except ValueError as e:
        j = {"bad": str(e)}
    ok = j.get("version") == version and j.get("commit") == sys.argv[3] and isinstance(j.get("project"), dict) and "tracks" in j["project"] and "log" in j
    print(("ok   " if ok else "FAIL ") + "the report file, one JSON with the version, the commit, the project and the log: " + (found[0] if len(found) == 1 else "%d written" % len(found)) + ("" if ok else " " + str({k: j.get(k) for k in ("version", "commit", "bad")})))
    sys.exit(0 if ok else 1)
bad = []


def files():
    for top in OWN:
        p = os.path.join(ROOT, top)
        if os.path.isfile(p):
            yield top
            continue
        for d, dirs, names in os.walk(p):
            dirs[:] = sorted(x for x in dirs if x not in SKIP_DIRS)
            for n in sorted(names):
                if os.path.splitext(n)[1] in EXT or n in NAMED:
                    yield os.path.relpath(os.path.join(d, n), ROOT)


n = 0
for rel in files():
    n += 1
    if rel in AS_MADE:
        if verbose:
            print("     " + rel + ": as its maker made it")
        continue
    with open(os.path.join(ROOT, rel), encoding="utf-8", errors="replace") as f:
        head = [f.readline() for _ in range(6)]
    top = "".join(head[:3])
    m = re.search(r"SPDX-License-Identifier: ([A-Za-z0-9.+-]+)", top)
    want = OTHER.get(rel, "MPL-2.0")
    if not m:
        bad.append(rel + ": no SPDX line in its first lines")
    elif m.group(1) != want:
        bad.append(rel + ": SPDX says " + m.group(1) + ", not " + want)
    elif want == "MPL-2.0" and NOTICE not in " ".join(x.strip(" #/*\n") for x in head):
        bad.append(rel + ": the SPDX line without the MPL's notice")
    elif verbose:
        print("     " + rel + ": " + m.group(1))

tp = open(os.path.join(ROOT, "THIRD_PARTY_LICENSES.md"), encoding="utf-8").read()
for name in sorted(os.listdir(os.path.join(ROOT, "core/third_party"))):
    if not name.startswith(".") and "third_party/" + name not in tp:
        bad.append("THIRD_PARTY_LICENSES.md does not name core/third_party/" + name)
for rel in OTHER:
    if rel not in tp:
        bad.append("THIRD_PARTY_LICENSES.md does not name " + rel)
for f in ("LICENSE", "THIRD_PARTY_LICENSES.md", "CONTENT-LICENSE.md"):
    if not os.path.isfile(os.path.join(ROOT, f)):
        bad.append(f + " is missing")
cl = open(os.path.join(ROOT, "CONTENT-LICENSE.md"), encoding="utf-8").read() if os.path.isfile(os.path.join(ROOT, "CONTENT-LICENSE.md")) else ""
if "may be used freely in music, and may not be given on or sold as a pack" not in cl:
    bad.append("CONTENT-LICENSE.md does not have the owner's wording")
pk = open(os.path.join(ROOT, "scripts/package.sh"), encoding="utf-8").read()
for f in ("LICENSE", "THIRD_PARTY_LICENSES.md", "CONTENT-LICENSE.md", "SOURCE.md"):
    if f not in pk:
        bad.append("scripts/package.sh does not put " + f + " in the package")
if "not taken" not in open(os.path.join(ROOT, "README.md"), encoding="utf-8").read():
    bad.append("README.md does not say outside contributions are not taken")

for b in bad:
    print("FAIL " + b)
print("%d files looked at; " % n + ("%d FAILED" % len(bad) if bad else "all passed"))
sys.exit(1 if bad else 0)
