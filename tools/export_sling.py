"""Sling Stars: Mario's "SlingStar" clip (added to his atlas) and the star itself.

usage: export_sling.py <xfl_dir> <project_dir>

- "Mario SlingStar" (Mario Main frame 69, 46 frames), without and with FLUDD,
  with the wings of the wing cap like export_wings.py. Its child clips play on
  their own: "SlingStar Mario Spin Slow" (frames 11-19 and 24-28), "Mario Sling
  Star Spin Fast" (20-23) and "Mario SLing Star Spinning" (30-45), each from its
  first frame where it's placed. The images are added after the ones already in
  gfx/mario.t3s, as gfx/mario/sling_NNN.png (export_sprites.py is never run
  again, see export_wings.py).
- The star: two copies of a flat, turning star ("Sling Star GFX" through the
  "star" instance, "Sling Star2 GFX" through "star2"), each cut in two halves
  by the masks of "Sling Star BackGFX" (the top half, behind Mario) and "Sling
  Star FrontGFX" (the bottom half, over him). The cut follows star2 when it
  moves. The stars have five points, so a fifth of a turn is enough: one image
  per half and per STEPS of it, in gfx/sling.t3s.

Writes source/mario_sling.h and source/sling_sprites.h. Running it again gives
the same result.
"""
import sys, os, io, hashlib, math
import cairo
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import export_sprites as S
import export_wings as W  # puts its wing-noting renderer in S.JetRenderer

SLING = 'Char/Mario CLIPS/Mario SlingStar'
SLING_FRAME = 69  # "SlingStar" in Mario Main
FRAMES = 46
SPIN_SLOW = 'Char/SlingStar Mario Spin Slow'
SPIN_FAST = 'Char/Mario CLIPS/Mario Sling Star Spin Fast'
SPINNING = 'Char/Mario CLIPS/Mario SLing Star Spinning'
# (first frame, last frame, child clip): where each child clip is placed
# "Mario SLing Star Spinning": frames 0-14 tween its group one turn counter-clockwise
SPIN_TWEEN, SPIN_EASE, SPIN_PIVOT = 14, 0.5, (0.1, 0.95)  # acceleration -50: starts fast
CHILDREN = [(11, 19, SPIN_SLOW), (20, 23, SPIN_FAST), (24, 28, SPIN_SLOW), (30, 45, SPINNING)]

STAR_DIR = 'Course Items-PL/In-course Items/Sling Star/'
BACK = STAR_DIR + 'Sling Star BackGFX'
STEPS = 24  # images per fifth of a turn (3 degrees each)


class SlingRenderer(S.JetRenderer):
    child = {}  # child clip -> the frame it shows

    def elements(self, ctx, els, path):
        rest = []
        for el in els:
            name = X.norm(el.get('libraryItemName') or '')
            if el.tag == X.NS + 'DOMSymbolInstance' and name in self.child:
                super().elements(ctx, rest, path)
                rest = []
                m = self.override.get(el) or X.matrix_of(el)
                ctx.save()
                ctx.transform(m)
                f = self.child[name]
                if name == SPINNING:
                    # a classic tween of a whole group (Mario, FLUDD and the wings): it
                    # turns as one around the group's transformation point
                    t = f / SPIN_TWEEN
                    t = min(1.0, t + SPIN_EASE * t * (1 - t))
                    ctx.translate(*SPIN_PIVOT)
                    ctx.rotate(-2 * math.pi * t)
                    ctx.translate(-SPIN_PIVOT[0], -SPIN_PIVOT[1])
                    f = 0
                self.symbol(ctx, name, f, path + [name])
                ctx.restore()
                continue
            rest.append(el)
        super().elements(ctx, rest, path)


S.JetRenderer = SlingRenderer


def child_frames(f):
    out = {}
    for a, b, clip in CHILDREN:
        if a <= f <= b:
            out[clip] = (f - a) % X.symbol_length(X_FILE, clip)
    return out


