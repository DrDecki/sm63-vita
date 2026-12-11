"""Exports each room's CamEdge and Edge layers as coarse 1-bit masks.

CamEdge is where the view must not go (the camera pushes the middle of each
side of the screen out of it); Edge is where Mario falls out of the course.
Both are big plain shapes, so one bit covers a CELL x CELL square, set if any
pixel of it is. A second frame is exported when the layer has one (1-4: the
King's arena, CamEdge.gotoAndStop(2)).

    python3 tools/export_edges.py <Super_Mario_63_2010> <project>
"""
import math, os, re, sys
import cairo
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
from xflrender import XFL, Renderer, symbol_length

CELL = 4

# clips with code in a CamEdge or Edge that stand still (BC-1's "BC1 CamEdge Rise":
# its _y -= 0.15 is commented out); the moving ones are done by the game's code
# (5-6CamLava, 9-08 CamEdge Wall, BC-Side Lava)
STILL = ('BC1 CamEdge Rise',)

class EdgeRenderer(Renderer):
    def is_entity(self, name):
        return not name.endswith(STILL) and super().is_entity(name)

def mask(xfl, name, frame, bounds):
    x0, y0, w, h = bounds
    W, H = math.ceil(w), math.ceil(h)
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
    ctx = cairo.Context(surf)
    ctx.set_antialias(cairo.ANTIALIAS_NONE)
    ctx.translate(-x0, -y0)
    r = EdgeRenderer(xfl, mask_mode=True)
    r.origin = (1, 1, x0, y0)
    r.symbol(ctx, name, frame)
    img = Image.frombuffer('RGBA', (W, H), bytes(surf.get_data()), 'raw', 'BGRA', surf.get_stride(), 1)
    a = img.getchannel('A').point(lambda v: 255 if v else 0)
    cw, ch = math.ceil(W / CELL), math.ceil(H / CELL)
    big = Image.new('L', (cw * CELL, ch * CELL), 0); big.paste(a, (0, 0))
    small = big.resize((cw, ch), Image.BOX)
    return small.point(lambda v: 255 if v else 0).convert('1'), (cw, ch)

def main():
    src, proj = sys.argv[1], sys.argv[2]
    xfl = XFL(src)
    # a room's star variants (star_rooms[]) repeat its line: keep the first
    rooms = list(dict.fromkeys(re.findall(r'\{"([^"]+)", (\d+), (\d+), (\d+), (\d+), "romfs', open(os.path.join(proj, 'source/rooms.c')).read())))
    out = os.path.join(proj, 'romfs', 'col')
    rows = []
    only = sys.argv[3:]  # these rooms' masks only (the table is written with all)
    for room, w, h, ox, oy in rooms:
        w, h, ox, oy = map(int, (w, h, ox, oy))
        paths = {}
        for k in ('CamEdge', 'Edge'):
            # the case of a linkage isn't always the same (C-O's is "C-OCamedge")
            name = xfl.linkage.get(room + k) or next((v for n, v in xfl.linkage.items() if n.lower() == (room + k).lower()), None)
            files = []
            if name:
                for f in range(min(2, symbol_length(xfl, name))):
                    fn = f'r{room.replace("-", "_")}_{k.lower()}{f + 1}.bin'
                    if only and room not in only:
                        files.append(f'"romfs:/col/{fn}"')
                        continue
                    bits, size = mask(xfl, name, f, (-ox, -oy, w, h))
                    with open(os.path.join(out, fn), 'wb') as fo:
                        fo.write(bits.tobytes())
                    files.append(f'"romfs:/col/{fn}"')
                    bits.save(f'/tmp/{fn}.png')
            paths[k] = files + ['NULL'] * (2 - len(files))
            if not only or room in only:
                print(room, k, name, len(files))
        rows.append(f'\t{{"{room}", {{{", ".join(paths["CamEdge"])}}}, {{{", ".join(paths["Edge"])}}}}},')
    with open(os.path.join(proj, 'source/edges_table.c'), 'w') as f:
        f.write('// Made by tools/export_edges.py\n#include <stddef.h>\n#include "edges.h"\n\nconst RoomEdges room_edges[] = {\n'
                + '\n'.join(rows) + '\n};\nconst int room_edges_count = %d;\n' % len(rows))

main()
