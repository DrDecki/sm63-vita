#!/usr/bin/env python3
"""The scenery at a higher resolution, for ports to other machines.

usage: export_hires.py <xfl_dir> <project_dir> <out_dir> <scale> [room | background ...]
   eg: export_hires.py Super-Mario-63/Super_Mario_63_2010 . hires 2.5 1-1 1-FarBG

Draws the rooms and the backgrounds of source/rooms.c again from the XFL project
(everything when none is named) and cuts them into the tiles rooms.c lists:
<out_dir>/<name>.png is gfx/<name>.png, <scale> times as big. Positions stay the
ones of rooms.c: draw a tile at (x, y) with its size divided by <scale>. A tile is
256 * <scale> pixels, which has to be a whole number.

What the original draws with shapes gets sharper. What it has as bitmaps (most
characters, blocks, trees) has no bigger version in the source release, the edges
of those are smoothed (vita/tools/smooth.py). Nothing in <project_dir> is changed.
"""
import io, multiprocessing, os, re, sys
import cairo
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'vita', 'tools'))
import smooth
import export_rooms as E
import xflrender as X
from export_decor import BG816

Image.MAX_IMAGE_PIXELS = None
LAYERS = ('BackGFX', 'FrontGFX')
# {background: (clip, frame, clips in it)}: 2-1MidBG as with the original's high
# background quality, its snowman included. They have scripts, which xflrender takes
# for objects of the game: taken out of the copy in memory
BG_CLIPS = {'2-1MidBG': ('2-1MidBGTint', 1, ('2-1SnowmanDisappearance',))}
# clips left out of a background: the game draws them over it, moving (decor.c)
BG_SKIP = {'8-16BG': tuple(b[1] for b in BG816)}
TILES = r'static const RoomTile (\w+)_tiles\[\] = \{\n(.*?)\n\};'
BG = r'static const RoomBackground bg_\w+ = \{"([^"]+)", (-?\d+), (-?\d+), (\w+)_tiles'
ROOM = r'\{"([^"]+)", (\d+), (\d+), (-?\d+), (-?\d+), (?:"[^"]*"|NULL), (?:"[^"]*"|NULL),\s*(\w+)_tiles'


def jobs(proj):
    """[(kind, id, (x0, y0, w, h), {layer: frame}, tiles)] of source/rooms.c"""
    src = open(os.path.join(proj, 'source', 'rooms.c'), encoding='utf-8').read()
    tiles = {n: [(t[0], int(t[1]), int(t[2]), int(t[3])) for t in re.findall(r'\{"(\w+)", (\d+), (\d+), (\d+)\}', b)]
             for n, b in re.findall(TILES, src, re.S)}
    out = []
    for name, ox, oy, arr in re.findall(BG, src):
        out.append(('bg', name, (-int(ox), -int(oy), 0, 0), {}, tiles[arr]))
    for room, w, h, ox, oy, arr in re.findall(ROOM, src):
        frames = dict(E.ROOM_FRAMES.get(room, {}))
        for tag, _, _, _, f in E.VARIANTS.get(room, []):
            if arr == f'{E.c_name(room)}_{tag}':
                frames.update(f)
        out.append(('room', room, (-int(ox), -int(oy), int(w), int(h)), frames, tiles[arr]))
    return out


def cut(img, tiles, outdir, scale, done):
    side = int(E.TILE * scale)
    n = 0
    for name, x, y in tiles:
        if name in done:
            continue
        done.add(name)
        px, py = int(x * scale), int(y * scale)
        img.crop((px, py, px + side, py + side)).save(os.path.join(outdir, name + '.png'))
        n += 1
    return n


def draw(xfl, room, name, bounds, frame, scale):
    X.ROOM = room
    buf = io.BytesIO()
    X.render(xfl, name, bounds, buf, scale=scale, frame=frame)
    return Image.open(buf).convert('RGBA')


def draw_background(xfl, name, x0, y0, tiles, scale):
    w = max(t[1] for t in tiles) + E.TILE
    h = max(t[2] for t in tiles) + E.TILE
    sym = xfl.linkage.get(name) or name
    root = xfl.symbol(sym)  # the copy in memory
    clip, clip_frame, inside = BG_CLIPS.get(name, (None, 0, ()))
    for el in list(root.iter(X.NS + 'DOMSymbolInstance')):
        item = X.norm(el.get('libraryItemName'))
        if clip and item.endswith(clip):
            el.set('symbolType', 'graphic')
            el.set('loop', 'single frame')
            el.set('firstFrame', str(clip_frame))
        if any(n in item for n in BG_SKIP.get(name, ())):
            el.getparent().remove(el)
    if clip:
        for s in xfl.symbols:
            if s.endswith((clip,) + inside):
                for code in list(xfl.symbol(s).iter(X.NS + 'Actionscript')):
                    code.getparent().remove(code)
    return draw(xfl, None, sym, (x0, y0, w, h), None, scale)


