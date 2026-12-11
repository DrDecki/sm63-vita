"""Renders the castle's doors and Mario going through them or into a painting
into their own atlas (gfx/doors.t3s) and source/door_sprites.h.

- "Main Door Clip": the door on its frames 4 to 45 ("play": it opens on 9 to
  15 and closes on 33 to 39), for each look of "Castle Door Doors" (doortype
  1 to 6), without its lock; the locks ("Door Lock", gotoAndStop(keytype))
  apart, as they sit on the closed door.
- "Star Door": its two halves slide apart from its "play" frame (4) and close
  again up to frame 37 (the closed door is in the room's tiles), in its own
  atlas (gfx/stardoor.t3s).
- "Mario (none) door" (Mario Main "Door"): he turns his back and walks in.
- "Mario (none) Painting" (Mario Main "Painting"): he turns and jumps in.
- "Mario WarpPipe Clip" (Mario Main "WarpPipe"): he turns to the front and sinks.
- "Mario Exit Painting" (Mario Main "ExitPainting"), frames 0 to 70: back in the
  castle after a Shine, he jumps out of the painting and holds it up.
- "Mario Unlock Door" (Mario Main "UnlockDoor"): a locked door opened for the
  first time, with a Shine or, from frame 32 ("Item"), a Bowser key.
- "8-Front Door Animation" (Bowser's castle): one picture of its door (frame 0,
  "Bowser Door Super Large" mirrored), and the horizontal scale and shift of
  that picture on each of its frames (the door turns on its hinge); "Mario Big
  Door Animation" (Mario Main "BigDoor").
They are drawn without FLUDD and with the hover nozzle ("Fludd Backwards").
Mario's frames are placed from his feet, facing left, like the other atlases.

usage: export_doors.py <xfl_dir> <project_dir>
"""
import sys, os, io, math, hashlib
import cairo
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
from export_sprites import CHAR, MAIN, LUIGI_MAIN, find_instance, labels

C = 'Char/Mario CLIPS/'
DOORS = 'Course Items-PL/In-course Items/Transportation/Doors/'
DOOR = DOORS + 'Main Door Clip'
DOOR_FIRST, DOOR_LAST = 4, 45
STAR = DOORS + 'Star Door'
STAR_FIRST, STAR_LAST = 4, 37
STAR_SCALE = 0.7511  # all the Star Doors but one (C-12's, 1.1266)
DOOR_TYPES = 6     # the frames of "Castle Door Doors"
WALK_START = 7  # "Overworld Mario - 1" (walking, 18 frames) appears on this frame of the door animation
ANIMS = (('door', 75, C + 'Mario (none) door'), ('painting', 80, C + 'Mario (none) Painting'),
         ('pipe', 78, C + 'Mario WarpPipe Clip'),
         # back in the castle with a Shine (frames up to "end"), or with Bowser's key (130 to 254); never with FLUDD
         ('exit', 88, 'Char/Mario Exit Painting', 255),
         # a locked door opened for the first time (Mario Main "UnlockDoor"): frames 0 to
         # 31 with the Shine, 32 to 83 ("Item") with a key held up (_root.heldItemObtained)
         ('unlock', 87, 'Mario Unlock Door'),
         # Bowser's castle's big doors ("8-Front Door Animation"): Mario Main "BigDoor"
         ('bigdoor', 79, C + 'Mario Big Door Animation'))
# "Mario Item Clip": gotoAndStop(_root.heldItemObtained), one frame per item; the keys
# have two "Shine Light Effect" behind them (Layer 1, drawn over Layer 2) that turn
ITEM = C + 'Mario Item Clip'
ITEMS = ('BowserKeyA', 'BowserKeyB', 'lvl4keyA', 'lvl4keyB', 'lvl8keyA', 'lvl8keyB', 'lvl8keyC', 'lvl8keyD',
         'GreenStar', 'RedStar', 'BlueStar')
# Luigi's own clips, on the frames of "Luigi Main" with the same labels; the original
# has no Luigi for "UnlockDoor" (Luigi Main shows "Mario Unlock Door" too)
LUIGI_ANIMS = ('door', 'painting', 'pipe', 'exit', 'bigdoor')
# "Luigi Exit Painting" is 3 frames shorter than Mario's: its tween from 150 to 166
# is Mario's 150 to 169; it is indexed here by Mario's frames (castle.c's timeline)
def luigi_exit_frame(f):
    return f if f < 150 else 150 + round((f - 150) * 16 / 19) if f < 169 else f - 3
