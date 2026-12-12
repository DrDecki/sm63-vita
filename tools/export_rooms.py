"""Converts rooms of the original game into files the 3DS build can use.

usage: export_rooms.py <xfl_dir> <project_dir> <work_dir> <room>... | world <n>
   eg: export_rooms.py ~/dl/repo/Super_Mario_63_2010 . /tmp/rooms world 1
       export_rooms.py ~/dl/repo/Super_Mario_63_2010 . /tmp/rooms 1-1 1-2

Each room is drawn by xflrender.py into <work_dir>/<room>/, then:
- the scenery (BackGFX, FrontGFX) is cut into 256x256 tiles, empty ones skipped,
  written to gfx/ with their tex3ds scripts;
- the collision layers become 1-bit masks in romfs/col/;
- the parallax backgrounds the rooms use (Far, Back, Mid, Close) are drawn and
  cut the same way, in ETC1 (ETC1A4 where they're see-through) to save memory;
- source/rooms.c gets the table of the exported rooms: tiles, objects,
  backgrounds, and the ways out (warp zones and doors) with where they lead
  and where Mario lands.

All the rooms to keep must be given in the same run, since rooms.c is rewritten.
"""
import sys, os, re, json, subprocess, io
import cairo
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
from xflrender import XFL, NS, norm, stop_frame
import inventory
import scan_rooms
from block_masks import block_mask

TILE = 256
LAYERS = ('BackGFX', 'FrontGFX')
MASKS = (('Platforms', 'solid'), ('BPlatforms', 'semi'))

# Changes made on purpose for the port, in pixels from the room's top-left
# corner: solid areas taken out, and extra warps (C lines of RoomWarp).
# 8-E1-2-2: the thin floor under the hover tutorial's sky held Mario up over
# nothing; he falls through it instead and goes back to 8-E1-2, as by warp1.
PORT_CLEAR = {'8-E1-2-2': [(160, 930, 1371, 975)]}
# C-5: "C-5 TrappDoor Ground" (Platforms.trapdoor at (-456.25, 10.1)) on its closed
# frame. It's a clip, so the export leaves its hole open; Bowser's Trap (8-E2-1)
# isn't in yet, so the trap door stays shut.
PORT_FILL = {}  # C-5's trap door: closed by castlefx.c until it opens
# zones that are only on a frame of the BackGFX that is never shown: 8-E1-1's
# warp2 (to 8-E2-1) is on frame 4, but the BackGFX stops on frame 3, whose
# script tests this.warp2 (undefined there): the left way out does nothing
DEAD_WARPS = {'8-E1-1': ['warp2']}

PORT_WARPS = {'C-11': ['{WARP_ZONE, 699, 118, 931, 190, "9-08", "uptransition", "lefttransition2", 0, 0, 0, 0, 0, WARP_MUSIC|WARP_NO_NOZZLE}, // warp1 (port: BackGFX frame 2 plays "KamekBattle2", the "9-08 Cinema Clip" film, then StartChar("9-08", 0, 0, 0, 0))'],
              '5-7': ['{WARP_ZONE, 562, 1349, 665, 1499, "5-9", "lefttransition", "lefttransition2", 0, 0, 0, 0, 0, WARP_MUSIC|WARP_NO_NOZZLE}, // warp1 (port: a hitTest on frame 2 of the HL layer, Fluddpow = "")'],
              '6-1': ['{WARP_ZONE, 529, 193, 3578, 293, "6-1-2", "uptransition", "uptransition2", 0, 120, 0, 120, REL_CAM_X|REL_X, 0}, // warp2 (Char._x-_x: BackGFX._x is 0)'],
              '6-1-2': ['{WARP_ZONE, 307, 1607, 3218, 1707, "6-1", "downtransition", "downtransition2", 0, -550, 0, -550, REL_CAM_X|REL_X, 0}, // warp1 (port: "_root.Course.Cha._x-_x" in the original, a typo for Char: Mario keeps his x)'],
              '6-2': ['{WARP_ZONE, 700, 120, 2430, 270, "6-3", "uptransition", "uptransition2", 100, -1400, 100, -1400, REL_X_Y, 0}, // warp4'],
              '8-E1-2-2': ['{WARP_ZONE, 0, 965, 1410, 1710, "8-E1-2", "downtransition", "downtransition2", '
                           '2000, -450, 2000, -450, REL_CAM_X|REL_X, 0, 400, 1800}, // port: under warp3, in case Mario falls through it'],
              '8-12': ['{WARP_ZONE, 462, -12, 768, 88, "8-13", "uptransition", "StarIn", 0, 0, 0, 0, 0, WARP_MUSIC|WARP_GATED}, // warp1 (port: BackGFX frames 2-3, DoorTrasition("8-13"))',
                       '{WARP_DOOR, 422, 735, 422, 735, "C-13", NULL, "StarIn", 1066, -215, 1066, -215, 0, WARP_PIPE|WARP_GATED}, // door "C-13-Warp" (port: BackGFX frame 3)'],
              '8-15': ['{WARP_ZONE, 1001, 222, 1301, 324, "8-16", "uptransition", "Fromwhite", 0, -250, 0, -350, 0, WARP_UP}, // warp1 (port: gotoAndStop("BowserBattle3"): the "Bowser Battle 3 Cinema" film, which ends with StartChar("8-16", 0, -250, 0, -350, ..., "Fromwhite"))'],
              'M2-1': ['{WARP_ZONE, 191, 565, 271, 1765, "M2-2", "lefttransition", "lefttransition2", 200, 0, 200, 0, REL_Y|REL_CAM_Y, 0}, // warp1 (changecourse("M2-2", 230-30, Char._y-_y, ...))'],
              'M2-2': ['{WARP_ZONE, 1629, 464, 1709, 1664, "M2-1", "righttransition", "righttransition2", -120, 0, -120, 0, REL_Y|REL_CAM_Y, 0}, // warp1 (changecourse("M2-1", -120, Char._y-_y, ...))'],
              'BC-3': ['{WARP_ZONE, 58, 136, 191, 536, "Credits", "uptransition", NULL, 0, 0, 0, 0, 0, WARP_UP}, // warp1 (port: gotoAndStop("Credits"): the credits, world.c)'],
              'C-10': ['{WARP_ZONE, 256, 559, 339, 803, "C-2", "lefttransition", "lefttransition2", -150, 0, 270, -425, 0, WARP_GATED}, // warp1 (port: only with BowserKey2)'],
              'C-13': ['{WARP_DOOR, 1459, 841, 1459, 841, "8-12", NULL, "StarIn", -192, -52, -192, -52, 0, WARP_PIPE|WARP_GATED}, // door "8-12-Warp" (port: FrontGFX frame 3, with BowserKey3)']}

