"""Writing on the menus' pictures in another language (lang.h).

The original's menu texts are mostly shapes (fonts turned into outlines in
Flash): retext() replaces the outlines of a symbol's frame with a translation,
drawn from a font as new outlines, with the frame's own fills and strokes, so
filters, gradients and colours stay the original's.

The frame's writing is cut into segments (lines, or words far apart, read
left to right then top to bottom); each segment's English text is drawn in the
font first to find the size that gives it the original's height, then the
translation is drawn at that size on the same base line (left aligned, centred
or right aligned on the original segment), squeezed sideways if wider than
allowed ('widest': as wide as the widest segment).

Fonts: 'arial' (Liberation Sans Bold, Arial Bold's measures), 'regular' (Arial's),
'italic' (Arial Bold Italic's), 'narrow'
(Liberation Sans Narrow Bold), 'anton' (an Impact-like), 'black' (an Arial
Black-like) and 'matisse': Matisse
ITC, the original's (not free, so not in the repository: give its path with
--matisse or MATISSE_ITC; the pictures in gfx/ were made with Matisse ITC Std
Regular; without it, a free font of a like look, tools/fonts/).
"""
import copy, io, os, re, zlib
import cairo
import numpy as np
from PIL import Image
from lxml import etree
from fontTools.ttLib import TTFont
from fontTools.pens.basePen import BasePen
from fontTools.pens.boundsPen import BoundsPen
import xflrender as X

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = '/usr/share/fonts/truetype/liberation/'
FONTS = {
    'arial': LIB + 'LiberationSans-Bold.ttf',
    'regular': LIB + 'LiberationSans-Regular.ttf',
    'italic': LIB + 'LiberationSans-BoldItalic.ttf',  # Arial Bold Italic's measures
    'narrow': LIB + 'LiberationSansNarrow-Bold.ttf',
    'anton': os.path.join(HERE, 'fonts', 'Anton-Regular.ttf'),
    'black': os.path.join(HERE, 'fonts', 'ArchivoBlack-Regular.ttf'),  # like Arial Black
    'matisse': os.environ.get('MATISSE_ITC') or os.path.join(HERE, 'fonts', 'JollyLodger-Regular.ttf'),
}
_fonts = {}


def font(name):
    if name not in _fonts:
        f = TTFont(FONTS[name])
        _fonts[name] = (f.getGlyphSet(), f.getBestCmap(), f)
    return _fonts[name]


def glyphs(text, fname, spacing=0):
    """(glyph, x) of each letter, in font units, with kerning left out"""
    gs, cmap, _ = font(fname)
    out, x = [], 0
    for ch in text:
        g = cmap.get(ord(ch)) or cmap.get(ord('?'))
        out.append((g, x))
        x += gs[g].width + spacing
    return out, x


def ink(text, fname, spacing=0):
    """ink box of a text in font units (y up): x0, y0, x1, y1"""
    gs, _, _ = font(fname)
    box = None
    for g, x in glyphs(text, fname, spacing)[0]:
        bp = BoundsPen(gs)
        gs[g].draw(bp)
        if bp.bounds:
            b = (bp.bounds[0] + x, bp.bounds[1], bp.bounds[2] + x, bp.bounds[3])
            box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    return box or (0, 0, 0, 0)


def edges(text, fname, ox, oy, sx, sy, spacing=0, post=None):
    """XFL edge string (twips) of the text's outlines: font (x, y) -> (ox + x sx, oy - y sy) units"""
    gs, _, _ = font(fname)
    out = []

    class Pen(BasePen):
        def __init__(self, dx):
            super().__init__(gs)
            self.dx = dx

        def pt(self, p):
            q = (ox + (self.dx + p[0]) * sx, oy - p[1] * sy)
            if post:
                q = post(q)
            return '%.2f %.2f' % (q[0] * 20, q[1] * 20)

        def _moveTo(self, p):
            out.append('!' + self.pt(p))
            self.start = p

        def _lineTo(self, p):
            out.append('|' + self.pt(p))

        def _qCurveToOne(self, c, p):
            out.append('[' + self.pt(c) + ' ' + self.pt(p))

        def _curveToOne(self, c1, c2, p):
            # cubic (CFF fonts): two quadratics, near enough at these sizes
            p0 = self._getCurrentPoint()
            m = tuple((p0[i] + 3 * c1[i] + 3 * c2[i] + p[i]) / 8 for i in (0, 1))
            q1 = tuple((p0[i] + 3 * c1[i]) / 4 for i in (0, 1))
            q2 = tuple((3 * c2[i] + p[i]) / 4 for i in (0, 1))
            self._qCurveToOne(q1, m)
            self._qCurveToOne(q2, p)

        def _closePath(self):
            if self._getCurrentPoint() != self.start:
                out.append('|' + self.pt(self.start))

    for g, x in glyphs(text, fname, spacing)[0]:
        gs[g].draw(Pen(x))
    return ''.join(out)


