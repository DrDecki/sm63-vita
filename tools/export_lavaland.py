#!/usr/bin/env python3
"""Lethal Lava Land's objects (and the ones other courses share with it).

usage: export_lavaland.py <xfl_dir> <project_dir>

- "Flame Tower Clip": the "Flame Tower" it shows (4 pictures, 2 frames each,
  playing on their own) and, for each of the clip's 22 frames, the matrix of
  that picture (its tweens worked out like Flash does) and its "body" (a
  Lineless Movieclip, 56.5 x 56.5, its bottom middle at its origin);
- "Sinking Lava Pl GFX & Ground" (linkage SinkingLavaGround): its 27 frames,
  each one both the picture of a "Sinking Lava Platform Code" (its clip,
  gotoAndStop(frame)) and the ground it attaches to Platforms (a ShapeMask).

Writes gfx/lavaland/*.png, gfx/lavaland.t3s and source/lavaland_sprites.h.
Running it again gives the same result.
"""
import sys, os, io, hashlib, math
import cairo
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
from export_mansion import render

NS = X.NS
FLAME_CLIP = 'Effects/Lava-Fire/Flame Tower Clip'
FLAME = 'Flame Tower'
SINK = 'Course Items-PL/Various Platforms/Themed PL/Sinking Lava Pl GFX & Ground'
SKEL = 'Enemies/Normal/G-Z/Skelegoon/'
CANNON = 'Course Clips/Enemy Blast Cannon'
BLARG = 'Enemies/Normal/A-F/Blarg/Blarg Clip'
V56 = 'Course Clips/5 - Lethal Lava Land/Volcano (5,6)/'
S23 = 'Course Clips/5 - Lethal Lava Land/Sides (2,3)/'
F14 = 'Course Clips/5 - Lethal Lava Land/Front-Back (1,4)/'
ERUPTION = F14 + '5-4 Volcano Eruption FGFX'


def ink_at(x, sym, f):
    """the ink box (x, y, w, h, floats) of a symbol's frame"""
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    r = X.Renderer(x)
    r.origin = (1, 1, 0, 0)
    r.symbol(cairo.Context(rec), X.norm(sym), f)
    return X.ink_box(rec)
# "Skeleton Goonie Clip" (at the code's origin): "flying" shows the Fly clip at (0, 1)
# (18 frames, playing), "run" the No wings Running one at (-4, -5), "gone" Goonie
# Gone at (-4, -3); the bones it scatters ("Skeleton Goonie Bone")
SKELETON = [('fly', SKEL + 'Skeleton Goonie Fly', range(18), (0, 1)),
            ('run', SKEL + 'Skeleton Goonie No wings Running', range(6), (-4, -5)),
            ('gone', 'Goonie Gone', range(2), (-4, -3)),
            ('bone', 'Skeleton Goonie Bone', [0], (0, 0))]


def layer_matrices(x, sym, layer_name, n):
    """per frame of the symbol: the matrix (a, b, c, d, tx, ty) of the one instance
    of the layer, tweens worked out, or None where the layer is empty"""
    root = x.symbol(X.norm(sym))
    layer = [l for l in root.iter(NS + 'DOMLayer') if l.get('name') == layer_name][0]
    frames = list(layer.find(NS + 'frames'))
    out = []
    for f in range(n):
        m = None
        for k, fr in enumerate(frames):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if not i <= f < i + d:
                continue
            els = fr.find(NS + 'elements')
            insts = [e for e in (els if els is not None else []) if e.tag == NS + 'DOMSymbolInstance']
            if not insts:
                break
            el = insts[0]
            over = {}
            if fr.get('tweenType') == 'motion' and f > i and k + 1 < len(frames):
                t = (f - i) / d
                e = float(fr.get('acceleration', 0)) / 100
                X.tween(x, over, fr, frames[k + 1], t - e * t * (1 - t))  # Flash: negative eases out
            mm = over.get(el) or X.matrix_of(el)
            m = (mm.xx, mm.yx, mm.xy, mm.yy, mm.x0, mm.y0)
            break
        out.append(m)
    return out


