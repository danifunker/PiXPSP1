/*++

Module Name:

    d3dx8filt.cpp

Abstract:

    D3DXFilterTexture and D3DXAssembleShader of the port's D3DX 8 (the trees have D3DX 8 as
    binaries of x86 only). The port's own.

    D3DXFilterTexture makes the levels of a texture below SrcLevel, each from the one above
    it with the filter of teximage.cpp (TexHalve), for a 2D texture of one of the formats
    TexFormatWritable names. A cube or volume texture, a compressed or palettized format:
    D3DERR_INVALIDCALL.

    D3DXAssembleShader: the assembler of vertex and pixel shaders is not written; it returns
    E_NOTIMPL with no buffers, which a caller takes as a shader that does not assemble (the
    devices of the port, the reference rasterizer and the software ones, are given no
    assembled shaders by anything yet). GAPS.md of PiXPSP1.

--*/

#include <windows.h>
#include <d3dx8.h>
#include "teximage.h"

HRESULT WINAPI
D3DXFilterTexture(
    LPDIRECT3DBASETEXTURE8 pBaseTexture,
    CONST PALETTEENTRY *pPalette,
    UINT SrcLevel,
    DWORD Filter
    )
{
    LPDIRECT3DTEXTURE8 pTexture;
    D3DSURFACE_DESC Desc;
    D3DLOCKED_RECT Lock;
    DWORD *pAbove = NULL;
    DWORD *pBelow = NULL;
    UINT Levels, Level, AboveWidth, AboveHeight;
    HRESULT hr;

    UNREFERENCED_PARAMETER(pPalette);

    if (pBaseTexture == NULL || pBaseTexture->GetType() != D3DRTYPE_TEXTURE) {
        return D3DERR_INVALIDCALL;
    }

    pTexture = (LPDIRECT3DTEXTURE8)pBaseTexture;
    Levels = pTexture->GetLevelCount();
    if (SrcLevel == D3DX_DEFAULT) {
        SrcLevel = 0;
    }

    if (SrcLevel >= Levels) {
        return D3DERR_INVALIDCALL;
    }

    hr = pTexture->GetLevelDesc(SrcLevel, &Desc);
    if (FAILED(hr)) {
        return hr;
    }

    if (!TexFormatWritable(Desc.Format)) {
        return D3DERR_INVALIDCALL;
    }

    if (SrcLevel + 1 == Levels) {
        return D3D_OK;
    }

    if (Filter == D3DX_DEFAULT) {
        Filter = D3DX_FILTER_BOX;
    }

    AboveWidth = Desc.Width;
    AboveHeight = Desc.Height;
    pAbove = (DWORD *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)AboveWidth * AboveHeight * sizeof(DWORD));
    if (pAbove == NULL) {
        return E_OUTOFMEMORY;
    }

    hr = pTexture->LockRect(SrcLevel, &Lock, NULL, D3DLOCK_READONLY);
    if (FAILED(hr)) {
        HeapFree(GetProcessHeap(), 0, pAbove);
        return hr;
    }

    TexUnpack((CONST BYTE *)Lock.pBits, Lock.Pitch, AboveWidth, AboveHeight, Desc.Format, pAbove);
    pTexture->UnlockRect(SrcLevel);

    for (Level = SrcLevel + 1; Level < Levels; Level++) {
        hr = pTexture->GetLevelDesc(Level, &Desc);
        if (FAILED(hr)) {
            break;
        }

        pBelow = (DWORD *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)Desc.Width * Desc.Height * sizeof(DWORD));
        if (pBelow == NULL) {
            hr = E_OUTOFMEMORY;
            break;
        }

        TexHalve(pAbove, AboveWidth, AboveHeight, pBelow, Desc.Width, Desc.Height, Filter);
        hr = pTexture->LockRect(Level, &Lock, NULL, 0);
        if (FAILED(hr)) {
            break;
        }

        TexPack(pBelow, Desc.Width, Desc.Height, Desc.Format, (BYTE *)Lock.pBits, Lock.Pitch);
        pTexture->UnlockRect(Level);
        HeapFree(GetProcessHeap(), 0, pAbove);
        pAbove = pBelow;
        pBelow = NULL;
        AboveWidth = Desc.Width;
        AboveHeight = Desc.Height;
    }

    if (pAbove != NULL) {
        HeapFree(GetProcessHeap(), 0, pAbove);
    }

    if (pBelow != NULL) {
        HeapFree(GetProcessHeap(), 0, pBelow);
    }

    return hr;
}

HRESULT WINAPI
D3DXAssembleShader(
    LPCVOID pSrcData,
    UINT SrcDataLen,
    DWORD Flags,
    LPD3DXBUFFER *ppConstants,
    LPD3DXBUFFER *ppCompiledShader,
    LPD3DXBUFFER *ppCompilationErrors
    )
{
    UNREFERENCED_PARAMETER(pSrcData);
    UNREFERENCED_PARAMETER(SrcDataLen);
    UNREFERENCED_PARAMETER(Flags);

    if (ppConstants != NULL) {
        *ppConstants = NULL;
    }

    if (ppCompiledShader != NULL) {
        *ppCompiledShader = NULL;
    }

    if (ppCompilationErrors != NULL) {
        *ppCompilationErrors = NULL;
    }

    return E_NOTIMPL;
}
