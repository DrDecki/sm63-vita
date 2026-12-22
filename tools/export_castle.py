"""Objects of the castle's rooms drawn by the game: the pendulums of C-12 and M3-1
("Pendulum Code": its arm, bell and base, placed by code, and its bell's ground), C-8's switches ("Switch",
frames 0-26) and floating platforms ("Water PL clip", with the shape of "Water
PL Ground" for collisions), and C-13's cover ("C-13 Front GFX Clip", which fades
out when Mario is in the hidden room; drawn at half size, it's only black)
and the part of the stairs that comes and goes with it (Platforms frame 1),
K-1's hill over its little room ("K-1FrontGFXAlpha", which fades the same way),
and C-1's darkness ("C-1 Test Darkness"), lifted as Mario gets more Shines.

usage: export_castle.py <xfl_dir> <project_dir>

Writes gfx/castle/*.png, gfx/castle.t3s, gfx/c1dark/*.png, gfx/c1dark.t3s and
source/castle_sprites.h (offsets
from the clip's origin, in pixels of the image). Running it again gives the
same result.
"""
import sys, os, io, hashlib, math
import cairo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

CLOCK = 'Course Items-PL/Various Platforms/Themed PL/Clock Themed/'
WOOD = 'Course Items-PL/Various Platforms/Coded Wooden PL/'
# (name, symbol, frames, scale)
ANIMS = [('pendulum_arm', CLOCK + 'Pendelum Arm', [0], 1),
         ('pendulum_bell', CLOCK + 'Pendelum Bell', [0], 1),
         ('pendulum_base', CLOCK + 'Pendelum Base', [0], 1),
         ('switch', 'Course Items-PL/In-course Items/Transportation/Switches/Switch', list(range(27)), 1),
         ('water_pl', WOOD + 'Water PL clip', [0], 1),
         # the castle grounds' pipe to 8-E3-1, there once Star[41] is got
         ('grounds_pipe', 'Castle Grounds Warpipe', [0], 1),
         ('c13_cover', 'Course Clips/C - Castle/Castle Inside/Section C & D/C-13 Front GFX Clip', [0], 0.5),
         # C-5's trap door: its right panel (closed), the hinge at the image's
         # right end; castlefx.c turns both panels as the clip's motion tweens do
         ('c5_trap_panel', 'Course Clips/C - Castle/Castle Inside/Section A/C-5 Trap Door', [0], 1),
         # "Peach to Bowser Picture" (C-5, C-13): Bowser, under Peach who fades out
         # as Mario comes near (the room's tiles have Peach)
         ('bowser_picture', 'Course Clips/C - Castle/Paintings/Bowser Picture Clip', [0], 1),
         # K-1's hill over a little room: fades out while Mario
         # is in it
         ('k1_cover', 'K-1FrontGFXAlpha', [0], 1),
         # C-12's clock: "6- Picture", the face of "6-Painting" (Tick Tock Clock),
         # with its four gold numbers (static texts, drawn by clock_numbers())
         ('clock_picture', 'Course Clips/C - Castle/Paintings/6- Picture', [0], 1, (), 'clock'),
         # M3-3's clock hands ("Pendulum Arrow"): the arrow at the end of the arm
         ('clock_arrow', CLOCK + 'Clock Arrow', [0], 1),
         # C-8's painting of Wet-Dry World ("M2-Painting": its frame and picture),
         # not in the room's tiles (outside the Paintings folder)
         ('m2_painting', 'Course Clips/M - Mini Courses/M2 - Wet Dry World/M2-Painting', [1], 1),
         # C-4's three paintings of the Level Designer: a gold frame around black
         ('ld_painting', 'Level Designer Painting Entrance', [0], 1)]
# an atlas of its own, only loaded in C-1: its darkness ("C-1 Test Darkness", in
# Front GFX), black see-through gradients, frames 1 to 7 as the castle is lit up
# (frame 8 is empty), without the patch over the Star Coin door, drawn on its
# own. At a quarter of their size
DARK = [('c1_dark', 'Course Clips/C - Castle/C-1 Test Darkness', list(range(7)), 0.25, ('StarCoin Dorr',)),
        ('c1_dark_door', 'Course Clips/C - Castle/C-1 Test Darkness StarCoin Dorr', [0, 1], 0.25)]
# (name, symbol, frame, frame taken out of it)
MASKS = [('water_pl', WOOD + 'Water PL Ground', 0, None),
         # what a "Pendulum Code" (not graphic) attaches to Platforms: its bell's ground
         ('pendulum_ground', CLOCK + 'Pendelum Ground', 0, None),
         # what a "Pendulum Arrow" attaches to Platforms: its arrow's ground, turned with it
         ('clock_arrow_ground', CLOCK + 'Clock Arrow Ground', 0, None),
         ('grounds_pipe', 'Castle grounds Warpipe ground', 0, None),
         # the stairs over the end of the hidden room's corridor: on frame 1 only
         ('c13_block', 'Course Clips/C - Castle/Castle Inside/Section C & D/C-13 Ground', 0, 1)]


