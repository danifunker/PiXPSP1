/**************************************************************************\
*
* drivermulti.cpp
*
*   DriverMulti: the driver of the desktop on systems with the multimonitor
*   APIs. It keeps a GpDevice, a driver (DriverD3D, DriverMeta on a
*   Terminal Server session, DriverGdi otherwise) and a surface for each
*   monitor, and sends each drawing call to every monitor the drawing
*   touches, with the visible clip cut to that monitor.
*
*   GDIPLUS_MIRROR_DRIVER_NO_DCI (globals.hpp, bug #92982): a monitor
*   driven by a mirroring display driver is left out and
*   Globals::IsMirrorDriverActive is set.
*
*   engine\PDrivers is missing from the XP and 2003 trees: reconstructed
*   from the x86 XP SP1 gdiplus.dll (vtable 70d56760, ctor 70d34fcf).
*
\**************************************************************************/

#include "precomp.hpp"

/**************************************************************************\
*
* Function Description:
*
*   The draw bounds (relative to the DC of the context) in screen
*   coordinates: offset by the client origin of the window, or by the DC
*   origin (70d04c43).
*
\**************************************************************************/

static GpStatus
GetScreenDrawBounds(
    DpContext *     context,
    const GpRect *  drawBounds,
    GpRect *        screenBounds
    )
{
    POINT origin;
    BOOL  success;

    if (context->Hwnd != NULL)
    {
        origin.x = 0;
        origin.y = 0;
        success = ClientToScreen(context->Hwnd, &origin);
    }
    else
    {
        success = GetDCOrgEx(context->Hdc, &origin);
    }

    if (!success)
    {
        return GenericError;
    }

    screenBounds->X      = drawBounds->X + origin.x;
    screenBounds->Y      = drawBounds->Y + origin.y;
    screenBounds->Width  = drawBounds->Width;
    screenBounds->Height = drawBounds->Height;

    return Ok;
}

/**************************************************************************\
*
*   While it lives, the visible clip of the context is cut to one monitor
*   (its screen rectangle brought to the coordinates of the DC); the
*   destructor puts the visible clip back (70d05b44, 70d05a88).
*
\**************************************************************************/

class MonitorClip : public DpRegion
{
public:

    MonitorClip(
        DpContext *     context,
        const GpRect *  screenBounds,
        const GpRect *  drawBounds,
        const GpRect *  monitorBounds
        )
    {
        DpRegion monitorRegion;

        Context = context;

        Set(&context->VisibleClip);

        monitorRegion.Set(drawBounds->X - screenBounds->X + monitorBounds->X,
                          drawBounds->Y - screenBounds->Y + monitorBounds->Y,
                          monitorBounds->Width,
                          monitorBounds->Height);

        Context->VisibleClip.And(&monitorRegion);
    }

    ~MonitorClip()
    {
        Context->VisibleClip.Set(this);
    }

private:

    DpContext * Context;
};

/**************************************************************************\
*
* Function Description:
*
*   EnumDisplayMonitors callback: makes the device, driver and surface of
*   a monitor (70d35035).
*
\**************************************************************************/

BOOL CALLBACK
DriverMulti::EnumMonitorProc(
    HMONITOR    hMonitor,
    HDC         hdc,
    LPRECT      rect,
    LPARAM      data
    )
{
    DriverMulti *driver = (DriverMulti *) data;

    if (Globals::IsNt)
    {
        MONITORINFOEXA monitorInfo;

        GpMemset(&monitorInfo, 0, sizeof(monitorInfo));
        monitorInfo.cbSize = sizeof(monitorInfo);

        if (Globals::GetMonitorInfoFunction(hMonitor, &monitorInfo))
        {
            DISPLAY_DEVICEA displayDevice;
            DWORD           deviceNumber = 0;

            GpMemset(&displayDevice, 0, sizeof(displayDevice));
            displayDevice.cb = sizeof(displayDevice);

            for (;;)
            {
                if (!Globals::EnumDisplayDevicesFunction(NULL,
                                                         deviceNumber,
                                                         &displayDevice,
                                                         0))
                {
                    return TRUE;
                }

                if (lstrcmpiA(displayDevice.DeviceName,
                              monitorInfo.szDevice) == 0)
                {
                    break;
                }

                deviceNumber++;
                GpMemset(&displayDevice, 0, sizeof(displayDevice));
                displayDevice.cb = sizeof(displayDevice);
            }

            if (displayDevice.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER)
            {
                Globals::IsMirrorDriverActive = TRUE;
                return TRUE;
            }
        }
    }

    GpDevice *device = new GpDevice(hMonitor);

    if (!device->IsValid())
    {
        delete device;
        return TRUE;
    }

    INT i = driver->NumDevices;

    driver->Monitors[i] = hMonitor;

    driver->Bounds[i].X      = device->ScreenOffsetX;
    driver->Bounds[i].Y      = device->ScreenOffsetY;
    driver->Bounds[i].Width  = device->ScreenWidth;
    driver->Bounds[i].Height = device->ScreenHeight;

    driver->Devices[i] = device;

    Globals::DeviceList->AddDevice(device);

    if (device->pd3dDevice != NULL)
    {
        driver->Drivers[i] = new DriverD3D(device);
    }
    else if (Globals::IsTerminalServer)
    {
        driver->Drivers[i] = new DriverMeta(device, TRUE);
    }
    else
    {
        driver->Drivers[i] = new DriverGdi(device);
    }

    driver->Surfaces[i] = new DpBitmap();

    driver->Surfaces[i]->InitializeForGdiScreen(device,
                                                driver->Bounds[i].Width,
                                                driver->Bounds[i].Height);

    driver->NumDevices++;

    return TRUE;
}

