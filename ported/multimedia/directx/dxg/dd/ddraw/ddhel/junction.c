/*++

Module Name:

    junction.c

Abstract:

    The blitter tables of the DirectDraw HEL (see junction.h): for each depth of pixel (8, 16,
    24 and 32 bits) a fill, a one-to-one copy with optional source and destination colour
    keys, and a nearest-neighbour stretch with the same keys. The routines move whole pixels
    of one format; they neither convert nor clip, and the copy does not handle overlapping
    areas (helblt.c copies an overlapping source aside first). They are plain C loops, no
    call per pixel; there is no assembly and no NEON.

    Also here: FreeRleData, which ddraw's main calls when the contents of a system memory
    surface change. The HEL keeps no run-length cache of a surface (the Win9x HEL did, for
    its colour-keyed blits); the routine frees what the slot of that cache
    (DDRAWI_DDRAWSURFACE_GBL_MORE.dwHELReserved) holds, which main also frees itself, so the
    slot stays empty.

--*/

#include "ddrawpr.h"
#include "helpriv.h"

#undef DPF_MODNAME
#define DPF_MODNAME "HEL junction"

/*
 * Fill, copy and stretch for a pixel of 8, 16 or 32 bits: TYPE is BYTE, WORD or DWORD.
 */
#define HEL_DEFINE_DEPTH(NAME, TYPE)                                                    \
                                                                                        \
static VOID Fill##NAME(LPBYTE pDst, LONG lDstPitch, DWORD dwWidth, DWORD dwHeight,      \
                       DWORD dwValue, DWORD dwMask)                                     \
{                                                                                       \
    DWORD x;                                                                            \
    TYPE v = (TYPE)dwValue;                                                             \
    TYPE m = (TYPE)dwMask;                                                              \
                                                                                        \
    if (m == (TYPE)~(TYPE)0) {                                                          \
        while (dwHeight--) {                                                            \
            TYPE *d = (TYPE *)pDst;                                                     \
            for (x = 0; x < dwWidth; x++) {                                             \
                d[x] = v;                                                               \
            }                                                                           \
            pDst += lDstPitch;                                                          \
        }                                                                               \
    } else {                                                                            \
        v &= m;                                                                         \
        while (dwHeight--) {                                                            \
            TYPE *d = (TYPE *)pDst;                                                     \
            for (x = 0; x < dwWidth; x++) {                                             \
                d[x] = (TYPE)((d[x] & ~m) | v);                                         \
            }                                                                           \
            pDst += lDstPitch;                                                          \
        }                                                                               \
    }                                                                                   \
}                                                                                       \
                                                                                        \
static VOID Copy##NAME(LPBYTE pDst, LONG lDstPitch, LPBYTE pSrc, LONG lSrcPitch,        \
                       DWORD dwWidth, DWORD dwHeight, PCHELKEYS pKeys)                  \
{                                                                                       \
    DWORD x;                                                                            \
    DWORD dwFlags = (pKeys != NULL) ? pKeys->dwFlags : 0;                               \
                                                                                        \
    if (dwFlags == 0) {                                                                 \
        while (dwHeight--) {                                                            \
            memcpy(pDst, pSrc, dwWidth * sizeof(TYPE));                                 \
            pDst += lDstPitch;                                                          \
            pSrc += lSrcPitch;                                                          \
        }                                                                               \
    } else {                                                                            \
        TYPE m = (TYPE)pKeys->dwMask;                                                   \
        TYPE sk = (TYPE)(pKeys->dwSrcKey & pKeys->dwMask);                              \
        TYPE dk = (TYPE)(pKeys->dwDestKey & pKeys->dwMask);                             \
        while (dwHeight--) {                                                            \
            TYPE *d = (TYPE *)pDst;                                                     \
            const TYPE *s = (const TYPE *)pSrc;                                         \
            if (dwFlags == HELKEY_SRC) {                                                \
                for (x = 0; x < dwWidth; x++) {                                         \
                    TYPE v = s[x];                                                      \
                    if ((TYPE)(v & m) != sk) d[x] = v;                                  \
                }                                                                       \
            } else if (dwFlags == HELKEY_DEST) {                                        \
                for (x = 0; x < dwWidth; x++) {                                         \
                    if ((TYPE)(d[x] & m) == dk) d[x] = s[x];                            \
                }                                                                       \
            } else {                                                                    \
                for (x = 0; x < dwWidth; x++) {                                         \
                    TYPE v = s[x];                                                      \
                    if ((TYPE)(v & m) != sk && (TYPE)(d[x] & m) == dk) d[x] = v;        \
                }                                                                       \
            }                                                                           \
            pDst += lDstPitch;                                                          \
            pSrc += lSrcPitch;                                                          \
        }                                                                               \
    }                                                                                   \
}                                                                                       \
                                                                                        \
