"""Luigi's own clips beyond those of export_sprites.py --luigi, added to his atlas.

usage: export_luigi_extra.py <xfl_dir> <project_dir>

The clips of "Luigi Main" on the frames that carry the labels of Mario's
(like export_sprites.py --luigi), as the Mario tools draw them:
- where "Wing Code" goes on every frame of Luigi's animations (export_wings.py),
  and "Luigi Flying" / "Luigi Flying Turn" with their wings and pivot;
- "Luigi Slingstar" (export_sling.py: its child clips play on their own; Luigi's
  has no "Wing Code");
- "Lugi Talk" (export_talk.py);
- "Luigi Floating" and "Luigi Swimming Up" (export_swim.py), with FLUDD and the
  jets "Luigi Main" puts on its hover frames. "Luigi Floating" has 3 frames, but
  its code only ever shows 1 (rising) and 3: swim1 holds those two;
- "Luigi Lava Animation" (22 frames; its own code, see mario.c);
- "Luigi (none) Star" frames 0-2 (like the objects atlas's star_mario: falling,
  landing, holding the Shine up; also with a Bowser key, which stars.c draws);
- "Luigi Got Key" frames 0 and 1, without the key (stars.c draws it);
- "Luigi Faint" (108 frames: he spins and falls asleep where he stands; Mario's
  "MarioDeathGFX" jump out of the screen is export_faint.py's).
"Luigi Main" shows Mario's own "Mario Drown", "Mario Riding Shell", "Mario
Squish Animation", "Mario Grabbed" and "Mario Jump Spin": Luigi keeps Mario's.

The images are added after the ones listed in gfx/luigi.t3s, as
gfx/luigi/x_NNN.png: run it again whenever export_sprites.py --luigi is run.
Writes source/luigi_extra.h. Running it again gives the same result.
"""
import sys, os, re, hashlib
import cairo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import export_sprites as S
import export_sling as SL  # its renderer (notes the wings, plays the Sling Star's children) is S.JetRenderer

S.LUIGI = True  # main_jets() reads "Luigi Main"

FLY_FRAME, SLING_FRAME, TALK_FRAME, LAVA_FRAME, STAR_FRAME, FAINT_FRAME = 71, 69, 73, 68, 11, 91  # Mario Main
SWIM = (('swim1', 9, (0, 2)), ('swim2', 10, (0, 1)), ('h_swim1', 31, (0, 2)), ('h_swim2', 32, (0, 1)))
FLY_TURN = 'Luigi Flying Turn'
TALK_SKIP = ('Cinema 2 Scene 5 Mario Shine Sprite Fade', 'Shine Light Effect')
SLING_CHILDREN = [(11, 19, 'Char/Slingstar Luigi Spin Slow'), (20, 23, 'Char/Luigi CLIPS/Luigi Sling Star Spin Fast'),
                  (24, 28, 'Char/Slingstar Luigi Spin Slow'), (30, 45, 'Char/Luigi CLIPS/Luigi Sling Star Spinning')]
SL.SPINNING = SLING_CHILDREN[3][2]
LAVA_FRAMES = 22
GOT_KEY = 'Char/Luigi CLIPS/Luigi Got Key'  # on Luigi Main's frame "Key" (75)


def not_extra(e):
    n = X.norm(e.get('libraryItemName'))
    return not any(k in n for k in ('Lineless', 'WaterBlast', 'Waterblast'))


def matrix_items(ms):
    assert len(ms) <= 2
    items = ', '.join(f'{{{m.xx:.4f}f, {m.yx:.4f}f, {m.xy:.4f}f, {m.yy:.4f}f, {m.x0:.2f}f, {m.y0:.2f}f, {int(fr)}}}'
                      for m, fr in ms)
    return f'{{{len(ms)}, {{{items}}}}}'


