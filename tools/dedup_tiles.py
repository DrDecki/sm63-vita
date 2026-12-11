#!/usr/bin/env python3
"""Merges the room and background tiles that are the same picture.

usage: dedup_tiles.py <project_dir>

Many 256x256 tiles of export_rooms.py are copies of each other (4-10's walls,
8-8's columns: 1151 of them, 15 MB of .t3x). For each group of single-picture
gfx/<name>.t3s with the same options and the same pixels, the first name (in
sorted order) is kept: the others' .t3s and .png are deleted and every "name"
in source/*.c and source/*.h is replaced by it. world.c then loads such a tile
once for all its places. Run it after export_rooms.py.
"""
import sys, os, re, hashlib, collections
from PIL import Image


def main():
    proj = sys.argv[1]
    gfx = os.path.join(proj, 'gfx')
    groups = collections.defaultdict(list)
    for f in sorted(os.listdir(gfx)):
        if not f.endswith('.t3s'):
            continue
        lines = [l.strip() for l in open(os.path.join(gfx, f)).read().split('\n') if l.strip()]
        if len(lines) != 2 or '--atlas' in lines[0] or '/' in lines[1] or not lines[1].endswith('.png'):
            continue
        name = f[:-4]
        if lines[1] != name + '.png':
            continue
        im = Image.open(os.path.join(gfx, lines[1])).convert('RGBA')
        h = hashlib.sha1(lines[0].encode() + repr(im.size).encode() + im.tobytes()).hexdigest()
        groups[h].append(name)
    rename = {}
    for names in groups.values():
        for n in names[1:]:
            rename[n] = names[0]
    if not rename:
        print('no copies')
        return
    pat = re.compile(r'"(' + '|'.join(re.escape(n) for n in sorted(rename, key=len, reverse=True)) + r')"')
    src = os.path.join(proj, 'source')
    for f in sorted(os.listdir(src)):
        if not f.endswith(('.c', '.h')):
            continue
        p = os.path.join(src, f)
        s = open(p).read()
        t = pat.sub(lambda m: '"' + rename[m.group(1)] + '"', s)
        if t != s:
            open(p, 'w').write(t)
    for n in rename:
        for ext in ('.t3s', '.png'):
            os.remove(os.path.join(gfx, n + ext))
    print(len(rename), 'copies merged into', len(set(rename.values())), 'tiles')


if __name__ == '__main__':
    main()
