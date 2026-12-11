"""Renders Mario's animations from the XFL project into a tex3ds atlas.

usage: export_sprites.py <xfl_dir> <project_dir> [--luigi]

--luigi: the same animations from "Luigi Main" (found by the frame labels of
Mario Main), with Luigi's own clip lengths, into gfx/luigi.t3s and
source/luigi_sprites.h (luigi_frames, luigi_anim_*, luigi_jets_*, luigi_rot_*).

Every animation frame is rendered with Mario's feet (the character's origin in the
original game) at (0, 0), cropped, and deduplicated. The frame tables go to
source/mario_sprites.h.

With FLUDD on, Mario Main shows other frames ("H1", "HDive"...) and the clips that
are shared between both show their "Fludd Side" overlays. The water jets ("Mario Wait
WaterBlast") grow and shrink with the button, so they are exported on their own with
where each animation frame places them.
"""
import sys, os, io, hashlib, math
import cairo
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

NS = X.NS
SKIP = ('Wing Code', 'Fludd')  # no wing cap yet, and no FLUDD in the plain animations
JET = 'Char/Mario CLIPS/Mario Wait WaterBlast'
JET_WRAP = 'Char/Mario CLIPS/Mario wait Waterblast 2'
CHAR = 'Char/-=-=MaRiO=-=-/CHARACTER CLIP/Char Main'
MAIN = 'Char/Mario CLIPS/Mario Main'
LUIGI_MAIN = 'Char/Luigi CLIPS/Luigi Main'
LUIGI = '--luigi' in sys.argv
PRE = 'luigi' if LUIGI else 'mario'

# name, Mario Main frame index, clip to animate, frames, nested instance to follow
ANIMS = [
    ('walk', 0, 'Char/Mario CLIPS/Mario (None) Walk', range(80), None),
    ('air_up', 2, 'Char/Mario CLIPS/Mario (None) Air - 2', range(1), None),
    ('air_down', 3, 'Char/Mario CLIPS/Mario (None) Air - 1', range(1), None),
    ('frontflip', 7, 'Char/Mario CLIPS/Mario (none) Frontflip', range(30), None),
    ('land', 63, 'Char/Mario CLIPS/Mario Land', range(8), 'animation'),
    ('dive', 4, 'Char/Mario CLIPS/Mario (None) Dive', range(10), None),
    ('diveflip', 5, 'Char/Mario CLIPS/Mario Diveflip', range(9), None),
    ('backflip', 6, 'Char/Mario CLIPS/Mario Backflip', range(22), None),
    ('spin', 8, 'Char/Mario CLIPS/Mario (none) Spin Attack', range(80), None),
    ('run', 66, 'Char/Mario CLIPS/Mario Running', range(87), None),
    ('ground', 67, 'Char/Mario CLIPS/Mario Ground Pound', range(43), None),
    # bumping into a wall or knocked down by an explosion, then fainting if out of HP;
    # hurt3 is falling the other way
    ('hurt2', 61, 'Char/Mario CLIPS/Mario Hurt 2', range(81), None),
    ('hurt3', 62, 'Char/Mario CLIPS/Mario Hurt 3', range(70), None),
    # hit by an enemy: knocked back, and on the last HP, falling down and fainting
    ('hurt1', 60, 'Char/Mario CLIPS/Mario hurt - 1', range(107), None),
    # bouncing off an enemy
    ('ejump', 64, 'Char/Mario CLIPS/Mario Enemy Jump Animation', range(21), None),
    # reading a sign
    ('sign', 72, 'Char/Mario CLIPS/Mario Sign', range(1), None),
]

