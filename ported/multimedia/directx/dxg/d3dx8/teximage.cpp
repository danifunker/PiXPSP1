/*++

Module Name:

    teximage.cpp

Abstract:

    The image half of the port's D3DXCreateTextureFromResourceExW (see d3dx8tex.cpp for what
    the loader as a whole reads and refuses):

      - TexParseDib: a DIB's header, masks, colour table and bits, checked against the size of
        the resource. Read: a BITMAPINFOHEADER or one of its later versions (V4, V5), 1, 4 and
        8 bits a pixel with a colour table, 16 bits (BI_RGB: X1R5G5B5; BI_BITFIELDS: any
        masks), 24 bits, 32 bits (BI_RGB: X8R8G8B8; BI_BITFIELDS: any masks), bottom-up and
        top-down. Refused with D3DXERR_INVALIDDATA: BITMAPCOREHEADER (OS/2) DIBs, BI_RLE4,
        BI_RLE8, BI_JPEG, BI_PNG, other bit counts, and anything that does not fit in the
        resource. The alpha mask of a V4/V5 header is not read: the texels of a DIB are
        opaque, as D3DX 8 reads a 32-bit BMP as X8R8G8B8.
      - TexDecode: the DIB as A8R8G8B8 texels, top row first, alpha 0xFF; a texel equal to the
        colour key (a D3DCOLOR compared with the texel as A8R8G8B8, 0 for none) becomes
        transparent black (0x00000000). Channels narrower than 8 bits are widened by repeating
        their bits (5 bits 0x1F gives 0xFF), as D3DX does.
      - TexResample: the top level from the image when their sizes differ. D3DX_FILTER_NONE:
        the image copied to the top left corner, transparent black outside it (the SDK's
        definition); D3DX_FILTER_POINT: nearest texel; D3DX_FILTER_LINEAR and D3DX_DEFAULT:
        bilinear. D3DX_FILTER_TRIANGLE and D3DX_FILTER_BOX, which D3DX implements as area
        filters, are done as bilinear here (exact for enlarging; for reducing by more than 2
        it samples rather than averages). D3DX_FILTER_MIRROR_U/V decide what lies beyond the
        edge, as in D3DX: the image mirrored, else wrapped around. D3DX_FILTER_DITHER is
        ignored: texels are rounded to the nearest value of the format.
      - TexHalve: a level of the mipmap chain from the one above. D3DX_FILTER_NONE and
        D3DX_FILTER_POINT: the top left texel of each 2x2 block; every other filter (and
        D3DX_DEFAULT, which is D3DX_FILTER_BOX in the SDK) the average of the 2x2 block,
        rounded. A side of 1 is not halved (its texel is used twice).
      - TexPack: A8R8G8B8 texels into a locked texture of format A8R8G8B8, X8R8G8B8, R8G8B8,
        R5G6B5, X1R5G5B5, A1R5G5B5, A4R4G4B4 or X4R4G4B4 (the X bits written as ones). No
        other format is written (TexFormatWritable).

    The DIB may sit at any byte address (a .bmp file in an RT_RCDATA resource puts it two
    bytes past a DWORD boundary): its header, masks and wider pixels are read a byte at a
    time.

--*/

#include <windows.h>
#include <d3dx8.h>
#include "teximage.h"


static DWORD
TexReadDword(
    CONST BYTE *p
    )
{
    return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}


HRESULT
TexParseDib(
    CONST BYTE *pDib,
    SIZE_T cbDib,
    SIZE_T BitsOffset,
    PTEXIMAGE_SOURCE pSource
    )

/*++

Routine Description:

    Checks a DIB of cbDib bytes at pDib and describes it in *pSource. BitsOffset is the
    offset of its bits from pDib, or TEX_BITS_PACKED when they follow the colour table.

Return Value:

    S_OK, or D3DXERR_INVALIDDATA for a DIB that is not read (see the module header).

--*/