# Not in the original, for testing v0.7.0: the three nozzle boxes in the castle's
# hall, always open ("test"), so the Rocket and Turbo nozzles can be tried before
# Bowser's first key is in.
PORT_ENTITIES = {'C-1': ['{ENT_NOZZLE_BOX, 1050, 1054, "test"}, // port: test box',
                         '{ENT_ROCKET_BOX, 970, 1037, "test"}, // port: test box',
                         '{ENT_TURBO_BOX, 1130, 1037, "test"}, // port: test box'],
                '8-12': ['{ENT_SLING, 615, 714, "trackclip=sst1;yblast=-40;xblast=0;bgframe=2", {1.125, -0, -0, 1.123}}, // Sling Star BackGFX (port: BackGFX frame 2, clowncar.c)'],
                '8-6': ['{ENT_TOUCH_GREEN, 1893, 1604, "_alpha=0;DirectionX=Left;DirectionY=Up;distanceX=300;distanceY=200;accelX=0.3;accelY=0.2;speedX=3;speedY=2;scale=1;disapearcount=100;bgframe=4;tint=7"}, // Touch-Move Green Platforms (port: BackGFX frame 4, shown by the Toad, toads.c; AdjustColorFilter hue 66: blue)']}

ENTITY_KINDS = [
    ('Coded Sign', 'ENT_SIGN'), ('Sound FX Clip', 'ENT_SOUNDFX'), ('Breakable Orange Box', 'ENT_BOX'),
    ('Small Water Bottle', 'ENT_BOTTLE'), ('Squirt Nozzle Box', 'ENT_NOZZLE_BOX'), ('Turbo Nozzle Box', 'ENT_TURBO_BOX'),
    ('Gold Coin', 'ENT_COIN'), ('Red Coin', 'ENT_RED_COIN'), ('Star Coin', 'ENT_STAR_COIN'),
    ('Shine Sprite', 'ENT_SHINE'), ('Goomba/Goomba', 'ENT_GOOMBA'), ('Bob-Omb/Bomb omb Code', 'ENT_BOBOMB'),
    ('Tipping Log', 'ENT_TIPPING_LOG'), ('Moving Green Platform', 'ENT_MOVING_GREEN'),
    ('Green Circle Platform', 'ENT_GREEN_CIRCLE'), ('Touch-Move Green', 'ENT_TOUCH_GREEN'),
    ('Rotating Block Plat', 'ENT_ROT_BLOCK'), ('Falling Log Code', 'ENT_FALLING_LOG'),
    ('Koopa/Koopa Code', 'ENT_KOOPA'), ('Goonie/Goonie Code', 'ENT_GOONIE'), ('Shy-Guy/Shy Guy Code', 'ENT_SHYGUY'),
    ('Cheep Cheep Code', 'ENT_CHEEP'),
    ('Butterflies/Butterfly Code', 'ENT_BUTTERFLY'), ('King Bomb-omb Code', 'ENT_KING_BOBOMB'),
    ('Cannon (main) Clip', 'ENT_CANNON'), ('Cannon Platform', 'ENT_CANNON_PL'),
    ('Blue Coin Code', 'ENT_BLUE_COIN'), ('Silver Star Clip', 'ENT_SILVER_STAR'), ('Heart Clip1', 'ENT_HEART'),
    ('Rocket Nozzle Box', 'ENT_ROCKET_BOX'), ('Camera Control Box', 'ENT_CAMERA_BOX'),
    ('Bowling Ball', 'ENT_BOWLING'), ('Rainbow Star', 'ENT_RAINBOW_STAR'), ('Sling Star BackGFX', 'ENT_SLING'), ('Toad Main Clip', 'ENT_TOAD'), ('1 Up Code', 'ENT_ONE_UP'),
    ('Main Door Clip', 'ENT_DOOR'), ('Doors/Star Door', 'ENT_STAR_DOOR'), ('Coded Wooden PL/Flipping PL', 'ENT_FLIPPING_PL'),
    ('M1-2 Sand Clip 2', 'ENT_SAND2'), ('M1-2 Sand Clip', 'ENT_SAND'),
    ('Big Bully Code', 'ENT_BIG_BULLY'), ('Bully/Clips/Bully Code', 'ENT_BULLY'), ('Thwomps/Thwomp Clip', 'ENT_THWOMP'),
    ('8-E2-1 Thwomp Elevator Path', 'ENT_THWOMP_PATH'), ('Golden Bullet Bill Launcher', 'ENT_BULLET_LAUNCHER'),
    ('Bowser/Clips/Bowser Code', 'ENT_BOWSER'), ('Bowsers Trap Bomb', 'ENT_TRAP_BOMB'), ('Penguins/Penguin Code', 'ENT_PENGUIN'),
    ('Switches/Switch', 'ENT_SWITCH'), ('Water Bottle/Water Bottle Clip', 'ENT_WATER_BOTTLE'),
    ('2-3 Triangles', 'ENT_TRIANGLES'), ('Coded Wooden PL/Water PL', 'ENT_WATER_PL'),
    ('Boo/Ghost Code', 'ENT_BOO'), ('King Boo/King Boo Code', 'ENT_KING_BOO'), ("4-Boo's Key", 'ENT_BOO_KEY'),
    ('Invis Cap Arrows', 'ENT_CAP_ARROW'), ('Metal Cap Arrows', 'ENT_CAP_ARROW'), ('Mutant/Snapping Book', 'ENT_SNAP_BOOK'),
    ('Lava-Fire/Flame Tower Clip', 'ENT_FLAME_TOWER'), ('Sinking Lava Platform Code', 'ENT_SINK_PL'),
    ('Skelegoon/Skeleton Goonie Code', 'ENT_SKELETON'), ('Course Clips/Enemy Blast Cannon', 'ENT_BLAST_CANNON'),
    ('Blarg/Blarg Clip', 'ENT_BLARG'), ('5-1 Lava FG Ray', 'ENT_LAVA_RAY'),
    ('Themed PL/Rotating Triangle', 'ENT_ROT_TRIANGLE'), ('Coded Wooden PL/Falling Block', 'ENT_FALLING_BLOCK'),
    ('Swinging Ship Platforms', 'ENT_SWING_SHIP'),
    ('8-1 Bobbing PL', 'ENT_BOBBING_PL'), ('8-1 Bobbing Pole', 'ENT_BOBBING_POLE'),
    ('8-Front Door Animation', 'ENT_BIG_DOOR'), ('8-Bowsers Keys', 'ENT_KEY8'), ('8-2LockedCannonGFX', 'ENT_CANNON_LOCK'),
    ('Triangle Dipping PL', 'ENT_DIP_PL'), ('8-Randomized Metoer', 'ENT_METEOR8'),
    ('Waterfall Animation', 'ENT_WATERFALL'), ('Water Fall Animation', 'ENT_WATERFALL'),
    ('Pendulum Code', 'ENT_PENDULUM'), ('Clock Themed/Pendulum Arrow', 'ENT_PENDULUM_ARROW'),
    ('Conveyor Belt Top Repeat', 'ENT_CONVEYOR'),
    ('Enemies/', 'ENT_ENEMY'),
]

