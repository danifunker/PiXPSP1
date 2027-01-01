/*++

    ntrtlp.h: what the exception handling of the run-time library (kernel/rtl/riscv64) needs of the system's
    headers, for the test of it alone (run.sh), which wants no source tree and no build mirror. The structures
    of the processor are the port's own: ntriscv64.w is the file of the system.

--*/

#pragma once
#include <stddef.h>

#define IN
#define OUT
#define OPTIONAL
#define VOID void
#define NOTHING
#define TRUE 1
#define FALSE 0
#define UNALIGNED __unaligned
#define FORCEINLINE __forceinline
#define DECLSPEC_ALIGN(x) __declspec(align(x))
#define ARGUMENT_PRESENT(p) ((char *)(p) != (char *)0)
#define CONTAINING_RECORD(a, t, f) ((t *)((char *)(a) - offsetof(t, f)))
typedef char CHAR; typedef unsigned char UCHAR, BOOLEAN, KIRQL, KPROCESSOR_MODE, *PUCHAR, *PBOOLEAN;
typedef short SHORT; typedef unsigned short USHORT, WCHAR, *PWSTR; typedef const WCHAR *PCWSTR;
typedef long LONG, NTSTATUS; typedef unsigned long ULONG, *PULONG;
typedef __int64 LONGLONG, LONG64; typedef unsigned __int64 ULONGLONG, ULONG64, ULONG_PTR, KSPIN_LOCK, *PULONG64;
typedef void *PVOID, *HANDLE;
typedef union _LARGE_INTEGER { struct { ULONG LowPart; LONG HighPart; }; LONGLONG QuadPart; } LARGE_INTEGER;
typedef struct _LIST_ENTRY { struct _LIST_ENTRY *Flink, *Blink; } LIST_ENTRY, *PLIST_ENTRY;

typedef enum _EXCEPTION_DISPOSITION {
    ExceptionContinueExecution, ExceptionContinueSearch, ExceptionNestedException, ExceptionCollidedUnwind
} EXCEPTION_DISPOSITION;

#define EXCEPTION_MAXIMUM_PARAMETERS 15
typedef struct _EXCEPTION_RECORD {
    NTSTATUS ExceptionCode;
    ULONG ExceptionFlags;
    struct _EXCEPTION_RECORD *ExceptionRecord;
    PVOID ExceptionAddress;
    ULONG NumberParameters;
    ULONG_PTR ExceptionInformation[EXCEPTION_MAXIMUM_PARAMETERS];
} EXCEPTION_RECORD, *PEXCEPTION_RECORD;

struct _CONTEXT;
typedef struct _EXCEPTION_POINTERS { PEXCEPTION_RECORD ExceptionRecord; struct _CONTEXT *ContextRecord; } EXCEPTION_POINTERS, *PEXCEPTION_POINTERS;
typedef EXCEPTION_DISPOSITION (*PEXCEPTION_ROUTINE)(PEXCEPTION_RECORD, PVOID, struct _CONTEXT *, PVOID);

#define EXCEPTION_NONCONTINUABLE 0x1
#define EXCEPTION_UNWINDING 0x2
#define EXCEPTION_EXIT_UNWIND 0x4
#define EXCEPTION_STACK_INVALID 0x8
#define EXCEPTION_NESTED_CALL 0x10
#define EXCEPTION_TARGET_UNWIND 0x20
#define EXCEPTION_COLLIDED_UNWIND 0x40
#define EXCEPTION_UNWIND (EXCEPTION_UNWINDING | EXCEPTION_EXIT_UNWIND | EXCEPTION_TARGET_UNWIND | EXCEPTION_COLLIDED_UNWIND)
#define IS_UNWINDING(Flag) ((Flag & EXCEPTION_UNWIND) != 0)
#define IS_DISPATCHING(Flag) ((Flag & EXCEPTION_UNWIND) == 0)
#define IS_TARGET_UNWIND(Flag) (Flag & EXCEPTION_TARGET_UNWIND)
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_SEARCH 0
#define EXCEPTION_CONTINUE_EXECUTION (-1)

#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define STATUS_UNWIND ((NTSTATUS)0xC0000027L)
#define STATUS_BAD_STACK ((NTSTATUS)0xC0000028L)
#define STATUS_INVALID_UNWIND_TARGET ((NTSTATUS)0xC0000029L)
#define STATUS_NONCONTINUABLE_EXCEPTION ((NTSTATUS)0xC0000025L)
#define STATUS_INVALID_DISPOSITION ((NTSTATUS)0xC0000026L)
#define STATUS_BAD_FUNCTION_TABLE ((NTSTATUS)0xC00000FFL)
#define STATUS_LONGJUMP ((NTSTATUS)0x80000026L)
#define STATUS_UNWIND_CONSOLIDATE ((NTSTATUS)0x80000029L)
#define STATUS_ACCESS_VIOLATION ((NTSTATUS)0xC0000005L)

#define _RISCV64_ 1
#include "ntriscv64.w"
#include "ntrtlriscv64.h"

#define RtlCopyMemory(d, s, n) memcpy(d, s, n)
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);

// (of the trap frame the unwinder names the registers alone)
typedef struct _KTRAP_FRAME { ULONG64 Pc, Ra, Sp, Gp, Tp, T0, T1, T2, Fp, A0, A1, A2, A3, A4, A5, A6, A7, T3, T4, T5, T6; ULONG64 F[32]; ULONG Fcsr; } KTRAP_FRAME, *PKTRAP_FRAME;
typedef struct _KEXCEPTION_FRAME { ULONG64 S[11]; } KEXCEPTION_FRAME, *PKEXCEPTION_FRAME;
typedef struct _KTHREAD { PVOID StackLimit, StackBase; } KTHREAD, *PKTHREAD;
PKTHREAD KeGetCurrentThread(VOID);

VOID RtlCaptureContext(PCONTEXT);
VOID RtlUnwindEx(PVOID, PVOID, PEXCEPTION_RECORD, PVOID, PCONTEXT, PUNWIND_HISTORY_TABLE);
BOOLEAN RtlDispatchException(PEXCEPTION_RECORD, PCONTEXT);
VOID RtlRaiseException(PEXCEPTION_RECORD);
VOID RtlRaiseStatus(NTSTATUS);
PRUNTIME_FUNCTION RtlpLookupFunctionTable(PVOID, PVOID *, PULONG);
NTSTATUS ZwRaiseException(PEXCEPTION_RECORD, PCONTEXT, BOOLEAN);
NTSTATUS ZwContinue(PCONTEXT, BOOLEAN);
ULONG RtlpLogExceptionHandler(PEXCEPTION_RECORD, PCONTEXT, ULONG_PTR, PVOID, ULONG);
VOID RtlpLogLastExceptionDisposition(ULONG, EXCEPTION_DISPOSITION);
VOID RtlpGetStackLimits(OUT PULONG64 LowLimit, OUT PULONG64 HighLimit);
extern ULONG NtGlobalFlag;
#define FLG_ENABLE_EXCEPTION_LOGGING 0x00800000
typedef ULONG64 *PULONG_PTR;
#define GetExceptionInformation() ((PEXCEPTION_POINTERS)_exception_info())
#define GetExceptionCode() _exception_code()
#define AbnormalTermination() _abnormal_termination()
extern UNWIND_HISTORY_TABLE RtlpUnwindHistoryTable;
