#!/usr/bin/env python3
"""The cases of a finished processor given to a new one, where that is mechanical (docs/porting-guide.md).

    tools/archcase.py NEW [--ref arm64] [--write] FILE...

A condition that names the reference in a list with other processors, (defined(_AMD64_) || defined(_ARM64_)), gets the
new one beside it: what several processors share is rarely about one of them. Each changed line is printed WITH what
follows it, to be read: a list can still lead to the reference's own instruction (ke.h: __dmb). A condition for the
reference alone is printed as HAND and left. Without --write nothing is changed. Files are the plain ones, not their
patches: scripts/build/nd.sh begin FILE first, and end FILE after."""
import re, sys
args = sys.argv[1:]; ref = 'arm64'; write = False; files = []; new = None
while args:
    a = args.pop(0)
    if a == '--ref': ref = args.pop(0)
    elif a == '--write': write = True
    elif new is None: new = a
    else: files.append(a)
if not files: sys.exit(__doc__)
R, N = ref.upper(), new.upper()
tok = re.compile(r'(!\s*)?defined\s*\(?\s*(_%s_|_M_%s|%s)\b\s*\)?' % (R, R, R))
other = re.compile(r'_(?:M_)?(?:AMD64|IA64|X86|IX86|ALPHA|AXP64|MIPS|MRX000|PPC|ARM)_?\b')
for f in files:
    s = open(f, encoding='latin-1', newline='').read(); lines = s.split('\n'); changed = 0
    for i, l in enumerate(lines):
        if not re.match(r'\s*#\s*(if|elif|ifdef|ifndef)\b', l) or not re.search(r'\b(_%s_|_M_%s|%s)\b' % (R, R, R), l): continue
        if N in l: continue
        code = l.split('//')[0]
        if not other.search(code) or not tok.search(code): print(f'HAND {f}:{i+1}: {l.strip()}'); continue
        def rep(m):
            a = m.group(2).replace(R, N)
            return f'({m.group(0)} && !defined({a}))' if m.group(1) else f'({m.group(0)} || defined({a}))'
        lines[i] = tok.sub(rep, code) + l[len(code):]; changed += 1
        after = next((x.strip() for x in lines[i+1:i+6] if x.strip() and not x.strip().startswith('//')), '')
        print(f'{"DONE" if write else "WOULD"} {f}:{i+1}: {lines[i].strip()[:150]}\n          -> {after[:110]}')
    if write and changed: open(f, 'w', encoding='latin-1', newline='').write('\n'.join(lines))
