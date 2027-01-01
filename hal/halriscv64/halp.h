/*++

Module Name:

    halp.h

Abstract:

    The private definitions of the RISC-V HAL: a machine with UEFI firmware
    and ACPI tables, a PLIC interrupt controller, and the firmware's
    supervisor binary interface (SBI) for the timer, the interprocessor
    interrupts, the start of processors and the reset.

    What the sources of the ARM64 HAL that this one shares need is in that
    HAL's header (shared.h). Here is what is different, and the machines
    that are none of this HAL's.

--*/

#ifndef _HALPRV_
#define _HALPRV_

#include "..\halarm64\halp.h"

//
// The machines of the ARM64 HAL that it has code of its own for.
//

#define HalpRaspberryPi FALSE
#define HalpBcm2711 FALSE
#define HalpBcm2712 FALSE
#define HalpVmware FALSE
#define HalpVmwareTrace FALSE

//
// Physical memory, through the map of all of it that the loader makes. It is
// for memory: registers are mapped (HalpMapEarly).
//

#define HAL_MEMORY(PhysicalAddress) \
    ((PUCHAR)(MM_DIRECT_MAP_BASE + (ULONG64)(PhysicalAddress)))

//
// The processor's interrupt enables and pending interrupts (sie, sip).
//

#define HAL_SIE_SOFTWARE        0x002
#define HAL_SIE_TIMER           0x020
#define HAL_SIE_EXTERNAL        0x200

//
// The functions of the supervisor binary interface.
//

#define SBI_TIME                0x54494D45
#define SBI_TIME_SET_TIMER      0

#define SBI_IPI                 0x00735049
#define SBI_IPI_SEND            0

#define SBI_RFENCE              0x52464E43
#define SBI_RFENCE_FENCE_I      0

#define SBI_HSM                 0x0048534D
#define SBI_HSM_HART_START      0

#define SBI_SRST                0x53525354
#define SBI_SRST_RESET          0
#define SBI_SRST_SHUTDOWN       0
#define SBI_SRST_COLD_REBOOT    1

__forceinline
LONG64
HalpSbiCall (
    IN ULONG64 Extension,
    IN ULONG64 Function,
    IN ULONG64 Argument0,
    IN ULONG64 Argument1,
    IN ULONG64 Argument2
    )

//
// Calls the firmware and returns its status, zero for success.
//

{
    register ULONG64 a0 __asm__ ("a0") = Argument0;
    register ULONG64 a1 __asm__ ("a1") = Argument1;
    register ULONG64 a2 __asm__ ("a2") = Argument2;
    register ULONG64 a6 __asm__ ("a6") = Function;
    register ULONG64 a7 __asm__ ("a7") = Extension;

    __asm__ __volatile__ ("ecall"
                          : "+r" (a0), "+r" (a1)
                          : "r" (a2), "r" (a6), "r" (a7)
                          : "memory");

    return (LONG64)a0;
}

//
// The time all processors share, counted at HalpTimebase a second.
//

__forceinline
ULONG64
HalpReadTime (
    VOID
    )

{
    ULONG64 Time;

    __asm__ __volatile__ ("rdtime %0" : "=r" (Time));
    return Time;
}

//
// What the firmware's tables said (halacpi.c): the processors, each with the
// number the firmware has for it and its context of the PLIC.
//

typedef struct _HALP_HART {
    ULONG64 HartId;
    ULONG PlicContext;
} HALP_HART, *PHALP_HART;

extern HALP_HART HalpHarts[MAXIMUM_PROCESSORS];
extern ULONG HalpTimebase;
extern BOOLEAN HalpTimerCompare;
extern PHYSICAL_ADDRESS HalpPlicPhysical;
extern ULONG HalpPlicLength;
extern ULONG HalpPlicSources;

//
// The place in HalpHarts of a processor of the system that was started.
//

extern UCHAR HalpProcessorHart[MAXIMUM_PROCESSORS];

//
// Whether what a device writes to memory is seen by the processors, and
// theirs by it, without the caches being written back. It is so on every
// machine with ACPI tables that do not say otherwise.
//

extern BOOLEAN HalpDmaCoherent;

//
// The line of the caches the processor writes back by address (Zicbom), or
// zero if it cannot.
//

extern ULONG HalpCacheBlock;

//
// The first processor's first tick, and those of the others.
//

VOID
HalpClockTick (
    IN PKTRAP_FRAME TrapFrame
    );

//
// Where a processor comes that is started (halasm.s).
//

typedef struct _HALP_PROCESSOR_START {
    ULONG64 Satp;
    ULONG64 Continue;
    ULONG64 LoaderBlock;
    ULONG64 Entry;
} HALP_PROCESSOR_START, *PHALP_PROCESSOR_START;

VOID
HalpProcessorStart (
    VOID
    );

VOID
HalpProcessorStartMapped (
    VOID
    );

#endif // _HALPRV_
