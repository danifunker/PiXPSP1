#!/usr/bin/env python3
"""objcmp.py A.lib B.lib: are two libraries the same machine code? Compares the objects of each by their sections
(all but the debug information), relocations and the names these go to, so the times and paths a compiler
writes do not count, nor the order of the sections (each string literal has one; the compiler orders them by a hash). For a change that must not alter another platform's build. Exit 0: the same."""
import struct, sys
def members(p):
    b = open(p, 'rb').read(); assert b[:8] == b'!<arch>\n'; o = 8; names = b''; out = {}
    while o + 60 <= len(b):
        n = b[o:o+16].decode('latin-1').rstrip(); l = int(b[o+48:o+58]); d = b[o+60:o+60+l]; o += 60 + l + (l & 1)
        if n == '//': names = d
        elif n != '/':
            if n[1:].isdigit(): k = int(n[1:]); n = names[k:].split(b'\0')[0].split(b'\n')[0].decode('latin-1')
            n = n.replace('\\', '/').split('/')[-2 if n.endswith('/') else -1].lower()
            while n in out: n += '+'
            out[n] = obj(d)
    return out
def obj(d):
    mach, ns, _, ps, nsym, ho, _ = struct.unpack_from('<HHIIIHH', d); st = ps + 18 * nsym
    def name(r): return d[st + struct.unpack('<I', r[4:])[0]:].split(b'\0')[0] if r[:4] == b'\0\0\0\0' else r.rstrip(b'\0')
    syms = [(name(d[ps+18*i:ps+18*i+8]), *struct.unpack_from('<IhH', d, ps + 18*i + 8)) for i in range(nsym)]; out = []
    def where(s): n, v, k, _ = syms[s]; return n, v, d[20+ho+40*(k-1):28+ho+40*(k-1)] if k > 0 and n[:1] == b'.' else min(k, 1)
    for i in range(ns):
        h = d[20+ho+40*i:60+ho+40*i]; n = name(h[:8]) if h[:1] != b'/' else d[st + int(h[1:8].rstrip(b'\0')):].split(b'\0')[0]
        if n.startswith((b'.debug', b'.drectve', b'.chks', b'.llvm')): continue
        _, _, sz, pr, rr, _, nr, _, ch = struct.unpack_from('<IIIIIIHHI', h, 8)
        rel = [(v, where(s), t) for v, s, t in (struct.unpack_from('<IIH', d, rr + 10*k) for k in range(nr))]
        out.append((n, d[pr:pr+sz] if pr else sz, rel, ch))
    return mach, sorted(out, key=repr)
a, b = members(sys.argv[1]), members(sys.argv[2]); bad = sorted(set(a) ^ set(b)) + sorted(n for n in a if n in b and a[n] != b[n])
print(f'{len(a)} and {len(b)} objects: ' + ('the same' if not bad else 'DIFFERENT: ' + ' '.join(bad[:20]))); sys.exit(bool(bad))
