#!/usr/bin/env python3
import argparse, multiprocessing, os, re, struct, sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import bc3
import keys
import smooth
import zt3x

PAD = 2
GLYPH_PX = 48
FILM = re.compile(r'(creditstext|disclaimer|credits\d|endingfilm|intro|kamekfilm|bowser2[ab]\d|bowser3film|m2air|m2eddie|m2orb|m2party)')
FILM_TILE = 128
PLAIN = re.compile(r'(mario|luigi|objects)')
PLAIN_MAX = 256 * 1024
CHARS = sorted([chr(c) for c in range(0x21, 0x7F)] + [chr(c) for c in range(0xA1, 0x180)] + list('‘’“”„…–—•€™←→↑↓'))


def bleed(a):
    if a[..., 3].min() > 0 or a[..., 3].max() == 0:
        return a
    rgb = a[..., :3].astype(np.uint32)
    known = a[..., 3] > 0
    for _ in range(PAD):
        s = np.zeros_like(rgb)
        n = np.zeros(known.shape, np.uint32)
        k = np.pad(known, 1)
        c = np.pad(rgb * known[..., None], ((1, 1), (1, 1), (0, 0)))
        for dy in (0, 1, 2):
            for dx in (0, 1, 2):
                if dy == 1 and dx == 1:
                    continue
                h, w = known.shape
                s += c[dy:dy + h, dx:dx + w]
                n += k[dy:dy + h, dx:dx + w]
        grow = ~known & (n > 0)
        rgb[grow] = s[grow] // n[grow][:, None]
        known = known | grow
    out = a.copy()
    out[..., :3] = rgb
    return out


def place(sizes, width):
    order = sorted(range(len(sizes)), key=lambda i: (-sizes[i][1], -sizes[i][0]))
    sky = [(0, 0, width)]
    at = [None] * len(sizes)
    total = 0
    for i in order:
        w, h = sizes[i][0] + 2 * PAD, sizes[i][1] + 2 * PAD
        best = None
        for k in range(len(sky)):
            x = sky[k][0]
            if x + w > width:
                break
            y, left, j = 0, w, k
            while left > 0:
                y = max(y, sky[j][1])
                left -= sky[j][2]
                j += 1
            if best is None or y + h < best[0]:
                best = (y + h, x, y)
        if best is None:
            return None, 0
        top, x, y = best
        at[i] = (x + PAD, y + PAD)
        total = max(total, top)
        new = []
        for sx, sy, sw in sky:
            if sx + sw <= x or sx >= x + w:
                new.append((sx, sy, sw))
                continue
            if sx < x:
                new.append((sx, sy, x - sx))
            if sx + sw > x + w:
                new.append((x + w, sy, sx + sw - x - w))
        new.append((x, top, w))
        new.sort()
        sky = [new[0]]
        for s in new[1:]:
            p = sky[-1]
            if p[1] == s[1] and p[0] + p[2] == s[0]:
                sky[-1] = (p[0], p[1], p[2] + s[2])
            else:
                sky.append(s)
    return at, total


def twice(image, tiled):
    a = np.asarray(image.convert('RGBA'))
    corner = max(a[0, 0, 3], a[0, -1, 3], a[-1, 0, 3], a[-1, -1, 3])
    return smooth.twice(bleed(a), tiled or corner > 200)


def film(image, big, plain):
    a = np.asarray(image.convert('RGBA'))
    h, w = a.shape[:2]
    fine = np.asarray(Image.open(big).convert('RGBA')) if big and os.path.exists(big) else None
    before = np.asarray(Image.open(plain).convert('RGBA'))
    if fine is not None and fine.shape[:2] != (h * 2, w * 2):
        fine = None
    out = np.zeros((h * 2, w * 2, 4), np.uint8)
    for y in range(0, h, FILM_TILE):
        for x in range(0, w, FILM_TILE):
            part = a[y:y + FILM_TILE, x:x + FILM_TILE]
            if not part[..., 3].any():
                continue
            to = out[y * 2:(y + part.shape[0]) * 2, x * 2:(x + part.shape[1]) * 2]
            same = (before[y:y + FILM_TILE, x:x + FILM_TILE] == part).all()
            if fine is not None and same:
                new = fine[y * 2:(y + part.shape[0]) * 2, x * 2:(x + part.shape[1]) * 2]
                small = premultiplied(new).reshape(part.shape[0], 2, part.shape[1], 2, 4).mean((1, 3))
                off = np.abs(small - premultiplied(part)).max(2)
                if off.mean() < 8 and (off > 90).mean() < 0.012:
                    to[:] = bleed(new)
                    continue
                print('smoothed:', big, x, y, round(float(off.mean()), 1), round(float((off > 90).mean()), 4))
            to[:] = smooth.twice(bleed(part), True)
    head = struct.pack('<4sHHHHHHHH', b'VSHT', w * 2, h * 2, 1, 2, w, h, 0, 0)
    return head + bc3.encode(out)


