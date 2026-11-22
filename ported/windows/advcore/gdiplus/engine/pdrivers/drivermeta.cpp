/**************************************************************************\
*
* drivermeta.cpp
*
*   DriverMeta: the driver that turns drawing into GDI calls, used to
*   record the down-level (EMF) part of metafiles (Globals::MetaDriver)
*   and, with ForScreen set, for the monitors of a Terminal Server session
*   (DriverMulti). Solid, hatch and (as bitmaps or bands of solid color)
*   other brushes become GDI brushes; transparency is approximated by
*   XOR-AND-XOR with a coverage pattern; images become StretchDIBits.
*
*   engine\PDrivers is missing from the XP and 2003 trees: reconstructed
*   from the x86 XP SP1 gdiplus.dll (vtable 70d569a0, ctor 70d39b69).
*
\**************************************************************************/

#include "precomp.hpp"

// The 1bpp patterns of the 53 hatch styles, top row first (the SP1 binary's
// table at 70d85118).

static const BYTE HatchPatterns1bpp[HatchStyleTotal][8] =
{
    { 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 },
    { 0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01 },
    { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80 },
    { 0xff, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 },
    { 0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81 },
    { 0x80, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00 },
    { 0x80, 0x00, 0x08, 0x00, 0x80, 0x00, 0x08, 0x00 },
    { 0x88, 0x00, 0x22, 0x00, 0x88, 0x00, 0x22, 0x00 },
    { 0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22 },
    { 0xaa, 0x44, 0xaa, 0x11, 0xaa, 0x44, 0xaa, 0x11 },
    { 0xaa, 0x55, 0xaa, 0x51, 0xaa, 0x55, 0xaa, 0x15 },
    { 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55 },
    { 0xee, 0x55, 0xbb, 0x55, 0xee, 0x55, 0xbb, 0x55 },
    { 0x77, 0xdd, 0x77, 0xdd, 0x77, 0xdd, 0x77, 0xdd },
    { 0x77, 0xff, 0xdd, 0xff, 0x77, 0xff, 0xdd, 0xff },
    { 0xef, 0xff, 0xfe, 0xff, 0xef, 0xff, 0xfe, 0xff },
    { 0xff, 0xff, 0xff, 0xf7, 0xff, 0xff, 0xff, 0x7f },
    { 0x88, 0x44, 0x22, 0x11, 0x88, 0x44, 0x22, 0x11 },
    { 0x11, 0x22, 0x44, 0x88, 0x11, 0x22, 0x44, 0x88 },
    { 0xcc, 0x66, 0x33, 0x99, 0xcc, 0x66, 0x33, 0x99 },
    { 0x33, 0x66, 0xcc, 0x99, 0x33, 0x66, 0xcc, 0x99 },
    { 0xc1, 0xe0, 0x70, 0x38, 0x1c, 0x0e, 0x07, 0x83 },
    { 0x83, 0x07, 0x0e, 0x1c, 0x38, 0x70, 0xe0, 0xc1 },
    { 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88 },
    { 0xff, 0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00 },
    { 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55 },
    { 0xff, 0x00, 0xff, 0x00, 0xff, 0x00, 0xff, 0x00 },
    { 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc },
    { 0xff, 0xff, 0x00, 0x00, 0xff, 0xff, 0x00, 0x00 },
    { 0x00, 0x00, 0x88, 0x44, 0x22, 0x11, 0x00, 0x00 },
    { 0x00, 0x00, 0x11, 0x22, 0x44, 0x88, 0x00, 0x00 },
    { 0xf0, 0x00, 0x00, 0x00, 0x0f, 0x00, 0x00, 0x00 },
    { 0x80, 0x80, 0x80, 0x80, 0x08, 0x08, 0x08, 0x08 },
    { 0x80, 0x08, 0x40, 0x02, 0x10, 0x01, 0x20, 0x04 },
    { 0xb1, 0x30, 0x03, 0x1b, 0xd8, 0xc0, 0x0c, 0x8d },
    { 0x81, 0x42, 0x24, 0x18, 0x81, 0x42, 0x24, 0x18 },
    { 0x00, 0x18, 0x25, 0xc0, 0x00, 0x18, 0x25, 0xc0 },
    { 0x01, 0x02, 0x04, 0x08, 0x18, 0x24, 0x42, 0x81 },
    { 0xff, 0x80, 0x80, 0x80, 0xff, 0x08, 0x08, 0x08 },
    { 0x88, 0x54, 0x22, 0x45, 0x88, 0x14, 0x22, 0x51 },
    { 0xaa, 0x55, 0xaa, 0x55, 0xf0, 0xf0, 0xf0, 0xf0 },
    { 0x00, 0x10, 0x08, 0x10, 0x00, 0x80, 0x01, 0x80 },
    { 0xaa, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x00 },
    { 0x80, 0x00, 0x22, 0x00, 0x08, 0x00, 0x22, 0x00 },
    { 0x03, 0x84, 0x48, 0x30, 0x0c, 0x02, 0x01, 0x01 },
    { 0xff, 0x66, 0xff, 0x99, 0xff, 0x66, 0xff, 0x99 },
    { 0x77, 0x89, 0x8f, 0x8f, 0x77, 0x98, 0xf8, 0xf8 },
    { 0xff, 0x88, 0x88, 0x88, 0xff, 0x88, 0x88, 0x88 },
    { 0x99, 0x66, 0x66, 0x99, 0x99, 0x66, 0x66, 0x99 },
    { 0xf0, 0xf0, 0xf0, 0xf0, 0x0f, 0x0f, 0x0f, 0x0f },
    { 0x82, 0x44, 0x28, 0x10, 0x28, 0x44, 0x82, 0x01 },
    { 0x10, 0x38, 0x7c, 0xfe, 0x7c, 0x38, 0x10, 0x00 },
};

// TRUE if the color (alpha aside) is one of the 20 static colors of the
// system palette (70dfbb6a).

static BOOL
IsSystemColor(
    ARGB    argb
    )
{
    COLORREF color = RGB((argb >> RED_SHIFT) & 0xff,
                         (argb >> GREEN_SHIFT) & 0xff,
                         (argb >> BLUE_SHIFT) & 0xff);

    for (INT i = 0; i < 20; i++)
    {
        if (color == Globals::SystemColors[i])
        {
            return TRUE;
        }
    }

    return FALSE;
}

// Halves the larger side to 512 and scales the smaller one alike, keeping
// it at least 256 when it was larger than that (70dfbb2e).

static VOID
LimitBitmapSize(
    INT *   largerSide,
    INT *   smallerSide
    )
{
    REAL scale = 512.0f / TOREAL(*largerSide);

    *largerSide = 512;

    if (*smallerSide > 256)
    {
        *smallerSide = GpRound(scale * (*smallerSide));

        if (*smallerSide < 256)
        {
            *smallerSide = 256;
        }
    }
}

DriverMeta::DriverMeta(
    GpDevice *  device,
    BOOL        forScreen
    )
{
    IsLockable = FALSE;
    Device = device;
    ForScreen = forScreen;
    SetValid(TRUE);
}

DriverMeta::~DriverMeta()
{
}

/**************************************************************************\
*
* Function Description:
*
*   TRUE if, drawing to a palettized screen with a halftone palette map,
*   the solid color of the brush is not a static color and must be
*   dithered.
*
\**************************************************************************/

BOOL
DriverMeta::NeedsDither(
    DpContext *         context,
    DpBitmap *          surface,
    const DpBrush *     brush
    )
{
    return ForScreen &&
           (GetPixelFormatSize(surface->PixelFormat) <= 8) &&
           (context->PaletteMap != NULL) &&
           !context->PaletteMap->IsVGAOnly() &&
           !IsSystemColor(brush->SolidColor.GetValue());
}

