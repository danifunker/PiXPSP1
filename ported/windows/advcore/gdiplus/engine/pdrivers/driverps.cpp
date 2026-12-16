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
*   driverps.cpp
*
* Abstract:
*
*   DriverPS, the GDI+ driver for PostScript printers. Solid pens, and
*   fills with solid, hatch and tiled texture brushes, are written as
*   native PostScript (PASSTHROUGH escapes, the GpPBeg procset); the
*   rasterized bands are sent as imagemasks (level 1: hex with zero run
*   encoding, level 2: LZW and ASCII85) or as images; partial alpha is
*   approximated by screening.
*
*   Reconstructed from the x86 XP SP1 gdiplus.dll.
*
\**************************************************************************/

#include "precomp.hpp"

// The halftone cell (render\httables.cpp)
extern const BYTE HT_SuperCell_GreenMono[];

//--------------------------------------------------------------------------
// PostScript text of the SP1 binary
//--------------------------------------------------------------------------

static const CHAR PsPatternEnd[] =
    "] makepattern\r\n"
    "setpattern\r\n"
    "} ifelse\r\n"
    ;

static const CHAR PsPatternDict[] =
    "{/pd 20 dict def\r\n"
    "pd /PaintType 1 put\r\n"
    "pd /PatternType 1 put\r\n"
    "pd /TilingType 1 put\r\n"
    "pd /BBox [0 0 %d %d] put\r\n"
    "pd /XStep %d put\r\n"
    "pd /YStep %d put\r\n"
    "pd /PaintProc { begin paintproc end } put\r\n"
    "pd ["
    ;

static const CHAR PsLevel1Test[] =
    "/languagelevel where {pop languagelevel} {1} ifelse 1 eq {"
    ;

static const CHAR PsPaintProcImage[] =
    " 8 [1 0 0 1 0 0] datasrc false 3 colorimage } def\r\n"
    ;

static const CHAR PsMaskLevel1Image[] =
    "/ocd {() exch {zzsearch {expandzeros} {append exit} ifelse} loop} bind"
    " def\r\n"
    "/im {/wid exch def /ofs exch def /nline exch def ocd /ds exch def 0 nl"
    "ine translate gsave ofs 0 translate wid 1 scale wid 1 true [wid 0 0 -1"
    " 0 1] ds imagemask grestore} bind def\r\n"
    "%d 256 div %d 256 div %d 256 div setrgbcolor\r\n"
    ;

static const CHAR PsMaskLevel1Search[] =
    "/zzsearch1 {<0000> search} bind def\r\n"
    "/zzsearch2 {() exch {dup length 0 gt {dup 0 get 0 eq {dup length 1 gt "
    "{dup 1 get 0 eq {dup length 2 sub 2 exch getinterval <0000> 3 -1 roll "
    "true exit} if} if} if dup 0 get ( ) dup 0 4 -1 roll put 3 -1 roll exch"
    " append exch dup length 1 sub 1 exch getinterval} {pop false exit} ife"
    "lse} loop} bind def\r\n"
    "<00FF> <0000> search {pop pop pop /zzsearch {zzsearch2} bind def} {pop"
    " /zzsearch {zzsearch1} bind def} ifelse\r\n"
    ;

static const CHAR PsMaskLevel1Header[] =
    "save\r\n"
    "initclip\r\n"
    "%d %d scale\r\n"
    "%d %d translate\r\n"
    "/append {1 index length dup 2 index length add string dup dup 6 2 roll"
    " 3 1 roll exch putinterval 0 exch putinterval} bind def\r\n"
    "/expandzeros {3 1 roll pop dup 0 get exch dup length 1 sub 1 exch geti"
    "nterval exch 2 add string 2 index exch append 4 2 roll pop exch append"
    " exch} bind def\r\n"
    ;

static const CHAR PsMaskLevel2Header[] =
    "save\r\n"
    "initclip\r\n"
    "%d %d scale\r\n"
    "/p2e {/languagelevel where {pop languagelevel} {1} ifelse 2 ge {curren"
    "tfile read pop pop} if} def\r\n"
    "/im {/hofs exch def /vofs exch def /wid exch def /hei exch def /datasi"
    "ze exch def /ds exch def gsave hofs vofs translate wid hei scale wid h"
    "ei true [wid 0 0 hei neg 0 hei] ds 0 () /SubFileDecode filter /LZWDeco"
    "de filter datasize dup 0 eq {pop pop pop pop pop pop} {string readstri"
    "ng pop imagemask} ifelse grestore} bind def\r\n"
    "%d 256 div %d 256 div %d 256 div setrgbcolor\r\n"
    ;

static const CHAR PsProcset[] =
    "/languagelevel where {pop languagelevel} {1} ifelse dup 2 ge {currentg"
    "lobal exch true setglobal globaldict} {userdict} ifelse /GpPBeg {gsave"
    " initclip 16 dict begin /c {curveto} def /l {lineto} def /m {moveto} d"
    "ef /NP {newpath} def /CP {closepath} def /SC {setrgbcolor} def /S {str"
    "oke} def /F {fill} def /AF {eofill} def /GSE {end grestore} def 1 eq {"
    "setdash setlinewidth setmiterlimit setlinejoin setlinecap} if} put 2 g"
    "e {setglobal} if\r\n"
    ;

static const CHAR HexDigits[] = "0123456789abcdef";

// ASCII85 group divisors
static const UINT32 Ascii85Powers[5] = { 85*85*85*85, 85*85*85, 85*85, 85, 1 };

/**************************************************************************\
*
* Class Description:
*
*   Buffer for native PostScript, sent with the PASSTHROUGH escape (a WORD
*   byte count followed by the data) when more than 4KB are pending and
*   when it is destroyed. A failed escape makes it invalid.
*
\**************************************************************************/

#define PS_FLUSH_SIZE   0x1000

class NativePostscriptOutput
{
private:

    ObjectTag   Tag;
    CHAR *      Pos;
    HDC         Hdc;
    WORD        Count;              // PASSTHROUGH header, followed by Data
    CHAR        Data[PS_FLUSH_SIZE + 0x400];    // + one wvsprintf (1024)

    VOID CheckFlush()
    {
        if ((Pos - Data) + sizeof(WORD) > PS_FLUSH_SIZE)
        {
            Flush();
        }
    }

public:

    NativePostscriptOutput(HDC hdc)
    {
        Hdc = hdc;
        Pos = Data;
        Tag = ObjectTagOutputNativePostscript;
    }

    ~NativePostscriptOutput()
    {
        Tag = ObjectTagInvalid;
        Flush();
    }

    BOOL IsValid() const
    {
        return (Tag == ObjectTagOutputNativePostscript);
    }

    VOID Flush()
    {
        if (Pos != Data)
        {
            Count = (WORD)(Pos - Data);

            if (ExtEscape(Hdc, PASSTHROUGH, Count + sizeof(WORD),
                          (LPCSTR)&Count, 0, NULL) <= 0)
            {
                Tag = ObjectTagInvalid;
            }

            Pos = Data;
        }
    }

