/**************************************************************************\
*
* Written for PiXPSP1 (Windows XP SP1 on the Raspberry Pi). This file is not in
* the Windows source trees the port is built over; it was written for the port
* from the behaviour of the x86 gdiplus.dll of Windows XP SP1.
*
* SPDX-License-Identifier: MIT (LICENSE at the top of the repository)
*
* Module Name:
*
*   converttogdi.cpp
*
* Abstract:
*
*   The ConvertXxxToGdi helpers (rectangles, paths, pens, regions and
*   bitmaps as GDI calls) and the cached GDI brushes of the drivers.
*
*   Reconstructed from the x86 XP SP1 gdiplus.dll (the file is missing
*   from the XP and 2003 trees).
*
\**************************************************************************/

#include "precomp.hpp"

// Dither matrices of the alpha patterns and of the bitmap alpha masks
// (data of the SP1 binary)

static const BYTE AlphaDither8x8[64] =
{
    0x0d, 0x8d, 0x2d, 0xad, 0x01, 0x81, 0x21, 0xa1,
    0xfd, 0x7d, 0xdd, 0x5d, 0xf1, 0x71, 0xd1, 0x51,
    0x3d, 0xbd, 0x1d, 0x9d, 0x31, 0xb1, 0x11, 0x91,
    0xcd, 0x4d, 0xed, 0x6d, 0xc1, 0x41, 0xe1, 0x61,
    0x05, 0x85, 0x25, 0xa5, 0x09, 0x89, 0x29, 0xa9,
    0xf5, 0x75, 0xd5, 0x55, 0xf9, 0x79, 0xd9, 0x59,
    0x35, 0xb5, 0x15, 0x95, 0x39, 0xb9, 0x19, 0x99,
    0xc5, 0x45, 0xe5, 0x65, 0xc9, 0x49, 0xe9, 0x69,
};

static const BYTE AlphaDither16x16[256] =
{
    0x01, 0xeb, 0x3b, 0xdb, 0x0f, 0xe7, 0x37, 0xd7, 0x02, 0xe8, 0x38, 0xd8, 0x0c, 0xe4, 0x34, 0xd4,
    0x81, 0x41, 0xbb, 0x7b, 0x8f, 0x4f, 0xb7, 0x77, 0x82, 0x42, 0xb8, 0x78, 0x8c, 0x4c, 0xb4, 0x74,
    0x21, 0xc1, 0x11, 0xfb, 0x2f, 0xcf, 0x1f, 0xf7, 0x22, 0xc2, 0x12, 0xf8, 0x2c, 0xcc, 0x1c, 0xf4,
    0xa1, 0x61, 0x91, 0x51, 0xaf, 0x6f, 0x9f, 0x5f, 0xa2, 0x62, 0x92, 0x52, 0xac, 0x6c, 0x9c, 0x5c,
    0x09, 0xe1, 0x31, 0xd1, 0x05, 0xef, 0x3f, 0xdf, 0x0a, 0xe2, 0x32, 0xd2, 0x06, 0xec, 0x3c, 0xdc,
    0x89, 0x49, 0xb1, 0x71, 0x85, 0x45, 0xbf, 0x7f, 0x8a, 0x4a, 0xb2, 0x72, 0x86, 0x46, 0xbc, 0x7c,
    0x29, 0xc9, 0x19, 0xf1, 0x25, 0xc5, 0x15, 0xfe, 0x2a, 0xca, 0x1a, 0xf2, 0x26, 0xc6, 0x16, 0xfc,
    0xa9, 0x69, 0x99, 0x59, 0xa5, 0x65, 0x95, 0x55, 0xaa, 0x6a, 0x9a, 0x5a, 0xa6, 0x66, 0x96, 0x56,
    0x03, 0xe9, 0x39, 0xd9, 0x0d, 0xe5, 0x35, 0xd5, 0x00, 0xea, 0x3a, 0xda, 0x0e, 0xe6, 0x36, 0xd6,
    0x83, 0x43, 0xb9, 0x79, 0x8d, 0x4d, 0xb5, 0x75, 0x80, 0x40, 0xba, 0x7a, 0x8e, 0x4e, 0xb6, 0x76,
    0x23, 0xc3, 0x13, 0xf9, 0x2d, 0xcd, 0x1d, 0xf5, 0x20, 0xc0, 0x10, 0xfa, 0x2e, 0xce, 0x1e, 0xf6,
    0xa3, 0x63, 0x93, 0x53, 0xad, 0x6d, 0x9d, 0x5d, 0xa0, 0x60, 0x90, 0x50, 0xae, 0x6e, 0x9e, 0x5e,
    0x0b, 0xe3, 0x33, 0xd3, 0x07, 0xed, 0x3d, 0xdd, 0x08, 0xe0, 0x30, 0xd0, 0x04, 0xee, 0x3e, 0xde,
    0x8b, 0x4b, 0xb3, 0x73, 0x87, 0x47, 0xbd, 0x7d, 0x88, 0x48, 0xb0, 0x70, 0x84, 0x44, 0xbe, 0x7e,
    0x2b, 0xcb, 0x1b, 0xf3, 0x27, 0xc7, 0x17, 0xfd, 0x28, 0xc8, 0x18, 0xf0, 0x24, 0xc4, 0x14, 0xfe,
    0xab, 0x6b, 0x9b, 0x5b, 0xa7, 0x67, 0x97, 0x57, 0xa8, 0x68, 0x98, 0x58, 0xa4, 0x64, 0x94, 0x54,
};

// The halftone cell (render\httables.cpp)
extern const BYTE HT_SuperCell_GreenMono[];

// Counter of the alpha patterns: a new pattern origin each time
static UINT AlphaPatternCount = 0;

/**************************************************************************\
*
* Function Description:
*
*   Coordinate scaling: for drawing bounds within +-2K, 4K, 8K, 16K device
*   pixels the coordinates are scaled 16, 8, 4 or 2 times and drawn with
*   a GDI world transform of 1/scale (subpixel precision on NT).
*
\**************************************************************************/

static INT
GetGdiScale(
    const GpRect *bounds
    )
{
    INT x = bounds->X;
    INT y = bounds->Y;
    INT right = bounds->X + bounds->Width;
    INT bottom = bounds->Y + bounds->Height;

    if ((x > -0x800) && (y > -0x800) && (right < 0x800) && (bottom < 0x800))
        return 16;

    if ((x > -0x1000) && (y > -0x1000) && (right < 0x1000) && (bottom < 0x1000))
        return 8;

    if ((x > -0x2000) && (y > -0x2000) && (right < 0x2000) && (bottom < 0x2000))
        return 4;

    if ((x > -0x4000) && (y > -0x4000) && (right < 0x4000) && (bottom < 0x4000))
        return 2;

    return 1;
}

static INT
SetGdiScale(
    INT scale,
    HDC hdc
    )
{
    INT oldMode = GM_ADVANCED;

    if (scale > 1)
    {
        oldMode = GetGraphicsMode(hdc);

        if (oldMode != GM_ADVANCED)
        {
            SetGraphicsMode(hdc, GM_ADVANCED);
        }

        XFORM xform;

        xform.eM11 = 1.0f / TOREAL(scale);
        xform.eM12 = 0.0f;
        xform.eM21 = 0.0f;
        xform.eM22 = xform.eM11;
        xform.eDx = 0.0f;
        xform.eDy = 0.0f;

        ModifyWorldTransform(hdc, &xform, MWT_LEFTMULTIPLY);
    }

    return oldMode;
}

static VOID
RestoreGdiScale(
    INT scale,
    INT oldMode,
    HDC hdc
    )
{
    if (scale > 1)
    {
        XFORM xform;

        xform.eM11 = TOREAL(scale);
        xform.eM12 = 0.0f;
        xform.eM21 = 0.0f;
        xform.eM22 = xform.eM11;
        xform.eDx = 0.0f;
        xform.eDy = 0.0f;

        ModifyWorldTransform(hdc, &xform, MWT_LEFTMULTIPLY);

        if (oldMode != GM_ADVANCED)
        {
            SetGraphicsMode(hdc, oldMode);
        }
    }
}

/**************************************************************************\
*
* ConvertRectFToGdi
*
\**************************************************************************/