/**************************************************************************\
*
* Function Description:
*
*   The GDI brush of a solid or hatch brush, with its alpha; NULL for the
*   other brushes (and for hatches that are partly transparent), which
*   the caller draws as a bitmap or approximates (70d1fc90).
*   *created is TRUE when the caller must delete the brush.
*
\**************************************************************************/

HBRUSH
DriverMeta::GetBrush(
    const DpBrush *     brush,
    INT *               alpha,
    BOOL *              created,
    BOOL                dither
    )
{
    if (brush->Type == BrushTypeSolidColor)
    {
        *created = FALSE;

        INT brushAlpha = brush->SolidColor.GetAlpha();

        if (brushAlpha < 2)
        {
            *alpha = 0;
            return (HBRUSH) GetStockObject(NULL_BRUSH);
        }

        *alpha = brushAlpha;

        CachedBrush.Set(ToCOLORREF(brush), dither, FALSE);
        return CachedBrush.GetGdiBrush();
    }

    if (brush->Type == BrushTypeHatchFill)
    {
        BYTE foreAlpha = brush->Colors[0].GetAlpha();
        BYTE backAlpha = brush->Colors[1].GetAlpha();

        if ((foreAlpha > 0xfd) && (backAlpha > 0xfd))
        {
            *created = TRUE;
            *alpha = 0xff;

            INT style = brush->Style;

            if ((style < HatchStyleMin) || (style > HatchStyleMax))
            {
                style = 12;
            }

            struct
            {
                BITMAPINFOHEADER bmiHeader;
                RGBQUAD          bmiColors[2];
                DWORD            bits[8];
            } pattern;

            GpMemset(&pattern, 0, sizeof(pattern));

            pattern.bmiHeader.biSize     = sizeof(BITMAPINFOHEADER);
            pattern.bmiHeader.biWidth    = 8;
            pattern.bmiHeader.biHeight   = 8;
            pattern.bmiHeader.biPlanes   = 1;
            pattern.bmiHeader.biBitCount = 1;

            ARGB backColor = brush->Colors[1].GetValue();
            ARGB foreColor = brush->Colors[0].GetValue();

            pattern.bmiColors[0].rgbRed   = (BYTE)(backColor >> RED_SHIFT);
            pattern.bmiColors[0].rgbGreen = (BYTE)(backColor >> GREEN_SHIFT);
            pattern.bmiColors[0].rgbBlue  = (BYTE)(backColor >> BLUE_SHIFT);
            pattern.bmiColors[1].rgbRed   = (BYTE)(foreColor >> RED_SHIFT);
            pattern.bmiColors[1].rgbGreen = (BYTE)(foreColor >> GREEN_SHIFT);
            pattern.bmiColors[1].rgbBlue  = (BYTE)(foreColor >> BLUE_SHIFT);

            // bottom-up DIB

            for (INT i = 0; i < 8; i++)
            {
                pattern.bits[i] = HatchPatterns1bpp[style][7 - i];
            }

            return CreateDIBPatternBrushPt(&pattern, DIB_RGB_COLORS);
        }

        if ((foreAlpha < 2) && (backAlpha < 2))
        {
            *created = FALSE;
            *alpha = 0;
            return (HBRUSH) GetStockObject(NULL_BRUSH);
        }
    }

    *created = FALSE;
    *alpha = 0xff;

    return NULL;
}

// The coverage pattern brush of the alpha (70d1fa8a).

HBRUSH
DriverMeta::GetAlphaBrush(
    INT     alpha,
    BOOL    newPattern
    )
{
    AlphaBrush.Set(alpha, newPattern, FALSE);
    return AlphaBrush.GetGdiBrush();
}

/**************************************************************************\
*
* Function Description:
*
*   Fills with a brush GDI has no brush for (70dfbff3). Horizontal and
*   vertical linear gradients become bands of solid color (a band ends
*   where a channel changes by the tolerance or more); other brushes are
*   rendered to a bitmap (at most the metafile rasterization limit DPI and,
*   for metafiles, at most 512 pixels a side) sent with StretchDIBits.
*   clipPath, if any, is ANDed into the clipping.
*
\**************************************************************************/

GpStatus
DriverMeta::FillBrushBitmap(
    DpContext *         context,
    DpBitmap *          surface,
    const DpBrush *     brush,
    const GpRect *      drawBounds,
    ConvertPathToGdi *  clipPath,
    BOOL                dither
    )
{
    GpRect      bounds = *drawBounds;
    BOOL        isClip;
    BOOL        usePathClipping = TRUE;
    GpBrush *   gpBrush = GpBrush::GetBrush(brush);
    GpBitmap *  bitmap;
    GpStatus    status;
    HDC         hdc;
    BitmapData  bmpData;

    if (brush->Type == BrushTypeLinearGradient)
    {
        BOOL vertical;

        switch (gpBrush->GetSpecialGradientType(&context->WorldToDevice))
        {
        case GradientTypeHorizontal:
            vertical = FALSE;
            break;

        case GradientTypeVertical:
            vertical = TRUE;
            break;

        default:
            goto RenderBitmap;
        }

        // One row (vertical bands) or one column (horizontal bands)

        GpRect bitmapBounds = bounds;

        if (vertical)
        {
            bitmapBounds.Height = 1;
        }
        else
        {
            bitmapBounds.Width = 1;
        }

        status = GpBitmap::CreateBitmapAndFillWithBrush(context->FilterType,
                                                        context->PixelOffset,
                                                        &context->WorldToDevice,
                                                        &bitmapBounds,
                                                        gpBrush,
                                                        &bitmap,
                                                        PixelFormat32bppARGB);
        if (status != Ok)
        {
            return status;
        }

        status = GenericError;

        hdc = context->GetHdc(surface);

        if (hdc != NULL)
        {
            status = bitmap->LockBits(NULL, ImageLockModeRead,
                                      PixelFormat32bppARGB, &bmpData);

            if (status == Ok)
            {
                SetupClipping(hdc, context, drawBounds, isClip,
                              usePathClipping, FALSE);

                if (clipPath != NULL)
                {
                    if (!isClip)
                    {
                        SaveDC(hdc);
                        isClip = TRUE;
                    }

                    clipPath->AndClip(hdc);
                }

                BYTE *  pixel = (BYTE *) bmpData.Scan0;
                INT     prevBlue  = pixel[0];
                INT     prevGreen = pixel[1];
                INT     prevRed   = pixel[2];
                INT     prevAlpha = pixel[3];
                INT     blue      = prevBlue;
                INT     green     = prevGreen;
                INT     red       = prevRed;
                INT     alpha     = prevAlpha;
                UINT    runStart  = 0;
                UINT    count;
                INT     step;
                INT     tolerance = 2;
                GpRectF rect(0.0f, 0.0f, 0.0f, 0.0f);
                GpMatrix identity;

                HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));

                status = Ok;

                if (vertical)
                {
                    rect.Y      = TOREAL(drawBounds->Y);
                    rect.Height = TOREAL(drawBounds->Height);
                    step        = 4;
                    count       = bmpData.Width;

                    if (bounds.Width <= 128)
                    {
                        tolerance = 1;
                    }
                }
                else
                {
                    rect.X      = TOREAL(drawBounds->X);
                    rect.Width  = TOREAL(drawBounds->Width);
                    step        = bmpData.Stride;
                    count       = bmpData.Height;

                    if (bounds.Height <= 128)
                    {
                        tolerance = 1;
                    }
                }

                pixel += step;

                for (UINT i = 1; i <= count; i++)
                {
                    if (i == count)
                    {
                        // The last band, in the color last read.

                        prevGreen = green;
                        prevRed   = red;
                        prevBlue  = blue;
                        prevAlpha = alpha;
                    }
                    else
                    {
                        blue  = pixel[0];
                        green = pixel[1];
                        red   = pixel[2];
                        alpha = pixel[3];
                        pixel += step;

                        if ((abs(red - prevRed) < tolerance) &&
                            (abs(green - prevGreen) < tolerance) &&
                            (abs(blue - prevBlue) < tolerance) &&
                            (abs(alpha - prevAlpha) < tolerance))
                        {
                            continue;
                        }
                    }

                    if (prevAlpha >= 2)
                    {
                        if (vertical)
                        {
                            rect.X     = TOREAL(drawBounds->X + (INT) runStart);
                            rect.Width = TOREAL((INT)(i - runStart));
                        }
                        else
                        {
                            rect.Y      = TOREAL(drawBounds->Y + (INT) runStart);
                            rect.Height = TOREAL((INT)(i - runStart));
                        }

                        COLORREF color = RGB(prevRed, prevGreen, prevBlue);
                        HBRUSH   hbr = dither ? CreateHalftoneBrush(color)
                                              : CreateSolidBrush(color);

                        ConvertRectFToGdi gdiRect(&rect, 1, &identity, NULL);
                        HBRUSH            hbrAlpha;

                        if ((prevAlpha <= 0xfd) &&
                            ((hbrAlpha = GetAlphaBrush(prevAlpha, FALSE)) != NULL))
                        {
                            gdiRect.XorFill(hdc, hbr, hbrAlpha);
                        }
                        else
                        {
                            gdiRect.Fill(hdc, hbr, PATCOPY);
                        }

                        DeleteObject(hbr);
                    }

                    runStart  = i;
                    prevRed   = red;
                    prevGreen = green;
                    prevBlue  = blue;
                    prevAlpha = alpha;
                }

                SelectObject(hdc, oldPen);

                RestoreClipping(hdc, isClip, usePathClipping);

                // (the SP1 binary disposes of the bitmap with its bits
                // still locked; they are unlocked here)

                bitmap->UnlockBits(&bmpData);
            }

            context->ReleaseHdc(hdc, NULL);
        }

        bitmap->Dispose();

        return status;
    }

