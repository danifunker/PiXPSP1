/*
 * exfat.h: the exFAT file system driver of the port (exfat.sys).
 *
 * XP SP1 has no exFAT and no tree has the source of the driver Microsoft added later. This one is
 * written for the port from the specification Microsoft published ("exFAT file system specification",
 * 2019), in the manner of the file systems of the XP tree (fastfat, cdfs) for everything that is not
 * the format: the cache manager, the locks, the notifications, the volume parameter block.
 *
 * How it is laid out:
 *   - every request runs to its end in the thread that sent it (nothing is posted);
 *   - the allocation bitmap is held in memory and written through, the FAT through a small cache of
 *     blocks that is written at the end of each change, a directory through a copy in memory
 *     (when it is not larger than EXF_DIR_CACHE_MAX) that is written through;
 *   - a file's sizes and times go to its directory entry at cleanup, close and flush; its valid
 *     data length on the disk moves only when data is on the disk.
 *
 * Locks, in the order they are taken:
 *   Vcb->Lock      exclusive for create, cleanup, close, rename, delete, mount and dismount;
 *                  shared otherwise
 *   Fcb->Main      the file: exclusive for writes and changes of size
 *   Fcb->Paging    exclusive while the sizes of the header change, shared by paging I/O
 *   Fcb->Valid     held by a write that ends past the valid data on the disk
 *   Vcb->Meta      the bitmap, the FAT, directory entries: the innermost; nothing of the cache
 *                  manager or the memory manager is called under it
 */

#ifndef _EXFAT_H_
#define _EXFAT_H_

#include <ntifs.h>
#include <ntdddisk.h>
#include <ntddstor.h>

#define EXF_TAG             'tfXE'
#define EXF_DIR_CACHE_MAX   (1024 * 1024)
#define EXF_FAT_BLOCK       4096
#define EXF_FAT_BLOCKS      32
#define EXF_MAX_NAME        255
#define EXF_MAX_SET         19              /* file, stream, 17 names */
#define EXF_MAX_DIR         (256 * 1024 * 1024)

/* ---------------------------------------------------------------- the format */

#include <pshpack1.h>

typedef struct _EXF_BOOT {
    UCHAR Jump[3];
    UCHAR Name[8];                          /* "EXFAT   " */
    UCHAR Zero[53];
    ULONGLONG PartitionOffset;
    ULONGLONG VolumeLength;                 /* sectors */
    ULONG FatOffset;                        /* sectors */
    ULONG FatLength;
    ULONG HeapOffset;
    ULONG ClusterCount;
    ULONG RootCluster;
    ULONG Serial;
    USHORT Revision;
    USHORT Flags;
    UCHAR SectorShift;
    UCHAR ClusterShift;                     /* sectors in a cluster */
    UCHAR Fats;
    UCHAR Drive;
    UCHAR PercentInUse;
    UCHAR Reserved[7];
    UCHAR Code[390];
    USHORT Signature;                       /* 0xAA55 */
} EXF_BOOT, *PEXF_BOOT;

#define EXF_VOLUME_DIRTY    0x0002

typedef union _EXF_ENTRY {
    UCHAR Raw[32];
    struct {
        UCHAR Type;
        UCHAR Secondary;
        USHORT Checksum;
        USHORT Attributes;
        USHORT Reserved1;
        ULONG Create;
        ULONG Modify;
        ULONG Access;
        UCHAR Create10;
        UCHAR Modify10;
        UCHAR CreateTz;
        UCHAR ModifyTz;
        UCHAR AccessTz;
        UCHAR Reserved2[7];
    } File;
    struct {
        UCHAR Type;
        UCHAR Flags;
        UCHAR Reserved1;
        UCHAR NameLength;
        USHORT NameHash;
        USHORT Reserved2;
        ULONGLONG ValidLength;
        ULONG Reserved3;
        ULONG FirstCluster;
        ULONGLONG DataLength;
    } Stream;
    struct {
        UCHAR Type;
        UCHAR Flags;
        WCHAR Name[15];
    } Name;
    struct {
        UCHAR Type;
        UCHAR Count;
        WCHAR Label[11];
        UCHAR Reserved[8];
    } Label;
    struct {
        UCHAR Type;
        UCHAR Flags;
        UCHAR Reserved[18];
        ULONG FirstCluster;
        ULONGLONG DataLength;
    } Bitmap;
    struct {
        UCHAR Type;
        UCHAR Reserved1[3];
        ULONG Checksum;
        UCHAR Reserved2[12];
        ULONG FirstCluster;
        ULONGLONG DataLength;
    } Upcase;
} EXF_ENTRY, *PEXF_ENTRY;

