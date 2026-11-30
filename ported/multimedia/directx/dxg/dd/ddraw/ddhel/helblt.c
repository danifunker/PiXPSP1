/*++

Module Name:

    helblt.c

Abstract:

    The blitter of the DirectDraw HEL (the Blt callback of HELDDSurface) and the two routines
    of the emulated primary: HelPresent, which puts an area of the primary's memory on the
    screen, and HelReadScreen, which reads an area of the screen into it.

    Blt does: colour fill (DDBLT_COLORFILL), depth fill (DDBLT_DEPTHFILL, with the write mask
    of DDBLT_DEPTHFILLWRITEMASK that Direct3D's clears pass), the raster operations SRCCOPY,
    BLACKNESS and WHITENESS, source and destination colour keys (the low value of the key;
    no colour space ranges), stretching and shrinking by nearest neighbour, mirroring left to
    right and up and down, and the clip list main passes (the HEL claims DDCAPS_CANCLIP and
    DDCAPS_CANCLIPSTRETCHED: main hands it the whole list with the unclipped rectangles, so a
    clipped stretch maps every piece from the same full rectangles). Between surfaces of one
    format it uses the per-depth routines of junction.c; between different formats it
    converts: from any RGB format (8 to 32 bits, any masks, alpha or not) or from 8-bit
    palettized (through the surface's palette) to any RGB format. A blit within one surface
    whose areas overlap copies the source aside first.

    A blit to the primary is drawn into its memory and the pieces drawn are put on the
    screen; a blit from the primary, and a keyed or masked blit to it (which keeps some of
    what is there), first reads those areas back from the screen, where GDI and other
    windows draw too.

    Not done (an error, never a pretended success): other raster operations
    (DDERR_NORASTEROPHW), alpha (DDERR_NOALPHAHW) and z-buffered blits (DDERR_NOZBUFFERHW),
    DirectDraw ROPs (DDERR_NODDROPSHW), rotation (DDERR_NOROTATIONHW), the arithmetic
    stretch filter (DDBLTFX_ARITHSTRETCHY), keyed fills, conversion to an 8-bit palettized
    surface and between non-RGB formats of different kinds (DDERR_UNSUPPORTED), an 8-bit
    source without a palette in a converting blit (DDERR_NOPALETTEATTACHED).

--*/

#include "ddrawpr.h"
#include "helpriv.h"

#undef DPF_MODNAME
#define DPF_MODNAME "HEL Blt"

#define GET24(p)        ((DWORD)(p)[0] | ((DWORD)(p)[1] << 8) | ((DWORD)(p)[2] << 16))
#define PUT24(p, v)     ((p)[0] = (BYTE)(v), (p)[1] = (BYTE)((v) >> 8), (p)[2] = (BYTE)((v) >> 16))

/*
 * The flags of a blit the HEL takes.
 */
#define HEL_BLT_FLAGS   (DDBLT_ROP | DDBLT_COLORFILL | DDBLT_DEPTHFILL | DDBLT_DEPTHFILLWRITEMASK | \
                         DDBLT_DDFX | DDBLT_KEYSRC | DDBLT_KEYSRCOVERRIDE | DDBLT_KEYDEST |    \
                         DDBLT_KEYDESTOVERRIDE | DDBLT_WAIT | DDBLT_ASYNC | DDBLT_DONOTWAIT |   \
                         DDBLT_PRESENTATION | DDBLT_LAST_PRESENTATION)

#define HEL_BLT_ALPHA   (DDBLT_ALPHADEST | DDBLT_ALPHADESTCONSTOVERRIDE | DDBLT_ALPHADESTNEG |  \
                         DDBLT_ALPHADESTSURFACEOVERRIDE | DDBLT_ALPHAEDGEBLEND | DDBLT_ALPHASRC | \
                         DDBLT_ALPHASRCCONSTOVERRIDE | DDBLT_ALPHASRCNEG |                     \
                         DDBLT_ALPHASRCSURFACEOVERRIDE | DDBLT_AFLAGS)

#define HEL_BLT_ZBUFFER (DDBLT_ZBUFFER | DDBLT_ZBUFFERDESTCONSTOVERRIDE | DDBLT_ZBUFFERDESTOVERRIDE | \
                         DDBLT_ZBUFFERSRCCONSTOVERRIDE | DDBLT_ZBUFFERSRCOVERRIDE)

/****************************************************************************
 *
 * The emulated primary on the screen
 *
 ***************************************************************************/

/*
 * The BITMAPINFO of the primary's memory, lWidth x lHeight, top-down. For an 8-bit primary
 * the colours are its palette's; with fRealize, on an 8-bit display with the palette's GDI
 * palette, that palette is selected and realized in hdc and the table holds its indices
 * (DIB_PAL_COLORS), so that index i is shown as entry i. Returns the DIB_ usage.
 */
