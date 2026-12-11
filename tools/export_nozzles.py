"""Mario with the Rocket and Turbo nozzles, as two atlases beside his own.

usage: export_nozzles.py <xfl_dir> <project_dir> [--luigi]

With the Rocket or Turbo nozzle on, Mario Main shows frames "R1"... and "T1"...
instead of "H1"...: the same clips drawn with the other nozzle ("Mario Walking
(Rocket)"...), and the shared clips (spin, landing, running...) show it through
"Dynamic Fludd Nozzle Clip", "Fludd Front Code" and "Fludd Backwards", which go
to the frame of the nozzle worn.

Every hover animation of mario_sprites.h and mario_swim.h ("h_walk"...) is drawn
again with each nozzle, as mario_r_anim_walk[]..., and those of mario_wings.h
(flying) and mario_lava.h (the Sling Star's and the talking frames keep the
hover nozzle: with them the Turbo's atlas no longer fits in 1024x1024). Writes gfx/mario_r<k>.t3s,
gfx/mario_t<k>.t3s (images in gfx/mario_r/, gfx/mario_t/) and source/mario_nozzles.h,
and nothing else.

Also exported:
- the Turbo's water jets ("Mario Wait WaterBlast", placed by T1 to T4 and the
  swimming frames), like the hover jets;
- "Rocket WaterBlast", which Mario Main places on R1 to R4 and the swimming frames:
  its 24 frames (charge, blast) in the Rocket atlas, drawn at R1's place, and how
  far the other frames move it.

--luigi: the same for Luigi, into gfx/luigi_r<k>.t3s, gfx/luigi_t<k>.t3s and
source/luigi_nozzles.h. "Luigi Main" puts the same clips on R1... as on H1...
("Luigi Fludd Walk"...): their "Dynamic Fludd Nozzle Clip" shows the nozzle.
"Luigi Fludd Frontflip" holds the three: H, R and T from frames 0, 27 and 54.
His animations are those of luigi_sprites.h and luigi_extra.h (flying, lava,
swimming: their lengths are read there), with his Turbo jets; drowning, talking
and the Sling Star keep what they show now. Run it after export_sprites.py
--luigi and export_luigi_extra.py.
"""
import sys, os, re, hashlib
import cairo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import export_sprites as S
import export_swim as W

ROCKET_JET = 'Char/Mario CLIPS/Rocket WaterBlast'
DYNAMIC = {  # frame of each clip for the nozzle ("gotoAndStop(_root.Fluddpow)"...)
    'R': {'Char/Fludd CLIPS/Dynamic Fludd Nozzle Clip': 3, 'Char/Fludd CLIPS/Fludd Front Code': 1,
          'Char/Fludd CLIPS/Fludd Backwards': 1},
    'T': {'Char/Fludd CLIPS/Dynamic Fludd Nozzle Clip': 2, 'Char/Fludd CLIPS/Fludd Front Code': 2,
          'Char/Fludd CLIPS/Fludd Backwards': 2},
}
# Mario Main frames "H1"... -> "R1"... and "T1"...
MAIN = {'R': {21: 47, 23: 49, 24: 50, 25: 51, 26: 52, 27: 53, 28: 54, 30: 56, 31: 57, 32: 58},
        'T': {21: 34, 23: 36, 24: 37, 25: 38, 26: 39, 27: 40, 28: 41, 30: 43, 31: 44, 32: 45}}
M = 'Char/Mario CLIPS/'
CLIPS = {
    'R': {'Mario Walking (Hover)': 'Mario Walking (Rocket)', 'Mario (hover) air 2': 'Mario (rocket) air 2',
          'Mario (hover) air 1': 'Mario (rocket) air 1', 'Mario (Hover) Frontflip': 'Mario (rocket) frontflip',
          'Mario Slide (Hover)': 'Mario Rocket Slide', 'Mario (hover) Diveflip': 'Mario (rocket) Diveflip',
          'Mario (hover) backflip': 'Mario (Rocket) backflip', 'Mario FLoating (Hover)': 'Mario (Rocket) Floating',
          'Mario (Hover) Swimming Up': 'Mario (Rocket) Swimming Up'},
    'T': {'Mario Walking (Hover)': 'Mario Walking (Turbo)', 'Mario (hover) air 2': 'Mario air (turbo) 2',
          'Mario (hover) air 1': 'Mario (turbo) air 1', 'Mario (Hover) Frontflip': 'Mario (Turbo) Frontflip',
          'Mario Slide (Hover)': 'Mario Slide (Turbo)', 'Mario (hover) Diveflip': 'Mario (turbo) Diveflip',
          'Mario (hover) backflip': 'Mario (turbo) backflip', 'Mario FLoating (Hover)': 'Mario (Turbo) Floating',
          'Mario (Hover) Swimming Up': 'Mario (Turbo) Swimming Up'},
}
JET_NAMES = ('h_walk', 'h_air_up', 'h_air_down', 'h_dive', 'h_frontflip', 'h_swim1', 'h_swim2')