RenderBitmap:

    {
        BOOL        halfPixel = (context->PixelOffset == PixelOffsetModeHalf) ||
                                (context->PixelOffset == PixelOffsetModeHighQuality);
        GpRect      bitmapBounds = bounds;
        GpMatrix    xform(context->WorldToDevice);
        BOOL        scaled = FALSE;

        REAL dpi = (context->ContainerDpiX > context->ContainerDpiY) ?
                   context->ContainerDpiX : context->ContainerDpiY;
        REAL limit = context->MetafileRasterizationLimitDpi;

        if (dpi > limit)
        {
            REAL scale  = limit / dpi;
            INT  width  = GpRound(scale * bounds.Width);
            INT  height = GpRound(scale * bounds.Height);

            if ((width > 0) && (height > 0))
            {
                bounds.Width  = width;
                bounds.Height = height;
                scaled = TRUE;
            }
        }

        if ((gpBrush->GetBrushType() == BrushTypeTextureFill) &&
            ((GpTexture *) gpBrush)->IsPictureFill(&xform, &bounds))
        {
            Size size;

            size.Width  = 0;
            size.Height = 0;

            ((GpTexture *) gpBrush)->GetBitmapSize(&size);

            if (bounds.Width > size.Width)
            {
                bounds.Width = size.Width;
                scaled = TRUE;
            }

            if (bounds.Height > size.Height)
            {
                bounds.Height = size.Height;
                scaled = TRUE;
            }
        }

        if (!ForScreen &&
            ((bounds.Width > 512) || (bounds.Height > 512)))
        {
            if (bounds.Width >= bounds.Height)
            {
                LimitBitmapSize(&bounds.Width, &bounds.Height);
            }
            else
            {
                LimitBitmapSize(&bounds.Height, &bounds.Width);
            }

            scaled = TRUE;
        }

        if (scaled)
        {
            REAL scaleX = TOREAL(bounds.Width) / TOREAL(bitmapBounds.Width);
            REAL scaleY = TOREAL(bounds.Height) / TOREAL(bitmapBounds.Height);

            if (halfPixel)
            {
                halfPixel = FALSE;
                xform.Translate(0.5f - TOREAL(bitmapBounds.X),
                                0.5f - TOREAL(bitmapBounds.Y),
                                MatrixOrderAppend);
            }
            else
            {
                xform.Translate(-TOREAL(bitmapBounds.X),
                                -TOREAL(bitmapBounds.Y),
                                MatrixOrderAppend);
            }

            xform.Scale(scaleX, scaleY, MatrixOrderAppend);

            bounds.X = 0;
            bounds.Y = 0;
        }

        if (halfPixel)
        {
            xform.Translate(0.5f, 0.5f, MatrixOrderAppend);
        }

        status = GpBitmap::CreateBitmapAndFillWithBrush(context->FilterType,
                                                        PixelOffsetModeHalf,
                                                        &xform,
                                                        &bounds,
                                                        gpBrush,
                                                        &bitmap,
                                                        PixelFormat32bppARGB);
        if (status != Ok)
        {
            return status;
        }

        status = GenericError;

        hdc = context->GetHdc(surface);

        if (hdc != NULL)
        {
            SetupClipping(hdc, context, drawBounds, isClip, usePathClipping,
                          FALSE);

            if (clipPath != NULL)
            {
                if (!isClip)
                {
                    SaveDC(hdc);
                    isClip = TRUE;
                }

                clipPath->AndClip(hdc);
            }

            POINT dstPoints[3];

            dstPoints[0].x = bitmapBounds.X;
            dstPoints[0].y = bitmapBounds.Y;
            dstPoints[1].x = bitmapBounds.X + bitmapBounds.Width;
            dstPoints[1].y = bitmapBounds.Y;
            dstPoints[2].x = bitmapBounds.X;
            dstPoints[2].y = bitmapBounds.Y + bitmapBounds.Height;

            GpRect srcRect(0, 0, bounds.Width, bounds.Height);

            status = bitmap->LockBits(NULL, ImageLockModeRead,
                                      PixelFormat32bppARGB, &bmpData);

            if (status == Ok)
            {
                DpBitmap dpBitmap;

                bitmap->InitializeSurfaceForGdipBitmap(&dpBitmap,
                                                       bmpData.Width,
                                                       bmpData.Height);

                dpBitmap.Bits        = bmpData.Scan0;
                dpBitmap.Width       = bmpData.Width;
                dpBitmap.Height      = bmpData.Height;
                dpBitmap.NumBytes    = bmpData.Width * bmpData.Height * 4;
                dpBitmap.Delta       = bmpData.Stride;
                dpBitmap.PixelFormat = PixelFormat32bppARGB;

                if (bitmap->GetTransparencyHint(&dpBitmap.SurfaceTransparency) != Ok)
                {
                    dpBitmap.SurfaceTransparency = TransparencyUnknown;
                }

                ConvertBitmapToGdi gdiBitmap(hdc, &dpBitmap, &srcRect,
                                             UseAlphaMask | AllowScaling,
                                             -1, FALSE);

                status = GenericError;

                if (gdiBitmap.IsValid())
                {
                    if (gdiBitmap.IsTransparent() ||
                        gdiBitmap.StretchBlt(hdc, dstPoints, dither, SRCCOPY))
                    {
                        status = Ok;
                    }
                }

                bitmap->UnlockBits(&bmpData);
            }

            RestoreClipping(hdc, isClip, usePathClipping);

            context->ReleaseHdc(hdc, NULL);
        }

        bitmap->Dispose();

        return status;
    }
}

/**************************************************************************\
*
* Function Description:
*
*   An opaque solid pen whose GDI pen GDI cannot draw as GDI+ would: the
*   widened path (back in world space) is filled and outlined with a one
*   pixel pen of the brush (70dfbe2e).
*
\**************************************************************************/

