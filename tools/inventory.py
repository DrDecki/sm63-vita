"""Inventory of the whole game, from the cache written by scan_rooms.py:
rooms per world, object and enemy types by frequency, and how rooms connect.

usage: inventory.py <xfl_dir> <rooms.json> <out.md>
"""
import sys, os, re, json, collections
from lxml import etree

NS = '{http://ns.adobe.com/xfl/2008/}'

# what the port already handles (export_3ds.py kinds); "partial" = shown but not usable
DONE = {
    'Gold Coin Code': 'done', 'Red Coin Code': 'done', 'Star Coin Code': 'done',
    'Shine Sprite Clip': 'done', 'Coded Sign': 'done', 'Breakable Orange Box': 'done',
    'Small Water Bottle Clip': 'done', 'Squirt Nozzle Box Clip': 'done',
    'Goomba': 'done', 'Bomb omb Code': 'done', 'Turbo Nozzle Box Clip': 'partial',
}

WORLDS = [
    (r'^C-|^Castle$', 'C', 'Castle'),
    (r'^1-', '1', 'Bob-omb Battlefield'), (r'^2-', '2', "Snowman's Land"),
    (r'^3-', '3', 'Hazy Maze Cave'), (r'^4-', '4', "Boo's Mansion"),
    (r'^5-', '5', 'Lethal Lava Land'), (r'^6-', '6', 'Tall Tall Mountain'),
    (r'^7-', '7', 'Rainbow Ride'), (r'^8-E', '8E', 'Storyline stars (tutorials, Bowser traps)'),
    (r'^8-', '8', "Bowser's Castle"), (r'^9-', '9', 'Secret stars'),
    (r'^M\d', 'M', 'Mini courses'), (r'^BC-', 'BC', 'BC rooms'), (r'^K-', 'K', 'K rooms'),
    (r'', 'X', 'Not part of the game (level designer, beta, game over...)'),
]
NOT_GAME = ('LDItem', 'LDTile', 'LevelDesigner', 'Level1', 'SlingStar', 'GameOver')
CALL = re.compile(r'_root\.(changecourse|StartChar|StartNewCourse|DoorTrasition|gotoCourseSelect|gotoMiniCourseSelect|Start\w+)\s*\(([^;]*)\)\s*;')


def world(room):
    if room in NOT_GAME:
        return 'X'
    for pat, key, _ in WORLDS:
        if re.search(pat, room):
            return key
    return 'X'


def room_key(r):
    return [int(p) if p.isdigit() else p for p in re.split(r'(\d+)', r)]


def num(s):
    s = s.strip()
    return str(round(eval(s))) if re.fullmatch(r'[-+*/ .\d()]+', s) else s


def args(s):
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch == ',' and depth == 0:
            out.append(cur.strip()); cur = ''; continue
        depth += ch in '(['
        depth -= ch in ')]'
        cur += ch
    if cur.strip():
        out.append(cur.strip())
    return [a.strip('"') for a in out]


def destination(fn, a):
    """where a call sends Mario: (room, 'x, y') or a description"""
    if fn == 'changecourse' and len(a) >= 6:
        return a[1], f'{num(a[4])}, {num(a[5])}'
    if fn == 'StartChar' and len(a) >= 5:
        return a[0], f'{num(a[3])}, {num(a[4])}'
    if fn == 'StartNewCourse' and a:
        return a[0], '0, 0'
    if fn == 'gotoCourseSelect':
        return f'{a[0]}-1', 'star select, then 0, 0'
    if fn == 'gotoMiniCourseSelect':
        return f'M{a[0]}-1', 'star select, then 0, 0'
    return None


def document_script(root):
    doc = etree.parse(os.path.join(root, 'DOMDocument.xml'))
    return '\n'.join(''.join(s.itertext()) for s in doc.iter(NS + 'script'))


