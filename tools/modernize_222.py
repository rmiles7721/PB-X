#!/usr/bin/env python3
"""
Apply the mechanical "old C++ -> standard C++" fixes to copies of the
ProBoard 2.22 sources, so the triage can see the real porting problems.

  1. Constants without a type (Borland "implicit int"):
         const TOGGLE = 2;      ->  const int TOGGLE = 2;
  3. Names that became C++ keywords: export -> exportMsg, xor -> xorValue
  2. Pre-standard for-loop scope: Borland kept a variable declared in
     for(...) alive after the loop.  When GCC reports such a variable as
     undeclared, its declaration is moved in front of the loop:
         for(int i=0; ...)      ->  int i; for(i=0; ...)

Usage: modernize_222.py <dir-with-copies> <g++ command prefix ...>
Writes <dir>/modernize.txt with the number of fixes per file.
"""
import re, subprocess, sys, os

d = sys.argv[1]
cc = sys.argv[2:]
report = []

TYPES = r'(?:unsigned\s+long|unsigned\s+int|unsigned|int|long|short|word|dword|byte|char|bool|ShrtT|IntT|WrdT)'

KEYWORDS = {'export': 'exportMsg', 'xor': 'xorValue'}

def rename_keywords(text):
    n = 0
    for kw, new in KEYWORDS.items():
        text, k = re.subn(r'(?<![\w"])' + kw + r'(?=\s*\()|(?<=[\s(,=])' + kw + r'(?=\s*[;,)=\[])', new, text)
        n += k
    return text, n

for fn in sorted(os.listdir(d)):
    if not fn.lower().endswith(('.cpp', '.hpp', '.h')):
        continue
    path = os.path.join(d, fn)
    src = open(path, encoding='latin-1').read()
    src, n_kw = rename_keywords(src)
    if not fn.lower().endswith('.cpp'):
        open(path, 'w', encoding='latin-1').write(src)
        if n_kw: report.append(f'{fn} keywords={n_kw}')
        continue

    # 1. implicit-int constants
    src, n_const = re.subn(r'^(\s*(?:static\s+)?const\s+)([A-Za-z_]\w*)(\s*=)', r'\1int \2\3', src, flags=re.M)

    # 2. for-scope, driven by compiler errors (a few passes)
    n_for = 0
    for _ in range(8):
        open(path, 'w', encoding='latin-1').write(src)
        out = subprocess.run(cc + [path], capture_output=True, text=True, errors='replace',
                             env=dict(os.environ, LC_ALL='C')).stderr
        errs = re.findall(re.escape(path) + r":(\d+):\d+: error: '(\w+)' was not declared in this scope", out)
        if not errs:
            break
        lines = src.split('\n')
        changed = False
        # one fix per variable per pass (its first use), bottom-up so the
        # inserted lines don't shift the lines still to be fixed
        first = {}
        for ln, var in errs:
            first[var] = min(int(ln), first.get(var, 10**9))
        for var, ln in sorted(first.items(), key=lambda x: -x[1]):
            ln = ln - 1
            # nearest earlier "for(TYPE var" within 200 lines
            for k in range(ln, max(-1, ln - 200), -1):
                m = re.search(r'for\s*\(\s*(' + TYPES + r')\s+' + var + r'\b', lines[k])
                if m:
                    indent = re.match(r'\s*', lines[k]).group(0)
                    lines[k] = lines[k].replace(m.group(0), f'for({var}', 1)
                    lines[k] = f'{indent}{m.group(1)} {var};   // PB-X: was declared in for()\n' + lines[k]
                    n_for += 1
                    changed = True
                    break
        src = '\n'.join(lines)
        if not changed:
            break
    open(path, 'w', encoding='latin-1').write(src)
    report.append(f'{fn} const={n_const} for={n_for} keywords={n_kw}')

open(os.path.join(d, 'modernize.txt'), 'w').write('\n'.join(report) + '\n')