def static_width(text, fname='arial'):
    """a text's width in font units (to compare a translation with the English)"""
    return max(1, glyphs(text, fname)[1])


def frame_el(sym, frame):
    """the DOMFrame elements on that frame, of every layer"""
    out = []
    for layer in sym.iter(X.NS + 'DOMLayer'):
        frames = layer.find(X.NS + 'frames')
        for fr in (frames if frames is not None else []):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if i <= frame < i + d:
                out.append(fr)
    return out


def frame_elements(sym, frame):
    """(layer, element, el) of the frame's elements"""
    out = []
    for li, layer in enumerate(sym.iter(X.NS + 'DOMLayer')):
        frames = layer.find(X.NS + 'frames')
        for fr in (frames if frames is not None else []):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            els = fr.find(X.NS + 'elements')
            if i <= frame < i + d and els is not None:
                out += [(li, ei, el) for ei, el in enumerate(els)]
    return out


def filled_shapes(el):
    return [sh for sh in el.iter(X.NS + 'DOMShape') if sh.find(X.NS + 'fills') is not None]


def target_shapes(sym, frame, only):
    """the shapes whose edges retext() replaces"""
    if only is None:
        return [sh for fr in frame_el(sym, frame) for sh in filled_shapes(fr)]
    el = [e for li, ei, e in frame_elements(sym, frame) if (li, ei) == tuple(only[:2])]
    assert len(el) == 1, only
    shapes = filled_shapes(el[0])
    return shapes if len(only) == 2 else [shapes[only[2]]]


def split_box(edge, box):
    """copies of an Edge element: its outlines wholly in box (x0, y0, x1, y1), and
    the others (None for none)"""
    out = ([], [])
    for part in re.split(r'(?=!)', edge.get('edges') or ''):
        if not part:
            continue
        nums = [X.parse_num(t) / 20 for t in X.TOK.findall(part) if t not in '!|/[]' and not t.startswith('S')]
        pts = list(zip(nums[0::2], nums[1::2]))
        inside = pts and all(box[0] <= px <= box[2] and box[1] <= py <= box[3] for px, py in pts)
        out[0 if inside else 1].append(part)
    res = []
    for parts in out:
        if parts:
            e = copy.deepcopy(edge)
            e.set('edges', ''.join(parts))
            res.append(e)
        else:
            res.append(None)
    return tuple(res)


def only_view(sym, frame, only, keep_box=None):
    """a copy of the symbol with only that element (or shape) on the frame, and
    no clips or texts in it (nor the outlines in keep_box)"""
    new = copy.deepcopy(sym)
    keep = target_shapes(new, frame, only)  # (held: lxml keeps the same proxies)
    for li, ei, el in frame_elements(new, frame):
        if (li, ei) != tuple(only[:2]):
            el.getparent().remove(el)
            continue
        for sub in list(el.iter()):
            tag = sub.tag.replace(X.NS, '')
            if tag in ('DOMSymbolInstance', 'DOMBitmapInstance', 'DOMStaticText', 'DOMDynamicText') or \
                    (tag == 'DOMShape' and not any(sub is k for k in keep)):
                if sub is not el and sub.getparent() is not None:
                    sub.getparent().remove(sub)
    for layer in new.iter(X.NS + 'DOMLayer'):
        # no masks: the element is seen whole
        layer.attrib.pop('parentLayerIndex', None)
        if layer.get('layerType') == 'mask':
            layer.set('layerType', 'guide')
    if keep_box:
        for sh in keep:
            for e in list(sh.find(X.NS + 'edges')):
                _, o = split_box(e, keep_box)
                e.getparent().replace(e, o) if o is not None else e.getparent().remove(e)
    return new


SEG_SCALE = 4