# the invisible "Blank Movieclip" the warp zones are made of: a 53x16 rectangle
BLANK = 'Xtra/Blank Movieclip'
BLANK_RECT = (-26.5, -8, 26.5, 8)

CHAR_X = r'\(?\s*_root\.Course\.Char\._x\s*-\s*_root\.Course\.(?:CamEdge|BackGFX)\._x\s*\)?'
CHAR_Y = r'\(?\s*_root\.Course\.Char\._y\s*-\s*_root\.Course\.(?:CamEdge|BackGFX)\._y\s*\)?'


def kind_of(e):
    if e.get('zone'):
        return 'ENT_ZONE'
    for frag, k in ENTITY_KINDS:
        if frag in e['type']:
            return k
    return 'ENT_OTHER'


def strip_comments(script):
    """ActionScript without its // comments (kept inside strings)"""
    out, q, i = [], None, 0
    while i < len(script):
        c = script[i]
        if q:
            out.append(c)
            if c == '\\':
                out.append(script[i + 1:i + 2])
                i += 1
            elif c == q:
                q = None
        elif c in '"\'':
            q = c
            out.append(c)
        elif script.startswith('//', i):
            while i < len(script) and script[i] != '\n':
                i += 1
            continue
        else:
            out.append(c)
        i += 1
    return ''.join(out)


AS_ESCAPES = {'n': '\n', 'r': '\n', 't': '\t', '"': '"', "'": "'", '\\': '\\'}


