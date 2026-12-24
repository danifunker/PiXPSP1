/*++

Module Name:

    pixpcrash.c

Abstract:

    A test driver that stops the system when it is started (bug check
    0xDEADDEAD, "manually initiated crash"), for tests of what a stop shows
    and leaves: sc create pixpcrash type= kernel binPath= ...; sc start
    pixpcrash. Not part of any installation.

--*/

#include <ntddk.h>

NTSTATUS
DriverEntry(
    PDRIVER_OBJECT DriverObject,
    PUNICODE_STRING RegistryPath
    )
{
    KeBugCheckEx(0xDEADDEAD, 0x50495850, 0, 0, 0);
    return STATUS_UNSUCCESSFUL;
}
