/*++

Module Name:

    shadow.c

Abstract:

    A shadow of the frame buffer in system memory, for the ARM ports (Windows XP on the Raspberry Pi).

    The frame buffer driver has GDI draw straight into the frame buffer. On the Pi the frame buffer is
    ordinary memory the VideoCore shows, mapped without caching (a cached mapping would show what the
    processor's caches let go of, when they do). Writing to it is quick; reading from it is not, each
    read goes to the memory itself, and GDI reads the screen all the time: a scroll, a window dragged
    with its contents, the blending and the raster operations of the themes, the pointer.

    With the shadow, the screen surface is a device surface whose bits GDI cannot reach, and beside it
    there is a bitmap of GDI over a buffer in system memory, cached like any other: the shadow. Every
    drawing call is hooked and handed to GDI's own routine with the shadow bitmap in the place of the
    screen, and the rectangle the call could have changed is then copied to the frame buffer, row by
    row: the frame buffer is only ever written. The screen is read from the shadow. (This is how GDI's
    own panning layer is made, gre\panning.cxx.)

    The first version gave the screen surface itself the shadow as its bits. GDI then drew smoothed
    text past the driver: for a device that does not render it (no GCAPS_GRAY16), and for ClearType
    always, GreExtTextOutW calls EngTextOut and not DrvTextOut, and EngTextOut draws straight into a
    surface whose bits it has. That text was in the shadow and never on the screen, until something
    else copied the place: the title of every caption win32k draws itself (console windows, windows
    without a theme) was missing until the window was moved (card 22, 2026-12-17). With no bits to
    reach, EngTextOut renders such text in a buffer of its own and gives it to DrvCopyBits or
    DrvBitBlt, which are hooked.

    Written for the port; MIT licence, LICENSE at the top of the repository.

--*/

#include "driver.h"

#if defined(_ARM_) || (defined(_ARM64_) || defined(_RISCV64_))

#include <string.h>

/******************************Public*Routine******************************\
* bShadowEnable
*
* Allocates the shadow for the mode set. Without it (no memory, a frame
* buffer of rows bottom up or of 4 bits a pel) the driver works as it
* did, on the frame buffer itself.
\**************************************************************************/

BOOL bShadowEnable(PPDEV ppdev)
{
    ULONG cj;

    ppdev->pjShadow = NULL;
    ppdev->hsurfShadow = (HSURF) 0;
    ppdev->psoShadow = NULL;
    ppdev->bShadowOnScreen = FALSE;

    if (ppdev->lDeltaScreen <= 0 || ppdev->cyScreen == 0 ||
        (ppdev->ulBitCount != 8 && ppdev->ulBitCount != 16 &&
         ppdev->ulBitCount != 24 && ppdev->ulBitCount != 32))
    {
        return(FALSE);
    }

    cj = (ULONG) ppdev->lDeltaScreen * ppdev->cyScreen;

    ppdev->pjShadow = (PBYTE) EngAllocMem(FL_ZERO_MEMORY, cj, ALLOC_TAG);

    if (ppdev->pjShadow == NULL)
    {
        DISPDBG((0, "DISP bShadowEnable: no memory for the shadow\n"));
        return(FALSE);
    }

    ppdev->bShadowOnScreen = TRUE;
    return(TRUE);
}

VOID vShadowDisable(PPDEV ppdev)
{
    ppdev->bShadowOnScreen = FALSE;

    if (ppdev->psoShadow != NULL)
    {
        EngUnlockSurface(ppdev->psoShadow);
        ppdev->psoShadow = NULL;
    }

    if (ppdev->hsurfShadow != (HSURF) 0)
    {
        EngDeleteSurface(ppdev->hsurfShadow);
        ppdev->hsurfShadow = (HSURF) 0;
    }

    if (ppdev->pjShadow != NULL)
    {
        EngFreeMem(ppdev->pjShadow);
        ppdev->pjShadow = NULL;
    }
}

/******************************Public*Routine******************************\
* bShadowSurface
*
* Makes the bitmap of GDI over the shadow, top down and of the format of the
* screen, belonging to the device (its palette and its colours are the
* screen's), and locks it for the drawing calls. Called once the device has
* its surface.
\**************************************************************************/

