import gdb, struct
inf = gdb.selected_inferior()
def rd(a, n):
    try: return bytes(inf.read_memory(a, n))
    except gdb.MemoryError: return None
out = []
for th in inf.threads():
    th.switch()
    t = int(gdb.parse_and_eval('$TPIDRURO_S')) & 0xffffffff
    pc = int(gdb.parse_and_eval('$pc')) & 0xffffffff; lr = int(gdb.parse_and_eval('$lr')) & 0xffffffff
    nm = b'?'
    if t > 0x80000000:
        b = rd(t + 0x44, 4)
        if b:
            n = rd(struct.unpack('<I', b)[0] + 0x17c, 16)
            if n: nm = n.split(b'\0')[0]
    out.append("%s:%08x:%08x" % (nm.decode('latin1'), pc, lr))
print("S " + " ".join(out))
