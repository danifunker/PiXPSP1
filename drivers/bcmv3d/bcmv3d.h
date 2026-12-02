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
    ULONG Mismatches;           // pixels of the 64 that differ
    ULONG Changed;              // pixels of the texture that were written at all
    ULONG Source[4];
    ULONG Target[4];
} BCMV3D_TEST, *PBCMV3D_TEST;

//
// The requests of Mesa's v3d driver (include/drm-uapi/v3d_drm.h, the structures as they
// are there): function 0x810 and the number of the request in DRM, 0x81F for the closing
// of a buffer (DRM_IOCTL_GEM_CLOSE). MMAP_BO gives the address of the buffer in the
// calling process in "offset", where Linux gives an offset for mmap.
//

#define BCMV3D_REQUEST(Number)      CTL_CODE(FILE_DEVICE_UNKNOWN, 0x810 + (Number), METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_BCMV3D_SUBMIT_CL      BCMV3D_REQUEST(0x00)
#define IOCTL_BCMV3D_WAIT_BO        BCMV3D_REQUEST(0x01)
#define IOCTL_BCMV3D_CREATE_BO      BCMV3D_REQUEST(0x02)
#define IOCTL_BCMV3D_MMAP_BO        BCMV3D_REQUEST(0x03)
#define IOCTL_BCMV3D_GET_PARAM      BCMV3D_REQUEST(0x04)
#define IOCTL_BCMV3D_GET_BO_OFFSET  BCMV3D_REQUEST(0x05)
#define IOCTL_BCMV3D_SUBMIT_TFU     BCMV3D_REQUEST(0x06)
#define IOCTL_BCMV3D_GEM_CLOSE      BCMV3D_REQUEST(0x0F)
#define IOCTL_BCMV3D_GET_STATS      CTL_CODE(FILE_DEVICE_UNKNOWN, 0x802, METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct _BCMV3D_CREATE_BO { ULONG size; ULONG flags; ULONG handle; ULONG offset; } BCMV3D_CREATE_BO, *PBCMV3D_CREATE_BO;
typedef struct _BCMV3D_MMAP_BO { ULONG handle; ULONG flags; ULONGLONG offset; } BCMV3D_MMAP_BO, *PBCMV3D_MMAP_BO;
typedef struct _BCMV3D_GET_PARAM { ULONG param; ULONG pad; ULONGLONG value; } BCMV3D_GET_PARAM, *PBCMV3D_GET_PARAM;
typedef struct _BCMV3D_GET_BO_OFFSET { ULONG handle; ULONG offset; } BCMV3D_GET_BO_OFFSET, *PBCMV3D_GET_BO_OFFSET;
typedef struct _BCMV3D_GEM_CLOSE { ULONG handle; ULONG pad; } BCMV3D_GEM_CLOSE, *PBCMV3D_GEM_CLOSE;
typedef struct _BCMV3D_WAIT_BO { ULONG handle; ULONG pad; ULONGLONG timeout_ns; } BCMV3D_WAIT_BO, *PBCMV3D_WAIT_BO;
typedef struct _BCMV3D_SUBMIT_TFU {
    ULONG icfg; ULONG iia; ULONG iis; ULONG ica; ULONG iua; ULONG ioa; ULONG ios; ULONG coef[4];
    ULONG bo_handles[4];        // the first is the one written, the others are read; 0 for none
    ULONG in_sync; ULONG out_sync; ULONG flags;
    ULONGLONG extensions;       // (at offset 72: no padding before it, the structure is 88 bytes as Mesa's)
    ULONG ioc; ULONG pad2;      // of the core of the Pi 5
} BCMV3D_SUBMIT_TFU, *PBCMV3D_SUBMIT_TFU;

typedef struct _BCMV3D_SUBMIT_CL {
    ULONG bcl_start; ULONG bcl_end;     // the binning list, addresses of the core; equal for none
    ULONG rcl_start; ULONG rcl_end;     // the rendering list
    ULONG in_sync_bcl; ULONG in_sync_rcl; ULONG out_sync;
    ULONG qma; ULONG qms;               // the tile allocation memory of the binner, address and size
    ULONG qts;                          // the tile state data array
    ULONGLONG bo_handles;               // the address, in the caller, of the handles of the buffers the job uses
    ULONG bo_handle_count;
    ULONG flags; ULONG perfmon_id; ULONG pad;
    ULONGLONG extensions;
} BCMV3D_SUBMIT_CL, *PBCMV3D_SUBMIT_CL;

typedef struct _BCMV3D_STATS {
    ULONG InterruptConnected;   // 1 when the interrupt of the core was connected
    ULONG Interrupts;           // interrupts taken from the hub
    ULONG Buffers;              // buffers there are now
    ULONG BuffersMade;          // buffers ever made
    ULONG TfuJobs;              // jobs given to the texture formatting unit
    ULONG TfuByInterrupt;       // of them, ended by the interrupt
    ULONG TfuByPolling;         // of them, ended by a look at the unit
    ULONG LastStatus;           // the interrupt status of the hub at the end of the last job
    ULONG CoreInterrupts;       // interrupts taken from core 0
    ULONG ClJobs;               // frames submitted (SUBMIT_CL)
    ULONG BinJobs;              // binning lists run
    ULONG RenderJobs;           // rendering lists run
    ULONG Overflows;            // times the binner was given more memory
    ULONG Resets;               // times the core was reset after a list that hung
    ULONG LastCoreStatus;       // V3D_CTL_INT_STS seen in the last frame: binning, and rendering << 16
    ULONG LastStage;            // 0 the last frame ended; 1 its binning hung, 2 its rendering
    ULONG HungCs[2];            // of the last frame that hung: V3D_CLE_CT0CS, CT1CS
    ULONG HungCa[2];            // V3D_CLE_CT0CA, CT1CA
    ULONG HungErrStat;          // V3D_ERR_STAT
    ULONG MmuErrors;            // errors of the memory management unit during frames
    ULONG MmuStatus;            // V3D_MMU_CTL at the last of them
    ULONG MmuVioAddr;           // V3D_MMU_VIO_ADDR at the last of them
    ULONG SyncedPages;          // pages taken out of the data caches around jobs, in all
} BCMV3D_STATS, *PBCMV3D_STATS;

#endif // _BCMV3D_
