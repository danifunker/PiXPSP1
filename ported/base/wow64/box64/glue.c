// SPDX-License-Identifier: MIT
/*
 * PiXP: the x86 processor of the ARM64 port's WOW64 (wow64cpu.dll): Box64 behind the interface
 * that wow64.dll of Windows XP asks of a processor module (base\wow64\inc\wow64cpu.h).
 *
 * This file takes the place of Box64's own wine/wow64/wowbox64.c, which is the same thing for the
 * interface of Wine (BTCpu*), and is made of it:
 *
 *   Copyright 2022-2025 André Zwing
 *   Copyright 2023 Alexandre Julliard
 *
 * What differs from that file:
 *   - the functions are Cpu* of wow64cpu.h. wow64.dll of XP keeps no 32-bit context for the
 *     processor: the module has a block of its own in each thread (CpuProcessInit says how large,
 *     the TLS slot WOW64_TLS_CPURESERVED holds it), and the context of a thread that is not inside
 *     the simulation is kept there (PIXP_CPU_THREAD);
 *   - a system call of the x86 side is "call fs:[0xC0]" in the ntdll that XP builds for WOW64
 *     (TEB32.WOW32Reserved, base\ntdll\wow6432\i386\services.stb), with the number in EAX and the
 *     arguments at EDX: the slot is given the address of two bytes, "int 2Eh", which the
 *     interpreter and the translator hand to EmitInterruption; Wow64SystemService does the call;
 *   - three functions of later ntdll.dll that Box64 calls are here.
 *
 * Built, not run (2026-12-16): the kernel's side of an x86 process is not there yet
 * (PLAN-ARM64.md, stage W1).
 */
#define _WOW64CPUAPI_
#include <stddef.h>
#include <stdio.h>

#include "debug.h"
#include "os.h"
#include "custommem.h"
#include "dynablock.h"
#include "env.h"
#include "emu/x64emu_private.h"
#include "emu/x87emu_private.h"
#include "emu/x64run_private.h"
#include "x64trace.h"
#include "box64context.h"
#include "box64cpu.h"
#include "box64cpu_util.h"
#include "build_info.h"
#include "rbtree.h"
#include "wine/compiler.h"
#include "wine/debug.h"
#include "hostext.h"
#include "sysinfo.h"

#include "wow64.h"
#include "wow64cpu.h"

uintptr_t box64_pagesize = 4096;

uint32_t default_gs = 0x2b;
uint32_t default_fs = 0;

int box64_rdtsc = 0;
uint8_t box64_rdtsc_shift = 0;
int box64_is32bits = 0;
int box64_unittest_mode = 0;
int box64_wine = 0;
sysinfo_t box64_sysinfo = {0};

int errno;

static uint32_t x86emu_parity_tab[8] = {
    0x96696996,
    0x69969669,
    0x69969669,
    0x96696996,
    0x69969669,
    0x96696996,
    0x96696996,
    0x69969669,
};

/* "int 2Eh; ret": where the system call stubs of the x86 ntdll go (TEB32.WOW32Reserved). A page of its
   own below 4 GB, where x86 code can call it: the images of the ARM64 port are based above that. */
static UINT16* bopcode;

static NTSTATUS alloc_bopcode(void)
{
    /* (an address the system chooses is below 2 GB in an x86 process: MiFindEmptyAddressRange of the kernel) */
    PVOID base = NULL;
    SIZE_T size = 4096;
    NTSTATUS status = NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);

    if (!NT_SUCCESS(status))
        return status;
    if ((ULONG_PTR)base + size > 0x80000000)
        return STATUS_NO_MEMORY;
    bopcode = (UINT16*)base;
    memset(bopcode, 0xc3, 4096);
    bopcode[0] = 0x2ecd;
    return STATUS_SUCCESS;
}

#define ROUND_ADDR(addr, mask) ((void*)((UINT_PTR)(addr) & ~(UINT_PTR)(mask)))
#define ROUND_SIZE(addr, size) (((SIZE_T)(size) + ((UINT_PTR)(addr) & page_mask) + page_mask) & ~page_mask)
static const UINT_PTR page_mask = 0xfff;

/*
 * The block of the processor in each thread.
 */