def string_expr(expr):
    """"a" + newline + 'b' + _root.CurrentPlayer -> the string, or None for anything else"""
    out = []
    for part in re.findall(r'"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'|[^+]+', expr):
        part = part.strip()
        if part[:1] in ('"', "'"):
            out.append(re.sub(r'\\(.)', lambda m: AS_ESCAPES.get(m.group(1), m.group(1)), part[1:-1]))
        elif part == 'newline':
            out.append('\n')
        elif part == '_root.CurrentPlayer':
            out.append('Mario')
        elif part:
            return None
    return ''.join(out)


# the entities of the room being written, for what signs point the camera at
room_entities = []


def sign_camera(script):
    """othercamcenter: the clip of the BackGFX the camera goes to while the sign
    is read, as "#x,y" (the BackGFX's coordinates), or ''"""
    m = re.search(r'othercamcenter\s*=\s*_root\.Course\.BackGFX\.(\w+)', script)
    dy = 0
    if not m:
        # 8-E1-1's first sign: an empty clip made 60 pixels above "sign2"
        m = re.search(r'\["(\w+)"\s*\+\s*depth\]\._x\s*=\s*_root\.Course\.BackGFX\.(\w+)\._x', script)
        if not m or 'othercamcenter' not in script:
            return ''
        dy = float(re.search(r'BackGFX\.' + m.group(2) + r'\._y\s*-\s*([\d.]+)', script).group(1))
        name = m.group(2)
    else:
        name = m.group(1)
    for o in room_entities:
        if o.get('instance') == name and o.get('layer') == 'BackGFX':
            return f'#{o["x"]:g},{o["y"] - dy:g}'
    raise SystemExit(f'othercamcenter: no clip "{name}"')


def entity_data(e):
    """A sign's message, from its onClipEvent(load): ', "text"', or ', "@picture"'
    for the signs that show a picture, then "#x,y" when the camera goes elsewhere
    while it's read. A box: what's inside ("3coins" when not set)."""
    script = e.get('script', '')
    if kind_of(e) == 'ENT_BOX':
        m = re.search(r'stuffinside\s*=\s*"(\w+)"', script)
        text = m.group(1) if m else '3coins'
        b = re.search(r'blocknum\s*=\s*(\d+)', script)
        if b and b.group(1) != '1':
            text += ';blocknum=' + b.group(1)
        if re.search(r'reappear\s*=\s*false', script):
            text += ';reappear=false'
        return ', ' + json.dumps(text)
    if kind_of(e) != 'ENT_SIGN':
        return ''
    script = strip_comments(script)
    m = re.search(r'signmessage\s*=\s*((?:"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'|[^;"\'])+);', script)
    text = string_expr(m.group(1)) if m else None
    if text is None:
        if not m:
            # no signmessage at all (9-03-2's Metal Cap sign, commented out): the
            # original still reads it, PlayMessage(undefined) shows an empty box
            return ', ""'
        return ''
    if re.search(r'picture\s*=\s*true', script):
        text = '@' + text
    return ', ' + json.dumps(text + sign_camera(script), ensure_ascii=False)


def strip_comment(line):
    """a line without its // comment, unless the // is in a string"""
    quote = None
    for i, ch in enumerate(line):
        if quote:
            if ch == '\\':
                continue
            if ch == quote:
                quote = None
        elif ch in '"\'':
            quote = ch
        elif line.startswith('//', i):
            return line[:i]
    return line


def load_params(script):
    """The settings of an onClipEvent(load) as "name=value;...": numbers worked
    out, strings without quotes. Anything else is left out."""
    m = re.search(r'onClipEvent\s*\(\s*load\s*\)\s*\{', script or '')
    if not m:
        return None
    # the load block only, without what's nested in it (ifs), nor comments (a
    # commented-out "if (...) {" would hide the rest)
    rest = '\n'.join(strip_comment(l) for l in script[m.end():].split('\n'))
    depth, body = 1, ''
    for ch in rest:
        depth += ch == '{'
        depth -= ch == '}'
        if depth == 0:
            break
        body += ch if depth == 1 and ch != '{' else ''
    out = []
    for line in body.split('\n'):
        line = line.split('//')[0]
        for st in line.split(';'):
            a = re.match(r'\s*([A-Za-z_]\w*)\s*=\s*(.+?)\s*$', st)
            if not a or a.group(1) in ('signmessage', 'stuffinside'):
                continue
            v = a.group(2).replace('_root.gravity', '1')  # _root.gravity is 1
            if re.fullmatch(r'"[^"]*"', v):
                v = v[1:-1]
            elif re.fullmatch(r'[\d\s.+\-*/()]+', v):
                try:
                    f = float(eval(v))
                    v = repr(int(f)) if f == int(f) else repr(round(f, 4))
                except Exception:
                    continue
            elif v in ('true', 'false'):
                pass
            elif v == '_width':
                pass  # Rotating Block Plat's scale = _width (platforms.c)
            else:
                continue
            # set twice (7-2's Swinging Ship Platforms): the last one stays
            out = [o for o in out if o.split('=')[0] != a.group(1)] + [f'{a.group(1)}={v}']
    # 5-2: Silver Stars and the Star Coin that turn with the "Wheel"
    if 'Platforms.Wheel._rotation' in (script or ''):
        out.append('wheel=true')
    return ';'.join(out) or None


def star_look(e):
    """A Rainbow Star's own look (powerups.c): look=half (alphaMultiplier 0.5),
    metal (AdjustColor brightness 40, contrast -51, saturation -100), pale (brightness
    45, saturation -78), and its GlowFilter as glow=<color>/<blur>/<strength>"""
    out = []
    col = e.get('color') or {}
    if float(col.get('alphaMultiplier', 1)) == 0.5:
        out.append('half')
    for t, a in e.get('filters') or ():
        if t == 'AdjustColorFilter' and a.get('saturation') == '-100':
            out.append('metal')
        elif t == 'AdjustColorFilter' and a.get('saturation') == '-78':
            out.append('pale')
    look = ['look=' + '+'.join(out)] if out else []
    for t, a in e.get('filters') or ():
        if t == 'GlowFilter':
            look.append(f"glow={a.get('color', '#FF0000')[1:]}/{a.get('blurX', '5')}/{a.get('strength', '1')}")
    return ';'.join(look)


def entity_fields(e):
    """text (or params) and the matrix when it isn't the identity"""
    d = entity_data(e)
    k = kind_of(e)
    if not d and k not in ('ENT_ZONE', 'ENT_COIN'):
        p = load_params(e.get('script'))
        if k == 'ENT_SHINE':
            # what makes a hidden Shine appear, in its onClipEvent(enterFrame)
            script = e.get('script') or ''
            m = re.search(r'_root\.(RedCoins|SilverStars)\s*>=\s*(\d+)', script)
            if m:
                p = (p + ';' if p else '') + f'appear={"red" if m.group(1) == "RedCoins" else "silver"};need={m.group(2)}'
            elif 'kingBombdefeated' in script:
                p = (p + ';' if p else '') + 'appear=king'
            elif 'bully.deadcount' in script:
                p = (p + ';' if p else '') + 'appear=bully'
            elif 'L5VolStar' in script:
                p = (p + ';' if p else '') + 'appear=volcano'
        if k in ('ENT_BOBBING_PL', 'ENT_BOBBING_POLE'):
            # its onClipEvent(enterFrame): rotspeed changes sign once count > flip;
            # the one in Platforms is the ground, the one in BackGFX the picture
            m = re.search(r'count\s*>\s*(\d+)', e.get('script') or '')
            p = (p + ';' if p else '') + (f'flip={m.group(1)}' if m else '') + (';ground=true' if e.get('layer') == 'Platforms' else '')
        if k == 'ENT_RAINBOW_STAR':
            # its starfunction(): the power it gives and for how long
            script = e.get('script') or ''
            power = re.findall(r'_root\.(WingCap|Invincible|Metal|Invisible)\s*=\s*true', script)
            t = re.search(r'PowerTimer\s*=\s*32\s*\*\s*(\d+)', script)
            music = re.search(r'StartNewMusicAndIntroNoVar\("(\w+)', script)
            off = re.findall(r'_root\.(WingCap|Invincible|Metal|Invisible)\s*=\s*false', script)
            if power:
                p = (p + ';' if p else '') + f'power={power[0]}' + (f';time={min(int(t.group(1)), 100000)}' if t else '')
                if music and music.group(1) != 'WingCap':
                    p += f';music={music.group(1)}'
                if off:
                    p += ';off=' + '+'.join(off)
            look = star_look(e)
            if look:
                p = (p + ';' if p else '') + look
        if p:
            d = ', ' + json.dumps(p)
    if k == 'ENT_CAP_ARROW':
        # shown while _root.Invisible (or _root.Metal) is true
        d = ', ' + json.dumps('cap=' + ('metal' if 'Metal' in e['type'] else 'invis'))
    col = e.get('color') or {}
    if k == 'ENT_BOO' and ('tintColor' in col or 'tintMultiplier' in col):
        # its instance's tint (Boo's Mansion: the Boos of the switches, gold or green)
        t = f'tint={col.get("tintColor", "#000000")[1:]};tintm={float(col.get("tintMultiplier", 1)):g}'
        d = ', ' + json.dumps((json.loads(d[2:]) + ';' if d else '') + t)
    if k in ('ENT_FLIPPING_PL', 'ENT_TIPPING_LOG') and 'tintColor' in col:
        # its instance's tint (Boo's Mansion: 4-3's yellow, 4-7's green)
        t = f'tintc={col["tintColor"][1:]};tintm={float(col.get("tintMultiplier", 1)):g}'
        d = ', ' + json.dumps((json.loads(d[2:]) + ';' if d else '') + t)
    if k == 'ENT_WATERFALL':
        # which clip (its speed, its mask), its alpha, and if it's in FrontGFX (minifx.c)
        kind = 'small' if 'Small' in e['type'] else '2' if 'Animation 2' in e['type'] else '1'
        t = f'fall={kind};alpha={float(col.get("alphaMultiplier", 1)):g}' + (';front=true' if e.get('layer') == 'FrontGFX' else '')
        d = ', ' + json.dumps(t)
    m = e.get('m') or [1, 0, 0, 1]
    if k != 'ENT_ZONE' and [round(v, 4) for v in m] != [1, 0, 0, 1]:
        d = (d or ', NULL') + ', {' + ', '.join(f'{v:g}' for v in m) + '}'
    return d


def c_name(room):
    return 'r' + re.sub(r'\W', '_', room).lower()


def c_str(s):
    return json.dumps(s) if s is not None else 'NULL'


# --- ways out of a room -------------------------------------------------------

def block(src, start):
    """body of the { } block whose opening brace is at or after start"""
    i = src.index('{', start) + 1
    depth = 1
    j = i
    while depth:
        depth += {'{': 1, '}': -1}.get(src[j], 0)
        j += 1
    return src[i:j - 1], j


def branches(src):
    """'if (warpnum == N) {...}' chains -> {N: body}, and the body of a final 'else'"""
    out, other = {}, None
    for m in re.finditer(r'if\s*\(\s*warpnum\s*==\s*(\d+)\s*\)', src):
        body, end = block(src, m.end())
        out[int(m.group(1))] = body
        e = re.match(r'\s*else\s*\{', src[end:])
        if e:
            other, _ = block(src, end)
    if not out:
        other = src
    return out, other


def coord(expr, rel):
    """'1800', '2000+(_root.Course.Char._x-_root.Course.CamEdge._x)' -> (value, relative)"""
    s = re.sub(rel, 'P', expr)
    if not re.fullmatch(r'[-+*/ .\dP()]+', s):
        return None
    a, b = eval(s, {'P': 0}), eval(s, {'P': 1})
    if b - a not in (0, 1):
        return None
    return float(a), b - a == 1


def warps_from_script(room, src, zones):
    """The rooms' frame scripts move Mario with:
        if (this.warp1.hitTest(_root.Course.Char.charClip.feet) [&& condition]) { ...; warpnum = 1; }
        if (warp == true && _root.warpframe == false) { if (warpnum == 1) attachMovie("righttransition", ...) }
        if (_root.warpframe == true) { if (warpnum == 1) _root.changecourse("righttransition2", "1-2", camX, camY, x, y) }
    """
    out = []
    src = re.sub(r'/\*.*?\*/', '', strip_comments(src), flags=re.S)
    for m in re.finditer(r'if\s*\(\s*warp\s*==\s*true\s*&&\s*_root\.warpframe\s*==\s*false\s*\)', src):
        attach, _ = block(src, m.end())
        w = re.search(r'if\s*\(\s*_root\.warpframe\s*==\s*true\s*\)', src[m.end():])
        if not w:
            continue
        change, _ = block(src, m.end() + w.end())
        hits = {}
        for h in re.finditer(r'if\s*\(\s*_root\.Star\[(\d+)\]\s*==\s*true\s*&&\s*this\.(warp\d+)\.hitTest\(_root\.Course\.Char\.charClip\.(?:feet|body)\)\s*\)\s*\{', src[:m.start()]):
            # if (_root.Star[41] == true && this.warp2.hitTest(...)): only once that Shine is got
            body = src[h.end():h.end() + 400]
            n = re.search(r'warpnum\s*=\s*(\d+)', body)
            if n:
                hits[int(n.group(1))] = (h.group(2), f'_root.Star[{h.group(1)}] == true')
        for h in re.finditer(r'if\s*\(\s*this\.(warp\d+)\.hitTest\(_root\.Course\.Char\.charClip\.(?:feet|body)\)\s*(?:&&\s*([^{]*?))?\)\s*\{', src[:m.start()]):
            body, _ = block(src, h.start())
            n = re.search(r'warpnum\s*=\s*(\d+)', body)
            if n:
                hits[int(n.group(1))] = (h.group(1), (h.group(2) or '').strip())
        att, att_else = branches(attach)
        chg, chg_else = branches(change)
        for num, (zone, cond) in sorted(hits.items()):
            a = att.get(num, att_else) or ''
            c = chg.get(num, chg_else) or ''
            tm = re.search(r'attachMovie\("(\w+)"', a)
            cm = re.search(r'_root\.changecourse\((.*)\)\s*;', c)
            if zone in DEAD_WARPS.get(room, []):
                continue
            if any(f'// {zone} ' in s for s in PORT_WARPS.get(room, [])):
                continue  # written by hand in PORT_WARPS (5-7's warp1, a hitTest of the body)
            if not cm or zone not in zones:
                print(f'  {room}: {zone}: no destination or zone, skipped')
                continue
            a6 = inventory.args(cm.group(1))
            # X = 2000+(...); X = Math.min(1800, X); X = Math.max(400, X); changecourse(.., X, .., X, ..)
            clamp = None
            for var in set(v.strip() for v in a6[2:6] if re.fullmatch(r'\s*[A-Za-z_]\w*\s*', v)):
                first = re.search(rf'\b{var}\s*=\s*([^;]+);', c).group(1)
                lo = re.search(rf'\b{var}\s*=\s*Math\.max\(\s*([-\d.]+)\s*,\s*{var}\s*\)', c)
                hi = re.search(rf'\b{var}\s*=\s*Math\.min\(\s*([-\d.]+)\s*,\s*{var}\s*\)', c)
                if lo or hi:
                    clamp = (float(lo.group(1)) if lo else -1e6, float(hi.group(1)) if hi else 1e6)
                a6 = [first if v.strip() == var else v for v in a6]
            vals = [coord(a6[2], CHAR_X), coord(a6[3], CHAR_Y), coord(a6[4], CHAR_X), coord(a6[5], CHAR_Y)]
            if None in vals:
                print(f'  {room}: {zone}: cannot read {a6[2:6]}, skipped')
                continue
            flags = []
            if cond:
                if re.fullmatch(r'_root\.Course\.Char\.yspeed\s*<=\s*0', cond):
                    flags.append('WARP_RISING')
                elif re.fullmatch(r'_root\.Course\.Char\.yspeed\s*<\s*0', cond):
                    flags.append('WARP_UP')        # 8-10's warp1
                elif re.fullmatch(r'_root\.Course\.Char\.yspeed\s*>\s*0', cond):
                    flags.append('WARP_DOWN')      # 8-10-b's warp1
                elif re.fullmatch(r'_root\.Star\[\d+\] == true', cond):
                    flags.append(f'WARP_STAR | ({re.search(r"\d+", cond).group()} << 8)')
                elif 'BowserKey' in cond:
                    # Bowser's keys aren't in the port yet: the way stays shut
                    print(f'  {room}: {zone}: needs a key from Bowser, skipped')
                    continue
                else:
                    print(f'  {room}: {zone}: condition "{cond}" ignored')
            if len(a6) > 6 and a6[6].strip() == 'true':
                flags.append('WARP_MUSIC')  # StartChar(..., resetmusic)
            out.append({'zone': zones[zone], 'name': zone, 'room': a6[1], 'out': tm.group(1) if tm else None,
                        'in': a6[0], 'vals': vals, 'flags': flags, 'clamp': clamp})
    return out


def zone_rect(el):
    m = el.find(NS + 'matrix/' + NS + 'Matrix')
    g = lambda k, d: float(m.get(k, d)) if m is not None else d
    a, b, c, d, tx, ty = g('a', 1), g('b', 0), g('c', 0), g('d', 1), g('tx', 0), g('ty', 0)
    x0, y0, x1, y1 = BLANK_RECT
    pts = [(a * x + c * y + tx, b * x + d * y + ty) for x in (x0, x1) for y in (y0, y1)]
    return (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))


def room_scripts_and_zones(x, room):
    """Frame scripts of the room's BackGFX, and its named zones. Zones are taken
    from the frame the room stops on, or from a later frame (1-5 shows its way
    out after the intro, with nextFrame())."""
    name = x.linkage[room + 'BackGFX']
    root = x.symbol(name)
    stop = stop_frame(x, name)
    scripts, zones = [], {}
    for L in root.iter(NS + 'DOMLayer'):
        for fr in L.iter(NS + 'DOMFrame'):
            i, d = int(fr.get('index')), int(fr.get('duration') or 1)
            for s in fr.iter(NS + 'script'):
                scripts.append(''.join(s.itertext()))
            for el in fr.iter(NS + 'DOMSymbolInstance'):
                n = el.get('name') or ''
                if norm(el.get('libraryItemName')) == BLANK and re.fullmatch(r'warp\d+', n):
                    covers = i <= stop < i + d
                    if n not in zones or (covers and not zones[n][1]):
                        zones[n] = (zone_rect(el), covers)
    # strip comments, the same as the game does
    src = '\n'.join(re.sub(r'//[^\n]*', '', s) for s in scripts)
    return src, {k: v[0] for k, v in zones.items()}


def doors_of(meta, door_places):
    """Doors placed in the room ("Main Door Clip", "Invisible Door"...): doorplace -> DoorTrasition"""
    out = []
    for e in meta['entities']:
        s = re.sub(r'//[^\n]*', '', e.get('script', ''))
        dp = re.findall(r'^\s*doorplace\s*=\s*"([^"]+)"', s, re.M)
        if not dp or dp[-1] not in door_places:
            continue
        room, pos = door_places[dp[-1]]
        px, py = (float(v) for v in pos.split(','))
        pipe = re.search(r'^\s*walk\s*=\s*"warppipe"', s, re.M) is not None
        out.append({'door': (e['x'], e['y']), 'place': dp[-1], 'room': room, 'x': px, 'y': py, 'pipe': pipe})
    return out


# --- export -------------------------------------------------------------------

BG_KINDS = ('Far', 'Back', 'Mid', 'Close')  # drawn in this order, behind the room


def export_background(proj, name):
    """Draws a background clip's first frame and cuts it into tiles. Returns
    (c name, x0, y0, tiles) where x0, y0 is the clip's origin in the image."""
    _, d = scan_rooms.scan_bg(name)
    if not d:
        print(f'  background {name}: nothing to draw')
        return None
    x0, y0, w, h = d['bounds']
    rec, _ = scan_rooms.draw(scan_rooms.xfl, d['symbol'], False)
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    ctx = cairo.Context(surf)
    ctx.set_source_surface(rec, -x0, -y0)
    ctx.paint()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    img = Image.open(buf).convert('RGBA')
    cid = 'bg_' + re.sub(r'\W', '_', name).lower()
    gfx = os.path.join(proj, 'gfx')
    for f in os.listdir(gfx):
        if re.fullmatch(re.escape(cid) + r'_\d+_\d+\.(png|t3s)', f):
            os.remove(os.path.join(gfx, f))
    tiles = []
    for ty in range(0, h, TILE):
        for tx in range(0, w, TILE):
            part = img.crop((tx, ty, tx + TILE, ty + TILE))
            if part.getbbox() is None:
                continue
            tname = f'{cid}_{tx // TILE}_{ty // TILE}'
            part.save(os.path.join(gfx, tname + '.png'), optimize=True)
            opaque = part.getchannel('A').getextrema()[0] == 255 and tx + TILE <= w and ty + TILE <= h
            with open(os.path.join(gfx, tname + '.t3s'), 'w') as f:
                f.write(f'-f {"etc1" if opaque else "etc1a4"} -z auto\n{tname}.png\n')
            tiles.append((tname, tx, ty))
    return cid, -x0, -y0, tiles

# the frame a room's layers are drawn at when it isn't the one they stop on
# (the frame the room shows the most; the others are variants below)
# 4-2 Back GFX: gotoAndStop(_root.Starnum + 1), the frame of star 2 (nothing special)
# 4-3 Back GFX: gotoAndStop(count + 3), count = 1 + the switches pressed: frame 4 (none)
# 4-11 Back GFX: frame 1 is the travelling to the Shine (hazy.c), then nextFrame()
ROOM_FRAMES = {'4-2': {'BackGFX': 2}, '4-3': {'BackGFX': 3}, '4-11': {'BackGFX': 1},
               # C-12: BPlatforms goes to its frame 2 (the ledge in the clock, under the
               # Tick Tock Clock painting) as soon as Mario stands
               'C-12': {'BPlatforms': 1}}

# rooms that look different for a star or once switches are pressed: room ->
# [(tag, star (0: any), state mask, state wanted, {layer: frame})], the first one
# that fits is used (world.c roomFind). States: 1 = lvl4GreenSwitch, 2 = lvl4YellowSwitch,
# 4 = 9-07's garden closed by Kamek (game.gardenClosed), 8 = BowserKey2.
G, Y, K, B2 = 1, 2, 4, 8
VARIANTS = {
    # 1-2 Back Graphics: if (_root.Starnum == 3) nextFrame();
    '1-2': [('s3', 3, 0, 0, {'BackGFX': 2})],
    '4-2': [(f's{n}', n, 0, 0, {'BackGFX': n}) for n in (1, 3, 4, 5)],
    # 4-3: count + 3; Front GFX frame 2 with both switches
    '4-3': [('gy', 0, G | Y, G | Y, {'BackGFX': 5, 'FrontGFX': 1}),
            ('g', 0, G | Y, G, {'BackGFX': 4}), ('y', 0, G | Y, Y, {'BackGFX': 4})],
    # 4-6, 4-7 Back GFX (and 4-7 Ground): frame 2 with the green switch;
    # 4-7 Front GFX, 4-8 Front GFX: frame 2 with both
    '4-6': [('g', 0, G, G, {'BackGFX': 1})],
    '4-7': [('gy', 0, G | Y, G | Y, {'BackGFX': 1, 'Platforms': 1, 'FrontGFX': 1}),
            ('g', 0, G, G, {'BackGFX': 1, 'Platforms': 1})],
    '4-8': [('gy', 0, G | Y, G | Y, {'FrontGFX': 1})],
    # 4-10 Back GFX: if (_root.Starnum == 3) nextFrame();
    '4-10': [('s3', 3, 0, 0, {'BackGFX': 1})],
    # 5-1 Back GFX: gotoAndStop(_root.Starnum + 2): the Toad, the camera boxes
    # and the Enemy Blast Cannons change with the star (star 1 is the base)
    '5-1': [(f's{n}', n, 0, 0, {'BackGFX': n + 1}) for n in (2, 3, 4, 5)],
    # 9-07: Kamek's Graphics, frame 1: Platforms.gotoAndStop(2): walls close the
    # garden, the ceiling goes (the Goomboss jumps high)
    '9-07': [('c', 0, K, K, {'Platforms': 1})],
    # C-2 Back GFX: gotoAndStop(3) with BowserKey2: the sign ("Bowser has locked
    # up this passage-way") and the gates are gone
    'C-2': [('k2', 0, B2, B2, {'BackGFX': 2})],
}


def render(xfl, work, room, frames=None):
    frames = dict(ROOM_FRAMES.get(room, {}), **(frames or {}))
    tag = ','.join(f'{k}={v}' for k, v in sorted(frames.items()))
    out = os.path.join(work, room if not frames else f'{room}@{tag}')
    extra = [tag] if frames else []
    r = subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), 'xflrender.py'), xfl, out, room] + extra,
                       capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f'{room}: xflrender failed\n{r.stderr}')
    return out


