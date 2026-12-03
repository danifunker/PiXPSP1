/*++

Module Name:

    arm32p.h

Abstract:

    arm!32, the port's layer that runs x86 programs for Windows XP on this machine (ARM32.md): the
    private definitions of arm32.dll.

    The shape is that of WoW64 (base\wow64): the x86 program runs with the x86 DLLs of Windows, ntdll
    included, through an x86 processor in software (cpu\arm32cpu.h: Box86's translator), and control
    passes to code of this machine only where the x86 ntdll, user32 and gdi32 would enter the kernel.
    Unlike WoW64 nothing is converted there, and the x86 side has no PEB and TEB of its own: an x86
    process and this machine's kernel are both 32-bit and little-endian and lay their structures out
    alike, so the x86 code works on the very PEB, TEB and user stack the kernel knows, and a system
    service gets the arguments as the x86 stub pushed them.

--*/

#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "..\cpu\arm32cpu.h"

//
// The directory of the x86 files of Windows, below the system root. An x86 program that names a
// file of system32 gets the file of that name here when there is one (redir.c).
//

#define A32_X86_DIRECTORY L"SysX86"

//
// A level of x86 execution in a thread. The first is the thread itself; a callback of win32k and a
// user APC that arrive while the thread is in a system service run a level of their own, and end
// in the kernel (NtCallbackReturn, NtContinue of the APC's context).
//

#define A32_LEVEL_THREAD   0
#define A32_LEVEL_CALLBACK 1
#define A32_LEVEL_APC      2

typedef struct _A32_LEVEL {
    struct _A32_LEVEL *Outer;
    ULONG Type;
    PCONTEXT NativeApcContext;          // APC: the context the kernel built for the interrupted service
    X86_CONTEXT *X86ApcContext;         // APC: the x86 context handed to the x86 KiUserApcDispatcher
} A32_LEVEL, *PA32_LEVEL;

typedef struct _A32_THREAD {
    A32_CPU *Cpu;
    A32U32 *Regs;                       // the eight x86 registers (A32_EAX ...)
    PVOID EmuStack;                     // the stack of this machine's code while x86 code runs
    ULONG EmuStackSize;
    A32U32 SavedSp;                     // the stack pointer on EmuStack at the system service in progress
    ULONG LoopSp;                       // where the loop of the current level starts on EmuStack
    PA32_LEVEL Level;
    BOOLEAN InCpu;                      // in Arm32CpuRun
    BOOLEAN Raising;                    // an exception of the x86 side is on its way through the kernel
    BOOLEAN ContextReplaced;            // the service in progress set the x86 registers (NtContinue)
    BOOLEAN First;                      // the first thread of the process
} A32_THREAD, *PA32_THREAD;

//
// The thread's A32_THREAD hangs on a field of the TEB that neither side uses in such a process.
//

#define A32CurrentThread() ((PA32_THREAD)NtCurrentTeb()->Vdm)

//
// Marks in the context a thread of this machine is created with (thunk.c: NtCreateThread of the x86
// side). R12 holds the mark; the other registers then carry the x86 start context.
//

#define A32_START_X86       0x63363878  // 'x86c': Pc=Eip Sp=Esp R0=Eax R1=Ebx R2=Ecx R3=Edx R4=Esi R5=Edi R6=Ebp R7=EFlags
#define A32_START_NATIVE    0x6E363878  // 'x86n': a thread of a process of this machine made by an x86 process: R11 says which
#define A32_START_NATIVE_PROCESS 1      //   start routine of kernel32 (ntdll\ldrinit.c knows these three values);
#define A32_START_NATIVE_THREAD  2      //   0: Pc is the start address and R0 its parameter

//
// A value for Eip that stands for "the start routine of the x86 kernel32 for the first thread",
// resolved when the x86 loader has run (NtContinue).
//

#define A32_EIP_PROCESS_START 0xFFFF0001

typedef ULONG (*A32_SERVICE)(PA32_THREAD Thread, ULONG Number, ULONG *Args, ULONG Count);

// init.c
extern PVOID A32Heap;
extern PVOID A32NtdllBase;              // the x86 ntdll.dll
extern ULONG A32LdrInitializeThunk, A32KiUserApcDispatcher, A32KiUserCallbackDispatcher, A32KiUserExceptionDispatcher;
extern int A32LogLevel;
VOID A32Log(int Level, const char *Format, ...);
PVOID A32GetExport(PVOID Base, const char *Name);
VOID A32Fatal(const char *What, NTSTATUS Status);

ULONG A32X86StackBase(ULONG Esp);

// loop.c
VOID A32Loop(PA32_THREAD Thread);
VOID A32LoopRestart(PA32_THREAD Thread);
ULONG A32Generic(PA32_THREAD Thread, ULONG Number, ULONG *Args, ULONG Count);
ULONG A32Native(PA32_THREAD Thread, ULONG Number, ULONG A0, ULONG A1, ULONG A2, ULONG A3);
VOID A32RaiseX86(PA32_THREAD Thread, PEXCEPTION_RECORD Record, BOOLEAN FirstChance);
LONG NTAPI A32VectoredHandler(struct _EXCEPTION_POINTERS *Info);
VOID A32InitServices(VOID);
ULONG A32ServiceNumber(const char *Name);
VOID A32SetService(const char *Name, A32_SERVICE Routine);

VOID A32SetServiceNumber(ULONG Number, A32_SERVICE Routine);

// win.c
VOID A32InitWindows(VOID);
VOID A32MapClientRoutines(VOID);
VOID A32ImageMapped(PVOID Base);
extern BOOLEAN A32WindowsMapped;

// thunk.c
VOID A32InitThunks(VOID);

// redir.c
VOID A32InitRedirection(VOID);
POBJECT_ATTRIBUTES A32RedirectFile(POBJECT_ATTRIBUTES Attributes, POBJECT_ATTRIBUTES Local, PUNICODE_STRING LocalName, PWCHAR Buffer, ULONG BufferBytes);
