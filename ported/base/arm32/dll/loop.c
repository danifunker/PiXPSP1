/*++

Module Name:

    loop.c

Abstract:

    arm!32 (arm32p.h): the run of x86 code in a thread and what ends it: a system service, an
    interrupt instruction, an exception; and the two ways the kernel enters user mode besides the
    start of a thread, a callback of win32k and a user APC, which this machine's ntdll.dll hands
    over (trampoln.asm: Arm32CallbackDispatch, Arm32ApcDispatch).

    A system service of the x86 side is the service of the same number of this machine's kernel:
    the two service tables are built from the same lists (services.tab of the kernel, of win32k),
    and tools/xpsysnum.pl checks the stubs of the x86 DLLs of the CD against the port's. The
    arguments are passed as the x86 stub has them on the stack. The few services whose arguments
    mean something else on the x86 side (a CONTEXT, a start address, a file of system32) have
    routines of their own (thunk.c).

--*/

#include "arm32p.h"

#define A32_MAX_SERVICE 0x1400          // win32k's services start at 0x1000

static A32_SERVICE *A32Services;

ULONG
A32ServiceNumber (
    const char *Name
    )

/*++

    The number of a system service, from the stub of the x86 ntdll.dll: "mov eax, number".

--*/

{
    PUCHAR Stub = A32GetExport(A32NtdllBase, Name);

    if (Stub == NULL || Stub[0] != 0xB8) {
        return (ULONG)-1;
    }

    return *(ULONG UNALIGNED *)(Stub + 1);
}

VOID
A32SetService (
    const char *Name,
    A32_SERVICE Routine
    )
{
    ULONG Number = A32ServiceNumber(Name);

    if (Number >= A32_MAX_SERVICE) {
        A32Log(1, "arm32: the x86 ntdll.dll has no service %s\n", Name);
        return;
    }

    A32Services[Number] = Routine;
}

VOID
A32SetServiceNumber (
    ULONG Number,
    A32_SERVICE Routine
    )
{
    if (Number < A32_MAX_SERVICE) {
        A32Services[Number] = Routine;
    }
}

VOID
A32InitServices (
    VOID
    )
{
    A32Services = RtlAllocateHeap(A32Heap, HEAP_ZERO_MEMORY, A32_MAX_SERVICE * sizeof(A32_SERVICE));
    if (A32Services == NULL) {
        A32Fatal("no service table", STATUS_NO_MEMORY);
    }
}

