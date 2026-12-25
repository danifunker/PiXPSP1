/* PiXP: included before every source file of ReactOS DiskPart and of its console library
   (COMPILER_WARNINGS of sources.in). The sources name ReactOS's headers of the native interface (ndk\...),
   which build/make-diskpart.sh puts here as empty files: XP's own headers give those declarations, and
   have to come before the Windows ones. What XP's headers lack is added below. */
#ifndef PIXPDP_H
#define PIXPDP_H
#ifndef RC_INVOKED
#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <ntddstor.h>   /* in full: the part of it in winioctl.h has no property query */
#include <windows.h>
#include <limits.h>

/* Annotations of newer headers. */
#ifndef _In_
#define _In_
#define _In_opt_
#define _In_z_
#define _In_opt_z_
#define _Out_
#define _Out_opt_
#define _Inout_
#define _Inout_opt_
#endif

/* Type names XP's winnt.h does not have (the program is built for Unicode). */
typedef CONST WCHAR *PCTCH, *LPCTCH;

#ifndef ARRAYSIZE
#define ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif
#define RtlGetProcessHeap() (NtCurrentPeb()->ProcessHeap)
/* (advapi32 exports the random number generator under this name alone) */
BOOLEAN NTAPI SystemFunction036(PVOID RandomBuffer, ULONG RandomBufferLength);
#define RtlGenRandom SystemFunction036
/* (the C run-time of XP has the swprintf that takes no length under the name swprintf) */
#include <stdio.h>
#include <wchar.h>
#define _swprintf swprintf

/* Memory of the process heap comes aligned to PIXPDP_ALIGN (pixpdp.c). The program reads and writes the
   sectors of a disk into memory of the heap, through a handle of the disk itself. Such a transfer has to
   start at an address the device accepts: on x86 any, on the ARM ports a multiple of the line of the data
   cache (the HAL's HalGetDmaAlignmentRequirement, 64 on the Pi, which every device object starts with), and
   the read of the first sector failed with STATUS_INVALID_PARAMETER for every disk (ARCH-CASES.md). */
#define PIXPDP_ALIGN 256
PVOID NTAPI PixpDpAllocateHeap(PVOID Heap, ULONG Flags, SIZE_T Size);
PVOID NTAPI PixpDpReAllocateHeap(PVOID Heap, ULONG Flags, PVOID Block, SIZE_T Size);
BOOLEAN NTAPI PixpDpFreeHeap(PVOID Heap, ULONG Flags, PVOID Block);
#ifndef PIXPDP_NO_NAMES
#define RtlAllocateHeap   PixpDpAllocateHeap
#define RtlReAllocateHeap PixpDpReAllocateHeap
#define RtlFreeHeap       PixpDpFreeHeap
#endif

/* "format": the program asks ReactOS's registry which DLL formats a file system (SOFTWARE\ReactOS\ReactOS\
   CurrentVersion\IFS: FAT = ufat.dll, ...) and calls that DLL's Format with arguments of ReactOS's own.
   XP's ufat.dll and untfs.dll have a Format of the same name that takes other arguments (objects of ulib).
   So the lookup is answered here, in pixpdp.c: that one key "exists", every file system name has a value, the
   library it names is this program, and its "Format" formats through XP's fmifs.dll (FormatEx), which is how
   XP's own format.com does it. Every other use of these six functions goes to the system unchanged. */
LONG WINAPI PixpDpRegOpenKeyExW(HKEY Key, LPCWSTR SubKey, DWORD Options, REGSAM Access, PHKEY Result);
LONG WINAPI PixpDpRegQueryValueExW(HKEY Key, LPCWSTR Name, LPDWORD Reserved, LPDWORD Type, LPBYTE Data, LPDWORD Size);
LONG WINAPI PixpDpRegCloseKey(HKEY Key);
HMODULE WINAPI PixpDpLoadLibraryW(LPCWSTR Name);
FARPROC WINAPI PixpDpGetProcAddress(HMODULE Module, LPCSTR Name);
BOOL WINAPI PixpDpFreeLibrary(HMODULE Module);
#ifndef PIXPDP_NO_NAMES
#undef RegOpenKeyExW
#undef RegQueryValueExW
#undef RegCloseKey
#undef LoadLibraryW
#undef GetProcAddress
#undef FreeLibrary
#define RegOpenKeyExW    PixpDpRegOpenKeyExW
#define RegQueryValueExW PixpDpRegQueryValueExW
#define RegCloseKey      PixpDpRegCloseKey
#define LoadLibraryW     PixpDpLoadLibraryW
#define GetProcAddress   PixpDpGetProcAddress
#define FreeLibrary      PixpDpFreeLibrary
#endif

/* Newer than XP's headers; the values are those of ReactOS's. */
#ifndef PARTITION_MSFT_RECOVERY
#define PARTITION_MSFT_RECOVERY 0x27
#endif
#ifndef PARTITION_GPT
#define PARTITION_GPT 0xEE
#endif
#define BusTypeMax ((STORAGE_BUS_TYPE)16)  /* the bus types XP's drivers report end at BusTypeRAID, 8 */

/* The automatic mounting of new volumes is a setting of the mount manager from Server 2003 on. XP's has no
   such request: "automount" reports the failure of the request (GAPS.md). */
#include <mountmgr.h>
#ifndef IOCTL_MOUNTMGR_SCRUB_REGISTRY
#define IOCTL_MOUNTMGR_SCRUB_REGISTRY CTL_CODE(MOUNTMGRCONTROLTYPE, 14, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)
#endif
#ifndef IOCTL_MOUNTMGR_QUERY_AUTO_MOUNT
#define IOCTL_MOUNTMGR_QUERY_AUTO_MOUNT CTL_CODE(MOUNTMGRCONTROLTYPE, 15, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_MOUNTMGR_SET_AUTO_MOUNT   CTL_CODE(MOUNTMGRCONTROLTYPE, 16, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)
typedef enum _MOUNTMGR_AUTO_MOUNT_STATE { Disabled = 0, Enabled } MOUNTMGR_AUTO_MOUNT_STATE;
typedef struct _MOUNTMGR_QUERY_AUTO_MOUNT { MOUNTMGR_AUTO_MOUNT_STATE CurrentState; } MOUNTMGR_QUERY_AUTO_MOUNT, *PMOUNTMGR_QUERY_AUTO_MOUNT;
typedef struct _MOUNTMGR_SET_AUTO_MOUNT { MOUNTMGR_AUTO_MOUNT_STATE NewState; } MOUNTMGR_SET_AUTO_MOUNT, *PMOUNTMGR_SET_AUTO_MOUNT;
#endif
#endif
#endif