class NozzleRenderer(W.SwimRenderer):
    """Shows the nozzle worn, leaves the Rocket's jet out and notes where it goes"""
    nozzle = {}
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.rocket = []
    def elements(self, ctx, els, path):
        rest = []
        for el in els:
            if X.norm(el.get('libraryItemName') or '') == ROCKET_JET:
                self.rocket.append(cairo.Matrix.multiply(X.matrix_of(el), ctx.get_matrix()))
                continue
            rest.append(el)
        super().elements(ctx, rest, path)
    def symbol(self, ctx, name, frame=0, path=None):
        if name in self.nozzle:
            frame = self.nozzle[name]
        return super().symbol(ctx, name, frame, path)


S.JetRenderer = NozzleRenderer


def swap(n, clip):
    short = clip[len(M):] if clip.startswith(M) else clip
    return M + CLIPS[n][short] if short in CLIPS[n] else clip


def jet_items(js):
    items = ', '.join(f'{{{m.xx:.4f}f, {m.yx:.4f}f, {m.xy:.4f}f, {m.yy:.4f}f, {m.x0:.2f}f, {m.y0:.2f}f, {int(fr)}}}'
                      for m, fr in js)
    return f'{{{len(js)}, {{{items}}}}}'


BUDGET = 235000  # pixels per atlas, with room left for the packing


def split_atlases(proj, low, pngs, who='mario'):
    """gfx/<who>_<low><k>.t3s, in order; returns the first image of each, then the count"""
    from PIL import Image
    for f in os.listdir(os.path.join(proj, 'gfx')):
        if re.fullmatch(rf'{who}_{low}\d*\.t3s', f):
            os.remove(os.path.join(proj, 'gfx', f))
    firsts, acc = [0], 0
    for i, png in enumerate(pngs):
        w, h = Image.open(os.path.join(proj, 'gfx', png)).size
        if acc and acc + (w + 2) * (h + 2) > BUDGET:
            firsts.append(i)
            acc = 0
        acc += (w + 2) * (h + 2)
    firsts.append(len(pngs))
    for k in range(len(firsts) - 1):
        with open(os.path.join(proj, 'gfx', f'{who}_{low}{k}.t3s'), 'w') as fh:
            fh.write('--atlas -f rgba8888 -z auto\n')
            fh.write(''.join(p + '\n' for p in pngs[firsts[k]:firsts[k + 1]]))
    return firsts


