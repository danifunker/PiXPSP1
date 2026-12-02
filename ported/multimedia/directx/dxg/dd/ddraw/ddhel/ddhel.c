/*++

Module Name:

    ddhel.c

Abstract:

    DirectDraw's hardware emulation layer (HEL) for the NT port: what ddraw\main calls through
    the HEL entries of DDHAL_CALLBACKS (HELDD, HELDDSurface, HELDDPalette, HELDDExeBuf) when a
    surface is in system memory, which on the port is every surface: the display driver has
    no DirectDraw HAL yet, and ddraw runs emulation only (main\ddfake.c). Microsoft's HEL is
    in none of the source trees the port is built from (XP SP1, Server 2003, Windows 2000);
    this one is the port's own, written to what main expects of it. User mode, NT only.

    What it does:

      - HELInit: the HEL's capabilities (ddHELCaps, ddsHELCapsMore, the more and non-local
        caps when main allocated them) and its callbacks. The caps name only what is done
        here; ddcreate.c ANDs them with the driver's.
      - surfaces: plain memory from ddraw's heap for every surface of a create (flipping
        chains, mipmaps, cube maps, z-buffers, textures; 8, 16, 24 and 32 bits a pixel; a
        pitch that is a multiple of 4), freed at destroy unless the memory is the
        application's (DDSD_LPSURFACE) or Direct3D 8's. FOURCC formats and 1, 2 and 4 bit
        palettized surfaces are refused at CanCreateSurface. Execute buffers are plain
        memory too. HELAllocateSurfaceSysMem and HELFreeSurfaceSysMem serve main's late
        allocation (ddsurf.c).
      - the emulated primary: the memory of the primary surface is a shadow of the screen in
        the display's format. Lock reads the locked area back from the screen (unless
        DDLOCK_WRITEONLY) and returns the shadow; the last Unlock puts the area locked on
        the screen with SetDIBitsToDevice. Blt (helblt.c) does the same around a blit to or
        from the primary. So DD_Surface_Lock of the primary succeeds: the HEL never answers
        the 0xffbadbad of an unlockable primary (ddsacc.c, DDLOCK_FAILEMULATEDNTPRIMARY).
        Flip puts the target of the flip on the screen and leaves the exchange of the
        surfaces' memory to main, as for a driver's flip (see HelFlip).
      - Blt (helblt.c): colour and depth fill, SRCCOPY, BLACKNESS and WHITENESS, source and
        destination colour keys, nearest-neighbour stretch and shrink, mirroring, and
        conversion between RGB formats of different depths and masks (and from 8-bit
        palettized through its palette); the clip list main passes.
      - palettes: 256-entry palettes get a GDI palette (hHELGDIPalette), which main's GetDC
        of the primary selects and which shows an 8-bit primary on an 8-bit display;
        SetEntries keeps it current and shows the primary again.

    What it does not do: overlays (no DDCAPS_OVERLAY; UpdateOverlay and SetOverlayPosition
    answer DDERR_UNSUPPORTED), alpha blits, z-buffered blits, raster operations other than
    the three above, rotation, the DDBLTFX_ARITHSTRETCHY filter, colour key ranges, stereo,
    FOURCC surfaces (YUV, DXT), sprites and AlphaBlt (HELDDMiscellaneous2 stays empty), DCI
    and ModeX (there is no VGA to program). No SetMode either: on NT ddraw changes the mode
    itself (main\ddmodent.c, ChangeDisplaySettingsEx); ddmode.c, which calls HELDD.SetMode,
    is the Win9x module and not built. There are no locks of its own: main holds its lock
    (ENTER_DDRAW) around every HEL call.

--*/

#include "ddrawpr.h"
#include "helpriv.h"

#undef DPF_MODNAME
#define DPF_MODNAME "HEL"

/*
 * main's helper the HEL uses, which ddrawpr.h does not declare
 */
extern void DD_DoneDC(HDC hdc_dd);

/*
 * What the HEL relies on in main's structures: the start of a DDSURFACEDESC2 is that of a
 * DDSURFACEDESC (main passes the one as the other to CanCreateSurface), and a DDCOLORKEY
 * holds its low value first.
 */
C_ASSERT(FIELD_OFFSET(DDSURFACEDESC, dwFlags) == FIELD_OFFSET(DDSURFACEDESC2, dwFlags));
C_ASSERT(FIELD_OFFSET(DDSURFACEDESC, ddpfPixelFormat) == FIELD_OFFSET(DDSURFACEDESC2, ddpfPixelFormat));
C_ASSERT(FIELD_OFFSET(DDSURFACEDESC, ddsCaps) == FIELD_OFFSET(DDSURFACEDESC2, ddsCaps));
C_ASSERT(FIELD_OFFSET(DDCOLORKEY, dwColorSpaceLowValue) == 0);
C_ASSERT(sizeof(((LPDDRAWI_DDRAWPALETTE_GBL)0)->hHELGDIPalette) == sizeof(ULONG_PTR));

static PHELDRIVER HelDrivers;

/*
 * The memory of a surface: a block of ddraw's heap, aligned to 32 bytes, with a header
 * before the first byte that names the block and checks it at free.
 */
#define HEL_MEM_ALIGN   32
#define HEL_MEM_MAGIC   0x4d4c4548          // "HELM"

typedef struct _HELMEMHDR {
    LPVOID  pBase;                          // what MemAlloc returned
    DWORD   cbSize;
    DWORD   dwMagic;
} HELMEMHDR, *PHELMEMHDR;

static LPVOID
HelAllocBits(
    ULONGLONG cbSize
    )
{
    LPBYTE pBase;
    LPBYTE p;
    PHELMEMHDR pHdr;

    if (cbSize == 0 || cbSize > 0x40000000) {
        return NULL;
    }
    pBase = (LPBYTE)MemAlloc((UINT)cbSize + HEL_MEM_ALIGN + sizeof(HELMEMHDR));
    if (pBase == NULL) {
        return NULL;
    }
    p = (LPBYTE)(((ULONG_PTR)pBase + sizeof(HELMEMHDR) + HEL_MEM_ALIGN - 1) &
                 ~(ULONG_PTR)(HEL_MEM_ALIGN - 1));
    pHdr = (PHELMEMHDR)p - 1;
    pHdr->pBase = pBase;
    pHdr->cbSize = (DWORD)cbSize;
    pHdr->dwMagic = HEL_MEM_MAGIC;
    return p;
}

static BOOL
HelFreeBits(
    LPVOID p
    )
{
    PHELMEMHDR pHdr = (PHELMEMHDR)p - 1;
    BOOL fOurs = FALSE;

    /*
     * The header is read under a handler: a pointer that is not the HEL's (a surface
     * whose flags do not say so) may be the first byte of a page.
     */
    __try {
        fOurs = (pHdr->dwMagic == HEL_MEM_MAGIC);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fOurs = FALSE;
    }
    if (!fOurs) {
        DPF_ERR("Surface memory not allocated by the HEL; not freed");
        return FALSE;
    }
    pHdr->dwMagic = 0;
    MemFree(pHdr->pBase);
    return TRUE;
}

/*
 * The pitch GDI takes for a DIB of dwWidth pixels of dwBpp bits, which is also main's
 * ComputePitch for system memory: the bytes of a row rounded up to a DWORD.
 */
static LONG
HelDibPitch(
    DWORD dwWidth,
    DWORD dwBpp
    )
{
    return (LONG)((((ULONGLONG)dwWidth * dwBpp + 31) / 32) * 4);
}