#include <poppack.h>

#define EXF_TYPE_END        0x00
#define EXF_TYPE_INUSE      0x80
#define EXF_TYPE_BITMAP     0x81
#define EXF_TYPE_UPCASE     0x82
#define EXF_TYPE_LABEL      0x83
#define EXF_TYPE_FILE       0x85
#define EXF_TYPE_STREAM     0xC0
#define EXF_TYPE_NAME       0xC1

#define EXF_STREAM_ALLOCATED    0x01        /* AllocationPossible */
#define EXF_STREAM_NOCHAIN      0x02        /* NoFatChain: the clusters follow one another */

#define EXF_EOC             0xFFFFFFFF
#define EXF_BAD             0xFFFFFFF7

/* ---------------------------------------------------------------- in memory */

struct _EXF_VCB;

#define FCB_DIR             0x0001
#define FCB_ROOT            0x0002
#define FCB_VOLUME          0x0004          /* the volume itself, opened */
#define FCB_DELETE_PENDING  0x0008
#define FCB_DELETED         0x0010
#define FCB_NOCHAIN         0x0020
#define FCB_DIRTY           0x0040          /* the directory entry is behind */

typedef struct _EXF_FCB {
    FSRTL_ADVANCED_FCB_HEADER Header;       /* first */
    SECTION_OBJECT_POINTERS Sections;
    FAST_MUTEX HeaderMutex;
    ERESOURCE Main;
    ERESOURCE Paging;
    ERESOURCE Valid;
    struct _EXF_VCB *Vcb;
    struct _EXF_FCB *Parent;
    LIST_ENTRY Link;
    LONG References;                        /* file objects and open children */
    LONG Handles;
    ULONG Flags;
    ULONG DirOffset;                        /* of the entry set, in the parent */
    ULONG SetCount;
    USHORT Attributes;
    LARGE_INTEGER Create;
    LARGE_INTEGER Modify;
    LARGE_INTEGER Access;
    ULONG FirstCluster;
    ULONG Clusters;                         /* allocated */
    ULONGLONG ValidOnDisk;
    LONG ValidMoved;                        /* by paging I/O: the entry is behind */
    UNICODE_STRING Name;                    /* the whole path, from the root */
    SHARE_ACCESS Share;
    FILE_LOCK Lock;
    LARGE_MCB Mcb;                          /* cluster index to cluster, as far as the chain was walked */
    ULONG Mapped;
    ULONG MappedLast;
    PUCHAR DirCache;
    ULONG DirCacheSize;
} EXF_FCB, *PEXF_FCB;

#define CCB_DELETE_ON_CLOSE 0x0001
#define CCB_MATCH_ALL       0x0002
#define CCB_STARTED         0x0004
#define CCB_VOLUME_LOCK     0x0008

typedef struct _EXF_CCB {
    ULONG Flags;
    UNICODE_STRING Pattern;                 /* upper case */
    ULONG Stage;                            /* 0 ".", 1 "..", 2 the entries */
    ULONG Offset;
} EXF_CCB, *PEXF_CCB;

typedef struct _EXF_FATBLOCK {
    ULONG Index;                            /* block of the FAT, or -1 */
    ULONG Stamp;
    BOOLEAN Dirty;
    PUCHAR Data;
} EXF_FATBLOCK;

#define VCB_READONLY        0x0001
#define VCB_DISMOUNTED      0x0002
#define VCB_LOCKED          0x0004
#define VCB_DIRTY           0x0008          /* VolumeDirty is set on the disk */
#define VCB_GONE            0x0010          /* the device was removed */
#define VCB_WAS_DIRTY       0x0020          /* dirty when it was mounted: stays so */
#define VCB_MOUNTING        0x0040          /* reads go on though the device asks to be verified */

