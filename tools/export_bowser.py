"""Bowser (8-E2-2) and the things of his fight, in their own atlases (only
loaded in his room): the clips of "Bowser Clip" frame by frame, with the clips
inside them playing (offset by where "Bowser Clip" puts them), "Mario Grab
Spin" (Mario swinging Bowser by the tail), "Mario Jump Spin" (the same in
the air, in 8-16), the fireball, the explosions, the
trap bombs' spikes and Bowser's key, and the shape of "BowserGround".

usage: export_bowser.py <xfl_dir> <project_dir>
Writes gfx/bowser/*.png, gfx/bowser<n>.t3s and source/bowser_sprites.h.
"""
import sys, os, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xflrender as X
from export_objects import render
from export_trap import mask

B = 'Enemies/Bosses/Bowser/'
CLIP = B + 'Clips/Bowser Clip'
# name, symbol, frames, (x, y) of the symbol in Bowser Clip[, how clips inside play
# (xflrender play_clips, 'flash': looping, the same instance through its keyframes,
# as the Flame Tower of the ground flame), [frames played before, per frame]]
ANIMS = [
    ('stance', B + 'Clips/Bowser Stance', range(70), (6, -27.5)),
    ('step', B + 'Bowser Step', range(9), (20, -39.7)),
    ('rise', CLIP, [2], (0, 0)),
    ('fall', CLIP, [3], (0, 0)),
    ('turn', B + 'Bowser Turn around', range(5), (0, -29)),
    ('hurt', B + 'Clips/Bowser Hurt', range(12), (4, -21)),
    ('recover', B + 'Bowser Recover', range(103), (3.95, -27.5)),
    ('fire1', B + 'Clips/Bowser Firebreath', range(44), (0, -30), 'flash'),
    ('fire1air', B + 'Clips/Bowser Air Firebreath', range(21), (-2, -30), 'flash'),
    ('fire2', B + 'Clips/Bowser Firebreath 2 Ground', range(85), (0, -29.95), 'flash'),
    ('fire2air', B + 'Clips/Bowser Aim Firebreath', range(36), (-2, -30), 'flash'),
    ('fire3air', B + 'Bowser Aim Up Firebreath', range(27), (-1.95, -29.7), 'flash'),
    ('shockwave', B + 'Boswer Shockwave', range(5), (0.35, -30)),
    ('tossed', CLIP, [15], (0, 0)),
    ('jumping', 'Bowser Jumpin', range(5), (0.25, -29.95)),
    # 8-E5-4 (difficulty 2): "Orb", Bowser holding up the Orb of Power while he talks
    ('orb', 'Bowser Hold Orb', range(23), (6, -27.45)),
    ('grab', 'Char/Mario CLIPS/Mario Grab Spin', range(102), (0, -1)),
    ('cinema', 'Char/Mario CLIPS/Mario Boss Cinema', range(385), (0.5, -14.55)),
    # Bowser's last fight (8-16): turned by the game around the clip's origin
    ('jumpspin', 'Char/Mario CLIPS/Mario Jump Spin', range(29), (0, 0)),
    # "BowserFire1" (Bowser Fireball 1): clip.gotoAndStop(frame), its Fireball
    # Animation going on (F1, F1, F2, F2...) since it was placed: 8 frames.
    # frame:2 (AdjustColorFilter hue -110...: purple) for the bouncing ones of
    # "Bowser Air Firebreath" and all of the aimed ones; frame 1 (orange, below)
    # for "Bowser Firebreath" and the Air Firebreath's ones that don't bounce
    ('fireball', 'Bowser Fireball Clip', [1] * 8, (10, 0), 'flash', range(-1, 7)),
    ('expl_small', 'Effects/ Explosion/Small Explosion', range(15), (0, 0)),
    ('expl_nuke', 'Effects/ Explosion/Nuke Explosion', range(17), (0, 0)),
    ('expl_ground', 'Effects/ Explosion/Ground Explosion', range(13), (0, -10)),
    ('bomb', 'Bowser Bomb-Spikes Clip', [0], (0, 0)),
    ('key', B + 'Bowser Key A', [0], (0, 0)),
    ('shine', 'Effects/ Light Effects Folder/Shine Light Effect', [0], (0, 0)),
    # last, so that the images before it keep their places
    ('fireball1', 'Bowser Fireball Clip', [0] * 8, (10, 0), 'flash', range(-1, 7)),
]
# pixels per atlas: at most 512x512 (1 MB), with room left for the packing.
# A 1024x1024 texture (4 MB in one piece) is often not there anymore once the
# rooms' tiles have been loaded and freed a few times.
BUDGET = 235000


