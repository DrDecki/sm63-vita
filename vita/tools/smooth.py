import numpy as np

EQUAL = 30
NONE, NORMAL, DOMINANT = 0, 1, 2


def far(a, b):
    d = a - b
    y = 0.2627 * d[..., 0] + 0.6780 * d[..., 1] + 0.0593 * d[..., 2]
    cb = (d[..., 2] - y) / 1.8814
    cr = (d[..., 0] - y) / 1.4746
    color = np.sqrt(y * y + cb * cb + cr * cr)
    low = np.minimum(a[..., 3], b[..., 3]) / 255
    return low * color + np.abs(d[..., 3])


def corners(p):
    def at(y, x):
        return p[1 + y:p.shape[0] - 2 + y, 1 + x:p.shape[1] - 2 + x]
    b, c = at(-1, 0), at(-1, 1)
    e, f, g, h = at(0, -1), at(0, 0), at(0, 1), at(0, 2)
    i, j, k, l = at(1, -1), at(1, 0), at(1, 1), at(1, 2)
    n, o = at(2, 0), at(2, 1)

    def same(x, y):
        return (x == y).all(-1)
    fg, jk, fj, gk = same(f, g), same(j, k), same(f, j), same(g, k)
    flat = (fg & jk) | (fj & gk)
    jg = far(i, f) + far(f, c) + far(n, k) + far(k, h) + 4 * far(j, g)
    fk = far(e, j) + far(j, o) + far(b, g) + far(g, l) + 4 * far(f, k)
    one, two = ~flat & (jg < fk), ~flat & (fk < jg)
    a = np.where(3.6 * jg < fk, DOMINANT, NORMAL)
    z = np.where(3.6 * fk < jg, DOMINANT, NORMAL)
    return (np.where(one & ~fg & ~fj, a, NONE), np.where(two & ~fg & ~gk, z, NONE),
            np.where(two & ~fj & ~jk, z, NONE), np.where(one & ~jk & ~gk, a, NONE))


def mix(out, y, x, where, color, part):
    old = out[y::2, x::2]
    w0, w1 = old[..., 3] * (1 - part), color[..., 3] * part
    total = w0 + w1
    safe = np.where(total > 0, total, 1)
    new = np.empty_like(old)
    new[..., :3] = (old[..., :3] * w0[..., None] + color[..., :3] * w1[..., None]) / safe[..., None]
    new[..., 3] = total
    keep = where & (total > 0)
    old[keep] = new[keep]


def twice(image, tiled=False):
    src = np.asarray(image).astype(np.float32)
    h, w = src.shape[:2]
    fill = 'edge' if tiled else 'constant'
    p = np.pad(src, ((2, 2), (2, 2), (0, 0)), fill)
    f, g, j, k = corners(p)
    blend = np.stack([k[:h, :w], j[:h, 1:w + 1], f[1:h + 1, 1:w + 1], g[1:h + 1, :w]], -1)
    out = np.repeat(np.repeat(src, 2, 0), 2, 1)
    near = np.pad(src, ((1, 1), (1, 1), (0, 0)), fill)
    for turn in range(4):
        q = np.rot90(near, turn)
        s = np.rot90(out, turn)
        t = np.rot90(blend, turn)
        rows, cols = t.shape[:2]

        def at(y, x):
            return q[1 + y:1 + y + rows, 1 + x:1 + x + cols]
        b, c, d, e = at(-1, 0), at(-1, 1), at(0, -1), at(0, 0)
        ff, gg, hh, ii = at(0, 1), at(1, -1), at(1, 0), at(1, 1)
        tr, br, bl = t[..., (1 + turn) % 4], t[..., (2 + turn) % 4], t[..., (3 + turn) % 4]

        def eq(x, y):
            return far(x, y) < EQUAL
        line = (br == DOMINANT) | ~(((tr != NONE) & ~eq(e, gg)) | ((bl != NONE) & ~eq(e, c)) |
                                    (eq(gg, hh) & eq(hh, ii) & eq(ii, ff) & eq(ff, c) & ~eq(e, ii)))
        color = np.where((far(e, ff) <= far(e, hh))[..., None], ff, hh)
        fg, hc = far(ff, gg), far(hh, c)
        shallow = (2.2 * fg <= hc) & (e != gg).any(-1) & (d != gg).any(-1)
        steep = (2.2 * hc <= fg) & (e != c).any(-1) & (b != c).any(-1)
        on = br != NONE
        lined = on & line
        mix(s, 1, 0, lined & shallow, color, 0.25)
        mix(s, 0, 1, lined & steep, color, 0.25)
        mix(s, 1, 1, lined & shallow & steep, color, 5 / 6)
        mix(s, 1, 1, lined & (shallow ^ steep), color, 0.75)
        mix(s, 1, 1, lined & ~shallow & ~steep, color, 0.5)
        mix(s, 1, 1, on & ~line, color, 0.21)
    return np.clip(out + 0.5, 0, 255).astype(np.uint8)
