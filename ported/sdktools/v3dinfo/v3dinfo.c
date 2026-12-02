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
#include "v3dframe.h"

//
// The path Mesa takes: two buffers made and mapped by this program, a picture written into
// one, the texture formatting unit asked by their handles to make the texture in the other,
// and the texture read back here.
//

static int BufferTest(HANDLE Device)
{
    BCMV3D_GET_PARAM Param;
    BCMV3D_CREATE_BO Source, Target;
    BCMV3D_MMAP_BO Map;
    BCMV3D_SUBMIT_TFU Job;
    BCMV3D_GEM_CLOSE Close;
    BCMV3D_STATS Stats;
    DWORD Returned, *Picture, *Texture, X, Y, Wrong = 0, Written = 0;
    BOOL Ran;

    printf("\nthe path of Mesa: buffers of this program, a job by their handles...\n");
    fflush(stdout);
    for (X = 0; X < 8; X += 1) {
        memset(&Param, 0, sizeof(Param)); Param.param = X;
        if (!DeviceIoControl(Device, IOCTL_BCMV3D_GET_PARAM, &Param, sizeof(Param), &Param, sizeof(Param), &Returned, NULL)) {
            printf("parameter %lu failed: error %lu\n", X, GetLastError());
            return 4;
        }

        printf("%s%08lx", X ? " " : "parameters ", (DWORD)Param.value);
    }

    printf("\n");
    memset(&Source, 0, sizeof(Source)); Source.size = 4096;
    memset(&Target, 0, sizeof(Target)); Target.size = 4096;
    if (!DeviceIoControl(Device, IOCTL_BCMV3D_CREATE_BO, &Source, sizeof(Source), &Source, sizeof(Source), &Returned, NULL) ||
        !DeviceIoControl(Device, IOCTL_BCMV3D_CREATE_BO, &Target, sizeof(Target), &Target, sizeof(Target), &Returned, NULL)) {
        printf("making a buffer failed: error %lu\n", GetLastError());
        return 4;
    }

    printf("buffers: handle %lu at %08lx, handle %lu at %08lx\n", Source.handle, Source.offset, Target.handle, Target.offset);
    memset(&Map, 0, sizeof(Map)); Map.handle = Source.handle;
    if (!DeviceIoControl(Device, IOCTL_BCMV3D_MMAP_BO, &Map, sizeof(Map), &Map, sizeof(Map), &Returned, NULL)) {
        printf("mapping the first buffer failed: error %lu\n", GetLastError());
        return 4;
    }

    Picture = (DWORD *)(ULONG_PTR)Map.offset;
    memset(&Map, 0, sizeof(Map)); Map.handle = Target.handle;
    if (!DeviceIoControl(Device, IOCTL_BCMV3D_MMAP_BO, &Map, sizeof(Map), &Map, sizeof(Map), &Returned, NULL)) {
        printf("mapping the second buffer failed: error %lu\n", GetLastError());
        return 4;
    }

    Texture = (DWORD *)(ULONG_PTR)Map.offset;
    printf("mapped at %p and %p\n", Picture, Texture);
    fflush(stdout);
    for (Y = 0; Y < 4; Y += 1) {
        for (X = 0; X < 16; X += 1) {
            Picture[Y * 16 + X] = 0x5A000000 | (Y << 16) | (X << 8) | (X + Y);
        }
    }

    memset(Texture, 0xEE, 64 * sizeof(DWORD));
    memset(&Job, 0, sizeof(Job));
    Job.icfg = 4 << 9;                              // raster, RGBA8
    Job.iia = Source.offset;
    Job.iis = 16;
    Job.ioa = Target.offset | (3 << 3);             // linear tile order
    Job.ios = (4 << 16) | 16;
    Job.bo_handles[0] = Target.handle;
    Job.bo_handles[1] = Source.handle;
    Ran = DeviceIoControl(Device, IOCTL_BCMV3D_SUBMIT_TFU, &Job, sizeof(Job), &Job, sizeof(Job), &Returned, NULL);
    if (!Ran) {
        printf("the job failed: error %lu\n", GetLastError());
    }

    for (Y = 0; Y < 4; Y += 1) {
        for (X = 0; X < 16; X += 1) {
            DWORD Value = Texture[(X / 4) * 16 + Y * 4 + X % 4];

            Wrong += Value != Picture[Y * 16 + X];
            Written += Value != 0xEEEEEEEE;
        }
    }

    printf("pixels wrong %lu of 64, written %lu\n", Wrong, Written);
    printf("picture  %08lx %08lx %08lx %08lx\n", Picture[0], Picture[1], Picture[4], Picture[63]);
    printf("texture  %08lx %08lx %08lx %08lx\n", Texture[0], Texture[1], Texture[16], Texture[63]);
    memset(&Close, 0, sizeof(Close)); Close.handle = Source.handle;
    DeviceIoControl(Device, IOCTL_BCMV3D_GEM_CLOSE, &Close, sizeof(Close), &Close, sizeof(Close), &Returned, NULL);
    if (DeviceIoControl(Device, IOCTL_BCMV3D_GET_STATS, NULL, 0, &Stats, sizeof(Stats), &Returned, NULL)) {
        printf("interrupt connected %lu, interrupts %lu; jobs %lu: %lu ended by interrupt, %lu by polling; status %08lx\n",
               Stats.InterruptConnected, Stats.Interrupts, Stats.TfuJobs, Stats.TfuByInterrupt, Stats.TfuByPolling, Stats.LastStatus);
        printf("buffers now %lu (the second is left for the close of the device to take), made %lu\n", Stats.Buffers, Stats.BuffersMade);
    }

    printf("buffer test: %s\n", Ran && Wrong == 0 ? "PASSED" : "FAILED");
    return Ran && Wrong == 0 ? 0 : 5;
}

