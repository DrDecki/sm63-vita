"""Sound effects: tools/export_sfx.py <xfl dir> <project dir> [ENUM...]

The sounds the game's code plays with attachSound("<linkage>"), converted to
16 bit mono PCM at 22050 Hz in romfs/sfx/<name>.pcm, with the table of them
in source/sfx_table.h (an enum) and source/sfx_table.c (the files).
With enum names (BIRDY1...), only those sounds are converted (the tables are
written whole): the others' files and the XFL's bin/ data aren't needed.
"""
import os, re, sys, html, subprocess

# enum name, linkage identifier
SOUNDS = [
    ('COIN', 'CoinJingle'),
    ('JUMP1', 'Mario Jump-1'),
    ('JUMP1B', 'Mario Jump-1b'),
    ('JUMP2', 'Mario Jump-2'),
    ('JUMP3', 'Mario Tripple Jump'),
    ('DIVE', 'Mario-Dive'),
    ('FALL', 'Mario-Fall'),
    ('MOAN', 'Mario - Mamamiamoan'),
    ('SQUISH', 'Mario-Squish'),
    ('STEP', 'Mario-Step'),
    ('FLUDD', 'fluddrepeat'),
    ('NOZZLE', 'Fludd Nozzle'),
    ('NOZZLE_BOX', 'Nozzle Box Break'),
    ('FLUDD_SWITCH', 'FluddSwitch'),
    ('EXPLOSION', 'Explosion'),
    ('FUSE', 'fuse-lite'),
    ('GOOMBA_SEE', 'Goomba-Attention'),
    ('GOOMBA_STOMP', 'Goomba-Stomped'),
    ('GOOMBA_DIE', 'Goomba-Die'),
    ('BOX', 'boxbreak'),
    ('FLIPPERS', 'flippers'),
    ('SHYGUY', 'Shy-Guy'),
    ('ITEM', 'ItemAppears'),
    ('ONE_UP', '1up'),
    ('THWOMP1', 'thwomp-1'),
    ('THWOMP2', 'thwomp-2'),
    ('EXPLODE9', 'Explode9'),
    ('BOWSER_STEP', 'BowserStep'),
    ('CANNON1', 'cannon1'),
    ('CANNON2', 'cannon2'),
    ('CANNON3', 'cannon3'),
    ('CANNON_SHOT', 'Cannon Shot'),
    ('DOH', 'Mario - Doh'),
    ('UH', 'Mario - Uh'),
    ('OHHHH', 'Mario - Ohhhhh'),
    ('IMPACT', 'MarioImpact'),
    ('LETSGO', 'Mario - Letsgo'),
    ('LETSGO2', 'Mario-LetsGo'),
    ('MMMM', 'Mario - Mmmm'),
    ('HMM', 'Mario - Hmm'),
    ('IMTIRED', 'Mario - Imtired'),
    ('YAWN', 'Mario - Yawn'),
    ('SNORE1', 'Mario - Snore1'),
    ('SNORE2', 'Mario - Snore2'),
    ('STAR_APPEAR', 'StarAppear'),
    ('DOOR_CLOSE', 'DoorClose'),
    ('ENTER_PAINTING', 'enter-painting'),
    ('GOOD_NEWS', 'mario-goodnews'),
    ('COIN_SMALL', 'Coin (Small)'),
    ('BOWSER_LAUGH', 'Bowser - Laugh Muffled'),
    ('SPLASH', 'sound - Splash'),
    ('SWIM', 'sound - Water'),
    ('DRAIN', 'sound - Drain'),
    ('DROWN', 'mario-drown'),
    ('WARP_PIPE', 'WarpPipe'),
    ('TIMER_END', 'TimerEnd'),
    ('STEP_WATER', 'step - Water'),  # Char.Puddle: _root.StepSound
    ('STEP_METAL', 'step-metalcap'),  # _root.Metal: _root.StepSound
    ('FIRE', 'mario-fire'),  # "Mario Lava Animation"
    ('STAR_SWISH', 'Star Swish'),  # "Mario Unlock Door"
    ('LETS_GO', 'Mario-LetsGo'),  # a star picked on the star select
    # Luigi's voice (sfx.c plays them for Mario's while CurrentPlayer is "Luigi")
    ('L_YAH', 'Luigi - Yah!'),
    ('L_YUH', 'Luigi - Yuh!'),
    ('L_YOHO', 'Luigi - Yoho!'),
    ('L_YAHOO', 'Luigi - Yahoo!'),
    ('L_OWOWOW', 'Lugi - Owowow!'),
    ('L_WAH', 'Luigi - Wah!'),
    ('L_FAINT', 'Luigi - Faint'),
    ('L_OKEY', 'Luigi - Okey'),
    ('L_MAMAMIA1', 'Luigi - Mamamia1'),
    ('L_MAMAMIA2', 'Luigi - Mamamia2'),
    ('L_CRY', 'Luigi - Cry'),
    ('BOWSER_GRAB', 'Bowser - Grab'),
    ('BOWSER_INHALE', 'Bowser - Inhale'),
    ('BOWSER_FIRE', 'Bowser - Fire'),
    ('BOWSER_KEY_DROP', 'BowserKeyDrop'),
    ('SO_LONG_BOWSER', 'mario-solongbowser'),
    ('TICK', 'Tick'),
    ('WARP_ENTER', 'WarpEnterSFX'),
    ('VOLCANO', 'VolcanoErupting'),  # C-13's sling star cinema, loaded only while it loops
    ('DOOR_METAL', 'door-metal'),  # "Main Door Clip" with doortype 4
    ('BOO', 'Boo'),  # Boo's Mansion: the Boos, its locked doors and switches
    ('CRANK', 'crank'),  # 4-4's cable room, up high
    ('LARGE_GOOMBA_DIE', 'LargeGoombaDie'),  # 9-07's Goomboss, stomped
    ('WATER_GURGLE', 'WaterGurgle'),  # 9-03's grate, going down
    ('DOOR_CREAK', 'Door - Creak'),  # "8-Front Door Animation" (Bowser's castle)
    # "Sound FX Clip" (ambient.c): the wind of TTM and Bowser's castle, waterfalls
    ('WIND', 'Wind Repeat'),
    ('WATERFALL', 'waterfall'),
    # v1.0.0: the Goombas' steps ("Goomba Walking": Goomba-Walk near, Goomba-Walk2,
    # the movies' M_GOOMBA_WALK_2, further), Mario's on wet wood (_root.StepSound,
    # steps.c) and the birds of the castle's grounds, 9-05 and the tutorial (ambient.c)
    ('GOOMBA_WALK', 'Goomba-Walk'),
    ('STEP_WETWOOD', 'step-wetwood'),
] + [(f'BIRDY{i}', f'Birdy{i}') for i in range(1, 7)]

