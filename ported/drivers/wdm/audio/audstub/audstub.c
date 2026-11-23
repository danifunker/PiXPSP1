/*++

audstub.c: the audio stub driver, audstub.sys.

wave.inf (multimedia\media\setup\wave.inx) installs it as the service of the root-enumerated devices
of the MEDIA class that have no driver of their own: Media Control Devices (MS_MMMCI), Legacy Video
Capture Devices (MS_MMVID), Audio Codecs (MS_MMACM), Video Codecs (MS_MMVCD) and Legacy Audio
Drivers (MS_MMDRV). It is a function driver that does nothing but let those devices start: it
attaches to the device stack, succeeds the Plug and Play and power requests, keeps the devices out of
the user interface, and passes everything down.

Neither the XP tree nor that of Server 2003 has its source. This is the port's, written after the
x86 audstub.sys of the XP SP1 CD (driver.cab, 3072 bytes, of 2001-08-17), function by function; the
x86 address of each is in its comment. One difference: on IRP_MN_REMOVE_DEVICE the x86 code reads the
lower device from the extension after IoDeleteDevice has freed it; here it is read before.

--*/

#include <wdm.h>

typedef struct _AUDSTUB_EXTENSION {
    PDEVICE_OBJECT PhysicalDeviceObject;    // +0
    PDEVICE_OBJECT LowerDeviceObject;       // +4
} AUDSTUB_EXTENSION, *PAUDSTUB_EXTENSION;

NTSTATUS DriverEntry(IN PDRIVER_OBJECT DriverObject, IN PUNICODE_STRING RegistryPath);
NTSTATUS AudStubAddDevice(IN PDRIVER_OBJECT DriverObject, IN PDEVICE_OBJECT PhysicalDeviceObject);
VOID AudStubUnload(IN PDRIVER_OBJECT DriverObject);
NTSTATUS AudStubDispatchPnp(IN PDEVICE_OBJECT DeviceObject, IN PIRP Irp);
NTSTATUS AudStubDispatchPower(IN PDEVICE_OBJECT DeviceObject, IN PIRP Irp);
NTSTATUS AudStubDispatchSystemControl(IN PDEVICE_OBJECT DeviceObject, IN PIRP Irp);

#ifdef ALLOC_PRAGMA
#pragma alloc_text(INIT, DriverEntry)
#pragma alloc_text(PAGE, AudStubAddDevice)
#pragma alloc_text(PAGE, AudStubDispatchPnp)
#pragma alloc_text(PAGE, AudStubDispatchPower)
#pragma alloc_text(PAGE, AudStubUnload)
#endif

//
// 10300: IRP_MJ_SYSTEM_CONTROL (WMI): to the lower driver, untouched.
//
NTSTATUS
AudStubDispatchSystemControl(
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PAUDSTUB_EXTENSION Extension = (PAUDSTUB_EXTENSION)DeviceObject->DeviceExtension;

    IoSkipCurrentIrpStackLocation(Irp);
    return IoCallDriver(Extension->LowerDeviceObject, Irp);
}

//
// 10400: a device object of FILE_DEVICE_UNKNOWN with the extension, power pageable, on top of the
// device stack of the physical device object.
//
NTSTATUS
AudStubAddDevice(
    IN PDRIVER_OBJECT DriverObject,
    IN PDEVICE_OBJECT PhysicalDeviceObject
    )
{
    PDEVICE_OBJECT DeviceObject = NULL;
    PAUDSTUB_EXTENSION Extension;
    NTSTATUS Status;

    Status = IoCreateDevice(DriverObject,
                            sizeof(AUDSTUB_EXTENSION),
                            NULL,
                            FILE_DEVICE_UNKNOWN,
                            0,
                            FALSE,
                            &DeviceObject);
    if (NT_SUCCESS(Status)) {
        DeviceObject->Flags &= ~DO_DEVICE_INITIALIZING;
        DeviceObject->Flags |= DO_POWER_PAGABLE;
        Extension = (PAUDSTUB_EXTENSION)DeviceObject->DeviceExtension;
        Extension->PhysicalDeviceObject = PhysicalDeviceObject;
        Extension->LowerDeviceObject = IoAttachDeviceToDeviceStack(DeviceObject, PhysicalDeviceObject);
    }
    return Status;
}

