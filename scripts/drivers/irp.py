import os
import gdb, struct, time
inf = gdb.selected_inferior()
D = (int(gdb.parse_and_eval("$VBAR_EL1")) & 0xffffffffffffffff) - 0xfffff80000871800
LOG = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'irp.log'), "w")
T0 = time.time(); LIMIT = float(gdb.convenience_variable("limit") or 120)
def rq(a, n=1):
    return struct.unpack("<%dQ" % n, bytes(inf.read_memory(a, 8 * n)))
mods = []
def loadmods():
    global mods
    mods = []
    h = 0xfffff800008c1d70 + D
    e = rq(h)[0]; n = 0
    while e != h and n < 200:
        v = rq(e, 13)
        try:
            name = bytes(inf.read_memory(v[12], 60)).decode("utf-16le").split("\0")[0].lower()
        except Exception:
            name = "?"
        mods.append((v[6], v[8] & 0xffffffff, name))
        e = v[0]; n += 1
WANT = ("sysaudio", "wdmaud", "kmixer", "portcls", "ac97", "ks.sys", "swenum", "splitter", "drmk", "?")
def mod(a):
    for b, s, n in mods:
        if b <= a < b + s:
            return n, a - b
    return None, 0
class B(gdb.Breakpoint):
    def stop(self):
        if time.time() - T0 > LIMIT:
            return True
        try:
            x0 = int(gdb.parse_and_eval("$x0")) & 0xffffffffffffffff; lr = int(gdb.parse_and_eval("$x30")) & 0xffffffffffffffff
            st = struct.unpack("<i", bytes(inf.read_memory(x0 + 0x30, 4)))[0]
            n, o = mod(lr)
            if n is None:
                loadmods(); n, o = mod(lr)
            if n is None or not any(w in n for w in WANT):
                return False
            sl = rq(x0 + 0xb8)[0]
            b = bytes(inf.read_memory(sl, 0x20))
            ioc = struct.unpack("<I", b[0x18:0x1c])[0]; extra = ""
            if b[0] == 14 and (ioc & 0xffffff00) == 0x002f0000:
                try:
                    t3 = rq(sl + 0x20)[0]; k = bytes(inf.read_memory(t3, 24))
                    g = struct.unpack("<IHH8B", k[:16])
                    extra = " set %08x-%04x-%04x-%s id %d flags %x inlen %d outlen %d" % (g[0], g[1], g[2], "".join("%02x" % x for x in g[3:]), struct.unpack("<I", k[16:20])[0], struct.unpack("<I", k[20:24])[0], struct.unpack("<I", b[0x10:0x14])[0], struct.unpack("<I", b[0x08:0x0c])[0])
                except Exception as e:
                    extra = " (prop unreadable)"
            if b[0] == 0:
                try:
                    fo = rq(sl + 0x30)[0]; ln = struct.unpack("<H", bytes(inf.read_memory(fo + 0x58, 2)))[0]; bp = rq(fo + 0x60)[0]
                    extra = " name " + bytes(inf.read_memory(bp, min(ln, 240))).decode("utf-16le", "replace")
                except Exception as e:
                    extra = " (name unreadable)"
            LOG.write("%6.1f status %08x info %x from %s+0x%x major %d minor %d ioctl %08x dev %x%s\n" % (time.time() - T0, st & 0xffffffff, rq(x0 + 0x38)[0], n, o, b[0], b[1], ioc, rq(sl + 0x28)[0], extra))
            LOG.flush()
        except Exception as e:
            LOG.write("err %s\n" % e); LOG.flush()
        return False
loadmods()
LOG.write("".join("MOD %x %x %s\n" % m for m in mods if any(w in m[2] for w in WANT))); LOG.flush()
B("*0x%x" % (0xfffff80000859880 + D), type=gdb.BP_HARDWARE_BREAKPOINT)
gdb.execute("continue")
gdb.execute("delete")
loadmods()
LOG.write("".join("MOD %x %x %s\n" % m for m in mods if any(w in m[2] for w in WANT))); LOG.close()
