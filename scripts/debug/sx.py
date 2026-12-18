import os
import gdb, struct
def reg(n): return int(gdb.parse_and_eval("$" + n)) & 0xffffffffffffffff
b = reg("VBAR_EL1") - 0xfffff80000876000
inf = gdb.selected_inferior()
log = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'sx.out'), 'w')
log.write("b %x\n" % b); log.flush()
def q(a):
    try: return struct.unpack('<Q', bytes(inf.read_memory(a, 8)))[0]
    except Exception: return 0
def pname(t):
    try:
        p = q(t + 120)
        return bytes(inf.read_memory(p + 0x2a0, 16)).split(b'\0')[0].decode('latin-1')
    except Exception: return "?"
class Ret(gdb.Breakpoint):
    def __init__(self):
        super().__init__("*0x%x" % (0xfffff80000802240 + b), gdb.BP_HARDWARE_BREAKPOINT, internal=True)
    def stop(self):
        v = reg("x0") & 0xffffffff
        if v == 0x8000000d or (v >= 0xC0000000 and v not in (0xC0000034, 0xC000007C, 0xC0000023)):
            t = reg("TPIDRRO_EL0"); n = pname(t); tf = q(t + 0x230)
            log.write("%s %08x pc %x lr %x\n" % (n, v, q(tf + 8), q(tf + 0xa8))); log.flush()
        return False
Ret()
gdb.execute("continue")