# the same with the hover nozzle: frames "H1"... of Mario Main, or the shared clips
HOVER_ANIMS = [
    ('h_walk', 21, 'Char/Mario CLIPS/Mario Walking (Hover)', range(80), None),
    ('h_air_up', 23, 'Char/Mario CLIPS/Mario (hover) air 2', range(1), None),
    ('h_air_down', 24, 'Char/Mario CLIPS/Mario (hover) air 1', range(1), None),
    ('h_frontflip', 28, 'Char/Mario CLIPS/Mario (Hover) Frontflip', range(27), None),
    ('h_land', 63, 'Char/Mario CLIPS/Mario Land', range(8), 'animation'),
    ('h_dive', 25, 'Char/Mario CLIPS/Mario Slide (Hover)', range(8), None),
    ('h_diveflip', 26, 'Char/Mario CLIPS/Mario (hover) Diveflip', range(9), None),
    ('h_backflip', 27, 'Char/Mario CLIPS/Mario (hover) backflip', range(22), None),
    ('h_spin', 30, 'Char/Mario CLIPS/Mario (none) Spin Attack', range(80), None),
    ('h_run', 66, 'Char/Mario CLIPS/Mario Running', range(87), None),
    ('h_ground', 67, 'Char/Mario CLIPS/Mario Ground Pound', range(43), None),
    ('h_hurt2', 61, 'Char/Mario CLIPS/Mario Hurt 2', range(81), None),
    ('h_hurt3', 62, 'Char/Mario CLIPS/Mario Hurt 3', range(70), None),
    ('h_hurt1', 60, 'Char/Mario CLIPS/Mario hurt - 1', range(107), None),
    ('h_ejump', 64, 'Char/Mario CLIPS/Mario Enemy Jump Animation', range(21), None),
    ('h_sign', 72, 'Char/Mario CLIPS/Mario Sign', range(1), None),
]


class JetRenderer(X.Renderer):
    """Draws Mario without the water jets, and notes where each jet goes instead.

    Mario Main places some jets itself (frames H1-H4), so they are looked for in the
    Mario Main frame as well as in the clip. In the hover frontflip, the clip's code
    turns the jet with the spinning body every frame:
        water._rotation = frame._rotation;
    """

    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.jets = []         # (matrix to Mario's feet, drawn in front of Mario)
        self.body_rotation = None
        self.nested = None     # (instance name, frame) of a child clip to show on another frame

    def elements(self, ctx, els, path):
        rest = []
        for el in els:
            name = X.norm(el.get('libraryItemName') or '')
            m = self.override.get(el) or (X.matrix_of(el) if el.tag == X.NS + 'DOMSymbolInstance' else None)
            if el.get('name') == 'frame' and m is not None:
                self.body_rotation = math.atan2(m.yx, m.xx)
            if name == JET_WRAP and self.body_rotation is not None:
                xs, ys = math.hypot(m.xx, m.yx), math.hypot(m.xy, m.yy)
                r = self.body_rotation
                self.override[el] = cairo.Matrix(xs * math.cos(r), xs * math.sin(r), -ys * math.sin(r),
                                                 ys * math.cos(r), m.x0, m.y0)
            if name == JET:
                front = ctx.get_target().ink_extents()[2] > 0
                self.jets.append((cairo.Matrix.multiply(m, ctx.get_matrix()), front))
                continue
            if self.nested and el.get('name') == self.nested[0]:
                super().elements(ctx, rest, path)
                rest = []
                ctx.save()
                ctx.transform(m)
                self.symbol(ctx, name, self.nested[1], path + [name])
                ctx.restore()
                continue
            rest.append(el)
        super().elements(ctx, rest, path)


def find_instance(x, symbol, frame, pred):
    root = x.symbol(symbol)
    for layer in root.iter(NS + 'DOMLayer'):
        for fr in layer.find(NS + 'frames'):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if not i <= frame < i + d:
                continue
            for el in fr.iter(NS + 'DOMSymbolInstance'):
                if pred(el):
                    return el
    raise KeyError(f'{symbol} frame {frame}')