{
    BITMAPINFOHEADER bih;
    SIZE_T TableOffset;
    SIZE_T Offset;
    SIZE_T cEntries;
    LONG Height;
    UINT Stride;

    if (cbDib < sizeof(BITMAPINFOHEADER)) {
        return D3DXERR_INVALIDDATA;
    }
    memcpy(&bih, pDib, sizeof(bih));
    if (bih.biSize < sizeof(BITMAPINFOHEADER) || bih.biSize > cbDib || bih.biPlanes != 1) {
        return D3DXERR_INVALIDDATA;
    }
    if (bih.biWidth <= 0 || bih.biWidth > TEX_MAX_DIMENSION ||
        bih.biHeight == 0 || bih.biHeight < -TEX_MAX_DIMENSION || bih.biHeight > TEX_MAX_DIMENSION) {
        return D3DXERR_INVALIDDATA;
    }
    switch (bih.biBitCount) {
    case 1: case 4: case 8: case 24:
        if (bih.biCompression != BI_RGB) {
            return D3DXERR_INVALIDDATA;
        }
        break;
    case 16: case 32:
        if (bih.biCompression != BI_RGB && bih.biCompression != BI_BITFIELDS) {
            return D3DXERR_INVALIDDATA;
        }
        break;
    default:
        return D3DXERR_INVALIDDATA;
    }

    Height = bih.biHeight;
    pSource->Width = (UINT)bih.biWidth;
    pSource->TopDown = (Height < 0);
    pSource->Height = (UINT)(Height < 0 ? -Height : Height);
    pSource->BitCount = bih.biBitCount;
    pSource->Masks[0] = pSource->Masks[1] = pSource->Masks[2] = 0;
    pSource->ColorTable = NULL;
    pSource->ColorCount = 0;

    /*
     * The masks of BI_BITFIELDS are at offset 40 in every version of the header: after a
     * BITMAPINFOHEADER, inside the later ones. The colour table follows the header, and the
     * masks when they follow it.
     */
    TableOffset = bih.biSize;
    if (bih.biCompression == BI_BITFIELDS) {
        if (sizeof(BITMAPINFOHEADER) + 3 * sizeof(DWORD) > cbDib) {
            return D3DXERR_INVALIDDATA;
        }
        pSource->Masks[0] = TexReadDword(pDib + sizeof(BITMAPINFOHEADER));
        pSource->Masks[1] = TexReadDword(pDib + sizeof(BITMAPINFOHEADER) + 4);
        pSource->Masks[2] = TexReadDword(pDib + sizeof(BITMAPINFOHEADER) + 8);
        if ((pSource->Masks[0] | pSource->Masks[1] | pSource->Masks[2]) == 0) {
            return D3DXERR_INVALIDDATA;
        }
        if (bih.biSize == sizeof(BITMAPINFOHEADER)) {
            TableOffset += 3 * sizeof(DWORD);
        }
    } else if (bih.biBitCount == 16) {
        pSource->Masks[0] = 0x7c00; pSource->Masks[1] = 0x03e0; pSource->Masks[2] = 0x001f;
    } else if (bih.biBitCount == 32) {
        pSource->Masks[0] = 0xff0000; pSource->Masks[1] = 0xff00; pSource->Masks[2] = 0xff;
    }

    /*
     * The colour table: biClrUsed entries, or all 2^n of an n-bit DIB when it is 0. A DIB of
     * more than 8 bits may carry one too (biClrUsed), which is skipped.
     */
    if (bih.biBitCount <= 8) {
        cEntries = bih.biClrUsed ? bih.biClrUsed : ((SIZE_T)1 << bih.biBitCount);
        if (cEntries > ((SIZE_T)1 << bih.biBitCount)) {
            return D3DXERR_INVALIDDATA;
        }
    } else {
        cEntries = bih.biClrUsed;
    }
    if (TableOffset > cbDib || cEntries > (cbDib - TableOffset) / sizeof(RGBQUAD)) {
        return D3DXERR_INVALIDDATA;
    }
    if (bih.biBitCount <= 8) {
        pSource->ColorTable = (CONST RGBQUAD *)(pDib + TableOffset);
        pSource->ColorCount = (UINT)cEntries;
    }

    Offset = (BitsOffset == TEX_BITS_PACKED) ? TableOffset + cEntries * sizeof(RGBQUAD) : BitsOffset;
    Stride = ((pSource->Width * bih.biBitCount + 31) / 32) * 4;
    if (Offset > cbDib || (ULONGLONG)Stride * pSource->Height > (ULONGLONG)(cbDib - Offset)) {
        return D3DXERR_INVALIDDATA;
    }
    pSource->Bits = pDib + Offset;
    pSource->Stride = Stride;

    switch (bih.biBitCount) {
    case 1: case 4: case 8:
        pSource->Format = D3DFMT_P8;
        break;
    case 24:
        pSource->Format = D3DFMT_R8G8B8;
        break;
    case 16:
        if (pSource->Masks[0] == 0xf800 && pSource->Masks[1] == 0x07e0 && pSource->Masks[2] == 0x001f) {
            pSource->Format = D3DFMT_R5G6B5;
        } else if (pSource->Masks[0] == 0x7c00 && pSource->Masks[1] == 0x03e0 && pSource->Masks[2] == 0x001f) {
            pSource->Format = D3DFMT_X1R5G5B5;
        } else if (pSource->Masks[0] == 0x0f00 && pSource->Masks[1] == 0x00f0 && pSource->Masks[2] == 0x000f) {
            pSource->Format = D3DFMT_X4R4G4B4;
        } else {
            pSource->Format = D3DFMT_UNKNOWN;
        }
        break;
    default:
        if (pSource->Masks[0] == 0xff0000 && pSource->Masks[1] == 0xff00 && pSource->Masks[2] == 0xff) {
            pSource->Format = D3DFMT_X8R8G8B8;
        } else {
            pSource->Format = D3DFMT_UNKNOWN;
        }
        break;
    }
    return S_OK;
}


