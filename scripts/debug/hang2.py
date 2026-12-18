# hang.py: at the first return from a system service of a thread of process PFX, the user stacks of all its threads
import gdb, struct, os
PFX = os.environ.get("PFX", "HELPCTR")
def reg(n): return int(gdb.parse_and_eval("$" + n)) & 0xffffffffffffffff
b = reg("VBAR_EL1") - 0xfffff80000876000
inf = gdb.selected_inferior()
log = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'hang.out'), 'w')
def rd(a, n):
    try: return bytes(inf.read_memory(a, n))
    except Exception: return b''
def q(a):
    v = rd(a, 8); return struct.unpack('<Q', v)[0] if len(v) == 8 else 0
def d(a):
    v = rd(a, 4); return struct.unpack('<I', v)[0] if len(v) == 4 else 0
def pname(t):
    p = q(t + 120); return rd(p + 0x2a0, 16).split(b'\0')[0].decode('latin-1')
def phys(on): gdb.execute("maintenance packet Qqemu.PhyMemMode:%d" % on, to_string=True)
def uq(ttbr, va):
    # the quadword at a user address, by the tables of TTBR0 (4 KB pages, 4 levels), read as physical memory
    t = ttbr & 0x0000fffffffff000
    for sh in (39, 30, 21, 12):
        e = q(t + ((va >> sh) & 0x1ff) * 8)
        if not (e & 1): return 0
        if sh != 12 and not (e & 2):
            return q((e & 0x0000fffffffff000 & ~((1 << sh) - 1)) + (va & ((1 << sh) - 1)))
        t = e & 0x0000fffffffff000
    return q(t + (va & 0xfff))
WANT = [w for w in os.environ.get("WANT", "SVCHOST,HELP").split(",")]
class Ret(gdb.Breakpoint):
    def __init__(self):
        super().__init__("*0x%x" % (0xfffff80000802240 + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True)
    def stop(self):
        t0 = reg("TPIDRRO_EL0"); n = pname(t0)
        if not n.upper().startswith(PFX): return False
        tf0 = q(t0 + 0x230); off = 0; dl = 0
        for o in range(0x18, 0x90, 8):
            v = q(t0 + o) - tf0
            if 0x200 <= v <= 0x400: off = o; dl = v; break
        log.write("calibration: initial stack at thread+%x, trap frame %x below it\n" % (off, dl))
        if not off: log.flush(); return True
        cur = reg("TTBR0_EL1") & 0x0000fffffffff000; p0 = q(t0 + 120); do = 0
        for o in range(0x18, 0x60, 8):
            if (q(p0 + o) & 0x0000fffffffff000) == cur: do = o; break
        log.write("calibration: directory table base at process+%x\n" % do)
        if not do: log.flush(); return True
        head = 0xfffff800008d0570 + b; e = q(head); k = 0
        while e and e != head and k < 300:
            p = e - 224; name = rd(p + 0x2a0, 16).split(b'\0')[0].decode('latin-1'); dtb = q(p + do)
            if any(name.upper().startswith(w) for w in WANT):
                h = p + 0x80; t = q(h); m = 0; listed = 0
                log.write("process %x %s\n" % (p, name))
                while t and t != h and m < 200:
                    th = t - 0x310; st = rd(th + 0x51, 1).hex(); teb = 0
                    cand = [q(th + o) for o in range(0x30, 0x260, 8)]
                    phys(1)
                    for v in cand:
                        if 0x10000 < v < 0x800000000000 and (v & 0xfff) == 0 and uq(dtb, v + 0x30) == v: teb = v; break
                    base = uq(dtb, teb + 8) if teb else 0; limit = uq(dtb, teb + 0x10) if teb else 0
                    phys(0)
                    if teb and not listed:
                        listed = 1; phys(1); peb = uq(dtb, teb + 0x60); ldr = uq(dtb, peb + 0x18); hd = ldr + 0x10; le = uq(dtb, hd); kk = 0
                        while le and le != hd and kk < 300:
                            bs = uq(dtb, le + 0x30); sz = uq(dtb, le + 0x40) & 0xffffffff; ln = uq(dtb, le + 0x58) & 0xffff; bp = uq(dtb, le + 0x60); nm = b""
                            for x in range(0, min(ln, 96), 8): nm += struct.pack("<Q", uq(dtb, bp + x))
                            log.write("  mod %x %x %s\n" % (bs, sz, nm[:ln].decode("utf-16-le", "replace")))
                            le = uq(dtb, le); kk += 1
                        phys(0)
                    log.write("thread %x of %s (%x): state %s teb %x stack %x - %x\n" % (th, name, p, st, teb, limit, base))
                    if teb and 0 < base - limit <= 0x400000:
                        phys(1); a = limit; n = 0
                        while a < base and n < 1500:
                            v = uq(dtb, a)
                            if 0x1000000 < v < 0x7ff00000000 and (v & 3) == 0: log.write("  stk %x %x\n" % (a - limit, v)); n += 1
                            a += 8
                        phys(0)
                    t = q(t); m += 1
            e = q(e); k += 1
        log.flush()
        return True
Ret()
try:
    gdb.execute("continue")
except BaseException as e:
    log.write("stopped: %s\n" % e)
log.flush()
gdb.execute("detach")
