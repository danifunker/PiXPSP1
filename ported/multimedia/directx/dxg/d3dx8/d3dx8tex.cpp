/*++

Module Name:

    d3dx8tex.cpp

Abstract:

    D3DXCreateTextureFromResourceExW of D3DX 8 (d3dx8tex.h) for the port: what dxdiag's
    Direct3D 8 test calls to make its texture from the bitmap DIRECTX of dxdiag.rc (an
    8-bit, 256 x 256 BMP compiled as RT_BITMAP), with the back buffer's format, D3DX_DEFAULT
    for size and mipmap levels, and D3DX_FILTER_TRIANGLE | D3DX_FILTER_MIRROR for both
    filters. Microsoft's D3DX 8 is in the trees only as binaries of other processors; this
    is the port's own, and it reads only what can be read without the rest of D3DX.

    The resource is looked up as D3DX looks up a texture resource: as RT_BITMAP first, which
    holds a packed DIB (BITMAPINFOHEADER, colour table or masks, bits: what rc makes of a
    BITMAP statement), then as RT_RCDATA holding a whole .bmp file (BITMAPFILEHEADER and
    DIB; its bfOffBits locates the bits).

    Read: uncompressed DIBs of 1, 4, 8, 16 (X1R5G5B5, or any masks with BI_BITFIELDS), 24 and
    32 (X8R8G8B8, or any masks with BI_BITFIELDS) bits a pixel, bottom-up and top-down, with
    a BITMAPINFOHEADER or a V4/V5 header (teximage.cpp has the details).

    Refused with D3DXERR_INVALIDDATA (d3dx8mesh.h): RLE4 and RLE8 DIBs, BITMAPCOREHEADER
    DIBs, BI_JPEG and BI_PNG, an RT_RCDATA resource that is not a .bmp file (JPEG, PNG, DDS,
    TGA, PPM: D3DX reads those, this library does not), and a resource found as neither.

    The texture:

      - size: Width and Height, or the image's where they are 0 or D3DX_DEFAULT; rounded up
        to a power of two when the device's caps have D3DPTEXTURECAPS_POW2, made square
        (the larger side) under D3DPTEXTURECAPS_SQUAREONLY, and held to MaxTextureWidth and
        MaxTextureHeight.
      - levels: MipLevels, or the full chain down to 1 x 1 where it is 0 or D3DX_DEFAULT;
        1 when the device has no D3DPTEXTURECAPS_MIPMAP.
      - format: Format, which must be one this library can write (A8R8G8B8, X8R8G8B8,
        R8G8B8, R5G6B5, X1R5G5B5, A1R5G5B5, A4R4G4B4, X4R4G4B4; any other, palettized and
        compressed formats among them, answers D3DERR_NOTAVAILABLE where D3DX would convert),
        or for D3DFMT_UNKNOWN A8R8G8B8 with a colour key and X8R8G8B8 without. When the
        device refuses it (CheckDeviceFormat against the display's format, or CreateTexture)
        the next is tried: A8R8G8B8, A1R5G5B5, A4R4G4B4 when alpha is wanted (a format with
        alpha asked for, or a colour key), else X8R8G8B8, R5G6B5, X1R5G5B5.
      - texels: the top level resampled from the image by Filter and each lower level made
        from the one above by MipFilter, as teximage.cpp describes (NONE, POINT, LINEAR as
        D3DX defines them; TRIANGLE, BOX and D3DX_DEFAULT as bilinear for the top level and
        as the 2x2 box for the lower ones; MIRROR_U/V for the edges; DITHER ignored).
        ColorKey, a D3DCOLOR (0 for none), turns the texels equal to it into transparent
        black. They are written through LockRect in the format of the texture; a texture of
        D3DPOOL_DEFAULT is filled as D3DX fills it, through a copy in D3DPOOL_SYSTEMMEM and
        IDirect3DDevice8::UpdateTexture.
      - pSrcInfo, if not NULL: the image's size, depth 1, 1 level, its format (D3DFMT_P8 for
        1, 4 and 8 bits, R8G8B8, X8R8G8B8, R5G6B5, X1R5G5B5, X4R4G4B4, or D3DFMT_UNKNOWN for
        other masks), D3DRTYPE_TEXTURE, and D3DXIFF_DIB for an RT_BITMAP, D3DXIFF_BMP for a
        .bmp file.
      - pPalette, if not NULL and the image is palettized: its 256 entries from the colour
        table, peFlags the alpha (see TexPalette). The texture itself is never palettized.

    The rest of D3DX's texture functions are not here.

--*/

