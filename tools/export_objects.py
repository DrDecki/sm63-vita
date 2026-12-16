"""Renders the sprites of the room objects from the XFL project into a tex3ds atlas.

usage: export_objects.py <xfl_dir> <project_dir>

Each animation frame is rendered with the object's origin at (0, 0), cropped and
deduplicated, like export_sprites.py does for Mario. Frame tables go to
source/object_sprites.h.
"""
import sys, os, io, hashlib, math, copy
import cairo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

ITEMS = 'Course Items-PL/In-course Items/Collectables/'
COIN = ITEMS + 'Coin: Yellow Folder/'
RED = ITEMS + 'Coin: Red Folder/'
STAR = ITEMS + 'Coin: Star Folder/'
LIGHT = 'Effects/Light Effects Folder/Shine Light Effect'
GOOMBA = 'Enemies/Normal/G-Z/Goomba/'
BOMB = 'Enemies/Normal/A-F/Bob-Omb/'
SIGN = 'Course Items-PL/Decoration/Signs & Fences/Coded Sign/'
PICTURES = SIGN + 'Message Picture - Pictures'
BOX = 'Course Items-PL/In-course Items/Other/Breakable Box/'
BOX_FX = BOX + 'Breakable Box Explosions'
BOX_EXPLODE = BOX + 'Breakable Orange Box Explode'
SMOKE = 'Effects/Other/Smoke Clip'
BOTTLE = ITEMS + 'Water Bottle/'
PL = 'Course Items-PL/Various Platforms/'
GOONIE = 'Enemies/Normal/G-Z/Goonie/'
CANNON = 'Course Items-PL/In-course Items/Transportation/Cannon/'
BLUE = ITEMS + 'Coin: Blue Folder/'
SHINE = ITEMS + 'Starry Stuff/Shine Sprite Clip'
SILVER = ITEMS + 'Starry Stuff/Silver Stars/Silver Star Clip'
KOOPA = 'Enemies/Normal/G-Z/Koopa/'
SHYGUY = 'Enemies/Normal/G-Z/Shy-Guy/'
BUTTERFLY = 'Enemies/Normal/A-F/Butterflies/YI Butterfly Animation'
CHEEP = 'Enemies/Normal/A-F/Cheep Cheeps/'
CS = 'Course Clips/C - Castle/C-S Stuff/'
# frames 1 to 6 of "Butterfly Code": multipliers r, g, b, alpha, then offsets r, g, b
BUTTERFLY_COLORS = [(0.5, 0.8984375, 1, 1, 30, 30, 0), (0.8984375, 1, 0.5, 1, 30, 30, 0),
                    (1, 0.69921875, 0.69921875, 1, 50, 0, 0), (1, 0.69921875, 1, 1, 50, 0, 50),
                    (0.5, 1, 0.5, 1, 0, 20, 0), (1, 1, 1, 1, 15, 15, 0)]
# the invisible clips platforms attach to Platforms (solid) or BPlatforms (semi):
# name, symbol, frame
SAND = 'Course Items-PL/Blocks, Tiles & Other Textures/Other Tiles/Sand'
PL_MASKS = [
    ('tipping_log', PL + 'Coded Wooden PL/TippingLog PL', 0),
    ('green_pl', PL + 'Common Coded PL/Green PL/Moving Green Code', 0),
    ('rot_block', PL + 'Common Coded PL/Rotating Block Plat Code', 0),
    ('falling_log', PL + 'Coded Wooden PL/Falling Log Code (PL)', 0),
    ('flipping_pl', PL + 'Coded Wooden PL/FlippingPLGround', 0),
    ('goonie', GOONIE + 'Goonie PL', 0),
    ('king_ground', 'Enemies/Bosses/King Bomb-omb/King Bomb-omb Ground', 0),
]
# drawn on their own, as they animate by themselves
BOMB_PARTS = ('Winder Clip', 'Fuse Clip')