def render(x, name, frame, base, skip=SKIP, main=None, nested=None):
    """main: (Mario Main frame, its transform) to also pick up the jets it places"""
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    r = JetRenderer(x, skip_entities=False, skip_names=skip, nearest=True)
    r.origin = (1, 1, 0, 0)
    r.nested = nested
    if main:
        # Mario Main's own layers, minus the clip being animated: only jets end up drawn there
        ctx.save()
        ctx.transform(main[1])
        sub = JetRenderer(x, skip_entities=False, skip_names=skip, nearest=True)
        main_jets(x, sub, ctx, main[0])
        ctx.restore()
    ctx.save()
    ctx.transform(base)
    r.symbol(ctx, name, frame)
    ctx.restore()
    jets = r.jets
    if main:
        # jets listed before the clip's instance in Mario Main are behind Mario
        jets = [(m, f) for m, f in sub.jets] + jets
    r.jets = jets
    ex, ey, ew, eh = X.ink_box(rec)
    if ew <= 0:
        return None, r
    x0, y0 = math.floor(ex), math.floor(ey)
    w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    c2 = cairo.Context(surf)
    c2.set_source_surface(rec, -x0, -y0)
    c2.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    return (buf.getvalue(), x0, y0), r


def main_jets(x, r, ctx, frame):
    """Jets placed by Mario Main itself on one of its frames, in feet space, with their depth"""
    root = x.symbol(LUIGI_MAIN if LUIGI else MAIN)
    out = []
    for layer in root.iter(NS + 'DOMLayer'):
        for fr in layer.find(NS + 'frames'):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if not i <= frame < i + d:
                continue
            behind = True
            for el in fr.iter(NS + 'DOMSymbolInstance'):
                name = X.norm(el.get('libraryItemName'))
                if name == JET:
                    r.jets.append((cairo.Matrix.multiply(X.matrix_of(el), ctx.get_matrix()), not behind))
                elif 'Lineless' not in name:
                    behind = False


def add_image(out, images, frames, outdir):
    key = hashlib.sha1(out[0] + bytes(f'{out[1]},{out[2]}', 'ascii')).hexdigest()
    if key not in images:
        images[key] = len(frames)
        png = f'{PRE}_{len(frames):03d}.png'
        with open(os.path.join(outdir, png), 'wb') as fh:
            fh.write(out[0])
        frames.append((png, out[1], out[2]))
    return images[key]


def empty_image():
    buf = io.BytesIO()
    cairo.ImageSurface(cairo.FORMAT_ARGB32, 1, 1).write_to_png(buf)
    return buf.getvalue(), 0, 0


def labels(x, sym):
    lab, inst, length = {}, {}, 0
    for layer in x.symbol(sym).iter(NS + 'DOMLayer'):
        fs = layer.find(NS + 'frames')
        for fr in (fs if fs is not None else []):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            length = max(length, i + d)
            if fr.get('name'):
                lab[fr.get('name')] = i
    return lab


def clip_length(x, sym):
    n = 0
    for layer in x.symbol(sym).iter(NS + 'DOMLayer'):
        fs = layer.find(NS + 'frames')
        for fr in (fs if fs is not None else []):
            n = max(n, int(fr.get('index', 0)) + int(fr.get('duration', 1)))
    return n


