"""Objects of Bowser's Trap (8-E2-1, 8-E2-2) and of the enemies it shares with
other courses: the Bully ("Bully Stand", "Bully Walk", "Bully Hurt"), the
Thwomp (its clip with "Thwomp Ground" in Platforms and "Thwomp Bplatforms" in
BPlatforms), 8-E2-1's Thwomp Elevator (its platform "ThwompEleavatorPL"), the
Golden Bullet Bill Launcher and its Bullet Bill (frame "Black": an
AdjustColorFilter on "Gold Bullet Bill Color"), and the Penguin.
usage: export_trap.py <xfl_dir> <project_dir>
Writes gfx/trap/*.png, gfx/trap.t3s and source/trap_sprites.h (offsets from
the clip's origin, and the collision shapes). Running it again gives the same
result.
"""
import sys, os, io, hashlib, math
import cairo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

BULLY = 'Enemies/Normal/A-F/Bully/Clips/'
THWOMP = 'Enemies/Normal/G-Z/Thwomps/'
BILL = 'Enemies/Normal/A-F/Bullet-Bills/'
PENGUIN = 'Enemies/Normal/G-Z/Penguins/'
ITEMS = 'Course Items-PL/In-course Items/'
BIG = 'Enemies/Bosses/Big Bully/'
# AdjustColorFilter of the Gold Bullet Bill's frames: (brightness, contrast, saturation)
BLACK = (-100, 50, -100)
# (name, symbol, frames, scale[, filter])
ANIMS = [('bully_stand', BULLY + 'Bully Stand', [0], 1),
         ('bully_walk', BULLY + 'Bully Walk', list(range(39)), 1),
         ('bully_hurt', BULLY + 'Bully Hurt', [0], 1),
         ('thwomp', THWOMP + 'Thwomp Clip', [2], 1),
         ('elevator', 'Course Clips/8 - Storyline Stars/8 - Tutorials/8-E2-1 Thwomp Elevator', [0], 1),
         ('launcher', BILL + 'Golden Bullet Bill Launcher', list(range(26)), 1),
         ('bill_black', 'Gold Bullet Bill Color', [0], 1, BLACK),
         # the frames of "Penguin Clip" (Idle, Walk, Jump, Tumble, FlyingD, FlyingU, Turn)
         ('penguin_idle', 'Penguin Idle', [0], 1),
         ('penguin_walk', PENGUIN + 'Pengion Walk Animation', list(range(10)), 1),
         ('penguin_jump', PENGUIN + 'Penguin Jump Animation', [0, 1], 1),
         ('penguin_tumble', 'Penguin Tumble', [0], 1),
         ('penguin_flyd', PENGUIN + 'Penguin Fly 1 Animation', list(range(4)), 1),
         ('penguin_flyu', PENGUIN + 'Penguin Fly 2 Animation', list(range(4)), 1),
         ('penguin_turn', PENGUIN + 'Penguin Turn', [0], 1),
         # 2-2A's Switch (its hue -173 filter is left out) and Water Bottle
         ('switch', ITEMS + 'Transportation/Switches/Switch', list(range(22)), 1),
         # "Big Bully Clip": idle, run ("Big Bully Walk"), hurt, dead ("Big Bully Defeated" at (0, -27.5))
         ('bigbully_idle', BIG + 'Big Bully Clip', [0], 1),
         ('bigbully_walk', BIG + 'Big Bully Walk', list(range(18)), 1),
         ('bigbully_hurt', BIG + 'Big Bully Clip', [2], 1),
         ('bigbully_dead', BIG + 'Big Bully Defeated', list(range(61)), 1),
         # taken (frames 3-16): its "splash" clip plays from where it's placed
         ('bottle', ('play', ITEMS + 'Collectables/Water Bottle/Water Bottle Clip'), list(range(2, 17)), 1)]

# Flash's AdjustColor as the swf has it: hue, brightness (an offset of the
# value itself), contrast, then saturation (it keeps the gray: same result)
DELTA = [0, 0.01, 0.02, 0.04, 0.05, 0.06, 0.07, 0.08, 0.1, 0.11, 0.12, 0.14, 0.15, 0.16, 0.17, 0.18, 0.20,
         0.21, 0.22, 0.24, 0.25, 0.27, 0.28, 0.30, 0.32, 0.34, 0.36, 0.38, 0.40, 0.42, 0.44, 0.46, 0.48,
         0.5, 0.53, 0.56, 0.59, 0.62, 0.65, 0.68, 0.71, 0.74, 0.77, 0.80, 0.83, 0.86, 0.89, 0.92, 0.95,
         0.98, 1.0]


def adjust(surf, flt):
    bright, contrast, sat = flt
    c = 127 if contrast == 0 else DELTA[contrast] * 127 + 127 if contrast > 0 else contrast / 100 * 127 + 127
    cs, co = c / 127, 0.5 * (127 - c)
    s = sat / 100 + 1
    lr, lg, lb = 0.3086, 0.6094, 0.0820
    surf.flush()
    d = surf.get_data()
    for i in range(0, len(d), 4):
        a = d[i + 3]
        if not a:
            continue
        b, g, r = (d[i] * 255 / a, d[i + 1] * 255 / a, d[i + 2] * 255 / a)
        lum = lr * r + lg * g + lb * b
        out = []
        for v in (b, g, r):
            v = lum + (v - lum) * s
            v = (v + bright) * cs + co  # the brightness before the contrast, as in the swf
            out.append(int(max(0, min(255, round(v))) * a / 255))
        d[i], d[i + 1], d[i + 2] = out
    surf.mark_dirty()
