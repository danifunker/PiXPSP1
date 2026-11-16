/*++

Module Name:

    bldrarm.h

Abstract:

    The ARM parts of the boot loader (the analog of bldrx86.h and bldria64.h):
    where the loader puts what it allocates in physical memory. The loader
    reaches all of memory through KSEG0, so each range is the memory the
    loader may use (BlUsableBase to BlUsableLimit), as IA64's disk cache and
    XIP ranges are.

--*/

#ifndef _BLDRARM_
#define _BLDRARM_

#define BL_KERNEL_RANGE_LOW       BlUsableBase
#define BL_KERNEL_RANGE_HIGH      BlUsableLimit
#define BL_DRIVER_RANGE_LOW       BlUsableBase
#define BL_DRIVER_RANGE_HIGH      BlUsableLimit
#define BL_DECOMPRESS_RANGE_LOW   BlUsableBase
#define BL_DECOMPRESS_RANGE_HIGH  BlUsableLimit
#define BL_DISK_CACHE_RANGE_LOW   BlUsableBase
#define BL_DISK_CACHE_RANGE_HIGH  BlUsableLimit
#define BL_XIPROM_RANGE_LOW       BlUsableBase
#define BL_XIPROM_RANGE_HIGH      BlUsableLimit

#endif // _BLDRARM_
