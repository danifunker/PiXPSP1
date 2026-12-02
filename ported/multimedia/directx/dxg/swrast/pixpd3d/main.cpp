// pixpd3d8.dll: the Direct3D 8 device of the port. A software device in the sense of XP's Direct3D 8
// run-time (D3D8GetSWInfo: capabilities, texture formats, callbacks; d3d8\fw\swddi.c), whose callbacks
// draw with OpenGL. d3d8.dll gives it to a program that asks for the HAL device where the display
// driver has no Direct3D (fw\enum.cpp, the port's change). The run-time transforms and lights the
// vertices (the device reports no hardware transformation), so what comes here is transformed, lit
// vertices, render states and texture stage states.  (D3D-GPU-OPTIONS.md, option A.)
#include "pch.h"
#include "pixpd3d.h"
#include <stdio.h>
#include <stdarg.h>

#define PIXP_GL_DEFINE(r, n, a) PFN_##n p_##n;
PIXP_GL_FUNCTIONS(PIXP_GL_DEFINE)
PFN_glProvokingVertex p_glProvokingVertex;

static HINSTANCE g_Instance;
static HWND      g_Window;
static HDC       g_Dc;
static HGLRC     g_Rc;
static BOOL      g_GlFailed;
static int       g_Format;
static PIXELFORMATDESCRIPTOR g_Pfd;
static HWND      g_NoWindow;        // the window that last refused the pixel format or the context
typedef BOOL (APIENTRY *PFN_wglSwapIntervalEXT)(int);
static PFN_wglSwapIntervalEXT p_wglSwapIntervalEXT;
PFN_glBlitFramebuffer p_glBlitFramebuffer;
BOOL             g_ShowByGl;        // frames go to a window by OpenGL (surface.cpp, Show)
static int       g_Trace = -1;

// PIXPD3D_TRACE=1 in the environment: what the device does, to the debugger and to pixpd3d8.log
void Trace(const char *Format, ...)
{
    char Line[512];
    va_list Args;

    if (g_Trace < 0) {
        g_Trace = GetEnvironmentVariableA("PIXPD3D_TRACE", Line, sizeof(Line)) != 0 && Line[0] != '0';
    }
    if (!g_Trace) {
        return;
    }
    va_start(Args, Format);
    _vsnprintf(Line, sizeof(Line) - 2, Format, Args);
    va_end(Args);
    Line[sizeof(Line) - 2] = 0;
    OutputDebugStringA(Line);
    FILE *Log = fopen("pixpd3d8.log", "a");
    if (Log != NULL) {
        fputs(Line, Log);
        fclose(Log);
    }
}

