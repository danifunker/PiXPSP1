/*
 * arm!32: Box86's x86 processor (third_party/box86) as arm32.dll uses it (arm32cpu.h): its start, a
 * processor for each thread, the run that ends in an event, the x86 CONTEXT in both directions, and what
 * a fault of this machine in translated code means for the x86 program. With it the pieces of Box86 that
 * are Linux (its ELF loader, its wrapped libraries, its signals) as empty routines.
 *
 * getX86Address is Box86's (src/libtools/signals.c, MIT licence, third_party/box86/LICENSE).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <pthread.h>

#include "debug.h"
#include "box86context.h"
#include "x86emu.h"
#include "x86run.h"
#include "emu/x86emu_private.h"
#include "emu/x86run_private.h"
#include "emu/x87emu_private.h"
#include "dynablock.h"
#include "dynarec/dynablock_private.h"
#include "custommem.h"
#include "arm32cpu.h"
#include "stubs_bin.h"                  /* pixp_stub_words: arm/stubs.S, assembled (make-arm32lib.sh) */

extern const A32_HOST *a32_host;
int pixp_lock_is_mine(pthread_mutex_t *m);
int checkUnlockMutex(void *m);
int unlockCustommemMutex(void);
dynablock_t *FindDynablockFromNativeAddress(void *p);
void cancelFillBlock(void);
extern void *current_helper;
void *LinkNext(x86emu_t *emu, uintptr_t addr, void *x2);

/* the three routines of arm/stubs.S, where they were copied to (the sources of Box86 are compiled with
 * arm_prolog and the others defined as these) */
void (*pixp_arm_prolog)(x86emu_t *, void *);
void (*pixp_arm_epilog)();
void (*pixp_arm_epilog_fast)();
void *(*pixp_arm_next)(x86emu_t *, uintptr_t);

/* ---- Box86's settings ---- */
box86context_t *my_context;
int box86_log = LOG_NONE, box86_dump, box86_dynarec_log = LOG_NONE, box86_dynarec = 1;
uintptr_t box86_pagesize = 4096, box86_load_addr;
int box86_showbt, box86_maxcpu, box86_maxcpu_immutable;
int box86_dynarec_dump, box86_dynarec_trace, box86_dynarec_forced, box86_dynarec_largest;
int box86_dynarec_bigblock = 1, box86_dynarec_forward = 128, box86_dynarec_strongmem;
int box86_dynarec_x87double, box86_dynarec_safeflags = 1, box86_dynarec_callret;
uintptr_t box86_nodynarec_start, box86_nodynarec_end;
int box86_dynarec_fastnan = 1, box86_dynarec_fastround = 1, box86_dynarec_hotpage, box86_dynarec_wait = 1;
int box86_dynarec_fastpage, box86_dynarec_bleeding_edge, box86_dynarec_missing, box86_dynarec_test;
int box86_dynarec_jvm, box86_dynarec_tbb;
int arm_vfp = 3, arm_swap, arm_div, arm_aes, arm_pmull, arm_v8;
int box86_sse_flushto0, box86_x87_no80bits, box86_wine, cycle_log, trace_xmm, trace_emm;
int dlsym_error, allow_missing_libs, box86_mapclean, box86_showsegv, jit_gdb;
uintptr_t trace_start, trace_end;
uint32_t default_fs = X86_FS;
uint64_t start_cnt;

