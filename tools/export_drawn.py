#!/usr/bin/env python3
"""export_drawn.py <repo>: for each room, where its tiles draw something.

A coarse mask (one bit per 8x8 cell, set when most of the cell is opaque) of the
room's tiles (back and front), in romfs/col/r<room>_drawn.bin: a u16 width and
a u16 height in cells (little-endian), then the rows, (width + 7) / 8 bytes each.
The camera (edges.c) uses it to see whether something is drawn below CamEdge
before letting the view go a little way into it.
"""
import os, re, sys
import numpy as np
from PIL import Image

CELL = 8

def main():
    proj = sys.argv[1]
    src = open(os.path.join(proj, 'source/rooms.c')).read()
    done = set()
    total = 0
    for m in re.finditer(r'^\t\{"([^"]+)", (\d+), (\d+), -?\d+, -?\d+, "romfs[^\n]*\n\t (\w+), ', src, re.M):
        room, w, h, tiles = m.group(1), int(m.group(2)), int(m.group(3)), m.group(4)
        if room in done:
            continue
        done.add(room)
        n = src.index('static const RoomTile %s[] = {' % tiles)
        body = src[n:src.index('};', n)]
        alpha = np.zeros((h, w), np.uint8)
        for name, x, y in re.findall(r'\{"(\w+)", (-?\d+), (-?\d+), \d\}', body):
            a = np.asarray(Image.open(os.path.join(proj, 'gfx', name + '.png')).convert('RGBA'))[:, :, 3]
            x, y = int(x), int(y)
            x0, y0 = max(x, 0), max(y, 0)
            x1, y1 = min(x + a.shape[1], w), min(y + a.shape[0], h)
            if x1 > x0 and y1 > y0:
                alpha[y0:y1, x0:x1] = np.maximum(alpha[y0:y1, x0:x1], a[y0 - y:y1 - y, x0 - x:x1 - x])
        cw, ch = (w + CELL - 1) // CELL, (h + CELL - 1) // CELL
        pad = np.zeros((ch * CELL, cw * CELL), np.uint8)
        pad[:h, :w] = alpha > 128
        cells = pad.reshape(ch, CELL, cw, CELL).mean(axis=(1, 3)) > 0.5
        bits = np.packbits(cells, axis=1)
        fn = 'r%s_drawn.bin' % re.sub(r'\W', '_', room).lower()
        with open(os.path.join(proj, 'romfs', 'col', fn), 'wb') as f:
            f.write(np.array([cw, ch], '<u2').tobytes())
            f.write(bits.tobytes())
        total += 4 + bits.size
    print(len(done), 'rooms,', total, 'bytes')

main()