static UINT
HelBuildBmi(
    PHELDRIVER pDrv,
    PHELSURF pPrimary,
    HDC hdc,
    LPBITMAPINFO pbmi,
    LONG lWidth,
    LONG lHeight,
    BOOL fRealize,
    HPALETTE *phpalOld
    )
{
    LPDDPIXELFORMAT pddpf = pPrimary->pddpf;
    LPDWORD pdwMasks = (LPDWORD)pbmi->bmiColors;
    UINT uUsage = DIB_RGB_COLORS;
    DWORD i;

    ZeroMemory(pbmi, sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD));
    pbmi->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    pbmi->bmiHeader.biWidth = lWidth;
    pbmi->bmiHeader.biHeight = -lHeight;
    pbmi->bmiHeader.biPlanes = 1;
    pbmi->bmiHeader.biBitCount = (WORD)pPrimary->dwBpp;
    pbmi->bmiHeader.biCompression = BI_RGB;
    if (phpalOld != NULL) {
        *phpalOld = NULL;
    }

    switch (pPrimary->dwBpp) {
    case 16:
    case 32:
        if (pddpf->dwRBitMask | pddpf->dwGBitMask | pddpf->dwBBitMask) {
            pbmi->bmiHeader.biCompression = BI_BITFIELDS;
            pdwMasks[0] = pddpf->dwRBitMask;
            pdwMasks[1] = pddpf->dwGBitMask;
            pdwMasks[2] = pddpf->dwBBitMask;
        }
        break;

    case 8: {
        LPDDRAWI_DDRAWPALETTE_GBL lpPal = NULL;
        LPPALETTEENTRY pEntries;
        PALETTEENTRY pe[256];

        if (pPrimary->lpLcl->lpDDPalette != NULL) {
            lpPal = pPrimary->lpLcl->lpDDPalette->lpLcl->lpGbl;
        } else {
            lpPal = pDrv->lpPrimaryPal;
        }
        pbmi->bmiHeader.biClrUsed = 256;
        if (fRealize && lpPal != NULL && lpPal->hHELGDIPalette != NULL &&
            (GetDeviceCaps(hdc, RASTERCAPS) & RC_PALETTE)) {
            LPWORD pwIndex = (LPWORD)pbmi->bmiColors;
            HPALETTE hpalOld = SelectPalette(hdc, lpPal->hHELGDIPalette, FALSE);
            if (phpalOld != NULL) {
                *phpalOld = hpalOld;
            }
            RealizePalette(hdc);
            for (i = 0; i < 256; i++) {
                pwIndex[i] = (WORD)i;
            }
            uUsage = DIB_PAL_COLORS;
            break;
        }
        pEntries = HelSurfacePaletteEntries(pDrv, pPrimary->lpLcl);
        if (pEntries == NULL) {
            /*
             * No palette attached: the colours the display has now.
             */
            ZeroMemory(pe, sizeof(pe));
            if (GetSystemPaletteEntries(hdc, 0, 256, pe) == 0) {
                GetPaletteEntries((HPALETTE)GetStockObject(DEFAULT_PALETTE), 0, 20, pe);
            }
            pEntries = pe;
        }
        for (i = 0; i < 256; i++) {
            pbmi->bmiColors[i].rgbRed = pEntries[i].peRed;
            pbmi->bmiColors[i].rgbGreen = pEntries[i].peGreen;
            pbmi->bmiColors[i].rgbBlue = pEntries[i].peBlue;
            pbmi->bmiColors[i].rgbReserved = 0;
        }
        break;
    }

    default:
        break;
    }
    return uUsage;
}

/*
 * Put cRects areas of pBits, memory in the primary's format, size and pitch (the primary's
 * own, or the target of a flip), on the screen. hWnd: the window of the clipper of a blit,
 * whose DC (GetDCEx, the whole window) is drawn on; else the DC of the display. The areas
 * are in the primary's coordinates.
 */
VOID
HelPresent(
    PHELDRIVER pDrv,
    PHELSURF pPrimary,
    LPBYTE pBits,
    const RECT *prc,
    DWORD cRects,
    HWND hWnd
    )
{
    BYTE abBmi[sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD)];
    LPBITMAPINFO pbmi = (LPBITMAPINFO)abBmi;
    RECT rcSurf;
    HDC hdc = NULL;
    HPALETTE hpalOld = NULL;
    LONG xOrg = 0;
    LONG yOrg = 0;
    UINT uUsage;
    DWORD i;

    if (pBits == NULL || cRects == 0) {
        return;
    }

    /*
     * GDI takes the rows of a DIB of dwWidth pixels at the pitch of HelDibPitch, which is
     * the pitch the HEL gave the primary's chain (ddhel.c, HelCreateSurface).
     */
    if ((LONG)((((ULONGLONG)pPrimary->dwWidth * pPrimary->dwBpp + 31) / 32) * 4) !=
        pPrimary->lPitch) {
        DPF_ERR("Primary surface pitch is not that of a DIB; not shown");
        return;
    }

    if (hWnd != NULL && IsWindow(hWnd)) {
        RECT rcWnd;
        hdc = GetDCEx(hWnd, NULL, DCX_WINDOW | DCX_CACHE | DCX_CLIPSIBLINGS);
        if (hdc != NULL && GetWindowRect(hWnd, &rcWnd)) {
            xOrg = pDrv->pdrv->rectDevice.left - rcWnd.left;
            yOrg = pDrv->pdrv->rectDevice.top - rcWnd.top;
        } else if (hdc != NULL) {
            ReleaseDC(hWnd, hdc);
            hdc = NULL;
        }
    }
    if (hdc == NULL) {
        hWnd = NULL;
        hdc = HelScreenDC(pDrv);
        if (hdc == NULL) {
            return;
        }
    }

    uUsage = HelBuildBmi(pDrv, pPrimary, hdc, pbmi, (LONG)pPrimary->dwWidth, 1, TRUE, &hpalOld);

    SetRect(&rcSurf, 0, 0, (int)pPrimary->dwWidth, (int)pPrimary->dwHeight);
    for (i = 0; i < cRects; i++) {
        RECT rc;
        LONG lHeight;

        if (!IntersectRect(&rc, &prc[i], &rcSurf)) {
            continue;
        }
        lHeight = rc.bottom - rc.top;

        /*
         * A DIB of exactly the rows of the area, starting at its first row: whichever way
         * GDI counts ySrc in a top-down DIB, 0 and the full height are the whole of it.
         */
        pbmi->bmiHeader.biHeight = -lHeight;
        SetDIBitsToDevice(hdc, rc.left + xOrg, rc.top + yOrg, rc.right - rc.left, lHeight,
                          rc.left, 0, 0, lHeight, pBits + (LONG)rc.top * pPrimary->lPitch,
                          pbmi, uUsage);
    }
    GdiFlush();

    if (hpalOld != NULL) {
        SelectPalette(hdc, hpalOld, FALSE);
    }
    if (hWnd != NULL) {
        ReleaseDC(hWnd, hdc);
    }
}