def mario(x, proj):
    t3s = os.path.join(proj, 'gfx', 'mario.t3s')
    lines = [l for l in open(t3s).read().splitlines() if l.strip()]
    lines = [l for l in lines if not l.startswith('mario/sling_')]
    base_count = len(lines) - 1
    outdir = os.path.join(proj, 'gfx', 'mario')

    char_clip = X.matrix_of(S.find_instance(x, S.CHAR, 0, lambda e: e.get('name') == 'charClip'))
    inst = S.find_instance(x, S.MAIN, SLING_FRAME, lambda e: X.norm(e.get('libraryItemName')) == SLING)
    base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)

    images, frames, anims, wings = {}, [], {}, {}

    def add(out):
        key = hashlib.sha1(out[0] + bytes(f'{out[1]},{out[2]}', 'ascii')).hexdigest()
        if key not in images:
            images[key] = base_count + len(frames)
            png = f'sling_{len(frames):03d}.png'
            with open(os.path.join(outdir, png), 'wb') as fh:
                fh.write(out[0])
            frames.append((png, out[1], out[2]))
        return images[key]

    for hover in (False, True):
        name = ('h_' if hover else '') + 'sling'
        idx, wl = [], []
        for f in range(FRAMES):
            SlingRenderer.child = child_frames(f)
            out, r = S.render(x, SLING, f, base, () if hover else ('Fludd',))
            idx.append(add(out or S.empty_image()))
            wl.append(r.wings)
        anims[name] = idx
        wings[name] = wl
    SlingRenderer.child = {}

    with open(t3s, 'w') as fh:
        fh.write('\n'.join(lines + [f'mario/{png}' for png, _, _ in frames]) + '\n')

    with open(os.path.join(proj, 'source', 'mario_sling.h'), 'w') as fh:
        fh.write('// Mario in a Sling Star, generated by tools/export_sling.py\n')
        fh.write('#ifndef MARIO_SLING_H\n#define MARIO_SLING_H\n\n#include "sprite.h"\n\n')
        fh.write('// images added to the atlas after those of mario_wings.h\n')
        fh.write('static const SpriteFrame sling_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(frames):
            fh.write(f'\t{{{base_count + i}, {ox}, {oy}}},\n')
        fh.write(f'}};\n#define SLING_FIRST {base_count}\n#define SLING_CLIP_FRAMES {FRAMES}\n\n')
        for name, idx in anims.items():
            fh.write(f'static const u16 mario_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        fh.write('\n// where each frame puts the wings ("Wing Code"), to Mario\'s feet\n')
        for name, wls in wings.items():
            fh.write(f'static const JetFrame mario_wings_{name}[] = {{\n')
            for ws in wls:
                assert len(ws) <= 2, name
                items = ', '.join(f'{{{m.xx:.4f}f, {m.yx:.4f}f, {m.xy:.4f}f, {m.yy:.4f}f, {m.x0:.2f}f, {m.y0:.2f}f, {int(fr)}}}'
                                  for m, fr in ws)
                fh.write(f'\t{{{len(ws)}, {{{items}}}}},\n')
            fh.write('};\n')
        fh.write('\n#endif\n')
    print(f'Mario: {len(frames)} images added after {base_count}')


def tween_ty(x):
    """y of star2 (and of the cut) on each frame of Sling Star BackGFX"""
    root = x.symbol(BACK)
    for layer in root.iter(X.NS + 'DOMLayer'):
        frs = list(layer.find(X.NS + 'frames'))
        if not any(X.norm(e.get('libraryItemName') or '').endswith('Sling Star 2 Animation')
                   for fr in frs for e in fr.iter(X.NS + 'DOMSymbolInstance')):
            continue
        ys = []
        for f in range(X.symbol_length(x, BACK)):
            for k, fr in enumerate(frs):
                i, d = int(fr.get('index')), int(fr.get('duration', 1))
                if i <= f < i + d:
                    y0 = X.matrix_of(fr.find(X.NS + 'elements')[0]).y0
                    if fr.get('tweenType') == 'motion' and k + 1 < len(frs):
                        t = (f - i) / d
                        e = float(fr.get('acceleration', 0)) / 100
                        t = t - e * t * (1 - t)  # Flash: negative eases out
                        y1 = X.matrix_of(frs[k + 1].find(X.NS + 'elements')[0]).y0
                        y0 += (y1 - y0) * t
                    ys.append(round(y0, 2))
        return ys
    raise KeyError('star2')


def star(x, proj):
    outdir = os.path.join(proj, 'gfx', 'sling')
    os.makedirs(outdir, exist_ok=True)
    parts = []
    for which, inst_name, gfx in (('star', 'star', 'Sling Star GFX'), ('star2', 'star2', 'Sling Star2 GFX')):
        inst = S.find_instance(x, BACK, 0, lambda e: e.get('name') == inst_name)
        im = X.matrix_of(inst)
        flat = cairo.Matrix(im.xx, im.yx, im.xy, im.yy, im.x0, 0)  # star2's y is added by the game
        for k in range(STEPS):
            a = math.radians(72 * k / STEPS)
            m = cairo.Matrix.multiply(cairo.Matrix(math.cos(a), math.sin(a), -math.sin(a), math.cos(a)), flat)
            out, _ = S.render(x, STAR_DIR + gfx, 0, m, ())
            img = Image.open(io.BytesIO(out[0]))
            ox, oy = out[1], out[2]
            cut = -oy  # row of y = 0
            for half, box, y in (('top', (0, 0, img.width, cut), oy), ('bottom', (0, cut, img.width, img.height), 0)):
                name = f'{which}_{half}_{k:02d}.png'
                img.crop(box).save(os.path.join(outdir, name))
                parts.append((which, half, k, name, ox, y))
    with open(os.path.join(proj, 'gfx', 'sling.t3s'), 'w') as fh:
        fh.write('--atlas -f rgba8888 -z auto\n' + ''.join(f'sling/{p[3]}\n' for p in parts))
    ys = tween_ty(x)
    with open(os.path.join(proj, 'source', 'sling_sprites.h'), 'w') as fh:
        fh.write('// The Sling Star, generated by tools/export_sling.py\n#ifndef SLING_SPRITES_H\n'
                 '#define SLING_SPRITES_H\n\n#include "sprite.h"\n\n')
        fh.write(f'// a fifth of a turn in SLING_STEPS images\n#define SLING_STEPS {STEPS}\n\n')
        fh.write('// [star, star2][top (behind Mario), bottom (over him)][step], from the origin\n'
                 '// of Sling Star BackGFX (star2 also moves by sling_star2_y)\n')
        fh.write('static const SpriteFrame sling_star_frames[2][2][SLING_STEPS] = {\n')
        for i, which in enumerate(('star', 'star2')):
            fh.write('\t{\n')
            for half in ('top', 'bottom'):
                items = [p for p in parts if p[0] == which and p[1] == half]
                fh.write('\t\t{' + ', '.join(f'{{{parts.index(p)}, {p[4]}, {p[5]}}}' for p in items) + '},\n')
            fh.write('\t},\n')
        fh.write('};\n\n')
        fh.write(f'// y of star2 on each frame of Sling Star BackGFX\n#define SLING_BACK_FRAMES {len(ys)}\n')
        fh.write('static const float sling_star2_y[] = {' + ', '.join(f'{v}f' for v in ys) + '};\n')
        fh.write('\n#endif\n')
    print(f'star: {len(parts)} images; star2 y {ys}')


def main():
    global X_FILE
    x = X_FILE = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    mario(x, proj)
    star(x, proj)


if __name__ == '__main__':
    main()