def sheet(images, atlas, scale=1, small=False, tiled=False):
    arrays = [bleed(twice(im, tiled) if scale == 2 else np.asarray(im.convert('RGBA'))) for im in images]
    sizes = [(a.shape[1], a.shape[0]) for a in arrays]
    if not atlas and len(arrays) == 1:
        w, h = sizes[0]
        at = [(0, 0)]
        tw, th = w, h
        if small:
            tw, th = (w + 3) & ~3, (h + 3) & ~3
    else:
        best = None
        for width in (64, 128, 256, 512, 1024, 2048):
            if max(s[0] for s in sizes) + 2 * PAD > width:
                continue
            at, height = place(sizes, width)
            if at and height <= 2048 and (best is None or width * height < best[0]):
                best = (width * height, at, width, height)
        if best is None:
            if scale == 2:
                return sheet(images, atlas)
            raise SystemExit('atlas too large')
        _, at, tw, th = best
        if small:
            th = (th + 3) & ~3
    canvas = np.zeros((th, tw, 4), np.uint8)
    for a, (x, y) in zip(arrays, at):
        canvas[y:y + a.shape[0], x:x + a.shape[1]] = a
        if tw != a.shape[1] or th != a.shape[0]:
            edge(canvas, a, x, y)
    out = struct.pack('<4sHHHH', b'VSHT', tw, th, len(at), 0 if scale == 1 else scale if small else 256 + scale)
    for (w, h), (x, y) in zip(sizes, at):
        out += struct.pack('<HHHH', w // scale, h // scale, x, y)
    return out + (bc3.encode(canvas) if small else canvas.tobytes())


def edge(canvas, a, x, y):
    h, w = a.shape[:2]
    for d in range(1, PAD + 1):
        for ys, xs, src in ((slice(y, y + h), x - d, a[:, 0]), (slice(y, y + h), x + w - 1 + d, a[:, -1])):
            if 0 <= xs < canvas.shape[1]:
                canvas[ys, xs, :3] = src[:, :3]
        for yy, src in ((y - d, a[0]), (y + h - 1 + d, a[-1])):
            if 0 <= yy < canvas.shape[0]:
                canvas[yy, x:x + w, :3] = src[:, :3]


def premultiplied(a):
    return np.dstack([a[..., :3] * (a[..., 3:] / 255.0), a[..., 3]])


def sharper(path, hires):
    big = os.path.join(hires, os.path.basename(path)) if hires else ''
    if not os.path.exists(big):
        return None
    a, b = np.asarray(Image.open(path).convert('RGBA')), np.asarray(Image.open(big).convert('RGBA'))
    k = b.shape[0] // a.shape[0]
    if k < 2 or b.shape[0] != k * a.shape[0] or b.shape[1] != k * a.shape[1]:
        return None
    small = premultiplied(b).reshape(a.shape[0], k, a.shape[1], k, 4).mean((1, 3))
    off = np.abs(small - premultiplied(a)).max(2)
    if off.mean() > 6 or (off > 60).mean() > 0.02:
        return False
    head = struct.pack('<4sHHHHHHHH', b'VSHT', b.shape[1], b.shape[0], 1, k, a.shape[1], a.shape[0], 0, 0)
    return head + bc3.encode(bleed(b))


def double(path, hires):
    big = os.path.join(hires, os.path.basename(path)) if hires else ''
    if not os.path.exists(big):
        return None
    (w, h), im = Image.open(path).size, Image.open(big).convert('RGBA')
    if im.size != (w * 2, h * 2):
        return None
    return struct.pack('<4sHHHHHHHH', b'VSHT', w * 2, h * 2, 1, 256 + 2, w, h, 0, 0) + bleed(np.asarray(im)).tobytes()


def convert(job):
    path, name, cache, hires = job
    lines = open(path, encoding='utf-8').read().split('\n')
    options = lines[0].split()
    files = [os.path.join(os.path.dirname(path), l.strip()) for l in lines[1:] if l.strip()]
    out = os.path.join(cache, name)
    newest = max(os.path.getmtime(f) for f in files + [path])
    if any(keys.touches(f.replace(os.sep, '/')) for f in files):
        newest = max(newest, os.path.getmtime(keys.__file__))
    if os.path.exists(out) and os.path.getmtime(out) >= newest:
        return name, out, True
    big = None
    if name.startswith('credits_list'):
        big = double(files[0], hires)
    elif len(files) == 1 and not FILM.match(name):
        big = sharper(files[0], hires)
    if big:
        data = big
    else:
        images = [keys.load(f) for f in files]
        atlas = '--atlas' in options
        if FILM.match(name) and len(images) == 1 and images[0].width % 2 == images[0].height % 2 == 0:
            data = film(images[0], os.path.join(hires, 'film', *files[0].split('/')[-2:]) if hires else None, files[0])
        else:
            small = not PLAIN.match(name) and sum(im.width * im.height for im in images) > PLAIN_MAX
            tiled = big is False or name.startswith(('ldtiles', 'menubg', 'bg_'))
            data = sheet(images, atlas, 2, small, tiled)
    data = zt3x.pack(data)
    with open(out + '.tmp', 'wb') as f:
        f.write(data)
    os.replace(out + '.tmp', out)
    return name, out, big is not False


def font(path):
    f = ImageFont.truetype(path, GLYPH_PX)
    ascent, _ = f.getmetrics()
    images, info = [], []
    for ch in CHARS:
        x0, y0, x1, y1 = f.getbbox(ch)
        im = Image.new('RGBA', (max(1, x1 - x0), max(1, y1 - y0)), (255, 255, 255, 0))
        mask = Image.new('L', im.size, 0)
        ImageDraw.Draw(mask).text((-x0, -y0), ch, font=f, fill=255)
        im.putalpha(mask)
        images.append(im)
        info.append((ord(ch), x0, y0 - ascent, f.getlength(ch)))
    body = sheet(images, True)
    head = struct.pack('<4sHHf', b'VFNT', GLYPH_PX, len(info), f.getlength(' '))
    for code, x, y, adv in info:
        head += struct.pack('<Ihhf', code, x, y, adv)
    return zt3x.pack(head + body)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--cache', default=os.path.join(ROOT, 'build-vita', 'assets'))
    ap.add_argument('--hires', help='folder written by tools/export_hires.py')
    ap.add_argument('--jobs', type=int, default=os.cpu_count())
    args = ap.parse_args()
    if not zt3x.libzstd():
        raise SystemExit('libzstd is missing (sudo apt install libzstd1)')
    os.makedirs(args.cache, exist_ok=True)
    gfx = os.path.join(ROOT, 'gfx')
    jobs = [(os.path.join(gfx, n), n[:-4] + '.t3x', args.cache, args.hires) for n in sorted(os.listdir(gfx)) if n.endswith('.t3s')]
    files = {}
    with multiprocessing.Pool(args.jobs) as pool:
        for i, (name, path, ok) in enumerate(pool.imap_unordered(convert, jobs, 8)):
            if not ok:
                print('kept as it was:', name)
            files['gfx/' + name] = path
            if i % 500 == 0:
                print(f'{i}/{len(jobs)}', flush=True)
    romfs = os.path.join(ROOT, 'romfs')
    for base, dirs, names in os.walk(romfs):
        rel = os.path.relpath(base, romfs)
        if rel == '.' and 'gfx' in dirs:
            dirs.remove('gfx')
        for n in names:
            files[(n if rel == '.' else rel.replace(os.sep, '/') + '/' + n)] = os.path.join(base, n)
    font_path = os.path.join(args.cache, 'font.bin')
    with open(font_path, 'wb') as f:
        f.write(font(os.path.join(ROOT, 'vita', 'font', 'font.ttf')))
    files['font.bin'] = font_path
    names = sorted(files, key=lambda n: n.encode())
    table = b''.join(n.encode() + b'\0' for n in names)
    pos = 16 + 12 * len(names) + len(table)
    entries, name_at = b'', 0
    for n in names:
        pos = (pos + 15) & ~15
        size = os.path.getsize(files[n])
        entries += struct.pack('<III', name_at, pos, size)
        name_at += len(n.encode()) + 1
        pos += size
    with open(args.out, 'wb') as f:
        f.write(struct.pack('<4sIII', b'SM6P', len(names), len(table), 0) + entries + table)
        for n in names:
            f.write(b'\0' * (-f.tell() % 16))
            f.write(open(files[n], 'rb').read())
    print(f'{len(names)} files, {os.path.getsize(args.out) / 1048576:.1f} MB')


if __name__ == '__main__':
    main()