BOOL bShadowSurface(PPDEV ppdev, SIZEL sizl, ULONG iFormat)
{
    if (ppdev->pjShadow == NULL)
    {
        return(FALSE);
    }

    ppdev->hsurfShadow = (HSURF) EngCreateBitmap(sizl, ppdev->lDeltaScreen, iFormat, BMF_TOPDOWN, ppdev->pjShadow);

    if (ppdev->hsurfShadow == (HSURF) 0)
    {
        DISPDBG((0, "DISP bShadowSurface: no bitmap for the shadow\n"));
        return(FALSE);
    }

    if (!EngAssociateSurface(ppdev->hsurfShadow, ppdev->hdevEng, 0))
    {
        DISPDBG((0, "DISP bShadowSurface: the shadow was not associated with the device\n"));
        return(FALSE);
    }

    ppdev->psoShadow = EngLockSurface(ppdev->hsurfShadow);

    return(ppdev->psoShadow != NULL);
}

/******************************Public*Routine******************************\
* vShadowUpdate
*
* Copies a rectangle of the shadow to the frame buffer. The rectangle need
* not be well ordered; it is cut to the bounds of the clipping, when there
* is one, and to the screen.
\**************************************************************************/

VOID vShadowUpdate(PPDEV ppdev, RECTL *prcl, CLIPOBJ *pco)
{
    LONG  xLeft, yTop, xRight, yBottom;
    LONG  cjPel, cjRow;
    PBYTE pjSrc, pjDst;

    if (!ppdev->bShadowOnScreen || ppdev->pjShadow == NULL || ppdev->pjScreen == NULL)
    {
        return;
    }

    if (prcl != NULL)
    {
        xLeft   = min(prcl->left, prcl->right);
        xRight  = max(prcl->left, prcl->right);
        yTop    = min(prcl->top, prcl->bottom);
        yBottom = max(prcl->top, prcl->bottom);
    }
    else
    {
        xLeft = 0;
        yTop = 0;
        xRight = (LONG) ppdev->cxScreen;
        yBottom = (LONG) ppdev->cyScreen;
    }

    if (pco != NULL && pco->iDComplexity != DC_TRIVIAL)
    {
        xLeft   = max(xLeft, pco->rclBounds.left);
        yTop    = max(yTop, pco->rclBounds.top);
        xRight  = min(xRight, pco->rclBounds.right);
        yBottom = min(yBottom, pco->rclBounds.bottom);
    }

    xLeft   = max(xLeft, 0);
    yTop    = max(yTop, 0);
    xRight  = min(xRight, (LONG) ppdev->cxScreen);
    yBottom = min(yBottom, (LONG) ppdev->cyScreen);

    if (xLeft >= xRight || yTop >= yBottom)
    {
        return;
    }

    cjPel = (LONG) (ppdev->ulBitCount / 8);
    cjRow = (xRight - xLeft) * cjPel;

    pjSrc = ppdev->pjShadow + yTop * ppdev->lDeltaScreen + xLeft * cjPel;
    pjDst = ppdev->pjScreen + yTop * ppdev->lDeltaScreen + xLeft * cjPel;

    for (; yTop < yBottom; yTop++)
    {
        memcpy(pjDst, pjSrc, cjRow);
        pjSrc += ppdev->lDeltaScreen;
        pjDst += ppdev->lDeltaScreen;
    }
}

//
// The PDEV of a surface that is the screen of this driver (not of a bitmap of
// GDI that belongs to the device, which has no handle of the driver's).
//

static PPDEV ppdevScreen(SURFOBJ *pso)
{
    PPDEV ppdev;

    if (pso == NULL)
    {
        return(NULL);
    }

    ppdev = (PPDEV) pso->dhpdev;

    return((ppdev != NULL && pso->dhsurf == (DHSURF) ppdev) ? ppdev : NULL);
}

//
// The surface GDI draws in or reads for a surface of a drawing call: the shadow
// bitmap for the screen, the surface itself for any other.
//

