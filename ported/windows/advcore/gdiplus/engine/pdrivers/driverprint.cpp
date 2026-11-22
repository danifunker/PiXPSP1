/**************************************************************************\
*
* Copyright (c) 1999-2000  Microsoft Corporation
*
* Module Name:
*
*   driverprint.cpp
*
* Abstract:
*
*   DriverPrint, the base of the GDI+ printer drivers (DriverNonPS for
*   PCL/raster printers, DriverPS for PostScript printers). Opaque fills
*   and strokes go to GDI; the rest is rasterized in bands through
*   EpScanDIB and sent with OutputBufferDIB. Clipping uses the PostScript
*   path escapes (CLIP_TO_PATH, BEGIN_PATH, END_PATH) when available.
*
*   Reconstructed from the x86 XP SP1 gdiplus.dll; adapted from the older
*   archive\widen\driverprint.cpp of the same design.
*
\**************************************************************************/

#include "precomp.hpp"

// Escape clipping modes (Win16 CLIP_TO_PATH)

#define CLIP_SAVE       0
#define CLIP_RESTORE    1
#define CLIP_INCLUSIVE  2
#define CLIP_EXCLUSIVE  3

#define RENDER_NODISPLAY 0
#define RENDER_OPEN      1
#define RENDER_CLOSED    2

#define FILL_ALTERNATE   1          // == ALTERNATE
#define FILL_WINDING     2          // == WINDING

#pragma pack(2)

// Win16 structures for the END_PATH escape.

struct POINT16
{
    SHORT x;
    SHORT y;
};

struct LOGPEN16
{
    WORD        lopnStyle;
    POINT16     lopnWidth;
    COLORREF    lopnColor;
};

struct LOGBRUSH16
{
    WORD        lbStyle;
    COLORREF    lbColor;
    SHORT       lbHatch;
};

struct PathInfo16
{
    WORD       RenderMode;
    BYTE       FillMode;
    BYTE       BkMode;
    LOGPEN16   Pen;
    LOGBRUSH16 Brush;
    DWORD      BkColor;
    DWORD      Reserved;            // SP1 sends 30 bytes
};

#pragma pack()

// A closed 4 point rectangle path, and the 5 point one that replaces it.

static const BYTE RectPathTypes[4] =
{
    PathPointTypeStart,
    PathPointTypeLine,
    PathPointTypeLine,
    PathPointTypeLine | PathPointTypeCloseSubpath
};

static const BYTE SimpleRectTypes[5] =
{
    PathPointTypeStart,
    PathPointTypeLine,
    PathPointTypeLine,
    PathPointTypeLine,
    PathPointTypeLine | PathPointTypeCloseSubpath
};

// Win9x GDI keeps 16-bit coordinates: drawing outside this range goes
// through the rasterizer instead of GDI.

static inline BOOL
OutsideWin9xRange(
    const GpRect *rect
    )
{
    return ((rect->X < -12000) ||
            (rect->X + rect->Width > 12000) ||
            (rect->Y < -12000) ||
            (rect->Y + rect->Height > 12000));
}

/**************************************************************************\
*
* Function Description:
*
*   GetHdc with the FPU state restored afterwards (printer drivers may
*   change it).
*
\**************************************************************************/

HDC
DriverPrint::GetSafeHdc(
    DpContext *context,
    DpBitmap *surface
    )
{
    FPUStateSandbox fpsb;

    return context->GetHdc(surface);
}

/**************************************************************************\
*
* Function Description:
*
*   Constructor.
*
\**************************************************************************/

DriverPrint::DriverPrint(
    GpPrinterDevice *device
    ) : DpDriver()
{
    IsLockable = FALSE;
    SetValid(TRUE);
    Device = (GpDevice*)device;

    Uniqueness = -1;
    ImageCache = NULL;
    IsPathClip = FALSE;
    ClipToContainer = FALSE;
    ContainerClipCount = 0;
    SetupBrushCount = 0;

    REAL dpix = TOREAL(GetDeviceCaps(device->DeviceHdc, LOGPIXELSX));
    REAL dpiy = TOREAL(GetDeviceCaps(device->DeviceHdc, LOGPIXELSY));

    if (dpix > PostscriptImagemaskDPICap)
        PostscriptScalerX = GpCeiling(dpix * (1.0f / PostscriptImagemaskDPICap));
    else
        PostscriptScalerX = 1;

    if (dpiy > PostscriptImagemaskDPICap)
        PostscriptScalerY = GpCeiling(dpiy * (1.0f / PostscriptImagemaskDPICap));
    else
        PostscriptScalerY = 1;
}

DriverPrint::~DriverPrint()
{
    if (ImageCache)
        delete ImageCache;
}

/**************************************************************************\
*
* Function Description:
*
*   Sets up the state of the brush for the drawing call (solid, opaque,
*   0-1 alpha texture, near constant alpha). Calls nest: only the
*   outermost one computes the state.
*
* Return Value:
*
*   TRUE if nothing has to be drawn (solid brush with alpha 0 or 1).
*
\**************************************************************************/

BOOL
DriverPrint::SetupBrush(
    DpBrush *   brush,
    DpContext * context,
    DpBitmap *  surface
    )
{
    if (++SetupBrushCount > 1)
        return FALSE;

    GpBrush *gpBrush = GpBrush::GetBrush(brush);

    if (IsSolid = gpBrush->IsSolid())
    {
        SolidAlpha = ((GpSolidFill*)gpBrush)->GetColor().GetAlpha();

        if (SolidAlpha < 2)
        {
            SetupBrushCount--;
            return TRUE;
        }

        SolidColor = ToCOLORREF(brush);
    }

    IsOpaque = (context->CompositingMode == CompositingModeSourceCopy) ||
               gpBrush->IsOpaque(TRUE);

    IsNearConstant = gpBrush->IsNearConstant(&MinAlpha, &MaxAlpha);

    if (!IsSolid && IsNearConstant)
    {
        SolidAlpha = (BYTE)(((UINT)MinAlpha + (UINT)MaxAlpha) >> 1);
    }

    if (!IsOpaque && (brush->Type == BrushTypeTextureFill))
    {
        DpTransparency transparency;
        GpBitmap *bitmap = ((GpTexture*)gpBrush)->GetBitmap();

        Is01Bitmap = (bitmap != NULL) &&
                     (bitmap->GetTransparencyHint(&transparency) == Ok) &&
                     (transparency == TransparencySimple);
    }
    else
    {
        Is01Bitmap = FALSE;
    }

    return FALSE;
}

VOID
DriverPrint::RestoreBrush(
    DpBrush *   brush,
    DpContext * context,
    DpBitmap *  surface
    )
{
    SetupBrushCount--;
}

/**************************************************************************\
*
* Function Description:
*
*   Computes the band size and saves the clip region for banding.
*
\**************************************************************************/

GpStatus
DriverPrint::SetupPrintBanding(
    DpContext * context,
    GpRect *    drawBoundsCap,
    GpRect *    drawBoundsDev
    )
{
    // Bands of at most MAX_BAND_ALLOC bytes at 32bpp

    NumBands = GpCeiling(TOREAL((UINT)(drawBoundsCap->Width *
                                       drawBoundsCap->Height *
                                       sizeof(ARGB))) *
                         (1.0f / MAX_BAND_ALLOC));

    if (NumBands == 0)
        NumBands = 1;

    INT bandHeightCap = GpCeiling(TOREAL(drawBoundsCap->Height) / NumBands);

    BandHeightDev = bandHeightCap * ScaleY;
    BandHeightCap = bandHeightCap;

    BandBoundsCap.X      = drawBoundsCap->X;
    BandBoundsCap.Y      = drawBoundsCap->Y;
    BandBoundsCap.Width  = drawBoundsCap->Width;
    BandBoundsCap.Height = bandHeightCap;

    BandBoundsDev.X      = drawBoundsDev->X;
    BandBoundsDev.Y      = drawBoundsDev->Y;
    BandBoundsDev.Width  = drawBoundsDev->Width;
    BandBoundsDev.Height = BandHeightDev;

    context->VisibleClip.StartBanding();

    // Grow the bounds by one pixel on each side to force clipping to the
    // band in the rendering pipeline (DpOutputClipRegion).

    drawBoundsCap->Y--; drawBoundsCap->Height += 2;
    drawBoundsCap->X--; drawBoundsCap->Width += 2;

    drawBoundsDev->Y--; drawBoundsDev->Height += 2;
    drawBoundsDev->X--; drawBoundsDev->Width += 2;

    return Ok;
}

VOID
DriverPrint::EndPrintBanding(
    DpContext * context
    )
{
    context->VisibleClip.EndBanding();
}

/**************************************************************************\
*
* Function Description:
*
*   1 if the 4 points are a clockwise rectangle, 2 if counterclockwise,
*   0 if not a rectangle.
*
\**************************************************************************/

static INT
isSimpleRect(
    DynPointArray &points,
    DynByteArray &types
    )
{
    if (points.GetCount() != 4)
    {
        return 0;
    }

    if (points[0].Y == points[1].Y && points[2].Y == points[3].Y &&
        points[0].X == points[3].X && points[1].X == points[2].X &&
        types[0] == PathPointTypeStart &&
        types[1] == PathPointTypeLine &&
        types[2] == PathPointTypeLine &&
        types[3] == (PathPointTypeLine | PathPointTypeCloseSubpath))
        return 1;

    if (points[0].X == points[1].X && points[2].X == points[3].X &&
        points[0].Y == points[3].Y && points[1].Y == points[2].Y &&
        types[0] == PathPointTypeStart &&
        types[1] == PathPointTypeLine &&
        types[2] == PathPointTypeLine &&
        types[3] == (PathPointTypeLine | PathPointTypeCloseSubpath))
        return 2;

    return 0;
}

/**************************************************************************\
*
* Function Description:
*
*   Sends a path between BEGIN_PATH and END_PATH escapes (nothing is
*   drawn: NULL pen and brush in the PathInfo16). On NT the path is drawn
*   with GDI path calls (beziers kept); on Win9x as polygons, each closed
*   figure in its own BEGIN_PATH/END_PATH pair.
*
\**************************************************************************/

VOID
DriverPrint::EscapePath(
    HDC             hdc,
    const GpPoint * points,
    const BYTE *    types,
    INT             count,
    GpFillMode      fillMode
    )
{
    PathInfo16 pi;

    pi.RenderMode       = RENDER_NODISPLAY;
    pi.FillMode         = (fillMode != FillModeAlternate) ? FILL_WINDING : FILL_ALTERNATE;
    pi.BkMode           = TRANSPARENT;
    pi.Pen.lopnStyle    = PS_NULL;
    pi.Pen.lopnWidth.x  = 0;
    pi.Pen.lopnWidth.y  = 0;
    pi.Pen.lopnColor    = RGB(0,0,0);
    pi.Brush.lbStyle    = BS_NULL;
    pi.Brush.lbColor    = RGB(0,0,0);
    pi.Brush.lbHatch    = 0;
    pi.BkColor          = 0;
    pi.Reserved         = 0;

    INT subCount = 0;
    BYTE curType;

    Escape(hdc, BEGIN_PATH, 0, NULL, NULL);

    if (Globals::IsNt)
    {
        BYTE lastType = 0;
        BOOL isClosed = TRUE;

        ::BeginPath(hdc);

        while (count > 0)
        {
            curType = *types++;
            count--;

            switch (curType & PathPointTypePathTypeMask)
            {
            case PathPointTypeStart:
                ::MoveToEx(hdc, points->X, points->Y, NULL);
                lastType = *types & PathPointTypePathTypeMask;
                points++;
                subCount = 0;
                isClosed = FALSE;
                break;

            case PathPointTypeLine:
                if (lastType == PathPointTypeBezier)
                {
                    if (subCount % 3 == 0)
                    {
                        ::PolyBezierTo(hdc, (POINT*)points, subCount);
                    }
                    points += subCount;
                    subCount = 1;
                    lastType = PathPointTypeLine;
                }
                else
                {
                    subCount++;
                }
                break;

            case PathPointTypeBezier:
                if (lastType == PathPointTypeLine)
                {
                    ::PolylineTo(hdc, (POINT*)points, subCount);
                    points += subCount;
                    subCount = 1;
                    lastType = PathPointTypeBezier;
                }
                else
                {
                    subCount++;
                }
                break;
            }

            // Close the figure at a close flag, at the end, or when a new
            // figure starts after an open one.

            if ((curType & PathPointTypeCloseSubpath) ||
                (count == 0) ||
                ((*types == PathPointTypeStart) && !isClosed))
            {
                if (lastType == PathPointTypeBezier)
                {
                    if (subCount % 3 == 0)
                    {
                        ::PolyBezierTo(hdc, (POINT*)points, subCount);
                    }
                }
                else
                {
                    ::PolylineTo(hdc, (POINT*)points, subCount);
                }

                points += subCount;
                subCount = 0;

                ::CloseFigure(hdc);

                isClosed = TRUE;
            }
        }

        ::EndPath(hdc);
        ::StrokePath(hdc);
    }
    else
    {
        // Win9x PostScript escapes take no beziers: the path is flattened.

        while (count > 0)
        {
            curType = *types++;
            count--;

            if ((curType & PathPointTypePathTypeMask) == PathPointTypeStart)
            {
                subCount = 1;
            }
            else
            {
                subCount++;
            }

            if (curType & PathPointTypeCloseSubpath)
            {
                ::Polygon(hdc, (POINT*)points, subCount);

                points += subCount;
                subCount = 0;

                if (count <= 0)
                    goto EndPathEscape;

                Escape(hdc, END_PATH, sizeof(PathInfo16), (LPSTR)&pi, NULL);
                Escape(hdc, BEGIN_PATH, 0, NULL, NULL);
            }
        }

        if (subCount > 0)
        {
            ::Polygon(hdc, (POINT*)points, subCount);
        }
    }

EndPathEscape:
    Escape(hdc, END_PATH, sizeof(PathInfo16), (LPSTR)&pi, NULL);
}