def strokes_only(sym):
    """a copy of sym without the edges that are only strokes (a box drawn round
    the writing)"""
    new = copy.deepcopy(sym)
    for e in list(new.iter(X.NS + 'Edge')):
        if e.get('fillStyle0') is None and e.get('fillStyle1') is None:
            e.getparent().remove(e)
    return new


def segments(x, name, frame, gap=0.8, gap_abs=None):
    """boxes (x0, y0, x1, y1, in the symbol's units) of the frame's writing: its
    shapes drawn, cut into rows, and a row where it has a blank wider than gap
    times its height"""
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.scale(SEG_SCALE, SEG_SCALE)
    r = X.Renderer(x, skip_entities=False)
    r.symbol(ctx, name, frame)
    ex, ey, ew, eh = rec.ink_extents()
    x0, y0 = int(ex) - 2, int(ey) - 2
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(ew) + 5, int(eh) + 5)
    c = cairo.Context(surf)
    c.set_source_surface(rec, -x0, -y0)
    c.paint()
    a = np.frombuffer(surf.get_data(), np.uint8).reshape(surf.get_height(), surf.get_stride() // 4, 4)[:, :surf.get_width(), 3]
    m = a > 40

    def runs(v, blank):
        out, s, b = [], None, 0
        for i, on in enumerate(list(v) + [False] * (int(blank) + 2)):
            if on:
                if s is None:
                    s = i
                b, e = 0, i
            elif s is not None:
                b += 1
                if b > blank:
                    out.append((s, e + 1))
                    s = None
        return out
    out = []
    for r0, r1 in runs(m.any(1), 2):
        for c0, c1 in runs(m[r0:r1].any(0), gap_abs * SEG_SCALE if gap_abs else gap * (r1 - r0)):
            sub = m[r0:r1, c0:c1].any(1).nonzero()[0]
            out.append(((x0 + c0) / SEG_SCALE, (y0 + r0 + sub[0]) / SEG_SCALE,
                        (x0 + c1) / SEG_SCALE, (y0 + r0 + sub[-1] + 1) / SEG_SCALE))
    return out


def retext(x, name, frames, fname, align='center', maxw=1.3, gap=0.8, spacing=0, keep_strokes=False, gap_abs=None,
           only=None, same_k=None, keep_box=None, fill=None, outline=None,
           shrink=1.0):
    """Replace the writing of the symbol's frames (in x.cache) by translations.
    frames: {frame: [(english, translation), ...]}, one pair a segment. fname: a
    font, or one a segment. maxw: the
    widest a translation may be, as a share of its segment's width (a float) or
    in units (an int), or a list of those, one a segment. keep_strokes: edges
    that are only strokes (a box round
    the writing) stay. only: (layer, element) or (layer, element, shape): the
    writing is that element of the frame (its n-th shape with fills), the rest
    of the frame is kept; layers and elements are counted from 0 in the XFL's
    order, shapes as they come in the element. same_k: {segment: other segment}, a
    segment drawn at another's size. keep_box: (x0, y0, x1, y1), in the shape's
    units: the outlines wholly in it are not writing (a key's picture) and stay.
    fill: the writing's fill style (its index), when most edges have another.
    outline: (colour, width): a line drawn round the letters. shrink: a writing
    wider than maxw is drawn smaller, down to that size (on the same base line),
    before it is narrowed to it"""
    sym = x.symbol(name)
    new = copy.deepcopy(sym)
    for frame, texts in frames.items():
        if keep_strokes:
            x.cache[name] = strokes_only(sym)
        if only is not None:
            # the segments of that element (or shape) alone, its clips left out
            view = name + ' #only %d' % frame
            x.cache[view] = only_view(x.cache[name] if name in x.cache else sym, frame, only, keep_box)
            x.symbols[view] = x.symbols[name]
            segs = segments(x, view, frame, gap, gap_abs)
        else:
            segs = segments(x, name, frame, gap, gap_abs)
        x.cache[name] = sym
        if len(segs) != len(texts):
            raise ValueError('%s frame %d: %d segments, %d texts: %s' % (name, frame, len(segs), len(texts), segs))
        place = []
        fn = fname if isinstance(fname, list) else [fname] * len(segs)
        ks = [(s[3] - s[1]) / (ink(en, f, spacing)[3] - ink(en, f, spacing)[1]) for s, (en, _), f in zip(segs, texts, fn)]
        for a, b in (same_k or {}).items():
            ks[a] = ks[b]  # a line with a bigger letter in it ('Z'): the size of another line
        mws = maxw if isinstance(maxw, list) else [maxw] * len(segs)
        for (sx0, sy0, sx1, sy1), (en, tr), k, fname, maxw in zip(segs, texts, ks, fn, mws):
            e = ink(en, fname, spacing)
            t = ink(tr, fname, spacing)
            if maxw == 'widest':  # as wide as the widest line
                limit = max(s[2] - s[0] for s in segs)
            else:
                limit = maxw * (sx1 - sx0) if isinstance(maxw, float) else maxw
            if shrink < 1 and t[2] > t[0] and (t[2] - t[0]) * k > limit:
                # too wide: smaller letters first, down to shrink, then narrower
                k *= max(shrink, limit / ((t[2] - t[0]) * k))
            kx = min(k, limit / (t[2] - t[0])) if t[2] > t[0] else k
            if align == 'left':
                ox = sx0 - t[0] * kx
            elif align == 'right':
                ox = sx1 - t[2] * kx
            else:
                ox = (sx0 + sx1) / 2 - (t[0] + t[2]) / 2 * kx
            oy = sy1 + e[1] * k  # the English text's base line
            place.append((tr, ox, oy, kx, k, fname))
        for sh in target_shapes(new, frame, only):
            post = None
            if sh.find(X.NS + 'matrix') is not None:
                mx = X.matrix_of(sh)
                a, b, c, d, tx, ty = mx.xx, mx.yx, mx.xy, mx.yy, mx.x0, mx.y0
                det = a * d - b * c
                post = lambda q, a=a, b=b, c=c, d=d, tx=tx, ty=ty, det=det: (
                    (d * (q[0] - tx) - c * (q[1] - ty)) / det, (-b * (q[0] - tx) + a * (q[1] - ty)) / det)
            es = ''.join(edges(tr, f, ox, oy, kx, k, spacing, post) for tr, ox, oy, kx, k, f in place)
            el = sh.find(X.NS + 'edges')
            # what the shape held (films tell their pieces apart by it: export_anim.signature())
            was = '%08x' % (zlib.crc32(etree.tostring(el)) & 0xffffffff)
            kept = [e for e in el if keep_strokes and e.get('fillStyle0') is None and e.get('fillStyle1') is None]
            writing = [e for e in el if e not in kept]
            if keep_box:
                # a key's picture in the writing: its outlines stay
                parts = [split_box(e, keep_box) for e in writing]
                kept += [i for i, _ in parts if i is not None]
                writing = [o for _, o in parts if o is not None]
            # the writing's own fill and stroke: the ones most of its edges have
            fills, strokes = {}, {}
            for e in writing:
                for a in ('fillStyle0', 'fillStyle1'):
                    if e.get(a):
                        fills[e.get(a)] = fills.get(e.get(a), 0) + 1
                if e.get('strokeStyle'):
                    strokes[e.get('strokeStyle')] = strokes.get(e.get('strokeStyle'), 0) + 1
            for old in list(el):
                el.remove(old)
            for k_ in kept:
                el.append(k_)
            edge = copy.deepcopy(sym.find('.//' + X.NS + 'Edge'))
            for a in list(edge.attrib):
                del edge.attrib[a]
            edge.set('fillStyle1', fill or (max(fills, key=fills.get) if fills else '1'))
            if strokes:
                edge.set('strokeStyle', max(strokes, key=strokes.get))
            if outline:
                # a line round the letters, for a shape whose outline was a fill of its own
                st = sh.find(X.NS + 'strokes')
                if st is None:
                    st = etree.SubElement(sh, X.NS + 'strokes')
                    sh.remove(st)
                    sh.insert(list(sh).index(sh.find(X.NS + 'fills')) + 1, st)
                n = str(len(st) + 1)
                etree.SubElement(st, X.NS + 'StrokeStyle', index=n).append(etree.fromstring(
                    '<SolidStroke xmlns="%s" scaleMode="normal" weight="%g"><fill><SolidColor color="%s"/></fill></SolidStroke>'
                    % (X.NS[1:-1], outline[1], outline[0])))
                edge.set('strokeStyle', n)
            edge.set('edges', es)
            edge.set('retextOf', was)
            el.append(edge)
    x.cache[name] = new
