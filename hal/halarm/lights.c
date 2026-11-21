/*++

Module Name:

    lights.c

Abstract:

    The status lights of the HAL of the Raspberry Pi: with the load option
    LIGHTS (debug_lights=1 of config.txt, which the firmware turns into it)
    the clock interrupt of each processor draws a cell in the top right
    corner of the frame buffer, whatever owns the display, so that a system
    that hangs with a picture on the screen says what it was doing:

        one cell for each processor, which changes brightness about twice a
        second while the clock of the processor ticks, and whose colour is
        what the clock interrupted: blue the idle thread, green user mode,
        yellow kernel mode below DISPATCH_LEVEL, red DISPATCH_LEVEL or above
        (a DPC, a spin lock);

        one cell for the devices, white while interrupts of devices arrive
        and
        dark when none came since the cell was drawn last (the SD card,
        the network of a Pi 4; not the USB host, which a thread polls).

    A cell that no longer changes is a processor whose clock stopped
    (interrupts off, or the processor gone). A processor that stays at
    DISPATCH_LEVEL or above for some ten seconds, the idle thread aside, is
    a hang the system cannot leave, and so is a thread found in kernel mode
    at every tick of the better part of a minute: the HAL then bug checks
    with THREAD_STUCK_IN_DEVICE_DRIVER: the address it was interrupted at,
    its link register, zero (the bug check takes the third parameter of
    this code for the name of a driver) and the processor and IRQL (with
    0x100 for the second case), which the stop screen shows. The cell of the devices
    counts interrupts: the USB host of the Pi is polled by a thread and
    has none.

    Nothing of this is done without the option.

Environment:

    Kernel mode, the clock interrupt.

--*/

#include "halp.h"

extern PULONG HalpFrameBuffer;
extern ULONG HalpFramePitch;
extern ULONG HalpFrameHeight;

BOOLEAN HalpStatusLights = FALSE;
BOOLEAN HalpStatusStops = FALSE;
ULONG HalpDeviceInterrupts = 0;

#define LIGHT_PROCESSORS 4
#define LIGHT_SIZE 12
#define LIGHT_STEP 16
#define LIGHT_TICKS 32
#define STUCK_TICKS 1000
#define KERNEL_TICKS 4000

static ULONG HalpLightTicks[LIGHT_PROCESSORS];
static ULONG HalpLightBusy[LIGHT_PROCESSORS];
static ULONG HalpLightKernel[LIGHT_PROCESSORS];
static PVOID HalpLightThread[LIGHT_PROCESSORS];
static ULONG HalpLightPhase[LIGHT_PROCESSORS];
static ULONG HalpLightDevices;
static BOOLEAN HalpLightStuck = FALSE;

//
// (the stops only with LIGHTS=STOP, debug_lights=2: a driver that polls its
// device from a thread at the level of its interrupt, the wireless one of
// the Pi, is found there at every tick while it works, and is not hung)
//


static
VOID
HalpDrawLight (
    IN ULONG Cell,
    IN ULONG Colour
    )
{
    PULONG Line;
    ULONG X;
    ULONG Y;

    if (HalpFrameBuffer == NULL ||
        HalpFramePitch < (LIGHT_PROCESSORS + 2) * LIGHT_STEP ||
        HalpFrameHeight < LIGHT_STEP) {

        return;
    }

    Line = HalpFrameBuffer + 2 * HalpFramePitch +
           HalpFramePitch - (LIGHT_PROCESSORS + 1 - Cell) * LIGHT_STEP - 4;

    for (Y = 0; Y < LIGHT_SIZE; Y += 1) {
        for (X = 0; X < LIGHT_SIZE; X += 1) {
            Line[X] = Colour;
        }

        Line += HalpFramePitch;
    }
}

VOID
HalpStatusLightTick (
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    This function is called by the clock interrupt of each processor.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame of the interrupt.

Return Value:

    None.

--*/

{
    PKPRCB Prcb;
    ULONG Number;
    ULONG Irql;
    ULONG Colour;
    BOOLEAN Idle;

    if (HalpStatusLights == FALSE) {
        return;
    }

    Prcb = PCR->Prcb;
    Number = Prcb->Number;
    if (Number >= LIGHT_PROCESSORS) {
        return;
    }

    Irql = TrapFrame->OldIrql;
    Idle = (BOOLEAN)(Prcb->CurrentThread == Prcb->IdleThread);

    //
    // A processor held at DISPATCH_LEVEL or above. The idle thread runs at
    // DISPATCH_LEVEL and is not counted (nor a DPC it retires).
    //

    if (Irql >= DISPATCH_LEVEL && Idle == FALSE) {
        HalpLightBusy[Number] += 1;
        if (HalpStatusStops && HalpLightBusy[Number] > STUCK_TICKS && HalpLightStuck == FALSE) {
            HalpLightStuck = TRUE;
            HalpDrawLight(Number, 0x00FF0000);
            KeBugCheckEx(THREAD_STUCK_IN_DEVICE_DRIVER,
                         TrapFrame->Pc,
                         TrapFrame->Lr,
                         0,
                         (Number << 16) | Irql);
        }

    } else {
        HalpLightBusy[Number] = 0;
    }

    //
    // A thread that the clock finds in kernel mode at every tick for the
    // better part of a minute, and no other thread on the processor: a loop
    // in the kernel that does not end (a driver that polls for what does
    // not come).
    //

    if (Idle == FALSE &&
        (TrapFrame->Cpsr & 0x1F) != 0x10 &&
        HalpLightThread[Number] == (PVOID)Prcb->CurrentThread) {

        HalpLightKernel[Number] += 1;
        if (HalpStatusStops && HalpLightKernel[Number] > KERNEL_TICKS && HalpLightStuck == FALSE) {
            HalpLightStuck = TRUE;
            KeBugCheckEx(THREAD_STUCK_IN_DEVICE_DRIVER,
                         TrapFrame->Pc,
                         TrapFrame->Lr,
                         0,
                         (Number << 16) | 0x100 | Irql);
        }

    } else {
        HalpLightKernel[Number] = 0;
        HalpLightThread[Number] = (PVOID)Prcb->CurrentThread;
    }

    HalpLightTicks[Number] += 1;
    if (HalpLightTicks[Number] < LIGHT_TICKS) {
        return;
    }

    HalpLightTicks[Number] = 0;
    HalpLightPhase[Number] ^= 1;
    if (Irql >= DISPATCH_LEVEL && Idle == FALSE) {
        Colour = HalpLightPhase[Number] ? 0x00FF2020 : 0x00901010;

    } else if (Idle != FALSE) {
        Colour = HalpLightPhase[Number] ? 0x004060FF : 0x00203090;

    } else if ((TrapFrame->Cpsr & 0x1F) == 0x10) {
        Colour = HalpLightPhase[Number] ? 0x0020FF20 : 0x00109010;

    } else {
        Colour = HalpLightPhase[Number] ? 0x00FFFF20 : 0x00909010;
    }

    HalpDrawLight(Number, Colour);

    //
    // The devices, by processor 0.
    //

    if (Number == 0) {
        Colour = HalpDeviceInterrupts != HalpLightDevices ? 0x00FFFFFF : 0x00303030;
        HalpLightDevices = HalpDeviceInterrupts;
        HalpDrawLight(LIGHT_PROCESSORS, Colour);
    }
}
