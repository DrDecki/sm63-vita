#!/usr/bin/env python3
"""Exports a stretch of a menu movie (a timeline of the XFL) as pieces and the
matrix of each piece on each frame, so the game can play it back.

usage: export_anim.py <xfl_dir> <project_dir> [names]
       export_anim.py <xfl_dir> <project_dir> --langs [--matisse <font>] [names]
       (the films' writing in the other languages: their own sheets, FILM_TEXT)
       with --hires <dir>: the sheets of the tiled films twice as big, with the same
       tiles, into <dir>/<name>/, for vita/tools/build_assets.py; nothing else is written

For each animation in ANIMS: every layer that shows something becomes a piece
(one per different content of the layer: symbols, bitmaps, groups),
drawn once into gfx/<name>/ (a symbol as it is, a group where it first shows),
and source/<name>_anim.h lists, frame by frame, the pieces to draw with the
affine matrix that takes the piece's pixels to the movie's coordinates and the
alpha. Tweens are worked out like Flash does (xflrender.tween).
"""
import io, math, os, re, sys
import numpy as np
import cairo
from lxml import etree
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
NS = X.NS

# 3DS pixels per movie unit: the 450x300 stage drawn 400 wide
SCREEN_SCALE = 400 / 450
MAX_TEX = 1024

# name, symbol, first frame, last frame, layers left out (code-driven or not wanted),
# pieces drawn smaller than the screen needs (soft light, to save memory)
ANIMS = [
    ('title', 'Menu/Movies/Tite Screen Animation', 0, 339,
     {'Layer 14', 'Top Stuff', 'Start Clip', 'Buttons', 'Layer 13', 'Layer 16', 'Music'}, {'Layer 8': 0.35}),
    # its end (" star appears"): the courses of frames 340 to 1034 are played live by
    # the original (StartCreditsCourse), the game goes from 339 to here, then to "repeat"
    ('titlestar', 'Menu/Movies/Tite Screen Animation', 1035, 1103,
     {'Layer 14', 'Top Stuff', 'Start Clip', 'Buttons', 'Layer 13', 'Layer 16', 'Music'},
     {'More Layers': 0.6, 'Background transition': 0.6, 'Layer': 0.5}),
    # a new file: the castle, the Toads waiting for Mario, the way to the tutorial
    ('intro', 'Menu/Movies/Intro Movie', 0, 1050, {'Layer 15', 'Music'}, {}, True),
    # "Intro Movie 2", first part: the airship (the message box is drawn by the game)
    ('m2air', 'Menu/Intro Movie 2', 0, 407, {'Layer 13', 'Text', 'Layer 2'}, {}, True, {'flatten': True}),
    # its scenes: "Course" clips seen through their StageCam (BGSpeed = 0.1)
    ('m2party', 'Cinema 2 Castle', 0, 1906, set(), {}, True, {'flatten': True, 'camera': 'StageCam', 'scene': {
        'course': (1, 0, 0, 1, -0.1, -0.05), 'bg': 'Intro Movie 2 Scene 2 non Dark BG', 'farbg': 'Intro Movie 2 Cloud BG'}}),
    ('m2orb', 'Intro Moive 2 Scene 3 Stuff', 0, 492, set(), {}, True, {'flatten': True, 'camera': 'StageCam', 'scene': {
        'course': (1, 0, 0, 0.999847412109375, 0, 0), 'bg': 'Intro Movie 2 Scene 2 non Dark BG', 'farbg': 'Intro Movie 2 Cloud BG'}}),
    ('m2eddie', 'Intro Movie 2 Scene 4 Stuff', 0, 760, set(), {}, True, {'flatten': True, 'camera': 'StageCam', 'scene': {
        'course': (1.00144958496094, 0, 0, 1.00144958496094, 0.1, 0), 'bg': 'Intro Movie 2 Scene 4 Dark BG', 'farbg': 'Intro Movie 2 Scene 4 Dark Cloud BG'}}),
    # "9-08 Cinema Clip" (C-11 to 9-08): its "Course" seen through the StageCam
    # (BGSpeed = 0.5), to frame 101, whose _parent._parent.play() lets the clip go
    # on to "end" (StartChar("9-08"))
    ('kamekfilm', 'Kamek Battle 2 Cinema Course Stuff', 0, 101, set(), {}, True, {
        'flatten': True, 'camera': 'StageCam', 'force': ('Flying Koopa Animation',), 'scene': {
            'course': (1, 0, 0, 1, 0, -0.45), 'bgspeed': 0.5, 'bgstuff': True,
            'bg': "  Course Clips/ 8 - Bowser's Castle/Main Clips/8-1 Close Background",
            'farbg': '  Course Items-PL/ Backgrounds/5-1 BG'}}),
    # "Bowser Battle 3 Cinema" (8-15 to 8-16): its "Course" seen through the StageCam,
    # in front of the "Space Far BG"; frame 332 lets the film go on to StartChar("8-16")
    ('bowser3film', 'Bowser Battle 3 Cinema Stuff', 0, 332, set(), {}, True, {
        'flatten': True, 'camera': 'StageCam', 'scene': {
            'course': (1, 0, 0, 1, 0, 0), 'bgspeed': 0.5,
            'farbg': '  Course Items-PL/ Backgrounds/Space Far BG'}}),
    # "Bowser Battle 3 Cinema End" (8-16 to BC-1), the same way; frame 1022 ends it
    # its 'Layer 3': 12 "Mini Meteor Falling" that start at _parent.rex/rey, which the
    # Stuff doesn't have (undefined): never seen in the game
    ('endingfilm', 'Bowser Battle 3 End Stuff', 0, 1022, {'Layer 3'}, {}, True, {
        'flatten': True, 'holds': True, 'camera': 'StageCam', 'scene': {
            'course': (1, 0, 0, 1, 0, 0), 'bgspeed': 0.5,
            'farbg': '  Course Items-PL/ Backgrounds/Space Far BG'}}),
    # "Bowser Battle 2 Cinema" (8-E5-4, Bowser beaten): its "Scene 1 Stuff" seen through
    # the StageCam; the timeline around it changes the backgrounds on the Stuff's
    # _parent._parent.nextFrame() (146, 179, 236, 269, 359, 626). Two films: the Skip
    # button goes to "Scene2" (627), where BGSpeed = 0.1
    ('bowser2a', 'Bowser Battle 2 Cinema Scene 1 Stuff', 0, 625, set(), {}, True, {
        'flatten': True, 'camera': 'StageCam', 'scene': {
            'course': (1, 0, 0, 1, 0, -0.5), 'bgspeed': 0.5, 'bgs': [
                (0, 'Bowser Battle 2Cinema Main Closgebg', '  Course Items-PL/ Backgrounds/5-1 BG'),
                (146, 'Bowser Battle 2 Cinema Castle BG', '  Course Items-PL/ Backgrounds/5-1 BG'),
                (179, 'Intro Movie 2 Scene 2 non Dark BG', '  Course Items-PL/ Backgrounds/5-1 BG'),
                (236, None, '  Course Items-PL/ Backgrounds/Space Far BG'),
                (269, 'Bowser Battle 2 Cinema Towers Stuffs', '  Course Items-PL/ Backgrounds/5-1 BG'),
                (359, 'Bowser Battle 2Cinema Main Closgebg', '  Course Items-PL/ Backgrounds/5-1 BG')],
            # their places in "Bowser Battle 2 Cinema"
            'placed': {'Bowser Battle 2Cinema Main Closgebg': (1, 0, 0, 1, 0.1, 0.5),
                       'Bowser Battle 2 Cinema Castle BG': (1, 0, 0, 1, 0.05, 9.25),
                       'Bowser Battle 2 Cinema Towers Stuffs': (1, 0, 0, 1, 0, 11)}}}),
    ('bowser2b', 'Bowser Battle 2 Cinema Scene 1 Stuff', 626, 1225, set(), {}, True, {
        'flatten': True, 'holds': True, 'camera': 'StageCam', 'scene': {
            'course': (1, 0, 0, 1, 0, -0.5), 'bgspeed': 0.1,
            'bg': 'Bowser Battle 2 Cinema Dark BG', 'farbg': 'Bowser Battle 2 Cinema Dark farBG'}}),
    # "Credits" (BC-3 to the credits): "Cinema End", frames 0 to 17, holds "Cinema End
    # Course", whose "Cinema End Stuff" is a film seen through its StageCam. Its frame
    # 628 does _parent._parent.nextFrame(): "Cinema End" goes to frame 18, where the
    # backgrounds change (5-1 BG -> the clouds and "Intro Movie 2 Scene 2 non Dark BG",
    # BGSpeed = 0.1): two films. Frame 1317 lets "Cinema End" play on to the credits.
    # its Lava layer: a group (the lava) and "5-1 Lava FG Ray", whose script makes
    # its _yscale go up and down: the game draws it (movie.c), like lavaland.c
    ('credits1', 'Cinema End Stuff', 0, 627, set(), {}, True, {
        'flatten': True, 'camera': 'StageCam', 'hide': ('5-1 Lava FG Ray',), 'ray': ('Lava', '5-1 Lava FG Ray'), 'scene': {
            'course': (1, 0, 0, 1, 0, 0), 'bgspeed': 0.5,
            'farbg': '  Course Items-PL/ Backgrounds/5-1 BG'}}),
    ('credits2', 'Cinema End Stuff', 628, 1317, set(), {}, True, {
        'flatten': True, 'camera': 'StageCam', 'scene': {
            'course': (1, 0, 0, 1, 0, 0), 'bgspeed': 0.1,
            'bg': 'Intro Movie 2 Scene 2 non Dark BG', 'farbg': 'Intro Movie 2 Cloud BG'}}),
    # then "Cinema End" itself from frame 29: the courses under it are drawn live
    # by the game (credits.c), this is what is over them (the names)
    ('creditstext', 'Cinema End', 29, 4140, {'Layer 12', 'Layer 1', 'Guide: Layer 1', 'Layer 16'}, {}, True, {
        'flatten': True, 'solid': True}),
    # "Cinema End" frame 4141 ("castle"): "Cinema End Castle Course", whose "Cinema End
    # Castle Stuff" (frames 0-329, its StageCam, BG at (0, -108.55)) ends with
    # _parent._parent.play(); then frames 4166-4425 ("Thanks for playing")
    ('credits3', 'Cinema End Castle Stuff', 0, 329, set(), {}, True, {
        'flatten': True, 'camera': 'StageCam', 'scene': {
            'course': (1, 0, 0, 1, 0, 0), 'bgspeed': 0.1,
            'bg': 'Intro Movie 2 Scene 2 non Dark BG', 'bgmatrix': (1, 0, 0, 1, 0, -108.55),
            'farbg': 'Intro Movie 2 Cloud BG'}}),
    # the start of the game (the root's frame 5, after the preloader): the disclaimer,
    # then the Runouw logo; its frame 63 waits 64 frames (code), 340 goes on to "Title"
    ('disclaimer', 'Preloader (after) Disclaimers', 0, 340, {'Copdy'}, {}, True, {
        'flatten': True, 'hide': ('Website Link Button',), 'morph_matrix': True}),
    ('credits4', 'Cinema End', 4166, 4425, {'Layer 12', 'Layer 1', 'Guide: Layer 1', 'Layer 16', 'Layer 17', 'Layer 7'}, {}, True, {
        'flatten': True, 'solid': True}),
]


def layer_frames(layer):
    fl = layer.find(NS + 'frames')
    return list(fl) if fl is not None else []


