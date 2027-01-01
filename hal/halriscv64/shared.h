/*++

Module Name:

    shared.h

Abstract:

    Lets a source of the ARM64 HAL be compiled for RISC-V. A part of that HAL
    is about the firmware's tables, the PCI bus, Plug and Play and DMA, and
    not about the processor; it is not kept twice.

    Such a source includes the "halp.h" beside it, which has been read here
    already. It names the loader block of its own processor, whose fields for
    the display are the same in the one of this.

--*/

#include "halp.h"

#define PARM64_LOADER_BLOCK PRISCV64_LOADER_BLOCK
#define Arm64 RiscV64