/*
 * Read an area of the screen into the primary's memory.
 */
BOOL
HelReadScreen(
    PHELDRIVER pDrv,
    PHELSURF pPrimary,
    const RECT *prc
    )
{
    BYTE abBmi[sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD)];
    LPBITMAPINFO pbmi = (LPBITMAPINFO)abBmi;
    RECT rc;
    RECT rcSurf;
    HDC hdc;
    HDC hdcMem;
    HBITMAP hbm;
    HGDIOBJ hbmOld;
    LPBYTE pvBits = NULL;
    LONG lWidth;
    LONG lHeight;
    LONG lStride;
    LONG y;
    BOOL fOk = FALSE;

    SetRect(&rcSurf, 0, 0, (int)pPrimary->dwWidth, (int)pPrimary->dwHeight);
    if (!IntersectRect(&rc, prc, &rcSurf)) {
        return TRUE;
    }
    hdc = HelScreenDC(pDrv);
    if (hdc == NULL || pPrimary->pBits == NULL) {
        return FALSE;
    }
    lWidth = rc.right - rc.left;
    lHeight = rc.bottom - rc.top;
    lStride = (LONG)((((ULONGLONG)lWidth * pPrimary->dwBpp + 31) / 32) * 4);

    HelBuildBmi(pDrv, pPrimary, hdc, pbmi, lWidth, lHeight, FALSE, NULL);
    hbm = CreateDIBSection(hdc, pbmi, DIB_RGB_COLORS, (LPVOID *)&pvBits, NULL, 0);
    if (hbm == NULL || pvBits == NULL) {
        DPF_ERR("Could not read the screen back: no DIB section");
        if (hbm != NULL) {
            DeleteObject(hbm);
        }
        return FALSE;
    }
    hdcMem = CreateCompatibleDC(hdc);
    if (hdcMem != NULL) {
        hbmOld = SelectObject(hdcMem, hbm);
        fOk = BitBlt(hdcMem, 0, 0, lWidth, lHeight, hdc, rc.left, rc.top, SRCCOPY);
        GdiFlush();
        if (fOk) {
            for (y = 0; y < lHeight; y++) {
                memcpy(pPrimary->pBits + (LONG)(rc.top + y) * pPrimary->lPitch +
                       (LONG)rc.left * (LONG)pPrimary->dwBytes,
                       pvBits + y * lStride, (SIZE_T)lWidth * pPrimary->dwBytes);
            }
        }
        SelectObject(hdcMem, hbmOld);
        DeleteDC(hdcMem);
    }
    DeleteObject(hbm);
    if (!fOk) {
        DPF_ERR("Could not read the screen back");
    }
    return fOk;
}

/****************************************************************************
 *
 * Format conversion
 *
 ***************************************************************************/

/*
 * A channel of a format: its mask, where it starts, how many bits.
 */
typedef struct _HELCHAN {
    DWORD dwMask;
    DWORD dwShift;      // of the 8 (or fewer) top bits of the channel
    DWORD dwBits;
} HELCHAN;

typedef struct _HELCONV {
    HELCHAN     Src[4];                 // R, G, B, A of the source
    BYTE        abExpand[4][256];       // source channel value -> 8 bits
    DWORD       adwPal[256];            // 8-bit palettized source: index -> A8R8G8B8
    DWORD       adwEncode[4][256];      // 8 bits -> destination channel bits
} HELCONV, *PHELCONV;

static VOID
HelChannel(
    DWORD dwMask,
    HELCHAN *pc
    )
{
    DWORD dwShift = 0;
    DWORD dwBits = 0;

    pc->dwMask = dwMask;
    if (dwMask != 0) {
        while (!(dwMask & 1)) {
            dwMask >>= 1;
            dwShift++;
        }
        while (dwMask & 1) {
            dwMask >>= 1;
            dwBits++;
        }
    }
    pc->dwBits = dwBits;

    /*
     * Of a channel wider than 8 bits only the top 8 are read.
     */
    pc->dwShift = dwShift + ((dwBits > 8) ? dwBits - 8 : 0);
}

