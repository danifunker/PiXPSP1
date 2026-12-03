/*
 * init.c: the driver's entry, the dispatch of requests, fast I/O, what the cache manager calls.
 */

#include "exfat.h"

EXF_GLOBAL ExfData;

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath);

/* ---------------------------------------------------------------- the cache manager */

static BOOLEAN
ExfAcquireForLazyWrite(PVOID Context, BOOLEAN Wait)
{
    PEXF_FCB Fcb = Context;

    if (!ExAcquireResourceSharedLite(&Fcb->Paging, Wait)) {
        return FALSE;
    }
    IoSetTopLevelIrp((PIRP)FSRTL_CACHE_TOP_LEVEL_IRP);
    return TRUE;
}

static VOID
ExfReleaseFromLazyWrite(PVOID Context)
{
    PEXF_FCB Fcb = Context;

    IoSetTopLevelIrp(NULL);
    ExReleaseResourceLite(&Fcb->Paging);
}

static BOOLEAN
ExfAcquireForReadAhead(PVOID Context, BOOLEAN Wait)
{
    PEXF_FCB Fcb = Context;

    if (!ExAcquireResourceSharedLite(&Fcb->Main, Wait)) {
        return FALSE;
    }
    IoSetTopLevelIrp((PIRP)FSRTL_CACHE_TOP_LEVEL_IRP);
    return TRUE;
}

static VOID
ExfReleaseFromReadAhead(PVOID Context)
{
    PEXF_FCB Fcb = Context;

    IoSetTopLevelIrp(NULL);
    ExReleaseResourceLite(&Fcb->Main);
}

/* ---------------------------------------------------------------- fast I/O */

static BOOLEAN
ExfFastIoCheckIfPossible(PFILE_OBJECT FileObject, PLARGE_INTEGER FileOffset, ULONG Length, BOOLEAN Wait,
                         ULONG LockKey, BOOLEAN CheckForReadOperation, PIO_STATUS_BLOCK IoStatus,
                         PDEVICE_OBJECT DeviceObject)
{
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    LARGE_INTEGER Large;

    UNREFERENCED_PARAMETER(Wait);
    UNREFERENCED_PARAMETER(IoStatus);
    UNREFERENCED_PARAMETER(DeviceObject);

    if (Fcb == NULL || (Fcb->Flags & (FCB_DIR | FCB_VOLUME | FCB_DELETED)) ||
        (Fcb->Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE))) {
        return FALSE;
    }
    Large.QuadPart = Length;
    if (CheckForReadOperation) {
        return FsRtlFastCheckLockForRead(&Fcb->Lock, FileOffset, &Large, LockKey, FileObject, PsGetCurrentProcess());
    }
    if (Fcb->Vcb->Flags & VCB_READONLY) {
        return FALSE;
    }
    return FsRtlFastCheckLockForWrite(&Fcb->Lock, FileOffset, &Large, LockKey, FileObject, PsGetCurrentProcess());
}

/* ---------------------------------------------------------------- dispatch */

