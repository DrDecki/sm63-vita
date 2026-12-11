#!/usr/bin/env python3
"""Recolored images of the trap atlas (gfx/trap.t3s), and the colors of the
Bullet Bills.

usage: export_trap_tints.py <xfl_dir> <project_dir>

Like export_tints.py for the objects atlas: some Bullies and Golden Bullet Bill
Launchers have an AdjustColorFilter on their instance (Lethal Lava Land), lost
by the export of the rooms. For each filter, their frames are recolored
(adjust_color.py) into gfx/ttint<n>.t3s, and source/trap_tint_table.h maps a
trap image to its place there (-1: not there). An entity asks for one with
"ttint=<n>" in its settings (rooms.c).

The "Gold Bullet Bill" goes to the frame its launcher's "frame" names (Red,
Gold, Green, Cyan, Blue, Purple, Black, White, Brown): each one an
AdjustColorFilter on "Gold Bullet Bill Color". They are drawn into gfx/bills.t3s
(source/bill_sprites.h), in that order.
"""
import io, os, re, sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import adjust_color as AC
import xflrender as X
from export_trap import render

BULLY = range(0, 4)      # Bully stand, walk, hurt (trap_anim_bully_*)
LAUNCHER = range(6, 12)  # the launcher's frames (trap_anim_launcher)
BIGBULLY = range(42, 108)  # trap_anim_bigbully_idle ... _dead
SWITCH = range(27, 42)  # trap_anim_switch
# n: (name, trap frames, brightness, contrast, saturation, hue)
TINTS = {
    1: ('hue 63', BULLY, 0, 0, 0, 63),
    2: ('red (brightness -100, contrast 50, hue -50)', LAUNCHER, -100, 50, 0, -50),
    3: ('blue (brightness -100, contrast 50, hue -180)', LAUNCHER, -100, 50, 0, -180),
    4: ('purple (brightness -60, contrast 20, saturation 10, hue -120)', LAUNCHER, -60, 20, 10, -120),
    5: ('green (brightness -60, contrast 40, hue 70)', LAUNCHER, -60, 40, 0, 70),
    6: ('cyan (brightness -80, contrast 50, saturation 40, hue 160)', LAUNCHER, -80, 50, 40, 160),
    7: ('white (brightness 20, saturation -100)', LAUNCHER, 20, 0, -100, 0),
    # 9-08's Big Bully: its filter, then its colour transform (CT)
    8: ('bully1 of 9-08 (saturation -24, hue -40, red +25, green and blue x0.8 -35)', BIGBULLY, 0, 0, -24, -40),
    # M2-3's two switches
    9: ('brightness 18, hue -159', SWITCH, 18, 0, 0, -159),
}
# colour transforms after the filter: n -> ((r mult, r off), (g...), (b...))
CT = {8: ((1, 25), (0.80078125, -35), (0.80078125, -35))}
# filters after the AdjustColorFilter, before the colour transform: n -> (pad, [(kind, ...)])
# bully1: GlowFilter (Flash's default: red, blur 5, strength 1), then BlurFilter 2 x 2
GLOW = {8: (8, [('glow', (255, 0, 0), 5, 1.0), ('blur', 2)])}
FILTER_TINT = {(b, c, s, h): n for n, (_, _, b, c, s, h) in TINTS.items() if n not in CT}
# the Gold Bullet Bill's frames: (label, brightness, contrast, saturation, hue)
BILLS = [('Red', -100, 50, 0, -50), ('Gold', 0, 0, 0, 0), ('Green', -60, 40, 0, 70),
         ('Cyan', -80, 50, 40, 160), ('Blue', -100, 50, 0, -180), ('Purple', -60, 20, 10, -120),
         ('Black', -100, 50, -100, 0), ('White', 20, 0, -100, 0), ('Brown', -100, 50, -80, 0)]


def recolor(img, br, co, sa, hu, ct=None):
    m = AC.adjust_matrix(br, co, sa, hu)
    a = np.asarray(img.convert('RGBA')).astype(float)
    rgb = np.concatenate([a[..., :3], a[..., 3:4], np.ones(a.shape[:2] + (1,))], axis=2)
    col = np.clip((rgb @ m.T)[..., :3], 0, 255)
    if ct:
        col = np.clip(np.stack([col[..., i] * ct[i][0] + ct[i][1] for i in range(3)], axis=-1), 0, 255)
    return Image.fromarray(np.concatenate([col, a[..., 3:4]], axis=2).astype(np.uint8), 'RGBA')


def box(a, n):
    """Flash's blur (low quality): a box of n pixels, both ways"""
    import scipy.ndimage as nd
    n = max(1, int(round(n)))
    return nd.uniform_filter(a, size=(n, n) + (1,) * (a.ndim - 2), mode='constant')


