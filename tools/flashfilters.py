"""Flash's bitmap filters (GlowFilter, BevelFilter, DropShadowFilter, BlurFilter,
AdjustColorFilter) on the pixels of a group, as the player draws them: the
object's alpha blurred with a box blur (quality = passes), times the strength,
in the filter's colour. Values missing from the XFL are the IDE's defaults (blur
5, distance 5, angle 45, strength 1, quality 1; glow red, bevel white over black,
inner bevel), as the compiled SWF has them.

Used by xflrender.Renderer when its flash_filters is set (menu pieces,
tools/export_menu.py). Filter sizes are in stage pixels, times px (device pixels
a stage pixel); Flash doesn't scale them with the object."""
import math
import numpy as np

KINDS = ('GlowFilter', 'BevelFilter', 'DropShadowFilter', 'BlurFilter', 'AdjustColorFilter')


def _rgba(s, alpha=1.0):
    return np.array([int(s[1:3], 16), int(s[3:5], 16), int(s[5:7], 16)], np.float32) / 255, float(alpha)


def _box(a, w, axis):
    """A box blur w pixels wide (w may be fractional) along axis"""
    if w <= 1:
        return a
    n = a.shape[axis]
    c = np.cumsum(a, axis=axis, dtype=np.float64)
    zero = np.zeros_like(np.take(c, [0], axis=axis))
    c = np.concatenate([zero, c], axis=axis)  # c[i] = sum of a[:i]
    idx = np.arange(n) + 0.5
    lo, hi = np.clip(idx - w / 2, 0, n), np.clip(idx + w / 2, 0, n)

    def at(pos):
        i = np.floor(pos).astype(int)
        f = pos - i
        i1 = np.minimum(i + 1, n)
        shape = [1] * a.ndim
        shape[axis] = n
        f = f.reshape(shape)
        return np.take(c, i, axis=axis) * (1 - f) + np.take(c, i1, axis=axis) * f
    return ((at(hi) - at(lo)) / w).astype(np.float32)


def blur(a, bx, by, passes):
    for _ in range(max(1, passes)):
        a = _box(_box(a, bx, 1), by, 0)
    return a


def _shift(a, dx, dy):
    """a moved by (dx, dy) pixels (bilinear), zero where nothing comes in"""
    h, w = a.shape
    ix, fx = int(math.floor(dx)), dx - math.floor(dx)
    iy, fy = int(math.floor(dy)), dy - math.floor(dy)

    def whole(b, sx, sy):
        out = np.zeros_like(b)
        ys, yd = (slice(0, h - sy), slice(sy, h)) if sy >= 0 else (slice(-sy, h), slice(0, h + sy))
        xs, xd = (slice(0, w - sx), slice(sx, w)) if sx >= 0 else (slice(-sx, w), slice(0, w + sx))
        if abs(sx) < w and abs(sy) < h:
            out[yd, xd] = b[ys, xs]
        return out
    return (whole(a, ix, iy) * (1 - fx) * (1 - fy) + whole(a, ix + 1, iy) * fx * (1 - fy) +
            whole(a, ix, iy + 1) * (1 - fx) * fy + whole(a, ix + 1, iy + 1) * fx * fy)


def _atop(rgb, al, color, g):
    """colour with coverage g drawn over the object, kept inside it (premultiplied)"""
    return rgb * (1 - g)[..., None] + color[None, None, :] * (g * al)[..., None]


def margin(flist, px):
    """How far the filters reach past the object, in device pixels"""
    m = 0.0
    for kind, a in flist:
        if kind == 'AdjustColorFilter':
            continue
        q = int(a.get('quality', 1))
        b = max(float(a.get('blurX', 5)), float(a.get('blurY', 5))) * q
        d = float(a.get('distance', 5)) if kind in ('BevelFilter', 'DropShadowFilter') else 0
        m += (b + d) * px
    return int(math.ceil(m)) + 2


