# mem.py: quadwords at user addresses of one process (MEM_PROC = EPROCESS hex, MEM_AT = "addr:count,addr:count")
import gdb, struct, os
inf = gdb.selected_inferior()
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
        if not (e & 1): return None
        if sh != 12 and not (e & 2):
            return q((e & 0x0000fffffffff000 & ~((1 << sh) - 1)) + (va & ((1 << sh) - 1)))
        t = e & 0x0000fffffffff000
    return q(t + (va & 0xfff))
p = int(os.environ["MEM_PROC"], 16); dtb = q(p + 0x28)
out = open(os.path.join(os.environ.get('PIXP_TMP', os.path.expanduser('~/pixp-build/tmp/scripts')), 'mem.out'), 'w')
phys(1)
for spec in os.environ["MEM_AT"].split(","):
    a, n = spec.split(":"); a = int(a, 16)
    for i in range(int(n)):
        v = uq(dtb, a + i * 8)
        out.write("%x +%x: %s\n" % (a, i * 8, "%x" % v if v is not None else "not mapped"))
phys(0); out.close()
gdb.execute("detach")