static int FrameTest(HANDLE Device)
{
    static const ULONG Colours[2] = { 0xFF336699, 0xFF10C040 };
    static const ULONG Sizes[4] = { FRAME_LISTS_LENGTH, 0x84000, 4096, 128 * 128 * 4 };
    BCMV3D_CREATE_BO Bo[4];         // the lists, the tile allocation memory, the tile state, the picture
    BCMV3D_MMAP_BO Map;
    BCMV3D_SUBMIT_CL Job;
    BCMV3D_STATS Stats;
    ULONG Handles[4];
    FRAME Frame;
    PUCHAR Lists = NULL;
    PULONG Picture = NULL;
    DWORD Returned;
    DWORD Ticks;
    ULONG Index;
    ULONG Pass;
    ULONG Wrong = 0;
    ULONG Written = 0;
    BOOL Ran = TRUE;

    printf("\na frame: no primitive, 128 by 128 cleared to a colour, by the binner and the renderer...\n");
    fflush(stdout);
    for (Index = 0; Index < 4; Index += 1) {
        memset(&Bo[Index], 0, sizeof(Bo[Index])); Bo[Index].size = Sizes[Index];
        if (!DeviceIoControl(Device, IOCTL_BCMV3D_CREATE_BO, &Bo[Index], sizeof(Bo[Index]), &Bo[Index], sizeof(Bo[Index]),
                             &Returned, NULL)) {
            printf("no buffer of %lu bytes: error %lu\n", Sizes[Index], GetLastError());
            return 6;
        }

        Handles[Index] = Bo[Index].handle;
        if (Index == 0 || Index == 3) {
            memset(&Map, 0, sizeof(Map)); Map.handle = Bo[Index].handle;
            if (!DeviceIoControl(Device, IOCTL_BCMV3D_MMAP_BO, &Map, sizeof(Map), &Map, sizeof(Map), &Returned, NULL)) {
                printf("the buffer could not be mapped: error %lu\n", GetLastError());
                return 6;
            }

            if (Index == 0) {
                Lists = (PUCHAR)(ULONG_PTR)Map.offset;

            } else {
                Picture = (PULONG)(ULONG_PTR)Map.offset;
            }
        }
    }

    printf("lists at %08lx, tile memory %08lx, tile state %08lx, picture %08lx\n", Bo[0].offset, Bo[1].offset, Bo[2].offset,
           Bo[3].offset);
    for (Pass = 0; Pass < 2 && Ran; Pass += 1) {
        memset(Lists, 0, FRAME_LISTS_LENGTH);
        for (Index = 0; Index < 128 * 128; Index += 1) {
            Picture[Index] = 0xEEEEEEEE;
        }

        Frame.Lists = Bo[0].offset;
        Frame.TileAlloc = Bo[1].offset;
        Frame.Target = Bo[3].offset;
        Frame.Width = 128;
        Frame.Height = 128;
        Frame.Colour = Colours[Pass];
        FrameBuild(Lists, &Frame);
        memset(&Job, 0, sizeof(Job));
        Job.bcl_start = Bo[0].offset + FRAME_BCL_OFFSET;
        Job.bcl_end = Frame.BclEnd;
        Job.rcl_start = Bo[0].offset + FRAME_RCL_OFFSET;
        Job.rcl_end = Frame.RclEnd;
        Job.qma = Bo[1].offset;
        Job.qms = Sizes[1];
        Job.qts = Bo[2].offset;
        Job.bo_handles = (ULONGLONG)(ULONG_PTR)Handles;
        Job.bo_handle_count = 4;
        Ticks = GetTickCount();
        if (!DeviceIoControl(Device, IOCTL_BCMV3D_SUBMIT_CL, &Job, sizeof(Job), &Job, sizeof(Job), &Returned, NULL)) {
            printf("frame %lu: the job failed: error %lu (121: a list hung and the core was reset)\n", Pass + 1, GetLastError());
            Ran = FALSE;
        }

        Ticks = GetTickCount() - Ticks;
        Wrong = 0;
        Written = 0;
        for (Index = 0; Index < 128 * 128; Index += 1) {
            Wrong += Picture[Index] != Colours[Pass];
            Written += Picture[Index] != 0xEEEEEEEE;
        }

        printf("frame %lu: colour %08lx, pixels wrong %lu of 16384, written %lu, %lu ms\n", Pass + 1, Colours[Pass], Wrong,
               Written, Ticks);
        printf("picture  %08lx %08lx %08lx %08lx\n", Picture[0], Picture[127], Picture[64 * 128 + 64], Picture[16383]);
        Ran = Ran && Wrong == 0;
    }

    if (DeviceIoControl(Device, IOCTL_BCMV3D_GET_STATS, NULL, 0, &Stats, sizeof(Stats), &Returned, NULL)) {
        printf("frames %lu: binning lists %lu, rendering lists %lu; interrupts of the core %lu, status %08lx\n", Stats.ClJobs,
               Stats.BinJobs, Stats.RenderJobs, Stats.CoreInterrupts, Stats.LastCoreStatus);
        printf("binner given memory %lu times, resets %lu, stage %lu, errors of the memory unit %lu\n", Stats.Overflows,
               Stats.Resets, Stats.LastStage, Stats.MmuErrors);
        if (Stats.Resets != 0 || Stats.MmuErrors != 0) {
            printf("hung at: CT0CS %08lx CT1CS %08lx CT0CA %08lx CT1CA %08lx ERR_STAT %08lx\n", Stats.HungCs[0], Stats.HungCs[1],
                   Stats.HungCa[0], Stats.HungCa[1], Stats.HungErrStat);
            printf("memory unit: MMU_CTL %08lx, violation address %08lx\n", Stats.MmuStatus, Stats.MmuVioAddr);
        }
    }

    //
    // How fast the program reads a buffer of the core: every frame shown is read back.
    //

    {
        ULONG Sum = 0;

        Ticks = GetTickCount();
        for (Pass = 0; Pass < 400; Pass += 1) {
            for (Index = 0; Index < 128 * 128; Index += 1) {
                Sum += Picture[Index];
            }
        }

        Ticks = GetTickCount() - Ticks;
        printf("reading the picture 400 times (25 MB): %lu ms%s (sum %08lx)\n", Ticks,
               Ticks > 1000 ? ": SLOW, the buffer is read around the cache" : "", Sum);
    }

    printf("frame test: %s\n", Ran ? "PASSED" : "FAILED");
    return Ran ? 0 : 7;
}

