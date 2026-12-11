"""Renders "Menu Transition Object" (the ground that scrolls up between the
menus, "MenuTransition") into gfx/menutrans.png and gfx/menutrans.t3s.

usage: export_menu_trans.py <xfl_dir> <project_dir>

The 450x300 stage is stretched to the 400x240 top screen, like the other
transitions. Its top-left corner is at (-230, -162) in the symbol.
"""
import io, os, sys
from PIL import Image
import xflrender as X
import export_objects as E

SX, SY = 400 / 450, 240 / 300


def main():
    x = X.XFL(sys.argv[1])
    png, x0, y0, w, h = E.render(x, X.norm('Menu/Menu Folder/Menu Transition Object'), 0)
    im = Image.open(io.BytesIO(png)).convert('RGBA')
    im = im.resize((round(w * SX), round(h * SY)), Image.LANCZOS)
    out = os.path.join(sys.argv[2], 'gfx')
    im.save(os.path.join(out, 'menutrans.png'))
    open(os.path.join(out, 'menutrans.t3s'), 'w').write('-f rgba8888 -z auto\nmenutrans.png\n')
    print('menutrans', x0, y0, im.size)


if __name__ == '__main__':
    main()