typedef struct _PIXP_CPU_THREAD {
    CONTEXT32 Context;          /* the x86 registers while the thread is outside the simulation */
    x64emu_t* Emu;              /* Box64's processor of the thread */
    CONTEXT* EntryContext;      /* the ARM64 context at the entry to the simulation, for the unwinder */
} PIXP_CPU_THREAD;

static PIXP_CPU_THREAD* CpuThread(void)
{
    return (PIXP_CPU_THREAD*)NtCurrentTeb()->TlsSlots[WOW64_TLS_CPURESERVED];
}

int is_addr_unaligned(uintptr_t addr)
{
    return 0;
}

int is_addr_autosmc(uintptr_t addr)
{
    return 0;
}

#ifdef DYNAREC
int nUnalignedRange(uintptr_t start, size_t size)
{
    return 0;
}
void getUnalignedRange(uintptr_t start, size_t size, uintptr_t addrs[])
{
}
#endif

typedef void (*wrapper_t)(x64emu_t* emu, uintptr_t fnc);
int isSimpleWrapper(wrapper_t fun)
{
    return 0;
}

int isRetX87Wrapper(wrapper_t fun)
{
    return 0;
}

cpu_ext_t cpuext = {0};

static box64context_t box64_context;
box64context_t* my_context = &box64_context;

/*
 * The x87 and SSE registers between the context (the FXSAVE area in ExtendedRegisters, the ten
 * byte registers in FloatSave) and Box64's processor.
 */
static void fpu_to_box(CONTEXT32* ctx, x64emu_t* emu)
{
    XMM_SAVE_AREA32* fpu = (XMM_SAVE_AREA32*)ctx->ExtendedRegisters;

    emu->mxcsr.x32 = fpu->MxCsr;
    emu->cw.x16 = fpu->ControlWord;
    emu->sw.x16 = fpu->StatusWord;

    LD2D(&ctx->FloatSave.RegisterArea[0], &emu->x87[0]);
    LD2D(&ctx->FloatSave.RegisterArea[10], &emu->x87[1]);
    LD2D(&ctx->FloatSave.RegisterArea[20], &emu->x87[2]);
    LD2D(&ctx->FloatSave.RegisterArea[30], &emu->x87[3]);
    LD2D(&ctx->FloatSave.RegisterArea[40], &emu->x87[4]);
    LD2D(&ctx->FloatSave.RegisterArea[50], &emu->x87[5]);
    LD2D(&ctx->FloatSave.RegisterArea[60], &emu->x87[6]);
    LD2D(&ctx->FloatSave.RegisterArea[70], &emu->x87[7]);
    memcpy(emu->xmm, fpu->XmmRegisters, sizeof(emu->xmm));
}

static void box_to_fpu(CONTEXT32* ctx, x64emu_t* emu)
{
    XMM_SAVE_AREA32* fpu = (XMM_SAVE_AREA32*)ctx->ExtendedRegisters;

    fpu->MxCsr = emu->mxcsr.x32;
    fpu->ControlWord = emu->cw.x16;
    fpu->StatusWord = emu->sw.x16;
    ctx->FloatSave.ControlWord = emu->cw.x16;
    ctx->FloatSave.StatusWord = emu->sw.x16;

    D2LD(&emu->x87[0], &ctx->FloatSave.RegisterArea[0]);
    D2LD(&emu->x87[1], &ctx->FloatSave.RegisterArea[10]);
    D2LD(&emu->x87[2], &ctx->FloatSave.RegisterArea[20]);
    D2LD(&emu->x87[3], &ctx->FloatSave.RegisterArea[30]);
    D2LD(&emu->x87[4], &ctx->FloatSave.RegisterArea[40]);
    D2LD(&emu->x87[5], &ctx->FloatSave.RegisterArea[50]);
    D2LD(&emu->x87[6], &ctx->FloatSave.RegisterArea[60]);
    D2LD(&emu->x87[7], &ctx->FloatSave.RegisterArea[70]);
    memcpy(fpu->XmmRegisters, emu->xmm, sizeof(emu->xmm));
}

/*
 * The integer registers between the context and Box64's processor.
 */
