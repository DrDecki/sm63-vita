#!/usr/bin/env python3
"""Room music: tools/export_music.py <xfl dir> <project dir>

The original sets _root["<room>MusicIntro"] and _root["<room>Music"] to the
linkage names of two sounds; StartChar plays the intro once, then loops the
other one. For each room in source/rooms.c this writes the tracks it uses to
romfs/music/ as Ogg Vorbis (from the library's bin/ folder),
and the table to source/music_table.c.

Most tracks are MP3 streams, a few are raw samples. Needs ffmpeg built with libvorbis.
"""
import os
import re
import subprocess
import sys


# rooms with no music: the course's song stops there
SILENT = {'Castle'}


def room_ids(proj):
    src = open(os.path.join(proj, 'source', 'rooms.c')).read()
    table = src[src.index('const Room rooms[]'):]
    return re.findall(r'^\t\{"([^"]+)", \d', table, re.M)


def assignments(doc):
    out = {}
    for q in ('"', '&quot;'):
        # lines commented out don't count (the castle grounds have no music)
        pat = rf'(?<!//)_root\[{q}([^"&]+?)(MusicIntro|Music){q}\]\s*=\s*{q}([^"&]*){q}'
        for m in re.finditer(pat, doc):
            out[(m.group(1), m.group(2))] = m.group(3)
    return out


def sounds(doc):
    out = {}
    for m in re.finditer(r'<DOMSoundItem ([^>]*)/>', doc):
        a = dict(re.findall(r'(\w+)="([^"]*)"', m.group(1)))
        if 'linkageIdentifier' in a:
            out[a['linkageIdentifier']] = a
    return out


def slug(name):
    return re.sub(r'[^a-z0-9]+', '_', name.lower()).strip('_')


# played by code rather than by a room: the Shine jingles, the boss and Wing Cap music
EXTRA = ['Star Swish', 'GetStar', 'Boss Music 64 - Intro', 'Boss Music 64 - Repeat', 'WingCap - Intro', 'WingCap - Repeat',
         'MetalCap - Intro', 'MetalCap - Repeat',
         'TitleScreenTheme', 'FileSelectSong-Intro', 'FileSelectSong-Repeat',
         'Danger Ahead', 'Airship Theme Intro', 'Airship Theme Repeat', 'mario-gotkey', 'Boss Music',
         'EndlessStairs-Repeat']
# put on a movie's timeline (no linkage name): library name -> file
MOVIE = {' Audio/Music/Super Mario 64 Intro of Peaches Castle': 'intro_movie.ogg',
         # the Runouw logo after the disclaimer ("Preloader (after) Disclaimers", frame 157)
         'RI 1': 'runouw_logo.ogg'}


def library_sounds(doc):
    out = {}
    for m in re.finditer(r'<DOMSoundItem ([^>]*)/>', doc):
        a = dict(re.findall(r'(\w+)="([^"]*)"', m.group(1)))
        out[a['name']] = a
    return out


def convert(xfl, outdir, a, fn):
    src = os.path.join(xfl, 'bin', a['soundDataHRef'])
    if 'dataLength' in a:
        fmt = ['-f', 'mp3']
    else:  # raw samples, eg "44kHz 16bit Stereo"
        khz, bits, ch = a['format'].split()
        rate = {'5kHz': 5512, '11kHz': 11025, '22kHz': 22050, '44kHz': 44100}[khz]
        fmt = ['-f', 's16le' if bits == '16bit' else 'u8', '-ar', str(rate), '-ac', '2' if ch == 'Stereo' else '1']
    subprocess.run(['ffmpeg', '-v', 'error', '-y'] + fmt + ['-i', src, '-ar', '32000', '-ac', '2',
                    '-c:a', 'libvorbis', '-q:a', '2', os.path.join(outdir, fn)], check=True)


PORT_MUSIC = {'9-08': ('melty_molten_galaxy_intro.ogg', 'melty_molten_galaxy_repeat.ogg')}
PORT_MUSIC_WHY = {'9-08': 'started by the "9-08 Cinema Clip" film'}


def main():
    xfl, proj = sys.argv[1:3]
    doc = open(os.path.join(xfl, 'DOMDocument.xml'), encoding='utf-8').read()
    music, snd = assignments(doc), sounds(doc)
    outdir = os.path.join(proj, 'romfs', 'music')
    os.makedirs(outdir, exist_ok=True)
    rows, done = [], set()
    for room in room_ids(proj):
        files = []
        for kind in ('MusicIntro', 'Music'):
            name = music.get((room, kind))
            if not name or name == 'None' or name not in snd:
                if name and name != 'None':
                    print(f'{room}: {kind} "{name}" not found')
                files.append(None)
                continue
            fn = slug(name) + '.ogg'
            if fn not in done:
                convert(xfl, outdir, snd[name], fn)
                done.add(fn)
            files.append(f'"romfs:/music/{fn}"')
        if room in SILENT:
            rows.append(f'\t{{"{room}", NULL, NULL}},')
            print(f'{room}: no music')
        elif files[1]:
            rows.append(f'\t{{"{room}", {files[0] or "NULL"}, {files[1]}}},')
            print(f'{room}: {files[0]} then {files[1]}')
    # rooms whose song is started by something else than the room's variables:
    # 9-08's by the "9-08 Cinema Clip" film on the way there (frame 16)
    for room, (intro, rep) in PORT_MUSIC.items():
        rows.append(f'\t{{"{room}", "romfs:/music/{intro}", "romfs:/music/{rep}"}}, // port: {PORT_MUSIC_WHY[room]}')
    for name in EXTRA:
        convert(xfl, outdir, snd[name], slug(name) + '.ogg')
        print(f'{name}: {slug(name)}.ogg')
    lib = library_sounds(doc)
    for name, fn in MOVIE.items():
        convert(xfl, outdir, lib[name], fn)
        print(f'{name.strip()}: {fn}')
    with open(os.path.join(proj, 'source', 'music_table.c'), 'w') as f:
        f.write('// Room music, generated by tools/export_music.py\n'
                '#include <stddef.h>\n#include "music.h"\n\n'
                'const RoomMusic room_music[] = {\n' + '\n'.join(rows) + '\n};\n'
                'const int room_music_count = sizeof(room_music) / sizeof(room_music[0]);\n')


if __name__ == '__main__':
    main()
