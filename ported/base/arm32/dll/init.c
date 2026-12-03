/*++

Module Name:

    init.c

Abstract:

    arm!32 (arm32p.h): the start of the x86 side of a process and of each of its threads.

    This machine's ntdll.dll (ldrinit.c) calls Arm32LdrpInitialize for every thread of a process
    whose image is for the x86, in place of its own initialization of the thread, with the context
    the thread was created with. The first call sets the process up: the x86 processor, the x86
    ntdll.dll mapped from the directory of x86 files, the service table (loop.c). Each call gives
    the thread a processor and a stack for this machine's code, turns the start context into an
    x86 one and runs the x86 LdrInitializeThunk as the x86 kernel would have: as a user APC
    delivered to KiUserApcDispatcher, which ends in NtContinue of the start context.

--*/

#include "arm32p.h"

PVOID A32Heap;
PVOID A32NtdllBase;
ULONG A32LdrInitializeThunk, A32KiUserApcDispatcher, A32KiUserCallbackDispatcher, A32KiUserExceptionDispatcher;
int A32LogLevel;

static HANDLE A32LogFile;
static LONG A32ProcessState;            // 0 not started, 1 being set up, 2 ready
static int A32NoTranslator;
static A32_HOST A32Host;

#define A32_EMU_STACK (256 * 1024)

LONG __cdecl _InterlockedCompareExchange(LONG volatile *Destination, LONG Exchange, LONG Comparand);
LONG __cdecl _InterlockedExchange(LONG volatile *Target, LONG Value);
#pragma intrinsic(_InterlockedCompareExchange, _InterlockedExchange)

//
// The log: a file in the system root, when the registry asks for one
// (HKLM\Software\PiXP\arm32: LogLevel, a DWORD; 1 information, 2 also every service that fails, 3 and more the processor's own).
//

VOID
A32LogText (
    const char *Text
    )
{
    IO_STATUS_BLOCK Iosb;

    if (A32LogFile != NULL) {
        NtWriteFile(A32LogFile, NULL, NULL, NULL, &Iosb, (PVOID)Text, (ULONG)strlen(Text), NULL, NULL);
    }
}

VOID
A32Log (
    int Level,
    const char *Format,
    ...
    )
{
    char Buffer[512];
    va_list Args;
    int Length;

    if (Level > A32LogLevel || A32LogFile == NULL) {
        return;
    }

    Length = _snprintf(Buffer, 24, "%04x.%04x ", (ULONG)(ULONG_PTR)NtCurrentTeb()->ClientId.UniqueProcess,
                       (ULONG)(ULONG_PTR)NtCurrentTeb()->ClientId.UniqueThread);
    va_start(Args, Format);
    _vsnprintf(Buffer + Length, sizeof(Buffer) - Length - 1, Format, Args);
    va_end(Args);
    Buffer[sizeof(Buffer) - 1] = 0;
    A32LogText(Buffer);
}

VOID
A32Fatal (
    const char *What,
    NTSTATUS Status
    )
{
    A32Log(0, "arm32: %s (%08x); the process ends\n", What, Status);
    DbgPrint("arm32: %s (%08x); the process ends\n", What, Status);
    NtTerminateProcess(NtCurrentProcess(), Status);
}

static
VOID
A32ReadSettings (
    VOID
    )
{
    static UNICODE_STRING KeyName = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\Software\\PiXP\\arm32");
    static UNICODE_STRING LogName = RTL_CONSTANT_STRING(L"\\SystemRoot\\arm32.log");
    static PWSTR Names[2] = { L"LogLevel", L"NoTranslator" };
    OBJECT_ATTRIBUTES Obja;
    UNICODE_STRING Name;
    IO_STATUS_BLOCK Iosb;
    HANDLE Key;
    struct { KEY_VALUE_PARTIAL_INFORMATION Info; ULONG More[4]; } Value;
    ULONG Length;
    ULONG i;
    NTSTATUS Status;

    InitializeObjectAttributes(&Obja, &KeyName, OBJ_CASE_INSENSITIVE, NULL, NULL);
    Status = NtOpenKey(&Key, KEY_READ, &Obja);
    if (!NT_SUCCESS(Status)) {
        return;
    }

    for (i = 0; i < 2; i += 1) {
        RtlInitUnicodeString(&Name, Names[i]);
        Status = NtQueryValueKey(Key, &Name, KeyValuePartialInformation, &Value, sizeof(Value), &Length);
        if (NT_SUCCESS(Status) && Value.Info.Type == REG_DWORD && Value.Info.DataLength == sizeof(ULONG)) {
            if (i == 0) {
                A32LogLevel = (int)*(ULONG UNALIGNED *)Value.Info.Data;
            } else {
                A32NoTranslator = (int)*(ULONG UNALIGNED *)Value.Info.Data;
            }
        }
    }

    NtClose(Key);

    if (A32LogLevel > 0) {
        InitializeObjectAttributes(&Obja, &LogName, OBJ_CASE_INSENSITIVE, NULL, NULL);
        Status = NtCreateFile(&A32LogFile, FILE_APPEND_DATA | SYNCHRONIZE, &Obja, &Iosb, NULL,
                              FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN_IF,
                              FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0);
        if (!NT_SUCCESS(Status)) {
            A32LogFile = NULL;
        }
    }
}

