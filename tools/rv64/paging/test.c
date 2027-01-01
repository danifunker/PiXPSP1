/*++

    test.c: a test of the page tables of the riscv64 port (docs/riscv-paging.md), before the memory manager
    uses them. A UEFI program that builds an address space and goes over to it:

      - the tables MM sees: Root, whose entries map the page directories, which map the page table pages,
        which map the pages. Each entry has the form of the entry of a page, so that the tables map
        themselves in the window at PTE_BASE, as on every other processor NT runs on;
      - the tables the processor walks above the last level: Hardware (satp), a twin of every directory
        with entries that are pointers, and Map, a twin of Root for the window.

    It then checks the three windows against the tables, a change made through the window, and the rules of
    the processor the design rests on. run.sh builds and runs it.

--*/

typedef unsigned char UCHAR; typedef unsigned int ULONG; typedef unsigned __int64 ULONG64; typedef __int64 LONG64;
#define CSRR(r) ({ ULONG64 _v; __asm__ volatile ("csrr %0, " #r : "=r" (_v)); _v; })
#define CSRW(r, v) __asm__ volatile ("csrw " #r ", %0" : : "r" ((ULONG64)(v)))
#define FLUSH_ALL() __asm__ volatile ("sfence.vma" : : : "memory")
#define FLUSH_ONE(a) __asm__ volatile ("sfence.vma %0, zero" : : "r" (a) : "memory")

#define V 1
#define R 2
#define W 4
#define X 8
#define U 0x10
#define G 0x20
#define A 0x40
#define D 0x80
#define PAGE(p) (((ULONG64)(p) >> 12) << 10)            // identity: the firmware runs with address = frame
#define TABLE(p) (PAGE(p) | V)
#define LEAF(p) (PAGE(p) | V | R | W | A | D)
#define FRAME(e) ((((e) >> 10) & 0xfffffffffffull) << 12)

#define SYSTEM_BASE 0xffffffc000000000ull
#define SLOT(n) (SYSTEM_BASE + ((ULONG64)((n) - 256) << 30))
#define SELF 257                                        // the slot of the window
#define PTE_BASE SLOT(SELF)
#define MiGetPteAddress(a) ((volatile ULONG64 *)(PTE_BASE + ((((ULONG64)(a) & 0x7fffffffffull) >> 12) << 3)))
#define MiGetPdeAddress(a) MiGetPteAddress(MiGetPteAddress(a))
#define MiGetPpeAddress(a) MiGetPteAddress(MiGetPdeAddress(a))

typedef __declspec(align(4096)) struct { ULONG64 e[512]; } TABLE_PAGE;
static TABLE_PAGE Hardware, Map, Root, UserDir, UserDirHw, UserTable, UserTable2, SystemDir, SystemDirHw, SystemTable, Page1, Page2, Page3;

static void PutChar(char c) { volatile UCHAR *u = (volatile UCHAR *)0x10000000; while (!(u[5] & 0x20)) { } u[0] = (UCHAR)c; }
static void Put(const char *s) { for (; *s; s++) { if (*s == '\n') PutChar('\r'); PutChar(*s); } }
static void PutHex(ULONG64 v) { int i; for (i = 60; i >= 0; i -= 4) PutChar("0123456789abcdef"[(v >> i) & 15]); }
static ULONG Failures;
static void Check(int Ok, const char *What) { Put(Ok ? "  ok    " : "  FAIL  "); Put(What); Put("\n"); if (!Ok) Failures += 1; }

// A load or a store that may fault: the scause of the fault, or 0. The handler goes on at the address in s2.
__attribute__((naked)) static void TrapEntry(void) { __asm__ ("csrr s3, scause\n csrw sepc, s2\n sret"); }
static ULONG64 TryLoad(ULONG64 Va, ULONG64 *Value)
{
    register ULONG64 c __asm__ ("s3") = 0; register ULONG64 v __asm__ ("a0") = Va;
    __asm__ volatile ("lla s2, 1f\n .option push\n .option norelax\n ld %0, 0(%0)\n1: .option pop" : "+r" (v), "+r" (c) : : "s2", "memory");
    *Value = v; return c;
}
static ULONG64 TryStore(ULONG64 Va, ULONG64 Value)
{
    register ULONG64 c __asm__ ("s3") = 0;
    __asm__ volatile ("lla s2, 1f\n sd %2, 0(%1)\n1:" : "+r" (c) : "r" (Va), "r" (Value) : "s2", "memory");
    return c;
}

