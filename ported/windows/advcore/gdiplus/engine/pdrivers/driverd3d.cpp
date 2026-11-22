/**************************************************************************\
*
* driverd3d.cpp
*
*   DriverD3D: the driver of a monitor that has a Direct3D 7 device
*   (GpDevice::pd3dDevice). Aliased, solid, one pixel wide polylines and
*   aliased solid convex polygons of up to 30 points, totally visible, go
*   to the device as D3DTLVERTEX line strips and triangle fans; everything
*   else is rendered by DpDriver.
*
*   engine\PDrivers is missing from the XP and 2003 trees: reconstructed
*   from the x86 XP SP1 gdiplus.dll (vtable 70d569f0, ctor 70d35752).
*
\**************************************************************************/

#include "precomp.hpp"

// Most points sent to the device at once.

#define D3D_MAX_POINTS  30

// Counts of the calls drawn by the device and of those given back to
// DpDriver (kept by the SP1 free build too).

static INT D3DFillPathFallbacks;
static INT D3DFillPathCalls;
static INT D3DStrokePathFallbacks;
static INT D3DStrokePathCalls;

DriverD3D::DriverD3D(
    GpDevice *device
    )
{
    IsLockable = FALSE;
    SetValid(TRUE);
    Origin.x = 0;
    Origin.y = 0;
    Device = device;
}

DriverD3D::~DriverD3D()
{
}

/**************************************************************************\
*
* Function Description:
*
*   Flushes the surface; for a synchronous flush, a Lock and Unlock of the
*   DirectDraw surface make the device finish (70dfdaac).
*
\**************************************************************************/

