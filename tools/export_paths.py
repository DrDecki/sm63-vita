#!/usr/bin/env python3
"""Clips moved along a motion guide, sampled for every frame, for source/path_table.h.

usage: export_paths.py <xfl_dir> <project_dir>

In Flash a motion tween on a layer under a guide layer moves the clip's
transformation point along the guide's stroke, from where its first keyframe
snaps onto it to where the next one does, at a speed eased by the tween's
acceleration (-100..100), and turns it with the stroke when "orient to path" is
on. Each frame of each path clip below is written as the guided clip's
registration point (its _x, _y in the path clip) and its rotation.
"""
import sys, os, math, re

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
import swf as SWF

NS = X.NS
# (C name, path clip, name of the guided layer)
PATHS = [
    ('path_3_3_sling', 'Course Clips/3-3 Sling Star Path', 'Layer 3'),
    ('path_6_5_sling', 'Course Clips/6-5 Sling Star Path', 'Layer 3'),
    ('path_bc_3_sling', 'BC-3SlingStar', 'Layer 3'),
    ('path_8_e5_3_sling', 'Course Clips/8 - Storyline Stars/8-E5-3 Sling Star Path', 'Layer 3'),
    ('path_5_1_sling', 'Course Clips/5 - Lethal Lava Land/Front-Back (1,4)/5-1 Sling Star Path', 'Layer 3'),
    ('path_3_5_carpet', 'Course Clips/3 - Hazy Maze Cave/Areas 3-3, 3-4 & 3-5/3-5 Carpet', 'Layer 3'),
    ('path_7_1_carpet1', 'Course Clips/7 - Rainbow Ride/7-1 Carpet 1', 'Layer 1'),
    ('path_7_1_carpet2', 'Course Clips/7 - Rainbow Ride/7-1 Carpet 2', 'Layer 3'),
    ('path_7_3_carpet', 'Course Clips/7-3 Carpet', 'Layer 3'),
    ('path_7_3_entrance', 'Course Clips/7-3 Carpet Entrace', 'Layer 3'),  # no guide: tweens only
    ('path_7_4_carpet', 'Course Clips/7-4 Carpet', 'Layer 3'),
    ('path_7_2_block', 'Course Clips/7 - Rainbow Ride/7-2 Moving Block', 'Layer 1'),
    ('path_8_10_carpet', 'Course Clips/8-10 Carpet Platform', 'Layer 3'),
    ('path_m3_2_carpet', 'Course Clips/M - Mini Courses/M3 - Tick Tock Clock/M3-2 Carpet PL Path', 'Layer 1'),
    ('path_9_08_flight', 'Course Clips/9 - Secret Stars/9-08 Kamek (Lava Battle)/9-08 Flight Path', 'Layer 3'),
]


def ease(t, acc):
    # Flash's classic ease, as the compiled SWF has it: a negative "acceleration"
    # starts fast and slows down (ease out), a positive one speeds up (ease in)
    return t - acc / 100.0 * t * (1 - t)


def polylines(frame):
    """the guide's strokes as polylines (quadratics cut in 16)"""
    segs = []
    for e in frame.iter(NS + 'Edge'):
        if not e.get('strokeStyle'):
            continue
        segs += X.parse_edges(e.get('edges') or '')
    pts_segs = []
    for s in segs:
        if s[0] == 'L':
            pts_segs.append([s[1], s[2]])
        else:
            p0, c, p1 = s[1], s[2], s[3]
            pts_segs.append([((1 - u) ** 2 * p0[0] + 2 * (1 - u) * u * c[0] + u * u * p1[0],
                              (1 - u) ** 2 * p0[1] + 2 * (1 - u) * u * c[1] + u * u * p1[1])
                             for u in (k / 16 for k in range(17))])
    # join the pieces end to end into one line (Flash stores them in any order)
    key = lambda p: (round(p[0], 1), round(p[1], 1))
    line = pts_segs.pop(0)
    while pts_segs:
        for i, s in enumerate(pts_segs):
            if key(s[0]) == key(line[-1]):
                line += s[1:]
            elif key(s[-1]) == key(line[-1]):
                line += s[::-1][1:]
            elif key(s[-1]) == key(line[0]):
                line = s + line[1:]
            elif key(s[0]) == key(line[0]):
                line = s[::-1] + line[1:]
            else:
                continue
            pts_segs.pop(i)
            break
        else:
            break  # a piece that doesn't join: left out
    return line


def arc(line):
    out = [0.0]
    for a, b in zip(line, line[1:]):
        out.append(out[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    return out


def nearest(line, lens, p):
    best = (1e18, 0.0)
    for i, (a, b) in enumerate(zip(line, line[1:])):
        dx, dy = b[0] - a[0], b[1] - a[1]
        l2 = dx * dx + dy * dy
        u = 0 if l2 == 0 else max(0, min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l2))
        q = (a[0] + dx * u, a[1] + dy * u)
        d = math.hypot(q[0] - p[0], q[1] - p[1])
        if d < best[0]:
            best = (d, lens[i] + (lens[i + 1] - lens[i]) * u)
    return best


def at(line, lens, s):
    s = max(0, min(lens[-1], s))
    for i in range(len(line) - 1):
        if lens[i + 1] >= s:
            u = 0 if lens[i + 1] == lens[i] else (s - lens[i]) / (lens[i + 1] - lens[i])
            a, b = line[i], line[i + 1]
            return (a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u), math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    a, b = line[-2], line[-1]
    return b, math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))