static VOID
HelPrepareConversion(
    PHELCONV pcv,
    PHELSURF pDst,
    PHELSURF pSrc,
    LPPALETTEENTRY pSrcPal
    )
{
    LPDDPIXELFORMAT pd = pDst->pddpf;
    LPDDPIXELFORMAT ps = pSrc->pddpf;
    DWORD adwDstMask[4];
    DWORD c, v;

    if (pSrc->fPal8) {
        for (v = 0; v < 256; v++) {
            pcv->adwPal[v] = 0xff000000 | ((DWORD)pSrcPal[v].peRed << 16) |
                             ((DWORD)pSrcPal[v].peGreen << 8) | pSrcPal[v].peBlue;
        }
    } else {
        HelChannel(ps->dwRBitMask, &pcv->Src[0]);
        HelChannel(ps->dwGBitMask, &pcv->Src[1]);
        HelChannel(ps->dwBBitMask, &pcv->Src[2]);
        HelChannel((ps->dwFlags & DDPF_ALPHAPIXELS) ? ps->dwRGBAlphaBitMask : 0, &pcv->Src[3]);
        for (c = 0; c < 4; c++) {
            DWORD dwBits = min(pcv->Src[c].dwBits, 8);
            DWORD dwMax = (1UL << dwBits) - 1;
            if (dwBits == 0) {
                /*
                 * No such channel: black, or opaque for the alpha.
                 */
                memset(pcv->abExpand[c], (c == 3) ? 0xff : 0, 256);
                continue;
            }
            for (v = 0; v < 256; v++) {
                pcv->abExpand[c][v] = (BYTE)(((v & dwMax) * 255 + dwMax / 2) / dwMax);
            }
        }
    }

    adwDstMask[0] = pd->dwRBitMask;
    adwDstMask[1] = pd->dwGBitMask;
    adwDstMask[2] = pd->dwBBitMask;
    adwDstMask[3] = (pd->dwFlags & DDPF_ALPHAPIXELS) ? pd->dwRGBAlphaBitMask : 0;
    for (c = 0; c < 4; c++) {
        DWORD dwMask = adwDstMask[c];
        DWORD dwShift = 0;
        DWORD dwBits = 0;
        ULONGLONG ullMax;

        if (dwMask == 0) {
            ZeroMemory(pcv->adwEncode[c], sizeof(pcv->adwEncode[c]));
            continue;
        }
        while (!(dwMask & 1)) {
            dwMask >>= 1;
            dwShift++;
        }
        while (dwMask & 1) {
            dwMask >>= 1;
            dwBits++;
        }
        ullMax = (1ULL << dwBits) - 1;
        for (v = 0; v < 256; v++) {
            pcv->adwEncode[c][v] = (DWORD)(((v * ullMax + 127) / 255) << dwShift) & adwDstMask[c];
        }
    }
}

#define HEL_DECODE(pcv, raw)                                                            \
    (((DWORD)(pcv)->abExpand[3][((raw) & (pcv)->Src[3].dwMask) >> (pcv)->Src[3].dwShift] << 24) | \
     ((DWORD)(pcv)->abExpand[0][((raw) & (pcv)->Src[0].dwMask) >> (pcv)->Src[0].dwShift] << 16) | \
     ((DWORD)(pcv)->abExpand[1][((raw) & (pcv)->Src[1].dwMask) >> (pcv)->Src[1].dwShift] << 8) |  \
     ((DWORD)(pcv)->abExpand[2][((raw) & (pcv)->Src[2].dwMask) >> (pcv)->Src[2].dwShift]))

#define HEL_ENCODE(pcv, argb)                                                           \
    ((pcv)->adwEncode[0][((argb) >> 16) & 0xff] | (pcv)->adwEncode[1][((argb) >> 8) & 0xff] | \
     (pcv)->adwEncode[2][(argb) & 0xff] | (pcv)->adwEncode[3][(argb) >> 24])

/*
 * A converting blit of one piece: dwWidth x dwHeight pixels at pDstArea take the source
 * pixels the maps name, converted to the destination's format. The source key is compared
 * with the raw source pixel, the destination key with the raw destination pixel.
 */