GpStatus
DriverMeta::DrawWidenedPath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      widenedPath,
    const DpPen *       pen
    )
{
    GpStatus status = GenericError;

    ConvertPathToGdi gdiPath(widenedPath, &context->WorldToDevice,
                             ForFill | AllowNonOpaque |
                             (ForScreen ? 0 : AllowScaling),
                             drawBounds);

    if (!gdiPath.IsValid())
    {
        return status;
    }

    if ((gdiPath.Bounds.Width <= 0) || (gdiPath.Bounds.Height <= 0))
    {
        return Ok;
    }

    const DpBrush * brush = pen->Brush;
    INT             alpha;
    BOOL            created;
    HBRUSH          hbr = GetBrush(brush, &alpha, &created, FALSE);

    if (hbr == NULL)
    {
        CachedBrush.Set(ToCOLORREF(brush), FALSE, FALSE);
        hbr = CachedBrush.GetGdiBrush();
    }

    HDC hdc = context->GetHdc(surface);

    if (hdc == NULL)
    {
        return status;
    }

    REAL dpiX = (context->ContainerDpiX > 0.0f) ? context->ContainerDpiX
                                                : Globals::DesktopDpiX;

    DWORD flags = AllowNonOpaque | (ForScreen ? 0 : AllowScaling);

    DpPen outlinePen;

    outlinePen.InitDefaults();
    outlinePen.Brush = brush;
    outlinePen.Join  = LineJoinBevel;

    {
        ConvertPenToGdi gdiPen(hdc, &outlinePen, &context->WorldToDevice,
                               dpiX, flags, NULL, gdiPath.GetScale());

        outlinePen.Brush = NULL;

        if (gdiPen.IsValid())
        {
            BOOL isClip;
            BOOL usePathClipping = TRUE;

            SetupClipping(hdc, context, drawBounds, isClip,
                          usePathClipping, FALSE);

            if (gdiPath.DrawAndFill(hdc, hbr, gdiPen.GetGdiPen()))
            {
                status = Ok;
            }

            RestoreClipping(hdc, isClip, usePathClipping);
        }

        context->ReleaseHdc(hdc, NULL);
    }

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Opaque solid simple pens with a GDI pen; other pens through the
*   widened path, filled (70d1fe7c).
*
\**************************************************************************/

GpStatus
DriverMeta::StrokePath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpPen *       pen
    )
{
    const DpBrush * brush = pen->Brush;
    BOOL            opaqueSolid = FALSE;
    GpStatus        status;

    if ((brush->Type == BrushTypeSolidColor) &&
        (brush->SolidColor.GetAlpha() > 0xfd))
    {
        opaqueSolid = TRUE;

        if (pen->IsSimple() && !pen->IsCompound())
        {
            goto UseGdiPen;
        }
    }

    {
        DpPath *widenedPath = path->CreateWidenedPath(pen, context, FALSE);

        if (widenedPath != NULL)
        {
            if (widenedPath->IsValid())
            {
                GpMatrix deviceToWorld;

                context->GetDeviceToWorld(&deviceToWorld);
                widenedPath->Transform(&deviceToWorld);

                if (opaqueSolid && !ForScreen)
                {
                    status = DrawWidenedPath(context, surface, drawBounds,
                                             widenedPath, pen);
                }
                else
                {
                    status = FillPath(context, surface, drawBounds,
                                      widenedPath, pen->Brush);
                }

                delete widenedPath;

                return status;
            }

            delete widenedPath;
        }
    }

UseGdiPen:

    status = GenericError;

    HDC hdc = context->GetHdc(surface);

    DWORD flags = AllowNonOpaque | (ForScreen ? 0 : AllowScaling);

    if (hdc == NULL)
    {
        return status;
    }

    {
        ConvertPathToGdi gdiPath(path, &context->WorldToDevice, flags,
                                 drawBounds);

        if (gdiPath.IsValid())
        {
            REAL dpiX = (context->ContainerDpiX > 0.0f) ?
                        context->ContainerDpiX : Globals::DesktopDpiX;

            ConvertPenToGdi gdiPen(hdc, pen, &context->WorldToDevice, dpiX,
                                   flags, NULL, gdiPath.GetScale());

            if (gdiPen.IsValid())
            {
                if ((gdiPath.Bounds.Width > 0) && (gdiPath.Bounds.Height > 0))
                {
                    BOOL isClip;
                    BOOL usePathClipping = TRUE;

                    SetupClipping(hdc, context, drawBounds, isClip,
                                  usePathClipping, FALSE);

                    if (gdiPath.Draw(hdc, gdiPen.GetGdiPen()))
                    {
                        status = Ok;
                    }

                    RestoreClipping(hdc, isClip, usePathClipping);
                }
                else
                {
                    status = Ok;
                }
            }
        }

        context->ReleaseHdc(hdc, NULL);
    }

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Rectangles: several rectangles of a non-solid brush one at a time,
*   then PatBlt (70d1cc4f).
*
\**************************************************************************/

GpStatus
DriverMeta::FillRects(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    INT                 numRects,
    const GpRectF *     rects,
    const DpBrush *     brush
    )
{
    if ((numRects > 1) && (brush->Type != BrushTypeSolidColor))
    {
        do
        {
            FillRects(context, surface, drawBounds, 1, rects, brush);
            rects++;
            numRects--;
        } while (numRects > 1);
    }

    ConvertRectFToGdi gdiRects(rects, numRects, &context->WorldToDevice,
                               drawBounds);

    if (!gdiRects.IsValid())
    {
        return GenericError;
    }

    GpRect bounds = gdiRects.Bounds;

    if ((bounds.Width <= 0) || (bounds.Height <= 0))
    {
        return Ok;
    }

    BOOL    dither = NeedsDither(context, surface, brush);
    INT     alpha;
    BOOL    created;
    HBRUSH  hbr = GetBrush(brush, &alpha, &created, dither);

    if (hbr == NULL)
    {
        if (FillBrushBitmap(context, surface, brush, &bounds, NULL,
                            dither) == Ok)
        {
            return Ok;
        }
    }

    if (alpha < 2)
    {
        return Ok;
    }

    if (hbr == NULL)
    {
        CachedBrush.Set(ToCOLORREF(brush), dither, FALSE);
        hbr = CachedBrush.GetGdiBrush();
    }

    HDC hdc = context->GetHdc(surface);

    if (hdc == NULL)
    {
        return GenericError;
    }

    BOOL   isClip;
    BOOL   usePathClipping = TRUE;
    BOOL   success;
    HBRUSH hbrAlpha;

    SetupClipping(hdc, context, &gdiRects.Bounds, isClip, usePathClipping,
                  FALSE);

    if ((alpha <= 0xfd) &&
        ((hbrAlpha = GetAlphaBrush(alpha, TRUE)) != NULL))
    {
        success = gdiRects.XorFill(hdc, hbr, hbrAlpha);
    }
    else
    {
        success = gdiRects.Fill(hdc, hbr, PATCOPY);

        if (created)
        {
            DeleteObject(hbr);
        }
    }

    RestoreClipping(hdc, isClip, usePathClipping);

    context->ReleaseHdc(hdc, NULL);

    return success ? Ok : GenericError;
}

// Paths: Polygon/PolyPolygon or a GDI path, filled (70d1fd05).

GpStatus
DriverMeta::FillPath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpBrush *     brush
    )
{
    ConvertPathToGdi gdiPath(path, &context->WorldToDevice,
                             ForFill | AllowNonOpaque |
                             (ForScreen ? 0 : AllowScaling),
                             drawBounds);

    if (!gdiPath.IsValid())
    {
        return GenericError;
    }

    GpRect bounds = gdiPath.Bounds;

    if ((bounds.Width <= 0) || (bounds.Height <= 0))
    {
        return Ok;
    }

    BOOL    dither = NeedsDither(context, surface, brush);
    INT     alpha;
    BOOL    created;
    HBRUSH  hbr = GetBrush(brush, &alpha, &created, dither);

    if (hbr == NULL)
    {
        if (FillBrushBitmap(context, surface, brush, &bounds, &gdiPath,
                            dither) == Ok)
        {
            return Ok;
        }
    }

    if (alpha < 2)
    {
        return Ok;
    }

    if (hbr == NULL)
    {
        CachedBrush.Set(ToCOLORREF(brush), dither, FALSE);
        hbr = CachedBrush.GetGdiBrush();
    }

    HDC hdc = context->GetHdc(surface);

    if (hdc == NULL)
    {
        return GenericError;
    }

    BOOL   isClip;
    BOOL   usePathClipping = TRUE;
    BOOL   success;
    HBRUSH hbrAlpha;

    SetupClipping(hdc, context, &gdiPath.Bounds, isClip, usePathClipping,
                  FALSE);

    if ((alpha <= 0xfd) &&
        ((hbrAlpha = GetAlphaBrush(alpha, TRUE)) != NULL))
    {
        success = gdiPath.XorFill(hdc, hbr, hbrAlpha);
    }
    else
    {
        success = gdiPath.Fill(hdc, hbr);

        if (created)
        {
            DeleteObject(hbr);
        }
    }

    RestoreClipping(hdc, isClip, usePathClipping);

    context->ReleaseHdc(hdc, NULL);

    return success ? Ok : GenericError;
}