static void PrintStats(HANDLE Device)
{
    BCMV3D_STATS Stats;
    DWORD Returned;

    if (!DeviceIoControl(Device, IOCTL_BCMV3D_GET_STATS, NULL, 0, &Stats, sizeof(Stats), &Returned, NULL)) {
        printf("no statistics: error %lu\n", GetLastError());
        return;
    }

    printf("interrupt connected %lu; interrupts of the hub %lu, of the core %lu\n", Stats.InterruptConnected, Stats.Interrupts,
           Stats.CoreInterrupts);
    printf("buffers now %lu, ever made %lu\n", Stats.Buffers, Stats.BuffersMade);
    printf("texture unit jobs %lu (%lu by interrupt, %lu by polling), last status %08lx\n", Stats.TfuJobs, Stats.TfuByInterrupt,
           Stats.TfuByPolling, Stats.LastStatus);
    printf("frames %lu: binning lists %lu, rendering lists %lu; last status %08lx, last stage %lu\n", Stats.ClJobs, Stats.BinJobs,
           Stats.RenderJobs, Stats.LastCoreStatus, Stats.LastStage);
    printf("binner given memory %lu times, resets %lu, errors of the memory unit %lu\n", Stats.Overflows, Stats.Resets,
           Stats.MmuErrors);
    printf("last hang: CT0CS %08lx CT1CS %08lx CT0CA %08lx CT1CA %08lx ERR_STAT %08lx\n", Stats.HungCs[0], Stats.HungCs[1],
           Stats.HungCa[0], Stats.HungCa[1], Stats.HungErrStat);
    printf("last error of the memory unit: MMU_CTL %08lx, violation address %08lx\n", Stats.MmuStatus, Stats.MmuVioAddr);
    printf("pages taken out of the data caches around jobs: %lu\n", Stats.SyncedPages);
}

