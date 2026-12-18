import gdb, struct, time
inf = gdb.selected_inferior()
def reg(n): return int(gdb.parse_and_eval('$' + n)) & 0xffffffff
def u32(a):
    try: return struct.unpack('<I', bytes(inf.read_memory(a, 4)))[0]
    except gdb.MemoryError: return None
proc = 0x9b939020
def mine(): return u32(reg('TPIDRURO_S') + 0x44) == proc
gdb.execute('hbreak *0x4c352810', to_string=True)
t0 = time.time(); base = None
while time.time() - t0 < 140 and base is None:
    gdb.execute('continue', to_string=True)
    if not mine(): continue
    lr = reg('lr') & ~1; b = (lr - 0x3284) & ~0xffff
    if 0x3284 <= lr - b < 0x3600 and (u32(b) or 0) & 0xffff == 0x5a4d: base = b
print("BASE %s" % ("%08x" % base if base else "not found"), flush=True)
gdb.execute('delete', to_string=True)
if base:
    names = {0x10224: 'SPDOpenIPSecDriver', 0x10318: 'SPDSetIPSecDriverOpMode', 0x10280: 'SPDRegisterIPSecDriverProtocols', 0x2f2c: 'IPSecSPDShutdown', 0x1a74: 'InitSPDGlobals(return watch)'}
    for r in names: gdb.execute('hbreak *0x%x' % (base + r), to_string=True)
    pending = {}; done = False
    while time.time() - t0 < 170 and not done:
        gdb.execute('continue', to_string=True)
        if not mine(): continue
        pc = reg('pc')
        if pc - base in names:
            print("CALL %s r0=%08x lr=%08x" % (names[pc - base], reg('r0'), reg('lr')), flush=True)
            if pc - base == 0x2f2c: done = True
            else:
                lr = reg('lr') & ~1
                if lr not in pending: gdb.execute('tbreak *0x%x' % lr, to_string=True)
                pending[lr] = names[pc - base]
        elif pc in pending:
            print("RET  %s = %08x" % (pending.pop(pc), reg('r0')), flush=True)
    gdb.execute('delete', to_string=True)