# put on the timelines of the story's movies (export_anim.py), by library name
MOVIE_SOUNDS = [
    'Audio/Sample 4', 'Audio/Sound Effects/Bang', 'Audio/Sound Effects/GlassShatter',
    'Audio/Sound Effects/Background/step-grass', 'Audio/Sound Effects/Background/Shine (repeat)',
    'Audio/Sound Effects/Effects/Explosion', 'Audio/Sound Effects/Enemies-Bosses/Bowser Step',
    'Audio/Sound Effects/Enemies-Bosses/Goomba: Attention', 'Audio/Sound Effects/Enemies-Bosses/Goomba: Die',
    'Audio/Sound Effects/Enemies-Bosses/Goomba: Stomped', 'Audio/Sound Effects/Enemies-Bosses/Goomba: Walk 2',
    'Audio/Sound Effects/Enemies-Bosses/bowser-fire', 'Audio/Sound Effects/Enemies-Bosses/bowser-grab',
    'Audio/Sound Effects/Enemies-Bosses/bowser-inhale',
] + ['Audio/Sound Effects/Mario/' + n for n in (
    'Mario Got Key', 'Snore1', 'Snore2', 'Strain', 'Woo', 'Ya', 'Yah!', 'mario-yawn', 'mario_hmm',
    'mario_nooooo', 'mario_ohhhhh', 'mario_ohno', 'mario_oof', 'mario_uhmm', 'mario_wah',
    'mario_ahhhhhhhhh', 'mario_yah')] + [
    # "Cinema End Stuff" (after BC-3): the castle blows up (349), Bowser's rage (630)
    'Large Explosion', 'Audio/Raging']

# sounds a frame plays with its own envelope ("custom" effect): (out point, [(sample,
# level)]), in 44.1 kHz samples and levels of 32768 (a point without level0 is 0)
ENVELOPES = {
    'Audio/Raging': (268628, [(0, 0), (43258, 15350), (129774, 17122), (191140, 0)]),
}


# long sounds cut where they are quieter than this (then a short fade out)
QUIET_TAIL = {'Large Explosion': 128}