/* ---- the Linux of Box86: nothing ---- */
const char *ElfName(void *h) { (void)h; return "?"; }
void *FindElfAddress(box86context_t *c, uintptr_t a) { (void)c; (void)a; return NULL; }
const char *FindNearestSymbolName(void *h, void *p, uintptr_t *s, uint32_t *z) { (void)h; (void)p; (void)s; (void)z; return NULL; }
void *GetBaseAddress(void *h) { (void)h; return NULL; }
const char *GetNameOffset(void *m, void *o) { (void)m; (void)o; return NULL; }
void *GetNativeFnc(uintptr_t a) { (void)a; return NULL; }
const char *GetNativeName(void *p) { (void)p; return "?"; }
void MarkElfInitDone(void *h) { (void)h; }
void RunElfInit(void *h, x86emu_t *e) { (void)h; (void)e; }
uint32_t RunFunctionWithEmu(x86emu_t *e, int q, uintptr_t f, int n, ...) { (void)e; (void)q; (void)f; (void)n; return 0; }
int isRetX87Wrapper(void *f) { (void)f; return 0; }
int my_setcontext(x86emu_t *e, void *u) { (void)e; (void)u; return 0; }
x86emu_t *x86emu_fork(x86emu_t *e, int t) { (void)t; return e; }
const char *DecodeX86Trace(void *d, uint32_t p) { (void)d; (void)p; return ""; }
const char *arm_print(uint32_t o) { (void)o; return ""; }
void x86test_check(x86emu_t *e, uintptr_t n) { (void)e; (void)n; }
void x86test_init(x86emu_t *e, uintptr_t i) { (void)e; (void)i; }
void x86Syscall(x86emu_t *e) { (void)e; }
void PltResolver(x86emu_t *e) { (void)e; }
void *GetSegmentBase(uint32_t desc) { (void)desc; return NULL; }       /* the bases are set when a processor is made */
void Push16(x86emu_t *emu, uint16_t v) { R_ESP -= 2; *(uint16_t *)(uintptr_t)R_ESP = v; }
uint16_t Pop16(x86emu_t *emu) { uint16_t v = *(uint16_t *)(uintptr_t)R_ESP; R_ESP += 2; return v; }

/* ---- addresses that stand for others ----
 * Box86 has "alternate" addresses for code it replaces. Here they are the addresses of routines of this
 * machine that the x86 side is handed and calls as if they were its own: the window procedures and
 * dispatch routines of this machine's user32.dll, which win32k keeps once for all processes
 * (dll/win.c). A transfer to one goes to the routine of the x86 user32.dll in its place. */
#define PIXP_ALTERNATES 160
static struct { uintptr_t from, to; } pixp_alt[PIXP_ALTERNATES];
static int pixp_alt_count;
static uintptr_t pixp_alt_low = ~(uintptr_t)0, pixp_alt_high;

void Arm32CpuAddAlternate(A32U32 From, A32U32 To)
{
    int i;
    for(i = 0; i < pixp_alt_count; ++i)
        if(pixp_alt[i].from == From) { pixp_alt[i].to = To; return; }
    if(pixp_alt_count == PIXP_ALTERNATES) return;
    pixp_alt[pixp_alt_count].from = From;
    pixp_alt[pixp_alt_count].to = To;
    if(From < pixp_alt_low) pixp_alt_low = From;
    if(From > pixp_alt_high) pixp_alt_high = From;
    ++pixp_alt_count;         /* (readers may run meanwhile: the entry is whole before it counts) */
}
void *getAlternate(void *a)
{
    uintptr_t v = (uintptr_t)a;
    int i;
    if(v < pixp_alt_low || v > pixp_alt_high) return a;
    for(i = 0; i < pixp_alt_count; ++i)
        if(pixp_alt[i].from == v) return (void *)pixp_alt[i].to;
    return a;
}
int hasAlternate(void *a) { return getAlternate(a) != a; }

/* ---- a processor: Box86's emulator and what the port keeps beside it ---- */
typedef struct pixp_cpu_s {
    x86emu_t emu;                       /* first: A32_CPU* is x86emu_t* */
    A32_EVENT event;
    struct __jmp_buf_tag run;           /* where a run ends from the middle of an instruction */
    int running;                        /* in Arm32CpuRun */
    int interpreting;                   /* in Box86's interpreter: eip is current */
} pixp_cpu_t;