/*
 * A channel of a 16 or 32 bit DIB: where its mask starts and how many bits it has (the bits
 * of a mask are taken as contiguous, as every DIB's are).
 */
typedef struct _TEXCHANNEL {
    DWORD   Mask;
    UINT    Shift;
    UINT    Bits;
} TEXCHANNEL;

static VOID
TexChannelInit(
    TEXCHANNEL *pChannel,
    DWORD Mask
    )
{
    DWORD m = Mask;

    pChannel->Mask = Mask;
    pChannel->Shift = 0;
    pChannel->Bits = 0;
    if (m == 0) {
        return;
    }
    while ((m & 1) == 0) {
        m >>= 1;
        pChannel->Shift++;
    }
    while (m & 1) {
        m >>= 1;
        pChannel->Bits++;
    }
}

static DWORD
TexChannelValue(
    CONST TEXCHANNEL *pChannel,
    DWORD Pixel
    )

/*++

Routine Description:

    The channel of Pixel widened or narrowed to 8 bits: a narrower channel's bits repeated
    from the top (5 bits abcde give abcdeabc), a wider one's top 8 bits.

--*/

{
    DWORD v;
    DWORD r;
    INT s;

    if (pChannel->Bits == 0) {
        return 0;
    }
    v = (Pixel & pChannel->Mask) >> pChannel->Shift;
    if (pChannel->Bits >= 8) {
        return v >> (pChannel->Bits - 8);
    }
    r = 0;
    for (s = 8 - (INT)pChannel->Bits; s > -(INT)pChannel->Bits; s -= (INT)pChannel->Bits) {
        r |= (s >= 0) ? (v << s) : (v >> -s);
    }
    return r & 0xff;
}


VOID
TexDecode(
    CONST TEXIMAGE_SOURCE *pSource,
    D3DCOLOR ColorKey,
    DWORD *pArgb
    )

/*++

Routine Description:

    The DIB as Width x Height A8R8G8B8 texels at pArgb, the top row first. An index beyond
    the colour table reads as opaque black.

--*/

