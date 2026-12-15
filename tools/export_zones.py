#!/usr/bin/env python3
"""The wind zones of the rooms, for source/zone_table.c.

usage: export_zones.py <xfl_dir> <project_dir> <room>...

Some invisible clips of a BackGFX ("Blank Movieclip") push Mario while his body
touches them (hitTest of their bounding boxes), each with its own
onClipEvent(enterFrame): Tall Tall Mountain's updrafts and launchers. What
their scripts do, on the frame the room stops on:
    [if air / Water / yspeed < 0 / yspeed <= 3]
    yspeed = groundFriction(yspeed, a, b); yspeed -= d; xspeed += d; Power += 3;
    fallcount = 0; gravity *= k (until he leaves); xspeed = Math.random()*w - o;
    yspeed = v
A script with "if (... yspeed <= 3 ...) {A} else if (...) {B}" is two zones.
Also the clips on the frames before the stop (1-2 for most rooms), only there for
those frames: launchers that throw Mario up as he comes in from below (3-4 from
3-2, 6-4...); and the clips that move the room's respawn point
(StartClip._x = restartN._x), on any frame up to the stop.
Also the conveyor belts of Tick Tock Clock (ZONE_CONVEYOR: they carry Mario's
feet, Char._x += n, and throw him with xspeed += n as he leaves them).
The scripts that only move the camera (CameraZoom) are export_camera.py's, and
those for the water (Char.Water) export_water.py's currents.
Coordinates are those of the ActionScript code (the room's origin at 0, 0).
"""
import sys, os, re

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
from export_rooms import zone_rect, BLANK

NUM = r'(-?[\d.]+)'


def parse(body):
    z = {'gfa': 0, 'gfb': 1, 'gxa': 0, 'gxb': 1, 'dy': 0, 'dx': 0, 'power': 0, 'fall0': False, 'grav': 1,
         'setx': False, 'rx': 0, 'ox': 0, 'sety': False, 'vy': 0, 'restart': None}
    body = '\n'.join(l.split('//')[0] for l in body.split('\n'))
    m = re.search(r'Char\.yspeed = _root\.groundFriction\(_root\.Course\.Char\.yspeed, ' + NUM + ', ' + NUM + r'\)', body)
    if m:
        z['gfa'], z['gfb'] = float(m.group(1)), float(m.group(2))
    # the same on xspeed (1-3's winds, 8-6, 9-10-2's current)
    m = re.search(r'Char\.xspeed = _root\.groundFriction\(_root\.Course\.Char\.xspeed, ' + NUM + ', ' + NUM + r'\)', body)
    if m:
        z['gxa'], z['gxb'] = float(m.group(1)), float(m.group(2))
    for axis in 'xy':
        for sign, v in re.findall(r'Char\.%sspeed ([-+])= ' % axis + r'([\d.]+)', body):
            z['d' + axis] += (-1 if sign == '-' else 1) * float(v)
    m = re.search(r'Char\.xspeed = Math\.random\(\)\*' + NUM + '-' + NUM, body)
    if m:
        z['setx'], z['rx'], z['ox'] = True, float(m.group(1)), float(m.group(2))
    m = re.search(r'Char\.xspeed = ' + NUM + r'\+Math\.random\(\)\*' + NUM, body)
    if m:  # 9-10-2: -5+Math.random()*4
        z['setx'], z['rx'], z['ox'] = True, float(m.group(2)), -float(m.group(1))
    m = re.search(r'Char\.xspeed = ' + NUM + r'(?![\d.*])', body)
    if m and not z['setx']:
        z['setx'], z['rx'], z['ox'] = True, 0.0, -float(m.group(1))
    m = re.search(r'StartClip\._x = _root\.Course\.BackGFX\.(\w+)\._x', body)
    if m:
        z['restart'] = m.group(1)
    # 8-E5-3: the point itself (StartClip._y = 63; StartClip._x = -1337)
    mx = re.search(r'StartClip\._x = ' + NUM + r'\s*;', body)
    my = re.search(r'StartClip\._y = ' + NUM + r'\s*;', body)
    if mx and my:
        z['restart'] = (float(mx.group(1)), float(my.group(1)))
    m = re.search(r'Char\.yspeed = ' + NUM + r'\s*;?\s*(?:$|\n|_root|\})', body)
    if m:
        z['sety'], z['vy'] = True, float(m.group(1))
    m = re.search(r'_root\.Power \+= ' + NUM, body)
    if m:
        z['power'] = float(m.group(1))
    z['fall0'] = 'fallcount = 0' in body
    m = re.search(r'_root\.gravity \*= ' + NUM, body)
    if m:
        z['grav'] = float(m.group(1))
    return z


