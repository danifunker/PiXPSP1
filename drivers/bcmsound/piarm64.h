/*++

Module Name:

    piarm64.h

Abstract:

    What the drivers of the Pi's own devices use that the headers give a
    32-bit driver and not a 64-bit one: the name of the full barrier, and the
    routines of the HAL the DDK calls legacy (NO_LEGACY_DRIVERS is defined
    for every 64-bit build). These drivers find their devices at fixed
    places, not through Plug and Play, and the HAL of the port exports the
    routines on ARM64 as on ARM. Included after ntddk.h (or miniport.h).

--*/

#ifndef _PIARM64_
#define _PIARM64_

#if defined(_ARM64_)

#ifndef _ARM_BARRIER_SY
#define _ARM_BARRIER_SY _ARM64_BARRIER_SY
#endif

#if defined(NO_LEGACY_DRIVERS)

NTHALAPI
ULONG
HalGetInterruptVector (
    IN INTERFACE_TYPE InterfaceType,
    IN ULONG BusNumber,
    IN ULONG BusInterruptLevel,
    IN ULONG BusInterruptVector,
    OUT PKIRQL Irql,
    OUT PKAFFINITY Affinity
    );

NTHALAPI
ULONG
HalGetBusData (
    IN BUS_DATA_TYPE BusDataType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN PVOID Buffer,
    IN ULONG Length
    );

NTHALAPI
NTSTATUS
HalAssignSlotResources (
    IN PUNICODE_STRING RegistryPath,
    IN PUNICODE_STRING DriverClassName OPTIONAL,
    IN PDRIVER_OBJECT DriverObject,
    IN PDEVICE_OBJECT DeviceObject,
    IN INTERFACE_TYPE BusType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN OUT PCM_RESOURCE_LIST *AllocatedResources
    );

#endif // NO_LEGACY_DRIVERS

#endif // _ARM64_

#endif // _PIARM64_
