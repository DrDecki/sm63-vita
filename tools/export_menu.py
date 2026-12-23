#!/usr/bin/env python3
"""The pieces of the menus (main menu, file select, options, pause): each one
rendered on its own into gfx/menu/ (atlas gfx/menu.t3s), and source/menu_sprites.h
with where each piece's pixels sit in the symbol's own coordinates.

usage: export_menu.py <xfl_dir> <project_dir> [menu|pause|score|menubg|credits|ldmenu ...]

menu, pause and score are written in every language of lang.h (retext.py,
translations from tools/lang/menus.json): the pictures with writing go into
gfx/<name>_<code>/, the others are the English ones (gfx/<name>/), and
gfx/<name>_<code>.t3s lists them in the same order. The headers give each
picture's place for each language. The first line of an existing .t3s (its
options) is kept. credits: the "Credits List" (credits_list.t3s).

Pieces are drawn at the scale the game shows them biggest (the 450x300 stage is
drawn 400 wide), so they aren't blurred by the 3DS.
"""
import copy, io, json, os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import xflrender as X
import export_objects as E
import retext as R

SCREEN_SCALE = 400 / 450
# not in the original: "Controls" in Options, made like "Menu - Mute Music" (controls_button())
CONTROLS = 'Menu - Controls'
LANGUAGE = 'Menu - Language'
LANGS = ['en', 'fr', 'es', 'it', 'de']  # lang.h's order
NAMES = {'en': 'English', 'fr': 'Français', 'es': 'Español', 'it': 'Italiano', 'de': 'Deutsch'}
S = 'Menu/Menu Folder/Story/'
U = 'Menu/Menu Folder/Universal Stuff/'
DIGITS = 'Menu File Star Text'

# id, symbol, frame, biggest scale it is shown at, library items left out
PIECES = [
    # "Menu Background Clip": the sky and clouds here; its hills ("BG Hills Vectored",
    # at its biggest, the close one's 1.25) and ground blocks (MENUBG) scroll in menu.c
    ('BG', U + 'BG/Menu Background Clip', 0, 1, (U + 'BG/Menu BG Grass RMP', U + 'BG/Menu BG Hills BG', U + 'BG/Menu BG Hills Close BG')),
    ('HILL', 'Course Items-PL/Backgrounds/BG Hills Vectored', 0, 1.25, ()),
    # the logo of the main menu (frame 1 of "Menu (Main Clip)": scale 0.6 at y -65.3), its glows
    ('LOGO', 'Xtra/Title: "Super Mario Sunshine 128"', 0, 0.6, ()),
    ('START', 'Menu/Start Text', 0, 1.3, ()),
    ('STORY_BTN', S + 'Menu Story Button 2', 0, 1.25, ()),
    ('OPTIONS_BTN', 'Menu/Menu Folder/Options/Menu-Options Button', 0, 1.25, ()),
    ('EXTRAS_BTN', 'Menu/Menu Folder/Extras/Menu-Extra Button', 0, 1.25, ()),
    ('STORY_TITLE', S + 'Menu-Story Button', 0, 1.04, ()),
    ('OPTIONS_TITLE', 'Menu/Menu Folder/Options/Menu- Options Button 2', 0, 2.21, ()),
    ('BACK', U + 'Menu-Back Button', 0, 1.25, ()),
    ('FILE_BG', U + 'Menu Button BG', 0, 0.75 * 1.45, ()),
    ('FILE_A', S + 'Menu Story File A Text', 0, 0.75 * 1.45, ()),
    ('FILE_B', S + 'Menu Story File B Text', 0, 0.75 * 1.45, ()),
    ('FILE_C', S + 'Menu Story File C Text', 0, 0.75 * 1.45, ()),
    ('FILE_D', S + 'Menu Story File D Text', 0, 0.75 * 1.45, ()),
    ('COPY_TO', S + 'Menu File Select Box', 0, 1.45, ()),
    ('COINS_ICON', S + 'Menu File Emblems Coins', 0, 1.45, (DIGITS,)),
    ('STARS_ICON', S + 'Menu File Emblems Stars', 0, 1.45, (DIGITS,)),
    ('KEYS_0', S + 'Menu File Bowser Key', 1, 1.45, ()),
    ('KEYS_1', S + 'Menu File Bowser Key', 2, 1.45, ()),
    ('KEYS_2', S + 'Menu File Bowser Key', 3, 1.45, ()),
    ('KEYS_3', S + 'Menu File Bowser Key', 4, 1.45, ()),
    ('PANEL', S + 'Menu Story Frame Base', 0, 1, ()),
    ('PLAY', S + 'Menu-Story-Play-Create', 0, 1.25, (S + 'Menu Story Play-Create Text',)),
    ('PLAY_TEXT', S + 'Menu Story Play-Create Text', 1, 1.3, ()),
    ('CREATE_TEXT', S + 'Menu Story Play-Create Text', 0, 1.3, ()),
    ('COPY', S + 'Menu-Story-Copy', 0, 1.25, ()),
    ('DELETE', S + 'Menu-Story-Delete', 0, 1.25, ()),
    ('CANCEL', S + 'Menu-Story-Cancel', 0, 1.25, ()),
    ('MUTE_MUSIC', 'Menu - Mute Music', 0, 1, ('Menu -  "On"', 'Menu -  "Off"')),
    ('ON', 'Menu -  "On"', 1, 1, ()),
    ('RED', 'Menu/Menu Folder/Menu Red Transition', 9, 1, (S + 'Menu Delete Yes', S + 'Menu Delete No', S + 'Menu Red Transition Text')),
    ('YES', S + 'Menu Delete Yes', 0, 1.3, ()),
    ('NO', S + 'Menu Delete No', 0, 1.3, ()),
    ('OFF', 'Menu -  "Off"', 1, 1, ()),
] + [(f'DIGIT_{i}', S + DIGITS, i, 0.75 * 1.45, ()) for i in range(10)] + [
    # "Extras" (frame 3 of "Menu (Main Clip)"): its title, the Credits button and
    # the Sound Test; the Level Designer has its own atlas (LDMENU), "Share levels at"
    # (Runouw's site) is left out
    ('EXTRAS_TITLE', 'Menu/Menu Folder/Extras/Menu Extra Button 2', 0, 2.36, ()),
    ('CREDITS_BTN', 'Menu - Credit Clsidoa', 0, 1.5, ()),
    ('ST_BOX', 'Menu - SoundTest Box', 0, 1, ('Menu - Sound Test Play', 'Menu - Sound Test Pause', 'Menu - SoundTest Next-Back')),
    # frame 2 of each button: as it is, 3: under the pointer; Play 4: playing that
    # song; Pause 2: no song playing, 3: playing, 4: under the pointer
    ('ST_ARROW', 'Menu - SoundTest Next-Back', 1, 1.3, ()),
    ('ST_ARROW_HL', 'Menu - SoundTest Next-Back', 2, 1.3, ()),
    ('ST_PLAY', 'Menu - Sound Test Play', 1, 1.3, ()),
    ('ST_PLAY_HL', 'Menu - Sound Test Play', 2, 1.3, ()),
    ('ST_PLAY_ON', 'Menu - Sound Test Play', 3, 1.3, ()),
    ('ST_PAUSE_OFF', 'Menu - Sound Test Pause', 1, 1.3, ()),
    ('ST_PAUSE', 'Menu - Sound Test Pause', 2, 1.3, ()),
    ('ST_PAUSE_HL', 'Menu - Sound Test Pause', 3, 1.3, ()),
    # "Credits" (frame 5): "Credits Clip" without its list (credits_list.t3s) and arrows
    ('CR_BOX', 'Credits Clip', 0, 1, ('Credits List', 'Credits Arrow Upfd')),
    ('CR_ARROW', 'Credits Arrow Upfd', 1, 1.3, ()),
    ('CR_ARROW_HL', 'Credits Arrow Upfd', 2, 1.3, ()),
    # its title: the static text "Credits" of that frame ('#': a text, see text_piece())
    ('CR_TITLE', '#' + U + 'Menu (Main Clip)', 4, 1, ('Credits',)),
    ('CONTROLS', CONTROLS, 0, 1, ('Menu -  "On"', 'Menu -  "Off"')),
    # the files' grounds B to D (FILE_BG is A's): "Menu Button BG" with the filters
    # of frames 3 to 5 of "Menu Story File  Button"
    ('FILE_BG_B', U + 'Menu Button BG', 0, 0.75 * 1.45, ()),
    ('FILE_BG_C', U + 'Menu Button BG', 0, 0.75 * 1.45, ()),
    ('FILE_BG_D', U + 'Menu Button BG', 0, 0.75 * 1.45, ()),
    # "NEW!" (frame 35 of "Menu File Emblems", a file with no stars), its static text alone
    # "On" / "Off": frame 2 as they are, 4 the one chosen (Mode); 3 (under the pointer) unused
    ('ON_SEL', 'Menu -  "On"', 3, 1, ()),
    ('OFF_SEL', 'Menu -  "Off"', 3, 1, ()),
    ('NEW', S + 'Menu File Emblems', 34, 1.45, ('Menu File Bowser Key', 'Menu File Emblems Coins', 'Menu File Emblems Stars')),
    # not in the original: the language in Options, made like "Menu - BG Quality" (its green
    # ground and "Your Computer's Speed:" turned into "Language:") without its three choices;
    # each language's name like one of them ("Menu - Comps Speed Button", frame 2: as it
    # is, 3: the one chosen), drawn three at a time in menu.c
    ('LANG', LANGUAGE, 0, 1, ('Menu - Comps Speed Button',)),
] + [(f'LANG_{c.upper()}{k}', f'Menu - Lang {c}', f, 1.4, ()) for c in LANGS for f, k in ((1, ''), (2, '_SEL'))]
TEXT_PIECES = {'NEW'}  # drawn with their static texts (laid out from the field's left, centred)

