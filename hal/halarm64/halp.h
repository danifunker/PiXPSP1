/*++

Module Name:

    halp.h

Abstract:

    The private definitions of the ARM64 HAL: a machine with UEFI firmware
    and ACPI tables, a GIC interrupt controller of version 2 and the
    processors' generic timer (QEMU's virt machine first; a Raspberry Pi 4
    under its UEFI firmware has the same parts).

    This is the first cut of the HAL (ARM64.md): what the kernel needs to
    initialize and to take interrupts. What the 32-bit port's HAL
    (hals\halarm) has beyond that - bus handlers, PCI, DMA, the display,
    the real time clock, environment variables, the other processors - is
    not here yet (GAPS.md).

--*/

#ifndef _HALP_
#define _HALP_

#include "nthal.h"
#include "arc.h"
#include "hal.h"

//
// The HAL is one for the uniprocessor and the multiprocessor kernel: its
// spin locks are taken by the functions both kernels export (in the
// uniprocessor kernel they do nothing).
//

#undef KiAcquireSpinLock
#undef KiReleaseSpinLock
#define KiAcquireSpinLock(SpinLock) KeAcquireSpinLockAtDpcLevel(SpinLock)
#define KiReleaseSpinLock(SpinLock) KeReleaseSpinLockFromDpcLevel(SpinLock)

//
// Device registers.
//

#define HAL_REG(a)              (*(volatile ULONG *)(ULONG_PTR)(a))
#define HAL_REG8(a)             (*(volatile UCHAR *)(ULONG_PTR)(a))

//
// The GIC, version 2: the distributor and the processor's interface, each
// where the HAL mapped it.
//

extern PUCHAR HalpGicDistributor;
extern PUCHAR HalpGicInterface;

#define HAL_GICD_CTLR           (HalpGicDistributor + 0x000)
#define HAL_GICD_TYPER          (HalpGicDistributor + 0x004)

//
// The registers of a processor's own interrupts (those below 32): of a GIC
// of version 2 each processor sees its own in the distributor; a GIC of
// version 3 has them in the processor's redistributor, in a frame laid out
// as the distributor is. HalpGicPrivate has the base of either, for each
// processor.
//

extern PUCHAR HalpGicPrivate[MAXIMUM_PROCESSORS];

#define HAL_GIC_BANK(Private)   ((Private) ? HalpGicPrivate[PCR->Number] : HalpGicDistributor)
#define HAL_GICD_IGROUPR(n)     (HAL_GIC_BANK((n) == 0) + 0x080 + 4 * (n))
#define HAL_GICD_ISENABLER(n)   (HAL_GIC_BANK((n) == 0) + 0x100 + 4 * (n))
#define HAL_GICD_ISPENDR0       (HalpGicDistributor + 0x200)
#define HAL_GICD_ISACTIVER0     (HalpGicDistributor + 0x300)
#define HAL_GICC_HPPIR          (HalpGicInterface + 0x18)
#define HAL_GICD_ICENABLER(n)   (HAL_GIC_BANK((n) == 0) + 0x180 + 4 * (n))
#define HAL_GICD_IPRIORITYR(i)  (HAL_GIC_BANK((i) < 32) + 0x400 + (i))
#define HAL_GICD_ITARGETSR(i)   (HalpGicDistributor + 0x800 + (i))
#define HAL_GICD_ICFGR(n)       (HAL_GIC_BANK((n) < 2) + 0xC00 + 4 * (n))
#define HAL_GICD_SGIR           (HalpGicDistributor + 0xF00)
#define HAL_GICD_IROUTER(i)     (HalpGicDistributor + 0x6000 + 8 * (i))

//
// A GIC of version 3: the redistributor of a processor (two frames of 64
// KB, the second with its own interrupts), and the interface, which is
// system registers.
//

#define HAL_GICR_FRAME          0x10000
#define HAL_GICR_WAKER          0x14
#define HAL_GICR_TYPER          0x08

#define HAL_ICC_PMR_EL1         ARM64_SYSREG(3, 0, 4, 6, 0)
#define HAL_ICC_SGI1R_EL1       ARM64_SYSREG(3, 0, 12, 11, 5)
#define HAL_ICC_IAR1_EL1        ARM64_SYSREG(3, 0, 12, 12, 0)
#define HAL_ICC_EOIR1_EL1       ARM64_SYSREG(3, 0, 12, 12, 1)
#define HAL_ICC_BPR1_EL1        ARM64_SYSREG(3, 0, 12, 12, 3)
#define HAL_ICC_SRE_EL1         ARM64_SYSREG(3, 0, 12, 12, 5)
#define HAL_ICC_IGRPEN1_EL1     ARM64_SYSREG(3, 0, 12, 12, 7)
#define HAL_GIC_MPIDR_EL1       ARM64_SYSREG(3, 0, 0, 0, 5)

