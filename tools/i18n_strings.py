#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Lists the UI strings of FT-8 Next and checks the translations.

The source language is Hungarian. Every tr(), QT_TR_NOOP(), FT8_TR() and
QCoreApplication::translate() literal is a key of data/i18n/<lang>.json.

  tools/i18n_strings.py            report missing and stale keys per language
  tools/i18n_strings.py --dump F   write all source strings to F (JSON)
"""
import re, sys, json, os, glob
def unescape(s):
    out=[];i=0
    while i<len(s):
        c=s[i]
        if c=='\\' and i+1<len(s):
            n=s[i+1]
            out.append({'n':'\n','t':'\t','"':'"','\\':'\\',"'":"'"}.get(n,'\\'+n)); i+=2
        else: out.append(c); i+=1
    return ''.join(out)
def literals_at(src,i):
    # parse consecutive string literals starting at i (skip ws/comments)
    parts=[]
    while True:
        m=re.compile(r'\s*(?://[^\n]*\n\s*)*').match(src,i); i=m.end()
        m=re.compile(r'(?:u8|L|u|U)?"((?:[^"\\\n]|\\.)*)"').match(src,i)
        if not m: break
        parts.append(unescape(m.group(1))); i=m.end()
    return ''.join(parts) if parts else None, i
# Strings that read the same in every language.
IDENTITY = {'UTC', 'dB', 'DT', 'Hz', '4. RR73', '5. 73', 'FT-8 Next', '%v dBFS', 'QSO', 'DX', 'RX', 'TX',
            '%1 – %2, %3', 'CQ: %1', '—', '%1: %2', '<br>%1 km, %2°', ' (%1 QSO)', 'XXXX-XXXX-XXXX-XXXX',
            'CAT', 'CQ', 'RR73', '73'}

def collect(root):
    res = {}
    files = sorted(glob.glob(root + '/src/**/*.cpp', recursive=True) + glob.glob(root + '/src/**/*.h', recursive=True))
    pat = re.compile(r'(?<![A-Za-z0-9_])(?:tr|QT_TR_NOOP|FT8_TR)\(|translate\("[^"]*",\s*')
    for f in files:
        src = open(f, encoding='utf-8').read()
        for m in pat.finditer(src):
            s, _ = literals_at(src, m.end())
            if s is not None:
                res.setdefault(s, []).append(os.path.relpath(f, root))
    return res

def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
    strings = collect(root)
    if len(sys.argv) == 3 and sys.argv[1] == '--dump':
        json.dump(strings, open(sys.argv[2], 'w'), ensure_ascii=False, indent=1)
        return 0
    bad = 0
    for path in sorted(glob.glob(root + '/data/i18n/*.json')):
        tr = json.load(open(path, encoding='utf-8'))
        missing = [s for s in strings if s not in tr and s not in IDENTITY]
        stale = [s for s in tr if s not in strings]
        name = os.path.basename(path)
        for s in missing:
            print(f'{name}: missing: {s!r} ({strings[s][0]})')
        for s in stale:
            print(f'{name}: stale: {s!r}')
        bad += len(missing) + len(stale)
    print(f'{len(strings)} strings, {bad} problems')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