# (name, symbol, frame, frame taken out of it)
MASKS = [('thwomp_ground', THWOMP + 'Thwomp Ground', 0, None),
         ('thwomp_platform', THWOMP + 'Thwomp Bplatforms', 0, None),
         ('elevator', 'Course Clips/ThwompEleavatorPL', 0, None)]


def render(x, name, frame, scale, flt=None):
    play = isinstance(name, tuple) and name[0] == 'play'
    if play:
        name = name[1]
    # bounded: on an unbounded recording surface, push_group() (alpha, tint) draws nothing
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, cairo.Rectangle(-4096, -4096, 8192, 8192))
    ctx = cairo.Context(rec)
    ctx.scale(scale, scale)
    r = X.Renderer(x, skip_entities=False, play_clips=play)
    r.origin = (1, 1, 0, 0)
    r.symbol(ctx, X.norm(name), frame)
    ex, ey, ew, eh = rec.ink_extents()
    if ew > 4096:  # a group was painted: the ink is the whole surface, find the drawn pixels
        big = cairo.ImageSurface(cairo.FORMAT_ARGB32, 2048, 2048)
        cb = cairo.Context(big)
        cb.set_source_surface(rec, 1024, 1024)
        cb.paint()
        from PIL import Image
        box = Image.frombuffer('RGBA', (2048, 2048), bytes(big.get_data()), 'raw', 'BGRA', 0, 1).getbbox()
        if box:
            ex, ey, ew, eh = box[0] - 1024, box[1] - 1024, box[2] - box[0], box[3] - box[1]
        else:
            ew = 0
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
        if flt:
            adjust(surf, flt)
    buf = io.BytesIO()
    surf.write_to_png(buf)
    return buf.getvalue(), x0, y0


def mask(x, sym, fr, minus=None):
    def rec_of(f):
        rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
        ctx = cairo.Context(rec)
        ctx.set_antialias(cairo.ANTIALIAS_NONE)
        X.Renderer(x, mask_mode=True, skip_entities=False).symbol(ctx, X.norm(sym), f)
        return rec
    rec = rec_of(fr)
    ex, ey, ew, eh = rec.ink_extents()
    x0, y0 = math.floor(ex), math.floor(ey)
    w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0

    def pixels(r):
        surf = cairo.ImageSurface(cairo.FORMAT_A8, w, h)
        c = cairo.Context(surf)
        c.set_source_surface(r, -x0, -y0)
        c.paint()
        surf.flush()
        return surf.get_data(), surf.get_stride()
    data, st = pixels(rec)
    on = [[data[j * st + i] >= 128 for i in range(w)] for j in range(h)]
    if minus is not None:
        d2, st2 = pixels(rec_of(minus))
        on = [[on[j][i] and d2[j * st2 + i] < 128 for i in range(w)] for j in range(h)]
        # keep only the part that's left
        rows = [j for j in range(h) if any(on[j])]
        cols = [i for i in range(w) if any(on[j][i] for j in rows)]
        on = [row[cols[0]:cols[-1] + 1] for row in on[rows[0]:rows[-1] + 1]]
        x0, y0, w, h = x0 + cols[0], y0 + rows[0], cols[-1] + 1 - cols[0], rows[-1] + 1 - rows[0]
    bits = []
    for j in range(h):
        row = [0] * ((w + 7) // 8)
        for i in range(w):
            if on[j][i]:
                row[i >> 3] |= 0x80 >> (i & 7)
        bits += row
    return x0, y0, w, h, bits


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'trap')
    os.makedirs(outdir, exist_ok=True)
    images, frames, anims = {}, [], {}
    for name, sym, frames_, scale, *flt in ANIMS:
        idx = []
        for f in frames_:
            png, ox, oy = render(x, sym, f, scale, flt[0] if flt else None)
            key = hashlib.sha1(png + bytes(f'{ox},{oy}', 'ascii')).hexdigest()
            if key not in images:
                images[key] = len(frames)
                fn = f'trap_{len(frames):03d}.png'
                with open(os.path.join(outdir, fn), 'wb') as fh:
                    fh.write(png)
                frames.append((fn, ox, oy))
            idx.append(images[key])
        anims[name] = idx
    with open(os.path.join(proj, 'gfx', 'trap.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join(f'trap/{fn}\n' for fn, _, _ in frames))
    with open(os.path.join(proj, 'source', 'trap_sprites.h'), 'w') as f:
        f.write('// Objects of Bowser\'s Trap, generated by tools/export_trap.py\n')
        f.write('#ifndef TRAP_SPRITES_H\n#define TRAP_SPRITES_H\n\n#include "sprite.h"\n#include "platform_masks.h"\n\n')
        f.write('static const SpriteFrame trap_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(frames):
            f.write(f'\t{{{i}, {ox}, {oy}}},\n')
        f.write('};\n\n')
        for name, idx in anims.items():
            f.write(f'static const u16 trap_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        f.write('\n')
        for name, sym, fr, minus in MASKS:
            x0, y0, w, h, bits = mask(x, sym, fr, minus)
            f.write(f'static const u8 trap_mask_{name}_bits[] = {{{", ".join(map(str, bits))}}};\n')
            f.write(f'static const ShapeMask trap_mask_{name} = {{{x0}, {y0}, {w}, {h}, trap_mask_{name}_bits}};\n')
        f.write('\n#endif\n')
    print(f'{len(frames)} images:', {k: len(v) for k, v in anims.items()})


if __name__ == '__main__':
    main()