def functions(src):
    """_root.Name = function (...) { body } for every function of the main timeline"""
    out = {}
    for m in re.finditer(r'_root\.(\w+)\s*=\s*function\s*\([^)]*\)\s*\{', src):
        i, depth = m.end(), 1
        while depth and i < len(src):
            depth += {'{': 1, '}': -1}.get(src[i], 0)
            i += 1
        out.setdefault(m.group(1), src[m.end():i - 1])
    return out


def resolve(fn, a, funcs, seen=()):
    d = destination(fn, a)
    if d or fn not in funcs or fn in seen:
        return d
    for m in CALL.finditer(funcs[fn]):
        d = resolve(m.group(1), args(m.group(2)), funcs, seen + (fn,))
        if d:
            return d
    return None


def door_table(funcs):
    body = funcs.get('DoorTrasition', '')
    table = {}
    parts = re.split(r'doorplace\s*==\s*"([^"]+)"', body)
    for place, block in zip(parts[1::2], parts[2::2]):
        for m in CALL.finditer(block):
            d = resolve(m.group(1), args(m.group(2)), funcs)
            if d:
                table.setdefault(place, d)
                break
    return table


def door_music_resets(funcs):
    """doorplaces whose changecourse() starts the room's music over (resetmusic = true)"""
    body = re.sub(r'//[^\n]*', '', funcs.get('DoorTrasition', ''))
    parts = re.split(r'doorplace\s*==\s*"([^"]+)"', body)
    out = set()
    for place, block in zip(parts[1::2], parts[2::2]):
        block = block.split('} else if')[0]
        if re.search(r'changecourse\([^)]*,\s*true\s*\)', block):
            out.add(place)
    return out


_calls = {}
XFL = None


def symbol_calls(t):
    """room changes in an object's own frame scripts, skipping commented out lines"""
    if t not in _calls:
        _calls[t] = []
        path = XFL.symbols.get(t)
        if path and re.search(r'Painting|Picture|Pipe|Door|Warp', t, re.I):
            root = etree.parse(path).getroot()
            for sc in root.iter(NS + 'script'):
                txt = re.sub(r'//[^\n]*', '', ''.join(sc.itertext()))
                _calls[t] += [(m.group(1), args(m.group(2))) for m in CALL.finditer(txt)
                              if m.group(1) not in ('DoorTrasition',)]
    return _calls[t]


def short(t):
    return t.split('/')[-1].strip()


def category(t):
    if t.startswith('Enemies/Bosses'):
        return 'Bosses'
    if t.startswith('Enemies/'):
        return 'Enemies'
    if '/Collectables/' in t:
        return 'Collectables'
    if 'Various Platforms' in t or 'PL' in short(t).split():
        return 'Platforms'
    if t.startswith('Course Items-PL/') or t.startswith('Char/'):
        return 'Items and mechanisms'
    if t.startswith('Effects/'):
        return 'Effects'
    return 'Room-specific clips and others'


def room_list(rooms, n=12):
    rs = sorted(rooms, key=room_key)
    s = ', '.join(rs[:n])
    return s + (f' (+{len(rs) - n})' if len(rs) > n else '')