def block(src, start):
    i = src.index('{', start) + 1
    depth, j = 1, i
    while depth:
        depth += {'{': 1, '}': -1}.get(src[j], 0)
        j += 1
    return src[i:j - 1], j


def zones(x, room):
    name = x.linkage[room + 'BackGFX']
    frame = X.stop_frame(x, name)
    out = []
    named = {}
    for el in x.symbol(name).iter(X.NS + 'DOMSymbolInstance'):
        if el.get('name'):
            m = el.find(X.NS + 'matrix/' + X.NS + 'Matrix')
            named[el.get('name')] = (float(m.get('tx', 0)), float(m.get('ty', 0))) if m is not None else (0.0, 0.0)
    for layer in x.symbol(name).iter(X.NS + 'DOMLayer'):
        for fr in (layer.find(X.NS + 'frames') if layer.find(X.NS + 'frames') is not None else []):
            i, d = int(fr.get('index', 0)), int(fr.get('duration', 1))
            if i > frame:
                continue
            f0, f1 = (i, i + d - 1) if i + d <= frame else (0, 9999)
            for el in fr.iter(X.NS + 'DOMSymbolInstance'):
                code = el.find(X.NS + 'Actionscript/' + X.NS + 'script')
                if X.norm(el.get('libraryItemName')) != BLANK or code is None:
                    continue
                s = code.text
                # Tick Tock Clock's conveyor belts: while his feet are in it on the
                # ground, Char._x += n (landon); when he leaves it, xspeed += n
                c = re.search(r'Char\._x ([-+])= ([\d.]+)', s)
                if 'landon' in s and 'Char.charClip.feet' in s and c:
                    z = parse('')
                    z['dx'] = (-1 if c.group(1) == '-' else 1) * float(c.group(2))
                    z['frames'] = (f0, f1)
                    out.append((zone_rect(el), ['ZONE_CONVEYOR'], z))
                    continue
                if 'Char.charClip.body' not in s or 'Char.Water' in s or 'warp' in s:
                    continue
                if not re.search(r'Char\.(x|y)speed|_root\.gravity|StartClip', s):
                    continue
                if f1 != 9999 and not re.search(r'Char\.(x|y)speed = |StartClip', s):
                    continue
                rect = zone_rect(el)
                m = re.search(r'onClipEvent\s*\(\s*enterFrame\s*\)', s)
                body, _ = block(s, m.end())
                # the conditions of the hitTest's if, and an "else if"
                ifs = list(re.finditer(r'(?:else\s+)?if\s*\(([^{]*?)\)\s*\{', body))
                first = next((f for f in ifs if 'hitTest' in f.group(1)), None)
                if first is None:
                    continue
                inner, end = block(body, first.start())
                cond = first.group(1)
                flags = []
                if 'air == true' in cond:
                    flags.append('ZONE_AIR')
                if 'yspeed<=3' in cond.replace(' ', ''):
                    flags.append('ZONE_SLOW')
                if 'yspeed<0' in cond.replace(' ', ''):
                    flags.append('ZONE_RISING')
                # ifs on the speed inside the hitTest's block: all of it under
                # "if (yspeed>-2)" (9-05's updraft: it only slows him down to
                # -2), or an "if (yspeed<0) {...}" after the rest (a second zone,
                # looked at once the first has pushed him)
                after = []
                sp = r'if\s*\(\s*_root\.Course\.Char\.yspeed\s*([<>]=?)\s*(-?[\d.]+)\s*\)\s*\{'
                w = re.match(r'\s*' + sp, inner)
                if w:
                    whole, wend = block(inner, w.start())
                    if inner[wend:].strip() == '' and (w.group(1), w.group(2)) == ('>', '-2'):
                        flags.append('ZONE_ABOVE_M2')
                        inner = whole
                for n in list(re.finditer(sp, inner))[::-1]:
                    if (n.group(1), n.group(2)) != ('<', '0'):
                        continue  # M1-2's sand: yspeed *= k, not a wind zone
                    sub, send = block(inner, n.start())
                    after.insert(0, sub)
                    inner = inner[:n.start()] + inner[send:]
                z = parse(inner)
                if isinstance(z['restart'], str):
                    # 8-13 to 8-15's warp1 moves StartClip to a restart3 they
                    # don't have (undefined, so it stays where it is)
                    z['restart'] = named.get(z['restart'])
                z["frames"] = (f0, f1)
                out.append((rect, flags, z))
                for sub in after:
                    z3 = parse(sub)
                    z3["frames"] = (f0, f1)
                    out.append((rect, [f for f in flags if f != 'ZONE_RISING'] + ['ZONE_RISING'], z3))
                rest = body[end:]
                e = re.match(r'\s*else\s+if\s*\(([^{]*?)\)\s*\{', rest)
                if e and 'hitTest' in e.group(1):
                    inner2, _ = block(rest, 0)
                    f2 = ['ZONE_AIR'] if 'air == true' in e.group(1) else []
                    if 'ZONE_SLOW' in flags:
                        f2.append('ZONE_FAST')
                    z2 = parse(inner2)
                    z2["frames"] = (f0, f1)
                    out.append((rect, f2, z2))
    return out