extern PHYSICAL_ADDRESS HalpGicRedistributorPhysical;
extern ULONG HalpGicRedistributorLength;

#define HAL_GICC_CTLR           (HalpGicInterface + 0x00)
#define HAL_GICC_PMR            (HalpGicInterface + 0x04)
#define HAL_GICC_BPR            (HalpGicInterface + 0x08)
#define HAL_GICC_IAR            (HalpGicInterface + 0x0C)
#define HAL_GICC_EOIR           (HalpGicInterface + 0x10)

#define HAL_GIC_SPURIOUS        1020
#define HAL_GIC_FIRST_SPI       32

//
// System vectors are DEVICE_VECTORS + a slot from 0 to 223. Most slots
// are the GIC ID. The BCM2712 SD controller is translated below.
//

#define HAL_MAXIMUM_GIC_VECTOR  223
#define HAL_VECTOR_BANKS        7
#define HAL_VECTOR_BIT(v)       ((v) & 31)

//
// The interrupt levels of the devices, and the second-level dispatch slots
// of the device vectors in the PCR's interrupt routine table, above the
// vectors indexed by IRQL.
//

#define DEVICE_LEVEL            3       // device interrupt level
#define CLOCK_LEVEL             6       // interval clock level
#define CLOCK2_LEVEL            CLOCK_LEVEL

#define DEVICE_VECTORS          16

//
// A BCM2837 (Raspberry Pi 3 and Zero 2 W) has no GIC (halbcm.c): the
// vectors are DEVICE_VECTORS + the source of its controller, 0-63, and two
// of each processor itself above them.
//

#define HAL_BCM_SOURCES         64
#define HAL_BCM_IPI_VECTOR      64
#define HAL_BCM_CLOCK_VECTOR    65

extern BOOLEAN HalpBcmInterrupts;

BOOLEAN
HalpBcmInitializeInterrupts (
    VOID
    );

VOID
HalpBcmInitializeProcessorInterrupts (
    VOID
    );

VOID
HalpBcmRequestIpi (
    IN ULONG Mask
    );

VOID
HalpBcmDisableSystemInterrupt (
    IN ULONG Irq
    );

BOOLEAN
HalpBcmEnableSystemInterrupt (
    IN ULONG Irq,
    IN KIRQL Irql
    );

//
// An interrupt routine is called with its own address, which locates the
// interrupt object of a connected vector, and the trap frame of the
// interrupt (ke\arm64\trap.asm, KiInterruptException).
//

typedef VOID (*PHALP_INTERRUPT_ROUTINE)(PVOID Routine, PKTRAP_FRAME TrapFrame);

//
// The system registers of the generic timer, for _ReadStatusReg and
// _WriteStatusReg.
//

#define HAL_CNTFRQ_EL0          ARM64_SYSREG(3, 3, 14, 0, 0)
#define HAL_CNTVCT_EL0          ARM64_SYSREG(3, 3, 14, 0, 2)
#define HAL_CNTV_TVAL_EL0       ARM64_SYSREG(3, 3, 14, 3, 0)
#define HAL_CNTV_CTL_EL0        ARM64_SYSREG(3, 3, 14, 3, 1)
#define HAL_CNTV_CVAL_EL0       ARM64_SYSREG(3, 3, 14, 3, 2)

//
// What the firmware's tables said (halacpi.c).
//

extern PHYSICAL_ADDRESS HalpGicDistributorPhysical;
extern PHYSICAL_ADDRESS HalpGicInterfacePhysical;
extern PHYSICAL_ADDRESS HalpUartPhysical;
extern ULONG HalpGicVersion;
extern ULONG HalpTimerVector;
extern BOOLEAN HalpTimerLatched;
extern BOOLEAN HalpPsciUseHvc;
extern CHAR HalpOemId[6];
extern PHYSICAL_ADDRESS HalpPciEcamPhysical;
extern ULONG HalpPciEcamFirstBus;
extern ULONG HalpPciEcamLastBus;

//
// PCI (halpci.c).
//

extern BOOLEAN HalpPciPresent;
extern ULONG HalpPciFirstBus;
extern ULONG HalpPciLastBus;

VOID
HalpInitializePci (
    VOID
    );

NTSTATUS
HalpPciAssignSlotResources (
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    OUT PCM_RESOURCE_LIST *AllocatedResources
    );

