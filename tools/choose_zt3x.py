#!/usr/bin/env python3
"""Picks the pictures of gfx/ that are smaller packed by tools/zt3x.py.

usage: choose_zt3x.py <project_dir> <tex3ds> [jobs]

For each gfx/<name>.t3s, builds the .t3x with -z auto and with -z none, packs
the latter like zt3x.py, and writes -z none in the .t3s when that is smaller
(the Makefile then packs it), else -z auto. An atlas bigger than 2 MB once
unpacked keeps -z auto: tex3ds's own compression is unpacked straight into the
texture, a packed one needs all of it in the normal heap first (12 MB). Run it after adding or changing pictures (a few minutes).
"""
import sys, os, re, subprocess, tempfile
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from zt3x import pack

proj, tex3ds = sys.argv[1], sys.argv[2]
MOST = 2 * 1024 * 1024 + 65536  # as readahead.c LARGEST
gfx = os.path.abspath(os.path.join(proj, 'gfx'))


def choose(name):
    path = os.path.join(gfx, name + '.t3s')
    lines = open(path).read().split('\n')
    sizes = {}
    with tempfile.TemporaryDirectory() as d:
        for z in ('auto', 'none'):
            t3s = os.path.join(d, 'x.t3s')
            body = [l if not l.strip() or l.startswith('/') else os.path.join(gfx, l.strip()) for l in lines[1:]]
            open(t3s, 'w').write('\n'.join([re.sub(r'-z \w+', '-z ' + z, lines[0])] + body))
            out = os.path.join(d, 'x.t3x')
            subprocess.run([tex3ds, '-i', t3s, '-o', out], check=True, capture_output=True)
            data = open(out, 'rb').read()
            if z == 'none' and len(data) > MOST:
                sizes[z] = sizes['auto'] + 1
            else:
                sizes[z] = len(data) if z == 'auto' else len(pack(data))
    z = 'none' if sizes['none'] < sizes['auto'] else 'auto'
    head = re.sub(r'-z \w+', '-z ' + z, lines[0])
    if head != lines[0]:
        open(path, 'w').write('\n'.join([head] + lines[1:]))
    return z


def main():
    names = sorted(f[:-4] for f in os.listdir(gfx) if f.endswith('.t3s'))
    with ProcessPoolExecutor(int(sys.argv[3]) if len(sys.argv) > 3 else os.cpu_count()) as ex:
        picks = list(ex.map(choose, names, chunksize=20))
    print(picks.count('none'), 'packed,', picks.count('auto'), 'left to tex3ds')


if __name__ == '__main__':
    main()
