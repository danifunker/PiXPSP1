/*
 * arm!32 (ARM32.md): the interface between arm32.dll proper (ported/base/arm32/dll, Microsoft C with the
 * headers of NT) and its x86 processor, Box86's interpreter and translator (third_party/box86, compiled
 * with clang by build/make-arm32lib.sh into arm32cpu.lib, with the files of this directory).
 * Plain C that both compilers take; no header of either side is needed.
 */
#ifndef ARM32CPU_H
#define ARM32CPU_H

typedef unsigned int A32U32;
typedef unsigned short A32U16;
typedef unsigned char A32U8;

/* The CONTEXT of x86 Windows (winnt.h, _X86_). */
#define X86_CONTEXT_i386               0x00010000
#define X86_CONTEXT_CONTROL            (X86_CONTEXT_i386 | 0x01)
#define X86_CONTEXT_INTEGER            (X86_CONTEXT_i386 | 0x02)
#define X86_CONTEXT_SEGMENTS           (X86_CONTEXT_i386 | 0x04)
#define X86_CONTEXT_FLOATING_POINT     (X86_CONTEXT_i386 | 0x08)
#define X86_CONTEXT_DEBUG_REGISTERS    (X86_CONTEXT_i386 | 0x10)
#define X86_CONTEXT_EXTENDED_REGISTERS (X86_CONTEXT_i386 | 0x20)
#define X86_CONTEXT_FULL               (X86_CONTEXT_CONTROL | X86_CONTEXT_INTEGER | X86_CONTEXT_SEGMENTS)

typedef struct _X86_FLOATING_SAVE_AREA {
    A32U32 ControlWord, StatusWord, TagWord, ErrorOffset, ErrorSelector, DataOffset, DataSelector;
    A32U8 RegisterArea[80];
    A32U32 Cr0NpxState;
} X86_FLOATING_SAVE_AREA;

typedef struct _X86_CONTEXT {
    A32U32 ContextFlags;
    A32U32 Dr0, Dr1, Dr2, Dr3, Dr6, Dr7;
    X86_FLOATING_SAVE_AREA FloatSave;
    A32U32 SegGs, SegFs, SegEs, SegDs;
    A32U32 Edi, Esi, Ebx, Edx, Ecx, Eax;
    A32U32 Ebp, Eip, SegCs, EFlags, Esp, SegSs;
    A32U8 ExtendedRegisters[512];           /* FXSAVE */
} X86_CONTEXT;                              /* 0x2CC bytes */

/* The selectors of user mode on x86 NT. */
#define X86_CS 0x1B
#define X86_DS 0x23
#define X86_FS 0x3B

/* Where the system service stubs of x86 XP call: SharedUserData->SystemCall, which the x86 kernel fills
 * with "mov edx,esp; sysenter; ret" (or int 2e). On this machine nothing is there to run: a transfer to
 * the address ends the run with A32_EV_SYSCALL. */
#define A32_SYSCALL_ADDRESS 0x7FFE0300

/* The registers of the x86 processor of a thread, in the order of Box86 (and of the instruction encoding). */
enum { A32_EAX, A32_ECX, A32_EDX, A32_EBX, A32_ESP, A32_EBP, A32_ESI, A32_EDI };

/* Why Arm32CpuRun came back. */
#define A32_EV_SYSCALL   1      /* at A32_SYSCALL_ADDRESS: eax the number, the arguments at [esp+8] */
#define A32_EV_INT       2      /* "int n" was executed: Param the number; eip is past the instruction */
#define A32_EV_EXCEPTION 3      /* the processor raises: Code, Address (of the instruction; eip is set to
                                   it), Param and Param2 as ExceptionInformation */

typedef struct _A32_EVENT {
    int Type;
    A32U32 Code;
    A32U32 Address;
    A32U32 Param, Param2;
    int NumberParameters;
} A32_EVENT;

typedef struct _A32_CPU A32_CPU;            /* x86emu_t */

