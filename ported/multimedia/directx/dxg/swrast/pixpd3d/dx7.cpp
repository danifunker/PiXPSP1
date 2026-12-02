// pixpd3d8.dll: the device for Direct3D 7 and before. d3dim700.dll (and d3dim.dll) take every device
// from a "HAL provider" (dx7\inc\halprov.h): an object that gives capabilities and the driver's tables of
// callbacks. Their software rasterizers are such providers inside the DLL, the reference device one in
// d3dref.dll; this is the port's, which d3dim700.dll loads for the HAL device where the display driver
// has no Direct3D (rast\d3dif\swprov.cpp, the port's change).
//
// It is driven as a device of the DirectX 6 kind, as the software rasterizers are: the command stream
// of DrawPrimitives2 with the draw commands of that time (a start vertex and a count, 16 bit indices in
// the stream, clipped fans with their vertices in the stream), and callbacks for what Direct3D 8 puts
// into the stream: the target, the clear, the scene, the textures. The surfaces are DirectDraw's, in
// system memory (DirectDraw has no driver here either): the device keeps a record of each it is shown
// and brings its memory to the OpenGL texture when DirectDraw's stamp of the contents has changed.
#include "pch.h"
#include "pixpd3d.h"

// (IID_IDirect3DHALDevice of d3d.h, which does not go with the headers of Direct3D 8)
static const GUID HalDeviceGuid = { 0x84E63dE0, 0x46AA, 0x11CF, { 0x81, 0x6F, 0x00, 0x00, 0xC0, 0x20, 0x15, 0x6E } };

typedef HRESULT (*PFN_RASTSERVICE7)(ULONG_PTR, DWORD, DWORD, LPVOID);

struct HALPROVIDER_INTERFACEDATA7 {     // D3DHALPROVIDER_INTERFACEDATA of dx7\inc\halprov.h
    DWORD                       dwSize;
    LPD3DHAL_GLOBALDRIVERDATA   pGlobalData;
    LPD3DHAL_D3DEXTENDEDCAPS    pExtCaps;
    LPD3DHAL_CALLBACKS          pCallbacks;
    LPD3DHAL_CALLBACKS2         pCallbacks2;
    LPD3DHAL_CALLBACKS3         pCallbacks3;
    PFN_RASTSERVICE7            pfnRastService;
    LPDDHAL_GETDRIVERSTATE      pfnGetDriverState;
};

struct IHalProvider7 : public IUnknown {    // IHalProvider of the same header
    virtual HRESULT STDMETHODCALLTYPE GetCaps(LPDDRAWI_DIRECTDRAW_GBL Dd, LPD3DDEVICEDESC7 Hw,
                                              LPD3DDEVICEDESC7 Hel, DWORD Version) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInterface(LPDDRAWI_DIRECTDRAW_GBL Dd,
                                                   HALPROVIDER_INTERFACEDATA7 *Data, DWORD Version) = 0;
};

static LPDDRAWI_DDRAWSURFACE_LCL LclOf(LPDIRECTDRAWSURFACE Surface)
{
    return Surface != NULL ? ((LPDDRAWI_DDRAWSURFACE_INT)Surface)->lpLcl : NULL;
}

//
// The callbacks
//
static DWORD APIENTRY Dx7ContextCreate(LPD3DHAL_CONTEXTCREATEDATA Data)
{
    LPDDRAWI_DDRAWSURFACE_LCL Color = LclOf(Data->lpDDS), Depth = LclOf(Data->lpDDSZ);

    if (Color == NULL || !GlStart()) {
        Data->ddrval = D3DERR_NOTAVAILABLE;
        return DDHAL_DRIVER_HANDLED;
    }
    SURF *Rt = SurfAdopt(Color), *Zb = Depth != NULL ? SurfAdopt(Depth) : NULL;
    CTX *Ctx = Rt != NULL && Rt->Kind == SK_COLOR ? CtxNew(Color->lpSurfMore->lpDD_lcl, Rt, Zb) : NULL;
    if (Ctx == NULL) {
        Trace("pixpd3d8: Direct3D 7: a target the device cannot draw to (flags %lx, %lu bits)\n",
              Color->lpGbl->ddpfSurface.dwFlags, Color->lpGbl->ddpfSurface.dwRGBBitCount);
        Data->ddrval = DDERR_INVALIDPIXELFORMAT;
        return DDHAL_DRIVER_HANDLED;
    }
    Ctx->Legacy = TRUE;
    DirectDrawRegister(TRUE);
    Rt->Refs++;
    if (Zb != NULL) {
        Zb->Refs++;
    }
    Data->dwhContext = (ULONG_PTR)Ctx;
    Data->ddrval = D3D_OK;
    return DDHAL_DRIVER_HANDLED;
}