/* ---- the protection of memory, one region remembered ---- */
static struct { uintptr_t start, end; unsigned prot; } qcache;
static volatile int qspin;
unsigned pixp_query(uintptr_t addr, uintptr_t *end)
{
    unsigned p; A32U32 e = 0;
    while(__sync_lock_test_and_set(&qspin, 1)) ;
    if(addr >= qcache.start && addr < qcache.end) {
        p = qcache.prot; e = qcache.end;
    } else {
        p = a32_host->QueryProtection(addr, &e);
        if(p && e > addr) { qcache.start = addr & ~0xfffu; qcache.end = e; qcache.prot = p; }
    }
    __sync_lock_release(&qspin);
    if(end) *end = e;
    return p;
}
void pixp_query_forget(void)
{
    while(__sync_lock_test_and_set(&qspin, 1)) ;
    qcache.start = qcache.end = 0;
    __sync_lock_release(&qspin);
}

void Arm32CpuMemoryChanged(A32U32 Address, A32U32 Bytes, int Gone)
{
    pixp_query_forget();
    if(my_context && box86_dynarec && Bytes)
        cleanDBFromAddressRange(Address, Bytes, Gone ? 1 : 0);
}

/* ---- start ---- */
int Arm32CpuProcessInit(const A32_HOST *Host)
{
    uint32_t *code;
    const uint32_t *w = pixp_stub_words;
    unsigned size = w[5];

    a32_host = Host;
    box86_log = Host->LogLevel;
    box86_dynarec_log = Host->LogLevel > 2 ? Host->LogLevel - 2 : 0;
    box86_dynarec = !Host->NoTranslator;

    code = Host->AllocCode(size);
    if(!code) return 0;
    memcpy(code, w, size);
    code[w[4] / 4] = (uint32_t)(uintptr_t)LinkNext;         /* a Thumb routine: its address has bit 0 set */
    Host->FlushCode(code, size);
    pixp_arm_prolog = (void *)((char *)code + w[0]);
    pixp_arm_epilog = (void *)((char *)code + w[1]);
    pixp_arm_epilog_fast = (void *)((char *)code + w[2]);
    pixp_arm_next = (void *)((char *)code + w[3]);

    my_context = calloc(1, sizeof(box86context_t));
    if(!my_context) return 0;
    my_context->sel_serial = 1;
    pthread_mutex_init(&my_context->mutex_once, NULL);
    pthread_mutex_init(&my_context->mutex_once2, NULL);
    pthread_mutex_init(&my_context->mutex_trace, NULL);
    pthread_mutex_init(&my_context->mutex_tls, NULL);
    pthread_mutex_init(&my_context->mutex_thread, NULL);
    pthread_mutex_init(&my_context->mutex_bridge, NULL);
    pthread_mutex_init(&my_context->mutex_dyndump, NULL);
    pthread_mutex_init(&my_context->mutex_lock, NULL);
    init_custommem_helper(my_context);
    return 1;
}

A32_CPU *Arm32CpuThreadInit(A32U32 Teb)
{
    pixp_cpu_t *p = calloc(1, sizeof(pixp_cpu_t));
    x86emu_t *emu;
    int i;
    if(!p) return NULL;
    emu = NewX86EmuFromStack(&p->emu, my_context, 0, 0, 0, 0);
    emu->segs[_CS] = X86_CS;
    emu->segs[_DS] = emu->segs[_ES] = emu->segs[_SS] = X86_DS;
    emu->segs[_FS] = X86_FS;
    emu->segs[_GS] = 0;
    for(i = 0; i < 6; ++i) { emu->segs_offs[i] = 0; emu->segs_serial[i] = my_context->sel_serial; }
    emu->segs_offs[_FS] = Teb;          /* fs: is the TEB, which the two sides share */
    emu->type = EMUTYPE_MAIN;
    return (A32_CPU *)p;
}

void Arm32CpuThreadFree(A32_CPU *Cpu) { free(Cpu); }