VOID
DriverD3D::Flush(
    GpDevice           *device,
    DpBitmap           *surface,
    GpFlushIntention    intention
    )
{
    surface->Flush(intention);

    if (intention == FlushIntentionSync)
    {
        IDirectDrawSurface7 *ddrawSurface = surface->DdrawSurface7;

        if (ddrawSurface != NULL)
        {
            DDSURFACEDESC2 ddsd;

            GpMemset(&ddsd, 0, sizeof(ddsd));
            ddsd.dwSize = sizeof(ddsd);

            if (ddrawSurface->Lock(NULL, &ddsd, DDLOCK_WAIT, NULL) == DD_OK)
            {
                ddrawSurface->Unlock(NULL);
            }
        }
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Makes the DirectDraw surface of the bitmap the render target of the
*   device, with a viewport of the whole surface (70dfda13).
*
\**************************************************************************/

BOOL
DriverD3D::SetupRenderTarget(
    DpBitmap *surface
    )
{
    D3DDevice    = Device->pd3dDevice;
    RenderTarget = surface->DdrawSurface7;

    if ((D3DDevice == NULL) || (RenderTarget == NULL))
    {
        return FALSE;
    }

    if (Device->pddsRenderTarget == RenderTarget)
    {
        return TRUE;
    }

    if (D3DDevice->SetRenderTarget(RenderTarget, 0) != D3D_OK)
    {
        return FALSE;
    }

    Device->pddsRenderTarget = RenderTarget;

    D3DVIEWPORT7 viewport;

    viewport.dwX      = 0;
    viewport.dwY      = 0;
    viewport.dwWidth  = surface->Width;
    viewport.dwHeight = surface->Height;
    viewport.dvMinZ   = 0.0f;
    viewport.dvMaxZ   = 1.0f;

    return (D3DDevice->SetViewport(&viewport) == D3D_OK);
}

/**************************************************************************\
*
* Function Description:
*
*   The screen origin of the context's window or DC, in Origin (70dfd9cf).
*   With a window, ClientToScreen is applied to Origin as it is: the SP1
*   binary does not reset it first.
*
\**************************************************************************/

BOOL
DriverD3D::GetDCOrigin(
    DpContext *context
    )
{
    if (context->Hwnd != NULL)
    {
        return ClientToScreen(context->Hwnd, &Origin) ? TRUE : FALSE;
    }

    if (context->Hdc != NULL)
    {
        return GetDCOrgEx(context->Hdc, &Origin) ? TRUE : FALSE;
    }

    Origin.x = 0;
    Origin.y = 0;

    return TRUE;
}

/**************************************************************************\
*
* Function Description:
*
*   TRUE if the pen is at most one pixel wide on the device (70dfdb04).
*
\**************************************************************************/

static BOOL
IsOnePixelWidePen(
    const DpPen *   pen,
    DpContext *     context,
    REAL            dpiX,
    REAL            dpiY
    )
{
    REAL width = pen->Width;

    if (pen->Unit != UnitWorld)
    {
        width = ::GetDeviceWidth(width, pen->Unit, dpiX);
    }
    else if (!context->WorldToDevice.IsIdentity())
    {
        GpPointF vector(width, 0.0f);
        GpPointF origin(0.0f, 0.0f);

        context->WorldToDevice.VectorTransform(&vector, 1);

        width = GetDistance(origin, vector);
    }

    return (GpRound(width) <= 1);
}

/**************************************************************************\
*
* Function Description:
*
*   TRUE if the segments [a[0], a[1]] and [b[0], b[1]] cross or touch:
*   the ends of each are not strictly on one side of the other's line
*   (70dfd8cb).
*
\**************************************************************************/

static BOOL
SegmentsIntersect(
    const GpPointF *a,
    const GpPointF *b
    )
{
    REAL dx, dy, c, side0, side1;

    dy = a[1].Y - a[0].Y;
    dx = a[0].X - a[1].X;
    c  = a[1].X * a[0].Y - a[0].X * a[1].Y;

    side0 = dx * b[0].Y + dy * b[0].X + c;
    side1 = dy * b[1].X + dx * b[1].Y + c;

    if ((side0 != 0.0f) && (side1 != 0.0f) &&
        (((side0 > 0.0f) && (side1 > 0.0f)) ||
         ((side0 < 0.0f) && (side1 < 0.0f))))
    {
        return FALSE;
    }

    dy = b[1].Y - b[0].Y;
    dx = b[0].X - b[1].X;
    c  = b[1].X * b[0].Y - b[1].Y * b[0].X;

    side0 = dx * a[0].Y + dy * a[0].X + c;
    side1 = dy * a[1].X + dx * a[1].Y + c;

    if ((side0 == 0.0f) || (side1 == 0.0f))
    {
        return TRUE;
    }

    return !(((side0 > 0.0f) && (side1 > 0.0f)) ||
             ((side0 < 0.0f) && (side1 < 0.0f)));
}

/**************************************************************************\
*
* Function Description:
*
*   TRUE if two edges of the polygon that do not share a point cross
*   (70dfdb7c).
*
\**************************************************************************/

static BOOL
IsSelfIntersecting(
    const DpPath *path
    )
{
    const GpPointF *points = path->GetPathPoints();
    INT             count  = path->GetPointCount();
    GpPointF        closingEdge[2];

    closingEdge[0] = points[0];
    closingEdge[1] = points[count - 1];

    for (INT i = 0; i < count - 2; i++)
    {
        for (INT j = i + 2; j < count - 1; j++)
        {
            if (SegmentsIntersect(&points[i], &points[j]))
            {
                return TRUE;
            }
        }

        if ((i != 0) && SegmentsIntersect(&points[i], closingEdge))
        {
            return TRUE;
        }
    }

    return FALSE;
}

/**************************************************************************\
*
* Function Description:
*
*   The convexity test of a path not flagged Convex (70dfdc1c). The SP1
*   binary compares the cross product of the closing edge with that of
*   the first two points on every pass of its loop, so only those turns
*   are compared; done the same way here.
*
\**************************************************************************/

static BOOL
IsConvexPolygon(
    const DpPath *path
    )
{
    if (IsSelfIntersecting(path))
    {
        return FALSE;
    }

    const GpPointF *points = path->GetPathPoints();
    INT             count  = path->GetPointCount();

    REAL sign = points[count - 1].Y * points[0].X -
                points[count - 1].X * points[0].Y;

    for (INT i = 0; i < count - 1; i++)
    {
        REAL cross = points[1].X * points[0].Y - points[1].Y * points[0].X;

        if (sign == 0.0f)
        {
            sign = cross;
        }
        else if (cross != 0.0f)
        {
            if (((sign > 0.0f) && (cross < 0.0f)) ||
                ((sign < 0.0f) && (cross > 0.0f)))
            {
                return FALSE;
            }
        }
    }

    return TRUE;
}

/**************************************************************************\
*
* Function Description:
*
*   Sends the points of the path, transformed to the screen of the
*   device, as one primitive of the solid color.
*
\**************************************************************************/

VOID
DriverD3D::DrawPrimitive(
    DpContext *         context,
    const DpPath *      path,
    ARGB                argb,
    D3DPRIMITIVETYPE    primitiveType,
    DWORD               flags
    )
{
    D3DTLVERTEX     vertices[D3D_MAX_POINTS];
    REAL            m[6];
    INT             count  = path->GetPointCount();
    const GpPointF *points = path->GetPathPoints();

    context->WorldToDevice.GetMatrix(m);

    m[4] += TOREAL(Origin.x - Device->ScreenOffsetX);
    m[5] += TOREAL(Origin.y - Device->ScreenOffsetY);

    D3DDevice->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE,
                              ((argb & ALPHA_MASK) == ALPHA_MASK) ? FALSE : TRUE);

    for (INT i = 0; i < count; i++)
    {
        vertices[i].sx       = m[0] * points[i].X + m[2] * points[i].Y + m[4];
        vertices[i].sy       = m[1] * points[i].X + m[3] * points[i].Y + m[5];
        vertices[i].sz       = 0.0f;
        vertices[i].rhw      = 1.0f;
        vertices[i].color    = argb;
        vertices[i].specular = 0;
        vertices[i].tu       = 0.0f;
        vertices[i].tv       = 0.0f;
    }

    D3DDevice->BeginScene();
    D3DDevice->DrawPrimitive(primitiveType, D3DFVF_TLVERTEX, vertices,
                             count, flags);
    D3DDevice->EndScene();
}

// One pixel wide solid polylines as a line strip (70dfde99).

GpStatus
DriverD3D::StrokePath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpPen *       pen
    )
{
    if (SetupRenderTarget(surface))
    {
        const DpBrush *brush = pen->Brush;

        if ((context->AntiAliasMode == 0) &&
            !path->HasCurve() &&
            !pen->HasTransform() &&
            (brush->Type == BrushTypeSolidColor) &&
            (context->VisibleClip.GetRectVisibility(drawBounds->X,
                                                    drawBounds->Y,
                                                    drawBounds->GetRight(),
                                                    drawBounds->GetBottom())
                == DpRegion::TotallyVisible) &&
            IsOnePixelWidePen(pen, context, context->GetDpiX(),
                              context->GetDpiY()) &&
            (pen->DashStyle == DashStyleSolid) &&
            (path->GetPointCount() < D3D_MAX_POINTS) &&
            GetDCOrigin(context))
        {
            surface->Flush(FlushIntentionFlush);

            DrawPrimitive(context, path, brush->SolidColor.GetValue(),
                          D3DPT_LINESTRIP, D3DDP_WAIT);

            D3DStrokePathCalls++;

            return Ok;
        }
    }

    D3DStrokePathFallbacks++;

    return DpDriver::StrokePath(context, surface, drawBounds, path, pen);
}

