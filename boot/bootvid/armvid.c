/*++

Module Name:

    armvid.c

Abstract:

    The boot video driver of ARM: XP's bootvid (bootvid.c, vga.c), whose
    640x480 16 color VGA the kernel's boot screen draws on, over the linear
    frame buffer the firmware of the Pi set up (the VideoCore's, 32 or 16 bits
    per pixel). The 640x480 screen is kept as palette indices in a shadow
    buffer and shown centered on the frame buffer, enlarged by the largest
    whole factor that fits: a palette change redraws it, as a VGA's palette
    changes the colors on its screen. Text, scrolling, the preserved row,
    bitmaps (4 bits per pixel, RLE4) and the buffer blits behave as vga.c's,
    whose logic this module keeps; the font is bootdata.c's.

    The frame buffer is described in the ARC configuration tree, as PINT's
    firmware builds it: the display controller ("BCM2835 VideoCore", its
    frame base, line pitch, pixel size and component order) and its monitor
    (the resolution). VidInitialize reads it through the loader block.

    On ARM64 and RISC-V the frame buffer is the one the firmware's graphics output
    protocol left: the loader block describes it (32 bits a pixel, with
    masks that say where a pixel keeps each colour), and the HAL has mapped
    it at its place in the HAL's range of addresses.

Environment:

    Kernel mode, during boot.

--*/

#include <nthal.h>
#include <hal.h>
#include <arc.h>
#include "vga.h"

//
// The display controller data of PINT's firmware (drivers\bcmvideo\bcmvdeo.h).
//

#define BCM_VIDEO_IDENTIFIER "BCM2835 VideoCore"
#define BCM_PIXEL_ORDER_BGR 0
#define BCM_PIXEL_ORDER_RGB 1

typedef struct _BCM_VIDEO_CONFIGURATION_DATA {
    USHORT Version;
    USHORT Revision;
    ULONG ControlBase;
    ULONG ControlSize;
    ULONG FrameBase;
    ULONG FrameSize;
    ULONG BytesPerScanLine;
    USHORT BitsPerPixel;
    USHORT PixelOrder;
} BCM_VIDEO_CONFIGURATION_DATA, *PBCM_VIDEO_CONFIGURATION_DATA;

extern UCHAR FontData[];

//
// The loader block of the kernel, data the kernel exports: reached through
// its import (the kernel's ke.h, which hal.h brings in, declares it as the
// kernel's own, so a declaration as imported here would not take).
//

extern PLOADER_PARAMETER_BLOCK *__imp_KeLoaderBlock;
#define BvLoaderBlock (*__imp_KeLoaderBlock)

#define FONT_HEIGHT     13
#define STRING_HEIGHT   14
#define SCREEN_WIDTH    640
#define SCREEN_HEIGHT   480

//
// The shadow screen: one palette index a pixel, with the rows below the
// screen where vga.c preserves a row of text (PreserveRow).
//

static UCHAR Shadow[SCREEN_WIDTH * (SCREEN_HEIGHT + STRING_HEIGHT)];

typedef struct _RECT {
    ULONG x1;
    ULONG y1;
    ULONG x2;
    ULONG y2;
} RECT, *PRECT;

ULONG curr_x = 0;
ULONG curr_y = 0;
RECT ScrollRegion = {0, 0, 639, 479};
ULONG TextColor = 15;

//
// The frame buffer: its address, pitch in bytes, pixel size and order, its
// size, and where the screen is on it at what scale. The colors of the
// palette in the frame buffer's pixel format.
//

static PUCHAR FrameBuffer;
static ULONG FramePitch;
static ULONG FrameBpp;
static ULONG FrameOrder;
static ULONG FrameWidth;
static ULONG FrameHeight;
static ULONG Scale;
static ULONG OriginX;
static ULONG OriginY;
static ULONG Palette[16];

#if defined(_ARM64_) || defined(_RISCV64_)

static ULONG FrameMasks[3];

static ULONG
MaskValue (
    ULONG Mask,
    ULONG Value
    )

