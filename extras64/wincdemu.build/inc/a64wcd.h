/* a64wcd.h: put before every source of the driver build (build-sys.sh, -FI): what BazisLib takes from the
   DDK of Windows 7 (WDK7) that XP's own DDK has not. Those are the annotations of sal.h, and the
   declarations of a few routines XP's ntoskrnl.exe exports but declares only in ntifs.h. ntddk.h comes in
   here first; BazisLib's own include of it then finds it already there. */
#pragma once
#include <sal.h>
#ifdef __cplusplus
extern "C" {
#endif
#include <ntddk.h>
NTSYSAPI NTSTATUS NTAPI ZwWaitForSingleObject(HANDLE Handle, BOOLEAN Alertable, PLARGE_INTEGER Timeout);
NTSYSAPI NTSTATUS NTAPI ZwDuplicateObject(HANDLE SourceProcessHandle, HANDLE SourceHandle, HANDLE TargetProcessHandle,
    PHANDLE TargetHandle, ACCESS_MASK DesiredAccess, ULONG HandleAttributes, ULONG Options);
NTKERNELAPI PEPROCESS IoGetRequestorProcess(PIRP Irp);
typedef struct _KPROCESS *PKPROCESS;
NTSYSAPI NTSTATUS NTAPI ZwOpenProcess(PHANDLE ProcessHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes,
    PCLIENT_ID ClientId);
NTSYSAPI NTSTATUS NTAPI ZwTerminateProcess(HANDLE ProcessHandle, NTSTATUS ExitStatus);
NTSYSAPI ULONG NTAPI RtlxUnicodeStringToAnsiSize(PCUNICODE_STRING UnicodeString);
#define RtlUnicodeStringToAnsiSize(s) RtlxUnicodeStringToAnsiSize(s)
extern POBJECT_TYPE *PsThreadType;
extern POBJECT_TYPE *PsProcessType;
#ifndef METHOD_FROM_CTL_CODE
#define METHOD_FROM_CTL_CODE(ctrlCode) ((ULONG)(ctrlCode & 3))
#endif
#define STATUS_ALREADY_REGISTERED ((NTSTATUS)0xC0000718L)
#define STATUS_BAD_FILE_TYPE      ((NTSTATUS)0xC0000903L)
#ifndef _countof
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#endif
/* (BazisLib declares these itself only for a kernel build without _KERNEL_MODE: stlsup.cpp makes them) */
void * __cdecl malloc(size_t size);
void __cdecl free(void *p);
void * __cdecl realloc(void *p, size_t size);

/* The well-known SIDs as winnt.h numbers them. XP's ksecdd.sys has no SecLookupWellKnownSid, which BazisLib
   takes the SID of Everyone from: a64wcdk.c makes the ones a driver needs. */
typedef enum { WinNullSid, WinWorldSid, WinLocalSid, WinCreatorOwnerSid, WinCreatorGroupSid, WinCreatorOwnerServerSid,
    WinCreatorGroupServerSid, WinNtAuthoritySid, WinDialupSid, WinNetworkSid, WinBatchSid, WinInteractiveSid,
    WinServiceSid, WinAnonymousSid, WinProxySid, WinEnterpriseControllersSid, WinSelfSid, WinAuthenticatedUserSid,
    WinRestrictedCodeSid, WinTerminalServerSid, WinRemoteLogonIdSid, WinLogonIdsSid, WinLocalSystemSid,
    WinLocalServiceSid, WinNetworkServiceSid, WinBuiltinDomainSid, WinBuiltinAdministratorsSid, WinBuiltinUsersSid
} WELL_KNOWN_SID_TYPE;

/* The secure forms of the C run-time BazisLib calls in the kernel, which XP's kernel run-time has not
   (a64wcdk.c) */
#ifndef _TRUNCATE
#define _TRUNCATE ((size_t)-1)
#endif
int __cdecl _itoa_s(int value, char *buffer, size_t size, int radix);
int __cdecl _snprintf_s(char *buffer, size_t size, size_t count, const char *format, ...);
#ifdef __cplusplus
}
#endif

#include <ntddstor.h>
#include <ntddmmc.h>
#include <scsi.h>
#define BusTypeVirtual ((STORAGE_BUS_TYPE)0x0E)
#ifndef SCSIOP_READ_DISC_INFORMATION
#define SCSIOP_READ_DISC_INFORMATION 0x51
#endif