#include <windows.h>
#include <d3dx8.h>
#include "teximage.h"


static UINT
TexNextPow2(
    UINT n
    )
{
    UINT p = 1;

    while (p < n && p < 0x80000000) {
        p <<= 1;
    }
    return p;
}


static DWORD *
TexAlloc(
    UINT Width,
    UINT Height
    )
{
    ULONGLONG cb = (ULONGLONG)Width * Height * sizeof(DWORD);

    if (cb == 0 || cb > 0x40000000) {
        return NULL;
    }
    return (DWORD *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)cb);
}


static VOID
TexFree(
    DWORD *p
    )
{
    if (p != NULL) {
        HeapFree(GetProcessHeap(), 0, p);
    }
}


static HRESULT
TexFill(
    LPDIRECT3DTEXTURE8 pTexture,
    CONST TEXIMAGE_SOURCE *pSource,
    D3DCOLOR ColorKey,
    DWORD Filter,
    DWORD MipFilter
    )

/*++

Routine Description:

    Every level of pTexture (lockable: not D3DPOOL_DEFAULT) from the image.

--*/

{
    D3DSURFACE_DESC Desc;
    D3DLOCKED_RECT Locked;
    DWORD *pImage;
    DWORD *pLevel;
    DWORD *pNext;
    UINT Above[2];
    UINT Count;
    UINT i;
    HRESULT hr;

    pImage = TexAlloc(pSource->Width, pSource->Height);
    if (pImage == NULL) {
        return E_OUTOFMEMORY;
    }
    TexDecode(pSource, ColorKey, pImage);

    hr = pTexture->GetLevelDesc(0, &Desc);
    if (FAILED(hr)) {
        TexFree(pImage);
        return hr;
    }
    pLevel = TexAlloc(Desc.Width, Desc.Height);
    if (pLevel == NULL) {
        TexFree(pImage);
        return E_OUTOFMEMORY;
    }
    TexResample(pImage, pSource->Width, pSource->Height, pLevel, Desc.Width, Desc.Height, Filter);
    TexFree(pImage);

    Count = pTexture->GetLevelCount();
    for (i = 0; i < Count; i++) {
        if (i > 0) {
            Above[0] = Desc.Width;
            Above[1] = Desc.Height;
            hr = pTexture->GetLevelDesc(i, &Desc);
            if (FAILED(hr)) {
                break;
            }
            pNext = TexAlloc(Desc.Width, Desc.Height);
            if (pNext == NULL) {
                hr = E_OUTOFMEMORY;
                break;
            }
            TexHalve(pLevel, Above[0], Above[1], pNext, Desc.Width, Desc.Height, MipFilter);
            TexFree(pLevel);
            pLevel = pNext;
        }
        hr = pTexture->LockRect(i, &Locked, NULL, 0);
        if (FAILED(hr)) {
            break;
        }
        TexPack(pLevel, Desc.Width, Desc.Height, Desc.Format, (BYTE *)Locked.pBits, Locked.Pitch);
        pTexture->UnlockRect(i);
    }
    TexFree(pLevel);
    return hr;
}


HRESULT WINAPI
D3DXCreateTextureFromResourceExW(
    LPDIRECT3DDEVICE8         pDevice,
    HMODULE                   hSrcModule,
    LPCWSTR                   pSrcResource,
    UINT                      Width,
    UINT                      Height,
    UINT                      MipLevels,
    DWORD                     Usage,
    D3DFORMAT                 Format,
    D3DPOOL                   Pool,
    DWORD                     Filter,
    DWORD                     MipFilter,
    D3DCOLOR                  ColorKey,
    D3DXIMAGE_INFO*           pSrcInfo,
    PALETTEENTRY*             pPalette,
    LPDIRECT3DTEXTURE8*       ppTexture
    )