// The OpenGL context of the device: on a window of its own that is never shown; everything is drawn
// to frame buffer objects. Made at the first use, made current in the calling thread at each entry.
BOOL GlStart(void)
{
    if (g_Rc != NULL) {
        // (a thread that cannot have it, because another draws with it now, does without)
        return wglGetCurrentContext() == g_Rc || wglMakeCurrent(g_Dc, g_Rc);
    }
    if (g_GlFailed) {
        return FALSE;
    }
    g_GlFailed = TRUE;

    WNDCLASSA Class;
    ZeroMemory(&Class, sizeof(Class));
    Class.lpfnWndProc = DefWindowProcA;
    Class.hInstance = g_Instance;
    Class.lpszClassName = "PixpD3D8Device";
    RegisterClassA(&Class);
    g_Window = CreateWindowA("PixpD3D8Device", "", WS_POPUP, 0, 0, 16, 16, NULL, NULL, g_Instance, NULL);
    if (g_Window == NULL) {
        Trace("pixpd3d8: no window (%lu)\n", GetLastError());
        return FALSE;
    }
    g_Dc = GetDC(g_Window);

    PIXELFORMATDESCRIPTOR Pfd;
    ZeroMemory(&Pfd, sizeof(Pfd));
    Pfd.nSize = sizeof(Pfd);
    Pfd.nVersion = 1;
    Pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;    // (two buffers: a window a frame is shown in gets the same format)
    Pfd.iPixelType = PFD_TYPE_RGBA;
    Pfd.cColorBits = 32;
    int Format = ChoosePixelFormat(g_Dc, &Pfd);
    if (Format == 0 || !SetPixelFormat(g_Dc, Format, &Pfd)) {
        Trace("pixpd3d8: no pixel format (%lu)\n", GetLastError());
        return FALSE;
    }
    g_Format = Format;
    g_Pfd = Pfd;
    g_Rc = wglCreateContext(g_Dc);
    if (g_Rc == NULL || !wglMakeCurrent(g_Dc, g_Rc)) {
        Trace("pixpd3d8: no OpenGL context (%lu)\n", GetLastError());
        g_Rc = NULL;
        return FALSE;
    }

    BOOL Missing = FALSE;
#define PIXP_GL_LOAD(r, n, a) \
    p_##n = (PFN_##n)wglGetProcAddress(#n); \
    if (p_##n == NULL) { Trace("pixpd3d8: OpenGL has no %s\n", #n); Missing = TRUE; }
    PIXP_GL_FUNCTIONS(PIXP_GL_LOAD)
    p_glProvokingVertex = (PFN_glProvokingVertex)wglGetProcAddress("glProvokingVertex");
    if (p_glProvokingVertex == NULL) {
        p_glProvokingVertex = (PFN_glProvokingVertex)wglGetProcAddress("glProvokingVertexEXT");
    }
    p_glBlitFramebuffer = (PFN_glBlitFramebuffer)wglGetProcAddress("glBlitFramebuffer");
    p_wglSwapIntervalEXT = (PFN_wglSwapIntervalEXT)wglGetProcAddress("wglSwapIntervalEXT");
    {
        // A frame is shown by OpenGL where OpenGL draws with a 3D core: the frame is in the memory of
        // the core, and reading it back is what costs. A renderer in software (softpipe, where there
        // is no core or no driver for it) has the frame in plain memory already, and copying it to
        // the window through OpenGL means drawing it once more, pixel by pixel: measured in the
        // emulator, 1.5 s for 512 by 386 against 0.1 s read back and drawn by GDI. PIXPD3D_PRESENT=1
        // or 0 in the environment says which, whatever the renderer.
        const char *Renderer = (const char *)glGetString(GL_RENDERER);
        char Value[8];
        g_ShowByGl = p_glBlitFramebuffer != NULL && Renderer != NULL &&
                     strstr(Renderer, "softpipe") == NULL && strstr(Renderer, "llvmpipe") == NULL &&
                     strstr(Renderer, "GDI Generic") == NULL;
        if (GetEnvironmentVariableA("PIXPD3D_PRESENT", Value, sizeof(Value)) != 0) {
            g_ShowByGl = Value[0] != '0' && p_glBlitFramebuffer != NULL;
        }
    }
    Trace("pixpd3d8: OpenGL %s, %s\n", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));
    Trace("pixpd3d8: frames are shown %s\n", g_ShowByGl ? "by OpenGL" : "from memory, by GDI");
    if (Missing) {
        wglMakeCurrent(NULL, NULL);
        wglDeleteContext(g_Rc);
        g_Rc = NULL;
        return FALSE;
    }
    if (p_glProvokingVertex != NULL) {
        p_glProvokingVertex(GL_FIRST_VERTEX_CONVENTION);    // flat shading takes the first vertex in Direct3D
    }
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    g_GlFailed = FALSE;
    return TRUE;
}

void GlStop(void)
{
    if (g_Rc != NULL) {
        wglMakeCurrent(NULL, NULL);
        wglDeleteContext(g_Rc);
        g_Rc = NULL;
    }
    if (g_Window != NULL) {
        ReleaseDC(g_Window, g_Dc);
        DestroyWindow(g_Window);
        g_Window = NULL;
    }
}

