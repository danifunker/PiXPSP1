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
*   ConvertToGdi.hpp
*
* Abstract:
*
*   Helpers that turn GDI+ DDI objects into GDI calls: rectangles, paths,
*   pens, regions and bitmaps, and the cached GDI brushes of the drivers.
*   The bodies are in converttogdi.cpp.
*
*   Reconstructed from the x86 XP SP1 gdiplus.dll (the file is missing
*   from the XP and 2003 trees).
*
\**************************************************************************/

#ifndef _CONVERTTOGDI_HPP
#define _CONVERTTOGDI_HPP

// Conversion flags (an enum, not macros: MetaWmf.hpp has an IsPostscript()
// method)

enum ConvertToGdiFlags
{
    AllowNonOpaque      = 0x0001,   // approximate: any brush as its solid color,
                                    // unsupported pen features simplified
    IsPrinting          = 0x0002,
    IsPostscript        = 0x0004,
    AllowScaling        = 0x0008,   // NT: coordinates scaled up 2-16 times and a
                                    // GDI world transform (subpixel precision);
                                    // pens: thin geometric pens, not cosmetic
    ForFill             = 0x0010,
    IsCosmeticPen       = 0x0020,   // set by ConvertPenToGdi: one pixel pen
    UseAlphaMask        = 0x0100,   // bitmaps: varying alpha as a 1bpp mask
    IsPassthroughOnly   = 0x0200,   // bitmaps: compressed (JPEG/PNG) data only
    AllowPolyPolygon    = 0x0400    // Win9x PostScript: several polygons
};

//--------------------------------------------------------------------------
// Rectangles
//--------------------------------------------------------------------------

class ConvertRectFToGdi
{
private:

    ObjectTag   Tag;

public:

    GpRect      Bounds;             // device bounds of the rectangles

private:

    RECT        RectBuffer[8];
    RECT *      Rects;
    INT         NumRects;
    BOOL        Scaled;
    INT         Scale;

public:

    ConvertRectFToGdi(
        const GpRectF * rects,
        INT             numRects,
        const GpMatrix *matrix,
        const GpRect *  drawBounds = NULL
        );

    ~ConvertRectFToGdi();

    BOOL IsValid() const
    {
        return (Tag == ObjectTagConvertToGdi);
    }

    BOOL Fill(HDC hdc, HBRUSH hbr, DWORD rop = PATCOPY);

    // XOR the brush, AND the mask brush in the rectangles, XOR again
    BOOL XorFill(HDC hdc, HBRUSH hbr, HBRUSH hbrMask);
};

//--------------------------------------------------------------------------
// Paths
//--------------------------------------------------------------------------

#define CONVERTPATH_BUFFER  32

class ConvertPathToGdi
{
private:

    ObjectTag   Tag;

public:

    GpRect      Bounds;             // device bounds

private:

    BYTE        Buffer[CONVERTPATH_BUFFER * (sizeof(POINT) + sizeof(INT))];
    POINT *     Points;
    INT *       PolyCounts;         // polygons: their point counts;
                                    // other paths: the point types (BYTEs)
    INT         Count;
    INT         NumPolys;
    INT         FillMode;           // ALTERNATE or WINDING
    DWORD       Type;               // flags & 0x406 and the ConvertPath types
    BOOL        Scaled;
    INT         Scale;

    VOID TransformPoints(
        const GpMatrix *matrix,
        const GpPointF *points,
        INT             count,
        const GpRect *  drawBounds
        );

    VOID ComputeBounds(const POINT *points, INT count);

    BOOL DrawPathTypes(HDC hdc);

public:

    ConvertPathToGdi(
        const DpPath *  path,
        const GpMatrix *matrix,
        DWORD           flags,
        const GpRect *  drawBounds = NULL
        );

    ~ConvertPathToGdi();

    BOOL IsValid() const
    {
        return (Tag == ObjectTagConvertToGdi);
    }

    BOOL Draw(HDC hdc, HPEN hpen);
    BOOL Fill(HDC hdc, HBRUSH hbr);
    BOOL DrawAndFill(HDC hdc, HBRUSH hbr, HPEN hpen);
    BOOL XorFill(HDC hdc, HBRUSH hbr, HBRUSH hbrMask);
    BOOL AndClip(HDC hdc);

    INT GetScale() const
    {
        return Scale;
    }
};

//--------------------------------------------------------------------------
// Pens
//--------------------------------------------------------------------------

class ConvertPenToGdi
{
private:

    ObjectTag   Tag;
    HPEN        Pen;
    BOOL        MiterSet;           // SetMiterLimit done
    REAL        OldMiterLimit;
    INT         OldLineCap;         // SETLINECAP escape result, -2 if none
    INT         OldLineJoin;        // SETLINEJOIN escape result, -2 if none
    HDC         Hdc;

public:

    // flags may gain IsCosmeticPen; logBrush NULL: the pen's brush.
    // widthScale multiplies the pen width.

    ConvertPenToGdi(
        HDC             hdc,
        const DpPen *   pen,
        const GpMatrix *matrix,
        REAL            dpiX,
        DWORD &         flags,
        const LOGBRUSH *logBrush,
        INT             widthScale
        );

