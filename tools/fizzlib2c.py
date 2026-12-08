#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""A FIZZ library (.fizzlib: a zip of .fizzsnd sounds) as core/tone_fizz.h: the sounds FM TONE comes with besides
FIZZ's factory ones (docs/M0-AUDIT.md 107).   tools/fizzlib2c.py LIBRARY.fizzlib > core/tone_fizz.h"""
import base64, json, re, sys, zipfile

z = zipfile.ZipFile(sys.argv[1])
out = []
for n in sorted(x for x in z.namelist() if x.lower().endswith(".fizzsnd")):
    j = json.loads(z.read(n))
    p = j.get("patch") or {}
    if j.get("format") != "fizz-sound" or p.get("blobVersion") != 6:
        sys.exit("not a version 6 FIZZ sound: " + n)
    b = base64.b64decode(p["blob"])
    if len(b) != 128:
        sys.exit("not 128 bytes: " + n)
    name = re.sub(r"[^A-Z0-9 +#.'-]", " ", str(j.get("name", "")).upper()).strip()[:23] or "FIZZ SOUND"
    tag = re.sub(r"[^A-Z0-9 ]", "", str((j.get("tags") or [""])[0]).upper())[:8]
    out.append((name, tag, b))
print("/* SPDX-License-Identifier: MPL-2.0 */")
print("/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not")
print(" * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */")
print("/* Made by tools/fizzlib2c.py from a FIZZ library: do not edit. Each sound is its name, its tag and its patch as")
print(" * FIZZ packs it (128 bytes, version 6). */")
print("#define FZ_N %d" % len(out))
print("static const struct { const char *name, *tag; uint8_t blob[128]; } FZ_SND[FZ_N] = {")
for name, tag, b in out:
    print('    { "%s", "%s", { %s } },' % (name, tag, ",".join(str(x) for x in b)))
print("};")