static void context_to_box(CONTEXT32* ctx, x64emu_t* emu, int with_eax)
{
    if (with_eax)
        R_EAX = ctx->Eax;
    R_EBX = ctx->Ebx;
    R_ECX = ctx->Ecx;
    R_EDX = ctx->Edx;
    R_ESI = ctx->Esi;
    R_EDI = ctx->Edi;
    R_EBP = ctx->Ebp;
    R_RIP = ctx->Eip;
    R_ESP = ctx->Esp;
    R_CS = ctx->SegCs & 0xffff;
    R_DS = ctx->SegDs & 0xffff;
    R_ES = ctx->SegEs & 0xffff;
    R_FS = ctx->SegFs & 0xffff;
    R_GS = ctx->SegGs & 0xffff;
    R_SS = ctx->SegSs & 0xffff;
    emu->eflags.x64 = ctx->EFlags;
    emu->segs_offs[_FS] = calculate_fs();
    fpu_to_box(ctx, emu);
}

static void box_to_context(CONTEXT32* ctx, x64emu_t* emu)
{
    ctx->Eax = R_EAX;
    ctx->Ebx = R_EBX;
    ctx->Ecx = R_ECX;
    ctx->Edx = R_EDX;
    ctx->Esi = R_ESI;
    ctx->Edi = R_EDI;
    ctx->Ebp = R_EBP;
    ctx->Eip = R_RIP;
    ctx->Esp = R_ESP;
    ctx->EFlags = emu->eflags.x64;
    box_to_fpu(ctx, emu);
}

static NTSTATUS invalidate_mapped_section(PVOID addr)
{
    MEMORY_BASIC_INFORMATION mem_info;
    SIZE_T size;
    void* base;

    NTSTATUS ret = NtQueryVirtualMemory(NtCurrentProcess(), addr, MemoryBasicInformation, &mem_info, sizeof(mem_info), NULL);

    if (!NT_SUCCESS(ret))
        return ret;

    base = mem_info.AllocationBase;
    size = (char*)mem_info.BaseAddress + mem_info.RegionSize - (char*)base;

    while (!NtQueryVirtualMemory(NtCurrentProcess(), (char*)base + size, MemoryBasicInformation, &mem_info, sizeof(mem_info), NULL) && mem_info.AllocationBase == base) {
        size += mem_info.RegionSize;
    }

    unprotectDB((uintptr_t)base, (DWORD64)size, 1);
    return STATUS_SUCCESS;
}

/*
 * Cache manipulation and DLL notification.
 */

VOID CpuFlushInstructionCache(PVOID BaseAddress, ULONG Length)
{
    printf_log(LOG_DEBUG, "CpuFlushInstructionCache(%p, %u)\n", BaseAddress, Length);
    unprotectDB((uintptr_t)BaseAddress, (size_t)Length, 1);
}

VOID CpuNotifyDllLoad(LPWSTR DllName, PVOID DllBase, ULONG DllSize)
{
    printf_log(LOG_DEBUG, "CpuNotifyDllLoad(%p, %u)\n", DllBase, DllSize);
}

VOID CpuNotifyDllUnload(PVOID DllBase)
{
    printf_log(LOG_DEBUG, "CpuNotifyDllUnload(%p)\n", DllBase);
    invalidate_mapped_section(DllBase);
}

/*
 * Init and term.
 */

NTSTATUS CpuProcessInit(PWSTR pImageName, PSIZE_T pCpuThreadDataSize)
{
#define STATIC_ASSERT(COND, MSG) typedef char static_assertion_##MSG[(!!(COND)) * 2 - 1]
    /* otherwise adjust arm64_epilog.S and arm64_next.S */
    STATIC_ASSERT(offsetof(x64emu_t, win64_teb) == 3104, offset_of_b_must_be_4);
#undef STATIC_ASSERT

    *pCpuThreadDataSize = sizeof(PIXP_CPU_THREAD);

    LoadEnvVariables();
    InitializeEnvFiles();
    InitializeSystemInfo();

    if (!BOX64ENV(nobanner)) PrintBox64Version(1);
    if (DetectHostCpuFeatures())
        PrintHostCpuFeatures();
    else {
        printf_log(LOG_INFO, "Minimum CPU requirements not met, disabling DynaRec\n");
        SET_BOX64ENV(dynarec, 0);
    }

    PrintEnvVariables(&box64env, LOG_INFO);

    if (!NT_SUCCESS(alloc_bopcode())) {
        printf_log(LOG_NONE, "wow64cpu: no page below 4G for the system call stub\n");
        return STATUS_NO_MEMORY;
    }

    init_custommem_helper(&box64_context);
    box64_context.db_sizes = rbtree_init("db_sizes");

    RtlInitializeCriticalSection(&box64_context.mutex_dyndump);
    RtlInitializeCriticalSection(&box64_context.mutex_trace);
    RtlInitializeCriticalSection(&box64_context.mutex_tls);
    RtlInitializeCriticalSection(&box64_context.mutex_thread);
    RtlInitializeCriticalSection(&box64_context.mutex_bridge);
    RtlInitializeCriticalSection(&box64_context.mutex_lock);

    InitX64Trace(&box64_context);

    return STATUS_SUCCESS;
}

