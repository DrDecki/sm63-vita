"""The pictures some signs show instead of a message ("Message Picture - Pictures").

usage: export_pictures.py <xfl_dir> <project_dir>
       export_pictures.py <xfl_dir> <project_dir> --langs [--matisse <font>] [--only fr,it,de]
       (the pictures' writing in the other languages: PICTURE_TEXT, PICTURE_STATIC)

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
from PIL import Image, ImageChops, ImageFilter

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
    # (export_objects.render() sets the renderer's texts itself)
    render = O.render
    O.render = lambda *a, **k: render(*a, **{'texts': True, **k})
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


def cropped(png, x0, y0, w, h, crop=None):
    if crop:
        # what a mask layer lets through (xflrender draws masked layers whole)
        im = Image.open(io.BytesIO(png))
        cx0, cy0 = max(crop[0], x0), max(crop[1], y0)
        box = (cx0 - x0, cy0 - y0, min(crop[2], x0 + w) - x0, min(crop[3], y0 + h) - y0)
        im = im.crop(box)
        b = io.BytesIO()
        im.save(b, 'PNG')
        png, x0, y0, w, h = b.getvalue(), cx0, cy0, im.width, im.height
    return png, x0, y0, w, h


class Images:
    """the pictures' images, each one once; writes them to outdir if given"""
    def __init__(self, outdir=None):
        self.outdir, self.keys, self.frames, self.calls = outdir, {}, [], []

    def __call__(self, *a, crop=None):
        png, x0, y0, w, h = cropped(*a, crop=crop)
        key = hashlib.sha1(png + bytes(f'{x0},{y0}', 'ascii')).hexdigest()
        if key not in self.keys:
            self.keys[key] = len(self.frames)
            fn = f'pic_{len(self.frames):03d}.png'
            if self.outdir:
                with open(os.path.join(self.outdir, fn), 'wb') as fh:
                    fh.write(png)
            self.frames.append((fn, x0, y0, w, h))
        self.calls.append((self.keys[key], png, x0, y0, w, h))
        return self.keys[key]


def main():
    texts_on()
    if '--langs' in sys.argv:
        return main_langs()
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'pictures')
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'):
            os.remove(os.path.join(outdir, f))
    add = Images(outdir)
    pics, clip_anims, silver = build(x, add)
    frames = add.frames
    write(proj, frames, pics, clip_anims, silver)


def build(x, add, log=print):
    """the pictures, the clips that play in them and the Silver Stars left, as
    indices of add()"""
    sym = X.norm(O.PICTURES)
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
        log(f'{name}: {base[3]}x{base[4]}, {len(clips)} clips')
    for name, (clip, cf) in LUIGI.items():
        f = PICTURES[name]
        FORCE.clear()
        FORCE[clip] = cf
        full = O.render(x, sym, f, 1)
        mini = O.render(x, sym, f, MINI / full[3])
        pics.append((name + '@luigi', add(*O.render(x, sym, f, SCALE)), add(*mini), []))
        FORCE.clear()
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
    return pics, clip_anims, silver


def write(proj, frames, pics, clip_anims, silver):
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


# --langs: the pictures' writing in the other languages (lang.h). Static texts
# are translated whole (xflrender.TRANSLATE); writing that is shapes is drawn
# again by retext.py: (symbol, frame, (layer, element[, shape]) or None, font,
# [english, ...], options), an English text of several lines being one segment
# a line (tools/lang/pictures.json has the translations, with as many lines)
P = X.norm(O.PICTURES)
PICTURE_STATIC = [
    'Red Coin Map', 'You Are\nHere', 'Zooming In and Out', 'Minus', 'Plus',
    'You Can Stomp by pressing\nin the air.  Try it to break open these\nblocks over here.',
    'BEWARE\nOF FALLING\nOBJECTS', 'Wing Cap', 'Metal Cap', ('Jump on the Box to Reveal F.L.U.D.D.', 0.92),
    'If you Run out of Water:', 'Move', 'Controls', 'Actions',
    ('Break these Orange\nBoxes by Spin Attacking Them with', 0.85),
]
MAP_NAMES = ["Snowman's Land:\n(Top View)", 'The\nSnowman', 'More\nMountains', 'Mountains', 'Ice Maze', 'Chief Chilly',
             'Forest', "Toad's\nFortress", "Bully's\nTower", 'Lava\nWheel', 'The Volcano',
             'Lethal Lava\nLand\n(Top View)']