# name, symbol, frames, scale. Tweens, tints and rotations are done in code.
ANIMS = [
    # the spinning "clip" inside the coin, which plays all the time
    ('coin_spin', COIN + 'Gold Coin Animation', None, 1),
    # the sparkles after the coin is touched (frames 4 to 17, then "end" is empty);
    # the coin fading out over frames 4-7 is an alpha tween, done in code
    ('coin_sparkle', (COIN + 'Gold Coin Code', ('Layer 3',)), range(3, 17), 1),
    ('red_spin', RED + 'Red Coin Animation', None, 1),
    # red sparkles from frame 4 to 45 of the Red Coin Code, one image every 3 frames
    ('red_sparkle', (RED + 'Red Coin Code', ('Layer 3',)), range(3, 45, 3), 1),
    # the light behind red coins (scaled to 40%) and star coins
    ('light_small', LIGHT, [0], 0.4),
    ('light', LIGHT, [0], 1),
    ('star_coin', STAR + 'Star Coin GFX', [0], 1),
    # the Star Coin bitmap at 75%, on the HUD and while the coin flies off
    ('star_coin_small', STAR + 'Star Coin GFX', [0], 0.75),
    # frame 2 of the Star Coin Code: the faded blue copy left once it's collected
    # (multipliers r, g, b, alpha, then offsets r, g, b)
    ('star_coin_ghost', ('color', STAR + 'Star Coin GFX', (0, 0.3984375, 1, 0.5, 50, 50, 100)), [0], 1),
    # what's left of a Shine Sprite that hasn't appeared yet
    ('shine_invis', 'Menu/Stars/Invis Star Clip', [0], 1),
    ('shine', 'Menu/Shine Sprite Clip (Glow)', [0], 1),
    # Goomba: the clips shown by "Goomba Frames" (placed at 0, -8 in the Goomba)
    ('goomba_idle', GOOMBA + 'Goomba Frames', [0], 1),
    ('goomba_jump', GOOMBA + 'Goomba Jump', range(4), 1),
    ('goomba_walk', GOOMBA + 'Goomba Walking', range(8), 1),
    ('goomba_walk_left', GOOMBA + 'Goomba Walking left', range(8), 1),
    ('goomba_squish', GOOMBA + 'Goomba Squished', range(13), 1),
    ('goomba_tumble', GOOMBA + 'Goomba Tumble', range(2), 1),
    # the HP meter ("HP Clip"): one bitmap per HP, and POWER above it, lit up
    # with every coin towards the next HP ("Power Clip")
    ('hp', ['@Char/HUD CLIPS (& BITS)/HP %d' % i for i in range(9)], range(9), 1),
    ('power', 'Char/HUD CLIPS (& BITS)/Power Clip', range(6), 1),
    # Bob-omb: the walk without the winder and the fuse, which are drawn on top
    ('bomb_walk', ('skip', BOMB + 'Bomb omb Walking', BOMB_PARTS), range(30), 1),
    ('bomb_winder', BOMB + 'YI Styled Bomb-omb Winder Clip', range(20), 1),
    ('bomb_fuse', BOMB + 'YI Styled Bomb omb Fuse Clip', range(9), 1),
    ('bomb_tumble', BOMB + 'Bomb omb tumbling', [0], 1),
    ('bomb_explode', BOMB + 'Bomb omb Explosion', range(13), 1),
    ('bomb_explode_air', BOMB + 'Bobomb Explode Air', range(15), 1),
    # signs: the post without its "Z" and invisible box, the writing on it, the "Z"
    ('sign', ('skip', SIGN + 'Coded Sign', ('Coded Sign Z', 'Blank Movieclip', 'Sign Image Clip')), [0], 1),
    ('sign_text', SIGN + 'Sign Image Clip', [0], 1),
    ('sign_z', 'Coded Sign Z', range(49), 0.75),
    # pictures some signs show instead of text, and their small copy on the sign
    ('picture_1m', PICTURES, [1], 0.8),
    ('picture_breakbox', PICTURES, [38], 0.8),
    ('picture_1m_mini', PICTURES, [1], 25 / 302),
    ('picture_breakbox_mini', PICTURES, [38], 25 / 304),
    # the message box ("Message Pop-up Clip"), fully open
    ('message_box', 'Menu/Pause Menu/Message Pop-up Clip', [5], 0.8),
    # breakable box: the box itself (frame 2 of the "Generic Box" part of the
    # explosions clip), the pieces it breaks into, one image per layer of the
    # "Explode" clip (moved by box_piece_at[]), and the smoke puffs, which fade by code
    ('box', ('skip', BOX_FX, ('Smoke Clip',)), [2], 1),
    ('box_piece', ('pieces', BOX_EXPLODE), None, 1),
    ('box_smoke', SMOKE, range(5), 1),
    # water bottle: the bottle without its bubbles, a bubble (rising, then
    # popping), and the splash once it's collected (frames 3-16, with its clips playing)
    ('bottle', ('skip', BOTTLE + 'Small Water Bottle Clip', ('Water Bottle Bubble',)), [0], 1),
    ('bottle_bubble', BOTTLE + 'Water Bottle Bubble', [0, 21, 24, 27, 30, 33], 1),
    ('bottle_splash', ('play', BOTTLE + 'Small Water Bottle Clip'), range(3, 17), 1),
    # nozzle boxes: the hover one breaking (frames 0-10) and the nozzle it lets
    # out; the Rocket and Turbo boxes are the same, and shown at 50% until
    # Bowser's first key ("gone", frame 11)
    ('nozzle_box', 'Char/Fludd CLIPS/Squirt Nozzle Box Clip', range(11), 1),
    ('hover_nozzle', 'Char/Fludd CLIPS/Hover Nozzle Clip', [0], 1),
    ('turbo_box', 'Char/Fludd CLIPS/Turbo Nozzle Box Clip', [11], 1),
    ('turbo_box_open', 'Char/Fludd CLIPS/Turbo Nozzle Box Clip', range(11), 1),
    ('turbo_nozzle', 'Char/Fludd CLIPS/Turbo Nozzle Clip', [0], 1),
    ('rocket_box', 'Char/Fludd CLIPS/Rocket Nozzle Box Clip', range(11), 1),
    ('rocket_nozzle', 'Char/Fludd CLIPS/Rocket Nozzle Clip', [0], 1),
    ('rocket_box_gone', 'Char/Fludd CLIPS/Rocket Nozzle Box Clip', [11], 1),
    # platforms: what's drawn (their invisible collision clips are in platform_masks.h)
    ('tipping_log', PL + 'Coded Wooden PL/Tipping Log', range(4), 1),
    ('green_pl', PL + 'Common Coded PL/Green PL/Green PL Clip', range(3), 1),
    ('path_dot', PL + 'Common Coded PL/Green PL/Path dot', [0], 1),
    ('pl_arm', PL + 'Common Coded PL/Green PL/Green Circle PL Arm', [0], 1),
    # the Rotating Block Plat frames the rooms use (gotoAndStop(blocktype)), in platforms.c's order
    ('rot_block', PL + 'Common Coded PL/Rotating Block Plat', [0, 1, 7, 20, 4, 23, 24, 25, 11, 15, 16, 2, 6, 17, 29, 5, 21, 26, 27, 3, 8, 9, 10, 18, 22], 1),
    # pl.gotoAndStop(scale) of the Flipping PL
    ('flipping_pl', PL + 'Coded Wooden PL/Flipping PL PLatform', [0, 1], 1),
    # the sand bitmap M1-2's "Sand Clip" (100%) and "Sand Clip 2" (150%) are filled with
    ('sand', '@' + SAND, [0], 1),
    ('sand_big', '@' + SAND, [0], 1.5),
    ('falling_log', PL + 'Coded Wooden PL/Falling Log Code (graphics)', [0], 1),
    # Goonies: flying, diving (drawn 8 lower), with Mario riding
    ('goonie_fly', GOONIE + 'Goonie Flying', range(18), 1),
    ('goonie_dive', GOONIE + 'Goonie Diving', range(4), 1),
    ('goonie_ride', GOONIE + 'Goonie Flying (Riding)', range(9), 1),
    # Koopa ("Koopa Frames", at 0, -14): walking, turning around, flying, its shell spinning
    ('koopa_walk', KOOPA + 'Koopa Walk Animation', None, 1),
    ('koopa_turn', KOOPA + 'Koopa Turn Around', None, 1),
    ('koopa_fly', KOOPA + 'Flying Koopa Animation', None, 1),
    ('koopa_shell', KOOPA + 'Shell Spin', None, 1),
    # Shy Guy ("Shy Guy Clip", at 0, -10)
    ('shyguy_idle', SHYGUY + 'Shy Guy Idle', None, 1),
    ('shyguy_walk', SHYGUY + 'Shy Guy Walking', None, 1),
    ('shyguy_jump', SHYGUY + 'Shy Guy Jump', None, 1),
    ('shyguy_tumble', SHYGUY + 'Shy Guy Tumbling', None, 1),
    ('shyguy_fly', SHYGUY + 'ShyGuy Flying', None, 1),
    ('shyguy_squish', SHYGUY + 'Shy Guy Squish', None, 1),
    # butterflies: the six colors of "Butterfly Code", each with the whole flapping
    ] + [('butterfly%d' % i, ('color', BUTTERFLY, ct), range(18), 1) for i, ct in enumerate(BUTTERFLY_COLORS)] + [
    # blue coins, like the gold ones
    ('blue_spin', BLUE + 'Blue Coin Clip', None, 1),
    ('blue_sparkle', (BLUE + 'Blue Coin Code', ('Layer 3',)), range(3, 17), 1),
    # Shine Sprite: one collected before (its frame 2), without the light
    ('shine_blue', ('skip', SHINE, ('Shine Light Effect', 'Blank Movieclip')), [1], 1),
    # Mario getting a Shine ("Mario (None) Star", origin at his feet): falling,
    # landing with it, holding it up (the lights and the glow are drawn by code)
    ('star_mario', ('skip', 'Char/Mario CLIPS/Mario (None) Star', ('Shine Light Effect', 'Glow')), [0, 1, 2], 1),
    # silver stars: the star, and it flying up once collected (frames 4 to 48, light apart)
    ('silver_star', ('skip', SILVER, ('Shine Light Effect', 'Blank Movieclip')), [0], 1),
    ('silver_collect', ('playskip', SILVER, ('Shine Light Effect', 'Blank Movieclip')), range(3, 48), 1),
    # the heart that gives back HP when Mario runs into it; it's squeezed by code
    ('heart', 'Heart Clip GFX', [0], 1),
    # the cannon: its barrel (turned by code), the "?" cap at its foot, the platform around it in 1-1
    ('cannon_barrel', CANNON + 'Cannon Clip', [0], 1),
    ('cannon_cap', CANNON + 'Cannon Question Mark', [0], 1),
    ('cannon_pl', CANNON + 'Cannon Platform', [0], 1),
    # HUD icon, a plain bitmap
    ('hud_shine', '@' + ITEMS + 'Starry Stuff/Shine Sprite', [0], 1),
    # Cheep Cheep: the clips of "Cheep Cheep Clip" (swim, chase, turn, jump,
    # spin at -2, 2 and gone at 2, -2, with its sparkles playing)
    ('cheep_swim', CHEEP + 'Cheep Cheep Swim Animation', None, 1),
    ('cheep_chase', CHEEP + 'Cheep Cheep Chase', None, 1),
    ('cheep_turn', CHEEP + 'Cheep Cheep Turn', None, 1),
    ('cheep_jump', CHEEP + 'Cheep Cheep Jump', None, 1),
    ('cheep_tumble', CHEEP + 'Cheep Chep Tumble', [0], 1),
    ('cheep_gone', ('play', CHEEP + 'Cheep Cheep Disapear'), range(8), 1),
    # the Shine Sprite Orb of room C-4 without its lights (they turn, see orb.c),
    # the Shine inside it, and the first Shine flying from Mario to it
    ('orb', ('skip', CS + 'C-S Shine Orb', ('Shine Light Effect',)), [0], 1),
    ('orb_star', CS + 'C-S Star', [0], 1),
    ('shine_fly', 'Cinema 2 Scene 5 Mario Shine Sprite Fade', [0], 1),
]