    ~ConvertPenToGdi();

    BOOL IsValid() const
    {
        return (Tag == ObjectTagConvertToGdi);
    }

    HPEN GetGdiPen() const
    {
        return IsValid() ? Pen : (HPEN)GetStockObject(BLACK_PEN);
    }
};

//--------------------------------------------------------------------------
// Regions
//--------------------------------------------------------------------------

class ConvertRegionToGdi
{
private:

    ObjectTag   Tag;

public:

    GpRect      Bounds;

private:

    HRGN        Region;

public:

    ConvertRegionToGdi(const DpRegion *region);

    ~ConvertRegionToGdi();

    BOOL IsValid() const
    {
        return (Tag == ObjectTagConvertToGdi);
    }

    HRGN GetHRgn() const
    {
        return Region;
    }

    BOOL Fill(HDC hdc, HBRUSH hbr)
    {
        return FillRgn(hdc, Region, hbr);
    }

    BOOL XorFill(HDC hdc, HBRUSH hbr, HBRUSH hbrMask);
};

//--------------------------------------------------------------------------
// Bitmaps
//--------------------------------------------------------------------------

class ConvertBitmapToGdi
{
private:

    ObjectTag       Tag;
    BYTE *          Bits;
    BYTE *          MaskBits;           // 1bpp, varying alpha
    GpBitmap *      Bitmap16;           // 16bpp conversion (AllowScaling)
    BOOL            BitsAllocated;
    BOOL            Transparent;        // nothing visible
    INT             Alpha;              // constant alpha, -1 none
    BitmapData      Bitmap16Data;
    GpRect          SrcRect;
    INT             SrcX;               // in the DIB (bottom-up)
    INT             SrcY;
    INT             SrcWidth;
    INT             SrcHeight;
    DpCompressedData *CompressedData;
    BOOL            IsCompressed;
    HBITMAP         HalftoneBitmap;     // from DrawAndHalftoneForStretchBlt
    BITMAPINFO *    HalftoneInfo;
    BOOL            Halftoned;
    BOOL            ExactAlpha;         // the alpha pattern from the 91x91 cell
    struct
    {
        BITMAPINFOHEADER bmiHeader;
        RGBQUAD          bmiColors[256];
    } Info;
    DWORD           Flags;

    BOOL HalftoneBits(HDC hdc, INT width, INT height);

public:

    ConvertBitmapToGdi(
        HDC             hdc,
        DpBitmap *      surface,
        const GpRect *  srcRect,
        DWORD           flags,
        INT             alpha,
        BOOL            exactAlpha
        );

    ~ConvertBitmapToGdi();

    BOOL IsValid() const
    {
        return (Tag == ObjectTagConvertToGdi);
    }

    // nothing visible (alpha 0): nothing to draw
    BOOL IsTransparent() const
    {
        return Transparent;
    }

    // dstPoints: upper left, upper right, lower left (device)
    BOOL StretchBlt(HDC hdc, const POINT *dstPoints, BOOL halftone, DWORD rop);
};

//--------------------------------------------------------------------------
// Cached GDI brushes of the drivers
//--------------------------------------------------------------------------

class CachedGdiBrush
{
private:

    ObjectTag   Tag;
    INT         Type;               // BrushType of the cached brush
    HBRUSH      Brush;
    LOGBRUSH    LogBrush;
    UINT        TextureUid;
    VOID *      Buffer;

    BOOL Init(const DpBrush *brush, DWORD flags);

public:

    CachedGdiBrush();
    CachedGdiBrush(const DpBrush *brush, DWORD flags);
    ~CachedGdiBrush();

    BOOL IsValid() const
    {
        return (Tag == ObjectTagConvertToGdi);
    }

    // A solid color: halftoned (216 colors) or PALETTERGB
    VOID Set(COLORREF color, BOOL halftone, BOOL paletteRgb);

    // The brush as a GDI brush; FALSE if it has none
    BOOL SetBrush(const DpBrush *brush, DWORD flags);

    HBRUSH GetGdiBrush() const
    {
        return IsValid() ? Brush : (HBRUSH)GetStockObject(GRAY_BRUSH);
    }

    const LOGBRUSH *GetGdiBrushInfo() const
    {
        return &LogBrush;
    }
};

// A solid color as a 216 color halftone DIB pattern brush
HBRUSH CreateHalftoneBrush(COLORREF color);

// A pattern brush whose coverage is an alpha (XOR-AND-XOR fills)

class CachedAlphaBrush
{
private:

    ObjectTag   Tag;
    HBRUSH      Brush;
    INT         Level;

public:

    CachedAlphaBrush();
    ~CachedAlphaBrush();

    BOOL IsValid() const
    {
        return (Tag == ObjectTagConvertToGdi);
    }

    // newPattern: a new pattern origin; exact: the alpha unquantized
    // and a 91x91 pattern
    VOID Set(INT alpha, BOOL newPattern, BOOL exact);

    HBRUSH GetGdiBrush() const
    {
        return Brush;
    }
};

#endif