def main():
    x = X.XFL(sys.argv[1])
    SL.X_FILE = x
    proj = sys.argv[2]
    t3s = os.path.join(proj, 'gfx', 'luigi.t3s')
    lines = [l for l in open(t3s).read().splitlines() if l.strip()]
    lines = [l for l in lines if not l.startswith('luigi/x_')]
    base_count = len(lines) - 1
    outdir = os.path.join(proj, 'gfx', 'luigi')
    for f in os.listdir(outdir):
        if f.startswith('x_'):
            os.remove(os.path.join(outdir, f))
    header = open(os.path.join(proj, 'source', 'luigi_sprites.h')).read()
    lengths = {n: len(v.split(',')) for n, v in re.findall(r'luigi_anim_(\w+)\[\] = \{([^}]*)\}', header)}
    char_clip = X.matrix_of(S.find_instance(x, S.CHAR, 4, lambda e: e.get('name') == 'charClip'))

    def main_inst(mframe):
        lf = S.luigi_frame(x, mframe)
        inst = S.find_instance(x, S.LUIGI_MAIN, lf, not_extra)
        return inst, X.norm(inst.get('libraryItemName')), lf

    images, frames, anims, wings, jets = {}, [], {}, {}, {}

    def add(out):
        out = out or S.empty_image()
        key = hashlib.sha1(out[0] + bytes(f'{out[1]},{out[2]}', 'ascii')).hexdigest()
        if key not in images:
            images[key] = base_count + len(frames)
            png = f'x_{len(frames):03d}.png'
            with open(os.path.join(outdir, png), 'wb') as fh:
                fh.write(out[0])
            frames.append((png, out[1], out[2]))
        return images[key]

    # the wings on the animations of luigi_sprites.h (as export_wings.py)
    SL.SlingRenderer.child = {}
    for hover, table in ((False, S.ANIMS), (True, S.HOVER_ANIMS)):
        for name, main_frame, clip, rng, nested in table:
            inst, clip, lf = main_inst(main_frame)
            base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
            target = clip
            if nested and not hover:
                sub = S.find_instance(x, clip, 0, lambda e: e.get('name') == nested)
                base = cairo.Matrix.multiply(X.matrix_of(sub), base)
                target = X.norm(sub.get('libraryItemName'))
            wl = []
            for f in range(lengths[name]):
                skip = ('Fludd',) if not hover else ()
                if hover and nested:
                    _, r = S.render(x, target, 0, base, skip, (lf, char_clip), (nested, f))
                elif hover:
                    _, r = S.render(x, target, f, base, skip, (lf, char_clip))
                else:
                    _, r = S.render(x, target, f, base, skip)
                wl.append(r.wings)
            if any(wl):
                wings[name] = wl

    # flying (as export_wings.py)
    inst, fly, _ = main_inst(FLY_FRAME)
    full = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
    pivot = full.transform_point(0, 0)
    base = cairo.Matrix(full.xx, full.yx, full.xy, full.yy, 0, 0)
    turn = S.find_instance(x, fly, 3, lambda e: X.norm(e.get('libraryItemName')) == FLY_TURN)
    turn_base = cairo.Matrix.multiply(X.matrix_of(turn), base)
    for hover in (False, True):
        skip = () if hover else ('Fludd',)
        for name, sym, rng, b in (('fly', fly, range(3), base), ('fly_turn', FLY_TURN, range(7), turn_base)):
            name = ('h_' if hover else '') + name
            idx, wl = [], []
            for f in rng:
                out, r = S.render(x, sym, f, b, skip)
                idx.append(add(out))
                wl.append(r.wings)
            anims[name] = idx
            wings[name] = wl

    # the Sling Star (as export_sling.py)
    inst, sling, _ = main_inst(SLING_FRAME)
    base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
    for hover in (False, True):
        name = ('h_' if hover else '') + 'sling'
        idx, wl = [], []
        for f in range(SL.FRAMES):
            SL.SlingRenderer.child = {c: (f - a) % X.symbol_length(x, c) for a, b, c in SLING_CHILDREN if a <= f <= b}
            out, r = S.render(x, sling, f, base, () if hover else ('Fludd',))
            idx.append(add(out))
            wl.append(r.wings)
        anims[name] = idx
        wings[name] = wl
    SL.SlingRenderer.child = {}

    # talking to a Toad (as export_talk.py)
    inst, talk, _ = main_inst(TALK_FRAME)
    base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
    talk_frames = X.symbol_length(x, talk)
    for hover in (False, True):
        anims[('h_' if hover else '') + 'talk'] = [
            add(S.render(x, talk, f, base, TALK_SKIP + (() if hover else ('Fludd',)))[0]) for f in range(talk_frames)]

    # swimming (as export_swim.py): Luigi's clips hold FLUDD themselves
    for name, mframe, fs in SWIM:
        inst, clip, lf = main_inst(mframe)
        base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
        hover = name.startswith('h_')
        idx, wl, jl = [], [], []
        for f in fs:
            if hover:
                out, r = S.render(x, clip, f, base, (), (lf, char_clip))
            else:
                out, r = S.render(x, clip, f, base, ('Fludd',))
            idx.append(add(out))
            wl.append(r.wings)
            jl.append(r.jets)
        anims[name] = idx
        wings[name] = wl
        if hover:
            jets[name] = jl

    # burnt by lava
    inst, lava, _ = main_inst(LAVA_FRAME)
    assert X.symbol_length(x, lava) == LAVA_FRAMES, lava
    base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
    for hover in (False, True):
        anims[('h_' if hover else '') + 'lava'] = [
            add(S.render(x, lava, f, base, ('Wing Code',) if hover else ('Wing Code', 'Fludd'))[0])
            for f in range(LAVA_FRAMES)]

    # getting a Shine, and fainting
    inst, star, _ = main_inst(STAR_FRAME)
    base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
    anims['star'] = [add(S.render(x, star, f, base, ('Shine Light Effect', 'Glow', 'Fludd', 'Wing Code'))[0])
                     for f in range(3)]
    # "Luigi Got Key" frames 0-1, without the key ("Mario Item Clip", drawn by the game)
    inst = S.find_instance(x, S.LUIGI_MAIN, 75, lambda e: X.norm(e.get('libraryItemName')) == GOT_KEY)
    base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
    anims['gotkey'] = [add(S.render(x, GOT_KEY, f, base, ('Mario Item Clip', 'Fludd', 'Wing Code'))[0]) for f in range(2)]
    inst, faint, _ = main_inst(FAINT_FRAME)
    base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
    faint_frames = X.symbol_length(x, faint)
    anims['faint'] = [add(S.render(x, faint, f, base, ('Fludd', 'Wing Code'))[0]) for f in range(faint_frames)]

    with open(t3s, 'w') as fh:
        fh.write('\n'.join(lines + [f'luigi/{png}' for png, _, _ in frames]) + '\n')
    with open(os.path.join(proj, 'source', 'luigi_extra.h'), 'w') as fh:
        fh.write('// Luigi\'s wings, flying, Sling Star, talk, swimming and lava clips,\n'
                 '// generated by tools/export_luigi_extra.py\n')
        fh.write('#ifndef LUIGI_EXTRA_H\n#define LUIGI_EXTRA_H\n\n#include "sprite.h"\n\n')
        fh.write('// images added to his atlas after those of luigi_sprites.h\n')
        fh.write('static const SpriteFrame luigi_x_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(frames):
            fh.write(f'\t{{{base_count + i}, {ox}, {oy}}},\n')
        fh.write(f'}};\n#define LUIGI_X_FIRST {base_count}\n#define LUIGI_LAVA_CLIP_FRAMES {LAVA_FRAMES}\n'
                 f'#define LUIGI_TALK_CLIP_FRAMES {talk_frames}\n#define LUIGI_FAINT_CLIP_FRAMES {faint_frames}\n\n')
        for name, idx in anims.items():
            fh.write(f'static const u16 luigi_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        fh.write('\n// where each frame puts the wings ("Wing Code"), to Luigi\'s feet\n')
        for name, wl in wings.items():
            fh.write(f'static const JetFrame luigi_wings_{name}[] = {{\n')
            for ws in wl:
                fh.write(f'\t{matrix_items(ws)},\n')
            fh.write('};\n')
        fh.write('\n// the water jet Luigi Main puts on the hover swimming frames, to Luigi\'s feet\n')
        for name, jl in jets.items():
            fh.write(f'static const JetFrame luigi_jets_{name}[] = {{\n')
            for js in jl:
                fh.write(f'\t{matrix_items(js)},\n')
            fh.write('};\n')
        fh.write('\n// the flying clip turns around this point, from Luigi\'s feet\n')
        fh.write(f'#define LUIGI_FLY_PIVOT_X {pivot[0]:.2f}f\n#define LUIGI_FLY_PIVOT_Y {pivot[1]:.2f}f\n')
        fh.write('\n#endif\n')
    print(f'Luigi: {len(frames)} images added after {base_count};', 'wings in', ' '.join(wings))


if __name__ == '__main__':
    main()
