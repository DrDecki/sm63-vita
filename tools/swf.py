"""The original's compiled SWF (Publish/Super_Mario_63_2010.swf in Runouw's repository):
the clips' placements frame by frame, as Flash computed them (tweens, easing, guides)."""
import zlib, struct, os

_cache = {}


def swf_path(xfl_dir):
    p = os.path.join(os.path.dirname(os.path.abspath(xfl_dir)), 'Publish', 'Super_Mario_63_2010.swf')
    return p if os.path.exists(p) else None


class _Bits:
    def __init__(self, d, p):
        self.d, self.p = d, p * 8

    def ub(self, n):
        v = 0
        for _ in range(n):
            v = (v << 1) | ((self.d[self.p >> 3] >> (7 - (self.p & 7))) & 1)
            self.p += 1
        return v

    def sb(self, n):
        v = self.ub(n)
        return v - (1 << n) if n and v & (1 << (n - 1)) else v


def _matrix(d, p):
    b = _Bits(d, p)
    a = dd = 1.0
    bb = c = 0.0
    if b.ub(1):
        n = b.ub(5); a = b.sb(n) / 65536; dd = b.sb(n) / 65536
    if b.ub(1):
        n = b.ub(5); bb = b.sb(n) / 65536; c = b.sb(n) / 65536
    n = b.ub(5)
    return (a, bb, c, dd, b.sb(n), b.sb(n))


def _tags(d, p, end):
    while p < end:
        h = struct.unpack_from('<H', d, p)[0]; p += 2
        code, ln = h >> 6, h & 63
        if ln == 63:
            ln = struct.unpack_from('<I', d, p)[0]; p += 4
        yield code, p, ln
        p += ln
        if code == 0:
            return


def sprites(path):
    """{sprite id: [frame: {depth: (a, b, c, d, tx, ty) in twips}]}"""
    if path in _cache:
        return _cache[path]
    data = open(path, 'rb').read()
    body = zlib.decompress(data[8:]) if data[:3] == b'CWS' else data[8:]
    p = ((5 + 4 * (body[0] >> 3)) + 7) // 8 + 4
    out = {}
    for code, q, ln in _tags(body, p, len(body)):
        if code != 39:
            continue
        sid = struct.unpack_from('<H', body, q)[0]
        frames, state = [], {}
        for c2, q2, l2 in _tags(body, q + 4, q + ln):
            if c2 == 1:
                frames.append(dict(state))
            elif c2 in (26, 70):
                fl = body[q2]; r = q2 + 1
                fl3 = 0
                if c2 == 70:
                    fl3 = body[r]; r += 1
                depth = struct.unpack_from('<H', body, r)[0]; r += 2
                if fl3 & 8:
                    while body[r]:
                        r += 1
                    r += 1
                if fl & 2:
                    r += 2
                if fl & 4:
                    state[depth] = _matrix(body, r)
                elif depth not in state:
                    state[depth] = (1, 0, 0, 1, 0, 0)
            elif c2 in (5, 28):
                state.pop(struct.unpack_from('<H', body, q2 + (2 if c2 == 5 else 0))[0], None)
        out[sid] = frames
    _cache[path] = out
    return out


def find(path, frames_wanted, checks, tol=2):
    """(sprite id, depth) of the sprite of frames_wanted frames that has something at
    each (frame, x, y) of checks (twips, same depth); None if none or several"""
    hits = []
    for sid, fr in sprites(path).items():
        if len(fr) != frames_wanted:
            continue
        k, x, y = checks[0]
        for depth, m in fr[k].items():
            if abs(m[4] - x) <= tol and abs(m[5] - y) <= tol and all(
                    depth in fr[k2] and abs(fr[k2][depth][4] - x2) <= tol and abs(fr[k2][depth][5] - y2) <= tol
                    for k2, x2, y2 in checks[1:]):
                hits.append((sid, depth))
    return hits[0] if len(set(h[0] for h in hits)) == 1 else None