PICTURE_STATIC += MAP_NAMES + ['Steps']  # (at the picture's edge)
GOOMBA = 'Course Items-PL/In-course Items/Message Pictures Items/Message Picutres Goomba Squish Clip'
MAP4 = "Course Clips/4 - Boo's Mansion/Mains (4-1, 4-2, 4-8, & 4-10)/4-Map"
PICTURE_TEXT = [
    # 'Start': a big 'Z' in the fifth line, drawn at the size of the sixth
    (P, 0, (2, 1), 'arial', ['Welcome to the Mushroom\nKingdom!  The First thing you need\nto know is how to move (Arrow\n'
                             'Keys), and how to read...', "...signs by  pressing 'Z'.  Try\nreading that sign over there."],
     {'maxw': 'widest', 'same_k': {4: 5}}),
    # '1m', '1mrc': the labels come left to right, then top to bottom
    (P, 1, (2, 0), 'arial', ['Map of Bomb-Omb Battlefield', 'Sky', 'Mount\nBomb-omb', 'Chomp\nRock', 'Entrance'],
     {'order': [0, 1, 2, 3, 4, 6, 5], 'maxw': [1.0] + [1.4] * 6}),
    (P, 2, (2, 0), 'arial', ['Sky', 'Mount\nBomb-omb', 'Chomp\nRock', 'Entrance'], {'order': [0, 1, 2, 3, 5, 4], 'maxw': 1.4}),
    (P, 7, (2, 1), 'arial', ['You are\nHere'], {}),
    (P, 8, (2, 1), 'arial', ['You are\nHere'], {}),
    (P, 10, (2, 1), 'arial', ['You are\nHere'], {}),
    (MAP4, 0, (0, 0), 'arial', ['East\nChamber'], {}),
    (MAP4, 0, (0, 1), 'arial', ['West\nChamber'], {}),
    (MAP4, 0, (0, 2), 'arial', ['Cable\nRoom'], {}),
    (MAP4, 0, (0, 3), 'arial', ['East Tower\nChamber'], {}),
    (MAP4, 0, (0, 4), 'arial', ['Basement'], {}),
    # 'ttt': the arrows are strokes
    (P, 18, (2, 0), ['arial', 'italic', 'italic', 'italic', 'arial'], ['Triple Jump', 'Jump!', 'Jump!', 'Jump!', 'Run'],
     {'keep_strokes': True, 'gap_abs': 10}),
    # 'bomb': the 'X' key is the group's first shape
    (P, 22, (2, 2, 1), 'arial', ['Try Spin Attacking it\nby Pressing'], {'maxw': 1.0, 'align': 'left'}),
    ('Sign Messgae Invis', 0, (0, 0), 'regular', ['Invisibility Cap'], {'maxw': 1.0}),
    ('Sign Messgae Invis', 0, (0, 1), 'regular', ['Collect it, and\ntravel through\ncertain walls!'], {'maxw': 'widest'}),
    (P, 27, (2, 1), 'arial', ['Triple Jump or Dive, and the Fly\nthrough the Sky!'], {'maxw': 'widest'}),
    (P, 28, (2, 4), 'arial', ['Become impervious to the elements!\nPass through Fire and Lava, and\nsink in Water.'], {'maxw': 'widest'}),
    # 'hover': the 'C' key is in the writing's shape
    (P, 32, (2, 5), 'anton', ["Press\nto 'Hover'\nupwards.\nBut be careful\nnot to run\nout of\nWater."],
     {'maxw': [1.0] + [1.25] * 6, 'align': 'left', 'keep_box': (86, -89, 125, -51)}),
    (P, 32, (2, 7), 'black', ['Hover\nF.L.U.D.D.'], {'maxw': 'widest'}),
    (P, 33, (2, 1), 'regular', ['just jump into a lake, or\ncollect a Water Bottle:'], {'maxw': 'widest'}),
    (P, 34, (2, 4), 'anton', ['Turbo\nF.L.U.D.D'], {'maxw': 'widest'}),
    # 'turbo', 'rocket': the 'C' key is a shape of its own, a line goes on after it
    (P, 34, (2, 5, 0), 'arial', ['Turbo Fludd is an\naddition to Fludd;\nby pressing\n,\nyou can blast\nforwards with\n'
                                 'tremendous\nspeeds, making\ntraveling, on land\nand in water,\nquick and easy.'],
     {'maxw': ['widest'] * 2 + [1.0] * 2 + ['widest'] * 7}),
    (P, 35, (2, 4, 1), 'arial', ['Rocket Fludd is\nthe final\naddition to\nFludd,  press\nand hold\nto\nrocket upwards\n'
                                 'at awesome\nspeeds,\nreaching new\nheights!'],
     {'maxw': ['widest'] * 4 + [1.0, 2.2] + ['widest'] * 5}),
    (P, 35, (2, 5), 'anton', ['Rocket\nF.L.U.D.D'], {'maxw': 'widest'}),
    ('PicutreClip Silver Stars', 0, (2, 0), 'arial', ['Locate the 5 Silver Stars'], {'maxw': 1.0}),
    # in Matisse ITC (--matisse): left out without it
    (GOOMBA, 0, (1, 5), 'matisse', ["It's a Goomba!", 'Mario!', 'Jump on it!'], {'maxw': 1.05}),
    (GOOMBA, 1, (1, 4), 'matisse', ["It's a Goomba!", 'Luigi!', 'Jump on it!'], {'maxw': 1.05}),
    (P, 22, (2, 3), 'matisse', ['Bob-ombs!!'], {'maxw': 1.05}),
    ('Course Clips/6 - Tall Tall Mountian/6-Map', 0, (0, 0), 'matisse', ['Frontside'], {'maxw': 1.1}),
    # (green letters, fill 1, in a black ring, fill 2, of most of its edges: a black line instead)
    ('Course Clips/6 - Tall Tall Mountian/6-Map (Back)', 0, (0, 0), 'matisse', ['Backside'],
     {'maxw': 1.1, 'fill': '1', 'outline': ('#000000', 2)}),
]
# Spanish: López Tutoriales's pictures (gfx/pictures_es), made by hand
LANGS = ['fr', 'it', 'de']