// A frame is shown in a window of the program by OpenGL: the context of the device is made current
// on that window, which takes the pixel format of the device's own window for it (once, and for
// good: a window has one pixel format in its life). A window that has another format, or refuses,
// is shown from memory as before.
BOOL GlToWindow(HWND Window, HDC *Dc)
{
    if (Window == NULL || Window == g_NoWindow || g_Rc == NULL) {
        return FALSE;
    }
    HDC Target = GetDC(Window);
    if (Target == NULL) {
        return FALSE;
    }
    int Format = GetPixelFormat(Target);
    if (Format == 0 && SetPixelFormat(Target, g_Format, &g_Pfd)) {
        Format = g_Format;
        Trace("pixpd3d8: window %p takes the pixel format of the device, frames are shown in it by OpenGL\n", Window);
    }
    if (Format != g_Format || !wglMakeCurrent(Target, g_Rc)) {
        Trace("pixpd3d8: window %p is not shown by OpenGL (pixel format %d, the device's %d, error %lu)\n",
              Window, Format, g_Format, GetLastError());
        wglMakeCurrent(g_Dc, g_Rc);
        ReleaseDC(Window, Target);
        g_NoWindow = Window;
        return FALSE;
    }
    if (p_wglSwapIntervalEXT != NULL) {
        p_wglSwapIntervalEXT(0);        // (a frame of Direct3D in a window does not wait for the refresh)
    }
    *Dc = Target;
    return TRUE;
}

void GlFromWindow(HWND Window, HDC Dc)
{
    wglMakeCurrent(g_Dc, g_Rc);
    ReleaseDC(Window, Dc);
}

