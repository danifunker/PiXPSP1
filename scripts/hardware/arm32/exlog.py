# exlog.py (gdb python; see bootloop.sh): logs, without stopping the machine for longer than the reading takes,
#  - every NtTerminateProcess (who, the handle, the exit status),
#  - every exception dispatched for a user-mode thread of the processes of the logon (Explorer, userinit,
#    winlogon, csrss, services, lsass): code, address, parameters, pc and lr of the trap frame,
#  - KeBugCheckEx with its code and parameters.
# $kde, $ntp, $kbc: the addresses of KiDispatchException, NtTerminateProcess, KeBugCheckEx of the kernel's map.
import gdb, struct, time
inf = gdb.selected_inferior()
WATCH = ('expl', 'user', 'winl', 'csrs', 'serv', 'lsas', 'logo', 'smss')
def rd(a, n):
    try: return bytes(inf.read_memory(a, n))
    except gdb.MemoryError: return None
def u32(a):
    b = rd(a, 4); return struct.unpack('<I', b)[0] if b else 0
def reg(n): return int(gdb.parse_and_eval('$' + n)) & 0xffffffff
def proc():
    t = reg('TPIDRURO_S'); p = u32(t + 0x44) if t > 0x80000000 else 0
    n = rd(p + 0x17c, 16) if p else None
    return (n.split(b'\0')[0].decode('latin1') if n else '?'), u32(p + 0x8c) if p else 0, t
def stamp(): return time.strftime('%H:%M:%S')
counts = {}
class Term(gdb.Breakpoint):
    def stop(self):
        n, pid, t = proc()
        print("%s TERMINATE by %s (pid %d) handle %08x status %08x lr %08x" % (stamp(), n, pid, reg('r0'), reg('r1'), reg('lr')), flush=True)
        return False
class Exc(gdb.Breakpoint):
    def stop(self):
        if reg('r3') != 1: return False
        n, pid, t = proc()
        if not n.lower().startswith(WATCH): return False
        k = counts.get(n, 0); counts[n] = k + 1
        if k > 60: return False
        er = reg('r0'); tf = reg('r2')
        w = struct.unpack('<8I', rd(er, 32) or b'\0' * 32)
        # (a debug print, DBG_PRINTEXCEPTION_C: its text, the length and the address in the record)
        if w[0] == 0x40010006:
            s = rd(w[6], min(w[5], 300)) if w[6] else None
            print("%s PRINT in %s: %s" % (stamp(), n, s.split(b'\0')[0].decode('latin1', 'replace').rstrip() if s else '?'), flush=True)
            return False
        if w[0] == 0x80000003: return False
        f = struct.unpack('<9I', rd(tf, 36) or b'\0' * 36)
        print("%s EXCEPTION in %s (pid %d): code %08x flags %x address %08x params %d: %08x %08x %08x | trap frame: %s" % (stamp(), n, pid, w[0], w[1], w[3], w[4], w[5], w[6], w[7], " ".join("%08x" % x for x in f)), flush=True)
        return False
class Bug(gdb.Breakpoint):
    def stop(self):
        n, pid, t = proc()
        print("%s BUGCHECK %08x (%08x %08x %08x) in %s lr %08x sp-words %s" % (stamp(), reg('r0'), reg('r1'), reg('r2'), reg('r3'), n, reg('lr'), " ".join("%08x" % u32(reg('sp') + 4 * i) for i in range(4))), flush=True)
        return False
H = gdb.BP_HARDWARE_BREAKPOINT
Term("*%d" % (int(gdb.parse_and_eval('$ntp')) & 0xffffffff), type=H)
Exc("*%d" % (int(gdb.parse_and_eval('$kde')) & 0xffffffff), type=H)
Bug("*%d" % (int(gdb.parse_and_eval('$kbc')) & 0xffffffff), type=H)
print("%s exlog armed" % stamp(), flush=True)