static SURFOBJ *psoBits(SURFOBJ *pso)
{
    PPDEV ppdev = ppdevScreen(pso);

    return((ppdev != NULL && ppdev->psoShadow != NULL) ? ppdev->psoShadow : pso);
}

//
// The rectangle a path can draw in: its bounds, a pel more on each side for
// the rounding and a cosmetic line. A geometric line has a width in the units
// of its transform: the whole of the clipping bounds, or of the screen, then.
//

static VOID vPathUpdate(PPDEV ppdev, PATHOBJ *ppo, CLIPOBJ *pco, LINEATTRS *pla)
{
    RECTFX rcfx;
    RECTL  rcl;

    if (ppo == NULL || (pla != NULL && (pla->fl & LA_GEOMETRIC)))
    {
        vShadowUpdate(ppdev, NULL, pco);
        return;
    }

    PATHOBJ_vGetBounds(ppo, &rcfx);

    rcl.left   = (rcfx.xLeft >> 4) - 2;
    rcl.top    = (rcfx.yTop >> 4) - 2;
    rcl.right  = ((rcfx.xRight + 15) >> 4) + 2;
    rcl.bottom = ((rcfx.yBottom + 15) >> 4) + 2;

    vShadowUpdate(ppdev, &rcl, pco);
}

BOOL DrvBitBlt(
SURFOBJ  *psoTrg,
SURFOBJ  *psoSrc,
SURFOBJ  *psoMask,
CLIPOBJ  *pco,
XLATEOBJ *pxlo,
RECTL    *prclTrg,
POINTL   *pptlSrc,
POINTL   *pptlMask,
BRUSHOBJ *pbo,
POINTL   *pptlBrush,
ROP4      rop4)
{
    PPDEV ppdev = ppdevScreen(psoTrg);
    BOOL  b;

    b = EngBitBlt(psoBits(psoTrg), psoBits(psoSrc), psoMask, pco, pxlo, prclTrg, pptlSrc, pptlMask, pbo, pptlBrush, rop4);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, prclTrg, pco);
    }

    return(b);
}

BOOL DrvCopyBits(
SURFOBJ  *psoDest,
SURFOBJ  *psoSrc,
CLIPOBJ  *pco,
XLATEOBJ *pxlo,
RECTL    *prclDest,
POINTL   *pptlSrc)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL  b;

    b = EngCopyBits(psoBits(psoDest), psoBits(psoSrc), pco, pxlo, prclDest, pptlSrc);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, prclDest, pco);
    }

    return(b);
}

BOOL DrvStretchBlt(
SURFOBJ         *psoDest,
SURFOBJ         *psoSrc,
SURFOBJ         *psoMask,
CLIPOBJ         *pco,
XLATEOBJ        *pxlo,
COLORADJUSTMENT *pca,
POINTL          *pptlHTOrg,
RECTL           *prclDest,
RECTL           *prclSrc,
POINTL          *pptlMask,
ULONG            iMode)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL  b;

    b = EngStretchBlt(psoBits(psoDest), psoBits(psoSrc), psoMask, pco, pxlo, pca, pptlHTOrg, prclDest, prclSrc, pptlMask, iMode);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, prclDest, pco);
    }

    return(b);
}

BOOL DrvStretchBltROP(
SURFOBJ         *psoDest,
SURFOBJ         *psoSrc,
SURFOBJ         *psoMask,
CLIPOBJ         *pco,
XLATEOBJ        *pxlo,
COLORADJUSTMENT *pca,
POINTL          *pptlHTOrg,
RECTL           *prclDest,
RECTL           *prclSrc,
POINTL          *pptlMask,
ULONG            iMode,
BRUSHOBJ        *pbo,
DWORD            rop4)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL  b;

    b = EngStretchBltROP(psoBits(psoDest), psoBits(psoSrc), psoMask, pco, pxlo, pca, pptlHTOrg, prclDest, prclSrc, pptlMask, iMode, pbo, rop4);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, prclDest, pco);
    }

    return(b);
}

