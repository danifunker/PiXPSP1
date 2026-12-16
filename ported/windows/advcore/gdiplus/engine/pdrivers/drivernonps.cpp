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
*   drivernonps.cpp
*
* Abstract:
*
*   DriverNonPS, the GDI+ driver for non-PostScript (PCL, raster)
*   printers: sends the bands rasterized by DriverPrint with
*   StretchDIBits, using an XOR-AND-XOR sequence with the 1bpp device
*   DPI mask for transparency.
*
*   Reconstructed from the x86 XP SP1 gdiplus.dll.
*
\**************************************************************************/

#include "precomp.hpp"

// BITMAPINFO of the band buffer (3 masks for 32bpp BI_BITFIELDS) and of
// the 1bpp mask (2 colors), copied from the EpScanDIB.

struct BandBitmapInfo
{
    BITMAPINFOHEADER bmiHeader;
    RGBQUAD          bmiColors[3];
};

struct MaskBitmapInfo
{
    BITMAPINFOHEADER bmiHeader;
    RGBQUAD          bmiColors[2];
};

/**************************************************************************\
*
* Function Description:
*
*   Sends the current band to the printer.
*
*   0-1 alpha (Is01Bitmap): the capped DPI 32bpp buffer, row by row, the
*   runs of visible pixels as 24bpp spans (the visible clip is set by
*   the caller, the outline path clipped here).
*   Opaque non-solid: the capped DPI buffer in one StretchDIBits.
*   Otherwise: XOR the color (buffer or solid brush), AND the device DPI
*   mask, XOR again. On NT monochrome printers the color is first drawn
*   (halftoned) into a memory bitmap.
*
* Arguments:
*
*   bandBoundsCap, bandBoundsDev - band at capped and device DPI
*   clipPath - outline to clip to (first band) and unclip (last band)
*
\**************************************************************************/