//
// 10454: IRP_MJ_PNP. Start, the queries of removal and stopping and their cancels, stop and surprise
// removal succeed; the device's state says not to show it in the user interface; removal detaches and
// deletes the device object. Every request goes on to the lower driver.
//
NTSTATUS
AudStubDispatchPnp(
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PIO_STACK_LOCATION IrpStack = IoGetCurrentIrpStackLocation(Irp);
    PAUDSTUB_EXTENSION Extension = (PAUDSTUB_EXTENSION)DeviceObject->DeviceExtension;
    PDEVICE_OBJECT LowerDeviceObject;
    NTSTATUS Status;

    if (IrpStack->MajorFunction != IRP_MJ_PNP) {
        Status = STATUS_INVALID_PARAMETER;
        Irp->IoStatus.Status = Status;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return Status;
    }

    LowerDeviceObject = Extension->LowerDeviceObject;

    switch (IrpStack->MinorFunction) {
    case IRP_MN_START_DEVICE:
    case IRP_MN_QUERY_REMOVE_DEVICE:
    case IRP_MN_CANCEL_REMOVE_DEVICE:
    case IRP_MN_STOP_DEVICE:
    case IRP_MN_QUERY_STOP_DEVICE:
    case IRP_MN_CANCEL_STOP_DEVICE:
    case IRP_MN_SURPRISE_REMOVAL:
        Irp->IoStatus.Status = STATUS_SUCCESS;
        break;

    case IRP_MN_QUERY_PNP_DEVICE_STATE:
        Irp->IoStatus.Information |= PNP_DEVICE_DONT_DISPLAY_IN_UI;
        Irp->IoStatus.Status = STATUS_SUCCESS;
        break;

    case IRP_MN_REMOVE_DEVICE:
        IoDetachDevice(LowerDeviceObject);
        IoDeleteDevice(DeviceObject);
        Irp->IoStatus.Status = STATUS_SUCCESS;
        break;

    default:
        break;
    }

    IoSkipCurrentIrpStackLocation(Irp);
    return IoCallDriver(LowerDeviceObject, Irp);
}

//
// 104ce: IRP_MJ_POWER. A set power records the new state (device states D1 to D4, system states S1
// to S6, as PoSetPowerState takes them) and succeeds, a query of power succeeds; then on to the
// lower driver, after PoStartNextPowerIrp.
//
NTSTATUS
AudStubDispatchPower(
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PIO_STACK_LOCATION IrpStack = IoGetCurrentIrpStackLocation(Irp);
    PAUDSTUB_EXTENSION Extension = (PAUDSTUB_EXTENSION)DeviceObject->DeviceExtension;
    NTSTATUS Status;
    POWER_STATE State;

    if (IrpStack->MajorFunction != IRP_MJ_POWER) {
        Status = STATUS_INVALID_PARAMETER;
        Irp->IoStatus.Status = Status;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return Status;
    }

    switch (IrpStack->MinorFunction) {
    case IRP_MN_SET_POWER:
        State = IrpStack->Parameters.Power.State;
        if (IrpStack->Parameters.Power.Type == SystemPowerState) {
            if (State.SystemState > PowerSystemUnspecified && State.SystemState <= PowerSystemShutdown) {
                PoSetPowerState(DeviceObject, SystemPowerState, State);
                Irp->IoStatus.Status = STATUS_SUCCESS;
            }
        } else if (IrpStack->Parameters.Power.Type == DevicePowerState) {
            if (State.DeviceState > PowerDeviceUnspecified && State.DeviceState <= PowerDeviceD3) {
                PoSetPowerState(DeviceObject, DevicePowerState, State);
                Irp->IoStatus.Status = STATUS_SUCCESS;
            }
        }
        break;

    case IRP_MN_QUERY_POWER:
        Irp->IoStatus.Status = STATUS_SUCCESS;
        break;

    default:
        break;
    }

    PoStartNextPowerIrp(Irp);
    IoSkipCurrentIrpStackLocation(Irp);
    return PoCallDriver(Extension->LowerDeviceObject, Irp);
}

//
// 10568: the device object of the driver, if one is left, detached and deleted.
//
VOID
AudStubUnload(
    IN PDRIVER_OBJECT DriverObject
    )
{
    PDEVICE_OBJECT DeviceObject = DriverObject->DeviceObject;

    if (DeviceObject != NULL) {
        IoDetachDevice(((PAUDSTUB_EXTENSION)DeviceObject->DeviceExtension)->LowerDeviceObject);
        IoDeleteDevice(DeviceObject);
    }
}

//
// 10600
//
NTSTATUS
DriverEntry(
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    )
{
    UNREFERENCED_PARAMETER(RegistryPath);

    DriverObject->DriverExtension->AddDevice = AudStubAddDevice;
    DriverObject->MajorFunction[IRP_MJ_PNP] = AudStubDispatchPnp;
    DriverObject->MajorFunction[IRP_MJ_POWER] = AudStubDispatchPower;
    DriverObject->MajorFunction[IRP_MJ_SYSTEM_CONTROL] = AudStubDispatchSystemControl;
    DriverObject->DriverUnload = AudStubUnload;
    return STATUS_SUCCESS;
}