/**************************************************************************\
*
* Function Description:
*
*   Regions with FillRgn; for a screen the region is first cut to the
*   visible clip. A brush GDI has no brush for is drawn through the
*   region's path (70dfcfe4).
*
\**************************************************************************/

GpStatus
DriverMeta::FillRegion(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpRegion *    region,
    const DpBrush *     brush
    )
{
    DpRegion clippedRegion(FALSE);
    GpRect   bounds;

    if (ForScreen)
    {
        context->VisibleClip.GetBounds(&bounds);

        clippedRegion.Set(bounds.X, bounds.Y, bounds.Width, bounds.Height);
        clippedRegion.And(region);

        if (clippedRegion.IsValid())
        {
            region = &clippedRegion;
        }
    }

    region->GetBounds(&bounds);

    if (region->IsEmpty() || (bounds.Width <= 0) || (bounds.Height <= 0))
    {
        return Ok;
    }

    BOOL    dither = NeedsDither(context, surface, brush);
    INT     alpha;
    BOOL    created;
    HBRUSH  hbr = GetBrush(brush, &alpha, &created, dither);

    if (hbr == NULL)
    {
        GpPath path(region);

        if (path.IsValid())
        {
            GpMatrix         identity;
            ConvertPathToGdi gdiPath(&path, &identity, ForFill, NULL);

            if (gdiPath.IsValid())
            {
                GpRect pathBounds = bounds;

                if (FillBrushBitmap(context, surface, brush, &pathBounds,
                                    &gdiPath, dither) == Ok)
                {
                    return Ok;
                }
            }
        }
    }

    ConvertRegionToGdi gdiRegion(region);

    if (!gdiRegion.IsValid())
    {
        return GenericError;
    }

    if (alpha < 2)
    {
        return Ok;
    }

    if (hbr == NULL)
    {
        CachedBrush.Set(ToCOLORREF(brush), dither, FALSE);
        hbr = CachedBrush.GetGdiBrush();
    }

    HDC hdc = context->GetHdc(surface);

    if (hdc == NULL)
    {
        return GenericError;
    }

    BOOL   isClip;
    BOOL   usePathClipping = TRUE;
    BOOL   success;
    HBRUSH hbrAlpha;

    SetupClipping(hdc, context, &gdiRegion.Bounds, isClip, usePathClipping,
                  FALSE);

    if ((alpha <= 0xfd) &&
        ((hbrAlpha = GetAlphaBrush(alpha, TRUE)) != NULL))
    {
        success = gdiRegion.XorFill(hdc, hbr, hbrAlpha);
    }
    else
    {
        success = gdiRegion.Fill(hdc, hbr);

        if (created)
        {
            DeleteObject(hbr);
        }
    }

    RestoreClipping(hdc, isClip, usePathClipping);

    context->ReleaseHdc(hdc, NULL);

    return success ? Ok : GenericError;
}

/**************************************************************************\
*
* Function Description:
*
*   Images drawn to an axis-aligned rectangle with StretchDIBits; others
*   by DpDriver, after setting COLORONCOLOR stretching and widening the
*   metafile surface to the draw bounds (70dfbbae).
*
\**************************************************************************/

GpStatus
DriverMeta::DrawImage(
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
    if (context->WorldToDevice.IsTranslateScale() &&
        (numPoints == 3) &&
        (dstPoints[0].X == dstPoints[2].X) &&
        (dstPoints[0].Y == dstPoints[1].Y))
    {
        POINT gdiPoints[3];

        context->WorldToDevice.Transform(dstPoints, gdiPoints, 3);

        HDC hdc = context->GetHdc(dstSurface);

        if (hdc != NULL)
        {
            GpRectF src = *srcRect;
            LONG    swap;

            if (src.Width < 0.0f)
            {
                swap = gdiPoints[1].x;
                gdiPoints[1].x = gdiPoints[2].x;
                gdiPoints[2].x = swap;
                gdiPoints[0].x = swap;

                src.X += src.Width;
                src.Width = -src.Width;
            }

            if (src.Height < 0.0f)
            {
                swap = gdiPoints[2].y;
                gdiPoints[2].y = gdiPoints[1].y;
                gdiPoints[1].y = swap;
                gdiPoints[0].y = swap;

                src.Y += src.Height;
                src.Height = -src.Height;
            }

            GpRect srcRectI(GpRound(src.X), GpRound(src.Y),
                            GpRound(src.Width), GpRound(src.Height));

            if ((srcRectI.Width <= 0) || (srcRectI.Height <= 0))
            {
                context->ReleaseHdc(hdc, NULL);
                return Ok;
            }

            ConvertBitmapToGdi gdiBitmap(hdc, srcSurface, &srcRectI,
                                         UseAlphaMask | AllowScaling, -1,
                                         FALSE);

            if (gdiBitmap.IsValid())
            {
                if (gdiBitmap.IsTransparent())
                {
                    context->ReleaseHdc(hdc, NULL);
                    return Ok;
                }

                GpRect bounds;

                bounds.X = min(gdiPoints[0].x, gdiPoints[1].x);
                bounds.Y = min(gdiPoints[0].y, gdiPoints[2].y);
                bounds.Width  = max(gdiPoints[0].x, gdiPoints[1].x) - bounds.X + 1;
                bounds.Height = max(gdiPoints[0].y, gdiPoints[2].y) - bounds.Y + 1;

                BOOL isClip;
                BOOL usePathClipping = TRUE;

                SetupClipping(hdc, context, &bounds, isClip, usePathClipping,
                              FALSE);

                BOOL success = gdiBitmap.StretchBlt(hdc, gdiPoints, FALSE,
                                                    SRCCOPY);

                RestoreClipping(hdc, isClip, usePathClipping);

                context->ReleaseHdc(hdc, NULL);

                return success ? Ok : GenericError;
            }

            context->ReleaseHdc(hdc, NULL);
        }
    }

    dstSurface->Width = drawBounds->Width + 1;

    SetStretchBltMode(context->Hdc, COLORONCOLOR);

    return DpDriver::DrawImage(context, srcSurface, dstSurface, drawBounds,
                               imgAttributes, numPoints, dstPoints, srcRect,
                               flags);
}

