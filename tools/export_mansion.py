"""Boo's Mansion's objects: the Boos ("Ghost Frames": "YI Boo 1" for Chase and
Idle, "YI Boo 2" for Hide), Boo's keys ("4-Boo's Key", frame 2), 4-9's
"Transition Book", and 4-10's King Boo ("King Boo Clip"'s labels, from the
King Boo Code's origin) and windows ("4-Windows" without its beam of light).

usage: export_mansion.py <xfl_dir> <project_dir>

Writes gfx/mansion/*.png, gfx/mansion.t3s and source/mansion_sprites.h (offsets
from the clip's origin). Running it again gives the same result.
"""
import sys, os, io, hashlib, math, struct
import cairo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

B = 'Enemies/Normal/A-F/Boo/'
M = "Course Clips/4 - Boo's Mansion/Mains (4-1, 4-2, 4-8, & 4-10)/"
X9 = "Course Clips/4 - Boo's Mansion/Xtras (4-5, 4-9, 4-11)/"
K = 'Enemies/Bosses/King Boo/'
SW = 'Course Items-PL/In-course Items/Transportation/Switches/Switch'
# King Boo Clip at (-1, 9.75) in the King Boo Code; "King Boo Move" at (0, 0.25) in it
KB = {'skip': ('Boo Eyes 1',)}
ANIMS = [('boo', B + 'Ghost Frames', [0, 1]),
         ('key', M + "4-Boo's Key", [1]),
         # the arrow of the "Invis Cap Arrows" and "Metal Cap Arrows" (2-5 and 4-2)
         ('arrow', 'Course Items-PL/Decoration/Signs & Fences/YI Arrow Animation', list(range(30))),
         # M2-3's six arrows (FrontGFX, AdjustColor hue -135), that fade out as the water rises
         ('arrow_m23', 'Course Items-PL/Decoration/Signs & Fences/YI Arrow Animation', list(range(30)), {'adjust': (0, 0, 0, -135)}),
         # the Switches of the mansion with their instance's colors and glows (trap.c's
         # frames 0 to 21): 4-5's green, 4-7's gold, 4-10's (King Boo's fight)
         ('switch_green', SW, list(range(22)), {'adjust': (8, 0, 50, 101), 'glows': [((0, 255, 0), 5, 1.8), ((0, 255, 0), 15, 1)]}),
         ('switch_gold', SW, list(range(22)), {'ct': ((1, 40), (1, 40), (1, 0)), 'adjust': (0, 91, 0, 0),
                                               'glows': [((255, 255, 0), 5, 2.1), ((255, 255, 0), 15, 1)]}),
         ('switch_kb', SW, list(range(22)), {'ct': ((0, 110), (0.7, 0), (1, 120))}),
         # 4-9's book, that closes on Mario and takes him to 4-11: its 47 frames
         ('book', X9 + '4-9 Transition Book', list(range(47))),
         # King Boo: "shine" (the fake Shine, then the fight starts), "hurt", "defeated",
         # "turn", and "move" (its three ways, eyes apart: they blink on their own)
         ('kb_shine', K + 'King Boo Hidden Shine', list(range(210)), {'at': (2.65, -0.30)}),
         ('kb_hurt', K + 'Boo Hurt', list(range(80)), {'at': (-4, -0.25)}),
         # (its big frames, King Boo grown up to twice his size, kept at half size)
         ('kb_defeated', K + 'Boo Defeated', list(range(80)), {'at': (-4, -0.25), 'half': 150 * 150}),
         ('kb_turn', K + 'King Boo Turn around', list(range(15)), {'at': (-1, 9.75)}),
         ('kb_up', K + 'King Boo Move Up', list(range(4)), dict(KB, at=(-1, 10))),
         ('kb_down', K + 'King Boo Move Down', list(range(4)), dict(KB, at=(-1, 10))),
         ('kb_none', K + 'Boo Move Straight', list(range(2)), dict(KB, at=(-1, 0.25))),
         ('kb_eyes', K + 'Boo Eyes 1', list(range(104)), {'at': (-16.65, -12.70)}),
         # 4-10's windows, shut (frame 1) and open (11): the shutter in between is the
         # shut one cut at its bottom edge (mansion.c)
         ('window', "Course Clips/4 - Boo's Mansion/4-Windows", [0, 10], {'hide': 'Layer 4'})]


def render(x, name, frame, opts=None, scale=1):
    opts = opts or {}
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.scale(scale, scale)
    r = X.Renderer(x, skip_entities=False, skip_names=opts.get('skip', ()), play_clips='loop' if 'at' in opts else False)
    r.origin = (1, 1, 0, 0)
    ctx.translate(*opts.get('at', (0, 0)))
    hidden = []
    if 'hide' in opts:
        # a guide layer isn't drawn (taking it out would break the mask layers' links)
        for layer in x.symbol(X.norm(name)).iter(X.NS + 'DOMLayer'):
            if layer.get('name') == opts['hide']:
                hidden.append((layer, layer.get('layerType')))
                layer.set('layerType', 'guide')
    r.symbol(ctx, name, frame)
    for layer, lt in hidden:
        if lt is None:
            del layer.attrib['layerType']
        else:
            layer.set('layerType', lt)
    ex, ey, ew, eh = X.ink_box(rec)
    if ew <= 0:
        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, 1, 1)
        x0 = y0 = 0
    else:
        x0, y0 = math.floor(ex), math.floor(ey)
        w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0
        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
        c2 = cairo.Context(surf)
        c2.set_source_surface(rec, -x0, -y0)
        c2.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    if 'ct' in opts or 'adjust' in opts or 'glows' in opts:
        return colored(buf.getvalue(), x0, y0, opts)
    return buf.getvalue(), x0, y0