DriverMulti::DriverMulti(
    GpDevice *device
    )
{
    NumDevices = 0;

    if ((Globals::EnumDisplayMonitorsFunction == NULL) ||
        (Globals::GetMonitorInfoFunction == NULL))
    {
        SetValid(FALSE);
        return;
    }

    IsLockable = FALSE;
    Device = device;
    SetValid(TRUE);

    Globals::EnumDisplayMonitorsFunction(NULL, NULL, EnumMonitorProc,
                                         (LPARAM) this);
}

VOID
DriverMulti::DeleteMonitors()
{
    for (INT i = 0; i < NumDevices; i++)
    {
        if (Surfaces[i] != NULL)
        {
            delete Surfaces[i];
        }

        if (Drivers[i] != NULL)
        {
            delete Drivers[i];
        }

        if (Devices[i] != NULL)
        {
            delete Devices[i];
        }
    }
}

DriverMulti::~DriverMulti()
{
    DeleteMonitors();
}

// The monitor layout changed: make the monitors again (70dfe37a).

VOID
DriverMulti::DesktopChangeNotification()
{
    DeleteMonitors();

    NumDevices = 0;
    Globals::IsMirrorDriverActive = FALSE;

    Globals::EnumDisplayMonitorsFunction(NULL, NULL, EnumMonitorProc,
                                         (LPARAM) this);
}

// The pixel format of the meta surface: the monitors' if they all have
// the same, PixelFormatMulti otherwise (70d35781).

VOID
DriverMulti::UpdateSurfacePixelFormat(
    DpBitmap *surface
    )
{
    BOOL sameFormat = (NumDevices > 0);

    for (INT i = 1; i < NumDevices; i++)
    {
        if (Surfaces[0]->PixelFormat != Surfaces[i]->PixelFormat)
        {
            sameFormat = FALSE;
            break;
        }
    }

    if (sameFormat)
    {
        surface->PixelFormat = Surfaces[0]->PixelFormat;
    }
    else
    {
        surface->PixelFormat = PixelFormatMulti;
    }

    surface->AlphaMask = 0;
    surface->RedMask   = 0;
    surface->GreenMask = 0;
    surface->BlueMask  = 0;
}

// Each monitor's driver, then the system palette into this device's
// palette (70dfe20d; the second part is DriverGdi's).

VOID
DriverMulti::PaletteChangeNotification()
{
    INT i;

    for (i = 0; i < NumDevices; i++)
    {
        Drivers[i]->PaletteChangeNotification();
    }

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

    for (i = 0; i < numColors; i++)
    {
        Device->Palette->Entries[i] = GpColor::MakeARGB(255,
                                                        palEntries[i].peRed,
                                                        palEntries[i].peGreen,
                                                        palEntries[i].peBlue);

        rgbQuads[i].rgbReserved = 0;
        rgbQuads[i].rgbRed      = palEntries[i].peRed;
        rgbQuads[i].rgbGreen    = palEntries[i].peGreen;
        rgbQuads[i].rgbBlue     = palEntries[i].peBlue;
    }

    if (Device->DIBSectionHdc != NULL)
    {
        SetDIBColorTable(Device->DIBSectionHdc, 0, numColors, rgbQuads);
    }
}

