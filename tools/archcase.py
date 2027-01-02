#!/usr/bin/env python3
"""The cases of a finished processor given to a new one, where that is mechanical (docs/porting-guide.md).

    tools/archcase.py NEW [--ref arm64] [--write] [--alone | --twin] FILE...

A condition that names the reference in a list with other processors, (defined(_AMD64_) || defined(_ARM64_)), gets the
new one beside it: what several processors share is rarely about one of them. Each changed line is printed WITH what
follows it, to be read: a list can still lead to the reference's own instruction (ke.h: __dmb). A condition for the
reference alone is printed as HAND and left. Two modes are for those, each for files that have been read:
  --alone   the condition means "a port of this kind" (64-bit pointers, the tables of its compiler): the new one is
            added to it as to a list
  --twin    what the condition or the case has only says the name of the processor (arm64, IMAGE_FILE_MACHINE_ARM64):
            a copy for the new one, its names changed, goes behind it; also for "case ..._ARM64:" up to its break
Without --write nothing is changed. Files are the plain ones, not their
patches: scripts/build/nd.sh begin FILE first, and end FILE after."""
import re, sys
args = sys.argv[1:]; ref = 'arm64'; write = False; mode = ''; files = []; new = None
while args:
    a = args.pop(0)
    if a == '--ref': ref = args.pop(0)
    elif a == '--write': write = True
    elif a in ('--alone', '--twin'): mode = a
    elif new is None: new = a
    else: files.append(a)
if not files: sys.exit(__doc__)
R, N = ref.upper(), new.upper()

def renamed(t):
    for a, b in ((R, N), (ref, new.lower()), (ref.capitalize(), new.capitalize().replace('Riscv', 'RiscV'))): t = t.replace(a, b)
    return t

def twins(f, lines):
    out = []; i = 0; n = 0
    while i < len(lines):
        l = lines[i]; c = re.match(r'(\s*)#(\s*)(el)?if(def)?\s*\(?\s*(defined)?\s*\(?\s*_(M_)?%s_?\b' % R, l)
        k = re.match(r'\s*case\s+\w+_%s\s*:' % R, l)
        if c:
            j = i + 1; depth = 0
            while True:
                m = re.match(r'\s*#\s*(if|elif|else|endif)', lines[j])
                if m and depth == 0 and m.group(1) != 'if': break
                if m: depth += {'if': 1, 'endif': -1}.get(m.group(1), 0)
                j += 1
            if re.match(r'\s*#\s*elif.*%s' % N, lines[j]): out += lines[i:j]; i = j; continue
            b = [renamed(x) for x in lines[i:j]]
            b[0] = re.sub(r'#(\s*)(ifdef|if)\b', lambda m: '#' + m.group(1) + 'elif' + (' defined' if m.group(2) == 'ifdef' else ''), b[0], count=1)
        elif k and not any(N in x for x in lines[max(0, i-12):i+14]):
            j = i + 1
            while not re.match(r'\s*(break|return)\b', lines[j]): j += 1
            j += 1; b = [renamed(x) for x in lines[i:j]]
        else: out.append(l); i += 1; continue
        out += lines[i:j] + b; n += 1; i = j
        print(f'TWIN {f}:'); [print('          ' + x.rstrip()[:150]) for x in b[:14]]
    return out, n

tok = re.compile(r'(!\s*)?defined\s*\(?\s*(_%s_|_M_%s|%s)\b\s*\)?' % (R, R, R))
other = re.compile(r'_(?:M_)?(?:AMD64|IA64|X86|IX86|ALPHA|AXP64|MIPS|MRX000|PPC|ARM)_?\b')
for f in files:
    s = open(f, encoding='latin-1', newline='').read(); lines = s.split('\n'); changed = 0
    if mode == '--twin':
        lines, changed = twins(f, lines)
        if write and changed: open(f, 'w', encoding='latin-1', newline='').write('\n'.join(lines))
        continue
    for i, l in enumerate(lines):
        if not re.match(r'\s*#\s*(if|elif|ifdef|ifndef)\b', l) or not re.search(r'\b(_%s_|_M_%s|%s)\b' % (R, R, R), l): continue
        if N in l: continue
        code = l.split('//')[0]
        if (not mode and not other.search(code)) or not tok.search(code): print(f'HAND {f}:{i+1}: {l.strip()}'); continue
        def rep(m):
            a = m.group(2).replace(R, N)
            return f'({m.group(0)} && !defined({a}))' if m.group(1) else f'({m.group(0)} || defined({a}))'
        lines[i] = tok.sub(rep, code) + l[len(code):]; changed += 1
        after = next((x.strip() for x in lines[i+1:i+6] if x.strip() and not x.strip().startswith('//')), '')
        print(f'{"DONE" if write else "WOULD"} {f}:{i+1}: {lines[i].strip()[:150]}\n          -> {after[:110]}')
    if write and changed: open(f, 'w', encoding='latin-1', newline='').write('\n'.join(lines))
