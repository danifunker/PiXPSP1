/*++

Module Name:

    ntsetup.c

Abstract:

    The last of the ARM64 loader's work before the kernel runs (in place of
    ia64\ntsetup.c): the structures the kernel starts on, what the loader
    block tells it of the machine, and the end of the firmware's boot
    services.

--*/

#include "bldr.h"
#include "stdio.h"
#include "bootarm64.h"
#include "efi.h"
#include "extern.h"

#define ROUND_UP_16(x) ((sizeof(x) + 15) & (~15))

//
// The firmware's graphics output protocol, which the EFI headers of this
// tree are too old to have (they stop at the UGA protocol of EFI 1.10).
//

#define BL_GRAPHICS_OUTPUT_PROTOCOL \
    { 0x9042a9de, 0x23dc, 0x4a38, 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a }

typedef struct _BL_GRAPHICS_MODE_INFORMATION {
    UINT32 Version;
    UINT32 HorizontalResolution;
    UINT32 VerticalResolution;
    UINT32 PixelFormat;
    UINT32 RedMask;
    UINT32 GreenMask;
    UINT32 BlueMask;
    UINT32 ReservedMask;
    UINT32 PixelsPerScanLine;
} BL_GRAPHICS_MODE_INFORMATION;

#define BL_PIXEL_RGBX       0           // a byte each of red, green, blue, reserved
#define BL_PIXEL_BGRX       1           // a byte each of blue, green, red, reserved
#define BL_PIXEL_BITMASK    2           // by the masks
#define BL_PIXEL_BLT_ONLY   3           // no frame buffer

typedef struct _BL_GRAPHICS_MODE {
    UINT32 MaxMode;
    UINT32 Mode;
    BL_GRAPHICS_MODE_INFORMATION *Info;
    UINTN SizeOfInfo;
    EFI_PHYSICAL_ADDRESS FrameBufferBase;
    UINTN FrameBufferSize;
} BL_GRAPHICS_MODE;

typedef struct _BL_GRAPHICS_OUTPUT {
    PVOID QueryMode;
    PVOID SetMode;
    PVOID Blt;
    BL_GRAPHICS_MODE *Mode;
} BL_GRAPHICS_OUTPUT;

//
// How often the end of the boot services is tried: the firmware refuses it
// when the memory map changed after it was read (the reading itself may
// change it).
//

#define EXIT_BOOT_SERVICES_TRIES 4


