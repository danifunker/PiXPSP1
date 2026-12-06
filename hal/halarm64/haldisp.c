/*++

Module Name:

    haldisp.c

Abstract:

    The display output of the ARM64 HAL: the 32-bit port's jxdisp.c (the
    Jazz HAL's, over a linear frame buffer) on the frame buffer the
    firmware's graphics output protocol left, which the loader describes in
    the loader block (its address and size, the resolution, the pixels of a
    scan line and where a pixel keeps each colour; 32 bits a pixel).

    The frame buffer is mapped at its place in the HAL's range of addresses
    (HAL_FRAME_BUFFER_VA), where the boot video driver finds it too. The
    text is the OEM font's the loader read. What is displayed is echoed to
    the serial port.

Environment:

    Kernel mode

--*/

#include "halp.h"
#include "string.h"

BOOLEAN
HalpInitializeDisplay0 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    );

BOOLEAN
HalpInitializeDisplay1 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    );

#if defined(ALLOC_PRAGMA)

#pragma alloc_text(INIT, HalpInitializeDisplay0)
#pragma alloc_text(INIT, HalpInitializeDisplay1)

#endif

static
VOID
HalpDisplayCharacter (
    IN UCHAR Character
    );

static
VOID
HalpOutputCharacter (
    IN PUCHAR Glyph
    );

//
// Define display variables.
//

static ULONG HalpBytesPerRow;
static ULONG HalpCharacterHeight;
static ULONG HalpCharacterWidth;
static ULONG HalpColumn;
static ULONG HalpDisplayText;
static ULONG HalpDisplayWidth;
static POEM_FONT_FILE_HEADER HalpFontHeader;
static ULONG HalpRow;
static ULONG HalpScrollLength;
static ULONG HalpScrollLine;

static BOOLEAN HalpDisplayOwnedByHal;
static KSPIN_LOCK HalpDisplayAdapterLock;

static PULONG HalpFrameBuffer;
static ULONG HalpFramePitch;
static ULONG HalpFrameWidth;
static ULONG HalpFrameHeight;
static ULONG HalpForeground;
static ULONG HalpBackground;


static
ULONG
HalpColor (
    IN PARM64_LOADER_BLOCK Block,
    IN ULONG Red,
    IN ULONG Green,
    IN ULONG Blue
    )

/*++

Routine Description:

    Returns a colour (8 bits a component) as a pixel of the frame buffer,
    whose masks say where each component is.

--*/

{

    ULONG Masks[3];
    ULONG Values[3];
    ULONG Pixel = 0;
    ULONG Shift;
    ULONG Bits;
    ULONG Mask;
    ULONG i;

    Masks[0] = Block->FrameBufferRedMask;
    Masks[1] = Block->FrameBufferGreenMask;
    Masks[2] = Block->FrameBufferBlueMask;
    Values[0] = Red;
    Values[1] = Green;
    Values[2] = Blue;
    for (i = 0; i < 3; i += 1) {
        Mask = Masks[i];
        if (Mask == 0) {
            continue;
        }

        for (Shift = 0; ((Mask >> Shift) & 1) == 0; Shift += 1) {
        }

        for (Bits = 0; (Bits < 8) && (((Mask >> (Shift + Bits)) & 1) != 0); Bits += 1) {
        }

        Pixel |= ((Values[i] >> (8 - Bits)) << Shift) & Mask;
    }

    return Pixel;
}


static
VOID
HalpClearDisplay (
    VOID
    )

{

    PULONG Destination;
    ULONG x;
    ULONG y;

    for (y = 0; y < HalpFrameHeight; y += 1) {
        Destination = HalpFrameBuffer + y * HalpFramePitch;
        for (x = 0; x < HalpFrameWidth; x += 1) {
            Destination[x] = HalpBackground;
        }
    }

    HalpColumn = 0;
    HalpRow = 0;
}


BOOLEAN
HalpInitializeDisplay0 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    This routine maps the frame buffer the firmware left, computes the
    character output parameters for the OEM font and clears the screen.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

Return Value:

    If the video was successfully initialized, then a value of TRUE is
    returned. Otherwise, a value of FALSE is returned: the machine has no
    display the firmware drives as a frame buffer, and the output goes to
    the serial port alone.

--*/

