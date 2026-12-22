#!/usr/bin/env python3
"""M2-2's "Mesh Fence": it stands in front of a Silver Star, a Rainbow Star and a
Koopa of the same BackGFX (it comes after them), so the game draws it again over
them. gfx/m22fence.png, gfx/m22fence.t3s.

usage: export_fence.py <xfl_dir> <project_dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cairo
import xflrender as X

FENCE = 53  # its place among "Layer 1"'s elements
x = X.XFL(sys.argv[1])
name = next(k for k in x.symbols if k.endswith('M2-2 BackGFX'))
root = x.symbol(name)
ns = {'x': root.nsmap[None]}
layer = next(l for l in root.iterfind('.//x:DOMLayer', ns) if l.get('name') == 'Layer 1')
elements = layer.find('.//x:DOMFrame', ns).find('x:elements', ns)
for i, e in enumerate(list(elements)):
    if i != FENCE:
        elements.remove(e)
for l in list(layer.getparent()):
    if l is not layer:
        l.getparent().remove(l)
rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
r = X.Renderer(x)
r.origin = (1, 1, 0, 0)
r.symbol(cairo.Context(rec), name, 0)
a, b, w, h = rec.ink_extents()
s = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(w), int(h))
c = cairo.Context(s)
c.set_source_surface(rec, -a, -b)
c.paint()
s.write_to_png(os.path.join(sys.argv[2], 'gfx', 'm22fence.png'))
open(os.path.join(sys.argv[2], 'gfx', 'm22fence.t3s'), 'w').write('--atlas -f rgba8888 -z auto\nm22fence.png\n')
print('at', a, b, 'size', w, h)
