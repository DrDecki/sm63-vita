#!/usr/bin/env python3
"""Flash's AdjustColorFilter (brightness, contrast, saturation, hue) on an image,
as the Flash IDE writes it into the .swf (checked on the ColorMatrixFilters of
Publish/Super_Mario_63_2010.swf): the hue turned first, then the brightness (an
offset of the value itself, -100 to 100 out of 255), the contrast and the
saturation.

usage: adjust_color.py <in.png> <out.png> [brightness=0] [contrast=0] [saturation=0] [hue=0]

Used for the objects atlas: images 403 to 410 are the Green Circle Platform's
platforms and arm with the filters of Snowman's Land (hue 80 in 2-1, 2-3, 2-4;
brightness 39, contrast 18, saturation -100 in 2-2), made with
    adjust_color.py obj_184.png obj_403.png 0 0 0 80   (and so on)
"""
import math, sys
import numpy as np
from PIL import Image

DELTA_INDEX = [
    0, 0.01, 0.02, 0.04, 0.05, 0.06, 0.07, 0.08, 0.1, 0.11,
    0.12, 0.14, 0.15, 0.16, 0.17, 0.18, 0.20, 0.21, 0.22, 0.24,
    0.25, 0.27, 0.28, 0.30, 0.32, 0.34, 0.36, 0.38, 0.40, 0.42,
    0.44, 0.46, 0.48, 0.5, 0.53, 0.56, 0.59, 0.62, 0.65, 0.68,
    0.71, 0.74, 0.77, 0.80, 0.83, 0.86, 0.89, 0.92, 0.95, 0.98,
    1.0, 1.06, 1.12, 1.18, 1.24, 1.30, 1.36, 1.42, 1.48, 1.54,
    1.60, 1.66, 1.72, 1.78, 1.84, 1.90, 1.96, 2.0, 2.12, 2.25,
    2.37, 2.50, 2.62, 2.75, 2.87, 3.0, 3.2, 3.4, 3.6, 3.8,
    4.0, 4.3, 4.7, 4.9, 5.0, 5.5, 6.0, 6.5, 6.8, 7.0,
    7.3, 7.5, 7.8, 8.0, 8.4, 8.7, 9.0, 9.4, 9.6, 9.8, 10.0]


def matrix(rows):
    m = np.identity(5)
    m[:3, :] = np.array(rows, dtype=float).reshape(3, 5)
    return m


def hue(v):
    a = v / 180 * math.pi
    c, s = math.cos(a), math.sin(a)
    lr, lg, lb = 0.213, 0.715, 0.072
    return matrix([
        lr + c * (1 - lr) + s * -lr, lg + c * -lg + s * -lg, lb + c * -lb + s * (1 - lb), 0, 0,
        lr + c * -lr + s * 0.143, lg + c * (1 - lg) + s * 0.140, lb + c * -lb + s * -0.283, 0, 0,
        lr + c * -lr + s * -(1 - lr), lg + c * -lg + s * lg, lb + c * (1 - lb) + s * lb, 0, 0])


def contrast(v):
    if v < 0:
        x = 127 + v / 100 * 127
    else:
        x = DELTA_INDEX[int(v)] * 127 + 127
    k = x / 127
    o = 0.5 * (127 - x)
    return matrix([k, 0, 0, 0, o, 0, k, 0, 0, o, 0, 0, k, 0, o])


def brightness(v):
    o = v
    return matrix([1, 0, 0, 0, o, 0, 1, 0, 0, o, 0, 0, 1, 0, o])


def saturation(v):
    x = 1 + (3 * v / 100 if v > 0 else v / 100)
    lr, lg, lb = 0.3086, 0.6094, 0.0820
    return matrix([
        lr * (1 - x) + x, lg * (1 - x), lb * (1 - x), 0, 0,
        lr * (1 - x), lg * (1 - x) + x, lb * (1 - x), 0, 0,
        lr * (1 - x), lg * (1 - x), lb * (1 - x) + x, 0, 0])


def adjust_matrix(b=0, c=0, s=0, h=0):
    return saturation(s) @ contrast(c) @ brightness(b) @ hue(h)


def adjust(img, b=0, c=0, s=0, h=0):
    m = adjust_matrix(b, c, s, h)
    a = np.asarray(img.convert('RGBA')).astype(float)
    rgb = a[..., :3]
    out = rgb @ m[:3, :3].T + m[:3, 4]
    a[..., :3] = np.clip(out, 0, 255)
    return Image.fromarray(a.round().astype(np.uint8), 'RGBA')


if __name__ == '__main__':
    src, dst = sys.argv[1:3]
    vals = [float(v) for v in sys.argv[3:7]] + [0] * (4 - len(sys.argv[3:7]))
    adjust(Image.open(src), *vals).save(dst)
