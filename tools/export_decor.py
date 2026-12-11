#!/usr/bin/env python3
"""Scenery that moves by itself (source/decor.c): its pictures (gfx/decor.t3s,
source/decor_sprites.h) and the castle's flags (source/decor_table.c).

usage: export_decor.py <xfl_dir> <project_dir> [--tiles]

- "Castle Flag Animation" (Castle, C-O): "Castle Flag - 1", "- 2", "- 1" upside
  down (d = -1, ty 7), "- 2", 3 frames each, over and over. xflrender leaves them
  out of those rooms' pictures (ANIMATED_IN_ROOM); with --tiles, the rooms are
  rendered again and only the pixels around the flags are put into their tiles
  (the rest of the tiles stays as it is).
- C-O's castle seen from behind ("Castle Back View (Vectors)"), which the rooms'
  export took for an object (its flags have code): with --tiles, put into C-O's
  tiles (and new tiles in rooms.c where it had none).
- "9-02 Wave Clip": the wave of 9-02's water (decor.c moves it).
- "Lava Bubble" (linkage LavaBubble): the bubbles of 5-1's "Lava Bubble Clip".
"""
import io, os, re, sys, json, subprocess, tempfile
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import export_objects as E

FLAG = 'Course Items-PL/Blocks, Tiles & Other Textures/Castle Constructors/Castle Flag Animation'
# id, symbol, frame, scale
PIECES = [
    ('FLAG_1', FLAG, 0, 1),
    ('FLAG_2', FLAG, 3, 1),
    ('FLAG_3', FLAG, 6, 1),
    ('WAVE', 'Course Clips/9 - Secret Stars/9-02 Tropical Beach/9-02 Wave Clip', 0, 0.5),  # one colour: half is enough
    ('BUBBLE', 'Effects/Lava-Fire/Lava Bubble', 0, 0.4),
]
# 8-16BG (the background of Bowser's last fight): its tower's top moves by itself:
# three "Green Goop" (32 frames, turning +-2.5 a frame by their onClipEvent), "Key -
# Orb of Power", "End Rays" (30 frames), "Laser Firing" (34 frames), a "Shine Light
# Effect" (turning 5 a frame). Left out of its tiles (with --tiles), drawn by decor.c
# over them. Each is drawn as placed in 8-16BG (its scale, turn, colours and
# AdjustColorFilter; not its glows), its origin at its place. id, symbol, frames
BG816 = [
    ('GOOP', 'Bowser Battle 3 Cinema End Green Goop REd trhs', 32),
    ('ORB', 'Key - Orb of Power', 1),
    ('RAYS', 'Bowser Battle Cinema 3 End Rays', 30),
    ('LASER', 'Bowser Battle 3 Cinema Laser Firing', 34),
    ('LIGHT', 'Shine Light Effect', 1),
]
FLAG_ROOMS = ('Castle', 'C-O')
BACK_VIEW = 'Course Clips/C - Castle/Outside Castle/Castle Back View (Vectors)'
BACK_VIEW_AT = (4.9, -373.95)  # in C-O Back GFX
_xfl = {}


def x_of(path):
    if path not in _xfl:
        _xfl[path] = X.XFL(path)
    return _xfl[path]
TILE = 256


def flags(x, room):
    """(layer, x, y, xscale) of each flag in the room, in the coordinates of the code"""
    out = []

    def walk(name, m, depth):
        if depth > 6:
            return
        for el in x.symbol(name).iter(X.NS + 'DOMSymbolInstance'):
            n = X.norm(el.get('libraryItemName'))
            mm = el.find(X.NS + 'matrix/' + X.NS + 'Matrix')
            g = lambda k, d: float(mm.get(k, d)) if mm is not None else d
            a, b, c, d, tx, ty = g('a', 1), g('b', 0), g('c', 0), g('d', 1), g('tx', 0), g('ty', 0)
            A, B, C, D, TX, TY = m
            M = (A * a + C * b, B * a + D * b, A * c + C * d, B * c + D * d, A * tx + C * ty + TX, B * tx + D * ty + TY)
            if n == FLAG:
                code = el.find(X.NS + 'Actionscript/' + X.NS + 'script')
                rnd = code is not None and 'gotoAndPlay(random(8)+1)' in code.text.replace(' ', '')
                out.append((round(M[4], 2), round(M[5], 2), 1 if M[0] > 0 else -1, rnd))
            else:
                walk(n, M, depth + 1)
    walk(x.linkage[room + 'BackGFX'], (1, 0, 0, 1, 0, 0), 0)
    return out