static HRESULT
HelConvertPiece(
    PHELCONV pcv,
    PHELSURF pDst,
    LPBYTE pDstArea,
    DWORD dwWidth,
    DWORD dwHeight,
    PHELSURF pSrc,
    const LONG *plXMap,
    const LONG *plYMap,
    PCHELKEYS pKeys
    )
{
    LPDWORD pdwRow;
    LPBYTE pbSkip;
    DWORD x, y;
    BOOL fSrcKey = (pKeys->dwFlags & HELKEY_SRC) != 0;
    BOOL fDstKey = (pKeys->dwFlags & HELKEY_DEST) != 0;
    DWORD dwSrcMask = pSrc->dwKeyMask;
    DWORD dwSrcKey = pKeys->dwSrcKey & pSrc->dwKeyMask;
    DWORD dwDstMask = pDst->dwKeyMask;
    DWORD dwDstKey = pKeys->dwDestKey & pDst->dwKeyMask;

    pdwRow = (LPDWORD)MemAlloc(dwWidth * (sizeof(DWORD) + 1));
    if (pdwRow == NULL) {
        return DDERR_OUTOFMEMORY;
    }
    pbSkip = (LPBYTE)(pdwRow + dwWidth);

    for (y = 0; y < dwHeight; y++) {
        const BYTE *s = pSrc->pBits + plYMap[y] * pSrc->lPitch;
        LPBYTE d = pDstArea + (LONG)y * pDst->lPitch;

        /*
         * The row of the source, in A8R8G8B8, and which of its pixels the key leaves out.
         */
        switch (pSrc->dwBytes) {
        case 1:
            for (x = 0; x < dwWidth; x++) {
                DWORD raw = s[plXMap[x]];
                pbSkip[x] = (BYTE)(fSrcKey && (raw & dwSrcMask) == dwSrcKey);
                pdwRow[x] = pSrc->fPal8 ? pcv->adwPal[raw] : HEL_DECODE(pcv, raw);
            }
            break;
        case 2:
            for (x = 0; x < dwWidth; x++) {
                DWORD raw = ((const WORD *)s)[plXMap[x]];
                pbSkip[x] = (BYTE)(fSrcKey && (raw & dwSrcMask) == dwSrcKey);
                pdwRow[x] = HEL_DECODE(pcv, raw);
            }
            break;
        case 3:
            for (x = 0; x < dwWidth; x++) {
                const BYTE *p = s + plXMap[x] * 3;
                DWORD raw = GET24(p);
                pbSkip[x] = (BYTE)(fSrcKey && (raw & dwSrcMask) == dwSrcKey);
                pdwRow[x] = HEL_DECODE(pcv, raw);
            }
            break;
        default:
            for (x = 0; x < dwWidth; x++) {
                DWORD raw = ((const DWORD *)s)[plXMap[x]];
                pbSkip[x] = (BYTE)(fSrcKey && (raw & dwSrcMask) == dwSrcKey);
                pdwRow[x] = HEL_DECODE(pcv, raw);
            }
            break;
        }

        /*
         * Into the destination's format.
         */
        switch (pDst->dwBytes) {
        case 1:
            for (x = 0; x < dwWidth; x++) {
                if (pbSkip[x] || (fDstKey && (d[x] & dwDstMask) != dwDstKey)) {
                    continue;
                }
                d[x] = (BYTE)HEL_ENCODE(pcv, pdwRow[x]);
            }
            break;
        case 2:
            for (x = 0; x < dwWidth; x++) {
                LPWORD pw = (LPWORD)d + x;
                if (pbSkip[x] || (fDstKey && (*pw & dwDstMask) != dwDstKey)) {
                    continue;
                }
                *pw = (WORD)HEL_ENCODE(pcv, pdwRow[x]);
            }
            break;
        case 3:
            for (x = 0; x < dwWidth; x++) {
                LPBYTE p = d + x * 3;
                DWORD v;
                if (pbSkip[x] || (fDstKey && (GET24(p) & dwDstMask) != dwDstKey)) {
                    continue;
                }
                v = HEL_ENCODE(pcv, pdwRow[x]);
                PUT24(p, v);
            }
            break;
        default:
            for (x = 0; x < dwWidth; x++) {
                LPDWORD pdw = (LPDWORD)d + x;
                if (pbSkip[x] || (fDstKey && (*pdw & dwDstMask) != dwDstKey)) {
                    continue;
                }
                *pdw = HEL_ENCODE(pcv, pdwRow[x]);
            }
            break;
        }
    }

    MemFree(pdwRow);
    return DD_OK;
}

/****************************************************************************
 *
 * Blt
 *
 ***************************************************************************/

/*
 * Pixel or row numbers of the source for dwCount destination pixels from lFirst: the
 * centre of each destination pixel mapped into the source rectangle (lSrcStart,
 * lSrcLen), from the destination rectangle (lDstStart, lDstLen); reversed for a mirror.
 */
static VOID
HelMakeMap(
    LONG *plMap,
    LONG lFirst,
    DWORD dwCount,
    LONG lDstStart,
    LONG lDstLen,
    LONG lSrcStart,
    LONG lSrcLen,
    BOOL fMirror
    )
{
    DWORD i;

    for (i = 0; i < dwCount; i++) {
        LONG u = lFirst + (LONG)i - lDstStart;
        LONG o = (LONG)(((ULONGLONG)(2 * u + 1) * (ULONGLONG)lSrcLen) / (2 * (ULONGLONG)lDstLen));
        if (o >= lSrcLen) {
            o = lSrcLen - 1;
        }
        plMap[i] = fMirror ? lSrcStart + lSrcLen - 1 - o : lSrcStart + o;
    }
}

/*
 * The two surfaces hold the same pixels (the per-depth routines may copy between them).
 */