//
// What the processor asks of this side (A32_HOST).
//

static void *A32HostAlloc (unsigned Bytes) { return RtlAllocateHeap(A32Heap, HEAP_ZERO_MEMORY, Bytes); }
static void A32HostFree (void *Block) { RtlFreeHeap(A32Heap, 0, Block); }
static void A32HostLog (const char *Text) { A32LogText(Text); }

static
unsigned
A32HostQueryProtection (
    A32U32 Address,
    A32U32 *RegionEnd
    )
{
    MEMORY_BASIC_INFORMATION Info;
    NTSTATUS Status;
    unsigned Protection = 0;

    Status = NtQueryVirtualMemory(NtCurrentProcess(), (PVOID)Address, MemoryBasicInformation, &Info, sizeof(Info), NULL);
    if (!NT_SUCCESS(Status)) {
        *RegionEnd = (Address & ~0xFFF) + 0x1000;
        return 0;
    }

    *RegionEnd = (A32U32)((ULONG_PTR)Info.BaseAddress + Info.RegionSize);
    if (Info.State != MEM_COMMIT || (Info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
        return 0;
    }

    switch (Info.Protect & 0xFF) {
    case PAGE_READONLY:          Protection = A32_PROT_READ; break;
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:         Protection = A32_PROT_READ | A32_PROT_WRITE; break;
    case PAGE_EXECUTE:
    case PAGE_EXECUTE_READ:      Protection = A32_PROT_READ | A32_PROT_EXEC; break;
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY: Protection = A32_PROT_READ | A32_PROT_WRITE | A32_PROT_EXEC; break;
    }

    return Protection;
}

static
void *
A32HostAllocCode (
    unsigned Bytes
    )
{
    PVOID Base = NULL;
    SIZE_T Size = Bytes;
    NTSTATUS Status;

    //
    // From the top of the address space down: the x86 program and its DLLs want the low and the
    // middle of it as they find it on x86.
    //

    Status = NtAllocateVirtualMemory(NtCurrentProcess(), &Base, 0, &Size, MEM_COMMIT | MEM_RESERVE | MEM_TOP_DOWN,
                                     PAGE_EXECUTE_READWRITE);
    return NT_SUCCESS(Status) ? Base : NULL;
}

static
void
A32HostFreeCode (
    void *Base
    )
{
    SIZE_T Size = 0;

    NtFreeVirtualMemory(NtCurrentProcess(), &Base, &Size, MEM_RELEASE);
}

static void A32HostFlushCode (void *Base, unsigned Bytes) { NtFlushInstructionCache(NtCurrentProcess(), Base, Bytes); }
static void A32HostEnterLock (void *Lock) { RtlEnterCriticalSection((PRTL_CRITICAL_SECTION)Lock); }
static int A32HostTryLock (void *Lock) { return RtlTryEnterCriticalSection((PRTL_CRITICAL_SECTION)Lock) != FALSE; }
static void A32HostLeaveLock (void *Lock) { RtlLeaveCriticalSection((PRTL_CRITICAL_SECTION)Lock); }
static void A32HostInitLock (void *Lock) { RtlInitializeCriticalSection((PRTL_CRITICAL_SECTION)Lock); }
static A32U32 A32HostThreadId (void) { return (A32U32)(ULONG_PTR)NtCurrentTeb()->ClientId.UniqueThread; }
static void A32HostYield (void) { NtYieldExecution(); }

static
unsigned long long
A32HostTicks (
    void
    )
{
    LARGE_INTEGER Time;

    NtQuerySystemTime(&Time);
    return (unsigned long long)Time.QuadPart;
}

//
// The x86 ntdll.dll.
//

PVOID
A32GetExport (
    PVOID Base,
    const char *Name
    )
{
    PIMAGE_NT_HEADERS Nt = RtlImageNtHeader(Base);
    PIMAGE_EXPORT_DIRECTORY Exports;
    PULONG Names, Functions;
    PUSHORT Ordinals;
    ULONG Rva;
    LONG Low, High, Middle;
    int Compare;

    Rva = Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    if (Rva == 0) {
        return NULL;
    }

    Exports = (PIMAGE_EXPORT_DIRECTORY)((PUCHAR)Base + Rva);
    Names = (PULONG)((PUCHAR)Base + Exports->AddressOfNames);
    Ordinals = (PUSHORT)((PUCHAR)Base + Exports->AddressOfNameOrdinals);
    Functions = (PULONG)((PUCHAR)Base + Exports->AddressOfFunctions);

    Low = 0;
    High = (LONG)Exports->NumberOfNames - 1;
    while (Low <= High) {
        Middle = (Low + High) / 2;
        Compare = strcmp(Name, (const char *)Base + Names[Middle]);
        if (Compare == 0) {
            return (PUCHAR)Base + Functions[Ordinals[Middle]];
        }
        if (Compare < 0) {
            High = Middle - 1;
        } else {
            Low = Middle + 1;
        }
    }

    return NULL;
}

static
ULONG
A32SectionProtection (
    ULONG Characteristics
    )
{
    if (Characteristics & IMAGE_SCN_MEM_EXECUTE) {
        return (Characteristics & IMAGE_SCN_MEM_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
    }
    return (Characteristics & IMAGE_SCN_MEM_WRITE) ? PAGE_READWRITE : PAGE_READONLY;
}

static
NTSTATUS
A32RelocateImage (
    PVOID Base
    )

/*++

    The x86 ntdll.dll could not be mapped where it is linked for: its relocations are applied here
    (on x86 the kernel maps it at its address in every process, and nothing else would). The image
    is made writable for that and each section given its protection again.

--*/

{
    PIMAGE_NT_HEADERS Nt = RtlImageNtHeader(Base);
    PIMAGE_SECTION_HEADER Section;
    PIMAGE_BASE_RELOCATION Block, End;
    LONG Delta = (LONG)((ULONG_PTR)Base - Nt->OptionalHeader.ImageBase);
    ULONG Rva, Size, Count, i, Old;
    PUSHORT Entry;
    PVOID Address;
    SIZE_T Bytes;
    NTSTATUS Status;

    Rva = Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].VirtualAddress;
    Size = Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].Size;
    if (Rva == 0 || Size == 0) {
        return STATUS_CONFLICTING_ADDRESSES;
    }

    Section = IMAGE_FIRST_SECTION(Nt);
    for (i = 0; i < Nt->FileHeader.NumberOfSections; i += 1) {
        Address = (PUCHAR)Base + Section[i].VirtualAddress;
        Bytes = Section[i].Misc.VirtualSize;
        Status = NtProtectVirtualMemory(NtCurrentProcess(), &Address, &Bytes, PAGE_READWRITE, &Old);
        if (!NT_SUCCESS(Status)) {
            return Status;
        }
    }

    Block = (PIMAGE_BASE_RELOCATION)((PUCHAR)Base + Rva);
    End = (PIMAGE_BASE_RELOCATION)((PUCHAR)Block + Size);
    while (Block < End && Block->SizeOfBlock >= sizeof(IMAGE_BASE_RELOCATION)) {
        Count = (Block->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(USHORT);
        Entry = (PUSHORT)(Block + 1);
        for (i = 0; i < Count; i += 1) {
            if ((Entry[i] >> 12) == IMAGE_REL_BASED_HIGHLOW) {
                *(LONG UNALIGNED *)((PUCHAR)Base + Block->VirtualAddress + (Entry[i] & 0xFFF)) += Delta;
            }
        }
        Block = (PIMAGE_BASE_RELOCATION)((PUCHAR)Block + Block->SizeOfBlock);
    }

    for (i = 0; i < Nt->FileHeader.NumberOfSections; i += 1) {
        Address = (PUCHAR)Base + Section[i].VirtualAddress;
        Bytes = Section[i].Misc.VirtualSize;
        NtProtectVirtualMemory(NtCurrentProcess(), &Address, &Bytes,
                               A32SectionProtection(Section[i].Characteristics), &Old);
    }

    return STATUS_SUCCESS;
}

static
VOID
A32MapNtdll (
    VOID
    )
{
    static UNICODE_STRING Name = RTL_CONSTANT_STRING(L"\\SystemRoot\\" A32_X86_DIRECTORY L"\\ntdll.dll");
    OBJECT_ATTRIBUTES Obja;
    IO_STATUS_BLOCK Iosb;
    HANDLE File, Section;
    PIMAGE_NT_HEADERS Nt;
    SIZE_T ViewSize = 0;
    NTSTATUS Status;

    InitializeObjectAttributes(&Obja, &Name, OBJ_CASE_INSENSITIVE, NULL, NULL);
    Status = NtOpenFile(&File, FILE_EXECUTE | FILE_READ_DATA | SYNCHRONIZE, &Obja, &Iosb,
                        FILE_SHARE_READ | FILE_SHARE_DELETE, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
    if (!NT_SUCCESS(Status)) {
        A32Fatal("the x86 ntdll.dll is not in the directory of x86 files", Status);
    }

    Status = NtCreateSection(&Section, SECTION_ALL_ACCESS, NULL, NULL, PAGE_EXECUTE, SEC_IMAGE, File);
    NtClose(File);
    if (!NT_SUCCESS(Status)) {
        A32Fatal("no section of the x86 ntdll.dll", Status);
    }

    A32NtdllBase = NULL;
    Status = NtMapViewOfSection(Section, NtCurrentProcess(), &A32NtdllBase, 0, 0, NULL, &ViewSize, ViewShare, 0,
                                PAGE_READWRITE);
    NtClose(Section);
    if (!NT_SUCCESS(Status)) {
        A32Fatal("the x86 ntdll.dll cannot be mapped", Status);
    }

    Nt = RtlImageNtHeader(A32NtdllBase);
    if (Nt == NULL || Nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386) {
        A32Fatal("the ntdll.dll of the directory of x86 files is not an x86 image", STATUS_INVALID_IMAGE_FORMAT);
    }

    if ((ULONG_PTR)A32NtdllBase != Nt->OptionalHeader.ImageBase) {
        A32Log(1, "the x86 ntdll.dll is at %p, not at %08x: relocated\n", A32NtdllBase, Nt->OptionalHeader.ImageBase);
        Status = A32RelocateImage(A32NtdllBase);
        if (!NT_SUCCESS(Status)) {
            A32Fatal("the x86 ntdll.dll cannot be relocated", Status);
        }
    }

    A32LdrInitializeThunk = (ULONG)(ULONG_PTR)A32GetExport(A32NtdllBase, "LdrInitializeThunk");
    A32KiUserApcDispatcher = (ULONG)(ULONG_PTR)A32GetExport(A32NtdllBase, "KiUserApcDispatcher");
    A32KiUserCallbackDispatcher = (ULONG)(ULONG_PTR)A32GetExport(A32NtdllBase, "KiUserCallbackDispatcher");
    A32KiUserExceptionDispatcher = (ULONG)(ULONG_PTR)A32GetExport(A32NtdllBase, "KiUserExceptionDispatcher");
    if (A32LdrInitializeThunk == 0 || A32KiUserApcDispatcher == 0 || A32KiUserCallbackDispatcher == 0 ||
        A32KiUserExceptionDispatcher == 0) {
        A32Fatal("the x86 ntdll.dll lacks an entry point of the kernel", STATUS_ENTRYPOINT_NOT_FOUND);
    }
}

static
VOID
A32ProcessInit (
    VOID
    )
{
    PPEB Peb = NtCurrentPeb();

    A32Heap = RtlCreateHeap(HEAP_GROWABLE, NULL, 0, 0, NULL, NULL);
    if (A32Heap == NULL) {
        A32Fatal("no heap", STATUS_NO_MEMORY);
    }

    A32ReadSettings();
    A32Log(1, "arm32: process %wZ\n", &Peb->ProcessParameters->ImagePathName);

    A32Host.Alloc = A32HostAlloc;
    A32Host.Free = A32HostFree;
    A32Host.Log = A32HostLog;
    A32Host.QueryProtection = A32HostQueryProtection;
    A32Host.AllocCode = A32HostAllocCode;
    A32Host.FreeCode = A32HostFreeCode;
    A32Host.FlushCode = A32HostFlushCode;
    A32Host.EnterLock = A32HostEnterLock;
    A32Host.TryLock = A32HostTryLock;
    A32Host.LeaveLock = A32HostLeaveLock;
    A32Host.InitLock = A32HostInitLock;
    A32Host.ThreadId = A32HostThreadId;
    A32Host.Yield = A32HostYield;
    A32Host.Ticks = A32HostTicks;
    A32Host.LogLevel = A32LogLevel > 2 ? A32LogLevel - 2 : 0;
    A32Host.NoTranslator = A32NoTranslator;

    if (!Arm32CpuProcessInit(&A32Host)) {
        A32Fatal("the x86 processor did not start", STATUS_NO_MEMORY);
    }

    A32MapNtdll();
    A32InitServices();
    A32InitThunks();
    A32InitWindows();
    A32InitRedirection();

    if (RtlAddVectoredExceptionHandler(1, A32VectoredHandler) == NULL) {
        A32Fatal("no exception handler", STATUS_NO_MEMORY);
    }

    //
    // The x86 loader takes the process as the x86 kernel would have made it: no loader data yet.
    // What this machine's loader built (its list holds ntdll.dll, arm32.dll and the image) stays
    // allocated and is not used again.
    //

    Peb->Ldr = NULL;
}

ULONG
A32X86StackBase (
    ULONG Esp
    )

/*++

    Where a frame for the x86 side may be built below Esp. Code of this machine that runs on the
    x86 program's stack at that moment (a dispatcher the kernel entered, an exception during a
    service) has its own frames below Esp: the x86 frame then goes below those. To the x86 program
    that is a gap on its stack, as if the kernel had left one.

--*/

{
    ULONG Here = (ULONG)(ULONG_PTR)&Esp;
    ULONG Base = Esp & ~3;
    ULONG From = Esp;
    ULONG Page;

    if (Here < Esp && Esp - Here < 0x100000) {
        Base = (Here - 4096) & ~3;
        From = Here;
    }

    //
    // The stack grows a page at a time, by its guard page: every page down to where the frame
    // will end is touched in turn (the largest frame is an x86 context and a record).
    //

    for (Page = (From - 1) & ~0xFFF; Page + 0x1000 > Base - 0x800; Page -= 0x1000) {
        if (*(volatile UCHAR *)(ULONG_PTR)Page) {
            continue;
        }
    }

    return Base;
}

typedef struct _A32_START {
    PA32_THREAD Thread;
    A32_LEVEL Level;
    CONTEXT Context;
} A32_START, *PA32_START;

static
VOID
A32ThreadOnEmuStack (
    PVOID Parameter
    )

/*++

    The start of a thread, now on the stack of this side: the stack the kernel knows is the x86
    program's from here on, and the x86 start context and the APC of the x86 loader are built on
    it, over what this machine's loader left there.

--*/

{
    PA32_START Start = (PA32_START)Parameter;
    PA32_THREAD Thread = Start->Thread;
    PCONTEXT Context = &Start->Context;
    PPEB Peb = NtCurrentPeb();
    X86_CONTEXT *X86;
    PULONG Frame;
    ULONG Esp;

    Esp = Context->Sp & ~3;
    if (Context->R12 != A32_START_X86 && !Thread->First) {

        //
        // A thread made by a process of this machine with a plain start address (csrss for a
        // console control event, RtlCreateUserThread): the address is x86 code of this process;
        // its parameter goes where x86 code finds it, above a return address.
        //

        Esp -= 2 * sizeof(ULONG);
        ((PULONG)(ULONG_PTR)Esp)[0] = 0;
        ((PULONG)(ULONG_PTR)Esp)[1] = Context->R0;
    }

    X86 = (X86_CONTEXT *)(ULONG_PTR)((A32X86StackBase(Esp) - sizeof(X86_CONTEXT)) & ~3);
    RtlZeroMemory(X86, sizeof(X86_CONTEXT));
    X86->ContextFlags = X86_CONTEXT_FULL;
    X86->SegCs = X86_CS;
    X86->SegDs = X86->SegEs = X86->SegSs = X86_DS;
    X86->SegFs = X86_FS;
    X86->EFlags = 0x202;
    X86->Esp = Esp;

    if (Context->R12 == A32_START_X86) {
        X86->Eip = Context->Pc;
        X86->Eax = Context->R0;
        X86->Ebx = Context->R1;
        X86->Ecx = Context->R2;
        X86->Edx = Context->R3;
        X86->Esi = Context->R4;
        X86->Edi = Context->R5;
        X86->Ebp = Context->R6;
    } else if (Thread->First) {

        //
        // The first thread, made by CreateProcess of a process of this machine: it starts in the
        // process start routine of the x86 kernel32, which has no address yet (thunk.c:
        // A32Continue).
        //

        X86->Eip = A32_EIP_PROCESS_START;
        X86->Eax = (ULONG)(ULONG_PTR)Peb->ImageBaseAddress +
                   RtlImageNtHeader(Peb->ImageBaseAddress)->OptionalHeader.AddressOfEntryPoint;
    } else {
        X86->Eip = Context->Pc & ~1;
    }

    //
    // The APC of the x86 loader: KiUserApcDispatcher finds the routine, its three arguments and
    // the context.
    //

    Frame = (PULONG)X86 - 4;
    Frame[0] = A32LdrInitializeThunk;
    Frame[1] = 0;
    Frame[2] = (ULONG)(ULONG_PTR)A32NtdllBase;
    Frame[3] = 0;

    Thread->Regs[A32_ESP] = (ULONG)(ULONG_PTR)Frame;
    Arm32CpuSetEip(Thread->Cpu, A32KiUserApcDispatcher);

    A32Log(1, "arm32: thread starts, x86 eip %08x eax %08x esp %08x%s\n", X86->Eip, X86->Eax, Esp,
           Thread->First ? " (first)" : "");

    Thread->Level = &Start->Level;
    A32Loop(Thread);
}

VOID
Arm32LdrpInitialize (
    IN PCONTEXT Context
    )

/*++

Routine Description:

    The start of a thread in a process of the x86 side; called by the loader of this machine's
    ntdll.dll in place of its own work for the thread. It does not return.

Arguments:

    Context - the context the thread was created with, of this machine.

--*/

{
    PTEB Teb = NtCurrentTeb();
    PA32_THREAD Thread;
    PA32_START Start;
    PVOID Stack = NULL;
    SIZE_T StackSize = A32_EMU_STACK;
    BOOLEAN First = FALSE;
    NTSTATUS Status;

    //
    // The first thread sets the process up; one that comes meanwhile waits for it.
    //

    if (_InterlockedCompareExchange(&A32ProcessState, 1, 0) == 0) {
        A32ProcessInit();
        First = TRUE;
        _InterlockedExchange(&A32ProcessState, 2);
    } else {
        while (A32ProcessState != 2) {
            NtYieldExecution();
        }
    }

    Status = NtAllocateVirtualMemory(NtCurrentProcess(), &Stack, 0, &StackSize, MEM_COMMIT | MEM_RESERVE | MEM_TOP_DOWN,
                                     PAGE_READWRITE);
    if (!NT_SUCCESS(Status)) {
        A32Fatal("no stack for a thread", Status);
    }

    Thread = RtlAllocateHeap(A32Heap, HEAP_ZERO_MEMORY, sizeof(A32_THREAD));
    if (Thread == NULL || (Thread->Cpu = Arm32CpuThreadInit((A32U32)(ULONG_PTR)Teb)) == NULL) {
        A32Fatal("no processor for a thread", STATUS_NO_MEMORY);
    }

    Thread->Regs = Arm32CpuRegisters(Thread->Cpu);
    Thread->EmuStack = Stack;
    Thread->EmuStackSize = (ULONG)StackSize;
    Thread->First = First;
    Teb->Vdm = Thread;

    //
    // The chain of x86 exception handlers ends in -1 (the x86 kernel starts a thread so).
    //

    Teb->NtTib.ExceptionList = (PVOID)(ULONG_PTR)-1;

    //
    // On to the stack of this side, with the start context.
    //

    Start = (PA32_START)((PUCHAR)Stack + StackSize - sizeof(A32_START) - 64);
    RtlZeroMemory(Start, sizeof(A32_START));
    Start->Thread = Thread;
    Start->Level.Type = A32_LEVEL_THREAD;
    Start->Context = *Context;
    Thread->LoopSp = ((ULONG)(ULONG_PTR)Start - 64) & ~7;
    Arm32SwitchStack(Start, (PVOID)(ULONG_PTR)Thread->LoopSp, A32ThreadOnEmuStack);
}