VOID
DriverMulti::Flush(
    GpDevice           *device,
    DpBitmap           *surface,
    GpFlushIntention    intention
    )
{
    for (INT i = 0; i < NumDevices; i++)
    {
        Drivers[i]->Flush(Devices[i], Surfaces[i], intention);
    }
}

// The drawing calls: on each monitor the draw bounds touch, with the
// monitor's surface, until one fails.

GpStatus
DriverMulti::StrokePath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpPen *       pen
    )
{
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, drawBounds, &Bounds[i]);

            status = Drivers[i]->StrokePath(context, Surfaces[i], drawBounds,
                                            path, pen);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

GpStatus
DriverMulti::FillRects(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    INT                 numRects,
    const GpRectF *     rects,
    const DpBrush *     brush
    )
{
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, drawBounds, &Bounds[i]);

            status = Drivers[i]->FillRects(context, Surfaces[i], drawBounds,
                                           numRects, rects, brush);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

GpStatus
DriverMulti::FillPath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpBrush *     brush
    )
{
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, drawBounds, &Bounds[i]);

            status = Drivers[i]->FillPath(context, Surfaces[i], drawBounds,
                                          path, brush);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

GpStatus
DriverMulti::FillRegion(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpRegion *    region,
    const DpBrush *     brush
    )
{
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, drawBounds, &Bounds[i]);

            status = Drivers[i]->FillRegion(context, Surfaces[i], drawBounds,
                                            region, brush);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

GpStatus
DriverMulti::SolidText(
    DpContext*          context,
    DpBitmap*           surface,
    const GpRect*       drawBounds,
    GpColor             color,
    const GpGlyphPos *  glyphPos,
    INT                 count,
    GpTextRenderingHint textMode,
    BOOL                rightToLeft
    )
{
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, drawBounds, &Bounds[i]);

            status = Drivers[i]->SolidText(context, Surfaces[i], drawBounds,
                                           color, glyphPos, count, textMode,
                                           rightToLeft);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

GpStatus
DriverMulti::BrushText(
    DpContext*          context,
    DpBitmap*           surface,
    const GpRect*       drawBounds,
    const DpBrush*      brush,
    const GpGlyphPos *  glyphPos,
    INT                 count,
    GpTextRenderingHint textMode
    )
{
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, drawBounds, &Bounds[i]);

            status = Drivers[i]->BrushText(context, Surfaces[i], drawBounds,
                                           brush, glyphPos, count, textMode);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

// The surface of the glyph data is replaced by each monitor's and left so
// (70d20dfa).

GpStatus
DriverMulti::DrawGlyphs(
    DrawGlyphData *drawGlyphData
    )
{
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(drawGlyphData->context,
                                          drawGlyphData->drawBounds,
                                          &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(drawGlyphData->context, &screenBounds,
                             drawGlyphData->drawBounds, &Bounds[i]);

            drawGlyphData->surface = Surfaces[i];

            status = Drivers[i]->DrawGlyphs(drawGlyphData);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

GpStatus
DriverMulti::DrawImage(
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
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, drawBounds, &Bounds[i]);

            status = Drivers[i]->DrawImage(context, srcSurface, Surfaces[i],
                                           drawBounds, imgAttributes,
                                           numPoints, dstPoints, srcRect,
                                           flags);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

GpStatus
DriverMulti::DrawCachedBitmap(
    DpContext *         context,
    DpCachedBitmap *    src,
    DpBitmap *          dst,
    INT                 x,
    INT                 y
    )
{
    GpRect   drawBounds(x, y, src->Width, src->Height);
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, &drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, &drawBounds, &Bounds[i]);

            status = Drivers[i]->DrawCachedBitmap(context, src, Surfaces[i],
                                                  x, y);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}

GpStatus
DriverMulti::MoveBits(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const GpRect *      dstRect,
    const GpPoint *     srcPoint
    )
{
    GpRect   screenBounds;
    GpStatus status = GetScreenDrawBounds(context, drawBounds, &screenBounds);

    if (status != Ok)
    {
        return status;
    }

    for (INT i = 0; i < NumDevices; i++)
    {
        if (Bounds[i].IntersectsWith(screenBounds))
        {
            MonitorClip clip(context, &screenBounds, drawBounds, &Bounds[i]);

            status = Drivers[i]->MoveBits(context, Surfaces[i], drawBounds,
                                          dstRect, srcPoint);
        }

        if (status != Ok)
        {
            break;
        }
    }

    return status;
}
