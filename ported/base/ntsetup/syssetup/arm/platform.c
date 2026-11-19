/*++

Module Name:

    platform.c

Abstract:

    What GUI setup does for the machine it runs on, for ARM: nothing. As on
    IA-64 (ia64\platform.c) there is no boot.ini, no x86 system partition to
    find and no PCI HAL to choose: the machine boots from its ARC firmware,
    whose boot selections text setup has already written.

--*/

#include "setupp.h"
#pragma hdrstop

UINT
PlatformSpecificInit(
    VOID
    )
{
    return(NO_ERROR);
}