{
    TEXCHANNEL Channel[3];
    DWORD Table[256];
    UINT x, y, i;

    TexChannelInit(&Channel[0], pSource->Masks[0]);
    TexChannelInit(&Channel[1], pSource->Masks[1]);
    TexChannelInit(&Channel[2], pSource->Masks[2]);
    for (i = 0; i < 256; i++) {
        Table[i] = 0xff000000;
        if (i < pSource->ColorCount) {
            Table[i] |= ((DWORD)pSource->ColorTable[i].rgbRed << 16) |
                        ((DWORD)pSource->ColorTable[i].rgbGreen << 8) |
                        (DWORD)pSource->ColorTable[i].rgbBlue;
        }
    }

    for (y = 0; y < pSource->Height; y++) {
        CONST BYTE *pRow = pSource->Bits +
            (SIZE_T)pSource->Stride * (pSource->TopDown ? y : pSource->Height - 1 - y);
        DWORD *pOut = pArgb + (SIZE_T)y * pSource->Width;

        for (x = 0; x < pSource->Width; x++) {
            DWORD c;
            DWORD p;

            switch (pSource->BitCount) {
            case 1:
                c = Table[(pRow[x >> 3] >> (7 - (x & 7))) & 1];
                break;
            case 4:
                c = Table[(pRow[x >> 1] >> ((x & 1) ? 0 : 4)) & 0xf];
                break;
            case 8:
                c = Table[pRow[x]];
                break;
            case 24:
                c = 0xff000000 | ((DWORD)pRow[3 * x + 2] << 16) |
                    ((DWORD)pRow[3 * x + 1] << 8) | (DWORD)pRow[3 * x];
                break;
            default:
                p = (pSource->BitCount == 16) ?
                    ((DWORD)pRow[2 * x] | ((DWORD)pRow[2 * x + 1] << 8)) :
                    TexReadDword(pRow + 4 * x);
                c = 0xff000000 | (TexChannelValue(&Channel[0], p) << 16) |
                    (TexChannelValue(&Channel[1], p) << 8) | TexChannelValue(&Channel[2], p);
                break;
            }
            if (ColorKey != 0 && c == ColorKey) {
                c = 0;
            }
            pOut[x] = c;
        }
    }
}


VOID
TexPalette(
    CONST TEXIMAGE_SOURCE *pSource,
    D3DCOLOR ColorKey,
    PALETTEENTRY *pPalette
    )

/*++

Routine Description:

    The 256 entries of pPalette from a palettized DIB's colour table, peFlags the alpha
    (0xFF); an entry equal to the colour key is transparent black, as its texels are. The
    entries past the table are opaque black.

--*/

{
    UINT i;

    for (i = 0; i < 256; i++) {
        pPalette[i].peRed = pPalette[i].peGreen = pPalette[i].peBlue = 0;
        pPalette[i].peFlags = 0xff;
        if (i < pSource->ColorCount) {
            DWORD c = 0xff000000 | ((DWORD)pSource->ColorTable[i].rgbRed << 16) |
                      ((DWORD)pSource->ColorTable[i].rgbGreen << 8) |
                      (DWORD)pSource->ColorTable[i].rgbBlue;

            if (ColorKey != 0 && c == ColorKey) {
                pPalette[i].peFlags = 0;
            } else {
                pPalette[i].peRed = pSource->ColorTable[i].rgbRed;
                pPalette[i].peGreen = pSource->ColorTable[i].rgbGreen;
                pPalette[i].peBlue = pSource->ColorTable[i].rgbBlue;
            }
        }
    }
}


static UINT
TexAddress(
    INT i,
    UINT n,
    BOOL Mirror
    )

/*++

Routine Description:

    Texel i of a row or column of n, for i beyond 0..n-1: mirrored (-1 is 0, n is n-1) or
    wrapped around (-1 is n-1, n is 0).

--*/

{
    INT p;

    if (Mirror) {
        p = 2 * (INT)n;
        i %= p;
        if (i < 0) {
            i += p;
        }
        return (UINT)(i < (INT)n ? i : p - 1 - i);
    }
    i %= (INT)n;
    if (i < 0) {
        i += (INT)n;
    }
    return (UINT)i;
}


static DWORD
TexFilterType(
    DWORD Filter
    )
{
    if (Filter == D3DX_DEFAULT) {
        return D3DX_FILTER_LINEAR;
    }
    return Filter & 0xffff;
}


VOID
TexResample(
    CONST DWORD *pSrc,
    UINT SrcWidth,
    UINT SrcHeight,
    DWORD *pDst,
    UINT DstWidth,
    UINT DstHeight,
    DWORD Filter
    )

/*++

Routine Description:

    pDst (DstWidth x DstHeight) from pSrc (SrcWidth x SrcHeight) by Filter (see the module
    header). Texel centres are mapped onto each other: destination texel x samples the
    source at (x + 0.5) * SrcWidth / DstWidth - 0.5.

--*/