def export_room(src, proj, room):
    cid = c_name(room)
    meta = json.load(open(os.path.join(src, 'room.json')))
    W, H = meta['size']
    gfx = os.path.join(proj, 'gfx')
    for f in os.listdir(gfx):
        if f.startswith((cid + '_back_', cid + '_front_')) and f.endswith(('.png', '.t3s')):
            os.remove(os.path.join(gfx, f))
    tiles = []
    for li, layer in enumerate(LAYERS):
        if layer not in meta['layers']:
            continue
        img = Image.open(os.path.join(src, meta['layers'][layer])).convert('RGBA')
        for ty in range(0, H, TILE):
            for tx in range(0, W, TILE):
                part = img.crop((tx, ty, tx + TILE, ty + TILE))
                if part.getbbox() is None:
                    continue
                name = f'{cid}_{layer[:-3].lower()}_{tx // TILE}_{ty // TILE}'
                part.save(os.path.join(gfx, name + '.png'), optimize=True)
                with open(os.path.join(gfx, name + '.t3s'), 'w') as f:
                    f.write(f'-f rgba8888 -z auto\n{name}.png\n')
                tiles.append((name, tx, ty, li))
    # collision: one bit per pixel, in 32x32 blocks (tools/block_masks.py)
    coldir = os.path.join(proj, 'romfs', 'col')
    os.makedirs(coldir, exist_ok=True)
    masks = {}
    for layer, suffix in MASKS:
        path = f'{cid}_{suffix}.bin'
        masks[suffix] = f'"romfs:/col/{path}"' if layer in meta['layers'] else 'NULL'
        if layer in meta['layers']:
            alpha = Image.open(os.path.join(src, meta['layers'][layer])).getchannel('A')
            if suffix == 'solid':
                for box in PORT_CLEAR.get(room, []):
                    alpha.paste(0, box)
                for box in PORT_FILL.get(room, []):
                    alpha.paste(255, box)
            bits = alpha.point(lambda v: 255 if v else 0).convert('1')
            with open(os.path.join(coldir, path), 'wb') as f:
                f.write(block_mask(bits.tobytes(), W, H))
    return meta, tiles, masks


