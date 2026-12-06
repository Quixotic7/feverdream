#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# The picture shown at launch (docs/M0-AUDIT.md 65): a sheet of frames, each the Move's screen (128 x 64), left to
# right and top to bottom, made into the file the host plays (module/intro.fdl).
#   python3 tools/intro.py SHEET.png module/intro.fdl [FRAMES A SECOND, 30]
# The sheet: a PNG of 8 bits a channel, not interlaced; a dot lighter than half is lit. The file: "FDINTRO1", then
# width, height, frames and milliseconds a frame as 16 bits each, low byte first; then every frame as 64 rows of 16
# bytes, the leftmost dot the top bit. Nothing but Python is needed.
import struct, sys, zlib

FW, FH = 128, 64

def png(path):
    d = open(path, "rb").read()
    if d[:8] != b"\x89PNG\r\n\x1a\n":
        sys.exit("not a PNG: " + path)
    pos, idat, head = 8, b"", None
    while pos < len(d):
        n, kind = struct.unpack(">I4s", d[pos:pos + 8])
        if kind == b"IHDR": head = struct.unpack(">IIBBBBB", d[pos + 8:pos + 21])
        if kind == b"IDAT": idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    w, h, depth, colour, _, _, lace = head
    bpp = {0: 1, 2: 3, 4: 2, 6: 4}.get(colour)
    if depth != 8 or lace or not bpp:
        sys.exit("the sheet must be 8 bits a channel, grey or RGB, not interlaced")
    raw, stride = zlib.decompress(idat), w * bpp
    out, prev = bytearray(h * stride), bytearray(stride)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if f == 1:
            for i in range(bpp, stride): line[i] = (line[i] + line[i - bpp]) & 255
        elif f == 2:
            for i in range(stride): line[i] = (line[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride): line[i] = (line[i] + (((line[i - bpp] if i >= bpp else 0) + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride):
                a, b, c = (line[i - bpp] if i >= bpp else 0), prev[i], (prev[i - bpp] if i >= bpp else 0)
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        out[y * stride:(y + 1) * stride] = line
        prev = line
    return w, h, bpp, out

def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__ or "usage: intro.py SHEET.png OUT.fdl [FPS]")
    fps = int(sys.argv[3]) if len(sys.argv) > 3 else 30
    w, h, bpp, px = png(sys.argv[1])
    if w % FW or h % FH or not 1 <= fps <= 100:
        sys.exit("the sheet must be whole frames of %d x %d, and 1 to 100 frames a second" % (FW, FH))
    cols, rows = w // FW, h // FH
    frames = []
    for f in range(cols * rows):
        fx, fy, b = (f % cols) * FW, (f // cols) * FH, bytearray(FW * FH // 8)
        for y in range(FH):
            row = ((fy + y) * w + fx) * bpp
            for x in range(FW):
                if px[row + x * bpp] >= 128: b[y * 16 + (x >> 3)] |= 0x80 >> (x & 7)
        frames.append(bytes(b))
    while len(frames) > 1 and not any(frames[-1]):      # a sheet's last row may be padded with empty frames
        frames.pop()
    with open(sys.argv[2], "wb") as o:
        o.write(b"FDINTRO1" + struct.pack("<HHHH", FW, FH, len(frames), round(1000 / fps)))
        o.write(b"".join(frames))
    print("%s: %d frames of %d x %d, %d ms each (%.1f seconds), %d bytes" % (sys.argv[2], len(frames), FW, FH, round(1000 / fps), len(frames) * round(1000 / fps) / 1000, 16 + len(frames) * 1024))

main()