/**************************************************************************\
*
* Function Description:
*
*   ANDs the path (device POINTs) into the PostScript clip path:
*   CLIP_SAVE, the path, CLIP_INCLUSIVE. A simple rectangle gets a fifth
*   point (some printers, e.g. the HP LJ 8550, cache rectangular clips
*   incorrectly).
*
\**************************************************************************/

VOID
DriverPrint::SetupEscapeClipping(
    HDC             hdc,
    DynPointArray & points,
    DynByteArray &  types,
    GpFillMode      fillMode
    )
{
    INT count = points.GetCount();

    if (count <= 1)
    {
        return;
    }

    GpPoint *pointPtr = points.GetDataBuffer();
    const BYTE *typePtr = types.GetDataBuffer();
    GpPoint simplerect[5];

    if (isSimpleRect(points, types) > 0)
    {
        simplerect[0] = pointPtr[0];
        simplerect[1] = pointPtr[1];
        simplerect[2] = pointPtr[2];
        simplerect[4] = pointPtr[3];
        simplerect[3].X = (pointPtr[2].X + pointPtr[3].X) / 2;
        simplerect[3].Y = (pointPtr[2].Y + pointPtr[3].Y) / 2;

        count = 5;
        pointPtr = simplerect;
        typePtr = SimpleRectTypes;
    }

    DWORD clipMode = CLIP_SAVE;
    Escape(hdc, CLIP_TO_PATH, sizeof(clipMode), (LPSTR)&clipMode, NULL);

    EscapePath(hdc, pointPtr, typePtr, count, fillMode);

    // NT drivers ignore the high word (always eoclip); Win3.1 documents it
    // as the fill mode.

    DWORD inclusiveMode = CLIP_INCLUSIVE |
        (((fillMode != FillModeAlternate) ? FILL_WINDING : FILL_ALTERNATE) << 16);
    Escape(hdc, CLIP_TO_PATH, sizeof(inclusiveMode), (LPSTR)&inclusiveMode, NULL);
}

/**************************************************************************\
*
* Function Description:
*
*   Sends a path between BEGIN_PATH/END_PATH without saving or setting the
*   clip (the caller brackets several of these, see
*   SetupGlyphPathClipping).
*
\**************************************************************************/

VOID
DriverPrint::SimpleEscapeClipping(
    HDC             hdc,
    DynPointArray & points,
    DynByteArray &  types,
    GpFillMode      fillMode,
    DWORD           flags
    )
{
    INT count = points.GetCount();

    if (count > 1)
    {
        EscapePath(hdc,
                   points.GetDataBuffer(),
                   types.GetDataBuffer(),
                   count,
                   fillMode);
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Sets the PostScript clip path to the union of the glyph outlines.
*
\**************************************************************************/

VOID
DriverPrint::SetupGlyphPathClipping(
    HDC                hdc,
    DpContext *        context,
    const GpGlyphPos * glyphPathPos,
    INT                glyphCount
    )
{
    DynByteArray flattenTypes;
    DynPointFArray flattenPoints;

    if (glyphCount > 0)
    {
        DWORD clipMode = CLIP_SAVE;
        Escape(hdc, CLIP_TO_PATH, sizeof(clipMode), (LPSTR)&clipMode, NULL);
    }

    const GpGlyphPos *curGlyph = glyphPathPos;

    for (INT pos = 0; pos < glyphCount; pos++, curGlyph++)
    {
        GpGlyphPath *glyphPath = (GpGlyphPath*)curGlyph->GetPath();

        if ((glyphPath == NULL) || !glyphPath->IsValid() || glyphPath->IsEmpty())
        {
            continue;
        }

        GpPath path(glyphPath->points,
                    glyphPath->types,
                    glyphPath->pointCount,
                    FillModeAlternate);

        if (path.IsValid())
        {
            GpMatrix matrix;

            const GpPointF *pointsPtr;
            const BYTE *typesPtr;
            INT count;

            if (!Globals::IsNt && path.HasCurve())
            {
                path.Flatten(&flattenTypes, &flattenPoints, &matrix, 0.25f);

                pointsPtr = flattenPoints.GetDataBuffer();
                typesPtr = flattenTypes.GetDataBuffer();
                count = flattenPoints.GetCount();
            }
            else
            {
                pointsPtr = path.GetPathPoints();
                typesPtr = path.GetPathTypes();
                count = path.GetPointCount();
            }

            DynPointArray points;
            DynByteArray types(const_cast<BYTE*>(typesPtr), count, count);

            POINT *transformedPointsPtr = (POINT *) points.AddMultiple(count);

            if (!transformedPointsPtr)
                return;

            // The glyph path is in device space relative to the glyph's
            // bitmap origin.

            matrix.Translate(TOREAL(curGlyph->GetLeft()),
                             TOREAL(curGlyph->GetTop()),
                             MatrixOrderAppend);

            matrix.Transform(pointsPtr, transformedPointsPtr, count);

            SimpleEscapeClipping(hdc, points, types, FillModeAlternate, 0);

            GlyphClipping = TRUE;
        }
    }

    if (glyphCount > 0)
    {
        DWORD inclusiveMode = CLIP_INCLUSIVE | (FILL_ALTERNATE << 16);
        Escape(hdc, CLIP_TO_PATH, sizeof(inclusiveMode), (LPSTR)&inclusiveMode, NULL);
    }
}

VOID
DriverPrint::RestoreEscapeClipping(
    HDC hdc
    )
{
    DWORD clipMode = CLIP_RESTORE;
    Escape(hdc, CLIP_TO_PATH, sizeof(clipMode), (LPSTR)&clipMode, NULL);
}

/**************************************************************************\
*
* Function Description:
*
*   Returns the path to send as an escape clip path: the path itself on
*   NT if it is alternate fill; on NT a winding path is replaced by its
*   outline (the NT driver always uses eoclip); on Win9x a flattened copy.
*   A returned copy is in device space (transformed by matrix) and is
*   deleted by the caller.
*
\**************************************************************************/

const GpPath *
DriverPrint::GetEscapeClipPath(
    const GpPath *  path,
    GpMatrix *      matrix
    )
{
    if ((path->GetFillMode() == FillModeAlternate) && Globals::IsNt)
    {
        return path;
    }

    GpPath *newPath = path->Clone();

    if (newPath == NULL)
    {
        return path;
    }

    if (!newPath->IsValid())
    {
        delete newPath;
        return path;
    }

    BOOL wereIntersectsRemoved = FALSE;

    if (Globals::IsNt)
    {
        if ((path->GetFillMode() == FillModeWinding) &&
            (newPath->ComputeWindingModeOutline(matrix, 0.25f,
                                                &wereIntersectsRemoved) == Ok))
        {
            // Keep the curves of the original when the outline did not
            // need to remove self intersections.

            if (Globals::IsNt && path->HasCurve() && !wereIntersectsRemoved)
            {
                delete newPath;
                return path;
            }

            return newPath;
        }

        if (Globals::IsNt && (path->GetFillMode() == FillModeWinding))
        {
            delete newPath;
            return path;
        }
    }

    newPath->Flatten(matrix, 0.25f);

    return newPath;
}

/**************************************************************************\
*
* Function Description:
*
*   Updates ClipPoints/ClipTypes (device POINTs) for the visible clip when
*   it changed: the application clip path when the clip is one path, else
*   the outline of the visible clip region. When the application clip path
*   reaches outside the container clip, the container bounds are clipped
*   as well (ClipToContainer).
*
* Return Value:
*
*   FALSE if the clip cannot be sent as escapes; UseClipEscapes is then
*   turned off for the conversion failures.
*
\**************************************************************************/

BOOL
DriverPrint::UpdateClipPath(
    DpContext * context,
    BOOL        convertForEscapes
    )
{
    DpRegion *visibleClip = &context->VisibleClip;

    if (Uniqueness == visibleClip->GetUniqueness())
    {
        return TRUE;
    }

    ClipToContainer = FALSE;
    ContainerClipCount = 0;

    if (context->AppClip.IsOnePath() &&
        !context->AppClip.IsRect() &&
        (context->AppClip.GetPath() != NULL) &&
        context->AppClip.GetPath()->IsValid() &&
        context->ContainerClip.IsSimple())
    {
        const GpPath *appPath = context->AppClip.GetPath();
        const GpPath *path;

        if (convertForEscapes)
        {
            GpMatrix identity;      // AppClip is in device space

            path = GetEscapeClipPath(appPath, &identity);
        }
        else
        {
            path = appPath;
        }

        if (path == NULL)
        {
            UseClipEscapes = FALSE;
            return FALSE;
        }

        BOOL isCopy = (path != appPath);

        if (!path->IsValid())
        {
            if (isCopy)
                delete const_cast<GpPath*>(path);

            UseClipEscapes = FALSE;
            return FALSE;
        }

        const BYTE *types = path->GetPathTypes();
        const GpPointF *points = path->GetPathPoints();
        INT count = path->GetPointCount();

        if ((points == NULL) || (types == NULL))
        {
            if (isCopy)
                delete const_cast<GpPath*>(path);

            return FALSE;
        }

        ClipPoints.Reset();
        ClipTypes.Reset();

        POINT *clipPoints = (POINT*) ClipPoints.AddMultiple(count);

        if ((clipPoints == NULL) ||
            (ClipTypes.AddMultiple(types, count) != Ok))
        {
            if (isCopy)
                delete const_cast<GpPath*>(path);

            UseClipEscapes = FALSE;
            return FALSE;
        }

        GpMatrix identity;
        identity.Transform(points, clipPoints, count);

        ClipFillMode = path->GetFillMode();

        if (isCopy)
            delete const_cast<GpPath*>(path);

        GpRectF pathBoundsF(0.0f, 0.0f, 0.0f, 0.0f);
        GpRect containerBounds;
        GpRect pathBounds;

        context->ContainerClip.GetBounds(&containerBounds);

        appPath->GetBounds(&pathBoundsF, &identity, NULL, 0.0f, 0.0f);

        if (BoundsFToRect(&pathBoundsF, &pathBounds) == Ok)
        {
            if ((pathBounds.X < containerBounds.X) ||
                (pathBounds.X + pathBounds.Width >
                 containerBounds.X + containerBounds.Width) ||
                (pathBounds.Y < containerBounds.Y) ||
                (pathBounds.Y + pathBounds.Height >
                 containerBounds.Y + containerBounds.Height))
            {
                ClipToContainer = TRUE;
            }
        }
    }
    else
    {
        RegionToPath convertRegion;

        if (convertRegion.ConvertRegionToPath(&context->VisibleClip,
                                              ClipPoints,
                                              ClipTypes) == FALSE)
        {
            ClipPoints.Reset();
            ClipTypes.Reset();
            UseClipEscapes = FALSE;
            return FALSE;
        }

        ClipFillMode = FillModeAlternate;
    }

    Uniqueness = visibleClip->GetUniqueness();

    return TRUE;
}

/**************************************************************************\
*
* Function Description:
*
*   Sets up clipping to the visible clip: escape clipping on printers that
*   support it, else GDI clipping (DpDriver).
*
\**************************************************************************/

VOID
DriverPrint::SetupClipping(
    HDC                 hdc,
    DpContext *         context,
    const GpRect *      drawBounds,
    BOOL &              isClip,
    BOOL &              usePathClipping,
    BOOL                forceClipping
    )
{
    isClip = FALSE;

    if (UseClipEscapes)
    {
        if (forceClipping ||
            (context->VisibleClip.GetRectVisibility(
                drawBounds->X,
                drawBounds->Y,
                drawBounds->X + drawBounds->Width,
                drawBounds->Y + drawBounds->Height) != DpRegion::TotallyVisible))
        {
            if (UpdateClipPath(context, TRUE))
            {
                if (ClipPoints.GetCount() > 2)
                {
                    SetupEscapeClipping(hdc, ClipPoints, ClipTypes, ClipFillMode);

                    isClip = TRUE;

                    if (ClipToContainer)
                    {
                        GpRect bounds;
                        context->ContainerClip.GetBounds(&bounds);

                        GpPoint rectPoints[4];

                        rectPoints[0].X = bounds.X;
                        rectPoints[0].Y = bounds.Y;
                        rectPoints[1].X = bounds.X + bounds.Width;
                        rectPoints[1].Y = bounds.Y;
                        rectPoints[2].X = bounds.X + bounds.Width;
                        rectPoints[2].Y = bounds.Y + bounds.Height;
                        rectPoints[3].X = bounds.X;
                        rectPoints[3].Y = bounds.Y + bounds.Height;

                        DynPointArray points(rectPoints, 4, 4);
                        DynByteArray types(const_cast<BYTE*>(RectPathTypes), 4, 4);

                        SetupEscapeClipping(hdc, points, types, FillModeAlternate);

                        ContainerClipCount++;
                    }
                }

                return;
            }
        }
    }

    DpDriver::SetupClipping(hdc, context, drawBounds, isClip,
                            usePathClipping, forceClipping);
}

VOID
DriverPrint::RestoreClipping(
    HDC  hdc,
    BOOL isClip,
    BOOL usePathClipping
    )
{
    if (isClip)
    {
        if (UseClipEscapes)
        {
            RestoreEscapeClipping(hdc);

            if (ClipToContainer && (ContainerClipCount > 0))
            {
                RestoreEscapeClipping(hdc);
                ContainerClipCount--;
            }
        }
        else
        {
            DpDriver::RestoreClipping(hdc, isClip, usePathClipping);
        }
    }
}

/**************************************************************************\
*
* Function Description:
*
*   ANDs the path into the current clip (escapes, or a GDI clip path
*   inside SaveDC).
*
\**************************************************************************/

VOID
DriverPrint::SetupPathClipping(
    HDC                 hdc,
    DpContext *         context,
    const DpPath *      clipPath
    )
{
    if (UseClipEscapes)
    {
        GpMatrix *worldToDevice = &context->WorldToDevice;

        const GpPath *path = GetEscapeClipPath((const GpPath*)clipPath,
                                               worldToDevice);

        const GpPointF *pointsPtr = path->GetPathPoints();
        INT count = path->GetPointCount();
        BOOL isCopy = (path != (const GpPath*)clipPath);
        const BYTE *typesPtr = path->GetPathTypes();

        if ((pointsPtr == NULL) || (typesPtr == NULL))
        {
            if (isCopy)
                delete const_cast<GpPath*>(path);

            return;
        }

        DynPointArray points;
        DynByteArray types(const_cast<BYTE*>(typesPtr), count, count);

        POINT *transformedPointsPtr = (POINT *) points.AddMultiple(count);

        if (!transformedPointsPtr)
        {
            if (isCopy)
                delete const_cast<GpPath*>(path);

            return;
        }

        if (isCopy)
        {
            // already transformed by GetEscapeClipPath

            GpMatrix identity;
            identity.Transform(pointsPtr, transformedPointsPtr, count);
        }
        else
        {
            worldToDevice->Transform(pointsPtr, transformedPointsPtr, count);
        }

        SetupEscapeClipping(hdc, points, types, path->GetFillMode());

        if (isCopy)
            delete const_cast<GpPath*>(path);

        IsPathClip = TRUE;
    }
    else
    {
        ::SaveDC(hdc);

        // Not the region's HRGN: Win98 ExtCreateRegion has a 64KB limit
        // and NT4 SPs fail it sometimes. SelectClipPath instead.

        ConvertPathToGdi gdiPath(clipPath,
                                 &(context->WorldToDevice),
                                 0);

        if (gdiPath.IsValid())
        {
            gdiPath.AndClip(hdc);
        }

        IsPathClip = TRUE;
    }
}

VOID
DriverPrint::RestorePathClipping(
    HDC hdc
    )
{
    DriverPrint::RestoreClipping(hdc, IsPathClip, FALSE);

    IsPathClip = FALSE;
}

/**************************************************************************\
*
* Function Description:
*
*   Sends a 1 pixel high or wide gradient bitmap as GDI rectangles of
*   (nearly) constant color, stretched over drawBounds. Colors within 2
*   (1 for strips up to 128 pixels) are merged. Partly transparent runs
*   use the XOR-AND-XOR fill with a coverage pattern unless
*   noAlphaPattern.
*
\**************************************************************************/

GpStatus
DriverPrint::OutputGradientStrip(
    HDC                 hdc,
    const BitmapData *  bitmapData,
    const GpRect *      bitmapBounds,
    const GpRect *      drawBounds,
    DWORD               rop,
    BOOL                noAlphaPattern
    )
{
    INT start = 0;
    const BYTE *pixel = (const BYTE *)bitmapData->Scan0;

    // Color of the current run, and of the pixel last read

    INT b = pixel[0], g = pixel[1], r = pixel[2], a = pixel[3];
    INT nextB = b, nextG = g, nextR = r, nextA = a;

    GpRectF rect(0.0f, 0.0f, 0.0f, 0.0f);
    INT tolerance = 2;
    GpMatrix identity;
    BOOL success = TRUE;

    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));

    BOOL horizontal = (bitmapBounds->Height == 1);
    UINT length;

    if (horizontal)
    {
        pixel += 4;
        rect.Y = TOREAL(drawBounds->Y);
        rect.Height = TOREAL(drawBounds->Height);

        if (bitmapBounds->Width <= 128)
            tolerance = 1;

        length = bitmapData->Width;
    }
    else
    {
        pixel += bitmapData->Stride;
        rect.X = TOREAL(drawBounds->X);
        rect.Width = TOREAL(drawBounds->Width);

        if (bitmapBounds->Height <= 128)
            tolerance = 1;

        length = bitmapData->Height;
    }

    for (UINT i = 1; i <= length; i++)
    {
        if (i == length)
        {
            // past the end: flush the last run

            b = nextB; g = nextG; r = nextR; a = nextA;
        }
        else
        {
            nextB = pixel[0];
            nextG = pixel[1];
            nextR = pixel[2];
            nextA = pixel[3];

            if (horizontal)
                pixel += 4;
            else
                pixel += bitmapData->Stride;

            if ((abs(nextR - r) < tolerance) &&
                (abs(nextG - g) < tolerance) &&
                (abs(nextB - b) < tolerance) &&
                (abs(nextA - a) < tolerance))
            {
                continue;
            }
        }

        if (a >= 2)
        {
            if (horizontal)
            {
                rect.X = TOREAL(drawBounds->X + start);
                rect.Width = TOREAL((INT)i - start);
            }
            else
            {
                rect.Y = TOREAL(drawBounds->Y + start);
                rect.Height = TOREAL((INT)i - start);
            }

            HBRUSH hbr = CreateSolidBrush(RGB(r, g, b));

            ConvertRectFToGdi gdiRect(&rect, 1, &identity, NULL);

            if (gdiRect.IsValid())
            {
                HBRUSH hbrMask;

                if (!noAlphaPattern && (a <= 0xfd) &&
                    ((hbrMask = GetAlphaBrush(a, FALSE)) != NULL))
                {
                    success &= gdiRect.XorFill(hdc, hbr, hbrMask);
                }
                else
                {
                    success &= gdiRect.Fill(hdc, hbr, rop);
                }
            }
            else
            {
                success = FALSE;
            }

            DeleteObject(hbr);
        }

        start = i;
        r = nextR; a = nextA; g = nextG; b = nextB;
    }

    SelectObject(hdc, oldPen);

    return success ? Ok : GenericError;
}