def load_words():
    import json
    rows = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lang', 'pictures.json'),
                          encoding='utf-8'))
    return {r['en']: r for r in rows}


def field_symbols(x, name=None, seen=None):
    """the pictures' symbol and those it shows, at any depth"""
    name = name or P
    seen = set() if seen is None else seen
    if name not in seen:
        seen.add(name)
        for el in x.symbol(name).iter(X.NS + 'DOMSymbolInstance'):
            field_symbols(x, X.norm(el.get('libraryItemName')), seen)
    return seen


def lang_xfl(xfl, lang, words):
    """the XFL with the pictures' writing in that language, and its TRANSLATE"""
    import retext as R
    x = X.XFL(xfl)
    for sym, frame, only, fname, ens, opt in PICTURE_TEXT:
        if 'matisse' in (fname if isinstance(fname, list) else [fname]) and R.FONTS['matisse'].endswith('JollyLodger-Regular.ttf'):
            print(f'{lang}: {sym.split("/")[-1]} frame {frame} left out: Matisse ITC needed (--matisse)')
            continue
        opt = dict(opt)
        order = opt.pop('order', None)
        pairs = []
        for en in ens:
            tr = (words.get(en) or {}).get(lang) or en
            a, b = en.split('\n'), tr.split('\n')
            if len(a) != len(b):
                raise ValueError(f'{lang}: {len(b)} lines for {len(a)}: {en!r}')
            pairs += list(zip(a, b))
        if order:
            # the segments come in another order than the texts' lines
            pairs = [pairs[i] for i in order]
        if any(a != b for a, b in pairs):
            R.retext(x, X.norm(sym), {frame: pairs}, fname, only=only, **opt)
    # the static texts' fields: width, and whether they grow with their text
    fields = {}
    for name in field_symbols(x):
        for t in x.symbol(name).iter(X.NS + 'DOMStaticText'):
            whole = ''.join(r.findtext(X.NS + 'characters') or '' for r in t.iter(X.NS + 'DOMTextRun')).replace('\r', '\n')
            a = t.find('.//' + X.NS + 'DOMTextAttrs')
            fields.setdefault(whole, (float(t.get('width', 0)), t.get('autoExpand') == 'true',
                                      float(a.get('size', 12)) if a is not None else 12))
    translate = {}
    for en in PICTURE_STATIC:
        en, k = en if isinstance(en, tuple) else (en, None)
        tr = (words.get(en) or {}).get(lang)
        if not tr or tr == en:
            continue
        width, grows, size = fields.get(en, (0, True, 12))
        if k is None and not grows:
            # a field of its own width (the text centred in it): as wide as that at most
            k = min(1, (width - 4) / max(R.static_width(p) * size / 2048 for p in tr.split('\n')))
        if k is None:
            # no wider than the English (its lines, the room left by a key's
            # picture at their end): letters made smaller
            a, b = en.split('\n'), tr.split('\n')
            if len(a) == len(b):
                w = min(R.static_width(p) / R.static_width(q) for p, q in zip(a, b))
            else:
                w = max(R.static_width(p) for p in a) / max(R.static_width(p) for p in b)
            # (a map's names may go a little past the English ones)
            w *= 1.35 if en in MAP_NAMES else 0.97
            k = min(1, w)
        translate[en] = (tr, k)
    return x, translate