def write_mask(proj, src, meta, layer, room, path):
    alpha = Image.open(os.path.join(src, meta['layers'][layer])).getchannel('A')
    bits = alpha.point(lambda v: 255 if v else 0).convert('1')
    with open(os.path.join(proj, 'romfs', 'col', path), 'wb') as f:
        f.write(block_mask(bits.tobytes(), *bits.size))
    return bits.tobytes()


def room_variant(out, src, var_src, proj, room, variant, meta, tiles, masks, warp_count, bg, ent_count):
    """A variant of a room: the tiles that change, its own collision if that
    changes, and its objects: the room's own in the same order (the index of an
    object is what the game keeps it by: the ones the variant hasn't become
    ENT_OTHER), then the ones it adds."""
    tag, star, smask, want, frames = variant
    cid = c_name(room)
    vmeta = json.load(open(os.path.join(var_src, 'room.json')))
    assert vmeta['origin'] == meta['origin'] and vmeta['size'] == meta['size'], room
    W, H = meta['size']
    ox, oy = meta['origin']
    gfx = os.path.join(proj, 'gfx')
    names = {(tx, ty, l): n for n, tx, ty, l in tiles}
    changed = 0
    for li, layer in enumerate(LAYERS):
        if layer not in vmeta['layers']:
            continue
        a = Image.open(os.path.join(src, meta['layers'][layer])).convert('RGBA') if layer in meta['layers'] else Image.new('RGBA', (W, H))
        b = Image.open(os.path.join(var_src, vmeta['layers'][layer])).convert('RGBA')
        for ty in range(0, H, TILE):
            for tx in range(0, W, TILE):
                pa, pb = a.crop((tx, ty, tx + TILE, ty + TILE)), b.crop((tx, ty, tx + TILE, ty + TILE))
                if pa.tobytes() == pb.tobytes():
                    continue
                names.pop((tx, ty, li), None)
                if pb.getbbox() is None:
                    continue
                name = f'{cid}_{layer[:-3].lower()}_{tag}_{tx // TILE}_{ty // TILE}'
                pb.save(os.path.join(gfx, name + '.png'), optimize=True)
                with open(os.path.join(gfx, name + '.t3s'), 'w') as f:
                    f.write(f'-f rgba8888 -z auto\n{name}.png\n')
                names[(tx, ty, li)] = name
                changed += 1
    vmasks = dict(masks)
    for layer, suffix in MASKS:
        if layer in frames and layer in vmeta['layers']:
            path = f'{cid}_{tag}_{suffix}.bin'
            base = open(os.path.join(proj, 'romfs', 'col', f'{cid}_{suffix}.bin'), 'rb').read()
            if write_mask(proj, var_src, vmeta, layer, room, path) != base:
                vmasks[suffix] = f'"romfs:/col/{path}"'
            else:
                os.remove(os.path.join(proj, 'romfs', 'col', path))
    stiles = sorted(names.items(), key=lambda kv: (kv[0][2], kv[0][1], kv[0][0]))
    key = lambda e: (e['type'], round(e['x']), round(e['y']), e['layer'])
    vkeys = {}
    for e in vmeta['entities']:
        vkeys.setdefault(key(e), []).append(e)
    ents, gone = [], 0
    for e in meta['entities']:
        if vkeys.get(key(e)):
            ents.append(vkeys[key(e)].pop(0))
        else:
            ents.append(None)
            gone += 1
    extra = [e for v in vkeys.values() for e in v]
    # keep the order the variant has them in
    order = {id(e): i for i, e in enumerate(vmeta['entities'])}
    extra.sort(key=lambda e: order[id(e)])
    ents += extra
    out.append(f'// {room}, variant {tag}')
    out.append(f'static const RoomTile {cid}_{tag}_tiles[] = {{')
    out += [f'\t{{"{n}", {tx}, {ty}, {l}}},' for (tx, ty, l), n in stiles]
    out.append('};\n')
    out.append(f'static const RoomEntity {cid}_{tag}_entities[] = {{')
    room_entities[:] = [e for e in ents if e]
    for i, e in enumerate(ents):
        if e is None:
            o = meta['entities'][i]
            out.append(f'\t{{ENT_OTHER, {round(o["x"] + ox)}, {round(o["y"] + oy)}}}, // not in this variant: {o["type"].split("/")[-1]}')
        else:
            out.append(f'\t{{{kind_of(e)}, {round(e["x"] + ox)}, {round(e["y"] + oy)}{entity_fields(e)}}}, // {e["type"].split("/")[-1]}')
    out.append('};\n')
    print(f'{room}, variant {tag}: {changed} tiles changed, {gone} objects gone, {len(extra)} more objects'
          + (', own collision' if vmasks != masks else ''))
    return (f'\t{{{star}, {smask}, {want}, {{"{room}", {W}, {H}, {ox}, {oy}, {vmasks["solid"]}, {vmasks["semi"]},\n'
            f'\t {cid}_{tag}_tiles, {len(stiles)}, {cid}_{tag}_entities, {len(ents)},\n'
            f'\t {cid}_warps, {warp_count}, {{{bg}}}}}}},')


