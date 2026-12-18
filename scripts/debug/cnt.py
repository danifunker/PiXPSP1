import os
import gdb, struct, time
inf = gdb.selected_inferior()
D = (int(gdb.parse_and_eval("$VBAR_EL1")) & 0xffffffffffffffff) - 0xfffff80000871800
LOG = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'cnt.log'), "w")
T0 = time.time(); LIMIT = float(gdb.convenience_variable("limit") or 120)
def rq(a, n=1):
    return struct.unpack("<%dQ" % n, bytes(inf.read_memory(a, 8 * n)))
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
cnt = {}
class B(gdb.Breakpoint):
    def __init__(self, addr, name):
        super().__init__("*0x%x" % addr, type=gdb.BP_HARDWARE_BREAKPOINT); self.nm = name; cnt[name] = 0
    def stop(self):
        cnt[self.nm] += 1
        if cnt[self.nm] <= 25:
            r = [int(gdb.parse_and_eval("$x%d" % i)) & 0xffffffffffffffff for i in (0, 1, 2)]
            LOG.write("%7.2f %s x0 %x x1 %x x2 %x lr %x\n" % (time.time() - T0, self.nm, r[0], r[1], r[2], int(gdb.parse_and_eval("$x30")) & 0xffffffffffffffff)); LOG.flush()
        return self.nm == "KeBugCheckEx" or time.time() - T0 > LIMIT
b = base("ac97smpl")
LOG.write("ac97smpl at %x\n" % b)
for rva, nm in ((0x1288, "ISR"), (0x1438, "MiniportService"), (0x14a0, "GetNewMappings"), (0x1708, "GetPosition"), (0x1850, "MappingAvailable"), (0x19d0, "PauseDMA"), (0x1bf8, "ReleaseUsedMappings"), (0x1d78, "ResetDMA"), (0x1e90, "ResumeDMA"), (0x2270, "StreamService"), (0x2298, "SetState"), (0x1f28, "RevokeMappings")):
    B(b + rva, nm)
gdb.execute("continue")
gdb.execute("delete")
LOG.write("counts %s\n" % cnt); LOG.close()
