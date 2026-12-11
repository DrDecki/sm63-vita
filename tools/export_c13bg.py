"""C-13's sling star cinema ("C-13 BG" and "C-13 Far BG", played by "C-13 Sling
Star Path" on its frame 64).

- "C-13 Far BG": a sky (Layer 2) and dark pillars (Layer 1) that go down when
  the clip plays. The room's background "C-13FarBG" is drawn again without the
  pillars (its tiles and its entry in source/rooms.c), and the pillars become
  sprites, one per group of columns.
- "C-13 BG": the room's background "C-13BG" is "C-13 BC Graphic" alone (Bowser's
  castle, moved by c13bg.c); "C-13 Meteor (Graphic)" (its "Meteor Clip" and its
  red lines apart, the clip turns) and Mario spinning away
  ("SlingStar Mario Spin Slow", 16 frames, without and with FLUDD, half size)
  are sprites.

usage: export_c13bg.py <xfl_dir> <project_dir>

Writes gfx/c13far/*.png, gfx/c13far.t3s (the pillars), gfx/c13bg/*.png,
gfx/c13bg.t3s, source/c13bg_sprites.h and the
"C-13FarBG" tiles. Running it again gives the same result.
"""
import sys, os, io, re, math, hashlib
import cairo
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import scan_rooms
import export_rooms as E
import export_doors as D

P = 'Course Clips/C - Castle/Castle Inside/Section C & D/'
FAR = P + 'C-13 Far BG'
METEOR = P + 'C-13 Meteor (Graphic)'
BALL = 'Effects/Meteor Clip'
SPIN = 'Char/SlingStar Mario Spin Slow'
SPIN_SCALE = 0.5

# the layers drawn of these symbols (the others: all)
only_layers = {}
_layer = X.Renderer.layer


def layer(self, ctx, L, frame, path):
    if path and X.norm(path[-1]) in only_layers and L.get('name') not in only_layers[X.norm(path[-1])]:
        return
    _layer(self, ctx, L, frame, path)


X.Renderer.layer = layer


class SpinRenderer(D.Renderer):
    def __init__(self, x, hover):
        super().__init__(x, hover=hover)
        self.skip_names = ('Door Lock', 'Wing Code')


def image(rec):
    ex, ey, ew, eh = X.ink_box(rec)
    if ew <= 0:
        return None
    x0, y0 = math.floor(ex), math.floor(ey)
    w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    c = cairo.Context(surf)
    c.set_source_surface(rec, -x0, -y0)
    c.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    return Image.open(buf).convert('RGBA'), x0, y0


def record(x, name, frame, r, scale=1):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.scale(scale, scale)
    r.symbol(ctx, name, frame)
    return rec


def columns(img):
    """the image cut where whole columns are empty: [(crop, dx)]"""
    a = img.getchannel('A').load()
    used = [any(a[i, j] for j in range(img.height)) for i in range(img.width)]
    out, i = [], 0
    while i < img.width:
        if not used[i]:
            i += 1
            continue
        k = i
        while k < img.width and used[k]:
            k += 1
        part = img.crop((i, 0, k, img.height))
        bb = part.getbbox()
        out.append((part.crop(bb), i + bb[0], bb[1]))
        i = k
    return out