NTSTATUS CpuProcessTerm(HANDLE ProcessHandle)
{
    return STATUS_SUCCESS;
}

NTSTATUS CpuThreadInit(PVOID pPerThreadData)
{
    PIXP_CPU_THREAD* thread = (PIXP_CPU_THREAD*)pPerThreadData;
    XMM_SAVE_AREA32* fpu;
    x64emu_t* emu = RtlAllocateHeap(RtlProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*emu));
    PTEB32 teb32 = WOW64_GET_TEB32(NtCurrentTeb());

    if (!emu)
        return STATUS_NO_MEMORY;

    emu->context = &box64_context;

    // setup cpu helpers
    for (int i = 0; i < 16; ++i)
        emu->sbiidx[i] = &emu->regs[i];
    emu->sbiidx[4] = &emu->zero;
    emu->x64emu_parity_tab = x86emu_parity_tab;

    reset_fpu(emu);

    /* the registers a thread of Windows XP on x86 starts with */
    memset(thread, 0, sizeof(*thread));
    thread->Emu = emu;
    thread->Context.ContextFlags = CONTEXT32_FULLFLOAT;
    /* (the selectors of an x86 thread under WOW64, as on the 64-bit Windows of x86: Box64 takes the code
       selector 23 for 32-bit code and anything else for 64-bit code. With the 1B of a native Windows XP the
       first "ret" of ntdll popped 8 bytes) */
    thread->Context.SegCs = 0x23;
    thread->Context.SegDs = thread->Context.SegEs = thread->Context.SegSs = 0x2b;
    thread->Context.SegFs = 0x53;
    thread->Context.SegGs = 0x2b;
    thread->Context.EFlags = 0x202;
    thread->Context.FloatSave.ControlWord = 0x27f;
    thread->Context.FloatSave.TagWord = 0xffff;
    fpu = (XMM_SAVE_AREA32*)thread->Context.ExtendedRegisters;
    fpu->ControlWord = 0x27f;
    fpu->MxCsr = 0x1f80;

    /* the x86 stack wow64.dll has made for the thread (ThreadInit): its top, less one cell, as the processor
       DLLs of XP start it (cpumain.c). Left at 0, the start context was written to FFFFFD30 */
    thread->Context.Esp = (ULONG)teb32->NtTib.StackBase - sizeof(ULONG);

    /* where the system call stubs of the x86 ntdll go */
    teb32->WOW32Reserved = PtrToUlong(bopcode);

    return STATUS_SUCCESS;
}

NTSTATUS CpuThreadTerm(VOID)
{
    PIXP_CPU_THREAD* thread = CpuThread();

    if (thread && thread->Emu) {
        RtlFreeHeap(RtlProcessHeap(), 0, thread->Emu);
        thread->Emu = NULL;
    }
    return STATUS_SUCCESS;
}

/*
 * Execution.
 */

VOID CpuSimulate(VOID)
{
    PIXP_CPU_THREAD* thread = CpuThread();
    x64emu_t* emu = thread->Emu;
    CONTEXT entry_context;
    CONTEXT* outer_context = thread->EntryContext;

    RtlCaptureContext(&entry_context);
    thread->EntryContext = &entry_context;

    context_to_box(&thread->Context, emu, 1);
    emu->win64_teb = (uint64_t)NtCurrentTeb();

    if (box64env.dynarec)
        DynaRun(emu);
    else
        Run(emu, 0);

    thread->EntryContext = outer_context;
}