ConvertRectFToGdi::ConvertRectFToGdi(
    const GpRectF * rects,
    INT             numRects,
    const GpMatrix *matrix,
    const GpRect *  drawBounds
    )
{
    Tag = ObjectTagInvalid;
    Scaled = FALSE;
    Scale = 1;
    NumRects = 0;

    if (numRects > 8)
    {
        Rects = (RECT*) GpMalloc(numRects * sizeof(RECT));

        if (Rects == NULL)
            return;
    }
    else
    {
        Rects = RectBuffer;
    }

    GpMatrix transform(*matrix);

    if (Globals::IsNt && (drawBounds != NULL))
    {
        Scale = GetGdiScale(drawBounds);

        if (Scale != 1)
        {
            Scaled = TRUE;
            transform.Scale(TOREAL(Scale), TOREAL(Scale), MatrixOrderAppend);
        }
    }

    INT left = 0, top = 0, right = 0, bottom = 0;
    RECT *rect = Rects;
    GpRectF bounds(0.0f, 0.0f, 0.0f, 0.0f);

    for (INT i = 0; i < numRects; i++, rects++)
    {
        if ((rects->Width > 0.0f) && (rects->Height > 0.0f))
        {
            TransformBounds(&transform,
                            rects->X,
                            rects->Y,
                            rects->X + rects->Width,
                            rects->Y + rects->Height,
                            &bounds);

            rect->left = RasterizerCeiling(bounds.X);
            rect->top = RasterizerCeiling(bounds.Y);
            rect->right = RasterizerCeiling(bounds.X + bounds.Width);
            rect->bottom = RasterizerCeiling(bounds.Y + bounds.Height);

            // The SP1 binary starts the union at rectangle 0 even when it
            // is empty; this starts it at the first non-empty one.

            if (NumRects == 0)
            {
                left = rect->left;
                top = rect->top;
                right = rect->right;
                bottom = rect->bottom;
            }
            else
            {
                if (rect->left < left)     left = rect->left;
                if (rect->top < top)       top = rect->top;
                if (rect->right > right)   right = rect->right;
                if (rect->bottom > bottom) bottom = rect->bottom;
            }

            rect++;
            NumRects++;
        }
    }

    if (Scaled)
    {
        Bounds.X = left / Scale;
        Bounds.Y = top / Scale;
        Bounds.Width = (right + Scale - left - 1) / Scale;
        Bounds.Height = (bottom + Scale - top - 1) / Scale;
    }
    else
    {
        Bounds.X = left;
        Bounds.Y = top;
        Bounds.Width = right - left;
        Bounds.Height = bottom - top;
    }

    Tag = ObjectTagConvertToGdi;
}

ConvertRectFToGdi::~ConvertRectFToGdi()
{
    if (Rects != RectBuffer)
    {
        GpFree(Rects);
    }

    Tag = ObjectTagInvalid;
}

BOOL
ConvertRectFToGdi::Fill(
    HDC     hdc,
    HBRUSH  hbr,
    DWORD   rop
    )
{
    INT oldMode = SetGdiScale(Scale, hdc);
    BOOL success = TRUE;

    HGDIOBJ oldBrush = SelectObject(hdc, hbr);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));

    RECT *rect = Rects;

    for (INT i = 0; i < NumRects; i++, rect++)
    {
        if (!success ||
            !PatBlt(hdc,
                    rect->left,
                    rect->top,
                    rect->right - rect->left,
                    rect->bottom - rect->top,
                    rop))
        {
            success = FALSE;
        }
    }

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);

    RestoreGdiScale(Scale, oldMode, hdc);

    return success;
}

BOOL
ConvertRectFToGdi::XorFill(
    HDC     hdc,
    HBRUSH  hbr,
    HBRUSH  hbrMask
    )
{
    BOOL success = FALSE;
    HGDIOBJ oldBrush = SelectObject(hdc, hbr);

    if (PatBlt(hdc, Bounds.X, Bounds.Y, Bounds.Width, Bounds.Height, PATINVERT) &&
        Fill(hdc, hbrMask, 0xa000c9 /* DPa */) &&
        PatBlt(hdc, Bounds.X, Bounds.Y, Bounds.Width, Bounds.Height, PATINVERT))
    {
        success = TRUE;
    }

    SelectObject(hdc, oldBrush);

    return success;
}

/**************************************************************************\
*
* ConvertPathToGdi
*
*   Type: flags & (IsPrinting | IsPostscript | AllowPolyPolygon), and
*   CPATH_POLYGONS (no beziers: Points/PolyCounts per subpath),
*   CPATH_BEZIERS (one subpath of beziers: PolyBezier), CPATH_CLOSED and
*   CPATH_OPEN (closed / open figures). Other paths keep their point
*   types in PolyCounts.
*
\**************************************************************************/

#define CPATH_POLYGONS  0x0001
#define CPATH_BEZIERS   0x0010
#define CPATH_CLOSED    0x0020
#define CPATH_OPEN      0x0040

ConvertPathToGdi::ConvertPathToGdi(
    const DpPath *  path,
    const GpMatrix *matrix,
    DWORD           flags,
    const GpRect *  drawBounds
    )
{
    Tag = ObjectTagInvalid;
    Points = NULL;
    PolyCounts = NULL;
    Count = 0;
    NumPolys = 0;
    Type = 0;
    Scaled = FALSE;
    Scale = 1;

    Scaled = (Globals::IsNt && (flags & AllowScaling) && (drawBounds != NULL));

    if (Scaled)
    {
        Scale = GetGdiScale(drawBounds);

        if (Scale == 1)
        {
            Scaled = FALSE;
        }
    }

    // the bounds come from the points when scaling is allowed
    if (flags & AllowScaling)
    {
        drawBounds = NULL;
    }

    Type = flags & (IsPrinting | IsPostscript | AllowPolyPolygon);
    FillMode = (path->GetFillMode() == FillModeWinding) ? WINDING : ALTERNATE;

    BOOL hasBezier = path->HasCurve();
    GpMatrix identity;
    INT count = path->GetPointCount();

    if (count == 0)
    {
        Tag = ObjectTagConvertToGdi;
        Bounds.X = Bounds.Y = Bounds.Width = Bounds.Height = 0;
        return;
    }

    // Win9x PostScript drivers take one polygon only
    if (!Globals::IsNt &&
        ((flags & (AllowPolyPolygon | ForFill | IsPostscript | IsPrinting)) ==
         (ForFill | IsPostscript | IsPrinting)) &&
        (path->GetSubpathCount() > 1))
    {
        Tag = ObjectTagInvalid;
        return;
    }

    DynByteArray flattenTypes;
    DynPointFArray flattenPoints;

    const GpPointF *points = path->GetPathPoints();
    const BYTE *types = path->GetPathTypes();

    // Win9x printer drivers get no beziers (except cosmetic pens)
    if (!Globals::IsNt && (flags & IsPrinting) && !(flags & IsCosmeticPen) && hasBezier)
    {
        path->Flatten(&flattenTypes, &flattenPoints, matrix, 0.25f);

        count = flattenPoints.GetCount();
        hasBezier = FALSE;
        matrix = &identity;
        points = flattenPoints.GetDataBuffer();
        types = flattenTypes.GetDataBuffer();
    }

    INT subpaths = path->GetSubpathCount();
    INT total = subpaths + count;

    if ((types[0] & PathPointTypePathTypeMask) != PathPointTypeStart)
    {
        goto Fail;
    }

    if (total > CONVERTPATH_BUFFER)
    {
        Points = (POINT*) GpMalloc(total * (sizeof(POINT) + sizeof(INT)));

        if (Points == NULL)
            goto Fail;
    }
    else
    {
        Points = (POINT*) Buffer;
    }

    PolyCounts = (INT*)(Points + total);

    if (hasBezier)
    {
        TransformPoints(matrix, points, count, drawBounds);

        Count = count;

        if (subpaths == 1)
        {
            INT i;

            for (i = 1; i < count; i++)
            {
                if ((types[i] & PathPointTypePathTypeMask) != PathPointTypeBezier)
                    break;
            }

            if ((i >= count) &&
                ((flags & ForFill) ||
                 !(types[count-1] & PathPointTypeCloseSubpath) ||
                 ((Points[0].x == Points[count-1].x) &&
                  (Points[0].y == Points[count-1].y))))
            {
                Type |= CPATH_BEZIERS;
                goto Done;
            }
        }

        // the point types, drawn as GDI path calls
        GpMemcpy(PolyCounts, types, count);
    }
    else
    {
        Type |= CPATH_POLYGONS;

        if (subpaths == 1)
        {
            TransformPoints(matrix, points, count, drawBounds);

            Count = count;
            NumPolys = 1;

            if ((flags & ForFill) || (types[count-1] & PathPointTypeCloseSubpath))
            {
                if (!Globals::IsNt &&
                    ((flags & (ForFill | IsPostscript | IsPrinting)) ==
                     (IsPostscript | IsPrinting)))
                {
                    Tag = ObjectTagInvalid;
                    return;
                }

                Type |= CPATH_CLOSED;
            }

            PolyCounts[0] = count;
        }
        else
        {
            // The subpaths copied (as GpPointF, transformed in place
            // below), closed figures closed, lone start points dropped

            GpPointF *dst = (GpPointF*) Points;
            const GpPointF *src = points;
            INT out = 0;
            INT start = 0;
            INT poly = 0;
            BYTE lastType = 0x6c;       // not a start, not closed

            for (INT i = 0; i < count; i++)
            {
                if ((types[i] & PathPointTypePathTypeMask) == PathPointTypeStart)
                {
                    if ((lastType & PathPointTypePathTypeMask) == PathPointTypeStart)
                    {
                        // a start point alone
                        out--;
                        dst--;
                    }
                    else
                    {
                        if (poly > 0)
                        {
                            if (!(flags & ForFill) &&
                                !(lastType & PathPointTypeCloseSubpath))
                            {
                                Type |= CPATH_OPEN;
                            }
                            else
                            {
                                if (!Globals::IsNt &&
                                    ((flags & (ForFill | IsPostscript | IsPrinting)) ==
                                     (IsPostscript | IsPrinting)))
                                {
                                    Tag = ObjectTagInvalid;
                                    return;
                                }

                                Type |= CPATH_CLOSED;

                                GpPointF *first = (GpPointF*)Points + start;

                                if ((dst[-1].X != first->X) || (dst[-1].Y != first->Y))
                                {
                                    *dst++ = *first;
                                    out++;
                                }
                            }

                            PolyCounts[poly-1] = out - start;
                        }

                        poly++;
                    }

                    start = out;
                }

                *dst++ = *src++;
                out++;
                lastType = types[i];
            }

            BYTE last = types[count-1];

            if ((last & PathPointTypePathTypeMask) == PathPointTypeStart)
            {
                poly--;
                out--;
            }
            else if ((flags & ForFill) || (last & PathPointTypeCloseSubpath))
            {
                GpPointF *first = (GpPointF*)Points + start;
                GpPointF *end = (GpPointF*)Points + out - 1;

                if ((end->X == first->X) && (end->Y == first->Y))
                {
                    // as SP1: an already closed last figure counts as open
                    Type |= CPATH_OPEN;
                }
                else
                {
                    if (!Globals::IsNt &&
                        ((flags & (ForFill | IsPostscript | IsPrinting)) ==
                         (IsPostscript | IsPrinting)))
                    {
                        Tag = ObjectTagInvalid;
                        return;
                    }

                    Type |= CPATH_CLOSED;

                    *(end + 1) = *first;
                    out++;
                }
            }

            PolyCounts[poly-1] = out - start;
            NumPolys = poly;
            Count = out;

            TransformPoints(matrix, (GpPointF*)Points, out, drawBounds);
        }
    }

Done:
    Tag = ObjectTagConvertToGdi;
    return;

Fail:
    Bounds.X = Bounds.Y = Bounds.Width = Bounds.Height = 0;
}

