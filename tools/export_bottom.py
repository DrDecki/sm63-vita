#!/usr/bin/env python3
"""The pictures of the bottom screen's HUD (not in the original, bottom.c): made
from pictures the port already has, into gfx/lowhud/ and gfx/lowhud.t3s, in the
order of bottom.c's enum.

- ground: the beige ground of the menus (gfx/menubg/grass_1.png, under the
  grass), without its darker edge columns, repeated over the screen
- star coin (gfx/objects/obj_040.png), and the same in blue for one not got
- the pause menu's nozzle boxes (gfx/pause): the "no nozzle" one on grey,
  opaque; the others as they are
- silver star (obj_305), red coin (obj_020), coin (pause/coin.png)
- Renalee5's M and L emblems (gfx/bottom_src), made 40 pixels wide

usage: export_bottom.py <project_dir>
"""
import os, sys
from PIL import Image

EMBLEM_SIZE = 40


def blue(im):
    """the coin in blue: its lightness kept, the colour taken away"""
    im = im.convert('RGBA')
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            l = (r * 299 + g * 587 + b * 114) / 1000 / 255
            px[x, y] = (int(40 + 120 * l), int(90 + 140 * l), int(170 + 85 * l), a)
    return im


def grey_box(im):
    """pause/none_box.png on grey, its inside made opaque and without colour"""
    im = im.convert('RGBA')
    back = Image.new('RGBA', im.size, (0xB2, 0xAE, 0xA6, 255))
    mask = im.getchannel('A').point(lambda a: 255 if a > 30 else 0)
    out = Image.alpha_composite(back, im)
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            l = (r * 299 + g * 587 + b * 114) // 1000
            px[x, y] = (l, l, l, 255)
    out.putalpha(mask)
    return out


def main():
    proj = sys.argv[1] if len(sys.argv) > 1 else '.'
    g = os.path.join(proj, 'gfx')
    out = os.path.join(g, 'lowhud')
    os.makedirs(out, exist_ok=True)
    pics = []

    def add(name, im):
        im.save(os.path.join(out, name + '.png'))
        pics.append('lowhud/' + name + '.png')

    grass = Image.open(os.path.join(g, 'menubg/grass_1.png')).convert('RGBA')
    # the ground: rows 66 to 121 are opaque; columns 0-1 and 208-209 are its edge
    add('ground', grass.crop((2, 66, 208, 122)))
    coin = Image.open(os.path.join(g, 'objects/obj_040.png')).convert('RGBA')
    add('starcoin', coin)
    add('starcoin_blue', blue(coin))
    add('none_box', grey_box(Image.open(os.path.join(g, 'pause/none_box.png'))))
    for n in ('hover', 'rocket', 'turbo'):
        for s in ('on', 'off'):
            add('%s_%s' % (n, s), Image.open(os.path.join(g, 'pause/%s_%s.png' % (n, s))).convert('RGBA'))
    add('silver', Image.open(os.path.join(g, 'objects/obj_305.png')).convert('RGBA'))
    add('red', Image.open(os.path.join(g, 'objects/obj_020.png')).convert('RGBA'))
    add('coin', Image.open(os.path.join(g, 'pause/coin.png')).convert('RGBA'))
    for c in 'ml':
        e = Image.open(os.path.join(g, 'bottom_src/emblem_%s.png' % c)).convert('RGBA')
        h = round(e.height * EMBLEM_SIZE / e.width)
        add('emblem_' + c, e.resize((EMBLEM_SIZE, h), Image.LANCZOS))

    with open(os.path.join(g, 'lowhud.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n')
        f.write(''.join(p + '\n' for p in pics))
    print(len(pics), 'pictures')


if __name__ == '__main__':
    main()