static void EmitInterruptionImpl(x64emu_t* emu, int code)
{
    if (code == 0x2e /* NT syscall */) {
        PIXP_CPU_THREAD* thread = CpuThread();
        CONTEXT32* ctx = &thread->Context;
        ULONG id = R_EAX;

        if (ULongToPtr(R_RIP) != (void*)bopcode)
            return;

        /* back to the stub of ntdll, after its "call fs:[0C0h]" */
        R_RIP = Pop32(emu);
        box_to_context(ctx, emu);

        /* (the arguments are at EDX; the thunks of wow64.dll read and change the context) */
        ULONG result = (ULONG)Wow64SystemService(id, ctx);

        context_to_box(ctx, emu, 0);
        R_EAX = result;
    } else {
        RtlRaiseStatus(STATUS_ACCESS_VIOLATION);
    }
}

/* Calls a 2-argument function `Func` setting the parent unwind frame information to the given SP and PC */
static void __attribute__((naked)) SEHFrameTrampoline2Args(void* Arg0, int Arg1, void* Func, uint64_t Sp, uint64_t Pc)
{
    asm(".seh_proc SEHFrameTrampoline2Args\n\t"
        "stp x3, x4, [sp, #-0x10]!\n\t"
        ".seh_pushframe\n\t"
        "stp x29, x30, [sp, #-0x10]!\n\t"
        ".seh_save_fplr_x 16\n\t"
        ".seh_endprologue\n\t"
        "blr x2\n\t"
        "ldp x29, x30, [sp], 0x20\n\t"
        "ret\n\t"
        ".seh_endproc");
}

void EmitInterruption(x64emu_t* emu, int num, void* addr)
{
    PIXP_CPU_THREAD* thread = CpuThread();
    CONTEXT* entry_context = thread->EntryContext;

    SEHFrameTrampoline2Args(emu, num, (void*)EmitInterruptionImpl, entry_context->Sp, entry_context->Pc);
    thread->EntryContext = entry_context;
}

/*
 * Exception handling, context manipulation.
 */

VOID CpuResetToConsistentState(PEXCEPTION_POINTERS ptrs)
{
    PIXP_CPU_THREAD* thread = CpuThread();
    EXCEPTION_RECORD* rec = ptrs->ExceptionRecord;
    CONTEXT* ctx = ptrs->ContextRecord;
    x64emu_t* emu;

    if (!thread || !thread->Emu)
        return;
    emu = thread->Emu;

    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        void* addr = NULL;

        if (rec->NumberParameters == 2 && rec->ExceptionInformation[0] == 1)
            addr = ULongToPtr(rec->ExceptionInformation[1]);

        /* only a page Box64 protected itself, as its Linux signal handler checks: any other write goes to the x86 handlers */
        if (addr && (getProtection((uintptr_t)addr) & PROT_DYNAREC)) {
            /* a write to a page whose code was translated: the page is given back, and the write is done again */
            unprotectDB((uintptr_t)addr, 1, 1);
            NtContinue(ctx, FALSE);
        }
    }

    dynablock_t* db = FindDynablockFromNativeAddress((void*)ctx->Pc);
    if (!db)
        return;

    {
        uintptr_t x64pc = getX64Address(db, ctx->Pc);

        for (int i = 0; i < 8; i++) // x10-x17 hold RAX-RDI
            emu->regs[i].q[0] = (uint32_t)ctx->X[10 + i];
        emu->eflags.x64 = (uint32_t)ctx->X[26];
        CHECK_FLAGS(emu);
        R_RIP = x64pc ? x64pc : (uint32_t)ctx->X[27];

        box_to_context(&thread->Context, emu);
    }

    /* Replace the host context with one captured before JIT entry so host code can unwind */
    if (thread->EntryContext)
        memcpy(ctx, thread->EntryContext, sizeof(*ctx));
}

ULONG CpuGetStackPointer(VOID)
{
    return CpuThread()->Context.Esp;
}

VOID CpuSetStackPointer(ULONG Value)
{
    CpuThread()->Context.Esp = Value;
}

