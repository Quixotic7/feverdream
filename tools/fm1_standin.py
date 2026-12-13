#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""A stand-in FM-1 on this computer, for testing Fever Dream's FM-1 link on a real Move over the real network
without an FM-1: it answers "RFM1?" on UDP 7741, takes the Move's TCP connection on 7740, speaks RemoteFM1's
protocol 2 (docs/PROTOCOL.md section 10, written from the document), decodes the screen's tiles into a picture, and
plays a few panel events. Standard library only.

  python3 tools/fm1_standin.py OUT_DIR [SECONDS]

Writes OUT_DIR/screen-N.png (each screen it was shown, 2x) and OUT_DIR/standin.log. The script: once linked, it
waits 3 s, presses EDIT (MIX), waits, turns K1 down, presses HOME (TRACK), holds W5 and drops the connection with
it held, then lets the Move link again and waits for the whole screen to come back."""
import os
import socket
import struct
import sys
import time
import zlib

OUT = sys.argv[1] if len(sys.argv) > 1 else 'build/standin'
SECONDS = float(sys.argv[2]) if len(sys.argv) > 2 else 60
os.makedirs(OUT, exist_ok=True)
LOG = open(os.path.join(OUT, 'standin.log'), 'w')


def log(*a):
    s = '%7.2f ' % (time.time() - T0) + ' '.join(str(x) for x in a)
    print(s, flush=True)
    LOG.write(s + '\n')
    LOG.flush()


T0 = time.time()
W = H = 240
screen = [0] * (W * H)


def png(path):
    raw = bytearray()
    for y in range(H * 2):
        raw.append(0)
        row = screen[(y // 2) * W:(y // 2) * W + W]
        for c in row:
            px = bytes(((c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3))
            raw += px + px

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W * 2, H * 2, 8, 2, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b''))


def apply_tiles(b):
    nr = b[3]
    i = 4
    for _ in range(nr):
        x, y, w, h, enc = b[i:i + 5]
        i += 5
        if enc == 1:
            c = b[i] << 8 | b[i + 1]
            i += 2
            for j in range(h):
                screen[(y + j) * W + x:(y + j) * W + x + w] = [c] * w
        elif enc == 0:
            for j in range(h):
                for q in range(w):
                    screen[(y + j) * W + x + q] = b[i] << 8 | b[i + 1]
                    i += 2
        elif enc == 2:
            n = b[i]
            i += 1
            pal = [b[i + 2 * k] << 8 | b[i + 2 * k + 1] for k in range(n)]
            i += 2 * n
            bpp = 1 if n <= 2 else 2 if n <= 4 else 4
            rowb = (w * bpp + 7) // 8
            for j in range(h):
                for q in range(w):
                    bit = q * bpp
                    k = (b[i + (bit >> 3)] >> (8 - bpp - (bit & 7))) & ((1 << bpp) - 1)
                    screen[(y + j) * W + x + q] = pal[k]
                i += rowb
        elif enc == 3:
            left, at = w * h, 0
            while left > 0:
                ln = b[i] + 1
                c = b[i + 1] << 8 | b[i + 2]
                i += 3
                for _ in range(ln):
                    screen[(y + at // w) * W + x + at % w] = c
                    at += 1
                left -= ln
        else:
            raise ValueError('enc %d' % enc)
    return i == len(b)


def my_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(('10.255.255.255', 1))
        return s.getsockname()[0]
    finally:
        s.close()


IP = my_ip()
udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
udp.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
udp.bind(('', 7741))
udp.setblocking(False)
lis = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
lis.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
lis.bind(('', 7740))
lis.listen(2)
lis.setblocking(False)
log('stand-in FM-1 at', IP, 'udp 7741, tcp 7740')

con = None
buf = b''
seq = 0
session = False
shots = 0
frames = 0
links = 0
events_plan = []
t_panel = 0
dropped = False
stats = {'answers': 0, 'hello': '', 'keepalive': 0, 'touch': 0, 'leds': 0}


def send(cmd, body=b''):
    global seq
    con.sendall(b'RF' + bytes((cmd, 0)) + struct.pack('<HI', len(body), seq) + body)
    seq += 1


def panel_ev(*msgs):
    send(0x56, bytes(b for m in msgs for b in m))


def got(cmd, b):
    global session, frames, shots, links, events_plan, dropped
    if cmd == 0x01:
        stats['hello'] = b.decode(errors='replace')
        h = bytearray(67)
        h[0:9] = b'RemoteFM1'
        h[16] = 2
        h[17:22] = b'0.4.1'
        h[41:43] = struct.pack('<H', 4096)
        h[43:51] = b'FM-1_729'
        h[51:55] = struct.pack('<HH', 240, 240)
        h[55:57] = struct.pack('<H', 0x762C)
        h[57] = 2
        send(0x41, bytes(h))
        log('HELLO from', repr(stats['hello']))
    elif cmd == 0x10:
        if b[0]:
            session = True
            stats['keepalive'] = struct.unpack('<H', b[1:3])[0]
            for i in range(len(screen)):
                screen[i] = 0
            links += 1
            log('SESSION start, keepalive', stats['keepalive'], '(link %d)' % links)
            now = time.time()
            if links == 1:      # the script of presses
                events_plan = [(now + 3, 'shot'), (now + 3.1, 'EDIT'), (now + 5, 'shot'), (now + 5.1, 'K1'),
                               (now + 6, 'shot'), (now + 6.1, 'HOME'), (now + 8, 'W5'), (now + 9, 'shot'),
                               (now + 9.5, 'drop')]
            else:
                events_plan = [(now + 3, 'shot'), (now + 3.5, 'end')]
        else:
            session = False
            log('SESSION end')
        send(0x46)
    elif cmd == 0x14:
        stats['touch'] = b[0] if b else 0
        log('TOUCH', stats['touch'])
    elif cmd == 0x11:
        stats['leds'] += 1
    elif cmd == 0x12:
        ok = apply_tiles(b)
        if b[2] & 1:
            frames += 1
            send(0x52, b[0:2] + bytes(10))
        if not ok:
            log('TILES body malformed')


def shot(name):
    global shots
    shots += 1
    path = os.path.join(OUT, 'screen-%d-%s.png' % (shots, name))
    png(path)
    log('shot', path, 'frames so far', frames)


end_at = time.time() + SECONDS
while time.time() < end_at:
    try:
        data, frm = udp.recvfrom(256)
        if data[:5] == b'RFM1?':
            stats['answers'] += 1
            ans = 'RFM1!\nname=FM-1 STANDIN\nid=FM-1_72900\nver=0.4.1\nport=7740\nip=%s\nbusy=%d\nsession=%d\n' % (
                IP, 1 if con else 0, 1 if session else 0)
            udp.sendto(ans.encode(), frm)
            if stats['answers'] <= 3 or stats['answers'] % 10 == 0:
                log('asked by', frm[0], '(answer %d)' % stats['answers'])
    except BlockingIOError:
        pass
    try:
        c, frm = lis.accept()
        if con:
            con.close()
        con, buf, seq, session = c, b'', 0, False
        con.setblocking(False)
        log('connection from', frm[0])
    except BlockingIOError:
        pass
    if con:
        try:
            d = con.recv(65536)
            if not d:
                log('the Move closed the connection')
                con.close()
                con, session = None, False
            else:
                buf += d
        except BlockingIOError:
            pass
        except OSError as e:
            log('connection error', e)
            con, session = None, False
        while con and len(buf) >= 10:
            if buf[:2] != b'RF':
                buf = buf[1:]
                continue
            n = struct.unpack('<H', buf[4:6])[0]
            if len(buf) < 10 + n:
                break
            got(buf[2], buf[10:10 + n])
            buf = buf[10 + n:]
        if con and session and time.time() - t_panel >= 1:
            t_panel = time.time()
            send(0x53, bytes(24) + b'\x01')
        while con and session and events_plan and time.time() >= events_plan[0][0]:
            what = events_plan.pop(0)[1]
            log('do', what)
            if what == 'shot':
                shot('link%d' % links)
            elif what == 'EDIT':
                panel_ev((0x9E, 6, 127), (0x8E, 6, 0))
            elif what == 'HOME':
                panel_ev((0x9E, 8, 127), (0x8E, 8, 0))
            elif what == 'K1':
                panel_ev((0xBE, 16 + 2, 64 - 10))
            elif what == 'W5':
                panel_ev((0x9F, 53 + 7, 100))         # W5 is key 7 (F3 G3 A3 B3 C4 ..: the fifth white key)
            elif what == 'drop':
                con.close()
                con, session, dropped = None, False, True
                log('dropped the connection with W5 held')
            elif what == 'end':
                end_at = time.time()
    time.sleep(0.002)
log('done: links', links, 'frames', frames, 'answers', stats['answers'], 'leds', stats['leds'], 'touch', stats['touch'])
