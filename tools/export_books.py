"""4-11's Snapping Books ("Snapping Book", 167 frames, and the "BookGround" it
attaches to Course.Platforms, 326 frames).

usage: export_books.py <xfl_dir> <project_dir>

The book is drawn in two parts: its bottom half ("Seem 2" and "Bottom Pages",
the same on every frame) and the rest (the top cover that snaps shut, the
eyes), one image per frame; the big ones (the cover on its way down) are kept
at half size. The ground is a collision shape per frame: its masks (the same
ones kept once) go to romfs/col/snapbook.bin, read in 4-11 only.

Writes gfx/snapbook/*.png, gfx/snapbook.t3s, romfs/col/snapbook.bin and
source/snapbook_data.h. Running it again gives the same result.
"""
import sys, os, io, math, hashlib, struct
import cairo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

P = 'Course Items-PL/Various Platforms/Themed PL/Mutant/'
BOOK, GROUND = P + 'Snapping Book', P + 'Snapping Book Ground'
FRAMES, GROUND_FRAMES = 167, 326
BOTTOM = ('Seem 2', 'Bottom Pages')
HALF = 90 * 90  # images bigger than this are kept at half size


def render(x, frame, hide, scale=1):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.scale(scale, scale)
    r = X.Renderer(x, skip_entities=False)
    r.origin = (1, 1, 0, 0)
    # a guide layer isn't drawn (taking it out would break the mask layers' links)
    hidden = []
    for layer in x.symbol(X.norm(BOOK)).iter(X.NS + 'DOMLayer'):
        if layer.get('name') in hide:
            hidden.append((layer, layer.get('layerType')))
            layer.set('layerType', 'guide')
    r.symbol(ctx, BOOK, frame)
    for layer, lt in hidden:
        if lt is None:
            del layer.attrib['layerType']
        else:
            layer.set('layerType', lt)
    ex, ey, ew, eh = X.ink_box(rec)
    x0, y0 = math.floor(ex), math.floor(ey)
    w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    c2 = cairo.Context(surf)
    c2.set_source_surface(rec, -x0, -y0)
    c2.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    return buf.getvalue(), x0, y0, w * h


def ground_mask(x, frame):
    """the ground's frame as a 1-bit mask: (x0, y0, w, h, rows of (w + 7) / 8 bytes)"""
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    r = X.Renderer(x, mask_mode=True)
    r.origin = (1, 1, 0, 0)
    r.symbol(ctx, GROUND, frame)
    ex, ey, ew, eh = X.ink_box(rec)
    if ew <= 0:
        return 0, 0, 0, 0, b''
    x0, y0 = math.floor(ex), math.floor(ey)
    w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0
    surf = cairo.ImageSurface(cairo.FORMAT_A8, w, h)
    c2 = cairo.Context(surf)
    c2.set_source_surface(rec, -x0, -y0)
    c2.paint()
    surf.flush()
    st, d = surf.get_stride(), surf.get_data()
    rs = (w + 7) // 8
    out = bytearray(rs * h)
    for yy in range(h):
        row = d[yy * st:yy * st + w]
        for xx in range(w):
            if row[xx] >= 128:
                out[yy * rs + xx // 8] |= 0x80 >> (xx % 8)
    return x0, y0, w, h, bytes(out)


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'snapbook')
    os.makedirs(outdir, exist_ok=True)
    for old in os.listdir(outdir):
        os.remove(os.path.join(outdir, old))
    images, frames = {}, []

    def add(png, ox, oy, sc):
        key = hashlib.sha1(png + bytes(f'{ox},{oy},{sc}', 'ascii')).hexdigest()
        if key not in images:
            images[key] = len(frames)
            fn = f'snapbook_{len(frames):03d}.png'
            with open(os.path.join(outdir, fn), 'wb') as fh:
                fh.write(png)
            frames.append((fn, ox, oy, sc))
        return images[key]

    png, ox, oy, _ = render(x, 0, ('Eyes', 'Top Pages', 'Seem 1', 'Cody', 'Box'))
    bottom = add(png, ox, oy, 1)
    top = []
    for f in range(FRAMES):
        png, ox, oy, area = render(x, f, BOTTOM)
        sc = 1
        if area > HALF:
            png, ox, oy, _ = render(x, f, BOTTOM, 0.5)
            sc = 2
        top.append(add(png, ox, oy, sc))
    with open(os.path.join(proj, 'gfx', 'snapbook.t3s'), 'w') as f:
        f.write('--atlas -f etc1a4 -z auto\n' + ''.join(f'snapbook/{fn}\n' for fn, *_ in frames))

    masks, ground = {}, []
    for f in range(GROUND_FRAMES):
        m = ground_mask(x, f)
        key = hashlib.sha1(repr(m[:4]).encode() + m[4]).hexdigest()
        if key not in masks:
            masks[key] = (len(masks), m)
        ground.append(masks[key][0])
    ordered = [m for _, m in sorted(masks.values())]
    # u16 count, then per mask s16 x, s16 y, u16 w, u16 h, u32 offset of its rows
    # (from the start of the file), then the rows
    head = struct.pack('<H', len(ordered))
    off = 2 + 12 * len(ordered)
    table, data = b'', b''
    for x0, y0, w, h, bits in ordered:
        table += struct.pack('<hhHHI', x0, y0, w, h, off + len(data))
        data += bits
    with open(os.path.join(proj, 'romfs', 'col', 'snapbook.bin'), 'wb') as f:
        f.write(head + table + data)

    hdr = ["// 4-11's Snapping Books, generated by tools/export_books.py",
           '#ifndef SNAPBOOK_DATA_H', '#define SNAPBOOK_DATA_H', '', '#include "sprite.h"', '',
           'static const SpriteFrame snapbook_frames[] = {']
    hdr += [f'\t{{{i}, {ox}, {oy}}},' for i, (_, ox, oy, _) in enumerate(frames)]
    hdr.append('};')
    hdr.append('// drawn at this scale (kept smaller in the atlas; their offsets too)')
    hdr.append(f'static const u8 snapbook_scale[] = {{{", ".join(str(sc) for *_, sc in frames)}}};')
    hdr.append(f'#define SNAPBOOK_BOTTOM {bottom}')
    hdr.append('// the top cover and the eyes, per frame of "Snapping Book"')
    hdr.append(f'static const u16 snapbook_top[{FRAMES}] = {{{", ".join(map(str, top))}}};')
    hdr.append('// the mask of each frame of "BookGround" (romfs:/col/snapbook.bin)')
    hdr.append(f'static const u8 snapbook_ground[{GROUND_FRAMES}] = {{{", ".join(map(str, ground))}}};')
    hdr.append(f'#define SNAPBOOK_MASKS {len(ordered)}')
    hdr.append('')
    with open(os.path.join(proj, 'source', 'snapbook_data.h'), 'w') as f:
        f.write('\n'.join(hdr) + '#endif\n')
    print(f'snapbook: {len(frames)} images, {len(ordered)} ground masks ({len(data)} bytes)')


if __name__ == '__main__':
    main()
