/**************************************************************************\
*
* driverinfo.cpp
*
*   DriverInfo: the driver of information DCs (Globals::InfoDriver). An
*   information DC has no surface: the drawing calls succeed without
*   drawing, Lock is not implemented and the surface is not lockable;
*   everything else is DpDriver's.
*
*   engine\PDrivers is missing from the XP and 2003 trees: reconstructed
*   from the x86 XP SP1 gdiplus.dll (vtable 70d568a8, ctor 70d35491; the
*   drawing calls are 70d9a421/70d9a426, which return Ok, and Lock is
*   70dfbb28, which returns NotImplemented).
*
\**************************************************************************/

#include "precomp.hpp"

DriverInfo::DriverInfo(
    GpDevice *device
    ) : DpDriver(device)
{
    IsLockable = FALSE;
}

DriverInfo::~DriverInfo()
{
}

GpStatus
DriverInfo::StrokePath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpPen *       pen
    )
{
    return Ok;
}

GpStatus
DriverInfo::FillRects(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    INT                 numRects,
    const GpRectF *     rects,
    const DpBrush *     brush
    )
{
    return Ok;
}

GpStatus
DriverInfo::FillPath(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpPath *      path,
    const DpBrush *     brush
    )
{
    return Ok;
}

GpStatus
DriverInfo::FillRegion(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpRegion *    region,
    const DpBrush *     brush
    )
{
    return Ok;
}

GpStatus
DriverInfo::MoveBits(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const GpRect *      dstRect,
    const GpPoint *     srcPoint
    )
{
    return Ok;
}

GpStatus
DriverInfo::Lock(
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    INT *               stride,
    VOID **             bits
    )
{
    return NotImplemented;
}
