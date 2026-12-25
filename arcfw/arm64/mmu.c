//
// Firmware address map of the ARM64 firmware (arm\mmu.c for the Raspberry Pi 4
// in its 64-bit state). The ARC firmware and the OS loader run with translation
// on, at exception level 1, with 4 KB pages. The first half of the address space
// (TTBR0_EL1, 39 bits) maps memory and devices at their physical addresses:
//
// BCM2712 uses the first 4 GiB of RAM, the 2 MiB block containing SDIO1
// and 0x107C000000..0x107FFFFFFF for the SoC. The Pi 4 map follows.
//
//   [0x0_0000_0000, 0x0_FC00_0000)  Normal non-cacheable: firmware code and data,
//                                   loader heap, VideoCore memory
//   [0x0_FC00_0000, 0x1_0000_0000)  Device: BCM2711 and BCM2835 peripherals, the
//                                   local block and the GIC-400
//   [0x1_0000_0000, 0x2_0000_0000)  Normal non-cacheable: memory above 4 GB, of a
//                                   board that has it
//   [0x6_0000_0000, 0x6_4000_0000)  Device: the outbound window of the PCI Express
//                                   root complex
//
// The second half (TTBR1_EL1, 47 bits, as the kernel has it) maps the same at
// KSEG0_BASE plus the physical address: the OS loader forms every address it
// gives the kernel that way, as on the 32-bit port. Both halves share the tables
// below the top level.
//
// Caches stay off in the firmware, so DMA engines and the VideoCore see memory
// coherently without maintenance.
//

#include "fwp.h"

#define PTE_VALID       0x1ui64
#define PTE_TABLE       0x3ui64                 // at a level above the last
#define PTE_BLOCK       0x1ui64
#define PTE_ACCESSED    (1ui64 << 10)
#define PTE_NORMAL_NC   (0ui64 << 2)            // the attribute index: MAIR byte 0
#define PTE_DEVICE      (1ui64 << 2)            //                      MAIR byte 1
#define PTE_PXN         (1ui64 << 53)
#define PTE_UXN         (1ui64 << 54)

#define GB              0x40000000ui64
#define MB2             0x200000ui64

//
// MAIR_EL1: byte 0 Normal memory, not cached (0x44); byte 1 Device memory,
// nGnRnE (0x00). The upper four bytes are the kernel's (ARM64_MAIR_VALUE), which
// the OS loader writes.
//

#define FW_MAIR         0x0000000000000044ui64

//
// TCR_EL1: 39 bits below (T0SZ 25), 47 bits above (T1SZ 17), 4 KB pages in both,
// table walks not cached, 40 bits of physical address.
//

#define FW_TCR          (25ui64 | (17ui64 << 16) | (2ui64 << 30) | (2ui64 << 32))

#define SCTLR_M         0x1ui64

#define CORTEX_A76      0xD0B
#define CORTEX_A72      0xD08

BOOLEAN FwBcm2712 = FALSE;
BOOLEAN FwBcm2711 = FALSE;
ULONG FwPeripheralBase = 0x3F000000;

//
// The tables: the one of 1 GB entries both halves share, the one of 2 MB
// entries of the fourth gigabyte (memory and devices meet there), and the top
// level of the second half.
//

static DECLSPEC_ALIGN(4096) ULONG64 FwLevel1[512];
static DECLSPEC_ALIGN(4096) ULONG64 FwLevel2[512];
static DECLSPEC_ALIGN(4096) ULONG64 FwRp1Level2[512];
static DECLSPEC_ALIGN(4096) ULONG64 FwSdLevel2[512];
static DECLSPEC_ALIGN(4096) ULONG64 FwLevel0[512];

VOID
FwSocInitialize (
    VOID
    )

/*++

Routine Description:

    Early CPU identification for the Pi firmware targets. The Model B
    boot path runs before the device tree and boot devices are enumerated.

--*/

{
    ULONG Part = (FwReadMidr() >> 4) & 0xFFF;

    if (Part == CORTEX_A76) {
        FwBcm2712 = TRUE;
    } else if (Part == CORTEX_A72) {
        FwBcm2711 = TRUE;
        FwPeripheralBase = 0xFE000000;
    }
}