static void Drop(SURF *Surf)
{
    if (Surf != NULL && !Surf->Owned && Surf->Refs > 0 && --Surf->Refs == 0) {
        SurfDisown(Surf);
    }
}

static DWORD APIENTRY Dx7ContextDestroy(LPD3DHAL_CONTEXTDESTROYDATA Data)
{
    CTX *Ctx = CtxFromHandle(Data->dwhContext);
    if (Ctx != NULL && GlStart()) {
        SURF *Rt = Ctx->Rt, *Zb = Ctx->Zb;
        FrameToMemory(Ctx);
        Ctx->Rt = Ctx->Zb = NULL;
        Drop(Rt);
        Drop(Zb);
    }
    return PixpContextDestroy(Data);
}

static DWORD APIENTRY Dx7SetRenderTarget(LPD3DHAL_SETRENDERTARGETDATA Data)
{
    CTX *Ctx = CtxFromHandle(Data->dwhContext);
    LPDDRAWI_DDRAWSURFACE_LCL Color = LclOf(Data->lpDDS), Depth = LclOf(Data->lpDDSZ);

    if (Ctx == NULL || Color == NULL || !GlStart()) {
        Data->ddrval = D3DHAL_CONTEXT_BAD;
        return DDHAL_DRIVER_HANDLED;
    }
    FrameToMemory(Ctx);
    SURF *Rt = SurfAdopt(Color), *Zb = Depth != NULL ? SurfAdopt(Depth) : NULL;
    if (Rt == NULL || Rt->Kind != SK_COLOR) {
        Data->ddrval = DDERR_INVALIDPIXELFORMAT;
        return DDHAL_DRIVER_HANDLED;
    }
    Rt->Refs++;
    if (Zb != NULL) {
        Zb->Refs++;
    }
    SURF *OldRt = Ctx->Rt, *OldZb = Ctx->Zb;
    Ctx->Rt = Rt;
    Ctx->Zb = Zb != NULL && Zb->Kind == SK_DEPTH ? Zb : NULL;
    Drop(OldRt);
    Drop(OldZb);
    StateInvalidate();
    Data->ddrval = D3D_OK;
    return DDHAL_DRIVER_HANDLED;
}

static DWORD APIENTRY Dx7SceneCapture(LPD3DHAL_SCENECAPTUREDATA Data)
{
    CTX *Ctx = CtxFromHandle(Data->dwhContext);
    Data->ddrval = D3D_OK;
    if (Ctx != NULL && GlStart()) {
        Ctx->InScene = Data->dwFlag == D3DHAL_SCENE_CAPTURE_START;
        if (!Ctx->InScene) {
            FrameToMemory(Ctx);     // DirectDraw flips or blits from the memory of the surface next
        }
    }
    return DDHAL_DRIVER_HANDLED;
}

static DWORD APIENTRY Dx7Clear2(LPD3DHAL_CLEAR2DATA Data)
{
    CTX *Ctx = CtxFromHandle(Data->dwhContext);
    if (Ctx == NULL || !GlStart()) {
        Data->ddrval = D3DHAL_CONTEXT_BAD;
        return DDHAL_DRIVER_HANDLED;
    }
    CtxClear(Ctx, Data->dwFlags, Data->dwFillColor, Data->dvFillDepth, Data->dwFillStencil,
             (const RECT *)Data->lpRects, Data->dwNumRects);
    if (!Ctx->InScene) {
        FrameToMemory(Ctx);
    }
    Data->ddrval = D3D_OK;
    return DDHAL_DRIVER_HANDLED;
}