A32U32 *Arm32CpuRegisters(A32_CPU *Cpu) { return (A32U32 *)&((x86emu_t *)Cpu)->regs[0]; }
A32U32 Arm32CpuGetEip(A32_CPU *Cpu) { x86emu_t *emu = (x86emu_t *)Cpu; return R_EIP; }
void Arm32CpuSetEip(A32_CPU *Cpu, A32U32 Eip) { x86emu_t *emu = (x86emu_t *)Cpu; R_EIP = Eip; }

/* ---- the x86 CONTEXT ---- */
void Arm32CpuGetContext(A32_CPU *Cpu, X86_CONTEXT *c)
{
    x86emu_t *emu = (x86emu_t *)Cpu;
    A32U32 f = c->ContextFlags;
    int i;
    if((f & X86_CONTEXT_CONTROL) == X86_CONTEXT_CONTROL) {
        CHECK_FLAGS(emu);
        c->Ebp = R_EBP; c->Eip = R_EIP; c->SegCs = emu->segs[_CS];
        c->EFlags = emu->eflags.x32; c->Esp = R_ESP; c->SegSs = emu->segs[_SS];
    }
    if((f & X86_CONTEXT_INTEGER) == X86_CONTEXT_INTEGER) {
        c->Edi = R_EDI; c->Esi = R_ESI; c->Ebx = R_EBX; c->Edx = R_EDX; c->Ecx = R_ECX; c->Eax = R_EAX;
    }
    if((f & X86_CONTEXT_SEGMENTS) == X86_CONTEXT_SEGMENTS) {
        c->SegGs = emu->segs[_GS]; c->SegFs = emu->segs[_FS]; c->SegEs = emu->segs[_ES]; c->SegDs = emu->segs[_DS];
    }
    if((f & X86_CONTEXT_FLOATING_POINT) == X86_CONTEXT_FLOATING_POINT) {
        memset(&c->FloatSave, 0, sizeof(c->FloatSave));
        fpu_savenv(emu, (char *)&c->FloatSave, 0);
        c->FloatSave.ControlWord |= 0xffff0000; c->FloatSave.StatusWord |= 0xffff0000; c->FloatSave.TagWord |= 0xffff0000;
        for(i = 0; i < 8; ++i)
            D2LD(&ST(i).d, c->FloatSave.RegisterArea + 10 * i);
    }
    if((f & X86_CONTEXT_DEBUG_REGISTERS) == X86_CONTEXT_DEBUG_REGISTERS)
        c->Dr0 = c->Dr1 = c->Dr2 = c->Dr3 = c->Dr6 = c->Dr7 = 0;
    if((f & X86_CONTEXT_EXTENDED_REGISTERS) == X86_CONTEXT_EXTENDED_REGISTERS)
        fpu_fxsave(emu, c->ExtendedRegisters);
}

void Arm32CpuSetContext(A32_CPU *Cpu, const X86_CONTEXT *c)
{
    x86emu_t *emu = (x86emu_t *)Cpu;
    A32U32 f = c->ContextFlags;
    int i;
    if((f & X86_CONTEXT_CONTROL) == X86_CONTEXT_CONTROL) {
        R_EBP = c->Ebp; R_EIP = c->Eip; R_ESP = c->Esp;
        emu->eflags.x32 = (c->EFlags & 0x3f7fd7) | 0x2;
        RESET_FLAGS(emu);
    }
    if((f & X86_CONTEXT_INTEGER) == X86_CONTEXT_INTEGER) {
        R_EDI = c->Edi; R_ESI = c->Esi; R_EBX = c->Ebx; R_EDX = c->Edx; R_ECX = c->Ecx; R_EAX = c->Eax;
    }
    /* the selectors stay: user mode of NT has one set */
    if((f & X86_CONTEXT_EXTENDED_REGISTERS) == X86_CONTEXT_EXTENDED_REGISTERS)
        fpu_fxrstor(emu, (void *)c->ExtendedRegisters);
    else if((f & X86_CONTEXT_FLOATING_POINT) == X86_CONTEXT_FLOATING_POINT) {
        fpu_loadenv(emu, (char *)&c->FloatSave, 0);
        for(i = 0; i < 8; ++i)
            LD2D((void *)(c->FloatSave.RegisterArea + 10 * i), &ST(i).d);
    }
}