/*++

Routine Description:

    This function returns a colour component (8 bits) where a pixel keeps
    it, which the mask says.

--*/

{
    ULONG Shift;
    ULONG Bits;

    if (Mask == 0) {
        return 0;
    }

    for (Shift = 0; ((Mask >> Shift) & 1) == 0; Shift += 1) {
    }

    for (Bits = 0; (Bits < 8) && (((Mask >> (Shift + Bits)) & 1) != 0); Bits += 1) {
    }

    return ((Value >> (8 - Bits)) << Shift) & Mask;
}

#endif

static ULONG
PixelValue (
    ULONG Red,
    ULONG Green,
    ULONG Blue
    )

/*++

Routine Description:

    This function returns a color (8 bits a component) in the frame
    buffer's pixel format.

--*/

{
#if defined(_ARM64_) || defined(_RISCV64_)

    return MaskValue(FrameMasks[0], Red) |
           MaskValue(FrameMasks[1], Green) |
           MaskValue(FrameMasks[2], Blue);

#else

    if (FrameBpp == 16) {
        return ((Red >> 3) << 11) | ((Green >> 2) << 5) | (Blue >> 3);
    }

    if (FrameOrder == BCM_PIXEL_ORDER_RGB) {
        return 0xFF000000 | (Blue << 16) | (Green << 8) | Red;
    }

    return 0xFF000000 | (Red << 16) | (Green << 8) | Blue;

#endif
}

static VOID
ShowPixel (
    ULONG x,
    ULONG y
    )

/*++

Routine Description:

    This function draws a pixel of the shadow screen on the frame buffer, as
    a square of the scale's size.

--*/

{
    ULONG Color;
    ULONG i, j;
    PUCHAR Line;

    if ((FrameBuffer == NULL) || (y >= SCREEN_HEIGHT)) {
        return;
    }

    Color = Palette[Shadow[y * SCREEN_WIDTH + x] & 0xF];
    Line = FrameBuffer + (OriginY + y * Scale) * FramePitch;
    for (j = 0; j < Scale; j += 1) {
        if (FrameBpp == 16) {
            PUSHORT Pixel = (PUSHORT)Line + OriginX + x * Scale;
            for (i = 0; i < Scale; i += 1) {
                Pixel[i] = (USHORT)Color;
            }

        } else {
            PULONG Pixel = (PULONG)Line + OriginX + x * Scale;
            for (i = 0; i < Scale; i += 1) {
                Pixel[i] = Color;
            }
        }

        Line += FramePitch;
    }
}

static VOID
ShowRectangle (
    ULONG x1,
    ULONG y1,
    ULONG x2,
    ULONG y2
    )

/*++

Routine Description:

    This function draws a rectangle of the shadow screen (inclusive) on the
    frame buffer.

--*/

{
    ULONG x, y;

    for (y = y1; (y <= y2) && (y < SCREEN_HEIGHT); y += 1) {
        for (x = x1; (x <= x2) && (x < SCREEN_WIDTH); x += 1) {
            ShowPixel(x, y);
        }
    }
}

VOID
SetPixel (
    ULONG x,
    ULONG y,
    ULONG color
    )
{
    if ((x >= SCREEN_WIDTH) || (y >= SCREEN_HEIGHT)) {
        return;
    }

    Shadow[y * SCREEN_WIDTH + x] = (UCHAR)(color & 0xF);
    ShowPixel(x, y);
}

static VOID
SetPaletteEntryRGB (
    ULONG Index,
    RGBQUAD Rgb
    )
{
    Palette[Index & 0xF] = PixelValue(Rgb.rgbRed, Rgb.rgbGreen, Rgb.rgbBlue);
}

static VOID
InitPaletteWithTable (
    PRGBQUAD Table,
    ULONG Count
    )

/*++

Routine Description:

    This function loads the palette from a bitmap's color table and shows
    the screen in the new colors.

--*/

{
    ULONG i;

    if (Count > 16) {
        Count = 16;
    }

    for (i = 0; i < Count; i += 1) {
        SetPaletteEntryRGB(i, *Table++);
    }

    ShowRectangle(0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1);
}