{

    PARM64_LOADER_BLOCK Block = &LoaderBlock->u.Arm64;
    POEM_FONT_FILE_HEADER FontHeader;
    PVOID Frame;

    KeInitializeSpinLock(&HalpDisplayAdapterLock);

    //
    // N.B. The font information suppled by the OS Loader is used during phase
    //      0 initialization. During phase 1 initialization, a pool buffer is
    //      allocated and the font information is copied from the OS Loader
    //      heap into pool.
    //

    FontHeader = (POEM_FONT_FILE_HEADER)LoaderBlock->OemFontFile;
    if ((FontHeader == NULL) ||
        (FontHeader->PixelWidth == 0) ||
        (FontHeader->PixelHeight == 0) ||
        (Block->FrameBufferBase == 0) ||
        (Block->FrameBufferWidth < FontHeader->PixelWidth) ||
        (Block->FrameBufferHeight < FontHeader->PixelHeight) ||
        (Block->FrameBufferPixelsPerScanLine < Block->FrameBufferWidth) ||
        (((ULONG64)Block->FrameBufferPixelsPerScanLine * Block->FrameBufferHeight * sizeof(ULONG)) >
            Block->FrameBufferSize)) {

        return FALSE;
    }

    Frame = HalpMapFrameBuffer(Block->FrameBufferBase, Block->FrameBufferSize);
    if (Frame == NULL) {
        return FALSE;
    }

    HalpFontHeader = FontHeader;
    HalpBytesPerRow = (FontHeader->PixelWidth + 7) / 8;
    HalpCharacterHeight = FontHeader->PixelHeight;
    HalpCharacterWidth = FontHeader->PixelWidth;

    HalpFramePitch = Block->FrameBufferPixelsPerScanLine;
    HalpFrameWidth = Block->FrameBufferWidth;
    HalpFrameHeight = Block->FrameBufferHeight;
    HalpForeground = HalpColor(Block, 0xff, 0xff, 0xff);
    HalpBackground = HalpColor(Block, 0x00, 0x00, 0xaa);

    //
    // Compute character output display parameters.
    //

    HalpDisplayText = HalpFrameHeight / HalpCharacterHeight;
    HalpScrollLine = HalpFramePitch * HalpCharacterHeight;
    HalpScrollLength = HalpScrollLine * (HalpDisplayText - 1);
    HalpDisplayWidth = HalpFrameWidth / HalpCharacterWidth;

    HalpFrameBuffer = (PULONG)Frame;
    HalpClearDisplay();
    HalpDisplayOwnedByHal = TRUE;
    return TRUE;
}


BOOLEAN
HalpInitializeDisplay1 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    This routine allocates pool for the OEM font file and copies the font
    information from the OS Loader heap into the allocated pool.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

Return Value:

    If the initialization is successfully completed, than a value of TRUE
    is returned. Otherwise, a value of FALSE is returned.

--*/

{

    PVOID FontHeader;

    UNREFERENCED_PARAMETER(LoaderBlock);

    if (HalpFontHeader == NULL) {
        return TRUE;
    }

    FontHeader = ExAllocatePoolWithTag(NonPagedPool, HalpFontHeader->FileSize, 'tnoF');
    if (FontHeader == NULL) {
        return FALSE;
    }

    RtlMoveMemory(FontHeader, HalpFontHeader, HalpFontHeader->FileSize);
    HalpFontHeader = (POEM_FONT_FILE_HEADER)FontHeader;
    return TRUE;
}


VOID
HalAcquireDisplayOwnership (
    IN PHAL_RESET_DISPLAY_PARAMETERS  ResetDisplayParameters
    )

/*++

Routine Description:

    This routine switches ownership of the display away from the HAL to
    the system display driver. Once ownership has passed to the system
    display driver any attempts to output messages using HalDisplayString
    must result in ownership of the display reverting to the HAL and the
    display reinitialized for use by the HAL.

Arguments:

    ResetDisplayParameters - if non-NULL the address of a function
    the hal can call to reset the video card. Not used: the frame buffer
    is the firmware's, in the mode the firmware set.

--*/

{

    UNREFERENCED_PARAMETER(ResetDisplayParameters);

    HalpDisplayOwnedByHal = FALSE;
}


VOID
HalDisplayString (
    IN PUCHAR String
    )

/*++

Routine Description:

    This routine displays a character string on the display screen, and on
    the serial port.

Arguments:

    String - Supplies a pointer to the characters that are to be displayed.

--*/