SHOWN = (NS + 'DOMSymbolInstance', NS + 'DOMGroup', NS + 'DOMBitmapInstance', NS + 'DOMShape')
TEXTS = (NS + 'DOMStaticText',)
shown = SHOWN  # tiled movies show their texts too


def visible(els):
    hide = OPTS.get('hide', ())
    return [e for e in els if e.tag in shown and not any(h in (e.get('libraryItemName') or '') for h in hide)]


def first_matrix(el):
    """The matrix that places an element; a group's first member stands for it"""
    if el.tag == NS + 'DOMGroup':
        mem = el.find(NS + 'members')
        for m in mem:
            if m.find(NS + 'matrix') is not None:
                return m, X.matrix_of(m)
        return mem[0], cairo.Matrix()
    if el.tag == NS + 'DOMShape':
        return el, cairo.Matrix()
    return el, X.matrix_of(el)


def alpha_of(el):
    c = el.find(NS + 'color/' + NS + 'Color')
    a = float(c.get('alphaMultiplier', 1)) if c is not None else 1.0
    if el.tag in TEXTS:
        # "Mushroom Kingdom" comes and goes by its filters: a big blur and a weak
        # glow read as faint, so they become the alpha
        glow = [float(f.get('strength', 1)) for f in el.iter(NS + 'GlowFilter')]
        blur = [float(f.get('blurX', 4)) for f in el.iter(NS + 'BlurFilter')]
        if glow:
            a *= min(1.0, glow[0] / 10)
        if blur:
            a /= 1 + blur[0] / 4
    return a


OPTS = {}  # options of the movie being exported (8th field of ANIMS)


def fill_alpha(els):
    """The least alpha of the solid fills of shapes"""
    a = [float(c.get('alpha', 1)) for e in els for c in e.iter(NS + 'SolidColor')]
    return min(a) if a else 1.0


SHAPE_CACHE = {}


def alpha_fade(a, b, t):
    """Shapes a and b alike but for the alpha of their single fill colour: (the more
    opaque one, the alpha to draw it with on t); None otherwise"""
    if len(a) != len(b) or not a or any(e.tag != NS + 'DOMShape' for e in a + b):
        return None
    edges = lambda els: [g.get('edges') for e in els for g in e.iter(NS + 'Edge')]
    ca = [c for e in a for c in e.iter(NS + 'SolidColor')]
    cb = [c for e in b for c in e.iter(NS + 'SolidColor')]
    if edges(a) != edges(b) or len(ca) != len(cb) or not ca:
        return None
    if any(e.find('.//' + NS + n) is not None for e in a + b for n in ('LinearGradient', 'RadialGradient', 'BitmapFill')):
        return None
    rgb = [[int(c.get('color', '#000000')[k:k + 2], 16) for k in (1, 3, 5)] for c in ca + cb]
    if max(max(v[k] for v in rgb) - min(v[k] for v in rgb) for k in range(3)) > 2 \
            or len({c.get('alpha', '1') for c in ca}) != 1 or len({c.get('alpha', '1') for c in cb}) != 1:
        return None  # (#010101 and #000000 are the same black)
    pa, pb = float(ca[0].get('alpha', 1)), float(cb[0].get('alpha', 1))
    ref, top = (a, pa) if pa >= pb else (b, pb)
    if top <= 0:
        return (a, 0.0)
    return (ref, (pa + (pb - pa) * t) / top)


def shape_between(a, b, t):
    """Shapes a (frame t = 0) and b (t = 1) with the same edges: a copy of a whose solid
    colours are t of the way to b's (alpha in steps of 1/32, so few different pieces);
    None when the outlines or the fills differ"""
    if len(a) != len(b) or not a or any(e.tag != NS + 'DOMShape' for e in a + b):
        return None
    edges = lambda els: [g.get('edges') for e in els for g in e.iter(NS + 'Edge')]
    ca = [c for e in a for c in e.iter(NS + 'SolidColor')]
    cb = [c for e in b for c in e.iter(NS + 'SolidColor')]
    if edges(a) != edges(b) or len(ca) != len(cb) or not ca:
        return None
    if all(u.get('alpha', '1') == v.get('alpha', '1') for u, v in zip(ca, cb)):
        return None  # the same alpha: one shape over the other is exact (and cheaper)
    col = []
    for u, v in zip(ca, cb):
        x0, x1 = u.get('color', '#000000'), v.get('color', '#000000')
        rgb = [round(int(x0[k:k + 2], 16) + (int(x1[k:k + 2], 16) - int(x0[k:k + 2], 16)) * t) for k in (1, 3, 5)]
        al = float(u.get('alpha', 1)) + (float(v.get('alpha', 1)) - float(u.get('alpha', 1))) * t
        col.append(('#%02X%02X%02X' % tuple(rgb), round(al * 32) / 32))
    key = (id(a[0]), tuple(col))
    if key not in SHAPE_CACHE:
        import copy
        out = [copy.deepcopy(e) for e in a]
        for c, (rgb, al) in zip([c for e in out for c in e.iter(NS + 'SolidColor')], col):
            c.set('color', rgb); c.set('alpha', '%g' % al)
        SHAPE_CACHE[key] = out
    return SHAPE_CACHE[key]


def frame_states(x, layer, f):
    """[(elements, {element: matrix}, alpha, keyframe number)] of a layer on frame f:
    one state, or two for a shape tween (shown as a cross-fade of its two shapes)"""
    frames = layer_frames(layer)
    for k, fr in enumerate(frames):
        i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
        if not i <= f < i + d:
            continue
        e = fr.find(NS + 'elements')
        els = visible(e) if e is not None else []
        nxt = frames[k + 1] if k + 1 < len(frames) else None
        e1 = nxt.find(NS + 'elements') if nxt is not None else None
        els1 = visible(e1) if e1 is not None else []
        if fr.get('tweenType') == 'shape' and OPTS.get('flatten') and f > i and els1:
            t = (f - i) / d
            fade = alpha_fade(els, els1, t)
            if fade is not None:
                # the same shape going more or less see-through: one piece, its alpha changes
                ref, a = fade
                return [(ref, {}, alpha_of(els[0]) * a, k)] if a > 0.004 else []
            mid = shape_between(els, els1, t)
            if mid is not None:
                # the same outlines: the colours (and their alpha) go from one to the other
                return [(mid, {}, alpha_of(els[0]), k)]
            if not els or fill_alpha(els1) >= fill_alpha(els):
                # the first shape whole, the next one fading in over it: what both
                # cover stays opaque (a cross-fade of the two showed through: the
                # dome of the castle's explosion, Cinema End Castle xplode)
                ov = {}
                if OPTS.get('morph_matrix') and len(els) == len(els1) == 1 and \
                        els[0].tag == els1[0].tag == NS + 'DOMShape':
                    # the first shape also goes to the next one's matrix, as the morph
                    # does (the Runouw logo's black: its edge sweeps out of the stage)
                    ma, mb = X.matrix_of(els[0]), X.matrix_of(els1[0])
                    ov[els[0]] = cairo.Matrix(*[a + (b - a) * t for a, b in zip(ma, mb)])
                out = [(els, ov, alpha_of(els[0]), k)] if els else []
                return out + [(els1, {}, alpha_of(els1[0]) * t, k + 1)]
            # going see-through: a cross-fade
            return [(els, {}, alpha_of(els[0]) * (1 - t), k), (els1, {}, alpha_of(els1[0]) * t, k + 1)]
        if not els:
            return []
        ov, alpha = {}, alpha_of(els[0])
        if fr.get('tweenType') == 'motion' and f > i and nxt is not None:
            t = (f - i) / d
            acc = float(fr.get('acceleration', 0)) / 100
            # Flash's ease (as the compiled SWF has it): negative eases out, positive eases in
            t = t - acc * t * (1 - t)
            X.tween(x, ov, fr, nxt, t)
            guided(layer, fr, nxt, els, ov, t)
            for ea, eb in zip(els, els1):
                if ea.tag == NS + 'DOMSymbolInstance' and eb.tag == NS + 'DOMSymbolInstance':
                    ov[('fx', ea)] = tween_fx(ea, eb, t)
            if els1:
                alpha += (alpha_of(els1[0]) - alpha) * t
        return [(els, ov, alpha, k)]
    return []


def guided(layer, fr, nxt, els, ov, t):
    """a motion tween under a guide layer: the clip's registration point moves
    along the guide's stroke (from where its keyframes snap onto it), turned
    with it when "orient to path" is on (as export_paths.py)"""
    g = _guides.get(layer)
    if g is None or len(els) != 1 or els[0].tag != NS + 'DOMSymbolInstance':
        return
    i = int(fr.get('index', 0))
    gf = next((f for f in layer_frames(g) if int(f.get('index', 0)) <= i < int(f.get('index', 0)) + int(f.get('duration', 1))), None)
    if gf is None or gf.find('.//' + NS + 'Edge') is None:
        return
    e1 = nxt.find(NS + 'elements/' + NS + 'DOMSymbolInstance')
    if e1 is None:
        return
    import export_paths as P
    line = P.polylines(gf)
    if len(line) < 2:
        return
    lens = P.arc(line)
    m0, m1 = X.matrix_of(els[0]), X.matrix_of(e1)
    d0, s0 = P.nearest(line, lens, (m0.x0, m0.y0))
    d1, s1 = P.nearest(line, lens, (m1.x0, m1.y0))
    if d0 > 2 or d1 > 2:
        return
    (px, py), ang = P.at(line, lens, s0 + (s1 - s0) * t)
    m = ov.get(els[0], m0)
    m = cairo.Matrix(m.xx, m.yx, m.xy, m.yy, px, py)
    if fr.get('motionTweenOrientToPath') == 'true':
        _, ang0 = P.at(line, lens, s0)
        rot0 = math.degrees(math.atan2(m0.yx, m0.xx))
        rot1 = math.degrees(math.atan2(m1.yx, m1.xx))
        lin = rot0 + ((rot1 - rot0 + 180) % 360 - 180) * t
        want = rot0 + ((ang - ang0 + 180) % 360 - 180)
        r = math.radians(want - lin)
        R = cairo.Matrix(math.cos(r), math.sin(r), -math.sin(r), math.cos(r), 0, 0)
        lm = cairo.Matrix(m.xx, m.yx, m.xy, m.yy, 0, 0).multiply(R)
        m = cairo.Matrix(lm.xx, lm.yx, lm.xy, lm.yy, px, py)
    ov[els[0]] = m


def frame_state(x, layer, f):
    st = frame_states(x, layer, f)
    return (st[0][0], st[0][1], st[0][2], None) if st else None


def signature(els):
    """What a keyframe shows, to tell the contents of a layer apart"""
    out = []
    for e in els:
        tag = e.tag.replace(NS, '')
        if tag == 'DOMGroup' and OPTS.get('flatten'):
            # groups of shapes (texts broken apart) differ by what they hold
            out.append(('group', hash(etree.tostring(e.find(NS + 'members')))))
        elif tag == 'DOMGroup':
            out.append(('group', tuple(m.get('libraryItemName') or m.tag.replace(NS, '') for m in e.find(NS + 'members'))))
        elif tag == 'DOMShape' and OPTS.get('flatten'):
            out.append((tag, hash(etree.tostring(e))))
        else:
            out.append((tag, e.get('libraryItemName'), e.get('firstFrame'), colour_key(e) if OPTS.get('flatten') else None))
    return tuple(out)