def main():
    x = X.XFL(sys.argv[1])
    proj = sys.argv[2]
    outdir = os.path.join(proj, 'gfx', 'bowser')
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'):
            os.remove(os.path.join(outdir, f))
    images, frames, anims = {}, [], {}
    for name, sym, fr, (tx, ty), *opt in ANIMS:
        play = opt[0] if opt else True
        offsets = list(opt[1]) if len(opt) > 1 else [0] * len(fr)
        idx = []
        for f, off in zip(fr, offsets):
            png, x0, y0, w, h = render(x, X.norm(sym), f, 1, (), play, off)
            x0, y0 = x0 + round(tx), y0 + round(ty)
            key = hashlib.sha1(png + bytes(f'{x0},{y0}', 'ascii')).hexdigest()
            if key not in images:
                images[key] = len(frames)
                fn = f'bowser_{len(frames):03d}.png'
                open(os.path.join(outdir, fn), 'wb').write(png)
                frames.append([fn, x0, y0, w, h, 0, 0])
            idx.append(images[key])
        anims[name] = idx
    sheet, acc, n = 0, 0, 0
    for fr in frames:
        a = (fr[3] + 2) * (fr[4] + 2)
        if acc + a > BUDGET:
            sheet, acc, n = sheet + 1, 0, 0
        acc += a
        fr[5], fr[6] = sheet, n
        n += 1
    for s in range(sheet + 1):
        with open(os.path.join(proj, 'gfx', f'bowser{s}.t3s'), 'w') as f:
            f.write('--atlas -f rgba8888 -z auto\n')
            for fr in frames:
                if fr[5] == s:
                    f.write(f'bowser/{fr[0]}\n')
    with open(os.path.join(proj, 'source', 'bowser_sprites.h'), 'w') as f:
        f.write('// Bowser\'s frames, generated by tools/export_bowser.py\n')
        f.write('#ifndef BOWSER_SPRITES_H\n#define BOWSER_SPRITES_H\n\n#include "sprite.h"\n#include "platform_masks.h"\n\n')
        f.write(f'#define BOWSER_SHEETS {sheet + 1} // bowser0.t3x ...\n')
        f.write('// sheet, then the image in that sheet\n')
        f.write('static const struct { u8 sheet; SpriteFrame f; } bowser_frames[] = {\n')
        for i, (_, x0, y0, w, h, s, n) in enumerate(frames):
            f.write(f'\t{{{s}, {{{n}, {x0}, {y0}}}}},\n')
        f.write('};\n\n')
        for name, idx in anims.items():
            f.write(f'static const u16 bowser_anim_{name}[] = {{{", ".join(map(str, idx))}}};\n')
        # "Bowser Ground Box" (linkage BowserGround), attached to Platforms
        x0, y0, w, h, bits = mask(x, B + 'Clips/Bowser Ground Box', 0)
        f.write(f'\nstatic const u8 bowser_mask_ground_bits[] = {{{", ".join(map(str, bits))}}};\n')
        f.write(f'static const ShapeMask bowser_mask_ground = {{{x0}, {y0}, {w}, {h}, bowser_mask_ground_bits}};\n')
        f.write('\n#endif\n')
    area = sum(fr[3] * fr[4] for fr in frames)
    print({k: len(set(v)) for k, v in anims.items()}, len(frames), 'images,', area, 'pixels,', sheet + 1, 'sheets')


if __name__ == '__main__':
    main()