def sample(x, name, layer_name):
    root = x.symbol(name)
    layers = list(root.iter(NS + 'DOMLayer'))
    li = next(i for i, l in enumerate(layers) if l.get('name') == layer_name)
    pli = layers[li].get('parentLayerIndex')
    gframes = list(layers[int(pli)].find(NS + 'frames')) if pli is not None else []
    frames = list(layers[li].find(NS + 'frames'))
    length = max(int(f.get('index')) + int(f.get('duration', 1)) for f in frames)
    out = []
    for i in range(length):
        k = next(j for j, f in enumerate(frames) if int(f.get('index')) <= i < int(f.get('index')) + int(f.get('duration', 1)))
        f = frames[k]
        el = f.find(NS + 'elements/' + NS + 'DOMSymbolInstance')
        if el is None:
            out.append(None)
            continue
        m0 = X.matrix_of(el)
        rot0 = math.degrees(math.atan2(m0.yx, m0.xx))
        p0 = (m0.x0, m0.y0)
        nxt = frames[k + 1] if k + 1 < len(frames) else None
        e1 = nxt.find(NS + 'elements/' + NS + 'DOMSymbolInstance') if nxt is not None else None
        if f.get('tweenType') != 'motion' or e1 is None or i == int(f.get('index')):
            out.append((p0[0], p0[1], rot0))
            continue
        t = ease((i - int(f.get('index'))) / int(f.get('duration', 1)), float(f.get('acceleration', 0)))
        m1 = X.matrix_of(e1)
        p1 = (m1.x0, m1.y0)
        rot1 = math.degrees(math.atan2(m1.yx, m1.xx))
        g = next((gf for gf in gframes if int(gf.get('index')) <= int(f.get('index')) < int(gf.get('index')) + int(gf.get('duration', 1))), None)
        line = polylines(g) if g is not None and g.find('.//' + NS + 'Edge') is not None else None
        if line and len(line) > 1:
            lens = arc(line)
            d0, s0 = nearest(line, lens, p0)
            d1, s1 = nearest(line, lens, p1)
            if d0 < 2 and d1 < 2:
                (px, py), ang = at(line, lens, s0 + (s1 - s0) * t)
                if f.get('motionTweenOrientToPath') == 'true':
                    _, ang0 = at(line, lens, s0)
                    if s1 < s0:
                        ang0 += 180
                        ang += 180
                    rot = rot0 + ((ang - ang0 + 180) % 360 - 180)
                else:
                    rot = rot0 + ((rot1 - rot0 + 180) % 360 - 180) * t
                out.append((px, py, rot))
                continue
        out.append((p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t,
                    rot0 + ((rot1 - rot0 + 180) % 360 - 180) * t))
    return out


def from_swf(xfl, fr):
    """the frames as the compiled SWF has them, when it's there (the guide and the
    easing worked out above are close; the SWF is what Flash really played)"""
    path = SWF.swf_path(xfl)
    k = next((i for i, p in enumerate(fr) if p is not None), None)
    if not path or k is None:
        return fr
    keys = [i for i, p in enumerate(fr) if p is not None]
    hit = SWF.find(path, len(fr), [(i, round(fr[i][0] * 20), round(fr[i][1] * 20)) for i in (keys[0], keys[-1])])
    if not hit:
        print('  (not found in the SWF: guide used)')
        return fr
    sid, depth = hit
    out = []
    for f in SWF.sprites(path)[sid]:
        m = f.get(depth)
        out.append(None if m is None else (m[4] / 20, m[5] / 20, math.degrees(math.atan2(m[1], m[0]))))
    return out


def main():
    xfl, proj = sys.argv[1], sys.argv[2]
    x = X.XFL(xfl)
    L = ['// Clips moved along a motion guide, generated by tools/export_paths.py', '#pragma once',
         '#include <3ds/types.h>', '',
         '// a frame: the guided clip\'s _x, _y in twips (1/20 pixel, as Flash keeps them) and its',
         '// _rotation (x10) in the path clip; hidden: none there',
         '#define PATH_UNIT 20.0f',
         'typedef struct { s32 x, y; s16 rot; u8 hidden; } PathFrame;', '']
    for cname, name, layer in PATHS:
        fr = sample(x, X.norm(name), layer)
        fr = from_swf(xfl, fr)
        L.append(f'// "{name.split("/")[-1]}"')
        L.append(f'#define {cname.upper()}_COUNT {len(fr)}')
        L.append(f'static const PathFrame {cname}[{len(fr)}] = {{')
        row = ['{0, 0, 0, 1}' if p is None else f'{{{round(p[0] * 20)}, {round(p[1] * 20)}, {round(p[2] * 10)}, 0}}' for p in fr]
        for j in range(0, len(row), 8):
            L.append('\t' + ', '.join(row[j:j + 8]) + ',')
        L.append('};')
        print(cname, len(fr), 'frames; start', fr[1] if fr[0] is None else fr[0], 'end', fr[-1])
    with open(os.path.join(proj, 'source', 'path_table.h'), 'w') as f:
        f.write('\n'.join(L) + '\n')


if __name__ == '__main__':
    main()
