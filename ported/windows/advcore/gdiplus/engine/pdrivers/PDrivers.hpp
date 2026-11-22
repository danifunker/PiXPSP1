/**************************************************************************\
*
* PDrivers.hpp
*
*   The GDI+ drivers: DriverGdi (GDI HDCs), DriverMulti (the multimonitor
*   desktop), DriverD3D (Direct3D monitors), DriverInfo (information DCs),
*   DriverMeta (EMF recording and Terminal Server screens) and the printer
*   drivers DriverPrint, DriverNonPS, DriverPS.
*
*   engine\PDrivers is missing from the XP and 2003 trees: reconstructed
*   from the x86 XP SP1 gdiplus.dll (vtables, constructors, member layout);
*   the printer drivers follow archive\widen\driverprint.cpp.
*
\**************************************************************************/

#ifndef _PDRIVERS_HPP
#define _PDRIVERS_HPP

#include "..\entry\DrawGlyphData.hpp"

// ---- screen and metafile drivers (begin)

//--------------------------------------------------------------------------
// DriverGdi: surfaces reached through a GDI HDC (drivergdi.cpp)
//--------------------------------------------------------------------------

class DriverGdi : public DpDriver
{
public:

    DriverGdi(GpDevice *device);
    ~DriverGdi();

    virtual VOID PaletteChangeNotification();

    virtual VOID Flush(
        GpDevice           *device,
        DpBitmap           *surface,
        GpFlushIntention    intention
        );

    virtual VOID SetupClipping(
        HDC                 hdc,
        DpContext *         context,
        const GpRect *      drawBounds,
        BOOL &              isClip,
        BOOL &              usePathClipping,
        BOOL                forceClipping
        );

    virtual GpStatus StrokePath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpPen *       pen
        );

    virtual GpStatus FillRects(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT                 numRects,
        const GpRectF *     rects,
        const DpBrush *     brush
        );

    virtual GpStatus FillPath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpBrush *     brush
        );

    virtual GpStatus FillRegion(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpRegion *    region,
        const DpBrush *     brush
        );

    virtual GpStatus DrawImage(
        DpContext *         context,
        DpBitmap *          srcSurface,
        DpBitmap *          dstSurface,
        const GpRect *      drawBounds,
        const DpImageAttributes * imgAttributes,
        INT                 numPoints,
        const GpPointF *    dstPoints,
        const GpRectF *     srcRect,
        DriverDrawImageFlags flags
        );

protected:

    BOOL IsSolidColorForGdi(DpContext *context, ARGB argb);

    HBRUSH GetSolidBrush(COLORREF color);

    BOOL FillRectanglePath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpBrush *     brush
        );

    CachedGdiBrush      CachedBrush;            // +0x14
    INT                 ClipUniqueness;         // +0x34 of ClipRegion
    HRGN                ClipRegion;             // +0x38 the last visible clip
};

//--------------------------------------------------------------------------
// DriverMulti: the multimonitor desktop (drivermulti.cpp)
//--------------------------------------------------------------------------

#define MULTI_MAX_MONITORS  16

class DriverMulti : public DpDriver
{
public:

    DriverMulti(GpDevice *device);
    ~DriverMulti();

    virtual VOID DesktopChangeNotification();

    virtual VOID UpdateSurfacePixelFormat(DpBitmap *surface);

    virtual VOID PaletteChangeNotification();

    virtual VOID Flush(
        GpDevice           *device,
        DpBitmap           *surface,
        GpFlushIntention    intention
        );