GpStatus
DriverD3D::FillRects(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    INT                 numRects,
    const GpRectF *     rects,
    const DpBrush *     brush
    )
{
    return DpDriver::FillRects(context, surface, drawBounds, numRects,
                               rects, brush);
}

// Solid convex polygons as a triangle fan (70dfdcb1).

GpStatus
DriverD3D::FillPath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpBrush *     brush
    )
{
    if (SetupRenderTarget(surface) &&
        (brush->Type == BrushTypeSolidColor) &&
        (context->AntiAliasMode == 0) &&
        (context->VisibleClip.GetRectVisibility(drawBounds->X,
                                                drawBounds->Y,
                                                drawBounds->GetRight(),
                                                drawBounds->GetBottom())
            == DpRegion::TotallyVisible) &&
        !path->HasCurve() &&
        (path->GetSubpathCount() == 1) &&
        (path->GetPointCount() <= D3D_MAX_POINTS) &&
        (path->IsConvex() || IsConvexPolygon(path)) &&
        GetDCOrigin(context))
    {
        surface->Flush(FlushIntentionFlush);

        DrawPrimitive(context, path, brush->SolidColor.GetValue(),
                      D3DPT_TRIANGLEFAN, D3DDP_WAIT | D3DDP_DONOTCLIP);

        D3DFillPathCalls++;

        return Ok;
    }

    D3DFillPathFallbacks++;

    return DpDriver::FillPath(context, surface, drawBounds, path, brush);
}

GpStatus
DriverD3D::FillRegion(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpRegion *    region,
    const DpBrush *     brush
    )
{
    return DpDriver::FillRegion(context, surface, drawBounds, region, brush);
}