ULONG64 EfiMain(void *Image, void *EfiTable)
{
    ULONG64 OldSatp = CSRR(satp), OldStvec, v, c, Va = 0x1234567000ull, SysVa = SLOT(300) + 0x5000;
    ULONG64 i0 = (Va >> 30) & 511, i1 = (Va >> 21) & 511, i2 = (Va >> 12) & 511, s0 = (SysVa >> 30) & 511, s1 = (SysVa >> 21) & 511, s2 = (SysVa >> 12) & 511;
    ULONG i;

    __asm__ volatile ("csrci sstatus, 2");
    Put("RV64PAGING: start\n");
    Put("        satp of the firmware "); PutHex(OldSatp); Put("\n");
    OldStvec = CSRR(stvec);
    CSRW(stvec, TrapEntry);

    // the code goes on where it is: the first 4 GB mapped as they are, by entries of the hardware table alone
    for (i = 0; i < 4; i++) Hardware.e[i] = PAGE((ULONG64)i << 30) | V | R | W | X | A | D | G;

    // what MM writes
    UserTable.e[i2] = LEAF(&Page1);
    UserDir.e[i1] = LEAF(&UserTable);
    Root.e[i0] = LEAF(&UserDir);
    SystemTable.e[s2] = LEAF(&Page2) | G;
    SystemDir.e[s1] = LEAF(&SystemTable);
    Root.e[s0] = LEAF(&SystemDir);
    Root.e[SELF] = LEAF(&Root);

    // the twins
    UserDirHw.e[i1] = TABLE(&UserTable);
    SystemDirHw.e[s1] = TABLE(&SystemTable);
    Hardware.e[i0] = TABLE(&UserDirHw);
    Hardware.e[s0] = TABLE(&SystemDirHw);
    Hardware.e[SELF] = TABLE(&Map);
    Map.e[i0] = TABLE(&UserDir);
    Map.e[s0] = TABLE(&SystemDir);
    Map.e[SELF] = TABLE(&Root);

    Page1.e[0] = 0x1111; Page2.e[0] = 0x2222; Page3.e[0] = 0x3333;
    FLUSH_ALL();
    CSRW(satp, (8ull << 60) | ((ULONG64)&Hardware >> 12));
    FLUSH_ALL();
    Check((CSRR(satp) >> 60) == 8, "Sv39 is on");

    Put("1. the windows\n");
    Check(TryLoad(Va, &v) == 0 && v == 0x1111, "a page of the user half");
    Check(TryLoad(SysVa, &v) == 0 && v == 0x2222, "a page of the system half");
    Check(TryLoad((ULONG64)MiGetPteAddress(Va), &v) == 0 && v == UserTable.e[i2], "its page table entry");
    Check(TryLoad((ULONG64)MiGetPdeAddress(Va), &v) == 0 && v == UserDir.e[i1], "its directory entry");
    Check(TryLoad((ULONG64)MiGetPpeAddress(Va), &v) == 0 && v == Root.e[i0], "its entry of the top table");
    Check(TryLoad((ULONG64)MiGetPteAddress(SysVa), &v) == 0 && v == SystemTable.e[s2], "the same of the system half: page table");
    Check(TryLoad((ULONG64)MiGetPdeAddress(SysVa), &v) == 0 && v == SystemDir.e[s1], "directory");
    Check(TryLoad((ULONG64)MiGetPpeAddress(SysVa), &v) == 0 && v == Root.e[s0], "top table");
    Check(TryLoad((ULONG64)MiGetPpeAddress(PTE_BASE), &v) == 0 && v == Root.e[SELF], "the entry that maps the tables");
    Check((ULONG64)MiGetPpeAddress(~0ull) < PTE_BASE + (1ull << 30), "the windows end in their gigabyte");
    Check(TryLoad((ULONG64)MiGetPteAddress(Va + (1ull << 30)), &v) == 13, "the table of an address without a directory: page fault");
    Check(TryLoad((ULONG64)MiGetPteAddress(Va + (1ull << 21)), &v) == 13, "the table of an address without a table: page fault");

    Put("2. changes through the windows\n");
    Check(TryStore((ULONG64)MiGetPteAddress(Va), LEAF(&Page3)) == 0, "a page table entry is written");
    FLUSH_ONE(Va);
    Check(TryLoad(Va, &v) == 0 && v == 0x3333, "the page changed");
    UserTable2.e[i2] = LEAF(&Page1);
    Check(TryStore((ULONG64)MiGetPdeAddress(Va + (1ull << 21)), LEAF(&UserTable2)) == 0, "a directory entry is written");
    FLUSH_ALL();
    Check(TryLoad((ULONG64)MiGetPteAddress(Va + (1ull << 21)), &v) == 0 && v == LEAF(&Page1), "the window shows the new table at once");
    Check(TryLoad(Va + (1ull << 21), &v) == 13, "the page is not there before the twin is written");
    UserDirHw.e[i1 + 1] = TABLE(&UserTable2);
    FLUSH_ALL();
    Check(TryLoad(Va + (1ull << 21), &v) == 0 && v == 0x1111, "and is there after it");

    Put("3. the rules the design rests on\n");
#define RULE(Entry, Value, Test, What) { ULONG64 o = Entry; Entry = (Value); FLUSH_ALL(); Check(Test, What); Entry = o; FLUSH_ALL(); }
    RULE(UserDirHw.e[i1], LEAF(&UserTable), TryLoad(Va, &v) != 0 || v != 0x3333, "a directory entry with the bits of a page is not a pointer")
    RULE(UserDirHw.e[i1], TABLE(&UserTable) | A, TryLoad(Va, &v) == 13, "a pointer with the accessed bit: page fault")
    RULE(UserDirHw.e[i1], TABLE(&UserTable) | D, TryLoad(Va, &v) == 13, "a pointer with the dirty bit: page fault")
    RULE(UserDirHw.e[i1], TABLE(&UserTable) | U, TryLoad(Va, &v) == 13, "a pointer with the user bit: page fault")
    RULE(UserDirHw.e[i1], TABLE(&UserTable) | 0x300, TryLoad(Va, &v) == 0 && v == 0x3333, "the two software bits are ignored in a pointer")
    RULE(UserTable.e[i2], LEAF(&Page3) | 0x300, TryLoad(Va, &v) == 0 && v == 0x3333, "and in the entry of a page")
    RULE(UserTable.e[i2], LEAF(&Page3) | 1ull << 54, TryLoad(Va, &v) == 13, "bit 54 is not software's: page fault")
    RULE(UserTable.e[i2], LEAF(&Page3) & ~A, TryLoad(Va, &v) == 13, "not accessed: a load faults")
    RULE(UserTable.e[i2], LEAF(&Page3) & ~D, TryLoad(Va, &v) == 0 && TryStore(Va, 0x3333) == 15, "not dirty: a load goes through, a store faults")
    RULE(UserTable.e[i2], LEAF(&Page3) & ~W, TryStore(Va, 0x3333) == 15, "not writable: a store faults")
    RULE(UserTable.e[i2], LEAF(&Page3) | U, (c = TryLoad(Va, &v), 1) && ((CSRR(sstatus) >> 18) & 1 ? c == 0 : c == 13), "a user page is open to the kernel only with SUM")
    RULE(UserTable.e[i2], LEAF(&Page3) | 1ull << 61, TryLoad(Va, &v) == 0 && v == 0x3333, "the memory type bits (Svpbmt): not cached")
    Check(TryLoad(0x8000000000ull, &v) != 0, "an address that is not one (bit 39): fault");

    CSRW(satp, OldSatp);
    FLUSH_ALL();
    CSRW(stvec, OldStvec);
    Put(Failures == 0 ? "RV64PAGING: PASSED\n" : "RV64PAGING: FAILED\n");
    for (;;) ;
}