def colored(png, x0, y0, opts):
    """an instance's color transform ((multiplier, offset) per channel), then its
    AdjustColorFilter (brightness, contrast, saturation, hue) and GlowFilters
    ((color, blur, strength): the alpha blurred, times strength, under the image)"""
    import numpy as np
    from PIL import Image, ImageFilter
    import adjust_color as AC
    img = Image.open(io.BytesIO(png)).convert('RGBA')
    pad = max([b for _, b, _ in opts.get('glows', [])] or [0])
    if pad:
        big = Image.new('RGBA', (img.width + 2 * pad, img.height + 2 * pad))
        big.paste(img, (pad, pad))
        img, x0, y0 = big, x0 - pad, y0 - pad
    a = np.asarray(img).astype(float)
    # premultiplied by cairo's PNG? no: PNGs are straight alpha
    rgb, alpha = a[..., :3], a[..., 3:4]
    if 'ct' in opts:
        rgb = np.stack([rgb[..., i] * m + o for i, (m, o) in enumerate(opts['ct'])], axis=-1)
        rgb = np.clip(rgb, 0, 255)
    if 'adjust' in opts:
        b, c, s, h = opts['adjust']
        m = AC.adjust_matrix(b, c, s, h)
        full = np.concatenate([rgb, alpha, np.ones(alpha.shape)], axis=2) @ m.T
        rgb = np.clip(full[..., :3], 0, 255)
    out = np.concatenate([rgb, alpha], axis=2)
    base = Image.fromarray(out.astype(np.uint8), 'RGBA')
    res = Image.new('RGBA', base.size)
    for color, blur, strength in opts.get('glows', []):
        mask = base.getchannel('A').filter(ImageFilter.BoxBlur(blur / 2))
        m = np.clip(np.asarray(mask).astype(float) * strength, 0, 255).astype(np.uint8)
        glow = Image.new('RGBA', base.size, color + (255,))
        glow.putalpha(Image.fromarray(m))
        res = Image.alpha_composite(res, glow)
    res = Image.alpha_composite(res, base)
    buf = io.BytesIO()
    res.save(buf, 'PNG')
    return buf.getvalue(), x0, y0


# atlas -> (texture format, animations); the book is only loaded in 4-9, King Boo and
# the windows in 4-10
ATLASES = [('mansion', 'rgba8888', ['boo', 'key', 'arrow', 'switch_green', 'switch_gold', 'switch_kb']), ('mansionbook', 'etc1a4', ['book']),
           ('kingboo', 'etc1a4', [a[0] for a in ANIMS if (a[0].startswith('kb_') or a[0] == 'window') and a[0] != 'kb_defeated']),
           # (one atlas is one 1024x1024 texture: his defeat apart)
           ('kingboo2', 'etc1a4', ['kb_defeated']),
           ('m23arrow', 'rgba8888', ['arrow_m23'])]


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    header = ["// Boo's Mansion's objects, generated by tools/export_mansion.py",
              '#ifndef MANSION_SPRITES_H', '#define MANSION_SPRITES_H', '', '#include "sprite.h"', '']
    for atlas, fmt, names in ATLASES:
        outdir = os.path.join(proj, 'gfx', atlas)
        os.makedirs(outdir, exist_ok=True)
        for old in os.listdir(outdir):
            os.remove(os.path.join(outdir, old))
        images, frames, anims = {}, [], {}
        for name, sym, frames_, *opts in ANIMS:
            if name not in names:
                continue
            idx = []
            o = opts[0] if opts else {}
            for f in frames_:
                png, ox, oy = render(x, sym, f, o)
                sc = 1
                if 'half' in o:
                    w, h = struct.unpack('>II', png[16:24])
                    if w * h > o['half']:
                        png, ox, oy = render(x, sym, f, o, 0.5)
                        sc = 2
                key = hashlib.sha1(png + bytes(f'{ox},{oy},{sc}', 'ascii')).hexdigest()
                if key not in images:
                    images[key] = len(frames)
                    fn = f'{atlas}_{len(frames):03d}.png'
                    with open(os.path.join(outdir, fn), 'wb') as fh:
                        fh.write(png)
                    frames.append((fn, ox, oy, sc))
                idx.append(images[key])
            anims[name] = idx
        with open(os.path.join(proj, 'gfx', atlas + '.t3s'), 'w') as f:
            f.write(f'--atlas -f {fmt} -z auto\n' + ''.join(f'{atlas}/{fn}\n' for fn, *_ in frames))
        header.append(f'static const SpriteFrame {atlas}_frames[] = {{')
        header += [f'\t{{{i}, {ox}, {oy}}},' for i, (_, ox, oy, _) in enumerate(frames)]
        header.append('};')
        if any(sc != 1 for *_, sc in frames):
            # images drawn at this scale (kept smaller in the atlas; their offsets too)
            header.append(f'static const u8 {atlas}_scale[] = {{{", ".join(str(sc) for *_, sc in frames)}}};')
        header += [f'static const u16 {atlas}_anim_{name}[] = {{{", ".join(map(str, idx))}}};' for name, idx in anims.items()]
        header.append('')
        print(f'{atlas}: {len(frames)} images:', {k: len(v) for k, v in anims.items()})
    with open(os.path.join(proj, 'source', 'mansion_sprites.h'), 'w') as f:
        f.write('\n'.join(header) + '#endif\n')


if __name__ == '__main__':
    main()
