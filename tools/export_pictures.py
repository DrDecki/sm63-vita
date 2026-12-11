"""The pictures some signs show instead of a message ("Message Picture - Pictures").

usage: export_pictures.py <xfl_dir> <project_dir>

A sign with picture = true opens "Message Picture Clip", which shows the frame
of "Message Picture - Pictures" named by its signmessage, at the middle of the
450x300 screen; the sign itself shows the same picture 25 pixels wide
("Sign Image Clip"). Pictures are drawn at 0.8 like the message box.

The clips that play in a picture (the moving Marios of "controls" and "stomp")
are left out of it and written as animations of their own, placed from the
picture's origin. Writes gfx/pictures/*.png, gfx/picturesN.t3s (two atlases) and
source/picture_sprites.h.
"""
import sys, os, io, hashlib
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import export_objects as O

SCALE = 0.8
MINI = 25
# the labels used by the signs of the exported rooms, and their frames
PICTURES = {'Start': 0, '1m': 1, 'ttt': 18, 'zoom': 19, 'controls': 20, 'goomba': 21, 'bomb': 22,
            'stomp': 23, 'squish': 24, 'wing': 27, 'hover': 32, 'refill': 33, 'breakbox': 38,
            'silverstar': 39, '2m': 3, '2mice': 4, '2mmaze': 5, '2mrc': 6, 'invis': 26, 'metal': 28,
            'turbo': 34, 'rocket': 35, '1mrc': 2, '3m': 7, '3m2': 8, '3mrc': 9, '4m': 10, '4mrc': 11,
            '5m': 12, '5mrc': 13, '6m': 15, '6m2': 16, '7m': 17}
# pictures with a clip that goes to another frame for Luigi (CurrentPlayer != "Mario"):
# written again as "<name>@luigi", which the signs show when Luigi plays
LUIGI = {'goomba': ('Message Picutres Goomba Squish Clip', 1)}
FORCE = {}  # clip name ending -> frame, while drawing the Luigi pictures
# clips that play inside a picture
PLAYING = ('Message Picture Controls Clip', 'Message Picutres Mario Stomp Clip')


def clips_on(x, symbol, frame):
    """the playing clips placed on a frame of the symbol: (name, tx, ty)"""
    out = []
    for layer in x.symbol(symbol).iter(X.NS + 'DOMLayer'):
        frames = layer.find(X.NS + 'frames')
        if frames is None:
            continue
        for fr in frames:
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if i <= frame < i + d:
                for el in fr.iter(X.NS + 'DOMSymbolInstance'):
                    name = X.norm(el.get('libraryItemName'))
                    if any(name.endswith(p) for p in PLAYING):
                        m = X.matrix_of(el)
                        assert abs(m[0] - 1) < 1e-3 and abs(m[3] - 1) < 1e-3, name
                        out.append((name, m[4], m[5]))
    return out


def mask_box(x, clip):
    """the bounds of a clip's mask layer at 0.8, or None"""
    masks = [l.get('name') for l in x.symbol(clip).iter(X.NS + 'DOMLayer') if l.get('layerType') == 'mask']
    if not masks:
        return None
    sym = O.only_layers(x, clip, masks)
    # the mask layer is drawn as a normal one in the copy
    for l in x.symbol(sym).iter(X.NS + 'DOMLayer'):
        l.attrib.pop('layerType', None)
    _, x0, y0, w, h = O.render(x, sym, 0, SCALE)
    return x0, y0, x0 + w, y0 + h


# images of the atlases, in pixels: one 1024x1024 texture each
SHEET_AREA = 700000


def texts_on():
    """the pictures' static texts are drawn too ("You Are Here" on the maps)"""
    init = X.Renderer.__init__

    def with_texts(self, *a, **k):
        init(self, *a, **k)
        self.texts = True
    X.Renderer.__init__ = with_texts
    # but not the silver stars' count ("PicutreClip Silver Stars" goes to the
    # frame of the stars left; the port shows the picture without it)
    symbol = X.Renderer.symbol

    def no_count(self, ctx, name, *a, **k):
        if 'Silver Stars' not in name:
            return symbol(self, ctx, name, *a, **k)
        keep, self.texts = self.texts, False
        try:
            return symbol(self, ctx, name, *a, **k)
        finally:
            self.texts = keep
    X.Renderer.symbol = no_count

    def forced(self, ctx, name, frame=0, *a, **k):
        for end, f in FORCE.items():
            if name.endswith(end):
                frame = f
        return no_count(self, ctx, name, frame, *a, **k)
    X.Renderer.symbol = forced


