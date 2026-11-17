/*--

Module Name:

    portarm.c

Abstract:

    The ARM part of the video port driver (as portamd64.c, portia64.c). The
    Raspberry Pi has no PC video BIOS and no I/O space of a PC, so there is no
    int 10 and no virtual DOS machine: the calls of a miniport to the BIOS
    fail (ERROR_INVALID_FUNCTION), as do the requests of the console for a
    full-screen VDM (STATUS_NOT_IMPLEMENTED), and the int 10 interface
    (VIDEO_PORT_INT10_INTERFACE) has no BIOS behind it. A miniport for the
    Pi (bcmvideo) sets its modes itself, through the firmware.

Environment:

    kernel mode only

--*/

#include "videoprt.h"

#pragma alloc_text(PAGE,pVideoPortEnableVDM)
#pragma alloc_text(PAGE,VideoPortInt10)
#pragma alloc_text(PAGE,pVideoPortRegisterVDM)
#pragma alloc_text(PAGE,pVideoPortSetIOPM)
#pragma alloc_text(PAGE,VideoPortSetTrappedEmulatorPorts)
#pragma alloc_text(PAGE,pVideoPortInitializeInt10)
#pragma alloc_text(PAGE,VpInt10AllocateBuffer)
#pragma alloc_text(PAGE,VpInt10FreeBuffer)
#pragma alloc_text(PAGE,VpInt10ReadMemory)
#pragma alloc_text(PAGE,VpInt10WriteMemory)
#pragma alloc_text(PAGE,VpInt10CallBios)

NTSTATUS
pVideoPortEnableVDM(
    IN PFDO_EXTENSION DeviceExtension,
    IN BOOLEAN Enable,
    IN PVIDEO_VDM VdmInfo,
    IN ULONG VdmInfoSize
    )

/*++

Routine Description:

    There is no VDM on ARM.

Return Value:

    STATUS_NOT_IMPLEMENTED

--*/

{
    return STATUS_NOT_IMPLEMENTED;
}

VP_STATUS
VideoPortInt10(
    PVOID HwDeviceExtension,
    PVIDEO_X86_BIOS_ARGUMENTS BiosArguments
    )

/*++

Routine Description:

    A miniport calls the int 10 of the video BIOS, which ARM does not have.

Return Value:

    ERROR_INVALID_FUNCTION

--*/

{
    return ERROR_INVALID_FUNCTION;
}

NTSTATUS
pVideoPortRegisterVDM(
    IN PFDO_EXTENSION DeviceExtension,
    IN PVIDEO_VDM VdmInfo,
    IN ULONG VdmInfoSize,
    OUT PVIDEO_REGISTER_VDM RegisterVdm,
    IN ULONG RegisterVdmSize,
    OUT PULONG_PTR OutputSize
    )
{
    return STATUS_NOT_IMPLEMENTED;
}

NTSTATUS
pVideoPortSetIOPM(
    IN ULONG NumAccessRanges,
    IN PVIDEO_ACCESS_RANGE AccessRange,
    IN BOOLEAN Enable,
    IN ULONG IOPMNumber
    )
{
    return STATUS_NOT_IMPLEMENTED;
}

VP_STATUS
VideoPortSetTrappedEmulatorPorts(
    PVOID HwDeviceExtension,
    ULONG NumAccessRanges,
    PVIDEO_ACCESS_RANGE AccessRange
    )
{
    return ERROR_INVALID_PARAMETER;
}

VOID
VideoPortZeroDeviceMemory(
    IN PVOID Destination,
    IN ULONG Length
    )

/*++

Routine Description:

    VideoPortZeroDeviceMemory zeroes a block of device memory.

--*/

{
    RtlZeroMemory(Destination, Length);
}

VOID
pVideoPortInitializeInt10(
    PFDO_EXTENSION FdoExtension
    )

/*++

Routine Description:

    There is no BIOS address space to set up for int 10.

--*/

{
    return;
}

VP_STATUS
VpInt10AllocateBuffer(
    IN PVOID Context,
    OUT PUSHORT Seg,
    OUT PUSHORT Off,
    IN OUT PULONG Length
    )
{
    *Length = 0;
    return ERROR_INVALID_FUNCTION;
}

VP_STATUS
VpInt10FreeBuffer(
    IN PVOID Context,
    IN USHORT Seg,
    IN USHORT Off
    )
{
    return ERROR_INVALID_FUNCTION;
}

VP_STATUS
VpInt10ReadMemory(
    IN PVOID Context,
    IN USHORT Seg,
    IN USHORT Off,
    OUT PVOID Buffer,
    IN ULONG Length
    )
{
    return ERROR_INVALID_FUNCTION;
}

VP_STATUS
VpInt10WriteMemory(
    IN PVOID Context,
    IN USHORT Seg,
    IN USHORT Off,
    IN PVOID Buffer,
    IN ULONG Length
    )
{
    return ERROR_INVALID_FUNCTION;
}

VP_STATUS
VpInt10CallBios(
    PVOID HwDeviceExtension,
    PINT10_BIOS_ARGUMENTS BiosArguments
    )
{
    return ERROR_INVALID_FUNCTION;
}