    VOID __cdecl Printf(const CHAR *format, ...)
    {
        va_list args;

        va_start(args, format);
        wvsprintfA(Pos, format, args);
        va_end(args);

        Pos += strlen(Pos);

        CheckFlush();
    }

    VOID WriteByte(CHAR c)
    {
        *Pos++ = c;

        CheckFlush();
    }

    VOID WriteInt(INT value)
    {
        Printf("%d", value);

        CheckFlush();
    }

    // Integers as "%d", others with 4 decimals (wvsprintf has no %f).

    NativePostscriptOutput & WriteReal(REAL value)
    {
        REAL absValue = REALABS(value);

        if (REALABS(TOREAL(GpRound(value)) - absValue) < REAL_EPSILON)
        {
            Printf("%d", GpRound(value));
        }
        else
        {
            const CHAR *sign = (value < 0.0f) ? "-" : "";

            REAL fraction = REALABS((value - TOREAL(Truncate(value))) * 10000.0f);

            Printf("%s%d.%04d", sign, Truncate(absValue), Truncate(fraction));
        }

        CheckFlush();

        return *this;
    }

    // Writes points[start..end] (device POINTs) as m/l/c operators.

    VOID WritePath(
        const GpPoint * points,
        const BYTE *    types,
        INT             start,
        INT             end
        )
    {
        for (INT i = start; i <= end; i++)
        {
            switch (types[i] & PathPointTypePathTypeMask)
            {
            case PathPointTypeStart:
                WriteInt(points[i].X);
                Printf(" ");
                WriteInt(points[i].Y);
                Printf(" m ");
                break;

            case PathPointTypeLine:
                WriteInt(points[i].X);
                Printf(" ");
                WriteInt(points[i].Y);
                Printf(" l ");
                break;

            case PathPointTypeBezier:
                WriteInt(points[i].X);
                Printf(" ");
                WriteInt(points[i].Y);
                Printf(" ");
                WriteInt(points[i+1].X);
                Printf(" ");
                WriteInt(points[i+1].Y);
                Printf(" ");
                WriteInt(points[i+2].X);
                Printf(" ");
                WriteInt(points[i+2].Y);
                Printf(" c ");
                i += 2;
                break;
            }

            if (types[i] & PathPointTypeCloseSubpath)
            {
                Printf("CP\r\n");
            }
        }
    }

    // Rounds toward zero

    static INT Truncate(REAL value)
    {
        return (value < 0.0f) ? -GpFloor(-value) : GpFloor(value);
    }
};

/**************************************************************************\
*
* Class Description:
*
*   LZW encoder for the level 2 LZWDecode filter: 9 to 12 bit codes,
*   clear table code 256, end of data 257, a hashed string table.
*
\**************************************************************************/

#define LZW_CLEAR       0x100
#define LZW_EOD         0x101
#define LZW_FIRSTCODE   0x102
#define LZW_MAXCODE     0xffe
#define LZW_HASHSIZE    0x1e02
#define LZW_HASHPRIME   0x1e01
#define LZW_USED        0x80000000

class LzwEncoder
{
private:

    BOOL        Active;
    BYTE *      Out;
    INT         OutSize;
    INT         OutPos;
    INT         CodeBits;
    INT         BitCount;           // bits pending in BitBuffer
    BYTE        BitBuffer;
    INT         Prefix;             // current string, -1 if none
    INT         NextCode;

    struct
    {
        UINT32  Key;                // prefix << 16 | character, LZW_USED
        UINT32  Code;
    } Table[LZW_HASHSIZE];

    VOID PutCode(UINT32 code)
    {
        INT total = CodeBits + BitCount;
        BYTE b = (BYTE)(code >> (total - 8)) | BitBuffer;

        BitCount = total;

        while (BitCount >= 8)
        {
            Out[OutPos++] = b;
            BitCount -= 8;

            INT shift = 8 - BitCount;

            if (shift > 0)
                b = (BYTE)(code << shift);
            else
                b = (BYTE)(code >> (BitCount - 8));

            BitBuffer = b;
        }
    }

    INT Lookup(INT c)
    {
        UINT32 key = ((UINT32)Prefix << 16) | (UINT32)c;
        UINT32 i = key % LZW_HASHPRIME;

        while ((Table[i].Key & LZW_USED) && (Table[i].Key != (key | LZW_USED)))
        {
            if (++i >= LZW_HASHSIZE)
                i = 0;
        }

        return (Table[i].Key == (key | LZW_USED)) ? (INT)Table[i].Code : -1;
    }

    VOID AddEntry(UINT32 key)
    {
        UINT32 i = key % LZW_HASHPRIME;

        while (Table[i].Key != 0)
        {
            if (++i >= LZW_HASHSIZE)
                i = 0;
        }

        Table[i].Key = key | LZW_USED;
        Table[i].Code = NextCode;
    }

    VOID Insert(INT c)
    {
        AddEntry(((UINT32)Prefix << 16) | (UINT32)c);

        NextCode++;

        if (NextCode >= LZW_MAXCODE)
        {
            PutCode(LZW_CLEAR);
            CodeBits = 9;
            NextCode = LZW_FIRSTCODE;
            GpMemset(Table, 0, sizeof(Table));
        }
        else if ((UINT)NextCode >= (1U << CodeBits))
        {
            CodeBits++;
        }
    }

public:

    LzwEncoder()
    {
        Active = FALSE;
    }

    VOID Begin(BYTE *out, INT outSize)
    {
        if (!Active)
        {
            Prefix = -1;
            Out = out;
            OutSize = outSize;
            Active = TRUE;
            OutPos = 0;
            CodeBits = 9;
            BitCount = 0;
            BitBuffer = 0;
            NextCode = LZW_FIRSTCODE;
            GpMemset(Table, 0, sizeof(Table));

            PutCode(LZW_CLEAR);
        }
    }

    VOID Encode(const BYTE *data, UINT count)
    {
        if (!Active)
            return;

        for (UINT i = 0; i < count; i++)
        {
            INT c = data[i];

            if (Prefix == -1)
            {
                Prefix = c;
            }
            else
            {
                INT code = Lookup(c);

                if (code == -1)
                {
                    PutCode(Prefix);
                    Insert(c);
                    Prefix = c;
                }
                else
                {
                    Prefix = code;
                }
            }
        }
    }

    // Returns the encoded length.

    INT End()
    {
        if (!Active)
            return -1;

        if (Prefix != -1)
        {
            PutCode(Prefix);
        }

        // the decoder grows the code width one entry early
        Insert(LZW_EOD);
        PutCode(LZW_EOD);

        if (BitCount > 0)
        {
            Out[OutPos++] = BitBuffer;
        }

        Active = FALSE;

        return OutPos;
    }
};

