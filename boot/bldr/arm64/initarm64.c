/*++

Module Name:

    initarm64.c

Abstract:

    Does what ARM64 needs to start the OS loader proper (as ia64\initia64.c
    and i386\initx86.c): BlStartup, which the EFI entry code calls when
    memory and I/O are ready, decides what to load and calls BlOsLoader.

    What to load is told in one of two ways:

      - by the firmware's boot entry the loader was started from, if it
        carries the options Windows keeps in such an entry (as on IA64);

      - otherwise by BOOT.INI on the partition the loader was started from,
        with its menu (as on the PC). A card or disk prepared on another
        machine describes itself this way, and the firmware's default boot
        file (\EFI\BOOT\BOOTAA64.EFI) needs no boot entry at all.

--*/

#include "bldrarm64.h"
#include "msg.h"
#include <netboot.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <efi.h>

UCHAR Argv0String[100];
UCHAR BootPartitionName[80];
UCHAR KernelBootDevice[80];
UCHAR OsLoadFilename[100];
UCHAR OsLoaderFilename[100];
UCHAR SystemPartition[100];
UCHAR OsLoadPartition[100];
UCHAR OsLoadOptions[100];
UCHAR ConsoleInputName[50];
UCHAR ConsoleOutputName[50];
UCHAR FullKernelPath[200];

UCHAR BootIniBuffer[SECTOR_SIZE + 32];

ARC_STATUS
BlGetEfiBootOptions(
    OUT PUCHAR Argv0String OPTIONAL,
    OUT PUCHAR SystemPartition OPTIONAL,
    OUT PUCHAR OsLoaderFilename OPTIONAL,
    OUT PUCHAR OsLoadPartition OPTIONAL,
    OUT PUCHAR OsLoadFilename OPTIONAL,
    OUT PUCHAR FullKernelPath OPTIONAL,
    OUT PUCHAR OsLoadOptions OPTIONAL
    );

PCHAR
BlSelectKernel(
    IN ULONG DriveId,
    IN PCHAR BootFile,
    OUT PCHAR *LoadOptions,
    IN BOOLEAN UseTimeOut
    );

VOID
BlPreProcessLoadOptions(
    PCHAR szOsLoadOptions
    );

#define MAXBOOTVARSIZE      1024

VOID
BlpTruncateMemory (
    IN ULONG MaxMemory
    );

//
// Prints a message with strings of bytes inserted (i386\parsboot.c: the
// messages of this loader are Unicode).
//

VOID
BlpPrintWithStrings (
    IN PCHAR Format,
    IN PCHAR String1,
    IN PCHAR String2,
    IN PCHAR String3
    );


ARC_STATUS
BlpBootIniOptions (
    IN PCHAR PartitionName,
    IN BOOLEAN UseTimeOut
    )

/*++

Routine Description:

    Reads BOOT.INI from the partition the loader was started from, lets the
    user choose among its entries, and writes the choice as the arguments of
    BlOsLoader.

Arguments:

    PartitionName - the ARC name of the partition.

    UseTimeOut - FALSE when the menu is shown again after a failure: it then
        waits for the user.

Return Value:

    ESUCCESS if the argument strings are written. Otherwise a message has
    been shown.

--*/

