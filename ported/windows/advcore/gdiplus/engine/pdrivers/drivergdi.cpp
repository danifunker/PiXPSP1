/**************************************************************************\
*
* drivergdi.cpp
*
*   DriverGdi: the driver of surfaces that GDI+ reaches through an HDC
*   (Globals::GdiDriver, the desktop on systems without multimonitor
*   APIs, and one per monitor under DriverMulti). Opaque solid fills of
*   rectangles, rectangular paths and regions go to GDI (PatBlt, FillRgn);
*   everything else is rendered by DpDriver.
*
*   engine\PDrivers is missing from the XP and 2003 trees: reconstructed
*   from the x86 XP SP1 gdiplus.dll (vtable 70d56710, ctor 70d39bd5).
*
\**************************************************************************/

#include "precomp.hpp"

// TRUE if the color is one of the 20 static colors of the system palette
// (70dfe099).

static BOOL
IsSystemPaletteColor(
    COLORREF color
    )
{
    for (INT i = 0; i < 20; i++)
    {
        if (color == Globals::SystemColors[i])
        {
            return TRUE;
        }
    }

    return FALSE;
}

DriverGdi::DriverGdi(
    GpDevice *device
    )
{
    IsLockable = FALSE;
    ClipUniqueness = -1;
    ClipRegion = NULL;
    Device = device;
    SetValid(TRUE);
}