static BOOL
HelSameFormat(
    PHELSURF pDst,
    PHELSURF pSrc
    )
{
    if (pDst->dwBpp != pSrc->dwBpp) {
        return FALSE;
    }
    if (pDst->fPal8 || pSrc->fPal8) {
        return pDst->fPal8 && pSrc->fPal8;
    }
    if (pDst->pddpf == pSrc->pddpf || doPixelFormatsMatch(pDst->pddpf, pSrc->pddpf)) {
        return TRUE;
    }

    /*
     * RGB formats that differ in a flag only (DDPF_ALPHAPIXELS with an empty alpha mask).
     */
    return pDst->fRgb && pSrc->fRgb &&
           pDst->pddpf->dwRBitMask == pSrc->pddpf->dwRBitMask &&
           pDst->pddpf->dwGBitMask == pSrc->pddpf->dwGBitMask &&
           pDst->pddpf->dwBBitMask == pSrc->pddpf->dwBBitMask &&
           ((pDst->pddpf->dwFlags & DDPF_ALPHAPIXELS) ? pDst->pddpf->dwRGBAlphaBitMask : 0) ==
           ((pSrc->pddpf->dwFlags & DDPF_ALPHAPIXELS) ? pSrc->pddpf->dwRGBAlphaBitMask : 0);
}

static VOID
HelRectFromRectl(
    RECT *prc,
    const RECTL *prcl
    )
{
    prc->left = prcl->left;
    prc->top = prcl->top;
    prc->right = prcl->right;
    prc->bottom = prcl->bottom;
}

