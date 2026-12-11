#!/usr/bin/env python3
"""Kamek's fight in 9-08 ("Kamek's Castle") and the things of that room, in
atlases only loaded there:

- gfx/kamek.t3s: "8-1 Bobbing PL" and "8-1 Bobbing Pole" (the platforms that
  rock; their group bobs up and down inside the clip: its offset frame by
  frame), the "KamekTriangleAttack" (white, and without red for the "small"
  ones), its explosions ("Small Explosion", "Nuke Explosion", "Ground
  Explosion"), the "Smoke Clip" of a Goomba or Bob-omb appearing, and the
  "Green WarpPipe" of "9-07 Warp Pipe Animation+Code"; the grounds of the
  bobbing platforms (their clips in Platforms);
- 9-07's Kamek and Goomboss clips, played by export_anim.py (ANIMS);
- three clips played by export_anim.py (pieces and a matrix per frame, a unit
  is a pixel of the room): "9-08 Kamek" frames 0-141 (kamekintro: Kamek and
  the Koopa of the film), "9-07 Kamek Air attack Animations" (kamekair: Kamek
  flying back and forth during the fight) and "9-08 Kamek Summon Bully"
  (kameksummon).

usage: export_kamek.py <xfl_dir> <project_dir>
Writes gfx/kamek/*.png, gfx/kamek.t3s, source/kamek_sprites.h and the
kamekintro, kamekair and kameksummon anims. Running it again gives the same.
"""
import sys, os, hashlib, io, math
import cairo
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import export_anim as A
from export_objects import render
from export_trap import mask

PL = "Course Clips/8 - Bowser's Castle/Main Clips/8-1 Bobbing PL"
POLE = "Course Clips/8 - Bowser's Castle/Main Clips/8-1 Bobbing Pole"
TRI = 'Enemies/Bosses/Kamek/Kamek Triangle Attack'
# name, symbol, frames, how ('red0': red channel off, as the "small" triangles' color)
SPRITES = [
    ('pl', PL, [0], None),
    ('pole', POLE, [0], None),
    ('tri', TRI, [0], None),
    ('tri_small', TRI, [0], 'red0'),
    ('expl_small', 'Effects/Explosion/Small Explosion', range(15), None),
    ('expl_nuke', 'Effects/Explosion/Nuke Explosion', range(17), None),
    ('expl_ground', 'Effects/Explosion/Ground Explosion', range(13), None),
    ('smoke', 'Effects/Other/Smoke Clip', range(5), None),
    ('pipe', 'Course Items-PL/In-course Items/Transportation/Warp Pipe/Green WarpPipe', [0], None),
]

OPTS = {'flatten': True, 'world': True, 'hide': ('Blank Movieclip',),
        'force': ('koopa Fly Away', 'Kamek Flying Idle', 'Bully transform', 'Smoke Clip'),
        'once': ('koopa Fly Away',)}
ANIMS = [
    ('kamekintro', 'Course Clips/9 - Secret Stars/9-08 Kamek (Lava Battle)/9-08 Kamek', 0, 141),
    ('kamekair', 'Course Clips/9 - Secret Stars/9-07 Kamek (Garden Battle)/9-07 Kamek Air attack Animations', 0, 481),
    ('kameksummon', 'Course Clips/9-08 Kamek Summon Bully', 0, 294),
    # 9-07 ("Peach's Garden"): Kamek waiting and talking ("9-07 Kamek Graphics",
    # frames 0-12), his attacks on the ground, summoning a pipe, summoning the
    # Goomboss; the Goomboss's own clips (frame 1 to 5 of "Goomboss Code")
    ('kamektalk', 'Course Clips/9 - Secret Stars/9-07 Kamek (Garden Battle)/9-07 Kamek Graphics', 0, 12),
    ('kamekground', 'Course Clips/9 - Secret Stars/9-07 Kamek (Garden Battle)/9-07 Kamek Ground Attack Animations', 0, 244),
    ('kamekpipe', 'Course Clips/9 - Secret Stars/9-07 Kamek (Garden Battle)/9-07 Kamek Summon Warp Pipe', 0, 120),
    ('kamekgoomboss', 'Course Clips/9 - Secret Stars/9-07 Kamek (Garden Battle)/9-07 Kamek Summon Goomboss', 0, 310),
    ('gbwalk', 'Enemies/Bosses/Goomboss/Goomboss Clip', 0, 23),
    ('gbsuper', 'Enemies/Bosses/Goomboss/Goomboss Super Jump', 0, 33),
    ('gbjump', 'Enemies/Bosses/Goomboss/Goomboss Jump', 0, 16),
    ('gbhurt', 'Enemies/Bosses/Goomboss/Goomboss Hurt', 0, 37),
    ('gbdead', 'Enemies/Bosses/Goomboss/Goomboss Defeated', 0, 67),
]