def patch_tiles(xfl, proj, room, places):
    """The room rendered again (without its flags): the pixels around each flag go
    into the tiles of rooms.c"""
    src = open(os.path.join(proj, 'source', 'rooms.c')).read()
    head = re.search(r'\{"%s", (\d+), (\d+), (-?\d+), (-?\d+), [^\n]*\n\t (\w+)_tiles' % re.escape(room), src)
    ox, oy, cid = int(head.group(3)), int(head.group(4)), head.group(5)
    tiles = re.findall(r'\{"([^"]+)", (-?\d+), (-?\d+), 0\}',
                       re.search(r'static const RoomTile %s_tiles\[\] = \{(.*?)\n\};' % cid, src, re.S).group(1))
    out = tempfile.mkdtemp()
    subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), 'xflrender.py'), xfl, out, room],
                   check=True, capture_output=True)
    meta = json.load(open(os.path.join(out, 'room.json')))
    # (C-O's pictures were made bigger than what a render gives now: other origins)
    nx, ny = meta['origin'][0] - ox, meta['origin'][1] - oy
    new = Image.open(os.path.join(out, meta['layers']['BackGFX'])).convert('RGBA')
    # a flag's pictures: x -10.5 to 10.5, y -6 to 7 (upside down: 7 to -5), a pixel more
    boxes = [(int(fx + ox - 12), int(fy + oy - 8), int(fx + ox + 13), int(fy + oy + 9)) for fx, fy, _, _ in places]
    if room == 'C-O':
        # the castle seen from behind, left out before (its flags' code made it an
        # object): all of it, in the tiles it covers (new ones where there were none)
        _, bx0, by0, bw, bh = E.render(x_of(xfl), BACK_VIEW, 0, 1)
        boxes.append((int(BACK_VIEW_AT[0] + bx0 + ox) - 2, int(BACK_VIEW_AT[1] + by0 + oy) - 2,
                      int(BACK_VIEW_AT[0] + bx0 + bw + ox) + 3, int(BACK_VIEW_AT[1] + by0 + bh + oy) + 3))
    shared = re.findall(r'\{"([a-z0-9_]+)", -?\d+, -?\d+, \d+\}', src)
    have = {(int(tx), int(ty)) for _, tx, ty in tiles}
    added = []
    W, H = int(head.group(1)), int(head.group(2))
    for b in boxes:
        for ty in range(b[1] // TILE * TILE, b[3], TILE):
            for tx in range(b[0] // TILE * TILE, b[2], TILE):
                if (tx, ty) in have or not (0 <= tx < W and 0 <= ty < H):
                    continue
                part = new.crop((tx + nx, ty + ny, tx + nx + TILE, ty + ny + TILE))
                if part.getbbox() is None:
                    continue
                name = f'{cid}_back_{tx // TILE}_{ty // TILE}'
                Image.new('RGBA', (TILE, TILE)).save(os.path.join(proj, 'gfx', name + '.png'))
                open(os.path.join(proj, 'gfx', name + '.t3s'), 'w').write(f'-f rgba8888 -z none\n{name}.png\n')
                have.add((tx, ty))
                tiles.append((name, str(tx), str(ty)))
                shared.append(name)
                added.append((name, tx, ty))
    for name, tx, ty in tiles:
        tx, ty = int(tx), int(ty)
        hits = [b for b in boxes if b[0] < tx + TILE and b[2] > tx and b[1] < ty + TILE and b[3] > ty]
        if not hits:
            continue
        assert shared.count(name) == 1, name + ' is used in other places'
        path = os.path.join(proj, 'gfx', name + '.png')
        im = Image.open(path).convert('RGBA')
        for b in hits:
            box = (max(b[0], tx), max(b[1], ty), min(b[2], tx + TILE), min(b[3], ty + TILE))
            im.paste(new.crop((box[0] + nx, box[1] + ny, box[2] + nx, box[3] + ny)), (box[0] - tx, box[1] - ty))
        im.save(path, optimize=True)
        print(room, 'tile', name, len(hits), 'box(es)')
    if added:
        # the new tiles go at the end of the room's layer 0 tiles in rooms.c
        last = re.search(r'(static const RoomTile %s_tiles\[\] = \{.*?)(\n\t\{"[^"]+", -?\d+, -?\d+, 1\},|\n\};)' % cid, src, re.S)
        src = src[:last.end(1)] + ''.join(f'\n\t{{"{n}", {tx}, {ty}, 0}},' for n, tx, ty in added) + src[last.end(1):]
        src = re.sub(r'(\t %s_tiles, )(\d+)' % cid, lambda m: m.group(1) + str(int(m.group(2)) + len(added)), src)
        open(os.path.join(proj, 'source', 'rooms.c'), 'w').write(src)
        print(room, len(added), 'new tiles')


def export_816(x, proj, tiles):
    os.makedirs(os.path.join(proj, 'gfx', 'decor816'), exist_ok=True)
    import cairo
    rows, first = [], {}
    els = {}
    for el in x.symbol('8-16BG').iter(X.NS + 'DOMSymbolInstance'):
        els.setdefault(X.norm(el.get('libraryItemName')).split('/')[-1], el)
    for pid, sym, n in BG816:
        first[pid] = len(rows)
        el = els[sym]
        m = el.find(X.NS + 'matrix/' + X.NS + 'Matrix')
        tx, ty = float(m.get('tx', 0)), float(m.get('ty', 0))
        for f in range(n):
            rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
            ctx = cairo.Context(rec)
            ctx.translate(-tx, -ty)
            r = X.Renderer(x, skip_entities=False, play_clips='loop')
            r.elapsed = f
            r.elements(ctx, [el], ['8-16BG'])
            big = cairo.ImageSurface(cairo.FORMAT_ARGB32, 512, 512)
            c = cairo.Context(big)
            c.set_source_surface(rec, 256, 256)
            c.paint()
            buf = io.BytesIO()
            big.write_to_png(buf)
            im = Image.open(buf).convert('RGBA')
            box = im.getbbox()
            fn = f'decor816/{pid.lower()}_{f}.png'
            im.crop(box).save(os.path.join(proj, 'gfx', fn))
            rows.append((fn, box[0] - 256, box[1] - 256, 1))
    with open(os.path.join(proj, 'gfx', 'decor816.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z none\n' + ''.join(r[0] + '\n' for r in rows))
    with open(os.path.join(proj, 'source', 'decor816_sprites.h'), 'w') as f:
        f.write('// 8-16BG\'s moving parts, generated by tools/export_decor.py\n#ifndef DECOR816_SPRITES_H\n#define DECOR816_SPRITES_H\n\n')
        f.write('enum {\n' + ''.join(f'\tD8_{pid} = {first[pid]}, D8_{pid}_FRAMES = {n},\n' for pid, _, n in BG816) + f'\tD8_COUNT = {len(rows)}\n}};\n\n')
        f.write('// top-left corner of each picture in its symbol, and pixels per unit\n')
        f.write('static const float decor816_sprite_info[D8_COUNT][3] = {\n')
        f.write(''.join(f'\t{{{r[1]:.2f}f, {r[2]:.2f}f, {r[3]:.4f}f}}, // {r[0]}\n' for r in rows))
        f.write('};\n\n#endif\n')
    print(len(rows), '8-16BG pictures')
    if not tiles:
        return
    # its tiles drawn again without those parts, at the same place (origin 64, 64)
    import cairo
    src = open(os.path.join(proj, 'source', 'rooms.c')).read()
    m = re.search(r'static const RoomBackground bg_8_16bg = \{"8-16BG", (-?\d+), (-?\d+), bg_8_16bg_tiles', src)
    ox, oy = int(m.group(1)), int(m.group(2))
    names = re.findall(r'\{"(bg_8_16bg_\d+_\d+)", (\d+), (\d+), 0\}', src)
    W = max(int(a) for _, a, _ in names) + TILE
    H = max(int(b) for _, _, b in names) + TILE
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    r = X.Renderer(x, skip_names=tuple(b[1] for b in BG816))
    r.origin = (1, 1, 0, 0)
    sym = x.linkage.get('8-16BG') or '8-16BG'
    r.symbol(ctx, sym, X.stop_frame(x, sym))
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
    c = cairo.Context(surf)
    c.set_source_surface(rec, ox, oy)
    c.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    img = Image.open(buf).convert('RGBA')
    for name, tx, ty in names:
        tx, ty = int(tx), int(ty)
        img.crop((tx, ty, tx + TILE, ty + TILE)).save(os.path.join(proj, 'gfx', name + '.png'), optimize=True)
        print('8-16BG tile', name)


def main():
    xfl, proj = sys.argv[1], sys.argv[2]
    x = X.XFL(xfl)
    os.makedirs(os.path.join(proj, 'gfx', 'decor'), exist_ok=True)
    rows = []
    for pid, sym, frame, sc in PIECES:
        png, x0, y0, w, h = E.render(x, X.norm(sym), frame, sc)
        fn = f'decor/{pid.lower()}.png'
        Image.open(io.BytesIO(png)).save(os.path.join(proj, 'gfx', fn))
        rows.append((pid, fn, x0 / sc, y0 / sc, sc))
    with open(os.path.join(proj, 'gfx', 'decor.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z none\n' + ''.join(r[1] + '\n' for r in rows))
    with open(os.path.join(proj, 'source', 'decor_sprites.h'), 'w') as f:
        f.write('// decor pieces, generated by tools/export_decor.py\n#ifndef DECOR_SPRITES_H\n#define DECOR_SPRITES_H\n\n')
        f.write('enum {\n' + ''.join(f'\tDS_{r[0]},\n' for r in rows) + '\tDS_COUNT\n};\n\n')
        f.write('// top-left corner of each picture in its symbol, and pixels per unit\n')
        f.write('static const float decor_sprite_info[DS_COUNT][3] = {\n')
        f.write(''.join(f'\t{{{r[2]:.2f}f, {r[3]:.2f}f, {r[4]:.4f}f}}, // {r[0]}\n' for r in rows))
        f.write('};\n\n#endif\n')
    L = ['// The castle\'s flags, generated by tools/export_decor.py', '#include "decor.h"', '',
         'const DecorFlag decor_flags[] = {']
    places = {}
    for room in FLAG_ROOMS:
        places[room] = flags(x, room)
        L += [f'\t{{"{room}", {fx}f, {fy}f, {s}, {"true" if r else "false"}}},' for fx, fy, s, r in places[room]]
    L += ['};', f'const int decor_flag_count = {sum(len(v) for v in places.values())};', '']
    open(os.path.join(proj, 'source', 'decor_table.c'), 'w').write('\n'.join(L))
    print({k: len(v) for k, v in places.items()}, 'flags')
    export_816(x, proj, '--tiles' in sys.argv)
    if '--tiles' in sys.argv:
        for room in FLAG_ROOMS:
            patch_tiles(xfl, proj, room, places[room])


if __name__ == '__main__':
    main()