ULONG
HalpPciReadConfig (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    OUT PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    );

ULONG
HalpPciWriteConfig (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    );

//
// Define adapter object structure. (An adapter object is a DMA adapter of
// NT 5 first: IoGetDmaAdapter, armdma.c.)
//

typedef struct _ADAPTER_OBJECT {
    DMA_ADAPTER DmaHeader;
    CSHORT Type;
    CSHORT Size;
    ULONG MapRegistersPerChannel;
    PVOID MapRegisterBase;
    ULONG NumberOfMapRegisters;
    struct _WAIT_CONTEXT_BLOCK *CurrentWcb;
    KDEVICE_QUEUE ChannelWaitQueue;
    BOOLEAN MasterDevice;
    BOOLEAN ScatterGather;
    ULONG BusMemoryBase;
} ADAPTER_OBJECT;

extern const DMA_OPERATIONS HalpDmaOperations;

ULONG
HalGetInterruptVector (
    IN INTERFACE_TYPE InterfaceType,
    IN ULONG BusNumber,
    IN ULONG BusInterruptLevel,
    IN ULONG BusInterruptVector,
    OUT PKIRQL Irql,
    OUT PKAFFINITY Affinity
    );

NTSTATUS
HaliInitPnpDriver (
    VOID
    );

PDMA_ADAPTER
HaliGetDmaAdapter (
    IN PVOID PhysicalDeviceObject,
    IN PDEVICE_DESCRIPTION DeviceDescriptor,
    OUT PULONG NumberOfMapRegisters
    );

NTSTATUS
HaliGetInterruptTranslator (
    IN INTERFACE_TYPE ParentInterfaceType,
    IN ULONG ParentBusNumber,
    IN INTERFACE_TYPE BridgeInterfaceType,
    IN USHORT Size,
    IN USHORT Version,
    OUT PTRANSLATOR_INTERFACE Translator,
    OUT PULONG BridgeBusNumber
    );

extern PLOADER_PARAMETER_BLOCK HalpLoaderBlock;

LONGLONG
HalpPciMemoryOffset (
    VOID
    );

BOOLEAN
HalpPciRootResources (
    OUT PULONG IoLength,
    OUT PULONG MemoryBase,
    OUT PULONG MemoryLength
    );

BOOLEAN
HalpPciHasXhci (
    VOID
    );

VOID
HalpPciHighWindow (
    OUT PULONG64 Base,
    OUT PULONG64 Length
    );

extern PHYSICAL_ADDRESS HalpDsdtPhysical;

//
// The serial port of the debug output, mapped (halacpi.c), or NULL.
//

extern PUCHAR HalpUart;

extern KSPIN_LOCK HalpSystemInterruptLock;
extern ULONG HalpClockVector;

PVOID
HalpMapEarly (
    IN PHYSICAL_ADDRESS PhysicalAddress,
    IN ULONG NumberOfBytes,
    IN BOOLEAN Device
    );

PVOID
HalpMapFrameBuffer (
    IN ULONG64 PhysicalAddress,
    IN ULONG64 NumberOfBytes
    );

BOOLEAN
HalpInitializeDisplay0 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    );

BOOLEAN
HalpInitializeDisplay1 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    );

VOID
HalpInitializeFirmwareCalls (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    );

ULONG64
HalpCreateIdentityTable (
    VOID
    );

BOOLEAN
HalpIdentityMap (
    IN ULONG64 Table,
    IN ULONG64 Physical,
    IN ULONG64 Length,
    IN BOOLEAN Device
    );

VOID
HalpCleanIdentityTables (
    VOID
    );

VOID
HalpCleanDcacheRange (
    IN PVOID BaseAddress,
    IN ULONG Length
    );

VOID
HalFlushDcacheRange (
    IN PVOID BaseAddress,
    IN ULONG Length
    );

PVOID
HalpKdGetAcpiTablePhase0 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN ULONG Signature
    );

PVOID
HalpKdMapPhysicalMemory64 (
    IN PHYSICAL_ADDRESS PhysicalAddress,
    IN ULONG NumberPages
    );

BOOLEAN
HalpReadFirmwareTables (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    );

VOID
HalpSerialOutput (
    IN PCHAR String
    );

BOOLEAN
HalpInitializeInterrupts (
    VOID
    );

VOID
HalpInitializeProcessorInterrupts (
    VOID
    );

VOID
HalpIpiInterrupt (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    );

VOID
HalpStartProcessorClock (
    VOID
    );

//
// The processors the firmware's tables name (halacpi.c): how many, and the
// affinity each has in its own register (MPIDR), by which the firmware
// starts it.
//