{
    ARC_STATUS Status;
    ULONG DriveId;
    ULONG BootFileId;
    PCHAR BootFile;
    PCHAR LoadOptions = NULL;
    PCHAR p;
    ULONG FileSize;
    ULONG Count;
    ULONG Read;
    ULONG i;
    LARGE_INTEGER SeekPosition;

    Status = ArcOpen(PartitionName, ArcOpenReadOnly, &DriveId);
    if (Status != ESUCCESS) {
        BlpPrintWithStrings((PCHAR)BlFindMessage(BL_DRIVE_ERROR), PartitionName, NULL, NULL);
        return Status;
    }

    //
    // The whole file, ended by a zero (and at a Ctrl-Z). An absent file is
    // an empty one: BlSelectKernel then offers the default.
    //

    BootFile = BootIniBuffer;
    RtlZeroMemory(BootIniBuffer, sizeof(BootIniBuffer));
    Status = BlOpen(DriveId, "\\boot.ini", ArcOpenReadOnly, &BootFileId);
    if (Status == ESUCCESS) {
        FileSize = 0;
        do {
            Status = BlRead(BootFileId, BootFile, SECTOR_SIZE, &Count);
            if (Status != ESUCCESS) {
                BlClose(BootFileId);
                ArcClose(DriveId);
                BlPrint(BlFindMessage(BL_READ_ERROR), Status);
                return Status;
            }
            FileSize += Count;
        } while (Count != 0);

        if (FileSize >= SECTOR_SIZE) {
            BootFile = BlAllocateHeap(FileSize + 1);
            if (BootFile == NULL) {
                BlClose(BootFileId);
                ArcClose(DriveId);
                BlPrint(BlFindMessage(BL_READ_ERROR), ENOMEM);
                return ENOMEM;
            }
        }

        SeekPosition.QuadPart = 0;
        Status = BlSeek(BootFileId, &SeekPosition, SeekAbsolute);
        if (Status == ESUCCESS) {
            Status = BlRead(BootFileId, BootFile, FileSize, &Read);
        }
        BlClose(BootFileId);
        if (Status != ESUCCESS) {
            ArcClose(DriveId);
            BlPrint(BlFindMessage(BL_READ_ERROR), Status);
            return Status;
        }

        BootFile[Read] = '\0';
        p = BootFile;
        while ((*p != '\0') && (*p != 26)) {
            ++p;
        }
        *p = '\0';
    }

    BlClearScreen();
    p = BlSelectKernel(DriveId, BootFile, &LoadOptions, UseTimeOut);
    ArcClose(DriveId);
    if (p == NULL) {
        BlPrint(BlFindMessage(BL_INVALID_BOOT_INI_FATAL));
        return EINVAL;
    }

    //
    // The choice is the ARC name of a partition and the directory of the
    // system on it. The system partition is the one the loader came from.
    //

    i = 0;
    while ((*p != '\\') && (*p != '\0') && (i < sizeof(KernelBootDevice) - 1)) {
        KernelBootDevice[i] = *p;
        i++;
        p++;
    }
    KernelBootDevice[i] = '\0';

    strcpy(Argv0String, "load");
    strcpy(OsLoaderFilename, "osloader=");
    strcat(OsLoaderFilename, PartitionName);
#if defined(_RISCV64_)
    strcat(OsLoaderFilename, "\\EFI\\BOOT\\BOOTRISCV64.EFI");
#else
    strcat(OsLoaderFilename, "\\EFI\\BOOT\\BOOTAA64.EFI");
#endif
    strcpy(SystemPartition, "systempartition=");
    strcat(SystemPartition, PartitionName);
    strcpy(OsLoadPartition, "osloadpartition=");
    strcat(OsLoadPartition, KernelBootDevice);
    strcpy(OsLoadFilename, "osloadfilename=");
    strcat(OsLoadFilename, p);
    strcpy(OsLoadOptions, "osloadoptions=");
    if (LoadOptions) {
        strncat(OsLoadOptions, LoadOptions, sizeof(OsLoadOptions) - sizeof("osloadoptions="));
    }
    strcpy(FullKernelPath, KernelBootDevice);
    strcat(FullKernelPath, p);

    return ESUCCESS;
}


VOID
BlStartup(
    IN PCHAR PartitionName
    )

/*++

Routine Description:

    Does the ARM64 specific initialization, particularly presenting the boot
    menu when BOOT.INI is the source of the options. When that is all done,
    it calls BlOsLoader.

Arguments:

    PartitionName - Supplies the ARC name of the partition (or floppy) that
        the loader was started from.

Return Value:

    Does not return

--*/

{
    ULONG Argc;
    PUCHAR Argv[10];
    ARC_STATUS Status;
    BOOLEAN UseTimeOut = TRUE;

    //
    // Initialize ARC StdIo functionality
    //

    strcpy(ConsoleInputName,"consolein=multi(0)key(0)keyboard(0)");
    strcpy(ConsoleOutputName,"consoleout=multi(0)video(0)monitor(0)");
    Argv[0]=ConsoleInputName;
    Argv[1]=ConsoleOutputName;
    BlInitStdio (2, Argv);

    do {

        BlClearScreen();
        Argc = 0;

        Status = BlGetEfiBootOptions(
                    Argv0String,
                    SystemPartition,
                    OsLoaderFilename,
                    OsLoadPartition,
                    OsLoadFilename,
                    FullKernelPath,
                    OsLoadOptions
                    );
        if ( Status != ESUCCESS ) {
            Status = BlpBootIniOptions(PartitionName, UseTimeOut);
            if ( Status != ESUCCESS ) {
                goto BootFailed;
            }
        }
        UseTimeOut = FALSE;

        BlClearScreen();

        //
        // convert it to all one case
        //
        if (OsLoadOptions[0]) {
            _strupr(OsLoadOptions);
        }

        Argv[Argc++]=Argv0String;
        Argv[Argc++]=OsLoaderFilename;
        Argv[Argc++]=SystemPartition;
        Argv[Argc++]=OsLoadFilename;
        Argv[Argc++]=OsLoadPartition;
        Argv[Argc++]=OsLoadOptions;

        BlPreProcessLoadOptions( OsLoadOptions );

        //
        // In the x86 case, we would have already initialized the
        // headless port so that the user could actually make his
        // boot selection over the headless port.  Here, as on IA64, that
        // selection may have been made by the firmware.
        //
        // If the user wants us to redirect (via the OsLoadOptions), then
        // we should try to do it here.
        //
        if( strstr(OsLoadOptions, "/REDIRECT")) {
            BlInitializeHeadlessPort();
        }

        Status = BlOsLoader( Argc, Argv, NULL );

    BootFailed:

        if (Status != ESUCCESS) {

            //
            // Boot failed, wait for reboot
            //
            while (TRUE) {
                while (!BlGetKey());  // BOOT FAILED!
                if (BlTerminalHandleLoaderFailure()) {
                   ArcRestart();
                }
            }
        }
    } while (TRUE);

}