// A texture: the surface of the texture interface and the levels attached to it. The handle is the
// one DirectDraw gave the surface, which the texture stage states then name.
static DWORD APIENTRY Dx7TextureCreate(LPD3DHAL_TEXTURECREATEDATA Data)
{
    LPDDRAWI_DDRAWSURFACE_LCL Lcl = LclOf(Data->lpDDS);
    SURF *Surf = Lcl != NULL ? SurfAdopt(Lcl) : NULL;

    if (Surf == NULL || Surf->Handle == 0 || Surf->Kind != SK_COLOR) {
        if (Lcl != NULL) {
            Trace("pixpd3d8: Direct3D 7: a texture the device cannot take (flags %lx, fourcc %lx, %lu bits, handle %lu)\n",
                  Lcl->lpGbl->ddpfSurface.dwFlags, Lcl->lpGbl->ddpfSurface.dwFourCC,
                  Lcl->lpGbl->ddpfSurface.dwRGBBitCount, Lcl->lpSurfMore->dwSurfaceHandle);
        }
        Data->ddrval = DDERR_INVALIDPIXELFORMAT;
        return DDHAL_DRIVER_HANDLED;
    }
    Surf->IsTexture = TRUE;
    Surf->Refs++;
    Data->dwHandle = Surf->Handle;
    Data->ddrval = D3D_OK;
    return DDHAL_DRIVER_HANDLED;
}

static DWORD APIENTRY Dx7TextureDestroy(LPD3DHAL_TEXTUREDESTROYDATA Data)
{
    CTX *Ctx = CtxFromHandle(Data->dwhContext);
    Data->ddrval = D3D_OK;
    if (Ctx != NULL && GlStart()) {
        Drop(SurfFromHandle(Ctx->Dd, Data->dwHandle));
    }
    return DDHAL_DRIVER_HANDLED;
}

static DWORD APIENTRY Dx7TextureGetSurf(LPD3DHAL_TEXTUREGETSURFDATA Data)
{
    Data->ddrval = DDERR_UNSUPPORTED;
    return DDHAL_DRIVER_HANDLED;
}

//
// What the device says it is
//
static D3DHAL_CALLBACKS         g_Callbacks;
static D3DHAL_CALLBACKS2        g_Callbacks2;
static D3DHAL_CALLBACKS3        g_Callbacks3;
static D3DHAL_GLOBALDRIVERDATA  g_Global;
static D3DHAL_D3DEXTENDEDCAPS   g_Ext;
static D3DDEVICEDESC7           g_Desc;
static DDSURFACEDESC            g_Textures[12];
static DDPIXELFORMAT            g_ZFormats[2];
static BOOL                     g_Filled;

static void AddTexture(DWORD *Count, DWORD Flags, DWORD Bits, DWORD R, DWORD G, DWORD B, DWORD A, DWORD FourCC)
{
    DDSURFACEDESC *Desc = &g_Textures[(*Count)++];
    ZeroMemory(Desc, sizeof(*Desc));
    Desc->dwSize = sizeof(*Desc);
    Desc->dwFlags = DDSD_CAPS | DDSD_PIXELFORMAT;
    Desc->ddsCaps.dwCaps = DDSCAPS_TEXTURE;
    Desc->ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
    Desc->ddpfPixelFormat.dwFlags = Flags;
    Desc->ddpfPixelFormat.dwFourCC = FourCC;
    Desc->ddpfPixelFormat.dwRGBBitCount = Bits;
    Desc->ddpfPixelFormat.dwRBitMask = R;
    Desc->ddpfPixelFormat.dwGBitMask = G;
    Desc->ddpfPixelFormat.dwBBitMask = B;
    Desc->ddpfPixelFormat.dwRGBAlphaBitMask = A;
}