def main_langs():
    args = sys.argv[1:]
    args.remove('--langs')
    langs = LANGS
    if '--matisse' in args:
        import retext as R
        i = args.index('--matisse')
        R.FONTS['matisse'] = args[i + 1]
        del args[i:i + 2]
    if '--only' in args:
        i = args.index('--only')
        langs = args[i + 1].split(',')
        del args[i:i + 2]
    xfl, proj = args[0], args[1]
    quiet = lambda *a: None
    en = Images()
    build(X.XFL(xfl), en, quiet)
    hdr = open(os.path.join(proj, 'source', 'picture_sprites.h')).read()
    assert f'picture_frames[{len(en.frames)}]' in hdr, 'not the pictures of source/picture_sprites.h'
    words = load_words()
    X.TRANSLATE_CENTRE[0] = True
    for lang in langs:
        xl, translate = lang_xfl(xfl, lang, words)
        X.TRANSLATE.clear()
        X.TRANSLATE.update(translate)
        tr = Images()
        build(xl, tr, quiet)
        X.TRANSLATE.clear()
        assert len(tr.calls) == len(en.calls)
        new = {}
        for (i, png, *_), (_, tpng, tx0, ty0, tw, th) in zip(en.calls, tr.calls):
            fn, x0, y0, w, h = en.frames[i]
            if tpng == png:
                continue
            # the same place and size as the English image (picture_frames)
            m = 64
            big = Image.new('RGBA', (w + 2 * m, h + 2 * m), (0, 0, 0, 0))
            big.alpha_composite(Image.open(io.BytesIO(tpng)).convert('RGBA'), (tx0 - x0 + m, ty0 - y0 + m))
            im = big.crop((m, m, m + w, m + h))
            out = big.getchannel('A').point(lambda a: 255 if a > 24 else 0)
            out.paste(0, (m, m, m + w, m + h))
            if out.getbbox():
                print(f'{lang}: {fn}: the writing goes past the English image')
            # what the writing changed, over the English image of gfx/pictures (the
            # rest stays as it is there)
            eng = Image.open(io.BytesIO(png)).convert('RGBA')
            r, g, b, a = ImageChops.difference(im, eng).split()  # (white writing on white: only alpha differs)
            diff = ImageChops.lighter(ImageChops.lighter(r, g), ImageChops.lighter(b, a))
            diff = diff.point(lambda v: 255 if v else 0).filter(ImageFilter.MaxFilter(5))
            if not diff.getbbox():
                continue
            im = Image.composite(im, Image.open(os.path.join(proj, 'gfx', 'pictures', fn)).convert('RGBA'), diff)
            if i in new and new[i].tobytes() != im.tobytes():
                print(f'{lang}: {fn}: two different images')
            new[i] = im
        d = os.path.join(proj, 'gfx', f'pictures_{lang}')
        os.makedirs(d, exist_ok=True)
        for f in os.listdir(d):
            os.remove(os.path.join(d, f))
        for i, im in new.items():
            im.save(os.path.join(d, en.frames[i][0]))
        changed = {en.frames[i][0] for i in new}
        wrote = 0
        for k in range(64):
            src = os.path.join(proj, 'gfx', f'pictures{k}.t3s')
            dst = os.path.join(proj, 'gfx', f'pictures{k}_{lang}.t3s')
            if not os.path.exists(src):
                if os.path.exists(dst):
                    os.remove(dst)
                continue
            lines = open(src).read().split('\n')
            out = [f'pictures_{lang}/' + l.split('/', 1)[1] if l.startswith('pictures/') and l.split('/', 1)[1] in changed else l
                   for l in lines]
            if out != lines:
                with open(dst, 'w') as fh:
                    fh.write('\n'.join(out))
                wrote += 1
            elif os.path.exists(dst):
                os.remove(dst)
        if not new:
            os.rmdir(d)
        print(lang, len(new), 'images with writing,', wrote, 'atlases')


if __name__ == '__main__':
    main()