# the ground blocks of the menu's backdrop ("Menu BG Grass RMP", frames 1 to 20: a
# random one each time a block comes back on the right), their own sheet
MENUBG = [(f'GRASS_{i + 1}', U + 'BG/Menu BG Grass RMP', i, 1, ()) for i in range(20)]

# Pieces drawn on their own whose filters are on the instance that places them:
# id -> (parent symbol, library item of the instance, which one of them)
MAIN = U + 'Menu (Main Clip)'
FILE = S + 'Menu Story File  Button'
PARENT = {
    'START': ('Menu/Start Button', 'Menu/Start Text', 0),
    'STORY_BTN': (MAIN, S + 'Menu Story Button 2', 0),
    'OPTIONS_BTN': (MAIN, 'Menu/Menu Folder/Options/Menu-Options Button', 0),
    'EXTRAS_BTN': (MAIN, 'Menu/Menu Folder/Extras/Menu-Extra Button', 0),
    'STORY_TITLE': (MAIN, S + 'Menu-Story Button', 0),
    'OPTIONS_TITLE': (MAIN, 'Menu/Menu Folder/Options/Menu- Options Button 2', 0),
    'EXTRAS_TITLE': (MAIN, 'Menu/Menu Folder/Extras/Menu Extra Button 2', 0),
    'FILE_BG': (FILE, U + 'Menu Button BG', 1),
    'FILE_BG_B': (FILE, U + 'Menu Button BG', 2),
    'FILE_BG_C': (FILE, U + 'Menu Button BG', 3),
    'FILE_BG_D': (FILE, U + 'Menu Button BG', 4),
    'FILE_A': (FILE, S + 'Menu Story File A Text', 0),
    'FILE_B': (FILE, S + 'Menu Story File B Text', 0),
    'FILE_C': (FILE, S + 'Menu Story File C Text', 0),
    'FILE_D': (FILE, S + 'Menu Story File D Text', 0),
    'COPY_TO': (FILE, S + 'Menu File Select Box', 0),
    'PLAY_TEXT': (S + 'Menu-Story-Play-Create', S + 'Menu Story Play-Create Text', 0),
    'CREATE_TEXT': (S + 'Menu-Story-Play-Create', S + 'Menu Story Play-Create Text', 0),
    'ST_BOX': (MAIN, 'Menu - SoundTest Box', 0),
    'ON': ('Menu - Mute Music', 'Menu -  "On"', 0),
    'OFF': ('Menu - Mute Music', 'Menu -  "Off"', 0),
    'ON_SEL': ('Menu - Mute Music', 'Menu -  "On"', 0),
    'OFF_SEL': ('Menu - Mute Music', 'Menu -  "Off"', 0),
    'PAUSED': ('Pause New Clip', 'Pause - "Paused"', 0),
    'STAR_MAP': ('Pause New Clip', 'Pause New "Star Map"', 0),
    'FLUDD': ('Pause New Clip', 'Pause New "Fludd"', 0),
    'OPTIONS': ('Pause New Clip', 'Pause New "Options"', 0),
    'EXIT': ('Pause New Clip', 'Pause New "Exit"', 0),
    'ARROW': ('Pause New Clip', 'Pause New SMA', 0),
    'ARROW_HL': ('Pause New Clip', 'Pause New SMA', 0),
}
PARENT.update({f'LANG_{c.upper()}{k}': ('Menu - BG Quality', 'Menu - Comps Speed Button', 1) for c in LANGS for k in ('', '_SEL')})
PARENT.update({f'DIGIT_{i}': (S + 'Menu File Emblems Coins', S + DIGITS, 0) for i in range(10)})
# the score screens' (export(..., 'score')): their own table, as ids repeat
SCORE_PARENT = {
    'SAVE': ('Save Message', 'Menu/Highscores Save & Continue', 0),
    'SAVE_HL': ('Save Message', 'Menu/Highscores Save & Continue', 0),
    'NOSAVE': ('Save Message', 'Menu/Highscores No Save', 0),
    'NOSAVE_HL': ('Save Message', 'Menu/Highscores No Save', 0),
    'EXIT': ('Menu/Highscores Screen', 'Menu/Highscores Savexit', 0),
    'EXIT_HL': ('Menu/Highscores Screen', 'Menu/Highscores Savexit', 0),
    'SAVE_TXT': ('Menu/Highscores Save & Continue', 'Menu/Highscores Save Text', 0),
    'NOSAVE_TXT': ('Menu/Highscores No Save', "Menu/Highscores Don't Save text", 0),
    'EXIT_TXT': ('Menu/Highscores Savexit', 'Menu/Highscores Savexit twxt', 0),
}


