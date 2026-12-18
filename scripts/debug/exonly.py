import gdb, struct, os
PFX = os.environ.get("PFX", "X86")
def reg(n): return int(gdb.parse_and_eval("$" + n)) & 0xffffffffffffffff
b = reg("VBAR_EL1") - 0xfffff80000876000
inf = gdb.selected_inferior()
log = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'ex.out'), 'w')
log.write("b %x\n" % b); log.flush()
def rd(a, n):
    try: return bytes(inf.read_memory(a, n))
    except Exception: return b''
def q(a):
    v = rd(a, 8); return struct.unpack('<Q', v)[0] if len(v) == 8 else 0
def d(a):
    v = rd(a, 4); return struct.unpack('<I', v)[0] if len(v) == 4 else 0
def pname(t):
    p = q(t + 120); return rd(p + 0x2a0, 16).split(b'\0')[0].decode('latin-1')
def log_sp(tf): return q(tf + 0xb0)
class Ex(gdb.Breakpoint):
    def __init__(self):
        super().__init__("*0x%x" % (0xfffff8000080a330 + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True); self.cnt = 0
    def stop(self):
        n = pname(reg("TPIDRRO_EL0"))
        if not n.upper().startswith(PFX) or self.cnt > 12: return False
        c0 = d(reg("x0"))
        if c0 < 0xc0000000 and not (c0 == 0x8007007f and self.cnt == 0 and not getattr(self, "one", 0)): return False
        if c0 == 0x8007007f: self.one = 1
        else: self.cnt += 1
        er = reg("x0"); tf = reg("x2"); a = q(er + 16)
        log.write("%s code %08x addr %x mode %d first %d n %d info %x %x | insn %s | tf pc %x lr %x sp %x\n" % (n, d(er), a, reg("x3") & 0xff, reg("x4") & 0xff, d(er + 24), q(er + 32), q(er + 40), rd(a, 8).hex(), q(tf + 8), q(tf + 0xa8), q(tf + 0)))
        for i in range(0, 31): log.write(" x%d=%x" % (i, q(tf + 0x10 + 0 + i * 8)))
        log.write("\n")
        if True:
            usp = int(log_sp(tf))
            log.write("  FP %x PC %x LR %x SP %x far %x\n" % (q(tf), q(tf + 8), q(tf + 0xa8), q(tf + 0xb0), q(tf + 0xb8)))
            log.write("  at pc: %s\n  at lr-16: %s\n" % (rd(q(tf + 8), 32).hex(), rd(q(tf + 0xa8) - 16, 32).hex()))
            for k in range(0, 0x60): log.write("  raw %x %x\n" % (usp + k * 8, q(usp + k * 8)))
            for k in range(0, 0x180):
                v = q(usp + k * 8)
                if 0x10000 < v < 0x7ff00000000 and (v & 3) == 0 and v > 0x1000000: log.write("  stk %x %x\n" % (k * 8, v))
            # frames by the frame pointer chain, then the modules of the process
            fp = q(tf); k = 0
            while fp and k < 40:
                log.write("  frame %x ret %x\n" % (fp, q(fp + 8))); fp = q(fp); k += 1
            teb = q(tf + 0x10 + 18 * 8); peb = q(teb + 0x60); ldr = q(peb + 0x18); head = ldr + 0x10; e = q(head); k = 0
            while e and e != head and k < 200:
                nm = rd(q(e + 0x60), d(e + 0x58) & 0xffff).decode('utf-16-le', 'replace')
                log.write("  mod %x %x %s\n" % (q(e + 0x30), d(e + 0x40), nm)); e = q(e); k += 1
        log.flush()
        return False
slog = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'sx.out'), 'w')
class Ret(gdb.Breakpoint):
    def __init__(self):
        super().__init__("*0x%x" % (0xfffff80000802240 + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True); self.cnt = 0
    def stop(self):
        v = reg("x0") & 0xffffffff
        t0 = reg("TPIDRRO_EL0"); n0 = pname(t0)
        if n0.upper().startswith(PFX) and self.cnt < 400:
            self.cnt += 1; tf0 = q(t0 + 0x230)
            slog.write("* %s %08x pc %x lr %x\n" % (n0, v, q(tf0 + 8), q(tf0 + 0xa8))); slog.flush()
            return False
        if v == 0x8000000d or (v >= 0xC0000000 and v not in (0xC0000034, 0xC000007C, 0xC0000023)):
            t = reg("TPIDRRO_EL0"); n = pname(t); tf = q(t + 0x230)
            slog.write("%s %08x pc %x lr %x\n" % (n, v, q(tf + 8), q(tf + 0xa8))); slog.flush()
        return False
Ex()
try:
    gdb.execute("continue")
except BaseException as e:
    log.write("stopped: %s\n" % e)
gdb.execute("detach")