/*
 * HELAllocateSurfaceSysMem (ddrawpr.h; main's LateAllocateSurfaceMem): memory for nHeight
 * rows of nWidth bytes. Returns it, its size and its pitch.
 */
LPVOID
HELAllocateSurfaceSysMem(
    LPDDRAWI_DDRAWSURFACE_LCL lpsurf_lcl,
    DWORD nWidth,
    DWORD nHeight,
    LPDWORD lpdwSurfaceSize,
    LPLONG lpSurfPitch
    )
{
    LONG lPitch = (LONG)((nWidth + 3) & ~3);
    ULONGLONG cbSize = (ULONGLONG)lPitch * nHeight;
    LPVOID p;

    p = HelAllocBits(cbSize);
    if (p == NULL) {
        DPF_ERR("Out of memory for a system memory surface");
        return NULL;
    }
    if (lpdwSurfaceSize != NULL) {
        *lpdwSurfaceSize = (DWORD)cbSize;
    }
    if (lpSurfPitch != NULL) {
        *lpSurfPitch = lPitch;
    }
    if (lpsurf_lcl != NULL && lpsurf_lcl->lpSurfMore != NULL) {
        lpsurf_lcl->lpSurfMore->dwBytesAllocated = (DWORD)cbSize;
    }
    return p;
}

/*
 * HELFreeSurfaceSysMem: free what HELAllocateSurfaceSysMem gave the surface.
 */
void
HELFreeSurfaceSysMem(
    LPDDRAWI_DDRAWSURFACE_LCL lpsurf_lcl
    )
{
    LPDDRAWI_DDRAWSURFACE_GBL lpGbl;

    if (lpsurf_lcl == NULL || (lpGbl = lpsurf_lcl->lpGbl) == NULL || lpGbl->fpVidMem == 0) {
        return;
    }
    if (HelFreeBits((LPVOID)lpGbl->fpVidMem)) {
        lpGbl->fpVidMem = 0;
        if (lpsurf_lcl->lpSurfMore != NULL) {
            lpsurf_lcl->lpSurfMore->dwBytesAllocated = 0;
        }
    }
}

/*
 * The state of a driver object.
 */
PHELDRIVER
HelFindDriver(
    LPDDRAWI_DIRECTDRAW_GBL pdrv
    )
{
    PHELDRIVER pDrv;

    for (pDrv = HelDrivers; pDrv != NULL; pDrv = pDrv->pNext) {
        if (pDrv->pdrv == pdrv) {
            return pDrv;
        }
    }
    return NULL;
}

static VOID
HelDropScreenDC(
    PHELDRIVER pDrv
    )
{
    if (pDrv->hdcScreen != NULL) {
        SelectPalette(pDrv->hdcScreen, (HPALETTE)GetStockObject(DEFAULT_PALETTE), FALSE);
        DD_DoneDC(pDrv->hdcScreen);
        pDrv->hdcScreen = NULL;
    }
}

/*
 * The DC of the display device the driver object stands for (main's DD_CreateDC of its
 * name), made at first use and again after a mode change.
 */
HDC
HelScreenDC(
    PHELDRIVER pDrv
    )
{
    if (pDrv->hdcScreen == NULL) {
        pDrv->hdcScreen = DD_CreateDC(pDrv->pdrv->cDriverName);
        if (pDrv->hdcScreen == NULL) {
            DPF_ERR("Could not create a DC of the display");
        }
    }
    return pDrv->hdcScreen;
}

static PHELLOCK
HelFindLock(
    PHELDRIVER pDrv,
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf,
    BOOL fCreate
    )
{
    PHELLOCK pLock;

    for (pLock = pDrv->pLocks; pLock != NULL; pLock = pLock->pNext) {
        if (pLock->lpSurf == lpSurf) {
            return pLock;
        }
    }
    if (!fCreate) {
        return NULL;
    }
    pLock = (PHELLOCK)MemAlloc(sizeof(HELLOCK));
    if (pLock != NULL) {
        pLock->lpSurf = lpSurf;
        pLock->pNext = pDrv->pLocks;
        pDrv->pLocks = pLock;
    }
    return pLock;
}

static VOID
HelRemoveLock(
    PHELDRIVER pDrv,
    PHELLOCK pLock
    )
{
    PHELLOCK *ppLock;

    for (ppLock = &pDrv->pLocks; *ppLock != NULL; ppLock = &(*ppLock)->pNext) {
        if (*ppLock == pLock) {
            *ppLock = pLock->pNext;
            MemFree(pLock);
            return;
        }
    }
}

/*
 * A surface is going: forget what the HEL holds of it.
 */
static VOID
HelForgetSurface(
    LPDDRAWI_DIRECTDRAW_GBL pdrv,
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf
    )
{
    PHELDRIVER pDrv = HelFindDriver(pdrv);
    PHELLOCK pLock;

    if (pDrv == NULL) {
        return;
    }
    pLock = HelFindLock(pDrv, lpSurf, FALSE);
    if (pLock != NULL) {
        HelRemoveLock(pDrv, pLock);
    }
}

/*
 * The emulated primary: the primary surface of a display driver object. Only the surface
 * with DDSCAPS_PRIMARYSURFACE is on the screen; the back buffers of its chain are not (the
 * caps stay with the surface objects when main exchanges their memory at a flip, the
 * ISGDISURFACE flag does not).
 */
BOOL
HelIsPrimary(
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf
    )
{
    return (lpSurf->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE) &&
           (lpSurf->lpGbl->lpDD->dwFlags & DDRAWI_DISPLAYDRV);
}

/*
 * A pixel format the HEL can hold in a surface: 8-bit palettized, RGB (with or without
 * alpha), luminance and bump formats of 8, 16, 24 or 32 bits, z-buffers of 16, 24 or 32
 * bits (stencil included).
 */
static BOOL
HelFormatSupported(
    LPDDPIXELFORMAT pddpf
    )
{
    DWORD dwFlags = pddpf->dwFlags;
    DWORD dwBits = pddpf->dwRGBBitCount;

    if (dwFlags & (DDPF_FOURCC | DDPF_YUV | DDPF_PALETTEINDEXED1 | DDPF_PALETTEINDEXED2 |
                   DDPF_PALETTEINDEXED4 | DDPF_PALETTEINDEXEDTO8 | DDPF_COMPRESSED)) {
        return FALSE;
    }
    if (dwFlags & DDPF_PALETTEINDEXED8) {
        return dwBits == 8;
    }
    if (dwFlags & DDPF_ZBUFFER) {
        return dwBits == 16 || dwBits == 24 || dwBits == 32;
    }
    if (dwFlags & (DDPF_RGB | DDPF_LUMINANCE | DDPF_BUMPDUDV | DDPF_ALPHAPIXELS)) {
        return dwBits == 8 || dwBits == 16 || dwBits == 24 || dwBits == 32;
    }
    return FALSE;
}

/*
 * A surface as the blitter sees it. FALSE for a format the HEL does not draw.
 */