static VOID
InitializePalette (
    VOID
    )

/*++

Routine Description:

    This function loads the palette of vga.c (6 bits a component, 0x00BBGGRR:
    vga.c writes the low byte to the DAC first, which takes red first).

--*/

{
    static const ULONG VgaPalette[16] = {
        0x00000000, 0x00000020, 0x00002000, 0x00002020,
        0x00200000, 0x00200020, 0x00202000, 0x00202020,
        0x00303030, 0x0000003f, 0x00003f00, 0x00003f3f,
        0x003f0000, 0x003f003f, 0x003f3f00, 0x003f3f3f,
    };
    ULONG i;
    ULONG Value;

    for (i = 0; i < 16; i += 1) {
        Value = VgaPalette[i];
        Palette[i] = PixelValue(((Value & 0x3F) * 255) / 63,
                                (((Value >> 8) & 0x3F) * 255) / 63,
                                (((Value >> 16) & 0x3F) * 255) / 63);
    }
}

static VOID
ClearFrameBuffer (
    VOID
    )

/*++

Routine Description:

    This function clears the whole frame buffer to black, the border around
    the screen included.

--*/

{
    ULONG y;

    if (FrameBuffer == NULL) {
        return;
    }

    for (y = 0; y < FrameHeight; y += 1) {
        RtlZeroMemory(FrameBuffer + y * FramePitch, FrameWidth * (FrameBpp / 8));
    }
}

BOOLEAN
VidInitialize (
    BOOLEAN SetMode
    )

/*++

Routine Description:

    This routine finds the frame buffer the firmware described in the
    configuration tree and, if asked, sets the screen up: the palette of the
    VGA, the screen cleared.

Arguments:

    SetMode - TRUE to initialize the screen.

Return Value:

    TRUE if the frame buffer is usable, FALSE otherwise.

--*/