VOID CpuSetInstructionPointer(ULONG Value)
{
    CpuThread()->Context.Eip = Value;
}

VOID CpuResetFloatingPoint(VOID)
{
    PIXP_CPU_THREAD* thread = CpuThread();

    if (thread && thread->Emu)
        reset_fpu(thread->Emu);
}

NTSTATUS CpuSuspendThread(HANDLE ThreadHandle, HANDLE ProcessHandle, PTEB Teb, PULONG PreviousSuspendCount)
{
    return NtSuspendThread(ThreadHandle, PreviousSuspendCount);
}

/*
 * The context of a thread: of the calling thread, its block; of another thread of this process, the
 * block its TEB names (what it had when it last left the simulation: a thread stopped inside it has
 * newer registers in Box64's processor, which are not read here yet).
 */
static PIXP_CPU_THREAD* thread_of_teb(HANDLE ProcessHandle, PTEB Teb)
{
    if (Teb == NULL || Teb == NtCurrentTeb())
        return CpuThread();
    if (ProcessHandle != NtCurrentProcess())
        return NULL;
    return (PIXP_CPU_THREAD*)Teb->TlsSlots[WOW64_TLS_CPURESERVED];
}

NTSTATUS CpuGetContext(HANDLE ThreadHandle, HANDLE ProcessHandle, PTEB Teb, PCONTEXT32 Context)
{
    PIXP_CPU_THREAD* thread = thread_of_teb(ProcessHandle, Teb);
    ULONG flags = Context->ContextFlags;

    if (!thread)
        return STATUS_NOT_IMPLEMENTED;

    if ((flags & CONTEXT32_CONTROL) == CONTEXT32_CONTROL) {
        Context->Ebp = thread->Context.Ebp;
        Context->Eip = thread->Context.Eip;
        Context->SegCs = thread->Context.SegCs;
        Context->EFlags = thread->Context.EFlags;
        Context->Esp = thread->Context.Esp;
        Context->SegSs = thread->Context.SegSs;
    }
    if ((flags & CONTEXT32_INTEGER) == CONTEXT32_INTEGER) {
        Context->Edi = thread->Context.Edi;
        Context->Esi = thread->Context.Esi;
        Context->Ebx = thread->Context.Ebx;
        Context->Edx = thread->Context.Edx;
        Context->Ecx = thread->Context.Ecx;
        Context->Eax = thread->Context.Eax;
    }
    if ((flags & CONTEXT32_SEGMENTS) == CONTEXT32_SEGMENTS) {
        Context->SegGs = thread->Context.SegGs;
        Context->SegFs = thread->Context.SegFs;
        Context->SegEs = thread->Context.SegEs;
        Context->SegDs = thread->Context.SegDs;
    }
    if ((flags & CONTEXT32_FLOATING_POINT) == CONTEXT32_FLOATING_POINT)
        Context->FloatSave = thread->Context.FloatSave;
    if ((flags & CONTEXT32_EXTENDED_REGISTERS) == CONTEXT32_EXTENDED_REGISTERS)
        memcpy(Context->ExtendedRegisters, thread->Context.ExtendedRegisters, sizeof(Context->ExtendedRegisters));
    if ((flags & CONTEXT32_DEBUG_REGISTERS) == CONTEXT32_DEBUG_REGISTERS) {
        Context->Dr0 = Context->Dr1 = Context->Dr2 = Context->Dr3 = 0;
        Context->Dr6 = Context->Dr7 = 0;
    }
    return STATUS_SUCCESS;
}

