// SPDX-License-Identifier: MIT
#ifndef __COMPILER_H_
#define __COMPILER_H_

#include <stdint.h>

/* Things missing from mingw64 right now */
#define ThreadWow64Context                 (29)
#define WOW64_TLS_CPURESERVED              (1)
#define WOW64_TLS_MAX_NUMBER               (19)
#define WOW64_CPURESERVED_FLAG_RESET_STATE (1)

/* PiXP: MEMORY_INFORMATION_CLASS is that of ntmmapi.h of the tree (pixp_win.h); Box64's own, with the
   classes of later Windows, left out: it asks for MemoryBasicInformation alone. */

typedef struct _WOW64_CPURESERVED {
    USHORT Flags;
    USHORT Machine;
} WOW64_CPURESERVED;

/* ARM64EC and x64 headers already define XMM_SAVE_AREA32. */
#ifndef LEGACY_SAVE_AREA_LENGTH
typedef struct _XMM_SAVE_AREA32 {
    WORD  ControlWord;
    WORD  StatusWord;
    BYTE  TagWord;
    BYTE  Reserved1;
    WORD  ErrorOpcode;
    DWORD ErrorOffset;
    WORD  ErrorSelector;
    WORD  Reserved2;
    DWORD DataOffset;
    WORD  DataSelector;
    WORD  Reserved3;
    DWORD MxCsr;
    DWORD MxCsr_Mask;
    M128A FloatRegisters[8];
    M128A XmmRegisters[16];
    BYTE  Reserved4[96];
} XMM_SAVE_AREA32;
#endif

typedef struct _SYSTEM_CPU_INFORMATION {
    USHORT ProcessorArchitecture;
    USHORT ProcessorLevel;
    USHORT ProcessorRevision;
    USHORT MaximumProcessors;
    ULONG ProcessorFeatureBits;
} SYSTEM_CPU_INFORMATION, *PSYSTEM_CPU_INFORMATION;

typedef struct _SYSTEM_BASIC_INFORMATION__ {
    DWORD unknown;
    ULONG KeMaximumIncrement;
    ULONG PageSize;
    ULONG MmNumberOfPhysicalPages;
    ULONG MmLowestPhysicalPage;
    ULONG MmHighestPhysicalPage;
    ULONG_PTR AllocationGranularity;
    PVOID LowestUserAddress;
    PVOID HighestUserAddress;
    ULONG_PTR ActiveProcessorsAffinityMask;
    BYTE NumberOfProcessors;
} SYSTEM_BASIC_INFORMATION__, *PSYSTEM_BASIC_INFORMATION__;

/* PiXP: KEY_VALUE_PARTIAL_INFORMATION is that of the tree (pixp_win.h). */

/* PiXP: KEY_VALUE_INFORMATION_CLASS is that of the tree (pixp_win.h). */

#define NtCurrentProcess() ((HANDLE)(LONG_PTR) - 1)

NTSTATUS WINAPI RtlWow64GetCurrentCpuArea(USHORT*, void**, void**);
NTSTATUS WINAPI Wow64SystemServiceEx(UINT, UINT*);
/* PiXP: of the declarations Box64 had here those of functions the headers of the tree declare are left out
   (LdrGetDllHandle, NtContinue, NtQueryVirtualMemory, NtReadFile, RtlRaiseStatus, RtlRaiseException,
   RtlQueryEnvironmentVariable_U, NtQueryAttributesFile, RtlIsDosDeviceName_U, RtlUnicodeToMultiByteN,
   NtProtectVirtualMemory, NtAllocateVirtualMemory, RtlReAllocateHeap, NtFreeVirtualMemory, NtOpenKey,
   NtQueryValueKey). These three ntdll.dll of Windows XP has not; the port's side of the processor module has
   them (ported/base/wow64/box64/glue.c). */
NTSTATUS WINAPI LdrGetDllFullName(HMODULE, UNICODE_STRING*);
void* WINAPI RtlFindExportedRoutineByName(HMODULE, const char*);
BOOLEAN WINAPI RtlIsProcessorFeaturePresent(UINT feature);

static inline uintptr_t calculate_fs(void)
{
    /* PiXP: the 32-bit TEB of a thread of WOW64 on Windows XP: the 64-bit TEB names it where a native
       thread has its exception list (WOW64_GET_TEB32 of the tree); later Windows keeps an offset to it. */
    return (uintptr_t)NtCurrentTeb()->NtTib.ExceptionList;
}

#endif //__COMPILER_H_
