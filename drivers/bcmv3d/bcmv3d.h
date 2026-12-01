/*++

    bcmv3d.h: the requests of bcmv3d.sys, for the driver and for the programs that open it
    (\\.\BcmV3d). GPL 2 with the driver.

--*/

#ifndef _BCMV3D_
#define _BCMV3D_

#define BCMV3D_DEVICE_NAME      L"\\Device\\BcmV3d"
#define BCMV3D_DOS_NAME         L"\\DosDevices\\BcmV3d"
#define BCMV3D_WIN32_NAME       "\\\\.\\BcmV3d"

//
// IOCTL_BCMV3D_GET_INFO: the core given power and its clock (the first time), and what it
// identifies itself as. Output: BCMV3D_INFO.
//

#define IOCTL_BCMV3D_GET_INFO   CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)

//
// Status of BCMV3D_INFO.
//

#define BCMV3D_READY            0   // the registers were read
#define BCMV3D_NO_BOARD         1   // the description of the board was not found (not a Pi, or no audio node)
#define BCMV3D_NO_MAILBOX       2   // the mailbox could not be opened
#define BCMV3D_POWER_REFUSED    3   // the VideoCore did not take the power domain request
#define BCMV3D_POWER_OFF        4   // it does not report the domain as on afterwards
#define BCMV3D_CLOCK_REFUSED    5   // it did not take the clock request
#define BCMV3D_NO_MAPPING       6   // the registers could not be mapped
#define BCMV3D_NOT_BCM2711      7   // the board has another core (VideoCore IV): not this driver's yet

typedef struct _BCMV3D_INFO {
    ULONG Status;
    ULONG BoardRevision;
    ULONG PeripheralBase;
    ULONG ClockRate;            // the rate the clock of the core was set to, hertz
    ULONG HubIdent[4];          // V3D_HUB_IDENT0..3
    ULONG CoreIdent[3];         // V3D_CTL_IDENT0..2 of core 0
    ULONG Version;              // 42 for V3D 4.2: 10 * the technology version + the revision
} BCMV3D_INFO, *PBCMV3D_INFO;

#endif // _BCMV3D_