{
#if defined(_ARM64_)
    PARM64_LOADER_BLOCK Block;
#elif defined(_RISCV64_)
    PRISCV64_LOADER_BLOCK Block;
#else
    PCONFIGURATION_COMPONENT_DATA Controller;
    PCONFIGURATION_COMPONENT_DATA Monitor;
    PBCM_VIDEO_CONFIGURATION_DATA VideoData;
    PMONITOR_CONFIGURATION_DATA MonitorData;
#endif
    ULONG ScaleX, ScaleY;

#if defined(_ARM64_) || defined(_RISCV64_)

    if (FrameBuffer == NULL) {
        if (BvLoaderBlock == NULL) {
            return FALSE;
        }

#if defined(_ARM64_)
        Block = &BvLoaderBlock->u.Arm64;
#else
        Block = &BvLoaderBlock->u.RiscV64;
#endif
        if ((Block->FrameBufferBase == 0) ||
            (Block->FrameBufferWidth < SCREEN_WIDTH) ||
            (Block->FrameBufferHeight < SCREEN_HEIGHT) ||
            (Block->FrameBufferPixelsPerScanLine < Block->FrameBufferWidth) ||
            (((ULONG64)Block->FrameBufferPixelsPerScanLine * Block->FrameBufferHeight * 4) >
                Block->FrameBufferSize) ||
            ((((ULONG64)Block->FrameBufferPixelsPerScanLine * Block->FrameBufferHeight * 4) +
              (Block->FrameBufferBase & (PAGE_SIZE - 1))) >     // (what the mode needs, as the HAL maps it:
                HAL_FRAME_BUFFER_MAXIMUM)) {                    //  a firmware may report all its video memory)

            return FALSE;
        }

        FramePitch = Block->FrameBufferPixelsPerScanLine * 4;
        FrameBpp = 32;
        FrameMasks[0] = Block->FrameBufferRedMask;
        FrameMasks[1] = Block->FrameBufferGreenMask;
        FrameMasks[2] = Block->FrameBufferBlueMask;
        FrameWidth = Block->FrameBufferWidth;
        FrameHeight = Block->FrameBufferHeight;
        ScaleX = FrameWidth / SCREEN_WIDTH;
        ScaleY = FrameHeight / SCREEN_HEIGHT;
        Scale = (ScaleX < ScaleY) ? ScaleX : ScaleY;
        OriginX = (FrameWidth - SCREEN_WIDTH * Scale) / 2;
        OriginY = (FrameHeight - SCREEN_HEIGHT * Scale) / 2;

        //
        // The HAL mapped the frame buffer in its range when it initialized
        // its own display output, which was before this.
        //

        FrameBuffer = (PUCHAR)(HAL_FRAME_BUFFER_VA + (Block->FrameBufferBase & (PAGE_SIZE - 1)));
    }

#else

    if (FrameBuffer == NULL) {
        if ((BvLoaderBlock == NULL) || (BvLoaderBlock->ConfigurationRoot == NULL)) {
            return FALSE;
        }

        Controller = KeFindConfigurationEntry(BvLoaderBlock->ConfigurationRoot,
                                              ControllerClass,
                                              DisplayController,
                                              NULL);

        if ((Controller == NULL) ||
            (Controller->ComponentEntry.Identifier == NULL) ||
            (strcmp(Controller->ComponentEntry.Identifier, BCM_VIDEO_IDENTIFIER) != 0) ||
            (Controller->ConfigurationData == NULL) ||
            ((Monitor = Controller->Child) == NULL) ||
            (Monitor->ConfigurationData == NULL)) {
            return FALSE;
        }

        VideoData = (PBCM_VIDEO_CONFIGURATION_DATA)Controller->ConfigurationData;
        MonitorData = (PMONITOR_CONFIGURATION_DATA)Monitor->ConfigurationData;
        if (((VideoData->BitsPerPixel != 32) && (VideoData->BitsPerPixel != 16)) ||
            (MonitorData->HorizontalResolution < SCREEN_WIDTH) ||
            (MonitorData->VerticalResolution < SCREEN_HEIGHT)) {
            return FALSE;
        }

        FramePitch = VideoData->BytesPerScanLine;
        FrameBpp = VideoData->BitsPerPixel;
        FrameOrder = VideoData->PixelOrder;
        FrameWidth = MonitorData->HorizontalResolution;
        FrameHeight = MonitorData->VerticalResolution;
        ScaleX = FrameWidth / SCREEN_WIDTH;
        ScaleY = FrameHeight / SCREEN_HEIGHT;
        Scale = (ScaleX < ScaleY) ? ScaleX : ScaleY;
        OriginX = (FrameWidth - SCREEN_WIDTH * Scale) / 2;
        OriginY = (FrameHeight - SCREEN_HEIGHT * Scale) / 2;

        //
        // The frame buffer is in the memory the kernel maps at KSEG0, as the
        // HAL reaches it.
        //

        FrameBuffer = (PUCHAR)(KSEG0_BASE | VideoData->FrameBase);
    }

#endif

    if (SetMode) {
        curr_x = curr_y = 0;
        InitializePalette();
        RtlZeroMemory(Shadow, sizeof(Shadow));
        ClearFrameBuffer();
    }

    return TRUE;
}

VOID
VidResetDisplay (
    BOOLEAN SetMode
    )

/*++

Routine Description:

    This routine resets the screen: the palette of the VGA, the screen
    cleared to color 0.

--*/

{
    UNREFERENCED_PARAMETER(SetMode);

    curr_x = curr_y = 0;
    InitializePalette();
    RtlZeroMemory(Shadow, sizeof(Shadow));
    ClearFrameBuffer();
}

VOID
VidSolidColorFill (
    ULONG x1,
    ULONG y1,
    ULONG x2,
    ULONG y2,
    ULONG color
    )

/*++

Routine Description:

    This routine fills a rectangle (inclusive) with a palette index.

--*/

{
    ULONG y;

    if ((x2 >= SCREEN_WIDTH) || (y2 >= SCREEN_HEIGHT) || (x1 > x2) || (y1 > y2)) {
        return;
    }

    for (y = y1; y <= y2; y += 1) {
        RtlFillMemory(&Shadow[y * SCREEN_WIDTH + x1], x2 - x1 + 1, (UCHAR)(color & 0xF));
    }

    ShowRectangle(x1, y1, x2, y2);
}

