/*++

Module Name:

    v3dinfo.c

Abstract:

    Asks bcmv3d.sys to give the 3D core of the board power and its clock and to
    read its identification, and prints the answer. The registers are read by
    the driver at this request, not when it loads: if the machine stops here,
    the core had no power or clock after all. The port's own.

--*/

#include <windows.h>
#include <winioctl.h>
#include <stdio.h>
#include "bcmv3d.h"

int __cdecl main(void)
{
    static const char *Reasons[] = {
        "the core answers",
        "the description of the board was not found",
        "the mailbox of the VideoCore could not be opened",
        "the VideoCore did not take the power domain request",
        "the VideoCore does not report the domain as on",
        "the VideoCore did not take the clock request",
        "the registers could not be mapped",
        "not a BCM2711 (Pi 4): this driver has no other core yet",
        "the bridge block of the core does not identify itself",
        "a side of the bridge of the core did not open",
        "the reset is released and the bridge open, and the core still does not answer",
    };
    BCMV3D_INFO Info;
    HANDLE Device;
    DWORD Returned;

    Device = CreateFileA(BCMV3D_WIN32_NAME, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (Device == INVALID_HANDLE_VALUE) {
        printf("bcmv3d.sys is not there (error %lu): net start bcmv3d\n", GetLastError());
        return 1;
    }

    printf("asking the driver to power the core and read its registers...\n");
    fflush(stdout);
    if (!DeviceIoControl(Device, IOCTL_BCMV3D_GET_INFO, NULL, 0, &Info, sizeof(Info), &Returned, NULL)) {
        printf("the request failed: error %lu\n", GetLastError());
        return 1;
    }

    printf("status %lu: %s\n", Info.Status, Info.Status < 11 ? Reasons[Info.Status] : "?");
    printf("board revision %08lx, peripherals at %08lx\n", Info.BoardRevision, Info.PeripheralBase);
    if (Info.Status == BCMV3D_READY || Info.Status >= BCMV3D_NO_BRIDGE) {
        printf("clock %lu Hz\n", Info.ClockRate);
        printf("PM_GRAFX    %08lx -> %08lx\n", Info.PmGrafx[0], Info.PmGrafx[1]);
        printf("bridge      id %08lx, master %08lx -> %08lx, slave %08lx -> %08lx, opened %lu\n", Info.AsbId,
               Info.AsbMaster[0], Info.AsbMaster[1], Info.AsbSlave[0], Info.AsbSlave[1], Info.BridgeOpened);
        printf("hub ident1 before: %08lx\n", Info.HubBefore);
        printf("hub ident   %08lx %08lx %08lx %08lx\n", Info.HubIdent[0], Info.HubIdent[1], Info.HubIdent[2], Info.HubIdent[3]);
        printf("core ident  %08lx %08lx %08lx\n", Info.CoreIdent[0], Info.CoreIdent[1], Info.CoreIdent[2]);
        printf("V3D %lu.%lu%s\n", Info.Version / 10, Info.Version % 10, Info.Version == 42 ? " (as expected of a Pi 4)" : "");
    }

    CloseHandle(Device);
    return Info.Status == BCMV3D_READY ? 0 : 2;
}