def wrapped(x, pid, sym, parent):
    """A symbol holding one instance of sym, at its own place, with the filters of
    the instance that places it in the original (parent: see PARENT)"""
    import copy
    from lxml import etree
    psym, item, nth = parent
    found = [el for el in x.symbol(X.norm(psym)).iter(X.NS + 'DOMSymbolInstance')
             if X.norm(el.get('libraryItemName')) == X.norm(item)]
    flt = found[nth].find(X.NS + 'filters')
    name = '~' + pid
    root = etree.fromstring(f'<DOMSymbolItem xmlns="{X.NS[1:-1]}"><timeline><DOMTimeline><layers><DOMLayer><frames>'
                            '<DOMFrame index="0"><elements><DOMSymbolInstance/></elements></DOMFrame>'
                            '</frames></DOMLayer></layers></DOMTimeline></timeline></DOMSymbolItem>')
    inst = next(root.iter(X.NS + 'DOMSymbolInstance'))
    inst.set('libraryItemName', sym)
    inst.set('symbolType', 'graphic')
    inst.set('loop', 'single frame')
    if flt is not None:
        inst.append(copy.deepcopy(flt))
    x.cache[name] = root
    x.symbols[name] = x.symbols[X.norm(psym)]
    return name


def text_piece(x, sym, frame, scale, chars):
    """The static text of a frame whose characters are chars, alone: (png, x0, y0)"""
    import cairo
    els = x.symbol(sym).iter(X.NS + 'DOMFrame')
    fr = [f for f in els if f.get('index') == str(frame)]
    el = next(t for f in fr for t in f.iter(X.NS + 'DOMStaticText') if t.findtext('.//' + X.NS + 'characters') == chars)
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    ctx.scale(scale, scale)
    ctx.translate(float(el.get('left', 0)), 0)  # xflrender doesn't take the field's left
    r = X.Renderer(x)
    r.texts = True
    r.text(ctx, el)
    ex, ey, ew, eh = rec.ink_extents()
    x0, y0 = int(ex), int(ey)
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(ex + ew) + 1 - x0, int(ey + eh) + 1 - y0)
    c = cairo.Context(surf)
    c.set_source_surface(rec, -x0, -y0)
    c.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    return buf.getvalue(), x0, y0