/* What the processor asks of arm32.dll. */
typedef struct _A32_HOST {
    void *(*Alloc)(unsigned Bytes);                         /* zeroed; from the heap of arm32.dll */
    void (*Free)(void *Block);
    void (*Log)(const char *Text);
    unsigned (*QueryProtection)(A32U32 Address, A32U32 *RegionEnd);  /* A32_PROT_*, 0 when not accessible */
    void *(*AllocCode)(unsigned Bytes);                     /* memory that can be run, top down */
    void (*FreeCode)(void *Base);
    void (*FlushCode)(void *Base, unsigned Bytes);
    void (*EnterLock)(void *Lock);                          /* a critical section of 24 bytes, Init first */
    int (*TryLock)(void *Lock);
    void (*LeaveLock)(void *Lock);
    void (*InitLock)(void *Lock);
    A32U32 (*ThreadId)(void);
    void (*Yield)(void);
    unsigned long long (*Ticks)(void);                      /* 100 ns units */
    int LogLevel;                                           /* 0 none, 1 information, 2 debug */
    int NoTranslator;                                       /* the interpreter alone */
} A32_HOST;

#define A32_PROT_READ  1
#define A32_PROT_WRITE 2
#define A32_PROT_EXEC  4

int Arm32CpuProcessInit(const A32_HOST *Host);
A32_CPU *Arm32CpuThreadInit(A32U32 Teb);
void Arm32CpuThreadFree(A32_CPU *Cpu);
A32U32 *Arm32CpuRegisters(A32_CPU *Cpu);                    /* the eight, to read and write */
A32U32 Arm32CpuGetEip(A32_CPU *Cpu);
void Arm32CpuSetEip(A32_CPU *Cpu, A32U32 Eip);
void Arm32CpuGetContext(A32_CPU *Cpu, X86_CONTEXT *Context);    /* the parts ContextFlags names */
void Arm32CpuSetContext(A32_CPU *Cpu, const X86_CONTEXT *Context);
void Arm32CpuRun(A32_CPU *Cpu, A32_EVENT *Event);

/* A transfer of x86 code to From goes to To (routines of this machine's user32.dll that the x86 side is
 * handed: dll/win.c). */
void Arm32CpuAddAlternate(A32U32 From, A32U32 To);

/* The memory of the x86 side changed under [Address, Address+Bytes): freed or unmapped (Gone), or its
 * protection changed. Translations of code there are dropped or marked to be checked. */
void Arm32CpuMemoryChanged(A32U32 Address, A32U32 Bytes, int Gone);

/* A fault of this machine at Pc in a thread of the x86 side: Regs the sixteen registers (r0 to pc) at the fault. Returns
 * A32_FAULT_X86 when the registers of Cpu now hold the x86 state at the faulting x86 instruction (eip at
 * it), A32_FAULT_COMPILING when the translator was reading x86 code and *Resume is to be called with the
 * stack as it was (it does not return there; the translation is given up), A32_FAULT_NONE when the fault
 * is neither. Locks of the processor that the thread held are released. */
#define A32_FAULT_NONE      0
#define A32_FAULT_X86       1
#define A32_FAULT_COMPILING 2
int Arm32CpuFault(A32_CPU *Cpu, A32U32 Pc, const A32U32 *Regs, void (**Resume)(void));

/* The state of another thread that was stopped at Pc (NtGetContextThread): as Arm32CpuFault, but no lock
 * is touched; returns 0 when the registers of Cpu are the state as they are. */
int Arm32CpuSyncStopped(A32_CPU *Cpu, A32U32 Pc, const A32U32 *Regs);

/* cpu/arm/call.S */
/* A system service of this machine for the x86 side: Number in r12 as the stubs of ntdll have it, the
 * arguments from Args, with the stack pointer taken below X86Sp for the call (callbacks and APCs of the
 * kernel are then built below what the x86 program has on its stack, as on x86). *SavedSp receives the
 * stack pointer of the caller for the time of the call. */
A32U32 Arm32SystemService(A32U32 Number, const A32U32 *RegArgs, const A32U32 *StackArgs, A32U32 StackCount, A32U32 X86Sp, A32U32 *SavedSp);
/* Calls Function(Argument) with the stack pointer set to Stack; does not return. */
void Arm32SwitchStack(void *Argument, void *Stack, void (*Function)(void *));

#endif