def only_layers(x, name, keep):
    """Copy of a symbol with some of its layers"""
    new = name + ' / ' + ','.join(keep)
    if new not in x.cache:
        root = copy.deepcopy(x.symbol(name))
        layers = root.find(X.NS + 'timeline/' + X.NS + 'DOMTimeline/' + X.NS + 'layers')
        for layer in list(layers):
            if layer.get('name') not in keep:
                layers.remove(layer)
        x.cache[new] = root
        x.symbols[new] = x.symbols[name]
    return new


def recolor(png, ct):
    """Applies a Flash color transform to a rendered PNG"""
    from PIL import Image
    rm, gm, bm, am, ro, go, bo = ct
    im = Image.open(io.BytesIO(png)).convert('RGBA')
    raw = im.tobytes()
    px = bytearray(len(raw))
    for i in range(0, len(raw), 4):
        r, g, b, a = raw[i:i + 4]
        if a:
            px[i:i + 4] = (min(255, round(r * rm + ro)), min(255, round(g * gm + go)),
                           min(255, round(b * bm + bo)), round(a * am))
    im = Image.frombytes('RGBA', im.size, bytes(px))
    out = io.BytesIO()
    im.save(out, 'PNG')
    return out.getvalue()


def render(x, name, frame, scale=1, skip=(), play=False, offset=0, texts=False, filters=False, layout=False):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.scale(scale, scale)
    if name.startswith('@'):
        # a bitmap, drawn from its top-left corner
        ctx.set_source_surface(x.image(name[1:]), 0, 0)
        ctx.get_source().set_filter(cairo.FILTER_NEAREST)
        ctx.paint()
    else:
        r = X.Renderer(x, skip_entities=False, nearest=scale == 1, skip_names=skip, play_clips=play)
        r.clip_offset = offset
        r.texts = texts
        r.flash_filters = filters
        r.text_layout = layout
        r.symbol(ctx, name, frame)
    ex, ey, ew, eh = rec.ink_extents()
    if ew < 0 or ex < -10000:
        # cairo reports unbounded extents for some groups (alpha and tints):
        # paint into a large surface and measure what was drawn
        big = cairo.ImageSurface(cairo.FORMAT_ARGB32, 1024, 1024)
        c = cairo.Context(big)
        c.set_source_surface(rec, 512, 512)
        c.paint()
        from PIL import Image
        bbox = Image.frombuffer('RGBA', (1024, 1024), bytes(big.get_data()), 'raw', 'BGRA', 0, 1).getbbox()
        ex, ey, ew, eh = (bbox[0] - 512, bbox[1] - 512, bbox[2] - bbox[0], bbox[3] - bbox[1]) if bbox else (0, 0, 0, 0)
    if ew <= 0:
        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, 1, 1)
        x0 = y0 = 0
    else:
        x0, y0 = math.floor(ex), math.floor(ey)
        w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0
        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
        c2 = cairo.Context(surf)
        c2.set_source_surface(rec, -x0, -y0)
        c2.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    return buf.getvalue(), x0, y0, surf.get_width(), surf.get_height()


