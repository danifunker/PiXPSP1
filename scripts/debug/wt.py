import gdb, struct
inf = gdb.selected_inferior()
def rq(a, n=1):
    try:
        return struct.unpack("<%dQ" % n, bytes(inf.read_memory(a, 8 * n)))
    except gdb.error:
        return None
def rs(a, n=16):
    try:
        return bytes(inf.read_memory(a, n)).split(b"\0")[0].decode("latin1")
    except gdb.error:
        return "?"
D = (int(gdb.parse_and_eval("$VBAR_EL1")) & 0xffffffffffffffff) - 0xfffff80000871800
h = 0xfffff800008c1d70 + D
e = rq(h)[0]; n = 0
while e != h and n < 200:
    v = rq(e, 13)
    if not v: break
    try:
        name = bytes(inf.read_memory(v[12], 60)).decode("utf-16le").split("\0")[0]
    except Exception:
        name = "?"
    print('MOD %x %x 0x0: u"%s"' % (v[6], v[8] & 0xffffffff, name))
    e = v[0]; n += 1
ph = 0xfffff800008c4c90 + D
pe = rq(ph)[0]; pn = 0
while pe != ph and pn < 80:
    p = pe - 224
    nm = rs(p + 672)
    print("PROC %x pid %d %s" % (p, rq(p + 216)[0], nm))
    if nm[:4].lower() in ("winl", "user", "expl", "rund", "serv", "csrs", "svch", "sndr", "syst"):
        th = p + 712
        te = rq(th)[0]; tn = 0
        while te != th and tn < 120:
            t = te - 1008
            ks = rq(t + 0x48)[0]
            try:
                st = bytes(inf.read_memory(t + 0x51, 1))[0]
            except gdb.error:
                st = -1
            print("THREAD %x of %s state %d kstack %x start %x" % (t, nm, st, ks, rq(t + 1000)[0]))
            w = rq(ks, 90)
            if w is None:
                print("  (stack not in memory)")
            else:
                for i in range(0, 90, 2):
                    print("0x%x:\t0x%016x\t0x%016x" % (ks + 8 * i, w[i], w[i + 1]))
            nx = rq(te)
            if not nx: break
            te = nx[0]; tn += 1
    nx = rq(pe)
    if not nx: break
    pe = nx[0]; pn += 1