def colour_key(e):
    c = e.find(NS + 'color/' + NS + 'Color')
    return tuple(sorted((k, v) for k, v in c.attrib.items() if k != 'alphaMultiplier')) if c is not None else ()


_layers, _code = {}, {}
_guides = {}  # a guided layer -> its guide layer


def note_guides(root):
    """remembers which layers of a symbol move along a motion guide"""
    all_layers = list(root.iter(NS + 'DOMLayer'))
    for l in all_layers:
        pli = l.get('parentLayerIndex')
        if pli is not None and all_layers[int(pli)].get('layerType') == 'guide':
            _guides[l] = all_layers[int(pli)]


def symbol_layers(x, name):
    if name not in _layers:
        note_guides(x.symbol(name))
        ls = [l for l in x.symbol(name).iter(NS + 'DOMLayer') if l.get('layerType') not in ('guide', 'mask', 'folder')]
        ls.reverse()  # bottom first
        _layers[name] = ls
    return _layers[name]


def has_code(x, name):
    if name not in _code:
        _code[name] = any(True for _ in x.symbol(name).iter(NS + 'Actionscript'))
    return _code[name]


def flattened(x, el):
    """Animated symbols are played inside the movie: graphics, and movie clips
    without code (they just loop)"""
    if not OPTS.get('flatten') or el.tag != NS + 'DOMSymbolInstance':
        return False
    name = X.norm(el.get('libraryItemName'))
    if name in OPTS.get('keep', ()) or X.symbol_length(x, name) <= 1:
        return False
    if any(n in name for n in OPTS.get('force', ())) or scripted(name):
        return True  # code that only pauses it or stops it at its end ('once'), or SCRIPTED
    return el.get('symbolType') == 'graphic' or not has_code(x, name)


# while the film waits on a stop(): how many frames its movie clips have played
# since (Flash goes on playing a movie clip whose parent is stopped; a graphic
# symbol stops with it). Only the film's own clips (walk's top level) add it.
HOLD = [0]


def sub_frame(x, layer, k, el, f, hold=0):
    """The frame a flattened symbol shows on frame f of its parent"""
    frames = layer_frames(layer)
    name = X.norm(el.get('libraryItemName'))
    n = X.symbol_length(x, name)
    if el.get('symbolType') == 'graphic':
        ff = int(el.get('firstFrame', 0))
        g = ff + f - int(frames[k].get('index', 0))
        lp = el.get('loop', 'loop')
        if lp == 'single frame':
            return ff
        return min(g, n - 1) if lp == 'play once' else g % n
    # a movie clip plays from the keyframe where it first showed
    j = k
    while j > 0:
        e = frames[j - 1].find(NS + 'elements')
        if e is None or not any(c.get('libraryItemName') == el.get('libraryItemName') for c in e):
            break
        j -= 1
    if any(o in name for o in OPTS.get('once', ())):
        return min(f + hold - int(frames[j].get('index', 0)), n - 1)
    return (f + hold - int(frames[j].get('index', 0))) % n


FILTERS = ('AdjustColorFilter', 'GlowFilter', 'BlurFilter')


def own_filters(el):
    """The filters of an element that the export draws (AdjustColorFilter, GlowFilter,
    BlurFilter), in Flash's order"""
    f = el.find(NS + 'filters')
    if f is None or el.tag != NS + 'DOMSymbolInstance':
        return ()
    return tuple(c for c in f if c.tag.replace(NS, '') in FILTERS and not (
        c.tag == NS + 'AdjustColorFilter' and not any(float(c.get(k, 0)) for k in ('brightness', 'contrast', 'saturation', 'hue'))))


FILTER_DEFAULTS = {
    'GlowFilter': {'blurX': 5, 'blurY': 5, 'strength': 1, 'alpha': 1, 'color': '#FF0000'},
    'BlurFilter': {'blurX': 5, 'blurY': 5},
    'AdjustColorFilter': {'brightness': 0, 'contrast': 0, 'saturation': 0, 'hue': 0},
}


def colour_fx(el):
    """An instance's colour (brightness, or channel multipliers and offsets; not its
    alpha, which is the part's) as a ColorFx element; None when it changes nothing.
    A brightness b is Flash's multiplier 1 - |b| with an offset 255 b when b > 0"""
    c = el.find(NS + 'color/' + NS + 'Color')
    if c is None:
        return None
    g = lambda k, d=0.0: float(c.get(k, d))
    if c.get('tintMultiplier'):
        k = g('tintMultiplier'); col = c.get('tintColor', '#000000')
        mul = [1 - k] * 3
        off = [k * int(col[i:i + 2], 16) for i in (1, 3, 5)]
    elif c.get('brightness'):
        b = g('brightness')
        mul = [1 - abs(b)] * 3
        off = [255 * b if b > 0 else 0] * 3
    else:
        mul = [g(k + 'Multiplier', 1) for k in ('red', 'green', 'blue')]
        off = [g(k + 'Offset') for k in ('red', 'green', 'blue')]
    if mul == [1, 1, 1] and off == [0, 0, 0]:
        return None
    e = etree.Element(NS + 'ColorFx')
    for n, v in zip(('rM', 'gM', 'bM', 'rO', 'gO', 'bO'), mul + off):
        e.set(n, '%.4f' % v)
    return e


def element_fx(el):
    """What an instance's own look adds to what it holds: its filters, then its colour"""
    c = colour_fx(el)
    return own_filters(el) + ((c,) if c is not None else ())


def tween_fx(ea, eb, t):
    """The filters and colour of a motion tween's instance, t of the way from its
    keyframe (ea) to the next (eb), the filters matched one by one"""
    fa, fb = element_fx(ea), element_fx(eb)
    ta = [f.tag for f in fa]; tb = [f.tag for f in fb]
    ca = [f for f in fa if f.tag == NS + 'ColorFx']; cb = [f for f in fb if f.tag == NS + 'ColorFx']
    neutral = {'rM': '1', 'gM': '1', 'bM': '1', 'rO': '0', 'gO': '0', 'bO': '0'}
    out = []
    fla = [f for f in fa if f.tag != NS + 'ColorFx']; flb = [f for f in fb if f.tag != NS + 'ColorFx']
    if [f.tag for f in fla] == [f.tag for f in flb]:
        pairs = list(zip(fla, flb))
    else:
        pairs = [(f, f) for f in fla]
    for a, b in pairs:
        d = FILTER_DEFAULTS.get(a.tag.replace(NS, ''), {})
        out.append(mix(a, b, t, d))
    if ca or cb:
        a = ca[0] if ca else etree.Element(NS + 'ColorFx', neutral)
        b = cb[0] if cb else etree.Element(NS + 'ColorFx', neutral)
        out.append(mix(a, b, t, neutral))
    return tuple(out)


def mix(a, b, t, defaults):
    e = etree.Element(a.tag)
    for k in set(a.attrib) | set(b.attrib) | set(defaults):
        va, vb = a.get(k, defaults.get(k)), b.get(k, defaults.get(k))
        if va is None or vb is None:
            continue
        va, vb = str(va), str(vb)
        if va.startswith('#') and vb.startswith('#'):
            ca = [int(va[i:i + 2], 16) for i in (1, 3, 5)]; cb = [int(vb[i:i + 2], 16) for i in (1, 3, 5)]
            e.set(k, '#%02X%02X%02X' % tuple(round(p + (q - p) * t) for p, q in zip(ca, cb)))
            continue
        try:
            e.set(k, '%.4f' % (float(va) + (float(vb) - float(va)) * t))
        except ValueError:
            e.set(k, va)
    return e