def piece_layers(x, symbol):
    """Layers of a clip that hold one tweened group each (the pieces of a broken box)"""
    out = []
    for layer in x.symbol(symbol).iter(X.NS + 'DOMLayer'):
        if layer.find('.//' + X.NS + 'DOMShape') is not None:
            out.append(layer.get('name'))
    return out


def piece_matrices(x, symbol, layer_name, frames):
    """Per frame, the matrix from the piece's image (drawn at frame 0) to where it is,
    or None where the layer is empty"""
    layer = [l for l in x.symbol(symbol).iter(X.NS + 'DOMLayer') if l.get('name') == layer_name][0]
    kfs = list(layer.find(X.NS + 'frames'))

    def shape_at(fr, override):
        sh = fr.find('.//' + X.NS + 'DOMShape')
        if sh is None:
            return None
        return override.get(sh) or X.matrix_of(sh)

    m0 = shape_at(kfs[0], {})
    inv = cairo.Matrix(*m0)
    inv.invert()
    out = []
    for f in frames:
        m = None
        for k, fr in enumerate(kfs):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if i <= f < i + d:
                ov = {}
                if fr.get('tweenType') == 'motion' and f > i and k + 1 < len(kfs):
                    X.tween(x, ov, fr, kfs[k + 1], (f - i) / d)
                m = shape_at(fr, ov)
                break
        out.append(None if m is None else inv.multiply(m))
    return out


