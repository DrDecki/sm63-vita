"""Hold loops of the tiled films: python3 export_holds.py <xfl> <proj> [film...]

When a film stops on a frame (a message that waits for Z, or a plain stop()),
Flash goes on playing the movie clips in it: Kamek on his broom, the meteor's
lightning... (a graphic symbol stops with its parent). export_anim.py plays the
clips inside the film's own frames, so they froze while the film waited. This
adds, for each stop frame S, HOLD_LEN frames where the film stays on S and its
movie clips play on (export_anim.HOLD), after the film's own frames in
romfs:/film/<name>_parts.bin and <name>_frames[]; movie.c loops them while it
waits. No picture changes: a hold frame that needs a piece the film doesn't
have is an error (export the film again with export_anim.py then).

The film's own frames are computed again and must come out as the parts file
has them, so the film's tiles are left as they are."""
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_anim as E
import xflrender as X

HOLD_LEN = 64  # 2 seconds at 32 frames a second, then it loops
FILMS = ('kamekfilm', 'bowser3film', 'bowser2a')  # intro: not flattened; endingfilm, bowser2b: their holds need new pieces (export them again first)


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
    stops = sorted({f for f, t, box, aa, b, text in ev if (t == 'MSG' and aa) or t == 'STOP'})
    pieces, frames = E.collect(x, symbol, f0, f1, skip, [(S, HOLD_LEN) for S in stops])
    first = {}
    same = [first.setdefault((p[5], tuple(E.etree.tostring(e) for e in p[7])), i) for i, p in enumerate(pieces)]
    if len(pieces) + 1 != len(piece_first):
        sys.exit(f'{name}: {len(pieces)} pieces with the holds, {len(piece_first) - 1} in the film: export it again')
    frames = E.shared(pieces, frames, same)
    data, starts = pack(frames, piece_first)
    binpath = os.path.join(proj, 'romfs', 'film', name + '_parts.bin')
    old = open(binpath, 'rb').read()
    main = b''.join(data[:starts[nframes]])
    if old[:len(main)] != main or len(main) not in (len(old), int(re.search(r'#define %s_PARTS (\d+)' % N, src).group(1)) * 32):
        sys.exit(f'{name}: its own frames come out differently from {binpath}')
    open(binpath, 'wb').write(b''.join(data))
    src = re.sub(r'#define %s_PARTS \d+' % N, f'#define {N}_PARTS {len(data)}', src)
    body = ''.join('\t' + ', '.join(str(v) for v in starts[i:i + 16]) + ',\n' for i in range(0, len(starts), 16))
    src = re.sub(r'(// first part of each frame in %s_parts[^\n]*\n)?static const unsigned short %s_frames\[[^\]]*\] = \{.*?\n\};\n' % (name, name),
                 f'// first part of each frame in {name}_parts, then of the hold loops\n'
                 f'static const unsigned short {name}_frames[{N}_FRAMES + {N}_HOLDS * {N}_HOLD_LEN + 1] = {{\n{body}}};\n', src, flags=re.S)
    src = re.sub(r'// the frames where the film stops.*?\n#define %s_HOLD_LEN \d+\nstatic const unsigned short %s_holds\[[^\]]*\] = \{[^}]*\};\n' % (N, name), '', src, flags=re.S)
    hold = (f'\n// the frames where the film stops (a message waits for Z, or stop()): its movie\n'
            f'// clips play on there, in {N}_HOLD_LEN frames after the film\'s own (tools/export_holds.py)\n'
            f'#define {N}_HOLDS {len(stops)}\n#define {N}_HOLD_LEN {HOLD_LEN if stops else 0}\n')
    hold += f'static const unsigned short {name}_holds[{N}_HOLDS + 1] = {{ {", ".join(map(str, stops + [0xffff]))} }};\n'
    src = src.replace(f'#define {N}_SHEETS', hold.lstrip('\n') + f'#define {N}_SHEETS', 1)
    open(hpath, 'w').write(src)
    moving = sum(1 for i in range(len(stops)) for t in range(HOLD_LEN) if frames[nframes + i * HOLD_LEN + t] != frames[stops[i]])
    print(f'{name}: {len(stops)} stops {stops}, {moving} of {len(stops) * HOLD_LEN} hold frames move, parts {len(old) // 32} -> {len(data)}')


def main():
    x = X.XFL(sys.argv[1])
    for name in sys.argv[3:] or FILMS:
        holds(x, sys.argv[2], name)


if __name__ == '__main__':
    main()
