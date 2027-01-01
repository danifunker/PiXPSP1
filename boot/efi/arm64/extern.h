/*++

Module Name:

    extern.h

Abstract:

    What the files of the EFI library share, on ARM64 (as ia64\extern.h): the
    firmware's tables and protocols, and the routines of this directory.

--*/

extern EFI_SYSTEM_TABLE        *EfiST;
extern EFI_BOOT_SERVICES       *EfiBS;
extern EFI_RUNTIME_SERVICES    *EfiRS;
extern EFI_HANDLE               EfiImageHandle;

extern EFI_GUID EfiLoadedImageProtocol;
extern EFI_GUID EfiDevicePathProtocol;
extern EFI_GUID EfiDeviceIoProtocol;
extern EFI_GUID EfiBlockIoProtocol;
extern EFI_GUID EfiFilesystemProtocol;

extern EFI_GUID MpsTableGuid;
extern EFI_GUID AcpiTableGuid;
extern EFI_GUID SmbiosTableGuid;

extern PVOID ExportEntryTable[];
extern PVOID AcpiTable;

ULONG
GetDevPathSize(
    IN EFI_DEVICE_PATH *DevPath
    );

VOID
ConstructMemoryDescriptors(
    VOID
    );

VOID
InsertDescriptor (
    ULONG  BasePage,
    ULONG  NumberOfPages,
    MEMORY_TYPE MemoryType
    );

//
// The firmware is called as the loader runs: its own mapping of memory (the
// first half of the address space) stays beside the loader's (the second
// half, KSEG0), so that the two routines IA64 changes its addressing mode
// with have nothing to do when the firmware runs at the kernel's exception
// level (miscs.asm).
//

VOID
FlipToPhysical (
    VOID
    );

VOID
FlipToVirtual (
    VOID
    );

//
// arm64\memory.c, arm64\miscs.asm
//

extern ULONGLONG BlArm64ArenaBase;
extern ULONG BlArm64ArenaPages;
extern ULONGLONG BlArm64RootTable;
extern ULONGLONG BlArm64LoaderBase;
extern ULONGLONG BlArm64LoaderSize;
extern ULONG BlArm64EntryLevel;

EFI_STATUS
BlArm64TakeMemory (
    IN EFI_HANDLE ImageHandle,
    IN EFI_SYSTEM_TABLE *SystemTable
    );

MEMORY_TYPE
BlArm64MemoryType (
    IN UINT32 EfiType
    );

ARC_STATUS
BlArm64MapPages (
    IN ULONGLONG VirtualAddress,
    IN ULONGLONG PhysicalAddress,
    IN ULONG PageCount,
    IN BOOLEAN Device
    );

ARC_STATUS
BlArm64ReserveTables (
    IN ULONGLONG VirtualAddress,
    IN ULONGLONG Size
    );

VOID
BlArm64Level1Tables (
    VOID
    );

VOID
BlArm64LeaveLevel2 (
    VOID
    );

ULONGLONG
BlArm64Level2Table (
    VOID
    );

ULONGLONG
BlArm64Level2Control (
    VOID
    );

ULONG
BlArm64CurrentLevel (
    VOID
    );

VOID
BlArm64EnableSystemHalf (
    IN ULONGLONG RootTable
    );

VOID
BlArm64EnableCaches (
    VOID
    );

VOID
BlArm64FlushCode (
    IN PVOID Base,
    IN SIZE_T Length
    );

VOID
BlArm64TransferToKernel (
    IN PVOID Entry,
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN ULONGLONG RootTable,
    IN ULONG_PTR Stack
    );

#if defined(_RISCV64_)

//
// What the RISC-V loader has instead (riscv64\tables.c, riscv64\machine.c). It
// shares the sources of this directory; the machine's part of the loader block
// has the same names but its own.
//

#define Arm64 RiscV64

//
// (clang has its own idea of the arguments of main)
//

#define main BlEfiMain

ARC_STATUS
BlRiscv64MakeTables (
    VOID
    );

VOID
BlRiscv64Machine (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    );

#endif
