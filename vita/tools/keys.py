import os
import re

import numpy as np
from PIL import Image, ImageDraw

WHITE, BLACK, BLUE, GREY = (255, 255, 255), (0, 0, 0), (0, 0, 255), (102, 102, 102)
SS = 8


def circle(r):
    a = np.linspace(0, 2 * np.pi, 41)
    return [(0.5 + r * np.cos(t), 0.5 + r * np.sin(t)) for t in a]


GLYPHS = {
    'L': [[(.2, 0), (.2, 1), (.85, 1)]],
    'R': [[(.15, 1), (.15, 0), (.6, 0), (.8, .1), (.86, .27), (.8, .44), (.6, .54), (.15, .54)], [(.5, .54), (.9, 1)]],
    'square': [[(.05, .05), (.95, .05), (.95, .95), (.05, .95), (.05, .05), (.95, .05)]],
    'cross': [[(.05, .05), (.95, .95)], [(.95, .05), (.05, .95)]],
    'stick up': [circle(.5), [(.5, .75), (.5, .25)], [(.28, .47), (.5, .25), (.72, .47)]],
    'stick down': [circle(.5), [(.5, .25), (.5, .75)], [(.28, .53), (.5, .75), (.72, .53)]],
}

KEYS = {
    6: [((65, 120, 79, 135), 'stick down', BLACK, 1.4), ((174, 108, 195, 139), 'stick up', BLACK, 2)],
    23: [((197, 25, 228, 51), 'square', WHITE, 4)],
    51: [((202, 4, 230, 31), 'L', WHITE, 5)],
    57: [((205, 4, 224, 23), 'R', BLUE, 3.4)],
    61: [((173, 53, 195, 75), 'square', WHITE, 3.4)],
    77: [((217, 35, 228, 47), 'R', BLUE, 2)],
    79: [((209, 55, 219, 67), 'R', BLUE, 2)],
}
START = {'': (193, 120, 207, 136), 'de': (151, 123, 162, 136), 'fr': (196, 123, 207, 136),
         'es': (178, 116, 189, 129), 'it': (187, 123, 197, 136)}
CONTROLS = [((123, 79, 143, 106), 'L', WHITE, 4), ((164, 74, 189, 106), 'square', WHITE, 4),
            ((208, 80, 223, 104), 'R', WHITE, 4), ((40, 33, 64, 64), 'cross', WHITE, 3.4)]


def erase(a, box):
    x0, y0, x1, y1 = box
    left, right = a[y0:y1, x0 - 1].astype(float), a[y0:y1, x1].astype(float)
    t = np.linspace(0, 1, x1 - x0)[None, :, None]
    a[y0:y1, x0:x1] = np.rint(left[:, None] * (1 - t) + right[:, None] * t)


def flat(a, box, colour):
    x0, y0, x1, y1 = box
    part = a[y0:y1, x0:x1].astype(int)
    away = np.abs(part[..., :3] - colour).sum(2)
    plain = part[(away > 120) & (part[..., 3] > 100)]
    a[y0:y1, x0:x1] = np.median(plain, 0)


def draw(im, box, name, colour, width, turn=0):
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    if name not in ('L', 'R'):
        s = min(w, h)
        x0, y0, w, h = x0 + (w - s) / 2, y0 + (h - s) / 2, s, s
    mask = Image.new('L', (im.width * SS, im.height * SS), 0)
    d = ImageDraw.Draw(mask)
    r = width * SS / 2
    c, s = np.cos(np.radians(turn)), np.sin(np.radians(turn))
    for line in GLYPHS[name]:
        pts = []
        for u, v in line:
            px, py = (u - .5) * (w - width - 1), (v - .5) * (h - width - 1)
            pts.append(((x0 + w / 2 + px * c - py * s) * SS, (y0 + h / 2 + px * s + py * c) * SS))
        d.line(pts, fill=255, width=round(2 * r), joint='curve')
        for x, y in pts:
            d.ellipse((x - r, y - r, x + r, y + r), fill=255)
    mask = np.asarray(mask.resize(im.size, Image.BOX)).astype(float)[..., None] / 255
    a = np.asarray(im).astype(float)
    a[..., :3] = a[..., :3] * (1 - mask) + np.array(colour) * mask
    return Image.fromarray(np.rint(a).astype(np.uint8), 'RGBA')