VOID
BlPreProcessLoadOptions(
    PCHAR szOsLoadOptions
    )

/*++

Routine Description:

    Looks at the load options for what the loader itself acts on: /MAXMEM,
    which takes memory above the given number of megabytes from the system.

--*/

{
    CHAR szTemp[MAXBOOTVARSIZE];
    PCHAR p;
    ULONG MaxMemory = 0;

    strcpy( szTemp, szOsLoadOptions );
    _strupr( szTemp );

    if( p = strstr( szTemp, "/MAXMEM=" ) ) {
        MaxMemory = atoi( p + sizeof("/MAXMEM=") - 1 );
        BlpTruncateMemory( MaxMemory );
    }
}


BOOLEAN
WillMemoryBeUsableByOs(
    IN MEMORY_TYPE  Type
    )
{
    BOOLEAN RetVal = FALSE;

    switch (Type) {
    case MemoryFree:
    case MemoryFreeContiguous:
    case MemoryFirmwareTemporary:
    case MemorySpecialMemory:
        RetVal = TRUE;
    }

    return(RetVal);
}


static
BOOLEAN
BlpInLoaderArena (
    IN PMEMORY_ALLOCATION_DESCRIPTOR MemoryDescriptor
    )

/*++

Routine Description:

    Says whether a memory descriptor lies in the memory the loader allocates
    from (BlUsableBase to BlUsableLimit).

--*/

{
    return (BOOLEAN)((MemoryDescriptor->BasePage >= BlUsableBase) &&
                     (MemoryDescriptor->BasePage + MemoryDescriptor->PageCount <= BlUsableLimit));
}

VOID
BlpTruncateMemory (
    IN ULONG MaxMemory
    )

/*++

Routine Description:

    Eliminates all the memory descriptors above a given boundary

Arguments:

    MaxMemory - Supplies the maximum memory boundary in megabytes

Return Value:

    None.

--*/

{
    ULONG MaxPage = (MaxMemory * _1MB );
    PLIST_ENTRY Current;
    PMEMORY_ALLOCATION_DESCRIPTOR  MemoryDescriptor;

    if (MaxMemory == 0) {
        return;
    }

    //
    // (Memory does not begin at zero on these machines: the boundary is
    // counted in pages of memory the system may use, from the lowest up.)
    //

    //
    // The loader's own memory is at the highest address below 4 GB and not
    // the lowest, and everything still to load comes from it: its free
    // pages stay whatever the boundary is (with /MAXMEM=512 on a machine of
    // 2 GB they were taken away, and the next allocation failed). They are
    // counted first, the rest is kept from the lowest address up.
    //

    Current = BlLoaderBlock->MemoryDescriptorListHead.Flink;
    while (Current != &BlLoaderBlock->MemoryDescriptorListHead) {
        MemoryDescriptor = CONTAINING_RECORD(Current,
                                             MEMORY_ALLOCATION_DESCRIPTOR,
                                             ListEntry);
        Current = Current->Flink;

        if (WillMemoryBeUsableByOs(MemoryDescriptor->MemoryType) &&
            BlpInLoaderArena(MemoryDescriptor)) {

            MaxPage = (MaxPage > MemoryDescriptor->PageCount) ? (MaxPage - MemoryDescriptor->PageCount) : 0;
        }
    }

    Current = BlLoaderBlock->MemoryDescriptorListHead.Flink;
    while (Current != &BlLoaderBlock->MemoryDescriptorListHead) {
        MemoryDescriptor = CONTAINING_RECORD(Current,
                                             MEMORY_ALLOCATION_DESCRIPTOR,
                                             ListEntry);
        Current = Current->Flink;

        if (WillMemoryBeUsableByOs(MemoryDescriptor->MemoryType) &&
            !BlpInLoaderArena(MemoryDescriptor)) {

            if (MaxPage == 0) {
                MemoryDescriptor->MemoryType = MemoryFirmwarePermanent;
            } else if (MemoryDescriptor->PageCount > MaxPage) {
                MemoryDescriptor->PageCount = MaxPage;
                MaxPage = 0;
            } else {
                MaxPage -= MemoryDescriptor->PageCount;
            }
        }
    }
}