    virtual GpStatus StrokePath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpPen *       pen
        );

    virtual GpStatus FillRects(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT                 numRects,
        const GpRectF *     rects,
        const DpBrush *     brush
        );

    virtual GpStatus FillPath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpBrush *     brush
        );

    virtual GpStatus FillRegion(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpRegion *    region,
        const DpBrush *     brush
        );

    virtual GpStatus SolidText(
        DpContext*          context,
        DpBitmap*           surface,
        const GpRect*       drawBounds,
        GpColor             color,
        const GpGlyphPos *  glyphPos,
        INT                 count,
        GpTextRenderingHint textMode,
        BOOL                rightToLeft
        );

    virtual GpStatus BrushText(
        DpContext*          context,
        DpBitmap*           surface,
        const GpRect*       drawBounds,
        const DpBrush*      brush,
        const GpGlyphPos *  glyphPos,
        INT                 count,
        GpTextRenderingHint textMode
        );

    virtual GpStatus DrawGlyphs(
        DrawGlyphData *     drawGlyphData
        );

    virtual GpStatus DrawImage(
        DpContext *         context,
        DpBitmap *          srcSurface,
        DpBitmap *          dstSurface,
        const GpRect *      drawBounds,
        const DpImageAttributes * imgAttributes,
        INT                 numPoints,
        const GpPointF *    dstPoints,
        const GpRectF *     srcRect,
        DriverDrawImageFlags flags
        );

    virtual GpStatus DrawCachedBitmap(
        DpContext *         context,
        DpCachedBitmap *    src,
        DpBitmap *          dst,
        INT                 x,
        INT                 y
        );

    virtual GpStatus MoveBits(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const GpRect *      dstRect,
        const GpPoint *     srcPoint
        );

private:

    static BOOL CALLBACK EnumMonitorProc(
        HMONITOR            hMonitor,
        HDC                 hdc,
        LPRECT              rect,
        LPARAM              data
        );

    VOID DeleteMonitors();

    INT                 NumDevices;                     // +0x14
    DpBitmap *          Surfaces[MULTI_MAX_MONITORS];   // +0x18
    DpDriver *          Drivers[MULTI_MAX_MONITORS];    // +0x58
    GpDevice *          Devices[MULTI_MAX_MONITORS];    // +0x98
    GpRect              Bounds[MULTI_MAX_MONITORS];     // +0xd8 screen
    HMONITOR            Monitors[MULTI_MAX_MONITORS];   // +0x1d8
};

//--------------------------------------------------------------------------
// DriverD3D: monitors with a Direct3D 7 device (driverd3d.cpp)
//--------------------------------------------------------------------------

class DriverD3D : public DpDriver
{
public:

    DriverD3D(GpDevice *device);
    ~DriverD3D();

    virtual VOID Flush(
        GpDevice           *device,
        DpBitmap           *surface,
        GpFlushIntention    intention
        );

    virtual GpStatus StrokePath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpPen *       pen
        );

    virtual GpStatus FillRects(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT                 numRects,
        const GpRectF *     rects,
        const DpBrush *     brush
        );

    virtual GpStatus FillPath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpBrush *     brush
        );

    virtual GpStatus FillRegion(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpRegion *    region,
        const DpBrush *     brush
        );

private:

    BOOL SetupRenderTarget(DpBitmap *surface);

    BOOL GetDCOrigin(DpContext *context);

    VOID DrawPrimitive(
        DpContext *         context,
        const DpPath *      path,
        ARGB                argb,
        D3DPRIMITIVETYPE    primitiveType,
        DWORD               flags
        );

    IDirect3DDevice7 *      D3DDevice;              // +0x14
    IDirectDrawSurface7 *   RenderTarget;           // +0x18
    POINT                   Origin;                 // +0x1c screen origin of the DC
};

//--------------------------------------------------------------------------
// DriverInfo: information DCs, nothing drawn (driverinfo.cpp)
//--------------------------------------------------------------------------

class DriverInfo : public DpDriver
{
public:

    DriverInfo(GpDevice *device);
    ~DriverInfo();