GpStatus
DriverNonPS::OutputBufferDIB(
    HDC         hdc,
    DpContext * context,
    DpBitmap *  surface,
    GpRect *    bandBoundsCap,
    GpRect *    bandBoundsDev,
    DpPath *    clipPath
    )
{
    BOOL error = FALSE;
    EpScanDIB *scan = (EpScanDIB*) surface->Scan;

    GdiFlush();

    // bounds of what was drawn in the band, device DPI

    GpRect bounds;
    BOOL boundsOk = scan->GetActualBounds(&bounds);

    // and at capped DPI

    INT capX = bounds.X / ScaleX;
    INT capY = bounds.Y / ScaleY;
    INT capWidth = bounds.Width / ScaleX;
    INT capHeight = bounds.Height / ScaleY;

    BYTE *maskStart = scan->GetMaskBuffer();
    INT maskStride = scan->GetMaskStride();
    BYTE *bufStart = scan->GetStartBuffer();
    INT bufStride = scan->GetBufferStride();

    HDC memDC = NULL;
    HBITMAP memBitmap = NULL;

    BandBitmapInfo bufInfo;
    MaskBitmapInfo maskInfo;

    if ((Band == 0) && (clipPath != NULL) && !IsSolid && (IsOpaque || Is01Bitmap))
    {
        SetupPathClipping(hdc, context, clipPath);
    }

    if (!boundsOk || (bounds.Width == 0) || (bounds.Height == 0))
    {
        goto Exit;
    }

    if (bufStart != NULL)
    {
        GpMemcpy(&bufInfo, scan->GetBufferBITMAPINFO(), sizeof(bufInfo));
    }

    if (maskStart != NULL)
    {
        GpMemcpy(&maskInfo, scan->GetMaskBITMAPINFO(), sizeof(maskInfo));
    }

    if (Is01Bitmap)
    {
        // Visible runs of each row as 24bpp spans; the row is compacted
        // to 24bpp in place.

        INT xEnd = capX + capWidth;
        INT yEnd = capY + capHeight;
        BOOL inRun = FALSE;
        INT runX = 0;

        bufInfo.bmiHeader.biHeight = 1;
        bufInfo.bmiHeader.biBitCount = 24;
        bufInfo.bmiHeader.biCompression = BI_RGB;

        for (INT y = capY; y < yEnd; y++)
        {
            // bottom-up buffer
            ARGB *src = (ARGB*)(bufStart +
                                (bandBoundsCap->Height - y - 1) * bufStride +
                                capX * sizeof(ARGB));
            BYTE *runStart = NULL;
            BYTE *dst = NULL;
            INT x;

            for (x = capX; x < xEnd; x++, src++)
            {
                ARGB argb = *src;

                if ((argb >> 24) > 4)
                {
                    if (!inRun)
                    {
                        runX = x;
                        inRun = TRUE;
                        runStart = dst = (BYTE*)src;
                    }

                    *dst++ = (BYTE)argb;
                    *dst++ = (BYTE)(argb >> 8);
                    *dst++ = (BYTE)(argb >> 16);
                }
                else if (inRun)
                {
                    FPUStateSandbox fpsb;

                    INT width = x - runX;

                    bufInfo.bmiHeader.biWidth = width;
                    inRun = FALSE;

                    if (!StretchDIBits(hdc,
                                       bandBoundsDev->X + ScaleX * runX,
                                       bandBoundsDev->Y + ScaleY * y,
                                       ScaleX * width,
                                       ScaleY,
                                       0,
                                       0,
                                       width,
                                       1,
                                       runStart,
                                       (BITMAPINFO*)&bufInfo,
                                       DIB_RGB_COLORS,
                                       SRCCOPY))
                    {
                        error = TRUE;
                        break;
                    }
                }
            }

            if (inRun)
            {
                FPUStateSandbox fpsb;

                INT width = x - runX;

                bufInfo.bmiHeader.biWidth = width;
                inRun = FALSE;

                if (!StretchDIBits(hdc,
                                   bandBoundsDev->X + ScaleX * runX,
                                   bandBoundsDev->Y + ScaleY * y,
                                   ScaleX * width,
                                   ScaleY,
                                   0,
                                   0,
                                   width,
                                   1,
                                   runStart,
                                   (BITMAPINFO*)&bufInfo,
                                   DIB_RGB_COLORS,
                                   SRCCOPY))
                {
                    error = TRUE;
                    goto Exit;
                }
            }
        }

        goto Exit;
    }

    if (!IsSolid && IsOpaque)
    {
        BOOL result = boundsOk;

        if ((bounds.Width > 0) && (bounds.Height > 0))
        {
            FPUStateSandbox fpsb;

            bufInfo.bmiHeader.biHeight = capHeight;

            result = StretchDIBits(hdc,
                                   bandBoundsDev->X + bounds.X,
                                   bandBoundsDev->Y + bounds.Y,
                                   bounds.Width,
                                   bounds.Height,
                                   capX,
                                   0,
                                   capWidth,
                                   capHeight,
                                   bufStart + (bandBoundsCap->Height - capHeight - capY) *
                                              bufStride,
                                   (BITMAPINFO*)&bufInfo,
                                   DIB_RGB_COLORS,
                                   SRCCOPY);
        }

        error = !result;
        goto Exit;
    }

    {
        INT dstX = bandBoundsDev->X + bounds.X;
        INT dstY = bandBoundsDev->Y + bounds.Y;
        BYTE *bits = NULL;
        HGDIOBJ oldBrush = NULL;
        BOOL result;

        if (Globals::IsNt && (NumColors == 2))
        {
            // Monochrome printer: halftone the color into a memory bitmap

            {
                FPUStateSandbox fpsb;

                memDC = CreateCompatibleDC(hdc);

                if (memDC == NULL)
                {
                    error = TRUE;
                    goto Cleanup;
                }

                memBitmap = CreateCompatibleBitmap(hdc,
                                                   abs(bounds.Width),
                                                   abs(bounds.Height));

                if (memBitmap == NULL)
                {
                    error = TRUE;
                    goto Cleanup;
                }

                SelectObject(memDC, memBitmap);
                SetStretchBltMode(memDC, HALFTONE);
                SetBrushOrgEx(memDC, -bandBoundsDev->X, -bandBoundsDev->Y, NULL);

                if (IsSolid)
                {
                    CachedBrush.Set(SolidColor, FALSE, FALSE);

                    oldBrush = SelectObject(memDC, CachedBrush.GetGdiBrush());

                    result = PatBlt(memDC, 0, 0, bounds.Width, bounds.Height,
                                    PATCOPY);

                    SelectObject(memDC, oldBrush);
                }
                else
                {
                    result = StretchDIBits(memDC,
                                           0,
                                           0,
                                           bounds.Width,
                                           bounds.Height,
                                           capX,
                                           bandBoundsCap->Height - capY - capHeight,
                                           capWidth,
                                           capHeight,
                                           bufStart,
                                           (BITMAPINFO*)&bufInfo,
                                           DIB_RGB_COLORS,
                                           SRCCOPY);
                }

                if (!result)
                {
                    error = TRUE;
                    goto Cleanup;
                }
            }

            {
                FPUStateSandbox fpsb;

                SetBkColor(hdc, RGB(0,0,0));
                SetTextColor(hdc, RGB(0xff,0xff,0xff));

                result = StretchBlt(hdc, dstX, dstY, bounds.Width, bounds.Height,
                                    memDC, 0, 0, bounds.Width, bounds.Height,
                                    SRCINVERT);
            }
        }
        else if (IsSolid)
        {
            FPUStateSandbox fpsb;

            CachedBrush.Set(SolidColor, FALSE, FALSE);

            oldBrush = SelectObject(hdc, CachedBrush.GetGdiBrush());

            result = PatBlt(hdc, dstX, dstY, bounds.Width, bounds.Height,
                            PATINVERT);
        }
        else
        {
            FPUStateSandbox fpsb;

            bufInfo.bmiHeader.biHeight = capHeight;

            bits = bufStart + (bandBoundsCap->Height - capHeight - capY) * bufStride;

            result = StretchDIBits(hdc,
                                   dstX,
                                   dstY,
                                   bounds.Width,
                                   bounds.Height,
                                   capX,
                                   0,
                                   capWidth,
                                   capHeight,
                                   bits,
                                   (BITMAPINFO*)&bufInfo,
                                   DIB_RGB_COLORS,
                                   SRCINVERT);
        }

        if (!result)
        {
            error = TRUE;
            goto Cleanup;
        }

        // AND the mask

        {
            FPUStateSandbox fpsb;

            maskInfo.bmiHeader.biHeight = bounds.Height;

            result = StretchDIBits(hdc,
                                   dstX,
                                   dstY,
                                   bounds.Width,
                                   bounds.Height,
                                   bounds.X,
                                   0,
                                   bounds.Width,
                                   bounds.Height,
                                   maskStart + (bandBoundsDev->Height - bounds.Y -
                                                bounds.Height) * maskStride,
                                   (BITMAPINFO*)&maskInfo,
                                   DIB_RGB_COLORS,
                                   SRCAND);
        }

        if (!result)
        {
            error = TRUE;
            goto Cleanup;
        }

        // XOR again

        if (memDC != NULL)
        {
            FPUStateSandbox fpsb;

            result = StretchBlt(hdc, dstX, dstY, bounds.Width, bounds.Height,
                                memDC, 0, 0, bounds.Width, bounds.Height,
                                SRCINVERT);
        }
        else if (IsSolid)
        {
            FPUStateSandbox fpsb;

            result = PatBlt(hdc, dstX, dstY, bounds.Width, bounds.Height,
                            PATINVERT);

            SelectObject(hdc, oldBrush);
        }
        else
        {
            FPUStateSandbox fpsb;

            result = StretchDIBits(hdc,
                                   dstX,
                                   dstY,
                                   bounds.Width,
                                   bounds.Height,
                                   capX,
                                   0,
                                   capWidth,
                                   capHeight,
                                   bits,
                                   (BITMAPINFO*)&bufInfo,
                                   DIB_RGB_COLORS,
                                   SRCINVERT);
        }

        if (!result)
        {
            error = TRUE;
        }
    }

Cleanup:
    if (memDC != NULL)
    {
        DeleteDC(memDC);
    }

    if (memBitmap != NULL)
    {
        DeleteObject(memBitmap);
    }

Exit:
    if ((Band == NumBands - 1) && (clipPath != NULL) && !IsSolid &&
        (IsOpaque || Is01Bitmap))
    {
        RestorePathClipping(hdc);
    }

    return error ? GenericError : Ok;
}
