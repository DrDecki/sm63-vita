"""Adds the wing cap to Mario's atlas, without touching the frames already there.

usage: export_wings.py <xfl_dir> <project_dir>

- "Wing Code" (the wings on Mario's cap, shown while _root.WingCap is on) sits in
  most of Mario's clips; for every frame of the animations of export_sprites.py,
  where it is placed (matrix to Mario's feet) and whether it's over Mario;
- the two images of "Wing Clip" (folded on frames 0-2, open on 3-5);
- "Mario Flying" (frames 0-2: level, nose up, nose down) and "Mario Flying Turn"
  (7 frames), without and with FLUDD. The clip is turned by its own code around
  its origin, so these images are drawn from there: MARIO_FLY_PIVOT_X/Y is that
  point, from Mario's feet.

The images are added after the ones listed in gfx/mario.t3s (export_sprites.py
must not have to be run again: the frames it would draw today differ from the
ones in the repository), as gfx/mario/wing_NNN.png. Writes source/mario_wings.h.
Running it again gives the same result.
"""
import sys, os, re, hashlib
import cairo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import export_sprites as S

WING = 'Wing Code'
WING_CLIP = 'Wing Clip'
FLY = 'Mario Flying'
FLY_TURN = 'Mario Flying Turn'
FLY_FRAME = 71  # "Flying" in Mario Main


class WingRenderer(S.JetRenderer):
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.wings = []

    def elements(self, ctx, els, path):
        rest = []
        for el in els:
            if X.norm(el.get('libraryItemName') or '') == WING:
                front = ctx.get_target().ink_extents()[2] > 0
                self.wings.append((cairo.Matrix.multiply(X.matrix_of(el), ctx.get_matrix()), front))
                continue
            rest.append(el)
        super().elements(ctx, rest, path)


S.JetRenderer = WingRenderer  # render() makes its renderers from this name


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    t3s = os.path.join(proj, 'gfx', 'mario.t3s')
    lines = [l for l in open(t3s).read().splitlines() if l.strip()]
    lines = [l for l in lines if not l.startswith('mario/wing_')]
    base_count = len(lines) - 1  # the first line has the options
    outdir = os.path.join(proj, 'gfx', 'mario')

    char_clip = X.matrix_of(S.find_instance(x, S.CHAR, 0, lambda e: e.get('name') == 'charClip'))
    wings = {}
    for hover, table in ((False, S.ANIMS), (True, S.HOVER_ANIMS)):
        for name, main_frame, clip, rng, nested in table:
            inst = S.find_instance(x, S.MAIN, main_frame, lambda e: X.norm(e.get('libraryItemName')) == clip)
            base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
            target = clip
            if nested and not hover:
                sub = S.find_instance(x, clip, 0, lambda e: e.get('name') == nested)
                base = cairo.Matrix.multiply(X.matrix_of(sub), base)
                target = X.norm(sub.get('libraryItemName'))
            wl = []
            for f in rng:
                skip = ('Fludd',) if not hover else ()
                if hover and nested:
                    _, r = S.render(x, target, 0, base, skip, (main_frame, char_clip), (nested, f))
                elif hover:
                    _, r = S.render(x, target, f, base, skip, (main_frame, char_clip))
                else:
                    _, r = S.render(x, target, f, base, skip)
                wl.append(r.wings)
            if any(wl):
                wings[name] = wl

    images, frames, anims = {}, [], {}

    def add(out):
        key = hashlib.sha1(out[0] + bytes(f'{out[1]},{out[2]}', 'ascii')).hexdigest()
        if key not in images:
            images[key] = base_count + len(frames)
            png = f'wing_{len(frames):03d}.png'
            with open(os.path.join(outdir, png), 'wb') as fh:
                fh.write(out[0])
            frames.append((png, out[1], out[2]))
        return images[key]

    inst = S.find_instance(x, S.MAIN, FLY_FRAME, lambda e: X.norm(e.get('libraryItemName')) == FLY)
    full = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
    pivot = full.transform_point(0, 0)
    base = cairo.Matrix(full.xx, full.yx, full.xy, full.yy, 0, 0)
    turn = S.find_instance(x, FLY, 3, lambda e: X.norm(e.get('libraryItemName')) == FLY_TURN)
    turn_base = cairo.Matrix.multiply(X.matrix_of(turn), base)
    for hover in (False, True):
        skip = () if hover else ('Fludd',)
        for name, sym, rng, b in (('fly', FLY, range(3), base), ('fly_turn', FLY_TURN, range(7), turn_base)):
            name = ('h_' if hover else '') + name
            idx, wl = [], []
            for f in rng:
                out, r = S.render(x, sym, f, b, skip)
                idx.append(add(out or S.empty_image()))
                wl.append(r.wings)
            anims[name] = idx
            wings[name] = wl

    clip = X.matrix_of(S.find_instance(x, WING, 0, lambda e: X.norm(e.get('libraryItemName')) == WING_CLIP))
    anims['wing'] = [add(S.render(x, WING_CLIP, f, clip, ())[0]) for f in (0, 3)]

    with open(t3s, 'w') as f:
        f.write('\n'.join(lines + [f'mario/{png}' for png, _, _ in frames]) + '\n')

    with open(os.path.join(proj, 'source', 'mario_wings.h'), 'w') as f:
        f.write('// The wing cap on Mario, generated by tools/export_wings.py\n')
        f.write('#ifndef MARIO_WINGS_H\n#define MARIO_WINGS_H\n\n#include "sprite.h"\n\n')
        f.write('// images added to the atlas after those of mario_sprites.h\n')
        f.write('static const SpriteFrame wing_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(frames):
            f.write(f'\t{{{base_count + i}, {ox}, {oy}}},\n')
        f.write('};\n')
        f.write(f'#define WING_FIRST {base_count}\n\n')
        for name, idx in anims.items():
            f.write(f'static const u16 mario_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        f.write('\n// where each frame puts the wings ("Wing Code"), to Mario\'s feet\n')
        for name, wls in wings.items():
            f.write(f'static const JetFrame mario_wings_{name}[] = {{\n')
            for ws in wls:
                assert len(ws) <= 2, name
                items = ', '.join(f'{{{m.xx:.4f}f, {m.yx:.4f}f, {m.xy:.4f}f, {m.yy:.4f}f, {m.x0:.2f}f, {m.y0:.2f}f, {int(fr)}}}'
                                  for m, fr in ws)
                f.write(f'\t{{{len(ws)}, {{{items}}}}},\n')
            f.write('};\n')
        f.write('\n// the flying clip turns around this point, from Mario\'s feet\n')
        f.write(f'#define MARIO_FLY_PIVOT_X {pivot[0]:.2f}f\n#define MARIO_FLY_PIVOT_Y {pivot[1]:.2f}f\n')
        f.write('\n#endif\n')
    print(f'{len(frames)} images added after {base_count};', 'wings in', ' '.join(wings))


if __name__ == '__main__':
    main()
