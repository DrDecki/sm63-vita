"""The ice of the rooms (their "Ice" layer), for source/ice_table.c and
romfs/col/ice_<room>.bin (the bits, read with the room: v1.1).

usage: export_ice.py <xfl_dir> <project_dir> [--puddle | --invis | --lava] <room>...

With --puddle, the "Puddle" layer instead (Char.Puddle: wet ground, slippery,
that fills FLUDD's tank), for source/puddle_table.c. With --invis, the
"invisground" clip of the "Platforms" layer (walls Mario goes through with the
vanish cap, _root.Invisible), for source/invis_table.c. With --lava, the "Lava"
layer (Mario is burnt when his point is in it), for source/lava_table.c.

The "Ice" layer of a room is never seen: Mario's code only asks whether the
point under his feet is in it (Char.Ice), and he slides there (less friction,
slower steps, pushed down slopes, a dive down steep ones). Each room's layer is
kept as a 1-bit mask of its bounding box, in the coordinates of the
ActionScript code (the room's origin at 0, 0).
"""
import sys, os, json, math, subprocess
import cairo
from PIL import Image


def invis_ground(xfl, room):
    """The alpha of Platforms.invisground, and where its top-left pixel is"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import xflrender as X
    x = X.XFL(xfl)
    plat = x.linkage.get(room + 'Platforms')
    el = next((e for e in x.symbol(plat).iter(X.NS + 'DOMSymbolInstance') if e.get('name') == 'invisground'), None) if plat else None
    if el is None:
        return None, 0, 0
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
    path = f'/tmp/invis_{room}.png'
    surf.write_to_png(path)
    return Image.open(path).getchannel('A'), x0, y0


def main():
    xfl, proj, rooms = sys.argv[1], sys.argv[2], sys.argv[3:]
    layer, name = 'Ice', 'ice'
    if rooms and rooms[0] == '--puddle':
        layer, name, rooms = 'Puddle', 'puddle', rooms[1:]
    if rooms and rooms[0] == '--lava':
        layer, name, rooms = 'Lava', 'lava', rooms[1:]
    if rooms and rooms[0] == '--invis':
        layer, name, rooms = None, 'invis', rooms[1:]
    here = os.path.dirname(os.path.abspath(__file__))
    out = ['// Made by tools/export_ice.py, do not edit', '#include "ice.h"', '',
           f'// the bits are romfs:/col/{name}_<room>.bin, read with the room (collision.c)']
    table = []
    for room in rooms:
        if layer is None:
            alpha, x0, y0 = invis_ground(xfl, room)
            if alpha is None:
                print(f'{room}: no {name}')
                continue
            meta = {'origin': [-x0, -y0]}
        else:
            work = f'/tmp/ice_{room}'
            subprocess.run([sys.executable, os.path.join(here, 'xflrender.py'), xfl, work, room],
                           check=True, capture_output=True)
            meta = json.load(open(os.path.join(work, 'room.json')))
            if layer not in meta['layers']:
                print(f'{room}: no {name}')
                continue
            alpha = Image.open(os.path.join(work, meta['layers'][layer])).getchannel('A')
        box = alpha.getbbox()
        if not box:
            continue
        part = alpha.crop(box).point(lambda v: 255 if v else 0).convert('1')
        w, h = part.size
        data = part.tobytes()
        cid = name + '_' + room.replace('-', '_').lower()
        ox, oy = meta['origin']
        with open(os.path.join(proj, 'romfs', 'col', cid + '.bin'), 'wb') as f:
            f.write(data)
        table.append(f'\t{{"{room}", {box[0] - ox}, {box[1] - oy}, {w}, {h}, NULL}},')
        print(f'{room}: {name} {w}x{h} at {box[0] - ox}, {box[1] - oy}')
    out.append(f'const IceMask {name}_masks[] = {{')
    out += table or ['\t{0},']
    out.append('};\n')
    out.append(f'const int {name}_mask_count = {len(table)};')
    with open(os.path.join(proj, 'source', f'{name}_table.c'), 'w') as f:
        f.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    main()
