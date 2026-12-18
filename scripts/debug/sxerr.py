# sxerr.py: the system services of process PFX that end with an error status, once per status and caller
import gdb, struct, os
PFX = os.environ.get("PFX", "HELPSVC")
def reg(n): return int(gdb.parse_and_eval("$" + n)) & 0xffffffffffffffff
b = reg("VBAR_EL1") - 0xfffff80000876000
inf = gdb.selected_inferior()
log = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'sxerr.out'), 'w')
def rd(a, n):
    try: return bytes(inf.read_memory(a, n))
    except Exception: return b''
def q(a):
    v = rd(a, 8); return struct.unpack('<Q', v)[0] if len(v) == 8 else 0
def pname(t):
    p = q(t + 120); return rd(p + 0x2a0, 16).split(b'\0')[0].decode('latin-1')
class Ret(gdb.Breakpoint):
    def __init__(self):
        super().__init__("*0x%x" % (0xfffff80000802240 + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True); self.seen = {}; self.n = 0
    def stop(self):
        v = reg("x0") & 0xffffffff
        if v < 0xC0000000: return False
        t0 = reg("TPIDRRO_EL0")
        if not pname(t0).upper().startswith(PFX): return False
        tf = q(t0 + 0x230); pc = q(tf + 8); lr = q(tf + 0xa8); self.n += 1
        k = (v, lr)
        if k in self.seen: self.seen[k] += 1; return False
        self.seen[k] = 1
        sp = reg("SP_EL0"); fr = []
        for i in range(0, 0x120):
            x = q(sp + i * 8)
            if 0x100000000 < x < 0x7ff00000000 and (x & 3) == 0: fr.append("%x" % x)
        log.write("%d status %08x thread %x pc %x lr %x stack %s\n" % (self.n, v, t0, pc, lr, " ".join(fr[:40]))); log.flush()
        return False
Ret()
try:
    gdb.execute("continue")
except BaseException as e:
    log.write("stopped: %s\n" % e)
log.flush()
gdb.execute("detach")