LIGHT = 'Effects/Light Effects Folder/Shine Light Effect'
BIGDOOR = "Course Clips/8 - Bowser's Castle/Main Clips/8-Front Door Animation"
BIGDOOR_FRAMES = 100
BIGDOOR_WALK = 30   # "Overworld Mario - 1" walks in from this frame of "Mario Big Door Animation"


class Renderer(X.Renderer):
    """Picks the frames the clips' scripts would go to"""

    def __init__(self, x, hover=False, doortype=1, clock=0):
        super().__init__(x, skip_entities=False, skip_names=('Door Lock',), nearest=True)
        self.hover, self.doortype, self.clock = hover, doortype, clock
        self.item = None

    def symbol(self, ctx, name, frame=0, path=None):
        if name.endswith('Mario Item Clip'):
            # drawn apart (the item held up depends on _root.heldItemObtained): its place
            self.item = tuple(ctx.get_matrix())
            return
        if name.endswith('Fludd Front Code'):
            frame = 0 if self.hover else 3            # gotoAndStop(Fluddpow == "H" ? 1 : 4)
        elif name.split('/')[-1] == 'Fludd Backwards':  # not "Luigi Fludd Backwards"
            frame = 0 if self.hover else 3            # gotoAndStop(Fluddpow == "H" ? 1 : 4)
        elif name.endswith('Fludd Side') or name.endswith('Fludd Side Front'):
            frame = 0 if self.hover else 1            # nextFrame() without FLUDD
        elif name.endswith('Standing Clips'):
            frame = 2 if self.hover else 0            # gotoAndStop("M" + Fluddpow)
        elif name.endswith('Overworld Mario - 1') or name.endswith('Overworld Luigi - 1') or name.endswith('OVW Luigi - 1'):
            frame = (self.clock - WALK_START) % X.symbol_length(self.x, name)
        elif name.endswith('Castle Door Doors'):
            frame = self.doortype - 1                 # gotoAndStop(_parent.doortype)
        super().symbol(ctx, name, frame, path)


COLOR_KEYS = ('redMultiplier', 'greenMultiplier', 'blueMultiplier', 'alphaMultiplier',
              'redOffset', 'greenOffset', 'blueOffset', 'alphaOffset')
COLOR_DEFAULT = (1, 1, 1, 1, 0, 0, 0, 0)


def clip_color(x, name, frame):
    """The color transform of the clip's tweened instance on a frame, interpolated
    between its keyframes (xflrender only applies the alpha multipliers it finds)"""
    def color(fr):
        els = fr.find(X.NS + 'elements')
        el = None if els is None else next(iter(els.iter(X.NS + 'DOMSymbolInstance')), None)
        col = None if el is None else el.find(X.NS + 'color/' + X.NS + 'Color')
        return [float(col.get(k, d)) if col is not None else d for k, d in zip(COLOR_KEYS, COLOR_DEFAULT)]
    for layer in x.symbol(name).iter(X.NS + 'DOMLayer'):
        frames = list(layer.find(X.NS + 'frames'))
        for k, fr in enumerate(frames):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if not i <= frame < i + d or fr.find(X.NS + 'elements') is None or not len(fr.find(X.NS + 'elements')):
                continue
            c = color(fr)
            if fr.get('tweenType') == 'motion' and k + 1 < len(frames):
                c1, t = color(frames[k + 1]), (frame - i) / d
                c = [a + (b - a) * t for a, b in zip(c, c1)]
            if c != list(COLOR_DEFAULT):
                return c
    return None


def recolor(png, c):
    im = Image.open(io.BytesIO(png)).convert('RGBA')
    px = im.load()
    for j in range(im.height):
        for i in range(im.width):
            p = px[i, j]
            px[i, j] = tuple(max(0, min(255, round(p[k] * c[k] + c[k + 4]))) for k in range(4)) if p[3] else p
    buf = io.BytesIO()
    im.save(buf, 'PNG')
    return buf.getvalue()


