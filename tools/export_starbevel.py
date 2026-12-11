#!/usr/bin/env python3
"""The bevel of the grey Rainbow Stars (look=metal: BevelFilter blurX 1, blurY 1,
distance 2, angle 45, white highlight and black shadow, strength 1, inner),
worked out from the alpha of gfx/powerups/rainbow_*.png (export_powerups.py):
one picture per frame, the same size and place, drawn over the grey star.

usage: export_starbevel.py <project_dir>

Writes gfx/starbevel/*.png and gfx/starbevel.t3s. Running it again gives the same result.
"""
import sys, os, glob
import numpy as np
from PIL import Image
from scipy import ndimage

DIST, ANGLE = 2.0, 45.0


def bevel(rgba):
    a = rgba[..., 3].astype(np.float64) / 255
    dx = DIST * np.cos(np.radians(ANGLE))
    dy = DIST * np.sin(np.radians(ANGLE))
    # the alpha seen from the light (up-left) and from the shadow's side (down-right)
    up = ndimage.shift(a, (dy, dx), order=1, mode='constant')
    down = ndimage.shift(a, (-dy, -dx), order=1, mode='constant')
    hl = np.clip(a - up, 0, 1)
    sh = np.clip(a - down, 0, 1)
    out = np.zeros(rgba.shape, np.uint8)
    white = hl >= sh
    out[..., 0:3] = np.where(white[..., None], 255, 0)
    out[..., 3] = np.round(np.where(white, hl, sh) * 255).astype(np.uint8)
    return out


def main():
    proj = sys.argv[1]
    out = os.path.join(proj, 'gfx', 'starbevel')
    os.makedirs(out, exist_ok=True)
    for old in os.listdir(out):
        os.remove(os.path.join(out, old))
    names = sorted(glob.glob(os.path.join(proj, 'gfx', 'powerups', 'rainbow_*.png')))
    for n in names:
        img = np.array(Image.open(n).convert('RGBA'))
        Image.fromarray(bevel(img)).save(os.path.join(out, os.path.basename(n).replace('rainbow', 'bevel')))
    with open(os.path.join(proj, 'gfx', 'starbevel.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join(f'starbevel/{os.path.basename(n).replace("rainbow", "bevel")}\n' for n in names))
    print(len(names), 'images')


if __name__ == '__main__':
    main()
