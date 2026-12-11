"""Extracts the sounds of the original XFL project.

usage: extract_audio.py <xfl_dir> <out_dir>

Each DOMSoundItem of DOMDocument.xml points to a bin/Media N.dat file:
- with a dataLength attribute, the file is the MP3 stream as imported, written
  out as .mp3;
- otherwise it's raw PCM in the item's format ("22kHz 8bit Mono"...): 8 bit
  unsigned or 16 bit signed little endian, interleaved, sampleCount frames.
  It is written out as .wav.
Files are named after the linkage identifier the game's code uses, or the
item name when there is none. A list goes to out_dir/sounds.tsv.
"""
import sys, os, re, wave, html

RATES = {'5': 5512, '11': 11025, '22': 22050, '44': 44100}


def main():
    root, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    doc = open(os.path.join(root, 'DOMDocument.xml'), encoding='utf-8').read()
    rows, used = [], set()
    for m in re.finditer(r'<DOMSoundItem ([^>]*)/>', doc):
        a = {k: html.unescape(v) for k, v in re.findall(r'(\w+)="([^"]*)"', m.group(1))}
        data = open(os.path.join(root, 'bin', a['soundDataHRef']), 'rb').read()
        name = a.get('linkageIdentifier') or a['name'].split('/')[-1].strip()
        name = re.sub(r'[^\w\- .]', '_', name).strip()
        base, k = name, 2
        while name in used:
            name = f'{base} ({k})'; k += 1
        used.add(name)
        f = re.match(r'(\d+)kHz (\d+)bit (Mono|Stereo)', a['format'])
        rate, bits, ch = RATES[f.group(1)], int(f.group(2)), 2 if f.group(3) == 'Stereo' else 1
        n = int(a.get('sampleCount', 0))
        if 'dataLength' in a:
            fn = name + '.mp3'
            open(os.path.join(out, fn), 'wb').write(data)
        else:
            fn = name + '.wav'
            with wave.open(os.path.join(out, fn), 'wb') as w:
                w.setnchannels(ch)
                w.setsampwidth(bits // 8)
                w.setframerate(rate)
                w.writeframes(data)  # WAV uses the same layouts
        rows.append((fn, a['format'], f'{n / rate:.2f}', a.get('linkageIdentifier', ''), a['name'].strip()))
    with open(os.path.join(out, 'sounds.tsv'), 'w') as t:
        t.write('file\tformat\tseconds\tlinkage\tlibrary item\n')
        for r in sorted(rows):
            t.write('\t'.join(r) + '\n')
    print(f'{len(rows)} sounds written to {out}')


if __name__ == '__main__':
    main()
