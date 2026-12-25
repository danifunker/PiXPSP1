//
// fwarm64.h: what the shared sources of the ARC firmware (arcfw\arm) need when
// they are compiled for ARM64 (included by fwp.h under _ARM64_).
//

#ifndef _FWARM64_
#define _FWARM64_

extern BOOLEAN FwBcm2712;
extern BOOLEAN FwRp1Ready;
extern ULONG_PTR FwDeviceTree;
extern ULONG FwPi5Frame;
VOID FwInitializePi5Display(VOID);
VOID FwPi5DisplaySize(PULONG Width, PULONG Height);
BOOLEAN FwPi5RetainedFrame(ULONG Width, ULONG Height, ULONG Pitch, ULONG Size);
#define FW_PI5_SD       0x1000FFF000ui64
#define FW_PI5_SD_IRQ   305
#define FW_PI5_PCIE     0x1000120000ui64
#define FW_PI5_RESET    0x1001504330ui64
#define FW_PI5_RP1      0x1F00000000ui64
BOOLEAN PcieInitializeRp1(VOID);
BOOLEAN PcieInitializeExternal(VOID);
extern BOOLEAN FwPcieExternalPresent;
extern ULONG FwPcieExternalClass;
BOOLEAN UsbHaltRp1(VOID);
VOID FwPi5Reset(VOID);

// BCM2712 SoC bus translated through the Model B device tree's ranges.
#define FW_PI5_IO       0x107C000000ui64
#define FW_PI5_MAILBOX  (FW_PI5_IO + 0x13880)
#define FW_PI5_UART10   (FW_PI5_IO + 0x1001000)

//
// The barriers and the processor's own registers by the names of the ARM64
// compiler.
//

#define _ARM_BARRIER_SY _ARM64_BARRIER_SY

#define FW_MPIDR_EL1    ARM64_SYSREG(3, 0, 0, 0, 5)

//
// The number of the processor the code runs on (the low affinity bits).
//

#define FwProcessorNumber()     ((ULONG)(_ReadStatusReg(FW_MPIDR_EL1) & 3))

#define FwReadMidr()            ((ULONG)_ReadStatusReg(ARM64_MIDR_EL1))
#define FwReadCtr()             ((ULONG)_ReadStatusReg(ARM64_CTR_EL0))
#define FwReadClidr()           ((ULONG)_ReadStatusReg(ARM64_CLIDR_EL1))
#define FwReadCcsidr()          ((ULONG)_ReadStatusReg(ARM64_CCSIDR_EL1))
#define FwSelectCache(Select)   _WriteStatusReg(ARM64_CSSELR_EL1, (Select))
#define FwDisableInterrupts()   _WriteStatusReg(ARM64_DAIF, 0x3C0)

#define FW_RESTART_STATE        ARM64_RESTART_STATE
#define FwRestartState(Block)   (&(Block)->u.Arm64)
#define FW_IMAGE_MACHINE        IMAGE_FILE_MACHINE_ARM64

//
// A program runs at its physical address, in the first half of the address
// space: the ARC interface passes addresses in 32 bits.
//

#define FW_KSEG0_BASE           0

//
// The addresses the GPU firmware's stub (and QEMU's) reads a secondary
// processor's entry from: a doubleword each, from 0xD8.
//

#define FW_SPIN_TABLE(n) (*(volatile ULONG64 *)(ULONG_PTR)(0xD8 + 8 * (n)))

VOID
FwFlushTranslations (
    VOID
    );

VOID
FwFlushCaches (
    VOID
    );

//
// The EFI face of the firmware (fwefi.c): loads and runs a program if it is
// an EFI program.
//

BOOLEAN
FwEfiExecute (
    IN PCHAR Path,
    OUT ARC_STATUS *Result
    );

#endif // _FWARM64_