def smoke_puffs(x, symbol, frames):
    """Smoke clips placed by a timeline: (first frame, last frame + 1, matrix, color transform)"""
    out = []
    for layer in x.symbol(symbol).iter(X.NS + 'DOMLayer'):
        for fr in layer.find(X.NS + 'frames'):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if i not in frames:
                continue
            for el in fr.iter(X.NS + 'DOMSymbolInstance'):
                if not X.norm(el.get('libraryItemName')).endswith('Smoke Clip'):
                    continue
                col = el.find(X.NS + 'color/' + X.NS + 'Color')
                c = col.attrib if col is not None else {}
                ct = [float(c.get(k, 1)) for k in ('redMultiplier', 'greenMultiplier', 'blueMultiplier', 'alphaMultiplier')]
                ct += [float(c.get(k, 0)) for k in ('redOffset', 'greenOffset', 'blueOffset')]
                out.append((i, min(i + d, frames.stop), X.matrix_of(el), ct))
    out.sort(key=lambda p: p[0])
    return out


def find_part(x, symbol, frame, part):
    """The instance of a clip whose name ends with part, on a frame of a symbol"""
    for layer in x.symbol(symbol).iter(X.NS + 'DOMLayer'):
        for fr in layer.find(X.NS + 'frames'):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if i <= frame < i + d:
                for el in fr.iter(X.NS + 'DOMSymbolInstance'):
                    if X.norm(el.get('libraryItemName')).endswith(part):
                        return el
    raise KeyError(part)


