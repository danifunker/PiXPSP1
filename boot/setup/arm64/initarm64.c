/*++

Module Name:

    initarm64.c

Abstract:

    Starts the common setup loader on ARM64 (as ia64\initia64.c): BlStartup,
    which the EFI entry code calls when memory and I/O are ready (boot\efi),
    makes the arguments of SlInit.

    The setup loader is started from the directory of the setup source on
    the partition the firmware read it from, \arm64 of a setup card or disk:
    its own path is the first argument, and SlInit takes the device and the
    directory of the setup files from it, as on the ARC machines. There are
    no boot options of the firmware to read: a card is started by a firmware
    that knows nothing of what is on it.

--*/

#include "setupldr.h"
#include "bldrarm64.h"
#include "msgs.h"
#include <netboot.h>

ARC_STATUS
SlInit(
    IN ULONG Argc,
    IN PCHAR Argv[],
    IN PCHAR Envp[]
    );

//
// The directory of the setup source and the name of the setup loader in it.
//

#define SETUP_LOADER_PATH "\\arm64\\setupldr.efi"


VOID
BlStartup(
    IN PCHAR PartitionName
    )

/*++

Routine Description:

    Calls the common setup loader.

Arguments:

    PartitionName - Supplies the ARC name of the partition the setup loader
        was started from.

Return Value:

    Does not return.

--*/

{
    ULONG Argc = 0;
    PCHAR Argv[4];
    CHAR SetupLoadFileName[129];
    CHAR SystemPartition[129];

    //
    // (No terminal on the serial port, which the setup loaders of the other
    // machines start here: the kernel's side of it writes to the UART of a
    // PC, and on the PL011 of these machines text setup stopped in its
    // first byte. GAPS.md.)
    //

    strcpy(SetupLoadFileName, PartitionName);
    strcat(SetupLoadFileName, SETUP_LOADER_PATH);
    Argv[Argc++] = SetupLoadFileName;

    strcpy(SystemPartition, "systempartition=");
    strcat(SystemPartition, PartitionName);
    Argv[Argc++] = SystemPartition;

    SlInit(Argc, Argv, NULL);

    //
    // SlInit returns when setup cannot be started: it has said why.
    //

    while (TRUE) {
        if (BlTerminalHandleLoaderFailure()) {
            ArcRestart();
        }
    }
}