def fl(v):
    s = f'{v:.5g}'
    return s + ('f' if '.' in s or 'e' in s else '.0f')


def main():
    xfl, proj, rooms = sys.argv[1], sys.argv[2], sys.argv[3:]
    x = X.XFL(xfl)
    L = ['// Wind zones, launchers and respawn points, generated by tools/export_zones.py', '#include "zones.h"', '', 'const WindZone wind_zones[] = {']
    n = 0
    for room in rooms:
        for (x0, y0, x1, y1), flags, z in zones(x, room):
            if not (z['gfa'] or z['gxa'] or z['dx'] or z['dy'] or z['setx'] or z['sety'] or z['power'] or z['fall0'] or z['grav'] != 1 or z['restart']):
                continue  # a camera zone (export_camera.py)
            L.append(f'\t{{"{room}", {fl(x0)}, {fl(y0)}, {fl(x1)}, {fl(y1)}, {"|".join(flags) or "0"}, '
                     f'{fl(z["gfa"])}, {fl(z["gfb"])}, {fl(z["dx"])}, {fl(z["dy"])}, '
                     f'{"true" if z["setx"] else "false"}, {fl(z["rx"])}, {fl(z["ox"])}, '
                     f'{"true" if z["sety"] else "false"}, {fl(z["vy"])}, {fl(z["power"])}, '
                     f'{"true" if z["fall0"] else "false"}, {fl(z["grav"])}, {z["frames"][0]}, {z["frames"][1]}, '
                     f'{"true" if z["restart"] else "false"}, {fl((z["restart"] or (0, 0))[0])}, {fl((z["restart"] or (0, 0))[1])}, {fl(z["gxa"])}, {fl(z["gxb"])}}},')
            n += 1
        print(room, sum(1 for l in L if f'"{room}"' in l), 'zones')
    if not n:
        L.append('\t{0},')
    L += ['};', f'const int wind_zone_count = {n};', '']
    with open(os.path.join(proj, 'source', 'zone_table.c'), 'w') as f:
        f.write('\n'.join(L))


if __name__ == '__main__':
    main()