ConvertPathToGdi::~ConvertPathToGdi()
{
    if ((Points != NULL) && (Points != (POINT*)Buffer))
    {
        GpFree(Points);
    }

    Tag = ObjectTagInvalid;
}

VOID
ConvertPathToGdi::TransformPoints(
    const GpMatrix *matrix,
    const GpPointF *points,
    INT             count,
    const GpRect *  drawBounds
    )
{
    if (Scaled)
    {
        GpMatrix scaled(*matrix);

        scaled.Scale(TOREAL(Scale), TOREAL(Scale), MatrixOrderAppend);
        scaled.Transform(points, Points, count);
    }
    else
    {
        matrix->Transform(points, Points, count);
    }

    if (drawBounds != NULL)
    {
        Bounds = *drawBounds;
    }
    else
    {
        ComputeBounds(Points, count);
    }
}

VOID
ConvertPathToGdi::ComputeBounds(
    const POINT *points,
    INT          count
    )
{
    INT left = points[0].x;
    INT top = points[0].y;
    INT right = left;
    INT bottom = top;

    for (INT i = 1; i < count; i++)
    {
        if (points[i].x < left)   left = points[i].x;
        if (points[i].x > right)  right = points[i].x;
        if (points[i].y < top)    top = points[i].y;
        if (points[i].y > bottom) bottom = points[i].y;
    }

    if (Scaled)
    {
        Bounds.X = left / Scale;
        Bounds.Y = top / Scale;
        Bounds.Width = (right + 2 * Scale - left - 1) / Scale;
        Bounds.Height = (bottom + 2 * Scale - top - 1) / Scale;
    }
    else
    {
        Bounds.X = left;
        Bounds.Y = top;
        Bounds.Width = right - left + 1;
        Bounds.Height = bottom - top + 1;
    }
}

// The points with their types as GDI path calls (in a path bracket)

BOOL
ConvertPathToGdi::DrawPathTypes(
    HDC hdc
    )
{
    const BYTE *types = (const BYTE *)PolyCounts;
    INT last = Count - 1;
    BOOL success = TRUE;
    INT i = 0;

    while (i <= last)
    {
        INT type = types[i] & PathPointTypePathTypeMask;

        if (type == PathPointTypeStart)
        {
            if ((i > 0) && (types[i-1] & PathPointTypeCloseSubpath))
            {
                if (!success || !CloseFigure(hdc))
                    success = FALSE;
            }

            success = success && MoveToEx(hdc, Points[i].x, Points[i].y, NULL);

            i++;
        }
        else
        {
            INT start = i;

            do
            {
                i++;
            } while ((i <= last) &&
                     ((types[i] & PathPointTypePathTypeMask) == type));

            if (type == PathPointTypeBezier)
            {
                success = success && PolyBezierTo(hdc, &Points[start], i - start);
            }
            else if (i - start == 1)
            {
                success = success && LineTo(hdc, Points[start].x, Points[start].y);
            }
            else
            {
                success = success && PolylineTo(hdc, &Points[start], i - start);
            }
        }
    }

    if (types[last] & PathPointTypeCloseSubpath)
    {
        success = success && CloseFigure(hdc);
    }

    return success;
}

BOOL
ConvertPathToGdi::Draw(
    HDC     hdc,
    HPEN    hpen
    )
{
    BOOL success = TRUE;

    if (Count <= 0)
        return success;

    INT oldMode = SetGdiScale(Scale, hdc);
    HGDIOBJ oldPen;
    HGDIOBJ oldBrush;

    {
        FPUStateSandbox fpsb;

        oldPen = SelectObject(hdc, hpen);
        oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    }

    if (Type & CPATH_POLYGONS)
    {
        FPUStateSandbox fpsb;

        if (NumPolys == 1)
        {
            success = (Type & CPATH_CLOSED) ? Polygon(hdc, Points, Count) :
                                              Polyline(hdc, Points, Count);
        }
        else if (Type & CPATH_CLOSED)
        {
            if (Type & CPATH_OPEN)
            {
                // Closed and open figures. The SP1 binary decides with the
                // first point of the path and the n-th: so does this.

                const POINT *p = Points;
                const INT *counts = PolyCounts;

                for (INT i = 0; i < NumPolys; i++)
                {
                    INT n = *counts++;

                    if ((Points[0].x == Points[n-1].x) &&
                        (Points[0].y == Points[n-1].y))
                    {
                        success = success && Polygon(hdc, p, n);
                    }
                    else
                    {
                        success = success && Polyline(hdc, p, n);
                    }

                    p += n;
                }
            }
            else if (!Globals::IsNt)
            {
                const POINT *p = Points;
                const INT *counts = PolyCounts;

                for (INT i = 0; i < NumPolys; i++)
                {
                    INT n = *counts++;

                    success = success && Polygon(hdc, p, n);

                    p += n;
                }
            }
            else
            {
                success = PolyPolygon(hdc, Points, PolyCounts, NumPolys);
            }
        }
        else
        {
            success = PolyPolyline(hdc, Points, (const DWORD*)PolyCounts, NumPolys);
        }
    }
    else if (Type & CPATH_BEZIERS)
    {
        FPUStateSandbox fpsb;

        success = PolyBezier(hdc, Points, Count);
    }
    else
    {
        success = BeginPath(hdc) &&
                  DrawPathTypes(hdc) &&
                  EndPath(hdc) &&
                  StrokePath(hdc);
    }

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);

    RestoreGdiScale(Scale, oldMode, hdc);

    return success ? TRUE : FALSE;
}

BOOL
ConvertPathToGdi::Fill(
    HDC     hdc,
    HBRUSH  hbr
    )
{
    BOOL success = TRUE;

    if (Count <= 0)
        return success;

    INT oldMode = SetGdiScale(Scale, hdc);
    HGDIOBJ oldBrush;
    INT oldFillMode;

    {
        FPUStateSandbox fpsb;

        oldBrush = SelectObject(hdc, hbr);
        oldFillMode = SetPolyFillMode(hdc, FillMode);
    }

    if (Type & CPATH_POLYGONS)
    {
        HGDIOBJ oldPen;

        {
            FPUStateSandbox fpsb;

            oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
        }

        if (NumPolys == 1)
        {
            FPUStateSandbox fpsb;

            success = Polygon(hdc, Points, Count);
        }
        else if (!Globals::IsNt &&
                 ((Type & (IsPostscript | IsPrinting)) == (IsPostscript | IsPrinting)))
        {
            if (!(Type & AllowPolyPolygon) && !(Type & IsPostscript))
            {
                success = FALSE;
            }
            else
            {
                // one polygon at a time
                const POINT *p = Points;
                const INT *counts = PolyCounts;

                for (INT i = 0; i < NumPolys; i++)
                {
                    FPUStateSandbox fpsb;

                    INT n = *counts++;

                    success = success && Polygon(hdc, p, n);

                    p += n;
                }
            }
        }
        else
        {
            FPUStateSandbox fpsb;

            success = PolyPolygon(hdc, Points, PolyCounts, NumPolys);
        }

        SelectObject(hdc, oldPen);
    }
    else
    {
        BOOL begun = BeginPath(hdc);

        if (Type & CPATH_BEZIERS)
        {
            success = begun &&
                      PolyBezier(hdc, Points, Count) &&
                      EndPath(hdc) &&
                      FillPath(hdc);
        }
        else
        {
            success = begun &&
                      DrawPathTypes(hdc) &&
                      EndPath(hdc) &&
                      FillPath(hdc);
        }
    }

    SetPolyFillMode(hdc, oldFillMode);
    SelectObject(hdc, oldBrush);

    RestoreGdiScale(Scale, oldMode, hdc);

    return success ? TRUE : FALSE;
}