ULONG
A32Generic (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    The service of this machine with the arguments as they are. The stack pointer for the call is
    taken below the x86 stack pointer (Arm32SystemService).

--*/

{
    ULONG Registers[4];
    ULONG i;

    for (i = 0; i < 4; i += 1) {
        Registers[i] = i < Count ? Args[i] : 0;
    }

    return Arm32SystemService(Number, Registers, Args + 4, Count > 4 ? Count - 4 : 0,
                              Thread->Regs[A32_ESP] - 16, &Thread->SavedSp);
}

ULONG
A32Native (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG A0,
    ULONG A1,
    ULONG A2,
    ULONG A3
    )

/*++

    A service of up to four arguments that this side makes for the x86 side, the stack pointer
    below the x86 one as for any other (a service that may wait, or deliver an APC).

--*/

{
    ULONG Registers[4];

    Registers[0] = A0;
    Registers[1] = A1;
    Registers[2] = A2;
    Registers[3] = A3;
    return Arm32SystemService(Number, Registers, Registers, 0, Thread->Regs[A32_ESP] - 16, &Thread->SavedSp);
}

static
VOID
A32SystemCall (
    PA32_THREAD Thread
    )

/*++

    The x86 code called SharedUserData->SystemCall: eax is the service, [esp] the return address
    into the stub, [esp+4] that of the stub's caller, the arguments from [esp+8]. Their number is
    in the stub itself: the instruction it returns to is "ret n".

--*/

{
    A32U32 *Regs = Thread->Regs;
    ULONG Esp = Regs[A32_ESP];
    ULONG Number = Regs[A32_EAX];
    PUCHAR Return = (PUCHAR)(ULONG_PTR)*(PULONG)(ULONG_PTR)Esp;
    PULONG Args = (PULONG)(ULONG_PTR)(Esp + 8);
    ULONG Count = 0;
    ULONG Saved[8];
    ULONG SavedEip;
    PA32_LEVEL Level = Thread->Level;
    ULONG LoopSp = Thread->LoopSp;
    ULONG Status;
    ULONG i;

    if (Return[0] == 0xC2) {
        Count = *(USHORT UNALIGNED *)(Return + 1) / sizeof(ULONG);
    } else if (Return[0] != 0xC3) {
        A32Log(1, "arm32: service %x called from %p, which is not a stub\n", Number, Return);
    }

    //
    // The x86 state as it is when the service returns: the kernel may run x86 code meanwhile (a
    // callback, an APC), which starts from there, and whose registers are not this call's.
    //

    Regs[A32_ESP] = Esp + sizeof(ULONG);
    Arm32CpuSetEip(Thread->Cpu, (A32U32)(ULONG_PTR)Return);
    for (i = 0; i < 8; i += 1) {
        Saved[i] = Regs[i];
    }
    SavedEip = (ULONG)(ULONG_PTR)Return;

    if (Number >= 0x1000 && !A32WindowsMapped) {
        A32MapClientRoutines();         // the first service of win32k: win.c
    }

    if (Number < A32_MAX_SERVICE && A32Services[Number] != NULL) {
        Status = A32Services[Number](Thread, Number, Args, Count);
    } else {
        Status = A32Generic(Thread, Number, Args, Count);
    }

    if (Thread->ContextReplaced) {
        Thread->ContextReplaced = FALSE;
        return;
    }

    if (A32LogLevel >= 2 && (LONG)Status < 0) {
        A32Log(2, "arm32: service %x from %p: %08x (%08x %08x %08x %08x)\n", Number, Return, Status,
               Count > 0 ? Args[0] : 0, Count > 1 ? Args[1] : 0, Count > 2 ? Args[2] : 0, Count > 3 ? Args[3] : 0);
    }

    Thread->Level = Level;
    Thread->LoopSp = LoopSp;
    for (i = 0; i < 8; i += 1) {
        Regs[i] = Saved[i];
    }
    Arm32CpuSetEip(Thread->Cpu, SavedEip);
    Regs[A32_EAX] = Status;
}

static
VOID
A32Raise (
    PA32_THREAD Thread,
    NTSTATUS Code,
    ULONG Address,
    ULONG Count,
    ULONG P0,
    ULONG P1,
    ULONG P2
    )
{
    EXCEPTION_RECORD Record;

    RtlZeroMemory(&Record, sizeof(Record));
    Record.ExceptionCode = Code;
    Record.ExceptionAddress = (PVOID)(ULONG_PTR)Address;
    Record.NumberParameters = Count;
    Record.ExceptionInformation[0] = P0;
    Record.ExceptionInformation[1] = P1;
    Record.ExceptionInformation[2] = P2;
    A32RaiseX86(Thread, &Record, TRUE);
}

VOID
A32RaiseX86 (
    PA32_THREAD Thread,
    PEXCEPTION_RECORD Record,
    BOOLEAN FirstChance
    )

/*++

    An exception of the x86 side, with the x86 registers as they are to be reported. It goes
    through the kernel, as one of this machine: a debugger of the process sees it, and it comes
    back to user mode through this machine's dispatcher, whose first handler is A32VectoredHandler;
    a second chance ends the process there.

--*/

{
    EXCEPTION_RECORD Local;
    CONTEXT Context;
    NTSTATUS Status;

    Local = *Record;
    Thread->Raising = TRUE;
    RtlCaptureContext(&Context);
    Status = NtRaiseException(&Local, &Context, FirstChance);
    A32Fatal("an exception of the x86 side could not be raised", Status);
}

static
VOID
A32Interrupt (
    PA32_THREAD Thread,
    ULONG Vector
    )

/*++

    "int n" of x86 code; eip is past the instruction.

--*/

{
    A32U32 *Regs = Thread->Regs;
    ULONG Eip = Arm32CpuGetEip(Thread->Cpu);

    switch (Vector) {

    case 0x2B:

        //
        // The return from a callback (KiUserCallbackDispatcher of the x86 ntdll): eax the status,
        // ecx and edx the result. The kernel goes back into the service that called out.
        //

        NtCallbackReturn((PVOID)(ULONG_PTR)Regs[A32_ECX], Regs[A32_EDX], (NTSTATUS)Regs[A32_EAX]);
        A32Raise(Thread, STATUS_NO_CALLBACK_ACTIVE, Eip - 2, 0, 0, 0, 0);
        break;

    case 0x2D:

        //
        // The debug service (DbgPrint, DbgPrompt, symbols): eax the service, ecx and edx its
        // arguments. A print goes to this machine's; the kernel skips the byte after the
        // instruction.
        //

        if (Regs[A32_EAX] == 1 && Regs[A32_ECX] != 0) {
            DbgPrint("%.*s", Regs[A32_EDX], (PCHAR)(ULONG_PTR)Regs[A32_ECX]);
        }
        Regs[A32_EAX] = STATUS_SUCCESS;
        Arm32CpuSetEip(Thread->Cpu, Eip + 1);
        break;

    case 0x03:
        Arm32CpuSetEip(Thread->Cpu, Eip - 1);
        A32Raise(Thread, STATUS_BREAKPOINT, Eip - 1, 3, 0, Regs[A32_ECX], Regs[A32_EDX]);
        break;

    case 0x2C:
        Arm32CpuSetEip(Thread->Cpu, Eip - 2);
        A32Raise(Thread, ((NTSTATUS)0xC0000420L), Eip - 2, 0, 0, 0, 0);
        break;

    default:

        //
        // A vector user mode may not call: a general protection fault, which NT reports as an
        // access violation of no address.
        //

        Arm32CpuSetEip(Thread->Cpu, Eip - 2);
        A32Raise(Thread, STATUS_ACCESS_VIOLATION, Eip - 2, 2, 0, 0xFFFFFFFF, 0);
        break;
    }
}

VOID
A32Loop (
    PA32_THREAD Thread
    )
{
    A32_EVENT Event;

    for (;;) {
        Thread->InCpu = TRUE;
        Arm32CpuRun(Thread->Cpu, &Event);
        Thread->InCpu = FALSE;

        switch (Event.Type) {
        case A32_EV_SYSCALL:
            A32SystemCall(Thread);
            break;

        case A32_EV_INT:
            A32Interrupt(Thread, Event.Param);
            break;

        case A32_EV_EXCEPTION:
            if (Event.Code == STATUS_BREAKPOINT) {
                A32Raise(Thread, Event.Code, Event.Address, 3, 0, Thread->Regs[A32_ECX], Thread->Regs[A32_EDX]);
            } else {
                A32Raise(Thread, Event.Code, Event.Address, Event.NumberParameters, Event.Param, Event.Param2, 0);
            }
            break;

        default:
            A32Fatal("the x86 processor stopped for no reason", STATUS_UNSUCCESSFUL);
        }
    }
}

VOID
A32LoopRestart (
    PA32_THREAD Thread
    )

/*++

    Where a thread goes on after an exception was turned into one of the x86 side: the loop of its
    level again, from the top of the level's part of the stack.

--*/

{
    A32Loop(Thread);
}

static
VOID
A32LogX86State (
    PA32_THREAD Thread,
    ULONG Eip
    )

/*++

    For the log: the module of the x86 side an address is in, and the x86 registers.

--*/

{
    PPEB_LDR_DATA Ldr = NtCurrentPeb()->Ldr;
    PLIST_ENTRY Next;
    PLDR_DATA_TABLE_ENTRY Entry;
    A32U32 *Regs = Thread->Regs;

    if (A32LogLevel < 1) {
        return;
    }

    A32Log(1, "arm32:   eax %08x ecx %08x edx %08x ebx %08x esp %08x ebp %08x esi %08x edi %08x\n",
           Regs[A32_EAX], Regs[A32_ECX], Regs[A32_EDX], Regs[A32_EBX], Regs[A32_ESP], Regs[A32_EBP], Regs[A32_ESI],
           Regs[A32_EDI]);
    if (Regs[A32_ESP] > 0x10000 && (Regs[A32_ESP] & 3) == 0) {
        PULONG Stack = (PULONG)(ULONG_PTR)Regs[A32_ESP];

        A32Log(1, "arm32:   stack %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n", Stack[0], Stack[1], Stack[2],
               Stack[3], Stack[4], Stack[5], Stack[6], Stack[7], Stack[8], Stack[9], Stack[10], Stack[11]);
    }

    if (Ldr == NULL) {
        return;
    }

    for (Next = Ldr->InLoadOrderModuleList.Flink; Next != &Ldr->InLoadOrderModuleList; Next = Next->Flink) {
        Entry = CONTAINING_RECORD(Next, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        if (Eip >= (ULONG)(ULONG_PTR)Entry->DllBase && Eip < (ULONG)(ULONG_PTR)Entry->DllBase + Entry->SizeOfImage) {
            A32Log(1, "arm32:   in %wZ at %p, offset %x\n", &Entry->BaseDllName, Entry->DllBase,
                   Eip - (ULONG)(ULONG_PTR)Entry->DllBase);
            return;
        }
    }

    A32Log(1, "arm32:   in no module of the x86 side\n");
}

LONG
NTAPI
A32VectoredHandler (
    struct _EXCEPTION_POINTERS *Info
    )

/*++

Routine Description:

    The first handler of every exception in the process (this machine's RtlDispatchException calls
    the vectored handlers before it looks at any frame, and frames of this machine's code are of
    no interest here: no handler of the x86 program is among them).

    The exception becomes one of the x86 side: the x86 kernel's frame for KiUserExceptionDispatcher
    is built on the x86 stack (the record, the x86 context, pointers to both) and the thread goes
    on in the loop of its level, which runs the x86 dispatcher.

    Where the exception came from decides the x86 registers of the context:
      - raised for the x86 side (A32RaiseX86): they are set;
      - a fault in the processor (translated code, the interpreter): the processor says
        (Arm32CpuFault); a fault while it was reading x86 code to translate only ends the
        translation;
      - a fault or a raise in this DLL or in a service made for the x86 side: the state after the
        service.

--*/

{
    PA32_THREAD Thread = A32CurrentThread();
    PEXCEPTION_RECORD Record = Info->ExceptionRecord;
    PCONTEXT Context = Info->ContextRecord;
    A32U32 *Regs;
    X86_CONTEXT *X86;
    PEXCEPTION_RECORD X86Record;
    PULONG Frame;
    void (*Resume)(void);
    ULONG Eip;

    if (Thread == NULL) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    if (Thread->Raising) {
        Thread->Raising = FALSE;
    } else {
        if (Thread->InCpu) {
            if (Arm32CpuFault(Thread->Cpu, Context->Pc, &Context->R0, &Resume) == A32_FAULT_COMPILING) {
                Context->Pc = (ULONG)(ULONG_PTR)Resume & ~1;
                Context->Cpsr = (Context->Cpsr & ~0x0600FC00) | 0x20;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
            Thread->InCpu = FALSE;
        }
        A32Log(1, "arm32: exception %08x at %p (x86 eip %08x)\n", Record->ExceptionCode, Record->ExceptionAddress,
               Arm32CpuGetEip(Thread->Cpu));
        Record->ExceptionAddress = (PVOID)(ULONG_PTR)Arm32CpuGetEip(Thread->Cpu);
    }

    Regs = Thread->Regs;
    Eip = Arm32CpuGetEip(Thread->Cpu);

    //
    // What the x86 kernel leaves on the user stack for KiUserExceptionDispatcher.
    //

    X86 = (X86_CONTEXT *)(ULONG_PTR)((A32X86StackBase(Regs[A32_ESP]) - sizeof(X86_CONTEXT)) & ~3);
    X86Record = (PEXCEPTION_RECORD)((ULONG_PTR)X86 - sizeof(EXCEPTION_RECORD));
    Frame = (PULONG)X86Record - 2;

    X86->ContextFlags = X86_CONTEXT_FULL | X86_CONTEXT_FLOATING_POINT | X86_CONTEXT_DEBUG_REGISTERS |
                        X86_CONTEXT_EXTENDED_REGISTERS;
    Arm32CpuGetContext(Thread->Cpu, X86);
    *X86Record = *Record;
    X86Record->ExceptionRecord = NULL;
    Frame[0] = (ULONG)(ULONG_PTR)X86Record;
    Frame[1] = (ULONG)(ULONG_PTR)X86;

    Regs[A32_ESP] = (ULONG)(ULONG_PTR)Frame;
    Arm32CpuSetEip(Thread->Cpu, A32KiUserExceptionDispatcher);

    A32Log(1, "arm32: x86 exception %08x at %08x (esp %08x)\n", Record->ExceptionCode, Eip, X86->Esp);
    if (Record->ExceptionCode == STATUS_ACCESS_VIOLATION && Record->NumberParameters >= 2) {
        A32Log(1, "arm32:   %s of %08x\n", Record->ExceptionInformation[0] ? "write" : "read",
               (ULONG)Record->ExceptionInformation[1]);
    }
    Regs[A32_ESP] = X86->Esp;
    A32LogX86State(Thread, Eip);
    Regs[A32_ESP] = (ULONG)(ULONG_PTR)Frame;

    Context->R0 = (ULONG)(ULONG_PTR)Thread;
    Context->Sp = Thread->LoopSp;
    Context->Lr = 0;
    Context->Pc = (ULONG)(ULONG_PTR)A32LoopRestart & ~1;
    Context->Cpsr = (Context->Cpsr & ~0x0600FC00) | 0x20;
    return EXCEPTION_CONTINUE_EXECUTION;
}

//
// A level of its own: a callback, an APC. This machine's dispatcher runs on the stack the kernel
// built its frame on, the x86 program's; the level's loop runs on this side's stack, below the
// frames of the service that is in progress there.
//

typedef struct _A32_ENTER {
    PA32_THREAD Thread;
    A32_LEVEL Level;
} A32_ENTER, *PA32_ENTER;

static
VOID
A32LevelOnEmuStack (
    PVOID Parameter
    )
{
    PA32_ENTER Enter = (PA32_ENTER)Parameter;
    A32_LEVEL Level;
    PA32_THREAD Thread = Enter->Thread;

    Level = Enter->Level;
    Level.Outer = Thread->Level;
    Thread->Level = &Level;
    A32Loop(Thread);
}

NTSTATUS
Arm32CallbackDispatch (
    IN PVOID InputBuffer,
    IN ULONG InputLength,
    IN ULONG ApiNumber
    )

/*++

Routine Description:

    A callback of win32k to user mode, from KiUserCallbackDispatcher of this machine's ntdll.dll.
    The table of the PEB is the x86 user32's: its KiUserCallbackDispatcher is run, with the stack
    as the x86 kernel leaves it. The return is "int 2b" or NtCallbackReturn of the x86 side; this
    routine does not return.

--*/

{
    PA32_THREAD Thread = A32CurrentThread();
    A32_ENTER Enter;
    PULONG Frame;

    Enter.Thread = Thread;
    RtlZeroMemory(&Enter.Level, sizeof(Enter.Level));
    Enter.Level.Type = A32_LEVEL_CALLBACK;

    Frame = (PULONG)(ULONG_PTR)A32X86StackBase((ULONG)(ULONG_PTR)&Enter + sizeof(Enter)) - 4;
    Frame[0] = 0;
    Frame[1] = ApiNumber;
    Frame[2] = (ULONG)(ULONG_PTR)InputBuffer;
    Frame[3] = InputLength;
    Thread->Regs[A32_ESP] = (ULONG)(ULONG_PTR)Frame;
    Arm32CpuSetEip(Thread->Cpu, A32KiUserCallbackDispatcher);

    Thread->LoopSp = (Thread->SavedSp - 128) & ~7;
    Arm32SwitchStack(&Enter, (PVOID)(ULONG_PTR)Thread->LoopSp, A32LevelOnEmuStack);
    return STATUS_UNSUCCESSFUL;
}

VOID
Arm32ApcDispatch (
    IN PVOID NormalContext,
    IN PVOID SystemArgument1,
    IN PVOID SystemArgument2,
    IN PVOID NormalRoutine,
    IN PCONTEXT Context
    )

/*++

Routine Description:

    A user APC whose routine is x86 code, from KiUserApcDispatcher of this machine's ntdll.dll:
    the x86 KiUserApcDispatcher is run with what the x86 kernel leaves on the stack: the routine,
    its arguments and the x86 context of the interrupted code, which is the state after the
    service in progress with its status in eax. The x86 dispatcher ends in NtContinue of that
    context (thunk.c), which continues this machine's. This routine does not return.

--*/

{
    PA32_THREAD Thread = A32CurrentThread();
    A32_ENTER Enter;
    X86_CONTEXT *X86;
    PULONG Frame;

    X86 = (X86_CONTEXT *)(ULONG_PTR)((A32X86StackBase((ULONG)(ULONG_PTR)&Enter + sizeof(Enter)) - sizeof(X86_CONTEXT)) & ~3);
    X86->ContextFlags = X86_CONTEXT_FULL | X86_CONTEXT_FLOATING_POINT | X86_CONTEXT_EXTENDED_REGISTERS;
    Arm32CpuGetContext(Thread->Cpu, X86);
    X86->Eax = Context->R0;

    Frame = (PULONG)X86 - 4;
    Frame[0] = (ULONG)(ULONG_PTR)NormalRoutine;
    Frame[1] = (ULONG)(ULONG_PTR)NormalContext;
    Frame[2] = (ULONG)(ULONG_PTR)SystemArgument1;
    Frame[3] = (ULONG)(ULONG_PTR)SystemArgument2;

    Enter.Thread = Thread;
    RtlZeroMemory(&Enter.Level, sizeof(Enter.Level));
    Enter.Level.Type = A32_LEVEL_APC;
    Enter.Level.NativeApcContext = Context;
    Enter.Level.X86ApcContext = X86;

    Thread->Regs[A32_ESP] = (ULONG)(ULONG_PTR)Frame;
    Arm32CpuSetEip(Thread->Cpu, A32KiUserApcDispatcher);

    Thread->LoopSp = (Thread->SavedSp - 128) & ~7;
    Arm32SwitchStack(&Enter, (PVOID)(ULONG_PTR)Thread->LoopSp, A32LevelOnEmuStack);
}