/* ---- events: the processor ends its run ---- */
static void pixp_stop(x86emu_t *emu) __attribute__((noreturn));
static void pixp_stop(x86emu_t *emu)
{
    pixp_cpu_t *p = (pixp_cpu_t *)emu;
    if(!p->running) {
        printf_log(LOG_NONE, "arm32: the x86 processor raised an event outside a run (%d, code %x at %x)\n",
                   p->event.Type, p->event.Code, p->event.Address);
        abort();
    }
    pixp_longjmp(&p->run, 1);
}

static void pixp_exception(x86emu_t *emu, uint32_t code, uint32_t address, int nparam, uint32_t p1, uint32_t p2)
{
    pixp_cpu_t *p = (pixp_cpu_t *)emu;
    p->event.Type = A32_EV_EXCEPTION;
    p->event.Code = code;
    p->event.Address = address;
    p->event.NumberParameters = nparam;
    p->event.Param = p1;
    p->event.Param2 = p2;
    R_EIP = address;
    pixp_stop(emu);
}

/* "int n" (the interpreter; eip is past it) */
void pixp_int(x86emu_t *emu, int n)
{
    pixp_cpu_t *p = (pixp_cpu_t *)emu;
    p->event.Type = A32_EV_INT;
    p->event.Param = (uint32_t)n;
    p->event.Address = R_EIP;
    pixp_stop(emu);
}

/* "int 3" (eip is past it): STATUS_BREAKPOINT at the instruction, as the x86 kernel reports it */
void x86Int3(x86emu_t *emu)
{
    pixp_exception(emu, 0x80000003, R_EIP - 1, 1, 0, 0);
}

/* Box86 raises a signal where the x86 processor would trap */
void emit_signal(x86emu_t *emu, int sig, void *addr, int code)
{
    uint32_t a = (uint32_t)(uintptr_t)addr;
    switch(sig) {
    case SIGILL:  pixp_exception(emu, 0xC000001D, a, 0, 0, 0);          /* STATUS_ILLEGAL_INSTRUCTION */
    case SIGTRAP: pixp_exception(emu, 0x80000004, a, 0, 0, 0);          /* STATUS_SINGLE_STEP */
    case SIGFPE:  pixp_exception(emu, 0xC0000094, a, 0, 0, 0);          /* STATUS_INTEGER_DIVIDE_BY_ZERO */
    case SIGSEGV:
        if(code == 128) pixp_exception(emu, 0xC0000096, a, 0, 0, 0);    /* STATUS_PRIVILEGED_INSTRUCTION */
        /* fall through */
    default:      pixp_exception(emu, 0xC0000005, R_EIP, 2, 0, a);      /* STATUS_ACCESS_VIOLATION */
    }
}
void emit_div0(x86emu_t *emu, void *addr, int code)
{
    (void)code;
    pixp_exception(emu, 0xC0000094, (uint32_t)(uintptr_t)addr, 0, 0, 0);
}

void Arm32CpuRun(A32_CPU *Cpu, A32_EVENT *Event)
{
    pixp_cpu_t *p = (pixp_cpu_t *)Cpu;
    x86emu_t *emu = &p->emu;

    p->event.Type = 0;
    p->running = 1;
    if(!pixp_setjmp(&p->run)) {
        for(;;) {
            if(R_EIP == A32_SYSCALL_ADDRESS) {
                p->event.Type = A32_EV_SYSCALL;
                break;
            }
            if(pixp_alt_count)
                R_EIP = (uint32_t)(uintptr_t)getAlternate((void *)(uintptr_t)R_EIP);
            emu->quit = 0;
            if(box86_dynarec) {
                dynablock_t *block = DBGetBlock(emu, R_EIP, 1);
                if(block && block->block && block->done) {
                    pixp_arm_prolog(emu, block->block);
                    continue;
                }
            }
            p->interpreting = 1;
            Run(emu, 1);
            p->interpreting = 0;
        }
    }
    p->interpreting = 0;
    p->running = 0;
    emu->quit = 0;
    *Event = p->event;
}