BOOL
HelDescribeSurface(
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf,
    PHELSURF pSurf
    )
{
    LPDDRAWI_DDRAWSURFACE_GBL lpGbl = lpSurf->lpGbl;
    LPDDPIXELFORMAT pddpf;
    PCHELJUNCTION pJunc;

    ZeroMemory(pSurf, sizeof(*pSurf));
    GET_PIXEL_FORMAT(lpSurf, lpGbl, pddpf);
    if (!HelFormatSupported(pddpf)) {
        return FALSE;
    }

    /*
     * (The memory of the primary's chain is the HEL's, at the pitch of a DIB; see
     * HelCreateSurface for who sets another, and when.)
     */
    if (lpGbl->fpVidMem != 0 &&
        ((lpSurf->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE) ||
         (lpSurf->dwFlags & DDRAWISURF_PARTOFPRIMARYCHAIN)) &&
        (lpGbl->lpDD->dwFlags & DDRAWI_DISPLAYDRV)) {
        LONG lDib = HelDibPitch(lpGbl->wWidth, pddpf->dwRGBBitCount);
        if (lDib > 0 && lpGbl->lPitch != lDib) {
            lpGbl->lPitch = lDib;
        }
    }

    pSurf->lpLcl = lpSurf;
    pSurf->pBits = (LPBYTE)lpGbl->fpVidMem;
    pSurf->lPitch = lpGbl->lPitch;
    pSurf->dwWidth = lpGbl->wWidth;
    pSurf->dwHeight = lpGbl->wHeight;
    pSurf->pddpf = pddpf;
    pSurf->dwBpp = pddpf->dwRGBBitCount;
    pSurf->dwBytes = pSurf->dwBpp / 8;
    pSurf->fPal8 = (pddpf->dwFlags & DDPF_PALETTEINDEXED8) != 0;
    pSurf->fRgb = !pSurf->fPal8 && (pddpf->dwFlags & DDPF_RGB) &&
                  (pddpf->dwRBitMask | pddpf->dwGBitMask | pddpf->dwBBitMask) != 0;
    pSurf->fPrimary = HelIsPrimary(lpSurf);

    /*
     * The table main chose for the surface (lpSurfMore->rgjunc), if it is of this depth.
     */
    pJunc = (PCHELJUNCTION)lpSurf->lpSurfMore->rgjunc;
    if (pJunc == NULL || pJunc->dwBitsPerPixel != pSurf->dwBpp) {
        pJunc = HelJunctionForDepth(pSurf->dwBpp);
    }
    pSurf->pJunc = pJunc;

    /*
     * The bits a colour key compares: the colour bits of an RGB format, all bits else.
     */
    if (pSurf->fRgb) {
        pSurf->dwKeyMask = pddpf->dwRBitMask | pddpf->dwGBitMask | pddpf->dwBBitMask;
    } else {
        pSurf->dwKeyMask = pJunc->dwAllBits;
    }
    return pJunc != NULL && pSurf->dwBytes != 0;
}

/*
 * The colours of an 8-bit surface: its palette, or for the primary the palette last
 * attached to it. NULL if it has none in PALETTEENTRY form.
 */
LPPALETTEENTRY
HelSurfacePaletteEntries(
    PHELDRIVER pDrv,
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf
    )
{
    LPDDRAWI_DDRAWPALETTE_GBL lpPal = NULL;

    if (lpSurf->lpDDPalette != NULL) {
        lpPal = lpSurf->lpDDPalette->lpLcl->lpGbl;
    } else if (pDrv != NULL && HelIsPrimary(lpSurf)) {
        lpPal = pDrv->lpPrimaryPal;
    }
    if (lpPal == NULL || lpPal->lpColorTable == NULL ||
        (lpPal->dwFlags & DDRAWIPAL_STORED_8INDEX)) {
        return NULL;
    }
    return lpPal->lpColorTable;
}

static BOOL
HelScreenIsPalettized(
    PHELDRIVER pDrv
    )
{
    HDC hdc = HelScreenDC(pDrv);

    return hdc != NULL && (GetDeviceCaps(hdc, RASTERCAPS) & RC_PALETTE);
}

/*
 * Show the whole primary again (its palette changed).
 */
static VOID
HelShowPrimary(
    PHELDRIVER pDrv,
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf
    )
{
    HELSURF s;
    RECT rc;

    if (!HelDescribeSurface(lpSurf, &s) || s.pBits == NULL || SURFACE_LOST(lpSurf)) {
        return;
    }
    SetRect(&rc, 0, 0, (int)s.dwWidth, (int)s.dwHeight);
    HelPresent(pDrv, &s, s.pBits, &rc, 1, NULL);
}

/****************************************************************************
 *
 * DIRECTDRAW object callbacks (HELDD)
 *
 ***************************************************************************/

/*
 * CanCreateSurface: refuse what the HEL cannot hold.
 */
static DWORD FAR PASCAL
HelCanCreateSurface(
    LPDDHAL_CANCREATESURFACEDATA pccsd
    )
{
    LPDDSURFACEDESC pddsd = pccsd->lpDDSurfaceDesc;
    DWORD dwCaps = pddsd->ddsCaps.dwCaps;

    pccsd->ddRVal = DD_OK;
    if (dwCaps & DDSCAPS_OVERLAY) {
        pccsd->ddRVal = DDERR_NOOVERLAYHW;
    } else if (dwCaps & (DDSCAPS_ALPHA | DDSCAPS_VIDEOPORT | DDSCAPS_OPTIMIZED)) {
        pccsd->ddRVal = DDERR_INVALIDCAPS;
    } else if ((pddsd->dwFlags & DDSD_PIXELFORMAT) &&
               !HelFormatSupported(&pddsd->ddpfPixelFormat)) {
        DPF(2, "HEL: pixel format not supported (flags %08lx, %ld bits)",
            pddsd->ddpfPixelFormat.dwFlags, pddsd->ddpfPixelFormat.dwRGBBitCount);
        pccsd->ddRVal = DDERR_INVALIDPIXELFORMAT;
    }
    return DDHAL_DRIVER_HANDLED;
}

/*
 * CreateSurface: memory for every surface of the list that has none (main has set width,
 * height, pitch and format; a surface with memory of the application or of Direct3D 8
 * already has its fpVidMem). The surfaces of the primary's chain get the pitch of a DIB,
 * so that their memory can go to SetDIBitsToDevice as it is (main gives the primary the
 * pitch of the mode, which for 24 bits need not be one).
 */
