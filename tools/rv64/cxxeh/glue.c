// glue.c: what the C++ exception run-time takes from the system and from the rest of the C run-time, for run.sh.
#include "ntrtlp.h"
#include <stdarg.h>

extern void CxxPut(const char *);
extern void CxxFaultNext(void);
extern int __cdecl main(int, char **);
static ULONG Wrong;
ULONG CxxTest(void) { CxxFaultNext(); main(0, 0); return Wrong; }

static void Number(char *p, ULONG64 v, ULONG Base, int Width)
{
    char b[24]; int i = 0;
    do { b[i++] = "0123456789abcdef"[v % Base]; v /= Base; } while (v || i < Width);
    while (i) *p++ = b[--i];
    *p = 0;
}

int __cdecl printf(const char *f, ...)      // %d, %08lx and %s; a line that ends in WRONG is counted
{
    va_list ap; char b[24], c[2] = { 0, 0 };
    va_start(ap, f);
    for (; *f; f++) {
        if (*f != '%') { c[0] = *f; CxxPut(c); continue; }
        while (*++f == '0' || *f == '8' || *f == 'l') ;
        if (*f == 'd') { int v = va_arg(ap, int); if (v < 0) { CxxPut("-"); v = -v; } Number(b, (ULONG)v, 10, 0); CxxPut(b); }
        else if (*f == 'x') { Number(b, va_arg(ap, ULONG), 16, 8); CxxPut(b); }
        else if (*f == 's') { const char *s = va_arg(ap, const char *); if (s[0] == 'W') Wrong += 1; CxxPut(s); }
    }
    va_end(ap);
    return 0;
}

static void Dead(const char *s) { CxxPut("  FAIL  "); CxxPut(s); CxxPut("\nRV64UNWIND: FAILED\n"); for (;;) ; }
void abort(void) { Dead("abort: an exception nobody caught, or an inconsistency"); }
int _purecall(void) { Dead("a pure virtual function"); return 0; }
int _fltused_cxx;

__declspec(align(16)) static char Heap[0x10000];
static ULONG64 HeapUsed;
void *malloc(ULONG64 n) { void *p = &Heap[HeapUsed]; HeapUsed += (n + 15) & ~15ull; if (HeapUsed > sizeof(Heap)) Dead("no memory"); return p; }
void free(void *p) { }

static void WINAPI_RaiseException(ULONG Code, ULONG Flags, ULONG Count, const ULONG_PTR *Arguments)
{
    EXCEPTION_RECORD Record;
    ULONG i;
    Record.ExceptionCode = Code; Record.ExceptionFlags = Flags & EXCEPTION_NONCONTINUABLE; Record.ExceptionRecord = NULL;
    Record.ExceptionAddress = (PVOID)WINAPI_RaiseException; Record.NumberParameters = Arguments ? Count : 0;
    for (i = 0; i < Record.NumberParameters; i++) Record.ExceptionInformation[i] = Arguments[i];
    RtlRaiseException(&Record);
}
void RaiseException(ULONG Code, ULONG Flags, ULONG Count, const ULONG_PTR *Arguments) { WINAPI_RaiseException(Code, Flags, Count, Arguments); }

extern UCHAR __ImageBase;
PVOID RtlPcToFileHeader(PVOID Pc, PVOID *Base) { return *Base = &__ImageBase; }
static int Good(void) { return 0; }         // IsBadReadPtr and the others: not bad
void *__imp_RaiseException = (void *)WINAPI_RaiseException;
void *__imp_IsBadReadPtr = (void *)Good;
void *__imp_IsBadWritePtr = (void *)Good;
void *__imp_IsBadCodePtr = (void *)Good;
void *__imp_RtlMoveMemory = (void *)memcpy;
// (the throw asks for the base of the image its tables are in: the second field, AllocationBase)
static ULONG64 Query(PVOID Address, PVOID *Region, ULONG64 Size) { Region[0] = Address; Region[1] = &__ImageBase; return Size; }
void *__imp_VirtualQuery = (void *)Query;
void *__imp_SetUnhandledExceptionFilter = (void *)Good;
