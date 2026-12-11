#!/usr/bin/env python3
"""The toxic gas of Hazy Maze Cave (3-6), for source/haze_table.c.

usage: export_haze.py <xfl_dir> <project_dir>

"Hazy Maze Cave - Haze" sits at (0, 0) in 3-6's FrontGFX. Its invisible "box"
("3-6 Haze Box") is hit-tested against Mario's point 7 pixels above his feet
(shapeFlag true): while he's in it, without the metal cap, he loses a point of
health every 48 ticks. The box is kept as a 1-bit mask, like the ice
(IceMask, ActionScript coordinates of the room).
"""
import sys, os, math
import cairo
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

HAZE = 'Course Clips/3 - Hazy Maze Cave/Areas 3-6, 3-7 & 3-8/Hazy Maze Cave - Haze'


def main():
    xfl, proj = sys.argv[1], sys.argv[2]
    x = X.XFL(xfl)
    el = next(e for e in x.symbol(HAZE).iter(X.NS + 'DOMSymbolInstance') if e.get('name') == 'box')
    name, m = X.norm(el.get('libraryItemName')), X.matrix_of(el)
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.transform(m)
    r = X.Renderer(x, mask_mode=True)
    r.origin = (1, 1, 0, 0)
    r.symbol(ctx, name, X.stop_frame(x, name))
    ex = X.ink_box(rec)
    x0, y0 = math.floor(ex[0]), math.floor(ex[1])
    w, h = math.ceil(ex[0] + ex[2]) - x0, math.ceil(ex[1] + ex[3]) - y0
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    ctx = cairo.Context(surf)
    ctx.set_antialias(cairo.ANTIALIAS_NONE)
    ctx.translate(-x0, -y0)
    ctx.transform(m)
    r = X.Renderer(x, mask_mode=True)
    r.origin = (1, 1, x0, y0)
    r.symbol(ctx, name, X.stop_frame(x, name))
    surf.write_to_png('/tmp/haze_3_6.png')
    alpha = Image.open('/tmp/haze_3_6.png').getchannel('A')
    box = alpha.getbbox()
    part = alpha.crop(box).point(lambda v: 255 if v else 0).convert('1')
    pw, ph = part.size
    data = part.tobytes()
    out = ['// Made by tools/export_haze.py, do not edit', '#include "ice.h"', '',
           'static const unsigned char haze_3_6[] = {']
    for i in range(0, len(data), 16):
        out.append('\t' + ', '.join(str(b) for b in data[i:i + 16]) + ',')
    out += ['};', '', 'const IceMask haze_mask = {"3-6", %d, %d, %d, %d, haze_3_6};' % (x0 + box[0], y0 + box[1], pw, ph)]
    with open(os.path.join(proj, 'source', 'haze_table.c'), 'w') as f:
        f.write('\n'.join(out) + '\n')
    print('3-6 haze %dx%d at %d, %d' % (pw, ph, x0 + box[0], y0 + box[1]))


if __name__ == '__main__':
    main()