    virtual GpStatus StrokePath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpPen *       pen
        );

    virtual GpStatus FillRects(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT                 numRects,
        const GpRectF *     rects,
        const DpBrush *     brush
        );

    virtual GpStatus FillPath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpBrush *     brush
        );

    virtual GpStatus FillRegion(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpRegion *    region,
        const DpBrush *     brush
        );

    virtual GpStatus MoveBits(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const GpRect *      dstRect,
        const GpPoint *     srcPoint
        );

    virtual GpStatus Lock(
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT *               stride,
        VOID **             bits
        );
};

//--------------------------------------------------------------------------
// DriverMeta: GDI calls for EMF recording and Terminal Server screens
// (drivermeta.cpp)
//--------------------------------------------------------------------------

class DriverMeta : public DpDriver
{
public:

    DriverMeta(GpDevice *device, BOOL forScreen = FALSE);
    ~DriverMeta();

    virtual GpStatus StrokePath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpPen *       pen
        );

    virtual GpStatus FillRects(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT                 numRects,
        const GpRectF *     rects,
        const DpBrush *     brush
        );

    virtual GpStatus FillPath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpBrush *     brush
        );

    virtual GpStatus FillRegion(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpRegion *    region,
        const DpBrush *     brush
        );

    virtual GpStatus DrawGlyphs(
        DrawGlyphData *     drawGlyphData
        );

    virtual GpStatus DrawImage(
        DpContext *         context,
        DpBitmap *          srcSurface,
        DpBitmap *          dstSurface,
        const GpRect *      drawBounds,
        const DpImageAttributes * imgAttributes,
        INT                 numPoints,
        const GpPointF *    dstPoints,
        const GpRectF *     srcRect,
        DriverDrawImageFlags flags
        );

    virtual GpStatus MoveBits(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const GpRect *      dstRect,
        const GpPoint *     srcPoint
        );

    virtual GpStatus Lock(
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT *               stride,
        VOID **             bits
        );

private:

    BOOL NeedsDither(
        DpContext *         context,
        DpBitmap *          surface,
        const DpBrush *     brush
        );

    HBRUSH GetBrush(
        const DpBrush *     brush,
        INT *               alpha,
        BOOL *              created,
        BOOL                dither
        );

    HBRUSH GetAlphaBrush(INT alpha, BOOL newPattern);

    GpStatus FillBrushBitmap(
        DpContext *         context,
        DpBitmap *          surface,
        const DpBrush *     brush,
        const GpRect *      drawBounds,
        ConvertPathToGdi *  clipPath,
        BOOL                dither
        );

    GpStatus DrawWidenedPath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      widenedPath,
        const DpPen *       pen
        );

    BOOL CharsetMatches(DpContext *context, BYTE charset);

    GpStatus DrawCharacters(
        HDC                 hdc,
        const VOID *        string,
        INT                 length,
        const UINT16 *      glyphs,
        INT                 glyphCount,
        const UINT16 *      glyphMap,
        const PointF *      glyphOrigins,
        INT                 angle,
        INT                 edgeGlyphAdvance,
        BOOL                rightToLeft
        );

    GpStatus DrawDBCSCharacters(
        HDC                 hdc,
        const CHAR *        ansi,
        INT                 ansiLength,
        INT                 glyphCount,
        const UINT16 *      glyphMap,
        const PointF *      glyphOrigins,
        INT                 angle,
        UINT                codePage
        );

    GpStatus DrawGlyphIndices(
        HDC                 hdc,
        const UINT16 *      glyphs,
        const PointF *      glyphOrigins,
        INT                 glyphCount
        );

    CachedGdiBrush      CachedBrush;            // +0x14
    CachedAlphaBrush    AlphaBrush;             // +0x34
    BOOL                ForScreen;              // +0x40 Terminal Server monitor
};

// ---- screen and metafile drivers (end)


// ---- printer drivers (begin)

//--------------------------------------------------------------------------
// Printer drivers (DriverPrint, DriverNonPS, DriverPS). Reconstructed from
// the x86 XP SP1 gdiplus.dll; the design follows archive\widen\driverprint.cpp.
//--------------------------------------------------------------------------