static void Fill(void)
{
    D3DPRIMCAPS Prim;
    DWORD Count = 0;

    if (g_Filled) {
        return;
    }
    ZeroMemory(&Prim, sizeof(Prim));
    Prim.dwSize = sizeof(Prim);
    Prim.dwMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW;
    Prim.dwRasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_SUBPIXEL |
                        D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE | D3DPRASTERCAPS_MIPMAPLODBIAS |
                        D3DPRASTERCAPS_ZBIAS | D3DPRASTERCAPS_ZFOG;
    Prim.dwZCmpCaps = Prim.dwAlphaCmpCaps =
        D3DPCMPCAPS_NEVER | D3DPCMPCAPS_LESS | D3DPCMPCAPS_EQUAL | D3DPCMPCAPS_LESSEQUAL |
        D3DPCMPCAPS_GREATER | D3DPCMPCAPS_NOTEQUAL | D3DPCMPCAPS_GREATEREQUAL | D3DPCMPCAPS_ALWAYS;
    Prim.dwSrcBlendCaps =
        D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE | D3DPBLENDCAPS_SRCCOLOR | D3DPBLENDCAPS_INVSRCCOLOR |
        D3DPBLENDCAPS_SRCALPHA | D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_DESTALPHA |
        D3DPBLENDCAPS_INVDESTALPHA | D3DPBLENDCAPS_DESTCOLOR | D3DPBLENDCAPS_INVDESTCOLOR |
        D3DPBLENDCAPS_SRCALPHASAT | D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA;
    Prim.dwDestBlendCaps = Prim.dwSrcBlendCaps & ~(D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA);
    Prim.dwShadeCaps =
        D3DPSHADECAPS_COLORFLATRGB | D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARFLATRGB |
        D3DPSHADECAPS_SPECULARGOURAUDRGB | D3DPSHADECAPS_ALPHAFLATBLEND | D3DPSHADECAPS_ALPHAGOURAUDBLEND |
        D3DPSHADECAPS_FOGFLAT | D3DPSHADECAPS_FOGGOURAUD;
    Prim.dwTextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_PROJECTED |
                         D3DPTEXTURECAPS_TRANSPARENCY;
    Prim.dwTextureFilterCaps =
        D3DPTFILTERCAPS_NEAREST | D3DPTFILTERCAPS_LINEAR | D3DPTFILTERCAPS_MIPNEAREST | D3DPTFILTERCAPS_MIPLINEAR |
        D3DPTFILTERCAPS_LINEARMIPNEAREST | D3DPTFILTERCAPS_LINEARMIPLINEAR |
        D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MIPFPOINT |
        D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR;
    Prim.dwTextureBlendCaps =
        D3DPTBLENDCAPS_DECAL | D3DPTBLENDCAPS_MODULATE | D3DPTBLENDCAPS_DECALALPHA |
        D3DPTBLENDCAPS_MODULATEALPHA | D3DPTBLENDCAPS_COPY | D3DPTBLENDCAPS_ADD;
    Prim.dwTextureAddressCaps =
        D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR | D3DPTADDRESSCAPS_CLAMP |
        D3DPTADDRESSCAPS_BORDER | D3DPTADDRESSCAPS_INDEPENDENTUV;

    ZeroMemory(&g_Desc, sizeof(g_Desc));
    g_Desc.dwDevCaps =
        D3DDEVCAPS_FLOATTLVERTEX | D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY |
        D3DDEVCAPS_TEXTURESYSTEMMEMORY | D3DDEVCAPS_DRAWPRIMTLVERTEX | D3DDEVCAPS_DRAWPRIMITIVES2 |
        D3DDEVCAPS_HWRASTERIZATION;
    g_Desc.dpcLineCaps = Prim;
    g_Desc.dpcTriCaps = Prim;
    g_Desc.dwDeviceRenderBitDepth = DDBD_16 | DDBD_32;
    g_Desc.dwDeviceZBufferBitDepth = DDBD_16 | DDBD_32;
    g_Desc.dwMinTextureWidth = g_Desc.dwMinTextureHeight = 1;
    g_Desc.dwMaxTextureWidth = g_Desc.dwMaxTextureHeight = 2048;
    g_Desc.dwMaxTextureRepeat = 32768;
    g_Desc.dwMaxAnisotropy = 1;
    g_Desc.dvGuardBandLeft = g_Desc.dvGuardBandTop = -4096.0f;
    g_Desc.dvGuardBandRight = g_Desc.dvGuardBandBottom = 4095.0f;
    g_Desc.dwStencilCaps =
        D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE | D3DSTENCILCAPS_INCRSAT |
        D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT | D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR;
    g_Desc.dwFVFCaps = 8;
    g_Desc.dwTextureOpCaps =
        D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2 | D3DTEXOPCAPS_MODULATE |
        D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X | D3DTEXOPCAPS_ADD | D3DTEXOPCAPS_ADDSIGNED |
        D3DTEXOPCAPS_ADDSIGNED2X | D3DTEXOPCAPS_SUBTRACT | D3DTEXOPCAPS_ADDSMOOTH |
        D3DTEXOPCAPS_BLENDDIFFUSEALPHA | D3DTEXOPCAPS_BLENDTEXTUREALPHA | D3DTEXOPCAPS_BLENDFACTORALPHA |
        D3DTEXOPCAPS_BLENDTEXTUREALPHAPM | D3DTEXOPCAPS_BLENDCURRENTALPHA |
        D3DTEXOPCAPS_MODULATEALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATECOLOR_ADDALPHA |
        D3DTEXOPCAPS_MODULATEINVALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATEINVCOLOR_ADDALPHA | D3DTEXOPCAPS_DOTPRODUCT3;
    g_Desc.wMaxTextureBlendStages = MAX_STAGES;
    g_Desc.wMaxSimultaneousTextures = MAX_STAGES;
    g_Desc.dvMaxVertexW = 1.0e10f;
    g_Desc.deviceGUID = HalDeviceGuid;

    AddTexture(&Count, DDPF_RGB | DDPF_ALPHAPIXELS, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000, 0);
    AddTexture(&Count, DDPF_RGB, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0, 0);
    AddTexture(&Count, DDPF_RGB, 16, 0xF800, 0x07E0, 0x001F, 0, 0);
    AddTexture(&Count, DDPF_RGB | DDPF_ALPHAPIXELS, 16, 0x7C00, 0x03E0, 0x001F, 0x8000, 0);
    AddTexture(&Count, DDPF_RGB, 16, 0x7C00, 0x03E0, 0x001F, 0, 0);
    AddTexture(&Count, DDPF_RGB | DDPF_ALPHAPIXELS, 16, 0x0F00, 0x00F0, 0x000F, 0xF000, 0);
    AddTexture(&Count, DDPF_FOURCC, 0, 0, 0, 0, 0, MAKEFOURCC('D', 'X', 'T', '1'));
    AddTexture(&Count, DDPF_FOURCC, 0, 0, 0, 0, 0, MAKEFOURCC('D', 'X', 'T', '3'));
    AddTexture(&Count, DDPF_FOURCC, 0, 0, 0, 0, 0, MAKEFOURCC('D', 'X', 'T', '5'));

    ZeroMemory(g_ZFormats, sizeof(g_ZFormats));
    g_ZFormats[0].dwSize = sizeof(DDPIXELFORMAT);
    g_ZFormats[0].dwFlags = DDPF_ZBUFFER;
    g_ZFormats[0].dwZBufferBitDepth = 16;
    g_ZFormats[0].dwZBitMask = 0xFFFF;
    g_ZFormats[1].dwSize = sizeof(DDPIXELFORMAT);
    g_ZFormats[1].dwFlags = DDPF_ZBUFFER | DDPF_STENCILBUFFER;
    g_ZFormats[1].dwZBufferBitDepth = 32;
    g_ZFormats[1].dwStencilBitDepth = 8;
    g_ZFormats[1].dwZBitMask = 0x00FFFFFF;
    g_ZFormats[1].dwStencilBitMask = 0xFF000000;

    ZeroMemory(&g_Global, sizeof(g_Global));
    g_Global.dwSize = sizeof(g_Global);
    g_Global.hwCaps.dwSize = sizeof(g_Global.hwCaps);
    g_Global.hwCaps.dwFlags =
        D3DDD_COLORMODEL | D3DDD_DEVCAPS | D3DDD_TRANSFORMCAPS | D3DDD_LIGHTINGCAPS | D3DDD_BCLIPPING |
        D3DDD_LINECAPS | D3DDD_TRICAPS | D3DDD_DEVICERENDERBITDEPTH | D3DDD_DEVICEZBUFFERBITDEPTH |
        D3DDD_MAXBUFFERSIZE | D3DDD_MAXVERTEXCOUNT;
    g_Global.hwCaps.dcmColorModel = D3DCOLOR_RGB;
    g_Global.hwCaps.dwDevCaps = g_Desc.dwDevCaps;
    g_Global.hwCaps.dtcTransformCaps.dwSize = sizeof(D3DTRANSFORMCAPS);
    g_Global.hwCaps.dlcLightingCaps.dwSize = sizeof(D3DLIGHTINGCAPS);
    g_Global.hwCaps.dpcLineCaps = Prim;
    g_Global.hwCaps.dpcTriCaps = Prim;
    g_Global.hwCaps.dwDeviceRenderBitDepth = g_Desc.dwDeviceRenderBitDepth;
    g_Global.hwCaps.dwDeviceZBufferBitDepth = g_Desc.dwDeviceZBufferBitDepth;
    g_Global.hwCaps.dwMaxVertexCount = 0xFFFF;
    g_Global.dwNumVertices = 2000;
    g_Global.dwNumClipVertices = 48;
    g_Global.dwNumTextureFormats = Count;
    g_Global.lpTextureFormats = g_Textures;

    ZeroMemory(&g_Ext, sizeof(g_Ext));
    g_Ext.dwSize = sizeof(g_Ext);
    g_Ext.dwMinTextureWidth = g_Ext.dwMinTextureHeight = 1;
    g_Ext.dwMaxTextureWidth = g_Ext.dwMaxTextureHeight = 2048;
    g_Ext.dwMaxTextureRepeat = g_Desc.dwMaxTextureRepeat;
    g_Ext.dwMaxAnisotropy = 1;
    g_Ext.dvGuardBandLeft = g_Desc.dvGuardBandLeft;
    g_Ext.dvGuardBandTop = g_Desc.dvGuardBandTop;
    g_Ext.dvGuardBandRight = g_Desc.dvGuardBandRight;
    g_Ext.dvGuardBandBottom = g_Desc.dvGuardBandBottom;
    g_Ext.dwStencilCaps = g_Desc.dwStencilCaps;
    g_Ext.dwFVFCaps = g_Desc.dwFVFCaps;
    g_Ext.dwTextureOpCaps = g_Desc.dwTextureOpCaps;
    g_Ext.wMaxTextureBlendStages = MAX_STAGES;
    g_Ext.wMaxSimultaneousTextures = MAX_STAGES;
    g_Ext.dvMaxVertexW = g_Desc.dvMaxVertexW;

    ZeroMemory(&g_Callbacks, sizeof(g_Callbacks));
    g_Callbacks.dwSize = sizeof(g_Callbacks);
    g_Callbacks.ContextCreate = Dx7ContextCreate;
    g_Callbacks.ContextDestroy = Dx7ContextDestroy;
    g_Callbacks.SceneCapture = Dx7SceneCapture;
    g_Callbacks.TextureCreate = Dx7TextureCreate;
    g_Callbacks.TextureDestroy = Dx7TextureDestroy;
    g_Callbacks.TextureGetSurf = Dx7TextureGetSurf;
    ZeroMemory(&g_Callbacks2, sizeof(g_Callbacks2));
    g_Callbacks2.dwSize = sizeof(g_Callbacks2);
    g_Callbacks2.dwFlags = D3DHAL2_CB32_SETRENDERTARGET;
    g_Callbacks2.SetRenderTarget = Dx7SetRenderTarget;
    ZeroMemory(&g_Callbacks3, sizeof(g_Callbacks3));
    g_Callbacks3.dwSize = sizeof(g_Callbacks3);
    g_Callbacks3.dwFlags = D3DHAL3_CB32_CLEAR2 | D3DHAL3_CB32_VALIDATETEXTURESTAGESTATE | D3DHAL3_CB32_DRAWPRIMITIVES2;
    g_Callbacks3.Clear2 = Dx7Clear2;
    g_Callbacks3.ValidateTextureStageState = PixpValidateTextureStageState;
    g_Callbacks3.DrawPrimitives2 = PixpDrawPrimitives2;
    g_Filled = TRUE;
}