static VOID
DisplayCharacter (
    UCHAR c,
    ULONG x,
    ULONG y,
    ULONG fore_color,
    ULONG back_color
    )
{
    ULONG i, j;
    ULONG xx, yy;
    PUCHAR BitPattern = &FontData[(int)c * FONT_HEIGHT];

    yy = y;
    for (j = 0; j < FONT_HEIGHT; j++) {
        xx = x;
        for (i = 128; i > 0; i >>= 1) {
            if (i & *BitPattern) {
                SetPixel(xx, yy, fore_color);
            } else if (back_color < 16) {
                SetPixel(xx, yy, back_color);
            }

            xx++;
        }

        BitPattern++;
        yy++;
    }
}

ULONG
VidSetTextColor (
    ULONG Color
    )

/*++

Routine Description:

    Modifies the text drawing color.

Return Value:

    The previous text color.

--*/

{
    ULONG ulRet = TextColor;

    TextColor = Color;
    return ulRet;
}

static VOID
VgaScroll (
    ULONG CharHeight
    )

/*++

Routine Description:

    This routine scrolls the scroll region up by a line of text.

--*/

{
    ULONG y;
    ULONG Width = ScrollRegion.x2 - ScrollRegion.x1 + 1;

    for (y = ScrollRegion.y1; y + CharHeight <= ScrollRegion.y2; y += 1) {
        RtlMoveMemory(&Shadow[y * SCREEN_WIDTH + ScrollRegion.x1],
                      &Shadow[(y + CharHeight) * SCREEN_WIDTH + ScrollRegion.x1],
                      Width);
    }

    ShowRectangle(ScrollRegion.x1, ScrollRegion.y1, ScrollRegion.x2, ScrollRegion.y2);
}

static VOID
PreserveRow (
    ULONG y,
    ULONG CharHeight,
    BOOLEAN bRestore
    )

/*++

Routine Description:

    This routine saves a row of text below the screen, or restores it, as
    vga.c keeps it in the video memory past line 480.

--*/

{
    PUCHAR Row = &Shadow[y * SCREEN_WIDTH];
    PUCHAR Save = &Shadow[SCREEN_HEIGHT * SCREEN_WIDTH];

    if (bRestore) {
        RtlMoveMemory(Row, Save, CharHeight * SCREEN_WIDTH);
        ShowRectangle(0, y, SCREEN_WIDTH - 1, y + CharHeight - 1);
    } else {
        RtlMoveMemory(Save, Row, CharHeight * SCREEN_WIDTH);
    }
}

VOID
VidDisplayString (
    PUCHAR str
    )

/*++

Routine Description:

    This routine displays a string in the scroll region at the current
    position, as vga.c does.

--*/

{
    static BOOLEAN bRestore = FALSE;

    while (*str) {
        switch(*str) {
        case '\n':
            curr_y += STRING_HEIGHT;
            if (curr_y >= ScrollRegion.y2) {
                VgaScroll(STRING_HEIGHT);
                curr_y = curr_y - STRING_HEIGHT;
                PreserveRow(curr_y, STRING_HEIGHT, TRUE);
            }

            curr_x = ScrollRegion.x1;
            PreserveRow(curr_y, STRING_HEIGHT, FALSE);
            break;

        case '\r':
            curr_x = ScrollRegion.x1;
            if (*(str+1) != '\n') {
                bRestore = TRUE;
            }

            break;

        default:
            if (bRestore) {
                PreserveRow(curr_y, STRING_HEIGHT, TRUE);
                bRestore = FALSE;
            }

            DisplayCharacter(*str, curr_x, curr_y, TextColor, 16);
            curr_x += 8;
            if (curr_x > ScrollRegion.x2) {
                curr_y += STRING_HEIGHT;
                if (curr_y > ScrollRegion.y2) {
                    VgaScroll(STRING_HEIGHT);
                    curr_y = curr_y - STRING_HEIGHT;
                    PreserveRow(curr_y, STRING_HEIGHT, TRUE);
                }

                curr_x = ScrollRegion.x1;
            }
        }

        str++;
    }
}