VOID
FwMmuInitialize (
    VOID
    )
{
    ULONG64 DeviceStart = FwBcm2711 ? 0xFC000000ui64 : 0x3F000000ui64;
    ULONG64 DeviceEnd = FwBcm2711 ? 0x100000000ui64 : 0x41000000ui64;
    ULONG Index;
    ULONG Split = (ULONG)(DeviceStart / GB);
    ULONG64 Address;

    RtlZeroMemory(FwLevel0, sizeof(FwLevel0));
    RtlZeroMemory(FwLevel1, sizeof(FwLevel1));
    RtlZeroMemory(FwLevel2, sizeof(FwLevel2));

    if (FwBcm2712) {
        // ARC allocates from low RAM. The SD host is outside the 64 MiB
        // SoC window and needs a separate second-level table.
        RtlZeroMemory(FwSdLevel2, sizeof(FwSdLevel2));
        FwLevel1[FW_PI5_SD / GB] = (ULONG64)(ULONG_PTR)FwSdLevel2 | PTE_TABLE;
        FwSdLevel2[(FW_PI5_SD % GB) / MB2] = (FW_PI5_SD & ~(MB2 - 1)) |
            PTE_BLOCK | PTE_ACCESSED | PTE_DEVICE | PTE_UXN | PTE_PXN;
        // PCIe2 shares a block with RESCAL. Reset bank 1 is separate.
        FwSdLevel2[(FW_PI5_PCIE % GB) / MB2] = (FW_PI5_PCIE & ~(MB2 - 1)) |
            PTE_BLOCK | PTE_ACCESSED | PTE_DEVICE | PTE_UXN | PTE_PXN;
        FwSdLevel2[(FW_PI5_RESET % GB) / MB2] = (FW_PI5_RESET & ~(MB2 - 1)) |
            PTE_BLOCK | PTE_ACCESSED | PTE_DEVICE | PTE_UXN | PTE_PXN;
        RtlZeroMemory(FwRp1Level2, sizeof(FwRp1Level2));
        FwLevel1[FW_PI5_RP1 / GB] = (ULONG64)(ULONG_PTR)FwRp1Level2 | PTE_TABLE;
        for (Address = FW_PI5_RP1; Address < FW_PI5_RP1 + 0x800000; Address += MB2) {
            FwRp1Level2[(Address % GB) / MB2] = Address | PTE_BLOCK | PTE_ACCESSED |
                                               PTE_DEVICE | PTE_UXN | PTE_PXN;
        }
        //
        // The window of the PCI Express connector (PCIe1), where the firmware
        // reads an NVMe drive: bus addresses F8000000-FBFFFFFF at 1B_F8000000
        // (pcie.c). Nothing else is in that gigabyte.
        //

        FwLevel1[0x1BF8000000ui64 / GB] = (0x1BF8000000ui64 & ~(GB - 1)) |
            PTE_BLOCK | PTE_ACCESSED | PTE_DEVICE | PTE_UXN | PTE_PXN;
        FwLevel0[(KSEG0_BASE >> 39) & 0xFF] = (ULONG64)(ULONG_PTR)FwLevel1 | PTE_TABLE;
        //
        // Memory starts at 0 and has no gap; every device is above 64 GB. The
        // firmware and the loader take memory below 4 GB only (fwefi.c), from
        // the highest free range down, so all of that is mapped (to 2026-12-22
        // the first gigabyte was, and the board gave the system 512 MB).
        //

        for (Index = 0; Index < 4; Index += 1) {
            FwLevel1[Index] = (Index * GB) | PTE_BLOCK | PTE_ACCESSED | PTE_NORMAL_NC | PTE_UXN;
        }
        FwLevel1[FW_PI5_IO / GB] = (ULONG64)(ULONG_PTR)FwLevel2 | PTE_TABLE;
        for (Address = FW_PI5_IO; Address < FW_PI5_IO + 0x4000000; Address += MB2) {
            FwLevel2[(Address % GB) / MB2] = Address | PTE_BLOCK | PTE_ACCESSED |
                                              PTE_DEVICE | PTE_UXN | PTE_PXN;
        }
        FwMmuInitializeProcessor();
        return;
    }

    //
    // Memory in 1 GB blocks up to the gigabyte the devices begin in, that
    // gigabyte in 2 MB blocks, and memory again from 4 GB to 8 GB.
    //

    for (Index = 0; Index < 8; Index += 1) {
        if (Index == Split) {
            FwLevel1[Index] = (ULONG64)(ULONG_PTR)FwLevel2 | PTE_TABLE;
        } else if ((Index < Split) || (FwBcm2711 && (Index >= 4))) {
            FwLevel1[Index] = (Index * GB) | PTE_BLOCK | PTE_ACCESSED | PTE_NORMAL_NC | PTE_UXN;
        }
    }

    for (Index = 0; Index < 512; Index += 1) {
        Address = Split * GB + Index * MB2;
        if (Address < DeviceStart) {
            FwLevel2[Index] = Address | PTE_BLOCK | PTE_ACCESSED | PTE_NORMAL_NC | PTE_UXN;
        } else if (Address < DeviceEnd) {
            FwLevel2[Index] = Address | PTE_BLOCK | PTE_ACCESSED | PTE_DEVICE | PTE_UXN | PTE_PXN;
        }
    }

    if (FwBcm2711) {
        FwLevel1[24] = (24 * GB) | PTE_BLOCK | PTE_ACCESSED | PTE_DEVICE | PTE_UXN | PTE_PXN;
    }

    //
    // The second half: the entry of KSEG0_BASE in its top level leads to the
    // same table of 1 GB entries.
    //

    FwLevel0[(KSEG0_BASE >> 39) & 0xFF] = (ULONG64)(ULONG_PTR)FwLevel1 | PTE_TABLE;

    FwMmuInitializeProcessor();
}

VOID
FwMmuInitializeProcessor (
    VOID
    )

/*++

Routine Description:

    This routine turns on the MMU of the processor it runs on with the
    firmware's translation tables, which the boot processor built.

--*/

{
    __dsb(_ARM64_BARRIER_SY);
    _WriteStatusReg(ARM64_MAIR_EL1, FW_MAIR);
    _WriteStatusReg(ARM64_TCR_EL1, FW_TCR);
    _WriteStatusReg(ARM64_TTBR0_EL1, (ULONG64)(ULONG_PTR)FwLevel1);
    _WriteStatusReg(ARM64_TTBR1_EL1, (ULONG64)(ULONG_PTR)FwLevel0);
    __isb(_ARM64_BARRIER_SY);
    FwFlushTranslations();
    _WriteStatusReg(ARM64_SCTLR_EL1, _ReadStatusReg(ARM64_SCTLR_EL1) | SCTLR_M);
    __isb(_ARM64_BARRIER_SY);
}
