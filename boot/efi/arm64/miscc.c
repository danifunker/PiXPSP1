/*++

Module Name:

    miscc.c

Abstract:

    The entry of the ARM64 loader from the firmware (in place of
    ia64\susetup.s and ia64\miscc.c).

    The firmware calls main where it loaded the image, at its physical
    address in the firmware's own mapping. main takes the loader's memory
    and maps the image in KSEG0 (memory.c), relocates the image to that
    address and goes on there, in SuMain: from then on the address of
    anything in the loader's image is an address of the system half, which
    the kernel can use when the loader block points at it.

--*/

#include "bldr.h"
#include "bootarm64.h"
#include "efi.h"
#include "extern.h"

VOID
SuMain (
    IN EFI_HANDLE ImageHandle,
    IN EFI_SYSTEM_TABLE *SystemTable
    );

//
// The address of SuMain, as data: the relocation moves it to KSEG0 with
// every other address the image holds. (A call of SuMain by name would be
// relative to where main runs.)
//

VOID (* volatile BlArm64SuMain)(EFI_HANDLE, EFI_SYSTEM_TABLE *) = SuMain;


static
VOID
BlpArm64RelocateImage (
    VOID
    )

/*++

Routine Description:

    Moves the addresses the loader's image holds from where the firmware
    loaded it to the same place in KSEG0: adds KSEG0_BASE to every address
    the image's relocations name. The image is written through its mapping
    in KSEG0, which has all of it writable (the firmware may have protected
    the read only sections in its own).

    Nothing here may use an address the image holds, since they change as
    it runs.

--*/

{
    PUCHAR Base;
    PIMAGE_NT_HEADERS NtHeaders;
    PIMAGE_DATA_DIRECTORY Directory;
    PIMAGE_BASE_RELOCATION Block;
    PIMAGE_BASE_RELOCATION End;
    PUSHORT Entry;
    ULONG Count;
    ULONGLONG UNALIGNED *Address;

    Base = (PUCHAR)(KSEG0_BASE | BlArm64LoaderBase);
    NtHeaders = (PIMAGE_NT_HEADERS)(Base + ((PIMAGE_DOS_HEADER)Base)->e_lfanew);
    Directory = &NtHeaders->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    Block = (PIMAGE_BASE_RELOCATION)(Base + Directory->VirtualAddress);
    End = (PIMAGE_BASE_RELOCATION)((PUCHAR)Block + Directory->Size);

    while ((Block < End) && (Block->SizeOfBlock >= sizeof(IMAGE_BASE_RELOCATION))) {
        Entry = (PUSHORT)(Block + 1);
        Count = (Block->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(USHORT);
        while (Count != 0) {
            if ((*Entry >> 12) == IMAGE_REL_BASED_DIR64) {
                Address = (ULONGLONG UNALIGNED *)(Base + Block->VirtualAddress + (*Entry & 0xfff));
                *Address += KSEG0_BASE;
            }
            Entry += 1;
            Count -= 1;
        }
        Block = (PIMAGE_BASE_RELOCATION)((PUCHAR)Block + Block->SizeOfBlock);
    }

    NtHeaders->OptionalHeader.ImageBase += KSEG0_BASE;
}


EFI_STATUS
main (
    IN EFI_HANDLE ImageHandle,
    IN EFI_SYSTEM_TABLE *SystemTable
    )

/*++

Routine Description:

    The entry point of the image.

Arguments:

    ImageHandle - the firmware's handle of the loader's image.

    SystemTable - the firmware's system table.

Return Value:

    The reason the loader cannot run on this machine; otherwise it does not
    return.

--*/

{
    EFI_STATUS Status;

#if !defined(_RISCV64_)

    //
    // The loader keeps the kernel's mapping of memory beside the firmware's,
    // which takes the kernel's exception level. Firmware that runs one level
    // higher is taken down to level 1 with the loader, for good.
    //

    BlArm64EntryLevel = BlArm64CurrentLevel();
    if (BlArm64EntryLevel == 2) {
        BlArm64Level1Tables();
        BlArm64LeaveLevel2();
    }

    if (BlArm64CurrentLevel() != 1) {
        SystemTable->ConOut->OutputString(
            SystemTable->ConOut,
            L"The Windows loader cannot run at this exception level.\r\n");

        return EFI_UNSUPPORTED;
    }

#endif

    Status = BlArm64TakeMemory(ImageHandle, SystemTable);
    if (EFI_ERROR(Status)) {
        SystemTable->ConOut->OutputString(
            SystemTable->ConOut,
            L"The Windows loader has no memory below 4 GB to run in.\r\n");
        return Status;
    }

    BlpArm64RelocateImage();
    (*BlArm64SuMain)(ImageHandle, SystemTable);
    return EFI_LOAD_ERROR;
}
