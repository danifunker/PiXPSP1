/*++

Module Name:

    thunk.c

Abstract:

    arm!32 (arm32p.h): the system services of the x86 side that cannot be passed on as they are
    (loop.c: A32Generic does the rest):

      - those that take or give the registers of a thread: NtContinue, NtRaiseException,
        NtGetContextThread, NtSetContextThread, NtCreateThread;
      - those that say what an image is for: NtMapViewOfSection, NtQuerySection;
      - those that change the memory x86 code may lie in, of which the processor has to hear:
        NtFreeVirtualMemory, NtProtectVirtualMemory, NtUnmapViewOfSection, NtFlushInstructionCache;
      - those that name a file of system32, which may have an x86 file of its own (redir.c), and
        the directory of known DLLs, which holds this machine's;
      - the end of the thread.

--*/

#include "arm32p.h"

#define ARG_PTR(n) ((PVOID)(ULONG_PTR)Args[n])

static ULONG A32NtTestAlert;
static ULONG A32NtContinue;
static ULONG A32BaseProcessStartThunk;
static ULONG A32BaseThreadStartThunk;

static
ULONG
A32FindBytes (
    PVOID Base,
    const UCHAR *Pattern,
    ULONG Length
    )

/*++

    The address of a sequence of bytes in the code of an image, 0 when it is not there once.

--*/