def fx_key(f):
    """A filter, rounded: the keyframes of a filter tween share their pieces by steps"""
    out = [f.tag.replace(NS, '')]
    for k, v in sorted(f.attrib.items()):
        if v.startswith('#'):
            v = tuple(int(v[i:i + 2], 16) // 48 for i in (1, 3, 5))
        else:
            try:
                q = {'hue': 30, 'brightness': 25, 'contrast': 25, 'saturation': 25, 'strength': 1, 'alpha': 0.25,
                     'rM': 1 / 8, 'gM': 1 / 8, 'bM': 1 / 8, 'rO': 32, 'gO': 32, 'bO': 32}.get(k, 2)
                v = round(float(v) / q)
            except ValueError:
                pass
        out.append((k, v))
    return tuple(out)


def spin(el, layer, k, f, m):
    """onClipEvent (enterFrame) { _rotation += n }: the clip turns n degrees a frame
    around its registration point, from the keyframe where it showed"""
    if el.tag != NS + 'DOMSymbolInstance':
        return m
    a = el.find(NS + 'Actionscript')
    if a is None:
        return m
    s = re.search(r'enterFrame\)\s*\{\s*_rotation\s*([-+])=\s*([\d.]+);?\s*\}', ''.join(a.itertext()))
    if not s:
        return m
    n = f - int(layer_frames(layer)[k].get('index', 0))
    r = math.radians(float(s.group(2)) * n * (1 if s.group(1) == '+' else -1))
    return cairo.Matrix(math.cos(r), math.sin(r), -math.sin(r), math.cos(r), 0, 0).multiply(m)


# Clips whose frame 0 script makes them grow in then shrink out ("Explosion N Clip"):
# alf = _alpha, _alpha = 0, _xscale = 50 (or *= 0.5); then each frame
# _rotation += rspeed * 1.25, the scale grows, _alpha += alf / grow, until frame
# `grow`; after it _rotation += rspeed * (_alpha / 80), the scale shrinks, _alpha -=
# alf / (end - grow); removeMovieClip at `end`. rspeed = +-(random * r + 2): picked
# from the clip's place. (scale at frame 0: ('set', v) or ('mul', v); then the
# change a frame: ('add', d) or ('mul', k))
SCRIPTED = {
    'Explosion 2 Clip (Small 1)': (('set', 0.5), 4, ('add', 0.125), ('add', -0.03), 16, 5),
    'Explosion 3 Clip (Small 2)': (('set', 0.5), 2, ('add', 0.25), ('add', -0.06), 8, 5),
    'Explosion 5 Clip (Circle Explosion)': (('mul', 0.5), 2, ('mul', 1.4), ('mul', 1.01), 16, 7),
}


def scripted(name):
    return SCRIPTED.get(name.split('/')[-1].strip())


def clip_age(layer, k, el):
    """the keyframe where a movie clip first showed (it plays on from there)"""
    frames = layer_frames(layer)
    j = k
    while j > 0:
        e = frames[j - 1].find(NS + 'elements')
        if e is None or not any(c.get('libraryItemName') == el.get('libraryItemName') for c in e):
            break
        j -= 1
    return int(frames[j].get('index', 0))


def run_script(spec, n, m, alf):
    """(matrix, alpha factor) of a SCRIPTED clip n frames after it showed, None: removed"""
    init, grow, up, down, end, r = spec
    if n >= end:
        return None, 0
    import zlib
    h = zlib.crc32(b'%d,%d' % (round(m.x0 * 10), round(m.y0 * 10)))
    rspeed = (1 if h & 1 else -1) * ((h >> 1) % 1000 / 1000 * r + 2)
    s0, rot0 = math.hypot(m.xx, m.yx), math.atan2(m.yx, m.xx)
    s = init[1] if init[0] == 'set' else s0 * init[1]
    al, rot = 0.0, 0.0  # _alpha, 0-100; degrees
    for j in range(1, n + 1):
        if j <= grow:
            rot += rspeed * 1.25
            op, al = up, al + alf / grow
        else:
            rot += rspeed * (al / 80)
            op, al = down, al - alf / (end - grow)
        s = s + op[1] if op[0] == 'add' else s * op[1]
        al = max(0.0, min(100.0, al))
    t = rot0 + math.radians(rot)
    c, sn = math.cos(t) * s, math.sin(t) * s
    return cairo.Matrix(c, sn, -sn, c, m.x0, m.y0), (al / alf if alf > 0 else 0)


def walk(x, layers, f, M, A, path, out, fx=(), hold=None):
    """Leaves (path, elements, key, m0, m, outer matrix, alpha, filters) shown on frame f;
    filters: those of the flattened symbols around the leaf, the innermost first;
    hold: frames played since the film stopped (HOLD), taken by the first movie
    clips down (a graphic symbol passes it on to what it holds)"""
    if hold is None:
        hold = HOLD[0]
    for layer in layers:
        for els, ov, alpha, k in frame_states(x, layer, f):
            a = alpha * A
            if a <= 0.004:
                continue
            if OPTS.get('camera') and any((e.get('libraryItemName') or '').endswith(OPTS['camera']) for e in els):
                continue
            groups = [els]
            # a symbol stands for its piece alone (piece_recording): the others of its
            # keyframe become pieces of their own
            if len(els) > 1 and (any(flattened(x, e) for e in els) or els[0].tag == NS + 'DOMSymbolInstance'):
                groups = [[e] for e in els]
            for gi, g in enumerate(groups):
                lp = path + ((layer, gi),)
                if flattened(x, g[0]):
                    el = g[0]
                    m = spin(el, layer, k, f, ov.get(el, X.matrix_of(el)))
                    name = X.norm(el.get('libraryItemName'))
                    clip = el.get('symbolType') != 'graphic'
                    sf = sub_frame(x, layer, k, el, f, hold if clip else 0)
                    spec = scripted(name) if el.get('symbolType') != 'graphic' else None
                    if spec:
                        n = f + hold - clip_age(layer, k, el)
                        m, af = run_script(spec, n, m, alpha_of(el) * 100)
                        if m is None or af * a <= 0.004:
                            continue
                        a, sf = a * af, n
                    walk(x, symbol_layers(x, name), sf, m.multiply(M), a, lp, out, ov.get(('fx', el), element_fx(el)) + fx,
                         0 if clip else hold)
                    a = alpha * A
                    continue
                key, m0 = first_matrix(g[0])
                m = spin(g[0], layer, k, f, ov.get(key, m0)) if len(g) == 1 else ov.get(key, m0)
                # a symbol drawn on its own: its filters and colour (tweened) are its fx
                own = ov.get(('fx', g[0])) or (element_fx(g[0]) if OPTS.get('flatten') else own_filters(g[0]))
                if not OPTS.get('flatten'):
                    own = tuple(f for f in own if f.tag != NS + 'ColorFx')
                out.append((lp, g, key, m0, m, M, a, (own if len(g) == 1 else ()) + fx))


def brightness(el):
    c = el.find(NS + 'color/' + NS + 'Color') if el is not None else None
    return float(c.get('brightness', 0)) if c is not None else 0.0


def tint_of(el):
    """A camera's colour as (r, g, b, amount) laid over the picture: a tint, or a
    brightness (black under 0, white over)"""
    c = el.find(NS + 'color/' + NS + 'Color') if el is not None else None
    if c is None:
        return (0, 0, 0, 0.0)
    if c.get('tintMultiplier') is not None:
        t = c.get('tintColor', '#000000')
        return (int(t[1:3], 16), int(t[3:5], 16), int(t[5:7], 16), float(c.get('tintMultiplier')))
    b = float(c.get('brightness', 0))
    return (255, 255, 255, b) if b > 0 else (0, 0, 0, -b)


def camera_matrices(x, layers, f0, f1, cam):
    """The StageCam of a "Course" movie, frame by frame (the last one seen holds),
    and its colour (camColor, given to the whole picture: tint_of)"""
    out, dark, last, lb = [], [], cairo.Matrix(), (0, 0, 0, 0.0)
    for f in range(f0, f1 + 1):
        for layer in layers:
            for els, ov, alpha, k in frame_states(x, layer, f):
                for e in els:
                    if (e.get('libraryItemName') or '').endswith(cam):
                        last = ov.get(e, X.matrix_of(e))
                        lb = tint_of(e)
                        frames = layer_frames(layer)
                        fr = frames[k]
                        i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
                        if fr.get('tweenType') == 'motion' and k + 1 < len(frames):
                            e1 = frames[k + 1].find(NS + 'elements')
                            e1 = e1[0] if e1 is not None and len(e1) else None
                            if e1 is not None:
                                t = (f - i) / d
                                lb1 = tint_of(e1)
                                if lb[3] == 0:
                                    lb = lb1[:3] + (0.0,)
                                if lb1[3] == 0:
                                    lb1 = lb[:3] + (0.0,)
                                lb = tuple(u + (v - u) * t for u, v in zip(lb, lb1))
        out.append(last)
        dark.append(lb)
    return out, dark


def scene_views(cams, scene):
    """StageCam's camControl(): Course.Stuff goes to -cam, Course is scaled by
    450 / (720 * cam xscale) and turned by -cam rotation; BG is scaled
    (S - 1) * BGSpeed + 1 and turned, farBG only turned"""
    course = cairo.Matrix(*scene['course'])
    views = []
    for c in cams:
        sx, sy = math.hypot(c.xx, c.yx), math.hypot(c.xy, c.yy)
        S, T = 450 / (720 * sx), 300 / (480 * sy)
        rot = -math.atan2(c.yx, c.xx)
        R = cairo.Matrix(); R.rotate(rot)
        v = cairo.Matrix(1, 0, 0, 1, -c.x0, -c.y0).multiply(cairo.Matrix(S, 0, 0, T, 0, 0)).multiply(R).multiply(course)
        k = scene.get('bgspeed', 0.1)
        bg = cairo.Matrix((S - 1) * k + 1, 0, 0, (T - 1) * k + 1, 0, 0).multiply(R)
        if scene.get('bgstuff'):
            # BG.Stuff._x = -cam._x * BGSpeed: 'bg' is then that Stuff
            bg = cairo.Matrix(1, 0, 0, 1, -c.x0 * k, -c.y0 * k).multiply(bg)
        views.append((v, bg, R))
    return views


def collect(x, symbol, f0, f1, skip, holds=()):
    """The pieces of a movie and, frame by frame, (piece, matrix, alpha) to draw.
    holds: (film frame S, n): n more frames after the film's own, S's while its
    movie clips play on (a stop() on S, HOLD).
    pieces: [layer, ref element, ref matrix, elements to render, max scale, signature, course]"""
    root = x.symbol(X.norm(symbol))
    note_guides(root)
    layers = [l for l in root.iter(NS + 'DOMLayer') if l.get('name') not in skip and l.get('layerType') not in ('guide', 'mask', 'folder')]
    layers.reverse()  # bottom first
    scene = OPTS.get('scene')
    views = None
    if scene:
        cams, OPTS['dark'] = camera_matrices(x, layers, f0, f1, OPTS['camera'])
        views = scene_views(cams, scene)
    fake = {}
    # 'bgs': [(first frame, bg, farbg), ...]: the backgrounds change as the film goes
    # (_parent._parent.nextFrame() on the timeline around the Course)
    bgs = scene.get('bgs') if scene else None
    if scene:
        names = {(k, scene[k]) for k in ('farbg', 'bg') if scene.get(k)}
        for _, b, fb in bgs or ():
            names |= {(k, n) for k, n in (('bg', b), ('farbg', fb)) if n}
        for k, name in sorted(names):
            lay = etree.Element(NS + 'DOMLayer', name=k + ':' + name)
            el = etree.SubElement(lay, NS + 'DOMSymbolInstance', libraryItemName=name)
            # where it is placed ('bgmatrix': a, b, c, d, tx, ty; 'placed': by name): camControl
            # sets its _xscale, _yscale and _rotation, its _x and _y stay
            placed = scene.get('placed', {}).get(name) or scene.get(k + 'matrix')
            fake[(k, name)] = (lay, el, cairo.Matrix(1, 0, 0, 1, placed[4], placed[5]) if placed else cairo.Matrix())
    pieces = []
    index = {}
    frames = []
    todo = [(f, 0) for f in range(f0, f1 + 1)] + [(f0 + S, t) for S, n in holds for t in range(1, n + 1)]
    for f, HOLD[0] in todo:
        leaves = []
        if views:
            v, bg, R = views[f - f0]
            now = {'farbg': scene.get('farbg'), 'bg': scene.get('bg')}
            for f0b, b, fb in bgs or ():
                if f >= f0b:
                    now = {'farbg': fb, 'bg': b}
            for k, M in (('farbg', R), ('bg', bg)):
                if (k, now[k]) in fake:
                    lay, el, at = fake[(k, now[k])]
                    leaves.append((((lay, 0),), [el], el, cairo.Matrix(), cairo.Matrix(), M.multiply(at), 1.0, (), False))
            n0 = len(leaves)
            walk(x, layers, f, v, 1.0, (), leaves)
            leaves[n0:] = [l + (True,) for l in leaves[n0:]]
        else:
            walk(x, layers, f, cairo.Matrix(), 1.0, (), leaves)
            leaves = [l + (False,) for l in leaves]
        parts = []
        for lp, els, key, m0, m, M, alpha, fx, course in leaves:
            sig = signature(els) + tuple(fx_key(e) for e in fx)
            pk = (tuple((id(l), g) for l, g in lp), sig)
            pi = index.get(pk)
            if pi is None:
                pieces.append([lp[-1][0], key, m0, els, 0, sig, course, fx])
                pi = index[pk] = len(pieces) - 1
            p = pieces[pi]
            if els[0].tag == NS + 'DOMSymbolInstance':
                rel = cairo.Matrix(*m)   # the piece is the symbol, drawn with its own matrix
            else:
                inv = cairo.Matrix(*p[2]); inv.invert()
                rel = inv.multiply(m)    # how the group moved since the piece was drawn
            rel = rel.multiply(M)
            p[4] = max(p[4], math.sqrt(abs(rel.xx * rel.yy - rel.xy * rel.yx)))
            parts.append((pi, rel, alpha))
        frames.append(parts)
    HOLD[0] = 0
    assert len(pieces) < 65536, len(pieces)
    return pieces, frames


def script_events(x, symbol, f0, f1, skip):
    """What the movie's own scripts and sounds do, frame by frame:
    (frame, type, box, a, b, text) with type MSG (a: the film stops, b: shorter
    than 40 letters, tags counted), STOP, SOUND (a: the sound), QUAKE, RUMBLE
    (a: RumbleNum), END"""
    import export_sfx, html
    known = {export_sfx.norm(n) for n in export_sfx.MOVIE_SOUNDS}
    # sounds the game already has by their linkage name ("Explode9", "Mario-Fall"...)
    doc = open(os.path.join(x.root, 'DOMDocument.xml'), encoding='utf-8').read()
    links = {}
    for m in re.finditer(r'<DOMSoundItem ([^>]*)/>', doc):
        a = {k: html.unescape(v) for k, v in re.findall(r'(\w+)="([^"]*)"', m.group(1))}
        if 'linkageIdentifier' in a:
            links[export_sfx.norm(a['name'])] = a['linkageIdentifier']
    by_link = {link: enum for enum, link in export_sfx.SOUNDS}
    root = x.symbol(X.norm(symbol))
    out = []
    for layer in root.iter(NS + 'DOMLayer'):
        if layer.get('name') in skip:
            continue
        for fr in layer_frames(layer):
            f = int(fr.get('index', 0))
            if not f0 <= f <= f1:
                continue
            f -= f0
            snd = fr.get('soundName')
            if snd:
                if export_sfx.norm(snd) in known:
                    out.append((f, 'SOUND', 0, 'SFX_' + export_sfx.movie_enum(snd), 0, None))
                elif links.get(export_sfx.norm(snd)) in by_link:
                    out.append((f, 'SOUND', 0, 'SFX_' + by_link[links[export_sfx.norm(snd)]], 0, None))
                else:
                    print('sound left out:', snd)
            a = fr.find(NS + 'Actionscript')
            if a is None:
                continue
            code = ''.join(a.itertext())
            code = re.sub(r'/\*.*?\*/', '', code, flags=re.S)
            code = re.sub(r'//[^\n]*', '', code)
            stop = re.search(r'(?<![\w.])stop\(\)', code) is not None
            m = re.search(r'_root\.CinemaMessageFrame\s*=\s*(\d+);?\s*_root\.CinemaMessage\s*=\s*"((?:[^"\\]|\\.)*)"', code)
            if m and m.group(2):
                raw = m.group(2)
                text = re.sub(r'<[^>]*>', '', raw)
                # a: 1 the film stops until Z, 2 also goes on by itself (count++ > 32*3)
                timed = stop and re.search(r'count\+\+\s*>\s*32\s*\*\s*3', code) is not None
                out.append((f, 'MSG', int(m.group(1)), 2 if timed else int(stop), int(len(raw) < 40), text))
            elif stop and '_parent._parent.play()' not in code:
                out.append((f, 'STOP', 0, 0, 0, None))
            q = re.search(r'_root\.QuakeX\s*=\s*(-?\d+);\s*_root\.QuakeY\s*=\s*(-?\d+)', code)
            if q:
                out.append((f, 'QUAKE', 0, int(q.group(1)), int(q.group(2)), None))
            r = re.search(r'_root\.RumbleNum\s*=\s*(\d+)', code)
            if r:
                out.append((f, 'RUMBLE', 0, int(r.group(1)), 0, None))
            if '_parent._parent.play()' in code:
                out.append((f, 'END', 0, 0, 0, None))
    order = {'SOUND': 0, 'QUAKE': 1, 'RUMBLE': 1, 'MSG': 2, 'STOP': 3, 'END': 4}
    out.sort(key=lambda e: (e[0], order[e[1]]))
    return out


HOLD_LEN = 64  # frames of a hold loop: 2 seconds at 32 frames a second


def stops(events):
    """the film frames that wait: a message with its Z, or a plain stop()"""
    return sorted({f for f, t, box, a, b, text in events if (t == 'MSG' and a) or t == 'STOP'})


def c_string(t):
    t = t.replace('\\', '\\\\').replace('"', '\\"')
    if '??' in t:
        t = t.replace('?', '\\?')  # no trigraphs
    return '"' + t + '"'


def shared(pieces, frames, same):
    """frames with each piece replaced by the one it shares its picture with: a group
    is drawn where it first was (m0), so its matrix goes from that piece's m0 to this one's"""
    out = []
    for parts in frames:
        row = []
        for pi, rel, alpha in parts:
            j = same[pi]
            if j != pi and pieces[pi][3][0].tag != NS + 'DOMSymbolInstance':
                inv = cairo.Matrix(*pieces[j][2]); inv.invert()
                rel = inv.multiply(cairo.Matrix(*pieces[pi][2])).multiply(rel)
            row.append((j, rel, alpha))
        out.append(row)
    return out


def export(x, proj, name, symbol, f0, f1, skip, reduce, tiled=False, opts=None):
    OPTS.clear()
    OPTS.update(opts or {})
    if tiled:
        return export_tiled(x, proj, name, symbol, f0, f1, skip)
    pieces, frames = collect(x, symbol, f0, f1, skip)
    d = os.path.join(proj, 'gfx', name)
    os.makedirs(d, exist_ok=True)
    # pieces that show the same thing (the same clip in several places) share a picture
    same, first = [], {}
    for i, p in enumerate(pieces):
        k = (p[5], tuple(etree.tostring(e) for e in p[7]))
        j = first.setdefault(k, i)
        same.append(j)
        pieces[j][4] = max(pieces[j][4], p[4])
    info, slot = [], {}
    for i, (layer, key, m0, els, smax, *_) in enumerate(pieces):
        if same[i] != i:
            continue
        slot[i] = len(info)
        if els[0].tag == NS + 'DOMSymbolInstance':
            sym = X.norm(els[0].get('libraryItemName'))
            src = [els[0]]
            # the symbol on its own: render it without its placement
            rec_els = None
        else:
            src = els
        # 'world': drawn in a room, a unit is a pixel
        scale = (1 if OPTS.get('world') else SCREEN_SCALE) * max(smax, 0.05) * reduce.get(layer.get('name'), 1)
        if pieces[i][7] and OPTS.get('world'):
            scale = min(scale, MAX_DENSITY)  # filtered: drawn at most as finely as filtered() works
        if els[0].tag == NS + 'DOMSymbolInstance' and not pieces[i][7]:
            im, ox, oy = render_symbol(x, sym, int(els[0].get('firstFrame', 0)), scale)
            if im.width > MAX_TEX or im.height > MAX_TEX:
                scale *= (MAX_TEX - 4) / max(im.width, im.height)
                im, ox, oy = render_symbol(x, sym, int(els[0].get('firstFrame', 0)), scale)
        else:
            im, ox, oy = render_piece(x, src, scale, pieces[i][7])
            if im.width > MAX_TEX or im.height > MAX_TEX:
                scale *= (MAX_TEX - 4) / max(im.width, im.height)
                im, ox, oy = render_piece(x, src, scale, pieces[i][7])
        fn = f'{name}/{len(info)}.png'
        im.save(os.path.join(proj, 'gfx', fn))
        info.append((fn, scale, ox, oy, im.width, im.height))
        print(name, i, layer.get('name'), im.size, f'scale {scale:.3f}')

    with open(os.path.join(proj, 'gfx', name + '.t3s'), 'w') as fo:
        fo.write('--atlas -f rgba8888 -z auto\n')
        for fn, *_ in info:
            fo.write(fn + '\n')
    with open(os.path.join(proj, 'source', name + '_anim.h'), 'w') as fo:
        fo.write(f'// "{symbol}", frames {f0} to {f1}, generated by tools/export_anim.py\n')
        fo.write(f'#ifndef {name.upper()}_ANIM_H\n#define {name.upper()}_ANIM_H\n\n#include "anim.h"\n\n')
        parts_out = []
        starts = []
        for parts in shared(pieces, frames, same):
            starts.append(len(parts_out))
            for pi, rel, alpha in parts:
                pi = slot[pi]
                fn, scale, ox, oy, w, h = info[pi]
                # piece pixel (u, v) -> movie point: rel * ((u + ox) / scale, (v + oy) / scale)
                m = rel.multiply(cairo.Matrix()) if False else cairo.Matrix(*rel)
                pm = cairo.Matrix(1 / scale, 0, 0, 1 / scale, ox / scale, oy / scale).multiply(m)
                parts_out.append(f'{{{pi}, {pm.xx:.5f}f, {pm.yx:.5f}f, {pm.xy:.5f}f, {pm.yy:.5f}f, {pm.x0:.2f}f, {pm.y0:.2f}f, {alpha:.3f}f}}')
        starts.append(len(parts_out))
        fo.write(f'#define {name.upper()}_FRAMES {len(frames)}\n\n')
        fo.write(f'static const AnimPart {name}_parts[] = {{\n')
        for p in parts_out:
            fo.write(f'\t{p},\n')
        fo.write('};\n\n')
        fo.write(f'// first part of each frame in {name}_parts\nstatic const unsigned short {name}_frames[{name.upper()}_FRAMES + 1] = {{\n')
        for i in range(0, len(starts), 16):
            fo.write('\t' + ', '.join(str(s) for s in starts[i:i + 16]) + ',\n')
        fo.write('};\n\n#endif\n')


# tiled movies: each piece is cut into square tiles of 126 pixels (plus a border
# of 1 from the neighbours, so filtering doesn't show the seams), as sharp as the
# movie ever shows that part of the piece: a quadtree of tiles, finer only where
# the camera comes close. Tiles go 64 to a 1024x1024 sheet, compressed (ETC1A4).
TILE, CONTENT, SHEET = 128, 126, 1024
PER_SHEET = (SHEET // TILE) ** 2
QUALITY = 1.0     # texels per screen pixel wanted
MAX_DENSITY = 2.0  # texels per movie unit, at most (the bitmaps are no finer)
SCREEN = (0, 0, 400, 240)
HIRES = None
FINE = 2


def filtered(rec, fx):
    """A piece's recording drawn through the filters of its symbols (fx, the
    innermost first): rasterized MAX_DENSITY texels a unit, filtered, drawn back"""
    b = bounds(rec)
    if b is None:
        return rec
    import scipy.ndimage as nd
    D = MAX_DENSITY
    pad = 4 + sum(max(float(f.get('blurX', 5)), float(f.get('blurY', 5))) for f in fx if 'Adjust' not in f.tag and 'ColorFx' not in f.tag)
    x0, y0 = math.floor((b[0] - pad) * D), math.floor((b[1] - pad) * D)
    x1, y1 = math.ceil((b[2] + pad) * D), math.ceil((b[3] + pad) * D)
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, x1 - x0, y1 - y0)
    c = cairo.Context(surf)
    c.translate(-x0, -y0); c.scale(D, D)
    c.set_source_surface(rec, 0, 0); c.paint()
    surf.flush()
    for f in fx:
        t = f.tag.replace(NS, '')
        if t == 'AdjustColorFilter':
            X.adjust_pixels(cairo.SurfacePattern(surf), f)
            continue
        w, h, st = surf.get_width(), surf.get_height(), surf.get_stride()
        a = np.ndarray((h, st // 4, 4), dtype=np.uint8, buffer=surf.get_data())[:, :w]
        p = a.astype(np.float32) / 255  # BGRA, premultiplied
        if t == 'ColorFx':
            A = p[..., 3]
            for i, ch in ((2, 'r'), (1, 'g'), (0, 'b')):
                p[..., i] = np.clip(p[..., i] * float(f.get(ch + 'M')) + float(f.get(ch + 'O')) / 255 * A, 0, A)
            a[...] = np.clip(np.round(p * 255), 0, 255).astype(np.uint8)
            surf.mark_dirty()
            continue
        bx = max(1, round(float(f.get('blurX', 5)) * D)); by = max(1, round(float(f.get('blurY', 5)) * D))
        blur = lambda v: nd.uniform_filter(v, size=(by, bx), mode='constant')
        if t == 'BlurFilter':
            p = np.stack([blur(p[..., i]) for i in range(4)], -1)
        else:  # GlowFilter
            col = f.get('color', '#FF0000')
            rgb = np.array([int(col[5:7], 16), int(col[3:5], 16), int(col[1:3], 16)], np.float32) / 255
            ga = float(f.get('alpha', 1)); k = float(f.get('strength', 1))
            A = p[..., 3]
            if f.get('inner') == 'true':
                g = np.clip(blur(1 - A) * k, 0, 1) * A * ga
                p[..., :3] = rgb * g[..., None] + p[..., :3] * (1 - g[..., None])
            else:
                g = np.clip(blur(A) * k, 0, 1) * ga
                under = 1 - A
                p[..., :3] = p[..., :3] + rgb * (g * under)[..., None]
                p[..., 3] = A + g * under
        a[...] = np.clip(np.round(p * 255), 0, 255).astype(np.uint8)
        surf.mark_dirty()
    out = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    c = cairo.Context(out)
    c.scale(1 / D, 1 / D); c.translate(x0, y0)
    c.set_source_surface(surf, 0, 0); c.paint()
    return out


def piece_recording(x, els, fx=()):
    if fx:
        return filtered(piece_recording(x, els), fx)
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    r = X.Renderer(x, skip_entities=False)
    r.texts = True
    r.hard_bitmaps = bool(OPTS.get('flatten'))
    if els[0].tag == NS + 'DOMSymbolInstance':
        # the symbol on its own, in its own units: the part's matrix places it (its
        # colour and filters are the part's fx; its alpha is the part's)
        r.symbol(ctx, X.norm(els[0].get('libraryItemName')), int(els[0].get('firstFrame', 0)))
    else:
        r.elements(ctx, els, [])
    return rec


def bounds(rec):
    ex, ey, ew, eh = rec.ink_extents()
    if ew > 1 and ex > -100000:
        return ex, ey, ex + ew, ey + eh
    # unbounded (alpha, tints): paint it small into a big surface and look
    k, n = 1 / 8, 2048
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, n, n)
    c = cairo.Context(surf)
    c.translate(n / 2, n / 2); c.scale(k, k)
    c.set_source_surface(rec, 0, 0); c.paint()
    buf = io.BytesIO(); surf.write_to_png(buf)
    bb = Image.open(io.BytesIO(buf.getvalue())).getbbox()
    if bb is None:
        return None
    return ((bb[0] - 1 - n / 2) / k, (bb[1] - 1 - n / 2) / k, (bb[2] + 1 - n / 2) / k, (bb[3] + 1 - n / 2) / k)


def screen_of(mats, x0, y0, x1, y1):
    """mats: (n, 6) piece unit -> movie; screen boxes of a rectangle, and whether they show"""
    K = SCREEN_SCALE
    xs, ys = [], []
    for u, v in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
        xs.append(200 + K * (mats[:, 0] * u + mats[:, 2] * v + mats[:, 4]))
        ys.append(120 + K * (mats[:, 1] * u + mats[:, 3] * v + mats[:, 5]))
    xs, ys = np.array(xs), np.array(ys)
    return (xs.max(0) > SCREEN[0]) & (xs.min(0) < SCREEN[2]) & (ys.max(0) > SCREEN[1]) & (ys.min(0) < SCREEN[3])



def _render_rec(rec, scale):
    b = bounds(rec)
    if b is None:
        return Image.new('RGBA', (1, 1)), 0, 0
    x0, y0, x1, y1 = (math.floor(b[0] * scale) - 1, math.floor(b[1] * scale) - 1, math.ceil(b[2] * scale) + 1, math.ceil(b[3] * scale) + 1)
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, x1 - x0, y1 - y0)
    c = cairo.Context(surf)
    c.translate(-x0, -y0); c.scale(scale, scale)
    c.set_source_surface(rec, 0, 0); c.paint()
    buf = io.BytesIO(); surf.write_to_png(buf)
    return Image.open(io.BytesIO(buf.getvalue())).convert('RGBA'), x0, y0


def render_piece(x, els, scale, fx=()):
    return _render_rec(piece_recording(x, els, fx), scale)


def render_symbol(x, sym, frame, scale):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    r = X.Renderer(x, skip_entities=False)
    r.texts = True
    r.symbol(cairo.Context(rec), sym, frame)
    return _render_rec(rec, scale)

def render_tile(rec, nx, ny, L, fine=1):
    """The square (nx, ny, L) of a piece in CONTENT pixels, with a border of 1"""
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, TILE * fine, TILE * fine)
    c = cairo.Context(surf)
    k = CONTENT / L * fine
    c.translate(fine, fine); c.scale(k, k); c.translate(-nx, -ny)
    c.set_source_surface(rec, 0, 0)
    c.paint()
    buf = io.BytesIO(); surf.write_to_png(buf)
    return Image.open(io.BytesIO(buf.getvalue())).convert('RGBA')


