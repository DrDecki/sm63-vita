#!/usr/bin/env python3
"""The preloader of the original (" Menu/Preloader Mario Running", the root's frame 0):
Mario running on a white page and picking up the coins, the three ? blocks, the
coin count, "Loading Game", "Done Loading" and the Skip button.

usage: export_preloader.py <xfl_dir> <project_dir>
       export_preloader.py <xfl_dir> <project_dir> --langs
       (the pictures with writing in the other languages: gfx/preloader_<code>/, same
       places and sizes as the English ones; tools/lang/pictures.json)

Its pictures go to gfx/preloader/ (atlas gfx/preloader.t3s), drawn at the size the
3DS shows the 450x300 stage (400/450); source/preloader_gfx.h has where each sits
from its clip's registration point, and the timelines the code plays (Mario's run
and jump, a block's bump, a picked coin) frame by frame, tweens worked out as Flash
does them and checked against the published SWF (tools/swf.py).
"""
import os, sys, math, copy
import cairo
from lxml import etree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import swf
NS = X.NS

K = 400 / 450
PAD = 2

PRELOADER = ' Menu/Preloader Mario Running'
RUNNING = ' Menu/Preloader Mario Running Animation'
BLOCK = ' Menu/Preloader Block'
COIN = ' Menu/Preloader Coin'
GOLD = '  Course Items-PL/ In-course Items/ Collectables/ Coin: Yellow Folder/Gold Coin Animation'
SKIP = 'Skip Button (preloader)'


def layer(sym, name):
    for L in sym.iter(NS + 'DOMLayer'):
        if L.get('name') == name:
            return L
    raise KeyError(name)


def frames(L):
    return list(L.find(NS + 'frames'))


def elements(fr):
    e = fr.find(NS + 'elements')
    return list(e) if e is not None else []


def mat(el):
    m = el.find(NS + 'matrix')
    a = dict(m[0].attrib) if m is not None else {}
    return [float(a.get(k, d)) for k, d in (('a', 1), ('b', 0), ('c', 0), ('d', 1), ('tx', 0), ('ty', 0))]


def alpha(el):
    c = el.find(NS + 'color')
    return float(c[0].get('alphaMultiplier', 1)) if c is not None else 1.0


def ease(t, acc):
    # Flash's motion tween acceleration (checked against the SWF, session 81)
    return t - (acc / 100) * t * (1 - t)


def timeline(L, n):
    """[(element, ty, alpha) or None] for each frame of a layer of single elements"""
    out = [None] * n
    fs = frames(L)
    for k, fr in enumerate(fs):
        i, d = int(fr.get('index')), int(fr.get('duration', 1))
        els = elements(fr)
        if not els:
            continue
        el = els[0]
        nxt = fs[k + 1] if k + 1 < len(fs) else None
        for j in range(d):
            ty, al = mat(el)[5], alpha(el)
            if fr.get('tweenType') == 'motion' and nxt is not None and elements(nxt):
                e2 = elements(nxt)[0]
                t = ease(j / d, float(fr.get('acceleration', 0)))
                ty += (mat(e2)[5] - ty) * t
                al += (alpha(e2) - al) * t
            if i + j < n:
                out[i + j] = (el, ty, al)
    return out


class Atlas:
    def __init__(self, x):
        self.x, self.imgs = x, []

    def add(self, name, draw):
        """draw(ctx) in stage units around the registration point; returns the index"""
        rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
        c = cairo.Context(rec); c.scale(K, K)
        draw(c)
        x0, y0, w, h = rec.ink_extents()
        x0, y0 = math.floor(x0) - PAD, math.floor(y0) - PAD
        W, H = math.ceil(w) + 2 * PAD + 1, math.ceil(h) + 2 * PAD + 1
        s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
        c = cairo.Context(s); c.translate(-x0, -y0); c.set_source_surface(rec, 0, 0); c.paint()
        self.imgs.append((name, s, x0, y0, W, H))
        return len(self.imgs) - 1

    def renderer(self):
        r = X.Renderer(self.x, skip_entities=False)
        r.origin = (K, K, 0, 0)
        return r