def main():
    texts_on()
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'pictures')
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'):
            os.remove(os.path.join(outdir, f))
    sym = X.norm(O.PICTURES)
    images, frames = {}, []

    def add(png, x0, y0, w, h, crop=None):
        if crop:
            # what a mask layer lets through (xflrender draws masked layers whole)
            im = Image.open(io.BytesIO(png))
            cx0, cy0 = max(crop[0], x0), max(crop[1], y0)
            box = (cx0 - x0, cy0 - y0, min(crop[2], x0 + w) - x0, min(crop[3], y0 + h) - y0)
            im = im.crop(box)
            b = io.BytesIO()
            im.save(b, 'PNG')
            png, x0, y0, w, h = b.getvalue(), cx0, cy0, im.width, im.height
        key = hashlib.sha1(png + bytes(f'{x0},{y0}', 'ascii')).hexdigest()
        if key not in images:
            images[key] = len(frames)
            fn = f'pic_{len(frames):03d}.png'
            with open(os.path.join(outdir, fn), 'wb') as fh:
                fh.write(png)
            frames.append((fn, x0, y0, w, h))
        return images[key]

    pics, clip_anims = [], {}
    for name, f in PICTURES.items():
        full = O.render(x, sym, f, 1)
        mini = O.render(x, sym, f, MINI / full[3])
        clips = clips_on(x, sym, f)
        base = O.render(x, sym, f, SCALE, PLAYING) if clips else O.render(x, sym, f, SCALE)
        for clip, _, _ in clips:
            if clip not in clip_anims:
                crop = mask_box(x, clip)
                clip_anims[clip] = [add(*O.render(x, clip, k, SCALE), crop=crop) for k in range(X.symbol_length(x, clip))]
        pics.append((name, add(*base), add(*mini), clips))
        print(f'{name}: {base[3]}x{base[4]}, {len(clips)} clips')
    # "PicutreClip Silver Stars" (all of the 'silverstar' picture) goes to frame
    # 6 - SilverStars (12 - SilverStars on the sign): the picture above is its
    # frame 1 (the Shine, all 5 taken); these are the stars left with 0 to 4 taken
    sf = PICTURES['silverstar']
    star_clip = next(X.norm(el.get('libraryItemName')) for el in x.symbol(sym).iter(X.NS + 'DOMSymbolInstance')
                     if X.norm(el.get('libraryItemName')).endswith('PicutreClip Silver Stars'))
    box = O.render(x, sym, sf, SCALE)[1:]
    crop = (box[0], box[1], box[0] + box[2], box[1] + box[3])  # the picture's own box (their lights go past it)
    mscale = MINI / O.render(x, sym, sf, 1)[3]
    silver = [[add(*O.render(x, star_clip, 5 - n, SCALE), crop=crop) for n in range(5)],
              [add(*O.render(x, star_clip, 11 - n, mscale)) for n in range(5)]]
    for name, (clip, cf) in LUIGI.items():
        f = PICTURES[name]
        FORCE.clear()
        FORCE[clip] = cf
        full = O.render(x, sym, f, 1)
        mini = O.render(x, sym, f, MINI / full[3])
        pics.append((name + '@luigi', add(*O.render(x, sym, f, SCALE)), add(*mini), []))
        FORCE.clear()

    sheets, area = [[]], 0
    for i, (fn, x0, y0, w, h) in enumerate(frames):
        if area + w * h > SHEET_AREA:
            sheets.append([])
            area = 0
        area += w * h
        sheets[-1].append(i)
    where = {}
    for k, idx in enumerate(sheets):
        with open(os.path.join(proj, 'gfx', f'pictures{k}.t3s'), 'w') as fh:
            fh.write('--atlas -f etc1a4 -z auto\n')
            for j, i in enumerate(idx):
                fh.write(f'pictures/{frames[i][0]}\n')
                where[i] = (k, j)
    out = ['// Sign pictures, generated by tools/export_pictures.py', '#ifndef PICTURE_SPRITES_H',
           '#define PICTURE_SPRITES_H', '', '#include "sprite.h"', '',
           f'#define PICTURE_SHEETS {len(sheets)}', '',
           '// frames of romfs:/gfx/picturesN.t3x: offset of the top-left corner from the origin',
           f'static const SpriteFrame picture_frames[{len(frames)}] = {{']
    out += [f'\t{{{where[i][1]}, {x0}, {y0}}}, // {fn} {w}x{h}' for i, (fn, x0, y0, w, h) in enumerate(frames)]
    out.append('};\n')
    out.append(f'static const u8 picture_sheet[{len(frames)}] = {{{", ".join(str(where[i][0]) for i in range(len(frames)))}}};\n')
    names = {}
    for k, (clip, idx) in enumerate(clip_anims.items()):
        names[clip] = f'picture_clip{k}'
        out.append(f'// {clip.split("/")[-1]}')
        out.append(f'static const u16 picture_clip{k}[] = {{{", ".join(map(str, idx))}}};')
    out += ['', 'typedef struct { const u16 *frames; int count; float x, y; } PictureClip;', '',
            'typedef struct {', '\tconst char *name;   // the frame label, the sign\'s signmessage',
            '\tu16 image, mini;     // at 0.8, and 25 pixels wide', '\tint clip_count;',
            '\tPictureClip clips[2];', '} Picture;', '',
            'static const Picture pictures[] = {']
    for name, base, mini, clips in pics:
        cs = ', '.join(f'{{{names[c]}, {len(clip_anims[c])}, {tx * SCALE:g}, {ty * SCALE:g}}}' for c, tx, ty in clips)
        out.append(f'\t{{"{name}", {base}, {mini}, {len(clips)}, {{{cs}}}}},')
    out += ['};', '', '// the \'silverstar\' picture with 0 to 4 Silver Stars taken (at 0.8, then 25 wide)',
            f'static const u16 picture_silver[2][5] = {{{{{", ".join(map(str, silver[0]))}}}, {{{", ".join(map(str, silver[1]))}}}}};',
            '', '#endif', '']
    with open(os.path.join(proj, 'source', 'picture_sprites.h'), 'w') as fh:
        fh.write('\n'.join(out))
    print(f'{len(frames)} images')


if __name__ == '__main__':
    main()