def write_hires(folder, images):
    side = TILE * FINE
    d = os.path.join(HIRES, folder)
    os.makedirs(d, exist_ok=True)
    for k in range((len(images) + PER_SHEET - 1) // PER_SHEET):
        sheet = Image.new('RGBA', (SHEET * FINE, SHEET * FINE), (0, 0, 0, 0))
        for j, im in enumerate(images[k * PER_SHEET:(k + 1) * PER_SHEET]):
            sheet.paste(im, (j % (SHEET // TILE) * side, j // (SHEET // TILE) * side))
        sheet.save(os.path.join(d, f'sheet{k}.png'), compress_level=1)


def solid_black(im):
    """a tile that is all opaque black (the credits' frames)"""
    a = np.asarray(im)
    return a[..., 3].min() == 255 and a[..., :3].max() <= 4


# the films' writing in the other languages (lang.h): language -> its XFL, whose
# symbols with writing (x.retexted) have been changed by retext.py (main(), --langs)
LANG_XS = {}


def refs(x, els, names, seen=None):
    """the elements show one of the symbols named, at any depth"""
    seen = set() if seen is None else seen
    for el in els:
        for inst in el.iter(NS + 'DOMSymbolInstance'):
            n = X.norm(inst.get('libraryItemName'))
            if n in names:
                return True
            if n not in seen:
                seen.add(n)
                if refs(x, [x.symbol(n)], names, seen):
                    return True
    return False


def texts_in(x, els, keys, seen=None):
    """the elements show a text (static or dynamic) of keys, at any depth"""
    seen = set() if seen is None else seen
    for el in els:
        for t in el.iter(NS + 'DOMStaticText', NS + 'DOMDynamicText'):
            whole = ''.join(r.findtext(NS + 'characters') or '' for r in t.iter(NS + 'DOMTextRun')).replace('\r', '\n')
            if whole in keys:
                return True
        for inst in el.iter(NS + 'DOMSymbolInstance'):
            n = X.norm(inst.get('libraryItemName'))
            if n not in seen:
                seen.add(n)
                if texts_in(x, [x.symbol(n)], keys, seen):
                    return True
    return False


def export_lang_sheets(proj, name, symbol, f0, f1, skip, pieces, tiles, images, owners):
    """Each language's own sheets (gfx/<name>_<code>/sheet<k>.png, gfx/<name><k>_<code>.t3s),
    with the English film's tiles: same places, same sizes, so <name>_anim.h is the
    same for all. Only the sheets with a tile that changes are written. The English
    sheets must have been made by this same export (checked against <name>_anim.h)."""
    global shown
    src = open(os.path.join(proj, 'source', name + '_anim.h')).read()
    old = re.findall(r'\{([-\d.]+)f, ([-\d.]+)f, ([-\d.]+)f\}', src.split('_piece_tiles')[0])
    assert [(f'{a:.2f}', f'{b:.2f}', f'{c:.3f}') for a, b, c in tiles] == old, name + ': not the tiles of the English film'
    textured = [i for i, t in enumerate(tiles) if t[2] > 0]
    sheets = (len(images) + PER_SHEET - 1) // PER_SHEET
    for lang, xl in LANG_XS.items():
        shown = SHOWN + TEXTS
        lp, _ = collect(xl, symbol, f0, f1, skip)
        shown = SHOWN
        assert len(lp) == len(pieces), (name, lang, len(lp), len(pieces))
        # (a group of the film's own symbol redrawn by retext.py: its XML changed)
        moved = {pi for pi in set(owners) if refs(xl, lp[pi][3], xl.retexted) or texts_in(xl, lp[pi][3], xl.translate)
                 or [etree.tostring(e) for e in lp[pi][3]] != [etree.tostring(e) for e in pieces[pi][3]]}
        X.TRANSLATE.clear()
        X.TRANSLATE.update(xl.translate)
        recs = {}
        new = list(images)
        for n, i in enumerate(textured):
            pi = owners[n]
            if pi not in moved:
                continue
            if pi not in recs:
                recs[pi] = piece_recording(xl, lp[pi][3], lp[pi][7])
            nx, ny, L = tiles[i]
            new[n] = render_tile(recs[pi], nx, ny, L, FINE if HIRES else 1)
        if HIRES:
            write_hires(f'{name}_{lang}', new)
            X.TRANSLATE.clear()
            print(name, lang)
            continue
        d = os.path.join(proj, 'gfx', f'{name}_{lang}')
        wrote = 0
        for k in range(64):
            t3s = os.path.join(proj, 'gfx', f'{name}{k}_{lang}.t3s')
            png = os.path.join(d, f'sheet{k}.png')
            part = range(k * PER_SHEET, min((k + 1) * PER_SHEET, len(new)))
            if k < sheets and any(new[n].tobytes() != images[n].tobytes() for n in part):
                os.makedirs(d, exist_ok=True)
                sheet = Image.new('RGBA', (SHEET, SHEET), (0, 0, 0, 0))
                for j, n in enumerate(part):
                    sheet.paste(new[n], (j % (SHEET // TILE) * TILE, j // (SHEET // TILE) * TILE))
                sheet.save(png)
                with open(t3s, 'w') as fo:
                    fo.write(f'-f etc1a4 -z auto\n{name}_{lang}/sheet{k}.png\n')
                wrote += 1
            else:
                for f in (t3s, png):
                    if os.path.exists(f):
                        os.remove(f)
        X.TRANSLATE.clear()
        if os.path.isdir(d) and not os.listdir(d):
            os.rmdir(d)
        print(name, lang, len(moved), 'pieces with writing,', wrote, 'sheets of', sheets)


def export_tiled(x, proj, name, symbol, f0, f1, skip):
    global shown
    shown = SHOWN + TEXTS
    # 'holds': the tiles its hold loops need too (written by export_holds.py, to run after)
    holds = [(S, HOLD_LEN) for S in stops(script_events(x, symbol, f0, f1, skip))] if OPTS.get('holds') else ()
    pieces, frames = collect(x, symbol, f0, f1, skip, holds)
    shown = SHOWN
    # pieces that show the same thing (the same clip in several places) share tiles
    first = {}
    same = [first.setdefault((p[5], tuple(etree.tostring(e) for e in p[7])), i) for i, p in enumerate(pieces)]
    frames = shared(pieces, frames, same)
    uses = [[] for _ in pieces]
    for parts in frames:
        for pi, rel, alpha in parts:
            uses[pi].append(tuple(rel))
    del frames[f1 - f0 + 1:]
    d = os.path.join(proj, 'gfx', name)
    os.makedirs(d, exist_ok=True)
    tiles, piece_first, images, owners = [], [], [], []
    if HIRES:
        src = open(os.path.join(proj, 'source', name + '_anim.h')).read()
        old = [tuple(map(float, t)) for t in re.findall(r'\{([-\d.]+)f, ([-\d.]+)f, ([-\d.]+)f\}', src.split('_piece_tiles')[0])]
        first = list(map(int, re.search(r'_piece_tiles\[\w+ \+ 1\] = \{([^}]*)\}', src).group(1).replace(',', ' ').split()))
        assert len(first) == len(pieces) + 1 and first[-1] == len(old), name
        for pi, p in enumerate(pieces):
            rec = piece_recording(x, p[3], p[7]) if first[pi] < first[pi + 1] else None
            for nx, ny, L in old[first[pi]:first[pi + 1]]:
                tiles.append((nx, ny, L))
                if L > 0:
                    images.append(render_tile(rec, nx, ny, L, FINE)); owners.append(pi)
        if LANG_XS:
            return export_lang_sheets(proj, name, symbol, f0, f1, skip, pieces, tiles, images, owners)
        return write_hires(name, images)
    for pi, p in enumerate(pieces):
        piece_first.append(len(tiles))
        rec = piece_recording(x, p[3], p[7])
        bb = bounds(rec)
        if bb is None or not uses[pi]:
            continue
        mats = np.array(sorted(set(uses[pi])))
        dens = np.sqrt(np.abs(mats[:, 0] * mats[:, 3] - mats[:, 1] * mats[:, 2])) * SCREEN_SCALE * QUALITY
        bw, bh = bb[2] - bb[0], bb[3] - bb[1]
        L0 = CONTENT / MAX_DENSITY
        while L0 < max(bw, bh):
            L0 *= 2
        n0 = len(tiles)
        todo = [(bb[0], bb[1], L0)]
        while todo:
            nx, ny, L = todo.pop()
            if nx >= bb[2] or ny >= bb[3]:
                continue
            vis = screen_of(mats, nx, ny, min(nx + L, bb[2]), min(ny + L, bb[3]))
            if not vis.any():
                continue
            need = dens[vis].max()
            if need > CONTENT / L * 1.05 and CONTENT / L < MAX_DENSITY:
                h = L / 2
                todo += [(nx, ny, h), (nx + h, ny, h), (nx, ny + h, h), (nx + h, ny + h, h)]
                continue
            im = render_tile(rec, nx, ny, L)
            if im.getchannel('A').getextrema()[1] == 0:
                continue
            if OPTS.get('solid') and solid_black(im):
                tiles.append((nx, ny, -L))  # drawn as a black square, no texture
                continue
            tiles.append((nx, ny, L)); images.append(im); owners.append(pi)
        print(name, pi, p[0].get('name'), f'{bw:.0f}x{bh:.0f}', 'tiles', len(tiles) - n0)
    piece_first.append(len(tiles))
    if LANG_XS:
        return export_lang_sheets(proj, name, symbol, f0, f1, skip, pieces, tiles, images, owners)

    sheets = (len(images) + PER_SHEET - 1) // PER_SHEET
    # what an export with more sheets left behind
    for k in range(sheets, 64):
        for old in (os.path.join(d, f'sheet{k}.png'), os.path.join(proj, 'gfx', f'{name}{k}.t3s')):
            if os.path.exists(old):
                os.remove(old)
    for k in range(sheets):
        sheet = Image.new('RGBA', (SHEET, SHEET), (0, 0, 0, 0))
        for i, im in enumerate(images[k * PER_SHEET:(k + 1) * PER_SHEET]):
            sheet.paste(im, (i % (SHEET // TILE) * TILE, i // (SHEET // TILE) * TILE))
        sheet.save(os.path.join(d, f'sheet{k}.png'))
        with open(os.path.join(proj, 'gfx', f'{name}{k}.t3s'), 'w') as fo:
            fo.write(f'-f etc1a4 -z auto\n{name}/sheet{k}.png\n')
    print(name, len(tiles), 'tiles in', sheets, 'sheets')

    N = name.upper()
    with open(os.path.join(proj, 'source', name + '_anim.h'), 'w') as fo:
        fo.write(f'// "{symbol}", frames {f0} to {f1}, generated by tools/export_anim.py\n')
        fo.write(f'#ifndef {N}_ANIM_H\n#define {N}_ANIM_H\n\n#include "anim.h"\n' + ('#include "sfx_table.h"\n' if OPTS.get('flatten') else '') + '\n')
        fo.write(f'#define {N}_FRAMES {len(frames)}\n#define {N}_SHEETS {sheets}\n#define {N}_PIECES {len(pieces)}\n\n')
        fo.write(f'// the n-th tile with a texture is in sheet n / {PER_SHEET} (romfs:/gfx/{name}<sheet>.t3x), square n % {PER_SHEET};\n'
                 f'// it shows the piece from (x, y), size units square (a negative size: all black, no texture)\nstatic const AnimTile {name}_tiles[] = {{\n')
        for nx, ny, L in tiles:
            fo.write(f'\t{{{nx:.2f}f, {ny:.2f}f, {L:.3f}f}},\n')
        fo.write('};\n\n')
        fo.write(f'// first tile of each piece\nstatic const unsigned short {name}_piece_tiles[{N}_PIECES + 1] = {{\n')
        for i in range(0, len(piece_first), 16):
            fo.write('\t' + ', '.join(str(v) for v in piece_first[i:i + 16]) + ',\n')
        fo.write('};\n\n')
        # v1.1: the parts go to romfs:/film/<name>_parts.bin (AnimPart: u16, 2 bytes
        # of padding, 7 floats, little-endian), read when the film starts (movie.c)
        import struct
        starts = []
        n = 0
        data = []
        for parts in frames:
            starts.append(n)
            for pi, rel, alpha in parts:
                if piece_first[pi] == piece_first[pi + 1]:
                    continue
                m = rel
                vals = [float(f'{v:{p}}') for v, p in ((m.xx, '.5f'), (m.yx, '.5f'), (m.xy, '.5f'), (m.yy, '.5f'),
                                                      (m.x0, '.2f'), (m.y0, '.2f'), (alpha, '.3f'))]
                data.append(struct.pack('<H2x7f', pi, *vals))
                n += 1
        starts.append(n)
        os.makedirs(os.path.join(proj, 'romfs', 'film'), exist_ok=True)
        with open(os.path.join(proj, 'romfs', 'film', f'{name}_parts.bin'), 'wb') as fb:
            fb.write(b''.join(data))
        fo.write(f'// the parts, piece unit (u, v) -> movie point (a u + c v + tx, b u + d v + ty): romfs:/film/{name}_parts.bin\n'
                 f'// (AnimPart, little-endian), read when the film starts (movie.c)\n#define {N}_PARTS {n}\n\n')
        fo.write(f'// first part of each frame in {name}_parts\nstatic const unsigned short {name}_frames[{N}_FRAMES + 1] = {{\n')
        for i in range(0, len(starts), 16):
            fo.write('\t' + ', '.join(str(v) for v in starts[i:i + 16]) + ',\n')
        fo.write('};\n')
        if OPTS.get('flatten'):
            ev = script_events(x, symbol, f0, f1, skip)
            fo.write(f'\n// the movie\'s scripts and sounds\n#define {N}_EVENTS {len(ev)}\nstatic const AnimEvent {name}_events[] = {{\n')
            for f, t, box, a, b, text in ev:
                fo.write(f'\t{{{f}, EV_{t}, {box}, {a}, {b}, {c_string(text) if text is not None else "NULL"}}},\n')
            fo.write('\t{0xffff, EV_END, 0, 0, 0, NULL},\n};\n')
            fo.write(f'\n// pieces moved by the camera\'s quakes (the "Course", not the backgrounds)\nstatic const unsigned char {name}_piece_course[{N}_PIECES] = {{\n')
            fo.write('\t' + ', '.join(str(int(p[6])) for p in pieces) + ',\n};\n')
            if OPTS.get('dark'):
                fo.write(f'\n// the camera\'s brightness, frame by frame: black over the picture, 0-255\nstatic const unsigned char {name}_dark[{N}_FRAMES] = {{\n')
                d = [max(0, min(255, round(b[3] * 255))) if b[:3] == (0, 0, 0) else 0 for b in OPTS['dark']]
                for i in range(0, len(d), 32):
                    fo.write('\t' + ', '.join(map(str, d[i:i + 32])) + ',\n')
                fo.write('};\n')
            if OPTS.get('dark') and any(b[3] > 0 and b[:3] != (0, 0, 0) for b in OPTS['dark']):
                fo.write(f'\n// the camera\'s colour, frame by frame (a tint, or a brightness): 0xAABBGGRR over the picture\nstatic const unsigned int {name}_tint[{N}_FRAMES] = {{\n')
                d = ['0x%02X%02X%02X%02X' % (max(0, min(255, round(b[3] * 255))), round(b[2]), round(b[1]), round(b[0])) for b in OPTS['dark']]
                for i in range(0, len(d), 8):
                    fo.write('\t' + ', '.join(d[i:i + 8]) + ',\n')
                fo.write('};\n')
        if OPTS.get('ray'):
            # a hidden clip the game draws itself (movie.c), after the part of the
            # piece of its layer's other content: its place in that piece's units
            layer, clip = OPTS['ray']
            pis = sorted({same[i] for i, p in enumerate(pieces) if p[0].get('name') == layer and p[3][0].tag == NS + 'DOMGroup'})
            els = [e for L in x.symbol(symbol).iter(NS + 'DOMLayer') if L.get('name') == layer
                   for e in L.iter(NS + 'DOMSymbolInstance') if clip in (e.get('libraryItemName') or '')]
            assert len(pis) == 1 and len(els) == 1, (pis, len(els))
            m = X.matrix_of(els[0])
            assert abs(m.yx) < 1e-6 and abs(m.xy) < 1e-6
            fo.write(f'\n// "{clip}" (layer {layer}), drawn by the game after piece {pis[0]}: piece, xscale, yscale, x, y\n'
                     f'static const float {name}_ray[5] = {{{pis[0]}, {m.xx:.5f}f, {m.yy:.5f}f, {m.x0:.2f}f, {m.y0:.2f}f}};\n')
        fo.write('\n#endif\n')


# the writing of the films, for --langs (retext.py): film -> [(symbol, font,
# {frame: [english, ...]}, options)]; an English text of several lines is one
# segment a line, its translation (tools/lang/pictures.json) has as many lines
FILM_TEXT = {
    'disclaimer': [('Preloader (after) Disclaimers Text', 'arial', {0: [
        'This game uses graphics, characters,\nand audio that are subject to copyright\nby Nintendo Company Ltd, HAL Lab,\n'
        'and Sora Ltd.  However, this game is not\npublished, nor endorsed by them.',
        'Super Mario 63 is a non-profit fangame\nbased off of various games published\nby Nintendo under the Mario franchise.']},
        {'maxw': 370})],
    # the credits' cards (one group a card on its "Credit Text" layer, a copy at each
    # of its keyframes): their lines, names kept; the card of Mario Party Advance /
    # Sega / Namco is left as it is (its lines mix two sizes)
    'creditstext': [('Cinema End', 'arial', {
        29: ['Super Mario 63 Credits'], 54: ['Super Mario 63 Credits'], 306: ['Super Mario 63 Credits'], 342: ['Super Mario 63 Credits'],
        343: ['Developer - Runouw'], 370: ['Developer - Runouw'], 665: ['Developer - Runouw'], 694: ['Developer - Runouw'],
        695: ["Rips from Super Mario World 2:\nYoshi's Island:\nShy-Guy - A.J. Nitro\nGrass and Jungle -  anthonycv\nGoonies and Skelegoonies -  Cheeseman\nVegetation -  EdpR"], 1000: ["Rips from Super Mario World 2:\nYoshi's Island:\nShy-Guy - A.J. Nitro\nGrass and Jungle -  anthonycv\nGoonies and Skelegoonies -  Cheeseman\nVegetation -  EdpR"], 1029: ["Rips from Super Mario World 2:\nYoshi's Island:\nShy-Guy - A.J. Nitro\nGrass and Jungle -  anthonycv\nGoonies and Skelegoonies -  Cheeseman\nVegetation -  EdpR"],
        1030: ["Rips from Super Mario World 2:\nYoshi's Island (cont.):\nBullet Bills - Raccoon Sam\nKamek - Sonik\nVarious Stuff - Tonberry 2k\nVarious Rocks -  Touch Fuzzy Get Dizzy\nSnow and Cave - YI Fanatic"], 1056: ["Rips from Super Mario World 2:\nYoshi's Island (cont.):\nBullet Bills - Raccoon Sam\nKamek - Sonik\nVarious Stuff - Tonberry 2k\nVarious Rocks -  Touch Fuzzy Get Dizzy\nSnow and Cave - YI Fanatic"], 1313: ["Rips from Super Mario World 2:\nYoshi's Island (cont.):\nBullet Bills - Raccoon Sam\nKamek - Sonik\nVarious Stuff - Tonberry 2k\nVarious Rocks -  Touch Fuzzy Get Dizzy\nSnow and Cave - YI Fanatic"], 1338: ["Rips from Super Mario World 2:\nYoshi's Island (cont.):\nBullet Bills - Raccoon Sam\nKamek - Sonik\nVarious Stuff - Tonberry 2k\nVarious Rocks -  Touch Fuzzy Get Dizzy\nSnow and Cave - YI Fanatic"],
        1339: ['Rips from Super Princess Peach:\nPrincess Peach - Jackster\nBowser, King Boo, Toads, Enemies - Ragey'], 1366: ['Rips from Super Princess Peach:\nPrincess Peach - Jackster\nBowser, King Boo, Toads, Enemies - Ragey'], 1460: ['Rips from Super Princess Peach:\nPrincess Peach - Jackster\nBowser, King Boo, Toads, Enemies - Ragey'], 1481: ['Rips from Super Princess Peach:\nPrincess Peach - Jackster\nBowser, King Boo, Toads, Enemies - Ragey'],
        1654: ['Rips and Edits from Mario & Luigi\nSuperstar Saga\nMario and Lugi - Bacon, Rogulgot, A.J. Nitro'], 1684: ['Rips and Edits from Mario & Luigi\nSuperstar Saga\nMario and Lugi - Bacon, Rogulgot, A.J. Nitro'], 1917: ['Rips and Edits from Mario & Luigi\nSuperstar Saga\nMario and Lugi - Bacon, Rogulgot, A.J. Nitro'], 1943: ['Rips and Edits from Mario & Luigi\nSuperstar Saga\nMario and Lugi - Bacon, Rogulgot, A.J. Nitro'],
        2257: ['Custom Graphics\nBullies - Anthiflo\nVarious Items - ZinDinTimeYUM\nFludd - Flare'], 2284: ['Custom Graphics\nBullies - Anthiflo\nVarious Items - ZinDinTimeYUM\nFludd - Flare'], 2473: ['Custom Graphics\nBullies - Anthiflo\nVarious Items - ZinDinTimeYUM\nFludd - Flare'], 2496: ['Custom Graphics\nBullies - Anthiflo\nVarious Items - ZinDinTimeYUM\nFludd - Flare'],
        2497: ["Songs Ripped from Super Mario 64:\nIntroduction, Bob-Omb Battlefield, Snowman's Land, Hazy\nMaze Cave, Koopa's Theme, Invisibility Cap, Metal Cap,\nClassic Boss Encounter, Credits Theme"], 2521: ["Songs Ripped from Super Mario 64:\nIntroduction, Bob-Omb Battlefield, Snowman's Land, Hazy\nMaze Cave, Koopa's Theme, Invisibility Cap, Metal Cap,\nClassic Boss Encounter, Credits Theme"], 2615: ["Songs Ripped from Super Mario 64:\nIntroduction, Bob-Omb Battlefield, Snowman's Land, Hazy\nMaze Cave, Koopa's Theme, Invisibility Cap, Metal Cap,\nClassic Boss Encounter, Credits Theme"], 2638: ["Songs Ripped from Super Mario 64:\nIntroduction, Bob-Omb Battlefield, Snowman's Land, Hazy\nMaze Cave, Koopa's Theme, Invisibility Cap, Metal Cap,\nClassic Boss Encounter, Credits Theme"],
        2639: ['Ripped\nfrom Super\nSmash\nBros.\nSeries:\nRainbow Ride\nMushroom\nKingdom\nTerror Theme'], 2660: ['Ripped\nfrom Super\nSmash\nBros.\nSeries:\nRainbow Ride\nMushroom\nKingdom\nTerror Theme'], 2854: ['Ripped\nfrom Super\nSmash\nBros.\nSeries:\nRainbow Ride\nMushroom\nKingdom\nTerror Theme'], 2878: ['Ripped\nfrom Super\nSmash\nBros.\nSeries:\nRainbow Ride\nMushroom\nKingdom\nTerror Theme'],
        2879: ["Songs Ripped from Super Mario Galaxy:\nSecret Course Theme #2, Boo's Mansion, Lethal Lava Land,\nBowser's Trap, Boss Encounter, Floater Land, Bowser\nBattle, Escape from Bowser's Castle"], 2903: ["Songs Ripped from Super Mario Galaxy:\nSecret Course Theme #2, Boo's Mansion, Lethal Lava Land,\nBowser's Trap, Boss Encounter, Floater Land, Bowser\nBattle, Escape from Bowser's Castle"], 3053: ["Songs Ripped from Super Mario Galaxy:\nSecret Course Theme #2, Boo's Mansion, Lethal Lava Land,\nBowser's Trap, Boss Encounter, Floater Land, Bowser\nBattle, Escape from Bowser's Castle"], 3078: ["Songs Ripped from Super Mario Galaxy:\nSecret Course Theme #2, Boo's Mansion, Lethal Lava Land,\nBowser's Trap, Boss Encounter, Floater Land, Bowser\nBattle, Escape from Bowser's Castle"],
        3079: ['Title Screen Remix -\nmariomusicmaker1'], 3105: ['Title Screen Remix -\nmariomusicmaker1'], 3306: ['Title Screen Remix -\nmariomusicmaker1'], 3329: ['Title Screen Remix -\nmariomusicmaker1'],
        3330: ['File Select Remix -\nHouseMasta'], 3353: ['File Select Remix -\nHouseMasta'], 3455: ['File Select Remix -\nHouseMasta'], 3476: ['File Select Remix -\nHouseMasta'],
        3477: ['Secret Course Theme #1\nm477zorz'], 3500: ['Secret Course Theme #1\nm477zorz'], 3616: ['Secret Course Theme #1\nm477zorz'], 3638: ['Secret Course Theme #1\nm477zorz'],
        3639: ["Bowser's Trap/Castle Remix:\nParagonX9"], 3664: ["Bowser's Trap/Castle Remix:\nParagonX9"], 3764: ["Bowser's Trap/Castle Remix:\nParagonX9"], 3785: ["Bowser's Trap/Castle Remix:\nParagonX9"],
        3786: ['Made in Flash Professional 8\nby Runouw'], 3808: ['Made in Flash Professional 8\nby Runouw'], 3938: ['Made in Flash Professional 8\nby Runouw'], 3960: ['Made in Flash Professional 8\nby Runouw'],
    }, {'only': (7, 0), 'maxw': 'widest'}), ('Cinema End', ['arial', 'italic', 'arial', 'arial'], {
        3961: ['Special thanks to Nintendo (and with small\nmentions to HAL Lab, Sora Ltd, SEGA, and\nNamco), without them, this Fan-Game\nwould not be possible.'], 3989: ['Special thanks to Nintendo (and with small\nmentions to HAL Lab, Sora Ltd, SEGA, and\nNamco), without them, this Fan-Game\nwould not be possible.'], 4112: ['Special thanks to Nintendo (and with small\nmentions to HAL Lab, Sora Ltd, SEGA, and\nNamco), without them, this Fan-Game\nwould not be possible.'], 4140: ['Special thanks to Nintendo (and with small\nmentions to HAL Lab, Sora Ltd, SEGA, and\nNamco), without them, this Fan-Game\nwould not be possible.'],
    }, {'only': (7, 0), 'maxw': 'widest'})],
}
# the films' texts (static and dynamic: xflrender.TRANSLATE), translated whole
FILM_STATIC = {
    'intro': ['Mushroom Kingdom', 'Toad:   Mario should be arriving any minute now for his Surprise Party!'],
    'credits4': ['The End'],
    'creditstext': ['Rips from Super Mario 64:\n\nVarious Textures - Raccoon Sam\n\nSound Effects - The Trasher'],
}
# languages whose sheets of a film are kept as they are (made by hand)
FILM_KEEP = {'creditstext': ['es']}  # López Tutoriales's
LANGS = ['fr', 'es', 'it', 'de']  # lang.h's order, English left out


def load_lang(xfl, lang, film):
    """the XFL with the film's writing in that language; x.retexted: the symbols changed"""
    import json
    import retext as R
    words = {r['en']: r.get(lang) for r in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                                     'lang', 'pictures.json'), encoding='utf-8'))}
    x = X.XFL(xfl)
    x.retexted = set()
    # a short text (one line) keeps the English one's width at most: letters made smaller
    # (a list: run by run, [text, bold, size factor])
    x.translate = {en: [tuple(r) for r in words[en]] if isinstance(words[en], list) else
                   (words[en], min(1, R.static_width(en) / R.static_width(words[en])) if len(en) < 30 else 1)
                   for en in FILM_STATIC.get(film, []) if words.get(en) and words[en] != en}
    for sym, fname, frames, opt in FILM_TEXT.get(film, []):
        n = X.norm(sym)
        fr = {}
        for f, ens in frames.items():
            pairs = []
            for en in ens:
                tr = words.get(en) or en
                a, b = en.split('\n'), tr.split('\n')
                if len(a) != len(b):
                    raise ValueError(f'{lang}: {len(b)} lines for {len(a)}: {en!r}')
                pairs += list(zip(a, b))
            if any(a != b for a, b in pairs):
                fr[f] = pairs
        if fr:
            R.retext(x, n, fr, fname, **opt)
            x.retexted.add(n)
    return x


def main():
    global HIRES
    args = sys.argv[1:]
    if '--hires' in args:
        from export_hires import SmoothXFL
        i = args.index('--hires')
        HIRES = args[i + 1]
        del args[i:i + 2]
        X.XFL = SmoothXFL
    langs = '--langs' in args
    if langs:
        args.remove('--langs')
    if '--matisse' in args:
        import retext as R
        i = args.index('--matisse')
        R.FONTS['matisse'] = args[i + 1]
        del args[i:i + 2]
    x = X.XFL(args[0])
    proj = args[1]
    only = args[2:]
    for a in ANIMS:
        if (not only or a[0] in only) and (not HIRES or len(a) > 6 and a[6]):
            if langs:
                if a[0] not in FILM_TEXT and a[0] not in FILM_STATIC:
                    continue
                LANG_XS.clear()
                LANG_XS.update({lang: load_lang(args[0], lang, a[0]) for lang in LANGS if lang not in FILM_KEEP.get(a[0], ())})
            export(x, proj, *a)


if __name__ == '__main__':
    main()