/**************************************************************************\
*
* Function Description:
*
*   Like OutputGradientStrip for a rotated linear gradient: each run of the
*   1 pixel high strip is a rectangle (2 pixels taller on each side)
*   transformed by stripToDevice and filled as a GDI path. rop other than
*   PATCOPY draws with R2_XORPEN.
*
\**************************************************************************/

GpStatus
DriverPrint::OutputRotatedGradientStrip(
    HDC                 hdc,
    const BitmapData *  bitmapData,
    DWORD               rop,
    BOOL                noAlphaPattern,
    const GpMatrix *    stripToDevice,
    REAL                stripHeight
    )
{
    INT start = 0;
    const BYTE *pixel = (const BYTE *)bitmapData->Scan0;

    INT b = pixel[0], g = pixel[1], r = pixel[2], a = pixel[3];
    INT nextB = b, nextG = g, nextR = r, nextA = a;

    INT tolerance = 2;
    GpMatrix identity;
    BOOL success = TRUE;

    GpPointF points[4];
    GpPointF stackPoints[10];
    BYTE stackTypes[10];

    for (INT j = 0; j < 4; j++)
    {
        points[j].X = 0.0f;
        points[j].Y = 0.0f;
    }

    for (INT k = 0; k < 10; k++)
    {
        stackPoints[k].X = 0.0f;
        stackPoints[k].Y = 0.0f;
    }

    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    INT oldRop2 = R2_COPYPEN;

    if (rop != PATCOPY)
    {
        oldRop2 = SetROP2(hdc, R2_XORPEN);
    }

    REAL bottom = stripHeight + 4.0f;

    pixel += 4;

    if (bitmapData->Width <= 128)
        tolerance = 1;

    INT extra = 0;          // the last run reaches 2 pixels further
    INT pad = 2;            // the first run starts 2 pixels earlier

    for (UINT i = 1; i <= bitmapData->Width; i++)
    {
        if (i == bitmapData->Width)
        {
            b = nextB; g = nextG; r = nextR; a = nextA;
            extra = 2;
        }
        else
        {
            nextB = pixel[0];
            nextG = pixel[1];
            nextR = pixel[2];
            nextA = pixel[3];
            pixel += 4;

            if ((abs(nextR - r) < tolerance) &&
                (abs(nextG - g) < tolerance) &&
                (abs(nextB - b) < tolerance) &&
                (abs(nextA - a) < tolerance))
            {
                continue;
            }
        }

        if (a >= 2)
        {
            REAL x = TOREAL(start - pad);
            REAL width = TOREAL((INT)i - start + extra + pad);

            pad = 0;

            HBRUSH hbr = CreateSolidBrush(RGB(r, g, b));

            points[0].X = x;
            points[0].Y = -2.0f;
            points[1].X = x + width;
            points[1].Y = -2.0f;
            points[2].X = x + width;
            points[2].Y = bottom - 2.0f;
            points[3].X = x;
            points[3].Y = bottom - 2.0f;

            stripToDevice->Transform(points, 4);

            GpPath path(points, 4, stackPoints, stackTypes, 10,
                        FillModeAlternate, DpPath::ConvexRectangle);

            ConvertPathToGdi gdiPath(&path, &identity, ForFill, NULL);

            if (gdiPath.IsValid())
            {
                HBRUSH hbrMask;

                if (!noAlphaPattern && (a <= 0xfd) &&
                    ((hbrMask = GetAlphaBrush(a, FALSE)) != NULL))
                {
                    success &= gdiPath.XorFill(hdc, hbr, hbrMask);
                }
                else
                {
                    success &= gdiPath.Fill(hdc, hbr);
                }
            }
            else
            {
                success = FALSE;
            }

            DeleteObject(hbr);
        }

        start = i;
        r = nextR; a = nextA; g = nextG; b = nextB;
    }

    SelectObject(hdc, oldPen);

    if (rop != PATCOPY)
    {
        SetROP2(hdc, oldRop2);
    }

    return success ? Ok : GenericError;
}

/**************************************************************************\
*
* Function Description:
*
*   Fills drawBounds clipped to outlinePath with the brush. Opaque
*   special gradients are rendered to a small bitmap and sent through
*   GDI; everything else is rasterized in bands (capped DPI color buffer,
*   device DPI mask) and sent with OutputBufferDIB.
*
\**************************************************************************/