def main():
    root, cache, out = sys.argv[1], sys.argv[2], sys.argv[3]
    global XFL
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    global xflrender
    import xflrender
    XFL = xflrender.XFL(root)
    data = json.load(open(cache))
    rooms = data['rooms']
    src = document_script(root)
    funcs = functions(src)
    doors = door_table(funcs)

    L = []
    w = L.append
    game_rooms = [r for r in rooms if world(r) != 'X']
    ents = collections.Counter()
    for r in game_rooms:
        ents[r] = len([e for e in rooms[r].get('entities', []) if not e.get('zone')])
    w('# SM63 inventory\n')
    w(f'Generated by `tools/scan_rooms.py` and `tools/inventory.py` from the original XFL project.\n')
    w(f'- {len(game_rooms)} rooms in the game ({len(rooms) - len(game_rooms)} more outside of it)')
    w(f'- {sum(ents.values())} placed objects and enemies, {len(set(e["type"] for r in game_rooms for e in rooms[r].get("entities", []) if not e.get("zone")))} different types')
    multi = []
    for r in sorted(game_rooms, key=room_key):
        sym = rooms[r].get('symbols', {}).get('BackGFX')
        if sym and sym in XFL.symbols:
            n = xflrender.symbol_length(XFL, sym)
            code = ' '.join(''.join(sc.itertext()) for sc in XFL.symbol(sym).iter(NS + 'script'))
            if n > xflrender.stop_frame(XFL, sym) + 1 and re.search(r'Starnum|nextFrame|gotoAndStop', code):
                multi.append(r)
    w(f'- Only the frame each room shows first (its first `stop()`) is scanned. {len(multi)} rooms have other '
      f'frames, usually picked by the star being played (`if (_root.Starnum == 3) nextFrame();`), whose objects '
      f'are not counted here: ' + ', '.join(multi) + '.')
    w('- Sizes are the room bounds in pixels (union of the layers with a fixed size).')
    w('- Layers: the ones StartChar attaches and that have something in them. '
      'Bold ones are drawn, the others are only used with hitTest.\n')

    # rooms per world
    w('## Rooms per world\n')
    for pat, key, title in WORLDS:
        rs = sorted([r for r in rooms if world(r) == key], key=room_key)
        if not rs:
            continue
        w(f'### {title} ({len(rs)} rooms)\n')
        w('| Room | Size | Layers | Backgrounds | Objects |')
        w('|---|---|---|---|---|')
        for r in rs:
            v = rooms[r]
            if v.get('empty'):
                w(f'| {r} | empty | | | |'); continue
            b = v['bounds']
            lay = ', '.join(f'**{k}**' if k in ('BackGFX', 'FrontGFX', 'Water', 'Ice', 'Puddle') else k
                            for k in ('BackGFX', 'FrontGFX', 'Platforms', 'BPlatforms', 'Water', 'Lava', 'Ice', 'Puddle', 'Edge', 'CamEdge')
                            if k in v['extents'])
            bg = data['room_backgrounds'].get(r, {})
            bgs = ', '.join(f'{k}: {n}' for k, n in sorted(bg.items()))
            w(f'| {r} | {b[2]}×{b[3]} | {lay} | {bgs} | {ents.get(r, 0)} |')
        w('')

    # object types
    w('## Objects and enemies by frequency\n')
    w('Status: **done** = in the port, *partial* = shown but not usable yet. '
      'Counts are placements in game rooms.\n')
    by = collections.defaultdict(lambda: [0, set()])
    for r in game_rooms:
        for e in rooms[r].get('entities', []):
            if e.get('zone'):
                continue
            by[e['type']][0] += 1
            by[e['type']][1].add(r)
    cats = collections.defaultdict(list)
    for t, (n, rs) in by.items():
        cats[category(t)].append((n, t, rs))
    for c in ('Enemies', 'Bosses', 'Collectables', 'Items and mechanisms', 'Platforms', 'Effects', 'Room-specific clips and others'):
        if c not in cats:
            continue
        items = sorted(cats[c], key=lambda x: (-x[0], short(x[1])))
        w(f'### {c} ({len(items)} types, {sum(i[0] for i in items)} placements)\n')
        w('| Type | Count | Rooms | Status |')
        w('|---|---|---|---|')
        for n, t, rs in items:
            st = DONE.get(short(t), '')
            st = '**done**' if st == 'done' else ('*partial*' if st else '')
            w(f'| {short(t)} | {n} | {room_list(rs)} | {st} |')
        w('')
    z = collections.Counter()
    for r in game_rooms:
        for e in rooms[r].get('entities', []):
            if e.get('zone'):
                z[short(e['type'])] += 1
    w('Invisible zones (warps, triggers): ' + ', '.join(f'{t} ×{n}' for t, n in z.most_common()) + '\n')

    # links
    w('## How rooms connect\n')
    w('Mario positions are in the destination room\'s coordinates (where the original places "Char").\n')
    w('### Entry points\n')
    w('- Paintings in the castle call `gotoCourseSelect(n)` / `gotoMiniCourseSelect(n)`; '
      'after the star select, `StartNewCourse(n + "-1")` puts Mario at 0, 0 of room `n-1` (`Mn-1` for mini courses).')
    for name in ('StartInsideofCastle', 'StartBombombBattlefield', 'StartHazyMazeCave', 'StartLevel1', 'ReturnToCastle'):
        if name in funcs:
            d = resolve(name, [], funcs)
            if d:
                w(f'- `{name}()` → {d[0]} at {d[1]}')
    w('')
    w('### Exits per room\n')
    w('| Room | Exit | Where | Goes to | Mario at |')
    w('|---|---|---|---|---|')
    reached = collections.defaultdict(set)
    for r in sorted(game_rooms, key=room_key):
        v = rooms[r]
        zones = {e.get('instance'): e for e in v.get('entities', []) if e.get('instance')}
        rows = []
        # warps in the room's own frame scripts ("if (warpnum == 2) changecourse(...)")
        for k, scripts in v.get('scripts', {}).items():
            for s in scripts:
                for m in CALL.finditer(s):
                    d = resolve(m.group(1), args(m.group(2)), funcs)
                    if not d:
                        continue
                    before = s[:m.start()]
                    wn = re.findall(r'warpnum\s*==\s*(\d+)', before[-400:])
                    label = f'warp{wn[-1]}' if wn else 'script'
                    z = zones.get(label)
                    where = f'{z["x"]:.0f}, {z["y"]:.0f}' if z else ''
                    rows.append((label, where, d))
        # doors and objects with a destination in their settings or code
        for e in v.get('entities', []):
            s = e.get('script', '')
            dp = re.findall(r'^\s*doorplace\s*=\s*"([^"]+)"', s, re.M)
            if dp:
                place = dp[-1]
                if place == 'XY':
                    px = re.search(r'placeX\s*=\s*(-?[\d.]+)', s); py = re.search(r'placeY\s*=\s*(-?[\d.]+)', s)
                    d = (r, f'{px.group(1) if px else "?"}, {py.group(1) if py else "?"}')
                else:
                    d = doors.get(place, (f'"{place}" (unknown)', ''))
                rows.append((f'{short(e["type"])} "{place}"', f'{e["x"]:.0f}, {e["y"]:.0f}', d))
                continue
            for m in CALL.finditer(s):
                d = resolve(m.group(1), args(m.group(2)), funcs)
                if d:
                    rows.append((short(e['type']), f'{e["x"]:.0f}, {e["y"]:.0f}', d))
            # or in the object's own timeline (paintings, pipes...)
            for m in symbol_calls(e['type']):
                d = resolve(m[0], m[1], funcs)
                if d:
                    rows.append((short(e['type']), f'{e["x"]:.0f}, {e["y"]:.0f}', d))
        seen = set()
        for label, where, d in rows:
            key = (label, where, d)
            if key in seen:
                continue
            seen.add(key)
            reached[d[0]].add(r)
            w(f'| {r} | {label} | {where} | {d[0]} | {d[1]} |')
    w('')
    unreached = [r for r in sorted(game_rooms, key=room_key) if r not in reached and not re.fullmatch(r'M?\d-1', r)]
    w('Rooms no exit above leads to (entered from code elsewhere, e.g. paintings, stars or cutscenes): '
      + ', '.join(unreached) + '\n')

    w('### Door places used by DoorTrasition()\n')
    w(', '.join(f'`{p}` → {d[0]} ({d[1]})' for p, d in sorted(doors.items())) + '\n')

    with open(out, 'w') as f:
        f.write('\n'.join(L))


if __name__ == '__main__':
    main()