static DWORD FAR PASCAL
HelCreateSurface(
    LPDDHAL_CREATESURFACEDATA pcsd
    )
{
    DWORD i;
    LPBYTE pfAlloc;

    pcsd->ddRVal = DD_OK;
    if (pcsd->dwSCnt == 0) {
        return DDHAL_DRIVER_HANDLED;
    }
    pfAlloc = (LPBYTE)MemAlloc(pcsd->dwSCnt);
    if (pfAlloc == NULL) {
        pcsd->ddRVal = DDERR_OUTOFMEMORY;
        return DDHAL_DRIVER_HANDLED;
    }

    for (i = 0; i < pcsd->dwSCnt; i++) {
        LPDDRAWI_DDRAWSURFACE_LCL lpSurf = pcsd->lplpSList[i];
        LPDDRAWI_DDRAWSURFACE_GBL lpGbl = lpSurf->lpGbl;
        LPDDPIXELFORMAT pddpf;
        ULONGLONG cbSize;
        LPVOID p;

        if (lpGbl->fpVidMem != 0) {
            /*
             * A primary surface that has its memory: the second object of a process for the
             * same display (opengl32.dll makes a DirectDraw object and a primary surface of
             * its own when it is loaded) shares the surface of the first, and main has just
             * given that surface the pitch of the mode again (ddcsurf.c), which is not the
             * pitch its memory was made with. Nothing drawn to the primary surface reached
             * the screen from then on (HelPresent refuses a pitch that is not a DIB's), for
             * every program that uses DirectDraw and loads OpenGL, so every program of
             * Direct3D 7 and before since the device of the port draws with OpenGL.
             */
            if ((lpSurf->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE) ||
                (lpSurf->dwFlags & DDRAWISURF_PARTOFPRIMARYCHAIN)) {
                GET_PIXEL_FORMAT(lpSurf, lpGbl, pddpf);
                if (HelFormatSupported(pddpf)) {
                    lpGbl->lPitch = HelDibPitch(lpGbl->wWidth, pddpf->dwRGBBitCount);
                }
            }
            continue;
        }

        if (lpSurf->ddsCaps.dwCaps & DDSCAPS_EXECUTEBUFFER) {
            cbSize = lpGbl->dwLinearSize;
        } else {
            GET_PIXEL_FORMAT(lpSurf, lpGbl, pddpf);
            if (!HelFormatSupported(pddpf)) {
                pcsd->ddRVal = DDERR_INVALIDPIXELFORMAT;
                break;
            }
            if ((lpSurf->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE) ||
                (lpSurf->dwFlags & DDRAWISURF_PARTOFPRIMARYCHAIN)) {
                lpGbl->lPitch = HelDibPitch(lpGbl->wWidth, pddpf->dwRGBBitCount);
            }
            if (lpGbl->lPitch <= 0) {
                pcsd->ddRVal = DDERR_INVALIDPIXELFORMAT;
                break;
            }
            cbSize = (ULONGLONG)lpGbl->lPitch * lpGbl->wHeight;
        }

        p = HelAllocBits(cbSize);
        if (p == NULL) {
            DPF_ERR("Out of memory for a system memory surface");
            pcsd->ddRVal = (cbSize == 0) ? DDERR_INVALIDPARAMS : DDERR_OUTOFMEMORY;
            break;
        }
        lpGbl->fpVidMem = (FLATPTR)p;
        lpGbl->lpVidMemHeap = NULL;
        lpSurf->lpSurfMore->dwBytesAllocated = (DWORD)cbSize;
        pfAlloc[i] = TRUE;
    }

    if (pcsd->ddRVal != DD_OK) {
        /*
         * Undo what this call allocated; main frees the surface objects.
         */
        for (i = 0; i < pcsd->dwSCnt; i++) {
            if (pfAlloc[i]) {
                LPDDRAWI_DDRAWSURFACE_LCL lpSurf = pcsd->lplpSList[i];
                HelFreeBits((LPVOID)lpSurf->lpGbl->fpVidMem);
                lpSurf->lpGbl->fpVidMem = 0;
                lpSurf->lpSurfMore->dwBytesAllocated = 0;
            }
        }
    }
    MemFree(pfAlloc);
    return DDHAL_DRIVER_HANDLED;
}

/*
 * CreatePalette: the palette is the HEL's (DDRAWIPAL_INHEL: main sends its SetEntries and
 * DestroyPalette here). A 256-entry palette of colours gets a GDI palette.
 */
static HPALETTE
HelMakeGdiPalette(
    LPPALETTEENTRY pEntries
    )
{
    struct {
        WORD palVersion;
        WORD palNumEntries;
        PALETTEENTRY palPalEntry[256];
    } lp;
    DWORD i;

    lp.palVersion = 0x300;
    lp.palNumEntries = 256;
    for (i = 0; i < 256; i++) {
        lp.palPalEntry[i] = pEntries[i];
        lp.palPalEntry[i].peFlags = PC_NOCOLLAPSE;
    }
    return CreatePalette((LOGPALETTE *)&lp);
}

static DWORD FAR PASCAL
HelCreatePalette(
    LPDDHAL_CREATEPALETTEDATA pcpd
    )
{
    LPDDRAWI_DDRAWPALETTE_GBL lpPal = pcpd->lpDDPalette;

    pcpd->ddRVal = DD_OK;
    lpPal->dwFlags |= DDRAWIPAL_INHEL;
    lpPal->hHELGDIPalette = NULL;
    if ((lpPal->dwFlags & DDRAWIPAL_256) && !(lpPal->dwFlags & DDRAWIPAL_STORED_8INDEX) &&
        lpPal->lpColorTable != NULL) {
        lpPal->hHELGDIPalette = HelMakeGdiPalette(lpPal->lpColorTable);
        if (lpPal->hHELGDIPalette == NULL) {
            DPF_ERR("Could not create a GDI palette");
            pcpd->ddRVal = DDERR_OUTOFMEMORY;
        }
    }
    return DDHAL_DRIVER_HANDLED;
}

/*
 * DestroyDriver: the driver object goes; drop the HEL's state of it.
 */
static DWORD FAR PASCAL
HelDestroyDriver(
    LPDDHAL_DESTROYDRIVERDATA pddd
    )
{
    PHELDRIVER *ppDrv;

    for (ppDrv = &HelDrivers; *ppDrv != NULL; ppDrv = &(*ppDrv)->pNext) {
        PHELDRIVER pDrv = *ppDrv;
        if (pDrv->pdrv == pddd->lpDD) {
            *ppDrv = pDrv->pNext;
            while (pDrv->pLocks != NULL) {
                HelRemoveLock(pDrv, pDrv->pLocks);
            }
            HelDropScreenDC(pDrv);
            MemFree(pDrv);
            break;
        }
    }
    pddd->ddRVal = DD_OK;
    return DDHAL_DRIVER_HANDLED;
}

/****************************************************************************
 *
 * DIRECTDRAWSURFACE object callbacks (HELDDSurface)
 *
 ***************************************************************************/

/*
 * DestroySurface: free the surface's memory, unless it is the application's or Direct3D
 * 8's (or marked DDHELDONTFREE).
 */
static DWORD FAR PASCAL
HelDestroySurface(
    LPDDHAL_DESTROYSURFACEDATA pdsd
    )
{
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf = pdsd->lpDDSurface;
    LPDDRAWI_DDRAWSURFACE_GBL lpGbl = lpSurf->lpGbl;

    HelForgetSurface(pdsd->lpDD, lpSurf);
    if (lpGbl->fpVidMem != 0 &&
        !(lpGbl->dwGlobalFlags & (DDRAWISURFGBL_ISCLIENTMEM | DDRAWISURFGBL_DX8SURFACE |
                                  DDRAWISURFGBL_DDHELDONTFREE))) {
        HelFreeBits((LPVOID)lpGbl->fpVidMem);
    }
    lpGbl->fpVidMem = 0;
    lpSurf->lpSurfMore->dwBytesAllocated = 0;
    pdsd->ddRVal = DD_OK;
    return DDHAL_DRIVER_HANDLED;
}

/*
 * Lock: the address of the area locked. For the emulated primary the area is first read
 * back from the screen (unless the lock is write-only, or the surface is locked already,
 * when the reading could undo what the application wrote under the first lock), and the
 * HEL remembers the area to show at the last Unlock.
 */
