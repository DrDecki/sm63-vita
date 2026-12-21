"""Hold loops of the tiled films: python3 export_holds.py <xfl> <proj> [film...]

When a film stops on a frame (a message that waits for Z, or a plain stop()),
Flash goes on playing the movie clips in it: Kamek on his broom, the meteor's
lightning... (a graphic symbol stops with its parent). export_anim.py plays the
clips inside the film's own frames, so they froze while the film waited. This
adds, for each stop frame S, HOLD_LEN frames where the film stays on S and its
movie clips play on (export_anim.HOLD), in romfs:/film/<name>_holds.bin and
<name>_hold_frames[]; movie.c reads a stop's loop when the film gets there, and
loops it while it waits. No picture changes: a hold frame that needs a piece the film doesn't
have is an error (give it 'holds' in export_anim.ANIMS and export it again then).

The film's own frames are computed again and must come out as the parts file
has them, so the film's tiles are left as they are."""
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_anim as E
import xflrender as X

HOLD_LEN = E.HOLD_LEN
# intro: not flattened
FILMS = ('kamekfilm', 'bowser3film', 'bowser2a', 'bowser2b', 'endingfilm')


def pack(frames, piece_first):
    data, starts = [], []
    for parts in frames:
        starts.append(len(data))
        for pi, m, alpha in parts:
            if piece_first[pi] == piece_first[pi + 1]:
                continue
            vals = [float(f'{v:{p}}') for v, p in ((m.xx, '.5f'), (m.yx, '.5f'), (m.xy, '.5f'), (m.yy, '.5f'),
                                                  (m.x0, '.2f'), (m.y0, '.2f'), (alpha, '.3f'))]
            data.append(struct.pack('<H2x7f', pi, *vals))
    starts.append(len(data))
    return data, starts


def array(src, name):
    m = re.search(r'%s\[[^\]]*\] = \{(.*?)\n\};' % re.escape(name), src, re.S)
    return [int(v) for v in re.findall(r'\d+', m.group(1))]


def holds(x, proj, name):
    a = next(a for a in E.ANIMS if a[0] == name)
    _, symbol, f0, f1, skip, reduce, tiled, *rest = a
    E.OPTS.clear()
    E.OPTS.update(rest[0] if rest else {})
    hpath = os.path.join(proj, 'source', name + '_anim.h')
    src = open(hpath).read()
    N = name.upper()
    nframes = int(re.search(r'#define %s_FRAMES (\d+)' % N, src).group(1))
    piece_first = array(src, name + '_piece_tiles')
    ev = E.script_events(x, symbol, f0, f1, skip)
    stops = E.stops(ev)
    pieces, frames = E.collect(x, symbol, f0, f1, skip, [(S, HOLD_LEN) for S in stops])
    first = {}
    same = [first.setdefault((p[5], tuple(E.etree.tostring(e) for e in p[7])), i) for i, p in enumerate(pieces)]
    if len(pieces) + 1 != len(piece_first):
        sys.exit(f'{name}: {len(pieces)} pieces with the holds, {len(piece_first) - 1} in the film: export it again')
    frames = E.shared(pieces, frames, same)
    data, starts = pack(frames[:nframes], piece_first)
    parts = b''.join(data)
    binpath = os.path.join(proj, 'romfs', 'film', name + '_parts.bin')
    old = open(binpath, 'rb').read()
    if old[:len(parts)] != parts or starts != array(src, name + '_frames')[:nframes + 1]:
        sys.exit(f'{name}: its own frames come out differently from {binpath}')
    if len(old) > len(parts):  # a first version kept the loops after the film's parts
        open(binpath, 'wb').write(parts)
        src = re.sub(r'#define %s_PARTS \d+' % N, f'#define {N}_PARTS {len(data)}', src)
    body = ''.join('\t' + ', '.join(str(v) for v in starts[i:i + 16]) + ',\n' for i in range(0, len(starts), 16))
    src = re.sub(r'// first part of each frame in %s_parts[^\n]*\nstatic const unsigned short %s_frames\[[^\]]*\] = \{.*?\n\};\n' % (name, name),
                 f'// first part of each frame in {name}_parts\n'
                 f'static const unsigned short {name}_frames[{N}_FRAMES + 1] = {{\n{body}}};\n', src, flags=re.S)
    # the loops, one after the other; stops that show the same thing share theirs
    loops, first, table, n = {}, [], [], 0
    for i in range(len(stops)):
        ld, ls = pack(frames[nframes + i * HOLD_LEN:nframes + (i + 1) * HOLD_LEN], piece_first)
        ld = b''.join(ld)
        if ld not in loops:
            loops[ld] = n
            n += ls[-1]
        first.append(loops[ld])
        table.append(ls)
    open(os.path.join(proj, 'romfs', 'film', name + '_holds.bin'), 'wb').write(b''.join(loops))
    src = re.sub(r'// the frames where the film stops.*?(?=#define %s_SHEETS)' % N, '', src, flags=re.S)
    hold = (f'// the frames where the film stops (a message waits for Z, or stop()): its movie\n'
            f'// clips play on there, in loops of {N}_HOLD_LEN frames (tools/export_holds.py)\n'
            f'#define {N}_HOLDS {len(stops)}\n#define {N}_HOLD_LEN {HOLD_LEN}\n'
            f'static const unsigned short {name}_holds[{N}_HOLDS + 1] = {{ {", ".join(map(str, stops + [0xffff]))} }};\n'
            f'// where each loop starts in romfs:/film/{name}_holds.bin (AnimPart, as {name}_parts)\n'
            f'static const unsigned int {name}_hold_first[{N}_HOLDS] = {{ {", ".join(map(str, first))} }};\n'
            f'// first part of each frame of a loop, from the loop\'s start\n'
            f'static const unsigned short {name}_hold_frames[{N}_HOLDS][{N}_HOLD_LEN + 1] = {{\n'
            + ''.join('\t{ ' + ', '.join(map(str, t)) + ' },\n' for t in table) + '};\n')
    src = src.replace(f'#define {N}_SHEETS', hold + f'#define {N}_SHEETS', 1)
    open(hpath, 'w').write(src)
    print(f'{name}: {len(stops)} stops {stops}, {len(loops)} loops, {len(data)} parts, {n} in the loops')


def main():
    x = X.XFL(sys.argv[1])
    for name in sys.argv[3:] or FILMS:
        holds(x, sys.argv[2], name)


if __name__ == '__main__':
    main()