enum DriverPrintType
{
    DriverPCL        = 0,       // DriverNonPS
    DriverPostscript = 1        // DriverPS
};

// Largest band buffer (capped DPI, 32bpp) rasterized at one time.
#define MAX_BAND_ALLOC              128000

// Device DPI above which the PostScript driver scales solid fills down.
#define PostscriptImagemaskDPICap   600

class DriverPrint : public DpDriver
{
public:

    DriverPrint(GpPrinterDevice *device);
    ~DriverPrint();

    virtual VOID SetupClipping(
        HDC                 hdc,
        DpContext *         context,
        const GpRect *      drawBounds,
        BOOL &              isClip,
        BOOL &              usePathClipping,
        BOOL                forceClipping
        );

    virtual VOID RestoreClipping(
        HDC                 hdc,
        BOOL                isClip,
        BOOL                usePathClipping
        );

    virtual GpStatus StrokePath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpPen *       pen
        );

    virtual GpStatus FillRects(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT                 numRects,
        const GpRectF *     rects,
        const DpBrush *     brush
        );

    virtual GpStatus FillPath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpBrush *     brush
        );

    virtual GpStatus FillRegion(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpRegion *    region,
        const DpBrush *     brush
        );

    // The DpDriver text entry points are not implemented for printers in
    // SP1; DrawGlyphs uses the SolidText/BrushText overloads below.

    virtual GpStatus SolidText(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        GpColor             color,
        const GpGlyphPos *  glyphPos,
        INT                 count,
        GpTextRenderingHint textMode,
        BOOL                rightToLeft
        )
    {
        return NotImplemented;
    }

    virtual GpStatus BrushText(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpBrush *     brush,
        const GpGlyphPos *  glyphPos,
        INT                 count,
        GpTextRenderingHint textMode
        )
    {
        return NotImplemented;
    }

    virtual GpStatus DrawGlyphs(
        DrawGlyphData *     drawGlyphData
        );

    virtual GpStatus DrawImage(
        DpContext *         context,
        DpBitmap *          srcSurface,
        DpBitmap *          dstSurface,
        const GpRect *      drawBounds,
        const DpImageAttributes * imgAttributes,
        INT                 numPoints,
        const GpPointF *    dstPoints,
        const GpRectF *     srcRect,
        DriverDrawImageFlags flags
        );

    virtual GpStatus MoveBits(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const GpRect *      dstRect,
        const GpPoint *     srcPoint
        )
    {
        return NotImplemented;
    }

    // New virtuals (vtable slots 20..32 of the SP1 binary)

    virtual GpStatus SetupPrintBanding(
        DpContext *         context,
        GpRect *            drawBoundsCap,
        GpRect *            drawBoundsDev
        );

    virtual VOID EndPrintBanding(
        DpContext *         context
        );

    virtual VOID SetupEscapeClipping(
        HDC                 hdc,
        DynPointArray &     points,
        DynByteArray &      types,
        GpFillMode          fillMode = FillModeAlternate
        );

    virtual VOID SimpleEscapeClipping(
        HDC                 hdc,
        DynPointArray &     points,
        DynByteArray &      types,
        GpFillMode          fillMode,
        DWORD               flags
        );

    virtual VOID RestoreEscapeClipping(
        HDC                 hdc
        );

    virtual VOID SetupGlyphPathClipping(
        HDC                 hdc,
        DpContext *         context,
        const GpGlyphPos *  glyphPathPos,
        INT                 glyphCount
        );

    virtual VOID SetupPathClipping(
        HDC                 hdc,
        DpContext *         context,
        const DpPath *      clipPath
        );

    virtual VOID RestorePathClipping(
        HDC                 hdc
        );

    virtual BOOL SetupBrush(
        DpBrush *           brush,
        DpContext *         context,
        DpBitmap *          surface
        );

    virtual VOID RestoreBrush(
        DpBrush *           brush,
        DpContext *         context,
        DpBitmap *          surface
        );

    virtual GpStatus SolidText(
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
        );

    virtual GpStatus BrushText(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpBrush *     brush,
        const GpGlyphPos *  glyphPos,
        const GpGlyphPos *  glyphPathPos,
        INT                 count,
        GpTextRenderingHint textMode
        );

    virtual GpStatus OutputBufferDIB(
        HDC                 hdc,
        DpContext *         context,
        DpBitmap *          surface,
        GpRect *            bandBoundsCap,
        GpRect *            bandBoundsDev,
        DpPath *            clipPath
        ) = 0;

    // Used by GpGraphics (metafile playback) to turn escape clipping off
    // and back on around a playback.

    VOID DisableClipEscapes()
    {
        SavedUseClipEscapes = UseClipEscapes;
        UseClipEscapes = FALSE;
    }

    VOID EnableClipEscapes()
    {
        UseClipEscapes = SavedUseClipEscapes;
    }

