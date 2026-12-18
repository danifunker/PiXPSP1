# sample.py: what each processor runs now; for one in user mode, the stack
import os
import gdb, struct
inf = gdb.selected_inferior()
log = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'sample.out'), 'a')
def reg(n): return int(gdb.parse_and_eval("$" + n)) & 0xffffffffffffffff
def rd(a, n):
    try: return bytes(inf.read_memory(a, n))
    except Exception: return b''
def q(a):
    v = rd(a, 8); return struct.unpack('<Q', v)[0] if len(v) == 8 else 0
def phys(on): gdb.execute("maintenance packet Qqemu.PhyMemMode:%d" % on, to_string=True)
def uq(ttbr, va):
    t = ttbr & 0x0000fffffffff000
    for sh in (39, 30, 21, 12):
        e = q(t + ((va >> sh) & 0x1ff) * 8)
        if not (e & 1): return 0
        if sh != 12 and not (e & 2):
            return q((e & 0x0000fffffffff000 & ~((1 << sh) - 1)) + (va & ((1 << sh) - 1)))
        t = e & 0x0000fffffffff000
    return q(t + (va & 0xfff))
for th in inf.threads():
    th.switch()
    pc = reg("pc"); t = reg("TPIDRRO_EL0"); p = q(t + 120); name = rd(p + 0x2a0, 16).split(b'\0')[0].decode('latin-1')
    log.write("cpu %d pc %x lr %x sp %x thread %x %s\n" % (th.num, pc, reg("x30"), reg("sp"), t, name))
    if pc < 0x800000000000:
        ttbr = reg("TTBR0_EL1"); sp = reg("sp"); log.write("  frame0 %x\n  frame1 %x\n" % (pc, reg("x30"))); phys(1)
        for i in range(0, 0x200):
            v = uq(ttbr, sp + i * 8)
            if 0x1000000 < v < 0x7ff00000000 and (v & 3) == 0: log.write("  stk %x %x\n" % (i * 8, v))
        phys(0)
log.write("--\n"); log.close()
gdb.execute("detach")