# the pause menu ("Pause New Clip"), loaded while paused only
C = 'Course Items-PL/ In-course Items/ Collectables/ '
MAP_ROWS = [f'C{i}' for i in range(1, 8)] + [f'M{i}' for i in range(1, 4)]
MAP_PARTS = tuple(f'Pause New SM{r}' for r in MAP_ROWS) + (C + 'Coin: Yellow Folder/Gold Coin Animation',)
PAUSE = [
    ('BACKDROP', 'Pause New Clip', 4, 1, ('Pause New', 'Menu - ', 'Pause - ')),
    ('PAUSED', 'Pause - "Paused"', 0, 1, ()),
    ('STAR_MAP', 'Pause New "Star Map"', 0, 1.4, ()),
    ('FLUDD', 'Pause New "Fludd"', 0, 1.4, ()),
    ('OPTIONS', 'Pause New "Options"', 0, 1.4, ()),
    ('EXIT', 'Pause New "Exit"', 0, 1.4, ()),
    ('STAR_BTN', 'Pause New Star Button', 0, 1.1, ()),
    ('OPTIONS_BTN', 'Pause New Options Button', 0, 1.1, ()),
    ('FLUDD_BTN', 'Pause New Fludd Button', 0, 1.1, ()),
    ('EXIT_BTN', 'Pause New Exit Buton vfsh', 0, 1.1, ()),
    ('BACK_BTN', 'Pause New Back Button', 0, 1.1, ()),
    ('RETURN_BTN', 'Pause New Return Button', 0, 1.1, ()),
    ('EXIT_LEVEL_BTN', 'Pause New Exit Button', 0, 1.1, ()),
    # the counters at the top are the HUD's (hud.c); the coin for the Star Map's records
    ('COIN', C + 'Coin: Yellow Folder/Gold Coin Animation', 0, 1, ()),
    ('HOVER_ON', 'Char/  Fludd CLIPS/Hover Fludd Code Box', 0, 1.15, ()),
    ('HOVER_OFF', 'Char/  Fludd CLIPS/Hover Fludd Code Box', 1, 1.15, ()),
    ('ROCKET_ON', 'Char/  Fludd CLIPS/Rocket Fludd Code Box', 0, 1.15, ()),
    ('ROCKET_OFF', 'Char/  Fludd CLIPS/Rocket Fludd Code Box', 1, 1.15, ()),
    ('TURBO_ON', 'Char/  Fludd CLIPS/Turbo Fludd Code box', 0, 1.15, ()),
    ('TURBO_OFF', 'Char/  Fludd CLIPS/Turbo Fludd Code box', 1, 1.15, ()),
    ('NONE_BOX', 'No Fludd Code Box', 0, 1.15, ()),
    ('MARIO', '@Char/  BITS Mario/Overworld - Mario 1 - 3', 0, 1, ()),
    ('FLUDD_H', 'Char/  Fludd CLIPS/Fludd Backwards', 0, 1, ()),
    ('FLUDD_R', 'Char/  Fludd CLIPS/Fludd Backwards', 1, 1, ()),
    ('FLUDD_T', 'Char/  Fludd CLIPS/Fludd Backwards', 2, 1, ()),
    ('FLUDD_N', 'Char/  Fludd CLIPS/Fludd Backwards', 3, 1, ()),
    # the Star Map ("Pause New SM"): the lines and labels of its two pages (frame 1:
    # the Shines, frame 3: the Star Coins) without what changes with the file
    ('MAP', 'Pause New SM', 0, 1, MAP_PARTS + ('Pause New STA',)),
    ('MAP_SC', 'Pause New SM', 2, 1, MAP_PARTS + ('Pause New SMSC Clip',)),
] + [(f'MAP_{r}{k}', f'Pause New SM{r}', f, 1, ()) for r in MAP_ROWS for f, k in ((0, ''), (1, '_KNOWN'))] + [
    ('STA_NO', 'Pause New STA', 1, 1, ()),
    ('STA_YES', 'Pause New STA', 2, 1, ()),
    ('STA_ALL', 'Pause New STA', 3, 1, ()),
    ('SC_NO', 'Pause New SMSC Clip', 0, 1, ()),
    ('SC_YES', 'Pause New SMSC Clip', 1, 1, ()),
    # the scroll arrow (frame 3: under the pointer) and the page buttons (frame 3: greyed)
    ('ARROW', 'Pause New SMA', 1, 1.3, ()),
    ('ARROW_HL', 'Pause New SMA', 2, 1.3, ()),
    ('TO_SC', 'Pause New SStoSC', 1, 1.4, ()),
    ('TO_SC_OFF', 'Pause New SStoSC', 2, 1, ()),
    ('TO_SS', 'Pause New SCtoSS', 1, 1.4, ()),
    ('TO_SS_OFF', 'Pause New SCtoSS', 2, 1, ()),
    ('MUTE_MUSIC', 'Menu - Mute Music', 0, 1, ('Menu -  "On"', 'Menu -  "Off"')),
    ('ON', 'Menu -  "On"', 1, 1, ()),
    ('OFF', 'Menu -  "Off"', 1, 1, ()),
    # frame 3: "Exit Level" greyed out while TotalStars == 0 (its AdjustColorFilter
    # saturation -100; the glow and the blur are left out)
    ('EXIT_LEVEL_OFF', 'Pause New Exit Button', 2, 1.1, ()),
    ('CONTROLS', CONTROLS, 0, 1, ('Menu -  "On"', 'Menu -  "Off"')),
    ('ON_SEL', 'Menu -  "On"', 3, 1, ()),
    ('OFF_SEL', 'Menu -  "Off"', 3, 1, ()),
]
GREY = {'EXIT_LEVEL_OFF'}

# the Save / Don't Save buttons of "Highscores Screen", "Save Message" and
# "Starcoin Save Message"; frame 2 of a button is its highlighted look
H = 'Menu/Highscores '
SCORE = [
    ('SAVE', H + 'Save & Continue', 0, 1.25, (H + 'Save Text',)),
    ('SAVE_HL', H + 'Save & Continue', 1, 1.25, (H + 'Save Text',)),
    ('NOSAVE', H + 'No Save', 0, 1.25, (H + "Don't Save text",)),
    ('NOSAVE_HL', H + 'No Save', 1, 1.25, (H + "Don't Save text",)),
    ('EXIT', H + 'Savexit', 0, 1.25, (H + 'Savexit twxt',)),
    ('EXIT_HL', H + 'Savexit', 1, 1.25, (H + 'Savexit twxt',)),
    ('SAVE_TXT', H + 'Save Text', 0, 1.25 * 1.15, ()),
    ('NOSAVE_TXT', H + "Don't Save text", 0, 1.25 * 1.15, ()),
    ('EXIT_TXT', H + 'Savexit twxt', 0, 1.25 * 1.15, ()),
    ('COIN', C + 'Coin: Yellow Folder/Gold Coin Animation', 0, 1, ()),
]


