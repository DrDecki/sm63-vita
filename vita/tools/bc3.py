import numpy as np


def blocks(a):
    h, w = a.shape[:2]
    return a.reshape(h // 4, 4, w // 4, 4, -1).swapaxes(1, 2).reshape(-1, 16, a.shape[2])


def to565(c):
    c = np.clip(np.rint(c), 0, 255).astype(np.uint32)
    return ((c[:, 0] * 31 + 127) // 255) << 11 | ((c[:, 1] * 63 + 127) // 255) << 5 | (c[:, 2] * 31 + 127) // 255


def from565(v):
    r, g, b = v >> 11 & 31, v >> 5 & 63, v & 31
    return np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], 1).astype(np.float32)


def fit(rgb, weight, a, b):
    c0, c1 = to565(a), to565(b)
    swap = c0 < c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)
    p0, p1 = from565(c0), from565(c1)
    pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
    d = ((rgb[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(3)
    idx = d.argmin(2)
    return c0, c1, idx, (d.min(2) * weight).sum(1)


def encode(a):
    k = blocks(a).astype(np.float32)
    rgb, alpha = k[..., :3], k[..., 3]
    weight = (alpha > 0) + 1e-4
    total = weight.sum(1)[:, None]
    mean = (rgb * weight[..., None]).sum(1) / total
    d = rgb - mean[:, None]
    cov = np.einsum('ni,nij,nik->njk', weight, d, d)
    axis = np.ones((len(k), 3), np.float32) + np.array([0, .1, .2], np.float32)
    for _ in range(6):
        axis = np.einsum('njk,nk->nj', cov, axis)
        axis /= np.linalg.norm(axis, axis=1)[:, None] + 1e-9
    t = np.einsum('nij,nj->ni', d, axis)
    seen = alpha > 0
    none = ~seen.any(1)
    lo = np.where(none, 0, np.where(seen, t, np.inf).min(1))
    hi = np.where(none, 0, np.where(seen, t, -np.inf).max(1))
    c0, c1, idx, err = fit(rgb, weight, mean + axis * hi[:, None], mean + axis * lo[:, None])
    for _ in range(2):
        f = np.array([1, 0, 2 / 3, 1 / 3], np.float32)[idx]
        g = 1 - f
        aa, bb, ab = (weight * f * f).sum(1), (weight * g * g).sum(1), (weight * f * g).sum(1)
        ax, bx = np.einsum('ni,nij->nj', weight * f, rgb), np.einsum('ni,nij->nj', weight * g, rgb)
        det = aa * bb - ab * ab
        ok = np.abs(det) > 1e-3
        det = np.where(ok, det, 1)[:, None]
        n0 = np.where(ok[:, None], (ax * bb[:, None] - bx * ab[:, None]) / det, from565(c0))
        n1 = np.where(ok[:, None], (bx * aa[:, None] - ax * ab[:, None]) / det, from565(c1))
        m0, m1, midx, merr = fit(rgb, weight, n0, n1)
        better = merr < err
        c0, c1 = np.where(better, m0, c0), np.where(better, m1, c1)
        idx = np.where(better[:, None], midx, idx)
        err = np.where(better, merr, err)
    bits = (idx.astype(np.uint32) << (2 * np.arange(16, dtype=np.uint32))).sum(1).astype(np.uint32)

    a0, a1 = alpha.max(1), alpha.min(1)
    steps = np.stack([a0, a1] + [((7 - i) * a0 + i * a1) / 7 for i in range(1, 7)], 1)
    ai = np.abs(alpha[:, :, None] - steps[:, None, :]).argmin(2).astype(np.uint64)
    ai[a0 == a1] = 0
    abits = (ai << (3 * np.arange(16, dtype=np.uint64))).sum(1).astype(np.uint64)
    out = np.zeros(len(k), np.dtype([('a', '<u8'), ('c0', '<u2'), ('c1', '<u2'), ('i', '<u4')]))
    out['a'] = a0.astype(np.uint64) | a1.astype(np.uint64) << np.uint64(8) | abits << np.uint64(16)
    out['c0'], out['c1'], out['i'] = c0, c1, bits
    return out.tobytes()


def decode(data, w, h):
    b = np.frombuffer(data, np.dtype([('a', '<u8'), ('c0', '<u2'), ('c1', '<u2'), ('i', '<u4')]))
    p0, p1 = from565(b['c0'].astype(np.uint32)), from565(b['c1'].astype(np.uint32))
    pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
    idx = (b['i'][:, None] >> (2 * np.arange(16, dtype=np.uint32))) & 3
    rgb = np.take_along_axis(pal, idx[..., None].astype(np.int64), 1)
    a0, a1 = (b['a'] & np.uint64(255)).astype(np.float32), (b['a'] >> np.uint64(8) & np.uint64(255)).astype(np.float32)
    steps = np.stack([a0, a1] + [((7 - i) * a0 + i * a1) / 7 for i in range(1, 7)], 1)
    ai = (b['a'][:, None] >> (np.uint64(16) + 3 * np.arange(16, dtype=np.uint64))) & np.uint64(7)
    alpha = np.take_along_axis(steps, ai.astype(np.int64), 1)
    px = np.concatenate([rgb, alpha[..., None]], 2)
    return np.rint(px).astype(np.uint8).reshape(h // 4, w // 4, 4, 4, 4).swapaxes(1, 2).reshape(h, w, 4)