GpStatus
DriverMeta::MoveBits(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const GpRect *      dstRect,
    const GpPoint *     srcPoint
    )
{
    return NotImplemented;
}

GpStatus
DriverMeta::Lock(
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    INT *               stride,
    VOID **             bits
    )
{
    return NotImplemented;
}

//--------------------------------------------------------------------------
// Text
//--------------------------------------------------------------------------

// The ANSI code page and charset of each ItemScript (the SP1 binary's table
// at 70e7ff98), for the conversions of the down-level text on Win9x.

static const struct
{
    UINT    CodePage;
    BYTE    Charset;
} ScriptCodePages[66] =               // ItemScript ScriptNone .. ScriptMirror
{
    {    0, 0x00 }, { 1252, 0x00 }, { 1252, 0x00 }, { 1253, 0xa1 },  //  0
    { 1251, 0xcc }, {    0, 0x00 }, { 1255, 0xb1 }, { 1256, 0xb2 },  //  4
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  //  8
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 12
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 16
    {  874, 0xde }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 20
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 24
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 28
    {    0, 0x00 }, {  950, 0x88 }, {  951, 0x88 }, {  949, 0x81 },  // 32
    {  949, 0x81 }, {  932, 0x80 }, {  932, 0x80 }, {  932, 0x80 },  // 36
    {  951, 0x80 }, {  936, 0x86 }, {    0, 0x00 }, {    0, 0x00 },  // 40
    { 1252, 0x00 }, { 1256, 0xb2 }, {  874, 0xde }, {    0, 0x00 },  // 44
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 48
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 52
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 56
    {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 }, {    0, 0x00 },  // 60
    { 1252, 0x00 }, { 1252, 0x00 },                                  // 64
};

// As in ddi\context.cpp (GetTextOutputHdc)

static const DOUBLE PI = 3.1415926535897932384626433832795;

// The far east ANSI code pages

static BOOL
IsFarEastCodePage(
    UINT    codePage
    )
{
    return (codePage == 932) || (codePage == 936) ||
           (codePage == 949) || (codePage == 950);
}

// TRUE if the context's current font has the charset (0xff: any)
// (70dfba91).

BOOL
DriverMeta::CharsetMatches(
    DpContext * context,
    BYTE        charset
    )
{
    if (charset == 0xff)
    {
        return TRUE;
    }

    LOGFONTA logFont;

    if (!GetObjectA(context->CurrentHFont, sizeof(logFont), &logFont))
    {
        return FALSE;
    }

    return (logFont.lfCharSet == charset);
}

/**************************************************************************\
*
* Function Description:
*
*   Characters with Globals::ExtTextOutFunction (W on NT, A on Win9x),
*   positioned by the glyph origins (70dfc853). Without a glyph map, runs
*   of characters on one baseline with their advances; with one, a single
*   call whose advances spread each cluster's glyph advances over its
*   characters, or else one call per cluster.
*
\**************************************************************************/

