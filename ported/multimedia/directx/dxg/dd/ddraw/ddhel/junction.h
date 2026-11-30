/*++

Module Name:

    junction.h

Abstract:

    The blitter tables of the DirectDraw HEL (ddhel.lib), one for each depth of pixel the
    HEL draws: 8, 16, 24 and 32 bits. ddraw's main\ddcsurf.c includes this header: it calls
    InitializeJunctions once and stores the table of a new surface's depth in
    lpSurfMore->rgjunc ("blitter function table for new blitter"); what a table holds is the
    HEL's own business (helblt.c reads it, junction.c fills it).

    The routines of a table work on one depth and one pixel format, source and destination
    alike; a blit between different formats goes through the converter of helblt.c instead.
    None of them clips: the caller passes rectangles inside both surfaces.

--*/

#ifndef __JUNCTION_H__
#define __JUNCTION_H__

/*
 * The colour keys of a blit, as the routines take them. A pixel is compared with its key
 * in the bits of dwMask only (the colour bits of the format).
 */
#define HELKEY_SRC      0x00000001      // skip source pixels equal to dwSrcKey
#define HELKEY_DEST     0x00000002      // write only over destination pixels equal to dwDestKey

typedef struct _HELKEYS {
    DWORD dwFlags;                      // HELKEY_*
    DWORD dwSrcKey;
    DWORD dwDestKey;
    DWORD dwMask;
} HELKEYS, *PHELKEYS;
typedef const HELKEYS *PCHELKEYS;

/*
 * Fill dwWidth x dwHeight pixels from pDst with dwValue. Only the bits of dwMask change
 * (all ones for a colour fill; the depth bits of a z-buffer with stencil for a depth fill).
 */
typedef VOID (*PFNHELFILL)(LPBYTE pDst, LONG lDstPitch, DWORD dwWidth, DWORD dwHeight,
                           DWORD dwValue, DWORD dwMask);

/*
 * Copy dwWidth x dwHeight pixels one to one from pSrc to pDst, with the keys of pKeys (NULL
 * or dwFlags 0: a plain copy). The two areas must not overlap.
 */
typedef VOID (*PFNHELCOPY)(LPBYTE pDst, LONG lDstPitch, LPBYTE pSrc, LONG lSrcPitch,
                           DWORD dwWidth, DWORD dwHeight, PCHELKEYS pKeys);

/*
 * Nearest-neighbour stretch, shrink and mirror: destination pixel (x, y) of the dwWidth x
 * dwHeight area at pDst takes source pixel (plXMap[x], plYMap[y]) of the surface whose
 * first byte is pSrc. The maps hold pixel and row numbers of the source surface.
 */
typedef VOID (*PFNHELSTRETCH)(LPBYTE pDst, LONG lDstPitch, DWORD dwWidth, DWORD dwHeight,
                              LPBYTE pSrc, LONG lSrcPitch, const LONG *plXMap,
                              const LONG *plYMap, PCHELKEYS pKeys);

typedef struct _HELJUNCTION {
    DWORD           dwBitsPerPixel;     // 8, 16, 24 or 32
    DWORD           dwBytesPerPixel;
    DWORD           dwAllBits;          // a pixel of all ones (WHITENESS)
    PFNHELFILL      Fill;
    PFNHELCOPY      Copy;
    PFNHELSTRETCH   Stretch;
} HELJUNCTION, *PHELJUNCTION;
typedef const HELJUNCTION *PCHELJUNCTION;

/*
 * The tables, set by InitializeJunctions (NULL before). g_rgjunc565 is the table of every
 * 16-bit format (5:6:5, 5:5:5, 4:4:4:4, 16-bit z), whatever its name says: the routines
 * move 16-bit words and compare them under a mask.
 */
extern PCHELJUNCTION g_rgjunc8;
extern PCHELJUNCTION g_rgjunc565;
extern PCHELJUNCTION g_rgjunc24;
extern PCHELJUNCTION g_rgjunc32;

/*
 * Set the tables. fDisableMMX (DDRAW_REGFLAGS_DISABLEMMX) has no meaning on ARM: there is
 * one set of routines, in C.
 */
HRESULT InitializeJunctions(DWORD fDisableMMX);

/*
 * The table for a depth (8, 16, 24, 32), or NULL.
 */
PCHELJUNCTION HelJunctionForDepth(DWORD dwBitsPerPixel);

#endif // __JUNCTION_H__