def glow(img, pad, steps):
    """The image grown by pad on each side, through its glow and blur filters
    (premultiplied colours)"""
    a = np.asarray(img.convert('RGBA')).astype(float) / 255
    a = np.pad(a, ((pad, pad), (pad, pad), (0, 0)))
    p = np.concatenate([a[..., :3] * a[..., 3:4], a[..., 3:4]], axis=2)
    for st in steps:
        if st[0] == 'glow':
            _, col, n, k = st
            A = p[..., 3]
            g = np.clip(box(A, n) * k, 0, 1)
            under = 1 - A
            p[..., :3] += np.array(col, float) / 255 * (g * under)[..., None]
            p[..., 3] = A + g * under
        else:
            p = box(p, st[1])
    A = p[..., 3:4]
    rgb = np.where(A > 0, p[..., :3] / np.maximum(A, 1e-6), 0)
    return Image.fromarray(np.clip(np.concatenate([rgb, A], axis=2) * 255 + 0.5, 0, 255).astype(np.uint8), 'RGBA')


def main():
    xfl, proj = sys.argv[1], sys.argv[2]
    files = [l.strip() for l in open(os.path.join(proj, 'gfx/trap.t3s')) if l.strip() and not l.startswith('-')]
    src = open(os.path.join(proj, 'source/trap_sprites.h')).read()
    body = src[src.index('trap_frames[] = {'):]
    frames = [int(m) for m in re.findall(r'\{(\d+), -?\d+, -?\d+\}', body[:body.index('};')])]
    os.makedirs(os.path.join(proj, 'gfx/ttint'), exist_ok=True)
    L = ['// Recolored trap images, generated by tools/export_trap_tints.py', '#pragma once', '',
         '#define TRAP_TINT_COUNT %d' % (len(TINTS) + 1), '#define TRAP_TINT_IMAGES %d' % len(files),
         '// trap_tint_map[n][trap image]: its image in gfx/ttint<n>.t3x, -1 if it isn\'t there',
         'static const short trap_tint_map[TRAP_TINT_COUNT][TRAP_TINT_IMAGES] = {', '\t{0},']
    for n, (name, objs, br, co, sa, hu) in TINTS.items():
        images = sorted(set(frames[i] for i in objs))
        out = []
        for k, im in enumerate(images):
            fn = 'ttint/t%d_%03d.png' % (n, k)
            img = Image.open(os.path.join(proj, "gfx", files[im]))
            if n in GLOW:
                img = recolor(glow(recolor(img, br, co, sa, hu), *GLOW[n]), 0, 0, 0, 0, CT.get(n))
            else:
                img = recolor(img, br, co, sa, hu, CT.get(n))
            img.save(os.path.join(proj, 'gfx', fn))
            out.append(fn)
        with open(os.path.join(proj, 'gfx/ttint%d.t3s' % n), 'w') as f:
            f.write('--atlas -f rgba8888 -z auto\n' + '\n'.join(out) + '\n')
        row = [-1] * len(files)
        for k, im in enumerate(images):
            row[im] = k
        L.append('\t{' + ', '.join(map(str, row)) + '}, // ' + name)
        print(n, name, len(images), 'images')
    L.append('};')
    L.append('// how much bigger than the trap image each side is (the glow of its filters)')
    L.append('static const unsigned char trap_tint_pad[TRAP_TINT_COUNT] = {%s};' % ', '.join(
        str(GLOW[n][0] if n in GLOW else 0) for n in range(len(TINTS) + 1)))
    with open(os.path.join(proj, 'source/trap_tint_table.h'), 'w') as f:
        f.write('\n'.join(L) + '\n')

    # the Bullet Bills
    x = X.XFL(xfl)
    png, ox, oy = render(x, 'Gold Bullet Bill Color', 0, 1)
    base = Image.open(io.BytesIO(png))
    os.makedirs(os.path.join(proj, 'gfx/bills'), exist_ok=True)
    names = []
    for label, br, co, sa, hu in BILLS:
        fn = 'bills/bill_%s.png' % label.lower()
        recolor(base, br, co, sa, hu).save(os.path.join(proj, 'gfx', fn))
        names.append(fn)
    with open(os.path.join(proj, 'gfx/bills.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + '\n'.join(names) + '\n')
    with open(os.path.join(proj, 'source/bill_sprites.h'), 'w') as f:
        f.write('// The Gold Bullet Bill\'s colors (gfx/bills.t3s), generated by tools/export_trap_tints.py\n'
                '#pragma once\n\n'
                '// its frame labels, in the atlas\'s order\n'
                'static const char *const bill_labels[] = {%s};\n'
                '#define BILL_COUNT %d\n'
                '// the top-left corner of each from the clip\'s origin\n'
                '#define BILL_X %d\n#define BILL_Y %d\n' % (', '.join('"%s"' % b[0] for b in BILLS), len(BILLS), ox, oy))
    print('bills', len(BILLS), 'at', ox, oy)


if __name__ == '__main__':
    main()
