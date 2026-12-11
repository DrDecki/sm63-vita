"""Samples the screen transitions played when Mario goes from a room to another
(Effects/Transitions in the XFL) into source/transitions.h.

usage: export_transitions.py <xfl_dir> <project_dir>

They are black shapes, shape-tweened over the 550x400 Flash stage. Each frame is
drawn at the 3DS top screen size (the stage is stretched to 400x240) and stored
as one covered span per pair of rows, which citro2d draws as rectangles.

The star wipes of the doors ("Blackout" closes, "StarIn" opens) are a star-shaped
hole in black, centred on the screen: they are drawn at the scale of the view
(400/550, not stretched, so the star keeps its shape) and stored as up to two
uncovered spans per pair of rows.
"""
import os, re, sys, math
import cairo
from xflrender import XFL, NS, Renderer, parse_num

# linkage ids used by the rooms' scripts
TRANSITIONS = ['righttransition', 'righttransition2', 'lefttransition', 'lefttransition2',
               'uptransition', 'uptransition2', 'downtransition', 'downtransition2']
STAGE_W, STAGE_H = 550, 400
W, H = 400, 240
ROW = 2
MORPH_SCALE = 256 / 20  # MorphShape points are in 1/256 of a twip


def pt(s):
    a, b = s.split(',')
    return parse_num(a.strip()) * MORPH_SCALE, parse_num(b.strip()) * MORPH_SCALE


def lerp(a, b, t):
    return a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t


def draw_morph(ctx, morph, t):
    for seg in morph.iter(NS + 'MorphSegment'):
        cur = lerp(pt(seg.get('startPointA')), pt(seg.get('startPointB')), t)
        ctx.move_to(*cur)
        for c in seg.iter(NS + 'MorphCurves'):
            p = lerp(pt(c.get('anchorPointA')), pt(c.get('anchorPointB')), t)
            if c.get('isLine') == 'true':
                ctx.line_to(*p)
            else:
                k = lerp(pt(c.get('controlPointA')), pt(c.get('controlPointB')), t)
                ctx.curve_to(cur[0] + 2/3*(k[0]-cur[0]), cur[1] + 2/3*(k[1]-cur[1]),
                             p[0] + 2/3*(k[0]-p[0]), p[1] + 2/3*(k[1]-p[1]), p[0], p[1])
            cur = p
        ctx.close_path()
    ctx.fill()


def ease(t, acc):
    # Flash's classic easing (-100..100), as the compiled SWF has it: a quadratic
    # blend; negative starts fast and slows down, positive speeds up
    return t - acc / 100.0 * t * (1 - t)


def runs(surf, vertical, line):
    """Covered runs of pixels along a row (or a column), at the middle of the line"""
    data, stride = surf.get_data(), surf.get_stride()
    line += ROW // 2
    n = H if vertical else W
    on = [data[i * stride + line] >= 128 if vertical else data[line * stride + i] >= 128 for i in range(n)]
    out, start = [], None
    for i, v in enumerate(on + [False]):
        if v and start is None:
            start = i
        elif not v and start is not None:
            out.append((start, i)); start = None
    return out


def sample(x, name):
    root = x.symbol(name)
    layers = list(root.iter(NS + 'DOMLayer'))
    length = max(int(f.get('index')) + int(f.get('duration') or 1) for L in layers for f in L.iter(NS + 'DOMFrame'))
    warp_at = None
    for L in layers:
        for f in L.iter(NS + 'DOMFrame'):
            s = f.find(NS + 'Actionscript')
            if s is not None and 'warpframe = true' in ''.join(s.itertext()):
                warp_at = int(f.get('index'))
    frames = []
    for i in range(length):
        surf = cairo.ImageSurface(cairo.FORMAT_A8, W, H)
        ctx = cairo.Context(surf)
        ctx.scale(W / STAGE_W, H / STAGE_H)
        ctx.translate(STAGE_W / 2, STAGE_H / 2)
        for L in layers:
            for f in L.iter(NS + 'DOMFrame'):
                k, d = int(f.get('index')), int(f.get('duration') or 1)
                if not k <= i < k + d:
                    continue
                morph = f.find(NS + 'MorphShape')
                if f.get('tweenType') == 'shape' and morph is not None and len(morph.find(NS + 'morphSegments')):
                    draw_morph(ctx, morph, ease((i - k) / d, float(f.get('acceleration') or 0)))
                else:
                    r = Renderer(x)
                    for sh in f.iter(NS + 'DOMShape'):
                        r.shape(ctx, sh)
        surf.flush()
        frames.append(surf)
    # one span per row for the side wipes, per column for the ones going up or down
    vertical = any(len(runs(s, False, r)) > 1 for s in frames for r in range(0, H, ROW))
    lines = (W if vertical else H) // ROW
    out = []
    for s in frames:
        spans = []
        for r in range(lines):
            rs = runs(s, vertical, r * ROW)
            if len(rs) > 1:
                raise SystemExit(f'{name}: more than one span on a line')
            spans.append(rs[0] if rs else (0, 0))
        out.append(spans)
    frames = out
    # the last frame removes the clip: nothing left to draw after it
    while frames and all(a == b for a, b in frames[-1]):
        frames.pop()
    return frames, warp_at, vertical


