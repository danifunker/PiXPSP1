/*++

Module Name:

    teximage.h

Abstract:

    The image half of the port's D3DXCreateTextureFromResourceExW (d3dx8tex.cpp): a DIB read
    into A8R8G8B8 texels, resampled to the size of the texture, halved for the levels of the
    mipmap chain, and packed into the formats of a texture. No Direct3D calls are made here;
    d3dx8tex.cpp finds the resource, creates the texture and locks it.

--*/

#ifndef _TEXIMAGE_
#define _TEXIMAGE_

/*
 * A DIB as TexParseDib found it. Bits points to the first row in memory (the bottom row of
 * the image unless TopDown); Masks are the red, green and blue masks of a 16 or 32 bit DIB.
 */
typedef struct _TEXIMAGE_SOURCE {
    UINT            Width;
    UINT            Height;
    BOOL            TopDown;
    UINT            BitCount;
    DWORD           Masks[3];
    CONST RGBQUAD  *ColorTable;
    UINT            ColorCount;
    CONST BYTE     *Bits;
    UINT            Stride;
    D3DFORMAT       Format;             // the format D3DXIMAGE_INFO reports for it
} TEXIMAGE_SOURCE, *PTEXIMAGE_SOURCE;

/*
 * The largest image read: 16384 texels a side (Direct3D 8 textures are at most 4096).
 */
#define TEX_MAX_DIMENSION   16384

/*
 * TexParseDib: BitsOffset is the offset of the bits from the start of the DIB (a .bmp file's
 * bfOffBits less the file header), or TEX_BITS_PACKED for a packed DIB, whose bits follow its
 * colour table.
 */
#define TEX_BITS_PACKED     ((SIZE_T)-1)

HRESULT
TexParseDib(
    CONST BYTE *pDib,
    SIZE_T cbDib,
    SIZE_T BitsOffset,
    PTEXIMAGE_SOURCE pSource
    );

VOID
TexDecode(
    CONST TEXIMAGE_SOURCE *pSource,
    D3DCOLOR ColorKey,
    DWORD *pArgb
    );

VOID
TexPalette(
    CONST TEXIMAGE_SOURCE *pSource,
    D3DCOLOR ColorKey,
    PALETTEENTRY *pPalette
    );

VOID
TexResample(
    CONST DWORD *pSrc,
    UINT SrcWidth,
    UINT SrcHeight,
    DWORD *pDst,
    UINT DstWidth,
    UINT DstHeight,
    DWORD Filter
    );

VOID
TexHalve(
    CONST DWORD *pSrc,
    UINT SrcWidth,
    UINT SrcHeight,
    DWORD *pDst,
    UINT DstWidth,
    UINT DstHeight,
    DWORD MipFilter
    );

BOOL
TexFormatWritable(
    D3DFORMAT Format
    );

BOOL
TexFormatHasAlpha(
    D3DFORMAT Format
    );

VOID
TexPack(
    CONST DWORD *pArgb,
    UINT Width,
    UINT Height,
    D3DFORMAT Format,
    BYTE *pDst,
    INT Pitch
    );

VOID
TexUnpack(
    CONST BYTE *pSrc,
    INT Pitch,
    UINT Width,
    UINT Height,
    D3DFORMAT Format,
    DWORD *pArgb
    );

#endif // _TEXIMAGE_
