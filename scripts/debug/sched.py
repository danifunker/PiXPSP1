# sched.py: the scheduler's view of the processors, for a stall with idle processors (gdb -x, guest stopped):
# KiIdleSummary, KiReadySummary, PoSleepingSummary, KeTickCount; for each processor its PRCB (current, next and
# idle thread, the process of the current one, DPC routine active, quantum end) and its registers (pc, the
# interrupt mask, the virtual timer: control, compare value, count). Link addresses of ntkrnlmp.map (2026-12-17).
import gdb, struct
def reg(n):
    try: return int(gdb.parse_and_eval("$" + n)) & 0xffffffffffffffff
    except Exception: return None
b = reg("VBAR_EL1") - 0xfffff80000876000
inf = gdb.selected_inferior()
def rd(a, n):
    try: return bytes(inf.read_memory(a, n))
    except Exception: return b''
def q(a):
    v = rd(a, 8); return struct.unpack('<Q', v)[0] if len(v) == 8 else 0
def d(a):
    v = rd(a, 4); return struct.unpack('<I', v)[0] if len(v) == 4 else 0
def pname(t):
    if not t: return "-"
    p = q(t + 120); return rd(p + 0x2a0, 16).split(b'\0')[0].decode('latin-1') or "?"
print("KiIdleSummary %x  KiReadySummary %08x  PoSleepingSummary %x  KeTickCount %d" % (
    q(b + 0xfffff800008b1240), d(b + 0xfffff800008b1248), q(b + 0xfffff800008b1250), d(b + 0xfffff800008b1300)))
for n in range(4):
    p = q(b + 0xfffff800008cb280 + 8 * n)
    if not p: continue
    cur, nxt, idle = q(p + 8), q(p + 0x10), q(p + 0x18)
    print("cpu%d prcb %x: current %x (%s%s) state %d, next %x (%s), DPC active %d, quantum end %d" % (
        n, p, cur, pname(cur), ", the idle thread" if cur == idle else "", rd(cur + 0x51, 1)[0] if cur else -1,
        nxt, pname(nxt), d(p + 0xef0), d(p + 0xeec)))
for t in inf.threads():
    t.switch()
    pc = reg("pc"); ctl = reg("CNTV_CTL_EL0"); cval = reg("CNTV_CVAL_EL0"); cnt = reg("CNTVCT_EL0"); ps = reg("cpsr")
    print("gdb thread %d: pc %x (link %x), cpsr %x (I %d), timer ctl %s, compare-count %s" % (
        t.num, pc, pc - b, ps or 0, ((ps or 0) >> 7) & 1, "%x" % ctl if ctl is not None else "?",
        "%d" % (cval - cnt) if cval is not None and cnt is not None else "?"))