static DWORD FAR PASCAL
HelLock(
    LPDDHAL_LOCKDATA pld
    )
{
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf = pld->lpDDSurface;
    HELSURF s;
    RECT rc;

    if (!HelDescribeSurface(lpSurf, &s)) {
        pld->ddRVal = DDERR_INVALIDPIXELFORMAT;
        return DDHAL_DRIVER_HANDLED;
    }
    if (s.pBits == NULL) {
        pld->ddRVal = DDERR_SURFACELOST;
        return DDHAL_DRIVER_HANDLED;
    }

    SetRect(&rc, 0, 0, (int)s.dwWidth, (int)s.dwHeight);
    if (pld->bHasRect) {
        /*
         * main checked the area against the surface (ddsacc.c); an empty one gives the
         * address of its corner, with nothing to read or show.
         */
        if (pld->rArea.left < 0 || pld->rArea.top < 0 ||
            pld->rArea.left > pld->rArea.right || pld->rArea.top > pld->rArea.bottom ||
            pld->rArea.right > (LONG)s.dwWidth || pld->rArea.bottom > (LONG)s.dwHeight) {
            pld->ddRVal = DDERR_INVALIDRECT;
            return DDHAL_DRIVER_HANDLED;
        }
        SetRect(&rc, pld->rArea.left, pld->rArea.top, pld->rArea.right, pld->rArea.bottom);
    }

    if (s.fPrimary) {
        PHELDRIVER pDrv = HelFindDriver(pld->lpDD);
        PHELLOCK pLock = (pDrv != NULL) ? HelFindLock(pDrv, lpSurf, TRUE) : NULL;

        if (pLock == NULL) {
            pld->ddRVal = DDERR_OUTOFMEMORY;
            return DDHAL_DRIVER_HANDLED;
        }
        if (!IsRectEmpty(&rc)) {
            if (pLock->cLocks == 0 && !(pld->dwFlags & DDLOCK_WRITEONLY)) {
                HelReadScreen(pDrv, &s, &rc);
            }
            if (!(pld->dwFlags & DDLOCK_READONLY)) {
                if (pLock->fWritten) {
                    UnionRect(&pLock->rcArea, &pLock->rcArea, &rc);
                } else {
                    pLock->rcArea = rc;
                    pLock->fWritten = TRUE;
                }
            }
        }
        pLock->cLocks++;
    }

    pld->lpSurfData = s.pBits + (LONG)rc.top * s.lPitch + (LONG)rc.left * (LONG)s.dwBytes;
    pld->ddRVal = DD_OK;
    return DDHAL_DRIVER_HANDLED;
}

/*
 * Unlock: for the emulated primary, show what was locked for writing when the last lock
 * goes.
 */
static DWORD FAR PASCAL
HelUnlock(
    LPDDHAL_UNLOCKDATA puld
    )
{
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf = puld->lpDDSurface;

    puld->ddRVal = DD_OK;
    if (HelIsPrimary(lpSurf)) {
        PHELDRIVER pDrv = HelFindDriver(puld->lpDD);
        PHELLOCK pLock = (pDrv != NULL) ? HelFindLock(pDrv, lpSurf, FALSE) : NULL;

        if (pLock != NULL && pLock->cLocks != 0 && --pLock->cLocks == 0) {
            if (pLock->fWritten) {
                HELSURF s;
                if (HelDescribeSurface(lpSurf, &s) && s.pBits != NULL) {
                    HelPresent(pDrv, &s, s.pBits, &pLock->rcArea, 1, NULL);
                }
            }
            HelRemoveLock(pDrv, pLock);
        }
    }
    return DDHAL_DRIVER_HANDLED;
}

/*
 * Flip of the primary's chain: put the target on the screen.
 *
 * The exchange of the surfaces' memory is main's: for a flip the HEL answers HANDLED,
 * main returns at once and exchanges nothing (ddsurf.c: "emulation, does not need the
 * pointers rotated"; the Win9x HEL copied the back buffer to the screen and left both as
 * they were). The HEL answers NOTHANDLED instead, after showing the target, so that main
 * goes on as after a driver's flip: it moves the memory of each surface of the chain to
 * the next (the target's memory becomes the front buffer's, the front's goes to the back),
 * keeps fpPrimary and the GDI flag with the memory, and tells Direct3D of the flip
 * (pSurfaceFlipNotify). The front buffer then holds what is on the screen, and the back
 * buffer the frame shown before, as on hardware.
 */
static DWORD FAR PASCAL
HelFlip(
    LPDDHAL_FLIPDATA pfd
    )
{
    LPDDRAWI_DDRAWSURFACE_LCL lpCurr = pfd->lpSurfCurr;
    LPDDRAWI_DDRAWSURFACE_LCL lpTarg = pfd->lpSurfTarg;
    HELSURF sCurr;
    HELSURF sTarg;
    PHELDRIVER pDrv;
    RECT rc;

    if (!HelIsPrimary(lpCurr)) {
        /*
         * main calls the HEL for the primary's chain or a visible overlay, and the HEL
         * has no overlays.
         */
        pfd->ddRVal = DDERR_NOFLIPHW;
        return DDHAL_DRIVER_HANDLED;
    }
    if (!HelDescribeSurface(lpCurr, &sCurr) || !HelDescribeSurface(lpTarg, &sTarg)) {
        pfd->ddRVal = DDERR_INVALIDPIXELFORMAT;
        return DDHAL_DRIVER_HANDLED;
    }
    if (sCurr.pBits == NULL || sTarg.pBits == NULL) {
        pfd->ddRVal = DDERR_SURFACELOST;
        return DDHAL_DRIVER_HANDLED;
    }
    if (sTarg.lPitch != sCurr.lPitch || sTarg.dwWidth != sCurr.dwWidth ||
        sTarg.dwHeight != sCurr.dwHeight || sTarg.dwBpp != sCurr.dwBpp) {
        DPF_ERR("Flip between surfaces of different size or format");
        pfd->ddRVal = DDERR_INVALIDPARAMS;
        return DDHAL_DRIVER_HANDLED;
    }

    pDrv = HelFindDriver(pfd->lpDD);
    if (pDrv != NULL) {
        SetRect(&rc, 0, 0, (int)sCurr.dwWidth, (int)sCurr.dwHeight);
        HelPresent(pDrv, &sCurr, sTarg.pBits, &rc, 1, NULL);
    }
    pfd->ddRVal = DD_OK;
    return DDHAL_DRIVER_NOTHANDLED;
}

/*
 * SetColorKey: main keeps the key in the surface (ddckCKSrcBlt, ddckCKDestBlt) and the
 * blitter reads it there.
 */
static DWORD FAR PASCAL
HelSetColorKey(
    LPDDHAL_SETCOLORKEYDATA psckd
    )
{
    if (psckd->dwFlags & (DDCKEY_SRCOVERLAY | DDCKEY_DESTOVERLAY)) {
        psckd->ddRVal = DDERR_NOOVERLAYHW;
    } else {
        psckd->ddRVal = DD_OK;
    }
    return DDHAL_DRIVER_HANDLED;
}

/*
 * AddAttachedSurface: any system memory surfaces may be attached (main checks the kinds).
 */
static DWORD FAR PASCAL
HelAddAttachedSurface(
    LPDDHAL_ADDATTACHEDSURFACEDATA paasd
    )
{
    paasd->ddRVal = DD_OK;
    return DDHAL_DRIVER_HANDLED;
}

static DWORD FAR PASCAL
HelUpdateOverlay(
    LPDDHAL_UPDATEOVERLAYDATA puod
    )
{
    puod->ddRVal = DDERR_UNSUPPORTED;
    return DDHAL_DRIVER_HANDLED;
}