static HRESULT
HelDoBlt(
    LPDDHAL_BLTDATA pbd
    )
{
    DWORD dwFlags = pbd->dwFlags;
    PHELDRIVER pDrv = HelFindDriver(pbd->lpDD);
    HELSURF d;
    HELSURF s;
    HELKEYS keys;
    BOOL fFill = FALSE;
    BOOL fSame = FALSE;
    BOOL fStretch = FALSE;
    BOOL fMirrorX = FALSE;
    BOOL fMirrorY = FALSE;
    BOOL fReadDest;
    DWORD dwFillValue = 0;
    DWORD dwFillMask = 0xffffffff;
    RECT rcDstFull;
    RECT rcSrcFull;
    RECT rcDstSurf;
    RECT rcOne;
    const RECT *prcPieces;
    DWORD cPieces;
    RECT *prcDone = NULL;
    DWORD cDone = 0;
    LPBYTE pTemp = NULL;
    LONG *plMaps = NULL;
    PHELCONV pcv = NULL;
    HRESULT hr = DD_OK;
    DWORD i;

    ZeroMemory(&keys, sizeof(keys));
    ZeroMemory(&s, sizeof(s));

    if (dwFlags & ~HEL_BLT_FLAGS) {
        if (dwFlags & HEL_BLT_ALPHA) {
            return DDERR_NOALPHAHW;
        }
        if (dwFlags & HEL_BLT_ZBUFFER) {
            return DDERR_NOZBUFFERHW;
        }
        if (dwFlags & DDBLT_DDROPS) {
            return DDERR_NODDROPSHW;
        }
        if (dwFlags & DDBLT_ROTATIONANGLE) {
            return DDERR_NOROTATIONHW;
        }
        return DDERR_UNSUPPORTED;
    }

    if (!HelDescribeSurface(pbd->lpDDDestSurface, &d)) {
        return DDERR_INVALIDPIXELFORMAT;
    }
    if (d.pBits == NULL) {
        return DDERR_SURFACELOST;
    }

    /*
     * What to do.
     */
    if (dwFlags & DDBLT_COLORFILL) {
        fFill = TRUE;
        dwFillValue = pbd->bltFX.dwFillColor & d.pJunc->dwAllBits;
    } else if (dwFlags & DDBLT_DEPTHFILL) {
        if (!(d.pddpf->dwFlags & DDPF_ZBUFFER)) {
            return DDERR_INVALIDPARAMS;
        }
        fFill = TRUE;
        dwFillValue = pbd->bltFX.dwFillDepth & d.pJunc->dwAllBits;
        if (dwFlags & DDBLT_DEPTHFILLWRITEMASK) {
            dwFillMask = pbd->bltFX.dwZDestConstBitDepth;
        }
    } else {
        DWORD dwRop = (dwFlags & DDBLT_ROP) ? pbd->bltFX.dwROP : SRCCOPY;
        if (dwRop == BLACKNESS) {
            fFill = TRUE;
            dwFillValue = 0;
        } else if (dwRop == WHITENESS) {
            fFill = TRUE;
            dwFillValue = d.pJunc->dwAllBits;
        } else if (dwRop != SRCCOPY) {
            return DDERR_NORASTEROPHW;
        }
    }
    dwFillMask &= d.pJunc->dwAllBits;

    if (dwFlags & DDBLT_DDFX) {
        DWORD dwFX = pbd->bltFX.dwDDFX;
        if (dwFX & (DDBLTFX_ROTATE90 | DDBLTFX_ROTATE180 | DDBLTFX_ROTATE270)) {
            return DDERR_NOROTATIONHW;
        }
        if (dwFX & (DDBLTFX_ZBUFFERRANGE | DDBLTFX_ZBUFFERBASEDEST)) {
            return DDERR_NOZBUFFERHW;
        }
        if (dwFX & DDBLTFX_ARITHSTRETCHY) {
            return DDERR_UNSUPPORTED;
        }
        fMirrorX = (dwFX & DDBLTFX_MIRRORLEFTRIGHT) != 0;
        fMirrorY = (dwFX & DDBLTFX_MIRRORUPDOWN) != 0;
    }

    /*
     * The colour keys (main turns KEYSRC and KEYDEST into the OVERRIDE forms with the key
     * in bltFX; the plain forms are taken from the surfaces all the same).
     */
    if (dwFlags & DDBLT_KEYSRCOVERRIDE) {
        keys.dwFlags |= HELKEY_SRC;
        keys.dwSrcKey = pbd->bltFX.ddckSrcColorkey.dwColorSpaceLowValue;
    } else if ((dwFlags & DDBLT_KEYSRC) && pbd->lpDDSrcSurface != NULL) {
        keys.dwFlags |= HELKEY_SRC;
        keys.dwSrcKey = pbd->lpDDSrcSurface->ddckCKSrcBlt.dwColorSpaceLowValue;
    }
    if (dwFlags & DDBLT_KEYDESTOVERRIDE) {
        keys.dwFlags |= HELKEY_DEST;
        keys.dwDestKey = pbd->bltFX.ddckDestColorkey.dwColorSpaceLowValue;
    } else if (dwFlags & DDBLT_KEYDEST) {
        keys.dwFlags |= HELKEY_DEST;
        keys.dwDestKey = pbd->lpDDDestSurface->ddckCKDestBlt.dwColorSpaceLowValue;
    }
    if (fFill && keys.dwFlags != 0) {
        return DDERR_UNSUPPORTED;
    }

    /*
     * Where: the full destination rectangle and the pieces of it to draw.
     */
    SetRect(&rcDstSurf, 0, 0, (int)d.dwWidth, (int)d.dwHeight);
    HelRectFromRectl(&rcDstFull, pbd->IsClipped ? &pbd->rOrigDest : &pbd->rDest);
    if (pbd->IsClipped && pbd->prDestRects != NULL) {
        prcPieces = pbd->prDestRects;
        cPieces = pbd->dwRectCnt;
    } else {
        HelRectFromRectl(&rcOne, &pbd->rDest);
        prcPieces = &rcOne;
        cPieces = 1;
    }
    if (IsRectEmpty(&rcDstFull) || cPieces == 0) {
        return DD_OK;
    }

    if (!fFill) {
        RECT rcSrcSurf;

        if (pbd->lpDDSrcSurface == NULL) {
            return DDERR_INVALIDPARAMS;
        }
        if (!HelDescribeSurface(pbd->lpDDSrcSurface, &s)) {
            return DDERR_INVALIDPIXELFORMAT;
        }
        if (s.pBits == NULL) {
            return DDERR_SURFACELOST;
        }
        HelRectFromRectl(&rcSrcFull, pbd->IsClipped ? &pbd->rOrigSrc : &pbd->rSrc);
        SetRect(&rcSrcSurf, 0, 0, (int)s.dwWidth, (int)s.dwHeight);
        if (rcSrcFull.left < 0 || rcSrcFull.top < 0 ||
            rcSrcFull.right > rcSrcSurf.right || rcSrcFull.bottom > rcSrcSurf.bottom ||
            IsRectEmpty(&rcSrcFull)) {
            return DDERR_INVALIDRECT;
        }

        fSame = HelSameFormat(&d, &s);
        if (!fSame) {
            if (!d.fRgb || !(s.fRgb || s.fPal8)) {
                DPF(1, "HEL: no conversion from %ld-bit format %08lx to %ld-bit format %08lx",
                    s.dwBpp, s.pddpf->dwFlags, d.dwBpp, d.pddpf->dwFlags);
                return DDERR_UNSUPPORTED;
            }
        }
        fStretch = fMirrorX || fMirrorY ||
                   (rcSrcFull.right - rcSrcFull.left) != (rcDstFull.right - rcDstFull.left) ||
                   (rcSrcFull.bottom - rcSrcFull.top) != (rcDstFull.bottom - rcDstFull.top);

        /*
         * A source on the screen: read it first.
         */
        if (s.fPrimary && pDrv != NULL) {
            HelReadScreen(pDrv, &s, &rcSrcFull);
        }

        /*
         * One surface, overlapping areas: copy the source aside.
         */
        if (s.pBits == d.pBits) {
            RECT rcX;
            if (IntersectRect(&rcX, &rcSrcFull, &rcDstFull)) {
                LONG lWidth = rcSrcFull.right - rcSrcFull.left;
                LONG lHeight = rcSrcFull.bottom - rcSrcFull.top;
                LONG lTempPitch = (LONG)((lWidth * s.dwBytes + 3) & ~3);
                LONG y;

                pTemp = (LPBYTE)MemAlloc((UINT)(lTempPitch * lHeight));
                if (pTemp == NULL) {
                    return DDERR_OUTOFMEMORY;
                }
                for (y = 0; y < lHeight; y++) {
                    memcpy(pTemp + y * lTempPitch,
                           s.pBits + (LONG)(rcSrcFull.top + y) * s.lPitch +
                           (LONG)rcSrcFull.left * (LONG)s.dwBytes,
                           (SIZE_T)lWidth * s.dwBytes);
                }
                s.pBits = pTemp;
                s.lPitch = lTempPitch;
                s.dwWidth = (DWORD)lWidth;
                s.dwHeight = (DWORD)lHeight;
                s.fPrimary = FALSE;
                OffsetRect(&rcSrcFull, -rcSrcFull.left, -rcSrcFull.top);
            }
        }

        if (!fSame) {
            LPPALETTEENTRY pSrcPal = NULL;
            if (s.fPal8) {
                pSrcPal = HelSurfacePaletteEntries(pDrv, pbd->lpDDSrcSurface);
                if (pSrcPal == NULL) {
                    hr = DDERR_NOPALETTEATTACHED;
                    goto Done;
                }
            }
            pcv = (PHELCONV)MemAlloc(sizeof(HELCONV));
            if (pcv == NULL) {
                hr = DDERR_OUTOFMEMORY;
                goto Done;
            }
            HelPrepareConversion(pcv, &d, &s, pSrcPal);
        }
        keys.dwMask = d.dwKeyMask;
    }

    /*
     * A destination on the screen that keeps some of its pixels: read them first.
     */
    fReadDest = d.fPrimary && pDrv != NULL &&
                ((keys.dwFlags != 0) || (fFill && dwFillMask != d.pJunc->dwAllBits));

    if (d.fPrimary && cPieces > 1) {
        prcDone = (RECT *)MemAlloc(cPieces * sizeof(RECT));
        if (prcDone == NULL) {
            hr = DDERR_OUTOFMEMORY;
            goto Done;
        }
    } else {
        prcDone = &rcOne;
    }

    for (i = 0; i < cPieces; i++) {
        RECT rc;
        DWORD dwWidth;
        DWORD dwHeight;
        LPBYTE pDst;

        if (!IntersectRect(&rc, &prcPieces[i], &rcDstFull) ||
            !IntersectRect(&rc, &rc, &rcDstSurf)) {
            continue;
        }
        dwWidth = (DWORD)(rc.right - rc.left);
        dwHeight = (DWORD)(rc.bottom - rc.top);
        pDst = d.pBits + (LONG)rc.top * d.lPitch + (LONG)rc.left * (LONG)d.dwBytes;

        if (fReadDest) {
            HelReadScreen(pDrv, &d, &rc);
        }

        if (fFill) {
            d.pJunc->Fill(pDst, d.lPitch, dwWidth, dwHeight, dwFillValue, dwFillMask);
        } else if (fSame && !fStretch) {
            LONG xSrc = rc.left - rcDstFull.left + rcSrcFull.left;
            LONG ySrc = rc.top - rcDstFull.top + rcSrcFull.top;
            d.pJunc->Copy(pDst, d.lPitch,
                          s.pBits + ySrc * s.lPitch + xSrc * (LONG)s.dwBytes, s.lPitch,
                          dwWidth, dwHeight, &keys);
        } else {
            plMaps = (LONG *)MemAlloc((dwWidth + dwHeight) * sizeof(LONG));
            if (plMaps == NULL) {
                hr = DDERR_OUTOFMEMORY;
                break;
            }
            HelMakeMap(plMaps, rc.left, dwWidth, rcDstFull.left,
                       rcDstFull.right - rcDstFull.left, rcSrcFull.left,
                       rcSrcFull.right - rcSrcFull.left, fMirrorX);
            HelMakeMap(plMaps + dwWidth, rc.top, dwHeight, rcDstFull.top,
                       rcDstFull.bottom - rcDstFull.top, rcSrcFull.top,
                       rcSrcFull.bottom - rcSrcFull.top, fMirrorY);
            if (fSame) {
                d.pJunc->Stretch(pDst, d.lPitch, dwWidth, dwHeight, s.pBits, s.lPitch,
                                 plMaps, plMaps + dwWidth, &keys);
            } else {
                hr = HelConvertPiece(pcv, &d, pDst, dwWidth, dwHeight, &s, plMaps,
                                     plMaps + dwWidth, &keys);
            }
            MemFree(plMaps);
            plMaps = NULL;
            if (hr != DD_OK) {
                break;
            }
        }
        if (d.fPrimary) {
            prcDone[cDone++] = rc;
        }
    }

    /*
     * Put on the screen what was drawn into the primary (also after a failure part way:
     * what was drawn is in its memory).
     */
    if (d.fPrimary && pDrv != NULL && cDone != 0) {
        HWND hWnd = NULL;
        if (pbd->lpDDDestSurface->lpDDClipper != NULL &&
            pbd->lpDDDestSurface->lpDDClipper->lpGbl != NULL) {
            hWnd = (HWND)pbd->lpDDDestSurface->lpDDClipper->lpGbl->hWnd;
        }
        HelPresent(pDrv, &d, d.pBits, prcDone, cDone, hWnd);
    }

Done:
    if (prcDone != NULL && prcDone != &rcOne) {
        MemFree(prcDone);
    }
    if (pcv != NULL) {
        MemFree(pcv);
    }
    if (pTemp != NULL) {
        MemFree(pTemp);
    }
    return hr;
}

/*
 * Blt (HELDDSurface): main has checked the flags against the HEL's caps, the rectangles
 * against the surfaces, and computed the clip list.
 */
DWORD FAR PASCAL
HelBlt(
    LPDDHAL_BLTDATA pbd
    )
{
    pbd->ddRVal = HelDoBlt(pbd);
    return DDHAL_DRIVER_HANDLED;
}
