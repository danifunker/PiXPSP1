#!/usr/bin/env python3
"""where.py [-b NAME] [-n COUNT] [DEPTH]: where the kernel of the machine run.sh started is: the registers as names of the kernel's and
the HAL's map files, the bug check if there is one, and every word of the stack that is an address that follows a
call in their code (not a true walk: old frames show too). -b: first let it run to the kernel's function NAME, the
COUNTth time; the kernel's address is the one of the last run without -b. Needs run.sh start -s (QEMU's debugger port, 1234)."""
import socket, sys, re, os, bisect
W = os.environ.get('PIXP_BUILD', os.path.expanduser('~/pixp-build')) + '/work-riscv64/RASPI/obj/xp/'
def maps(p):
    base = None; s = []
    for l in open(p, errors='replace'):
        m = re.search(r'Preferred load address is ([0-9a-fA-F]+)', l)
        if m: base = int(m[1], 16)
        m = re.match(r'\s+[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})', l)
        if m: s.append((int(m[2], 16) - base, m[1]))
    s.sort(); return s
class Gdb:
    def __init__(g): g.s = socket.create_connection(('localhost', 1234), 5); g.cmd('?')
    def cmd(g, c):
        g.s.sendall(b'$%s#%02x' % (c.encode(), sum(c.encode()) & 255)); b = b''
        while not re.search(rb'\$[^#]*#..', b): b += g.s.recv(65536)
        g.s.sendall(b'+'); return re.search(rb'\$([^#]*)#', b)[1].decode()
    def mem(g, a, n):
        o = b''
        while len(o) < n:
            r = g.cmd('m%x,%x' % (a + len(o), min(1024, n - len(o))))
            if r.startswith('E') or not r: break
            o += bytes.fromhex(r)
        return o
import argparse
p = argparse.ArgumentParser(); p.add_argument('-b'); p.add_argument('-n', type=int, default=1); p.add_argument('-t', type=int, default=90); p.add_argument('depth', nargs='?', default='0x1800'); o = p.parse_args()
LAST = os.environ.get('RV64_SETUP', W.split('/work-riscv64')[0] + '/tmp/rv64setup') + '/kernel.base'
g = Gdb(); mods = []
if o.b:
    a = int(open(LAST).read(), 16) + {n: a for a, n in maps(W + 'kernel/mp/ntkrnlmp.map')}[o.b]; g.s.settimeout(o.t)
    print('breakpoint at %x:' % a, g.cmd('Z1,%x,2' % a))
    for i in range(o.n):
        if i: g.cmd('z1,%x,2' % a); g.cmd('s'); g.cmd('Z1,%x,2' % a)
        try: print('stopped:', g.cmd('c'))
        except socket.timeout: g.s.sendall(b'\x03'); print('not reached in %d s' % o.t); g.cmd('?'); break
    g.cmd('z1,%x,2' % a)
regs = bytes.fromhex(g.cmd('g')); r = [int.from_bytes(regs[i:i+8], 'little') for i in range(0, 33 * 8, 8)]
K = maps(W + 'kernel/mp/ntkrnlmp.map'); kn = {n: a for a, n in K}
def find(a):                                   # the image an address is in, by its header
    a &= ~0xfff
    for _ in range(0x900):
        if g.mem(a, 2) == b'MZ': return a
        a -= 0x1000
def name(a):
    for b, size, s, n in mods:
        if b <= a < b + size:
            i = bisect.bisect_right(s, (a - b, '\xff')) - 1
            return '%s!%s+%x' % (n, s[i][1], a - b - s[i][0]) if i >= 0 else n
def add(b):
    if b is None or any(m[0] == b for m in mods): return
    pe = int.from_bytes(g.mem(b + 0x3c, 4), 'little'); h = g.mem(b + pe, 0x100); size = int.from_bytes(h[0x50:0x54], 'little')
    ex = int.from_bytes(h[0x88:0x8c], 'little'); n = '?'
    if ex: e = int.from_bytes(g.mem(b + ex + 12, 4), 'little'); n = g.mem(b + e, 32).split(b'\0')[0].decode('latin-1')
    f = W + ('kernel/mp/ntkrnlmp.map' if n.lower().startswith('nt') and n.lower() != 'ntdll.dll' else 'image/' + n.rsplit('.', 1)[0].lower() + '.map')
    mods.append((b, size, maps(f) if os.path.exists(f) else [], n.split('.')[0]))
add(find(r[32])); stack = g.mem(r[2], int(o.depth, 0))
words = [int.from_bytes(stack[i:i+8], 'little') for i in range(0, len(stack) - 7, 8)]
# the other modules, by the kernel's own list
k = next((m for m in mods if m[3].lower().startswith('nt')), None)
if k is None:
    for w in words:
        if w >> 32 == 0xfffffff0 and not name(w): add(find(w))
        k = next((m for m in mods if m[3].lower().startswith('nt')), None)
        if k: break
if k:
    if not o.b: open(LAST, 'w').write('%x' % k[0])
    u = lambda a: int.from_bytes(g.mem(a, 8), 'little'); head = k[0] + kn['PsLoadedModuleList']; e = u(head); i = 0
    while e and e != head and i < 100: add(u(e + 0x30)); e = u(e); i += 1
    b = [u(k[0] + kn['KiBugCheckData'] + 8 * i) for i in range(5)]
    if b[0]: print('bug check %x (%s)' % (b[0], ', '.join('%x%s' % (x, ' ' + name(x) if name(x) else '') for x in b[1:])))
N = 'zero ra sp gp tp t0 t1 t2 s0 s1 a0 a1 a2 a3 a4 a5 a6 a7 s2 s3 s4 s5 s6 s7 s8 s9 s10 s11 t3 t4 t5 t6 pc'.split()
for i in (32, 1, 2, 4, 8, 9, 10, 11, 12, 13, 18, 19, 20): print('%-3s %016x %s' % (N[i], r[i], name(r[i]) or ''))
if o.b == 'KeBugCheck2' and r[10] == 0x7e:       # the exception: its record and the registers it came with
    e, c = g.mem(r[13], 48), g.mem(r[14], 256); q = lambda b, i: int.from_bytes(b[i:i+8], 'little')
    print('exception %x at %s, %s' % (q(e, 0) & 0xffffffff, name(q(e, 16)), ' '.join('%x' % q(e, 32 + 8 * i) for i in range(2))))
    print('  ' + ' '.join('%s=%x' % (n, q(c, i)) for n, i in zip('pc ra sp gp tp t0 t1 t2 fp s1 a0 a1 a2 a3 a4 a5 a6 a7 s2 s3 s4 s5 s6 s7'.split(), range(8, 200, 8))))
for i, w in enumerate(words):
    n = name(w)
    if not n or w & 1: continue
    c = g.mem(w - 4, 4)
    if len(c) < 4: continue
    l, h = int.from_bytes(c, 'little'), int.from_bytes(c[2:], 'little')
    if h & 0xf07f == 0x9002 and h & 0xf80 or l & 0xfff == 0xef or l & 0x7fff == 0xe7 or l & 0xfff == 0x0e7: print('  sp+%-5x %s' % (8 * i, n))
g.s.sendall(b'$D#44')