{

    KIRQL OldIrql;

    //
    // Raise IRQL to the highest level and acquire the display adapter lock,
    // so the output is not interleaved.
    //

    KeRaiseIrql(HIGH_LEVEL, &OldIrql);
    KiAcquireSpinLock(&HalpDisplayAdapterLock);

    HalpSerialOutput((PCHAR)String);

    if (HalpFrameBuffer != NULL) {

        //
        // If ownership of the display has been switched to the system
        // display driver, then reinitialize the display and revert
        // ownership to the HAL.
        //

        if (HalpDisplayOwnedByHal == FALSE) {
            HalpClearDisplay();
            HalpDisplayOwnedByHal = TRUE;
        }

        while (*String != 0) {
            HalpDisplayCharacter(*String++);
        }
    }

    KiReleaseSpinLock(&HalpDisplayAdapterLock);
    KeLowerIrql(OldIrql);
}


static
VOID
HalpDisplayCharacter (
    IN UCHAR Character
    )

/*++

Routine Description:

    This routine displays a character at the current x and y positions in
    the frame buffer. If a newline is encounter, then the frame buffer is
    scrolled. If characters extend below the end of line, then they are not
    displayed.

Arguments:

    Character - Supplies a character to be displayed.

--*/

{

    PULONG Destination;
    ULONG Index;

    if (Character == '\n') {
        HalpColumn = 0;
        if (HalpRow < (HalpDisplayText - 1)) {
            HalpRow += 1;

        } else {
            RtlMoveMemory((PVOID)HalpFrameBuffer,
                          (PVOID)(HalpFrameBuffer + HalpScrollLine),
                          HalpScrollLength * sizeof(ULONG));

            Destination = HalpFrameBuffer + HalpScrollLength;
            for (Index = 0; Index < HalpScrollLine; Index += 1) {
                *Destination++ = HalpBackground;
            }
        }

    } else if (Character == '\r') {
        HalpColumn = 0;

    } else {
        if ((Character < HalpFontHeader->FirstCharacter) ||
            (Character > HalpFontHeader->LastCharacter)) {
            Character = HalpFontHeader->DefaultCharacter;
        }

        Character -= HalpFontHeader->FirstCharacter;
        HalpOutputCharacter((PUCHAR)HalpFontHeader + HalpFontHeader->Map[Character].Offset);
    }
}


VOID
HalQueryDisplayParameters (
    OUT PULONG WidthInCharacters,
    OUT PULONG HeightInLines,
    OUT PULONG CursorColumn,
    OUT PULONG CursorRow
    )

/*++

Routine Description:

    This routine return information about the display area and current
    cursor position.

--*/

{

    *WidthInCharacters = HalpDisplayWidth;
    *HeightInLines = HalpDisplayText;
    *CursorColumn = HalpColumn;
    *CursorRow = HalpRow;
}


VOID
HalSetDisplayParameters (
    IN ULONG CursorColumn,
    IN ULONG CursorRow
    )

/*++

Routine Description:

    This routine set the current cursor position on the display area.

--*/

{

    if (CursorColumn > HalpDisplayWidth) {
        CursorColumn = HalpDisplayWidth;
    }

    if ((HalpDisplayText != 0) && (CursorRow > (HalpDisplayText - 1))) {
        CursorRow = HalpDisplayText - 1;
    }

    HalpColumn = CursorColumn;
    HalpRow = CursorRow;
}


static
VOID
HalpOutputCharacter (
    IN PUCHAR Glyph
    )

/*++

Routine Description:

    This routine insert a set of pixels into the display at the current x
    cursor position. If the current x cursor position is at the end of the
    line, then a newline is displayed before the specified character.

Arguments:

    Glyph - Supplies a pointer to the glyph bitmap to be displayed.

--*/

{

    PULONG Destination;
    ULONG FontValue;
    ULONG I;
    ULONG J;

    if (HalpColumn == HalpDisplayWidth) {
        HalpDisplayCharacter('\n');
    }

    Destination = HalpFrameBuffer +
                (HalpRow * HalpScrollLine) + (HalpColumn * HalpCharacterWidth);

    for (I = 0; I < HalpCharacterHeight; I += 1) {
        FontValue = 0;
        for (J = 0; J < HalpBytesPerRow; J += 1) {
            FontValue |= *(Glyph + (J * HalpCharacterHeight)) << (24 - (J * 8));
        }

        Glyph += 1;
        for (J = 0; J < HalpCharacterWidth ; J += 1) {
            *Destination++ = (FontValue >> 31) ? HalpForeground : HalpBackground;
            FontValue <<= 1;
        }

        Destination += (HalpFramePitch - HalpCharacterWidth);
    }

    HalpColumn += 1;
}
