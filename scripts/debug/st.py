import os
import gdb, struct, time
inf = gdb.selected_inferior()
D = (int(gdb.parse_and_eval("$VBAR_EL1")) & 0xffffffffffffffff) - 0xfffff80000871800
LOG = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'st.log'), "w")
def rq(a, n=1):
    return struct.unpack("<%dQ" % n, bytes(inf.read_memory(a, 8 * n)))
def rd(a, n=1):
    return struct.unpack("<%dI" % n, bytes(inf.read_memory(a, 4 * n)))
def rb(a, n):
    return bytes(inf.read_memory(a, n))
def base(want):
    h = 0xfffff800008c1d70 + D
    e = rq(h)[0]; n = 0
    while e != h and n < 200:
        v = rq(e, 13)
        try:
            name = bytes(inf.read_memory(v[12], 60)).decode("utf-16le").split("\0")[0].lower()
        except Exception:
            name = "?"
        if want in name: return v[6]
        e = v[0]; n += 1
    return None
S = [0]; T0 = time.time()
ev = []
class B(gdb.Breakpoint):
    def __init__(self, addr, name):
        super().__init__("*0x%x" % addr, type=gdb.BP_HARDWARE_BREAKPOINT); self.nm = name
    def stop(self):
        x0 = int(gdb.parse_and_eval("$x0")) & 0xffffffffffffffff
        if self.nm == "SetState": S[0] = x0
        ev.append("%7.2f %s" % (time.time() - T0, self.nm))
        return False
b = base("ac97smpl")
B(b + 0x2298, "SetState"); B(b + 0x1288, "ISR"); B(b + 0x1850, "MappingAvailable")
try:
    gdb.execute("continue")
except gdb.error as e:
    LOG.write("continue ended: %s\n" % e)
gdb.execute("delete")
LOG.write("\n".join(ev[-40:]) + "\n")
s = S[0]
LOG.write("stream %x\n" % s)
if s:
    wave = rq(s + 40)[0]; ac = rq(wave + 72)[0]
    bm = rq(ac + 72)[0] or rq(ac + 56)[0]
    LOG.write("wave %x adapter %x busmaster %x codecmapped %x\n" % (wave, ac, bm, rq(ac + 64)[0]))
    phys, pbd, pmap = rq(s + 72, 3); nh, nt, tag, ne = struct.unpack("<iiIi", rb(s + 96, 16))
    bda, eng = rd(s + 152, 2); tm, tr = rq(s + 160, 2)
    LOG.write("BDL phys %x head %d tail %d tag %d entries %d bdaddr %x engine %x mapped %d released %d rate %d ch %d\n" % (phys, nh, nt, tag, ne, bda, eng, tm, tr, rd(s + 56)[0], struct.unpack("<H", rb(s + 60, 2))[0]))
    r = rb(bm + bda, 12)
    LOG.write("PO regs: BDBAR %08x CIV %d LVI %d SR %04x PICB %04x PIV %d CR %02x\n" % (struct.unpack("<I", r[0:4])[0], r[4], r[5], struct.unpack("<H", r[6:8])[0], struct.unpack("<H", r[8:10])[0], r[10], r[11]))
    g = rb(bm + 0x2c, 8)
    LOG.write("GLOB_CNT %08x GLOB_STA %08x\n" % struct.unpack("<II", g))
    for i in range(32):
        e = struct.unpack("<IHH", rb(pbd + 8 * i, 8))
        LOG.write("bd[%2d] addr %08x len %04x policy %04x\n" % ((i,) + e))
LOG.close()