def apply(img, flist, px):
    """img: premultiplied float32 RGBA (h, w, 4) in 0..1, filters applied in order"""
    for kind, a in flist:
        g = lambda k, d: float(a.get(k, d))
        q = int(a.get('quality', 1))
        bx, by = g('blurX', 5) * px, g('blurY', 5) * px
        rgb, al = img[..., :3], img[..., 3]
        if kind == 'BlurFilter':
            img = np.stack([blur(img[..., c], bx, by, q) for c in range(4)], -1)
        elif kind == 'GlowFilter':
            color, ca = _rgba(a.get('color', '#FF0000'), g('alpha', 1))
            st = g('strength', 1)
            ko = a.get('knockout') == 'true'
            if a.get('inner') == 'true':
                c = np.clip(blur(1 - al, bx, by, q) * st, 0, 1) * ca
                if ko:
                    img = np.concatenate([color[None, None, :] * (c * al)[..., None], (c * al)[..., None]], -1)
                else:
                    img = np.concatenate([_atop(rgb, al, color, c), al[..., None]], -1)
            else:
                c = np.clip(blur(al, bx, by, q) * st, 0, 1) * ca * (1 - al)
                if ko:
                    img = np.concatenate([color[None, None, :] * c[..., None], c[..., None]], -1)
                else:
                    img = np.concatenate([rgb + color[None, None, :] * c[..., None], (al + c)[..., None]], -1)
        elif kind == 'DropShadowFilter':
            color, ca = _rgba(a.get('color', '#000000'), g('alpha', 1))
            st, d, an = g('strength', 1), g('distance', 5) * px, math.radians(g('angle', 45))
            dx, dy = d * math.cos(an), d * math.sin(an)
            if a.get('inner') == 'true':
                c = np.clip(_shift(blur(1 - al, bx, by, q), dx, dy) * st, 0, 1) * ca
                img = np.concatenate([_atop(rgb, al, color, c), al[..., None]], -1)
            else:
                c = np.clip(_shift(blur(al, bx, by, q), dx, dy) * st, 0, 1) * ca * (1 - al)
                img = np.concatenate([rgb + color[None, None, :] * c[..., None], (al + c)[..., None]], -1)
        elif kind == 'BevelFilter':
            hc, ha = _rgba(a.get('highlightColor', '#FFFFFF'), g('highlightAlpha', 1))
            sc, sa = _rgba(a.get('shadowColor', '#000000'), g('shadowAlpha', 1))
            st, d, an = g('strength', 1), g('distance', 5) * px, math.radians(g('angle', 45))
            dx, dy = d * math.cos(an), d * math.sin(an)
            b = blur(al, bx, by, q)
            # lit where the alpha rises towards the shadow side (the light comes from the
            # other side, top-left for 45 degrees)
            diff = _shift(b, -dx, -dy) - _shift(b, dx, dy)
            hi = np.clip(diff * st, 0, 1) * ha
            sh = np.clip(-diff * st, 0, 1) * sa
            typ = a.get('type', 'inner')
            if typ == 'inner':
                out = _atop(rgb, al, hc, hi)
                out = _atop(out, al, sc, sh)
                img = np.concatenate([out, al[..., None]], -1)
            else:  # outer / full: around the object too
                cov = np.clip(hi + sh, 0, 1)
                col = (hc[None, None, :] * hi[..., None] + sc[None, None, :] * sh[..., None])
                img = np.concatenate([rgb + col * (1 - al)[..., None], (al + cov * (1 - al))[..., None]], -1)
        elif kind == 'AdjustColorFilter':
            import adjust_color as AC
            m = AC.adjust_matrix(g('brightness', 0), g('contrast', 0), g('saturation', 0), g('hue', 0))
            on = al > 0
            straight = np.where(on[..., None], rgb / np.maximum(al, 1e-6)[..., None], 0) * 255
            out = np.clip(straight @ m[:3, :3].T + m[:3, 4], 0, 255) / 255 * al[..., None]
            img = np.concatenate([out, al[..., None]], -1)
        img = np.clip(img, 0, 1).astype(np.float32)
    return img
