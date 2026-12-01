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

//
// The first work asked of the core: the memory management unit set up and a small picture
// made a texture by the texture formatting unit.
//

#define IOCTL_BCMV3D_SELF_TEST  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)

#define BCMV3D_TEST_PASSED      0   // the texture is the picture
#define BCMV3D_TEST_NO_CORE     1   // the core does not answer (BCMV3D_INFO says why)
#define BCMV3D_TEST_NO_MEMORY   2   // no contiguous memory for the page table or the pictures
#define BCMV3D_TEST_MMU_STUCK   3   // the memory management unit did not finish its flush
#define BCMV3D_TEST_NO_END      4   // the unit never reported the job done
#define BCMV3D_TEST_WRONG       5   // done, and the texture is not the picture

typedef struct _BCMV3D_TEST {
    ULONG Status;
    ULONG PageTablePhysical;
    ULONG MmuCtl;               // V3D_MMU_CTL after the job (its error bits)
    ULONG MmuVioAddr;           // V3D_MMU_VIO_ADDR
    ULONG TfuCs[2];             // V3D_TFU_CS before and after
    ULONG IntSts;               // V3D_HUB_INT_STS when the wait ended
    ULONG Microseconds;         // how long the job was waited for
    ULONG Mismatches;           // pixels of the 256 that differ
    ULONG Changed;              // pixels of the texture that were written at all
    ULONG Source[4];
    ULONG Target[4];
} BCMV3D_TEST, *PBCMV3D_TEST;

#endif // _BCMV3D_
