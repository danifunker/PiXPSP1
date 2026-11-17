/*++

Module Name:

    armmach.c

Abstract:

    The machine parts of the loader that x86 and IA64 take from their
    firmware's services and ARM's ARC firmware has not, or has otherwise:

    - Network boot: the PXE ROM of the PC and EFI (lib\netboot.c, netboot2.c,
      tftplib) has no counterpart on the Pi's firmware, so the loader never
      boots from the network: BlBootingFromNet is FALSE, and the network
      routines the loader calls behind it fail as without a PXE ROM.
    - The boot debugger (bd): not on ARM; the kernel debugger is kdcom's.
    - Headless redirection: none (no redirection block). The setup loader's network
      boot path and headless port, likewise: none.
    - BlPrint, on the ARC console; KeFlushWriteBuffer, a barrier.

--*/

#include "bldr.h"
#include "bldrarm.h"
#include "netfs.h"
#include "stdio.h"
#include "stdarg.h"
#include "string.h"

BOOLEAN BlBootingFromNet = FALSE;
ULONG NetServerIpAddress;
LOGICAL BdDebuggerEnabled = FALSE;
HEADLESS_LOADER_BLOCK LoaderRedirectionInformation;

PBL_DEVICE_ENTRY_TABLE
IsNetFileStructure (
    IN ULONG DeviceId,
    IN PVOID StructureContext
    )
{
    UNREFERENCED_PARAMETER(DeviceId);
    UNREFERENCED_PARAMETER(StructureContext);
    return NULL;
}

ARC_STATUS
NetInitialize (
    VOID
    )
{
    //
    // (Not booting from the network is no error, as on a PC without PXE.)
    //

    return ESUCCESS;
}

VOID
NetTerminate (
    VOID
    )
{
    return;
}

ARC_STATUS
NetFillNetworkLoaderBlock (
    PNETWORK_LOADER_BLOCK NetworkLoaderBlock
    )
{
    UNREFERENCED_PARAMETER(NetworkLoaderBlock);
    return ENODEV;
}

ULONG
RomMtftpReadFile (
    IN PUCHAR FileName,
    IN PVOID Buffer,
    IN ULONG BufferLength,
    IN ULONG ServerIPAddress,
    IN ULONG MCastIPAddress,
    IN USHORT MCastCPort,
    IN USHORT MCastSPort,
    IN USHORT Timeout,
    IN USHORT Delay,
    OUT PULONG DownloadSize
    )
{
    UNREFERENCED_PARAMETER(FileName);
    UNREFERENCED_PARAMETER(Buffer);
    UNREFERENCED_PARAMETER(BufferLength);
    UNREFERENCED_PARAMETER(ServerIPAddress);
    UNREFERENCED_PARAMETER(MCastIPAddress);
    UNREFERENCED_PARAMETER(MCastCPort);
    UNREFERENCED_PARAMETER(MCastSPort);
    UNREFERENCED_PARAMETER(Timeout);
    UNREFERENCED_PARAMETER(Delay);
    *DownloadSize = 0;
    return (ULONG)-1;
}

NTSTATUS
TftpGetPut (
    IN PTFTP_REQUEST Request
    )
{
    UNREFERENCED_PARAMETER(Request);
    return STATUS_NOT_SUPPORTED;
}

VOID
BlPrint (
    PTCHAR cp,
    ...
    )

/*++

Routine Description:

    This function formats a string, as printf does, and writes it on the
    console.

--*/

{
    CHAR Buffer[512];
    ULONG Count;
    va_list Arguments;

    va_start(Arguments, cp);
    _vsnprintf(Buffer, sizeof(Buffer) - 1, cp, Arguments);
    va_end(Arguments);
    Buffer[sizeof(Buffer) - 1] = 0;
    ArcWrite(BlConsoleOutDeviceId, Buffer, strlen(Buffer), &Count);
}

VOID
KeFlushWriteBuffer (
    VOID
    )

/*++

Routine Description:

    This function waits for the writes of the processor to complete.

--*/

{
    __dsb(_ARM_BARRIER_SY);
}

//
// The setup loader's view of network boot (setup\setup.c, behind BlBootingFromNet): the addresses
// and boot path of a network boot, none, and the PXE queries of lib\netboot2.c, failing.
//

ULONG NetLocalIpAddress;
ULONG NetLocalSubnetMask;
ULONG NetGatewayIpAddress;
CHAR NetBootPath[129];

VOID
NetGetRebootParameters (
    OUT PULONGLONG Param OPTIONAL,
    OUT PUCHAR RebootFile OPTIONAL,
    OUT PUCHAR SifFile OPTIONAL,
    OUT PUCHAR User OPTIONAL,
    OUT PUCHAR Domain OPTIONAL,
    OUT PUCHAR Password OPTIONAL,
    OUT PUCHAR AdministratorPassword OPTIONAL,
    BOOLEAN ClearRestartBlock
    )

/*++

Routine Description:

    This function returns the parameters a network boot leaves for the next
    one: none, as no network boot made them.

--*/

{
    UNREFERENCED_PARAMETER(ClearRestartBlock);

    if (Param != NULL) {
        *Param = 0;
    }

    if (RebootFile != NULL) {
        *RebootFile = 0;
    }

    if (SifFile != NULL) {
        *SifFile = 0;
    }

    if (User != NULL) {
        *User = 0;
    }

    if (Domain != NULL) {
        *Domain = 0;
    }

    if (Password != NULL) {
        *Password = 0;
    }

    if (AdministratorPassword != NULL) {
        *AdministratorPassword = 0;
    }
}

NTSTATUS
NetQueryCardInfo (
    IN OUT PNET_CARD_INFO CardInfo
    )
{
    UNREFERENCED_PARAMETER(CardInfo);
    return STATUS_NOT_SUPPORTED;
}

NTSTATUS
NetQueryDriverInfo (
    IN PNET_CARD_INFO CardInfo,
    IN PCHAR SetupPath,
    IN PCHAR NtBootPathName,
    IN OUT PWCHAR HardwareId,
    IN ULONG HardwareIdLength,
    IN OUT PWCHAR DriverName,
    IN OUT PCHAR DriverNameAnsi,
    IN ULONG DriverNameLength,
    IN OUT PWCHAR ServiceName,
    IN ULONG ServiceNameLength,
    OUT PCHAR * Registry,
    OUT ULONG * RegistryLength
    )
{
    UNREFERENCED_PARAMETER(CardInfo);
    UNREFERENCED_PARAMETER(SetupPath);
    UNREFERENCED_PARAMETER(NtBootPathName);
    UNREFERENCED_PARAMETER(HardwareId);
    UNREFERENCED_PARAMETER(HardwareIdLength);
    UNREFERENCED_PARAMETER(DriverName);
    UNREFERENCED_PARAMETER(DriverNameAnsi);
    UNREFERENCED_PARAMETER(DriverNameLength);
    UNREFERENCED_PARAMETER(ServiceName);
    UNREFERENCED_PARAMETER(ServiceNameLength);
    *Registry = NULL;
    *RegistryLength = 0;
    return STATUS_NOT_SUPPORTED;
}

//
// Headless redirection: the firmware leaves no redirection information (an ACPI SPCR table on a
// PC), and there is no headless port to start.
//

LOGICAL
BlRetrieveBIOSRedirectionInformation (
    VOID
    )
{
    return FALSE;
}

VOID
BlInitializeHeadlessPort (
    VOID
    )
{
    return;
}