BOOL
ConvertPathToGdi::DrawAndFill(
    HDC     hdc,
    HBRUSH  hbr,
    HPEN    hpen
    )
{
    BOOL success = TRUE;

    if (Count <= 0)
        return success;

    INT oldMode = SetGdiScale(Scale, hdc);
    HGDIOBJ oldPen;
    HGDIOBJ oldBrush;
    INT oldFillMode;

    {
        FPUStateSandbox fpsb;

        oldPen = SelectObject(hdc, hpen);
        oldBrush = SelectObject(hdc, hbr);
        oldFillMode = SetPolyFillMode(hdc, FillMode);
    }

    if (Type & CPATH_POLYGONS)
    {
        FPUStateSandbox fpsb;

        if (NumPolys == 1)
            success = Polygon(hdc, Points, Count);
        else
            success = PolyPolygon(hdc, Points, PolyCounts, NumPolys);
    }
    else
    {
        FPUStateSandbox fpsb;

        BOOL begun = BeginPath(hdc);

        if (Type & CPATH_BEZIERS)
        {
            success = begun &&
                      PolyBezier(hdc, Points, Count) &&
                      EndPath(hdc) &&
                      StrokeAndFillPath(hdc);
        }
        else
        {
            success = begun &&
                      DrawPathTypes(hdc) &&
                      EndPath(hdc) &&
                      StrokeAndFillPath(hdc);
        }
    }

    {
        FPUStateSandbox fpsb;

        SetPolyFillMode(hdc, oldFillMode);
        SelectObject(hdc, oldBrush);
        SelectObject(hdc, oldPen);
    }

    RestoreGdiScale(Scale, oldMode, hdc);

    return success ? TRUE : FALSE;
}

BOOL
ConvertPathToGdi::XorFill(
    HDC     hdc,
    HBRUSH  hbr,
    HBRUSH  hbrMask
    )
{
    HGDIOBJ oldBrush = SelectObject(hdc, hbr);

    BOOL success = PatBlt(hdc, Bounds.X, Bounds.Y, Bounds.Width, Bounds.Height,
                          PATINVERT);

    INT oldRop2 = SetROP2(hdc, R2_MASKPEN);

    success = success && Fill(hdc, hbrMask);

    SetROP2(hdc, oldRop2);

    success = success &&
              PatBlt(hdc, Bounds.X, Bounds.Y, Bounds.Width, Bounds.Height, PATINVERT);

    SelectObject(hdc, oldBrush);

    return success ? TRUE : FALSE;
}

BOOL
ConvertPathToGdi::AndClip(
    HDC hdc
    )
{
    BOOL success = TRUE;

    if (Count <= 0)
        return success;

    success = BeginPath(hdc);

    INT oldFillMode = SetPolyFillMode(hdc, FillMode);
    INT oldMode = SetGdiScale(Scale, hdc);

    if (Type & CPATH_POLYGONS)
    {
        success = success &&
                  ((NumPolys == 1) ? Polygon(hdc, Points, Count) :
                                     PolyPolygon(hdc, Points, PolyCounts, NumPolys));
    }
    else if (Type & CPATH_BEZIERS)
    {
        success = success && PolyBezier(hdc, Points, Count);
    }
    else
    {
        success = success && DrawPathTypes(hdc);
    }

    RestoreGdiScale(Scale, oldMode, hdc);

    success = success && EndPath(hdc) && SelectClipPath(hdc, RGN_AND);

    SetPolyFillMode(hdc, oldFillMode);

    return success ? TRUE : FALSE;
}

/**************************************************************************\
*
* ConvertPenToGdi
*
*   Pens of one pixel are cosmetic (IsCosmeticPen is added to the flags),
*   or geometric with round joins under AllowScaling. Geometric pens get
*   no dashes. On Win9x printers caps and joins are set with escapes
*   (PostScript) or the pen fails (no AllowNonOpaque).
*
\**************************************************************************/

ConvertPenToGdi::ConvertPenToGdi(
    HDC             hdc,
    const DpPen *   pen,
    const GpMatrix *matrix,
    REAL            dpiX,
    DWORD &         flags,
    const LOGBRUSH *logBrush,
    INT             widthScale
    )
{
    OldLineCap = -2;
    OldLineJoin = -2;
    Tag = ObjectTagInvalid;
    Pen = NULL;
    MiterSet = FALSE;
    Hdc = hdc;

    DWORD penType = PS_GEOMETRIC;
    GpLineJoin join = pen->Join;

    // compound lines and pen transforms only approximated

    if (((pen->CompoundCount > 0) || !pen->Xform.IsIdentity()) &&
        !(flags & AllowNonOpaque))
    {
        return;
    }

    REAL width = TOREAL(widthScale) * pen->Width;
    INT penWidth;

    if (pen->Unit != UnitWorld)
    {
        penWidth = GpRound(GetDeviceWidth(width, pen->Unit, dpiX));
    }
    else
    {
        if (!matrix->IsIdentity())
        {
            GpPointF vector(width, 0.0f);
            GpPointF origin(0.0f, 0.0f);

            matrix->VectorTransform(&vector, 1);

            width = GetDistance(origin, vector);
        }

        penWidth = GpRound(width);
    }

    if (penWidth <= 1)
    {
        penWidth = 1;

        if (!(flags & AllowScaling))
        {
            penType = PS_COSMETIC;
            flags |= IsCosmeticPen;
        }
        else
        {
            join = LineJoinRound;
        }
    }

    DWORD style;

    switch (pen->DashStyle)
    {
    case DashStyleSolid:      style = PS_SOLID;      break;
    case DashStyleDash:       style = PS_DASH;       break;
    case DashStyleDot:        style = PS_DOT;        break;
    case DashStyleDashDot:    style = PS_DASHDOT;    break;
    case DashStyleDashDotDot: style = PS_DASHDOTDOT; break;

    default:
        if (!(flags & AllowNonOpaque))
            return;

        style = PS_SOLID;
        break;
    }

    if (penType == PS_GEOMETRIC)
    {
        DWORD f = flags;

        // no dashes for geometric pens
        if ((f & IsPrinting) && Globals::IsNt)
        {
            if (style != PS_SOLID)
                return;
        }
        else if (style != PS_SOLID)
        {
            if (!(f & AllowNonOpaque))
                return;

            style = PS_SOLID;
        }

        // caps

        GpLineCap cap = pen->StartCap;

        if ((pen->StartCap != pen->EndCap) ||
            (pen->EndCap != cap) ||
            (cap != pen->StartCap))
        {
            if (!(f & AllowNonOpaque))
                return;
        }

        switch (cap)
        {
        case LineCapFlat:   style |= PS_ENDCAP_FLAT;   break;
        case LineCapSquare: style |= PS_ENDCAP_SQUARE; break;
        case LineCapRound:  style |= PS_ENDCAP_ROUND;  break;

        default:
            if (!(f & AllowNonOpaque))
                return;

            style |= PS_ENDCAP_FLAT;
            break;
        }

        if (!Globals::IsNt && (style & PS_ENDCAP_MASK))
        {
            // Win9x drivers: the cap with an escape on PostScript

            if (!(f & (IsPostscript | AllowNonOpaque)))
                return;

            if (f & IsPostscript)
            {
                INT capEscape = (INT)f;     // (unknown caps: as SP1)

                switch (cap)
                {
                case LineCapFlat:   capEscape = 0; break;
                case LineCapSquare: capEscape = 2; break;
                case LineCapRound:  capEscape = 1; break;
                }

                ExtEscape(hdc, SETLINECAP, sizeof(INT), (LPCSTR)&capEscape,
                          sizeof(INT), (LPSTR)&OldLineCap);
            }
        }

        // joins

        switch (join)
        {
        case LineJoinBevel:
            style |= PS_JOIN_BEVEL;
            break;

        case LineJoinRound:
            break;                  // PS_JOIN_ROUND

        default:
            if ((join != LineJoinMiter) && (join != LineJoinMiterClipped) &&
                !(f & AllowNonOpaque))
                return;

            // fall through
        case LineJoinMiter:
        case LineJoinMiterClipped:
            style |= PS_JOIN_MITER;
            MiterSet = SetMiterLimit(hdc, pen->MiterLimit, &OldMiterLimit);
            break;
        }
    }

    if (!Globals::IsNt && (style & PS_JOIN_MASK))
    {
        DWORD f = flags;

        if (!(f & (IsPostscript | AllowNonOpaque)))
            return;

        if (f & IsPostscript)
        {
            INT joinEscape = (INT)f;        // (unknown joins: as SP1)

            switch (join)
            {
            case LineJoinMiter:         joinEscape = 0; break;
            case LineJoinBevel:         joinEscape = 2; break;
            case LineJoinRound:         joinEscape = 1; break;
            case LineJoinMiterClipped:  joinEscape = 0; break;
            }

            ExtEscape(hdc, SETLINEJOIN, sizeof(INT), (LPCSTR)&joinEscape,
                      sizeof(INT), (LPSTR)&OldLineJoin);

            if ((join == LineJoinMiter) || (join == LineJoinMiterClipped))
            {
                INT miterLimit = GpRound(pen->MiterLimit);

                if (miterLimit <= 0)
                    miterLimit = 1;

                ExtEscape(hdc, SETMITERLIMIT, sizeof(INT), (LPCSTR)&miterLimit,
                          0, NULL);
            }
        }
    }

    if (logBrush != NULL)
    {
        Pen = ExtCreatePen(penType | style, penWidth, logBrush, 0, NULL);
    }
    else
    {
        CachedGdiBrush brush(pen->Brush, flags);

        if (!brush.IsValid())
            return;

        Pen = ExtCreatePen(penType | style, penWidth, brush.GetGdiBrushInfo(), 0, NULL);
    }

    Tag = (Pen != NULL) ? ObjectTagConvertToGdi : ObjectTagInvalid;
}

