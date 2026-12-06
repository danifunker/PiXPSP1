/*++

Module Name:

    efivdeo.h

Abstract:

    The display controller of a machine with UEFI firmware (ARM64): the frame
    buffer the firmware's graphics output protocol left, as the kernel enters
    it in the hardware description of the registry
    (ntos\config\arm64\initarm64.c, which has the same structure: the two are
    kept alike by hand). A component's configuration data, as jazzvdeo.h's
    and bcmvdeo.h's: a version and a revision, then the device's own.

--*/

#ifndef _EFIVDEO_
#define _EFIVDEO_

#define EFI_VIDEO_IDENTIFIER "UEFI Frame Buffer"
#define EFI_VIDEO_BUS_IDENTIFIER "UEFI-Internal Bus"

typedef struct _EFI_VIDEO_CONFIGURATION_DATA {
    USHORT Version;
    USHORT Revision;
    ULONG Width;
    ULONG Height;
    ULONG PixelsPerScanLine;
    ULONG RedMask;
    ULONG GreenMask;
    ULONG BlueMask;
    ULONG Reserved;
    ULONGLONG FrameBase;
    ULONGLONG FrameSize;
} EFI_VIDEO_CONFIGURATION_DATA, *PEFI_VIDEO_CONFIGURATION_DATA;

#endif // _EFIVDEO_