GpStatus
DriverPrint::PrivateFillRect(
    DpContext *     context,
    DpBitmap *      surface,
    const GpRect *  drawBounds,
    const DpPath *  outlinePath,
    const DpBrush * brush
    )
{
    GpStatus status = Ok;
    GpRect clippedBounds;

    if (context->VisibleClip.GetRectVisibility(
            drawBounds->X,
            drawBounds->Y,
            drawBounds->X + drawBounds->Width,
            drawBounds->Y + drawBounds->Height,
            &clippedBounds) == DpRegion::Invisible)
    {
        return Ok;
    }

    GpMatrix savedmatrix;
    BOOL adjustWorldTransform = FALSE;
    GpBrush *gpBrush = GpBrush::GetBrush(brush);
    GpMatrix *worldToDevice = &context->WorldToDevice;
    GpBrush *cloneBrush = NULL;

    GpSpecialGradientType gradientType =
        gpBrush->GetSpecialGradientType(worldToDevice);

    if (gradientType != GradientTypeNotSpecial)
    {
        GpRect bitmapBounds = *drawBounds;
        GpBitmap *gpBitmap = NULL;
        BOOL allowNonOpaque = FALSE;
        BOOL boundedBitmap;

        switch (gradientType)
        {
        case GradientTypeHorizontal:
            bitmapBounds.Width = 1;
            allowNonOpaque = (DriverType == DriverPCL);
            goto CreateGradientBitmap;

        case GradientTypeVertical:
            bitmapBounds.Height = 1;
            allowNonOpaque = (DriverType == DriverPCL);
            goto CreateGradientBitmap;

        case GradientTypeDiagonal:
            {
                // Rotated linear gradient on PCL: rotate it to horizontal,
                // render one line and send it as rotated rectangles.

                GpMatrix brushToDevice(brush->Xform);
                GpMatrix::MultiplyMatrix(brushToDevice, brushToDevice,
                                         *worldToDevice);

                if ((DriverType != DriverPCL) ||
                    (!IsOpaque && !IsNearConstant) ||
                    brushToDevice.IsShear())
                {
                    break;
                }

                GpMatrix toHorizontal;
                GpMatrix fromHorizontal;
                GpMatrix bitmapTransform;
                GpMatrix rotateBack;
                GpMatrix stripToDevice;

                GpRectF pathBounds(0.0f, 0.0f, 0.0f, 0.0f);
                GpPointF point2(0.0f, 0.0f);

                DpBrush *deviceBrush = const_cast<DpBrush*>(brush);
                GpRectF savedRect = deviceBrush->Rect;
                GpMatrix savedXform(deviceBrush->Xform);
                GpPointF savedPoints[2];

                savedPoints[0] = deviceBrush->Points[0];
                savedPoints[1] = deviceBrush->Points[1];

                GpPointF linePoints[2];

                linePoints[0].X = linePoints[0].Y = 0.0f;
                linePoints[1].X = linePoints[1].Y = 0.0f;

                worldToDevice->Transform(savedPoints, linePoints, 2);

                if (IsClosePointF(linePoints[0], linePoints[1]))
                {
                    break;
                }

                REAL length = GetDistance(linePoints[0], linePoints[1]);

                point2.X = length + linePoints[0].X;
                point2.Y = linePoints[0].Y;

                REAL angle = (REAL)GetDegreesFromRadians(
                    atan2(linePoints[1].Y - linePoints[0].Y,
                          linePoints[1].X - linePoints[0].X));

                rotateBack.Translate(-linePoints[0].X, -linePoints[0].Y, MatrixOrderAppend);
                rotateBack.Rotate(-angle, MatrixOrderAppend);
                rotateBack.Translate(linePoints[0].X, linePoints[0].Y, MatrixOrderAppend);

                stripToDevice.Translate(-linePoints[0].X, -linePoints[0].Y, MatrixOrderAppend);
                stripToDevice.Rotate(angle, MatrixOrderAppend);
                stripToDevice.Translate(linePoints[0].X, linePoints[0].Y, MatrixOrderAppend);

                toHorizontal = *worldToDevice;
                GpMatrix::MultiplyMatrix(toHorizontal, toHorizontal, rotateBack);

                fromHorizontal = toHorizontal;

                if (fromHorizontal.Invert() != Ok)
                {
                    break;
                }

                // Bounds of the outline in the rotated space

                GpPath *outline = (GpPath*)const_cast<DpPath*>(outlinePath);

                outline->Transform(&toHorizontal);
                outline->GetBounds(&pathBounds, NULL, NULL, 0.0f, 0.0f);
                outline->Transform(&fromHorizontal);

                bitmapBounds.X = 0;
                bitmapBounds.Y = 0;
                bitmapBounds.Width = GpCeiling(pathBounds.Width);
                bitmapBounds.Height = 1;

                stripToDevice.Translate(pathBounds.X, pathBounds.Y, MatrixOrderAppend);
                bitmapTransform.Translate(-pathBounds.X, -pathBounds.Y, MatrixOrderAppend);

                if (((GpLineGradient*)gpBrush)->ChangeLinePoints(
                        linePoints[0],
                        point2,
                        deviceBrush->IsAngleScalable) != Ok)
                {
                    break;
                }

                status = GpBitmap::CreateBitmapAndFillWithBrush(
                    context->FilterType,
                    context->PixelOffset,
                    &bitmapTransform,
                    &bitmapBounds,
                    gpBrush,
                    &gpBitmap,
                    PixelFormat32bppARGB);

                // restore the brush

                deviceBrush->Rect = savedRect;
                deviceBrush->Xform = savedXform;
                deviceBrush->Points[0] = savedPoints[0];
                deviceBrush->Points[1] = savedPoints[1];

                if (status != Ok)
                {
                    return status;
                }

                HDC hdc = GetSafeHdc(context, surface);

                if (hdc == NULL)
                {
                    gpBitmap->Dispose();
                    return status;
                }

                BitmapData bmpData;

                status = gpBitmap->LockBits(NULL,
                                            IMGLOCK_READ,
                                            PixelFormat32bppARGB,
                                            &bmpData);

                if (status == Ok)
                {
                    BOOL isClip;
                    BOOL usePathClipping = FALSE;

                    SetupClipping(hdc, context, drawBounds, isClip,
                                  usePathClipping, FALSE);

                    if (IsOpaque &&
                        (outlinePath->GetPointCount() == 4) &&
                        outlinePath->IsRectangular())
                    {
                        SetupPathClipping(hdc, context, outlinePath);

                        status = OutputRotatedGradientStrip(hdc,
                                                            &bmpData,
                                                            PATCOPY,
                                                            FALSE,
                                                            &stripToDevice,
                                                            pathBounds.Height);

                        RestorePathClipping(hdc);
                    }
                    else
                    {
                        // XOR the gradient, AND the shape, XOR again.

                        status = OutputRotatedGradientStrip(hdc,
                                                            &bmpData,
                                                            PATINVERT,
                                                            TRUE,
                                                            &stripToDevice,
                                                            pathBounds.Height);

                        if (status == Ok)
                        {
                            ConvertPathToGdi gdiPath(outlinePath,
                                                     worldToDevice,
                                                     IsPrinting,
                                                     NULL);

                            if (gdiPath.IsValid())
                            {
                                HBRUSH hbrMask = IsOpaque ?
                                    (HBRUSH)GetStockObject(BLACK_BRUSH) :
                                    GetAlphaBrush(SolidAlpha, TRUE);

                                INT oldRop2 = SetROP2(hdc, R2_MASKPEN);

                                status = gdiPath.Fill(hdc, hbrMask) ? Ok : GenericError;

                                SetROP2(hdc, oldRop2);

                                if (status == Ok)
                                {
                                    status = OutputRotatedGradientStrip(hdc,
                                                                        &bmpData,
                                                                        PATINVERT,
                                                                        TRUE,
                                                                        &stripToDevice,
                                                                        pathBounds.Height);
                                }
                            }
                        }
                    }

                    RestoreClipping(hdc, isClip, usePathClipping);

                    gpBitmap->UnlockBits(&bmpData);
                }

                context->ReleaseHdc(hdc);

                gpBitmap->Dispose();

                return status;
            }

        case GradientTypePathTwoStep:
        case GradientTypePathComplex:
            break;

        default:
            goto CreateGradientBitmap;
        }

        // GradientTypeDiagonal not handled above, path gradients:
        // a small bitmap for linear and rectangular path gradients, a
        // larger one for the others.

        allowNonOpaque = !IsOpaque && IsNearConstant && (DriverType == DriverPCL);

        if (brush->Type == BrushTypeLinearGradient)
        {
            boundedBitmap = TRUE;
        }
        else if (brush->Type == BrushTypePathGradient)
        {
            boundedBitmap = ((GpPathGradient*)gpBrush)->IsRectangular();
        }
        else
        {
            boundedBitmap = FALSE;
        }

        if (boundedBitmap)
        {
            bitmapBounds.Width = min(drawBounds->Width, 256);
            bitmapBounds.Height = min(drawBounds->Height, 256);
        }
        else
        {
            INT size;

            size = min((drawBounds->Width - 256) / 5 + 256, drawBounds->Width);
            bitmapBounds.Width = min(size, 1024);

            size = min((drawBounds->Height - 256) / 5 + 256, drawBounds->Height);
            bitmapBounds.Height = min(size, 1024);
        }

CreateGradientBitmap:

        if (IsOpaque || (DriverType == DriverPostscript) || allowNonOpaque)
        {
            HDC hdc = GetSafeHdc(context, surface);

            if (hdc != NULL)
            {
                GpRectF destRect(0.0f,
                                 0.0f,
                                 TOREAL(bitmapBounds.Width),
                                 TOREAL(bitmapBounds.Height));

                bitmapBounds.X = 0;
                bitmapBounds.Y = 0;

                GpRectF srcRect(TOREAL(drawBounds->X),
                                TOREAL(drawBounds->Y),
                                TOREAL(drawBounds->Width),
                                TOREAL(drawBounds->Height));

                GpMatrix transform;
                transform.InferAffineMatrix(destRect, srcRect);

                GpMatrix::MultiplyMatrix(transform, *worldToDevice, transform);

                cloneBrush = gpBrush->Clone();

                if (cloneBrush != NULL)
                {
                    if (!IsOpaque && (DriverType == DriverPostscript))
                    {
                        // PostScript gets the gradient blended with white

                        ((GpGradientBrush*)cloneBrush)->BlendWithWhite();
                        IsOpaque = TRUE;
                    }

                    if ((gradientType == GradientTypePathTwoStep) ||
                        (gradientType == GradientTypePathComplex))
                    {
                        ((GpPathGradient*)cloneBrush)->SetInflationFactor(1.05f);
                    }

                    status = GpBitmap::CreateBitmapAndFillWithBrush(
                        context->FilterType,
                        context->PixelOffset,
                        &transform,
                        &bitmapBounds,
                        cloneBrush,
                        &gpBitmap,
                        PixelFormat32bppARGB);

                    delete cloneBrush;
                    cloneBrush = NULL;
                }
                else
                {
                    status = OutOfMemory;
                }

                if ((status == Ok) && (gpBitmap != NULL))
                {
                    DWORD convertFlags = IsPrinting |
                        ((DriverType == DriverPostscript) ? IsPostscript : 0);

                    BitmapData bmpDataSrc;

                    if (gpBitmap->LockBits(NULL,
                                           IMGLOCK_READ,
                                           PixelFormat32bppARGB,
                                           &bmpDataSrc) == Ok)
                    {
                        BOOL isClip;
                        BOOL usePathClipping = FALSE;

                        SetupClipping(hdc, context, drawBounds, isClip,
                                      usePathClipping, FALSE);

                        if (allowNonOpaque &&
                            ((bitmapBounds.Height == 1) || (bitmapBounds.Width == 1)))
                        {
                            // Horizontal or vertical gradient: GDI rectangles

                            if ((IsOpaque &&
                                 (outlinePath->GetPointCount() == 4) &&
                                 outlinePath->IsRectangular()) ||
                                (!IsOpaque && !IsNearConstant))
                            {
                                SetupPathClipping(hdc, context, outlinePath);

                                status = OutputGradientStrip(hdc,
                                                             &bmpDataSrc,
                                                             &bitmapBounds,
                                                             drawBounds,
                                                             PATCOPY,
                                                             FALSE);

                                RestorePathClipping(hdc);
                            }
                            else
                            {
                                // XOR the gradient, AND the shape, XOR again

                                status = OutputGradientStrip(hdc,
                                                             &bmpDataSrc,
                                                             &bitmapBounds,
                                                             drawBounds,
                                                             PATINVERT,
                                                             TRUE);

                                if (status == Ok)
                                {
                                    ConvertPathToGdi gdiPath(outlinePath,
                                                             worldToDevice,
                                                             convertFlags,
                                                             NULL);

                                    if (gdiPath.IsValid())
                                    {
                                        HBRUSH hbrMask = IsOpaque ?
                                            (HBRUSH)GetStockObject(BLACK_BRUSH) :
                                            GetAlphaBrush(SolidAlpha, TRUE);

                                        INT oldRop2 = SetROP2(hdc, R2_MASKPEN);

                                        status = gdiPath.Fill(hdc, hbrMask) ? Ok : GenericError;

                                        SetROP2(hdc, oldRop2);

                                        if (status == Ok)
                                        {
                                            status = OutputGradientStrip(hdc,
                                                                         &bmpDataSrc,
                                                                         &bitmapBounds,
                                                                         drawBounds,
                                                                         PATINVERT,
                                                                         TRUE);
                                        }
                                    }
                                }
                            }
                        }
                        else
                        {
                            SetupPathClipping(hdc, context, outlinePath);

                            // Fake up a DpBitmap for ConvertBitmapToGdi
                            // (GpBitmap keeps a GpMemoryBitmap, not one).

                            DpBitmap driverSurface;

                            gpBitmap->InitializeSurfaceForGdipBitmap(
                                &driverSurface,
                                bmpDataSrc.Width,
                                bmpDataSrc.Height
                            );

                            driverSurface.Bits = (BYTE*)bmpDataSrc.Scan0;
                            driverSurface.Width = bmpDataSrc.Width;
                            driverSurface.Height = bmpDataSrc.Height;
                            driverSurface.Delta = bmpDataSrc.Stride;
                            driverSurface.PixelFormat = PixelFormat32bppARGB;
                            driverSurface.NumBytes = bmpDataSrc.Width *
                                                     bmpDataSrc.Height * 3;
                            driverSurface.SurfaceTransparency = TransparencyOpaque;

                            INT alpha = allowNonOpaque ?
                                (((INT)MinAlpha + (INT)MaxAlpha) >> 1) : -1;

                            ConvertBitmapToGdi gdiBitmap(hdc,
                                                         &driverSurface,
                                                         &bitmapBounds,
                                                         convertFlags,
                                                         alpha,
                                                         !Globals::IsWin95);

                            status = GenericError;

                            if (gdiBitmap.IsValid())
                            {
                                POINT destPoints[3];

                                destPoints[0].x = drawBounds->X;
                                destPoints[0].y = drawBounds->Y;
                                destPoints[1].x = drawBounds->X + drawBounds->Width;
                                destPoints[1].y = drawBounds->Y;
                                destPoints[2].x = drawBounds->X;
                                destPoints[2].y = drawBounds->Y + drawBounds->Height;

                                status = gdiBitmap.StretchBlt(hdc, destPoints, 0,
                                                              SRCCOPY) ? Ok : GenericError;
                            }

                            RestorePathClipping(hdc);
                        }

                        RestoreClipping(hdc, isClip, usePathClipping);

                        gpBitmap->UnlockBits(&bmpDataSrc);
                    }

                    gpBitmap->Dispose();

                    context->ReleaseHdc(hdc);

                    return status;
                }

                context->ReleaseHdc(hdc);
            }
        }
    }

    // Rasterize in bands.

    BOOL setVisibleClip;
    DWORD options = 0;

    switch (DriverType)
    {
    case DriverPCL:
        if (IsSolid)
        {
            options = ScanDeviceBounds;

            if (!IsOpaque)
            {
                options |= ScanDeviceAlpha;
            }
        }
        else
        {
            if (Is01Bitmap)
            {
                // 32bpp at capped DPI
                options = ScanCappedBounds | ScanCapped32bpp;
            }
            else if (IsOpaque)
            {
                // 24bpp at capped DPI
                options = ScanCappedBounds;
            }
            else
            {
                // 24bpp at capped DPI and a 1bpp mask at device DPI
                options = ScanCappedBounds | ScanDeviceBounds | ScanDeviceAlpha;
            }
        }
        setVisibleClip = IsOpaque || Is01Bitmap;
        break;

    case DriverPostscript:
        setVisibleClip = !IsSolid;

        if (IsSolid)
        {
            options = ScanDeviceBounds;

            if (!IsOpaque)
            {
                options |= ScanDeviceAlpha;
            }

            if ((PostscriptScalerX != 1) || (PostscriptScalerY != 1))
            {
                adjustWorldTransform = TRUE;
                savedmatrix = *worldToDevice;
            }
        }
        else
        {
            // PostScript only takes 0-1 alpha or opaque.

            if (Is01Bitmap)
            {
                options = ScanCappedBounds | ScanCapped32bpp;
            }
            else if (IsOpaque)
            {
                options = ScanCappedBounds;
            }
            else
            {
                options = ScanCappedBounds | ScanCappedOver | ScanDeviceZeroOut;
            }
        }
        break;

    default:
        return NotImplemented;
    }

    EpScanDIB *scanPrint = (EpScanDIB*) surface->Scan;
    REAL w2dDev[6];
    REAL w2dCap[6];

    INT oldScaleX = ScaleX;
    INT oldScaleY = ScaleY;

    // Rasterization resolution for the brush

    if (brush->Type == BrushTypeTextureFill)
    {
        // the texture's own resolution

        if (((GpTexture*)gpBrush)->GetBitmap() != NULL)
        {
            GpMatrix textureToDevice(*worldToDevice);
            GpMatrix::MultiplyMatrix(textureToDevice, brush->Xform, textureToDevice);

            GpPointF vectors[2];

            vectors[0].X = 1.0f;
            vectors[0].Y = 0.0f;
            vectors[1].X = 0.0f;
            vectors[1].Y = 1.0f;

            textureToDevice.VectorTransform(vectors, 2);

            ScaleX = GpRound(REALSQRT(vectors[0].X * vectors[0].X +
                                      vectors[0].Y * vectors[0].Y));
            ScaleY = GpRound(REALSQRT(vectors[1].X * vectors[1].X +
                                      vectors[1].Y * vectors[1].Y));
        }
    }
    else if (brush->Type == BrushTypeHatchFill)
    {
        // hatches at 100 DPI

        ScaleX = GpFloor(surface->DpiX * 0.01f);
        ScaleY = GpFloor(surface->DpiY * 0.01f);
    }
    else
    {
        switch (gradientType)
        {
        case GradientTypeHorizontal:
            ScaleX = GpFloor(surface->DpiX);
            break;

        case GradientTypeVertical:
            ScaleY = GpFloor(surface->DpiY);
            break;

        case GradientTypeDiagonal:
        case GradientTypePathTwoStep:
        case GradientTypePathComplex:
            // at most 256 pixels across

            ScaleX = GpCeiling(TOREAL(drawBounds->Width) * (1.0f / 256.0f));
            ScaleY = GpCeiling(TOREAL(drawBounds->Height) * (1.0f / 256.0f));

            if (gradientType != GradientTypeDiagonal)
            {
                cloneBrush = gpBrush->Clone();

                if (cloneBrush != NULL)
                {
                    ((GpPathGradient*)cloneBrush)->SetInflationFactor(1.05f);
                }
            }
            break;

        default:
            break;
        }
    }

    if (ScaleX < 1) ScaleX = 1;
    if (ScaleY < 1) ScaleY = 1;

    GpRect roundedBounds;

    if ((ScaleX == 1) && (ScaleY == 1))
    {
        roundedBounds = clippedBounds;
    }
    else
    {
        // X,Y down to a multiple of ScaleX,Y; width and height up

        roundedBounds.X = (clippedBounds.X / ScaleX) * ScaleX;
        roundedBounds.Y = (clippedBounds.Y / ScaleY) * ScaleY;

        roundedBounds.Width = clippedBounds.Width + (clippedBounds.X % ScaleX);
        roundedBounds.Height = clippedBounds.Height + (clippedBounds.Y % ScaleY);

        roundedBounds.Width += (ScaleX - (roundedBounds.Width % ScaleX));
        roundedBounds.Height += (ScaleY - (roundedBounds.Height % ScaleY));
    }

    GpRect boundsCap(roundedBounds.X / ScaleX,
                     roundedBounds.Y / ScaleY,
                     roundedBounds.Width / ScaleX,
                     roundedBounds.Height / ScaleY);
    GpRect& boundsDev = roundedBounds;

    if (adjustWorldTransform)
    {
        boundsDev.X = GpCeiling(TOREAL(boundsDev.X) / PostscriptScalerX);
        boundsDev.Y = GpCeiling(TOREAL(boundsDev.Y) / PostscriptScalerY);
        boundsDev.Width = GpCeiling(TOREAL(boundsDev.Width) / PostscriptScalerX);
        boundsDev.Height = GpCeiling(TOREAL(boundsDev.Height) / PostscriptScalerY);

        worldToDevice->Scale(1.0f / PostscriptScalerX,
                             1.0f / PostscriptScalerY,
                             MatrixOrderAppend);
    }

    worldToDevice->GetMatrix(&w2dDev[0]);
    worldToDevice->Scale(1.0f / TOREAL(ScaleX),
                         1.0f / TOREAL(ScaleY),
                         MatrixOrderAppend);
    worldToDevice->GetMatrix(&w2dCap[0]);
    context->InverseOk = FALSE;

    // The world space rectangle that covers boundsCap under w2dCap

    GpPointF dstPts[2];

    dstPts[0].X = TOREAL(boundsCap.X);
    dstPts[0].Y = TOREAL(boundsCap.Y);
    dstPts[1].X = TOREAL(boundsCap.X + boundsCap.Width);
    dstPts[1].Y = TOREAL(boundsCap.Y + boundsCap.Height);

    GpMatrix matrix;
    context->GetDeviceToWorld(&matrix);
    matrix.Transform(&dstPts[0], 2);

    GpRectF rectCap;

    rectCap.X = dstPts[0].X;
    rectCap.Y = dstPts[0].Y;
    rectCap.Width = dstPts[1].X - dstPts[0].X;
    rectCap.Height = dstPts[1].Y - dstPts[0].Y;

    if (rectCap.Width < 0)
    {
        rectCap.X += rectCap.Width;
        rectCap.Width = -rectCap.Width;
    }

    if (rectCap.Height < 0)
    {
        rectCap.Y += rectCap.Height;
        rectCap.Height = -rectCap.Height;
    }

    SetupPrintBanding(context, &boundsCap, &boundsDev);

    HDC hdc = GetSafeHdc(context, surface);

    if (hdc != NULL)
    {
        status = scanPrint->CreateBufferDIB(&BandBoundsCap,
                                            &BandBoundsDev,
                                            options,
                                            ScaleX,
                                            ScaleY);

        if (status == Ok)
        {
            BOOL isClip = FALSE;
            BOOL usePathClipping = FALSE;

            if (setVisibleClip)
            {
                DriverPrint::SetupClipping(hdc, context, drawBounds,
                                           isClip, usePathClipping, FALSE);
            }

            for (Band = 0; Band < NumBands; Band++)
            {
                if (options & ScanCappedFlags)
                {
                    context->VisibleClip.DisableComplexClipping(BandBoundsCap);

                    // Render at capped DPI

                    context->InverseOk = FALSE;
                    worldToDevice->SetMatrix(&w2dCap[0]);
                    scanPrint->SetRenderMode(FALSE, &BandBoundsCap);

                    status = DpDriver::FillRects(context,
                                                 surface,
                                                 &boundsCap,
                                                 1,
                                                 &rectCap,
                                                 (cloneBrush != NULL) ?
                                                    cloneBrush->GetDeviceBrush() :
                                                    brush);

                    context->VisibleClip.ReEnableComplexClipping();
                }

                context->InverseOk = FALSE;
                worldToDevice->SetMatrix(&w2dDev[0]);

                if (status != Ok)
                    break;

                if (options & ScanDeviceFlags)
                {
                    // Hatches are drawn at the capped resolution

                    if ((brush->Type == BrushTypeHatchFill) && (ScaleX != 1))
                    {
                        ((GpHatch*)gpBrush)->SetStretchFactor(ScaleX);
                    }

                    context->VisibleClip.SetBandBounds(BandBoundsDev);
                    scanPrint->SetRenderMode(TRUE, &BandBoundsDev);

                    status = DpDriver::FillPath(context,
                                                surface,
                                                drawBounds,
                                                outlinePath,
                                                brush);

                    if ((brush->Type == BrushTypeHatchFill) && (ScaleX != 1))
                    {
                        ((GpHatch*)gpBrush)->SetStretchFactor(1);
                    }

                    if (status != Ok)
                        break;
                }

                status = OutputBufferDIB(hdc,
                                         context,
                                         surface,
                                         &BandBoundsCap,
                                         &BandBoundsDev,
                                         const_cast<DpPath*>(outlinePath));

                if (status != Ok)
                    break;

                BandBoundsCap.Y += BandHeightCap;
                BandBoundsDev.Y += BandHeightDev;
            }

            if (setVisibleClip)
            {
                DriverPrint::RestoreClipping(hdc, isClip, usePathClipping);
            }

            scanPrint->DestroyBufferDIB();
        }

        context->ReleaseHdc(hdc);
    }
    else
    {
        context->InverseOk = FALSE;
        worldToDevice->SetMatrix(&w2dDev[0]);
    }

    EndPrintBanding(context);

    if (adjustWorldTransform)
    {
        context->InverseOk = FALSE;
        *worldToDevice = savedmatrix;
    }

    if (cloneBrush != NULL)
    {
        delete cloneBrush;
    }

    ScaleX = oldScaleX;
    ScaleY = oldScaleY;

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Fills a path.
*
\**************************************************************************/

GpStatus
DriverPrint::FillPath(
    DpContext *     context,
    DpBitmap *      surface,
    const GpRect *  drawBounds,
    const DpPath *  path,
    const DpBrush * brush
    )
{
    if (SetupBrush(const_cast<DpBrush*>(brush), context, surface))
        return Ok;

    GpStatus status;

    // Opaque brushes, and on PCL semi-transparent solid ones (with a
    // coverage pattern), go to GDI.

    if (IsOpaque || (IsSolid && (DriverType == DriverPCL)))
    {
        DWORD convertFlags = IsPrinting | ForFill |
                    ((DriverType == DriverPostscript) ? IsPostscript : 0) |
                    ((IsSolid && (DriverType == DriverPCL)) ? AllowNonOpaque : 0);

        HBRUSH hBrush = GetBrush(brush, convertFlags);

        if (!Globals::IsNt && OutsideWin9xRange(drawBounds))
        {
            hBrush = NULL;
        }

        if (hBrush)
        {
            HDC hdc = GetSafeHdc(context, surface);

            if (hdc != NULL)
            {
                BOOL success = FALSE;

                ConvertPathToGdi gdiPath(path,
                                         &context->WorldToDevice,
                                         convertFlags,
                                         drawBounds);

                if (gdiPath.IsValid())
                {
                    BOOL isClip;
                    BOOL usePathClipping = FALSE;

                    SetupClipping(hdc, context, drawBounds, isClip,
                                  usePathClipping, FALSE);

                    HBRUSH hbrMask;

                    if ((SolidAlpha <= 0xfd) &&
                        ((hbrMask = GetAlphaBrush(SolidAlpha, TRUE)) != NULL))
                    {
                        success = gdiPath.XorFill(hdc, hBrush, hbrMask);
                    }
                    else
                    {
                        success = gdiPath.Fill(hdc, hBrush);
                    }

                    RestoreClipping(hdc, isClip, usePathClipping);
                }
                else if (IsOpaque)
                {
                    // Too complex for a GDI path: clip to the outline and
                    // PatBlt the bounds.

                    BOOL isClip;
                    BOOL usePathClipping = FALSE;

                    SetupClipping(hdc, context, drawBounds, isClip,
                                  usePathClipping, FALSE);

                    SetupPathClipping(hdc, context, path);

                    HBRUSH oldHbr = (HBRUSH)SelectObject(hdc, hBrush);

                    success = (BOOL)PatBlt(hdc,
                                           drawBounds->X,
                                           drawBounds->Y,
                                           drawBounds->Width,
                                           drawBounds->Height,
                                           PATCOPY);

                    SelectObject(hdc, oldHbr);

                    RestorePathClipping(hdc);

                    RestoreClipping(hdc, isClip, usePathClipping);
                }

                context->ReleaseHdc(hdc);

                if (success)
                {
                    status = Ok;
                    goto Exit;
                }
            }
        }
    }

    status = PrivateFillRect(context,
                             surface,
                             drawBounds,
                             path,
                             brush);

Exit:
    RestoreBrush(const_cast<DpBrush*>(brush), context, surface);

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Fills rectangles.
*
\**************************************************************************/

GpStatus
DriverPrint::FillRects(
    DpContext *     context,
    DpBitmap *      surface,
    const GpRect *  drawBounds,
    INT             numRects,
    const GpRectF * rects,
    const DpBrush * brush
    )
{
    if (SetupBrush(const_cast<DpBrush*>(brush), context, surface))
        return Ok;

    // Not set when the fallback path cannot be built (OutOfMemory).
    GpStatus status = OutOfMemory;

    if (IsOpaque || (IsSolid && (DriverType == DriverPCL)))
    {
        DWORD convertFlags = IsPrinting | ForFill |
                    ((DriverType == DriverPostscript) ? IsPostscript : 0) |
                    ((IsSolid && (DriverType == DriverPCL)) ? AllowNonOpaque : 0);

        HBRUSH hBrush = GetBrush(brush, convertFlags);

        if (!Globals::IsNt && OutsideWin9xRange(drawBounds))
        {
            hBrush = NULL;
        }

        if (hBrush)
        {
            ConvertRectFToGdi gdiRects(rects, numRects,
                                       &context->WorldToDevice, NULL);

            if (gdiRects.IsValid())
            {
                HDC hdc = GetSafeHdc(context, surface);

                if (hdc != NULL)
                {
                    BOOL isClip;
                    BOOL success;
                    BOOL usePathClipping = FALSE;
                    HBRUSH hbrMask;

                    SetupClipping(hdc, context, drawBounds, isClip,
                                  usePathClipping, FALSE);

                    if ((SolidAlpha <= 0xfd) &&
                        ((hbrMask = GetAlphaBrush(SolidAlpha, TRUE)) != NULL))
                    {
                        success = gdiRects.XorFill(hdc, hBrush, hbrMask);
                    }
                    else
                    {
                        success = gdiRects.Fill(hdc, hBrush, PATCOPY);
                    }

                    RestoreClipping(hdc, isClip, usePathClipping);

                    context->ReleaseHdc(hdc);

                    if (success)
                    {
                        status = Ok;
                        goto Exit;
                    }
                }
            }
        }
    }

    // Each rectangle on its own (their union as one path would not be
    // filled properly), clipped to a rectangle path.
    {
        PointF pts[4];

        pts[0].X = rects->X;
        pts[0].Y = rects->Y;
        pts[1].X = rects->X + rects->Width;
        pts[1].Y = rects->Y;
        pts[2].X = rects->X + rects->Width;
        pts[2].Y = rects->Y + rects->Height;
        pts[3].X = rects->X;
        pts[3].Y = rects->Y + rects->Height;

        GpPath rectPath(&pts[0],
                        RectPathTypes,
                        4,
                        FillModeWinding);

        if (rectPath.IsValid())
        {
            while (numRects > 0)
            {
                GpRectF rectf = *rects;

                context->WorldToDevice.TransformRect(rectf);

                // device bounds of the rectangle, 2 pixels larger

                INT left = RasterizerCeiling(rectf.X);
                INT top = RasterizerCeiling(rectf.Y);

                GpRect rect(left - 2,
                            top - 2,
                            RasterizerCeiling(rectf.X + rectf.Width) - left + 4,
                            RasterizerCeiling(rectf.Y + rectf.Height) - top + 4);

                status = PrivateFillRect(context,
                                         surface,
                                         &rect,
                                         &rectPath,
                                         brush);

                if (--numRects)
                {
                    rects++;

                    GpPointF* pathPts = const_cast<GpPointF*>(rectPath.GetPathPoints());

                    pathPts[0].X = rects->X;
                    pathPts[0].Y = rects->Y;
                    pathPts[1].X = rects->X + rects->Width;
                    pathPts[1].Y = rects->Y;
                    pathPts[2].X = rects->X + rects->Width;
                    pathPts[2].Y = rects->Y + rects->Height;
                    pathPts[3].X = rects->X;
                    pathPts[3].Y = rects->Y + rects->Height;
                }
            }
        }
    }

Exit:
    RestoreBrush(const_cast<DpBrush*>(brush), context, surface);

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Fills a region.
*
\**************************************************************************/

GpStatus
DriverPrint::FillRegion(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpRegion *    region,
    const DpBrush *     brush
    )
{
    if (SetupBrush(const_cast<DpBrush*>(brush), context, surface))
        return Ok;

    GpStatus status = Ok;

    if (IsOpaque || (IsSolid && (DriverType == DriverPCL)))
    {
        DWORD convertFlags = IsPrinting | ForFill |
                    ((DriverType == DriverPostscript) ? IsPostscript : 0) |
                    ((IsSolid && (DriverType == DriverPCL)) ? AllowNonOpaque : 0);

        HBRUSH hBrush = GetBrush(brush, convertFlags);

        if (!Globals::IsNt && OutsideWin9xRange(drawBounds))
        {
            hBrush = NULL;
        }

        if (hBrush)
        {
            // The region clipped to the visible clip: no GDI clipping

            DpRegion clippedRegion(region);

            clippedRegion.And(&context->VisibleClip);

            ConvertRegionToGdi gdiRegion(&clippedRegion);

            if (gdiRegion.IsValid())
            {
                HDC hdc = GetSafeHdc(context, surface);

                if (hdc != NULL)
                {
                    BOOL success;
                    HBRUSH hbrMask;

                    if ((SolidAlpha <= 0xfd) &&
                        ((hbrMask = GetAlphaBrush(SolidAlpha, TRUE)) != NULL))
                    {
                        success = gdiRegion.XorFill(hdc, hBrush, hbrMask);
                    }
                    else
                    {
                        success = gdiRegion.Fill(hdc, hBrush);
                    }

                    context->ReleaseHdc(hdc);

                    if (success)
                    {
                        goto Exit;
                    }
                }
            }
        }
    }

    {
        // As a path in device space, transformed back to world space

        RegionToPath convertRegion;

        DynPointArray points;
        DynByteArray types;

        if (convertRegion.ConvertRegionToPath(region,
                                              points,
                                              types) == FALSE)
        {
            status = GenericError;
            goto Exit;
        }

        GpPoint *pointArray = points.GetDataBuffer();
        INT numPoints = points.GetCount();

        GpPointF *pointFArray = (GpPointF*) GpMalloc(numPoints * sizeof(GpPointF));

        if (pointFArray == NULL)
        {
            status = OutOfMemory;
            goto Exit;
        }

        for (INT i = 0; i < numPoints; i++)
        {
            pointFArray[i].X = TOREAL(pointArray[i].X);
            pointFArray[i].Y = TOREAL(pointArray[i].Y);
        }

        GpMatrix deviceToWorld;
        context->GetDeviceToWorld(&deviceToWorld);
        deviceToWorld.Transform(pointFArray, numPoints);

        {
            GpPath path(pointFArray,
                        types.GetDataBuffer(),
                        numPoints,
                        FillModeAlternate);

            if (path.IsValid())
            {
                GpRect newBounds;

                path.GetBounds(&newBounds, &context->WorldToDevice, NULL, 0.0f, 0.0f);

                status = FillPath(context,
                                  surface,
                                  &newBounds,
                                  (DpPath*)&path,
                                  brush);
            }
            else
            {
                status = OutOfMemory;
            }
        }

        GpFree(pointFArray);
    }

Exit:
    RestoreBrush(const_cast<DpBrush*>(brush), context, surface);

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Strokes a path: simple solid pens through a GDI pen, everything else
*   as the widened path filled with the pen's brush.
*
\**************************************************************************/

GpStatus
DriverPrint::StrokePath(
    DpContext *     context,
    DpBitmap *      surface,
    const GpRect *  drawBounds,
    const DpPath *  path,
    const DpPen *   pen
    )
{
    if (SetupBrush(const_cast<DpBrush*>(pen->Brush), context, surface))
        return Ok;

    GpStatus status;

    // GDI does not take HPENs with pattern HBRUSHes

    if (IsOpaque && IsSolid)
    {
        DWORD convertFlags = IsPrinting |
                     ((DriverType == DriverPostscript) ? IsPostscript : 0);

        HBRUSH hBrush = GetBrush(pen->Brush, convertFlags);

        if (!Globals::IsNt && OutsideWin9xRange(drawBounds))
        {
            hBrush = NULL;
        }

        if (hBrush)
        {
            HDC hdc = GetSafeHdc(context, surface);

            if (hdc != NULL)
            {
                BOOL success = FALSE;

                if ((pen->PenAlignment == PenAlignmentCenter) &&
                    (pen->CompoundCount == 0))
                {
                    ConvertPenToGdi gdiPen(hdc,
                                           pen,
                                           &context->WorldToDevice,
                                           context->GetDpiX(),
                                           convertFlags,
                                           CachedBrush.GetGdiBrushInfo(),
                                           1);

                    if (gdiPen.IsValid())
                    {
                        ConvertPathToGdi gdiPath(path,
                                                 &context->WorldToDevice,
                                                 convertFlags,
                                                 drawBounds);

                        if (gdiPath.IsValid())
                        {
                            BOOL isClip = FALSE;
                            BOOL usePathClipping = FALSE;

                            SetupClipping(hdc,
                                          context,
                                          drawBounds,
                                          isClip,
                                          usePathClipping,
                                          FALSE);

                            success = gdiPath.Draw(hdc, gdiPen.GetGdiPen());

                            RestoreClipping(hdc,
                                            isClip,
                                            usePathClipping);
                        }
                    }
                }

                context->ReleaseHdc(hdc);

                if (success)
                {
                    status = Ok;
                    goto Exit;
                }
            }
        }
    }

    // Fill the widened path (device space) with the pen's brush.

    {
        GpRect newBounds;
        GpMatrix identity;
        GpMatrix savedMatrix(context->WorldToDevice);

        DpBrush *brush = const_cast<DpBrush*>(pen->Brush);
        GpMatrix savedBrushTransform(brush->Xform);

        DpPath *newPath = path->CreateWidenedPath(pen, context, FALSE);

        if (!newPath || !newPath->IsValid())
        {
            status = OutOfMemory;
            goto Exit;
        }

        // The brush transform has to include the world to device
        // transform now that it is the identity.

        GpMatrix::MultiplyMatrix(brush->Xform,
                                 savedBrushTransform,
                                 savedMatrix);

        newPath->GetBounds(&newBounds, &identity, pen,
                           context->GetDpiX(), context->GetDpiY());

        context->InverseOk = FALSE;
        context->WorldToDevice = identity;

        status = FillPath(context, surface, &newBounds, newPath, brush);

        context->InverseOk = FALSE;
        context->WorldToDevice = savedMatrix;

        brush->Xform = savedBrushTransform;

        newPath->DeletePath();
    }

Exit:
    RestoreBrush(const_cast<DpBrush*>(pen->Brush), context, surface);

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Draws an image: unrotated stretches of opaque or passthrough (JPEG,
*   PNG) images through GDI, the rest rasterized in bands.
*
\**************************************************************************/

GpStatus
DriverPrint::DrawImage(
    DpContext *          context,
    DpBitmap *           srcSurface,
    DpBitmap *           dstSurface,
    const GpRect *       drawBounds,
    const DpImageAttributes * imgAttributes,
    INT                  numPoints,
    const GpPointF *     dstPoints,
    const GpRectF *      srcRect,
    DriverDrawImageFlags flags
    )
{
    GpStatus status = GenericError;

    if (context->CompositingMode == CompositingModeSourceCopy)
    {
        IsOpaque = TRUE;
        Is01Bitmap = FALSE;
    }
    else if (srcSurface->SurfaceTransparency == TransparencySimple)
    {
        Is01Bitmap = TRUE;
        IsNearConstant = FALSE;
        IsOpaque = FALSE;
    }
    else if ((srcSurface->SurfaceTransparency == TransparencyUnknown) ||
             (srcSurface->SurfaceTransparency == TransparencyComplex) ||
             (srcSurface->SurfaceTransparency == TransparencyNearConstant))
    {
        // PostScript treats complex alpha as 0-1 alpha

        IsNearConstant = FALSE;
        IsOpaque = FALSE;
        Is01Bitmap = (DriverType == DriverPostscript);
    }
    else
    {
        // TransparencyOpaque || TransparencyNoAlpha
        IsNearConstant = FALSE;
        IsOpaque = TRUE;
        Is01Bitmap = FALSE;
    }

    IsSolid = FALSE;

    BOOL tryPassthrough = (srcSurface->CompressedData != NULL) &&
                          (srcSurface->CompressedData->buffer != NULL);

    if (IsOpaque || tryPassthrough)
    {
        // Scaled and translated, not flipped: straight GDI StretchBlt

        if (context->WorldToDevice.IsTranslateScale() &&
            (numPoints == 3) &&
            (REALABS(dstPoints[0].X - dstPoints[2].X) < REAL_EPSILON) &&
            (REALABS(dstPoints[0].Y - dstPoints[1].Y) < REAL_EPSILON) &&
            (dstPoints[1].X > dstPoints[0].X) &&
            (dstPoints[2].Y > dstPoints[0].Y))
        {
            HDC hdc = GetSafeHdc(context, dstSurface);

            if (hdc != NULL)
            {
                BOOL success = FALSE;
                POINT gdiPoints[3];

                context->WorldToDevice.Transform(dstPoints, gdiPoints, 3);

                if ((gdiPoints[1].x > gdiPoints[0].x) &&
                    (gdiPoints[2].y > gdiPoints[0].y))
                {
                    DWORD convertFlags = IsPrinting |
                         ((DriverType == DriverPostscript) ? IsPostscript : 0) |
                         ((!IsOpaque && tryPassthrough) ? IsPassthroughOnly : 0);

                    GpRect rect(GpRound(srcRect->X),
                                GpRound(srcRect->Y),
                                GpRound(srcRect->Width),
                                GpRound(srcRect->Height));

                    ConvertBitmapToGdi gdiBitmap(hdc,
                                                 srcSurface,
                                                 &rect,
                                                 convertFlags,
                                                 -1,
                                                 FALSE);

                    if (gdiBitmap.IsValid())
                    {
                        BOOL isClip;
                        BOOL usePathClipping = FALSE;

                        DriverPrint::SetupClipping(hdc, context, drawBounds,
                                                   isClip, usePathClipping, FALSE);

                        success = gdiBitmap.StretchBlt(hdc, gdiPoints, 0, SRCCOPY);

                        DriverPrint::RestoreClipping(hdc, isClip, usePathClipping);
                    }
                }

                context->ReleaseHdc(hdc);

                if (success)
                {
                    return Ok;
                }
            }
        }
    }

    // The rest only for 32bpp sources

    if (GetPixelFormatSize(srcSurface->PixelFormat) != 32)
    {
        return GenericError;
    }

    BOOL setVisibleClip;
    DWORD options = 0;

    switch (DriverType)
    {
    case DriverPCL:
        if (Is01Bitmap)
        {
            // 32bpp blended with white: only very transparent parts drop
            options = ScanCappedBounds | ScanCapped32bppOver;
        }
        else if (IsOpaque)
        {
            options = ScanCappedBounds | ScanBleedOut;
        }
        else
        {
            options = ScanCappedBounds | ScanDeviceBounds | ScanDeviceAlpha |
                      ScanBleedOut;
        }

        setVisibleClip = IsOpaque || Is01Bitmap;
        break;

    case DriverPostscript:
        if (Is01Bitmap)
        {
            options = ScanCappedBounds | ScanCapped32bppOver;
        }
        else if (IsOpaque || IsNearConstant)
        {
            options = ScanCappedBounds;
        }

        setVisibleClip = TRUE;
        break;

    default:
        return NotImplemented;
    }

    GpRectF srcRectCopy = *srcRect;
    EpScanDIB *scanPrint = (EpScanDIB*) dstSurface->Scan;

    // WrapModeClamp is drawn as TileFlipXY clipped to the image; the
    // caller's attributes are restored at the end.

    DpImageAttributes *imageAttributes = const_cast<DpImageAttributes*>(imgAttributes);
    WrapMode savedWrapMode = WrapModeTile;

    if (imageAttributes != NULL)
    {
        savedWrapMode = imageAttributes->wrapMode;

        if (savedWrapMode == WrapModeClamp)
        {
            imageAttributes->wrapMode = WrapModeTileFlipXY;
        }
    }

    REAL srcDpiX = srcSurface->DpiX;
    REAL srcDpiY = srcSurface->DpiY;
    REAL scaleFactorX = 1.0f;
    REAL scaleFactorY = 1.0f;

    INT oldScaleX = ScaleX;
    INT oldScaleY = ScaleY;

    GpMatrix xForm;
    xForm.InferAffineMatrix(dstPoints, *srcRect);
    GpMatrix::MultiplyMatrix(xForm, xForm, context->WorldToDevice);

    if ((DriverType == DriverPostscript) && (IsOpaque || IsNearConstant))
    {
        options |= ScanBleedOut | ScanDeviceZeroOut;
    }

    // Rasterize at the image's resolution: device pixels per image pixel

    GpPointF vectors[2];

    vectors[0].X = TOREAL(srcSurface->Width);
    vectors[0].Y = 0.0f;
    vectors[1].X = 0.0f;
    vectors[1].Y = TOREAL(srcSurface->Height);

    xForm.VectorTransform(vectors, 2);

    ScaleX = GpRound(REALSQRT(vectors[0].X * vectors[0].X +
                              vectors[0].Y * vectors[0].Y) /
                     TOREAL(srcSurface->Width));
    ScaleY = GpRound(REALSQRT(vectors[1].X * vectors[1].X +
                              vectors[1].Y * vectors[1].Y) /
                     TOREAL(srcSurface->Height));

    if (options & ScanDeviceZeroOut)
    {
        if (REALABS(vectors[0].Y) > REAL_EPSILON)
        {
            scaleFactorX = REALABS(vectors[0].X / vectors[0].Y);
        }

        if (REALABS(vectors[1].Y) > REAL_EPSILON)
        {
            scaleFactorY = REALABS(vectors[1].X / vectors[1].Y);
        }
    }

    if (ScaleX < 1) ScaleX = 1;
    if (ScaleY < 1) ScaleY = 1;

    // Images with a DPI below DEFAULT_RESOLUTION/4 are assumed to carry
    // wrong DPI information: keep the default capped DPI.

    if (srcDpiX < TOREAL(DEFAULT_RESOLUTION / 4))
    {
        ScaleX = oldScaleX;
    }

    if (srcDpiY < TOREAL(DEFAULT_RESOLUTION / 4))
    {
        ScaleY = oldScaleY;
    }

    if (options & ScanDeviceZeroOut)
    {
        REAL padX = (1.0f / TOREAL(ScaleX)) * scaleFactorX + 1.0f;
        REAL padY = (1.0f / TOREAL(ScaleY)) * scaleFactorY + 1.0f;

        scanPrint->SetZeroOutPad((INT)max(padX, padY));
    }

    REAL w2dDev[6];
    REAL w2dCap[6];

    context->WorldToDevice.GetMatrix(&w2dDev[0]);
    context->WorldToDevice.Scale(1.0f / TOREAL(ScaleX),
                                 1.0f / TOREAL(ScaleY), MatrixOrderAppend);
    context->WorldToDevice.GetMatrix(&w2dCap[0]);
    context->InverseOk = FALSE;

    GpMatrix xFormCap;
    xFormCap.InferAffineMatrix(dstPoints, *srcRect);
    GpMatrix::MultiplyMatrix(xFormCap, xFormCap, context->WorldToDevice);

    GpPointF corners[4];

    corners[0].X = srcRectCopy.X;
    corners[0].Y = srcRectCopy.Y;
    corners[1].X = srcRectCopy.X + srcRectCopy.Width;
    corners[1].Y = srcRectCopy.Y + srcRectCopy.Height;
    corners[2].X = srcRectCopy.X;
    corners[2].Y = srcRectCopy.Y + srcRectCopy.Height;
    corners[3].X = srcRectCopy.X + srcRectCopy.Width;
    corners[3].Y = srcRectCopy.Y;

    xFormCap.Transform(&corners[0], 4);

    GpPointF topLeft, bottomRight;

    topLeft.X = min(min(corners[0].X, corners[1].X), min(corners[2].X, corners[3].X));
    topLeft.Y = min(min(corners[0].Y, corners[1].Y), min(corners[2].Y, corners[3].Y));
    bottomRight.X = max(max(corners[0].X, corners[1].X), max(corners[2].X, corners[3].X));
    bottomRight.Y = max(max(corners[0].Y, corners[1].Y), max(corners[2].Y, corners[3].Y));

    // Same rounding as DpDriver::DrawImage

    GpRect boundsCap;

    boundsCap.X = RasterizerCeiling(topLeft.X);
    boundsCap.Y = RasterizerCeiling(topLeft.Y);
    boundsCap.Width = RasterizerCeiling(bottomRight.X) - boundsCap.X;
    boundsCap.Height = RasterizerCeiling(bottomRight.Y) - boundsCap.Y;

    GpRect boundsDev(boundsCap.X * ScaleX,
                     boundsCap.Y * ScaleY,
                     boundsCap.Width * ScaleX,
                     boundsCap.Height * ScaleY);

    if ((boundsDev.Width <= 0) || (boundsDev.Height <= 0))
    {
        // Nothing to draw. The SP1 binary leaves the world to device
        // transform scaled to the capped DPI here; so does this.

        status = Ok;
        goto Restore;
    }

    SetupPrintBanding(context, &boundsCap, &boundsDev);

    {
        // Outline of the image in world space, to clip to

        PointF clipPoints[4];

        if (savedWrapMode == WrapModeClamp)
        {
            // the source rectangle clipped to the image

            REAL left = max(srcRectCopy.X, 0.0f);
            REAL top = max(srcRectCopy.Y, 0.0f);
            REAL right = min(srcRectCopy.X + srcRectCopy.Width,
                             TOREAL(srcSurface->Width));
            REAL bottom = min(srcRectCopy.Y + srcRectCopy.Height,
                              TOREAL(srcSurface->Height));

            clipPoints[0].X = left;
            clipPoints[0].Y = top;
            clipPoints[1].X = right;
            clipPoints[1].Y = top;
            clipPoints[2].X = right;
            clipPoints[2].Y = bottom;
            clipPoints[3].X = left;
            clipPoints[3].Y = bottom;

            xFormCap.InferAffineMatrix(dstPoints, *srcRect);
            xFormCap.Transform(clipPoints, 4);
        }
        else
        {
            clipPoints[0] = dstPoints[0];
            clipPoints[1] = dstPoints[1];
            clipPoints[3] = dstPoints[2];

            clipPoints[2].X = clipPoints[3].X - clipPoints[0].X + clipPoints[1].X;
            clipPoints[2].Y = clipPoints[3].Y - clipPoints[0].Y + clipPoints[1].Y;
        }

        GpPath clipPath(&clipPoints[0],
                        RectPathTypes,
                        4,
                        FillModeWinding);

        HDC hdc = NULL;

        if (clipPath.IsValid())
        {
            hdc = GetSafeHdc(context, dstSurface);
        }

        if (hdc != NULL)
        {
            status = scanPrint->CreateBufferDIB(&BandBoundsCap,
                                                &BandBoundsDev,
                                                options,
                                                ScaleX,
                                                ScaleY);
            if (status == Ok)
            {
                BOOL isClip = FALSE;
                BOOL usePathClipping = FALSE;

                if (setVisibleClip)
                {
                    DriverPrint::SetupClipping(hdc,
                                               context,
                                               drawBounds,
                                               isClip,
                                               usePathClipping,
                                               FALSE);
                }

                for (Band = 0; Band < NumBands; Band++)
                {
                    // the band at capped DPI, without complex clipping

                    scanPrint->SetRenderMode(FALSE, &BandBoundsCap);
                    context->InverseOk = FALSE;
                    context->WorldToDevice.SetMatrix(&w2dCap[0]);
                    context->VisibleClip.DisableComplexClipping(BandBoundsCap);

                    status = DpDriver::DrawImage(context, srcSurface, dstSurface,
                                                 &boundsCap, imgAttributes, numPoints,
                                                 dstPoints, &srcRectCopy, flags);

                    context->InverseOk = FALSE;
                    context->WorldToDevice.SetMatrix(&w2dDev[0]);
                    context->VisibleClip.ReEnableComplexClipping();

                    if (status != Ok)
                        break;

                    if (options & ScanDeviceFlags)
                    {
                        // the mask at device DPI

                        context->VisibleClip.SetBandBounds(BandBoundsDev);
                        scanPrint->SetRenderMode(TRUE, &BandBoundsDev);

                        status = DpDriver::DrawImage(context, srcSurface, dstSurface,
                                                     &boundsDev, imgAttributes, numPoints,
                                                     dstPoints, &srcRectCopy, flags);

                        if (status != Ok)
                            break;
                    }

                    status = OutputBufferDIB(hdc,
                                             context,
                                             dstSurface,
                                             &BandBoundsCap,
                                             &BandBoundsDev,
                                             &clipPath);
                    if (status != Ok)
                        break;

                    BandBoundsCap.Y += BandHeightCap;
                    BandBoundsDev.Y += BandHeightDev;
                }

                if (setVisibleClip)
                {
                    DriverPrint::RestoreClipping(hdc, isClip, usePathClipping);
                }

                scanPrint->DestroyBufferDIB();
            }

            context->ReleaseHdc(hdc);
        }
        else
        {
            context->InverseOk = FALSE;
            context->WorldToDevice.SetMatrix(&w2dDev[0]);
        }

        EndPrintBanding(context);
    }

Restore:
    ScaleX = oldScaleX;
    ScaleY = oldScaleY;

    if (options & ScanDeviceZeroOut)
    {
        scanPrint->ResetZeroOutPad();
    }

    if (imageAttributes != NULL)
    {
        imageAttributes->wrapMode = savedWrapMode;
    }

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Draws glyphs: solid brushes through SolidText, the others through
*   BrushText (the glyph outlines clip on PostScript).
*
\**************************************************************************/

GpStatus
DriverPrint::DrawGlyphs(
    DrawGlyphData *drawGlyphData
    )
{
    const DpBrush *brush = drawGlyphData->brush;

    switch (brush->Type)
    {
    case BrushTypeSolidColor:
        return SolidText(drawGlyphData->context,
                         drawGlyphData->surface,
                         drawGlyphData->drawBounds,
                         brush->SolidColor,
                         drawGlyphData->faceRealization,
                         drawGlyphData->glyphPos,
                         drawGlyphData->count,
                         drawGlyphData->glyphs,
                         drawGlyphData->glyphOrigins,
                         TextRenderingHintSingleBitPerPixelGridFit,
                         drawGlyphData->rightToLeft);

    case BrushTypeHatchFill:
    case BrushTypeTextureFill:
    case BrushTypePathGradient:
    case BrushTypeLinearGradient:
        return BrushText(drawGlyphData->context,
                         drawGlyphData->surface,
                         drawGlyphData->drawBounds,
                         brush,
                         drawGlyphData->glyphPos,
                         drawGlyphData->glyphPathPos,
                         drawGlyphData->count,
                         TextRenderingHintSingleBitPerPixelGridFit);

    default:
        return GenericError;
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Solid text: GDI text where possible, else the glyph bitmaps
*   rasterized in bands at device DPI.
*
\**************************************************************************/

GpStatus
DriverPrint::SolidText(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    GpColor             color,
    const GpFaceRealization *faceRealization,
    const GpGlyphPos *  glyphPos,
    INT                 count,
    const UINT16 *      glyphs,
    const PointF *      glyphOrigins,
    GpTextRenderingHint textMode,
    BOOL                rightToLeft
    )
{
    GpStatus status = GenericError;
    GpRect clippedBounds;

    if (context->VisibleClip.GetRectVisibility(
            drawBounds->X,
            drawBounds->Y,
            drawBounds->X + drawBounds->Width,
            drawBounds->Y + drawBounds->Height,
            &clippedBounds) == DpRegion::Invisible)
    {
        return Ok;
    }

    IsSolid = TRUE;
    SolidColor = color.ToCOLORREF();

    IsOpaque = color.IsOpaque() ||
               (context->CompositingMode == CompositingModeSourceCopy);

    Is01Bitmap = FALSE;

    // Win9x PCL drivers: GDI text only on banding devices and in range

    BOOL useBitmap = FALSE;
    BOOL outOfRange = FALSE;

    if (!Globals::IsNt)
    {
        if (OutsideWin9xRange(drawBounds))
        {
            outOfRange = TRUE;
        }

        if (DriverType == DriverPCL)
        {
            useBitmap = TRUE;
        }
    }

    INT angle;      // from GetTextOutputHdc for GdiText

    HDC gdiHdc = context->GetTextOutputHdc(faceRealization,
                                           color,
                                           surface,
                                           &angle);

    GpMatrix savedmatrix;
    BOOL adjustWorldTransform = FALSE;

    if (gdiHdc)
    {
        if (useBitmap &&
            (outOfRange || !(GetDeviceCaps(gdiHdc, RASTERCAPS) & RC_BANDING)))
        {
            context->ReleaseTextOutputHdc(gdiHdc);
        }
        else
        {
            BOOL isClip;
            BOOL usePathClipping = FALSE;
            BOOL bUseClipEscapes;

            if (DriverType == DriverPostscript)
            {
                // Win9x and ME PS drivers on HP printers need GDI clipping

                if (!Globals::IsNt)
                {
                    bUseClipEscapes = UseClipEscapes;
                    UseClipEscapes = FALSE;
                }

                if ((PostscriptScalerX != 1) || (PostscriptScalerY != 1))
                {
                    adjustWorldTransform = TRUE;
                    savedmatrix = context->WorldToDevice;
                }
            }

            DriverPrint::SetupClipping(gdiHdc,
                                       context,
                                       drawBounds,
                                       isClip,
                                       usePathClipping,
                                       FALSE);

            // Win9x far east code pages: blank glyphs are left out

            UINT16 blankGlyph = 0;

            if (!Globals::IsNt &&
                ((Globals::ACP == 932) || (Globals::ACP == 936) ||
                 (Globals::ACP == 949) || (Globals::ACP == 950)))
            {
                blankGlyph = faceRealization->GetFontFace()->GetBlankGlyph();
            }

            status = DpDriver::GdiText(gdiHdc,
                                       angle,
                                       glyphs,
                                       glyphOrigins,
                                       count,
                                       rightToLeft,
                                       blankGlyph);

            DriverPrint::RestoreClipping(gdiHdc, isClip, usePathClipping);

            if ((DriverType == DriverPostscript) && !Globals::IsNt)
                UseClipEscapes = bUseClipEscapes;

            context->ReleaseTextOutputHdc(gdiHdc);

            if (status == Ok)
            {
                return Ok;
            }
        }
    }

    EpScanDIB *scanPrint = (EpScanDIB*) surface->Scan;

    // only for the band sizes
    GpRect boundsCap = clippedBounds;
    GpRect boundsDev = clippedBounds;

    INT oldScaleX = -1;
    INT oldScaleY = -1;

    if (useBitmap)
    {
        oldScaleX = ScaleX;
        oldScaleY = ScaleY;
        ScaleX = 1;
        ScaleY = 1;
    }

    if (adjustWorldTransform)
    {
        boundsDev.X = GpCeiling(TOREAL(boundsDev.X) / PostscriptScalerX);
        boundsDev.Y = GpCeiling(TOREAL(boundsDev.Y) / PostscriptScalerY);
        boundsDev.Width = GpCeiling(TOREAL(boundsDev.Width) / PostscriptScalerX);
        boundsDev.Height = GpCeiling(TOREAL(boundsDev.Height) / PostscriptScalerY);

        context->WorldToDevice.Scale(1.0f / PostscriptScalerX,
                                     1.0f / PostscriptScalerY,
                                     MatrixOrderAppend);
    }

    SetupPrintBanding(context, &boundsCap, &boundsDev);

    // the same for PCL and PostScript
    DWORD options = IsOpaque ? ScanDeviceBounds :
                               (ScanDeviceBounds | ScanDeviceAlpha);

    HDC hdc = GetSafeHdc(context, surface);

    if (hdc != NULL)
    {
        status = scanPrint->CreateBufferDIB(&BandBoundsCap,
                                            &BandBoundsDev,
                                            options,
                                            ScaleX,
                                            ScaleY);

        if (status == Ok)
        {
            for (Band = 0; Band < NumBands; Band++)
            {
                context->VisibleClip.SetBandBounds(BandBoundsDev);

                // device DPI: only the alpha mask

                scanPrint->SetRenderMode(TRUE, &BandBoundsDev);

                status = DpDriver::SolidText(context, surface, drawBounds,
                                             color, glyphPos, count,
                                             TextRenderingHintSingleBitPerPixelGridFit,
                                             rightToLeft);
                if (status != Ok)
                    break;

                // the clip is in the mask
                status = OutputBufferDIB(hdc,
                                         context,
                                         surface,
                                         &BandBoundsCap,
                                         &BandBoundsDev,
                                         NULL);
                if (status != Ok)
                    break;

                BandBoundsCap.Y += BandHeightCap;
                BandBoundsDev.Y += BandHeightDev;
            }

            scanPrint->DestroyBufferDIB();
        }

        context->ReleaseHdc(hdc);
    }

    EndPrintBanding(context);

    if (adjustWorldTransform)
    {
        context->InverseOk = FALSE;
        context->WorldToDevice = savedmatrix;
    }

    if (oldScaleX != -1)
    {
        ScaleX = oldScaleX;
        ScaleY = oldScaleY;
    }

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Text with a non-solid brush: the brush rasterized at capped DPI, the
*   glyph mask at device DPI (PCL), or the brush clipped to the glyph
*   outlines (PostScript).
*
\**************************************************************************/

GpStatus
DriverPrint::BrushText(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpBrush *     brush,
    const GpGlyphPos *  glyphPos,
    const GpGlyphPos *  glyphPathPos,
    INT                 count,
    GpTextRenderingHint textMode
    )
{
    INT oldScaleX = ScaleX;
    INT oldScaleY = ScaleY;
    GpRect clippedBounds;

    if ((context->VisibleClip.GetRectVisibility(
            drawBounds->X,
            drawBounds->Y,
            drawBounds->X + drawBounds->Width,
            drawBounds->Y + drawBounds->Height,
            &clippedBounds) == DpRegion::Invisible) ||
        SetupBrush(const_cast<DpBrush*>(brush), context, surface))
    {
        return Ok;
    }

    Is01Bitmap = FALSE;

    GpStatus status = GenericError;

    BOOL setVisibleClip;
    DWORD options;

    switch (DriverType)
    {
    case DriverPCL:
        // the mask (XOR-AND-XOR) always: ScanDeviceAlpha
        setVisibleClip = FALSE;
        options = ScanCappedBounds | ScanDeviceBounds | ScanDeviceAlpha;
        IsOpaque = FALSE;
        break;

    case DriverPostscript:
        setVisibleClip = TRUE;
        options = ScanCappedBounds | ScanDeviceZeroOut;

        if (!IsOpaque)
        {
            IsOpaque = TRUE;
        }
        break;

    default:
        status = NotImplemented;
        goto Exit;
    }

    {
        EpScanDIB *scanPrint = (EpScanDIB*) surface->Scan;
        REAL w2dDev[6];
        REAL w2dCap[6];

        GpRect roundedBounds;

        if ((ScaleX == 1) && (ScaleY == 1))
        {
            roundedBounds = clippedBounds;
        }
        else
        {
            roundedBounds.X = (clippedBounds.X / ScaleX) * ScaleX;
            roundedBounds.Y = (clippedBounds.Y / ScaleY) * ScaleY;

            roundedBounds.Width = clippedBounds.Width + (clippedBounds.X % ScaleX);
            roundedBounds.Height = clippedBounds.Height + (clippedBounds.Y % ScaleY);

            roundedBounds.Width += (ScaleX - (roundedBounds.Width % ScaleX));
            roundedBounds.Height += (ScaleY - (roundedBounds.Height % ScaleY));
        }

        GpRect boundsCap(roundedBounds.X / ScaleX,
                         roundedBounds.Y / ScaleY,
                         roundedBounds.Width / ScaleX,
                         roundedBounds.Height / ScaleY);

        if ((boundsCap.Width == 0) || (boundsCap.Height == 0))
        {
            oldScaleX = ScaleX;
            oldScaleY = ScaleY;

            ScaleX = 1;
            ScaleY = 1;

            boundsCap = roundedBounds;
        }

        GpRect& boundsDev = roundedBounds;

        // The world space rectangle that covers the bounds

        GpPointF dstPts[4];

        dstPts[0].X = TOREAL(roundedBounds.X);
        dstPts[0].Y = TOREAL(roundedBounds.Y);
        dstPts[1].X = TOREAL(roundedBounds.X + roundedBounds.Width);
        dstPts[1].Y = TOREAL(roundedBounds.Y);
        dstPts[2].X = TOREAL(roundedBounds.X);
        dstPts[2].Y = TOREAL(roundedBounds.Y + roundedBounds.Height);
        dstPts[3].X = TOREAL(roundedBounds.X + roundedBounds.Width);
        dstPts[3].Y = TOREAL(roundedBounds.Y + roundedBounds.Height);

        GpMatrix matrix;
        context->GetDeviceToWorld(&matrix);
        matrix.Transform(&dstPts[0], 4);

        GpRectF rectCap;

        rectCap.X = min(min(dstPts[0].X, dstPts[1].X),
                        min(dstPts[2].X, dstPts[3].X));
        rectCap.Y = min(min(dstPts[0].Y, dstPts[1].Y),
                        min(dstPts[2].Y, dstPts[3].Y));
        rectCap.Width = max(max(dstPts[0].X, dstPts[1].X),
                            max(dstPts[2].X, dstPts[3].X)) - rectCap.X;
        rectCap.Height = max(max(dstPts[0].Y, dstPts[1].Y),
                             max(dstPts[2].Y, dstPts[3].Y)) - rectCap.Y;

        SetupPrintBanding(context, &boundsCap, &boundsDev);

        context->WorldToDevice.GetMatrix(&w2dDev[0]);
        context->WorldToDevice.Scale(1.0f / TOREAL(ScaleX),
                                     1.0f / TOREAL(ScaleY),
                                     MatrixOrderAppend);
        context->WorldToDevice.GetMatrix(&w2dCap[0]);
        context->InverseOk = FALSE;

        HDC hdc = GetSafeHdc(context, surface);

        if (hdc != NULL)
        {
            status = scanPrint->CreateBufferDIB(&BandBoundsCap,
                                                &BandBoundsDev,
                                                options,
                                                ScaleX,
                                                ScaleY);

            GlyphClipping = FALSE;

            if (status == Ok)
            {
                BOOL isClip = FALSE;
                BOOL usePathClipping = FALSE;

                if (setVisibleClip)
                {
                    DriverPrint::SetupClipping(hdc, context, drawBounds,
                                               isClip, usePathClipping, FALSE);
                }

                if (DriverType == DriverPostscript)
                {
                    DriverPrint::SetupGlyphPathClipping(hdc,
                                                        context,
                                                        glyphPathPos,
                                                        count);
                }

                for (Band = 0; Band < NumBands; Band++)
                {
                    // the brush over the band, without complex clipping

                    scanPrint->SetRenderMode(FALSE, &BandBoundsCap);
                    context->InverseOk = FALSE;
                    context->WorldToDevice.SetMatrix(&w2dCap[0]);
                    context->VisibleClip.DisableComplexClipping(BandBoundsCap);

                    status = DpDriver::FillRects(context,
                                                 surface,
                                                 &boundsCap,
                                                 1,
                                                 &rectCap,
                                                 brush);

                    context->InverseOk = FALSE;
                    context->WorldToDevice.SetMatrix(&w2dDev[0]);
                    context->VisibleClip.ReEnableComplexClipping();

                    if (status != Ok)
                        break;

                    context->VisibleClip.SetBandBounds(BandBoundsDev);

                    // the glyphs at device DPI

                    scanPrint->SetRenderMode(TRUE, &BandBoundsDev);

                    status = DpDriver::BrushText(context, surface, drawBounds,
                                                 brush, glyphPos, count,
                                                 TextRenderingHintSingleBitPerPixelGridFit);

                    if (status == Ok)
                    {
                        status = OutputBufferDIB(hdc,
                                                 context,
                                                 surface,
                                                 &BandBoundsCap,
                                                 &BandBoundsDev,
                                                 NULL);

                        if (status != Ok)
                            break;
                    }

                    BandBoundsCap.Y += BandHeightCap;
                    BandBoundsDev.Y += BandHeightDev;
                }

                // the glyph outline clip

                if ((DriverType == DriverPostscript) && GlyphClipping)
                {
                    DriverPrint::RestoreEscapeClipping(hdc);
                }

                if (setVisibleClip)
                {
                    DriverPrint::RestoreClipping(hdc, isClip, usePathClipping);
                }

                scanPrint->DestroyBufferDIB();
            }

            context->ReleaseHdc(hdc);
        }
        else
        {
            context->InverseOk = FALSE;
            context->WorldToDevice.SetMatrix(&w2dDev[0]);
        }

        EndPrintBanding(context);
    }

Exit:
    ScaleX = oldScaleX;
    ScaleY = oldScaleY;

    RestoreBrush(const_cast<DpBrush*>(brush), context, surface);

    return status;
}
