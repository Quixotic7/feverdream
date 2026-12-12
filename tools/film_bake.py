#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# A film for SCOPE's LIGHTHOUSE (docs/M0-AUDIT.md 169), from a clip of the owner's Dreamloop: its folder holds
# gray.bin (8-bit grey frames, frames x h x w bytes), meta.json (w, h, fps, frames) and look.json (the look he chose:
# gamma, contrast, brightness, the dither). The look's curve is baked into the grey, so a dot is lit where the grey is
# over the dither's threshold, as in his own export; the dither itself is done where the film is shown, since the
# light that plays over it there changes the grey first. Written:
#   web/film/NAME.mp4   the page's: every frame at its own size, grey, a key frame every six (it is shown by seeking)
#   web/film/NAME.fdm   the Move's: 128 across (128 by 68 of a 512 by 272 film), every second frame, sixteen greys, packed
#                       two dots a byte. "FDFILM1\n", then w, h, frames, frames a second x 100 (four u16, little end)
#   python3 tools/film_bake.py CLIP_FOLDER NAME [CRF, 28]
import json
import os
import struct
import subprocess
import sys

import numpy as np

if len(sys.argv) < 3:
    sys.exit(__doc__ or "usage: film_bake.py CLIP_FOLDER NAME [CRF]")
clip, name = sys.argv[1], sys.argv[2]
crf = int(sys.argv[3]) if len(sys.argv) > 3 else 28
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = os.path.join(root, "web", "film")
os.makedirs(out, exist_ok=True)
meta = json.load(open(os.path.join(clip, "meta.json")))
look = json.load(open(os.path.join(clip, "look.json")))
w, h, n, fps = int(meta["w"]), int(meta["h"]), int(meta["frames"]), float(meta["fps"])
grey = np.memmap(os.path.join(clip, "gray.bin"), dtype=np.uint8, mode="r")
if grey.size != n * w * h:
    sys.exit("gray.bin is %d bytes, not %d frames of %d by %d" % (grey.size, n, w, h))
grey = grey.reshape(n, h, w)

# the look's curve, as Dreamloop's page has it: invert, gamma, contrast about the middle, brightness
v = np.arange(256) / 255.0
if look.get("invert"):
    v = 1 - v
v = np.power(v, float(look.get("gamma", 1)))
v = (v - 0.5) * float(look.get("contrast", 1)) + 0.5 + float(look.get("bright", 0))
lut = np.round(np.clip(v, 0, 1) * 255).astype(np.uint8)

mp4 = os.path.join(out, name + ".mp4")
ff = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "gray", "-s", "%dx%d" % (w, h), "-r", "%g" % fps, "-i", "-",
                       "-c:v", "libx264", "-preset", "slow", "-crf", str(crf), "-pix_fmt", "yuv420p", "-g", "6", "-bf", "0", "-movflags", "+faststart",
                       "-map_metadata", "-1", "-fflags", "+bitexact", "-an", mp4], stdin=subprocess.PIPE)
# the Move's: as wide as its screen, the film's own shape (512 by 272 comes down by whole dots, four by four; a film
# of another size, 640 by 264 say, is brought down by area)
MW = 128
MH = max(16, int(round(h * MW / float(w))))
k = w // MW if w % MW == 0 and h % MH == 0 and w // MW == h // MH else 0
if not k:
    from PIL import Image
small = []
for i in range(n):
    f = lut[grey[i]]
    ff.stdin.write(f.tobytes())
    if i % 2 == 0:
        m = f.reshape(MH, k, MW, k).mean(axis=(1, 3)) if k else np.asarray(Image.fromarray(f).resize((MW, MH), Image.BOX), dtype=np.float64)
        q = np.clip(np.round(m / 255.0 * 15), 0, 15).astype(np.uint8)
        small.append(((q[:, 0::2] << 4) | q[:, 1::2]).tobytes())
ff.stdin.close()
if ff.wait():
    sys.exit("ffmpeg failed")
fdm = os.path.join(out, name + ".fdm")
with open(fdm, "wb") as o:
    o.write(b"FDFILM1\n" + struct.pack("<4H", MW, MH, len(small), int(round(fps / 2 * 100))))
    for s in small:
        o.write(s)
print("%s: %d frames of %d by %d at %g a second, %d KB" % (mp4, n, w, h, fps, os.path.getsize(mp4) // 1024))
print("%s: %d frames of %d by %d at %g a second, %d KB" % (fdm, len(small), MW, MH, fps / 2, os.path.getsize(fdm) // 1024))