typedef struct _EXF_VCB {
    ULONG Signature;
    PDEVICE_OBJECT Device;                  /* ours */
    PDEVICE_OBJECT Target;
    PVPB Vpb;
    PVPB SpareVpb;
    LIST_ENTRY Link;                        /* all volumes */
    ERESOURCE Lock;
    ERESOURCE Meta;
    ULONG Flags;
    ULONG SectorSize;
    ULONG SectorShift;
    ULONG ClusterSize;
    ULONG ClusterShift;                     /* bytes */
    ULONGLONG FatStart;                     /* bytes */
    ULONGLONG FatBytes;
    ULONGLONG HeapStart;
    ULONG ClusterCount;
    ULONG RootCluster;
    ULONG Serial;
    USHORT BootFlags;
    ULONG FreeClusters;
    ULONG Hint;
    RTL_BITMAP Bitmap;                      /* bit n is cluster n + 2 */
    PULONG BitmapBuffer;
    ULONG BitmapFirst;                      /* its first cluster */
    ULONG BitmapClusters;
    PULONG BitmapRuns;                      /* the cluster of each of its clusters */
    PWCHAR Upcase;                          /* 65536 */
    EXF_FATBLOCK Fat[EXF_FAT_BLOCKS];
    ULONG FatStamp;
    LIST_ENTRY Fcbs;
    PEXF_FCB Root;
    PEXF_FCB Volume;
    PFILE_OBJECT LockOwner;
    LONG Handles;                           /* of users */
    PNOTIFY_SYNC NotifySync;
    LIST_ENTRY NotifyList;
    WCHAR Label[12];
    ULONG LabelLength;                      /* characters */
} EXF_VCB, *PEXF_VCB;

#define EXF_VCB_SIGNATURE   'bcVX'

typedef struct _EXF_GLOBAL {
    PDRIVER_OBJECT Driver;
    PDEVICE_OBJECT FsDevice;
    ERESOURCE Lock;
    LIST_ENTRY Vcbs;
    CACHE_MANAGER_CALLBACKS CacheCallbacks;
    FAST_IO_DISPATCH FastIo;
} EXF_GLOBAL;

extern EXF_GLOBAL ExfData;

#define ClusterLbo(V, C)    ((V)->HeapStart + ((ULONGLONG)((C) - 2) << (V)->ClusterShift))
#define ClustersOf(V, S)    ((ULONG)(((ULONGLONG)(S) + (V)->ClusterSize - 1) >> (V)->ClusterShift))
#define ValidCluster(V, C)  ((C) >= 2 && (C) < (V)->ClusterCount + 2)
#define IsDir(F)            (((F)->Flags & FCB_DIR) != 0)
#define FcbDirty(F)         ((((F)->Flags & FCB_DIRTY) != 0) || (F)->ValidMoved != 0)

#define ExfAlloc(Pool, Size) ExAllocatePoolWithTag((Pool), (Size), EXF_TAG)
#define ExfFree(P)          ExFreePool(P)

/* ---------------------------------------------------------------- disk.c */

NTSTATUS ExfDeviceIo(PEXF_VCB Vcb, PDEVICE_OBJECT Target, UCHAR Major, ULONGLONG Offset, ULONG Length,
                     PVOID Buffer, PMDL Mdl, ULONG MdlOffset, BOOLEAN Override);
NTSTATUS ExfDeviceIoctl(PDEVICE_OBJECT Target, ULONG Code, PVOID In, ULONG InLength, PVOID Out,
                        ULONG OutLength, BOOLEAN Override);
NTSTATUS ExfMetaRead(PEXF_VCB Vcb, ULONGLONG Offset, ULONG Length, PVOID Buffer);
NTSTATUS ExfMetaWrite(PEXF_VCB Vcb, ULONGLONG Offset, ULONG Length, PVOID Buffer);
NTSTATUS ExfFatGet(PEXF_VCB Vcb, ULONG Cluster, PULONG Next);
NTSTATUS ExfFatSet(PEXF_VCB Vcb, ULONG Cluster, ULONG Next);
NTSTATUS ExfFatFlush(PEXF_VCB Vcb);
VOID ExfFatDiscard(PEXF_VCB Vcb);
NTSTATUS ExfMarkVolume(PEXF_VCB Vcb, BOOLEAN Dirty);
NTSTATUS ExfMapCluster(PEXF_FCB Fcb, ULONG Index, PULONG Cluster, PULONG Run);
NTSTATUS ExfSetClusters(PEXF_FCB Fcb, ULONG Count, BOOLEAN Zero);
NTSTATUS ExfFreeChain(PEXF_VCB Vcb, ULONG First, ULONG Count, BOOLEAN NoChain);
NTSTATUS ExfCountChain(PEXF_VCB Vcb, ULONG First, PULONG Count);
NTSTATUS ExfFileIo(PEXF_FCB Fcb, PMDL Mdl, ULONGLONG Offset, ULONG Length, BOOLEAN Write);
NTSTATUS ExfZeroOnDisk(PEXF_FCB Fcb, ULONGLONG From, ULONGLONG To);
NTSTATUS ExfDeviceFlush(PEXF_VCB Vcb);

