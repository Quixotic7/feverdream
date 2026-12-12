#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""ZOETROPE's loops (docs/M0-AUDIT.md 170): the owner's short loops, made with his Dreamloop in full colour, baked for
SCOPE's tenth kind.

    python3 tools/loops_bake.py CLIPS_FOLDER [CRF, 28]

Reads tools/loops.json (which clips, in what order, under what names) and, of each clip's folder in CLIPS_FOLDER, its
frames (rgb.bin), what it is (meta.json: size, frames, bars) and the look chosen for it (look.json: its pixel size, its
tone). Writes
  web/loops/loops.mp4   the page's: every frame of every loop, one after another, 320 by 132 pixels (the look's: a
                        640 by 264 clip at pixel size 2), each pixel two by two in the film (640 by 264: a film keeps
                        colour at half its size, and a pixel must keep its own), in smooth colour with the look's tone in it. The look's last
                        step, each channel to eight levels through a four by four pattern, is the page's to do, at the
                        size it shows: so the colours can be changed there, and the dots are the page's dots
  web/loops/loops.fdz   the Move's: "FDLOOPS1", then five u16 (w, h, loops, frames a second times 100, frames in
                        all), then a loop's frames and bars as two u16 each, then the frames: 128 across, every second
                        one, sixteen greys, two dots a byte, the high half first. Each loop's greys are spread over the
                        whole of dark to light, its middle grey put in the middle: a screen of one colour shows little
                        of a picture that is mostly dark
A loop's bars are how long it is at 120 beats a minute, where its twelve frames a second are twelve: 24 frames a bar.
  web/js/zoetab.js      the loops' table for the page
  core/zoe_tab.h        and for the engine
A clip made at another pixel size (4) is of that many pixels and stays so: its blocks are as large in the film.
"""
import json
import os
import struct
import subprocess
import sys

import numpy as np
from PIL import Image

if len(sys.argv) < 2:
    sys.exit(__doc__)
root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
clips = sys.argv[1]
crf = int(sys.argv[2]) if len(sys.argv) > 2 else 28
tab = json.load(open(os.path.join(root, "tools", "loops.json")))["loops"]
out = os.path.join(root, "web", "loops")
os.makedirs(out, exist_ok=True)
W, H, MW, FPS = 320, 132, 128, 12
FILMK = 2          # the film is this many times the loops' pixels each way: a film keeps its colours at half its size, so at twice the size every pixel keeps its own
MH = int(round(H * MW / float(W)))


def toned(frames, look):
    """n by h by w by 3 -> n by H by W by 3: the look's blocks, then its tone, as Dreamloop's own export has them"""
    n, h, w = frames.shape[:3]
    px = max(1, int(look.get("pixel", 1)))
    if w % px or h % px or w * H != h * W:
        sys.exit("a clip of %d by %d at pixel size %d does not come to %d by %d" % (w, h, px, W, H))
    g = frames.astype(np.float32).reshape(n, h // px, px, w // px, px, 3).mean(axis=(2, 4))
    v = np.floor(g + 0.5) / 255.0
    if look.get("invert"):
        v = 1 - v
    v = np.power(np.clip(v, 0, 1), float(look.get("gamma", 1)))
    v = np.clip((v - 0.5) * float(look.get("contrast", 1)) + 0.5 + float(look.get("bright", 0)), 0, 1)
    v = np.round(v * 255).astype(np.uint8)
    k = W // v.shape[2]
    if k < 1 or v.shape[2] * k != W:
        sys.exit("pixel size %d does not go into the film's %d across" % (px, W))
    return v.repeat(k, axis=1).repeat(k, axis=2) if k > 1 else v


mp4 = os.path.join(out, "loops.mp4")
ff = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "%dx%d" % (W, H), "-r", str(FPS), "-i", "-",
                       "-vf", "scale=%d:%d:flags=neighbor" % (W * FILMK, H * FILMK), "-c:v", "libx264", "-preset", "slow", "-crf", str(crf), "-pix_fmt", "yuv420p", "-g", "12", "-bf", "0", "-movflags", "+faststart",
                       "-map_metadata", "-1", "-fflags", "+bitexact", "-an", mp4], stdin=subprocess.PIPE)
rows, small, at = [], [], 0


def levelled(gs):
    """a loop's small grey frames (floats 0..255) -> each packed in sixteen greys, spread over dark to light"""
    a = np.stack(gs)
    lo, hi = np.percentile(a, 2), np.percentile(a, 98)
    a = np.clip((a - lo) / max(1.0, hi - lo), 0, 1)
    med = float(np.clip(np.median(a), 0.05, 0.95))
    a = np.power(a, float(np.clip(np.log(0.5) / np.log(med), 0.45, 1.8)))
    q = np.clip(np.round(a * 15), 0, 15).astype(np.uint8)
    return [((f[:, 0::2] << 4) | f[:, 1::2]).tobytes() for f in q]