{
    DWORD Type = TexFilterType(Filter);
    BOOL MirrorU = (Filter != D3DX_DEFAULT) && (Filter & D3DX_FILTER_MIRROR_U);
    BOOL MirrorV = (Filter != D3DX_DEFAULT) && (Filter & D3DX_FILTER_MIRROR_V);
    UINT x, y;

    if (SrcWidth == DstWidth && SrcHeight == DstHeight) {
        memcpy(pDst, pSrc, (SIZE_T)SrcWidth * SrcHeight * sizeof(DWORD));
        return;
    }

    if (Type == D3DX_FILTER_NONE) {
        for (y = 0; y < DstHeight; y++) {
            for (x = 0; x < DstWidth; x++) {
                pDst[(SIZE_T)y * DstWidth + x] =
                    (x < SrcWidth && y < SrcHeight) ? pSrc[(SIZE_T)y * SrcWidth + x] : 0;
            }
        }
        return;
    }

    if (Type == D3DX_FILTER_POINT) {
        for (y = 0; y < DstHeight; y++) {
            UINT sy = (UINT)(((ULONGLONG)(2 * y + 1) * SrcHeight) / (2 * (ULONGLONG)DstHeight));

            for (x = 0; x < DstWidth; x++) {
                UINT sx = (UINT)(((ULONGLONG)(2 * x + 1) * SrcWidth) / (2 * (ULONGLONG)DstWidth));

                pDst[(SIZE_T)y * DstWidth + x] = pSrc[(SIZE_T)sy * SrcWidth + sx];
            }
        }
        return;
    }

    /*
     * Bilinear (D3DX_FILTER_LINEAR, D3DX_DEFAULT, and TRIANGLE, BOX and the rest in its place). A
     * sample position is never below -0.5, so floor() is -1 below 0 and the truncation above.
     */
    for (y = 0; y < DstHeight; y++) {
        FLOAT v = ((FLOAT)y + 0.5f) * (FLOAT)SrcHeight / (FLOAT)DstHeight - 0.5f;
        INT y0 = (v < 0.0f) ? -1 : (INT)v;
        FLOAT fy;
        CONST DWORD *pRow0;
        CONST DWORD *pRow1;

        fy = v - (FLOAT)y0;
        pRow0 = pSrc + (SIZE_T)TexAddress(y0, SrcHeight, MirrorV) * SrcWidth;
        pRow1 = pSrc + (SIZE_T)TexAddress(y0 + 1, SrcHeight, MirrorV) * SrcWidth;

        for (x = 0; x < DstWidth; x++) {
            FLOAT u = ((FLOAT)x + 0.5f) * (FLOAT)SrcWidth / (FLOAT)DstWidth - 0.5f;
            INT x0 = (u < 0.0f) ? -1 : (INT)u;
            FLOAT fx;
            UINT xa, xb;
            DWORD c00, c10, c01, c11;
            DWORD Out = 0;
            UINT Shift;

            fx = u - (FLOAT)x0;
            xa = TexAddress(x0, SrcWidth, MirrorU);
            xb = TexAddress(x0 + 1, SrcWidth, MirrorU);
            c00 = pRow0[xa]; c10 = pRow0[xb];
            c01 = pRow1[xa]; c11 = pRow1[xb];

            for (Shift = 0; Shift < 32; Shift += 8) {
                FLOAT t = (1.0f - fx) * (1.0f - fy) * (FLOAT)((c00 >> Shift) & 0xff) +
                          fx * (1.0f - fy) * (FLOAT)((c10 >> Shift) & 0xff) +
                          (1.0f - fx) * fy * (FLOAT)((c01 >> Shift) & 0xff) +
                          fx * fy * (FLOAT)((c11 >> Shift) & 0xff);
                DWORD c = (DWORD)(t + 0.5f);

                Out |= ((c > 0xff) ? 0xff : c) << Shift;
            }
            pDst[(SIZE_T)y * DstWidth + x] = Out;
        }
    }
}


VOID
TexHalve(
    CONST DWORD *pSrc,
    UINT SrcWidth,
    UINT SrcHeight,
    DWORD *pDst,
    UINT DstWidth,
    UINT DstHeight,
    DWORD MipFilter
    )

