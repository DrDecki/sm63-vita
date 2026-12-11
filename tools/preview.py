"""Builds a quick preview of a converted room (scenery, plus a debug view with collision and objects).

usage: preview.py <room_dir>
"""
import sys, os, json
from PIL import Image, ImageDraw

d = sys.argv[1]
meta = json.load(open(os.path.join(d, 'room.json')))
W, H = meta['size']; ox, oy = meta['origin']
load = lambda k: Image.open(os.path.join(d, k + '.png')).convert('RGBA')

img = Image.new('RGBA', (W, H), (120, 180, 255, 255))
for k in ('BackGFX', 'FrontGFX'):
    if k in meta['layers']:
        img.alpha_composite(load(k))
img.convert('RGB').save(os.path.join(d, 'preview.png'))

# red = solid ground, blue = platforms you can jump through, dots = objects
dbg = img.copy()
for k, col in (('Platforms', (255, 0, 0, 110)), ('BPlatforms', (0, 80, 255, 130))):
    if k in meta['layers']:
        alpha = load(k).split()[3]
        dbg.paste(Image.new('RGBA', (W, H), col), (0, 0), alpha.point(lambda v: col[3] if v else 0))
draw = ImageDraw.Draw(dbg)
for e in meta['entities']:
    x, y = e['x'] + ox, e['y'] + oy
    c = (255, 220, 0) if 'Coin' in e['type'] else (255, 0, 255)
    draw.ellipse((x - 4, y - 4, x + 4, y + 4), fill=c, outline=(0, 0, 0))
dbg.convert('RGB').save(os.path.join(d, 'preview_debug.png'))