# the Level Designer's button in Extras (frame 2: open, 3: locked) and what its
# list of levels (ldmenu.c) takes from the designer's windows; English in every language
LDMENU = [
    ('BTN', 'Menu - LD Clip', 1, 1.5, ()),
    ('BTN_OFF', 'Menu - LD Clip', 2, 1.2, ()),
    ('PLAY', 'LD Play Level Button', 0, 1.125, ()),
]


def controls_button(x, text='Controls', maxw=150):
    """"Menu - Controls": a copy of "Menu - Auto Quality" (its blue ground, filters
    and place: the same as Mute Music's) with "Controls" for its text, in Auto
    Quality's text colour (#6600FF). The text of 'Menu - "Mute Music"' is Arial
    Bold drawn as shapes (its M is 346 twips wide and 357.5 tall: Arial Bold at 500
    twips, base line at y 176.5, centred on 0): the same here from Liberation Sans
    Bold (Arial's measures), as an Edge of fill #FF0000"""
    import copy
    from lxml import etree
    from fontTools.ttLib import TTFont
    from fontTools.pens.basePen import BasePen
    font = TTFont('/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf')
    gs, cmap = font.getGlyphSet(), font.getBestCmap()
    k = 500 / font['head'].unitsPerEm
    out = []

    class Pen(BasePen):
        def __init__(self, dx):
            super().__init__(gs)
            self.dx = dx

        def pt(self, p):
            return '%.2f %.2f' % ((self.dx + p[0] * k) * sq, 176.5 - p[1] * k)

        def _moveTo(self, p):
            out.append('!' + self.pt(p))
            self.start = p

        def _lineTo(self, p):
            out.append('|' + self.pt(p))

        def _qCurveToOne(self, c, p):
            out.append('[' + self.pt(c) + ' ' + self.pt(p))

        def _closePath(self):
            if self._getCurrentPoint() != self.start:
                out.append('|' + self.pt(self.start))

    width = sum(gs[cmap[ord(ch)]].width for ch in text) * k
    sq = min(1, maxw * 20 / width)  # squeezed sideways when too wide (twips)
    dx = -width / 2
    for ch in text:
        g = gs[cmap[ord(ch)]]
        g.draw(Pen(dx))
        dx += g.width * k
    label = 'Menu - "Controls"'
    xml = (f'<DOMSymbolItem xmlns="{X.NS[1:-1]}" name=\'{label}\'><timeline><DOMTimeline name=\'{label}\'><layers>'
           '<DOMLayer name="Layer 1"><frames><DOMFrame index="0"><elements><DOMShape><fills><FillStyle index="1">'
           '<SolidColor color="#6600FF"/></FillStyle></fills><edges><Edge fillStyle1="1" edges="' + ''.join(out) +
           '"/></edges></DOMShape></elements></DOMFrame></frames></DOMLayer></layers></DOMTimeline></timeline></DOMSymbolItem>')
    x.cache[label] = etree.fromstring(xml)
    x.symbols[label] = x.symbols['Menu - "Auto Quality"']
    root = copy.deepcopy(x.symbol('Menu - Auto Quality'))
    for el in root.iter(X.NS + 'DOMSymbolInstance'):
        if el.get('libraryItemName') == 'Menu - "Auto Quality"':
            el.set('libraryItemName', label)
            el.find(X.NS + 'matrix/' + X.NS + 'Matrix').set('tx', '-23.45')  # centred as Mute Music's
    x.cache[CONTROLS] = root
    x.symbols[CONTROLS] = x.symbols['Menu - Auto Quality']



# the writing on the pieces, for retext.py: symbol -> (font, {frame: [english, ...]}, options)
M_ = 'Menu/Menu Folder/'
RETEXT = {
    M_ + 'Story/Menu-Story Button': ('matisse', {0: ['STORY']}, {'maxw': 1.1}),
    M_ + 'Options/Menu- Options Button 2': ('matisse', {0: ['OPTIONS']}, {'maxw': 1.1}),
    M_ + 'Extras/Menu Extra Button 2': ('matisse', {0: ['EXTRAS']}, {'maxw': 1.1}),
    M_ + 'Universal Stuff/Menu Back Text': ('matisse', {0: ['BACK']}, {'maxw': 1.1}),
    M_ + 'Story/Menu Story Cancel Text': ('matisse', {0: ['CANCEL']}, {'maxw': 1.1}),
    M_ + 'Story/Menu Story Copy Text': ('matisse', {0: ['COPY']}, {'maxw': 1.1}),
    M_ + 'Story/Menu Story Delete Text': ('matisse', {0: ['DELETE']}, {'maxw': 1.1}),
    M_ + 'Story/Menu Story Play-Create Text': ('matisse', {0: ['CREATE!'], 1: ['PLAY!']}, {'maxw': 1.0}),
    M_ + 'Story/Menu Delete Yes Text': ('black', {0: ['Yes,', 'Delete']}, {'maxw': 1.0}),
    M_ + 'Story/Menu Delete No Text': ('black', {0: ['No,', 'Keep it']}, {'maxw': 1.1}),
    M_ + 'Story/Menu File Select Box': ('arial', {0: ['Copy To?']}, {'keep_strokes': True, 'maxw': 1.0}),
    'Menu - "Credtishfsgaafgd"': ('arial', {0: ['Credits']}, {'maxw': 1.0, 'shrink': 0.85}),
    'Menu - "Sound Test"': ('arial', {0: ['Sound Test']}, {'maxw': 1.1}),
    'Menu - "Mute Music"': ('arial', {0: ['Mute Music']}, {'maxw': 1.05}),
    'Menu -  "On"': ('arial', {0: ['ON'], 2: ['ON'], 3: ['ON']}, {'maxw': 1.6, 'keep_strokes': True}),
    'Menu -  "Off"': ('arial', {0: ['OFF'], 2: ['OFF'], 3: ['OFF']}, {'maxw': 1.6, 'keep_strokes': True}),
    'Pause - "Paused"': ('anton', {0: ['PAUSED']}, {}),
    'Pause New "Star Map"': ('arial', {0: ['Star Map']}, {'maxw': 1.0, 'shrink': 0.8}),
    'Pause New "Fludd"': ('arial', {0: ['Fludd']}, {'maxw': 1.4, 'shrink': 0.75}),
    'Pause New "Options"': ('arial', {0: ['Options']}, {'maxw': 0.98}),
    'Pause New "Exit"': ('arial', {0: ['Exit']}, {'maxw': 1.5}),
    'Pause New "Back"': ('arial', {0: ['Back']}, {'maxw': 1.5}),
    'Pause New "Exit Level"': ('arial', {0: ['Exit Level']}, {'maxw': 0.98, 'shrink': 0.8}),
    'Pause New "Return to Title"': ('arial', {0: ['Quit Game']}, {'maxw': 0.98, 'shrink': 0.8}),
    # inside their buttons (their grounds 108, 127 and 132 units wide)
    'Menu/Highscores Save Text': ('arial', {0: ['Save']}, {'maxw': 84, 'shrink': 0.72}),
    "Menu/Highscores Don't Save text": ('arial', {0: ["Don't Save"]}, {'maxw': 105, 'shrink': 0.72}),
    'Menu/Highscores Savexit twxt': ('arial', {0: ['Save & Exit']}, {'maxw': 110, 'shrink': 0.72}),
}
for f in 'ABCD':
    RETEXT[M_ + f'Story/Menu Story File {f} Text'] = ('arial', {0: ['File', f]},
                                                       {'maxw': 0.92 if f == 'A' else 1.1, 'gap_abs': 5, 'align': 'right', 'shrink': 0.85})