BOOL DrvPlgBlt(
SURFOBJ         *psoTrg,
SURFOBJ         *psoSrc,
SURFOBJ         *psoMsk,
CLIPOBJ         *pco,
XLATEOBJ        *pxlo,
COLORADJUSTMENT *pca,
POINTL          *pptlBrushOrg,
POINTFIX        *pptfx,
RECTL           *prcl,
POINTL          *pptl,
ULONG            iMode)
{
    PPDEV ppdev = ppdevScreen(psoTrg);
    BOOL  b;
    RECTL rcl;
    FIX   x[4], y[4];
    LONG  i;

    b = EngPlgBlt(psoBits(psoTrg), psoBits(psoSrc), psoMsk, pco, pxlo, pca, pptlBrushOrg, pptfx, prcl, pptl, iMode);

    if (ppdev != NULL)
    {
        if (pptfx == NULL)
        {
            vShadowUpdate(ppdev, NULL, pco);
        }
        else
        {
            //
            // The parallelogram: its three points given and the fourth.
            //

            for (i = 0; i < 3; i++)
            {
                x[i] = pptfx[i].x;
                y[i] = pptfx[i].y;
            }
            x[3] = x[1] + x[2] - x[0];
            y[3] = y[1] + y[2] - y[0];

            rcl.left = rcl.right = x[0];
            rcl.top = rcl.bottom = y[0];
            for (i = 1; i < 4; i++)
            {
                rcl.left   = min(rcl.left, x[i]);
                rcl.right  = max(rcl.right, x[i]);
                rcl.top    = min(rcl.top, y[i]);
                rcl.bottom = max(rcl.bottom, y[i]);
            }

            rcl.left   = (rcl.left >> 4) - 1;
            rcl.top    = (rcl.top >> 4) - 1;
            rcl.right  = ((rcl.right + 15) >> 4) + 1;
            rcl.bottom = ((rcl.bottom + 15) >> 4) + 1;

            vShadowUpdate(ppdev, &rcl, pco);
        }
    }

    return(b);
}

BOOL DrvTextOut(
SURFOBJ  *pso,
STROBJ   *pstro,
FONTOBJ  *pfo,
CLIPOBJ  *pco,
RECTL    *prclExtra,
RECTL    *prclOpaque,
BRUSHOBJ *pboFore,
BRUSHOBJ *pboOpaque,
POINTL   *pptlOrg,
MIX       mix)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL  b;
    RECTL rcl;

    b = EngTextOut(psoBits(pso), pstro, pfo, pco, prclExtra, prclOpaque, pboFore, pboOpaque, pptlOrg, mix);

    if (ppdev != NULL)
    {
        if (pstro == NULL || prclExtra != NULL)
        {
            //
            // (the extra rectangles, of an underline or a strike out: not looked at one by one)
            //

            vShadowUpdate(ppdev, NULL, pco);
        }
        else
        {
            rcl = pstro->rclBkGround;

            if (prclOpaque != NULL)
            {
                rcl.left   = min(rcl.left, prclOpaque->left);
                rcl.top    = min(rcl.top, prclOpaque->top);
                rcl.right  = max(rcl.right, prclOpaque->right);
                rcl.bottom = max(rcl.bottom, prclOpaque->bottom);
            }

            vShadowUpdate(ppdev, &rcl, pco);
        }
    }

    return(b);
}

BOOL DrvPaint(
SURFOBJ  *pso,
CLIPOBJ  *pco,
BRUSHOBJ *pbo,
POINTL   *pptlBrushOrg,
MIX       mix)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL  b;

    b = EngPaint(psoBits(pso), pco, pbo, pptlBrushOrg, mix);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, NULL, pco);
    }

    return(b);
}

BOOL DrvStrokePath(
SURFOBJ   *pso,
PATHOBJ   *ppo,
CLIPOBJ   *pco,
XFORMOBJ  *pxo,
BRUSHOBJ  *pbo,
POINTL    *pptlBrushOrg,
LINEATTRS *plineattrs,
MIX        mix)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL  b;

    b = EngStrokePath(psoBits(pso), ppo, pco, pxo, pbo, pptlBrushOrg, plineattrs, mix);

    if (ppdev != NULL)
    {
        vPathUpdate(ppdev, ppo, pco, plineattrs);
    }

    return(b);
}