ConvertPenToGdi::~ConvertPenToGdi()
{
    {
        FPUStateSandbox fpsb;

        if (IsValid())
        {
            DeleteObject(Pen);
        }

        if (MiterSet)
        {
            SetMiterLimit(Hdc, OldMiterLimit, NULL);
        }

        if (OldLineCap != -2)
        {
            ExtEscape(Hdc, SETLINECAP, sizeof(INT), (LPCSTR)&OldLineCap, 0, NULL);
        }

        if (OldLineJoin != -2)
        {
            ExtEscape(Hdc, SETLINEJOIN, sizeof(INT), (LPCSTR)&OldLineJoin, 0, NULL);
        }
    }

    Tag = ObjectTagInvalid;
}

/**************************************************************************\
*
* ConvertRegionToGdi
*
\**************************************************************************/

ConvertRegionToGdi::ConvertRegionToGdi(
    const DpRegion *region
    )
{
    Tag = ObjectTagInvalid;

    Region = region->GetHRgn();
    region->GetBounds(&Bounds);

    Tag = (Region != NULL) ? ObjectTagConvertToGdi : ObjectTagInvalid;
}

ConvertRegionToGdi::~ConvertRegionToGdi()
{
    if (IsValid())
    {
        DeleteObject(Region);
    }

    Tag = ObjectTagInvalid;
}

BOOL
ConvertRegionToGdi::XorFill(
    HDC     hdc,
    HBRUSH  hbr,
    HBRUSH  hbrMask
    )
{
    HGDIOBJ oldBrush = SelectObject(hdc, hbr);

    BOOL success = PatBlt(hdc, Bounds.X, Bounds.Y, Bounds.Width, Bounds.Height,
                          PATINVERT);

    INT oldRop2 = SetROP2(hdc, R2_MASKPEN);

    success = success && FillRgn(hdc, Region, hbrMask);

    SetROP2(hdc, oldRop2);

    success = success &&
              PatBlt(hdc, Bounds.X, Bounds.Y, Bounds.Width, Bounds.Height, PATINVERT);

    SelectObject(hdc, oldBrush);

    return success ? TRUE : FALSE;
}

/**************************************************************************\
*
* Class Description:
*
*   The colors of a bitmap as a palette of up to 256 entries, sorted for
*   the lookup (black and white first for the masks).
*
\**************************************************************************/

class GdiColorTable
{
public:

    COLORREF    Sorted[256];
    INT         SortedIndex[256];
    RGBQUAD     Palette[256];
    INT         MaxCount;
    INT         Count;

    GdiColorTable(BOOL blackAndWhite, INT maxCount)
    {
        MaxCount = maxCount;
        Count = 0;

        if (blackAndWhite)
        {
            Insert(0, RGB(0,0,0));
            Insert(1, RGB(0xff,0xff,0xff));
        }
    }

    INT Insert(INT position, COLORREF color)
    {
        for (INT i = Count; i > position; i--)
        {
            Sorted[i] = Sorted[i-1];
            SortedIndex[i] = SortedIndex[i-1];
        }

        Sorted[position] = color;
        SortedIndex[position] = Count;

        Palette[Count].rgbBlue = GetBValue(color);
        Palette[Count].rgbGreen = GetGValue(color);
        Palette[Count].rgbRed = GetRValue(color);
        Palette[Count].rgbReserved = 0;

        return Count++;
    }

    INT Search(INT low, INT high, COLORREF color)
    {
        while (low != high)
        {
            INT middle = (low + high) >> 1;

            if (color == Sorted[middle])
                return middle;

            if (color > Sorted[middle])
                low = middle + 1;
            else
                high = middle;
        }

        return (Sorted[low] < color) ? low + 1 : low;
    }

    // The index of the color, -1 when the table is full

    INT Lookup(COLORREF color)
    {
        if (Count == 0)
        {
            return (MaxCount > 0) ? Insert(0, color) : -1;
        }

        INT position = Search(0, Count - 1, color);

        if (position >= MaxCount)
            return -1;

        if ((position < Count) && (Sorted[position] == color))
            return SortedIndex[position];

        if (Count == MaxCount)
            return -1;

        return Insert(position, color);
    }
};

/**************************************************************************\
*
* ConvertBitmapToGdi
*
*   A DIB for the part of the surface: compressed data (passthrough), the
*   surface's own format (printers, up to 24bpp), else 24bpp (or 8, 4, 1bpp
*   with up to 256, 16, 2 colors), with a 1bpp mask for varying alpha
*   (UseAlphaMask) or a constant alpha drawn with a pattern.
*
\**************************************************************************/

