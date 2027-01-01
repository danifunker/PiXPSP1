/*++

Module Name:

    machine.c

Abstract:

    What the RISC-V loader tells the kernel of the machine beside what the
    ARM64 loader does (arm64\ntsetup.c), and the routines the shared sources
    call for the processor that have little or nothing to do here.

--*/

#include "bldr.h"
#include "bootarm64.h"
#include "efi.h"
#include "efip.h"
#include "extern.h"

EFI_STATUS
GetSystemConfigurationTable (
    IN EFI_GUID *TableGuid,
    IN OUT VOID **Table
    );

//
// The protocol of RISC-V firmware that names the processor (hart) the loader
// runs on: no register of supervisor mode tells it, and it need not be 0.
//

#define BL_RISCV_BOOT_PROTOCOL \
    { 0xccd15fec, 0x6f73, 0x4eec, 0x83, 0x95, 0x3e, 0x69, 0xe4, 0xb9, 0x40, 0xbf }

#define BL_DEVICE_TREE_TABLE \
    { 0xb1b621d5, 0xf19c, 0x41a5, 0x83, 0x0b, 0xd9, 0x15, 0x2c, 0x69, 0xaa, 0xe0 }

typedef struct _BL_RISCV_BOOT BL_RISCV_BOOT;

struct _BL_RISCV_BOOT {
    UINT64 Revision;
    EFI_STATUS (*GetBootHartId)(BL_RISCV_BOOT *This, UINTN *HartId);
};


VOID
BlRiscv64Machine (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Enters in the loader block the processor the kernel starts on and the
    firmware's device tree, if it has one. Called while the firmware's boot
    services are there.

--*/

{
    EFI_GUID BootProtocol = BL_RISCV_BOOT_PROTOCOL;
    EFI_GUID DeviceTree = BL_DEVICE_TREE_TABLE;
    BL_RISCV_BOOT *Boot = NULL;
    EFI_HANDLE Handle;
    EFI_STATUS Status;
    UINTN Size;
    UINTN HartId = 0;
    PVOID Table = NULL;

    Size = sizeof(Handle);
    Status = EfiBS->LocateHandle(ByProtocol, &BootProtocol, NULL, &Size, &Handle);
    if (!EFI_ERROR(Status)) {
        Status = EfiBS->HandleProtocol(Handle, &BootProtocol, &Boot);
    }
    if (!EFI_ERROR(Status) && (Boot != NULL)) {
        if (EFI_ERROR(Boot->GetBootHartId(Boot, &HartId))) {
            HartId = 0;
        }
    }
    LoaderBlock->u.RiscV64.HartId = HartId;

    if (!EFI_ERROR(GetSystemConfigurationTable(&DeviceTree, &Table))) {
        LoaderBlock->u.RiscV64.DeviceTree = (ULONG_PTR)Table;
    }
}


VOID
FlipToPhysical (
    VOID
    )

/*++

Routine Description:

    The shared sources call this and the next around each call of the
    firmware. The firmware's translation and the kernel's are in force
    together (tables.c), so there is nothing to change.

--*/

{
}


VOID
FlipToVirtual (
    VOID
    )
{
}


VOID
BlArm64EnableCaches (
    VOID
    )

/*++

Routine Description:

    Nothing: caches have no switch in supervisor mode.

--*/

{
}


VOID
BlArm64FlushCode (
    IN PVOID Base,
    IN SIZE_T Length
    )

/*++

Routine Description:

    Makes instructions that were written to memory as data the ones this
    processor fetches. (The others have not been started; each begins with
    the same instruction.)

--*/

{
    UNREFERENCED_PARAMETER(Base);
    UNREFERENCED_PARAMETER(Length);

    __asm__ __volatile__ ("fence rw, rw\n\tfence.i" : : : "memory");
}