static VOID Stretch##NAME(LPBYTE pDst, LONG lDstPitch, DWORD dwWidth, DWORD dwHeight,   \
                          LPBYTE pSrc, LONG lSrcPitch, const LONG *plXMap,              \
                          const LONG *plYMap, PCHELKEYS pKeys)                          \
{                                                                                       \
    DWORD x, y;                                                                         \
    DWORD dwFlags = (pKeys != NULL) ? pKeys->dwFlags : 0;                               \
    TYPE m = 0, sk = 0, dk = 0;                                                         \
                                                                                        \
    if (dwFlags != 0) {                                                                 \
        m = (TYPE)pKeys->dwMask;                                                        \
        sk = (TYPE)(pKeys->dwSrcKey & pKeys->dwMask);                                   \
        dk = (TYPE)(pKeys->dwDestKey & pKeys->dwMask);                                  \
    }                                                                                   \
    for (y = 0; y < dwHeight; y++) {                                                    \
        TYPE *d = (TYPE *)(pDst + (LONG)y * lDstPitch);                                 \
        const TYPE *s = (const TYPE *)(pSrc + plYMap[y] * lSrcPitch);                   \
        if (dwFlags == 0) {                                                             \
            for (x = 0; x < dwWidth; x++) {                                             \
                d[x] = s[plXMap[x]];                                                    \
            }                                                                           \
        } else if (dwFlags == HELKEY_SRC) {                                             \
            for (x = 0; x < dwWidth; x++) {                                             \
                TYPE v = s[plXMap[x]];                                                  \
                if ((TYPE)(v & m) != sk) d[x] = v;                                      \
            }                                                                           \
        } else if (dwFlags == HELKEY_DEST) {                                            \
            for (x = 0; x < dwWidth; x++) {                                             \
                if ((TYPE)(d[x] & m) == dk) d[x] = s[plXMap[x]];                        \
            }                                                                           \
        } else {                                                                        \
            for (x = 0; x < dwWidth; x++) {                                             \
                TYPE v = s[plXMap[x]];                                                  \
                if ((TYPE)(v & m) != sk && (TYPE)(d[x] & m) == dk) d[x] = v;            \
            }                                                                           \
        }                                                                               \
    }                                                                                   \
}

HEL_DEFINE_DEPTH(8, BYTE)
HEL_DEFINE_DEPTH(16, WORD)
HEL_DEFINE_DEPTH(32, DWORD)

/*
 * 24 bits: three bytes a pixel, blue first, no alignment.
 */
#define GET24(p)        ((DWORD)(p)[0] | ((DWORD)(p)[1] << 8) | ((DWORD)(p)[2] << 16))
#define PUT24(p, v)     ((p)[0] = (BYTE)(v), (p)[1] = (BYTE)((v) >> 8), (p)[2] = (BYTE)((v) >> 16))

static VOID
Fill24(
    LPBYTE pDst,
    LONG lDstPitch,
    DWORD dwWidth,
    DWORD dwHeight,
    DWORD dwValue,
    DWORD dwMask
    )
{
    DWORD x;
    BOOL fAll = ((dwMask & 0xffffff) == 0xffffff);

    dwMask &= 0xffffff;
    dwValue &= dwMask;
    while (dwHeight--) {
        LPBYTE d = pDst;
        if (fAll) {
            for (x = 0; x < dwWidth; x++, d += 3) {
                PUT24(d, dwValue);
            }
        } else {
            for (x = 0; x < dwWidth; x++, d += 3) {
                DWORD v = (GET24(d) & ~dwMask) | dwValue;
                PUT24(d, v);
            }
        }
        pDst += lDstPitch;
    }
}

static VOID
Copy24(
    LPBYTE pDst,
    LONG lDstPitch,
    LPBYTE pSrc,
    LONG lSrcPitch,
    DWORD dwWidth,
    DWORD dwHeight,
    PCHELKEYS pKeys
    )
{
    DWORD x;
    DWORD dwFlags = (pKeys != NULL) ? pKeys->dwFlags : 0;
    DWORD m, sk, dk;

    if (dwFlags == 0) {
        while (dwHeight--) {
            memcpy(pDst, pSrc, dwWidth * 3);
            pDst += lDstPitch;
            pSrc += lSrcPitch;
        }
        return;
    }

    m = pKeys->dwMask & 0xffffff;
    sk = pKeys->dwSrcKey & m;
    dk = pKeys->dwDestKey & m;
    while (dwHeight--) {
        LPBYTE d = pDst;
        const BYTE *s = pSrc;
        for (x = 0; x < dwWidth; x++, d += 3, s += 3) {
            DWORD v = GET24(s);
            if ((dwFlags & HELKEY_SRC) && (v & m) == sk) {
                continue;
            }
            if ((dwFlags & HELKEY_DEST) && (GET24(d) & m) != dk) {
                continue;
            }
            PUT24(d, v);
        }
        pDst += lDstPitch;
        pSrc += lSrcPitch;
    }
}