for e in tab:
    d = os.path.join(clips, e["clip"])
    meta = json.load(open(os.path.join(d, "meta.json")))
    look = json.load(open(os.path.join(d, "look.json")))
    w, h, n = int(meta["w"]), int(meta["h"]), int(meta["frames"])
    if int(meta.get("channels", 1)) != 3 or abs(float(meta["fps"]) - FPS) > 1e-6:
        sys.exit("%s: a loop is a colour clip at %d frames a second" % (e["clip"], FPS))
    if look.get("mode") != "full" or int(look.get("bits", 0)) != 3:
        sys.exit("%s: its look is not full colour at three bits a channel" % e["clip"])
    raw = np.memmap(os.path.join(d, meta.get("file", "rgb.bin")), dtype=np.uint8, mode="r")
    if raw.size != n * w * h * 3:
        sys.exit("%s: its frames are %d bytes, not %d of %d by %d" % (e["clip"], raw.size, n, w, h))
    raw = raw.reshape(n, h, w, 3)
    mine = []
    for i in range(0, n, 24):
        v = toned(np.array(raw[i:i + 24]), look)
        ff.stdin.write(v.tobytes())
        for j in range(v.shape[0]):
            if (i + j) % 2 == 0:
                g = (v[j].astype(np.int32) * (77, 150, 29)).sum(axis=2) >> 8
                mine.append(np.asarray(Image.fromarray(g.astype(np.uint8)).resize((MW, MH), Image.BOX), dtype=np.float64))
    if n % 24:
        sys.exit("%s: a loop is whole bars of 24 frames, not %d frames" % (e["clip"], n))
    small += levelled(mine)
    rows.append({"name": e["name"], "start": at, "frames": n, "bars": n // 24, "small": len(mine)})
    at += n
ff.stdin.close()
if ff.wait():
    sys.exit("ffmpeg failed")
fdz = os.path.join(out, "loops.fdz")
with open(fdz, "wb") as o:
    o.write(b"FDLOOPS1" + struct.pack("<5H", MW, MH, len(rows), FPS * 50, len(small)))
    for r in rows:
        o.write(struct.pack("<2H", r["small"], r["bars"]))
    for s in small:
        o.write(s)
HEAD = "written by tools/loops_bake.py from tools/loops.json and the clips, not by hand"
with open(os.path.join(root, "web", "js", "zoetab.js"), "w") as o:
    o.write("// SPDX-License-Identifier: MPL-2.0\n// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not\n"
            "// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.\n"
            "// ZOETROPE's loops (docs/M0-AUDIT.md 170): " + HEAD + ".\n// Each: its name, where it starts in the film (loops/loops.mp4), how many frames it is, how many bars\n"
            "export const ZOE_W = %d, ZOE_H = %d, ZOE_FPS = %d, ZOE_FRAMES = %d, ZOE_FILMK = %d;\nexport const ZOE_LOOPS = [\n" % (W, H, FPS, at, FILMK))
    for r in rows:
        o.write("  [%s, %d, %d, %d],\n" % (json.dumps(r["name"]), r["start"], r["frames"], r["bars"]))
    o.write("];\n")
with open(os.path.join(root, "core", "zoe_tab.h"), "w") as o:
    o.write("/* SPDX-License-Identifier: MPL-2.0 */\n/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not\n"
            " * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */\n"
            "/* ZOETROPE's loops (docs/M0-AUDIT.md 170): " + HEAD + ". */\n#ifndef FD_ZOE_TAB_H\n#define FD_ZOE_TAB_H\n#define ZOE_LOOPS %d\n" % len(rows))
    o.write("#define ZOE_NAMES_LIST " + ", ".join(json.dumps(r["name"]) for r in rows) + "\n")
    o.write("#endif\n")
print("%s: %d loops, %d frames of %d by %d (pixels %d by %d) at %d a second, %d KB" % (os.path.relpath(mp4, root), len(rows), at, W * FILMK, H * FILMK, W, H, FPS, os.path.getsize(mp4) // 1024))
print("%s: %d frames of %d by %d at %d a second, %d KB" % (os.path.relpath(fdz, root), len(small), MW, MH, FPS // 2, os.path.getsize(fdz) // 1024))
