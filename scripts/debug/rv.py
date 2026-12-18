import os
import gdb, struct
def reg(n): return int(gdb.parse_and_eval("$" + n)) & 0xffffffffffffffff
b = reg("VBAR_EL1") - 0xfffff80000876000
inf = gdb.selected_inferior()
log = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'rv.out'), 'w')
log.write("b %x\n" % b); log.flush()
def q(a):
    try: return struct.unpack('<Q', bytes(inf.read_memory(a, 8)))[0]
    except Exception: return 0
def d(a):
    try: return struct.unpack('<I', bytes(inf.read_memory(a, 4)))[0]
    except Exception: return 0
def pname(t):
    try:
        p = q(t + 120)
        return bytes(inf.read_memory(p + 0x2a0, 16)).split(b'\0')[0].decode('latin-1')
    except Exception: return "?"
class Rd(gdb.Breakpoint):
    def __init__(self):
        super().__init__("*0x%x" % (0xfffff800008f2e50 + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True)
    def stop(self):
        h = reg("x0")
        if h != 0xffffffffffffffff:
            log.write("read %s h %x addr %x len %x\n" % (pname(reg("TPIDRRO_EL0")), h, reg("x1"), reg("x3"))); log.flush()
        return False
class Fl(gdb.Breakpoint):
    def __init__(self, a, n):
        super().__init__("*0x%x" % (a + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True); self.n = n
    def stop(self):
        ep = reg("x0"); er = q(ep)
        log.write("%s filter: code %08x pc %x n %d info %x %x %x\n" % (self.n, d(er), q(er + 16), d(er + 24), q(er + 32), q(er + 40), q(er + 48))); log.flush()
        return False
Rd(); Fl(0xfffff800009eda9c, "mapped"); Fl(0xfffff800009edb3c, "pool")
gdb.execute("continue")