def draw_layer(xfl, room, layer, bounds, frame, scale):
    lower = {k.lower(): v for k, v in xfl.linkage.items()}
    name = xfl.linkage.get(room + layer) or lower[(room + layer).lower()]
    return draw(xfl, room, name, bounds, X.LAYER_FRAMES.get(room + layer) if frame is None else frame, scale)


class SmoothXFL(X.XFL):
    def image(self, name):
        new = name not in self.imgcache
        img = super().image(name)
        if new and img is not None and img.get_format() in (cairo.FORMAT_ARGB32, cairo.FORMAT_RGB24):
            img.flush()
            w, h = img.get_width(), img.get_height()
            a = np.ndarray((h, w, 4), np.uint8, img.get_data(), strides=(img.get_stride(), 4, 1)).astype(np.uint16)
            if img.get_format() == cairo.FORMAT_RGB24:
                a[..., 3] = 255
            k = np.maximum(a[..., 3:], 1)
            a = smooth.twice(np.dstack([np.minimum(255, (a[..., 2::-1] * 255 + k // 2) // k), a[..., 3]]), True).astype(np.uint16)
            a = np.dstack([(a[..., 2::-1] * a[..., 3:] + 127) // 255, a[..., 3]]).astype(np.uint8)
            img = cairo.ImageSurface(cairo.FORMAT_ARGB32, 2 * w, 2 * h)
            np.ndarray((2 * h, 2 * w, 4), np.uint8, img.get_data(), strides=(img.get_stride(), 4, 1))[:] = a
            img.mark_dirty()
            img.set_device_scale(2, 2)
            self.imgcache[name] = img
        return img


xfl = None


def work(job):
    (kind, name, bounds, frames, tiles), outdir, scale = job
    if kind == 'bg':
        n = cut(draw_background(xfl, name, bounds[0], bounds[1], tiles, scale), [t[:3] for t in tiles], outdir, scale, set())
        return f'background {name}: {n} tiles'
    done, n = set(), 0
    for li, layer in enumerate(LAYERS):
        mine = [t[:3] for t in tiles if t[3] == li]
        if mine:
            n += cut(draw_layer(xfl, name, layer, bounds, frames.get(layer), scale), mine, outdir, scale, done)
    return f'{name}: {n} tiles'


def init(root):
    global xfl
    xfl = SmoothXFL(root)


def main():
    if len(sys.argv) < 5:
        raise SystemExit(__doc__)
    root, proj, outdir, scale, wanted = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4]), sys.argv[5:]
    if scale <= 0 or E.TILE * scale != int(E.TILE * scale):
        raise SystemExit(f'{E.TILE} * {scale} is not a whole number of pixels')
    todo = jobs(proj)
    unknown = set(wanted) - {j[1] for j in todo}
    if unknown:
        raise SystemExit('not in rooms.c: ' + ', '.join(sorted(unknown)))
    if wanted:
        todo = [j for j in todo if j[1] in wanted]
    os.makedirs(outdir, exist_ok=True)
    # a tile shared by several rooms (dedup_tiles.py) is drawn once, with the one it's
    # named after if it can be
    own = {('bg_' if j[0] == 'bg' else '') + E.c_name(j[1]).removeprefix('r' if j[0] == 'bg' else ''): i
           for i, j in enumerate(todo)}
    owner = {}
    for i, j in enumerate(todo):
        for t in j[4]:
            o = own.get(re.sub(r'(_(back|front)(_[a-z]\w*?)?)?_\d+_\d+$', '', t[0]))
            if t[0] not in owner or o == i:
                owner[t[0]] = i
    left = []
    for i, (kind, name, bounds, frames, tiles) in enumerate(todo):
        mine = [t for t in tiles if owner[t[0]] == i]
        if mine:
            left.append(((kind, name, bounds, frames, mine), outdir, scale))
    with multiprocessing.Pool(min(4, os.cpu_count()), init, (root,)) as pool:
        for line in pool.imap(work, left):
            print(line, flush=True)
    print(f'{len(owner)} pictures in {outdir}')


if __name__ == '__main__':
    main()
