"""Level Designer tiles: python3 export_ldtiles.py <xfl> <proj>

From the original:
- each tile's picture ("LD - Main Tile", the LDTile clip, frame n), cropped to
  what it draws (they go a few pixels past their 32x32 square) -> gfx/ldtiles/,
  two atlases gfx/ldtiles0.t3s and ldtiles1.t3s;
- each tile's collision, as LDAttachTile (DOMDocument, Layer 1 frame 4) builds
  it: that function is run as is by node (ld/attachtile.js) with mock layers,
  so the long lists of tile numbers are not copied by hand. Its polygons, and
  the "LDTilePlatforms" clip's frame n where a tile attaches it, are drawn into
  32x32 one-bit masks (solid: Platforms, semi: BPlatforms);
-> source/ldtiles_data.c (ldtiles.h)."""
import html, json, os, re, subprocess, sys, tempfile
import cairo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

FIRST, LAST = 100, 760
NS = '{http://ns.adobe.com/xfl/2008/}'


def attach_source(xfl):
    doc = open(os.path.join(xfl, 'DOMDocument.xml'), encoding='utf-8').read()
    for s in re.findall(r'<script><!\[CDATA\[(.*?)\]\]></script>', doc, re.S):
        s = html.unescape(s)
        i = s.find('_root.LDAttachTile = function')
        if i >= 0:
            return s[i:s.index('\n};', i) + 3]
    sys.exit('LDAttachTile not found')


def shapes(xfl):
    with tempfile.TemporaryDirectory() as d:
        src, out = os.path.join(d, 'a.as'), os.path.join(d, 'a.json')
        open(src, 'w').write(attach_source(xfl))
        subprocess.run(['node', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ld', 'attachtile.js'), src, out], check=True)
        return {int(k): v for k, v in json.load(open(out)).items()}


def mask_of(polys, x=None, clip=None):
    """32 rows of 32 bits: the polygons, and the clip's frame drawn at the tile's middle"""
    s = cairo.ImageSurface(cairo.FORMAT_A8, 32, 32)
    c = cairo.Context(s)
    c.set_antialias(cairo.ANTIALIAS_NONE)
    for p in polys:
        c.move_to(*p[0])
        for q in p[1:]:
            c.line_to(*q)
        c.close_path()
        c.fill()
    if clip is not None:
        c.translate(16, 16)
        r = X.Renderer(x, mask_mode=True)
        r.origin = (1, 1, 0, 0)
        r.symbol(c, x.linkage['LDTilePlatforms'], clip)
    s.flush()
    data, stride = s.get_data(), s.get_stride()
    rows = []
    for y in range(32):
        v = 0
        for xx in range(32):
            if data[y * stride + xx] >= 128:
                v |= 1 << (31 - xx)
        rows.append(v)
    return tuple(rows)


SWITCH_BLOCK = 182  # its frames hold clips hidden by their scripts until a switch is on


def picture(x, n, out):
    """the tile's picture, cropped; (x, y) of its top-left from the tile's middle"""
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    r = X.Renderer(x)
    r.origin = (1, 1, 0, 0)
    if n == SWITCH_BLOCK:
        r.symbol(cairo.Context(rec), 'LDSwitchControlledBlock', 0)
    else:
        r.symbol(cairo.Context(rec), x.linkage['LDTile'], n - 1)
    x0, y0, w, h = rec.ink_extents()
    if w <= 0 or h <= 0:
        return None
    x0, y0 = int(x0 // 1), int(y0 // 1)
    W, H = int(-(-(rec.ink_extents()[0] + w - x0) // 1)), int(-(-(rec.ink_extents()[1] + h - y0) // 1))
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
    c = cairo.Context(s)
    c.translate(-x0, -y0)
    c.set_source_surface(rec, 0, 0)
    c.paint()
    s.write_to_png(out)
    return x0, y0, W * H


def main():
    xfl, proj = sys.argv[1], sys.argv[2]
    x = X.XFL(xfl)
    info = shapes(xfl)
    gdir = os.path.join(proj, 'gfx', 'ldtiles')
    os.makedirs(gdir, exist_ok=True)
    pics, masks, mindex = {}, [tuple([0] * 32)], {tuple([0] * 32): 0}
    rows = []
    for n in range(FIRST, LAST + 1):
        t = info.get(n, {})
        objs = t.get('obj', [])
        clip_solid = n - 1 if 'Platforms:LDTilePlatforms' in objs else None
        clip_semi = n - 1 if 'BPlatforms:LDTilePlatforms' in objs else None
        sm = mask_of(t.get('P', []), x, clip_solid)
        if n == SWITCH_BLOCK:
            sm = mask_of([[(0, 0), (32, 0), (32, 32), (0, 32)]])
        se = mask_of(t.get('S', []), x, clip_semi)
        ids = []
        for m in (sm, se):
            if m not in mindex:
                mindex[m] = len(masks)
                masks.append(m)
            ids.append(mindex[m])
        p = None
        if t.get('gfx') and n != 100:
            p = picture(x, n, os.path.join(gdir, f'{n}.png'))
            if p:
                pics[n] = p
        flags = []
        if t.get('gfx') == 'B':
            flags.append('LDT_BACK')
        if t.get('I'):
            flags.append('LDT_ICE')
        if t.get('L'):
            flags.append('LDT_LAVA')
        if any('BreakableBox' in o for o in objs):
            flags.append('LDT_BOX')
        if any('CannonClip' in o for o in objs):
            flags.append('LDT_CANNON')
        if t.get('V'):
            flags.append('LDT_INVIS')
        if n == SWITCH_BLOCK:
            flags.append('LDT_SWITCH')
        rows.append((n, ids[0], ids[1], ' | '.join(flags) or '0'))
    # two atlases, by tile number, each under ~900 000 pixels
    order = sorted(pics)
    half, acc, split = sum(pics[n][2] for n in order) / 2, 0, len(order)
    for i, n in enumerate(order):
        acc += pics[n][2]
        if acc > half:
            split = i
            break
    sheets = (order[:split], order[split:])
    slot = {}
    for k, lst in enumerate(sheets):
        with open(os.path.join(proj, 'gfx', f'ldtiles{k}.t3s'), 'w') as f:
            f.write('--atlas -f rgba8888 -z auto\n')
            for i, n in enumerate(lst):
                f.write(f'ldtiles/{n}.png\n')
                slot[n] = (k, i)
    with open(os.path.join(proj, 'source', 'ldtiles_data.c'), 'w') as f:
        f.write('// Level Designer tiles, generated by tools/export_ldtiles.py from the original\n'
                '// ("LD - Main Tile" pictures, LDAttachTile collision)\n#include "ldtiles.h"\n\n')
        f.write(f'const uint32_t ldTileMasks[{len(masks)}][32] = {{\n')
        for m in masks:
            f.write('\t{' + ', '.join(f'0x{v:08x}' for v in m) + '},\n')
        f.write('};\n\n')
        f.write(f'const LdTileInfo ldTileInfo[LD_TILE_LAST - LD_TILE_FIRST + 1] = {{\n')
        for n, s1, s2, fl in rows:
            sh, im = slot.get(n, (-1, -1))
            ox, oy = (pics[n][0], pics[n][1]) if n in pics else (0, 0)
            f.write(f'\t{{{sh}, {im}, {ox}, {oy}, {s1}, {s2}, {fl}}}, // {n}\n')
        f.write('};\n')
    print(len(pics), 'pictures in', [len(s) for s in sheets], 'sheets,', len(masks), 'masks')


if __name__ == '__main__':
    main()