ConvertBitmapToGdi::ConvertBitmapToGdi(
    HDC             hdc,
    DpBitmap *      surface,
    const GpRect *  srcRect,
    DWORD           flags,
    INT             alpha,
    BOOL            exactAlpha
    )
{
    Flags = flags;
    ExactAlpha = exactAlpha;
    Tag = ObjectTagInvalid;
    Bits = NULL;
    MaskBits = NULL;
    Bitmap16 = NULL;
    BitsAllocated = FALSE;
    Transparent = FALSE;
    IsCompressed = FALSE;
    HalftoneBitmap = NULL;
    HalftoneInfo = NULL;
    Halftoned = FALSE;
    SrcRect = *srcRect;
    Alpha = alpha;

    // the part of the surface, in bottom-up DIB rows

    INT top = (srcRect->Y >= 0) ? srcRect->Y : 0;
    INT bottom = min(srcRect->Y + srcRect->Height, surface->Height);
    SrcHeight = bottom - top;

    INT left = (srcRect->X >= 0) ? srcRect->X : 0;
    INT right = min(srcRect->X + srcRect->Width, surface->Width);
    SrcX = left;
    SrcWidth = right - left;

    SrcY = surface->Height - SrcHeight - top;

    GpMemset(&Info, 0, sizeof(Info));
    Info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    Info.bmiHeader.biPlanes = 1;
    Info.bmiHeader.biCompression = BI_RGB;
    Info.bmiHeader.biSizeImage = 0;

    if ((surface->CompressedData != NULL) && (surface->CompressedData->buffer != NULL))
    {
        IsCompressed = TRUE;
        CompressedData = surface->CompressedData;

        Info.bmiHeader.biCompression = CompressedData->format;
        Info.bmiHeader.biBitCount = 0;
        Info.bmiHeader.biSizeImage = CompressedData->bufferSize;
        Info.bmiHeader.biWidth = surface->Width;
        Info.bmiHeader.biHeight = surface->Height;

        Tag = ObjectTagConvertToGdi;
        return;
    }

    if (flags & IsPassthroughOnly)
    {
        return;
    }

    BOOL useMask = (flags & UseAlphaMask) != 0;

    GdiColorTable colors(useMask, 256);

    Bits = (BYTE*) surface->Bits;

    if (Bits == NULL)
        return;

    if (flags & IsPrinting)
    {
        // printers: the surface's format where GDI takes it

        UINT bpp = (surface->PixelFormat >> 8) & 0xff;

        Info.bmiHeader.biBitCount = (WORD)bpp;

        switch (bpp)
        {
        case 1:
        case 4:
        case 8:
            {
                ColorPalette *palette = surface->PaletteTable;

                for (UINT i = 0; i < palette->Count; i++)
                {
                    ARGB argb = palette->Entries[i];

                    Info.bmiColors[i].rgbBlue = (BYTE)argb;
                    Info.bmiColors[i].rgbGreen = (BYTE)(argb >> 8);
                    Info.bmiColors[i].rgbRed = (BYTE)(argb >> 16);
                    Info.bmiColors[i].rgbReserved = 0;
                }

                Info.bmiHeader.biClrUsed = palette->Count;
                Info.bmiHeader.biClrImportant = palette->Count;
            }
            goto CopyNative;

        case 16:
            Info.bmiHeader.biCompression = BI_BITFIELDS;
            // fall through
        case 24:
            *(DWORD*)&Info.bmiColors[0] = surface->RedMask;
            *(DWORD*)&Info.bmiColors[1] = surface->GreenMask;
            *(DWORD*)&Info.bmiColors[2] = surface->BlueMask;

        CopyNative:
            {
                INT startByte;
                INT rowBytes;
                INT pixels;
                INT newSrcX;

                if (bpp <= 8)
                {
                    INT perByte = 8 / bpp;

                    startByte = SrcX / perByte;
                    newSrcX = SrcX % perByte;
                    rowBytes = (SrcX + perByte + SrcWidth - 1) / perByte - startByte;
                    pixels = rowBytes * perByte;
                }
                else
                {
                    INT bytes = bpp >> 3;

                    startByte = SrcX * bytes;
                    rowBytes = SrcWidth * bytes;
                    pixels = SrcWidth;
                    newSrcX = 0;
                }

                INT stride = rowBytes;

                if (rowBytes % 4)
                {
                    stride = rowBytes - (rowBytes % 4) + 4;
                }

                BYTE *buffer = (BYTE*) GpMalloc(SrcHeight * stride);

                if (buffer == NULL)
                {
                    // as SP1: valid, with the surface bits
                    Tag = ObjectTagConvertToGdi;
                    return;
                }

                // top-down surface rows to bottom-up DIB rows

                const BYTE *src = (const BYTE *)surface->Bits +
                                  (surface->Height - SrcHeight - SrcY) * surface->Delta +
                                  startByte;
                BYTE *dst = buffer + (SrcHeight - 1) * stride;

                SrcX = newSrcX;
                SrcY = 0;
                Info.bmiHeader.biWidth = pixels;
                Info.bmiHeader.biHeight = SrcHeight;

                for (INT y = 0; y < SrcHeight; y++)
                {
                    GpMemcpy(dst, src, rowBytes);

                    src += surface->Delta;
                    dst -= stride;
                }

                Bits = buffer;
                BitsAllocated = TRUE;

                Tag = ObjectTagConvertToGdi;
                return;
            }

        case 32:
            break;

        default:
            return;
        }
    }

    // 32bpp ARGB to 24bpp (or a palette)

    if ((SrcHeight <= 0) || (SrcWidth <= 0))
    {
        Tag = ObjectTagConvertToGdi;
        return;
    }

    INT width = SrcWidth;
    INT height = SrcHeight;
    INT stride24 = (width * 3 + 3) & ~3;
    INT stride8 = (width + 3) & ~3;

    BYTE *buffer24 = (BYTE*) GpMalloc(height * stride24);

    if (buffer24 == NULL)
    {
        if (!useMask)
        {
            // the surface bits as a 32bpp top-down DIB

            Info.bmiHeader.biBitCount = 32;
            Info.bmiHeader.biWidth = surface->Width;
            Info.bmiHeader.biHeight = -surface->Height;

            Tag = ObjectTagConvertToGdi;
        }

        return;
    }

    BYTE *buffer8 = (BYTE*) GpMalloc(height * stride8);
    BOOL usePalette = (buffer8 != NULL);

    Info.bmiHeader.biWidth = width;
    Info.bmiHeader.biHeight = height;

    INT srcStride = surface->Delta;
    const BYTE *srcRow = (const BYTE *)surface->Bits + srcStride * top + SrcX * 4;
    BYTE *dstRow24 = buffer24 + (height - 1) * stride24;
    BYTE *dstRow8 = buffer8 + (height - 1) * stride8;
    BOOL needMask = FALSE;

    if (useMask)
    {
        // Is the alpha constant (within 4)?

        const BYTE *alphaRow = srcRow + 3;
        INT minAlpha = *alphaRow;
        INT maxAlpha = minAlpha;
        BOOL uniform = TRUE;

        for (INT y = 0; (y < height) && uniform; y++, alphaRow += srcStride)
        {
            const BYTE *a = alphaRow;

            for (INT x = 0; x < width; x++, a += 4)
            {
                INT value = *a;

                if (value < minAlpha)
                {
                    minAlpha = value;
                }
                else if (value > maxAlpha)
                {
                    maxAlpha = value;
                }
                else
                {
                    continue;
                }

                if (maxAlpha - minAlpha >= 4)
                {
                    uniform = FALSE;
                    break;
                }
            }
        }

        if (!uniform)
        {
            needMask = TRUE;
        }
        else
        {
            useMask = FALSE;

            if (maxAlpha <= 3)
            {
                // nothing visible
                GpFree(buffer24);
                GpFree(buffer8);

                MaskBits = NULL;
                Bits = NULL;
                BitsAllocated = FALSE;
                Transparent = TRUE;

                Tag = ObjectTagConvertToGdi;
                return;
            }

            if (minAlpha < 0xfc)
            {
                Alpha = (maxAlpha + minAlpha + 1) / 2;
            }
        }
    }

    if (needMask)
    {
        INT maskStride = ((width + 31) >> 3) & ~3;

        MaskBits = (BYTE*) GpMalloc(height * maskStride);

        if (MaskBits == NULL)
        {
            needMask = FALSE;
            useMask = FALSE;
        }
        else
        {
            // the mask: 1 where alpha passes the 16x16 dither

            Info.bmiColors[1].rgbBlue = 0xff;
            Info.bmiColors[1].rgbGreen = 0xff;
            Info.bmiColors[1].rgbRed = 0xff;
            Info.bmiColors[1].rgbReserved = 0;

            BYTE *maskRow = MaskBits + (height - 1) * maskStride;
            INT ditherY = top & 15;
            INT tail = width & 7;
            INT ditherX0 = SrcX & 15;

            for (INT y = 0; y < height; y++)
            {
                const BYTE *src = srcRow;
                BYTE *dst24 = dstRow24;
                BYTE *dst8 = dstRow8;
                BYTE *mask = maskRow;
                UINT bits = 0;
                INT ditherX = ditherX0;
                INT x;

                for (x = 0; x < width; )
                {
                    bits <<= 1;

                    if (src[3] > AlphaDither16x16[ditherY * 16 + ditherX])
                    {
                        bits |= 1;

                        dst24[0] = src[0];
                        dst24[1] = src[1];
                        dst24[2] = src[2];

                        if (usePalette)
                        {
                            INT index = colors.Lookup(RGB(src[2], src[1], src[0]));

                            if (index == -1)
                                usePalette = FALSE;
                            else
                                *dst8 = (BYTE)index;
                        }
                    }
                    else
                    {
                        // white where masked out

                        dst24[0] = 0xff;
                        dst24[1] = 0xff;
                        dst24[2] = 0xff;

                        if (usePalette)
                            *dst8 = 1;
                    }

                    x++;

                    if ((x & 7) == 0)
                    {
                        *mask++ = (BYTE)bits;
                        bits = 0;
                    }

                    ditherX = (ditherX + 1) & 15;
                    src += 4;
                    dst24 += 3;
                    dst8++;
                }

                if (tail)
                {
                    *mask = (BYTE)(bits << (8 - tail));
                }

                srcRow += srcStride;
                dstRow24 -= stride24;
                dstRow8 -= stride8;
                maskRow -= maskStride;
                ditherY = (ditherY + 1) & 15;
            }
        }
    }

    if (!needMask)
    {
        for (INT y = 0; y < height; y++)
        {
            const BYTE *src = srcRow;
            BYTE *dst24 = dstRow24;
            BYTE *dst8 = dstRow8;

            for (INT x = 0; x < width; x++)
            {
                dst24[0] = src[0];
                dst24[1] = src[1];
                dst24[2] = src[2];

                if (usePalette)
                {
                    INT index = colors.Lookup(RGB(src[2], src[1], src[0]));

                    if (index == -1)
                        usePalette = FALSE;
                    else
                        *dst8 = (BYTE)index;
                }

                src += 4;
                dst24 += 3;
                dst8++;
            }

            srcRow += srcStride;
            dstRow24 -= stride24;
            dstRow8 -= stride8;
        }
    }

    SrcX = 0;
    SrcY = 0;

    if (usePalette)
    {
        INT count = colors.Count;

        Info.bmiHeader.biClrUsed = count;
        Info.bmiHeader.biBitCount = 8;

        if (count > 0)
        {
            GpMemcpy(Info.bmiColors, colors.Palette, count * sizeof(RGBQUAD));
        }

        if (count <= 16)
        {
            // 4bpp or 1bpp rows, packed in place, DWORD aligned

            INT bpp = (count > 2) ? 4 : 1;
            INT perByte = 8 / bpp;

            Info.bmiHeader.biBitCount = (WORD)bpp;

            BYTE *row = buffer8;
            BYTE *out = buffer8;

            for (INT y = 0; y < height; y++, row += stride8)
            {
                const BYTE *in = row;
                BYTE b = 0;
                INT x;

                for (x = 0; x < width; )
                {
                    b = (BYTE)((b << bpp) | *in++);

                    x++;

                    if ((x % perByte) == 0)
                    {
                        *out++ = b;
                    }
                }

                if (x % perByte)
                {
                    do
                    {
                        x++;
                        b = (BYTE)(b << bpp);
                    } while (x % perByte);

                    *out++ = b;
                }

                while ((ULONG_PTR)(out - buffer8) & 3)
                {
                    *out++ = b;
                }
            }
        }

        GpFree(buffer24);

        Bits = buffer8;
        BitsAllocated = TRUE;
    }
    else
    {
        Info.bmiHeader.biBitCount = 24;

        if (buffer8 != NULL)
        {
            GpFree(buffer8);
        }

        Bits = buffer24;
        BitsAllocated = TRUE;

        if (flags & AllowScaling)
        {
            // 565 for the screen (DriverMeta, DriverGdi)

            GpStatus status = GenericError;
            GpBitmap *bitmap = new GpBitmap((BITMAPINFO*)&Info, Bits, FALSE);

            if (bitmap != NULL)
            {
                if (bitmap->IsValid())
                {
                    status = ConvertTo16BppAndFlip(bitmap, Bitmap16);

                    if (status == Ok)
                    {
                        status = Bitmap16->LockBits(NULL,
                                                    IMGLOCK_READ,
                                                    PixelFormat16bppRGB565,
                                                    &Bitmap16Data);
                    }
                }

                bitmap->Dispose();

                if (status == Ok)
                {
                    Info.bmiHeader.biBitCount = 16;

                    GpFree(Bits);

                    Bits = (BYTE*) Bitmap16Data.Scan0;
                    BitsAllocated = FALSE;

                    Tag = ObjectTagConvertToGdi;
                    return;
                }
            }

            if (Bitmap16 != NULL)
            {
                Bitmap16->Dispose();
                Bitmap16 = NULL;
            }
        }
    }

    Tag = ObjectTagConvertToGdi;
}