def sprite(im, turn):
    """the "Z" over signs and Toads and in the message boxes: the dark strokes in the cap"""
    a = np.array(im)
    light = a[..., :3].mean(2)
    solid = a[..., 3] > 250
    cap = np.median(a[solid & (light > 190) & (light < 230)], 0)
    ys, xs = np.nonzero(solid & (light < 125))
    box = xs.min() - 1, ys.min() - 1, xs.max() + 2, ys.max() + 2
    part = a[box[1]:box[3], box[0]:box[2]]
    n = np.pad(solid & (light < 125), 2)
    near = np.zeros_like(solid)
    for dy in range(5):
        for dx in range(5):
            near |= n[dy:dy + a.shape[0], dx:dx + a.shape[1]]
    part[near[box[1]:box[3], box[0]:box[2]]] = cap
    return draw(Image.fromarray(a, 'RGBA'), box, 'L', GREY, 3 if im.width > 28 else 2.4, turn)


SPRITES = {'objects/obj_131.png': -5, 'objects/obj_132.png': 9, 'cinema/mz_004.png': -5, 'cinema/mz_005.png': 9,
           'toads/z_029.png': -5, 'toads/z_030.png': 9, 'toads/z_031.png': 9, 'toads/z_032.png': -5,
           'toads/mz_034.png': -5, 'toads/mz_035.png': 9}


FILMS = {'m2party/sheet1.png': (15, 288), 'creditstext/sheet0.png': (716, 149)}


def film(path):
    return FILMS.get(re.sub(r'_..(?=/)', '', '/'.join(path.split('/')[-2:])))


def in_film(im, path, at):
    old = Image.open(os.path.join(os.path.dirname(path), '..', 'objects', 'obj_131.png')).convert('RGBA')
    new = np.asarray(sprite(old, SPRITES['objects/obj_131.png']))
    a = np.array(im)
    part = a[at[1]:at[1] + old.height, at[0]:at[0] + old.width]
    changed = np.abs(new.astype(int) - np.asarray(old)).max(2) > 3
    part[changed] = new[changed]
    return Image.fromarray(a, 'RGBA')


def touches(path):
    if film(path):
        return True
    return bool(re.search(r'/pictures(_..)?/pic_0(00|06|08|09|1[0-8]|23|51|57|61|77|79)\.png$', path)) or \
        '/'.join(path.split('/')[-2:]) in SPRITES


def load(path):
    path = path.replace(os.sep, '/')
    im = Image.open(path).convert('RGBA')
    if not touches(path):
        return im
    if film(path):
        return in_film(im, path, film(path))
    name = '/'.join(path.split('/')[-2:])
    if name in SPRITES:
        return sprite(im, SPRITES[name])
    lang, n = re.search(r'pictures_?(..)?/pic_(\d+)', path).groups()
    n = int(n)
    a = np.array(im)
    if n == 0:
        box = START[lang or '']
        flat(a, box, WHITE)
        return draw(Image.fromarray(a, 'RGBA'), box, 'L', WHITE, 2.6 if not lang else 2)
    keys = KEYS.get(n)
    if not keys:
        first = np.array(Image.open(os.path.join(os.path.dirname(path), 'pic_008.png')).convert('RGBA'))
        keys = []
        for (x0, y0, x1, y1), g, c, w in CONTROLS:
            dx, dy = find(first, a, (x0, y0, x1, y1))
            keys.append(((x0 + dx, y0 + dy, x1 + dx, y1 + dy), g, c, w))
    for box, glyph, colour, width in keys:
        if glyph == 'cross' or colour == BLACK:
            erase(a, box)
        else:
            flat(a, box, colour)
    im = Image.fromarray(a, 'RGBA')
    for box, glyph, colour, width in keys:
        im = draw(im, box, glyph, colour, width)
    return im


def find(first, a, box):
    """how far a key of the first frame has moved on this one"""
    x0, y0, x1, y1 = box
    part = first[y0:y1, x0:x1].astype(int)
    best = None
    for dy in range(-6, 14):
        for dx in range(-6, 14):
            other = a[y0 + dy:y1 + dy, x0 + dx:x1 + dx]
            if other.shape == part.shape:
                off = np.abs(other - part).sum()
                if best is None or off < best[0]:
                    best = off, dx, dy
    return best[1:]
