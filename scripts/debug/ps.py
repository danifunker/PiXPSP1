import gdb, struct, re, os
inf = gdb.selected_inferior()
def q(a):
    try: return struct.unpack('<Q', bytes(inf.read_memory(a, 8)))[0]
    except Exception: return None
def reg(n): return int(gdb.parse_and_eval("$" + n)) & 0xffffffffffffffff
VT = int(os.environ['PS_VT'], 16); HEAD = int(os.environ['PS_HEAD'], 16)
b = reg("VBAR_EL1") - VT
head = HEAD + b
print("kernel displacement %x" % b)
e = q(head); n = 0
while e and e != head and n < 200:
    p = e - 224
    try: name = bytes(inf.read_memory(p + 0x2a0, 16)).split(b'\0')[0].decode('latin-1')
    except Exception: name = '?'
    h = p + 0x80; t = q(h); k = 0; states = {}; run = []
    while t and t != h and k < 200:
        th = t - 0x310
        try: st = bytes(inf.read_memory(th + 0x51, 1))[0]
        except Exception: st = -1
        states[st] = states.get(st, 0) + 1
        if st in (1, 2, 3):
            tf = q(th + 0x230); pc = q(tf + 8) if tf else None; lr = q(tf + 0xa8) if tf else None
            run.append("thr %x state %d pc %s lr %s" % (th, st, "%x" % pc if pc is not None else "?", "%x" % lr if lr is not None else "?"))
        t = q(t); k += 1
    print("PROC %x %-16s threads %s %s" % (p, name, states, "; ".join(run)))
    e = q(e); n += 1
