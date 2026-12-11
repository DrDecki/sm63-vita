"""The water of the rooms ("<room>Water" clips), for source/water_table.c.

usage: export_water.py <xfl_dir> <project_dir> <room>...

The water is made of "Water Code" clips: each one draws a wave at run time (a row
of points on springs, filled down to WaterDeepness), and Mario swims where he
touches one. In some rooms the wave is the mask of a layer holding a "Water
Block" (two layers of a tiled blue bitmap at 30 % that slide around); there the
wave isn't drawn itself, only the blocks through it. The port draws those with
the average color of the two layers.

Also the currents: invisible clips of the BackGFX that push Mario while he's in
the water (on the castle grounds, under the waterfall).

Coordinates are those of the ActionScript code (the room's origin at 0, 0).
"""
import sys, os, re
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

CODE = 'Effects/Water/Water Code'
BLOCK_ALPHA = 0.30078125
GRADIENT = 'LIBRARY/Effects/Water/Water Blocks/Water Repeat Gradient.png'
DEFAULTS = {'WaterDeepness': 400, 'WaterLength': 500, 'polygons': 50, 'randomwave': 1,
            'waterstength': 0.3, 'redcolor': 40, 'greencolor': 128, 'bluecolor': 215,
            'alpha': 50, 'graphics': False}


def params(script):
    p = dict(DEFAULTS)
    body = re.search(r'onClipEvent\s*\(\s*load\s*\)\s*\{(.*)\}', script or '', re.S)
    for name, value in re.findall(r'(\w+)\s*=\s*([^;\n]+)', body.group(1) if body else ''):
        value = value.strip()
        if name in p:
            if isinstance(p[name], bool):
                p[name] = value == 'true'
            elif re.fullmatch(r'[\d.+\-*/ ()]+', value):
                p[name] = float(eval(value))  # WaterLength = 750+500 (9-03-2)
            else:
                p[name] = float(value)
    return p


def block_color(xfl):
    im = Image.open(os.path.join(xfl, GRADIENT)).convert('RGB')
    data = im.tobytes()
    n = len(data) // 3
    mean = [sum(data[i::3]) / n for i in range(3)]
    # two layers of the same bitmap at 30 %: alpha 1 - 0.7^2, the same average color
    return [round(v) for v in mean], 1 - (1 - BLOCK_ALPHA) ** 2


def waters(x, room):
    # the "<room>Water" clip, and the FrontGFX (Sinking Sand Land and Snowman's
    # Land have their waves there, as the mask of a Water Block)
    out = []
    for key in ('Water', 'FrontGFX'):
        name = x.linkage.get(room + key)
        if name:
            out += waters_of(x, name, key == 'Water' or room in FRONT_WAVES)
    return out


# "Hazy Maze Cave - Haze" at (0, 0) in 3-6's FrontGFX: on its frame 1 (where it
# stops), green Water Code waves show the toxic gas; 3-6 has no Water clip, so
# Mario doesn't swim in them
GAS = {'3-6': 'Course Clips/3 - Hazy Maze Cave/Areas 3-6, 3-7 & 3-8/Hazy Maze Cave - Haze'}


def gas_waves(x, room):
    out = []
    if room not in GAS:
        return out
    for layer in x.symbol(GAS[room]).iter(X.NS + 'DOMLayer'):
        for fr in layer.find(X.NS + 'frames'):
            if int(fr.get('index', 0)) != 1:
                continue
            for el in fr.iter(X.NS + 'DOMSymbolInstance'):
                if X.norm(el.get('libraryItemName')) == CODE:
                    out.append((X.matrix_of(el), code_params(el), False))
    return out


# rooms whose "<room>Water" clip is only an invisible shape (in water.c's
# stillWaters) and whose FrontGFX wave is only drawn over part of it: 3-8 (the
# wave stops at x 1840, the shape goes on to the Shine)
SHAPE_WATER = {'3-8'}


# rooms whose FrontGFX has Water Code waves that are only drawn, out of the
# "<room>Water" clip (Mario doesn't swim in them): 4-10's two pools
DRAWN_WAVES = {'4-10'}


def drawn_waves(x, room):
    name = x.linkage.get(room + 'FrontGFX')
    if room not in DRAWN_WAVES or not name:
        return []
    return [w for w in waters_of(x, name, True) if not w[2]]


# rooms whose "<room>Water" clip is only an invisible shape (where Mario swims),
# the wave being a plain Water Code of the FrontGFX drawn over the same place
# (3-5; 9-10-2's pools)
FRONT_WAVES = {'3-5', '9-10-2'}


def waters_of(x, name, all_layers):
    root = x.symbol(name)
    frame = X.stop_frame(x, name)
    layers = list(root.iter(X.NS + 'DOMLayer'))
    out = []
    for li, layer in enumerate(layers):
        for fr in (layer.find(X.NS + 'frames') if layer.find(X.NS + 'frames') is not None else []):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if not i <= frame < i + d:
                continue
            # a mask: shows what the layers under it hold instead of itself
            masked = layer.get('layerType') == 'mask' and any(
                l.get('parentLayerIndex') == str(li) for l in layers)
            if not all_layers and not masked:
                continue
            for el in fr.iter(X.NS + 'DOMSymbolInstance'):
                if X.norm(el.get('libraryItemName')) == CODE:
                    out += [(X.matrix_of(el), code_params(el), masked)]
                    continue
                # 9-02: the Water Code is inside a "Water Clip" (with a wave)
                for child in first_frame_instances(x, el.get('libraryItemName')):
                    if X.norm(child.get('libraryItemName')) == CODE:
                        out.append((X.matrix_of(child).multiply(X.matrix_of(el)), code_params(child), masked))
    return out