/*++

Routine Description:

    A mipmap level (DstWidth x DstHeight, half the level above or 1) from the level above:
    each texel from the 2x2 block at (2x, 2y), the block's second column or row being its
    first when the level above is 1 wide or high.

--*/

{
    DWORD Type = TexFilterType(MipFilter);
    BOOL Point = (Type == D3DX_FILTER_NONE || Type == D3DX_FILTER_POINT);
    UINT x, y;

    for (y = 0; y < DstHeight; y++) {
        UINT y0 = 2 * y;
        UINT y1 = 2 * y + 1;

        if (y0 > SrcHeight - 1) y0 = SrcHeight - 1;
        if (y1 > SrcHeight - 1) y1 = SrcHeight - 1;
        for (x = 0; x < DstWidth; x++) {
            UINT x0 = 2 * x;
            UINT x1 = 2 * x + 1;
            DWORD a, b, c, d;
            DWORD Out = 0;
            UINT Shift;

            if (x0 > SrcWidth - 1) x0 = SrcWidth - 1;
            if (x1 > SrcWidth - 1) x1 = SrcWidth - 1;
            a = pSrc[(SIZE_T)y0 * SrcWidth + x0];
            if (Point) {
                pDst[(SIZE_T)y * DstWidth + x] = a;
                continue;
            }
            b = pSrc[(SIZE_T)y0 * SrcWidth + x1];
            c = pSrc[(SIZE_T)y1 * SrcWidth + x0];
            d = pSrc[(SIZE_T)y1 * SrcWidth + x1];
            for (Shift = 0; Shift < 32; Shift += 8) {
                DWORD s = ((a >> Shift) & 0xff) + ((b >> Shift) & 0xff) +
                          ((c >> Shift) & 0xff) + ((d >> Shift) & 0xff);

                Out |= ((s + 2) / 4) << Shift;
            }
            pDst[(SIZE_T)y * DstWidth + x] = Out;
        }
    }
}


BOOL
TexFormatWritable(
    D3DFORMAT Format
    )
{
    switch (Format) {
    case D3DFMT_A8R8G8B8:
    case D3DFMT_X8R8G8B8:
    case D3DFMT_R8G8B8:
    case D3DFMT_R5G6B5:
    case D3DFMT_X1R5G5B5:
    case D3DFMT_A1R5G5B5:
    case D3DFMT_A4R4G4B4:
    case D3DFMT_X4R4G4B4:
        return TRUE;
    default:
        return FALSE;
    }
}


BOOL
TexFormatHasAlpha(
    D3DFORMAT Format
    )
{
    return Format == D3DFMT_A8R8G8B8 || Format == D3DFMT_A1R5G5B5 || Format == D3DFMT_A4R4G4B4;
}


/*
 * An 8-bit channel to n bits, rounded to the nearest.
 */
#define TEX_NARROW(v, n)    (((DWORD)(v) * ((1u << (n)) - 1) + 127) / 255)

VOID
TexPack(
    CONST DWORD *pArgb,
    UINT Width,
    UINT Height,
    D3DFORMAT Format,
    BYTE *pDst,
    INT Pitch
    )

/*++

Routine Description:

    Width x Height A8R8G8B8 texels into a locked level of a texture of Format (one of
    TexFormatWritable's), its rows Pitch bytes apart.

--*/