VOID
VidDisplayStringXY (
    PUCHAR s,
    ULONG x,
    ULONG y,
    BOOLEAN Transparent
    )

/*++

Routine Description:

    This routine displays a string at a position, in color 12 on color 14
    or on what is there.

--*/

{
    while (*s) {
        DisplayCharacter(*s, x, y, 12, Transparent ? 16 : 14);
        s++;
        x += 8;
    }
}

static VOID
BitBlt (
    ULONG x,
    ULONG y,
    ULONG width,
    ULONG height,
    PUCHAR Buffer,
    ULONG bpp,
    LONG ScanWidth
    )

/*++

Routine Description:

    This routine draws a bitmap of 4 bits a pixel (high nibble first), or of
    1 bit a pixel (most significant bit first, set bits in color 15), its
    first scan line at Buffer and the next ScanWidth bytes on.

--*/

{
    ULONG i, j;
    ULONG Color;
    PUCHAR Line;

    for (j = 0; j < height; j += 1) {
        if (y + j >= SCREEN_HEIGHT) {
            break;
        }

        Line = Buffer + (LONG)j * ScanWidth;
        for (i = 0; i < width; i += 1) {
            if (x + i >= SCREEN_WIDTH) {
                break;
            }

            if (bpp == 4) {
                Color = (i & 1) ? (Line[i >> 1] & 0x0F) : (Line[i >> 1] >> 4);
            } else {
                Color = (Line[i >> 3] & (0x80 >> (i & 7))) ? 15 : 0;
            }

            Shadow[(y + j) * SCREEN_WIDTH + x + i] = (UCHAR)Color;
        }
    }

    ShowRectangle(x, y, x + width - 1, y + height - 1);
}

static VOID
RleBitBlt (
    ULONG x,
    ULONG y,
    ULONG width,
    ULONG height,
    PUCHAR Buffer
    )

/*++

Routine Description:

    This routine draws a bitmap compressed with BI_RLE4, as vga.c does.

--*/

{
    BOOLEAN Done = FALSE;
    PUCHAR p = Buffer;
    ULONG RunLength;
    LONG RunExtra;
    ULONG cx, cy;
    ULONG Color1, Color2;

    cx = x;
    cy = y + height - 1;
    while (!Done) {
        if (*p) {
            RunLength = (ULONG) *p++;
            if ((cx + RunLength) > (x + width)) {
                RunLength -= (cx + RunLength) - (width + x);
            }

            Color1 = (*p   & 0xf0) >> 4;
            Color2 = (*p++ & 0x0f);
            while (RunLength > 1) {
                SetPixel(cx++, cy, Color1);
                SetPixel(cx++, cy, Color2);
                RunLength -= 2;
            }

            if (RunLength) {
                SetPixel(cx, cy, Color1);
                cx++;
            }

        } else {
            p++;
            switch (*p) {
            case 0:  cx = x;
                     cy--;
                     p++;
                     break;

            case 1:  Done = TRUE;
                     p++;
                     break;

            case 2:  p++;
                     cx += (ULONG) *p++;
                     cy -= (ULONG) *p++;
                     break;

            default: RunLength = (ULONG) *p++;
                     if ((cx + RunLength) > (x + width)) {
                         RunExtra = (cx + RunLength) - (width + x);
                         RunLength -= RunExtra;
                     } else {
                         RunExtra = 0;
                     }

                     while (RunLength > 1) {
                         Color1 = (*p   & 0xf0) >> 4;
                         Color2 = (*p++ & 0x0f);
                         SetPixel(cx++, cy, Color1);
                         SetPixel(cx++, cy, Color2);
                         RunLength -= 2;
                     }

                     if (RunLength) {
                         Color1 = (*p++ & 0xf0) >> 4;
                         SetPixel(cx++, cy, Color1);
                         RunExtra--;
                     }

                     while (RunExtra > 0) {
                         p++;
                         RunExtra -= 2;
                     }

                     if ((ULONG_PTR)p & 1) p++;
                     break;
            }
        }
    }
}