def ink(x, sym, f):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    X.Renderer(x, skip_entities=False).symbol(cairo.Context(rec), X.norm(sym), f)
    return rec.ink_extents()


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'kamek')
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'):
            os.remove(os.path.join(outdir, f))
    images, frames, anims = {}, [], {}
    for name, sym, fr, how in SPRITES:
        idx = []
        for f in fr:
            png, x0, y0, w, h = render(x, X.norm(sym), f, 1, (), True)
            if how == 'red0':
                im = Image.open(io.BytesIO(png)).convert('RGBA')
                r, g, b, a = im.split()
                im = Image.merge('RGBA', (r.point(lambda v: 0), g, b, a))
                buf = io.BytesIO()
                im.save(buf, 'PNG')
                png = buf.getvalue()
            key = hashlib.sha1(png + bytes(f'{x0},{y0}', 'ascii')).hexdigest()
            if key not in images:
                images[key] = len(frames)
                fn = f'kamek_{len(frames):03d}.png'
                open(os.path.join(outdir, fn), 'wb').write(png)
                frames.append((fn, x0, y0, w, h))
            idx.append(images[key])
        anims[name] = idx
    with open(os.path.join(proj, 'gfx', 'kamek.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join(f'kamek/{fr[0]}\n' for fr in frames))
    L = ['// 9-08\'s own pictures, generated by tools/export_kamek.py', '#ifndef KAMEK_SPRITES_H', '#define KAMEK_SPRITES_H', '',
         '#include "sprite.h"', '#include "platform_masks.h"', '',
         '// kamek.t3x: each picture, its top-left corner from its clip\'s origin',
         'static const SpriteFrame kamek_frames[] = {']
    L += [f'\t{{{i}, {x0}, {y0}}}, // {w}x{h}' for i, (_, x0, y0, w, h) in enumerate(frames)]
    L.append('};')
    for name, idx in anims.items():
        L.append(f'static const u16 kamek_anim_{name}[] = {{{", ".join(map(str, idx))}}};')
    # the bobbing group's offset from frame 0, frame by frame (x, y, 1/4 pixel)
    for name, sym in (('pl', PL), ('pole', POLE)):
        n = X.symbol_length(x, X.norm(sym))
        e0 = ink(x, sym, 0)
        offs = []
        for f in range(n):
            e = ink(x, sym, f)
            offs.append('%d, %d' % (round((e[0] - e0[0]) * 4), round((e[1] - e0[1]) * 4)))
        L.append(f'#define KAMEK_{name.upper()}_FRAMES {n}')
        L.append(f'static const s8 kamek_bob_{name}[][2] = {{' + ', '.join('{%s}' % o for o in offs) + '};')
        x0, y0, w, h, bits = mask(x, sym, 0)
        L.append(f'static const u8 kamek_mask_{name}_bits[] = {{{", ".join(map(str, bits))}}};')
        L.append(f'static const ShapeMask kamek_mask_{name} = {{{x0}, {y0}, {w}, {h}, kamek_mask_{name}_bits}};')
    L += ['', '#endif']
    with open(os.path.join(proj, 'source', 'kamek_sprites.h'), 'w') as f:
        f.write('\n'.join(L) + '\n')
    print(len(frames), 'pictures')
    for a in ANIMS:
        A.export(x, proj, *a, set(), {}, False, OPTS)


if __name__ == '__main__':
    main()