def mask(x, name, frame):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    r = X.Renderer(x, mask_mode=True)
    r.origin = (1, 1, 0, 0)
    r.symbol(cairo.Context(rec), name, frame)
    ex = X.ink_box(rec)
    x0, y0 = math.floor(ex[0]), math.floor(ex[1])
    w, h = max(1, math.ceil(ex[0] + ex[2]) - x0), max(1, math.ceil(ex[1] + ex[3]) - y0)
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    c = cairo.Context(s)
    c.set_antialias(cairo.ANTIALIAS_NONE)
    c.translate(-x0, -y0)
    r = X.Renderer(x, mask_mode=True)
    r.origin = (1, 1, x0, y0)
    r.symbol(c, name, frame)
    buf = io.BytesIO()
    s.write_to_png(buf)
    a = Image.open(io.BytesIO(buf.getvalue())).convert('RGBA').getchannel('A')
    if a.getbbox() is None:
        # a bitmap alone (mask mode leaves them out): its alpha
        png, x0, y0 = render(x, name, frame)
        a = Image.open(io.BytesIO(png)).convert('RGBA').getchannel('A').point(lambda v: 255 if v >= 128 else 0)
    box = a.getbbox() or (0, 0, 1, 1)
    part = a.crop(box).point(lambda v: 255 if v else 0).convert('1')
    return x0 + box[0], y0 + box[1], part.size[0], part.size[1], part.tobytes()


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'lavaland')
    os.makedirs(outdir, exist_ok=True)
    for old in os.listdir(outdir):
        os.remove(os.path.join(outdir, old))
    images, frames = {}, []

    def add(sym, f, at=(0, 0)):
        png, ox, oy = render(x, sym, f, {'at': at} if at != (0, 0) else None)
        key = hashlib.sha1(png + bytes(f'{ox},{oy}', 'ascii')).hexdigest()
        if key not in images:
            images[key] = len(frames)
            fn = f'lavaland_{len(frames):03d}.png'
            with open(os.path.join(outdir, fn), 'wb') as fh:
                fh.write(png)
            frames.append((fn, ox, oy))
        return images[key]

    flame = [add(FLAME, f) for f in (0, 2, 4, 6)]
    sink = [add(SINK, f) for f in range(27)]
    skel = {n: [add(sym, f, at) for f in frs] for n, sym, frs, at in SKELETON}
    # the volcano's eruption (5-4): the rocks it throws ("5-4VolFire4": 5-4VolRockFrame,
    # a frame at random) and the big one of the FGFX's Layer 4 (the same picture moved)
    rocks = [add(F14 + '5-4VolRockFrame', f) for f in range(6)]
    big = add(ERUPTION, 1)
    b1 = ink_at(x, ERUPTION, 1)
    big_at = []
    for f in range(98):
        b = ink_at(x, ERUPTION, f) if f else None
        big_at.append((b[0] - b1[0], b[1] - b1[1]) if b and b[2] > 0 else None)
    with open(os.path.join(proj, 'gfx', 'lavaland.t3s'), 'w') as f:
        f.write('--atlas -f etc1a4 -z auto\n' + ''.join(f'lavaland/{fn}\n' for fn, *_ in frames))

    # lavaland2 (one atlas is one texture): the Enemy Blast Cannon's 200 frames, Blarg's 32
    out2 = os.path.join(proj, 'gfx', 'lavaland2')
    os.makedirs(out2, exist_ok=True)
    for old in os.listdir(out2):
        os.remove(os.path.join(out2, old))
    images2, frames2 = {}, []

    def add2(sym, f):
        png, ox, oy = render(x, sym, f)
        key = hashlib.sha1(png + bytes(f'{ox},{oy}', 'ascii')).hexdigest()
        if key not in images2:
            images2[key] = len(frames2)
            fn = f'lavaland2_{len(frames2):03d}.png'
            with open(os.path.join(out2, fn), 'wb') as fh:
                fh.write(png)
            frames2.append((fn, ox, oy))
        return images2[key]

    cannon = [add2(CANNON, f) for f in range(200)]
    blarg = [add2(BLARG, f) for f in range(32)]
    lava56 = add2(V56 + '5-6FrontLava', 0)
    switch55 = add2(V56 + '5-5SwitchGFXClip', 0)
    # M2-1's and M2-3's platforms of the same kind ("M2-1 Switch PL 1", "M2-3SwitchGFX"):
    # too big for lavaland2, an atlas of their own, at half size
    out3 = os.path.join(proj, 'gfx', 'switchpl')
    os.makedirs(out3, exist_ok=True)
    spl = []
    for i, (sym, f) in enumerate((('Course Clips/M - Mini Courses/M2 - Wet Dry World/M2-1 Switch PL 1', 1), ('M2-3SwitchGFX', 1))):
        png, ox, oy = render(x, sym, f)
        im = Image.open(io.BytesIO(png))
        im = im.resize(((im.width + 1) // 2, (im.height + 1) // 2), Image.LANCZOS)
        im.save(os.path.join(out3, f'switchpl_{i}.png'))
        spl.append((ox / 2, oy / 2))
    with open(os.path.join(proj, 'gfx', 'switchpl.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\nswitchpl/switchpl_0.png\nswitchpl/switchpl_1.png\n')
    # 5-2's turning ground (722 x 722): an atlas of its own
    png, wx, wy = render(x, S23 + '5-2 Spinning Ground GFX', 0)
    with open(os.path.join(proj, 'gfx', 'wheel52.png'), 'wb') as fh:
        fh.write(png)
    with open(os.path.join(proj, 'gfx', 'wheel52.t3s'), 'w') as f:
        f.write('-f etc1a4 -z auto\nwheel52.png\n')
    with open(os.path.join(proj, 'gfx', 'lavaland2.t3s'), 'w') as f:
        f.write('--atlas -f etc1a4 -z auto\n' + ''.join(f'lavaland2/{fn}\n' for fn, *_ in frames2))

    L = ["// Lethal Lava Land's objects, generated by tools/export_lavaland.py",
         '#ifndef LAVALAND_SPRITES_H', '#define LAVALAND_SPRITES_H', '', '#include "sprite.h"',
         '#include "platform_masks.h"', '']
    L.append('static const SpriteFrame lavaland_frames[] = {')
    L += [f'\t{{{i}, {ox}, {oy}}},' for i, (_, ox, oy) in enumerate(frames)]
    L.append('};')
    L.append(f'static const u16 lavaland_flame[] = {{{", ".join(map(str, flame))}}};')
    L.append(f'static const u16 lavaland_sink[] = {{{", ".join(map(str, sink))}}};')
    L += [f'static const u16 lavaland_skel_{n}[] = {{{", ".join(map(str, v))}}};' for n, v in skel.items()]
    L.append(f'static const u16 lavaland_rocks[6] = {{{", ".join(map(str, rocks))}}};')
    L.append(f'#define LAVALAND_BIG_ROCK {big} // the eruption\'s big rock, as on its frame 1')
    L.append('// where it is on each frame of the eruption, from there (NAN: not shown)')
    L.append('static const float volcano_rock[98][2] = {')
    L += ['\t{NAN, NAN},' if a is None else f'\t{{{a[0]:.2f}f, {a[1]:.2f}f}},' for a in big_at]
    L.append('};')
    # the Flame Tower Clip's frames: the picture's matrix (a, b, c, d, tx, ty; a = 0
    # where there is none) and the body (a, d, tx, ty; a = 0 where there is none)
    pic = layer_matrices(x, FLAME_CLIP, 'Layer 1', 22)
    body = layer_matrices(x, FLAME_CLIP, 'Layer 3', 22)
    L.append('typedef struct { float a, b, c, d, tx, ty, ba, bd, btx, bty; } FlameFrame;')
    L.append('static const FlameFrame flame_frames[22] = {')
    for p, b in zip(pic, body):
        p = p or (0, 0, 0, 0, 0, 0)
        b = (b[0], b[3], b[4], b[5]) if b else (0, 0, 0, 0)
        L.append('\t{' + ', '.join(f'{float(v):.4f}f'.rstrip('0').replace('.f', '.0f') for v in p + b) + '},')
    L.append('};')
    L.append('static const SpriteFrame lavaland2_frames[] = {')
    L += [f'\t{{{i}, {ox}, {oy}}},' for i, (_, ox, oy) in enumerate(frames2)]
    L.append('};')
    L.append(f'static const u16 lavaland2_cannon[200] = {{{", ".join(map(str, cannon))}}};')
    L.append(f'static const u16 lavaland2_blarg[32] = {{{", ".join(map(str, blarg))}}};')
    L.append(f'#define LAVALAND2_LAVA56 {lava56} // 5-6FrontLava')
    L.append(f'#define LAVALAND2_SWITCH55 {switch55} // 5-5SwitchGFXClip')
    L.append('// gfx/switchpl.t3s: "M2-1 Switch PL 1" and "M2-3SwitchGFX", at half size')
    L.append('static const SpriteFrame switchpl_frames[] = {' + ', '.join(f'{{{i}, {math.floor(ox)}, {math.floor(oy)}}}' for i, (ox, oy) in enumerate(spl)) + '};')
    # its ground: "M2-3SwitchGround" (in M2-3Ground), its frame 0 while SwitchPL
    mx, my, w, h, data = mask(x, 'M2-3SwitchGround', 0)
    L.append('static const u8 mask_spl23_bits[] = {' + ', '.join(str(b) for b in data) + '};')
    L.append(f'static const ShapeMask mask_spl23 = {{{mx}, {my}, {w}, {h}, mask_spl23_bits}};')
    # its ground, "M2-1-SPL1" (attached to Platforms at 0, 0)
    mx, my, w, h, data = mask(x, X.norm('Course Clips/M - Mini Courses/M2 - Wet Dry World/M2-1 SPL1 Ground'), 0)
    L.append('static const u8 mask_spl21_bits[] = {' + ', '.join(str(b) for b in data) + '};')
    L.append(f'static const ShapeMask mask_spl21 = {{{mx}, {my}, {w}, {h}, mask_spl21_bits}};')
    # 5-6's rising lava: what burns (its Lava layer) and the ground under it (Platforms)
    for cn, sym in (('mask_lava56', '5-6 Lava lava'), ('mask_lava56_ground', '5-6 Lava Ground'),
                    ('mask_switch55', '5-5SwitchGFXClip')):
        mx, my, w, h, data = mask(x, X.norm(V56 + sym), 0)
        L.append(f'static const u8 {cn}_bits[] = {{' + ', '.join(str(b) for b in data) + '};')
        L.append(f'static const ShapeMask {cn} = {{{mx}, {my}, {w}, {h}, {cn}_bits}};')
    # Blarg's body per frame (a, d, tx, ty; a = 0 where there is none)
    L.append('static const float blarg_body[32][4] = {')
    for b in layer_matrices(x, BLARG, 'Layer 3', 32):
        b = (b[0], b[3], b[4], b[5]) if b else (0, 0, 0, 0)
        L.append('\t{' + ', '.join(f'{float(v):.4f}f' for v in b) + '},')
    L.append('};')
    L.append(f'#define WHEEL52_X {wx} // its top-left corner from its origin')
    L.append(f'#define WHEEL52_Y {wy}')
    mx, my, w, h, data = mask(x, X.norm(S23 + '5-2 Spinning Ground Code'), 1)
    L.append('static const u8 mask_wheel52_bits[] = {' + ', '.join(str(b) for b in data) + '};')
    L.append(f'static const ShapeMask mask_wheel52 = {{{mx}, {my}, {w}, {h}, mask_wheel52_bits}};')
    names = []
    for f in range(27):
        mx, my, w, h, data = mask(x, X.norm(SINK), f)
        cn = f'mask_sink_{f + 1}'
        L.append(f'static const u8 {cn}_bits[] = {{' + ', '.join(str(b) for b in data) + '};')
        L.append(f'static const ShapeMask {cn} = {{{mx}, {my}, {w}, {h}, {cn}_bits}};')
        names.append('&' + cn)
    L.append('static const ShapeMask *const mask_sink[27] = {' + ', '.join(names) + '};')
    L.append('')
    with open(os.path.join(proj, 'source', 'lavaland_sprites.h'), 'w') as f:
        f.write('\n'.join(L) + '#endif\n')
    print(f'lavaland: {len(frames)} images')


if __name__ == '__main__':
    main()
