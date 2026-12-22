"""Level Designer items drawn as they are (trees, fences, pipes, logs...):
python3 export_lditems.py <xfl> <proj>

LDAttachItems() turns most of the item types into the game's own clips (coins,
enemies, platforms: ldlevel.c gives them to the port's objects). The others are
the frame of that number of "LD - Main Item" (LDItem), with the ground of the
same frame of LDItemPlatforms (solid) or LDItemBPlatforms (semi-solid).
gfx/ldodd: the pictures of the types that are clips, for oddly written ones.
-> gfx/lditems/, gfx/lditems.t3s and source/lditems_data.c (lditems.h), with
"LD-CastleLavaCloseBG", the one background only the Level Designer has."""
import os, sys
import cairo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import export_rooms, scan_rooms

TYPES = [10, *range(28, 37), 40, 41, 42, *range(44, 50), *range(85, 146)]
ODD = [n for n in range(1, 85) if n not in TYPES]                 # pictures only (ldodd.t3s)
SOLID = {40, 41, 42, *range(129, 138)}                          # ItemPlatform()
SEMI = {*range(28, 37), 112, 113, 121, 122, 138, 139, 10}       # ItemBPlatform()
FRONT = {*range(140, 144)}                                      # ItemFrontGFX()
FRONT_BACK = {40, 41, 42, *range(28, 37), *range(102, 106), 108, *range(110, 119), 121, 122, 124, 125, 128,
              *range(129, 138), 144, 145}                       # ItemFrontGFXBack(), and the pipes


def picture(x, n, out, clip='LDItem', entities=False):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    r = X.Renderer(x, skip_entities=not entities)
    r.origin = (1, 1, 0, 0)
    r.symbol(cairo.Context(rec), x.linkage[clip], n - 1)
    x0, y0, w, h = rec.ink_extents()
    if w <= 0 or h <= 0:
        return None
    X0, Y0, X1, Y1 = int(x0 // 1), int(y0 // 1), int(-(-(x0 + w) // 1)), int(-(-(y0 + h) // 1))
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, X1 - X0, Y1 - Y0)
    c = cairo.Context(s)
    c.set_source_surface(rec, -X0, -Y0)
    c.paint()
    s.write_to_png(out)
    return X0, Y0, X1 - X0, Y1 - Y0


def mask(x, clip, n):
    S = 1024
    s = cairo.ImageSurface(cairo.FORMAT_A8, S, S)
    c = cairo.Context(s)
    c.set_antialias(cairo.ANTIALIAS_NONE)
    c.translate(S / 2, S / 2)
    r = X.Renderer(x, mask_mode=True)
    r.origin = (1, 1, 0, 0)
    r.symbol(c, x.linkage[clip], n - 1)
    s.flush()
    from PIL import Image
    im = Image.frombuffer('L', (S, S), bytes(s.get_data()), 'raw', 'L', s.get_stride(), 1).point(lambda v: 255 if v >= 128 else 0)
    b = im.getbbox()
    if not b:
        return None
    im = im.crop(b).convert('1')
    return b[0] - S // 2, b[1] - S // 2, im.width, im.height, im.tobytes()