IRIS = ['StarIn', 'Blackout']
IRIS_HOLES = 2


def sample_iris(x, name):
    root = x.symbol(name)
    layers = list(root.iter(NS + 'DOMLayer'))
    length = max(int(f.get('index')) + int(f.get('duration') or 1) for L in layers for f in L.iter(NS + 'DOMFrame'))
    out = []
    for i in range(length):
        surf = cairo.ImageSurface(cairo.FORMAT_A8, W, H)
        ctx = cairo.Context(surf)
        ctx.translate(W / 2, H / 2)
        ctx.scale(W / STAGE_W, W / STAGE_W)
        drawn = False
        for L in layers:
            for f in L.iter(NS + 'DOMFrame'):
                k, d = int(f.get('index')), int(f.get('duration') or 1)
                if k <= i < k + d:
                    r = Renderer(x)
                    for sh in f.iter(NS + 'DOMShape'):
                        r.shape(ctx, sh)
                        drawn = True
        surf.flush()
        if not drawn:
            break  # the clip is removed
        data, stride = surf.get_data(), surf.get_stride()
        holes = []
        for r in range(0, H, ROW):
            row = [data[r * stride + c] < 128 for c in range(W)]
            spans, start = [], None
            for c, v in enumerate(row + [False]):
                if v and start is None:
                    start = c
                elif not v and start is not None:
                    spans.append((start, c)); start = None
            if len(spans) > IRIS_HOLES:
                raise SystemExit(f'{name}: frame {i} has {len(spans)} holes on a line')
            holes.append((spans + [(0, 0)] * IRIS_HOLES)[:IRIS_HOLES])
        out.append(holes)
    return out


def main():
    xfl, proj = sys.argv[1], sys.argv[2]
    x = XFL(xfl)
    out = ['// Screen transitions between rooms, generated by tools/export_transitions.py',
           '// For each frame, one covered span (start, end) per line of TRANSITION_LINE pixels:',
           '// rows of the top screen, or columns for the transitions that go up or down.',
           '#ifndef TRANSITIONS_H', '#define TRANSITIONS_H', '',
           f'#define TRANSITION_LINE {ROW}', '',
           'typedef struct {', '\tconst char *id;', '\tint length;    // frames, at the game\'s 32 fps',
           '\tint warpAt;    // frame that sets _root.warpframe, -1 if none',
           '\tint vertical;  // spans are columns', '\tint lines;     // spans per frame',
           '\tconst unsigned short *spans;', '} Transition;', '']
    table = []
    for t in TRANSITIONS:
        frames, warp_at, vertical = sample(x, x.linkage[t])
        c = 'tr_' + t
        lines = len(frames[0])
        out.append(f'static const unsigned short {c}[] = {{')
        for spans in frames:
            out.append('\t' + ', '.join(f'{a},{b}' for a, b in spans) + ',')
        out.append('};')
        table.append(f'\t{{"{t}", {len(frames)}, {warp_at if warp_at is not None else -1}, {int(vertical)}, {lines}, {c}}},')
        print(t, len(frames), 'frames, warp at', warp_at, 'vertical' if vertical else '')
    out += ['', 'static const Transition transitions[] = {'] + table + ['};', '']
    out += [f'// star wipes: for each frame, {IRIS_HOLES} uncovered spans (start, end) per line, (0, 0) for none',
            f'#define IRIS_HOLES {IRIS_HOLES}', '',
            'typedef struct {', '\tconst char *id;', '\tint length;', '\tconst unsigned short *holes;', '} Iris;', '']
    table = []
    for t in IRIS:
        frames = sample_iris(x, x.linkage[t])
        c = 'iris_' + t
        out.append(f'static const unsigned short {c}[] = {{')
        for holes in frames:
            out.append('\t' + ', '.join(f'{a},{b}' for line in holes for a, b in line) + ',')
        out.append('};')
        table.append(f'\t{{"{t}", {len(frames)}, {c}}},')
        print(t, len(frames), 'frames')
    out += ['', 'static const Iris irises[] = {'] + table + ['};', '', '#endif', '']
    with open(os.path.join(proj, 'source', 'transitions.h'), 'w') as f:
        f.write('\n'.join(out))


if __name__ == '__main__':
    main()