//
// What the device tells the run-time it can do
//
static void FillCaps(D3DCAPS8 *Caps)
{
    ZeroMemory(Caps, sizeof(*Caps));
    Caps->DeviceType = D3DDEVTYPE_HAL;
    Caps->Caps2 = DDCAPS2_CANMANAGERESOURCE | DDCAPS2_CANRENDERWINDOWED | DDCAPS2_DYNAMICTEXTURES;
    Caps->PresentationIntervals = D3DPRESENT_INTERVAL_IMMEDIATE | D3DPRESENT_INTERVAL_ONE;
    Caps->DevCaps =
        D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY | D3DDEVCAPS_TEXTURESYSTEMMEMORY |
        D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_DRAWPRIMTLVERTEX | D3DDEVCAPS_DRAWPRIMITIVES2EX |
        D3DDEVCAPS_HWRASTERIZATION;
    Caps->PrimitiveMiscCaps =
        D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW |
        D3DPMISCCAPS_COLORWRITEENABLE | D3DPMISCCAPS_CLIPTLVERTS | D3DPMISCCAPS_TSSARGTEMP |
        D3DPMISCCAPS_BLENDOP;
    Caps->RasterCaps =
        D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE |
        D3DPRASTERCAPS_MIPMAPLODBIAS | D3DPRASTERCAPS_ZBIAS | D3DPRASTERCAPS_ZFOG |
        D3DPRASTERCAPS_COLORPERSPECTIVE;
    Caps->ZCmpCaps = Caps->AlphaCmpCaps =
        D3DPCMPCAPS_NEVER | D3DPCMPCAPS_LESS | D3DPCMPCAPS_EQUAL | D3DPCMPCAPS_LESSEQUAL |
        D3DPCMPCAPS_GREATER | D3DPCMPCAPS_NOTEQUAL | D3DPCMPCAPS_GREATEREQUAL | D3DPCMPCAPS_ALWAYS;
    Caps->SrcBlendCaps =
        D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE | D3DPBLENDCAPS_SRCCOLOR | D3DPBLENDCAPS_INVSRCCOLOR |
        D3DPBLENDCAPS_SRCALPHA | D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_DESTALPHA |
        D3DPBLENDCAPS_INVDESTALPHA | D3DPBLENDCAPS_DESTCOLOR | D3DPBLENDCAPS_INVDESTCOLOR |
        D3DPBLENDCAPS_SRCALPHASAT | D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA;
    Caps->DestBlendCaps = Caps->SrcBlendCaps & ~(D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA);
    Caps->ShadeCaps =
        D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB |
        D3DPSHADECAPS_ALPHAGOURAUDBLEND | D3DPSHADECAPS_FOGGOURAUD;
    Caps->TextureCaps =
        D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_TEXREPEATNOTSCALEDBYSIZE |
        D3DPTEXTURECAPS_PROJECTED | D3DPTEXTURECAPS_MIPMAP | D3DPTEXTURECAPS_CUBEMAP | D3DPTEXTURECAPS_MIPCUBEMAP;
    Caps->CubeTextureFilterCaps =
        D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MIPFPOINT |
        D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR;
    Caps->TextureFilterCaps =
        D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MIPFPOINT |
        D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR;
    Caps->TextureAddressCaps =
        D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR | D3DPTADDRESSCAPS_CLAMP |
        D3DPTADDRESSCAPS_BORDER | D3DPTADDRESSCAPS_INDEPENDENTUV;
    Caps->LineCaps =
        D3DLINECAPS_TEXTURE | D3DLINECAPS_ZTEST | D3DLINECAPS_BLEND | D3DLINECAPS_ALPHACMP | D3DLINECAPS_FOG;
    Caps->MaxTextureWidth = 2048;
    Caps->MaxTextureHeight = 2048;
    Caps->MaxTextureRepeat = 32768;
    Caps->MaxAnisotropy = 1;
    Caps->MaxVertexW = 1.0e10f;
    Caps->GuardBandLeft = -32768.0f;
    Caps->GuardBandTop = -32768.0f;
    Caps->GuardBandRight = 32767.0f;
    Caps->GuardBandBottom = 32767.0f;
    Caps->StencilCaps =
        D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE | D3DSTENCILCAPS_INCRSAT |
        D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT | D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR;
    Caps->FVFCaps = 8;
    Caps->TextureOpCaps =
        D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2 | D3DTEXOPCAPS_MODULATE |
        D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X | D3DTEXOPCAPS_ADD | D3DTEXOPCAPS_ADDSIGNED |
        D3DTEXOPCAPS_ADDSIGNED2X | D3DTEXOPCAPS_SUBTRACT | D3DTEXOPCAPS_ADDSMOOTH |
        D3DTEXOPCAPS_BLENDDIFFUSEALPHA | D3DTEXOPCAPS_BLENDTEXTUREALPHA | D3DTEXOPCAPS_BLENDFACTORALPHA |
        D3DTEXOPCAPS_BLENDTEXTUREALPHAPM | D3DTEXOPCAPS_BLENDCURRENTALPHA |
        D3DTEXOPCAPS_MODULATEALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATECOLOR_ADDALPHA |
        D3DTEXOPCAPS_MODULATEINVALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATEINVCOLOR_ADDALPHA |
        D3DTEXOPCAPS_DOTPRODUCT3 | D3DTEXOPCAPS_MULTIPLYADD | D3DTEXOPCAPS_LERP;
    Caps->MaxTextureBlendStages = MAX_STAGES;
    Caps->MaxSimultaneousTextures = MAX_STAGES;
    Caps->MaxPointSize = 1.0f;
    Caps->MaxPrimitiveCount = 0x000fffff;
    Caps->MaxVertexIndex = 0x00ffffff;
    Caps->MaxStreams = 1;
    Caps->MaxStreamStride = 256;
    Caps->VertexShaderVersion = D3DVS_VERSION(0, 0);    // the run-time runs vertex shaders itself
    // (pshader.cpp. 1.4 asks for six textures at a time, the device has four stages)
    Caps->PixelShaderVersion = D3DPS_VERSION(1, 3);
    Caps->MaxPixelShaderValue = 1.0f;
}

// The formats, in the pixel format structure of DirectDraw as Direct3D 8 uses it: the format itself
// in dwFourCC, and what it may be used for.
#define MAX_FORMATS 24
static DDSURFACEDESC g_Formats[MAX_FORMATS];
static DWORD g_FormatCount;