def first_frame_instances(x, name):
    try:
        root = x.symbol(X.norm(name))
    except Exception:
        return []
    out = []
    for layer in root.iter(X.NS + 'DOMLayer'):
        frames = layer.find(X.NS + 'frames')
        if frames is not None and len(frames):
            out += list(frames[0].iter(X.NS + 'DOMSymbolInstance'))
    return out


def code_params(el):
    code = el.find(X.NS + 'Actionscript/' + X.NS + 'script')
    return params(code.text if code is not None else '')


def fl(v):
    s = f'{v:.5g}'
    return s + ('f' if '.' in s or 'e' in s else '.0f')


def currents(x, room):
    """Blank Movieclips of the BackGFX that move Mario while Char.Water is true"""
    from export_rooms import zone_rect, BLANK
    name = x.linkage[room + 'BackGFX']
    frame = X.stop_frame(x, name)
    out = []
    for layer in x.symbol(name).iter(X.NS + 'DOMLayer'):
        for fr in (layer.find(X.NS + 'frames') if layer.find(X.NS + 'frames') is not None else []):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if not i <= frame < i + d:
                continue
            for el in fr.iter(X.NS + 'DOMSymbolInstance'):
                code = el.find(X.NS + 'Actionscript/' + X.NS + 'script')
                if X.norm(el.get('libraryItemName')) != BLANK or code is None or 'Char.Water == true' not in code.text:
                    continue
                text = '\n'.join(l.split('//')[0] for l in code.text.split('\n'))  # 6-1-2's have lines commented out
                speed = {}
                for axis in 'xy':
                    f = re.search(r'Char\.%sspeed = _root\.groundFriction\(_root\.Course\.Char\.%sspeed, ([\d.]+), ([\d.]+)\)' % (axis, axis), text)
                    p = re.search(r'Char\.%sspeed ([-+])= ([\d.]+);' % axis, text)
                    speed[axis] = (float(f.group(1)) if f else 0, float(f.group(2)) if f else 1,
                                   (-1 if p.group(1) == '-' else 1) * float(p.group(2)) if p else 0)
                out.append((zone_rect(el), speed))
    return out


def main():
    xfl, proj, rooms = sys.argv[1], sys.argv[2], sys.argv[3:]
    x = X.XFL(xfl)
    (br, bg, bb), balpha = block_color(xfl)
    c = ['// The water of the rooms, generated by tools/export_water.py', '',
         '#include "water.h"', '']
    table, ctable = [], []
    for room in rooms:
        cs = currents(x, room)
        if cs:
            cid = 'currents_' + re.sub(r'\W', '_', room).lower()
            c.append(f'static const WaterCurrent {cid}[] = {{')
            for (x0, y0, x1, y1), sp in cs:
                (xa, xb, xd), (ya, yb, yd) = sp['x'], sp['y']
                c.append(f'\t{{{fl(x0)}, {fl(y0)}, {fl(x1)}, {fl(y1)}, {fl(xa)}, {fl(xb)}, {fl(xd)}, {fl(ya)}, {fl(yb)}, {fl(yd)}}},')
            c.append('};')
            ctable.append(f'\t{{"{room}", {cid}, {len(cs)}}},')
            print(f'{room}: {len(cs)} current(s)')
        ws = waters(x, room)
        gas = gas_waves(x, room) + drawn_waves(x, room)
        ws += gas
        if room in SHAPE_WATER:
            gas += [w for w in ws if w not in gas]
        if not ws:
            continue
        cid = 'water_' + re.sub(r'\W', '_', room).lower()
        c.append(f'static const WaterDef {cid}[] = {{')
        for m, p, masked in ws:
            if masked:
                r, g, b, a = br, bg, bb, balpha
            else:
                r, g, b, a = int(p['redcolor']), int(p['greencolor']), int(p['bluecolor']), p['alpha'] / 100
            mat = ', '.join(fl(v) for v in (m.xx, m.yx, m.xy, m.yy, m.x0, m.y0))
            c.append(f'\t{{{{{mat}}}, '
                     f'{p["WaterLength"]:g}, {p["WaterDeepness"]:g}, {int(p["polygons"])}, '
                     f'{fl(p["randomwave"])}, {fl(p["waterstength"])}, {"true" if p["graphics"] else "false"}, '
                     f'{r}, {g}, {b}, {round(a * 255)}{", true" if (m, p, masked) in gas else ""}}},'
                     f'{" // through a water block" if masked else ""}{(" // gas" if room in GAS else " // only drawn") if (m, p, masked) in gas else ""}')
        c.append('};')
        table.append(f'\t{{"{room}", {cid}, {len(ws)}}},')
        print(f'{room}: {len(ws)} water clip(s)')
    # C has no empty arrays
    table = table or ['\t{"", NULL, 0},']
    ctable = ctable or ['\t{"", NULL, 0},']
    c += ['', 'const RoomWater room_waters[] = {'] + table + ['};',
          'const int room_water_count = sizeof(room_waters) / sizeof(room_waters[0]);', '',
          'const RoomCurrents room_currents[] = {'] + ctable + ['};',
          'const int room_currents_count = sizeof(room_currents) / sizeof(room_currents[0]);', '']
    with open(os.path.join(proj, 'source', 'water_table.c'), 'w') as f:
        f.write('\n'.join(c))


if __name__ == '__main__':
    main()