// One ASCII85 group of 4 bytes (big endian); 'z' for 0.

static VOID
WriteAscii85(
    NativePostscriptOutput *ps,
    UINT32 value
    )
{
    if (value == 0)
    {
        ps->WriteByte('z');
    }
    else
    {
        for (INT i = 0; i < 5; i++)
        {
            ps->WriteByte((CHAR)(value / Ascii85Powers[i] + '!'));
            value = value % Ascii85Powers[i];
        }
    }
}

// Zero run encoding for the level 1 "expandzeros" procedure: two bytes
// of value followed by the count (0-255) of further ones.

static INT
EncodeZeroRuns(
    BYTE        value,
    const BYTE *src,
    INT         count,
    BYTE *      dst
    )
{
    INT out = 0;
    INT i = 0;

    while (i < count)
    {
        BYTE b = src[i];

        if ((b == value) && (i + 1 < count) && (src[i+1] == value))
        {
            BYTE run = 0;

            i += 2;

            while ((i < count) && (src[i] == value) && (run < 0xff))
            {
                run++;
                i++;
            }

            dst[out] = value;
            dst[out+1] = value;
            dst[out+2] = run;
            out += 3;
        }
        else
        {
            dst[out++] = b;
            i++;
        }
    }

    return out;
}

// A 96x91 1bpp screen of alpha against the 91x91 halftone cell, as a hex
// string. The cell origin moves by one each call.

static INT ScreenOffset = 0;

static VOID
WriteScreenPattern(
    NativePostscriptOutput *ps,
    BYTE alpha
    )
{
    INT start = ScreenOffset;

    ps->Printf("<");

    INT rowStart = start;

    for (INT row = 0; row < 91; row++, rowStart += 91)
    {
        INT index = rowStart;
        INT x = 0;

        do
        {
            BYTE bits = 0;

            for (INT bit = 0; bit < 8; bit++, x++)
            {
                INT i = index + bit;

                if (i > 91*91)
                    i -= 91*91;

                // Index 91*91 is one past the cell; the SP1 binary reads
                // the 0 byte that follows it.

                BYTE threshold = (i < 91*91) ? HT_SuperCell_GreenMono[i] : 0;

                bits = (bits << 1) | (((x < 91) && (alpha > threshold)) ? 1 : 0);
            }

            ps->WriteByte(HexDigits[bits >> 4]);
            ps->WriteByte(HexDigits[bits & 0xf]);

            index += 8;
        } while (x < 96);
    }

    ps->Printf(">\r\n");

    if (++start >= 91*91)
        start = 0;

    ScreenOffset = start;
}

/**************************************************************************\
*
* Function Description:
*
*   Constructor and destructor.
*
\**************************************************************************/

DriverPS::DriverPS(
    GpPrinterDevice *device,
    INT postscriptLevel
    ) : DriverPrint(device)
{
    PostscriptLevel = postscriptLevel;
    BrushClipSet = FALSE;
    MaskBuffer = NULL;
    ProcsetSent = FALSE;
    DriverType = DriverPostscript;
}