def clock_numbers(ctx):
    """the static texts of "6- Picture": 12, 3, 6, 9 in bold Century 12 (here
    DejaVu Serif), gold (#EAC146), centred in their fields (tx + left, ty, width),
    with a black GlowFilter (an outline) and a BevelFilter (red shadow at the
    lower right, light at the upper left)"""
    for t, x0, y0, w in (('12', -73.9 + 65.25, -26.65, 13.5), ('3', -52.9 + 68.6, -8.6, 6.8),
                         ('6', -73.65 + 68.6, 12.8, 6.8), ('9', -93.7 + 68.6, -8.6, 6.8)):
        ctx.select_font_face('DejaVu Serif', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
        ctx.set_font_size(11)
        e = ctx.text_extents(t)
        bx = x0 + w / 2 - e.x_advance / 2
        by = y0 + 2 + 10.5  # Flash's 2 pixel gutter, then the baseline
        def path(dx=0, dy=0):
            ctx.new_path(); ctx.move_to(bx + dx, by + dy); ctx.text_path(t)
        path(); ctx.set_source_rgb(0, 0, 0); ctx.set_line_width(2); ctx.stroke()
        path(); ctx.set_source_rgb(0xEA / 255, 0xC1 / 255, 0x46 / 255); ctx.fill()
        ctx.save(); path(); ctx.clip()
        # bevel: what the glyph moved up-left doesn't cover is the shadow side
        ctx.push_group(); ctx.set_source_rgba(1, 0, 0, 0.75); ctx.paint()
        ctx.set_operator(cairo.OPERATOR_CLEAR); path(-0.8, -0.8); ctx.fill()
        ctx.pop_group_to_source(); ctx.paint()
        ctx.push_group(); ctx.set_source_rgba(0xFB / 255, 1, 0x9F / 255, 0.75); ctx.paint()
        ctx.set_operator(cairo.OPERATOR_CLEAR); path(0.8, 0.8); ctx.fill()
        ctx.pop_group_to_source(); ctx.paint()
        ctx.restore()


def render(x, name, frame, scale, skip=(), post=None):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.scale(scale, scale)
    r = X.Renderer(x, skip_entities=False, skip_names=skip)
    r.origin = (1, 1, 0, 0)
    r.symbol(ctx, X.norm(name), frame)
    if post == 'clock':
        clock_numbers(ctx)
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
    return buf.getvalue(), x0, y0


def mask(x, sym, fr, minus=None):
    def rec_of(f):
        rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
        ctx = cairo.Context(rec)
        ctx.set_antialias(cairo.ANTIALIAS_NONE)
        X.Renderer(x, mask_mode=True, skip_entities=False).symbol(ctx, X.norm(sym), f)
        return rec
    rec = rec_of(fr)
    ex, ey, ew, eh = X.ink_box(rec)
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


def atlas(x, outdir, prefix, anims_list):
    """renders the clips of anims_list into outdir/<prefix>_NNN.png: (frames, anims)"""
    images, frames, anims = {}, [], {}
    for name, sym, frames_, scale, *skip in anims_list:
        idx = []
        for f in frames_:
            png, ox, oy = render(x, sym, f, scale, *skip)
            if name == 'c5_trap_panel':
                from PIL import Image
                im = Image.open(io.BytesIO(png))
                im = im.crop((-ox, 0, im.width, im.height))
                buf = io.BytesIO()
                im.save(buf, 'PNG')
                png, ox = buf.getvalue(), 0
            key = hashlib.sha1(png + bytes(f'{ox},{oy}', 'ascii')).hexdigest()
            if key not in images:
                images[key] = len(frames)
                fn = f'{prefix}_{len(frames):03d}.png'
                with open(os.path.join(outdir, fn), 'wb') as fh:
                    fh.write(png)
                frames.append((fn, ox, oy))
            idx.append(images[key])
        anims[name] = idx
    return frames, anims


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'castle')
    os.makedirs(outdir, exist_ok=True)
    frames, anims = atlas(x, outdir, 'castle', ANIMS)
    os.makedirs(os.path.join(proj, 'gfx', 'c1dark'), exist_ok=True)
    dark_frames, dark_anims = atlas(x, os.path.join(proj, 'gfx', 'c1dark'), 'c1dark', DARK)
    with open(os.path.join(proj, 'gfx', 'c1dark.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join(f'c1dark/{fn}\n' for fn, _, _ in dark_frames))
    with open(os.path.join(proj, 'gfx', 'castle.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join(f'castle/{fn}\n' for fn, _, _ in frames))
    with open(os.path.join(proj, 'source', 'castle_sprites.h'), 'w') as f:
        f.write('// Objects of the castle\'s rooms, generated by tools/export_castle.py\n')
        f.write('#ifndef CASTLE_SPRITES_H\n#define CASTLE_SPRITES_H\n\n#include "sprite.h"\n#include "platform_masks.h"\n\n')
        f.write('static const SpriteFrame castle_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(frames):
            f.write(f'\t{{{i}, {ox}, {oy}}},\n')
        f.write('};\n\n')
        for name, idx in anims.items():
            f.write(f'static const u16 castle_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        f.write('\n')
        f.write('// gfx/c1dark.t3s\nstatic const SpriteFrame c1dark_frames[] = {\n')
        for i, (_, ox, oy) in enumerate(dark_frames):
            f.write(f'\t{{{i}, {ox}, {oy}}},\n')
        f.write('};\n\n')
        for name, idx in dark_anims.items():
            f.write(f'static const u16 castle_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        f.write('\n')
        for name, sym, fr, minus in MASKS:
            x0, y0, w, h, bits = mask(x, sym, fr, minus)
            f.write(f'static const u8 castle_mask_{name}_bits[] = {{{", ".join(map(str, bits))}}};\n')
            f.write(f'static const ShapeMask castle_mask_{name} = {{{x0}, {y0}, {w}, {h}, castle_mask_{name}_bits}};\n')
        f.write('\n#endif\n')
    print(f'{len(frames)} images:', {k: len(v) for k, v in anims.items()})


if __name__ == '__main__':
    main()