protected:

    GpStatus PrivateFillRect(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      outlinePath,
        const DpBrush *     brush
        );

    BOOL UpdateClipPath(
        DpContext *         context,
        BOOL                convertForEscapes
        );

    const GpPath * GetEscapeClipPath(
        const GpPath *      path,
        GpMatrix *          matrix
        );

    VOID EscapePath(
        HDC                 hdc,
        const GpPoint *     points,
        const BYTE *        types,
        INT                 count,
        GpFillMode          fillMode
        );

    GpStatus OutputGradientStrip(
        HDC                 hdc,
        const BitmapData *  bitmapData,
        const GpRect *      bitmapBounds,
        const GpRect *      drawBounds,
        DWORD               rop,
        BOOL                noAlphaPattern
        );

    GpStatus OutputRotatedGradientStrip(
        HDC                 hdc,
        const BitmapData *  bitmapData,
        DWORD               rop,
        BOOL                noAlphaPattern,
        const GpMatrix *    stripToDevice,
        REAL                stripHeight
        );

    HBRUSH GetBrush(const DpBrush *brush, DWORD convertFlags)
    {
        return CachedBrush.SetBrush(brush, convertFlags) ?
               CachedBrush.GetGdiBrush() : NULL;
    }

    HBRUSH GetAlphaBrush(INT alpha, BOOL newPattern)
    {
        AlphaBrush.Set(alpha, newPattern, !Globals::IsWin95);
        return AlphaBrush.GetGdiBrush();
    }

    static HDC GetSafeHdc(DpContext *context, DpBitmap *surface);

public:

    INT                 DriverType;             // +0x14 DriverPCL/DriverPostscript
    INT                 ScaleX;                 // device DPI : capped DPI
    INT                 ScaleY;
    BOOL                UseClipEscapes;         // CLIP_TO_PATH etc. supported
    BOOL                SupportJPEGpassthrough;
    BOOL                SupportPNGpassthrough;
    BOOL                UseVDP;                 // VDP not supported in v1
    WORD                SupportVDP;
    INT                 NumColors;              // GetDeviceCaps(NUMCOLORS)

protected:

    BOOL                GlyphClipping;          // +0x38
    BYTE                MinAlpha;               // from IsNearConstant
    BYTE                MaxAlpha;
    BOOL                IsNearConstant;
    INT                 SetupBrushCount;        // SetupBrush nesting
    CachedGdiBrush      CachedBrush;            // +0x48
    CachedAlphaBrush    AlphaBrush;             // +0x68 halftone coverage brush
    BOOL                IsSolid;                // +0x74
    BOOL                IsOpaque;
    BOOL                Is01Bitmap;
    COLORREF            SolidColor;
    BYTE                SolidAlpha;             // +0x84

    INT                 Band;                   // +0x88
    INT                 NumBands;
    INT                 BandHeightDev;
    INT                 BandHeightCap;
    GpRect              BandBoundsCap;          // +0x9c
    GpRect              BandBoundsDev;          // +0xac

    INT                 Uniqueness;             // +0xc8 of VisibleClip
    DynPointArray       ClipPoints;             // +0xcc
    DynByteArray        ClipTypes;              // +0xe0
    GpFillMode          ClipFillMode;           // +0xf4
    BOOL                ClipToContainer;        // AppClip path exceeds ContainerClip
    INT                 ContainerClipCount;     // container rectangles sent
    BOOL                IsPathClip;             // +0x100
    DynByteArray *      ImageCache;             // +0x104
    INT                 PostscriptScalerX;      // +0x108
    INT                 PostscriptScalerY;
    BOOL                SavedUseClipEscapes;    // DisableClipEscapes
};