DriverGdi::~DriverGdi()
{
    if (ClipRegion != NULL)
    {
        DeleteObject(ClipRegion);
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Re-reads the system palette of a palettized display into the device's
*   color palette and the color table of its DIB section (70dfe0bb).
*
\**************************************************************************/

VOID
DriverGdi::PaletteChangeNotification()
{
    if ((Device == NULL) || (Device->DeviceHdc == NULL))
    {
        return;
    }

    if (GetDeviceCaps(Device->DeviceHdc, BITSPIXEL) > 8)
    {
        return;
    }

    if (Device->Palette == NULL)
    {
        Device->Palette = (ColorPalette *)
            GpMalloc(sizeof(ColorPalette) + 256 * sizeof(ARGB));

        if (Device->Palette == NULL)
        {
            return;
        }
    }

    INT numColors = 1 << (GetDeviceCaps(Device->DeviceHdc, PLANES) *
                          GetDeviceCaps(Device->DeviceHdc, BITSPIXEL));

    PALETTEENTRY palEntries[256];
    RGBQUAD      rgbQuads[256];

    GetSystemPaletteEntries(Device->DeviceHdc, 0, 256, palEntries);

    Device->Palette->Count = numColors;

    for (INT i = 0; i < numColors; i++)
    {
        Device->Palette->Entries[i] = GpColor::MakeARGB(255,
                                               palEntries[i].peRed,
                                               palEntries[i].peGreen,
                                               palEntries[i].peBlue);

        rgbQuads[i].rgbRed      = palEntries[i].peRed;
        rgbQuads[i].rgbGreen    = palEntries[i].peGreen;
        rgbQuads[i].rgbBlue     = palEntries[i].peBlue;
        rgbQuads[i].rgbReserved = 0;
    }

    if (Device->DIBSectionHdc != NULL)
    {
        SetDIBColorTable(Device->DIBSectionHdc, 0, numColors, rgbQuads);
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Flushes the surface; for a synchronous flush, GetPixel makes GDI
*   finish its batch (70d04b2c).
*
\**************************************************************************/

VOID
DriverGdi::Flush(
    GpDevice           *device,
    DpBitmap           *surface,
    GpFlushIntention    intention
    )
{
    surface->Flush(intention);

    if (intention == FlushIntentionSync)
    {
        GetPixel(device->DeviceHdc, 0, 0);
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Clips the HDC to the visible clip, keeping the HRGN of the last visible
*   clip (by its uniqueness) for the next calls (70d05d36).
*   usePathClipping is left as it is.
*
\**************************************************************************/

VOID
DriverGdi::SetupClipping(
    HDC                 hdc,
    DpContext *         context,
    const GpRect *      drawBounds,
    BOOL &              isClip,
    BOOL &              usePathClipping,
    BOOL                forceClipping
    )
{
    DpClipRegion *clipRegion = &(context->VisibleClip);

    isClip = FALSE;

    if (!forceClipping &&
        (clipRegion->GetRectVisibility(drawBounds->X,
                                       drawBounds->Y,
                                       drawBounds->GetRight(),
                                       drawBounds->GetBottom())
            == DpRegion::TotallyVisible))
    {
        return;
    }

    if ((clipRegion->GetUniqueness() != ClipUniqueness) ||
        (ClipRegion == NULL))
    {
        if (ClipRegion != NULL)
        {
            DeleteObject(ClipRegion);
        }

        ClipUniqueness = clipRegion->GetUniqueness();
        ClipRegion = clipRegion->GetHRgn();

        if (ClipRegion == NULL)
        {
            return;
        }
    }

    SaveDC(hdc);
    ExtSelectClipRgn(hdc, ClipRegion, RGN_AND);
    isClip = TRUE;
}

/**************************************************************************\
*
* Function Description:
*
*   TRUE if GDI can draw the color as GDI+ would: opaque, and on a
*   palettized display one of the static colors or (with a palette map
*   that is not VGA only) a color of the 6x6x6 halftone cube (70d04472).
*
\**************************************************************************/

BOOL
DriverGdi::IsSolidColorForGdi(
    DpContext * context,
    ARGB        argb
    )
{
    if ((argb & ALPHA_MASK) != ALPHA_MASK)
    {
        return FALSE;
    }

    if (Device->Palette == NULL)
    {
        return TRUE;
    }

    INT red   = (argb >> RED_SHIFT) & 0xff;
    INT green = (argb >> GREEN_SHIFT) & 0xff;
    INT blue  = (argb >> BLUE_SHIFT) & 0xff;

    if (IsSystemPaletteColor(RGB(red, green, blue)))
    {
        return TRUE;
    }

    if ((context->PaletteMap != NULL) &&
        !context->PaletteMap->IsVGAOnly() &&
        ((red % 0x33) == 0) &&
        ((green % 0x33) == 0) &&
        ((blue % 0x33) == 0))
    {
        return TRUE;
    }

    return FALSE;
}

// The solid GDI brush of the color, from the cache (70d05fd2).

HBRUSH
DriverGdi::GetSolidBrush(
    COLORREF    color
    )
{
    CachedBrush.Set(color, FALSE, TRUE);
    return CachedBrush.GetGdiBrush();
}

GpStatus
DriverGdi::StrokePath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpPen *       pen
    )
{
    return DpDriver::StrokePath(context, surface, drawBounds, path, pen);
}

/**************************************************************************\
*
* Function Description:
*
*   Opaque solid rectangles with PatBlt (70d04b47).
*
\**************************************************************************/

GpStatus
DriverGdi::FillRects(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    INT                 numRects,
    const GpRectF *     rects,
    const DpBrush *     brush
    )
{
    if ((brush->Type == BrushTypeSolidColor) &&
        IsSolidColorForGdi(context, brush->SolidColor.GetValue()))
    {
        ConvertRectFToGdi gdiRects(rects, numRects, &context->WorldToDevice, NULL);

        if (gdiRects.IsValid())
        {
            if ((gdiRects.Bounds.Width <= 0) || (gdiRects.Bounds.Height <= 0))
            {
                return Ok;
            }

            HBRUSH hbr = GetSolidBrush(brush->SolidColor.ToCOLORREF());
            HDC    hdc = context->GetHdc(surface);

            if (hdc != NULL)
            {
                BOOL isClip;
                BOOL usePathClipping = FALSE;

                SetupClipping(hdc, context, drawBounds, isClip,
                              usePathClipping, FALSE);

                BOOL success = gdiRects.Fill(hdc, hbr, PATCOPY);

                RestoreClipping(hdc, isClip, usePathClipping);

                context->ReleaseHdc(hdc, NULL);

                return success ? Ok : GenericError;
            }
        }
    }

    return DpDriver::FillRects(context, surface, drawBounds, numRects,
                               rects, brush);
}

/**************************************************************************\
*
* Function Description:
*
*   A path that is a rectangle in device space, filled with PatBlt. Under
*   antialiasing the rectangle must cover whole pixels as the rasterizer
*   would. Returns FALSE when the path does not qualify (70d135a1). Once
*   it qualifies the result is TRUE, drawn or not, as in the binary.
*
\**************************************************************************/

BOOL
DriverGdi::FillRectanglePath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpBrush *     brush
    )
{
    GpRectF rect(0.0f, 0.0f, 0.0f, 0.0f);

    if (!path->IsRectangle(&context->WorldToDevice, &rect))
    {
        return FALSE;
    }

    if ((rect.Width < 4.0f) ||
        (rect.Height < 4.0f) ||
        (rect.Width * rect.Height <= 4096.0f))
    {
        return FALSE;
    }

    REAL left, top, right, bottom;

    if (context->AntiAliasMode)
    {
        left   = TOREAL(GpFix4Ceiling(GpRealToFix4(rect.X) + FIX4_HALF)) - 0.5f;
        top    = TOREAL(GpFix4Ceiling(GpRealToFix4(rect.Y) + FIX4_HALF)) - 0.5f;
        right  = TOREAL(GpFix4Round(GpRealToFix4(rect.X + rect.Width))) - 0.5f;
        bottom = TOREAL(GpFix4Round(GpRealToFix4(rect.Y + rect.Height))) - 0.5f;

        if (!(REALABS(left - rect.X) <= REAL_EPSILON) ||
            !(REALABS(right - (rect.X + rect.Width)) <= REAL_EPSILON) ||
            !(REALABS(top - rect.Y) <= REAL_EPSILON) ||
            !(REALABS(bottom - (rect.Y + rect.Height)) <= REAL_EPSILON))
        {
            return FALSE;
        }
    }
    else
    {
        left   = rect.X;
        top    = rect.Y;
        right  = rect.X + rect.Width;
        bottom = rect.Y + rect.Height;
    }

    GpRectF  deviceRect(left, top, right - left, bottom - top);
    GpMatrix identity;

    ConvertRectFToGdi gdiRect(&deviceRect, 1, &identity, NULL);

    if (gdiRect.IsValid())
    {
        HBRUSH hbr = GetSolidBrush(brush->SolidColor.ToCOLORREF());
        HDC    hdc = context->GetHdc(surface);

        if (hdc != NULL)
        {
            BOOL isClip;
            BOOL usePathClipping = FALSE;

            SetupClipping(hdc, context, drawBounds, isClip,
                          usePathClipping, FALSE);

            gdiRect.Fill(hdc, hbr, PATCOPY);

            RestoreClipping(hdc, isClip, usePathClipping);

            context->ReleaseHdc(hdc, NULL);
        }
    }

    return TRUE;
}

GpStatus
DriverGdi::FillPath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpBrush *     brush
    )
{
    if ((brush->Type == BrushTypeSolidColor) &&
        IsSolidColorForGdi(context, brush->SolidColor.GetValue()) &&
        FillRectanglePath(context, surface, drawBounds, path, brush))
    {
        return Ok;
    }

    return DpDriver::FillPath(context, surface, drawBounds, path, brush);
}

/**************************************************************************\
*
* Function Description:
*
*   Opaque solid regions with FillRgn; an infinite region is first cut to
*   the bounds of the visible clip (70d4a500).
*
\**************************************************************************/

GpStatus
DriverGdi::FillRegion(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpRegion *    region,
    const DpBrush *     brush
    )
{
    if ((brush->Type == BrushTypeSolidColor) &&
        IsSolidColorForGdi(context, brush->SolidColor.GetValue()))
    {
        DpRegion boundedRegion(FALSE);
        GpRect   clipBounds;

        if (region->IsInfinite())
        {
            context->VisibleClip.GetBounds(&clipBounds);

            boundedRegion.Set(clipBounds.X, clipBounds.Y,
                              clipBounds.Width, clipBounds.Height);

            region = &boundedRegion;
            drawBounds = &clipBounds;
        }

        if (region->IsEmpty())
        {
            return Ok;
        }

        ConvertRegionToGdi gdiRegion(region);

        if (gdiRegion.IsValid())
        {
            HBRUSH hbr = GetSolidBrush(brush->SolidColor.ToCOLORREF());
            HDC    hdc = context->GetHdc(surface);

            if (hdc != NULL)
            {
                BOOL isClip;
                BOOL usePathClipping = FALSE;

                SetupClipping(hdc, context, drawBounds, isClip,
                              usePathClipping, FALSE);

                BOOL success = gdiRegion.Fill(hdc, hbr);

                RestoreClipping(hdc, isClip, usePathClipping);

                context->ReleaseHdc(hdc, NULL);

                return success ? Ok : GenericError;
            }
        }
    }

    return DpDriver::FillRegion(context, surface, drawBounds, region, brush);
}

GpStatus
DriverGdi::DrawImage(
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
    return DpDriver::DrawImage(context, srcSurface, dstSurface, drawBounds,
                               imgAttributes, numPoints, dstPoints, srcRect,
                               flags);
}
