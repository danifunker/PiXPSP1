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

#include "bldr.h"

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


//
// The console of the loader on the ARC firmware: its display escapes (as IA64's
// bldria64.h writes them), the keys of the PC's BIOS the loader compares
// (BlGetKey turns the ARC console's key sequences into them), the cursor, the
// reboot and a counter of the BIOS's ticks (18.2 a second), from boot\lib\arm\
// armcons.c.
//

#define ARC_DISPLAY_CLEAR_ESCAPE "\033[2J"
#define ARC_DISPLAY_CLEAR()  { \
     ULONG LocalCount; \
     ArcWrite(BlConsoleOutDeviceId, ARC_DISPLAY_CLEAR_ESCAPE, \
              sizeof(ARC_DISPLAY_CLEAR_ESCAPE) - 1, &LocalCount); \
     }

#define ARC_DISPLAY_CLEAR_TO_EOD() { \
     ULONG LocalCount; \
     ArcWrite(BlConsoleOutDeviceId, "\033[0J", sizeof("\033[0J") - 1, &LocalCount); \
}

#define ARC_DISPLAY_CLEAR_TO_EOL() { \
     ULONG LocalCount; \
     ArcWrite(BlConsoleOutDeviceId, "\033[0K", sizeof("\033[0K") - 1, &LocalCount); \
}

#define ARC_DISPLAY_ATTRIBUTES_OFF() { \
     ULONG LocalCount; \
     ArcWrite(BlConsoleOutDeviceId, "\033[0m", sizeof("\033[0m") - 1, &LocalCount); \
}

#define ARC_DISPLAY_INVERSE_VIDEO() { \
     ULONG LocalCount; \
     ArcWrite(BlConsoleOutDeviceId, "\033[7m", sizeof("\033[7m") - 1, &LocalCount); \
}

#define ARC_DISPLAY_SET_COLOR(c) { \
     ULONG LocalCount; \
     UCHAR LocalBuffer[40]; \
     sprintf(LocalBuffer, "\033[%sm", c); \
     ArcWrite(BlConsoleOutDeviceId, LocalBuffer, strlen(LocalBuffer), &LocalCount); \
}

#define ARC_DISPLAY_POSITION_CURSOR(x, y) { \
     ULONG LocalCount; \
     UCHAR LocalBuffer[40]; \
     sprintf(LocalBuffer, "\033[%d;%dH", y + 1, x + 1); \
     ArcWrite(BlConsoleOutDeviceId, LocalBuffer, strlen(LocalBuffer), &LocalCount); \
}

#define DOWN_ARROW  0x5000
#define UP_ARROW    0x4800
#define HOME_KEY    0x4700
#define END_KEY     0x4F00
#define LEFT_KEY    0x4B00
#define RIGHT_KEY   0x4D00
#define INS_KEY     0x5200
#define DEL_KEY     0x5300
#define BKSP_KEY    0x0E08
#define TAB_KEY     0x0009
#define BACKTAB_KEY 0x0F00
#define F1_KEY      0x3B00
#define F2_KEY      0x3C00
#define F3_KEY      0x3D00
#define F5_KEY      0x3F00
#define F6_KEY      0x4000
#define F7_KEY      0x4100
#define F8_KEY      0x4200
#define F10_KEY     0x4400
#define ENTER_KEY   0x000D
#define ESCAPE_KEY  0x011B

ULONG
BlGetKey(
    VOID
    );

VOID
TextGetCursorPosition(
    OUT PULONG X,
    OUT PULONG Y
    );

VOID
TextClearDisplay(
    VOID
    );

VOID
BlArmHardwareCursor(
    IN ULONG X,
    IN ULONG Y
    );

ULONG
BlArmGetCounter(
    VOID
    );

//
// No headless terminal (bldr.h: BlIsTerminalConnected is FALSE); the setup loader's display
// (setup\arcdisp.c) reads the flag itself.
//

#define BlTerminalConnected     FALSE

#define HW_CURSOR(x, y)         BlArmHardwareCursor(x, y)
#define REBOOT_PROCESSOR()      ArcReboot()
#define GET_COUNTER()           BlArmGetCounter()

#endif // _BLDRARM_