def main():
    xfl, proj = sys.argv[1], sys.argv[2]
    x = X.XFL(xfl)
    d = os.path.join(proj, 'gfx', 'lditems')
    os.makedirs(d, exist_ok=True)
    rows, names, bits = [], [], []
    for n in TYPES:
        # 40's frame has the red cross of the editor over it: 42's is the same pipe
        p = picture(x, 42 if n == 40 else n, os.path.join(d, f'{n}.png'))
        img = -1
        if p:
            img = len(names)
            names.append(f'lditems/{n}.png')
        clip = 'LDItemPlatforms' if n in SOLID else 'LDItemBPlatforms' if n in SEMI else None
        m = mask(x, clip, n) if clip else None
        if m:
            bits.append((n, m))
        fl = 'LDI_SEMI' if n in SEMI else '0'
        layer = 'LDI_FRONT' if n in FRONT else 'LDI_FRONT_BACK' if n in FRONT_BACK else 'LDI_BACK'
        rows.append((n, img, p or (0, 0, 0, 0), f'&mask_{n}' if m else 'NULL', layer, fl))
        print(n, p, m and m[:4])
    odd, oddNames = [], []
    os.makedirs(os.path.join(proj, 'gfx', 'ldodd'), exist_ok=True)
    for n in ODD:
        p = picture(x, n, os.path.join(proj, 'gfx', 'ldodd', f'{n}.png'), entities=True)
        if p and n == 1:  # Mario's start: without the pale box behind him
            from PIL import Image
            f = os.path.join(proj, 'gfx', 'ldodd', '1.png')
            im = Image.open(f).convert('RGBA')
            im.putdata([(0, 0, 0, 0) if c == (255, 255, 255, 51) else c for c in im.getdata()])
            im.save(f)
        if p:
            odd.append((n, len(oddNames), p))
            oddNames.append(f'ldodd/{n}.png')
            if p[3] > 512:  # the cut's shade, the same all the way down: drawn stretched
                from PIL import Image
                f = os.path.join(proj, 'gfx', 'ldodd', f'{n}.png')
                Image.open(f).crop((0, p[3] // 2, p[2], p[3] // 2 + 8)).save(f)
    with open(os.path.join(proj, 'gfx', 'ldodd.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + '\n'.join(oddNames) + '\n')
    # the palette's boxes ("LDSBItem", on their grey), 32x32: the editor's
    icons = []
    os.makedirs(os.path.join(proj, 'gfx', 'ldicons'), exist_ok=True)
    for n in range(1, 146):
        f = os.path.join(proj, 'gfx', 'ldicons', f'{n}.png')
        if 45 <= n <= 50 or 85 <= n <= 100:  # nothing there
            continue
        if picture(x, n if n != 44 else 85, f, 'LDSBItem', True):
            from PIL import Image
            im = Image.open(f)
            im.crop(((im.width - 32) // 2, (im.height - 32) // 2, (im.width - 32) // 2 + 32, (im.height - 32) // 2 + 32)).save(f)
            icons.append(n)
    # 44 came with the 2012 version: the Thwomp of 9-06 on the empty box
    from PIL import Image
    f = os.path.join(proj, 'gfx', 'ldicons', '44.png')
    t = Image.open(os.path.join(xfl, 'LIBRARY', 'Enemies', 'Normal', 'G-Z', 'Thwomps', 'MPA Thwomp.png')).convert('RGBA')
    t.thumbnail((28, 28))
    im = Image.open(f).convert('RGBA')
    im.alpha_composite(t, ((32 - t.width) // 2, (32 - t.height) // 2))
    im.save(f)
    with open(os.path.join(proj, 'gfx', 'ldicons.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join(f'ldicons/{n}.png\n' for n in icons))
    with open(os.path.join(proj, 'gfx', 'lditems.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + '\n'.join(names) + '\n')
    with open(os.path.join(proj, 'source', 'lditems_data.c'), 'w') as f:
        f.write('// Level Designer items, generated by tools/export_lditems.py from the original\n'
                '// ("LD - Main Item", LDItemPlatforms, LDItemBPlatforms)\n#include <3ds.h>\n#include "lditems.h"\n#include "platform_masks.h"\n\n')
        for n, (mx, my, w, h, b) in bits:
            f.write(f'static const u8 bits_{n}[] = {{{", ".join(map(str, b))}}};\n'
                    f'static const ShapeMask mask_{n} = {{{mx}, {my}, {w}, {h}, bits_{n}}};\n')
        f.write('\nconst LdItemInfo ldItemInfo[] = {\n')
        for n, img, p, m, layer, fl in rows:
            f.write(f'\t{{{n}, {img}, {p[0]}, {p[1]}, {p[2]}, {p[3]}, {layer}, {fl}, {m}}},\n')
        f.write('};\nconst int ldItemInfoCount = sizeof(ldItemInfo) / sizeof(ldItemInfo[0]);\n')
        f.write('\nconst LdItemInfo ldOddInfo[] = {\n')
        for n, img, p in odd:
            f.write(f'\t{{{n}, {img}, {p[0]}, {p[1]}, {p[2]}, {p[3]}, LDI_BACK, LDI_ODD, NULL}},\n')
        f.write('};\n\nconst int8_t ldIcons[LDI_TYPES] = {' + ', '.join(str(icons.index(n) if n in icons else -1) for n in range(146)) + '};')
        f.write('\nconst int ldOddInfoCount = sizeof(ldOddInfo) / sizeof(ldOddInfo[0]);\n')
        scan_rooms.init(xfl)
        cid, ox, oy, tiles = export_rooms.export_background(proj, 'LD-CastleLavaCloseBG')
        f.write(f'\nstatic const RoomTile lava_tiles[] = {{\n' + ''.join(f'\t{{"{t}", {tx}, {ty}, 0}},\n' for t, tx, ty in tiles) + '};\n'
                f'const RoomBackground ldLavaBackground = {{"LD-CastleLavaCloseBG", {ox}, {oy}, lava_tiles, {len(tiles)}}};\n')


if __name__ == '__main__':
    main()
