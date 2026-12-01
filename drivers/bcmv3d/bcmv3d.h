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
#define BCMV3D_NO_BRIDGE        8   // the bridge block of the core does not identify itself
#define BCMV3D_BRIDGE_SHUT      9   // a side of the bridge did not open
#define BCMV3D_NO_ANSWER        10  // all done, and the registers of the core still read as a held block

typedef struct _BCMV3D_INFO {
    ULONG Status;
    ULONG BoardRevision;
    ULONG PeripheralBase;
    ULONG ClockRate;            // the rate the clock of the core was set to, hertz
    ULONG HubIdent[4];          // V3D_HUB_IDENT0..3
    ULONG CoreIdent[3];         // V3D_CTL_IDENT0..2 of core 0
    ULONG Version;              // 42 for V3D 4.2: 10 * the technology version + the revision
    ULONG PmGrafx[2];           // PM_GRAFX as the firmware left it, and after the reset was released
    ULONG AsbId;                // the identification of the bridge block ("BRDG")
    ULONG AsbMaster[2];         // the master side of the bridge of the core, before and after
    ULONG AsbSlave[2];          // the slave side, before and after
    ULONG HubBefore;            // V3D_HUB_IDENT1 before anything was written
    ULONG BridgeOpened;         // bit 0 the master side opened, bit 1 the slave side
} BCMV3D_INFO, *PBCMV3D_INFO;

#endif // _BCMV3D_