def luigi_main(x, proj):
    S.LUIGI = True  # main_jets() reads "Luigi Main"
    char_clip = X.matrix_of(S.find_instance(x, S.CHAR, 4, lambda e: e.get('name') == 'charClip'))
    lengths = {}
    for h in ('luigi_sprites.h', 'luigi_extra.h'):
        text = open(os.path.join(proj, 'source', h)).read()
        lengths.update({n: len(v.split(',')) for n, v in re.findall(r'luigi_anim_(\w+)\[\] = \{([^}]*)\}', text)})

    def not_extra(e):
        n = X.norm(e.get('libraryItemName'))
        return not any(k in n for k in ('Lineless', 'WaterBlast', 'Waterblast'))

    def main_inst(mframe):
        lf = S.luigi_frame(x, mframe)
        inst = S.find_instance(x, S.LUIGI_MAIN, lf, not_extra)
        return inst, X.norm(inst.get('libraryItemName')), lf

    hdr = ['// Luigi with the Rocket and Turbo nozzles, generated by tools/export_nozzles.py --luigi',
           '#ifndef LUIGI_NOZZLES_H', '#define LUIGI_NOZZLES_H', '', '#include "sprite.h"', '', '']
    for n in ('R', 'T'):
        low = n.lower()
        outdir = os.path.join(proj, 'gfx', 'luigi_' + low)
        os.makedirs(outdir, exist_ok=True)
        for f in os.listdir(outdir):
            if f.endswith('.png'):
                os.remove(os.path.join(outdir, f))
        NozzleRenderer.nozzle = {X.norm(k): v for k, v in DYNAMIC[n].items()}
        NozzleRenderer.force = {}
        images, frames, anims, jets = {}, [], {}, {}

        def add(out):
            out = out or S.empty_image()
            key = hashlib.sha1(out[0] + bytes(f'{out[1]},{out[2]}', 'ascii')).hexdigest()
            if key not in images:
                images[key] = len(frames)
                png = f'{low}_{len(frames):03d}.png'
                with open(os.path.join(outdir, png), 'wb') as fh:
                    fh.write(out[0])
                frames.append((png, out[1], out[2]))
            return images[key]

        def note(name, out, r):
            anims.setdefault(name, []).append(add(out))
            if name in JET_NAMES:
                jets.setdefault(name, []).append(r.jets)

        # the hover animations of luigi_sprites.h, on Luigi Main's R1... / T1... frames
        for name, main_frame, clip, rng, nested in S.HOVER_ANIMS:
            inst, clip, lf = main_inst(MAIN[n].get(main_frame, main_frame))
            base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
            first = (27 if n == 'R' else 54) if name == 'h_frontflip' else 0
            for f in range(lengths[name]):
                if nested:
                    out, r = S.render(x, clip, 0, base, ('Wing Code',), (lf, char_clip), (nested, f))
                else:
                    out, r = S.render(x, clip, first + f, base, ('Wing Code',), (lf, char_clip))
                note(name, out, r)

        # swimming: "Luigi Floating" shows its frames 1 and 3, "Luigi Swimming Up" 1 and 2
        for name, mframe, fs in (('h_swim1', 31, (0, 2)), ('h_swim2', 32, (0, 1))):
            inst, clip, lf = main_inst(MAIN[n][mframe])
            base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
            for f in fs:
                note(name, *S.render(x, clip, f, base, (), (lf, char_clip)))

        # flying (its pivot is luigi_extra.h's) and lava
        inst, fly, _ = main_inst(71)
        full = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
        base = cairo.Matrix(full.xx, full.yx, full.xy, full.yy, 0, 0)
        turn = S.find_instance(x, fly, 3, lambda e: X.norm(e.get('libraryItemName')) == 'Luigi Flying Turn')
        for name, sym, b in (('h_fly', fly, base), ('h_fly_turn', 'Luigi Flying Turn', cairo.Matrix.multiply(X.matrix_of(turn), base))):
            for f in range(lengths[name]):
                note(name, S.render(x, sym, f, b, ())[0], None)
        inst, lava, _ = main_inst(68)
        base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
        for f in range(lengths['h_lava']):
            note('h_lava', S.render(x, lava, f, base, ('Wing Code',))[0], None)

        if n == 'R':
            places = {}
            for name, fr in (('h_walk', 47), ('h_air_up', 49), ('h_air_down', 50), ('h_swim1', 57), ('h_swim2', 58)):
                el = S.find_instance(x, S.LUIGI_MAIN, S.luigi_frame(x, fr), lambda e: X.norm(e.get('libraryItemName')) == ROCKET_JET)
                places[name] = cairo.Matrix.multiply(X.matrix_of(el), char_clip)
            jet_idx = []
            for f in range(24):
                rec = S.render(x, ROCKET_JET, f, places['h_walk'], ())[0]
                jet_idx.append(add(rec) if rec else -1)

        pngs = [f'luigi_{low}/{png}' for png, _, _ in frames]
        firsts = split_atlases(proj, low, pngs, 'luigi')
        hdr.append(f'// the {"Rocket" if n == "R" else "Turbo"} nozzle: its atlases (luigi_{low}0.t3x...), the first image')
        hdr.append('// of each, and the hover animations drawn with them')
        hdr.append(f'#define LUIGI_{n}_SHEETS {len(firsts) - 1}')
        hdr.append(f'static const u16 luigi_{low}_sheet_first[] = {{{", ".join(map(str, firsts))}}};')
        hdr.append(f'static const SpriteFrame luigi_{low}_frames[] = {{')
        hdr += [f'\t{{{i}, {ox}, {oy}}},' for i, (_, ox, oy) in enumerate(frames)]
        hdr.append('};')
        for name, idx in anims.items():
            hdr.append(f'static const u16 luigi_{low}_anim_{name[2:]}[] = {{{", ".join(map(str, idx))}}};')
        hdr.append('')
        if n == 'T':
            hdr.append("// the Turbo's water jets, from the jet's origin to Luigi's feet")
            for name in JET_NAMES:
                hdr.append(f'static const JetFrame luigi_jets_t_{name[2:]}[] = {{')
                hdr += [f'\t{jet_items(js)},' for js in jets.get(name, [[]])]
                hdr.append('};')
        else:
            hdr.append('// "Rocket WaterBlast", frames 1 to 24 (-1: empty), drawn where Luigi Main\'s R1 puts it,')
            hdr.append('// and how much the air and swimming frames move it')
            hdr.append(f'static const s16 luigi_rocket_jet[] = {{{", ".join(map(str, jet_idx))}}};')
            w = places['h_walk']
            hdr.append(f'#define LUIGI_ROCKET_JET_ORIGIN {w.x0:.2f}f, {w.y0:.2f}f')
            hdr.append(f'#define LUIGI_ROCKET_JET_SCALE {w.xx:.4f}f, {w.yy:.4f}f')
            for name in ('h_air_up', 'h_air_down', 'h_swim1', 'h_swim2'):
                p = places[name]
                hdr.append(f'#define LUIGI_ROCKET_JET_{name[2:].upper()} {p.x0 - w.x0:.2f}f, {p.y0 - w.y0:.2f}f')
        hdr.append('')
        print(f'Luigi {n}: {len(frames)} images')
    hdr.append('#endif')
    with open(os.path.join(proj, 'source', 'luigi_nozzles.h'), 'w') as fh:
        fh.write('\n'.join(hdr) + '\n')