static DWORD FAR PASCAL
HelSetOverlayPosition(
    LPDDHAL_SETOVERLAYPOSITIONDATA psopd
    )
{
    psopd->ddRVal = DDERR_UNSUPPORTED;
    return DDHAL_DRIVER_HANDLED;
}

/*
 * Realize a palette in the display DC (an 8-bit display).
 */
static VOID
HelRealizeOnScreen(
    PHELDRIVER pDrv,
    LPDDRAWI_DDRAWPALETTE_GBL lpPal
    )
{
    HDC hdc = HelScreenDC(pDrv);

    if (hdc != NULL && lpPal->hHELGDIPalette != NULL) {
        SelectPalette(hdc, lpPal->hHELGDIPalette, FALSE);
        RealizePalette(hdc);
    }
}

/*
 * SetPalette: main attaches the palette to the surface after this returns. The HEL notes
 * the palette of the primary: an 8-bit primary is shown through it.
 */
static DWORD FAR PASCAL
HelSetPalette(
    LPDDHAL_SETPALETTEDATA pspd
    )
{
    LPDDRAWI_DDRAWSURFACE_LCL lpSurf = pspd->lpDDSurface;
    PHELDRIVER pDrv = HelFindDriver(pspd->lpDD);

    pspd->ddRVal = DD_OK;
    if (pDrv != NULL && HelIsPrimary(lpSurf)) {
        if (pspd->Attach) {
            pDrv->lpPrimaryPal = pspd->lpDDPalette;
            if (pspd->lpDDPalette != NULL && HelScreenIsPalettized(pDrv)) {
                HelRealizeOnScreen(pDrv, pspd->lpDDPalette);
                HelShowPrimary(pDrv, lpSurf);
            }
        } else if (pDrv->lpPrimaryPal == pspd->lpDDPalette) {
            pDrv->lpPrimaryPal = NULL;
        }
    }
    return DDHAL_DRIVER_HANDLED;
}

/****************************************************************************
 *
 * DIRECTDRAWPALETTE object callbacks (HELDDPalette)
 *
 ***************************************************************************/

/*
 * SetEntries: main has copied the entries into lpColorTable. Bring the GDI palette up to
 * date; if it is the primary's on an 8-bit display, show the primary again with it.
 */
static DWORD FAR PASCAL
HelSetEntries(
    LPDDHAL_SETENTRIESDATA psed
    )
{
    LPDDRAWI_DDRAWPALETTE_GBL lpPal = psed->lpDDPalette;
    PHELDRIVER pDrv = HelFindDriver(psed->lpDD);

    psed->ddRVal = DD_OK;
    if (lpPal->hHELGDIPalette != NULL && psed->dwBase < 256) {
        PALETTEENTRY pe[256];
        DWORD dwCount = min(psed->dwNumEntries, 256 - psed->dwBase);
        DWORD i;

        for (i = 0; i < dwCount; i++) {
            pe[i] = lpPal->lpColorTable[psed->dwBase + i];
            pe[i].peFlags = PC_NOCOLLAPSE;
        }
        SetPaletteEntries(lpPal->hHELGDIPalette, psed->dwBase, dwCount, pe);

        if (pDrv != NULL && pDrv->lpPrimaryPal == lpPal && HelScreenIsPalettized(pDrv)) {
            LPDDRAWI_DIRECTDRAW_LCL pdrv_lcl = lpPal->lpDD_lcl;
            HelRealizeOnScreen(pDrv, lpPal);
            if (pdrv_lcl != NULL && pdrv_lcl->lpPrimary != NULL &&
                pdrv_lcl->lpPrimary->lpLcl->lpDDPalette != NULL &&
                pdrv_lcl->lpPrimary->lpLcl->lpDDPalette->lpLcl->lpGbl == lpPal) {
                HelShowPrimary(pDrv, pdrv_lcl->lpPrimary->lpLcl);
            }
        }
    }
    return DDHAL_DRIVER_HANDLED;
}

/*
 * DestroyPalette: delete the GDI palette (taken out of the DCs that may hold it first:
 * GDI does not delete a palette selected in a DC).
 */
static DWORD FAR PASCAL
HelDestroyPalette(
    LPDDHAL_DESTROYPALETTEDATA pdpd
    )
{
    LPDDRAWI_DDRAWPALETTE_GBL lpPal = pdpd->lpDDPalette;
    PHELDRIVER pDrv = HelFindDriver(pdpd->lpDD);
    HPALETTE hpal = lpPal->hHELGDIPalette;

    if (pDrv != NULL && pDrv->lpPrimaryPal == lpPal) {
        pDrv->lpPrimaryPal = NULL;
    }
    if (hpal != NULL) {
        HPALETTE hpalDefault = (HPALETTE)GetStockObject(DEFAULT_PALETTE);
        if (pDrv != NULL && pDrv->hdcScreen != NULL &&
            GetCurrentObject(pDrv->hdcScreen, OBJ_PAL) == hpal) {
            SelectPalette(pDrv->hdcScreen, hpalDefault, FALSE);
        }
        if (lpPal->lpDD_lcl != NULL && lpPal->lpDD_lcl->hDC != 0 &&
            GetCurrentObject((HDC)lpPal->lpDD_lcl->hDC, OBJ_PAL) == hpal) {
            SelectPalette((HDC)lpPal->lpDD_lcl->hDC, hpalDefault, FALSE);
        }
        DeleteObject(hpal);
        lpPal->hHELGDIPalette = NULL;
    }
    pdpd->ddRVal = DD_OK;
    return DDHAL_DRIVER_HANDLED;
}

/****************************************************************************
 *
 * Execute buffers (HELDDExeBuf): plain memory of dwLinearSize bytes
 *
 ***************************************************************************/

static DWORD FAR PASCAL
HelCanCreateExecuteBuffer(
    LPDDHAL_CANCREATESURFACEDATA pccsd
    )
{
    pccsd->ddRVal = DD_OK;
    return DDHAL_DRIVER_HANDLED;
}

static DWORD FAR PASCAL
HelCreateExecuteBuffer(
    LPDDHAL_CREATESURFACEDATA pcsd
    )
{
    return HelCreateSurface(pcsd);
}

static DWORD FAR PASCAL
HelDestroyExecuteBuffer(
    LPDDHAL_DESTROYSURFACEDATA pdsd
    )
{
    return HelDestroySurface(pdsd);
}

static DWORD FAR PASCAL
HelLockExecuteBuffer(
    LPDDHAL_LOCKDATA pld
    )
{
    LPDDRAWI_DDRAWSURFACE_GBL lpGbl = pld->lpDDSurface->lpGbl;

    if (lpGbl->fpVidMem == 0) {
        pld->ddRVal = DDERR_SURFACELOST;
    } else {
        pld->lpSurfData = (LPVOID)lpGbl->fpVidMem;
        pld->ddRVal = DD_OK;
    }
    return DDHAL_DRIVER_HANDLED;
}

static DWORD FAR PASCAL
HelUnlockExecuteBuffer(
    LPDDHAL_UNLOCKDATA puld
    )
{
    puld->ddRVal = DD_OK;
    return DDHAL_DRIVER_HANDLED;
}

/****************************************************************************
 *
 * HELInit and what main takes of the HEL besides the callbacks
 *
 ***************************************************************************/

#define HEL_ROP_BIT(caps, rop)  ((caps)[(rop) / 32] |= 1UL << ((rop) % 32))

