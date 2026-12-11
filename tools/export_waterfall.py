#!/usr/bin/env python3
"""Tall Tall Mountain's waterfalls ("6-1 Waterfall Animation 1", "6-1 Water Fall
Animation 2", "6-1 Waterfall Animation Small"): a strip of water 70 wide, cut by
a mask, whose group slides down and starts again. The water repeats every 32
pixels down, so one 70x32 tile of it is enough: the port draws it again and
again down the mask (minifx.c), moved by the clip's frame.

usage: export_waterfall.py <xfl_dir> <project_dir>
Writes gfx/waterfall/tile.png and gfx/waterfall.t3s (2 texels a pixel).
"""
import os, sys
import cairo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X

CLIP = 'Course Clips/6 - Tall Tall Mountian/6-1 & 6-2/6-1 Waterfall Animation 1'
SCALE = 2


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    NS = X.NS
    root = x.symbol(CLIP)
    # the group at frame 0 (unmasked), y 0 to 32 of the clip
    g = next(e for L in root.iter(NS + 'DOMLayer') if L.get('layerType') != 'mask' for e in L.iter(NS + 'DOMGroup'))
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, 70 * SCALE, 32 * SCALE)
    c = cairo.Context(surf)
    c.scale(SCALE, SCALE)
    c.translate(35, 0)
    X.Renderer(x).elements(c, [g], [])
    os.makedirs(os.path.join(proj, 'gfx/waterfall'), exist_ok=True)
    surf.write_to_png(os.path.join(proj, 'gfx/waterfall/tile.png'))
    with open(os.path.join(proj, 'gfx/waterfall.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\nwaterfall/tile.png\n')


if __name__ == '__main__':
    main()