/* The MMC-5 features and profiles WinCDEmu reports, which XP's ntddmmc.h (MMC-3) has not; the numbers are
   those of the MMC standard, as later DDKs name them */
#define ProfileDvdDashRDualLayer     ((FEATURE_PROFILE_TYPE)0x0015)
#define ProfileDvdDashRLayerJump     ((FEATURE_PROFILE_TYPE)0x0016)
#define ProfileDvdPlusR              ((FEATURE_PROFILE_TYPE)0x001B)
#define ProfileDvdPlusRWDualLayer    ((FEATURE_PROFILE_TYPE)0x002A)
#define ProfileDvdPlusRDualLayer     ((FEATURE_PROFILE_TYPE)0x002B)
#define ProfileBDRom                 ((FEATURE_PROFILE_TYPE)0x0040)
#define ProfileBDRSequentialWritable ((FEATURE_PROFILE_TYPE)0x0041)
#define ProfileBDRRandomWritable     ((FEATURE_PROFILE_TYPE)0x0042)
#define ProfileBDRewritable          ((FEATURE_PROFILE_TYPE)0x0043)
#define ProfileHDDVDRom              ((FEATURE_PROFILE_TYPE)0x0050)
#define ProfileHDDVDRecordable       ((FEATURE_PROFILE_TYPE)0x0051)
#define ProfileHDDVDRam              ((FEATURE_PROFILE_TYPE)0x0052)
#define ProfileHDDVDRewritable       ((FEATURE_PROFILE_TYPE)0x0053)
#define ProfileHDDVDRDualLayer       ((FEATURE_PROFILE_TYPE)0x0058)
#define ProfileHDDVDRWDualLayer      ((FEATURE_PROFILE_TYPE)0x005A)
#define FeatureBDRead                ((FEATURE_NUMBER)0x0040)
#define FeatureVCPS                  ((FEATURE_NUMBER)0x0110)

/* The feature descriptors as MMC-5 lays them out (XP's are of MMC-3: shorter, without the bits WinCDEmu
   sets), under the names WinCDEmu uses */
typedef struct {
    FEATURE_HEADER Header;
    UCHAR PhysicalInterface[4];
    UCHAR DeviceBusyEvent : 1;
    UCHAR INQUIRY2 : 1;
    UCHAR Reserved1 : 6;
    UCHAR Reserved2[3];
} A64_FEATURE_DATA_CORE;
typedef struct {
    FEATURE_HEADER Header;
    UCHAR Asynchronous : 1;
    UCHAR OCEvent : 1;
    UCHAR Reserved1 : 6;
    UCHAR Reserved2[3];
} A64_FEATURE_DATA_MORPHING;
typedef struct {
    FEATURE_HEADER Header;
    UCHAR CDText : 1;
    UCHAR C2ErrorData : 1;
    UCHAR Reserved1 : 5;
    UCHAR DigitalAudioPlay : 1;
    UCHAR Reserved2[3];
} A64_FEATURE_DATA_CD_READ;
typedef struct {
    FEATURE_HEADER Header;
    UCHAR Multi110 : 1;
    UCHAR Reserved1 : 7;
    UCHAR Reserved2;
    UCHAR DualDashR : 1;
    UCHAR Reserved3 : 7;
    UCHAR Reserved4;
} A64_FEATURE_DATA_DVD_READ;
typedef struct {
    UCHAR Class0[2], Class1[2], Class2[2], Class3[2];
} A64_BD_CLASS_SUPPORT_BITMAPS;
typedef struct {
    FEATURE_HEADER Header;
    UCHAR Reserved[4];
    A64_BD_CLASS_SUPPORT_BITMAPS BDREReadSupport, BDRReadSupport, BDROMReadSupport;
} A64_FEATURE_BD_READ;
#define FEATURE_DATA_CORE     A64_FEATURE_DATA_CORE
#define FEATURE_DATA_MORPHING A64_FEATURE_DATA_MORPHING
#define FEATURE_DATA_CD_READ  A64_FEATURE_DATA_CD_READ
#define FEATURE_DATA_DVD_READ A64_FEATURE_DATA_DVD_READ
#define FEATURE_BD_READ       A64_FEATURE_BD_READ
