////    BREAK.CPP - Default word breaking, and the character class properties
//
//      Reconstructed from the SP1 gdiplus.dll. SimpleBreak is what GDI+ breaks all scripts but
//      Thai with (fulltextimager.cpp GetCharacterProperties) and what the Thai breaking falls
//      back to: the line breaking classes of unilib (the wide table, as the binary uses it) and
//      their pair behaviour. CharClassFlags is a column of a per-class table of the binary;
//      only its white space bit is used by the code reconstructed here.


#include "precomp.hpp"


const DWORD CharClassFlags[CHAR_CLASS_MAX] =
{
    0x00020000, 0x00000080, 0x00000100, 0x00000200, 0x00020000, 0x00020000, 0x00020000, 0x00000200,   // 0
    0x00000200, 0x00020000, 0x00020000, 0x00000080, 0x00000100, 0x00000200, 0x00020000, 0x00020000,   // 8
    0x00020000, 0x00000200, 0x00000200, 0x00020000, 0x00000200, 0x00000040, 0x00020000, 0x00020000,   // 16
    0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00000200, 0x00020000,   // 24
    0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00000080, 0x00000100,   // 32
    0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00000020, 0x00000100, 0x00000200, 0x00020000,   // 40
    0x00020000, 0x00020000, 0x00020000, 0x00000200, 0x00000020, 0x00002000, 0x00020000, 0x00020000,   // 48
    0x00020000, 0x00020000, 0x00000200, 0x00000200, 0x00000001, 0x00000002, 0x00000010, 0x00000000,   // 56
    0x00000100, 0x00000800, 0x00000000, 0x00000000, 0x00000200, 0x00000800, 0x00020000, 0x00000000,   // 64
    0x00000800, 0x00000200, 0x00000800, 0x00000200, 0x00002000, 0x00020000, 0x00000001, 0x00020000,   // 72
    0x00020000, 0x00020000, 0x00020000, 0x00000200, 0x00000800, 0x00002000, 0x00000400, 0x00002000,   // 80
    0x00002000, 0x00002000, 0x00020000, 0x00000000, 0x00020000, 0x00020000, 0x00020000, 0x00020000,   // 88
    0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00020000, 0x00000400, 0x00000800, 0x00000200,   // 96
    0x00002000, 0x00000400, 0x00000000, 0x00020000, 0x00000000, 0x00020000, 0x00000001, 0x00000003,   // 104
    0x00002000, 0x00000002, 0x00000004, 0x00000004, 0x00000200, 0x00002000, 0x00000010, 0x00000200,   // 112
    0x00000000, 0x00000200, 0x00000200, 0x00000100, 0x00000080, 0x00000000, 0x00000004, 0x00000008,   // 120
    0x00000001, 0x00002000, 0x00002000, 0x00002000, 0x00000200, 0x00000200, 0x00000200, 0x00000000,   // 128
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00002000, 0x00002000,   // 136
    0x00000200, 0x00010000, 0x00000000, 0x00000000, 0x00010000, 0x00004000, 0x00004000, 0x00000000,   // 144
    0x00000000, 0x00001000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,   // 152
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,   // 160
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,   // 168
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,   // 176
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,   // 184
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00002000, 0x00002000, 0x00020000,   // 192
    0x00000040, 0x00000001, 0x00000004, 0x00000008, 0x00000000, 0x00000100, 0x00000080, 0x00000000,   // 200
    0x00002000, 0x00000800, 0x00002000, 0x00000010, 0x00001000, 0x00000004, 0x00000004, 0x00000004,   // 208
    0x00000004, 0x00000004, 0x00000004, 0x00000004, 0x00000000, 0x00000000, 0x00000000, 0x00000000,   // 216
    0x00000000, 0x00020000, 0x00020000, 0x00000000, 0x00000000, 0x00000000, 0x00000001, 0x00000000,   // 224
    0x00000000, 0x00000000, 0x00040000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,   // 232
    0x00000000, 0x00000000, 0x00000000, 0x00008000, 0x00008000, 0x00000000, 0x00000002, 0x00000000,   // 240
    0x00000000, 0x00000000, 0x00000004, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00002000,   // 248
    0x00004000, 0x00000002, 0x00000000, 0x00000000, 0x00000000, 0x00000000,   // 256
};




/////   Memory


HRESULT WINAPI UspAllocTemp(INT size, void **ppv)
{
    void *pv = GpMalloc(size);
    if (!pv)
        return E_OUTOFMEMORY;

    *ppv = pv;
    return S_OK;
}


void WINAPI UspFreeMem(void *pv)
{
    GpFree(pv);
}




/////   SimpleBreak
//
//      A break is allowed before a character by the line breaking behaviour of the pair it
//      makes with the previous one (LineBreakBehavior: 0 and 4 always, 1 never, 2 and 3 only
//      after white space), never before a low surrogate. White space gets fWhiteSpace and
//      fCharStop; a character a break is allowed before is a word stop.


#define LOGATTR_NONE        0x00
#define LOGATTR_CHARSTOP    0x04    // fCharStop
#define LOGATTR_WHITESPACE  0x06    // fWhiteSpace | fCharStop
#define LOGATTR_BREAK       0x0D    // fSoftBreak | fCharStop | fWordStop


HRESULT WINAPI SimpleBreak(
    const WCHAR             *string,
    INT                      length,
    const SCRIPT_ANALYSIS   *analysis,
    SCRIPT_LOGATTR          *breaks
)
{
    BYTE *attributes = (BYTE *)breaks;

    for (INT i = 0; i < length; i++)
    {
        BOOL lowSurrogate = FALSE;
        BOOL canBreak;

        if (i <= 0)
        {
            canBreak = TRUE;
        }
        else if (LOSURROGATE(string[i]))
        {
            lowSurrogate = TRUE;
            canBreak     = FALSE;
        }
        else
        {
            UINT after  = BreakClassFromCharClassWide[CharClassFromCh(string[i])];
            UINT before = BreakClassFromCharClassWide[CharClassFromCh(string[i - 1])];

            switch (LineBreakBehavior[before][after])
            {
            case 0:
            case 4:
                canBreak = TRUE;
                break;

            case 2:
            case 3:
                canBreak = breaks[i - 1].fWhiteSpace;
                break;

            default:
                canBreak = FALSE;
            }
        }

        if (CharClassFlags[CharClassFromCh(string[i])] & CCF_WHITESPACE)
        {
            attributes[i] = LOGATTR_WHITESPACE;
        }
        else if (!canBreak)
        {
            attributes[i] = lowSurrogate ? LOGATTR_NONE : LOGATTR_CHARSTOP;
        }
        else
        {
            attributes[i] = LOGATTR_BREAK;
        }
    }

    return S_OK;
}