class DriverNonPS : public DriverPrint
{
public:

    DriverNonPS(GpPrinterDevice *device) : DriverPrint(device)
    {
        DriverType = DriverPCL;
    }

    ~DriverNonPS() {}

    virtual GpStatus OutputBufferDIB(
        HDC                 hdc,
        DpContext *         context,
        DpBitmap *          surface,
        GpRect *            bandBoundsCap,
        GpRect *            bandBoundsDev,
        DpPath *            clipPath
        );
};

class NativePostscriptOutput;   // driverps.cpp

class DriverPS : public DriverPrint
{
public:

    DriverPS(GpPrinterDevice *device, INT postscriptLevel);
    ~DriverPS();

    virtual GpStatus StrokePath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpPen *       pen
        );

    virtual GpStatus FillRects(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        INT                 numRects,
        const GpRectF *     rects,
        const DpBrush *     brush
        );

    virtual GpStatus FillPath(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpPath *      path,
        const DpBrush *     brush
        );

    virtual GpStatus FillRegion(
        DpContext *         context,
        DpBitmap *          surface,
        const GpRect *      drawBounds,
        const DpRegion *    region,
        const DpBrush *     brush
        );

    virtual BOOL SetupBrush(
        DpBrush *           brush,
        DpContext *         context,
        DpBitmap *          surface
        );

    virtual VOID RestoreBrush(
        DpBrush *           brush,
        DpContext *         context,
        DpBitmap *          surface
        );

    virtual GpStatus OutputBufferDIB(
        HDC                 hdc,
        DpContext *         context,
        DpBitmap *          surface,
        GpRect *            bandBoundsCap,
        GpRect *            bandBoundsDev,
        DpPath *            clipPath
        );

protected:

    VOID SendProcset(NativePostscriptOutput *ps);

    BOOL WriteClip(
        NativePostscriptOutput *ps,
        DpContext *         context,
        const GpRect *      drawBounds
        );

    VOID WriteBrush(
        NativePostscriptOutput *ps,
        DpContext *         context,
        const DpBrush *     brush,
        UINT *              patternWidth,
        UINT *              patternHeight
        );

    GpStatus FillPathScreened(
        HDC                 hdc,
        DpContext *         context,
        const GpRect *      drawBounds,
        const DpPath *      path,
        BYTE                alpha
        );

    GpStatus OutputSolidMask(
        HDC                 hdc,
        DpBitmap *          surface,
        const GpRect *      bandBoundsDev,
        BOOL                empty
        );

    GpStatus OutputMaskLevel1(
        NativePostscriptOutput *ps,
        DpBitmap *          surface,
        const GpRect *      bandBoundsDev,
        INT                 offset,
        INT                 size
        );

    GpStatus OutputMaskLevel2(
        NativePostscriptOutput *ps,
        DpBitmap *          surface,
        const GpRect *      bandBoundsDev,
        INT                 offset,
        INT                 size
        );

protected:

    BYTE *              MaskBuffer;             // +0x114 encoded mask (bands)
    INT                 PostscriptLevel;        // +0x118
    BOOL                BrushClipSet;           // +0x11c clamped brush clip sent
    BOOL                ProcsetSent;            // +0x120 GpPBeg defined
};

// ---- printer drivers (end)

#endif