COURSES = ['Bob-Omb Battle Field', "Snowman's Land", 'Hazy Maze Cave', "Boo's Mansion", 'Lethal Lava Land',
           'Tall Tall Mountain', 'Rainbow Ride', 'Shifting Sand Land', 'Wet-Dry World', 'Tick Tock Clock']
for i, r in enumerate(MAP_ROWS):
    label = f'Course {i + 1}:' if i < 7 else f'Mini Course {i - 6}:'
    RETEXT[f'Pause New SM{r}'] = ('arial', {0: [label, '???'], 1: [label, COURSES[i]]}, {'align': 'left', 'maxw': 122})
# the Star Map's labels, in the shape with its lines (instances and counters left out to cut them)
MAP_LABELS = {0: ['Storyline', 'Bowser:', 'Red-Coins', 'Castle Secret Stars:', 'Group A', 'Group B', 'Group C', '???'],
              2: ['Storyline', 'Castle Secret Star Courses:', 'Castle Star Coins:']}
# a writing wider than the English is first drawn smaller, down to this (18 -> 16)
SHRINK = 0.89
# static texts
STATIC = ['NEW!', 'Credits']


def load_lang(xfl_dir, lang):
    """the XFL with the pieces' writing in that language"""
    x = X.XFL(xfl_dir)
    words = {r['en']: r[lang] for r in json.load(open(os.path.join(HERE, 'lang', 'menus.json'), encoding='utf-8'))}
    t = (lambda en: en) if lang == 'en' else (lambda en: words.get(en) or en)
    controls_button(x, t('Controls'))
    # a static text keeps the English one's width at most (letters made smaller)
    x.translate = {en: (t(en), min(1, R.static_width(en) / R.static_width(t(en)))) for en in STATIC} if lang != 'en' else {}
    if lang != 'en':
        for name, (font, frames, opt) in RETEXT.items():
            # frames whose writing is the same in that language keep the original's
            fr = {f: [(en, t(en)) for en in ens] for f, ens in frames.items() if any(t(en) != en for en in ens)}
            if fr:
                R.retext(x, X.norm(name), fr, font, **{'shrink': SHRINK, **opt})
        n = X.norm('Pause New SM')
        sym = x.symbol(n)
        bare = copy.deepcopy(sym)  # for cutting the labels: no instances nor counters
        for el in list(bare.iter(X.NS + 'DOMSymbolInstance')) + list(bare.iter(X.NS + 'DOMDynamicText')):
            el.getparent().remove(el)
        x.cache[n] = bare
        R.retext(x, n, {f: [(en, t(en)) for en in ens] for f, ens in MAP_LABELS.items()}, 'arial',
                 align='left', maxw=300, keep_strokes=True, shrink=SHRINK)
        done = x.cache[n]
        # back with the instances: the new label edges into the original shape
        for f in MAP_LABELS:
            new_sh = [sh for fr in R.frame_el(done, f) for sh in fr.iter(X.NS + 'DOMShape')]
            old_sh = [sh for fr in R.frame_el(sym, f) for sh in fr.iter(X.NS + 'DOMShape')]
            for a, b in zip(old_sh, new_sh):
                a.getparent().replace(a, copy.deepcopy(b))
        x.cache[n] = sym
    # the language button: "Menu - BG Quality" with "Language:" for its title
    title = X.norm('Menu - "Your Computer\'s Speed:"')
    R.retext(x, title, {0: [("Your Computer's Speed:", t('Language:'))]}, 'arial', maxw=1.0, gap=1.5)
    x.cache[LANGUAGE] = x.symbol(X.norm('Menu - BG Quality'))
    x.symbols[LANGUAGE] = x.symbols[X.norm('Menu - BG Quality')]
    # each language's name (in its own language) like "Slow" and its chosen look
    speed = X.norm('Menu - Comps Speed Button')
    for c in LANGS:
        name = f'Menu - Lang {c}'
        x.cache[name] = copy.deepcopy(x.symbol(speed))
        x.symbols[name] = x.symbols[speed]
        # no wider than three of them side by side allow (78 units apart, the middle one at 125)
        R.retext(x, name, {1: [('Slow', NAMES[c])], 2: [('Slow', NAMES[c])]}, 'arial', maxw=54)
    return x