static VOID
Stretch24(
    LPBYTE pDst,
    LONG lDstPitch,
    DWORD dwWidth,
    DWORD dwHeight,
    LPBYTE pSrc,
    LONG lSrcPitch,
    const LONG *plXMap,
    const LONG *plYMap,
    PCHELKEYS pKeys
    )
{
    DWORD x, y;
    DWORD dwFlags = (pKeys != NULL) ? pKeys->dwFlags : 0;
    DWORD m = 0, sk = 0, dk = 0;

    if (dwFlags != 0) {
        m = pKeys->dwMask & 0xffffff;
        sk = pKeys->dwSrcKey & m;
        dk = pKeys->dwDestKey & m;
    }
    for (y = 0; y < dwHeight; y++) {
        LPBYTE d = pDst + (LONG)y * lDstPitch;
        const BYTE *s = pSrc + plYMap[y] * lSrcPitch;
        for (x = 0; x < dwWidth; x++, d += 3) {
            const BYTE *p = s + plXMap[x] * 3;
            DWORD v = GET24(p);
            if ((dwFlags & HELKEY_SRC) && (v & m) == sk) {
                continue;
            }
            if ((dwFlags & HELKEY_DEST) && (GET24(d) & m) != dk) {
                continue;
            }
            PUT24(d, v);
        }
    }
}

static const HELJUNCTION HelJunction8 =  {  8, 1, 0x000000ff, Fill8,  Copy8,  Stretch8 };
static const HELJUNCTION HelJunction16 = { 16, 2, 0x0000ffff, Fill16, Copy16, Stretch16 };
static const HELJUNCTION HelJunction24 = { 24, 3, 0x00ffffff, Fill24, Copy24, Stretch24 };
static const HELJUNCTION HelJunction32 = { 32, 4, 0xffffffff, Fill32, Copy32, Stretch32 };

PCHELJUNCTION g_rgjunc8 = NULL;
PCHELJUNCTION g_rgjunc565 = NULL;
PCHELJUNCTION g_rgjunc24 = NULL;
PCHELJUNCTION g_rgjunc32 = NULL;

HRESULT
InitializeJunctions(
    DWORD fDisableMMX
    )
{
    UNREFERENCED_PARAMETER(fDisableMMX);

    g_rgjunc565 = &HelJunction16;
    g_rgjunc24 = &HelJunction24;
    g_rgjunc32 = &HelJunction32;
    g_rgjunc8 = &HelJunction8;          // last: main tests this one for "done"
    return DD_OK;
}

PCHELJUNCTION
HelJunctionForDepth(
    DWORD dwBitsPerPixel
    )
{
    switch (dwBitsPerPixel) {
    case 8:
        return &HelJunction8;
    case 16:
        return &HelJunction16;
    case 24:
        return &HelJunction24;
    case 32:
        return &HelJunction32;
    }
    return NULL;
}

/*
 * FreeRleData (main: ddsblt.c, ddsurf.c, alphablt.c, ddsprite.c): the contents of a system
 * memory surface changed; drop what is cached of them. See the head of this file.
 */
void
FreeRleData(
    LPDDRAWI_DDRAWSURFACE_LCL psurf
    )
{
    LPDDRAWI_DDRAWSURFACE_GBL_MORE lpGblMore;

    if (psurf == NULL || psurf->lpGbl == NULL) {
        return;
    }
    lpGblMore = GET_LPDDRAWSURFACE_GBL_MORE(psurf->lpGbl);
    if (lpGblMore->dwHELReserved != 0) {
        MemFree((LPVOID)lpGblMore->dwHELReserved);
        lpGblMore->dwHELReserved = 0;
    }
}

/*
 * RegisterSpecialCase (exported by ddraw.dll, PRIVATE): in XP's ddraw.dll this enters
 * blit routines for a pair of pixel formats into the slots of its HEL's per-format tables
 * (an array of {routine, context} indexed by operation). The port's tables have no such
 * slots: the routines of a junction are fixed, and the blitter would never call a routine
 * registered here. So the call fails with E_NOTIMPL, the answer XP's tables hold for an
 * empty slot. Nothing of XP SP1 calls it (no binary of the CD imports it).
 */
HRESULT WINAPI
RegisterSpecialCase(
    LPDDPIXELFORMAT pddpfSrc,
    LPDDPIXELFORMAT pddpfDst,
    LPVOID pEntries,
    DWORD cEntries
    )
{
    UNREFERENCED_PARAMETER(pddpfSrc);
    UNREFERENCED_PARAMETER(pddpfDst);
    UNREFERENCED_PARAMETER(pEntries);
    UNREFERENCED_PARAMETER(cEntries);

    DPF_ERR("RegisterSpecialCase: the HEL has no special-case blit slots");
    return E_NOTIMPL;
}