def bigdoor_scales(x, layer_name):
    """(a, tx) of the big door's bitmap in one of its two layers on each frame,
    from its keyframes and motion tweens (Flash's ease: t - e/100 t (1 - t)):
    the bitmap's pixel u is at tx + a u (a = 0: none there)"""
    keys = []
    for layer in x.symbol(X.norm(BIGDOOR)).iter(X.NS + 'DOMLayer'):
        if layer.get('name') != layer_name:
            continue
        for fr in layer.find(X.NS + 'frames'):
            el = next(iter(fr.iter(X.NS + 'DOMBitmapInstance')), None)
            mm = el.find(X.NS + 'matrix/' + X.NS + 'Matrix') if el is not None else None
            a = (float(mm.get('a', 1)) if mm is not None else 1) if el is not None else 0
            tx = float(mm.get('tx', 0)) if mm is not None else 0
            keys.append((int(fr.get('index')), int(fr.get('duration', 1)), fr.get('tweenType') == 'motion',
                         float(fr.get('acceleration', 0)), a, tx))
    sa, stx = [], []
    for f in range(BIGDOOR_FRAMES):
        k = max(i for i in range(len(keys)) if keys[i][0] <= f)
        i0, d, tween, e, a, tx = keys[k]
        if tween and k + 1 < len(keys):
            t = (f - i0) / d
            t -= e / 100 * t * (1 - t)  # Flash's ease: negative eases out
            a += (keys[k + 1][4] - a) * t
            tx += (keys[k + 1][5] - tx) * t
        sa.append(a)
        stx.append(tx)
    return sa, stx


def draw(x, name, frame, base, r):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.transform(base)
    r.symbol(ctx, name, frame)
    ex, ey, ew, eh = X.ink_box(rec)
    if ew <= 0:
        return None
    x0, y0 = math.floor(ex), math.floor(ey)
    w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    c2 = cairo.Context(surf)
    c2.set_source_surface(rec, -x0, -y0)
    c2.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    return buf.getvalue(), x0, y0