static NTSTATUS
ExfFsDeviceRequest(PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS Status;

    Irp->IoStatus.Information = 0;
    switch (IrpSp->MajorFunction) {
    case IRP_MJ_CREATE:
        Irp->IoStatus.Information = FILE_OPENED;
        Status = STATUS_SUCCESS;
        break;
    case IRP_MJ_CLEANUP:
    case IRP_MJ_CLOSE:
        Status = STATUS_SUCCESS;
        break;
    case IRP_MJ_FILE_SYSTEM_CONTROL:
        Status = IrpSp->MinorFunction == IRP_MN_MOUNT_VOLUME ? ExfMount(Irp) : STATUS_INVALID_DEVICE_REQUEST;
        break;
    case IRP_MJ_SHUTDOWN:
        ExfShutdown();
        Status = STATUS_SUCCESS;
        break;
    default:
        Status = STATUS_INVALID_DEVICE_REQUEST;
        break;
    }
    Irp->IoStatus.Status = Status;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

static NTSTATUS
ExfDispatch(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    UCHAR Major = IrpSp->MajorFunction;
    PEXF_VCB Vcb;
    BOOLEAN TopLevel;
    BOOLEAN Completed = FALSE;
    BOOLEAN Paging = (BOOLEAN)((Irp->Flags & IRP_PAGING_IO) != 0);
    PDEVICE_OBJECT Real;
    ULONG Tries = 0;
    NTSTATUS Status;

    FsRtlEnterFileSystem();

    if (DeviceObject == ExfData.FsDevice) {
        Status = ExfFsDeviceRequest(Irp);
        FsRtlExitFileSystem();
        return Status;
    }

    Vcb = DeviceObject->DeviceExtension;
    Real = Vcb->Vpb->RealDevice;
    TopLevel = (BOOLEAN)(IoGetTopLevelIrp() == NULL);
    if (TopLevel) {
        IoSetTopLevelIrp(Irp);
    }

    for (;;) {
        if (Major != IRP_MJ_PNP) {
            Irp->IoStatus.Information = 0;
        }

        if ((Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE)) && Major != IRP_MJ_CLEANUP && Major != IRP_MJ_CLOSE &&
            Major != IRP_MJ_PNP && Major != IRP_MJ_LOCK_CONTROL) {
            Status = STATUS_VOLUME_DISMOUNTED;
            break;
        }

        switch (Major) {
        case IRP_MJ_CREATE:                   Status = ExfCreate(Vcb, Irp); break;
        case IRP_MJ_CLEANUP:                  Status = ExfCleanup(Vcb, Irp); break;
        case IRP_MJ_CLOSE:                    Status = ExfClose(Vcb, Irp); break;
        case IRP_MJ_READ:                     Status = ExfRead(Vcb, Irp); break;
        case IRP_MJ_WRITE:                    Status = ExfWrite(Vcb, Irp); break;
        case IRP_MJ_QUERY_INFORMATION:        Status = ExfQueryInformation(Vcb, Irp); break;
        case IRP_MJ_SET_INFORMATION:          Status = ExfSetInformation(Vcb, Irp); break;
        case IRP_MJ_QUERY_VOLUME_INFORMATION: Status = ExfQueryVolume(Vcb, Irp); break;
        case IRP_MJ_SET_VOLUME_INFORMATION:   Status = ExfSetVolume(Vcb, Irp); break;
        case IRP_MJ_DIRECTORY_CONTROL:        Status = ExfDirectoryControl(Vcb, Irp); break;
        case IRP_MJ_FLUSH_BUFFERS:            Status = ExfFlush(Vcb, Irp); break;

        case IRP_MJ_LOCK_CONTROL:
            Status = ExfLockControl(Vcb, Irp);
            Completed = TRUE;
            break;

        case IRP_MJ_FILE_SYSTEM_CONTROL:
            if (IrpSp->MinorFunction == IRP_MN_USER_FS_REQUEST) {
                Status = ExfUserFsctl(Vcb, Irp);
            } else if (IrpSp->MinorFunction == IRP_MN_VERIFY_VOLUME) {
                Status = ExfVerify(Vcb, Irp);
            } else {
                Status = STATUS_INVALID_DEVICE_REQUEST;
            }
            break;

        case IRP_MJ_DEVICE_CONTROL:
            IoSkipCurrentIrpStackLocation(Irp);
            Status = IoCallDriver(Vcb->Target, Irp);
            Completed = TRUE;
            break;

        case IRP_MJ_PNP:
            Status = ExfPnp(Vcb, Irp, &Completed);
            break;

        default:
            Status = STATUS_INVALID_DEVICE_REQUEST;
            break;
        }

        /*
         * The device wants its volume verified (the medium may have been changed). The I/O manager
         * asks us (ExfVerify); when the volume is still there the request is done again, when not,
         * an open is sent round to whatever is mounted now.
         */
        if (Status != STATUS_VERIFY_REQUIRED || Completed || Paging || Major == IRP_MJ_CLEANUP ||
            Major == IRP_MJ_CLOSE || KeGetCurrentIrql() != PASSIVE_LEVEL) {
            break;
        }
        Status = IoVerifyVolume(Real, FALSE);
        if (NT_SUCCESS(Status) && !(Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE)) && ++Tries < 3) {
            continue;
        }
        if (Major == IRP_MJ_CREATE) {
            Irp->IoStatus.Information = IO_REMOUNT;
            Status = STATUS_REPARSE;
        } else if (NT_SUCCESS(Status)) {
            Status = STATUS_WRONG_VOLUME;
        }
        break;
    }

    if (!Completed && Status != STATUS_PENDING) {
        Irp->IoStatus.Status = Status;
        if (NT_ERROR(Status)) {
            Irp->IoStatus.Information = 0;
        }
        IoCompleteRequest(Irp, (CCHAR)(NT_SUCCESS(Status) ? IO_DISK_INCREMENT : IO_NO_INCREMENT));
    }

    if (TopLevel) {
        IoSetTopLevelIrp(NULL);
    }
    FsRtlExitFileSystem();
    return Status;
}

NTSTATUS
DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    UNICODE_STRING Name;
    NTSTATUS Status;
    ULONG i;

    UNREFERENCED_PARAMETER(RegistryPath);

    RtlZeroMemory(&ExfData, sizeof(ExfData));
    ExfData.Driver = DriverObject;
    ExInitializeResourceLite(&ExfData.Lock);
    InitializeListHead(&ExfData.Vcbs);

    RtlInitUnicodeString(&Name, L"\\exFAT");
    Status = IoCreateDevice(DriverObject, 0, &Name, FILE_DEVICE_DISK_FILE_SYSTEM, 0, FALSE, &ExfData.FsDevice);
    if (!NT_SUCCESS(Status)) {
        ExDeleteResourceLite(&ExfData.Lock);
        return Status;
    }

    for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; i++) {
        DriverObject->MajorFunction[i] = ExfDispatch;
    }

    ExfData.CacheCallbacks.AcquireForLazyWrite = ExfAcquireForLazyWrite;
    ExfData.CacheCallbacks.ReleaseFromLazyWrite = ExfReleaseFromLazyWrite;
    ExfData.CacheCallbacks.AcquireForReadAhead = ExfAcquireForReadAhead;
    ExfData.CacheCallbacks.ReleaseFromReadAhead = ExfReleaseFromReadAhead;

    ExfData.FastIo.SizeOfFastIoDispatch = sizeof(FAST_IO_DISPATCH);
    ExfData.FastIo.FastIoCheckIfPossible = ExfFastIoCheckIfPossible;
    ExfData.FastIo.FastIoRead = FsRtlCopyRead;
    ExfData.FastIo.FastIoWrite = FsRtlCopyWrite;
    ExfData.FastIo.MdlRead = FsRtlMdlReadDev;
    ExfData.FastIo.MdlReadComplete = FsRtlMdlReadCompleteDev;
    ExfData.FastIo.PrepareMdlWrite = FsRtlPrepareMdlWriteDev;
    ExfData.FastIo.MdlWriteComplete = FsRtlMdlWriteCompleteDev;
    DriverObject->FastIoDispatch = &ExfData.FastIo;

    IoRegisterFileSystem(ExfData.FsDevice);
    IoRegisterShutdownNotification(ExfData.FsDevice);
    return STATUS_SUCCESS;
}