ConvertBitmapToGdi::~ConvertBitmapToGdi()
{
    if (BitsAllocated)
    {
        GpFree(Bits);
    }

    if (MaskBits != NULL)
    {
        GpFree(MaskBits);
    }

    if (Bitmap16 != NULL)
    {
        Bitmap16->UnlockBits(&Bitmap16Data);
        Bitmap16->Dispose();
    }

    if (HalftoneBitmap != NULL)
    {
        DeleteObject(HalftoneBitmap);
    }

    if (HalftoneInfo != NULL)
    {
        GpFree(HalftoneInfo);
    }

    Tag = ObjectTagInvalid;
}

// A GDI comment bracketing the transparency sequence ('TNPP', begin/end)

static VOID
CommentTransparency(
    HDC     hdc,
    BOOL    begin
    )
{
    DWORD data[2];

    data[0] = 0x50504e54;
    data[1] = begin ? 0x106 : 0x107;

    GdiComment(hdc, sizeof(data), (const BYTE *)data);
}

BOOL
ConvertBitmapToGdi::HalftoneBits(
    HDC hdc,
    INT width,
    INT height
    )
{
    BYTE *newBits = NULL;

    if (width < 0)
        width = -width;

    if (height < 0)
        height = -height;

    GpStatus status = GpBitmap::DrawAndHalftoneForStretchBlt(
        hdc,
        (BITMAPINFO*)&Info,
        Bits,
        SrcX,
        SrcY,
        SrcWidth,
        SrcHeight,
        width,
        height,
        &HalftoneInfo,
        &newBits,
        &HalftoneBitmap,
        InterpolationModeNearestNeighbor);

    if (status == Ok)
    {
        if (BitsAllocated)
        {
            GpFree(Bits);
        }

        Bits = newBits;
        BitsAllocated = FALSE;
        Halftoned = TRUE;
    }

    return (status == Ok);
}

BOOL
ConvertBitmapToGdi::StretchBlt(
    HDC             hdc,
    const POINT *   dstPoints,
    BOOL            halftone,
    DWORD           rop
    )
{
    if ((SrcHeight <= 0) || (SrcWidth <= 0) || Transparent)
    {
        return TRUE;
    }

    INT dstX = dstPoints[0].x;
    INT dstY = dstPoints[0].y;

    REAL dy = TOREAL(dstPoints[2].y - dstPoints[0].y);
    REAL dx = TOREAL(dstPoints[1].x - dstPoints[0].x);
    REAL scaleY = dy / TOREAL(SrcRect.Height);
    REAL srcRectWidth = TOREAL(SrcRect.Width);

    INT dstWidth = (INT)(TOREAL(SrcWidth) / srcRectWidth * dx);
    INT dstHeight = (INT)(TOREAL(SrcHeight) / TOREAL(SrcRect.Height) * dy);

    // source rectangle starting outside the surface

    if (SrcRect.X < 0)
    {
        dstX -= (INT)(dx / srcRectWidth * TOREAL(SrcRect.X));
    }

    if (SrcRect.Y < 0)
    {
        dstY -= (INT)(TOREAL(SrcRect.Y) * scaleY);
    }

    if ((Flags & IsPrinting) && !(Flags & IsPostscript))
    {
        // raster printers: no negative device coordinates

        POINT origin;

        {
            FPUStateSandbox fpsb;

            ::SetStretchBltMode(hdc, COLORONCOLOR);
            GetDCOrgEx(hdc, &origin);
        }

        REAL x = TOREAL(origin.x + dstX);

        if (x < 0.0f)
        {
            INT shift = GpRound(x / (TOREAL(dstWidth) / TOREAL(SrcWidth)));

            SrcX -= shift;
            SrcWidth += shift;
            dstWidth += GpRound(x);
            dstX = 0;
        }

        REAL y = TOREAL(origin.y + dstY);

        if (y < 0.0f)
        {
            INT shift = GpRound(y / (TOREAL(dstHeight) / TOREAL(SrcHeight)));

            SrcHeight += shift;
            dstHeight += GpRound(y);
            dstY = 0;
        }

        if ((dstX + dstWidth <= 0) || (dstY + dstHeight <= 0))
        {
            return TRUE;
        }
    }

    if ((dstHeight == 0) || (dstWidth == 0))
    {
        return TRUE;
    }

    if (IsCompressed)
    {
        FPUStateSandbox fpsb;

        if (halftone)
        {
            ::SetStretchBltMode(hdc, HALFTONE);
        }

        return StretchDIBits(hdc, dstX, dstY, dstWidth, dstHeight,
                             SrcX, SrcY, SrcWidth, SrcHeight,
                             CompressedData->buffer, (BITMAPINFO*)&Info,
                             DIB_RGB_COLORS, rop) != GDI_ERROR;
    }

    if ((MaskBits == NULL) && (Alpha <= 0))
    {
        FPUStateSandbox fpsb;

        if (halftone)
        {
            ::SetStretchBltMode(hdc, HALFTONE);
        }

        return StretchDIBits(hdc, dstX, dstY, dstWidth, dstHeight,
                             SrcX, SrcY, SrcWidth, SrcHeight,
                             Bits, (BITMAPINFO*)&Info,
                             DIB_RGB_COLORS, rop) != GDI_ERROR;
    }

    // transparency: the mask (or the alpha pattern), then the bits

    CommentTransparency(hdc, TRUE);

    DWORD finalRop = SRCCOPY;

    if (MaskBits != NULL)
    {
        FPUStateSandbox fpsb;

        WORD bitCount = Info.bmiHeader.biBitCount;
        DWORD clrUsed = Info.bmiHeader.biClrUsed;
        DWORD clrImportant = Info.bmiHeader.biClrImportant;

        Info.bmiHeader.biBitCount = 1;
        Info.bmiHeader.biClrUsed = 0;
        Info.bmiHeader.biClrImportant = 0;

        BOOL result = StretchDIBits(hdc, dstX, dstY, dstWidth, dstHeight,
                                    SrcX, SrcY, SrcWidth, SrcHeight,
                                    MaskBits, (BITMAPINFO*)&Info,
                                    DIB_RGB_COLORS, SRCPAINT) != GDI_ERROR;

        Info.bmiHeader.biBitCount = bitCount;
        Info.bmiHeader.biClrUsed = clrUsed;
        Info.bmiHeader.biClrImportant = clrImportant;

        if (result)
        {
            finalRop = SRCAND;

            if (halftone)
            {
                HalftoneBits(hdc, dstWidth, dstHeight);
            }
        }
    }
    else
    {
        FPUStateSandbox fpsb;

        CachedAlphaBrush alphaBrush;

        alphaBrush.Set(Alpha, TRUE, ExactAlpha);

        if (alphaBrush.IsValid())
        {
            if (halftone)
            {
                HalftoneBits(hdc, dstWidth, dstHeight);
            }

            BOOL result;

            if (Halftoned)
            {
                result = StretchDIBits(hdc, dstX, dstY, dstWidth, dstHeight,
                                       0, 0,
                                       HalftoneInfo->bmiHeader.biWidth,
                                       HalftoneInfo->bmiHeader.biHeight,
                                       Bits, HalftoneInfo,
                                       DIB_RGB_COLORS, SRCINVERT) != GDI_ERROR;
            }
            else
            {
                result = StretchDIBits(hdc, dstX, dstY, dstWidth, dstHeight,
                                       SrcX, SrcY, SrcWidth, SrcHeight,
                                       Bits, (BITMAPINFO*)&Info,
                                       DIB_RGB_COLORS, SRCINVERT) != GDI_ERROR;
            }

            if (result)
            {
                HGDIOBJ oldBrush = SelectObject(hdc, alphaBrush.GetGdiBrush());

                if (PatBlt(hdc, dstX, dstY, dstWidth, dstHeight, 0xa000c9 /* DPa */))
                {
                    finalRop = SRCINVERT;
                }

                SelectObject(hdc, oldBrush);
            }
        }
    }

    BOOL success;

    {
        FPUStateSandbox fpsb;

        if (Halftoned)
        {
            success = StretchDIBits(hdc, dstX, dstY, dstWidth, dstHeight,
                                    0, 0,
                                    HalftoneInfo->bmiHeader.biWidth,
                                    HalftoneInfo->bmiHeader.biHeight,
                                    Bits, HalftoneInfo,
                                    DIB_RGB_COLORS, finalRop) != GDI_ERROR;
        }
        else
        {
            success = StretchDIBits(hdc, dstX, dstY, dstWidth, dstHeight,
                                    SrcX, SrcY, SrcWidth, SrcHeight,
                                    Bits, (BITMAPINFO*)&Info,
                                    DIB_RGB_COLORS, finalRop) != GDI_ERROR;
        }
    }

    CommentTransparency(hdc, FALSE);

    return success;
}