//
// The Raspberry Pi 4 (halrpi.c): a machine without ACPI tables.
//

extern BOOLEAN HalpRaspberryPi;
extern BOOLEAN HalpBcm2711;
extern BOOLEAN HalpBcm2712;

//
// A VMware virtual machine, whose log takes what the HAL says (halvmw.c),
// and whether the HAL says how its start goes.
//

BOOLEAN
HalpPciLowWindow (
    IN ULONG Index,
    OUT PULONG Base,
    OUT PULONG Length
    );

BOOLEAN
HalpPciWithoutIo (
    VOID
    );

extern BOOLEAN HalpVmware;

//
// The heartbeat of the clock and where the processors are, in the log: on
// a VMware machine, and on one that only carries its name (QEMU's virt
// machine with that name, where these lines can be tried on the serial
// port).
//

extern BOOLEAN HalpVmwareTrace;

#define HAL_TRACE (HalpBcm2712 || HalpVmware)

VOID
HalpVmwareProbe (
    VOID
    );

VOID
HalpVmwareOutput (
    IN PCHAR String
    );

VOID
HalpVmwareDump (
    IN PCHAR Name,
    IN PUCHAR Data,
    IN ULONG Length
    );

VOID
HalpFanInitialize (
    VOID
    );

// The PCR only has slots for 0..223. On BCM2712 reserve the last
// slot for the fixed microSD interrupt. Hardware bitmaps still use 305.
#define HAL_PI5_SD_ID 305
#define HAL_PI5_SD_SLOT HAL_MAXIMUM_GIC_VECTOR
#define HAL_PI5_BANKS (HAL_PI5_SD_ID / 32 + 1)
//
// (and INTA of its PCI Express connector, interrupt 251 of the GIC, above
// the highest the HAL has a place for as well: the place below the SD
// host's. The firmware writes that place as the interrupt line of the
// device on the connector, arcfw\arm\pcie.c.)
//

//
// (Since 2026-12-25 the four pins of the link, A to D, interrupts 251 to
// 254, at the four places below the SD host's: a device behind a switch on
// the connector arrives at another pin than A.)
//

#define HAL_PI5_PCIE1_SLOT (HAL_MAXIMUM_GIC_VECTOR - 4)
#define HAL_PI5_PCIE1_ID 251

#define HalpGicId(Slot) ((HalpBcm2712 && (Slot) == HAL_PI5_SD_SLOT) ? HAL_PI5_SD_ID : \
                         (HalpBcm2712 && (Slot) >= HAL_PI5_PCIE1_SLOT && (Slot) < HAL_PI5_PCIE1_SLOT + 4) ? \
                             (HAL_PI5_PCIE1_ID + (Slot) - HAL_PI5_PCIE1_SLOT) : (Slot))
#define HalpGicSlot(Id) ((HalpBcm2712 && (Id) == HAL_PI5_SD_ID) ? HAL_PI5_SD_SLOT : \
                         (HalpBcm2712 && (Id) >= HAL_PI5_PCIE1_ID && (Id) < HAL_PI5_PCIE1_ID + 4) ? \
                             (HAL_PI5_PCIE1_SLOT + (Id) - HAL_PI5_PCIE1_ID) : (Id))

BOOLEAN
HalpReadBoard (
    VOID
    );

VOID
HalpRaspberryPiReset (
    IN BOOLEAN Halt
    );

BOOLEAN
HalpRaspberryPiStartProcessor (
    IN ULONG Number,
    IN ULONG64 Entry,
    IN ULONG64 Argument
    );

VOID
HalpRaspberryPiClockStart (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    );

BOOLEAN
HalpRaspberryPiQueryClock (
    OUT PTIME_FIELDS TimeFields
    );

BOOLEAN
HalpRaspberryPiSetClock (
    IN PTIME_FIELDS TimeFields
    );

extern ULONG HalpProcessorCount;
extern ULONG64 HalpProcessorMpidr[MAXIMUM_PROCESSORS];

VOID
HalpStartClock (
    VOID
    );

VOID
HalpClockInterrupt (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    );

ULONG64
HalpDisableInterrupts (
    VOID
    );

VOID
HalpRestoreInterrupts (
    IN ULONG64 Psr
    );

VOID
HalpWaitForInterrupt (
    VOID
    );

ULONG64
HalpPsciCall (
    IN ULONG64 Function,
    IN ULONG64 Argument1,
    IN ULONG64 Argument2,
    IN ULONG64 Argument3,
    IN BOOLEAN UseHvc
    );

#endif // _HALP_
