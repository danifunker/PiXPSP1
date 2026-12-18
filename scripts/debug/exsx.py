import os
import gdb, struct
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
class Ex(gdb.Breakpoint):
    def __init__(self):
        super().__init__("*0x%x" % (0xfffff8000080a330 + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True); self.cnt = 0
    def stop(self):
        n = pname(reg("TPIDRRO_EL0"))
        if not n.upper().startswith("X86") or self.cnt > 30: return False
        self.cnt += 1
        er = reg("x0"); tf = reg("x2"); a = q(er + 16)
        log.write("%s code %08x addr %x mode %d first %d n %d info %x %x | insn %s | tf pc %x lr %x sp %x\n" % (n, d(er), a, reg("x3") & 0xff, reg("x4") & 0xff, d(er + 24), q(er + 32), q(er + 40), rd(a, 8).hex(), q(tf + 8), q(tf + 0xa8), q(tf + 0)))
        for i in range(0, 31): log.write(" x%d=%x" % (i, q(tf + 0x10 + 0 + i * 8)))
        log.write("\n"); log.flush()
        return False
slog = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'sx.out'), 'w')
class Ret(gdb.Breakpoint):
    def __init__(self):
        super().__init__("*0x%x" % (0xfffff80000802240 + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True); self.cnt = 0
    def stop(self):
        v = reg("x0") & 0xffffffff
        t0 = reg("TPIDRRO_EL0"); n0 = pname(t0)
        if n0.upper().startswith("X86") and self.cnt < 400:
            self.cnt += 1; tf0 = q(t0 + 0x230)
            slog.write("* %s %08x pc %x lr %x\n" % (n0, v, q(tf0 + 8), q(tf0 + 0xa8))); slog.flush()
            return False
        if v == 0x8000000d or (v >= 0xC0000000 and v not in (0xC0000034, 0xC000007C, 0xC0000023)):
            t = reg("TPIDRRO_EL0"); n = pname(t); tf = q(t + 0x230)
            slog.write("%s %08x pc %x lr %x\n" % (n, v, q(tf + 8), q(tf + 0xa8))); slog.flush()
        return False
Ex(); Ret()
try:
    gdb.execute("continue")
except BaseException as e:
    log.write("stopped: %s\n" % e)
gdb.execute("detach")