static VOID
HelSetRops(
    LPDWORD pdwRops
    )
{
    ZeroMemory(pdwRops, DD_ROP_SPACE * sizeof(DWORD));
    HEL_ROP_BIT(pdwRops, (SRCCOPY >> 16) & 0xff);
    HEL_ROP_BIT(pdwRops, (BLACKNESS >> 16) & 0xff);
    HEL_ROP_BIT(pdwRops, (WHITENESS >> 16) & 0xff);
}

/*
 * The HEL's capabilities. They do not depend on the mode (main keeps them across mode
 * changes: ddcreate.c, GetNonLocalVidMemCaps).
 */
static VOID
HelFillCaps(
    LPDDRAWI_DIRECTDRAW_GBL pdrv
    )
{
    LPDDCORECAPS pc = &pdrv->ddHELCaps;
    DWORD dwBltCaps = DDCAPS_BLT | DDCAPS_BLTCOLORFILL | DDCAPS_BLTDEPTHFILL |
                      DDCAPS_BLTSTRETCH | DDCAPS_COLORKEY | DDCAPS_CANCLIP |
                      DDCAPS_CANCLIPSTRETCHED;
    DWORD dwCKeyCaps = DDCKEYCAPS_SRCBLT | DDCKEYCAPS_DESTBLT;
    DWORD dwFXCaps = DDFXCAPS_BLTSTRETCHX | DDFXCAPS_BLTSTRETCHXN |
                     DDFXCAPS_BLTSTRETCHY | DDFXCAPS_BLTSTRETCHYN |
                     DDFXCAPS_BLTSHRINKX | DDFXCAPS_BLTSHRINKXN |
                     DDFXCAPS_BLTSHRINKY | DDFXCAPS_BLTSHRINKYN |
                     DDFXCAPS_BLTMIRRORLEFTRIGHT | DDFXCAPS_BLTMIRRORUPDOWN;

    ZeroMemory(pc, sizeof(*pc));
    pc->dwSize = sizeof(DDCORECAPS);
    pc->dwCaps = dwBltCaps | DDCAPS_PALETTE;
    pc->dwCKeyCaps = dwCKeyCaps;
    pc->dwFXCaps = dwFXCaps;
    pc->dwPalCaps = DDPCAPS_8BIT | DDPCAPS_PRIMARYSURFACE | DDPCAPS_ALLOW256;
    pc->dwZBufferBitDepths = DDBD_16 | DDBD_24 | DDBD_32;
    HelSetRops(pc->dwRops);
    pc->ddsCaps.dwCaps = DDSCAPS_BACKBUFFER | DDSCAPS_COMPLEX | DDSCAPS_FLIP |
                         DDSCAPS_FRONTBUFFER | DDSCAPS_OFFSCREENPLAIN | DDSCAPS_PALETTE |
                         DDSCAPS_PRIMARYSURFACE | DDSCAPS_SYSTEMMEMORY | DDSCAPS_TEXTURE |
                         DDSCAPS_3DDEVICE | DDSCAPS_VISIBLE | DDSCAPS_ZBUFFER |
                         DDSCAPS_MIPMAP | DDSCAPS_ALLOCONLOAD | DDSCAPS_EXECUTEBUFFER;

    pc->dwSVBCaps = pc->dwVSBCaps = pc->dwSSBCaps = dwBltCaps;
    pc->dwSVBCKeyCaps = pc->dwVSBCKeyCaps = pc->dwSSBCKeyCaps = dwCKeyCaps;
    pc->dwSVBFXCaps = pc->dwVSBFXCaps = pc->dwSSBFXCaps = dwFXCaps;
    HelSetRops(pc->dwSVBRops);
    HelSetRops(pc->dwVSBRops);
    HelSetRops(pc->dwSSBRops);

    /*
     * Cube maps are six chains of plain surfaces to the HEL.
     */
    ZeroMemory(&pdrv->ddsHELCapsMore, sizeof(pdrv->ddsHELCapsMore));
    pdrv->ddsHELCapsMore.dwCaps2 = DDSCAPS2_CUBEMAP;

    /*
     * No alpha or filtered blits; no non-local video memory to blit from.
     */
    if (pdrv->lpddHELMoreCaps != NULL) {
        ZeroMemory(pdrv->lpddHELMoreCaps, sizeof(DDMORECAPS));
        pdrv->lpddHELMoreCaps->dwSize = sizeof(DDMORECAPS);
    }
    if (pdrv->lpddNLVHELCaps != NULL) {
        ZeroMemory(pdrv->lpddNLVHELCaps, sizeof(DDNONLOCALVIDMEMCAPS));
        pdrv->lpddNLVHELCaps->dwSize = sizeof(DDNONLOCALVIDMEMCAPS);
    }
}

/*
 * HELInit (main\ddcreate.c, helInit): caps and callbacks of the HEL for a driver object.
 * FALSE (main then marks the object DDRAWI_NOEMULATION) only if the HEL's state cannot be
 * made.
 */
BOOL
HELInit(
    LPDDRAWI_DIRECTDRAW_GBL pdrv,
    BOOL helonly
    )
{
    LPDDHAL_CALLBACKS pcb = pdrv->lpDDCBtmp;
    PHELDRIVER pDrv;

    UNREFERENCED_PARAMETER(helonly);

    if (pcb == NULL) {
        DPF_ERR("HELInit: no callback table");
        return FALSE;
    }
    pDrv = HelFindDriver(pdrv);
    if (pDrv == NULL) {
        pDrv = (PHELDRIVER)MemAlloc(sizeof(HELDRIVER));
        if (pDrv == NULL) {
            DPF_ERR("HELInit: out of memory");
            return FALSE;
        }
        pDrv->pdrv = pdrv;
        pDrv->pNext = HelDrivers;
        HelDrivers = pDrv;
    }
    if (InitializeJunctions(0) != DD_OK) {
        return FALSE;
    }

    HelFillCaps(pdrv);

    ZeroMemory(&pcb->HELDD, sizeof(pcb->HELDD));
    pcb->HELDD.dwSize = sizeof(DDHAL_DDCALLBACKS);
    pcb->HELDD.dwFlags = DDHAL_CB32_DESTROYDRIVER | DDHAL_CB32_CREATESURFACE |
                         DDHAL_CB32_CANCREATESURFACE |
                         DDHAL_CB32_CREATEPALETTE;
    pcb->HELDD.DestroyDriver = HelDestroyDriver;
    pcb->HELDD.CreateSurface = HelCreateSurface;
    pcb->HELDD.CanCreateSurface = HelCanCreateSurface;
    pcb->HELDD.CreatePalette = HelCreatePalette;

    ZeroMemory(&pcb->HELDDSurface, sizeof(pcb->HELDDSurface));
    pcb->HELDDSurface.dwSize = sizeof(DDHAL_DDSURFACECALLBACKS);
    pcb->HELDDSurface.dwFlags = DDHAL_SURFCB32_DESTROYSURFACE | DDHAL_SURFCB32_FLIP |
                                DDHAL_SURFCB32_LOCK | DDHAL_SURFCB32_UNLOCK |
                                DDHAL_SURFCB32_BLT | DDHAL_SURFCB32_SETCOLORKEY |
                                DDHAL_SURFCB32_ADDATTACHEDSURFACE |
                                DDHAL_SURFCB32_UPDATEOVERLAY |
                                DDHAL_SURFCB32_SETOVERLAYPOSITION |
                                DDHAL_SURFCB32_SETPALETTE;
    pcb->HELDDSurface.DestroySurface = HelDestroySurface;
    pcb->HELDDSurface.Flip = HelFlip;
    pcb->HELDDSurface.Lock = HelLock;
    pcb->HELDDSurface.Unlock = HelUnlock;
    pcb->HELDDSurface.Blt = HelBlt;
    pcb->HELDDSurface.SetColorKey = HelSetColorKey;
    pcb->HELDDSurface.AddAttachedSurface = HelAddAttachedSurface;
    pcb->HELDDSurface.UpdateOverlay = HelUpdateOverlay;
    pcb->HELDDSurface.SetOverlayPosition = HelSetOverlayPosition;
    pcb->HELDDSurface.SetPalette = HelSetPalette;

    ZeroMemory(&pcb->HELDDPalette, sizeof(pcb->HELDDPalette));
    pcb->HELDDPalette.dwSize = sizeof(DDHAL_DDPALETTECALLBACKS);
    pcb->HELDDPalette.dwFlags = DDHAL_PALCB32_DESTROYPALETTE | DDHAL_PALCB32_SETENTRIES;
    pcb->HELDDPalette.DestroyPalette = HelDestroyPalette;
    pcb->HELDDPalette.SetEntries = HelSetEntries;

    ZeroMemory(&pcb->HELDDExeBuf, sizeof(pcb->HELDDExeBuf));
    pcb->HELDDExeBuf.dwSize = sizeof(DDHAL_DDEXEBUFCALLBACKS);
    pcb->HELDDExeBuf.dwFlags = DDHAL_EXEBUFCB32_CANCREATEEXEBUF |
                               DDHAL_EXEBUFCB32_CREATEEXEBUF |
                               DDHAL_EXEBUFCB32_DESTROYEXEBUF |
                               DDHAL_EXEBUFCB32_LOCKEXEBUF |
                               DDHAL_EXEBUFCB32_UNLOCKEXEBUF;
    pcb->HELDDExeBuf.CanCreateExecuteBuffer = HelCanCreateExecuteBuffer;
    pcb->HELDDExeBuf.CreateExecuteBuffer = HelCreateExecuteBuffer;
    pcb->HELDDExeBuf.DestroyExecuteBuffer = HelDestroyExecuteBuffer;
    pcb->HELDDExeBuf.LockExecuteBuffer = HelLockExecuteBuffer;
    pcb->HELDDExeBuf.UnlockExecuteBuffer = HelUnlockExecuteBuffer;

    return TRUE;
}