BOOL DrvFillPath(
SURFOBJ  *pso,
PATHOBJ  *ppo,
CLIPOBJ  *pco,
BRUSHOBJ *pbo,
POINTL   *pptlBrushOrg,
MIX       mix,
FLONG     flOptions)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL  b;

    b = EngFillPath(psoBits(pso), ppo, pco, pbo, pptlBrushOrg, mix, flOptions);

    if (ppdev != NULL)
    {
        vPathUpdate(ppdev, ppo, pco, NULL);
    }

    return(b);
}

BOOL DrvStrokeAndFillPath(
SURFOBJ   *pso,
PATHOBJ   *ppo,
CLIPOBJ   *pco,
XFORMOBJ  *pxo,
BRUSHOBJ  *pboStroke,
LINEATTRS *plineattrs,
BRUSHOBJ  *pboFill,
POINTL    *pptlBrushOrg,
MIX        mixFill,
FLONG      flOptions)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL  b;

    b = EngStrokeAndFillPath(psoBits(pso), ppo, pco, pxo, pboStroke, plineattrs, pboFill, pptlBrushOrg, mixFill, flOptions);

    if (ppdev != NULL)
    {
        vPathUpdate(ppdev, ppo, pco, plineattrs);
    }

    return(b);
}

BOOL DrvLineTo(
SURFOBJ  *pso,
CLIPOBJ  *pco,
BRUSHOBJ *pbo,
LONG      x1,
LONG      y1,
LONG      x2,
LONG      y2,
RECTL    *prclBounds,
MIX       mix)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL  b;
    RECTL rcl;

    b = EngLineTo(psoBits(pso), pco, pbo, x1, y1, x2, y2, prclBounds, mix);

    if (ppdev != NULL)
    {
        rcl.left   = min(x1, x2) - 1;
        rcl.top    = min(y1, y2) - 1;
        rcl.right  = max(x1, x2) + 2;
        rcl.bottom = max(y1, y2) + 2;

        vShadowUpdate(ppdev, &rcl, pco);
    }

    return(b);
}

BOOL DrvTransparentBlt(
SURFOBJ  *psoDst,
SURFOBJ  *psoSrc,
CLIPOBJ  *pco,
XLATEOBJ *pxlo,
RECTL    *prclDst,
RECTL    *prclSrc,
ULONG     iTransColor,
ULONG     ulReserved)
{
    PPDEV ppdev = ppdevScreen(psoDst);
    BOOL  b;

    b = EngTransparentBlt(psoBits(psoDst), psoBits(psoSrc), pco, pxlo, prclDst, prclSrc, iTransColor, ulReserved);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, prclDst, pco);
    }

    return(b);
}

BOOL DrvAlphaBlend(
SURFOBJ  *psoDest,
SURFOBJ  *psoSrc,
CLIPOBJ  *pco,
XLATEOBJ *pxlo,
RECTL    *prclDest,
RECTL    *prclSrc,
BLENDOBJ *pBlendObj)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL  b;

    b = EngAlphaBlend(psoBits(psoDest), psoBits(psoSrc), pco, pxlo, prclDest, prclSrc, pBlendObj);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, prclDest, pco);
    }

    return(b);
}

BOOL DrvGradientFill(
SURFOBJ   *psoDest,
CLIPOBJ   *pco,
XLATEOBJ  *pxlo,
TRIVERTEX *pVertex,
ULONG      nVertex,
PVOID      pMesh,
ULONG      nMesh,
RECTL     *prclExtents,
POINTL    *pptlDitherOrg,
ULONG      ulMode)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL  b;

    b = EngGradientFill(psoBits(psoDest), pco, pxlo, pVertex, nVertex, pMesh, nMesh, prclExtents, pptlDitherOrg, ulMode);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, prclExtents, pco);
    }

    return(b);
}

#endif // _ARM_ || _ARM64_