DriverPS::~DriverPS()
{
    if (MaskBuffer)
    {
        GpFree(MaskBuffer);
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Defines GpPBeg (and the short operator names) once per driver.
*
\**************************************************************************/

VOID
DriverPS::SendProcset(
    NativePostscriptOutput *ps
    )
{
    if (!ProcsetSent)
    {
        ProcsetSent = TRUE;

        ps->Printf(PsProcset);
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Writes the visible clip as a PostScript clip path, unless the bounds
*   are totally visible.
*
\**************************************************************************/

BOOL
DriverPS::WriteClip(
    NativePostscriptOutput *ps,
    DpContext *     context,
    const GpRect *  drawBounds
    )
{
    if (context->VisibleClip.GetRectVisibility(
            drawBounds->X,
            drawBounds->Y,
            drawBounds->X + drawBounds->Width,
            drawBounds->Y + drawBounds->Height) == DpRegion::TotallyVisible)
    {
        return FALSE;
    }

    if (!UpdateClipPath(context, FALSE))
    {
        return FALSE;
    }

    const BYTE *types = ClipTypes.GetDataBuffer();
    const GpPoint *points = ClipPoints.GetDataBuffer();
    INT count = ClipPoints.GetCount();

    ps->Printf("NP\r\n");

    if (count > 0)
    {
        ps->WritePath(points, types, 0, count - 1);
    }

    ps->Printf((ClipFillMode == FillModeAlternate) ? "eoclip\r\n" : "clip\r\n");

    return TRUE;
}

/**************************************************************************\
*
* Function Description:
*
*   Writes the brush as the current color (solid) or a pattern (hatch,
*   texture; level 1 printers get the solid color).
*
\**************************************************************************/

VOID
DriverPS::WriteBrush(
    NativePostscriptOutput *ps,
    DpContext *     context,
    const DpBrush * brush,
    UINT *          patternWidth,
    UINT *          patternHeight
    )
{
    GpMatrix matrix;
    BitmapData bmpData;
    GpBitmap *bitmap = NULL;
    ARGB hatchBits[8*8];

    bmpData.Scan0 = NULL;

    switch (brush->Type)
    {
    case BrushTypeSolidColor:
        {
            REAL red   = TOREAL((UINT)GetRValue(SolidColor) + 1) * (1.0f / 256.0f);
            REAL green = TOREAL((UINT)GetGValue(SolidColor) + 1) * (1.0f / 256.0f);
            REAL blue  = TOREAL((UINT)GetBValue(SolidColor) + 1) * (1.0f / 256.0f);

            ps->WriteReal(red);
            ps->Printf(" ");
            ps->WriteReal(green);
            ps->Printf(" ");
            ps->WriteReal(blue);
            ps->Printf(" SC\r\n");
        }
        return;

    case BrushTypeHatchFill:
        {
            // 8x8 cells at 100 DPI

            REAL scale = context->GetDpiX() * 0.01f;

            matrix.Scale(scale, scale, MatrixOrderPrepend);

            GpColor foreColor(GpColor::ConvertToPremultiplied(brush->Colors[0].GetValue()));
            foreColor.BlendOpaqueWithWhite();

            GpColor backColor(GpColor::ConvertToPremultiplied(brush->Colors[1].GetValue()));
            backColor.BlendOpaqueWithWhite();

            ARGB fore = foreColor.GetValue();
            ARGB back = backColor.GetValue();

            // the antialiased hatch pixels

            ARGB middle = 0xff000000 |
                ((((((back >> 16) & 0xff) * 3) + ((fore >> 16) & 0xff)) >> 2) << 16) |
                ((((((back >> 8) & 0xff) * 3) + ((fore >> 8) & 0xff)) >> 2) << 8) |
                ((((back & 0xff) * 3) + (fore & 0xff)) >> 2);

            for (INT y = 0; y < 8; y++)
            {
                for (INT x = 0; x < 8; x++)
                {
                    BYTE d = brush->Data[y][x];

                    hatchBits[y*8 + x] = (d == 0) ? back :
                                         (d == 0xff) ? fore : middle;
                }
            }

            bmpData.Scan0 = hatchBits;
            bmpData.Stride = 8 * sizeof(ARGB);
            bmpData.Width = 8;
            bmpData.Height = 8;
        }
        break;

    case BrushTypeTextureFill:
        {
            bitmap = ((GpTexture*)GpBrush::GetBrush(brush))->GetBitmap();

            if ((bitmap == NULL) || !bitmap->IsValid())
                return;

            if (bitmap->LockBits(NULL,
                                 IMGLOCK_READ,
                                 PixelFormat32bppPARGB,
                                 &bmpData) != Ok)
                return;

            GpMatrix::MultiplyMatrix(matrix, brush->Xform, context->WorldToDevice);
        }
        break;

    default:
        return;
    }

    if (bmpData.Scan0 == NULL)
        return;

    *patternWidth = bmpData.Width;
    *patternHeight = bmpData.Height;

    // the pixels, over white, as an RGB hex string

    ps->Printf("/datasrc ");
    ps->Printf("<");

    const ARGB *pixel = (const ARGB *)bmpData.Scan0;

    for (UINT y = 0; y < bmpData.Height; y++)
    {
        for (UINT x = 0; x < bmpData.Width; x++)
        {
            GpColor color(*pixel++);
            color.BlendOpaqueWithWhite();

            ARGB argb = color.GetValue();
            BYTE red = (BYTE)(argb >> 16);
            BYTE green = (BYTE)(argb >> 8);
            BYTE blue = (BYTE)argb;

            ps->WriteByte(HexDigits[red >> 4]);
            ps->WriteByte(HexDigits[red & 0xf]);
            ps->WriteByte(HexDigits[green >> 4]);
            ps->WriteByte(HexDigits[green & 0xf]);
            ps->WriteByte(HexDigits[blue >> 4]);
            ps->WriteByte(HexDigits[blue & 0xf]);
        }

        ps->Printf("\r\n");
    }

    ps->Printf("> def\r\n");
    ps->Printf("/paintproc {");
    ps->WriteInt(bmpData.Width);
    ps->WriteByte(' ');
    ps->WriteInt(bmpData.Height);
    ps->Printf(PsPaintProcImage);

    // Level 1: the solid color instead of the pattern

    ps->Printf(PsLevel1Test);
    ps->WriteReal(TOREAL((UINT)GetRValue(SolidColor) + 1) * (1.0f / 256.0f)).WriteByte(' ');
    ps->WriteReal(TOREAL((UINT)GetGValue(SolidColor) + 1) * (1.0f / 256.0f)).WriteByte(' ');
    ps->WriteReal(TOREAL((UINT)GetBValue(SolidColor) + 1) * (1.0f / 256.0f)).Printf(" SC}\r\n");

    ps->Printf(PsPatternDict,
               bmpData.Width, bmpData.Height, bmpData.Width, bmpData.Height);

    REAL m[6];
    matrix.GetMatrix(m);

    for (INT i = 0; i < 6; i++)
    {
        ps->WriteReal(m[i]);

        if (i < 5)
            ps->WriteByte(' ');
    }

    ps->Printf(PsPatternEnd);

    if (brush->Type == BrushTypeTextureFill)
    {
        bitmap->UnlockBits(&bmpData);
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Brush setup. Clamped texture and gradient brushes are clipped to their
*   area with an escape clip and drawn tiled; brushes that are not opaque
*   are drawn as 0-1 alpha.
*
\**************************************************************************/

BOOL
DriverPS::SetupBrush(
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
            IsOpaque = FALSE;
            IsNearConstant = TRUE;
            BrushClipSet = FALSE;
            Is01Bitmap = FALSE;
            return TRUE;
        }

        SolidColor = ToCOLORREF(brush);
    }

    IsNearConstant = FALSE;
    IsOpaque = (context->CompositingMode == CompositingModeSourceCopy);

    if ((brush->Type != BrushTypeSolidColor) &&
        (brush->Type != BrushTypeHatchFill) &&
        (brush->Wrap == WrapModeClamp))
    {
        BrushClipSet = FALSE;

        ((GpElementaryBrush*)gpBrush)->SetWrapMode(WrapModeTile);

        IsOpaque |= gpBrush->IsOpaque(TRUE);

        GpPath *path;
        GpFillMode fillMode = FillModeAlternate;

        if ((brush->Type == BrushTypePathGradient) && (brush->Path != NULL))
        {
            path = ((GpPath*)brush->Path)->Clone();

            if (path == NULL)
                return FALSE;

            path->CloseFigures();
            fillMode = path->GetFillMode();
        }
        else
        {
            path = new GpPath(FillModeAlternate);

            if (path == NULL)
                return FALSE;

            switch (brush->Type)
            {
            case BrushTypeTextureFill:
                {
                    GpBitmap *bitmap = ((GpTexture*)gpBrush)->GetBitmap();

                    if (bitmap != NULL)
                    {
                        Size size;

                        size.Width = 0;
                        size.Height = 0;
                        bitmap->GetSize(&size);

                        GpRectF rect(0.0f, 0.0f,
                                     TOREAL(size.Width), TOREAL(size.Height));

                        path->AddRect(rect);
                    }
                }
                break;

            case BrushTypePathGradient:
                path->AddLines(brush->PointsPtr, brush->Count);
                path->CloseFigures();
                break;

            case BrushTypeLinearGradient:
                path->AddRect(brush->Rect);
                break;
            }
        }

        BOOL flatten = !Globals::IsNt && path->HasCurve();

        GpMatrix matrix;
        DynByteArray flattenTypes;
        DynPointFArray flattenPoints;

        const GpPointF *pointsPtr;
        const BYTE *typesPtr;
        INT count;

        if (flatten)
        {
            path->Flatten(&flattenTypes, &flattenPoints, &matrix, 0.25f);

            pointsPtr = flattenPoints.GetDataBuffer();
            count = flattenPoints.GetCount();
            typesPtr = flattenTypes.GetDataBuffer();
        }
        else
        {
            pointsPtr = path->GetPathPoints();
            count = path->GetPointCount();
            typesPtr = path->GetPathTypes();
        }

        {
            DynPointArray points;
            DynByteArray types(const_cast<BYTE*>(typesPtr), count, count);

            POINT *transformedPoints = (POINT*) points.AddMultiple(count);

            if (transformedPoints != NULL)
            {
                GpMatrix::MultiplyMatrix(matrix, brush->Xform, context->WorldToDevice);
                matrix.Transform(pointsPtr, transformedPoints, count);

                HDC hdc = context->GetHdc(surface);

                if (hdc != NULL)
                {
                    SetupEscapeClipping(hdc, points, types, fillMode);

                    BrushClipSet = TRUE;

                    context->ReleaseHdc(hdc);
                }
            }

            delete path;
        }
    }
    else
    {
        IsOpaque |= gpBrush->IsOpaque(TRUE);
        BrushClipSet = FALSE;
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

    // PostScript has 0-1 alpha only

    if (!Is01Bitmap && !IsOpaque && !IsSolid)
    {
        Is01Bitmap = TRUE;
    }

    return FALSE;
}

VOID
DriverPS::RestoreBrush(
    DpBrush *   brush,
    DpContext * context,
    DpBitmap *  surface
    )
{
    SetupBrushCount--;

    if ((SetupBrushCount <= 1) && BrushClipSet)
    {
        ((GpElementaryBrush*)GpBrush::GetBrush(brush))->SetWrapMode(WrapModeClamp);

        HDC hdc = context->GetHdc(surface);

        if (hdc != NULL)
        {
            RestoreEscapeClipping(hdc);

            context->ReleaseHdc(hdc);
        }

        BrushClipSet = FALSE;
    }
}

/**************************************************************************\
*
* Function Description:
*
*   Strokes a path: solid pens with simple caps natively, else as
*   DriverPrint.
*
\**************************************************************************/

GpStatus
DriverPS::StrokePath(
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

    if (IsOpaque)
    {
        HDC hdc = context->GetHdc(surface);

        if (hdc != NULL)
        {
            BOOL success = FALSE;
            GpPoint *points = NULL;
            const DpBrush *brush = pen->Brush;

            if ((pen->Type == PenTypeSolidColor) &&
                (pen->PenAlignment == PenAlignmentCenter) &&
                (pen->CompoundCount == 0) &&
                ((pen->StartCap == LineCapFlat) ||
                 (pen->StartCap == LineCapRound) ||
                 (pen->StartCap == LineCapSquare)) &&
                (pen->StartCap == pen->EndCap) &&
                ((pen->DashCap == LineCapFlat) ||
                 (pen->DashCap == LineCapRound) ||
                 (pen->DashCap == LineCapSquare)) &&
                ((brush->Type == BrushTypeSolidColor) ||
                 (brush->Type == BrushTypeHatchFill) ||
                 (brush->Type == BrushTypeTextureFill)))
            {
                if (brush->Type == BrushTypeTextureFill)
                {
                    // small textures only

                    GpBitmap *bitmap = ((GpTexture*)GpBrush::GetBrush(brush))->GetBitmap();

                    if ((bitmap == NULL) || !bitmap->IsValid())
                        goto Release;

                    Size size;

                    size.Width = 0;
                    size.Height = 0;
                    bitmap->GetSize(&size);

                    if (size.Width * size.Height * 3 > 15000)
                        goto Release;
                }

                {
                    NativePostscriptOutput ps(hdc);

                    SendProcset(&ps);

                    // linecap

                    GpLineCap cap = (pen->DashCount == 0) ? pen->StartCap : pen->DashCap;

                    switch (cap)
                    {
                    case LineCapFlat:   ps.Printf("0 "); break;
                    case LineCapSquare: ps.Printf("2 "); break;
                    case LineCapRound:  ps.Printf("1 "); break;
                    }

                    // linejoin and miterlimit

                    switch (pen->Join)
                    {
                    case LineJoinMiter:
                    case LineJoinMiterClipped:
                        ps.Printf("0 ");
                        ps.WriteReal(pen->MiterLimit);
                        ps.Printf(" ");
                        break;

                    case LineJoinBevel:
                        ps.Printf("2 10 ");
                        break;

                    case LineJoinRound:
                        ps.Printf("1 10 ");
                        break;
                    }

                    // linewidth in device units

                    REAL width = (pen->Width > REAL_EPSILON) ? pen->Width : 1.0f;

                    if ((pen->Unit != UnitWorld) && (pen->Unit != UnitDisplay))
                    {
                        width = GetDeviceWidth(width, pen->Unit, surface->DpiX);
                    }

                    if (!context->WorldToDevice.IsIdentity() && (pen->Unit != UnitPixel))
                    {
                        GpPointF vector(width, 0.0f);
                        GpPointF origin(0.0f, 0.0f);

                        context->WorldToDevice.VectorTransform(&vector, 1);

                        width = GetDistance(origin, vector);
                    }

                    if (pen->Width > REAL_EPSILON)
                    {
                        ps.WriteReal(width);
                        ps.Printf(" ");
                    }
                    else
                    {
                        ps.Printf("0 ");
                    }

                    // dash array and offset

                    if (pen->DashCount > 0)
                    {
                        REAL *dashes = (REAL*) GpMalloc(pen->DashCount * sizeof(REAL));

                        if (dashes != NULL)
                        {
                            for (INT i = 0; i < pen->DashCount; i++)
                            {
                                dashes[i] = width * pen->DashArray[i];
                            }

                            GpPen *gpPen = GpPen::GetPen(pen);

                            if (gpPen != NULL)
                            {
                                gpPen->AdjustDashArrayForCaps(width, dashes, pen->DashCount);
                            }
                            else
                            {
                                GpFree(dashes);
                                dashes = NULL;
                            }
                        }

                        ps.Printf("[");

                        for (INT i = 0; i < pen->DashCount; i++)
                        {
                            ps.WriteReal((dashes != NULL) ? dashes[i] :
                                                            width * pen->DashArray[i]);

                            if (i != pen->DashCount - 1)
                            {
                                ps.Printf(" ");
                            }
                        }

                        // The SP1 binary passes the offset as a double to
                        // "%d": the low 32 bits of the double are printed.

                        double offset = pen->DashOffset;
                        UINT64 offsetBits;

                        GpMemcpy(&offsetBits, &offset, sizeof(offsetBits));

                        ps.Printf("] %d ", (INT)(UINT32)offsetBits);

                        if (dashes != NULL)
                        {
                            GpFree(dashes);
                        }
                    }
                    else
                    {
                        ps.Printf("[] 0 ");
                    }

                    ps.Printf("1 GpPBeg\r\n");

                    WriteClip(&ps, context, drawBounds);

                    UINT patternWidth;
                    UINT patternHeight;

                    WriteBrush(&ps, context, pen->Brush, &patternWidth, &patternHeight);

                    // each subpath stroked

                    const BYTE *types = path->GetPathTypes();
                    INT start = 0;
                    INT end = 0;
                    BOOL isClosed = FALSE;

                    DpPathIterator iter(path);

                    if (iter.IsValid())
                    {
                        points = (GpPoint*) GpMalloc(path->GetPointCount() * sizeof(GpPoint));

                        if (points != NULL)
                        {
                            context->WorldToDevice.Transform(path->GetPathPoints(),
                                                             (POINT*)points,
                                                             path->GetPointCount());

                            ps.Printf("NP\r\n");

                            while (iter.NextSubpath(&start, &end, &isClosed))
                            {
                                ps.WritePath(points, types, start, end);
                                ps.Printf("S\r\n");
                            }
                        }
                    }

                    ps.Printf("GSE\r\n");

                    success = ps.IsValid();
                }
            }

Release:
            context->ReleaseHdc(hdc);

            if (points != NULL)
            {
                GpFree(points);
            }

            if (success)
            {
                status = Ok;
                goto Exit;
            }
        }
    }

    status = DriverPrint::StrokePath(context, surface, drawBounds, path, pen);

Exit:
    RestoreBrush(const_cast<DpBrush*>(pen->Brush), context, surface);

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Semi-transparent solid fill: the path is clipped and screened with a
*   91x91 tiled imagemask of the alpha.
*
\**************************************************************************/

GpStatus
DriverPS::FillPathScreened(
    HDC             hdc,
    DpContext *     context,
    const GpRect *  drawBounds,
    const DpPath *  path,
    BYTE            alpha
    )
{
    INT count = path->GetPointCount();
    const GpPointF *pathPoints = path->GetPathPoints();
    const BYTE *types = path->GetPathTypes();

    if (count == 0)
    {
        return Ok;
    }

    DynPointArray points;

    POINT *transformedPoints = (POINT*) points.AddMultiple(count);

    if (transformedPoints == NULL)
    {
        return OutOfMemory;
    }

    NativePostscriptOutput ps(hdc);

    SendProcset(&ps);

    ps.Printf("0 GpPBeg\r\n");

    WriteClip(&ps, context, drawBounds);

    context->WorldToDevice.Transform(pathPoints, transformedPoints, count);

    ps.Printf("NP\r\n");

    ps.WritePath((GpPoint*)transformedPoints, types, 0, count - 1);

    ps.Printf((path->GetFillMode() == FillModeAlternate) ? "eoclip\r\n" : "clip\r\n");

    ps.WriteInt(drawBounds->X);
    ps.Printf(" ");
    ps.WriteInt(drawBounds->Y);
    ps.Printf(" translate ");

    ps.WriteReal(TOREAL((UINT)GetRValue(SolidColor)) * (1.0f / 256.0f));
    ps.Printf(" ");
    ps.WriteReal(TOREAL((UINT)GetGValue(SolidColor)) * (1.0f / 256.0f));
    ps.Printf(" ");
    ps.WriteReal(TOREAL((UINT)GetBValue(SolidColor)) * (1.0f / 256.0f));
    ps.Printf(" ");
    ps.Printf("setrgbcolor\r\n");

    ps.Printf("/ds\r\n");
    WriteScreenPattern(&ps, alpha);
    ps.Printf(" def\r\n");

    // 0 91 height { 0 91 width { tile } for pop } for

    ps.Printf("0 91 ");
    ps.WriteInt(drawBounds->Height);
    ps.Printf(" {");
    ps.Printf("0 91 ");
    ps.WriteInt(drawBounds->Width);
    ps.Printf(" {");
    ps.Printf("1 index gsave translate ");
    ps.Printf("96 91 scale ");
    ps.Printf("96 91 true [96 0 0 -91 0 91] ds imagemask ");
    ps.Printf("grestore} for pop} for\r\n");
    ps.Printf("GSE\r\n");

    return Ok;
}

/**************************************************************************\
*
* Function Description:
*
*   Fills a path: solid, hatch and tiled texture brushes natively,
*   semi-transparent solid ones screened, else as DriverPrint.
*
\**************************************************************************/

GpStatus
DriverPS::FillPath(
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

    if (!IsOpaque && IsSolid)
    {
        HDC hdc = context->GetHdc(surface);

        if (hdc != NULL)
        {
            status = FillPathScreened(hdc, context, drawBounds, path, SolidAlpha);

            context->ReleaseHdc(hdc);

            if (status == Ok)
                goto Exit;
        }
    }
    else
    {
        if (brush->Type == BrushTypeTextureFill)
        {
            // small textures only

            GpBitmap *bitmap = ((GpTexture*)GpBrush::GetBrush(brush))->GetBitmap();

            if ((bitmap == NULL) || !bitmap->IsValid())
                goto Fallback;

            Size size;

            size.Width = 0;
            size.Height = 0;
            bitmap->GetSize(&size);

            if (size.Width * size.Height * 3 > 15000)
                goto Fallback;
        }

        if ((brush->Type == BrushTypeSolidColor) ||
            ((brush->Type == BrushTypeTextureFill) && (brush->Wrap == WrapModeTile)) ||
            (brush->Type == BrushTypeHatchFill))
        {
            HDC hdc = context->GetHdc(surface);
            GpPoint *points = NULL;
            BOOL success;

            {
                NativePostscriptOutput ps(hdc);

                SendProcset(&ps);

                ps.Printf("0 GpPBeg\r\n");

                WriteClip(&ps, context, drawBounds);

                UINT patternWidth;
                UINT patternHeight;

                WriteBrush(&ps, context, brush, &patternWidth, &patternHeight);

                const BYTE *types = path->GetPathTypes();
                INT start = 0;
                INT end = 0;
                BOOL isClosed = FALSE;

                DpPathIterator iter(path);

                if (iter.IsValid())
                {
                    points = (GpPoint*) GpMalloc(path->GetPointCount() * sizeof(GpPoint));

                    if (points != NULL)
                    {
                        context->WorldToDevice.Transform(path->GetPathPoints(),
                                                         (POINT*)points,
                                                         path->GetPointCount());

                        ps.Printf("NP\r\n");

                        while (iter.NextSubpath(&start, &end, &isClosed))
                        {
                            ps.WritePath(points, types, start, end);
                        }

                        ps.Printf((path->GetFillMode() == FillModeWinding) ?
                                  "F\r\n" : "AF\r\n");
                    }
                }

                ps.Printf("GSE\r\n");

                success = ps.IsValid();

                // released before the buffer is flushed, as SP1 does
                context->ReleaseHdc(hdc);
            }

            if (points != NULL)
            {
                GpFree(points);
            }

            if (success)
            {
                status = Ok;
                goto Exit;
            }
        }
    }

Fallback:
    status = DriverPrint::FillPath(context, surface, drawBounds, path, brush);

Exit:
    RestoreBrush(const_cast<DpBrush*>(brush), context, surface);

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Fills rectangles as paths (FillPath), each with its device bounds.
*
\**************************************************************************/

GpStatus
DriverPS::FillRects(
    DpContext *     context,
    DpBitmap *      surface,
    const GpRect *  drawBounds,
    INT             numRects,
    const GpRectF * rects,
    const DpBrush * brush
    )
{
    GpStatus status = Ok;

    for (INT i = 0; i < numRects; i++, rects++)
    {
        GpPath path(FillModeAlternate);

        path.AddRect(*rects);

        GpRectF rectf = *rects;

        context->WorldToDevice.TransformRect(rectf);

        INT left = RasterizerCeiling(rectf.X);
        INT top = RasterizerCeiling(rectf.Y);

        GpRect bounds(left - 2,
                      top - 2,
                      RasterizerCeiling(rectf.X + rectf.Width) - left + 4,
                      RasterizerCeiling(rectf.Y + rectf.Height) - top + 4);

        GpStatus result = FillPath(context, surface, &bounds, &path, brush);

        if (result != Ok)
        {
            status = result;
        }
    }

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Fills a region as a path (FillPath).
*
\**************************************************************************/

GpStatus
DriverPS::FillRegion(
    DpContext *         context,
    DpBitmap *          surface,
    const GpRect *      drawBounds,
    const DpRegion *    region,
    const DpBrush *     brush
    )
{
    if (SetupBrush(const_cast<DpBrush*>(brush), context, surface))
        return Ok;

    GpStatus status = GenericError;

    RegionToPath convertRegion;
    DynPointArray points;
    DynByteArray types;

    if (convertRegion.ConvertRegionToPath(region, points, types))
    {
        GpPoint *pointArray = points.GetDataBuffer();
        INT numPoints = points.GetCount();

        GpPointF *pointFArray = (GpPointF*) GpMalloc(numPoints * sizeof(GpPointF));

        if (pointFArray == NULL)
        {
            status = OutOfMemory;
        }
        else
        {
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

                    status = FillPath(context, surface, &newBounds, &path, brush);
                }
            }

            GpFree(pointFArray);
        }
    }

    RestoreBrush(const_cast<DpBrush*>(brush), context, surface);

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Level 1 imagemask: each mask row in chunks of up to 3200 pixels, hex
*   with zero runs, drawn by the "im" procedure.
*
\**************************************************************************/

GpStatus
DriverPS::OutputMaskLevel1(
    NativePostscriptOutput *ps,
    DpBitmap *      surface,
    const GpRect *  bandBoundsDev,
    INT             offset,
    INT             size
    )
{
    EpScanDIB *scan = (EpScanDIB*) surface->Scan;
    BYTE *encoded = MaskBuffer + offset;
    INT height = bandBoundsDev->Height;
    INT width = bandBoundsDev->Width;

    for (INT y = 0; y < height; y++)
    {
        // bottom-up mask

        const BYTE *row = scan->GetMaskBuffer() +
                          (bandBoundsDev->Height - y - 1) * scan->GetMaskStride();

        INT xStart = 0;
        INT xEnd = min(width, 3200);

        while (xStart < width)
        {
            INT pixels = xEnd - xStart;

            // bytes of the chunk, up to the next DWORD
            INT bytes = (pixels - 1) >> 3;
            bytes += 4 - (bytes % 4);

            ps->Printf("<");

            INT length = EncodeZeroRuns(0, row, bytes, encoded);

            for (INT i = 0; i < length; i++)
            {
                ps->WriteByte(HexDigits[encoded[i] >> 4]);
                ps->WriteByte(HexDigits[encoded[i] & 0xf]);
            }

            ps->Printf(">");

            row += bytes;

            if (xStart == 0)
            {
                ps->Printf(" 1 %d %d im\r\n", xStart, xEnd);
            }
            else
            {
                ps->Printf(" 0 %d %d im\r\n", xStart, pixels);
            }

            xStart += 3200;
            xEnd = min(width, xStart + 3200);
        }
    }

    return Ok;
}

/**************************************************************************\
*
* Function Description:
*
*   Level 2 imagemask: the band mask in vertical strips of at most 3200
*   pixels and 128K bits, LZW compressed and ASCII85 encoded.
*
\**************************************************************************/

GpStatus
DriverPS::OutputMaskLevel2(
    NativePostscriptOutput *ps,
    DpBitmap *      surface,
    const GpRect *  bandBoundsDev,
    INT             offset,
    INT             size
    )
{
    EpScanDIB *scan = (EpScanDIB*) surface->Scan;
    INT maskStride = scan->GetMaskStride();
    INT height = bandBoundsDev->Height;
    BYTE *encoded = MaskBuffer + offset;
    INT widthBits = maskStride * 8;

    INT stripBits = (0x20000 / height) & ~7;

    if (stripBits >= 3200)
    {
        stripBits = 3200;
    }

    LzwEncoder *lzw = new LzwEncoder;

    if (lzw == NULL)
    {
        return OutOfMemory;
    }

    for (INT x = 0; x < widthBits; )
    {
        INT xEnd = x + stripBits;
        INT right = min(xEnd, widthBits);
        INT bytesPerRow = (right - x) / 8;

        lzw->Begin(encoded, size);

        for (INT y = 0; y < height; y++)
        {
            lzw->Encode(scan->GetMaskBuffer() + y * maskStride + x / 8, bytesPerRow);
        }

        INT length = lzw->End();

        ps->Printf("p2e %%<~");

        // whole groups of 4, zero padded

        GpMemset(encoded + length, 0, 4 - (length & 3));

        INT padded = ((length - 1) | 3) + 1;

        for (INT i = 0; i < padded; i += 4)
        {
            UINT32 value = ((UINT32)encoded[i] << 24) |
                           ((UINT32)encoded[i+1] << 16) |
                           ((UINT32)encoded[i+2] << 8) |
                           (UINT32)encoded[i+3];

            WriteAscii85(ps, value);
        }

        ps->Printf("~>");

        ps->Printf(" %d %d %d %d %d im\r\n",
                   bytesPerRow * height,
                   height,
                   bytesPerRow * 8,
                   bandBoundsDev->Y,
                   bandBoundsDev->X + x);

        x = xEnd;
    }

    delete lzw;

    return Ok;
}

/**************************************************************************\
*
* Function Description:
*
*   Solid fills (and text) rasterized at device DPI: the 1bpp mask of the
*   band as an imagemask in the solid color. The first band sends the
*   procedures, the last one restores the state.
*
\**************************************************************************/

GpStatus
DriverPS::OutputSolidMask(
    HDC             hdc,
    DpBitmap *      surface,
    const GpRect *  bandBoundsDev,
    BOOL            empty
    )
{
    GpStatus status = Ok;
    NativePostscriptOutput ps(hdc);

    EpScanDIB *scan = (EpScanDIB*) surface->Scan;
    INT size;
    INT offset;

    if (PostscriptLevel == 1)
    {
        if (Band == 0)
        {
            ps.Printf(PsMaskLevel1Header,
                      PostscriptScalerX, PostscriptScalerY,
                      bandBoundsDev->X, bandBoundsDev->Y - 1);
            ps.Printf(PsMaskLevel1Search);
            ps.Printf(PsMaskLevel1Image,
                      GetRValue(SolidColor), GetGValue(SolidColor),
                      GetBValue(SolidColor));
        }

        size = ((INT)((double)(scan->GetMaskStride() * bandBoundsDev->Height) * 1.5 + 16.0) + 3) & ~3;
        offset = size * 2 + 0x80;
    }
    else
    {
        if (Band == 0)
        {
            ps.Printf(PsMaskLevel2Header,
                      PostscriptScalerX, PostscriptScalerY,
                      GetRValue(SolidColor), GetGValue(SolidColor),
                      GetBValue(SolidColor));
        }

        size = ((INT)((double)(scan->GetMaskStride() * bandBoundsDev->Height) * 1.5 + 16.0) + 3) & ~3;
        offset = (INT)((double)size * 1.25 + 128.0);
    }

    if (Band == 0)
    {
        MaskBuffer = (BYTE*) GpMalloc(offset + size);
    }

    if (MaskBuffer == NULL)
    {
        return OutOfMemory;
    }

    if (!empty)
    {
        if (PostscriptLevel == 1)
        {
            status = OutputMaskLevel1(&ps, surface, bandBoundsDev, offset, size);
        }
        else
        {
            status = OutputMaskLevel2(&ps, surface, bandBoundsDev, offset, size);
        }
    }
    else if (PostscriptLevel == 1)
    {
        // keep the line position of "im"
        ps.Printf("0 %d translate\r\n", bandBoundsDev->Height);
    }

    if (Band == NumBands - 1)
    {
        if (MaskBuffer != NULL)
        {
            GpFree(MaskBuffer);
            MaskBuffer = NULL;
        }

        ps.Printf("restore \r\n");
    }

    return status;
}

/**************************************************************************\
*
* Function Description:
*
*   Sends the current band. Solid: the device DPI mask (OutputSolidMask).
*   Otherwise the capped DPI buffer: whole for opaque brushes, the visible
*   runs of each row for 0-1 alpha, and for near constant alpha lines
*   screened at 75 lines per inch.
*
\**************************************************************************/

GpStatus
DriverPS::OutputBufferDIB(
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

    GpRect bounds;
    BOOL empty = !scan->GetActualBounds(&bounds) ||
                 (bounds.Width == 0) || (bounds.Height == 0);

    INT capX = bounds.X / ScaleX;
    INT capY = bounds.Y / ScaleY;
    INT capWidth = bounds.Width / ScaleX;
    INT capHeight = bounds.Height / ScaleY;

    if (IsSolid)
    {
        // Switch an NT driver to GDI centric mode before the first band

        if (Globals::IsNt && (Band == 0))
        {
            DWORD escape = POSTSCRIPT_IDENTIFY;

            if (ExtEscape(hdc, QUERYESCSUPPORT, sizeof(escape),
                          (LPCSTR)&escape, 0, NULL))
            {
                DWORD mode = PSIDENT_GDICENTRIC;

                if (ExtEscape(hdc, POSTSCRIPT_IDENTIFY, sizeof(mode),
                              (LPCSTR)&mode, 0, NULL) <= 0)
                {
                    return GenericError;
                }
            }
        }

        return OutputSolidMask(hdc, surface, bandBoundsDev, empty);
    }

    if ((Band == 0) && (clipPath != NULL))
    {
        SetupPathClipping(hdc, context, clipPath);
    }

    if (!empty)
    {
        struct
        {
            BITMAPINFOHEADER bmiHeader;
            RGBQUAD          bmiColors[3];
        } bufInfo;

        GpMemcpy(&bufInfo, scan->GetBufferBITMAPINFO(), sizeof(bufInfo));

        BYTE *bufStart = scan->GetStartBuffer();
        INT bufStride = scan->GetBufferStride();
        INT lineStep = 0;
        INT lineHeight = 0;
        BOOL runs = Is01Bitmap;

        if (!runs && !IsOpaque)
        {
            lineStep = GpCeiling(surface->DpiY * (1.0f / 75.0f));

            if (lineStep != 0)
            {
                // lines covering alpha of each lineStep

                BYTE alpha = (BYTE)(((INT)MinAlpha + (INT)MaxAlpha) >> 1);

                lineHeight = GpCeiling(TOREAL(alpha) / TOREAL(256 / lineStep));

                if (lineHeight == 0)
                {
                    runs = TRUE;
                }
            }
        }

        if (runs)
        {
            // Visible runs of each row as 24bpp spans; the row is
            // compacted to 24bpp in place.

            INT xEnd = capX + capWidth;
            INT yEnd = capY + capHeight;
            BOOL inRun = FALSE;
            INT runX = 0;

            bufInfo.bmiHeader.biHeight = 1;
            bufInfo.bmiHeader.biBitCount = 24;
            bufInfo.bmiHeader.biCompression = BI_RGB;

            for (INT y = capY; y < yEnd; y++)
            {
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
        }
        else if (lineHeight != 0)
        {
            // lineHeight device lines of every lineStep. The SP1 binary
            // ends at bounds.Height, not at the bottom of the bounds.

            bufInfo.bmiHeader.biHeight = 1;

            if (lineHeight <= ScaleY)
            {
                for (INT y = bounds.Y; y < bounds.Height; y += lineStep)
                {
                    INT srcRow = y / ScaleY;

                    if (!StretchDIBits(hdc,
                                       bandBoundsDev->X + bounds.X,
                                       bandBoundsDev->Y + y,
                                       bounds.Width,
                                       lineHeight,
                                       capX,
                                       0,
                                       capWidth,
                                       1,
                                       bufStart + (bandBoundsCap->Height - srcRow - 1) *
                                                  bufStride,
                                       (BITMAPINFO*)&bufInfo,
                                       DIB_RGB_COLORS,
                                       SRCCOPY))
                    {
                        error = TRUE;
                        goto Exit;
                    }
                }
            }
            else
            {
                for (INT y = bounds.Y; y < bounds.Height; y += lineStep)
                {
                    bufInfo.bmiHeader.biHeight =
                        GpCeiling(TOREAL(lineHeight) / TOREAL(ScaleY));

                    INT srcRow = y / ScaleY;

                    if (!StretchDIBits(hdc,
                                       bandBoundsDev->X + bounds.X,
                                       bandBoundsDev->Y + y,
                                       bounds.Width,
                                       lineHeight,
                                       capX,
                                       0,
                                       capWidth,
                                       bufInfo.bmiHeader.biHeight,
                                       bufStart + (bandBoundsCap->Height - srcRow - 1) *
                                                  bufStride,
                                       (BITMAPINFO*)&bufInfo,
                                       DIB_RGB_COLORS,
                                       SRCCOPY))
                    {
                        error = TRUE;
                        goto Exit;
                    }
                }
            }
        }
        else
        {
            bufInfo.bmiHeader.biHeight = capHeight;

            if (!StretchDIBits(hdc,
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
                               SRCCOPY))
            {
                error = TRUE;
            }
        }
    }

Exit:
    if ((Band == NumBands - 1) && (clipPath != NULL))
    {
        RestorePathClipping(hdc);
    }

    return error ? GenericError : Ok;
}