/* ---------------------------------------------------------------- dir.c */

VOID ExfTimeToNt(PEXF_VCB Vcb, ULONG Stamp, UCHAR Ms10, UCHAR Tz, PLARGE_INTEGER Time);
VOID ExfNtToTime(PEXF_VCB Vcb, PLARGE_INTEGER Time, PULONG Stamp, PUCHAR Ms10, PUCHAR Tz);
USHORT ExfSetChecksum(PEXF_ENTRY Set, ULONG Count);
BOOLEAN ExfNameValid(PCUNICODE_STRING Name);
BOOLEAN ExfNamesEqual(PEXF_VCB Vcb, PCWSTR A, PCWSTR B, ULONG Chars);
NTSTATUS ExfDirRead(PEXF_FCB Dir, ULONG Offset, ULONG Length, PVOID Buffer);
NTSTATUS ExfDirWrite(PEXF_FCB Dir, ULONG Offset, ULONG Length, PVOID Buffer);
NTSTATUS ExfDirNext(PEXF_FCB Dir, PULONG Offset, PEXF_ENTRY Set, PULONG Count, PWCHAR Name, PULONG Chars);
NTSTATUS ExfDirFind(PEXF_FCB Dir, PCUNICODE_STRING Name, PULONG Offset, PEXF_ENTRY Set, PULONG Count);
NTSTATUS ExfDirIsEmpty(PEXF_FCB Dir);
NTSTATUS ExfDirAdd(PEXF_FCB Dir, PEXF_ENTRY Set, ULONG Count, PULONG Offset);
NTSTATUS ExfDirRemove(PEXF_FCB Dir, ULONG Offset, ULONG Count);
VOID ExfBuildSet(PEXF_FCB Fcb, PCUNICODE_STRING Name, PEXF_ENTRY Set, PULONG Count);
NTSTATUS ExfUpdateEntry(PEXF_FCB Fcb);
VOID ExfDropDirCache(PEXF_FCB Dir);

/* ---------------------------------------------------------------- fcb.c */

PEXF_FCB ExfCreateFcb(PEXF_VCB Vcb, PEXF_FCB Parent, PCUNICODE_STRING Name, ULONG Flags);
PEXF_FCB ExfFindFcb(PEXF_VCB Vcb, PEXF_FCB Parent, ULONG DirOffset);
VOID ExfFcbFromSet(PEXF_FCB Fcb, PEXF_ENTRY Set, ULONG Count, ULONG DirOffset);
VOID ExfDereferenceFcb(PEXF_FCB Fcb);
VOID ExfFreeFcb(PEXF_FCB Fcb);
BOOLEAN ExfHasOpenDescendant(PEXF_FCB Dir);
VOID ExfNotify(PEXF_FCB Fcb, ULONG Filter, ULONG Action);
NTSTATUS ExfDeleteOnDisk(PEXF_FCB Fcb);
NTSTATUS ExfSetFileSize(PEXF_FCB Fcb, PFILE_OBJECT FileObject, ULONGLONG Size);
NTSTATUS ExfChildPath(PEXF_FCB Dir, PCWSTR Name, ULONG Chars, PUNICODE_STRING Path);
NTSTATUS ExfOpenChild(PEXF_FCB Dir, PEXF_ENTRY Set, ULONG Count, ULONG Offset, PEXF_FCB *Child);

/* ---------------------------------------------------------------- the requests */

NTSTATUS ExfCreate(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfCleanup(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfClose(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfRead(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfWrite(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfQueryInformation(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfSetInformation(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfQueryVolume(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfSetVolume(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfDirectoryControl(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfFlush(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfLockControl(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfUserFsctl(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfMount(PIRP Irp);
NTSTATUS ExfVerify(PEXF_VCB Vcb, PIRP Irp);
NTSTATUS ExfPnp(PEXF_VCB Vcb, PIRP Irp, PBOOLEAN Completed);
NTSTATUS ExfFlushVolume(PEXF_VCB Vcb);
VOID ExfDismount(PEXF_VCB Vcb);
NTSTATUS ExfPurgeVolume(PEXF_VCB Vcb);
BOOLEAN ExfTeardown(PEXF_VCB Vcb, ULONG OwnReferences);
VOID ExfReap(VOID);
VOID ExfShutdown(VOID);

#endif