{
    PIMAGE_NT_HEADERS Nt = RtlImageNtHeader(Base);
    PIMAGE_SECTION_HEADER Section = IMAGE_FIRST_SECTION(Nt);
    ULONG Found = 0;
    ULONG i, j, Size;
    PUCHAR Code;

    for (i = 0; i < Nt->FileHeader.NumberOfSections; i += 1) {
        if (!(Section[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) {
            continue;
        }
        Code = (PUCHAR)Base + Section[i].VirtualAddress;
        Size = Section[i].Misc.VirtualSize;
        for (j = 0; j + Length <= Size; j += 1) {
            if (Code[j] == Pattern[0] && RtlCompareMemory(Code + j, Pattern, Length) == Length) {
                if (Found != 0) {
                    return 0;
                }
                Found = (ULONG)(ULONG_PTR)(Code + j);
            }
        }
    }

    return Found;
}

static
VOID
A32FindKernel32 (
    VOID
    )

/*++

    The two start routines of the x86 kernel32.dll, BaseProcessStartThunk and BaseThreadStartThunk.
    A thread created by an x86 process has one of them as its eip; a process of this machine that
    creates an x86 process cannot know them. They are not exported: they are found by their
    instructions, which are those of base\win32\client\i386\thunk.asm in every x86 XP
    ("xor ebp,ebp; push eax; push 0" and "xor ebp,ebp; push ebx; push eax; push 0").

--*/

{
    static const UCHAR ProcessStart[] = { 0x33, 0xED, 0x50, 0x6A, 0x00 };
    static const UCHAR ThreadStart[] = { 0x33, 0xED, 0x53, 0x50, 0x6A, 0x00 };
    static UNICODE_STRING Kernel32 = RTL_CONSTANT_STRING(L"kernel32.dll");
    PPEB_LDR_DATA Ldr = NtCurrentPeb()->Ldr;
    PLIST_ENTRY Next;
    PLDR_DATA_TABLE_ENTRY Entry;

    if (A32BaseProcessStartThunk != 0 || Ldr == NULL) {
        return;
    }

    for (Next = Ldr->InLoadOrderModuleList.Flink; Next != &Ldr->InLoadOrderModuleList; Next = Next->Flink) {
        Entry = CONTAINING_RECORD(Next, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        if (RtlEqualUnicodeString(&Entry->BaseDllName, &Kernel32, TRUE)) {
            A32BaseProcessStartThunk = A32FindBytes(Entry->DllBase, ProcessStart, sizeof(ProcessStart));
            A32BaseThreadStartThunk = A32FindBytes(Entry->DllBase, ThreadStart, sizeof(ThreadStart));
            A32Log(1, "arm32: x86 kernel32.dll at %p, process start %08x, thread start %08x\n", Entry->DllBase,
                   A32BaseProcessStartThunk, A32BaseThreadStartThunk);
            return;
        }
    }
}

static
ULONG
A32Continue (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtContinue(Context, TestAlert) of the x86 side: the x86 registers are those of the context
    from here on. The context of an APC is the exception: it ends the level of the APC, and this
    machine's context of the APC is continued, back into the service the APC interrupted.

--*/

{
    X86_CONTEXT *X86 = ARG_PTR(0);
    PA32_LEVEL Level = Thread->Level;
    A32U32 *Regs = Thread->Regs;

    if (Level->Type == A32_LEVEL_APC && Level->X86ApcContext == X86) {
        Level->NativeApcContext->R0 = X86->Eax;
        return A32Native(Thread, A32NtContinue, (ULONG)(ULONG_PTR)Level->NativeApcContext, Args[1], 0, 0);
    }

    Arm32CpuSetContext(Thread->Cpu, X86);

    if (X86->Eip == A32_EIP_PROCESS_START) {

        //
        // The first thread of a process that a process of this machine created: the x86 loader
        // has run, kernel32 is there.
        //

        A32FindKernel32();
        if (A32BaseProcessStartThunk != 0) {
            Arm32CpuSetEip(Thread->Cpu, A32BaseProcessStartThunk);
        } else {

            //
            // No kernel32: a program of the native subsystem, entered with the PEB.
            //

            Regs[A32_ESP] -= 2 * sizeof(ULONG);
            ((PULONG)(ULONG_PTR)Regs[A32_ESP])[0] = 0;
            ((PULONG)(ULONG_PTR)Regs[A32_ESP])[1] = (ULONG)(ULONG_PTR)NtCurrentPeb();
            Arm32CpuSetEip(Thread->Cpu, X86->Eax);
        }
    }

    Thread->ContextReplaced = TRUE;
    if (Args[1]) {
        A32Native(Thread, A32NtTestAlert, 0, 0, 0, 0);
    }

    return STATUS_SUCCESS;
}

static
ULONG
A32RaiseException (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtRaiseException(Record, Context, FirstChance) of the x86 side.

--*/

{
    Arm32CpuSetContext(Thread->Cpu, ARG_PTR(1));
    A32RaiseX86(Thread, ARG_PTR(0), (BOOLEAN)Args[2]);
    return STATUS_UNSUCCESSFUL;
}

static
PA32_THREAD
A32ThreadOfHandle (
    HANDLE Handle
    )

/*++

    The A32_THREAD of a thread of this process, NULL for a thread of another.

--*/

{
    THREAD_BASIC_INFORMATION Info;
    NTSTATUS Status;

    if (Handle == NtCurrentThread()) {
        return A32CurrentThread();
    }

    Status = NtQueryInformationThread(Handle, ThreadBasicInformation, &Info, sizeof(Info), NULL);
    if (!NT_SUCCESS(Status) || Info.ClientId.UniqueProcess != NtCurrentTeb()->ClientId.UniqueProcess ||
        Info.TebBaseAddress == NULL) {
        return NULL;
    }

    return (PA32_THREAD)Info.TebBaseAddress->Vdm;
}

static
ULONG
A32GetContextThread (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtGetContextThread(Thread, Context) of the x86 side, for a thread of this process: the x86
    registers of its processor; where the thread stopped in translated code they are in this
    machine's registers (Arm32CpuSyncStopped).

--*/

{
    PA32_THREAD Target = A32ThreadOfHandle((HANDLE)(ULONG_PTR)Args[0]);
    CONTEXT Context;
    NTSTATUS Status;

    if (Target == NULL) {
        return (ULONG)STATUS_NOT_SUPPORTED;
    }

    if (Target != Thread) {
        Context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        Status = NtGetContextThread((HANDLE)(ULONG_PTR)Args[0], &Context);
        if (!NT_SUCCESS(Status)) {
            return (ULONG)Status;
        }
        if (Target->InCpu) {
            Arm32CpuSyncStopped(Target->Cpu, Context.Pc, &Context.R0);
        }
    }

    Arm32CpuGetContext(Target->Cpu, ARG_PTR(1));
    return STATUS_SUCCESS;
}

static
ULONG
A32SetContextThread (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtSetContextThread(Thread, Context) of the x86 side. For another thread of this process it
    works where that thread is stopped between two runs of its processor (in a service); a thread
    stopped inside translated code keeps this machine's registers and goes on from them, so its
    new x86 registers would be lost: that is refused.

--*/

{
    PA32_THREAD Target = A32ThreadOfHandle((HANDLE)(ULONG_PTR)Args[0]);

    if (Target == NULL || (Target != Thread && Target->InCpu)) {
        A32Log(1, "arm32: NtSetContextThread of a thread that is running x86 code is not supported\n");
        return (ULONG)STATUS_NOT_SUPPORTED;
    }

    Arm32CpuSetContext(Target->Cpu, ARG_PTR(1));
    if (Target == Thread) {
        Thread->ContextReplaced = TRUE;
    }

    return STATUS_SUCCESS;
}

static
BOOLEAN
A32ProcessIsX86 (
    HANDLE Process
    )

/*++

    Whether the image of a process is for the x86 (the process a thread is created in).

--*/

{
    PROCESS_BASIC_INFORMATION Info;
    PVOID ImageBase;
    IMAGE_DOS_HEADER Dos;
    struct { ULONG Signature; IMAGE_FILE_HEADER File; } Nt;
    NTSTATUS Status;

    if (Process == NtCurrentProcess()) {
        return TRUE;
    }

    Status = NtQueryInformationProcess(Process, ProcessBasicInformation, &Info, sizeof(Info), NULL);
    if (!NT_SUCCESS(Status) || Info.PebBaseAddress == NULL) {
        return TRUE;
    }

    if (!NT_SUCCESS(NtReadVirtualMemory(Process, &Info.PebBaseAddress->ImageBaseAddress, &ImageBase, sizeof(ImageBase), NULL)) ||
        !NT_SUCCESS(NtReadVirtualMemory(Process, ImageBase, &Dos, sizeof(Dos), NULL)) ||
        !NT_SUCCESS(NtReadVirtualMemory(Process, (PUCHAR)ImageBase + Dos.e_lfanew, &Nt, sizeof(Nt), NULL))) {
        return TRUE;
    }

    return (BOOLEAN)(Nt.File.Machine == IMAGE_FILE_MACHINE_I386);
}

static
ULONG
A32CreateThread (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtCreateThread(ThreadHandle, DesiredAccess, ObjectAttributes, ProcessHandle, ClientId,
    ThreadContext, InitialTeb, CreateSuspended) of the x86 side: ThreadContext is an x86 context.
    The thread gets a context of this machine that carries it (A32_START_X86), which
    Arm32LdrpInitialize of the new thread reads.

--*/

{
    X86_CONTEXT *X86 = ARG_PTR(5);
    CONTEXT Context;
    ULONG Local[8];
    ULONG i;

    RtlZeroMemory(&Context, sizeof(Context));
    Context.ContextFlags = CONTEXT_FULL;
    Context.Pc = X86->Eip;
    Context.Sp = X86->Esp;
    Context.R0 = X86->Eax;
    Context.R1 = X86->Ebx;
    Context.R2 = X86->Ecx;
    Context.R3 = X86->Edx;
    Context.R4 = X86->Esi;
    Context.R5 = X86->Edi;
    Context.R6 = X86->Ebp;
    Context.R7 = X86->EFlags;
    Context.R12 = A32_START_X86;
    Context.Cpsr = 0x30;                // user mode, Thumb

    if (!A32ProcessIsX86((HANDLE)(ULONG_PTR)Args[3])) {

        //
        // A thread in a process of this machine (an x86 program starts one of this machine's).
        // The x86 context says where it starts by the start routines of the x86 kernel32, which
        // are not those of the kernel32 there: the loader of that process puts its own in
        // (ldrinit.c: LdrpX86CreatorContext), told which by R11.
        //

        A32FindKernel32();
        Context.R12 = A32_START_NATIVE;
        if (A32BaseProcessStartThunk != 0 && X86->Eip == A32BaseProcessStartThunk) {
            Context.R11 = A32_START_NATIVE_PROCESS;
        } else if (A32BaseThreadStartThunk != 0 && X86->Eip == A32BaseThreadStartThunk) {
            Context.R11 = A32_START_NATIVE_THREAD;
        } else {
            Context.R11 = 0;
            Context.R0 = 0;
            NtReadVirtualMemory((HANDLE)(ULONG_PTR)Args[3], (PVOID)(ULONG_PTR)(X86->Esp + sizeof(ULONG)), &Context.R0,
                                sizeof(ULONG), NULL);
            Context.Sp = X86->Esp & ~7;
        }
    }

    for (i = 0; i < 8; i += 1) {
        Local[i] = Args[i];
    }
    Local[5] = (ULONG)(ULONG_PTR)&Context;
    return A32Generic(Thread, Number, Local, 8);
}

static
ULONG
A32MapViewOfSection (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtMapViewOfSection: an x86 image mapped as an image comes back as "of another machine", which
    for the x86 side it is not: it is at its address or it is not. An image of this machine is,
    for the x86 side, of another machine.

--*/

{
    NTSTATUS Status = (NTSTATUS)A32Generic(Thread, Number, Args, Count);
    PVOID Base;
    PIMAGE_NT_HEADERS Nt;

    if (Status == STATUS_IMAGE_MACHINE_TYPE_MISMATCH && Args[1] == (ULONG)(ULONG_PTR)NtCurrentProcess()) {
        Base = *(PVOID *)ARG_PTR(2);
        Nt = RtlImageNtHeader(Base);
        if (Nt != NULL && Nt->FileHeader.Machine == IMAGE_FILE_MACHINE_I386) {
            Status = (ULONG_PTR)Base == Nt->OptionalHeader.ImageBase ? STATUS_SUCCESS : STATUS_IMAGE_NOT_AT_BASE;
            A32ImageMapped(Base);
        }
        Arm32CpuMemoryChanged((A32U32)(ULONG_PTR)Base, 0, 0);
    } else if (NT_SUCCESS(Status) && Args[1] == (ULONG)(ULONG_PTR)NtCurrentProcess()) {
        MEMORY_BASIC_INFORMATION Info;

        Arm32CpuMemoryChanged(0, 0, 0);

        //
        // An image of this machine, mapped as an image: for the x86 side, of another machine. Its
        // loader does not expect that status from an x86 kernel and would go on; it gets a plain
        // failure.
        //

        Base = *(PVOID *)ARG_PTR(2);
        if (NT_SUCCESS(NtQueryVirtualMemory(NtCurrentProcess(), Base, MemoryBasicInformation, &Info, sizeof(Info), NULL)) &&
            Info.Type == MEM_IMAGE && (Nt = RtlImageNtHeader(Base)) != NULL &&
            Nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386) {
            NtUnmapViewOfSection(NtCurrentProcess(), Base);
            *(PVOID *)ARG_PTR(2) = NULL;
            Status = STATUS_INVALID_IMAGE_FORMAT;
        }
    }

    return (ULONG)Status;
}

static
ULONG
A32QuerySection (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtQuerySection(SectionImageInformation): CreateProcess of the x86 kernel32 compares the machine
    of the image with the range SharedUserData gives, which is this machine's. An x86 image is
    reported as within it, so that an x86 process can start an x86 program (and one of this
    machine).

--*/

{
    NTSTATUS Status = (NTSTATUS)A32Generic(Thread, Number, Args, Count);
    PSECTION_IMAGE_INFORMATION Info;

    if (NT_SUCCESS(Status) && Args[1] == SectionImageInformation) {
        Info = ARG_PTR(2);
        if (Info->Machine == IMAGE_FILE_MACHINE_I386) {
            Info->Machine = USER_SHARED_DATA->ImageNumberLow;
        }
    }

    return (ULONG)Status;
}

//
// Memory in which x86 code may lie: the processor hears of what is freed and of what changes its
// protection (cpu\pixp_prot.h).
//

static
ULONG
A32FreeVirtualMemory (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )
{
    NTSTATUS Status = (NTSTATUS)A32Generic(Thread, Number, Args, Count);

    if (NT_SUCCESS(Status) && Args[0] == (ULONG)(ULONG_PTR)NtCurrentProcess()) {
        Arm32CpuMemoryChanged(*(PULONG)ARG_PTR(1), *(PULONG)ARG_PTR(2), 1);
    }

    return (ULONG)Status;
}

static
ULONG
A32ProtectVirtualMemory (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )
{
    NTSTATUS Status = (NTSTATUS)A32Generic(Thread, Number, Args, Count);

    if (NT_SUCCESS(Status) && Args[0] == (ULONG)(ULONG_PTR)NtCurrentProcess()) {
        Arm32CpuMemoryChanged(*(PULONG)ARG_PTR(1), *(PULONG)ARG_PTR(2), 0);
    }

    return (ULONG)Status;
}

static
ULONG
A32UnmapViewOfSection (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )
{
    MEMORY_BASIC_INFORMATION Info;
    ULONG Base = 0, Size = 0;
    NTSTATUS Status;

    //
    // The extent of the view, while it is there.
    //

    if (Args[0] == (ULONG)(ULONG_PTR)NtCurrentProcess() &&
        NT_SUCCESS(NtQueryVirtualMemory(NtCurrentProcess(), ARG_PTR(1), MemoryBasicInformation, &Info, sizeof(Info), NULL))) {
        Base = (ULONG)(ULONG_PTR)Info.AllocationBase;
        Size = (ULONG)((ULONG_PTR)Info.BaseAddress + Info.RegionSize - (ULONG_PTR)Info.AllocationBase);
        while (NT_SUCCESS(NtQueryVirtualMemory(NtCurrentProcess(), (PVOID)(ULONG_PTR)(Base + Size), MemoryBasicInformation,
                                               &Info, sizeof(Info), NULL)) &&
               (ULONG)(ULONG_PTR)Info.AllocationBase == Base && Info.RegionSize != 0) {
            Size += (ULONG)Info.RegionSize;
        }
    }

    Status = (NTSTATUS)A32Generic(Thread, Number, Args, Count);
    if (NT_SUCCESS(Status) && Size != 0) {
        Arm32CpuMemoryChanged(Base, Size, 1);
    }

    return (ULONG)Status;
}

static
ULONG
A32FlushInstructionCache (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )
{
    if (Args[0] == (ULONG)(ULONG_PTR)NtCurrentProcess() && Args[1] != 0) {
        Arm32CpuMemoryChanged(Args[1], Args[2], 0);
    }

    return STATUS_SUCCESS;
}

//
// Files.
//

static
ULONG
A32FileService (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count,
    ULONG AttributesIndex
    )
{
    OBJECT_ATTRIBUTES Local;
    UNICODE_STRING LocalName;
    WCHAR Buffer[400];
    ULONG Copy[16];
    ULONG i;
    POBJECT_ATTRIBUTES Use;

    Use = A32RedirectFile(ARG_PTR(AttributesIndex), &Local, &LocalName, Buffer, sizeof(Buffer));
    if (Use == ARG_PTR(AttributesIndex) || Count > 16) {
        return A32Generic(Thread, Number, Args, Count);
    }

    for (i = 0; i < Count; i += 1) {
        Copy[i] = Args[i];
    }
    Copy[AttributesIndex] = (ULONG)(ULONG_PTR)Use;
    return A32Generic(Thread, Number, Copy, Count);
}

static
BOOLEAN
A32IsImageOfThisMachine (
    POBJECT_ATTRIBUTES Attributes
    )

/*++

    Whether a file is an image for this machine (not the x86): its headers are read.

--*/

{
    HANDLE File;
    IO_STATUS_BLOCK Iosb;
    UCHAR Buffer[0x400];
    LARGE_INTEGER Offset;
    PIMAGE_DOS_HEADER Dos = (PIMAGE_DOS_HEADER)Buffer;
    PIMAGE_NT_HEADERS Nt;
    NTSTATUS Status;

    Status = NtOpenFile(&File, FILE_READ_DATA | SYNCHRONIZE, Attributes, &Iosb, FILE_SHARE_READ | FILE_SHARE_DELETE,
                        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
    if (!NT_SUCCESS(Status)) {
        return FALSE;
    }

    Offset.QuadPart = 0;
    Status = NtReadFile(File, NULL, NULL, NULL, &Iosb, Buffer, sizeof(Buffer), &Offset, NULL);
    NtClose(File);
    if (!NT_SUCCESS(Status) || Iosb.Information < sizeof(IMAGE_DOS_HEADER) || Dos->e_magic != IMAGE_DOS_SIGNATURE ||
        Dos->e_lfanew < 0 || (ULONG)Dos->e_lfanew + 24 > Iosb.Information) {
        return FALSE;
    }

    Nt = (PIMAGE_NT_HEADERS)(Buffer + Dos->e_lfanew);
    return (BOOLEAN)(Nt->Signature == IMAGE_NT_SIGNATURE && Nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386);
}

static
ULONG
A32QueryAttributesFile (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtQueryAttributesFile: how the x86 loader asks whether a DLL is in a directory of its search
    path. A DLL of this machine is none the x86 side can load, and is reported as not there: the
    search goes on to the next directory, where the x86 DLL of the name may be (an x86 program in
    a directory that also has DLLs of this machine).

--*/

{
    OBJECT_ATTRIBUTES Local;
    UNICODE_STRING LocalName;
    WCHAR Buffer[400];
    ULONG Copy[2];
    POBJECT_ATTRIBUTES Use;
    PUNICODE_STRING Name;
    NTSTATUS Status;

    Use = A32RedirectFile(ARG_PTR(0), &Local, &LocalName, Buffer, sizeof(Buffer));
    Copy[0] = (ULONG)(ULONG_PTR)Use;
    Copy[1] = Args[1];
    Status = (NTSTATUS)A32Generic(Thread, Number, Copy, 2);
    if (NT_SUCCESS(Status) && Use != NULL && (Name = Use->ObjectName) != NULL && Name->Length >= 4 * sizeof(WCHAR) &&
        _wcsnicmp(Name->Buffer + Name->Length / sizeof(WCHAR) - 4, L".dll", 4) == 0 &&
        A32IsImageOfThisMachine(Use)) {
        return (ULONG)STATUS_OBJECT_NAME_NOT_FOUND;
    }

    return (ULONG)Status;
}

static ULONG A32FileService0 (PA32_THREAD Thread, ULONG Number, ULONG *Args, ULONG Count) { return A32FileService(Thread, Number, Args, Count, 0); }
static ULONG A32FileService2 (PA32_THREAD Thread, ULONG Number, ULONG *Args, ULONG Count) { return A32FileService(Thread, Number, Args, Count, 2); }

static
ULONG
A32OpenDirectoryObject (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtOpenDirectoryObject: the directory of known DLLs holds sections of this machine's DLLs. The
    x86 loader is told there is none, and takes every DLL from its file.

--*/

{
    static UNICODE_STRING KnownDlls = RTL_CONSTANT_STRING(L"\\KnownDlls");
    POBJECT_ATTRIBUTES Attributes = ARG_PTR(2);

    if (Attributes != NULL && Attributes->RootDirectory == NULL && Attributes->ObjectName != NULL &&
        RtlEqualUnicodeString(Attributes->ObjectName, &KnownDlls, TRUE)) {
        return (ULONG)STATUS_OBJECT_NAME_NOT_FOUND;
    }

    return A32Generic(Thread, Number, Args, Count);
}

//
// The end of a thread.
//

typedef struct _A32_EXIT {
    PA32_THREAD Thread;
    ULONG Number;
    ULONG Handle;
    ULONG Status;
} A32_EXIT, *PA32_EXIT;

static
VOID
A32ExitOnX86Stack (
    PVOID Parameter
    )
{
    A32_EXIT Exit = *(PA32_EXIT)Parameter;
    PVOID Stack = Exit.Thread->EmuStack;
    SIZE_T Size = 0;
    ULONG Registers[4];
    ULONG SavedSp;

    Arm32CpuThreadFree(Exit.Thread->Cpu);
    NtCurrentTeb()->Vdm = NULL;
    RtlFreeHeap(A32Heap, 0, Exit.Thread);
    NtFreeVirtualMemory(NtCurrentProcess(), &Stack, &Size, MEM_RELEASE);

    Registers[0] = Exit.Handle;
    Registers[1] = Exit.Status;
    Registers[2] = Registers[3] = 0;
    Arm32SystemService(Exit.Number, Registers, Registers, 0, (ULONG)(ULONG_PTR)&Exit - 64, &SavedSp);
    NtTerminateThread(NtCurrentThread(), (NTSTATUS)Exit.Status);
}

static
ULONG
A32TerminateThread (
    PA32_THREAD Thread,
    ULONG Number,
    ULONG *Args,
    ULONG Count
    )

/*++

    NtTerminateThread(Thread, Status). When the thread ends itself, what this side holds for it
    goes first: its processor and the stack this code runs on, which is left for the x86 one for
    that.

--*/

{
    A32_EXIT Exit;

    if (Args[0] != 0 && Args[0] != (ULONG)(ULONG_PTR)NtCurrentThread()) {
        return A32Generic(Thread, Number, Args, Count);
    }

    Exit.Thread = Thread;
    Exit.Number = Number;
    Exit.Handle = Args[0];
    Exit.Status = Args[1];
    Arm32SwitchStack(&Exit, (PVOID)(ULONG_PTR)((Thread->Regs[A32_ESP] - 512) & ~7), A32ExitOnX86Stack);
    return STATUS_UNSUCCESSFUL;
}

VOID
A32InitThunks (
    VOID
    )
{
    A32NtTestAlert = A32ServiceNumber("NtTestAlert");
    A32NtContinue = A32ServiceNumber("NtContinue");

    A32SetService("NtContinue", A32Continue);
    A32SetService("NtRaiseException", A32RaiseException);
    A32SetService("NtGetContextThread", A32GetContextThread);
    A32SetService("NtSetContextThread", A32SetContextThread);
    A32SetService("NtCreateThread", A32CreateThread);
    A32SetService("NtMapViewOfSection", A32MapViewOfSection);
    A32SetService("NtQuerySection", A32QuerySection);
    A32SetService("NtFreeVirtualMemory", A32FreeVirtualMemory);
    A32SetService("NtProtectVirtualMemory", A32ProtectVirtualMemory);
    A32SetService("NtUnmapViewOfSection", A32UnmapViewOfSection);
    A32SetService("NtFlushInstructionCache", A32FlushInstructionCache);
    A32SetService("NtCreateFile", A32FileService2);
    A32SetService("NtOpenFile", A32FileService2);
    A32SetService("NtQueryAttributesFile", A32QueryAttributesFile);
    A32SetService("NtQueryFullAttributesFile", A32FileService0);
    A32SetService("NtDeleteFile", A32FileService0);
    A32SetService("NtOpenDirectoryObject", A32OpenDirectoryObject);
    A32SetService("NtTerminateThread", A32TerminateThread);
}