int __cdecl main(int argc, char **argv)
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

    if (argc > 1 && _stricmp(argv[1], "stats") == 0) {
        PrintStats(Device);
        return 0;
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
    if (Info.Status == BCMV3D_READY && argc > 1 && _stricmp(argv[1], "test") == 0) {
        static const char *Results[] = {
            "PASSED: the core made the texture, and it is the picture",
            "the core does not answer",
            "no contiguous memory for the page table or the pictures",
            "the memory management unit did not finish its flush",
            "the texture unit never reported the job done",
            "the job ended and the texture is not the picture",
        };
        BCMV3D_TEST Test;

        printf("\nasking the core for its first job (page table, then a 16 by 4 texture)...\n");
        fflush(stdout);
        if (!DeviceIoControl(Device, IOCTL_BCMV3D_SELF_TEST, NULL, 0, &Test, sizeof(Test), &Returned, NULL)) {
            printf("the request failed: error %lu\n", GetLastError());
            return 1;
        }

        printf("test %lu: %s\n", Test.Status, Test.Status < 6 ? Results[Test.Status] : "?");
        printf("page table at %08lx, MMU_CTL %08lx, violation address %08lx\n", Test.PageTablePhysical, Test.MmuCtl,
               Test.MmuVioAddr);
        printf("TFU_CS %08lx -> %08lx, INT_STS %08lx, waited %lu us\n", Test.TfuCs[0], Test.TfuCs[1], Test.IntSts,
               Test.Microseconds);
        printf("pixels wrong %lu of 64, written %lu\n", Test.Mismatches, Test.Changed);
        printf("picture  %08lx %08lx %08lx %08lx\n", Test.Source[0], Test.Source[1], Test.Source[2], Test.Source[3]);
        printf("texture  %08lx %08lx %08lx %08lx\n", Test.Target[0], Test.Target[1], Test.Target[2], Test.Target[3]);
        if (Test.Status != BCMV3D_TEST_PASSED) {
            return 3;
        }

        Returned = (DWORD)BufferTest(Device);
        return Returned != 0 ? (int)Returned : FrameTest(Device);
    }

    CloseHandle(Device);
    return Info.Status == BCMV3D_READY ? 0 : 2;
}