VOID
VidBitBlt (
    PUCHAR Buffer,
    ULONG x,
    ULONG y
    )

/*++

Routine Description:

    This routine displays a bitmap resource (a BITMAPINFOHEADER, its color
    table, the bits) at a position, the palette taken from its color table.

--*/

{
    PBITMAPINFOHEADER bih;
    PRGBQUAD Colors;
    LONG lDelta;
    PUCHAR pBuffer;
    LONG cbScanLine;

    bih = (PBITMAPINFOHEADER) Buffer;
    Colors = (PRGBQUAD)(((PUCHAR)bih) + bih->biSize);
    InitPaletteWithTable(Colors, bih->biClrUsed ? bih->biClrUsed : 16);

    if ((bih->biBitCount * bih->biPlanes) <= 4) {
        cbScanLine = (((bih->biWidth * bih->biBitCount) + 31) & ~31) >> 3;
        pBuffer = (PUCHAR)(Buffer + sizeof(BITMAPINFOHEADER) + 64);
        if (bih->biCompression == BI_RLE4) {
            if (bih->biWidth && bih->biHeight) {
                RleBitBlt(x, y, bih->biWidth, bih->biHeight, pBuffer);
            }

        } else {
            if (bih->biHeight < 0) {
                lDelta = cbScanLine;
                bih->biHeight = -bih->biHeight;
            } else {
                pBuffer += cbScanLine * (bih->biHeight - 1);
                lDelta = -cbScanLine;
            }

            if (bih->biWidth && bih->biHeight) {
                BitBlt(x, y, bih->biWidth, bih->biHeight, pBuffer, bih->biBitCount, lDelta);
            }
        }
    }
}

VOID
VidScreenToBufferBlt (
    PUCHAR Buffer,
    ULONG x,
    ULONG y,
    ULONG width,
    ULONG height,
    ULONG lDelta
    )

/*++

Routine Description:

    This routine copies a rectangle of the screen to a buffer, 4 bits a
    pixel, high nibble first, lDelta bytes a scan line.

--*/

{
    ULONG i, j;
    UCHAR Color;
    PUCHAR Line;

    RtlZeroMemory(Buffer, lDelta * height);
    for (j = 0; (j < height) && (y + j < SCREEN_HEIGHT); j += 1) {
        Line = Buffer + j * lDelta;
        for (i = 0; (i < width) && (x + i < SCREEN_WIDTH); i += 1) {
            Color = Shadow[(y + j) * SCREEN_WIDTH + x + i];
            if (i & 1) {
                Line[i >> 1] |= Color;
            } else {
                Line[i >> 1] |= (UCHAR)(Color << 4);
            }
        }
    }
}

VOID
VidBufferToScreenBlt (
    PUCHAR Buffer,
    ULONG x,
    ULONG y,
    ULONG width,
    ULONG height,
    ULONG lDelta
    )

/*++

Routine Description:

    This routine copies a buffer VidScreenToBufferBlt filled to the screen.

--*/

{
    if (width && height) {
        BitBlt(x, y, width, height, Buffer, 4, lDelta);
    }
}

VOID
VidSetScrollRegion (
    ULONG x1,
    ULONG y1,
    ULONG x2,
    ULONG y2
    )

/*++

Routine Description:

    This routine sets the region text scrolls in; x1 and x2 are multiples
    of 8 (x2 + 1).

--*/

{
    ScrollRegion.x1 = x1;
    ScrollRegion.y1 = y1;
    ScrollRegion.x2 = x2;
    ScrollRegion.y2 = y2;
    curr_x = ScrollRegion.x1;
    curr_y = ScrollRegion.y1;
}

VOID
VidCleanUp (
    VOID
    )

/*++

Routine Description:

    This routine is called when the boot driver has lost ownership of the
    display: the frame buffer needs no state put back.

--*/

{
    return;
}