def luigi_frame(x, f, cache={}):
    """Mario Main's frame f -> Luigi Main's, by the label before it"""
    if not cache:
        cache['m'], cache['l'] = labels(x, MAIN), labels(x, LUIGI_MAIN)
    ml, ll = cache['m'], cache['l']
    best = max((k for k, v in ml.items() if v <= f), key=lambda k: ml[k], default=None)
    return f if best is None else ll[best] + f - ml[best]


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', PRE)
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'):
            os.remove(os.path.join(outdir, f))

    char_clip = X.matrix_of(find_instance(x, CHAR, 4 if LUIGI else 0, lambda e: e.get('name') == 'charClip'))
    images, frames, anims, jets, rotations = {}, [], {}, {}, {}
    hover_skip = ('Wing Code',)
    for hover, table in ((False, ANIMS), (True, HOVER_ANIMS)):
        for name, main_frame, clip, rng, nested in table:
            if LUIGI:
                main_frame = luigi_frame(x, main_frame)
                inst = find_instance(x, LUIGI_MAIN, main_frame, lambda e: not any(
                    k in X.norm(e.get('libraryItemName')) for k in ('Lineless', 'WaterBlast', 'Waterblast')))
                clip = X.norm(inst.get('libraryItemName'))
                n = clip_length(x, clip)
                if nested:
                    n = clip_length(x, X.norm(find_instance(x, clip, 0, lambda e: e.get('name') == nested).get('libraryItemName')))
                if len(rng) > 1:
                    rng = range(27 if name == 'h_frontflip' else max(len(rng), n))
            else:
                inst = find_instance(x, MAIN, main_frame, lambda e: X.norm(e.get('libraryItemName')) == clip)
            base = cairo.Matrix.multiply(X.matrix_of(inst), char_clip)
            target = clip
            if nested and hover:
                # keep the parent clip, which holds the FLUDD overlay, and animate the child
                pass
            elif nested:
                sub = find_instance(x, clip, 0, lambda e: e.get('name') == nested)
                base = cairo.Matrix.multiply(X.matrix_of(sub), base)
                target = X.norm(sub.get('libraryItemName'))
            idx, jl, rl = [], [], []
            for f in rng:
                if hover:
                    if nested:
                        out, r = render(x, target, 0, base, hover_skip, (main_frame, char_clip), (nested, f))
                    else:
                        out, r = render(x, target, f, base, hover_skip, (main_frame, char_clip))
                else:
                    out, r = render(x, target, f, base)
                if out is None:  # nothing drawn on this frame
                    out = empty_image()
                    print(f'{name}: frame {f} is empty')
                idx.append(add_image(out, images, frames, outdir))
                jl.append(r.jets)
                rl.append(r.body_rotation)
            anims[name] = idx
            if any(jl):
                jets[name] = jl
            if any(v is not None for v in rl):
                rotations[name] = rl

    # the jet itself: frame 1 is empty, 2-5 get longer
    jet_idx = []
    for f in range(1, 5):
        out, _ = render(x, JET, f, cairo.Matrix(), ())
        jet_idx.append(add_image(out, images, frames, outdir))
    anims['jet'] = jet_idx

    if LUIGI:
        # every jet table Mario has, so the code can pick either
        import re
        for n in re.findall(r'mario_jets_(\w+)\[\]', open(os.path.join(proj, 'source', 'mario_sprites.h')).read()):
            if n not in jets:
                jets[n] = [[] for _ in anims[n]]

    with open(os.path.join(proj, 'gfx', f'{PRE}.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n')
        for png, _, _ in frames:
            f.write(f'{PRE}/{png}\n')

    with open(os.path.join(proj, 'source', f'{PRE}_sprites.h'), 'w') as f:
        f.write(f'// {PRE.capitalize()} animation frames, generated by tools/export_sprites.py\n')
        f.write(f'#ifndef {PRE.upper()}_SPRITES_H\n#define {PRE.upper()}_SPRITES_H\n\n#include "sprite.h"\n\n')
        f.write(f'static const SpriteFrame {PRE}_frames[] = {{\n')
        for i, (_, ox, oy) in enumerate(frames):
            f.write(f'\t{{{i}, {ox}, {oy}}},\n')
        f.write('};\n\n')
        for name, idx in anims.items():
            f.write(f'static const u16 {PRE}_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        f.write('\n// where each frame puts the water jets, from the jet\'s origin to Mario\'s feet\n')
        for name, jl in jets.items():
            f.write(f'static const JetFrame {PRE}_jets_{name}[] = {{\n')
            for js in jl:
                items = ', '.join(f'{{{m.xx:.4f}f, {m.yx:.4f}f, {m.xy:.4f}f, {m.yy:.4f}f, {m.x0:.2f}f, {m.y0:.2f}f, {int(fr)}}}'
                                  for m, fr in js)
                f.write(f'\t{{{len(js)}, {{{items}}}}},\n')
            f.write('};\n')
        for name, rl in rotations.items():
            vals = ', '.join(f'{math.degrees(v):.2f}f' for v in rl)
            f.write(f'\n// rotation of the spinning body ("frame._rotation") on each frame\n')
            f.write(f'static const float {PRE}_rot_{name}[] = {{{vals}}};\n')
        f.write('\n#endif\n')
    print(f'{len(frames)} unique frames:', {k: len(set(v)) for k, v in anims.items()})
    print('jets:', {k: max(len(j) for j in v) for k, v in jets.items()})


if __name__ == '__main__':
    main()
