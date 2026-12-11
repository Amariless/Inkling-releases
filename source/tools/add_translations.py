#!/usr/bin/env python3
"""Appends translations to src/i18n/<lang>.inc.

Input file: blocks of "@ English text" followed by one "<lang> text" line per
language (es, pt, fr, de, it), C-escaped. Placeholders (%1…), line breaks,
tags and "&" must match the English text. Run from the repository root.
"""
import re, sys

LANGS = ('es', 'pt', 'fr', 'de', 'it')
entries, cur = [], None
for line in open(sys.argv[1], encoding='utf-8').read().split('\n'):
    if not line:
        continue
    if line.startswith('@ '):
        cur = [line[2:], {}]
        entries.append(cur)
    else:
        assert line[:2] in LANGS and line[2] == ' ', line
        cur[1][line[:2]] = line[3:]


def signature(s):
    return (sorted(re.findall(r'%\d', s)), s.count('\\n'), s.count('<'),
            '&' in s.replace('&amp;', ''), s.startswith(' '))


ok = True
for en, tr in entries:
    for lang in LANGS:
        if lang not in tr:
            print('missing', lang, en); ok = False; continue
        if signature(tr[lang]) != signature(en):
            print('signature', lang, en, '->', tr[lang]); ok = False
        if re.search(r'(?<!\\)"', tr[lang]):
            print('unescaped quote', lang, tr[lang]); ok = False
if not ok:
    sys.exit(1)
for lang in LANGS:
    path = f'src/i18n/{lang}.inc'
    text = open(path, encoding='utf-8').read()
    for en, tr in entries:
        if f'{{"{en}",' in text:
            print('exists', lang, en); continue
        text += f'    {{"{en}", "{tr[lang]}"}},\n'
    open(path, 'w', encoding='utf-8').write(text)
print('added', len(entries))
