#!/usr/bin/env python3
"""source/lang_text.c from tools/lang/<code>.json: the game's English texts and
their translations (lang.h), sorted for tr()'s binary search, and the atlases
that have one in a language (gfx/<name>_<code>.t3s).

usage: gen_lang.py <project_dir>

Each tools/lang/<code>.json is a list of {"en": ..., "<code>": ...}. A text is
found by its exact English (as the code has it, after the C compiler joins its
pieces); a translation keeps the English one's printf formats (%d, %s...) and
its <b>/<i> tags. English texts no longer in the code are reported, not kept
out."""
import json, os, re, sys

LANGS = ['en', 'fr', 'es', 'it', 'de']  # lang.h's order
FMT = re.compile(r'%[-+ #0]*\d*(?:\.\d+)?[hlLz]*[diouxXeEfgGcsp%]')
TAGS = re.compile(r'</?[bi]>')


def cstr(s):
    out = []
    for ch in s:
        o = ord(ch)
        if ch == '\\': out.append('\\\\')
        elif ch == '"': out.append('\\"')
        elif ch == '\n': out.append('\\n')
        elif ch == '\t': out.append('\\t')
        elif ch == '\033': out.append('\\033')
        elif o < 32 or o == 127: out.append('\\%03o' % o)
        else: out.append(ch)
    return '"' + ''.join(out).replace('??', '?\\?') + '"'


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else '.'
    texts = {}  # en -> {code: text}
    for code in LANGS[1:]:
        path = os.path.join(root, 'tools', 'lang', code + '.json')
        if not os.path.exists(path):
            continue
        seen = set()
        for p in json.load(open(path, encoding='utf-8')):
            en, t = p['en'], p.get(code)
            if en in seen:
                sys.exit('%s: twice: %r' % (code, en))
            seen.add(en)
            if not t:
                continue
            if '%' in en and FMT.findall(en) != FMT.findall(t) and '% ' not in en:
                print('warning: %s: formats differ: %r' % (code, en))
            if TAGS.findall(en) != TAGS.findall(t):
                print('warning: %s: tags differ: %r' % (code, en))
            texts.setdefault(en, {})[code] = t
    order = sorted(texts, key=lambda s: s.encode('utf-8'))
    gfx = os.path.join(root, 'gfx')
    sheets = {}
    for f in os.listdir(gfx):
        m = re.match(r'(.+)_(%s)\.t3s$' % '|'.join(LANGS[1:]), f)
        if m:
            sheets.setdefault(m.group(1), set()).add(LANGS.index(m.group(2)))
    with open(os.path.join(root, 'source', 'lang_text.c'), 'w', encoding='utf-8') as f:
        f.write('// The translated texts (lang.h): each English text of the game and its\n'
                '// translations, sorted by the English one (strcmp) for tr()\'s binary search.\n'
                '// Generated from tools/lang/*.json by tools/gen_lang.py; edited there, not here.\n\n'
                '#include "lang.h"\n\n#define _ 0\n\nconst LangText langTexts[] = {\n')
        for en in order:
            f.write('\t{ %s, {\n' % cstr(en))
            for code in LANGS[1:]:
                t = texts[en].get(code)
                f.write('\t\t%s,\n' % (cstr(t) if t else '_'))
            f.write('\t} },\n')
        f.write('};\nconst int langTextCount = sizeof(langTexts) / sizeof(langTexts[0]);\n\n')
        f.write('// the atlases with writing, and the languages that have their own\n')
        f.write('const LangSheet langSheets[] = {\n')
        for s in sorted(sheets):
            mask = ' | '.join('1 << %d' % i for i in sorted(sheets[s]))
            f.write('\t{ "%s", %s },\n' % (s, mask))
        f.write('};\nconst int langSheetCount = sizeof(langSheets) / sizeof(langSheets[0]);\n')
    counts = {c: sum(1 for t in texts.values() if c in t) for c in LANGS[1:]}
    print(len(order), 'texts', counts, len(sheets), 'atlases')


main()
