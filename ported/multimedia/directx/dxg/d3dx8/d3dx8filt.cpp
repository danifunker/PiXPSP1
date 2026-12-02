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
    E_NOTIMPL, no code and the reason as text (D3DXCreateBuffer, ID3DXBuffer: written),
    which a caller takes as a shader that does not assemble (the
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

//
// ID3DXBuffer: a block of bytes handed to the caller
//

class CD3DXBuffer : public ID3DXBuffer
{
public:
    CD3DXBuffer() : m_Ref(1), m_Size(0), m_Data(NULL) {}

    STDMETHOD(QueryInterface)(REFIID iid, LPVOID *ppv)
    {
        static const GUID BufferId = { 0x932e6a7e, 0xc68e, 0x45dd, { 0xa7, 0xbf, 0x53, 0xd1, 0x9c, 0x86, 0xdb, 0x1f } };
        static const GUID UnknownId = { 0x00000000, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

        if (ppv == NULL) {
            return E_POINTER;
        }

        if (memcmp(&iid, &BufferId, sizeof(GUID)) == 0 || memcmp(&iid, &UnknownId, sizeof(GUID)) == 0) {
            *ppv = static_cast<ID3DXBuffer *>(this);
            AddRef();
            return S_OK;
        }

        *ppv = NULL;
        return E_NOINTERFACE;
    }

    STDMETHOD_(ULONG, AddRef)()
    {
        return InterlockedIncrement(&m_Ref);
    }

    STDMETHOD_(ULONG, Release)()
    {
        LONG Ref = InterlockedDecrement(&m_Ref);

        if (Ref == 0) {
            if (m_Data != NULL) {
                HeapFree(GetProcessHeap(), 0, m_Data);
            }

            this->~CD3DXBuffer();
            HeapFree(GetProcessHeap(), 0, this);
        }

        return Ref;
    }

    STDMETHOD_(LPVOID, GetBufferPointer)()
    {
        return m_Data;
    }

    STDMETHOD_(DWORD, GetBufferSize)()
    {
        return m_Size;
    }

    LONG  m_Ref;
    DWORD m_Size;
    BYTE *m_Data;
};

inline void *operator new(size_t, void *Place, int) { return Place; }
inline void operator delete(void *, void *, int) {}

HRESULT WINAPI
D3DXCreateBuffer(
    DWORD NumBytes,
    LPD3DXBUFFER *ppBuffer
    )
{
    void *Memory;
    CD3DXBuffer *Buffer;

    if (ppBuffer == NULL) {
        return D3DERR_INVALIDCALL;
    }

    *ppBuffer = NULL;
    Memory = HeapAlloc(GetProcessHeap(), 0, sizeof(CD3DXBuffer));
    if (Memory == NULL) {
        return E_OUTOFMEMORY;
    }

    Buffer = new (Memory, 0) CD3DXBuffer;
    Buffer->m_Data = (BYTE *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, NumBytes != 0 ? NumBytes : 1);
    if (Buffer->m_Data == NULL) {
        Buffer->Release();
        return E_OUTOFMEMORY;
    }

    Buffer->m_Size = NumBytes;
    *ppBuffer = Buffer;
    return S_OK;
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

    //
    // As D3DX does for a shader that does not assemble: no code, and the reason as text. (A caller
    // that looks at the text alone, as Irrlicht does, took no text for success and read the code
    // that is not there.)
    //

    if (ppCompilationErrors != NULL) {
        static const char Reason[] = "(1) : error : this D3DX 8 has no shader assembler\n";

        *ppCompilationErrors = NULL;
        if (SUCCEEDED(D3DXCreateBuffer(sizeof(Reason), ppCompilationErrors))) {
            memcpy((*ppCompilationErrors)->GetBufferPointer(), Reason, sizeof(Reason));
        }
    }

    return E_NOTIMPL;
}