def main():
    xfl_dir, proj = sys.argv[1:3]
    x = X.XFL(xfl_dir)
    atlases = {}  # name -> (frames, keys, tables)
    for name in ('c13far', 'c13bg'):
        outdir = os.path.join(proj, 'gfx', name)
        os.makedirs(outdir, exist_ok=True)
        for f in os.listdir(outdir):
            if f.endswith('.png'):
                os.remove(os.path.join(outdir, f))
        atlases[name] = ([], {}, {})

    def add(img, ox, oy, atlas='c13bg'):
        frames, keys, _ = atlases[atlas]
        outdir = os.path.join(proj, 'gfx', atlas)
        buf = io.BytesIO()
        img.save(buf, 'PNG')
        key = hashlib.sha1(buf.getvalue() + f'{ox},{oy}'.encode()).hexdigest()
        if key not in keys:
            keys[key] = len(frames)
            png = f'{atlas}_{len(frames):03d}.png'
            img.save(os.path.join(outdir, png))
            frames.append((png, ox, oy))
        return keys[key]

    # the pillars, frame 0 (they move with the shape's ty)
    only_layers[FAR] = ('Layer 1',)
    img, x0, y0 = image(record(x, FAR, 0, X.Renderer(x)))
    atlases['c13far'][2]['pillars'] = [add(p, x0 + dx, y0 + dy, 'c13far') for p, dx, dy in columns(img)]
    tables = atlases['c13bg'][2]
    # the meteor, placed by C-13 BG's tween: its ball ("Meteor Clip", turned and
    # scaled by c13bg.c as the graphic's tween does) and the red lines under it
    img, x0, y0 = image(record(x, BALL, 0, X.Renderer(x)))
    tables['meteor'] = [add(img, x0, y0)]
    only_layers[METEOR] = ('Layer 2',)
    img, x0, y0 = image(record(x, METEOR, 0, X.Renderer(x)))
    tables['meteor_lines'] = [add(img, x0, y0)]
    # Mario, half size (drawn at most at 0.5 of the clip)
    for hover in (False, True):
        idx = []
        for f in range(X.symbol_length(x, SPIN)):
            img, x0, y0 = image(record(x, SPIN, f, SpinRenderer(x, hover), SPIN_SCALE))
            idx.append(add(img, x0, y0))
        tables['spin_' + ('hover' if hover else 'none')] = idx

    # the sky without the pillars: the room's background again
    only_layers[FAR] = ('Layer 2', 'Layer 3')
    scan_rooms.init(xfl_dir)
    cid, ox, oy, tiles = E.export_background(proj, 'C-13FarBG')
    rooms = os.path.join(proj, 'source', 'rooms.c')
    src = open(rooms).read()
    block = [f'static const RoomTile {cid}_tiles[] = {{'] + [f'\t{{"{n}", {tx}, {ty}, 0}},' for n, tx, ty in tiles] + \
            ['};', f'static const RoomBackground {cid} = {{"C-13FarBG", {ox}, {oy}, {cid}_tiles, {len(tiles)}}};']
    src, n = re.subn(r'static const RoomTile %s_tiles\[\] = \{.*?\nstatic const RoomBackground %s = [^\n]*' % (cid, cid),
                     '\n'.join(block), src, flags=re.S)
    assert n == 1
    open(rooms, 'w').write(src)

    with open(os.path.join(proj, 'source', 'c13bg_sprites.h'), 'w') as f:
        f.write('// C-13\'s sling star cinema, generated by tools/export_c13bg.py: offsets from\n'
                '// the clip\'s origin (the spin\'s at half size). gfx/c13far.t3x: the Far BG\'s\n'
                '// pillars, there while the room is; gfx/c13bg.t3x: the rest, while it plays.\n')
        f.write('#ifndef C13BG_SPRITES_H\n#define C13BG_SPRITES_H\n\n#include "sprite.h"\n')
        for atlas, (frames, _, tables) in atlases.items():
            with open(os.path.join(proj, 'gfx', atlas + '.t3s'), 'w') as t:
                t.write('--atlas -f rgba8888 -z auto\n')
                for png, _, _ in frames:
                    t.write(f'{atlas}/{png}\n')
            f.write(f'\nstatic const SpriteFrame {atlas}_frames[] = {{\n')
            for i, (_, ox, oy) in enumerate(frames):
                f.write(f'\t{{{i}, {ox}, {oy}}},\n')
            f.write('};\n')
            for name, idx in tables.items():
                f.write(f'#define C13BG_{name.upper()}_FRAMES {len(idx)}\n')
                f.write(f'static const short c13bg_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        f.write('\n#endif\n')
    print({a: len(v[0]) for a, v in atlases.items()}, 'images', {k: len(v) for k, v in tables.items()}, 'far tiles', len(tiles))


if __name__ == '__main__':
    main()