/*
 * HELStopDCI (ddmode.c, before a ModeX mode; the Win9x module, not built on NT): the HEL of
 * Win9x stopped its DCI access to the frame buffer. On NT the HEL has no DCI access to stop.
 */
void
HELStopDCI(
    void
    )
{
}

/*
 * ResetBITMAPINFO (ddcreate.c, FetchDirectDrawData): the mode may have changed. The HEL
 * reads the format of the display from each surface it shows; it drops its display DC,
 * which belongs to the old mode. pdrv may be NULL (the reset failed).
 */
void
ResetBITMAPINFO(
    LPDDRAWI_DIRECTDRAW_GBL pdrv
    )
{
    PHELDRIVER pDrv;

    if (pdrv != NULL && (pDrv = HelFindDriver(pdrv)) != NULL) {
        HelDropScreenDC(pDrv);
    }
}

/*
 * UpdateDirectDrawMode (ddfake.c, ddmodent.c: after main read the mode of an emulated
 * driver object). main has the mode in vmiData already; as with ResetBITMAPINFO the HEL
 * only drops the DC of the old mode. Before HELInit there is no state, and nothing to do.
 */
void
UpdateDirectDrawMode(
    LPDDRAWI_DIRECTDRAW_GBL pdrv
    )
{
    ResetBITMAPINFO(pdrv);
}

/*
 * InitDIB (ddmodent.c): fill a BITMAPINFO, with room for 256 colours, with the format of
 * the display of hdc: depth, and the masks (BI_BITFIELDS) or the colours.
 */
SCODE
InitDIB(
    HDC hdc,
    LPBITMAPINFO lpbmi
    )
{
    HBITMAP hbm;
    SCODE sc = E_FAIL;

    if (hdc == NULL || lpbmi == NULL) {
        return E_INVALIDARG;
    }
    hbm = CreateCompatibleBitmap(hdc, 1, 1);
    if (hbm == NULL) {
        return E_FAIL;
    }
    ZeroMemory(lpbmi, sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD));
    lpbmi->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    if (GetDIBits(hdc, hbm, 0, 1, NULL, lpbmi, DIB_RGB_COLORS)) {
        /*
         * The second call fills the masks or the colour table the first left out.
         */
        if (lpbmi->bmiHeader.biBitCount > 8) {
            lpbmi->bmiHeader.biCompression = BI_BITFIELDS;
        }
        if (GetDIBits(hdc, hbm, 0, 1, NULL, lpbmi, DIB_RGB_COLORS)) {
            sc = S_OK;
        }
    }
    DeleteObject(hbm);
    return sc;
}

/*
 * doPixelFormatsMatch (ddsblt.c): the two formats describe the same pixels.
 */
BOOL
doPixelFormatsMatch(
    LPDDPIXELFORMAT lpddpf1,
    LPDDPIXELFORMAT lpddpf2
    )
{
    const DWORD dwKinds = DDPF_ALPHAPIXELS | DDPF_ALPHA | DDPF_FOURCC | DDPF_PALETTEINDEXED4 |
                          DDPF_PALETTEINDEXEDTO8 | DDPF_PALETTEINDEXED8 | DDPF_RGB |
                          DDPF_COMPRESSED | DDPF_YUV | DDPF_ZBUFFER |
                          DDPF_PALETTEINDEXED1 | DDPF_PALETTEINDEXED2 | DDPF_ZPIXELS |
                          DDPF_STENCILBUFFER | DDPF_LUMINANCE | DDPF_BUMPLUMINANCE |
                          DDPF_BUMPDUDV;

    if ((lpddpf1->dwFlags & dwKinds) != (lpddpf2->dwFlags & dwKinds)) {
        return FALSE;
    }
    if (lpddpf1->dwFlags & DDPF_FOURCC) {
        return lpddpf1->dwFourCC == lpddpf2->dwFourCC;
    }
    return lpddpf1->dwRGBBitCount == lpddpf2->dwRGBBitCount &&
           lpddpf1->dwRBitMask == lpddpf2->dwRBitMask &&
           lpddpf1->dwGBitMask == lpddpf2->dwGBitMask &&
           lpddpf1->dwBBitMask == lpddpf2->dwBBitMask &&
           lpddpf1->dwRGBAlphaBitMask == lpddpf2->dwRGBAlphaBitMask;
}

/*
 * GetDxtBlkSize (ddcsurf.c, ddsurf.c): the bytes of a 4x4 block of a DXT format, 0 for
 * any other FOURCC. (The HEL itself holds no DXT surface.)
 */
DWORD
GetDxtBlkSize(
    DWORD dwFourCC
    )
{
    switch (dwFourCC) {
    case MAKEFOURCC('D', 'X', 'T', '1'):
        return 8;
    case MAKEFOURCC('D', 'X', 'T', '2'):
    case MAKEFOURCC('D', 'X', 'T', '3'):
    case MAKEFOURCC('D', 'X', 'T', '4'):
    case MAKEFOURCC('D', 'X', 'T', '5'):
        return 16;
    }
    return 0;
}
