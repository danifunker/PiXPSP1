/*
 * PiXP: dbghelp.dll without the reader of program databases.
 *
 * dbghelp reads .pdb files through the Debug Interface Access library, which it links as libraries built
 * for x86, ia64 and amd64 (i386\msdia20-msvcrt.lib, mspdb70-msvcrt.lib, msobj10-msvcrt.lib, diaguids.lib):
 * no tree has their source. On ARM dbghelp is built without them, and this file has what dia.c and
 * symbols.c take from those libraries:
 *
 *   DiaCoCreate     fails with REGDB_E_CLASSNOTREG, as where the class is not there: diaOpenPdb then
 *                   finds no program database, and a module has the symbols of its export table or of
 *                   the older formats dbghelp reads itself (COFF, CodeView in the image, .dbg)
 *   DIA_VERSION     0: no DIA
 *   the GUIDs       of dia2.h, which dia.c names
 *   CompareRE       the comparison of a name with a mask (SymEnumerateSymbols, the "x" of the debuggers),
 *                   a private function of msdia20: written here for the masks DIA documents for
 *                   nsRegularExpression: * any run of characters, ? any one, [abc] [a-z] one of a set,
 *                   [!abc] or [^abc] one not of it, # one digit, \ before a character taken as itself
 */
#include <private.h>
#include <initguid.h>

DEFINE_GUID(CLSID_DiaSourceAlt,     0xAF74D59B, 0x5AF2, 0x4f36, 0x9E, 0x86, 0x87, 0xB7, 0x54, 0xDC, 0x8A, 0x4E);
DEFINE_GUID(IID_IDiaDataSource,     0x79F1BB5F, 0xB66E, 0x48e5, 0xB6, 0xA9, 0x15, 0x45, 0xC3, 0x23, 0xCA, 0x3D);
DEFINE_GUID(IID_IDiaAddressMap,     0xB62A2E7A, 0x067A, 0x4ea3, 0xB5, 0x98, 0x04, 0xC0, 0x97, 0x17, 0x50, 0x2C);
DEFINE_GUID(IID_IDiaImageData,      0xC8E40ED2, 0xA1D9, 0x4221, 0x86, 0x92, 0x3C, 0xE6, 0x61, 0x18, 0x4B, 0x44);
DEFINE_GUID(IID_IDiaEnumFrameData,  0x9FC77A4B, 0x3C1C, 0x44ed, 0xA7, 0x98, 0x6C, 0x1D, 0xEE, 0xA5, 0x3E, 0x1F);
DEFINE_GUID(IID_IDiaStackWalkFrame, 0x97F0F1A6, 0xE04E, 0x4ea4, 0xB4, 0xF9, 0xB0, 0xD0, 0xE8, 0xD9, 0x0F, 0x5D);

DWORD DIA_VERSION = 0;

HRESULT STDMETHODCALLTYPE
DiaCoCreate(
    REFCLSID rclsid,
    REFIID   riid,
    void   **ppv
    )
{
    UNREFERENCED_PARAMETER(rclsid);
    UNREFERENCED_PARAMETER(riid);
    if (ppv) {
        *ppv = NULL;
    }
    return REGDB_E_CLASSNOTREG;
}

static wchar_t
ReFold(
    wchar_t c,
    BOOL    fCase
    )
{
    return fCase ? c : (wchar_t)towlower(c);
}

// one character of the name against the set that starts after the '[' at *ppRE; *ppRE is left after the ']'
static BOOL
ReSet(
    wchar_t         c,
    const wchar_t **ppRE,
    BOOL            fCase
    )
{
    const wchar_t *p = *ppRE;
    BOOL fNot = FALSE;
    BOOL fIn = FALSE;
    BOOL fFirst = TRUE;

    if (*p == L'!' || *p == L'^') {
        fNot = TRUE;
        p++;
    }
    c = ReFold(c, fCase);
    while (*p && (fFirst || *p != L']')) {
        wchar_t lo, hi;
        fFirst = FALSE;
        if (*p == L'\\' && p[1]) {
            p++;
        }
        lo = hi = ReFold(*p++, fCase);
        if (*p == L'-' && p[1] && p[1] != L']') {
            p++;
            if (*p == L'\\' && p[1]) {
                p++;
            }
            hi = ReFold(*p++, fCase);
        }
        if (c >= lo && c <= hi) {
            fIn = TRUE;
        }
    }
    if (*p == L']') {
        p++;
    }
    *ppRE = p;
    return fNot ? !fIn : fIn;
}

static BOOL
ReMatch(
    const wchar_t *pStr,
    const wchar_t *pRE,
    BOOL           fCase
    )
{
    for (;;) {
        switch (*pRE) {
        case 0:
            return *pStr == 0;
        case L'*':
            while (*pRE == L'*') {
                pRE++;
            }
            if (*pRE == 0) {
                return TRUE;
            }
            for (; *pStr; pStr++) {
                if (ReMatch(pStr, pRE, fCase)) {
                    return TRUE;
                }
            }
            return ReMatch(pStr, pRE, fCase);
        case L'?':
            if (*pStr == 0) {
                return FALSE;
            }
            pStr++; pRE++;
            break;
        case L'#':
            if (*pStr < L'0' || *pStr > L'9') {
                return FALSE;
            }
            pStr++; pRE++;
            break;
        case L'[':
            if (*pStr == 0) {
                return FALSE;
            }
            pRE++;
            if (!ReSet(*pStr, &pRE, fCase)) {
                return FALSE;
            }
            pStr++;
            break;
        case L'\\':
            if (pRE[1]) {
                pRE++;
            }
            // (and as any other character)
        default:
            if (ReFold(*pStr, fCase) != ReFold(*pRE, fCase)) {
                return FALSE;
            }
            pStr++; pRE++;
            break;
        }
    }
}

// S_OK where the name matches the mask, S_FALSE where it does not
HRESULT
__cdecl
CompareRE(
    const wchar_t *pStr,
    const wchar_t *pRE,
    BOOL           fCase
    )
{
    if (!pStr || !pRE) {
        return E_INVALIDARG;
    }
    return ReMatch(pStr, pRE, fCase) ? S_OK : S_FALSE;
}