def export_masks(x, proj):
    """1 bit per pixel shapes of the platforms' collision clips, for hitTest(x, y, true)"""
    out = ['// Collision shapes of the platforms, generated by tools/export_objects.py',
           '#ifndef PLATFORM_MASKS_H', '#define PLATFORM_MASKS_H', '', '#include "sprite.h"', '',
           '// x, y: the top-left corner from the clip\'s origin; rows of (w + 7) / 8 bytes, high bit first',
           'typedef struct { s16 x, y; u16 w, h; const u8 *bits; } ShapeMask;', '']
    for name, sym, fr in PL_MASKS:
        sym = X.norm(sym)
        rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
        ctx = cairo.Context(rec)
        ctx.set_antialias(cairo.ANTIALIAS_NONE)
        X.Renderer(x, mask_mode=True, skip_entities=False).symbol(ctx, sym, fr)
        ex, ey, ew, eh = rec.ink_extents()
        x0, y0 = math.floor(ex), math.floor(ey)
        w, h = math.ceil(ex + ew) - x0, math.ceil(ey + eh) - y0
        surf = cairo.ImageSurface(cairo.FORMAT_A8, w, h)
        c = cairo.Context(surf)
        c.set_source_surface(rec, -x0, -y0)
        c.paint()
        surf.flush()
        data, st = surf.get_data(), surf.get_stride()
        bits = []
        for j in range(h):
            row = [0] * ((w + 7) // 8)
            for i in range(w):
                if data[j * st + i] >= 128:
                    row[i >> 3] |= 0x80 >> (i & 7)
            bits += row
        out.append(f'static const u8 mask_{name}_bits[] = {{{", ".join(map(str, bits))}}};')
        out.append(f'static const ShapeMask mask_{name} = {{{x0}, {y0}, {w}, {h}, mask_{name}_bits}};')
    out += ['', '#endif', '']
    open(os.path.join(proj, 'source', 'platform_masks.h'), 'w').write('\n'.join(out))


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'objects')
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'):
            os.remove(os.path.join(outdir, f))

    export_masks(x, proj)
    images, frames, anims = {}, [], {}
    for name, symbol, rng, scale in ANIMS:
        ct = None
        skip = ()
        play = False
        if isinstance(symbol, tuple) and symbol[0] == 'play':
            symbol, play = X.norm(symbol[1]), True
        elif isinstance(symbol, tuple) and symbol[0] == 'playskip':
            _, symbol, skip = symbol
            symbol, play = X.norm(symbol), True
        if isinstance(symbol, tuple) and symbol[0] == 'skip':
            _, symbol, skip = symbol
            symbol = X.norm(symbol)
        elif isinstance(symbol, list):
            pass
        elif isinstance(symbol, tuple) and symbol[0] == 'pieces':
            pieces = piece_layers(x, X.norm(symbol[1]))
            symbol = [only_layers(x, X.norm(symbol[1]), (l,)) for l in pieces]
            rng = range(len(pieces))
        elif isinstance(symbol, tuple) and symbol[0] == 'color':
            _, symbol, ct = symbol
            symbol = X.norm(symbol)
        elif isinstance(symbol, tuple):
            symbol = only_layers(x, X.norm(symbol[0]), symbol[1])
        elif not symbol.startswith('@'):
            symbol = X.norm(symbol)
        if rng is None:
            rng = range(X.symbol_length(x, symbol))
        idx = []
        for f in rng:
            if isinstance(symbol, list) and not symbol[f].startswith('@'):
                png, x0, y0, w, h = render(x, symbol[f], 0, scale)
            elif isinstance(symbol, list):
                png, x0, y0, w, h = render(x, symbol[f], 0, scale)
            else:
                png, x0, y0, w, h = render(x, symbol, f, scale, skip, play)
            if ct:
                png = recolor(png, ct)
            key = hashlib.sha1(png + bytes(f'{x0},{y0}', 'ascii')).hexdigest()
            if key not in images:
                images[key] = len(frames)
                fn = f'obj_{len(frames):03d}.png'
                with open(os.path.join(outdir, fn), 'wb') as fh:
                    fh.write(png)
                frames.append((fn, x0, y0, w, h))
            idx.append(images[key])
        if name == 'coin_spin':
            # "Coin Spin - 7.png" is empty in the source release: the coin is
            # edge-on there, like on "Coin Spin - 3", half a turn earlier
            half = len(idx) // 2
            from PIL import Image
            empty = lambda k: Image.open(os.path.join(outdir, frames[k][0])).getbbox() is None
            idx = [idx[i - half] if i >= half and empty(k) else k for i, k in enumerate(idx)]
        anims[name] = idx

    with open(os.path.join(proj, 'gfx', 'objects.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n')
        for fn, *_ in frames:
            f.write(f'objects/{fn}\n')
    with open(os.path.join(proj, 'source', 'object_sprites.h'), 'w') as f:
        f.write('// Object animation frames, generated by tools/export_objects.py\n')
        f.write('#ifndef OBJECT_SPRITES_H\n#define OBJECT_SPRITES_H\n\n#include "sprite.h"\n\n')
        f.write('// the size of each image is kept too: hitTest() works on bounding boxes\n')
        f.write('static const ObjectFrame object_frames[] = {\n')
        for i, (_, x0, y0, w, h) in enumerate(frames):
            f.write(f'\t{{{{{i}, {x0}, {y0}}}, {w}, {h}}},\n')
        f.write('};\n\n')
        for name, idx in anims.items():
            f.write(f'static const u16 obj_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        f.write('\n// where "Bomb omb Walking" puts its winder and fuse on each frame (x, y, mirrored)\n')
        walk = X.norm(BOMB + 'Bomb omb Walking')
        for part in BOMB_PARTS:
            rows = []
            for fr in range(30):
                el = find_part(x, walk, fr, part)
                m = X.matrix_of(el)
                rows.append(f'{{{m.x0:.2f}f, {m.y0:.2f}f, {int(m.xx < 0)}}}')
            f.write(f'static const PartPlacement bomb_{part.split()[0].lower()}_at[] = {{{", ".join(rows)}}};\n')
        # breakable box
        explode = X.norm(BOX_EXPLODE)
        n = X.symbol_length(x, explode)
        f.write('\n// Breakable box: where each piece of "Breakable Orange Box Explode" is on each of\n')
        f.write('// its frames (a, b, c, d, tx, ty from the piece\'s image), shown 0 once it\'s gone\n')
        f.write(f'#define BOX_EXPLODE_FRAMES {n}\n')
        f.write('typedef struct { float a, b, c, d, tx, ty; u8 shown; } PieceMatrix;\n')
        f.write(f'static const PieceMatrix box_piece_at[{n}][{len(anims["box_piece"])}] = {{\n')
        cols = [piece_matrices(x, explode, l, range(n)) for l in piece_layers(x, explode)]
        for fr in range(n):
            row = []
            for c in cols:
                m = c[fr]
                row.append('{0}' if m is None else f'{{{m.xx:.4f}f, {m.yx:.4f}f, {m.xy:.4f}f, {m.yy:.4f}f, {m.x0:.2f}f, {m.y0:.2f}f, 1}}')
            f.write('\t{' + ', '.join(row) + '},\n')
        f.write('};\n')
        f.write('\n// the smoke clips of the "Generic Box" explosion (frames 0-24): first frame,\n')
        f.write('// frame they\'re removed on, matrix, color transform (multipliers r g b a, offsets r g b)\n')
        f.write('typedef struct { u8 start, end; float a, b, c, d, tx, ty; float ct[7]; } SmokePuff;\n')
        f.write('static const SmokePuff box_smoke_puffs[] = {\n')
        for st, en, m, ct in smoke_puffs(x, X.norm(BOX_FX), range(25)):
            f.write(f'\t{{{st}, {en}, {m.xx:.4f}f, {m.yx:.4f}f, {m.xy:.4f}f, {m.yy:.4f}f, {m.x0:.2f}f, {m.y0:.2f}f, '
                    f'{{{", ".join(f"{v:.4f}f" for v in ct)}}}}},\n')
        f.write('};\n')
        f.write('\n#endif\n')
    print({k: len(v) for k, v in anims.items()}, len(frames), 'images')


if __name__ == '__main__':
    main()