def main():
    x = X.XFL(sys.argv[1])
    if '--luigi' in sys.argv:
        return luigi_main(x, sys.argv[2])
    proj = sys.argv[2]
    char_clip = X.matrix_of(S.find_instance(x, S.CHAR, 0, lambda e: e.get('name') == 'charClip'))
    hdr = ['// Mario with the Rocket and Turbo nozzles, generated by tools/export_nozzles.py',
           '#ifndef MARIO_NOZZLES_H', '#define MARIO_NOZZLES_H', '', '#include "sprite.h"', '',
 '']

    for n in ('R', 'T'):
        low = n.lower()
        outdir = os.path.join(proj, 'gfx', 'mario_' + low)
        os.makedirs(outdir, exist_ok=True)
        for f in os.listdir(outdir):
            if f.endswith('.png'):
                os.remove(os.path.join(outdir, f))
        NozzleRenderer.nozzle = {X.norm(k): v for k, v in DYNAMIC[n].items()}
        images, frames = {}, []

        def add(out):
            out = out or S.empty_image()
            key = hashlib.sha1(out[0] + bytes(f'{out[1]},{out[2]}', 'ascii')).hexdigest()
            if key not in images:
                images[key] = len(frames)
                png = f'{low}_{len(frames):03d}.png'
                with open(os.path.join(outdir, png), 'wb') as fh:
                    fh.write(out[0])
                frames.append((png, out[1], out[2]))
            return images[key]

        anims, jets, rocket = {}, {}, {}

        def note(name, f, idx, r):
            anims.setdefault(name, []).append(idx)
            if name in JET_NAMES:
                jets.setdefault(name, []).append(r.jets)
                if r.rocket and name not in rocket:
                    rocket[name] = r.rocket[0]

        # export_sprites.py's HOVER_ANIMS
        for name, main_frame, clip, rng, nested in S.HOVER_ANIMS:
            main_frame = MAIN[n].get(main_frame, main_frame)
            clip = swap(n, clip)
            inst = S.find_instance(x, S.MAIN, main_frame, lambda e: X.norm(e.get('libraryItemName')) == clip)
            base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
            for f in rng:
                if nested:
                    out, r = S.render(x, clip, 0, base, ('Wing Code',), (main_frame, char_clip), (nested, f))
                else:
                    out, r = S.render(x, clip, f, base, ('Wing Code',), (main_frame, char_clip))
                note(name, f, add(out), r)

        # export_swim.py: the swimming frames, the clip inside the nozzle's wrapper, and drowning
        for name, main_frame, clip, inner in (('h_swim1', 31, W.H_FLOAT, W.FLOAT), ('h_swim2', 32, W.H_SWIM_UP, W.SWIM_UP)):
            main_frame, clip = MAIN[n][main_frame], swap(n, clip)
            inst = S.find_instance(x, S.MAIN, main_frame, lambda e: X.norm(e.get('libraryItemName')) == clip)
            base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
            for f in range(2):
                NozzleRenderer.force = {inner: f}
                out, r = S.render(x, clip, 0, base, (), (main_frame, char_clip))
                note(name, f, add(out), r)
        NozzleRenderer.force = {}
        inst = S.find_instance(x, S.MAIN, 90, lambda e: X.norm(e.get('libraryItemName')) == W.DROWN)
        base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
        for f in range(W.DROWN_FRAMES):
            out, r = S.render(x, W.DROWN, f, base, ())
            note('h_drown', f, add(out), r)

        if n == 'R':
            # "Rocket WaterBlast" in Mario Main, where R1 puts it
            places = {}
            for name, fr in (('h_walk', 47), ('h_air_up', 49), ('h_air_down', 50), ('h_swim1', 57), ('h_swim2', 58)):
                el = S.find_instance(x, S.MAIN, fr, lambda e: X.norm(e.get('libraryItemName')) == ROCKET_JET)
                places[name] = cairo.Matrix.multiply(X.matrix_of(el), char_clip)
            jet_idx = []
            for f in range(24):
                rec = S.render(x, ROCKET_JET, f, places['h_walk'], ())[0]
                jet_idx.append(add(rec) if rec else -1)

        # the shared clips of export_wings.py (flying) and export_lava.py
        inst = S.find_instance(x, S.MAIN, 71, lambda e: X.norm(e.get('libraryItemName')) == 'Mario Flying')
        full = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
        base = cairo.Matrix(full.xx, full.yx, full.xy, full.yy, 0, 0)
        turn = S.find_instance(x, 'Mario Flying', 3, lambda e: X.norm(e.get('libraryItemName')) == 'Mario Flying Turn')
        for name, sym, rng, b in (('h_fly', 'Mario Flying', range(3), base),
                                  ('h_fly_turn', 'Mario Flying Turn', range(7), cairo.Matrix.multiply(X.matrix_of(turn), base))):
            for f in rng:
                note(name, f, add(S.render(x, sym, f, b, ())[0]), None)
        for name, main_frame, clip, count, skip in (('h_lava', 68, M + 'Mario Lava Animation', 8, ('Wing Code',)),):
            inst = S.find_instance(x, S.MAIN, main_frame, lambda e: X.norm(e.get('libraryItemName')) == clip)
            base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
            for f in range(count):
                note(name, f, add(S.render(x, clip, f, base, skip)[0]), None)

        # atlases of 512x512 at most (1 MB): a bigger texture, loaded in the middle
        # of a course, often finds no free piece of memory that big
        firsts = split_atlases(proj, low, [f'mario_{low}/{png}' for png, _, _ in frames])
        hdr.append(f'// the {"Rocket" if n == "R" else "Turbo"} nozzle: its atlases (mario_{low}0.t3x...), the first image')
        hdr.append('// of each, and the hover animations drawn with them')
        hdr.append(f'#define MARIO_{n}_SHEETS {len(firsts) - 1}')
        hdr.append(f'static const u16 mario_{low}_sheet_first[] = {{{", ".join(map(str, firsts))}}};')
        hdr.append(f'static const SpriteFrame mario_{low}_frames[] = {{')
        hdr += [f'\t{{{i}, {ox}, {oy}}},' for i, (_, ox, oy) in enumerate(frames)]
        hdr.append('};')
        for name, idx in anims.items():
            hdr.append(f'static const u16 mario_{low}_anim_{name[2:]}[] = {{{", ".join(map(str, idx))}}};')
        hdr.append('')
        if n == 'T':
            hdr.append("// the Turbo's water jets, from the jet's origin to Mario's feet")
            for name in JET_NAMES:
                hdr.append(f'static const JetFrame mario_jets_t_{name[2:]}[] = {{')
                hdr += [f'\t{jet_items(js)},' for js in jets.get(name, [[]])]
                hdr.append('};')
        else:
            hdr.append('// "Rocket WaterBlast", frames 1 to 24 (-1: empty), drawn where R1 puts it,')
            hdr.append('// and how much the air and swimming frames move it')
            hdr.append(f'static const s16 mario_rocket_jet[] = {{{", ".join(map(str, jet_idx))}}};')
            w = places['h_walk']
            hdr.append('// where R1 puts the clip\'s origin, from Mario\'s feet (its "ChargeLine"s are drawn from there)')
            hdr.append(f'#define ROCKET_JET_ORIGIN {w.x0:.2f}f, {w.y0:.2f}f')
            hdr.append(f'#define ROCKET_JET_SCALE {w.xx:.4f}f, {w.yy:.4f}f')
            for name in ('h_air_up', 'h_air_down', 'h_swim1', 'h_swim2'):
                p = places[name]
                hdr.append(f'#define ROCKET_JET_{name[2:].upper()} {p.x0 - w.x0:.2f}f, {p.y0 - w.y0:.2f}f')
        hdr.append('')
        print(f'{n}: {len(frames)} images')
    hdr.append('#endif')
    with open(os.path.join(proj, 'source', 'mario_nozzles.h'), 'w') as fh:
        fh.write('\n'.join(hdr) + '\n')


if __name__ == '__main__':
    main()