NTSTATUS CpuSetContext(HANDLE ThreadHandle, HANDLE ProcessHandle, PTEB Teb, PCONTEXT32 Context)
{
    PIXP_CPU_THREAD* thread = thread_of_teb(ProcessHandle, Teb);
    ULONG flags = Context->ContextFlags;

    if (!thread)
        return STATUS_NOT_IMPLEMENTED;

    if ((flags & CONTEXT32_CONTROL) == CONTEXT32_CONTROL) {
        thread->Context.Ebp = Context->Ebp;
        thread->Context.Eip = Context->Eip;
        thread->Context.SegCs = Context->SegCs;
        thread->Context.EFlags = Context->EFlags;
        thread->Context.Esp = Context->Esp;
        thread->Context.SegSs = Context->SegSs;
    }
    if ((flags & CONTEXT32_INTEGER) == CONTEXT32_INTEGER) {
        thread->Context.Edi = Context->Edi;
        thread->Context.Esi = Context->Esi;
        thread->Context.Ebx = Context->Ebx;
        thread->Context.Edx = Context->Edx;
        thread->Context.Ecx = Context->Ecx;
        thread->Context.Eax = Context->Eax;
    }
    if ((flags & CONTEXT32_SEGMENTS) == CONTEXT32_SEGMENTS) {
        thread->Context.SegGs = Context->SegGs;
        thread->Context.SegFs = Context->SegFs;
        thread->Context.SegEs = Context->SegEs;
        thread->Context.SegDs = Context->SegDs;
    }
    if ((flags & CONTEXT32_FLOATING_POINT) == CONTEXT32_FLOATING_POINT)
        thread->Context.FloatSave = Context->FloatSave;
    if ((flags & CONTEXT32_EXTENDED_REGISTERS) == CONTEXT32_EXTENDED_REGISTERS)
        memcpy(thread->Context.ExtendedRegisters, Context->ExtendedRegisters, sizeof(Context->ExtendedRegisters));
    return STATUS_SUCCESS;
}

/*
 * What Box64 asks of an ntdll.dll newer than that of Windows XP, and of Wine.
 */

int __cdecl __wine_dbg_output(const char* str)
{
    DbgPrint("%s", str);
    return (int)strlen(str);
}

void* WINAPI RtlFindExportedRoutineByName(HMODULE module, const char* name)
{
    ANSI_STRING str;
    PVOID address = NULL;

    RtlInitAnsiString(&str, name);
    if (!NT_SUCCESS(LdrGetProcedureAddress(module, &str, 0, &address)))
        return NULL;
    return address;
}

NTSTATUS WINAPI LdrGetDllFullName(HMODULE module, UNICODE_STRING* name)
{
    PPEB_LDR_DATA ldr = NtCurrentPeb()->Ldr;
    PLIST_ENTRY head = &ldr->InLoadOrderModuleList;
    PLIST_ENTRY next;
    PVOID base = module ? (PVOID)module : NtCurrentPeb()->ImageBaseAddress;
    NTSTATUS status = STATUS_DLL_NOT_FOUND;

    RtlEnterCriticalSection(NtCurrentPeb()->LoaderLock);
    for (next = head->Flink; next != head; next = next->Flink) {
        PLDR_DATA_TABLE_ENTRY entry = CONTAINING_RECORD(next, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);

        if (entry->DllBase == base) {
            RtlCopyUnicodeString(name, &entry->FullDllName);
            status = name->MaximumLength < entry->FullDllName.Length + sizeof(WCHAR) ? STATUS_BUFFER_TOO_SMALL : STATUS_SUCCESS;
            break;
        }
    }
    RtlLeaveCriticalSection(NtCurrentPeb()->LoaderLock);
    return status;
}

/*
 * The features of the ARM64 processor Box64 asks about. A program cannot read the identification
 * registers itself, and the kernel of the port does not report these yet (GAPS.md): what every
 * processor the port runs on has (the Cortex-A53 and A72 of the boards, the machines of QEMU and UTM) is
 * said to be there, and no more: the checksum instructions yes, the cryptography and the atomics of
 * ARMv8.1 no (the boards have neither).
 */
BOOLEAN WINAPI RtlIsProcessorFeaturePresent(UINT feature)
{
    switch (feature) {
    case PF_ARM_VFP_32_REGISTERS_AVAILABLE:
    case PF_ARM_NEON_INSTRUCTIONS_AVAILABLE:
    case PF_ARM_DIVIDE_INSTRUCTION_AVAILABLE:
    case PF_ARM_64BIT_LOADSTORE_ATOMIC:
    case PF_ARM_FMAC_INSTRUCTIONS_AVAILABLE:
    case PF_ARM_V8_INSTRUCTIONS_AVAILABLE:
    case PF_ARM_V8_CRC32_INSTRUCTIONS_AVAILABLE:
        return TRUE;
    default:
        return FALSE;
    }
}