def trim(path, level):
    import array
    a = array.array('h'); a.frombytes(open(path, 'rb').read())
    n = len(a)
    while n and abs(a[n - 1]) < level:
        n -= 1
    a = a[:n]
    k = min(n, 5512)
    for i in range(k):
        a[n - k + i] = int(a[n - k + i] * (k - i) / k)
    open(path, 'wb').write(a.tobytes())


def envelope(path, env):
    """Bakes a frame's sound envelope into a 22050 Hz PCM file"""
    import array
    out, pts = env
    a = array.array('h'); a.frombytes(open(path, 'rb').read())
    a = a[:out // 2]
    for i in range(len(a)):
        t = i * 2  # 44.1 kHz sample
        lv = pts[-1][1]
        for (t0, l0), (t1, l1) in zip(pts, pts[1:]):
            if t0 <= t < t1:
                lv = l0 + (l1 - l0) * (t - t0) / (t1 - t0)
                break
        a[i] = int(a[i] * lv / 32768)
    while len(a) and a[-1] == 0:
        a.pop()
    open(path, 'wb').write(a.tobytes())


def norm(name):
    return '/'.join(p.strip() for p in name.split('/'))


def movie_enum(name):
    """The enum of a movie's sound, from its library name"""
    return 'M_' + re.sub(r'[^A-Z0-9]+', '_', norm(name).split('/')[-1].upper()).strip('_')



def main():
    xfl, proj = sys.argv[1:3]
    only = set(sys.argv[3:])
    doc = open(os.path.join(xfl, 'DOMDocument.xml'), encoding='utf-8').read()
    items = {}
    for m in re.finditer(r'<DOMSoundItem ([^>]*)/>', doc):
        a = {k: html.unescape(v) for k, v in re.findall(r'(\w+)="([^"]*)"', m.group(1))}
        if 'linkageIdentifier' in a:
            items[a['linkageIdentifier']] = a
        items['lib:' + norm(a['name'])] = a
    out = os.path.join(proj, 'romfs', 'sfx')
    os.makedirs(out, exist_ok=True)
    rows, total = [], 0
    for enum, link in SOUNDS + [(movie_enum(n), 'lib:' + n) for n in MOVIE_SOUNDS]:
        a = items[link]
        fn = enum.lower() + '.pcm'
        if only and enum not in only:
            rows.append((enum, fn, link))
            continue
        src = os.path.join(xfl, 'bin', a['soundDataHRef'])
        if 'dataLength' in a:
            fmt = ['-f', 'mp3']
        else:
            khz, bits, ch = a['format'].split()
            rate = {'5kHz': 5512, '11kHz': 11025, '22kHz': 22050, '44kHz': 44100}[khz]
            fmt = ['-f', 's16le' if bits == '16bit' else 'u8', '-ar', str(rate), '-ac', '2' if ch == 'Stereo' else '1']
        subprocess.run(['ffmpeg', '-v', 'error', '-y'] + fmt + ['-i', src, '-ar', '22050', '-ac', '1',
                        '-f', 's16le', os.path.join(out, fn)], check=True)
        for n in MOVIE_SOUNDS:
            if link == 'lib:' + n and n in ENVELOPES:
                envelope(os.path.join(out, fn), ENVELOPES[n])
            if link == 'lib:' + n and n in QUIET_TAIL:
                trim(os.path.join(out, fn), QUIET_TAIL[n])
        total += os.path.getsize(os.path.join(out, fn))
        rows.append((enum, fn, link))
    with open(os.path.join(proj, 'source', 'sfx_table.h'), 'w') as f:
        f.write('// Sound effects, generated by tools/export_sfx.py\n#ifndef SFX_TABLE_H\n#define SFX_TABLE_H\n\n')
        f.write('typedef enum {\n' + ''.join(f'\tSFX_{e}, // "{l}"\n' for e, _, l in rows) + '\tSFX_COUNT\n} Sfx;\n\n')
        f.write('extern const char *const sfx_files[SFX_COUNT];\n\n#endif\n')
    with open(os.path.join(proj, 'source', 'sfx_table.c'), 'w') as f:
        f.write('// Sound effects, generated by tools/export_sfx.py\n#include "sfx_table.h"\n\n')
        f.write('const char *const sfx_files[SFX_COUNT] = {\n' + ''.join(f'\t"romfs:/sfx/{fn}",\n' for _, fn, _ in rows) + '};\n')
    print(len(rows), 'sounds,', total // 1024, 'KB')


if __name__ == '__main__':
    main()
