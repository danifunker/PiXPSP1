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

    With the shadow, the bits of the screen surface are a buffer in system memory, cached like any
    other. Every drawing call is hooked, handed to GDI's own routine, which draws in the shadow, and
    the rectangle the call could have changed is then copied to the frame buffer, row by row: the
    frame buffer is only ever written. The screen is read from the shadow.

    Written for the port; MIT licence, LICENSE at the top of the repository.

--*/

#include "driver.h"

#if defined(_ARM_) || defined(_ARM64_)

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

    if (ppdev->pjShadow != NULL)
    {
        EngFreeMem(ppdev->pjShadow);
        ppdev->pjShadow = NULL;
    }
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

    b = EngBitBlt(psoTrg, psoSrc, psoMask, pco, pxlo, prclTrg, pptlSrc, pptlMask, pbo, pptlBrush, rop4);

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

    b = EngCopyBits(psoDest, psoSrc, pco, pxlo, prclDest, pptlSrc);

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

    b = EngStretchBlt(psoDest, psoSrc, psoMask, pco, pxlo, pca, pptlHTOrg, prclDest, prclSrc, pptlMask, iMode);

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

    b = EngStretchBltROP(psoDest, psoSrc, psoMask, pco, pxlo, pca, pptlHTOrg, prclDest, prclSrc, pptlMask, iMode, pbo, rop4);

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

    b = EngPlgBlt(psoTrg, psoSrc, psoMsk, pco, pxlo, pca, pptlBrushOrg, pptfx, prcl, pptl, iMode);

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

    b = EngTextOut(pso, pstro, pfo, pco, prclExtra, prclOpaque, pboFore, pboOpaque, pptlOrg, mix);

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

    b = EngPaint(pso, pco, pbo, pptlBrushOrg, mix);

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

    b = EngStrokePath(pso, ppo, pco, pxo, pbo, pptlBrushOrg, plineattrs, mix);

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

    b = EngFillPath(pso, ppo, pco, pbo, pptlBrushOrg, mix, flOptions);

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

    b = EngStrokeAndFillPath(pso, ppo, pco, pxo, pboStroke, plineattrs, pboFill, pptlBrushOrg, mixFill, flOptions);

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

    b = EngLineTo(pso, pco, pbo, x1, y1, x2, y2, prclBounds, mix);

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

    b = EngTransparentBlt(psoDst, psoSrc, pco, pxlo, prclDst, prclSrc, iTransColor, ulReserved);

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

    b = EngAlphaBlend(psoDest, psoSrc, pco, pxlo, prclDest, prclSrc, pBlendObj);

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

    b = EngGradientFill(psoDest, pco, pxlo, pVertex, nVertex, pMesh, nMesh, prclExtents, pptlDitherOrg, ulMode);

    if (ppdev != NULL)
    {
        vShadowUpdate(ppdev, prclExtents, pco);
    }

    return(b);
}

#endif // _ARM_ || _ARM64_
