#!/usr/bin/env python3
"""Lists interface strings that have no translation in src/i18n/<lang>.inc.

Run from the repository root. Exits with 1 when something is missing.
"""
import glob, re, sys

STRING = r'"((?:[^"\\]|\\.)*)"'
# Adjacent literals ("a" "b") are one string in C++.
SEQ = r'((?:"(?:[^"\\]|\\.)*"\s*)+)'
CALLS = [
    re.compile(r'\btr\(\s*' + SEQ),
    re.compile(r'\bT\(\s*' + SEQ),
    re.compile(r'QT_TRANSLATE_NOOP\(\s*"Inkling"\s*,\s*' + SEQ),
    re.compile(r'translate\(\s*"Inkling"\s*,\s*' + SEQ),
]


def join(seq):
    return ''.join(re.findall(STRING, seq))

used = set()
for path in glob.glob('src/*.cpp') + glob.glob('src/*.h'):
    text = open(path, encoding='utf-8').read()
    for rx in CALLS:
        used.update(join(m) for m in rx.findall(text))

missing_any = False
for inc in sorted(glob.glob('src/i18n/*.inc')):
    known = set(re.findall(r'^\s*\{' + STRING + r'\s*,', open(inc, encoding='utf-8').read(), re.M))
    missing = sorted(used - known)
    print(f'{inc}: {len(known)} entries, {len(missing)} missing')
    for m in missing:
        print('   ', m)
    missing_any |= bool(missing)
sys.exit(1 if missing_any else 0)