def render_piece(x, pid, sym, frame, big, skip, crop, parents):
    sc = SCREEN_SCALE * big
    if sym.startswith('#'):
        png, x0, y0 = text_piece(x, X.norm(sym[1:]), frame, sc, skip[0])
    else:
        sname = '@' + X.norm(sym[1:]) if sym.startswith('@') else (sym if sym in x.cache else X.norm(sym))
        if pid in parents:
            # the frame is given to the wrapped instance (a graphic, single frame)
            sname = wrapped(x, pid, sname, parents[pid])
            inst = next(x.symbol(sname).iter(X.NS + 'DOMSymbolInstance'))
            inst.set('firstFrame', str(frame))
            frame = 0
        png, x0, y0, w, h = E.render(x, sname, frame, sc,
                                     tuple(s if s.startswith('Menu -') else X.norm(s) for s in skip),
                                     texts=pid in TEXT_PIECES, filters=True, layout=pid in TEXT_PIECES)
    im = Image.open(io.BytesIO(png)).convert('RGBA')
    if crop:
        # only what shows through a mask
        cx0, cy0, cx1, cy1 = crop[0]
        box = (max(0, round(cx0 * sc - x0)), max(0, round(cy0 * sc - y0)),
               min(im.width, round(cx1 * sc - x0)), min(im.height, round(cy1 * sc - y0)))
        im = im.crop(box)
        x0, y0 = x0 + box[0], y0 + box[1]
    if pid in GREY:
        a = im.getchannel('A')
        im = im.convert('L').convert('RGBA')
        im.putalpha(a)
    return im, x0 / sc, y0 / sc, sc


def export(xs, proj, name, prefix, pieces, parents=PARENT):
    """xs: {language: XFL}; English first"""
    rows = {}  # language -> [(pid, file, x0, y0, scale)]
    english = {}
    for lang, x in xs.items():
        d = name if lang == 'en' else f'{name}_{lang}'
        rows[lang] = []
        X.TRANSLATE.clear()
        X.TRANSLATE.update(getattr(x, 'translate', {}))
        for pid, sym, frame, big, skip, *crop in pieces:
            im, x0, y0, sc = render_piece(x, pid, sym, frame, big, skip, crop, parents)
            fn = f'{name}/{pid.lower()}.png'
            if lang == 'en':
                english[pid] = (im.tobytes(), im.size, x0, y0)
            elif english[pid] != (im.tobytes(), im.size, x0, y0):
                fn = f'{d}/{pid.lower()}.png'
            else:
                fn = None
            if fn:
                os.makedirs(os.path.join(proj, 'gfx', os.path.dirname(fn)), exist_ok=True)
                im.save(os.path.join(proj, 'gfx', fn))
                print(lang, pid, im.size)
            else:
                fn = f'{name}/{pid.lower()}.png'
            rows[lang].append((pid, fn, x0, y0, sc))
        t3s = os.path.join(proj, 'gfx', d + '.t3s')
        head = '--atlas -f rgba8888 -z auto'
        base = os.path.join(proj, 'gfx', name + '.t3s')
        if os.path.exists(base):
            head = open(base).readline().strip()
        with open(t3s, 'w') as f:
            f.write(head + '\n' + ''.join(r[1] + '\n' for r in rows[lang]))
    up = name.upper()
    en = rows['en']
    with open(os.path.join(proj, 'source', name + '_sprites.h'), 'w') as f:
        f.write(f'// {name} pieces, generated by tools/export_menu.py\n#ifndef {up}_SPRITES_H\n#define {up}_SPRITES_H\n\n')
        f.write('enum {\n' + ''.join(f'\t{prefix}_{r[0]},\n' for r in en) + f'\t{prefix}_COUNT\n}};\n\n')
        f.write('// top-left corner of each picture in its symbol, and pixels per unit, in each\n'
                '// language of lang.h (their own atlases: gfx/' + name + '_<code>.t3s)\n')
        f.write(f'static const float {name}_sprite_info[{len(xs)}][{prefix}_COUNT][3] = {{\n')
        for lang in xs:
            f.write(f'\t{{ // {lang}\n')
            for r in rows[lang]:
                f.write(f'\t\t{{{r[2]:.2f}f, {r[3]:.2f}f, {r[4]:.4f}f}}, // {r[0]}\n')
            f.write('\t},\n')
        f.write('};\n\n#endif\n')