GpStatus
DriverMeta::DrawCharacters(
    HDC             hdc,
    const VOID *    string,
    INT             length,
    const UINT16 *  glyphs,
    INT             glyphCount,
    const UINT16 *  glyphMap,
    const PointF *  glyphOrigins,
    INT             angle,
    INT             edgeGlyphAdvance,
    BOOL            rightToLeft
    )
{
    if (Globals::ExtTextOutFunction == NULL)
    {
        return GenericError;
    }

    GpStatus status = Ok;
    INT      i;

    if (glyphMap == NULL)
    {
        INT *advances = (INT *) GpMalloc(length * sizeof(INT));

        if (advances == NULL)
        {
            return OutOfMemory;
        }

        advances[length - 1] = 0;

        i = 0;

        while (i < length)
        {
            INT  start = i;
            REAL y = glyphOrigins[i].Y;

            i++;

            while ((i < length) && (glyphOrigins[i].Y == y))
            {
                advances[i - 1] = GpRound(glyphOrigins[i].X - glyphOrigins[i - 1].X);
                i++;
            }

            if (i < length)
            {
                advances[i - 1] = GpRound(glyphOrigins[i].X - glyphOrigins[i - 1].X);
            }

            const VOID *run = Globals::IsNt ?
                              (const VOID *)((const WCHAR *) string + start) :
                              (const VOID *)((const CHAR *) string + start);

            if (!Globals::ExtTextOutFunction(hdc,
                                             GpRound(glyphOrigins[start].X),
                                             GpRound(glyphOrigins[start].Y),
                                             0,
                                             NULL,
                                             (LPCWSTR) run,
                                             i - start,
                                             &advances[start]))
            {
                status = Win32Error;
                break;
            }
        }

        GpFree(advances);

        return status;
    }

    if (angle == 0)
    {
        i = 1;

        while ((i < glyphCount) &&
               (abs(GpRound(glyphOrigins[i].Y - glyphOrigins[i - 1].Y)) == 0))
        {
            i++;
        }

        if (i == glyphCount)
        {
            // All on one baseline

            INT *advances = (INT *) GpMalloc(length * sizeof(INT));

            if (advances == NULL)
            {
                return OutOfMemory;
            }

            if (rightToLeft && !Globals::IsNt && (Globals::ACP == 1256))
            {
                // Arabic Win9x: the glyph advances in visual order

                INT k;
                INT j = 0;

                for (k = glyphCount - 1; k > 0; k--)
                {
                    advances[j++] = GpRound(glyphOrigins[k - 1].X - glyphOrigins[k].X);
                }

                for (k = glyphCount - 1; k < length; k++)
                {
                    advances[k] = 0;
                }
            }
            else
            {
                INT ci = 0;

                while (ci < length)
                {
                    INT glyph        = glyphMap[ci];
                    INT clusterStart = ci;

                    ci++;

                    while ((ci < length) && (glyphMap[ci] == glyph))
                    {
                        ci++;
                    }

                    INT nextGlyph = (ci < length) ? glyphMap[ci] : glyphCount;
                    INT width = 0;
                    INT k;

                    if (rightToLeft)
                    {
                        if (glyph == 0)
                        {
                            width = edgeGlyphAdvance;
                            glyph = 1;
                        }

                        for (k = glyph; k < nextGlyph; k++)
                        {
                            width += GpRound(glyphOrigins[k - 1].X - glyphOrigins[k].X);
                        }
                    }
                    else
                    {
                        if (nextGlyph > glyphCount - 1)
                        {
                            width = edgeGlyphAdvance;
                            nextGlyph = glyphCount - 1;
                        }

                        for (k = glyph; k < nextGlyph; k++)
                        {
                            width += GpRound(glyphOrigins[k + 1].X - glyphOrigins[k].X);
                        }
                    }

                    if (rightToLeft && !Globals::IsNt && (Globals::ACP == 1255))
                    {
                        // Hebrew Win9x: the advances in visual order

                        advances[length - clusterStart - 1] = width;

                        for (k = clusterStart + 1; k < ci; k++)
                        {
                            advances[length - k - 1] = 0;
                        }
                    }
                    else
                    {
                        INT n = ci - clusterStart;

                        if (n > 1)
                        {
                            INT share = width / n;

                            for (k = clusterStart; k < ci; k++)
                            {
                                advances[k] = share;
                                width -= share;
                            }

                            advances[ci - 1] += width;
                        }
                        else
                        {
                            advances[clusterStart] = width;
                        }
                    }
                }
            }

            const PointF *origin = rightToLeft ? &glyphOrigins[glyphCount - 1]
                                               : &glyphOrigins[0];

            if (!Globals::ExtTextOutFunction(hdc,
                                             GpRound(origin->X),
                                             GpRound(glyphOrigins[0].Y),
                                             rightToLeft ? ETO_RTLREADING : 0,
                                             NULL,
                                             (LPCWSTR) string,
                                             length,
                                             advances))
            {
                status = Win32Error;
            }

            GpFree(advances);

            return status;
        }
    }

    if (rightToLeft)
    {
        if (!Globals::ExtTextOutFunction(hdc,
                                         GpRound(glyphOrigins[glyphCount - 1].X),
                                         GpRound(glyphOrigins[glyphCount - 1].Y),
                                         ETO_RTLREADING,
                                         NULL,
                                         (LPCWSTR) string,
                                         length,
                                         NULL))
        {
            status = Win32Error;
        }

        return status;
    }

    // One call per cluster, at its glyph's origin; characters of
    // invisible glyphs (0xffff) are left out.

    i = 0;

    while (i < length)
    {
        while ((i < length) && (glyphs[glyphMap[i]] == 0xffff))
        {
            i++;
        }

        if (i >= length)
        {
            break;
        }

        INT glyph = glyphMap[i];
        INT start = i;

        do
        {
            i++;
        } while ((i < length) &&
                 (glyphMap[i] == glyph) &&
                 (glyphs[glyphMap[i]] != 0xffff));

        const VOID *run = Globals::IsNt ?
                          (const VOID *)((const WCHAR *) string + start) :
                          (const VOID *)((const CHAR *) string + start);

        if (!Globals::ExtTextOutFunction(hdc,
                                         GpRound(glyphOrigins[glyph].X),
                                         GpRound(glyphOrigins[glyph].Y),
                                         0,
                                         NULL,
                                         (LPCWSTR) run,
                                         i - start,
                                         NULL))
        {
            status = Win32Error;
            break;
        }
    }

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Far east ANSI text on Win9x with ExtTextOutA: on one baseline in one
*   call (a lead byte's trail gets no advance), else one character per
*   glyph origin (70dfcd10).
*
\**************************************************************************/

GpStatus
DriverMeta::DrawDBCSCharacters(
    HDC             hdc,
    const CHAR *    ansi,
    INT             ansiLength,
    INT             glyphCount,
    const UINT16 *  glyphMap,
    const PointF *  glyphOrigins,
    INT             angle,
    UINT            codePage
    )
{
    GpStatus status = Ok;
    INT      i;

    if ((glyphMap != NULL) && (angle == 0))
    {
        i = 1;

        while ((i < glyphCount) &&
               (abs(GpRound(glyphOrigins[i].Y - glyphOrigins[i - 1].Y)) == 0))
        {
            i++;
        }

        if (i == glyphCount)
        {
            INT *advances = (INT *) GpMalloc(ansiLength * sizeof(INT));

            if (advances == NULL)
            {
                return OutOfMemory;
            }

            INT j = 0;

            for (INT k = 0; k < glyphCount - 1; k++)
            {
                advances[j] = GpRound(glyphOrigins[k + 1].X - glyphOrigins[k].X);

                if (IsDBCSLeadByteEx(codePage, (BYTE) ansi[j]))
                {
                    j++;
                    advances[j] = 0;
                }

                j++;
            }

            advances[j] = 0;

            if (!ExtTextOutA(hdc,
                             GpRound(glyphOrigins[0].X),
                             GpRound(glyphOrigins[0].Y),
                             0,
                             NULL,
                             ansi,
                             ansiLength,
                             advances))
            {
                status = Win32Error;
            }

            GpFree(advances);

            return status;
        }
    }

    INT position = 0;

    for (i = 0; i < glyphCount; i++)
    {
        if (position >= ansiLength)
        {
            break;
        }

        INT size;

        if (IsDBCSLeadByteEx(codePage, (BYTE) ansi[position]))
        {
            if (position >= ansiLength - 1)
            {
                break;
            }

            size = 2;
        }
        else
        {
            size = 1;
        }

        if (!ExtTextOutA(hdc,
                         GpRound(glyphOrigins[i].X),
                         GpRound(glyphOrigins[i].Y),
                         0,
                         NULL,
                         ansi + position,
                         size,
                         NULL))
        {
            status = Win32Error;
            break;
        }

        position += size;
    }

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Glyph indices with ExtTextOutA (ETO_GLYPH_INDEX), on far east Win9x,
*   in runs on one baseline (70dfcec8).
*
\**************************************************************************/

GpStatus
DriverMeta::DrawGlyphIndices(
    HDC             hdc,
    const UINT16 *  glyphs,
    const PointF *  glyphOrigins,
    INT             glyphCount
    )
{
    INT *advances = (INT *) GpMalloc(glyphCount * sizeof(INT));

    if (advances == NULL)
    {
        return OutOfMemory;
    }

    GpStatus status = Ok;
    INT      i = 0;

    advances[glyphCount - 1] = 0;

    while (i < glyphCount)
    {
        INT  start = i;
        REAL y = glyphOrigins[i].Y;

        i++;

        while ((i < glyphCount) && (glyphOrigins[i].Y == y))
        {
            advances[i - 1] = GpRound(glyphOrigins[i].X - glyphOrigins[i - 1].X);
            i++;
        }

        if (i < glyphCount)
        {
            advances[i - 1] = GpRound(glyphOrigins[i].X - glyphOrigins[i - 1].X);
        }

        if (!ExtTextOutA(hdc,
                         GpRound(glyphOrigins[start].X),
                         GpRound(glyphOrigins[start].Y),
                         ETO_GLYPH_INDEX,
                         NULL,
                         (LPCSTR)(glyphs + start),
                         i - start,
                         &advances[start]))
        {
            status = Win32Error;
            break;
        }
    }

    GpFree(advances);

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Text as ExtTextOut calls with a GDI font of the face, so that the EMF
*   keeps the characters (70dfd294). On a Terminal Server screen whose DC
*   is not a metafile DC, DpDriver draws it. On Win9x the characters are
*   converted to the ANSI code page of the script; symbol fonts take the
*   low bytes. Characters of invisible glyphs (0xffff) are left out.
*
\**************************************************************************/

GpStatus
DriverMeta::DrawGlyphs(
    DrawGlyphData *drawGlyphData
    )
{
    DpContext *context = drawGlyphData->context;

    HDC hdc = context->GetHdc(drawGlyphData->surface);

    if (hdc == NULL)
    {
        return GenericError;
    }

    if (Globals::IsTerminalServer)
    {
        DWORD objectType = GetObjectType(hdc);

        if ((objectType != OBJ_ENHMETADC) && (objectType != OBJ_METADC))
        {
            context->ReleaseHdc(hdc, NULL);
            return DpDriver::DrawGlyphs(drawGlyphData);
        }
    }

    const CacheFaceRealization *prface =
        drawGlyphData->faceRealization->Getprface();

    PointF scale(0.0f, 0.0f);
    PointF translate(0.0f, 0.0f);
    REAL   rotateRadians;
    REAL   shear;

    SplitTransform(prface->mxForDDI, scale, rotateRadians, shear, translate);

    INT angle = GpRound(float(3600.0 - (rotateRadians / PI) * 1800.0));

    if (angle >= 3600)
    {
        angle -= 3600;
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, ToCOLORREF(drawGlyphData->brush));
    SetTextAlign(hdc, TA_BASELINE);

    const GpFontFace *face = prface->Face;
    INT               style = face->GetFaceStyle();

    if (prface->fobj.flFontType & FO_SIM_BOLD)
    {
        style |= FontStyleBold;
    }

    if (prface->fobj.flFontType & (FO_SIM_ITALIC | FO_SIM_ITALIC_SIDEWAYS))
    {
        style |= FontStyleItalic;
    }

    const WCHAR *   string     = drawGlyphData->string;
    const UINT16 *  glyphMap   = drawGlyphData->glyphMap;
    INT             length     = drawGlyphData->stringLength;
    INT             ansiSize   = length + 1;
    UINT            codePage   = ScriptCodePages[drawGlyphData->script].CodePage;
    BYTE            charset    = 0xff;
    BOOL            useCharacters = TRUE;
    CHAR *          ansi       = NULL;
    WCHAR *         filtered   = NULL;
    GpStatus        status;

    if ((string == NULL) || (length == 0))
    {
        useCharacters = FALSE;
        goto SelectFont;
    }

    if (glyphMap != NULL)
    {
        INT i;

        for (i = 0; i < length; i++)
        {
            if (string[i] == 0xffff)
            {
                break;
            }
        }

        if (i < length)
        {
            // Leave out the characters marked 0xffff, with their map
            // entries.

            filtered = (WCHAR *) GpMalloc(length * 2 * sizeof(WCHAR));

            if (filtered == NULL)
            {
                context->ReleaseHdc(hdc, NULL);
                return OutOfMemory;
            }

            UINT16 *filteredMap = (UINT16 *)(filtered + length);
            INT     count = i;

            GpMemcpy(filtered, string, i * sizeof(WCHAR));
            GpMemcpy(filteredMap, glyphMap, i * sizeof(UINT16));

            for (i = i + 1; i < (INT) drawGlyphData->stringLength; i++)
            {
                if (drawGlyphData->string[i] != 0xffff)
                {
                    filtered[count]    = drawGlyphData->string[i];
                    filteredMap[count] = drawGlyphData->glyphMap[i];
                    count++;
                }
            }

            string   = filtered;
            glyphMap = filteredMap;
            length   = count;

            if (length == 0)
            {
                context->ReleaseHdc(hdc, NULL);
                GpFree(filtered);
                return Ok;
            }

            ansiSize = length + 1;
        }
    }

    if (!Globals::IsNt)
    {
        if (face->IsSymbol())
        {
            ansi = (CHAR *) GpMalloc(length);

            if (ansi == NULL)
            {
                context->ReleaseHdc(hdc, NULL);
                GpFree(filtered);
                return OutOfMemory;
            }

            for (INT i = 0; i < length; i++)
            {
                ansi[i] = (CHAR) string[i];
            }

            charset = SYMBOL_CHARSET;
        }
        else
        {
            if (codePage == 0)
            {
                if (IsFarEastCodePage(Globals::ACP))
                {
                    codePage = Globals::ACP;
                }
                else
                {
                    useCharacters = FALSE;
                    goto SelectFont;
                }
            }

            switch (codePage)
            {
            case 932:
                charset = SHIFTJIS_CHARSET;
                ansiSize *= 2;
                break;

            case 936:
                charset = GB2312_CHARSET;
                ansiSize *= 2;
                break;

            case 949:
                charset = HANGUL_CHARSET;
                ansiSize *= 2;
                break;

            case 950:
                charset = CHINESEBIG5_CHARSET;
                ansiSize *= 2;
                break;

            case 951:

                // Han: the far east code page the font has

                if (const_cast<GpFontFace *>(face)->IsCodePageSupported(932))
                {
                    charset = SHIFTJIS_CHARSET;
                    codePage = 932;
                }
                else if (const_cast<GpFontFace *>(face)->IsCodePageSupported(936))
                {
                    charset = GB2312_CHARSET;
                    codePage = 936;
                }
                else if (const_cast<GpFontFace *>(face)->IsCodePageSupported(950))
                {
                    charset = CHINESEBIG5_CHARSET;
                    codePage = 950;
                }
                else if (const_cast<GpFontFace *>(face)->IsCodePageSupported(949))
                {
                    charset = HANGUL_CHARSET;
                    codePage = 949;
                }
                else
                {
                    useCharacters = FALSE;
                }

                ansiSize *= 2;
                break;

            default:
                charset = ScriptCodePages[drawGlyphData->script].Charset;
                break;
            }

            if (useCharacters)
            {
                ansi = (CHAR *) GpMalloc(ansiSize);

                if (ansi == NULL)
                {
                    context->ReleaseHdc(hdc, NULL);
                    GpFree(filtered);
                    return OutOfMemory;
                }

                ansiSize = WideCharToMultiByte(codePage, 0, string, length,
                                               ansi, ansiSize, NULL, NULL);

                if (ansiSize < length)
                {
                    context->ReleaseHdc(hdc, NULL);
                    GpFree(filtered);
                    GpFree(ansi);
                    return Win32Error;
                }
            }
        }
    }

SelectFont:

    if (!((context->CurrentHFont != NULL) &&
          (context->Face == face) &&
          context->FontTransform.IsEqual(&prface->mxForDDI) &&
          (context->Style == style) &&
          CharsetMatches(context, charset)))
    {
        context->Face          = face;
        context->FontTransform = prface->mxForDDI;
        context->Style         = style;

        BYTE quality = DEFAULT_QUALITY;

        switch (context->TextRenderHint)
        {
        case TextRenderingHintSystemDefault:
            quality = DEFAULT_QUALITY;
            break;

        case TextRenderingHintSingleBitPerPixelGridFit:
        case TextRenderingHintSingleBitPerPixel:
            quality = NONANTIALIASED_QUALITY;
            break;

        case TextRenderingHintAntiAliasGridFit:
        case TextRenderingHintAntiAlias:
            quality = ANTIALIASED_QUALITY;
            break;

        case TextRenderingHintClearTypeGridFit:
            quality = CLEARTYPE_QUALITY;
            break;
        }

        if (context->UpdateCurrentHFont(quality,
                                        scale,
                                        angle,
                                        hdc,
                                        (drawGlyphData->flags & DG_SIDEWAY) ? TRUE : FALSE,
                                        charset) != Ok)
        {
            context->ReleaseHdc(hdc, NULL);
            status = Win32Error;
            goto Exit;
        }
    }

    if (context->SelectCurrentHFont(hdc) != Ok)
    {
        context->ReleaseHdc(hdc, NULL);
        status = Win32Error;
        goto Exit;
    }

    {
        BOOL isClip;
        BOOL usePathClipping = TRUE;

        SetupClipping(hdc, context, drawGlyphData->drawBounds, isClip,
                      usePathClipping, FALSE);

        if (!useCharacters)
        {
            if (!Globals::IsNt && IsFarEastCodePage(Globals::ACP))
            {
                status = DrawGlyphIndices(hdc,
                                          drawGlyphData->glyphs,
                                          drawGlyphData->glyphOrigins,
                                          drawGlyphData->glyphCount);
            }
            else
            {
                status = GdiText(hdc,
                                 angle,
                                 drawGlyphData->glyphs,
                                 drawGlyphData->glyphOrigins,
                                 drawGlyphData->glyphCount,
                                 drawGlyphData->rightToLeft,
                                 0);
            }
        }
        else if ((charset == SHIFTJIS_CHARSET) ||
                 (charset == HANGUL_CHARSET) ||
                 (charset == GB2312_CHARSET) ||
                 (charset == CHINESEBIG5_CHARSET))
        {
            status = DrawDBCSCharacters(hdc,
                                        ansi,
                                        ansiSize,
                                        drawGlyphData->glyphCount,
                                        glyphMap,
                                        drawGlyphData->glyphOrigins,
                                        angle,
                                        codePage);
        }
        else
        {
            status = DrawCharacters(hdc,
                                    (charset == 0xff) ? (const VOID *) string
                                                      : (const VOID *) ansi,
                                    length,
                                    drawGlyphData->glyphs,
                                    drawGlyphData->glyphCount,
                                    glyphMap,
                                    drawGlyphData->glyphOrigins,
                                    angle,
                                    drawGlyphData->edgeGlyphAdvance,
                                    drawGlyphData->rightToLeft);
        }

        RestoreClipping(hdc, isClip, usePathClipping);

        context->ReleaseTextOutputHdc(hdc);
    }

Exit:

    GpFree(filtered);
    GpFree(ansi);

    return status;
}