def main():
    xfl, proj, work = sys.argv[1:4]
    names = sys.argv[4:]
    x = XFL(xfl)
    all_rooms = sorted({k[:-len('BackGFX')] for k in x.linkage if k.endswith('BackGFX')}, key=inventory.room_key)
    if names[:1] == ['world']:
        names = [r for r in all_rooms if inventory.world(r) == names[1]]
    for r in names:
        if r not in all_rooms:
            raise SystemExit(f'unknown room {r}')
    print('rooms:', ' '.join(names))
    os.makedirs(work, exist_ok=True)
    os.makedirs(os.path.join(proj, 'gfx'), exist_ok=True)
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        dirs = dict(zip(names, pool.map(lambda r: render(xfl, work, r), names)))
        vlist = [(r, v) for r in names for v in VARIANTS.get(r, [])]
        var_dirs = dict(zip([(r, v[0]) for r, v in vlist], pool.map(lambda rv: render(xfl, work, rv[0], rv[1][4]), vlist)))

    funcs = inventory.functions(inventory.document_script(xfl))
    door_places = inventory.door_table(funcs)
    music_places = inventory.door_music_resets(funcs) | {'inCastle', 'outCastle'}
    out = ['// Rooms, generated by tools/export_rooms.py', '#include <stddef.h>', '#include "rooms.h"', '']

    scan_rooms.init(xfl)
    room_bgs = scan_rooms.backgrounds(xfl)
    bg_c = {}
    for name in sorted({n for r in names for n in room_bgs.get(r, {}).values()}):
        b = export_background(proj, name)
        if not b:
            continue
        cid, ox, oy, tiles = b
        bg_c[name] = cid
        out.append(f'// background "{name}"')
        out.append(f'static const RoomTile {cid}_tiles[] = {{')
        out += [f'\t{{"{n}", {tx}, {ty}, 0}},' for n, tx, ty in tiles]
        out.append('};')
        out.append(f'static const RoomBackground {cid} = {{"{name}", {ox}, {oy}, {cid}_tiles, {len(tiles)}}};\n')
        print(f'background {name}: {len(tiles)} tiles')
    table, star_table = [], []
    for room in names:
        cid = c_name(room)
        meta, tiles, masks = export_room(dirs[room], proj, room)
        ox, oy = meta['origin']
        src, zones = room_scripts_and_zones(x, room)
        warps = warps_from_script(room, src, zones)
        doors = doors_of(meta, door_places)
        for w in warps:
            if w['room'] not in names:
                print(f'  {room}: {w["name"]} leads to {w["room"]}, not exported')
        out.append(f'// {room}')
        out.append(f'static const RoomTile {cid}_tiles[] = {{')
        out += [f'\t{{"{n}", {tx}, {ty}, {l}}},' for n, tx, ty, l in tiles]
        out.append('};\n')
        out.append(f'static const RoomEntity {cid}_entities[] = {{')
        room_entities[:] = meta['entities']
        for e in meta['entities']:
            out.append(f'\t{{{kind_of(e)}, {round(e["x"] + ox)}, {round(e["y"] + oy)}{entity_fields(e)}}}, // {e["type"].split("/")[-1]}')
        out += ['\t' + e for e in PORT_ENTITIES.get(room, [])]
        out.append('};\n')
        out.append(f'static const RoomWarp {cid}_warps[] = {{')
        for w in warps:
            z = w['zone']
            (cx, rcx), (cy, rcy), (mx, rmx), (my, rmy) = w['vals']
            rel = [n for n, v in (('REL_CAM_X', rcx), ('REL_CAM_Y', rcy), ('REL_X', rmx), ('REL_Y', rmy)) if v]
            out.append(f'\t{{WARP_ZONE, {z[0] + ox:.0f}, {z[1] + oy:.0f}, {z[2] + ox:.0f}, {z[3] + oy:.0f}, "{w["room"]}", '
                       f'{c_str(w["out"])}, {c_str(w["in"])}, {cx:g}, {cy:g}, {mx:g}, {my:g}, '
                       f'{"|".join(rel) or 0}, {"|".join(w["flags"]) or 0}'
                       f'{", %g, %g" % w["clamp"] if w["clamp"] else ""}}}, // {w["name"]}')
        for d in doors:
            dx, dy = d['door'][0] + ox, d['door'][1] + oy
            out.append(f'\t{{WARP_DOOR, {dx:.0f}, {dy:.0f}, {dx:.0f}, {dy:.0f}, "{d["room"]}", NULL, "StarIn", '
                       f'{d["x"]:g}, {d["y"]:g}, {d["x"]:g}, {d["y"]:g}, 0, {"|".join(f for f, on in (("WARP_MUSIC", d["place"] in music_places), ("WARP_PIPE", d["pipe"])) if on) or 0}}}, // door "{d["place"]}"')
        extra = PORT_WARPS.get(room, [])
        out += ['\t' + w for w in extra]
        if not warps and not doors and not extra:
            out.append('\t{0},')
        out.append('};\n')
        W, H = meta['size']
        bgs = room_bgs.get(room, {})
        bg = ', '.join('&' + bg_c[bgs[k]] if bgs.get(k) in bg_c else 'NULL' for k in BG_KINDS)
        for v in VARIANTS.get(room, []):
            star_table.append(room_variant(out, dirs[room], var_dirs[(room, v[0])], proj, room, v, meta, tiles, masks,
                                           len(warps) + len(doors) + len(extra), bg, len(meta['entities'])))
        table.append(f'\t{{"{room}", {W}, {H}, {ox}, {oy}, {masks["solid"]}, {masks["semi"]},\n'
                     f'\t {cid}_tiles, {len(tiles)}, {cid}_entities, {len(meta["entities"]) + len(PORT_ENTITIES.get(room, []))},\n'
                     f'\t {cid}_warps, {len(warps) + len(doors) + len(extra)}, {{{bg}}}}},')
        print(f'{room}: {W}x{H}, {len(tiles)} tiles, {len(meta["entities"])} objects, '
              f'{len(warps)} warps, {len(doors)} doors')
    out.append('const Room rooms[] = {')
    out += table
    out.append('};\n')
    out.append('const int room_count = sizeof(rooms) / sizeof(rooms[0]);\n')
    out.append('// rooms that look different for a star: used instead of rooms[] when it is picked')
    out.append('const StarRoom star_rooms[] = {')
    out += star_table or ['\t{0},']
    out.append('};\n')
    out.append(f'const int star_room_count = {len(star_table)};')
    with open(os.path.join(proj, 'source', 'rooms.c'), 'w') as f:
        f.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    main()