/*++

Routine Description:

    See the module header.

Return Value:

    D3D_OK; D3DERR_INVALIDCALL for a NULL device, resource name or ppTexture;
    D3DXERR_INVALIDDATA for a resource not found or not read; D3DERR_NOTAVAILABLE for a
    format not written here or refused by the device; E_OUTOFMEMORY; or what the device
    answered.

--*/

{
    HRSRC hResource;
    HGLOBAL hGlobal;
    CONST BYTE *pData;
    DWORD cbData;
    D3DXIMAGE_FILEFORMAT FileFormat;
    TEXIMAGE_SOURCE Source;
    D3DCAPS8 Caps;
    LPDIRECT3D8 pD3D = NULL;
    D3DDEVICE_CREATION_PARAMETERS Creation;
    D3DDISPLAYMODE Mode;
    BOOL Check;
    D3DFORMAT Candidates[4];
    UINT cCandidates;
    UINT Levels;
    UINT i, j;
    LPDIRECT3DTEXTURE8 pTexture = NULL;
    LPDIRECT3DTEXTURE8 pStage = NULL;
    HRESULT hr;

    if (ppTexture != NULL) {
        *ppTexture = NULL;
    }
    if (pDevice == NULL || pSrcResource == NULL || ppTexture == NULL) {
        return D3DERR_INVALIDCALL;
    }

    /*
     * The resource: a packed DIB as RT_BITMAP, else a .bmp file as RT_RCDATA.
     */
    FileFormat = D3DXIFF_DIB;
    hResource = FindResourceW(hSrcModule, pSrcResource, (LPCWSTR)RT_BITMAP);
    if (hResource == NULL) {
        FileFormat = D3DXIFF_BMP;
        hResource = FindResourceW(hSrcModule, pSrcResource, (LPCWSTR)RT_RCDATA);
    }
    if (hResource == NULL) {
        return D3DXERR_INVALIDDATA;
    }
    cbData = SizeofResource(hSrcModule, hResource);
    hGlobal = LoadResource(hSrcModule, hResource);
    pData = (hGlobal != NULL) ? (CONST BYTE *)LockResource(hGlobal) : NULL;
    if (pData == NULL || cbData == 0) {
        return D3DXERR_INVALIDDATA;
    }
    if (FileFormat == D3DXIFF_DIB) {
        hr = TexParseDib(pData, cbData, TEX_BITS_PACKED, &Source);
    } else {
        DWORD OffBits;

        if (cbData < sizeof(BITMAPFILEHEADER) || pData[0] != 'B' || pData[1] != 'M') {
            return D3DXERR_INVALIDDATA;
        }
        OffBits = (DWORD)pData[10] | ((DWORD)pData[11] << 8) |
                  ((DWORD)pData[12] << 16) | ((DWORD)pData[13] << 24);
        if (OffBits < sizeof(BITMAPFILEHEADER)) {
            return D3DXERR_INVALIDDATA;
        }
        hr = TexParseDib(pData + sizeof(BITMAPFILEHEADER), cbData - sizeof(BITMAPFILEHEADER),
                         OffBits - sizeof(BITMAPFILEHEADER), &Source);
    }
    if (FAILED(hr)) {
        return hr;
    }

    /*
     * Size and levels, by the device's caps.
     */
    hr = pDevice->GetDeviceCaps(&Caps);
    if (FAILED(hr)) {
        return hr;
    }
    if (Width == 0 || Width == D3DX_DEFAULT) {
        Width = Source.Width;
    }
    if (Height == 0 || Height == D3DX_DEFAULT) {
        Height = Source.Height;
    }
    if (Caps.TextureCaps & D3DPTEXTURECAPS_POW2) {
        Width = TexNextPow2(Width);
        Height = TexNextPow2(Height);
    }
    if (Caps.TextureCaps & D3DPTEXTURECAPS_SQUAREONLY) {
        Width = Height = (Width > Height) ? Width : Height;
    }
    if (Caps.MaxTextureWidth != 0 && Width > Caps.MaxTextureWidth) {
        Width = Caps.MaxTextureWidth;
    }
    if (Caps.MaxTextureHeight != 0 && Height > Caps.MaxTextureHeight) {
        Height = Caps.MaxTextureHeight;
    }
    if (Caps.TextureCaps & D3DPTEXTURECAPS_SQUAREONLY) {
        Width = Height = (Width < Height) ? Width : Height;
    }
    Levels = (MipLevels == D3DX_DEFAULT) ? 0 : MipLevels;
    if ((Caps.TextureCaps & D3DPTEXTURECAPS_MIPMAP) == 0) {
        Levels = 1;
    }

    /*
     * The format, and those to fall back on.
     */
    if (Format == D3DFMT_UNKNOWN) {
        Format = (ColorKey != 0) ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
    } else if (!TexFormatWritable(Format)) {
        return D3DERR_NOTAVAILABLE;
    }
    Candidates[0] = Format;
    if (TexFormatHasAlpha(Format) || ColorKey != 0) {
        Candidates[1] = D3DFMT_A8R8G8B8;
        Candidates[2] = D3DFMT_A1R5G5B5;
        Candidates[3] = D3DFMT_A4R4G4B4;
    } else {
        Candidates[1] = D3DFMT_X8R8G8B8;
        Candidates[2] = D3DFMT_R5G6B5;
        Candidates[3] = D3DFMT_X1R5G5B5;
    }
    cCandidates = 4;

    Check = SUCCEEDED(pDevice->GetDirect3D(&pD3D));
    Check = Check && SUCCEEDED(pDevice->GetCreationParameters(&Creation));
    Check = Check && SUCCEEDED(pDevice->GetDisplayMode(&Mode));

    hr = D3DERR_NOTAVAILABLE;
    for (i = 0; i < cCandidates; i++) {
        for (j = 0; j < i && Candidates[j] != Candidates[i]; j++) {
        }
        if (j < i) {
            continue;                   // tried already
        }
        if (Check && FAILED(pD3D->CheckDeviceFormat(Creation.AdapterOrdinal, Creation.DeviceType,
                                                    Mode.Format, Usage, D3DRTYPE_TEXTURE,
                                                    Candidates[i]))) {
            hr = D3DERR_NOTAVAILABLE;
            continue;
        }
        hr = pDevice->CreateTexture(Width, Height, Levels, Usage, Candidates[i], Pool, &pTexture);
        if (SUCCEEDED(hr)) {
            break;
        }
        pTexture = NULL;
    }
    if (pD3D != NULL) {
        pD3D->Release();
    }
    if (FAILED(hr)) {
        return hr;
    }

    /*
     * The texels: straight into the texture, or for D3DPOOL_DEFAULT into a copy in system
     * memory that UpdateTexture then puts in it.
     */
    if (Pool == D3DPOOL_DEFAULT) {
        D3DSURFACE_DESC Desc;

        hr = pTexture->GetLevelDesc(0, &Desc);
        if (SUCCEEDED(hr)) {
            hr = pDevice->CreateTexture(Desc.Width, Desc.Height, pTexture->GetLevelCount(), 0,
                                        Desc.Format, D3DPOOL_SYSTEMMEM, &pStage);
        }
        if (SUCCEEDED(hr)) {
            hr = TexFill(pStage, &Source, ColorKey, Filter, MipFilter);
        }
        if (SUCCEEDED(hr)) {
            hr = pDevice->UpdateTexture(pStage, pTexture);
        }
        if (pStage != NULL) {
            pStage->Release();
        }
    } else {
        hr = TexFill(pTexture, &Source, ColorKey, Filter, MipFilter);
    }
    if (FAILED(hr)) {
        pTexture->Release();
        return hr;
    }

    if (pSrcInfo != NULL) {
        pSrcInfo->Width = Source.Width;
        pSrcInfo->Height = Source.Height;
        pSrcInfo->Depth = 1;
        pSrcInfo->MipLevels = 1;
        pSrcInfo->Format = Source.Format;
        pSrcInfo->ResourceType = D3DRTYPE_TEXTURE;
        pSrcInfo->ImageFileFormat = FileFormat;
    }
    if (pPalette != NULL && Source.BitCount <= 8) {
        TexPalette(&Source, ColorKey, pPalette);
    }
    *ppTexture = pTexture;
    return D3D_OK;
}
