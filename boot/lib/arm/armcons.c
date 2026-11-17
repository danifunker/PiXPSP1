/*++

Module Name:

    armcons.c

Abstract:

    The console of the loader on the ARC firmware of ARM: the routines the
    loader's menus take from the PC's BIOS on x86 (and from its emulation on
    IA64), on the ARC console (bldrarm.h).

    Keys: the ARC console sends a key that is not a character as CSI (0x9B)
    and a letter (A to D the arrows, H Home, K End, ? Page Up, / Page Down,
    @ Insert, P Delete), and a function key as CSI O and a letter (F1 to F10:
    P Q w x t u q r p M), as PINT's firmware keyboard does; BlGetKey returns
    the BIOS's code of the key, as the loader compares.

--*/

#include "bldr.h"
#include "bldrarm.h"
#include "stdio.h"
#include "string.h"

#define ASCII_CSI   0x9B
#define ASCII_ESC   0x1B

static UCHAR
BlpReadConsoleByte (
    VOID
    )

/*++

Routine Description:

    This function waits for a byte of the console input and returns it.

--*/

{
    UCHAR Byte;
    ULONG Count;

    do {
        ArcRead(BlConsoleInDeviceId, &Byte, 1, &Count);
    } while (Count == 0);

    return Byte;
}

ULONG
BlGetKey (
    VOID
    )

/*++

Routine Description:

    This function returns a key pressed on the console, if one was: its
    character, or the BIOS's code of a key that is not a character.

Return Value:

    The key, or zero if none was pressed.

--*/

{
    static const UCHAR FunctionKeys[] = "PQwxtuqrpM";
    static const ULONG FunctionCodes[] = {
        F1_KEY, F2_KEY, F3_KEY, 0x3E00, F5_KEY, F6_KEY, F7_KEY, F8_KEY, 0x4300, F10_KEY
    };
    UCHAR Byte;
    PCHAR Function;

    if (ArcGetReadStatus(BlConsoleInDeviceId) != ESUCCESS) {
        return 0;
    }

    Byte = BlpReadConsoleByte();
    switch (Byte) {
    case ASCII_ESC:
        return ESCAPE_KEY;

    case '\r':
        return ENTER_KEY;

    case '\b':
        return BKSP_KEY;

    case '\t':
        return TAB_KEY;

    case ASCII_CSI:
        Byte = BlpReadConsoleByte();
        switch (Byte) {
        case 'A': return UP_ARROW;
        case 'B': return DOWN_ARROW;
        case 'C': return RIGHT_KEY;
        case 'D': return LEFT_KEY;
        case 'H': return HOME_KEY;
        case 'K': return END_KEY;
        case '?': return 0x4900;            // page up
        case '/': return 0x5100;            // page down
        case '@': return INS_KEY;
        case 'P': return DEL_KEY;
        case 'O':
            Byte = BlpReadConsoleByte();
            Function = strchr(FunctionKeys, Byte);
            if ((Function != NULL) && (Byte != 0)) {
                return FunctionCodes[Function - (PCHAR)FunctionKeys];
            }

            return 0;

        default:
            return 0;
        }

    default:
        return Byte;
    }
}

VOID
TextGetCursorPosition (
    OUT PULONG X,
    OUT PULONG Y
    )

/*++

Routine Description:

    This function returns the position of the console's cursor, from zero.

--*/

{
    PARC_DISPLAY_STATUS Status;

    Status = ArcGetDisplayStatus(BlConsoleOutDeviceId);
    if (Status == NULL) {
        *X = 0;
        *Y = 0;
        return;
    }

    *X = (Status->CursorXPosition > 0) ? Status->CursorXPosition - 1 : 0;
    *Y = (Status->CursorYPosition > 0) ? Status->CursorYPosition - 1 : 0;
}

VOID
TextClearDisplay (
    VOID
    )

/*++

Routine Description:

    This function clears the console.

--*/

{
    ARC_DISPLAY_CLEAR();
}

VOID
BlArmHardwareCursor (
    IN ULONG X,
    IN ULONG Y
    )

/*++

Routine Description:

    This function moves the console's cursor; a row past the screen (the
    loader's row 127) hides it on the BIOS, and leaves it on the ARC console.

--*/

{
    if (Y < 0x7F) {
        ARC_DISPLAY_POSITION_CURSOR(X, Y);
    }
}

ULONG
BlArmGetCounter (
    VOID
    )

/*++

Routine Description:

    This function returns a counter of the BIOS's clock ticks (18.2 a
    second), which the loader's timeouts count, from the firmware's time in
    seconds.

--*/

{
    return (ArcGetRelativeTime() * 182) / 10;
}