def draw_pixels(x, name, frame, r, half=64):
    """draw() on a picture (the color filters only work on pixels), cropped"""
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, 2 * half, 2 * half)
    ctx = cairo.Context(surf)
    ctx.translate(half, half)
    r.symbol(ctx, name, frame)
    surf.flush()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    im = Image.open(io.BytesIO(buf.getvalue())).convert('RGBA')
    box = im.getchannel('A').getbbox()
    if not box:
        return None
    im = im.crop(box)
    buf = io.BytesIO()
    im.save(buf, 'PNG')
    return buf.getvalue(), box[0] - half, box[1] - half


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'doors')
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'):
            os.remove(os.path.join(outdir, f))
    images, frames = {}, []

    ldir = os.path.join(proj, 'gfx', 'ldoors')
    os.makedirs(ldir, exist_ok=True)
    for f in os.listdir(ldir):
        if f.endswith('.png'):
            os.remove(os.path.join(ldir, f))
    limages, lframes = {}, []

    def add(out, luigi=False):
        if out is None:
            return -1
        imgs, frs, d, pre = (limages, lframes, ldir, 'ldoors') if luigi else (images, frames, outdir, 'doors')
        key = hashlib.sha1(out[0] + bytes(f'{out[1]},{out[2]}', 'ascii')).hexdigest()
        if key not in imgs:
            imgs[key] = len(frs)
            png = f'{pre}_{len(frs):03d}.png'
            with open(os.path.join(d, png), 'wb') as fh:
                fh.write(out[0])
            frs.append((png, out[1], out[2]))
        return imgs[key]

    tables = {}
    ident = cairo.Matrix()
    for t in range(1, DOOR_TYPES + 1):
        tables[f'door{t}'] = [add(draw(x, DOOR, f, ident, Renderer(x, doortype=t))) for f in range(DOOR_FIRST, DOOR_LAST + 1)]
    # the lock of a closed door, by keytype (frame "none" is empty)
    lock = find_instance(x, DOOR, DOOR_FIRST, lambda e: X.norm(e.get('libraryItemName')) == DOORS + 'Door Lock')
    tables['lock'] = [add(draw(x, DOORS + 'Door Lock', f, X.matrix_of(lock), X.Renderer(x, skip_entities=False, nearest=True)))
                      for f in range(X.symbol_length(x, DOORS + 'Door Lock'))]

    item_place = []
    char_clip = X.matrix_of(find_instance(x, CHAR, 0, lambda e: e.get('name') == 'charClip'))
    for name, main_frame, clip, *last in ANIMS:
        inst = find_instance(x, MAIN, main_frame, lambda e: X.norm(e.get('libraryItemName')) == clip)
        base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
        for hover in ((False,) if last else (False, True)):
            idx = []
            for f in range(last[0] if last else X.symbol_length(x, clip)):
                clock = f - (BIGDOOR_WALK - WALK_START) if name == 'bigdoor' else f
                r = Renderer(x, hover=hover, clock=clock)
                out = draw(x, clip, f, base, r)
                if name == 'unlock' and not hover:
                    item_place.append(r.item)
                c = clip_color(x, clip, f)
                if out and c:
                    out = (recolor(out[0], c),) + out[1:]
                    if not Image.open(io.BytesIO(out[0])).getchannel('A').getbbox():
                        out = None
                idx.append(add(out))
            tables[f'{name}_{"hover" if hover else "none"}'] = idx

    # Luigi (char clip of "Char Main" frame 4), same frames as Mario's, in their own
    # atlas (gfx/ldoors.t3s, ldoor_frames, loaded when Luigi plays): tables l<name>
    lchar_clip = X.matrix_of(find_instance(x, CHAR, 4, lambda e: e.get('name') == 'charClip'))
    ml, ll = labels(x, MAIN), labels(x, LUIGI_MAIN)
    for name, main_frame, clip, *last in ANIMS:
        if name not in LUIGI_ANIMS:
            continue
        lab = max((k for k, v in ml.items() if v <= main_frame), key=lambda k: ml[k])
        lframe = ll[lab] + main_frame - ml[lab]
        inst = find_instance(x, LUIGI_MAIN, lframe, lambda e: 'Lineless' not in X.norm(e.get('libraryItemName')))
        lclip = X.norm(inst.get('libraryItemName'))
        base = cairo.Matrix.multiply(X.matrix_of(inst), lchar_clip)
        n = X.symbol_length(x, lclip)
        for hover in ((False,) if last else (False, True)):
            idx = []
            for f in range(last[0] if last else X.symbol_length(x, clip)):
                lf = luigi_exit_frame(f) if name == 'exit' else f
                if lf >= n:
                    idx.append(-1)
                    continue
                clock = lf - (BIGDOOR_WALK - WALK_START) if name == 'bigdoor' else lf
                out = draw(x, lclip, lf, base, Renderer(x, hover=hover, clock=clock))
                c = clip_color(x, lclip, lf)
                if out and c:
                    out = (recolor(out[0], c),) + out[1:]
                    if not Image.open(io.BytesIO(out[0])).getchannel('A').getbbox():
                        out = None
                idx.append(add(out, True))
            tables[f'l{name}_{"hover" if hover else "none"}'] = idx

    # the items held up, without their lights, and the light (tinted when drawn)
    tables['item'] = [add(draw_pixels(x, ITEM, f, X.Renderer(x, skip_entities=False, skip_names=('Shine Light Effect',))))
                      for f in range(len(ITEMS))]
    tables['itemlight'] = [add(draw_pixels(x, LIGHT, 0, X.Renderer(x, skip_entities=False)))]

    # the big door: its two leaves are the same bitmap ("Bowser Door Super Large",
    # 61 x 123, y -61.5 in the clip), each with its a and tx on each frame
    leaf = Image.open(os.path.join(sys.argv[1], 'LIBRARY', 'Course Items-PL', 'In-course Items', 'Transportation',
                                   'Doors', 'Bowser Door Super Large.png')).convert('RGBA')
    buf = io.BytesIO()
    leaf.save(buf, 'PNG')
    tables['bigpic'] = [add((buf.getvalue(), 0, -62))]
    big_a1, big_tx1 = bigdoor_scales(x, 'Layer 1')
    big_a2, big_tx2 = bigdoor_scales(x, 'Layer 2')

    # the Star Doors apart (gfx/stardoor.t3s, loaded in the rooms that have
    # one), at their placement's scale
    sdir = os.path.join(proj, 'gfx', 'stardoor')
    os.makedirs(sdir, exist_ok=True)
    for f in os.listdir(sdir):
        if f.endswith('.png'):
            os.remove(os.path.join(sdir, f))
    sframes, skeys, star = [], {}, []
    for fr in range(STAR_FIRST, STAR_LAST + 1):
        out = draw(x, STAR, fr, cairo.Matrix(STAR_SCALE, 0, 0, STAR_SCALE, 0, 0),
                   X.Renderer(x, skip_entities=False, nearest=True))
        key = hashlib.sha1(out[0] + bytes(f'{out[1]},{out[2]}', 'ascii')).hexdigest()
        if key not in skeys:
            skeys[key] = len(sframes)
            png = f'stardoor_{len(sframes):03d}.png'
            with open(os.path.join(sdir, png), 'wb') as fh:
                fh.write(out[0])
            sframes.append((png, out[1], out[2]))
        star.append(skeys[key])
    with open(os.path.join(proj, 'gfx', 'stardoor.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n')
        for png, _, _ in sframes:
            f.write(f'stardoor/{png}\n')

    with open(os.path.join(proj, 'gfx', 'ldoors.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n')
        for png, _, _ in lframes:
            f.write(f'ldoors/{png}\n')
    with open(os.path.join(proj, 'gfx', 'doors.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n')
        for png, _, _ in frames:
            f.write(f'doors/{png}\n')
    with open(os.path.join(proj, 'source', 'door_sprites.h'), 'w') as f:
        f.write('// The castle\'s doors and Mario going through them or into a painting,\n'
                '// generated by tools/export_doors.py. -1: nothing drawn on that frame.\n')
        f.write('#ifndef DOOR_SPRITES_H\n#define DOOR_SPRITES_H\n\n#include "sprite.h"\n\n')
        f.write('static const SpriteFrame door_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(frames):
            f.write(f'\t{{{i}, {ox}, {oy}}},\n')
        f.write('};\n\n')
        f.write('// Luigi\'s (gfx/ldoors.t3s): the tables door_anim_l*\n')
        f.write('static const SpriteFrame ldoor_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(lframes):
            f.write(f'\t{{{i}, {ox}, {oy}}},\n')
        f.write('};\n\n')
        f.write(f'#define DOOR_ANIM_FIRST {DOOR_FIRST} // the tables start on this frame of "Main Door Clip"\n')
        for name, idx in tables.items():
            f.write(f'#define DOOR_{name.upper()}_FRAMES {len(idx)}\n')
            f.write(f'static const short door_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        f.write('\n// "Mario Unlock Door": where "Mario Item Clip" is on each frame (in the same\n'
                '// space as Mario\'s pictures: x\' = sx x + tx, y\' = sx y + ty), sx = 0: not there\n')
        f.write('static const float door_item_place[][3] = {' + ', '.join(
            '{%.4ff, %.2ff, %.2ff}' % ((m[0], m[4], m[5]) if m else (0, 0, 0)) for m in item_place) + '};\n')
        f.write('// door_anim_item[]: ' + ', '.join(ITEMS) + '\n')
        f.write(f'\n// "8-Front Door Animation", frames 0 to {BIGDOOR_FRAMES - 1}: its two leaves, each\n'
                '// door_anim_bigpic[0] (a leaf, from its left edge) with its pixel u at tx + a u\n'
                '// (a = 0: not there)\n')
        f.write(f'#define DOOR_BIG_FRAMES {BIGDOOR_FRAMES}\n')
        for n, v in (('a1', big_a1), ('tx1', big_tx1), ('a2', big_a2), ('tx2', big_tx2)):
            f.write(f'static const float door_big_{n}[] = {{' + ', '.join(f'{w:.4f}f' for w in v) + '};\n')
        f.write(f'\n// "Star Door" (gfx/stardoor.t3x), drawn at {STAR_SCALE} of its size\n')
        f.write(f'#define DOOR_STAR_SCALE {STAR_SCALE}f\n')
        f.write('static const SpriteFrame stardoor_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(sframes):
            f.write(f'\t{{{i}, {ox}, {oy}}},\n')
        f.write('};\n')
        f.write(f'#define DOOR_STAR_FRAMES {len(star)}\n')
        f.write(f'static const short door_anim_star[] = {{{", ".join(map(str, star))}}};\n')
        f.write('\n#endif\n')
    print(len(frames), 'images', len(lframes), 'Luigi images', {k: len(v) for k, v in tables.items()}, len(sframes), 'star door images')


if __name__ == '__main__':
    main()