class PROVIDER7 : public IHalProvider7 {
public:
    STDMETHOD(QueryInterface)(REFIID Iid, void **Object)
    {
        *Object = this;
        return S_OK;
    }
    STDMETHOD_(ULONG, AddRef)(void) { return 1; }
    STDMETHOD_(ULONG, Release)(void) { return 1; }
    virtual HRESULT STDMETHODCALLTYPE GetCaps(LPDDRAWI_DIRECTDRAW_GBL Dd, LPD3DDEVICEDESC7 Hw, LPD3DDEVICEDESC7 Hel, DWORD Version)
    {
        // (the same to both: the list of devices shows the first for the HAL, the device itself, being
        // no driver of DirectDraw's, takes the second)
        Fill();
        *Hw = g_Desc;
        *Hel = g_Desc;
        return S_OK;
    }
    virtual HRESULT STDMETHODCALLTYPE GetInterface(LPDDRAWI_DIRECTDRAW_GBL Dd, HALPROVIDER_INTERFACEDATA7 *Data, DWORD Version)
    {
        Fill();
        Data->pGlobalData = &g_Global;
        Data->pExtCaps = &g_Ext;
        Data->pCallbacks = &g_Callbacks;
        Data->pCallbacks2 = &g_Callbacks2;
        Data->pCallbacks3 = &g_Callbacks3;
        Data->pfnRastService = NULL;
        Data->pfnGetDriverState = NULL;
        return S_OK;
    }
};

