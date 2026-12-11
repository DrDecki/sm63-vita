"""Scans every room of the original XFL project and saves what the inventory
needs to a JSON cache: layers, bounds, objects, warps, and how much of each
layer is actually drawn (for the memory estimate).

usage: scan_rooms.py <xfl_dir> <out.json> [room ...]

Each layer is drawn once into a cairo recording surface, which gives its
bounds and its objects; the recording is then replayed at 1/4 scale to see
which 32x32 blocks of the room hold something.
"""
import sys, os, re, json, math
from multiprocessing import Pool
import numpy as np
import cairo
import xflrender as X

# layers attached by StartChar, in its order. Visible ones are drawn on screen,
# the others are only used with hitTest.
LAYERS = ('Puddle', 'Ice', 'BackGFX', 'Platforms', 'BPlatforms', 'Water', 'Lava', 'FrontGFX', 'Edge', 'CamEdge')
VISIBLE = ('Puddle', 'Ice', 'BackGFX', 'Water', 'FrontGFX')
SCALE = 0.25
BLOCK = 32  # room pixels per coverage block

xfl = None


def room_layers(x):
    rooms = {}
    for link, name in x.linkage.items():
        for s in sorted(LAYERS, key=len, reverse=True):
            if link.endswith(s):
                rooms.setdefault(link[:-len(s)], {})[s] = name
                break
    return {r: v for r, v in rooms.items() if 'BackGFX' in v or 'Platforms' in v}


def backgrounds(root):
    """_root["<room>Background"] = "<linkage>" and its Far/Mid/Close versions"""
    out = {}
    doc = open(os.path.join(root, 'DOMDocument.xml'), encoding='utf-8').read()
    for m in re.finditer(r'_root\[&quot;([^&]+?)(Far|Mid|Close|)Background&quot;\]\s*=\s*&quot;([^&]*)&quot;', doc):
        if m.group(3):
            out.setdefault(m.group(1), {})[m.group(2) or 'Back'] = m.group(3)
    # CDATA scripts keep their quotes
    for m in re.finditer(r'_root\["([^"]+?)(Far|Mid|Close|)Background"\]\s*=\s*"([^"]*)"', doc):
        if m.group(3):
            out.setdefault(m.group(1), {})[m.group(2) or 'Back'] = m.group(3)
    # and _root.CastleBackground = "..." (the castle grounds)
    for m in re.finditer(r'_root\.(\w+?)(Far|Mid|Close|)Background\s*=\s*"([^"]*)"', doc):
        if m.group(3):
            out.setdefault(m.group(1), {})[m.group(2) or 'Back'] = m.group(3)
    return out


def frame_scripts(x, name):
    root = x.symbol(name)
    return [''.join(s.itertext()) for s in root.iter(X.NS + 'script')]


def draw(x, name, mask):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    if mask:
        ctx.set_antialias(cairo.ANTIALIAS_NONE)
    r = X.Renderer(x, mask_mode=mask)
    r.origin = (1, 1, 0, 0)
    r.symbol(ctx, name, X.stop_frame(x, name))
    return rec, r.entities


def coverage(rec, bounds):
    """which BLOCK x BLOCK cells of the bounds have anything drawn in them"""
    x0, y0, w, h = bounds
    W, H = max(1, math.ceil(w * SCALE)), max(1, math.ceil(h * SCALE))
    surf = cairo.ImageSurface(cairo.FORMAT_A8, W, H)
    ctx = cairo.Context(surf)
    ctx.scale(SCALE, SCALE)
    ctx.translate(-x0, -y0)
    ctx.set_source_surface(rec, 0, 0)
    ctx.paint()
    surf.flush()
    a = np.frombuffer(surf.get_data(), np.uint8).reshape(H, surf.get_stride())[:, :W]
    b = int(BLOCK * SCALE)
    gh, gw = math.ceil(H / b), math.ceil(W / b)
    pad = np.zeros((gh * b, gw * b), np.uint8)
    pad[:H, :W] = a
    cells = pad.reshape(gh, b, gw, b).max(axis=(1, 3)) > 0
    return cells


def measured_extents(rec, window=(-8000, -8000, 16000, 16000)):
    cells = coverage(rec, window)
    ys, xs = np.nonzero(cells)
    if not len(xs):
        return None
    return [int(v) for v in (window[0] + xs.min() * BLOCK, window[1] + ys.min() * BLOCK,
            (xs.max() - xs.min() + 1) * BLOCK, (ys.max() - ys.min() + 1) * BLOCK)]


def pack(cells):
    return [''.join('1' if c else '0' for c in row) for row in cells]


def scan(room):
    layers = ROOMS[room]
    recs, ents, scripts, ext = {}, [], {}, {}
    unbounded = []
    for k, n in layers.items():
        rec, e = draw(xfl, n, mask=k not in VISIBLE)
        recs[k] = rec
        for it in e:
            it['layer'] = k
            if 'script' in it:
                it['script'] = it['script'][:4000]
        ents += e
        ex = rec.ink_extents()
        if ex[2] > 0:
            ext[k] = [round(v, 1) for v in ex]
        elif ex[2] < 0:
            unbounded.append(k)  # something like a full paint: measure it by drawing
        scripts[k] = frame_scripts(xfl, n)
    for k in unbounded:
        ex = measured_extents(recs[k])
        if ex:
            ext[k] = ex
    if not ext:
        return room, {'symbols': layers, 'empty': True}
    # like xflrender.py: the room is what the bounded layers cover
    use = [e for k, e in ext.items() if k not in unbounded] or list(ext.values())
    bx0 = math.floor(min(e[0] for e in use)); by0 = math.floor(min(e[1] for e in use))
    bx1 = math.ceil(max(e[0] + e[2] for e in use)); by1 = math.ceil(max(e[1] + e[3] for e in use))
    bounds = (bx0, by0, bx1 - bx0, by1 - by0)
    cov = {k: pack(coverage(recs[k], bounds)) for k in ext}
    return room, {'symbols': layers, 'bounds': bounds, 'extents': ext, 'coverage': cov,
                  'entities': ents, 'scripts': scripts}


def scan_bg(name):
    sym = xfl.linkage.get(name) or (name if name in xfl.symbols else None)
    if not sym:
        return name, None
    rec, _ = draw(xfl, sym, False)
    ex = rec.ink_extents()
    if ex[2] < 0:
        ex = measured_extents(rec)
    if not ex or ex[2] <= 0:
        return name, None
    b = (math.floor(ex[0]), math.floor(ex[1]), math.ceil(ex[2]) + 1, math.ceil(ex[3]) + 1)
    return name, {'symbol': sym, 'bounds': b, 'coverage': pack(coverage(rec, b))}


def init(root):
    global xfl, ROOMS
    xfl = X.XFL(root)
    ROOMS = room_layers(xfl)


def main():
    root, out = sys.argv[1], sys.argv[2]
    init(root)
    rooms = sys.argv[3:] or sorted(ROOMS)
    bgs = backgrounds(root)
    data = {'rooms': {}, 'backgrounds': {}, 'room_backgrounds': bgs}
    with Pool(os.cpu_count(), initializer=init, initargs=(root,)) as p:
        for i, (r, d) in enumerate(p.imap_unordered(scan, rooms)):
            data['rooms'][r] = d
            print(f'[{i + 1}/{len(rooms)}] {r}', flush=True)
        names = sorted({n for v in bgs.values() for n in v.values()})
        for n, d in p.imap_unordered(scan_bg, names):
            data['backgrounds'][n] = d
    with open(out, 'w') as f:
        json.dump(data, f, ensure_ascii=False)


if __name__ == '__main__':
    main()