/* ---- a fault of this machine ---- */
uintptr_t getX86Address(dynablock_t *db, uintptr_t arm_addr)
{
    uintptr_t x86addr = (uintptr_t)db->x86_addr;
    uintptr_t armaddr = (uintptr_t)db->block;
    int i = 0;
    do {
        int x86sz = 0;
        int armsz = 0;
        do {
            x86sz += db->instsize[i].x86;
            armsz += db->instsize[i].nat * 4;
            ++i;
        } while(db->instsize[i-1].x86 == 15 || db->instsize[i-1].nat == 15);
        if(arm_addr >= armaddr && arm_addr < (armaddr + armsz))
            return x86addr;
        armaddr += armsz;
        x86addr += x86sz;
        if(arm_addr == armaddr)
            return x86addr;
    } while(db->instsize[i].x86 || db->instsize[i].nat);
    return x86addr;
}

#include "dynarec/arm_lock_helper.h"
/* arm_lock_readb: the last routine of Box86's arm_lock_helper.S */

static int pixp_sync(pixp_cpu_t *p, A32U32 Pc, const A32U32 *r)
{
    x86emu_t *emu = &p->emu;
    dynablock_t *db = FindDynablockFromNativeAddress((void *)(uintptr_t)(Pc & ~1u));
    uintptr_t lo = (uintptr_t)arm_lock_read_b & ~1u, hi = ((uintptr_t)arm_lock_readb & ~1u) + 16;
    A32U32 at = Pc & ~1u;
    int i;

    if(!db && at >= lo && at < hi) {
        /* in one of the atomic helpers, which translated code calls with its registers as they are: the
         * instruction is the one that called (lr) */
        at = (r[14] & ~1u) - 4;
        db = FindDynablockFromNativeAddress((void *)(uintptr_t)at);
    }
    if(db) {
        for(i = 0; i < 8; ++i) emu->regs[i].dword[0] = r[4 + i];
        emu->eflags.x32 = r[12];
        R_EIP = (uint32_t)getX86Address(db, at);
        return 1;
    }
    /* in C: the interpreter keeps eip at its instruction; a routine that translated code called has the
     * registers as that code last stored them */
    if(!p->interpreting && p->running)
        printf_log(LOG_INFO, "arm32: fault at %x in a routine called from translated code; the x86 state is of %x\n", Pc, R_EIP);
    return 0;
}

int Arm32CpuFault(A32_CPU *Cpu, A32U32 Pc, const A32U32 *Regs, void (**Resume)(void))
{
    pixp_cpu_t *p = (pixp_cpu_t *)Cpu;

    if(current_helper && pixp_lock_is_mine(&my_context->mutex_dyndump)) {
        /* the translator was reading the x86 code: it gives the block up (and its lock), and the
         * interpreter then faults at the instruction itself */
        *Resume = cancelFillBlock;
        return A32_FAULT_COMPILING;
    }
    checkUnlockMutex(&my_context->mutex_lock);
    checkUnlockMutex(&my_context->mutex_dyndump);
    unlockCustommemMutex();
    pixp_sync(p, Pc, Regs);
    p->running = 0;
    p->interpreting = 0;
    return A32_FAULT_X86;
}

int Arm32CpuSyncStopped(A32_CPU *Cpu, A32U32 Pc, const A32U32 *Regs)
{
    return pixp_sync((pixp_cpu_t *)Cpu, Pc, Regs);
}