static PROVIDER7 g_Provider7;

// The provider of d3dim.dll (Direct3D 6 and before, dx6\inc\halprov.h): the same but for the device
// description, which is the one of that time, and two entries at the end of the interface data that
// are empty in both.
struct IHalProvider6 : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetCaps(LPDDRAWI_DIRECTDRAW_GBL Dd, LPD3DDEVICEDESC Hw,
                                              LPD3DDEVICEDESC Hel, DWORD Version) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInterface(LPDDRAWI_DIRECTDRAW_GBL Dd,
                                                   HALPROVIDER_INTERFACEDATA7 *Data, DWORD Version) = 0;
};

class PROVIDER6 : public IHalProvider6 {
public:
    STDMETHOD(QueryInterface)(REFIID Iid, void **Object)
    {
        *Object = this;
        return S_OK;
    }
    STDMETHOD_(ULONG, AddRef)(void) { return 1; }
    STDMETHOD_(ULONG, Release)(void) { return 1; }
    virtual HRESULT STDMETHODCALLTYPE GetCaps(LPDDRAWI_DIRECTDRAW_GBL Dd, LPD3DDEVICEDESC Hw, LPD3DDEVICEDESC Hel, DWORD Version)
    {
        D3DDEVICEDESC Desc;

        Fill();
        ZeroMemory(&Desc, sizeof(Desc));
        CopyMemory(&Desc, &g_Global.hwCaps, sizeof(g_Global.hwCaps));     // (the description begins with that one)
        Desc.dwSize = sizeof(Desc);
        Desc.dwMinTextureWidth = Desc.dwMinTextureHeight = 1;
        Desc.dwMaxTextureWidth = Desc.dwMaxTextureHeight = 2048;
        Desc.dwMaxTextureRepeat = g_Desc.dwMaxTextureRepeat;
        Desc.dwMaxAnisotropy = 1;
        Desc.dvGuardBandLeft = g_Desc.dvGuardBandLeft;
        Desc.dvGuardBandTop = g_Desc.dvGuardBandTop;
        Desc.dvGuardBandRight = g_Desc.dvGuardBandRight;
        Desc.dvGuardBandBottom = g_Desc.dvGuardBandBottom;
        Desc.dwStencilCaps = g_Desc.dwStencilCaps;
        Desc.dwFVFCaps = g_Desc.dwFVFCaps;
        Desc.dwTextureOpCaps = g_Desc.dwTextureOpCaps;
        Desc.wMaxTextureBlendStages = MAX_STAGES;
        Desc.wMaxSimultaneousTextures = MAX_STAGES;
        *Hw = Desc;
        *Hel = Desc;
        return S_OK;
    }
    virtual HRESULT STDMETHODCALLTYPE GetInterface(LPDDRAWI_DIRECTDRAW_GBL Dd, HALPROVIDER_INTERFACEDATA7 *Data, DWORD Version)
    {
        return g_Provider7.GetInterface(Dd, Data, Version);
    }
};

static PROVIDER6 g_Provider6;

extern "C" HRESULT APIENTRY PixpGetHalProvider6(void **Provider)
{
    *Provider = static_cast<IHalProvider6 *>(&g_Provider6);
    return S_OK;
}

extern "C" HRESULT APIENTRY PixpGetHalProvider7(void **Provider)
{
    *Provider = static_cast<IHalProvider7 *>(&g_Provider7);
    return S_OK;
}

extern "C" DWORD APIENTRY PixpGetTextureFormats7(LPDDSURFACEDESC *Formats)
{
    Fill();
    *Formats = g_Textures;
    return g_Global.dwNumTextureFormats;
}

extern "C" DWORD APIENTRY PixpGetZBufferFormats7(DDPIXELFORMAT **Formats)
{
    Fill();
    *Formats = g_ZFormats;
    return 2;
}