{
    UINT x, y;

    for (y = 0; y < Height; y++) {
        CONST DWORD *pIn = pArgb + (SIZE_T)y * Width;
        BYTE *pOut = pDst + (INT_PTR)Pitch * (INT_PTR)y;

        for (x = 0; x < Width; x++) {
            DWORD c = pIn[x];
            DWORD a = c >> 24;
            DWORD r = (c >> 16) & 0xff;
            DWORD g = (c >> 8) & 0xff;
            DWORD b = c & 0xff;
            DWORD t;

            switch (Format) {
            case D3DFMT_A8R8G8B8:
            case D3DFMT_X8R8G8B8:
                t = (Format == D3DFMT_X8R8G8B8) ? (c | 0xff000000) : c;
                pOut[4 * x] = (BYTE)t;
                pOut[4 * x + 1] = (BYTE)(t >> 8);
                pOut[4 * x + 2] = (BYTE)(t >> 16);
                pOut[4 * x + 3] = (BYTE)(t >> 24);
                continue;
            case D3DFMT_R8G8B8:
                pOut[3 * x] = (BYTE)b;
                pOut[3 * x + 1] = (BYTE)g;
                pOut[3 * x + 2] = (BYTE)r;
                continue;
            case D3DFMT_R5G6B5:
                t = (TEX_NARROW(r, 5) << 11) | (TEX_NARROW(g, 6) << 5) | TEX_NARROW(b, 5);
                break;
            case D3DFMT_X1R5G5B5:
            case D3DFMT_A1R5G5B5:
                t = (TEX_NARROW(r, 5) << 10) | (TEX_NARROW(g, 5) << 5) | TEX_NARROW(b, 5);
                if (Format == D3DFMT_X1R5G5B5 || a >= 0x80) {
                    t |= 0x8000;
                }
                break;
            default:                    // D3DFMT_A4R4G4B4, D3DFMT_X4R4G4B4
                t = (TEX_NARROW(r, 4) << 8) | (TEX_NARROW(g, 4) << 4) | TEX_NARROW(b, 4);
                t |= (Format == D3DFMT_X4R4G4B4) ? 0xf000 : (TEX_NARROW(a, 4) << 12);
                break;
            }
            pOut[2 * x] = (BYTE)t;
            pOut[2 * x + 1] = (BYTE)(t >> 8);
        }
    }
}

VOID
TexUnpack(
    CONST BYTE *pSrc,
    INT Pitch,
    UINT Width,
    UINT Height,
    D3DFORMAT Format,
    DWORD *pArgb
    )

/*++

Routine Description:

    The inverse of TexPack: a locked level of a texture of Format (one of
    TexFormatWritable's), its rows Pitch bytes apart, into Width x Height A8R8G8B8 texels.
    A format without alpha reads as opaque.

--*/

{
    UINT x, y;

    for (y = 0; y < Height; y++) {
        CONST BYTE *pIn = pSrc + (INT_PTR)Pitch * (INT_PTR)y;
        DWORD *pOut = pArgb + (SIZE_T)y * Width;

        for (x = 0; x < Width; x++) {
            DWORD t, a, r, g, b;

            switch (Format) {
            case D3DFMT_A8R8G8B8:
            case D3DFMT_X8R8G8B8:
                t = pIn[4 * x] | (pIn[4 * x + 1] << 8) | (pIn[4 * x + 2] << 16) | ((DWORD)pIn[4 * x + 3] << 24);
                pOut[x] = (Format == D3DFMT_X8R8G8B8) ? (t | 0xff000000) : t;
                continue;

            case D3DFMT_R8G8B8:
                pOut[x] = 0xff000000 | pIn[3 * x] | (pIn[3 * x + 1] << 8) | (pIn[3 * x + 2] << 16);
                continue;

            default:
                break;
            }

            t = pIn[2 * x] | (pIn[2 * x + 1] << 8);
            a = 0xff;
            switch (Format) {
            case D3DFMT_R5G6B5:
                r = ((t >> 11) & 0x1f) * 255 / 31;
                g = ((t >> 5) & 0x3f) * 255 / 63;
                b = (t & 0x1f) * 255 / 31;
                break;

            case D3DFMT_X1R5G5B5:
            case D3DFMT_A1R5G5B5:
                r = ((t >> 10) & 0x1f) * 255 / 31;
                g = ((t >> 5) & 0x1f) * 255 / 31;
                b = (t & 0x1f) * 255 / 31;
                if (Format == D3DFMT_A1R5G5B5 && !(t & 0x8000)) {
                    a = 0;
                }
                break;

            default:                    // D3DFMT_A4R4G4B4, D3DFMT_X4R4G4B4
                r = ((t >> 8) & 0xf) * 17;
                g = ((t >> 4) & 0xf) * 17;
                b = (t & 0xf) * 17;
                if (Format == D3DFMT_A4R4G4B4) {
                    a = ((t >> 12) & 0xf) * 17;
                }
                break;
            }

            pOut[x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
}
