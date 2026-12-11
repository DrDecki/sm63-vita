"""Collision masks kept in 32x32 blocks, the way collision.c holds them.

The exporters write a mask as one bit per pixel, rows of (width + 7) / 8 bytes
(MSB first). Reading that and splitting it into blocks took the game a second or
more a room (the big rooms' masks are megabytes). This writes the blocks
themselves: "MSK1", u16 blocks across, u16 blocks down, u32 mixed blocks, then
a u16 per block (0 empty, 1 full, 2 + n the n-th mixed block) and the mixed
blocks, 32 rows of 4 bytes each (little endian). Pixels outside the room are
set in the blocks of the edge, as collision.c did when it split them.

    python3 tools/block_masks.py            # every mask named in source/rooms.c
    python3 tools/block_masks.py FILE W H   # one file

A file that already starts with "MSK1" is left as it is.
"""
import os
import re
import struct
import sys

BLK = 32
MAGIC = b'MSK1'


def block_mask(raw, w, h):
    import numpy as np
    stride = (w + 7) // 8
    assert len(raw) == stride * h, (len(raw), stride, h)
    bw, bh = (w + BLK - 1) // BLK, (h + BLK - 1) // BLK
    nb = BLK // 8
    a = np.frombuffer(raw, np.uint8).reshape(h, stride)
    # the file's bytes, padded with 0 (for "is anything set in the block")
    src = np.zeros((bh * BLK, bw * nb), np.uint8)
    src[:h, :stride] = a
    # the blocks' content: outside the room is set
    cell = np.full((bh * BLK, bw * nb), 0xFF, np.uint8)
    cell[:h, :stride] = a
    if w % 8:
        cell[:h, w // 8] |= 0xFF >> (w % 8)
    src = src.reshape(bh, BLK, bw, nb).transpose(0, 2, 1, 3).reshape(bh * bw, BLK * nb)
    cell = cell.reshape(bh, BLK, bw, nb).transpose(0, 2, 1, 3).reshape(bh * bw, BLK * nb)
    any_set = src.any(axis=1)
    is_full = (cell == 0xFF).all(axis=1)
    index, blocks = [], []
    for i in range(bh * bw):
        if not any_set[i]:
            index.append(0)
        elif is_full[i]:
            index.append(1)
        else:
            index.append(2 + len(blocks))
            blocks.append(cell[i].tobytes())
    assert len(blocks) < 0xFFFF - 2
    return MAGIC + struct.pack('<HHI', bw, bh, len(blocks)) + struct.pack('<%dH' % len(index), *index) + b''.join(blocks)


def convert(path, w, h):
    raw = open(path, 'rb').read()
    if raw[:4] == MAGIC:
        return False
    data = block_mask(raw, w, h)
    with open(path, 'wb') as f:
        f.write(data)
    return True


def rooms(proj):
    src = open(os.path.join(proj, 'source', 'rooms.c')).read()
    out = {}
    for m in re.finditer(r'\{"([^"]+)", (\d+), (\d+), -?\d+, -?\d+, (NULL|"romfs:/col/([^"]+)"), (NULL|"romfs:/col/([^"]+)")', src):
        room, w, h = m.group(1), int(m.group(2)), int(m.group(3))
        for p in (m.group(5), m.group(7)):
            if p:
                out[p] = (w, h)
        if room == 'C-3':
            out['rc_3_solid_key.bin'] = (w, h)
    return out


if __name__ == '__main__':
    if len(sys.argv) == 4:
        convert(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))
    else:
        proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        n = 0
        for name, (w, h) in sorted(rooms(proj).items()):
            path = os.path.join(proj, 'romfs', 'col', name)
            if os.path.exists(path) and convert(path, w, h):
                n += 1
        print(n, 'masks converted')