def no_y(el):
    """the element with its matrix's ty taken out (moved by the tables instead)"""
    e = copy.deepcopy(el)
    m = e.find(NS + 'matrix')
    if m is not None:
        m[0].attrib.pop('ty', None)
    return e


def text_draw(text, size, x, y, w, align):
    """Arial bold black, in a Flash text field at (x, y) w wide (2 px gutter)"""
    def draw(c):
        c.select_font_face('Liberation Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
        c.set_font_size(size)
        adv = c.text_extents(text).x_advance
        tx = x + 2 if align == 'left' else x + (w - adv) / 2
        c.move_to(tx, y + 2 + size * 0.905)
        c.set_source_rgb(0, 0, 0)
        c.show_text(text)
    return draw


def main():
    xfl, proj = sys.argv[1:3]
    x = X.XFL(xfl)
    at = Atlas(x)
    pre = x.symbol(X.norm(PRELOADER))
    run = x.symbol(X.norm(RUNNING))
    block = x.symbol(X.norm(BLOCK))
    coin = x.symbol(X.norm(COIN))
    gold = x.symbol(X.norm(GOLD))
    lines = []

    # Mario: the clip is flipped (a = -1); its frames' pictures with the tables' ty
    mario_tab = timeline(layer(run, 'Layer 1'), 32)
    pics = {}
    mario_rows = []
    for el, ty, al in mario_tab:
        key = (el.get('libraryItemName'), tuple(mat(el)[:5]))
        if key not in pics:
            e = no_y(el)
            def draw(c, e=e):
                c.scale(-1, 1)
                at.renderer().elements(c, [e], [])
            pics[key] = at.add('mario %s' % key[0].split('/')[-1], draw)
        mario_rows.append((pics[key], ty))

    # the gold coin's 8 pictures (2 frames each)
    gold_pics = []
    for fr in frames(layer(gold, 'Layer 1')):
        e = elements(fr)[0]
        gold_pics.append(at.add('coin ' + e.get('libraryItemName').split('/')[-1],
                                lambda c, e=e: at.renderer().elements(c, [e], [])))

    # a picked coin: Layer 1 (the coin going up and fading), Layer 3 (the sparkle)
    coin_tab = timeline(layer(coin, 'Layer 1'), 8)
    sparkle = []
    for fr in frames(layer(coin, 'Layer 3')):
        els = elements(fr)
        sparkle.append(at.add('sparkle %s' % fr.get('index'), lambda c, els=els: at.renderer().elements(c, els, []))
                       if els else -1)
    sp_frames = [-1] * 8
    for fr, s in zip(frames(layer(coin, 'Layer 3')), sparkle):
        for j in range(int(fr.get('duration', 1))):
            sp_frames[int(fr.get('index')) + j] = s

    # the block: its box (Layer 1) and the coin out of it (Layer 3)
    box_tab = timeline(layer(block, 'Layer 1'), 16)
    box_pics = {}
    for el, ty, al in box_tab:
        n = el.get('libraryItemName')
        if n not in box_pics:
            box_pics[n] = at.add('box ' + n.split('/')[-1], lambda c, e=no_y(el): at.renderer().elements(c, [e], []))
    bcoin_tab = timeline(layer(block, 'Layer 3'), 16)

    # the page: Layer 1's dashed lines (one picture each) and "=", Layer 3's "Done Loading"
    l1 = elements(frames(layer(pre, 'Layer 1'))[0])
    dashed = [e for e in l1 if e.tag == NS + 'DOMShape'][0]
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    c = cairo.Context(rec); at.renderer().elements(c, [dashed], [])
    # its two lines, by their y (stage units)
    import re
    ys = sorted(set(float(v) / 20 for v in re.findall(r'\|[-\d.]+ ([-\d.]+)', dashed.find('.//' + NS + 'Edge').get('edges'))))
    line_pics = []
    for yl in ys:
        def draw(c, yl=yl):
            c.rectangle(-100, yl - 3, 700, 6); c.clip()
            at.renderer().elements(c, [dashed], [])
        line_pics.append(at.add('line %g' % yl, draw))
    group = [e for e in l1 if e.tag == NS + 'DOMGroup'][0]
    equals = at.add('equals', lambda c: at.renderer().elements(c, [group], []))
    icon = [e for e in l1 if e.get('libraryItemName') == GOLD][0]
    st = [e for e in l1 if e.tag == NS + 'DOMStaticText'][0]
    dyn = [e for e in l1 if e.tag == NS + 'DOMDynamicText'][0]
    m = mat(st)
    loading = at.add('Loading Game', text_draw('Loading Game', 23, m[4] + float(st.get('left')), m[5], float(st.get('width')), 'center'))
    done_el = elements(frames(layer(pre, 'Layer 3'))[1])[0]
    m = mat(done_el)
    done = at.add('Done Loading', text_draw('Done Loading', 23, m[4] + float(done_el.get('left')), m[5], float(done_el.get('width')), 'center'))
    md = mat(dyn)
    dx, dy = md[4] + float(dyn.get('left')), md[5]
    digits, adv = [], []
    for d in '0123456789':
        digits.append(at.add('digit ' + d, text_draw(d, 23, 0, 0, 100, 'left')))
        s = cairo.ImageSurface(cairo.FORMAT_ARGB32, 4, 4); c = cairo.Context(s)
        c.select_font_face('Liberation Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD); c.set_font_size(23)
        adv.append(c.text_extents(d).x_advance)
    # the Skip button: what it holds (its own code fades it)
    skip_sym = x.symbol(X.norm(SKIP))
    skip_els = elements(frames(layer(skip_sym, 'Layer 1'))[0])
    skip = at.add('Skip', lambda c: at.renderer().elements(c, skip_els, []))
    skip_m = mat(elements(frames(layer(pre, 'Layer 5'))[0])[0])

    # the white page over the stage on the root's frame 0 (Layer 3), the preloader's
    # place on the root (Layer 2), the white flash of Layer 2 (frames 10-28)
    root = etree.parse(os.path.join(xfl, 'DOMDocument.xml')).getroot()
    tl = root.find(NS + 'timelines')[0]
    place = None
    for L in tl.iter(NS + 'DOMLayer'):
        for fr in L.iter(NS + 'DOMFrame'):
            if fr.get('index') == '0':
                for e in elements(fr):
                    if e.get('name') == 'preloader':
                        place = mat(e)
    flash = [0.0] * 49
    for k, fr in enumerate(frames(layer(pre, 'Layer 2'))):
        i, d = int(fr.get('index')), int(fr.get('duration', 1))
        els = elements(fr)
        if not els:
            continue
        a0 = float(els[0].find('.//' + NS + 'SolidColor').get('alpha', 1))
        nxt = frames(layer(pre, 'Layer 2'))[k + 1]
        a1 = float(nxt.find('.//' + NS + 'SolidColor').get('alpha', 1)) if elements(nxt) else a0
        for j in range(d):
            flash[i + j] = a0 + (a1 - a0) * j / d if fr.get('tweenType') == 'shape' else a0

    # the SWF: the same timelines as Flash published them. A bitmap is a shape there,
    # placed from its own corner: the y steps are compared within each picture
    def check(what, n, rows):
        best = None
        for sid, fr in swf.sprites(swf.swf_path(xfl)).items():
            if len(fr) != n:
                continue
            for d in fr[0]:
                gaps = [abs((fr[k][d][5] - fr[k - 1][d][5]) / 20 - (rows[k][1] - rows[k - 1][1]))
                        for k in range(1, n) if rows[k] and rows[k - 1] and rows[k][0] == rows[k - 1][0] and d in fr[k] and d in fr[k - 1]]
                moves = sum(1 for k in range(1, n) if rows[k] and rows[k - 1] and rows[k][0] == rows[k - 1][0] and rows[k][1] != rows[k - 1][1])
                present = all(d in fr[k] for k in range(n) if rows[k] is not None)
                if moves and present and gaps and max(gaps) < 0.1 and (best is None or max(gaps) < best[2]):
                    best = (sid, d, max(gaps))
        print('SWF %s:' % what, 'sprite %d (depth %d), largest gap %.3f px' % best if best else 'NOT FOUND')
    check('Mario running', 32, mario_rows)
    check('block', 16, [(box_pics[e.get('libraryItemName')], ty) for e, ty, al in box_tab])
    check('picked coin', 8, [(0, c[1]) if c else None for c in coin_tab])

    # the atlas
    gdir = os.path.join(proj, 'gfx', 'preloader')
    os.makedirs(gdir, exist_ok=True)
    for f in os.listdir(gdir):
        os.remove(os.path.join(gdir, f))
    names = []
    for i, (n, s, x0, y0, W, H) in enumerate(at.imgs):
        fn = '%02d.png' % i
        s.write_to_png(os.path.join(gdir, fn))
        names.append(fn)
    with open(os.path.join(proj, 'gfx', 'preloader.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join('preloader/%s\n' % n for n in names))

    h = ['// The preloader, generated by tools/export_preloader.py: pictures drawn at the',
         '// 3DS size of the stage (400/450), placed from their registration point (pixels);',
         '// positions and timelines in stage units', '#ifndef PRELOADER_GFX_H', '#define PRELOADER_GFX_H', '',
         'typedef struct { short x, y, w, h; } PreImage;', '']
    h.append('static const PreImage pre_images[%d] = {' % len(at.imgs))
    for n, s, x0, y0, W, H in at.imgs:
        h.append('\t{%d, %d, %d, %d}, // %s' % (x0, y0, W, H, n))
    h.append('};')
    h.append('')
    h.append('// " Menu/Preloader Mario Running Animation": picture, y (its x comes with the picture)')
    h.append('typedef struct { unsigned char img; float y; } PreFrame;')
    h.append('static const PreFrame pre_mario[32] = {')
    h.append('\t' + ', '.join('{%d, %.3ff}' % r for r in mario_rows))
    h.append('};')
    h.append('// " Menu/Preloader Block": the box, its y; the coin out of it: y, alpha (0: none)')
    h.append('typedef struct { unsigned char img; float y, coinY, coinAlpha; } PreBlock;')
    rows = []
    for k in range(16):
        e, ty, al = box_tab[k]
        c = bcoin_tab[k]
        rows.append('{%d, %.3ff, %.3ff, %.3ff}' % (box_pics[e.get('libraryItemName')], ty, c[1] if c else 0, c[2] if c else 0))
    h.append('static const PreBlock pre_block[16] = {\n\t' + ', '.join(rows) + '\n};')
    h.append('// " Menu/Preloader Coin" once picked: the coin\'s y and alpha (0: none), the sparkle')
    h.append('typedef struct { float y, alpha; signed char sparkle; } PreCoin;')
    rows = []
    for k in range(8):
        c = coin_tab[k]
        rows.append('{%.3ff, %.3ff, %d}' % (c[1] if c else 0, c[2] if c else 0, sp_frames[k]))
    h.append('static const PreCoin pre_coin[8] = {\n\t' + ', '.join(rows) + '\n};')
    h.append('// the preloader\'s Layer 2: the white over the page, frames 0-48')
    h.append('static const float pre_flash[49] = {\n\t' + ', '.join('%.3ff' % v for v in flash) + '\n};')
    h.append('static const unsigned char pre_gold[8] = {%s};' % ', '.join(str(g) for g in gold_pics))
    h.append('static const float pre_digit_adv[10] = {%s};' % ', '.join('%.3ff' % a for a in adv))
    h.append('')
    h.append('#define PRE_IMG_LINE_A %d' % line_pics[0])
    h.append('#define PRE_IMG_LINE_B %d' % line_pics[1])
    h.append('#define PRE_IMG_EQUALS %d' % equals)
    h.append('#define PRE_IMG_LOADING %d' % loading)
    h.append('#define PRE_IMG_DONE %d' % done)
    h.append('#define PRE_IMG_DIGIT0 %d' % digits[0])
    h.append('#define PRE_IMG_SKIP %d' % skip)
    h.append('// the preloader on the root, the coin icon, the count (left of its text), the Skip button')
    h.append('#define PRE_X %.2ff' % place[4])
    h.append('#define PRE_Y %.2ff' % place[5])
    h.append('#define PRE_ICON_X %.2ff' % mat(icon)[4])
    h.append('#define PRE_ICON_Y %.2ff' % mat(icon)[5])
    h.append('#define PRE_COUNT_X %.2ff' % dx)
    h.append('#define PRE_COUNT_Y %.2ff' % dy)
    h.append('#define PRE_SKIP_X %.2ff' % skip_m[4])
    h.append('#define PRE_SKIP_Y %.2ff' % skip_m[5])
    bl = [mat(e) for e in elements(frames(layer(pre, 'Layer 3'))[0])]
    h.append('static const float pre_block_x[3] = {%s};' % ', '.join('%.2ff' % m[4] for m in bl))
    h.append('#define PRE_BLOCK_Y %.2ff' % bl[0][5])
    mm = [mat(e) for e in l1 if e.get('name') == 'mario'][0]
    h.append('#define PRE_MARIO_X %.2ff' % mm[4])
    h.append('#define PRE_MARIO_Y %.2ff' % mm[5])
    h += ['', '#endif', '']
    open(os.path.join(proj, 'source', 'preloader_gfx.h'), 'w').write('\n'.join(h))
    print(len(at.imgs), 'pictures')
    if x.warnings:
        print('warnings:', x.warnings)


LANGS = ['fr', 'es', 'it', 'de']
SKIP_TEXT = 'Skip Button "Skiphgshgs"'


def main_langs():
    """"Loading Game", "Done Loading" and the Skip button in each language, drawn in
    the English pictures' boxes (the letters made smaller when the text is wider)"""
    import json, re
    import retext as R
    xfl, proj = sys.argv[1:3]
    words = {r['en']: r for r in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                           'lang', 'pictures.json'), encoding='utf-8'))}
    hdr = open(os.path.join(proj, 'source', 'preloader_gfx.h')).read()
    boxes = [tuple(map(int, b)) for b in re.findall(r'\t\{(-?\d+), (-?\d+), (\d+), (\d+)\}, //', hdr)]
    index = {k: int(re.search(r'#define PRE_IMG_%s (\d+)' % k, hdr).group(1)) for k in ('LOADING', 'DONE', 'SKIP')}
    t3s = open(os.path.join(proj, 'gfx', 'preloader.t3s')).read().split('\n')
    for lang in LANGS:
        x = X.XFL(xfl)
        at = Atlas(x)
        pre = x.symbol(X.norm(PRELOADER))
        l1 = elements(frames(layer(pre, 'Layer 1'))[0])
        st = [e for e in l1 if e.tag == NS + 'DOMStaticText'][0]
        done_el = elements(frames(layer(pre, 'Layer 3'))[1])[0]
        draws = {}
        for key, el, en in (('LOADING', st, 'Loading Game'), ('DONE', done_el, 'Done Loading')):
            tr = words[en][lang]
            k = min(1, R.static_width(en) / R.static_width(tr))
            m = mat(el)
            draws[key] = text_draw(tr, 23 * k, m[4] + float(el.get('left')), m[5] + 23 * (1 - k) * 0.905,
                                   float(el.get('width')), 'center')
        R.retext(x, X.norm(SKIP_TEXT), {0: [('Skip', words['Skip'][lang])]}, 'regular', maxw=1.0)
        skip_els = elements(frames(layer(x.symbol(X.norm(SKIP)), 'Layer 1'))[0])
        draws['SKIP'] = lambda c, els=skip_els: at.renderer().elements(c, els, [])
        d = os.path.join(proj, 'gfx', 'preloader_' + lang)
        os.makedirs(d, exist_ok=True)
        out = list(t3s)
        for key, draw in draws.items():
            i = index[key]
            x0, y0, W, H = boxes[i]
            s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
            c = cairo.Context(s)
            c.translate(-x0, -y0)
            c.scale(K, K)
            draw(c)
            s.write_to_png(os.path.join(d, '%02d.png' % i))
            out[1 + i] = 'preloader_%s/%02d.png' % (lang, i)
        with open(os.path.join(proj, 'gfx', 'preloader_%s.t3s' % lang), 'w') as f:
            f.write('\n'.join(out))
        print(lang, 'preloader', len(draws), 'pictures')


if __name__ == '__main__':
    if '--langs' in sys.argv:
        sys.argv.remove('--langs')
        main_langs()
    else:
        main()
