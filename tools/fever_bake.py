#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""FEVER DREAM's paintings for the Move's screen (docs/M0-AUDIT.md 165).

Reads the owner's visualizer (web/fever/dream.html), takes the fifty paintings its ONEIRIC way of drawing walks
between (one picture of tiles 512 by 272, eight across) and the pairs it may walk along, and writes core/fever_art.h:
each painting at 128 by 68 (a quarter the size, every dot between the mean of its sixteen and their brightest, so thin
lines stay), sixteen levels a dot, two dots a byte.
Sixteen levels are all a one-colour screen dithered four by four can show.

    python3 -I tools/fever_bake.py [web/fever/dream.html [core/fever_art.h [sheet.png]]]

Needs Pillow. The file it reads is the owner's own, read as data. sheet.png, if named, is every painting side by side
as baked, to look over.
"""
import base64, io, json, re, sys
from PIL import Image, ImageFilter

src = sys.argv[1] if len(sys.argv) > 1 else "web/fever/dream.html"
dst = sys.argv[2] if len(sys.argv) > 2 else "core/fever_art.h"
sheet = sys.argv[3] if len(sys.argv) > 3 else ""
TW, TH, W, H = 512, 272, 128, 68

text = open(src, encoding="utf-8", errors="replace").read()
m = re.search(r"ONEIRIC_DATA=(\{.*?\});\s*\n", text, re.S)
if not m:
    sys.exit("no ONEIRIC_DATA in " + src)
data = json.loads(m.group(1))
ids, edges, cols = data["ids"], data["edges"], int(data["artCols"])
n = max(ids.values()) + 1
art = Image.open(io.BytesIO(base64.b64decode(data["art"].split(",", 1)[1]))).convert("L")
if art.width < cols * TW or art.height < ((n + cols - 1) // cols) * TH:
    sys.exit("the art is %dx%d: too small for %d tiles" % (art.width, art.height, n))

tiles = []
for i in range(n):
    x, y = (i % cols) * TW, (i // cols) * TH
    t = art.crop((x, y, x + TW, y + TH))
    # the mean of the sixteen, and their brightest: thin bright lines are most of these paintings, and a mean alone
    # loses them at this size
    tiles.append(Image.blend(t.resize((W, H), Image.BOX), t.filter(ImageFilter.MaxFilter(5)).resize((W, H), Image.NEAREST), 0.3))

names = [None] * n
for k, v in ids.items():
    names[v] = k
out = ["/* SPDX-License-Identifier: MPL-2.0 */",
       "/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not",
       " * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */",
       "/* FEVER DREAM's paintings for the Move's screen: written by tools/fever_bake.py from web/fever/dream.html, not by",
       " * hand (docs/M0-AUDIT.md 165). FV_N paintings of FV_W by FV_H, sixteen levels a dot, two dots a byte (the left",
       " * one the high four bits), rows from the top; FV_EDGE the pairs the picture may walk between */",
       "#define FV_N %d" % n, "#define FV_W %d" % W, "#define FV_H %d" % H, "#define FV_NEDGE %d" % len(edges),
       "static const uint8_t FV_EDGE[FV_NEDGE][2] = { " + ", ".join("{ %d, %d }" % (a, b) for a, b in edges) + " };",
       "static const uint8_t FV_ART[FV_N][FV_W * FV_H / 2] = {"]
for i, t in enumerate(tiles):
    px = t.tobytes()
    q = [min(15, (p * 16) // 256) for p in px]
    by = [(q[j] << 4) | q[j + 1] for j in range(0, len(q), 2)]
    out.append("    { /* %d %s */" % (i, names[i] or ""))
    for r in range(0, len(by), 32):
        out.append("        " + ",".join(str(b) for b in by[r:r + 32]) + ",")
    out.append("    },")
out.append("};")
open(dst, "w").write("\n".join(out) + "\n")
print("wrote %s: %d paintings, %d pairs" % (dst, n, len(edges)))
if sheet:
    s = Image.new("L", (10 * W, ((n + 9) // 10) * H))
    for i, t in enumerate(tiles):
        s.paste(t, ((i % 10) * W, (i // 10) * H))
    s.save(sheet)