/**************************************************************************\
*
* CachedGdiBrush
*
\**************************************************************************/

CachedGdiBrush::CachedGdiBrush()
{
    Tag = ObjectTagInvalid;
    Brush = NULL;
    Buffer = NULL;
    Type = BrushTypeSolidColor;
    TextureUid = 0;

    Brush = (HBRUSH) GetStockObject(WHITE_BRUSH);
    Tag = (Brush != NULL) ? ObjectTagConvertToGdi : ObjectTagInvalid;

    LogBrush.lbStyle = BS_SOLID;
    LogBrush.lbHatch = 0;
    LogBrush.lbColor = RGB(0xff,0xff,0xff);
}

CachedGdiBrush::CachedGdiBrush(
    const DpBrush * brush,
    DWORD           flags
    )
{
    Brush = NULL;
    Buffer = NULL;
    Tag = ObjectTagInvalid;
    TextureUid = 0;

    LogBrush.lbStyle = 0;
    LogBrush.lbColor = 0;
    LogBrush.lbHatch = 0;

    // (the SP1 binary leaves Type unset here; Init reads it)
    Type = brush->Type;

    Tag = Init(brush, flags) ? ObjectTagConvertToGdi : ObjectTagInvalid;
}

CachedGdiBrush::~CachedGdiBrush()
{
    {
        FPUStateSandbox fpsb;

        if (IsValid())
        {
            DeleteObject(Brush);

            if ((Type == BrushTypeTextureFill) && (LogBrush.lbHatch != 0))
            {
                DeleteObject((HGDIOBJ)LogBrush.lbHatch);
            }
        }

        if (Buffer != NULL)
        {
            GpFree(Buffer);
        }
    }

    Tag = ObjectTagInvalid;
}

// Only solid GDI brushes: opaque solid brushes, or with AllowNonOpaque
// the brush's color (ToCOLORREF).

BOOL
CachedGdiBrush::Init(
    const DpBrush * brush,
    DWORD           flags
    )
{
    if (!(flags & AllowNonOpaque))
    {
        if (Type != BrushTypeSolidColor)
            return FALSE;

        if ((brush->SolidColor.GetValue() & 0xff000000) != 0xff000000)
            return FALSE;
    }

    COLORREF color = ToCOLORREF(brush);
    HBRUSH hbr = CreateSolidBrush(color);

    if (hbr == NULL)
        return FALSE;

    LogBrush.lbStyle = BS_SOLID;
    Brush = hbr;
    LogBrush.lbColor = color;

    return TRUE;
}

BOOL
CachedGdiBrush::SetBrush(
    const DpBrush * brush,
    DWORD           flags
    )
{
    if (IsValid() && (brush->Type == Type))
    {
        if (Type == BrushTypeSolidColor)
        {
            if (ToCOLORREF(brush) == LogBrush.lbColor)
                return TRUE;
        }
        else if (Type == BrushTypeTextureFill)
        {
            if (GpBrush::GetBrush(brush)->GetUid() == TextureUid)
                return TRUE;
        }
    }

    {
        FPUStateSandbox fpsb;

        DeleteObject(Brush);

        if (Type == BrushTypeTextureFill)
        {
            DeleteObject((HGDIOBJ)LogBrush.lbHatch);
            LogBrush.lbHatch = 0;
        }
    }

    Type = brush->Type;

    Tag = Init(brush, flags) ? ObjectTagConvertToGdi : ObjectTagInvalid;

    return IsValid();
}

// A solid color brush; halftone: a 216 color halftone DIB pattern

HBRUSH
CreateHalftoneBrush(
    COLORREF color
    )
{
    BYTE dib[sizeof(BITMAPINFOHEADER) + (8 * sizeof(RGBQUAD)) + (8 * 8)];

    HalftoneColorRef_216(color, dib);

    return CreateDIBPatternBrushPt(dib, DIB_RGB_COLORS);
}

VOID
CachedGdiBrush::Set(
    COLORREF    color,
    BOOL        halftone,
    BOOL        paletteRgb
    )
{
    if (paletteRgb)
    {
        color |= 0x02000000;        // PALETTERGB
    }

    if (IsValid())
    {
        if ((Type == BrushTypeSolidColor) && (color == LogBrush.lbColor))
            return;

        DeleteObject(Brush);

        if (Type == BrushTypeTextureFill)
        {
            DeleteObject((HGDIOBJ)LogBrush.lbHatch);
            LogBrush.lbHatch = 0;
        }
    }

    Type = BrushTypeSolidColor;

    HBRUSH hbr;

    if (halftone && !paletteRgb)
    {
        hbr = CreateHalftoneBrush(color);
    }
    else
    {
        hbr = CreateSolidBrush(color);
    }

    Tag = (hbr != NULL) ? ObjectTagConvertToGdi : ObjectTagInvalid;
    Brush = hbr;
    LogBrush.lbColor = color;

    if (hbr == NULL)
    {
        Brush = (HBRUSH) GetStockObject(GRAY_BRUSH);
    }
}

/**************************************************************************\
*
* CachedAlphaBrush
*
*   An 8x8 (or, exact, 91x91) 1bpp pattern: 1 where the dither threshold
*   reaches the alpha. Alphas 0 and 255 are the white and black brushes.
*
\**************************************************************************/

static HBRUSH
CreateAlphaPattern(
    INT     level,
    BOOL    exact
    )
{
    INT size = exact ? 91 : 8;
    INT bitsSize = exact ? 0x444 : 0x20;
    INT bytesPerRow = exact ? 12 : 1;
    INT rowStride = exact ? 12 : 4;
    const BYTE *table = exact ? HT_SuperCell_GreenMono : AlphaDither8x8;

    struct
    {
        BITMAPINFOHEADER bmiHeader;
        RGBQUAD          bmiColors[2];
        BYTE             Bits[0x444];
    } dib;

    GpMemset(&dib, 0, sizeof(BITMAPINFOHEADER) + 2 * sizeof(RGBQUAD) + bitsSize);

    dib.bmiColors[1].rgbBlue = 0xff;
    dib.bmiColors[1].rgbGreen = 0xff;
    dib.bmiColors[1].rgbRed = 0xff;

    dib.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    dib.bmiHeader.biWidth = size;
    dib.bmiHeader.biHeight = size;
    dib.bmiHeader.biPlanes = 1;
    dib.bmiHeader.biBitCount = 1;
    dib.bmiHeader.biCompression = BI_RGB;
    dib.bmiHeader.biSizeImage = bitsSize;

    INT cells = size * size;
    INT offset = (INT)(AlphaPatternCount % (UINT)cells);
    INT rowOffset = 0;

    for (INT y = 0; y < size; y++, rowOffset += size)
    {
        BYTE *row = dib.Bits + y * rowStride;

        for (INT i = 0; i < bytesPerRow; i++)
        {
            BYTE b = 0;

            for (INT bit = 0; bit < 8; bit++)
            {
                BYTE value;

                if (!exact)
                {
                    INT ty = ((offset / size) + y) % size;
                    INT tx = (i + bit + offset) % size;

                    value = (table[ty * size + tx] >= level) ? 1 : 0;
                }
                else if (bit + i * 8 < size)
                {
                    INT index = (rowOffset + i * 8 + bit + offset) % (cells - 1);

                    value = (table[index] >= level) ? 1 : 0;
                }
                else
                {
                    value = 0;
                }

                b = (BYTE)((b << 1) | value);
            }

            row[i] = b;
        }
    }

    return CreateDIBPatternBrushPt(&dib, DIB_RGB_COLORS);
}

CachedAlphaBrush::CachedAlphaBrush()
{
    Tag = ObjectTagInvalid;
    Level = 0xff;

    Brush = (HBRUSH) GetStockObject(BLACK_BRUSH);
    Tag = (Brush != NULL) ? ObjectTagConvertToGdi : ObjectTagInvalid;
}

CachedAlphaBrush::~CachedAlphaBrush()
{
    if (IsValid())
    {
        DeleteObject(Brush);
    }

    Tag = ObjectTagInvalid;
}

VOID
CachedAlphaBrush::Set(
    INT     alpha,
    BOOL    newPattern,
    BOOL    exact
    )
{
    INT level;

    if (!exact)
    {
        // steps of 4
        if (alpha < 2)
            level = 0;
        else if (alpha > 0xfd)
            level = 0xff;
        else
            level = ((alpha - 2) & ~3) + 4;
    }
    else
    {
        level = alpha;
    }

    if (IsValid())
    {
        if (!newPattern && (level == Level))
            return;

        DeleteObject(Brush);
    }

    HBRUSH hbr;

    if (level == 0)
    {
        hbr = (HBRUSH) GetStockObject(WHITE_BRUSH);
    }
    else if (level == 0xff)
    {
        hbr = (HBRUSH) GetStockObject(BLACK_BRUSH);
    }
    else
    {
        if (newPattern)
        {
            AlphaPatternCount++;
        }

        hbr = CreateAlphaPattern(level, exact);
    }

    Brush = hbr;
    Tag = (hbr != NULL) ? ObjectTagConvertToGdi : ObjectTagInvalid;
    Level = level;
}
