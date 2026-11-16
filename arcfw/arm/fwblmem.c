/*++

Module Name:

    fwblmem.c

Abstract:

    The loader's memory descriptor routines and its close, as the firmware has
    them. XP's FAT
    file system (fatboot) reads through the loader's disk cache (blcache), which
    takes its buffers from the loader's memory descriptors when the loader
    starts it. The firmware has no loader memory list and never starts the
    cache, so fatboot reads the disk directly; these routines are what the cache
    would call, and report no memory. (BlAllocateDescriptor is
    BlAllocateAlignedDescriptor, bldr.h.)

--*/

#include "fwp.h"

//
// The memory the loader may use: none in the firmware.
//

ULONG BlUsableBase = 0;
ULONG BlUsableLimit = 0;

ARC_STATUS
BlAllocateAlignedDescriptor (
    IN TYPE_OF_MEMORY MemoryType,
    IN ULONG BasePage,
    IN ULONG PageCount,
    IN ULONG Alignment,
    OUT PULONG ActualBase
    )
{
    return ENOMEM;
}

ARC_STATUS
BlFreeDescriptor (
    IN ULONG BasePage
    )
{
    return ESUCCESS;
}

//
// The loader's close (bldr.h: ArcClose is ArcCacheClose), which also forgets
// the file system its device-to-file-system cache (blio.c) holds for the
// device. The firmware has no such cache: the close alone.
//

ARC_STATUS
ArcCacheClose (
    IN ULONG DeviceId
    )
{
    return FwClose(DeviceId);
}