static void AddFormat(D3DFORMAT Format, DWORD Operations)
{
    DDSURFACEDESC *Desc = &g_Formats[g_FormatCount++];
    ZeroMemory(Desc, sizeof(*Desc));
    Desc->ddpfPixelFormat.dwFlags = DDPF_D3DFORMAT;
    Desc->ddpfPixelFormat.dwFourCC = (DWORD)Format;
    // (whatever is a texture is a cube texture too)
    Desc->ddpfPixelFormat.dwOperations = Operations | ((Operations & D3DFORMAT_OP_TEXTURE) ? D3DFORMAT_OP_CUBETEXTURE : 0);
}

static void FillFormats(void)
{
    const DWORD Target = D3DFORMAT_OP_TEXTURE | D3DFORMAT_OP_3DACCELERATION |
                         D3DFORMAT_OP_SAME_FORMAT_RENDERTARGET | D3DFORMAT_OP_OFFSCREEN_RENDERTARGET;
    const DWORD Depth = D3DFORMAT_OP_ZSTENCIL | D3DFORMAT_OP_ZSTENCIL_WITH_ARBITRARY_COLOR_DEPTH;

    g_FormatCount = 0;
    AddFormat(D3DFMT_X8R8G8B8, Target);
    AddFormat(D3DFMT_A8R8G8B8, D3DFORMAT_OP_TEXTURE | D3DFORMAT_OP_SAME_FORMAT_RENDERTARGET |
                               D3DFORMAT_OP_OFFSCREEN_RENDERTARGET);
    AddFormat(D3DFMT_R5G6B5, Target);
    AddFormat(D3DFMT_X1R5G5B5, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_A1R5G5B5, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_A4R4G4B4, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_R8G8B8, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_A8, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_L8, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_A8L8, D3DFORMAT_OP_TEXTURE);
    // (the compressed formats: decoded by the device when a texture is brought to OpenGL, so that they
    // are there whatever the OpenGL underneath has; the 3D core of the Pi 4 has no S3TC)
    AddFormat(D3DFMT_DXT1, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_DXT2, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_DXT3, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_DXT4, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_DXT5, D3DFORMAT_OP_TEXTURE);
    AddFormat(D3DFMT_D16, Depth);
    AddFormat(D3DFMT_D24S8, Depth);
    AddFormat(D3DFMT_D24X8, Depth);
}

extern "C" HRESULT APIENTRY
D3D8GetSWInfo(D3DCAPS8 *Caps, PD3D8_SWCALLBACKS Callbacks, DWORD *NumTextures, DDSURFACEDESC **TexList)
{
    ZeroMemory(Callbacks, sizeof(*Callbacks));
    Callbacks->CreateContext = PixpContextCreate;
    Callbacks->ContextDestroy = PixpContextDestroy;
    Callbacks->DrawPrimitives2 = PixpDrawPrimitives2;
    Callbacks->ValidateTextureStageState = PixpValidateTextureStageState;
    Callbacks->GetDriverState = PixpGetDriverState;
    Callbacks->CreateSurfaceEx = PixpCreateSurfaceEx;
    Callbacks->CreateSurface = PixpCreateSurface;
    Callbacks->DestroySurface = PixpDestroySurface;
    Callbacks->Lock = PixpLock;
    Callbacks->Unlock = PixpUnlock;

    FillCaps(Caps);
    if (g_FormatCount == 0) {
        FillFormats();
    }
    *NumTextures = g_FormatCount;
    *TexList = g_Formats;
    return DD_OK;
}

BOOL WINAPI DllMain(HINSTANCE Instance, DWORD Reason, LPVOID Reserved)
{
    if (Reason == DLL_PROCESS_ATTACH) {
        g_Instance = Instance;
        DisableThreadLibraryCalls(Instance);
    } else if (Reason == DLL_PROCESS_DETACH && Reserved == NULL) {
        DirectDrawRegister(FALSE);      // (unloaded: ddraw.dll must not call what is gone)
    }
    return TRUE;
}