static
VOID
BlpArm64FrameBuffer (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Enters the frame buffer of the firmware's display in the loader block,
    in the mode the firmware left it in, if it has one.

--*/

{
    EFI_GUID GraphicsOutput = BL_GRAPHICS_OUTPUT_PROTOCOL;
    EFI_HANDLE Handles[16];
    UINTN Size;
    EFI_STATUS Status;
    BL_GRAPHICS_OUTPUT *Gop;
    BL_GRAPHICS_MODE_INFORMATION *Info;
    ULONG i;

    Size = sizeof(Handles);
    Status = EfiBS->LocateHandle(ByProtocol, &GraphicsOutput, NULL, &Size, Handles);
    if (EFI_ERROR(Status)) {
        return;
    }

    for (i = 0; i < Size / sizeof(EFI_HANDLE); i += 1) {
        Status = EfiBS->HandleProtocol(Handles[i], &GraphicsOutput, &Gop);
        if (EFI_ERROR(Status) || (Gop->Mode == NULL) || (Gop->Mode->Info == NULL)) {
            continue;
        }
        Info = Gop->Mode->Info;
        if ((Gop->Mode->FrameBufferBase == 0) || (Info->PixelFormat >= BL_PIXEL_BLT_ONLY)) {
            continue;
        }

        LoaderBlock->u.Arm64.FrameBufferBase = Gop->Mode->FrameBufferBase;
        LoaderBlock->u.Arm64.FrameBufferSize = Gop->Mode->FrameBufferSize;
        LoaderBlock->u.Arm64.FrameBufferWidth = Info->HorizontalResolution;
        LoaderBlock->u.Arm64.FrameBufferHeight = Info->VerticalResolution;
        LoaderBlock->u.Arm64.FrameBufferPixelsPerScanLine = Info->PixelsPerScanLine;
        if (Info->PixelFormat == BL_PIXEL_RGBX) {
            LoaderBlock->u.Arm64.FrameBufferRedMask = 0x000000ff;
            LoaderBlock->u.Arm64.FrameBufferGreenMask = 0x0000ff00;
            LoaderBlock->u.Arm64.FrameBufferBlueMask = 0x00ff0000;
        } else if (Info->PixelFormat == BL_PIXEL_BGRX) {
            LoaderBlock->u.Arm64.FrameBufferRedMask = 0x00ff0000;
            LoaderBlock->u.Arm64.FrameBufferGreenMask = 0x0000ff00;
            LoaderBlock->u.Arm64.FrameBufferBlueMask = 0x000000ff;
        } else {
            LoaderBlock->u.Arm64.FrameBufferRedMask = Info->RedMask;
            LoaderBlock->u.Arm64.FrameBufferGreenMask = Info->GreenMask;
            LoaderBlock->u.Arm64.FrameBufferBlueMask = Info->BlueMask;
        }
        return;
    }
}


static
VOID
BlpArm64ReconcileMemory (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN EFI_MEMORY_DESCRIPTOR *MemoryMap,
    IN ULONGLONG MemoryMapSize,
    IN ULONGLONG DescriptorSize
    )

/*++

Routine Description:

    Compares the loader's memory descriptors with the firmware's memory map
    as it is when the boot services have ended. The descriptors were made
    from the map the loader started with: memory the firmware had free then,
    or was to free, is firmware temporary in them, which the kernel takes
    for its own. Whatever of it the firmware has since taken to keep (for
    its run time services, for ACPI) becomes firmware permanent.

    The loader's heap serves the new descriptors; the firmware is not called.

--*/

{
    EFI_MEMORY_DESCRIPTOR *Md;
    PMEMORY_ALLOCATION_DESCRIPTOR Descriptor;
    PLIST_ENTRY Next;
    ULONGLONG Start;
    ULONGLONG End;
    ULONGLONG Base;
    ULONGLONG Limit;
    MEMORY_TYPE Type;
    ULONG i;

    Md = MemoryMap;
    for (i = 0;
         i < (ULONG)(MemoryMapSize / DescriptorSize);
         i += 1, Md = (EFI_MEMORY_DESCRIPTOR *)((PUCHAR)Md + DescriptorSize)) {

        Type = BlArm64MemoryType(Md->Type);
        if ((Type != MemoryFirmwarePermanent) && (Type != MemoryBad)) {
            continue;
        }

        Start = Md->PhysicalStart >> PAGE_SHIFT;
        End = Start + Md->NumberOfPages;
        if (End > 0xffffffffUI64) {
            End = 0xffffffffUI64;
        }

        Next = LoaderBlock->MemoryDescriptorListHead.Flink;
        while (Next != &LoaderBlock->MemoryDescriptorListHead) {
            Descriptor = CONTAINING_RECORD(Next, MEMORY_ALLOCATION_DESCRIPTOR, ListEntry);
            Next = Next->Flink;
            if ((Descriptor->MemoryType != LoaderFree) &&
                (Descriptor->MemoryType != LoaderFirmwareTemporary)) {
                continue;
            }

            Base = Descriptor->BasePage;
            Limit = Base + Descriptor->PageCount;
            if (Base < Start) {
                Base = Start;
            }
            if (Limit > End) {
                Limit = End;
            }
            if (Base >= Limit) {
                continue;
            }

            //
            // The list changes: begin again. (The part that changed its
            // type is not looked at twice.)
            //

            if (BlGenerateDescriptor(Descriptor,
                                     (MEMORY_TYPE)Type,
                                     (ULONG)Base,
                                     (ULONG)(Limit - Base)) != ESUCCESS) {
                Descriptor->MemoryType = (TYPE_OF_MEMORY)Type;
            }
            Next = LoaderBlock->MemoryDescriptorListHead.Flink;
        }
    }
}


ARC_STATUS
BlSetupForNt (
    IN PLOADER_PARAMETER_BLOCK BlLoaderBlock
    )

/*++

Routine Description:

    Called when everything is loaded. Allocates the stacks and the processor
    structures the kernel starts on, completes the page tables and the
    machine's part of the loader block, and ends the firmware's boot
    services. On return only the transfer to the kernel is left
    (BlArm64TransferToKernel).

Arguments:

    BlLoaderBlock - the loader parameter block.

Return Value:

    ESUCCESS, or the reason the system cannot be started.

--*/

{
    PLIST_ENTRY Next;
    PMEMORY_ALLOCATION_DESCRIPTOR MemoryDescriptor;
    PLDR_DATA_TABLE_ENTRY DataTableEntry;
    EFI_MEMORY_DESCRIPTOR *MemoryMap;
    ULONGLONG MemoryMapSize;
    ULONGLONG BufferSize;
    ULONGLONG MapKey;
    ULONGLONG DescriptorSize;
    ULONG DescriptorVersion;
    EFI_STATUS EfiStatus;
    EFI_TIME FirmwareTime;
    ARC_STATUS Status;
    ULONG Page;
    ULONG Pages;
    ULONG Try;

    //
    // The interrupt stack, the kernel stack of the first thread and the
    // panic stack.
    //

    Status = BlAllocateDescriptor(LoaderStartupDpcStack,
                                  0,
                                  KERNEL_STACK_SIZE >> PAGE_SHIFT,
                                  &Page);
    if (Status != ESUCCESS) {
        return Status;
    }
    BlLoaderBlock->u.Arm64.InterruptStack =
        (KSEG0_BASE | ((ULONG_PTR)Page << PAGE_SHIFT)) + KERNEL_STACK_SIZE;

    Status = BlAllocateDescriptor(LoaderStartupKernelStack,
                                  0,
                                  KERNEL_STACK_SIZE >> PAGE_SHIFT,
                                  &Page);
    if (Status != ESUCCESS) {
        return Status;
    }
    BlLoaderBlock->KernelStack =
        (KSEG0_BASE | ((ULONG_PTR)Page << PAGE_SHIFT)) + KERNEL_STACK_SIZE;

    Status = BlAllocateDescriptor(LoaderStartupPanicStack,
                                  0,
                                  KERNEL_STACK_SIZE >> PAGE_SHIFT,
                                  &Page);
    if (Status != ESUCCESS) {
        return Status;
    }
    BlLoaderBlock->u.Arm64.PanicStack =
        (KSEG0_BASE | ((ULONG_PTR)Page << PAGE_SHIFT)) + KERNEL_STACK_SIZE;

    //
    // The page of the processor control region and the page of the data the
    // system shares with user mode, which is mapped at its address.
    //

    Status = BlAllocateDescriptor(LoaderStartupPcrPage, 0, 2, &Page);
    if (Status != ESUCCESS) {
        return Status;
    }
    BlLoaderBlock->u.Arm64.PcrPage = Page;
    BlLoaderBlock->u.Arm64.PcrPage2 = Page + 1;
    RtlZeroMemory((PVOID)(KSEG0_BASE | ((ULONG_PTR)Page << PAGE_SHIFT)), PAGE_SIZE * 2);

    Status = BlArm64MapPages(KI_USER_SHARED_DATA,
                             (ULONGLONG)(Page + 1) << PAGE_SHIFT,
                             1,
                             FALSE);
    if (Status != ESUCCESS) {
        return Status;
    }

    //
    // The processor block, the first process and the first thread.
    //

    Pages = (ULONG)((ROUND_UP_16(KPRCB) + ROUND_UP_16(EPROCESS) + ROUND_UP_16(ETHREAD) +
                     PAGE_SIZE - 1) >> PAGE_SHIFT);
    Status = BlAllocateDescriptor(LoaderStartupPdrPage, 0, Pages, &Page);
    if (Status != ESUCCESS) {
        return Status;
    }
    RtlZeroMemory((PVOID)(KSEG0_BASE | ((ULONG_PTR)Page << PAGE_SHIFT)),
                  (SIZE_T)Pages << PAGE_SHIFT);
    BlLoaderBlock->Prcb = KSEG0_BASE | ((ULONG_PTR)Page << PAGE_SHIFT);
    BlLoaderBlock->Process = BlLoaderBlock->Prcb + ROUND_UP_16(KPRCB);
    BlLoaderBlock->Thread = BlLoaderBlock->Process + ROUND_UP_16(EPROCESS);

    //
    // The top level page table has been in use since the loader started.
    // The HAL gets the tables of its range of addresses.
    //

    BlLoaderBlock->u.Arm64.PdrPage = (ULONG_PTR)(BlArm64RootTable >> PAGE_SHIFT);
    Status = BlArm64ReserveTables(HAL_VA_START, HAL_VA_SIZE);
    if (Status != ESUCCESS) {
        return Status;
    }

    //
    // What the firmware tells of the machine.
    //

    BlLoaderBlock->u.Arm64.EfiSystemTable = (ULONG_PTR)EfiST;
    BlLoaderBlock->u.Arm64.AcpiRsdp = (ULONG_PTR)AcpiTable;
#if defined(_RISCV64_)
    BlRiscv64Machine(BlLoaderBlock);
#else
    BlLoaderBlock->u.Arm64.EntryExceptionLevel = BlArm64EntryLevel;
#endif
    BlpArm64FrameBuffer(BlLoaderBlock);

    //
    // The loader's image stays where it is: the loader block points at
    // strings in it. Its pages are no one's to take.
    //

    Next = BlLoaderBlock->MemoryDescriptorListHead.Flink;
    while (Next != &BlLoaderBlock->MemoryDescriptorListHead) {
        MemoryDescriptor = CONTAINING_RECORD(Next, MEMORY_ALLOCATION_DESCRIPTOR, ListEntry);
        if (MemoryDescriptor->MemoryType == LoaderLoadedProgram) {
            MemoryDescriptor->MemoryType = LoaderFirmwarePermanent;
        }
        Next = Next->Flink;
    }

    //
    // The images were written to memory as data: have the processor fetch
    // what was written.
    //

    Next = BlLoaderBlock->LoadOrderListHead.Flink;
    while (Next != &BlLoaderBlock->LoadOrderListHead) {
        DataTableEntry = CONTAINING_RECORD(Next, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        BlArm64FlushCode(DataTableEntry->DllBase, DataTableEntry->SizeOfImage);
        Next = Next->Flink;
    }

    //
    // The firmware's memory map, for the kernel's use of the run time
    // services, in memory of the loader: read once for its size, and then
    // with each attempt to end the boot services, which the firmware allows
    // only with the key of the map as it is.
    //

    //
    // The firmware's time, for a HAL whose machine has no clock of its own
    // and cannot ask the firmware later.
    //

    RtlZeroMemory(&FirmwareTime, sizeof(FirmwareTime));
    if (!EFI_ERROR(EfiRS->GetTime(&FirmwareTime, NULL)) && (FirmwareTime.Year >= 1998)) {
        BlLoaderBlock->u.Arm64.FirmwareTime = ((ULONGLONG)FirmwareTime.Year << 48) |
                                              ((ULONGLONG)FirmwareTime.Month << 40) |
                                              ((ULONGLONG)FirmwareTime.Day << 32) |
                                              ((ULONGLONG)FirmwareTime.Hour << 16) |
                                              ((ULONGLONG)FirmwareTime.Minute << 8) |
                                              (ULONGLONG)FirmwareTime.Second;
    }

    MemoryMapSize = 0;
    EfiStatus = EfiBS->GetMemoryMap(&MemoryMapSize,
                                    NULL,
                                    &MapKey,
                                    &DescriptorSize,
                                    &DescriptorVersion);
    if (EfiStatus != EFI_BUFFER_TOO_SMALL) {
        return EIO;
    }

    BufferSize = MemoryMapSize + 32 * DescriptorSize;
    Status = BlAllocateAlignedDescriptor(LoaderOsloaderHeap,
                                         0,
                                         (ULONG)((BufferSize + PAGE_SIZE - 1) >> PAGE_SHIFT),
                                         0,
                                         &Page);
    if (Status != ESUCCESS) {
        return Status;
    }
    MemoryMap = (EFI_MEMORY_DESCRIPTOR *)((ULONG_PTR)Page << PAGE_SHIFT);

    for (Try = 0; ; Try += 1) {
        MemoryMapSize = BufferSize;
        EfiStatus = EfiBS->GetMemoryMap(&MemoryMapSize,
                                        MemoryMap,
                                        &MapKey,
                                        &DescriptorSize,
                                        &DescriptorVersion);
        if (!EFI_ERROR(EfiStatus)) {
            EfiStatus = EfiBS->ExitBootServices(EfiImageHandle, MapKey);
            if (!EFI_ERROR(EfiStatus)) {
                break;
            }
        }

        //
        // (After a refused attempt the firmware has no console any more.)
        //

        if (Try == EXIT_BOOT_SERVICES_TRIES - 1) {
            return EIO;
        }
    }

    //
    // The firmware is gone but for its run time services. The kernel runs
    // with the caches on, whether the firmware did or not.
    //

    BlArm64EnableCaches();

    BlpArm64ReconcileMemory(BlLoaderBlock, MemoryMap, MemoryMapSize, DescriptorSize);

    BlLoaderBlock->u.Arm64.EfiMemoryMap = KSEG0_BASE | (ULONG_PTR)MemoryMap;
    BlLoaderBlock->u.Arm64.EfiMemoryMapSize = MemoryMapSize;
    BlLoaderBlock->u.Arm64.EfiDescriptorSize = DescriptorSize;
    BlLoaderBlock->u.Arm64.EfiDescriptorVersion = DescriptorVersion;

    return ESUCCESS;
}


VOID
BlTransferToKernel (
    IN PVOID SystemEntry,
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Enters the kernel, on the kernel stack of the loader block and the page
    tables the loader built. Does not return.

--*/

{
    BlArm64TransferToKernel(SystemEntry,
                            LoaderBlock,
                            BlArm64RootTable,
                            LoaderBlock->KernelStack);
}
