/*++

Module Name:

    helpriv.h

Abstract:

    What the three modules of the DirectDraw HEL share: the state the HEL keeps for a
    driver object, the description of a surface it draws on, and the routines of the
    emulated primary (helblt.c) that ddhel.c calls from Lock, Unlock, Flip and the palette
    callbacks.

--*/

#ifndef __HELPRIV_H__
#define __HELPRIV_H__

#include "junction.h"

/*
 * The emulated primary. There is no frame buffer the HEL can write: the primary surface
 * (and every surface of its flipping chain) is plain memory the HEL allocates in the
 * display's format, with a pitch GDI takes for a DIB. That memory is the shadow of the
 * screen; what is drawn into it is put on the screen with SetDIBitsToDevice, and what an
 * operation reads of it is first read back from the screen (GDI may have drawn there).
 *
 * A record of the locks held on a primary: the area to put on the screen at the last
 * Unlock.
 */
typedef struct _HELLOCK {
    struct _HELLOCK            *pNext;
    LPDDRAWI_DDRAWSURFACE_LCL   lpSurf;
    DWORD                       cLocks;     // locks held
    BOOL                        fWritten;   // a lock not READONLY was among them
    RECT                        rcArea;     // union of the areas locked
} HELLOCK, *PHELLOCK;

/*
 * The HEL's state for a driver object (DDRAWI_DIRECTDRAW_GBL). Made at HELInit, freed at
 * DestroyDriver. The GBL survives a mode change (ddcreate.c copies the new data onto the
 * old object), so the pointer stays the key.
 */
typedef struct _HELDRIVER {
    struct _HELDRIVER          *pNext;
    LPDDRAWI_DIRECTDRAW_GBL     pdrv;
    HDC                         hdcScreen;  // DC of the display device, made when first needed
    PHELLOCK                    pLocks;
    LPDDRAWI_DDRAWPALETTE_GBL   lpPrimaryPal;   // palette last attached to a primary surface
} HELDRIVER, *PHELDRIVER;

/*
 * A surface as the blitter sees it.
 */
typedef struct _HELSURF {
    LPDDRAWI_DDRAWSURFACE_LCL   lpLcl;
    LPBYTE                      pBits;      // first byte of the surface
    LONG                        lPitch;
    DWORD                       dwWidth;
    DWORD                       dwHeight;
    DWORD                       dwBpp;      // bits per pixel
    DWORD                       dwBytes;    // bytes per pixel
    LPDDPIXELFORMAT             pddpf;
    BOOL                        fPal8;      // 8 bits, palette indices
    BOOL                        fRgb;       // RGB with masks (converter may read and write it)
    BOOL                        fPrimary;   // the emulated primary
    DWORD                       dwKeyMask;  // bits a colour key compares
    PCHELJUNCTION               pJunc;
} HELSURF, *PHELSURF;

/*
 * ddhel.c
 */
PHELDRIVER HelFindDriver(LPDDRAWI_DIRECTDRAW_GBL pdrv);
HDC HelScreenDC(PHELDRIVER pDrv);
BOOL HelIsPrimary(LPDDRAWI_DDRAWSURFACE_LCL lpSurf);
BOOL HelDescribeSurface(LPDDRAWI_DDRAWSURFACE_LCL lpSurf, PHELSURF pSurf);
LPPALETTEENTRY HelSurfacePaletteEntries(PHELDRIVER pDrv, LPDDRAWI_DDRAWSURFACE_LCL lpSurf);

/*
 * helblt.c
 */
DWORD FAR PASCAL HelBlt(LPDDHAL_BLTDATA pbd);
VOID HelPresent(PHELDRIVER pDrv, PHELSURF pPrimary, LPBYTE pBits, const RECT *prc,
                DWORD cRects, HWND hWnd);
BOOL HelReadScreen(PHELDRIVER pDrv, PHELSURF pPrimary, const RECT *prc);

#endif // __HELPRIV_H__