def export_one(x, proj, name, prefix, pieces, parents=PARENT):
    """an atlas without writing (menubg): English only"""
    os.makedirs(os.path.join(proj, 'gfx', name), exist_ok=True)
    rows = []
    for pid, sym, frame, big, skip, *crop in pieces:
        im, x0, y0, sc = render_piece(x, pid, sym, frame, big, skip, crop, parents)
        fn = f'{name}/{pid.lower()}.png'
        im.save(os.path.join(proj, 'gfx', fn))
        rows.append((pid, fn, x0, y0, sc))
    with open(os.path.join(proj, 'gfx', name + '.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join(r[1] + '\n' for r in rows))
    up = name.upper()
    with open(os.path.join(proj, 'source', name + '_sprites.h'), 'w') as f:
        f.write(f'// {name} pieces, generated by tools/export_menu.py\n#ifndef {up}_SPRITES_H\n#define {up}_SPRITES_H\n\n')
        f.write('enum {\n' + ''.join(f'\t{prefix}_{r[0]},\n' for r in rows) + f'\t{prefix}_COUNT\n}};\n\n')
        f.write('// top-left corner of each picture in its symbol, and pixels per unit\n')
        f.write(f'static const float {name}_sprite_info[{prefix}_COUNT][3] = {{\n')
        for r in rows:
            f.write(f'\t{{{r[2]:.2f}f, {r[3]:.2f}f, {r[4]:.4f}f}}, // {r[0]}\n')
        f.write('};\n\n#endif\n')

def export_credits_list(x, proj):
    """"Credits List" (a static text 1031 units tall): its own sheet, white
    text on nothing (la8), at the scale the menu shows it"""
    png, x0, y0, w, h = E.render(x, X.norm('Credits List'), 0, SCREEN_SCALE, texts=True)
    x0 -= 327.6 * SCREEN_SCALE  # the field's left, which xflrender doesn't take
    im = Image.open(io.BytesIO(png)).convert('RGBA')
    im.save(os.path.join(proj, 'gfx', 'credits_list.png'))
    with open(os.path.join(proj, 'gfx', 'credits_list.t3s'), 'w') as f:
        f.write('-f la8 -z none\ncredits_list.png\n')
    with open(os.path.join(proj, 'source', 'credits_list.h'), 'w') as f:
        f.write('// "Credits List", generated by tools/export_menu.py\n#ifndef CREDITS_LIST_H\n#define CREDITS_LIST_H\n\n')
        f.write('// top-left corner of the picture in the symbol, and pixels per unit\n')
        f.write(f'static const float credits_list_info[3] = {{{x0 / SCREEN_SCALE:.2f}f, {y0 / SCREEN_SCALE:.2f}f, {SCREEN_SCALE:.4f}f}};\n\n#endif\n')
    print('credits list', im.size)


def hires_credits_list(x, out, name, size, x0, y0):
    png, bx, by, _, _ = E.render(x, X.norm('Credits List'), 0, SCREEN_SCALE * 2, texts=True)
    im = Image.open(io.BytesIO(png)).convert('RGBA')
    big = Image.new('RGBA', (size[0] * 2, size[1] * 2), (0, 0, 0, 0))
    big.paste(im, (round(bx - 2 * x0), round(by - 2 * y0)))
    os.makedirs(out, exist_ok=True)
    big.save(os.path.join(out, name + '.png'))


def export_credits_list_langs(xfl, proj, hires=None):
    """"Credits List" in the other languages (tools/lang/pictures.json, run by run),
    with the port's line for the 3DS icon at the end, in the English picture's size
    (the letters made smaller if it would not fit)"""
    import cairo
    words = {r['en']: r for r in json.load(open(os.path.join(HERE, 'lang', 'pictures.json'), encoding='utf-8'))}
    x = X.XFL(xfl)
    el = next(x.symbol(X.norm('Credits List')).iter(X.NS + 'DOMStaticText'))
    runs = [((r.findtext(X.NS + 'characters') or '').replace('\r', '\n'),
             'Bold' in r.find('.//' + X.NS + 'DOMTextAttrs').get('face', '')) for r in el.iter(X.NS + 'DOMTextRun')]
    runs = runs[:-1] + [('\n\nThe 3DS icon was drawn by ', False), ('simoncadieux18', True)]
    whole = ''.join(r.findtext(X.NS + 'characters') or '' for r in el.iter(X.NS + 'DOMTextRun')).replace('\r', '\n')
    en = Image.open(os.path.join(proj, 'gfx', 'credits_list.png'))
    X.TRANSLATE.clear()
    _, ex0, ey0, _, _ = E.render(x, X.norm('Credits List'), 0, SCREEN_SCALE, texts=True)
    for lang in LANGS if hires else LANGS[1:]:
        k = 1.0
        while True:
            X.TRANSLATE.clear()
            X.TRANSLATE[whole] = [((words[t].get(lang, t) if t in words else t), b, k) for t, b in runs]
            png, x0, y0, w, h = E.render(x, X.norm('Credits List'), 0, SCREEN_SCALE, texts=True)
            im = Image.open(io.BytesIO(png)).convert('RGBA')
            # placed as the English picture (whose drawing started at ex0, ey0)
            if im.height + y0 - ey0 <= en.height or k < 0.7:
                break
            k -= 0.02
        if hires:
            hires_credits_list(x, hires, f'credits_list_{lang}' if lang != 'en' else 'credits_list', en.size, ex0, ey0)
            print('credits list', lang, k)
            continue
        X.TRANSLATE.clear()
        out = Image.new('RGBA', en.size, (0, 0, 0, 0))
        dx, dy = round(x0 - ex0), round(y0 - ey0)
        out.alpha_composite(im.crop((0, 0, min(im.width, en.width - dx), min(im.height, en.height - dy))), (dx, dy))
        out.convert('LA').save(os.path.join(proj, 'gfx', f'credits_list_{lang}.png'))
        with open(os.path.join(proj, 'gfx', f'credits_list_{lang}.t3s'), 'w') as f:
            f.write(f'-f la8 -z none\ncredits_list_{lang}.png\n')
        print('credits list', lang, im.size, 'letters', k)


def main():
    args = sys.argv[1:]
    if '--matisse' in args:
        i = args.index('--matisse')
        R.FONTS['matisse'] = args[i + 1]
        del args[i:i + 2]
    hires = None
    if '--hires' in args:
        i = args.index('--hires')
        hires = args[i + 1]
        del args[i:i + 2]
    xfl, proj = args[0], args[1]
    only = args[2:] or ['menu', 'pause', 'menubg', 'score', 'credits', 'ldmenu']
    if any(n in only for n in ('menu', 'pause', 'score')):
        xs = {lang: load_lang(xfl, lang) for lang in LANGS}
        if 'menu' in only:
            export(xs, proj, 'menu', 'MS', PIECES)
        if 'pause' in only:
            export(xs, proj, 'pause', 'PS', PAUSE)
        if 'score' in only:
            export(xs, proj, 'score', 'SC', SCORE, SCORE_PARENT)
    x = X.XFL(xfl)
    if 'menubg' in only:
        export_one(x, proj, 'menubg', 'MB', MENUBG)
    if 'ldmenu' in only:
        export_one(x, proj, 'ldmenu', 'LM', LDMENU)
    if 'credits' in only:
        export_credits_list(x, proj)
    if 'credits_langs' in only:
        export_credits_list_langs(xfl, proj, hires)


if __name__ == '__main__':
    main()
