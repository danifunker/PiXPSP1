/*++

Copyright (c) 1990  Microsoft Corporation

Module Name:

    dataarm64.c

Abstract:

    This module contains the private hardware specific global storage for
    the memory management subsystem.

Author:

    Landy Wang (landyw) 08-Apr-2000

Revision History:

--*/

#include "mi.h"

//
// A zero Pte.
//

const MMPTE ZeroPte = { 0 };

//
// A kernel zero PTE.
//

const MMPTE ZeroKernelPte = {0x0};

//
// The valid entries (ARM64): each is dirty, so that the processor may write
// through it at once (miarm64.h), and has the bits of where it is used: a
// system address, a user address, or an address of one address space only
// (the entries AMD64 leaves without its global bit).
//

MMPTE ValidKernelPte = {
    MM_PTE_VALID_MASK |
    MM_PTE_WRITE_MASK |
    MM_PTE_DIRTY_MASK |
    MM_PTE_SYSTEM_BITS };

const MMPTE ValidKernelPteLocal = {
    MM_PTE_VALID_MASK |
    MM_PTE_WRITE_MASK |
    MM_PTE_DIRTY_MASK |
    MM_PTE_SESSION_BITS };


const MMPTE ValidUserPte = {
    MM_PTE_VALID_MASK |
    MM_PTE_WRITE_MASK |
    MM_PTE_DIRTY_MASK |
    MM_PTE_USER_BITS };


const MMPTE ValidPtePte = {
    MM_PTE_VALID_MASK |
    MM_PTE_WRITE_MASK |
    MM_PTE_DIRTY_MASK |
    MM_PTE_SESSION_BITS };


const MMPTE ValidPdePde = {
    MM_PTE_VALID_MASK |
    MM_PTE_WRITE_MASK |
    MM_PTE_DIRTY_MASK |
    MM_PTE_SESSION_BITS };


MMPTE ValidKernelPde = {
    MM_PTE_VALID_MASK |
    MM_PTE_WRITE_MASK |
    MM_PTE_DIRTY_MASK |
    MM_PTE_SYSTEM_BITS };

const MMPTE ValidKernelPdeLocal = {
    MM_PTE_VALID_MASK |
    MM_PTE_WRITE_MASK |
    MM_PTE_DIRTY_MASK |
    MM_PTE_SESSION_BITS };


MMPTE DemandZeroPde = { MM_READWRITE << MM_PROTECT_FIELD_SHIFT };


const MMPTE DemandZeroPte = { MM_READWRITE << MM_PROTECT_FIELD_SHIFT };


//
// (The write and owner bits of an entry in transition, MMPTE_TRANSITION.)
//

const MMPTE TransitionPde = { 0x2 |
                              0x4 |
                              MM_PTE_TRANSITION_MASK |
                              MM_READWRITE << MM_PROTECT_FIELD_SHIFT };

MMPTE PrototypePte = { (MI_PTE_LOOKUP_NEEDED << 32) |
                       MM_PTE_PROTOTYPE_MASK |
                       MM_READWRITE << MM_PROTECT_FIELD_SHIFT };

//
// PTE which generates an access violation when referenced.
//

const MMPTE NoAccessPte = {MM_NOACCESS << MM_PROTECT_FIELD_SHIFT };

//
// Pool start and end.
//

PVOID MmNonPagedPoolStart;

PVOID MmNonPagedPoolEnd = (PVOID)MM_NONPAGED_POOL_END;

PVOID MmPagedPoolStart =  (PVOID)MM_PAGED_POOL_START;

PVOID MmPagedPoolEnd;

//
// Color tables for free and zeroed pages.
//

PMMCOLOR_TABLES MmFreePagesByColor[2];

//
// Color tables for modified pages destined for the paging file.
//

MMPFNLIST MmModifiedPageListByColor[MM_MAXIMUM_NUMBER_OF_COLORS] = {
                            0, ModifiedPageList, MM_EMPTY_LIST, MM_EMPTY_LIST};

//
// Count of the number of modified pages destined for the paging file.
//

PFN_NUMBER MmTotalPagesForPagingFile = 0;

//
// PTE reserved for mapping pages for the debugger.
//

PMMPTE MmDebugPte;
PVOID MmDebugVa;

//
// 16 PTEs reserved for mapping MDLs (64k max).
//

PMMPTE MmCrashDumpPte;
PVOID MmCrashDumpVa;

ULONG_PTR MmBootImageSize;
