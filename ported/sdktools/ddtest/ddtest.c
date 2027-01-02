/*++

Module Name:

    ddtest.c

Abstract:

    ddtest [seconds | full | d3d | d3dhal [seconds] | d3d3hal [seconds] | d3d8 | d3d8hal [seconds]]: exercises DirectDraw in a window (or full screen: see FullScreenTest) and prints the result of each call.
    What should be seen in the window: a colour gradient stretched over the client area
    (drawn into a system memory surface through Lock, then a stretching Blt to the primary
    surface through a clipper), over it at the top left a green square with a hole where its
    magenta border was (a source colour keyed Blt), and at the bottom right a white square
    with a black frame written straight into the primary surface between Lock and Unlock.
    The window stays for the given number of seconds (20).

--*/

#define INITGUID
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <ddraw.h>
#include <d3d.h>

static int Failures;

int
Direct3D8Test (
    HWND Window,
    DWORD Seconds,
    BOOL Hal
    );

static void
Check (
    const char *What,
    HRESULT Result
    )
{
    printf("%-44s %s (0x%08lx)\n", What, SUCCEEDED(Result) ? "ok" : "FAILED", (unsigned long)Result);
    if (FAILED(Result)) {
        Failures += 1;
    }
}

//
// The value of a colour in the pixel format of a surface.
//

static DWORD
PixelOf (
    const DDPIXELFORMAT *Format,
    DWORD Red,
    DWORD Green,
    DWORD Blue
    )
{
    DWORD Masks[3];
    DWORD Parts[3];
    DWORD Pixel = 0;
    int i;

    Masks[0] = Format->dwRBitMask; Masks[1] = Format->dwGBitMask; Masks[2] = Format->dwBBitMask;
    Parts[0] = Red; Parts[1] = Green; Parts[2] = Blue;
    for (i = 0; i < 3; i += 1) {
        DWORD Mask = Masks[i];
        int Shift = 0;
        int Bits = 0;

        if (Mask == 0) {
            continue;
        }

        while ((Mask & 1) == 0) {
            Mask >>= 1;
            Shift += 1;
        }

        while (Mask & 1) {
            Mask >>= 1;
            Bits += 1;
        }

        Pixel |= ((Parts[i] >> (8 - (Bits > 8 ? 8 : Bits))) << Shift) & Masks[i];
    }

    return Pixel;
}

static void
PutPixel (
    BYTE *Row,
    DWORD x,
    DWORD BytesPerPixel,
    DWORD Pixel
    )
{
    BYTE *p = Row + x * BytesPerPixel;

    switch (BytesPerPixel) {
    case 1: p[0] = (BYTE)Pixel; break;
    case 2: *(WORD UNALIGNED *)p = (WORD)Pixel; break;
    case 3: p[0] = (BYTE)Pixel; p[1] = (BYTE)(Pixel >> 8); p[2] = (BYTE)(Pixel >> 16); break;
    default: *(DWORD UNALIGNED *)p = Pixel; break;
    }
}

static LRESULT CALLBACK
WindowProc (
    HWND Window,
    UINT Message,
    WPARAM wParam,
    LPARAM lParam
    )
{
    if (Message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(Window, Message, wParam, lParam);
}

//
// ddtest full: exclusive full screen. The display modes DirectDraw enumerates are printed; 640 x 480
// at 16 bits is tried, and the mode of the desktop kept if the display has no such mode. A primary
// surface with one back buffer: sixty frames, each a fill of the back buffer in a colour that
// changes, a square that moves, and a Flip. After each Flip the first pixel of the back buffer is
// read: it must be the colour of the frame before (the surfaces exchanged their memory).
//

static HRESULT WINAPI
ModeCallback (
    LPDDSURFACEDESC2 Desc,
    LPVOID Context
    )
{
    DWORD *Count = (DWORD *)Context;

    if (*Count < 24) {
        printf("  mode %lu x %lu, %lu bits\n", Desc->dwWidth, Desc->dwHeight, Desc->ddpfPixelFormat.dwRGBBitCount);
    }

    *Count += 1;
    return DDENUMRET_OK;
}

static int
FullScreenTest (
    HWND Window
    )
{
    LPDIRECTDRAW7 DirectDraw = NULL;
    LPDIRECTDRAWSURFACE7 Primary = NULL;
    LPDIRECTDRAWSURFACE7 Back = NULL;
    DDSURFACEDESC2 Desc;
    DDSCAPS2 Caps;
    DDBLTFX Effects;
    HRESULT Result;
    DWORD Modes = 0;
    DWORD Frame, Previous = 0, Wrong = 0;
    RECT Square;

    Result = DirectDrawCreateEx(NULL, (VOID **)&DirectDraw, &IID_IDirectDraw7, NULL);
    Check("DirectDrawCreateEx", Result);
    if (FAILED(Result)) {
        return 1;
    }

    Check("EnumDisplayModes", IDirectDraw7_EnumDisplayModes(DirectDraw, 0, NULL, &Modes, ModeCallback));
    printf("  %lu modes\n", Modes);
    Check("SetCooperativeLevel(EXCLUSIVE | FULLSCREEN)",
          IDirectDraw7_SetCooperativeLevel(DirectDraw, Window, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN));
    Result = IDirectDraw7_SetDisplayMode(DirectDraw, 640, 480, 16, 0, 0);
    printf("%-44s %s (0x%08lx)\n", "SetDisplayMode(640, 480, 16)", SUCCEEDED(Result) ? "ok" : "not set: the desktop's mode is kept",
           (unsigned long)Result);

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    Desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    Desc.dwBackBufferCount = 1;
    Result = IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Primary, NULL);
    Check("CreateSurface(primary, one back buffer)", Result);
    if (SUCCEEDED(Result)) {
        ZeroMemory(&Caps, sizeof(Caps));
        Caps.dwCaps = DDSCAPS_BACKBUFFER;
        Result = IDirectDrawSurface7_GetAttachedSurface(Primary, &Caps, &Back);
        Check("GetAttachedSurface(back buffer)", Result);
    }

    if (Back != NULL) {
        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        IDirectDrawSurface7_GetSurfaceDesc(Back, &Desc);
        printf("  back buffer: %lu x %lu, %lu bits\n", Desc.dwWidth, Desc.dwHeight, Desc.ddpfPixelFormat.dwRGBBitCount);
        for (Frame = 0; Frame < 60 && Failures == 0; Frame += 1) {
            DWORD Colour = PixelOf(&Desc.ddpfPixelFormat, Frame * 4, 64, 255 - Frame * 4);
            DDSURFACEDESC2 Locked;

            if (Frame != 0) {
                ZeroMemory(&Locked, sizeof(Locked)); Locked.dwSize = sizeof(Locked);
                if (SUCCEEDED(IDirectDrawSurface7_Lock(Back, NULL, &Locked, DDLOCK_WAIT | DDLOCK_READONLY, NULL))) {
                    DWORD First = 0;

                    CopyMemory(&First, Locked.lpSurface, Locked.ddpfPixelFormat.dwRGBBitCount / 8);
                    IDirectDrawSurface7_Unlock(Back, NULL);
                    if (Frame >= 2 && First != Previous) {
                        Wrong += 1;
                    }
                }
            }

            ZeroMemory(&Effects, sizeof(Effects)); Effects.dwSize = sizeof(Effects);
            Effects.dwFillColor = Colour;
            Result = IDirectDrawSurface7_Blt(Back, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &Effects);
            if (FAILED(Result)) { Check("Blt(colour fill, back buffer)", Result); }
            SetRect(&Square, 20 + Frame * 6, 200, 100 + Frame * 6, 280);
            Effects.dwFillColor = PixelOf(&Desc.ddpfPixelFormat, 255, 255, 0);
            Result = IDirectDrawSurface7_Blt(Back, &Square, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &Effects);
            if (FAILED(Result)) { Check("Blt(square, back buffer)", Result); }
            Result = IDirectDrawSurface7_Flip(Primary, NULL, DDFLIP_WAIT);
            if (FAILED(Result)) { Check("Flip", Result); }
            if (Frame >= 1) {
                Previous = PixelOf(&Desc.ddpfPixelFormat, (Frame - 1) * 4, 64, 255 - (Frame - 1) * 4);
            }

            Sleep(50);
        }

        printf("%-44s %s\n", "60 frames: fill, square, Flip", Failures == 0 ? "ok" : "FAILED");
        printf("%-44s %s (%lu frames)\n", "back buffer holds the frame before", Wrong == 0 ? "ok" : "WRONG", Wrong);
        if (Wrong != 0) {
            Failures += 1;
        }

        Sleep(3000);
    }

    if (Primary != NULL) IDirectDrawSurface7_Release(Primary);
    Check("RestoreDisplayMode", IDirectDraw7_RestoreDisplayMode(DirectDraw));
    Check("SetCooperativeLevel(DDSCL_NORMAL)", IDirectDraw7_SetCooperativeLevel(DirectDraw, Window, DDSCL_NORMAL));
    IDirectDraw7_Release(DirectDraw);
    printf("%d call(s) failed\n", Failures);
    fflush(stdout);
    return Failures != 0;
}

//
// ddtest d3d: Direct3D 7 on its software rasterizer. The devices Direct3D enumerates are printed;
// the RGB device is created on a system memory surface of 256 x 256; a clear to blue and one
// triangle with a red, a green and a blue corner. The surface is then read: a corner of it must
// still be the blue of the clear and the middle of the triangle a mix; and it is shown in the window.
//

typedef struct _TEST_VERTEX {
    float x, y, z, rhw;
    DWORD Colour;
} TEST_VERTEX;

static HRESULT CALLBACK
DeviceCallback (
    LPSTR Description,
    LPSTR Name,
    LPD3DDEVICEDESC7 Desc,
    LPVOID Context
    )
{
    printf("  device \"%s\" (%s), caps %08lx\n", Name, Description, Desc->dwDevCaps);
    return D3DENUMRET_OK;
}

//
// ddtest d3dhal: the same on the HAL device, which on this port is pixpd3d8.dll (it draws with
// OpenGL; d3dim700.dll takes it for the HAL), and more: a depth buffer, a square with a texture of
// 2 x 2 texels in system memory, a second square after two of the texels were written again, a
// triangle behind the first square; the pixels are looked for in the target. Then frames of a
// turning triangle for the seconds given, each blitted to the window, counted.
//

typedef struct _TEX_VERTEX {
    float x, y, z, rhw;
    float u, v;
} TEX_VERTEX;

static DWORD
Rgb7 (
    const DDSURFACEDESC2 *Desc,
    int x,
    int y
    )
{
    const DDPIXELFORMAT *Format = &Desc->ddpfPixelFormat;
    DWORD Value = 0, Part[3], Mask[3];
    int i;

    CopyMemory(&Value, (const BYTE *)Desc->lpSurface + y * Desc->lPitch + x * (Format->dwRGBBitCount / 8),
               Format->dwRGBBitCount / 8);
    Mask[0] = Format->dwRBitMask; Mask[1] = Format->dwGBitMask; Mask[2] = Format->dwBBitMask;
    for (i = 0; i < 3; i++) {
        DWORD Shift = 0, Top = Mask[i];

        while (Top != 0 && (Top & 1) == 0) { Top >>= 1; Shift += 1; }
        Part[i] = Top != 0 ? ((Value & Mask[i]) >> Shift) * 255 / Top : 0;
    }

    return Part[0] << 16 | Part[1] << 8 | Part[2];
}

static void
Expect7 (
    const char *What,
    const DDSURFACEDESC2 *Desc,
    int x,
    int y,
    DWORD Wanted
    )
{
    DWORD Pixel = Rgb7(Desc, x, y);
    BOOL Good = TRUE;
    int i;

    for (i = 0; i < 24; i += 8) {
        int Difference = (int)((Pixel >> i) & 255) - (int)((Wanted >> i) & 255);
        if (Difference < -24 || Difference > 24) {
            Good = FALSE;
        }
    }

    printf("  %-34s (%3d,%3d) %06lx, wanted %06lx  %s\n", What, x, y, Pixel, Wanted, Good ? "ok" : "WRONG");
    if (!Good) {
        Failures += 1;
    }
}

//
// What the window shows of a picture of 256 by 256 that was blitted to all of it
//

static void
WindowExpect (
    HWND Window,
    const char *What,
    int x,
    int y,
    DWORD Wanted
    )
{
    RECT Client;
    HDC Dc = GetDC(Window);
    COLORREF Color;
    DWORD Pixel;
    BOOL Good;
    int i;

    GdiFlush();
    GetClientRect(Window, &Client);
    x = x * Client.right / 256;
    y = y * Client.bottom / 256;
    Color = GetPixel(Dc, x, y);
    ReleaseDC(Window, Dc);
    Pixel = (GetRValue(Color) << 16) | (GetGValue(Color) << 8) | GetBValue(Color);
    Good = Color != CLR_INVALID;
    for (i = 0; i < 24; i += 8) {
        int Difference = (int)((Pixel >> i) & 255) - (int)((Wanted >> i) & 255);
        if (Difference < -24 || Difference > 24) {
            Good = FALSE;
        }
    }

    printf("  %-34s (%3d,%3d) %06lx, wanted %06lx  %s\n", What, x, y, Pixel, Wanted, Good ? "ok" : "WRONG");
    if (!Good) {
        Failures += 1;
    }
}

//
// Does a colour fill of the primary surface reach the window at this point of a test? (A
// small square at the lower left, in a colour of its own each time.)
//

static void
PrimaryProbe (
    HWND Window,
    LPDIRECTDRAWSURFACE7 Primary,
    const char *When
    )
{
    static DWORD Count;
    DDBLTFX Effects;
    HRESULT Result;
    RECT Client, Dest;
    POINT Origin;
    HDC Dc;
    COLORREF Color;
    DWORD Fill = 0x00204000 + (Count++ * 0x30);

    if (Primary == NULL || getenv("DDTEST_PROBE") == NULL) {
        return;
    }

    GetClientRect(Window, &Client);
    Origin.x = 0; Origin.y = 0;
    ClientToScreen(Window, &Origin);
    ZeroMemory(&Effects, sizeof(Effects)); Effects.dwSize = sizeof(Effects);
    Effects.dwFillColor = Fill;
    SetRect(&Dest, Origin.x + 4, Origin.y + Client.bottom - 24, Origin.x + 24, Origin.y + Client.bottom - 4);
    Result = IDirectDrawSurface7_Blt(Primary, &Dest, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &Effects);
    GdiFlush();
    Dc = GetDC(Window);
    Color = GetPixel(Dc, 14, Client.bottom - 14);
    ReleaseDC(Window, Dc);
    printf("  probe %-28s fill %06lx: Blt %08lx, the window has %02x%02x%02x  %s\n", When, Fill, Result,
           GetRValue(Color), GetGValue(Color), GetBValue(Color),
           (DWORD)((GetRValue(Color) << 16) | (GetGValue(Color) << 8) | GetBValue(Color)) == Fill ? "shown" : "NOT SHOWN");
    fflush(stdout);
    if ((DWORD)((GetRValue(Color) << 16) | (GetGValue(Color) << 8) | GetBValue(Color)) != Fill) {
        //
        // Not shown: did the fill reach the memory of the primary surface (a lock for writing
        // only reads nothing back from the screen)? And does what is written under a lock reach
        // the screen when the lock goes?
        //

        static BOOL Once;
        DDSURFACEDESC2 Desc;

        if (!Once) {
            Once = TRUE;
            printf("    IsLost %08lx\n", IDirectDrawSurface7_IsLost(Primary));
            ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
            Result = IDirectDrawSurface7_Lock(Primary, &Dest, &Desc, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL);
            printf("    Lock(primary, write only) %08lx", Result);
            if (SUCCEEDED(Result)) {
                DWORD *Pixels = (DWORD *)Desc.lpSurface;
                int x, y;

                printf(": memory %p, pitch %ld, %lu x %lu, the pixel there %08lx (the fill: %08lx)", Desc.lpSurface,
                       Desc.lPitch, Desc.dwWidth, Desc.dwHeight, Pixels[0], Fill);
                for (y = 0; y < 20; y++) {
                    for (x = 0; x < 20; x++) {
                        *(DWORD *)((BYTE *)Desc.lpSurface + y * Desc.lPitch + x * 4) = 0x00ffffff;
                    }
                }

                Result = IDirectDrawSurface7_Unlock(Primary, &Dest);
                GdiFlush();
                Dc = GetDC(Window);
                Color = GetPixel(Dc, 14, Client.bottom - 14);
                ReleaseDC(Window, Dc);
                printf("\n    white written under the lock, Unlock %08lx: the window has %06lx", Result, Color);
            }

            printf("\n");
            fflush(stdout);
        }
    }
}

//
// When the window does not show what was blitted to it: what DirectDraw has for the window (the
// clip list of the clipper), whether a colour fill and an unstretched blit reach it, and what a
// lock of the primary surface reads there.
//

static void
PrimaryDiagnosis (
    HWND Window,
    LPDIRECTDRAWSURFACE7 Primary,
    LPDIRECTDRAWSURFACE7 Target,
    LPDIRECTDRAWCLIPPER Clipper
    )
{
    BYTE Buffer[1024];
    LPRGNDATA Region = (LPRGNDATA)Buffer;
    DWORD Size = sizeof(Buffer);
    DDSURFACEDESC2 Desc;
    DDBLTFX Effects;
    HRESULT Result;
    RECT Client, Dest;
    POINT Origin;
    HDC Dc;
    COLORREF Color;

    GetClientRect(Window, &Client);
    Origin.x = 0; Origin.y = 0;
    ClientToScreen(Window, &Origin);
    printf("  diagnosis: client %ld x %ld at (%ld,%ld) on the screen, visible %d, iconic %d\n", Client.right, Client.bottom,
           Origin.x, Origin.y, IsWindowVisible(Window), IsIconic(Window));
    if (Clipper != NULL) {
        Result = IDirectDrawClipper_GetClipList(Clipper, NULL, Region, &Size);
        printf("  diagnosis: GetClipList %08lx", Result);
        if (SUCCEEDED(Result)) {
            const RECT *First = (const RECT *)Region->Buffer;
            printf(", %lu rectangle(s), bounds (%ld,%ld)-(%ld,%ld)", Region->rdh.nCount, Region->rdh.rcBound.left,
                   Region->rdh.rcBound.top, Region->rdh.rcBound.right, Region->rdh.rcBound.bottom);
            if (Region->rdh.nCount > 0) {
                printf(", first (%ld,%ld)-(%ld,%ld)", First->left, First->top, First->right, First->bottom);
            }
        }

        printf("\n");
    }

    ZeroMemory(&Effects, sizeof(Effects)); Effects.dwSize = sizeof(Effects);
    Effects.dwFillColor = 0x0000ff00;
    SetRect(&Dest, Origin.x + 10, Origin.y + 10, Origin.x + 60, Origin.y + 60);
    Result = IDirectDrawSurface7_Blt(Primary, &Dest, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &Effects);
    GdiFlush();
    Dc = GetDC(Window);
    Color = GetPixel(Dc, 30, 30);
    ReleaseDC(Window, Dc);
    printf("  diagnosis: colour fill (green) of the primary %08lx, the window has %06lx there (bgr)\n", Result, Color);

    SetRect(&Dest, Origin.x + 70, Origin.y + 10, Origin.x + 70 + 256, Origin.y + 10 + 256);
    Result = IDirectDrawSurface7_Blt(Primary, &Dest, Target, NULL, DDBLT_WAIT, NULL);
    GdiFlush();
    Dc = GetDC(Window);
    Color = GetPixel(Dc, 70 + 4, 10 + 250);
    ReleaseDC(Window, Dc);
    printf("  diagnosis: blit of the target, not stretched %08lx, the window has %06lx at the clear (bgr)\n", Result, Color);

    SetRect(&Dest, Origin.x + 20, Origin.y + 20, Origin.x + 40, Origin.y + 40);
    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Result = IDirectDrawSurface7_Lock(Primary, &Dest, &Desc, DDLOCK_WAIT | DDLOCK_READONLY, NULL);
    printf("  diagnosis: Lock(primary) %08lx", Result);
    if (SUCCEEDED(Result)) {
        printf(", %lu bits, pixel %08lx", Desc.ddpfPixelFormat.dwRGBBitCount, *(DWORD *)Desc.lpSurface);
        IDirectDrawSurface7_Unlock(Primary, &Dest);
    }

    printf("\n");
    fflush(stdout);
}

static void
Square7 (
    TEX_VERTEX *Square,
    float Left,
    float Top,
    float Size,
    float z
    )
{
    int i;

    for (i = 0; i < 4; i++) {
        Square[i].x = Left + ((i & 1) ? Size : 0.0f);
        Square[i].y = Top + ((i & 2) ? Size : 0.0f);
        Square[i].z = z;
        Square[i].rhw = 1.0f;
        Square[i].u = (i & 1) ? 1.0f : 0.0f;
        Square[i].v = (i & 2) ? 1.0f : 0.0f;
    }
}

static int
Direct3DTest (
    HWND Window,
    DWORD Seconds,
    BOOL Hal
    )
{
    LPDIRECTDRAWSURFACE7 Depth = NULL;
    LPDIRECTDRAWSURFACE7 Texture = NULL;
    LPDIRECTDRAWSURFACE7 KeyTexture = NULL;
    DDCOLORKEY ColourKey;
    TEX_VERTEX Square[4];
    DWORD Start, Frames;
    int i;
    LPDIRECTDRAW7 DirectDraw = NULL;
    LPDIRECTDRAWSURFACE7 Primary = NULL;
    LPDIRECTDRAWSURFACE7 Target = NULL;
    LPDIRECTDRAWCLIPPER Clipper = NULL;
    LPDIRECT3D7 Direct3D = NULL;
    LPDIRECT3DDEVICE7 Device = NULL;
    DDSURFACEDESC2 Desc;
    D3DVIEWPORT7 Viewport;
    TEST_VERTEX Triangle[3];
    HRESULT Result;
    RECT Dest;
    POINT Origin;
    DWORD End;
    MSG Message;

    Result = DirectDrawCreateEx(NULL, (VOID **)&DirectDraw, &IID_IDirectDraw7, NULL);
    Check("DirectDrawCreateEx", Result);
    if (FAILED(Result)) {
        return 1;
    }

    Check("SetCooperativeLevel(DDSCL_NORMAL)", IDirectDraw7_SetCooperativeLevel(DirectDraw, Window, DDSCL_NORMAL));
    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS;
    Desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    Check("CreateSurface(primary)", IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Primary, NULL));
    if (Primary != NULL && SUCCEEDED(IDirectDraw7_CreateClipper(DirectDraw, 0, &Clipper, NULL))) {
        IDirectDrawClipper_SetHWnd(Clipper, 0, Window);
        IDirectDrawSurface7_SetClipper(Primary, Clipper);
    }

    PrimaryProbe(Window, Primary, "after the clipper");

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    // (the HAL: in video memory, as a program asks that means a driver; DirectDraw of this port makes it in system memory)
    Desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | (Hal ? DDSCAPS_VIDEOMEMORY : DDSCAPS_SYSTEMMEMORY);
    Desc.dwWidth = 256; Desc.dwHeight = 256;
    Result = IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Target, NULL);
    Check(Hal ? "CreateSurface(256x256, 3D device, video memory)" : "CreateSurface(256x256, 3D device)", Result);
    PrimaryProbe(Window, Primary, "after the target");

    Result = IDirectDraw7_QueryInterface(DirectDraw, &IID_IDirect3D7, (VOID **)&Direct3D);
    Check("QueryInterface(IID_IDirect3D7)", Result);
    PrimaryProbe(Window, Primary, "after IDirect3D7");
    if (FAILED(Result) || Target == NULL) {
        printf("%d call(s) failed\n", Failures);
        return 1;
    }

    if (getenv("DDTEST_PROBE") != NULL) {
        // (what EnumDevices loads, one at a time)
        LoadLibraryA("opengl32.dll");
        PrimaryProbe(Window, Primary, "opengl32.dll loaded");
        LoadLibraryA("pixpd3d8.dll");
        PrimaryProbe(Window, Primary, "pixpd3d8.dll loaded");
        LoadLibraryA("d3dref.dll");
        PrimaryProbe(Window, Primary, "d3dref.dll loaded");
    }

    Check("EnumDevices", IDirect3D7_EnumDevices(Direct3D, DeviceCallback, NULL));
    PrimaryProbe(Window, Primary, "after EnumDevices");
    if (getenv("DDTEST_PROBE") != NULL) {
        // (is it the OpenGL context the device left current in this thread?)
        HMODULE OpenGl = GetModuleHandleA("opengl32.dll");
        typedef BOOL (WINAPI *MAKECURRENT)(HDC, HGLRC);
        typedef HGLRC (WINAPI *GETCURRENT)(void);
        MAKECURRENT MakeCurrent = OpenGl != NULL ? (MAKECURRENT)GetProcAddress(OpenGl, "wglMakeCurrent") : NULL;
        GETCURRENT GetCurrent = OpenGl != NULL ? (GETCURRENT)GetProcAddress(OpenGl, "wglGetCurrentContext") : NULL;

        printf("  opengl32.dll %s, a context current: %s\n", OpenGl != NULL ? "loaded" : "not loaded",
               GetCurrent != NULL && GetCurrent() != NULL ? "yes" : "no");
        if (MakeCurrent != NULL) {
            MakeCurrent(NULL, NULL);
            PrimaryProbe(Window, Primary, "no OpenGL context current");
        }
    }
    if (Hal) {
        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        Desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
        Desc.ddsCaps.dwCaps = DDSCAPS_ZBUFFER | DDSCAPS_VIDEOMEMORY;
        Desc.dwWidth = 256; Desc.dwHeight = 256;
        Desc.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
        Desc.ddpfPixelFormat.dwFlags = DDPF_ZBUFFER;
        Desc.ddpfPixelFormat.dwZBufferBitDepth = 16;
        Desc.ddpfPixelFormat.dwZBitMask = 0xffff;
        Result = IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Depth, NULL);
        Check("CreateSurface(depth buffer, 16 bits)", Result);
        if (SUCCEEDED(Result)) {
            Check("AddAttachedSurface(depth buffer)", IDirectDrawSurface7_AddAttachedSurface(Target, Depth));
        }

        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        Desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
        Desc.ddsCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_SYSTEMMEMORY;
        Desc.dwWidth = 2; Desc.dwHeight = 2;
        Desc.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
        Desc.ddpfPixelFormat.dwFlags = DDPF_RGB | DDPF_ALPHAPIXELS;
        Desc.ddpfPixelFormat.dwRGBBitCount = 32;
        Desc.ddpfPixelFormat.dwRBitMask = 0x00ff0000;
        Desc.ddpfPixelFormat.dwGBitMask = 0x0000ff00;
        Desc.ddpfPixelFormat.dwBBitMask = 0x000000ff;
        Desc.ddpfPixelFormat.dwRGBAlphaBitMask = 0xff000000;
        Result = IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Texture, NULL);
        Check("CreateSurface(texture 2 x 2, 32 bits)", Result);
    }

    Result = IDirect3D7_CreateDevice(Direct3D, Hal ? &IID_IDirect3DHALDevice : &IID_IDirect3DRGBDevice, Target, &Device);
    Check(Hal ? "CreateDevice(HAL)" : "CreateDevice(RGB)", Result);
    PrimaryProbe(Window, Primary, "after CreateDevice");
    if (SUCCEEDED(Result)) {
        ZeroMemory(&Viewport, sizeof(Viewport));
        Viewport.dwWidth = 256; Viewport.dwHeight = 256;
        Viewport.dvMinZ = 0.0f; Viewport.dvMaxZ = 1.0f;
        Check("SetViewport", IDirect3DDevice7_SetViewport(Device, &Viewport));
        Check("Clear(blue)", IDirect3DDevice7_Clear(Device, 0, NULL, D3DCLEAR_TARGET | (Depth != NULL ? D3DCLEAR_ZBUFFER : 0),
                                                    0x000000ff, 1.0f, 0));

        Triangle[0].x = 128.0f; Triangle[0].y = 20.0f;  Triangle[0].Colour = 0x00ff0000;
        Triangle[1].x = 236.0f; Triangle[1].y = 236.0f; Triangle[1].Colour = 0x0000ff00;
        Triangle[2].x = 20.0f;  Triangle[2].y = 236.0f; Triangle[2].Colour = 0x000000ff;
        Triangle[0].z = Triangle[1].z = Triangle[2].z = 0.5f;
        Triangle[0].rhw = Triangle[1].rhw = Triangle[2].rhw = 1.0f;

        PrimaryProbe(Window, Primary, "after Clear");
        Check("BeginScene", IDirect3DDevice7_BeginScene(Device));
        Check("SetRenderState(shade mode, Gouraud)", IDirect3DDevice7_SetRenderState(Device, D3DRENDERSTATE_SHADEMODE, D3DSHADE_GOURAUD));
        Check("DrawPrimitive(one triangle)",
              IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, Triangle, 3, 0));
        if (Hal && Texture != NULL) {
            DDSURFACEDESC2 Locked;

            ZeroMemory(&Locked, sizeof(Locked)); Locked.dwSize = sizeof(Locked);
            Result = IDirectDrawSurface7_Lock(Texture, NULL, &Locked, DDLOCK_WAIT, NULL);
            Check("Lock(texture)", Result);
            if (SUCCEEDED(Result)) {
                DWORD *Row0 = (DWORD *)Locked.lpSurface, *Row1 = (DWORD *)((BYTE *)Locked.lpSurface + Locked.lPitch);

                Row0[0] = 0xffff0000; Row0[1] = 0xff00ff00;
                Row1[0] = 0xff0000ff; Row1[1] = 0xffffffff;
                IDirectDrawSurface7_Unlock(Texture, NULL);
            }

            IDirect3DDevice7_SetRenderState(Device, D3DRENDERSTATE_ZENABLE, Depth != NULL);
            IDirect3DDevice7_SetRenderState(Device, D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
            Check("SetTexture", IDirect3DDevice7_SetTexture(Device, 0, Texture));
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_MAGFILTER, D3DTFG_POINT);
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_MINFILTER, D3DTFN_POINT);
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_MIPFILTER, D3DTFP_NONE);
            Square7(Square, 192.0f, 12.0f, 52.0f, 0.25f);
            Check("DrawPrimitive(textured square)",
                  IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLESTRIP, D3DFVF_XYZRHW | D3DFVF_TEX1, Square, 4, 0));

            // (the texture written again, with nothing said to Direct3D: yellow and cyan above)
            ZeroMemory(&Locked, sizeof(Locked)); Locked.dwSize = sizeof(Locked);
            if (SUCCEEDED(IDirectDrawSurface7_Lock(Texture, NULL, &Locked, DDLOCK_WAIT, NULL))) {
                ((DWORD *)Locked.lpSurface)[0] = 0xffffff00;
                ((DWORD *)Locked.lpSurface)[1] = 0xff00ffff;
                IDirectDrawSurface7_Unlock(Texture, NULL);
            }

            Square7(Square, 12.0f, 192.0f, 52.0f, 0.25f);
            Check("DrawPrimitive(square, texture rewritten)",
                  IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLESTRIP, D3DFVF_XYZRHW | D3DFVF_TEX1, Square, 4, 0));

            // (a white triangle behind the first square: the depth test keeps it out of it)
            IDirect3DDevice7_SetTexture(Device, 0, NULL);
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
            Triangle[0].x = 150.0f; Triangle[0].y = 8.0f;
            Triangle[1].x = 250.0f; Triangle[1].y = 8.0f;
            Triangle[2].x = 150.0f; Triangle[2].y = 40.0f;
            Triangle[0].z = Triangle[1].z = Triangle[2].z = 0.75f;
            Triangle[0].Colour = Triangle[1].Colour = Triangle[2].Colour = 0x00ffffff;
            Check("DrawPrimitive(triangle behind)",
                  IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, Triangle, 3, 0));

            //
            // A texture without alpha whose green is its colour key: with the key enabled the green
            // texel is not drawn (the clear shows), with it disabled it is.
            //

            ZeroMemory(&Locked, sizeof(Locked)); Locked.dwSize = sizeof(Locked);
            Locked.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
            Locked.ddsCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_SYSTEMMEMORY;
            Locked.dwWidth = 2; Locked.dwHeight = 2;
            Locked.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
            Locked.ddpfPixelFormat.dwFlags = DDPF_RGB;
            Locked.ddpfPixelFormat.dwRGBBitCount = 32;
            Locked.ddpfPixelFormat.dwRBitMask = 0x00ff0000;
            Locked.ddpfPixelFormat.dwGBitMask = 0x0000ff00;
            Locked.ddpfPixelFormat.dwBBitMask = 0x000000ff;
            Result = IDirectDraw7_CreateSurface(DirectDraw, &Locked, &KeyTexture, NULL);
            Check("CreateSurface(texture 2 x 2, no alpha)", Result);
            if (SUCCEEDED(Result)) {
                ZeroMemory(&Locked, sizeof(Locked)); Locked.dwSize = sizeof(Locked);
                if (SUCCEEDED(IDirectDrawSurface7_Lock(KeyTexture, NULL, &Locked, DDLOCK_WAIT, NULL))) {
                    DWORD *Row0 = (DWORD *)Locked.lpSurface, *Row1 = (DWORD *)((BYTE *)Locked.lpSurface + Locked.lPitch);

                    Row0[0] = 0x00ff0000; Row0[1] = 0x0000ff00;
                    Row1[0] = 0x00ff00ff; Row1[1] = 0x00ffffff;
                    IDirectDrawSurface7_Unlock(KeyTexture, NULL);
                }

                ColourKey.dwColorSpaceLowValue = ColourKey.dwColorSpaceHighValue = 0x0000ff00;
                Check("SetColorKey(green)", IDirectDrawSurface7_SetColorKey(KeyTexture, DDCKEY_SRCBLT, &ColourKey));
                IDirect3DDevice7_SetTexture(Device, 0, KeyTexture);
                IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
                IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
                Check("SetRenderState(COLORKEYENABLE)", IDirect3DDevice7_SetRenderState(Device, D3DRENDERSTATE_COLORKEYENABLE, TRUE));
                Square7(Square, 20.0f, 60.0f, 24.0f, 0.1f);
                Check("DrawPrimitive(square, colour key on)",
                      IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLESTRIP, D3DFVF_XYZRHW | D3DFVF_TEX1, Square, 4, 0));
                IDirect3DDevice7_SetRenderState(Device, D3DRENDERSTATE_COLORKEYENABLE, FALSE);
                Square7(Square, 60.0f, 60.0f, 24.0f, 0.1f);
                Check("DrawPrimitive(square, colour key off)",
                      IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLESTRIP, D3DFVF_XYZRHW | D3DFVF_TEX1, Square, 4, 0));
                IDirect3DDevice7_SetTexture(Device, 0, NULL);
            }
        }

        Check("EndScene", IDirect3DDevice7_EndScene(Device));
        PrimaryProbe(Window, Primary, "after EndScene");

        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        Result = IDirectDrawSurface7_Lock(Target, NULL, &Desc, DDLOCK_WAIT | DDLOCK_READONLY, NULL);
        Check("Lock(target)", Result);
        if (SUCCEEDED(Result)) {
            DWORD Bytes = Desc.ddpfPixelFormat.dwRGBBitCount / 8;
            DWORD Corner = 0, Middle = 0, Blue;

            CopyMemory(&Corner, (BYTE *)Desc.lpSurface + 4 * Desc.lPitch + 4 * Bytes, Bytes);
            CopyMemory(&Middle, (BYTE *)Desc.lpSurface + 160 * Desc.lPitch + 128 * Bytes, Bytes);
            if (Hal) {
                Expect7("the clear", &Desc, 4, 250, 0x0000ff);
                Expect7("texel red", &Desc, 203, 23, 0xff0000);
                Expect7("texel green", &Desc, 232, 23, 0x00ff00);
                Expect7("texel blue", &Desc, 203, 52, 0x0000ff);
                Expect7("texel white", &Desc, 232, 52, 0xffffff);
                Expect7("rewritten texel (yellow)", &Desc, 23, 203, 0xffff00);
                Expect7("rewritten texel (cyan)", &Desc, 52, 203, 0x00ffff);
                Expect7("the triangle behind (white)", &Desc, 160, 12, 0xffffff);
                Expect7("the square before it (red)", &Desc, 200, 14, 0xff0000);
                Expect7("colour key on: red texel", &Desc, 25, 65, 0xff0000);
                Expect7("colour key on: green is the clear", &Desc, 38, 65, 0x0000ff);
                Expect7("colour key on: magenta texel", &Desc, 25, 78, 0xff00ff);
                Expect7("colour key off: green texel", &Desc, 78, 65, 0x00ff00);
            }

            IDirectDrawSurface7_Unlock(Target, NULL);
            Blue = PixelOf(&Desc.ddpfPixelFormat, 0, 0, 255);
            if (Hal && Bytes == 4) {
                // (the byte of a 32 bit pixel that is no colour: the rasterizers leave the clear colour's there,
                // a device that draws with OpenGL has it full)
                Corner &= 0x00ffffff;
                Middle &= 0x00ffffff;
            }

            printf("  pixel at the corner %08lx (the clear: %08lx), in the triangle %08lx\n", Corner, Blue, Middle);
            printf("%-44s %s\n", "the corner is the clear colour", Corner == Blue ? "ok" : "WRONG");
            printf("%-44s %s\n", "the triangle was drawn", Middle != Blue ? "ok" : "WRONG");
            if (Corner != Blue || Middle == Blue) {
                Failures += 1;
            }
        }
    }

    if (Primary != NULL && Target != NULL) {
        GetClientRect(Window, &Dest);
        Origin.x = 0; Origin.y = 0;
        ClientToScreen(Window, &Origin);
        OffsetRect(&Dest, Origin.x, Origin.y);
        {
            int Before = Failures;

            Check("Blt(target to primary)", IDirectDrawSurface7_Blt(Primary, &Dest, Target, NULL, DDBLT_WAIT, NULL));
        WindowExpect(Window, "window: the clear", 4, 250, 0x0000ff);
        WindowExpect(Window, "window: texel red", 203, 23, 0xff0000);
        WindowExpect(Window, "window: texel green", 232, 23, 0x00ff00);
        WindowExpect(Window, "window: texel white", 232, 52, 0xffffff);
            if (Failures != Before) {
                PrimaryDiagnosis(Window, Primary, Target, Clipper);
            }
        }
    }

    printf("%d call(s) failed\n", Failures);
    fflush(stdout);
    Start = GetTickCount();
    End = Start + Seconds * 1000;
    Frames = 0;
    while ((LONG)(End - GetTickCount()) > 0) {
        while (PeekMessage(&Message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&Message);
            DispatchMessage(&Message);
        }

        if (Hal && Device != NULL && Primary != NULL) {
            float Angle = (GetTickCount() - Start) * 0.002f;

            IDirect3DDevice7_Clear(Device, 0, NULL, D3DCLEAR_TARGET | (Depth != NULL ? D3DCLEAR_ZBUFFER : 0), 0x00203040, 1.0f, 0);
            IDirect3DDevice7_BeginScene(Device);
            for (i = 0; i < 3; i++) {
                Triangle[i].x = 128.0f + 100.0f * (float)cos(Angle + i * 2.0944f);
                Triangle[i].y = 128.0f + 100.0f * (float)sin(Angle + i * 2.0944f);
                Triangle[i].z = 0.5f;
                Triangle[i].Colour = i == 0 ? 0x00ff0000 : i == 1 ? 0x0000ff00 : 0x000000ff;
            }

            IDirect3DDevice7_SetTexture(Device, 0, NULL);
            IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
            IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, Triangle, 3, 0);
            if (Texture != NULL) {
                IDirect3DDevice7_SetTexture(Device, 0, Texture);
                IDirect3DDevice7_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
                Square7(Square, 192.0f, 12.0f, 52.0f, 0.25f);
                IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLESTRIP, D3DFVF_XYZRHW | D3DFVF_TEX1, Square, 4, 0);
            }

            IDirect3DDevice7_EndScene(Device);
            GetClientRect(Window, &Dest);
            Origin.x = 0; Origin.y = 0;
            ClientToScreen(Window, &Origin);
            OffsetRect(&Dest, Origin.x, Origin.y);
            IDirectDrawSurface7_Blt(Primary, &Dest, Target, NULL, DDBLT_WAIT, NULL);
            Frames += 1;
        } else {
            Sleep(50);
        }
    }

    if (Hal && Seconds != 0) {
        printf("%lu frames in %lu seconds\n", Frames, Seconds);
        fflush(stdout);
    }

    if (Device != NULL) IDirect3DDevice7_Release(Device);
    if (KeyTexture != NULL) IDirectDrawSurface7_Release(KeyTexture);
    if (Texture != NULL) IDirectDrawSurface7_Release(Texture);
    if (Depth != NULL) IDirectDrawSurface7_Release(Depth);
    if (Direct3D != NULL) IDirect3D7_Release(Direct3D);
    if (Target != NULL) IDirectDrawSurface7_Release(Target);
    if (Clipper != NULL) IDirectDrawClipper_Release(Clipper);
    if (Primary != NULL) IDirectDrawSurface7_Release(Primary);
    IDirectDraw7_Release(DirectDraw);
    return Failures != 0;
}

//
// ddtest d3d3hal: the HAL device through the interfaces of Direct3D 6 (IDirect3D3, IDirect3DDevice3,
// d3dim.dll), as programs of that time and before use it: a viewport object that clears, vertices of
// the fixed transformed format, a texture object of a surface, and the texture blending and filtering
// set by the render states of Direct3D 5.
//

static int
Direct3D3Test (
    HWND Window,
    DWORD Seconds
    )
{
    LPDIRECTDRAW DirectDraw1 = NULL;
    LPDIRECTDRAW4 DirectDraw = NULL;
    LPDIRECTDRAWSURFACE4 Primary = NULL, Target = NULL, Surface = NULL;
    LPDIRECTDRAWCLIPPER Clipper = NULL;
    LPDIRECT3D3 Direct3D = NULL;
    LPDIRECT3DDEVICE3 Device = NULL;
    LPDIRECT3DVIEWPORT3 View = NULL;
    LPDIRECT3DTEXTURE2 Texture = NULL;
    DDSURFACEDESC2 Desc;
    D3DVIEWPORT2 Viewport;
    D3DRECT Area;
    D3DTLVERTEX Vertex[4];
    HRESULT Result;
    RECT Dest;
    POINT Origin;
    DWORD End;
    MSG Message;
    int i;

    Result = DirectDrawCreate(NULL, &DirectDraw1, NULL);
    Check("DirectDrawCreate", Result);
    if (FAILED(Result)) {
        return 1;
    }

    Result = IDirectDraw_QueryInterface(DirectDraw1, &IID_IDirectDraw4, (VOID **)&DirectDraw);
    Check("QueryInterface(IID_IDirectDraw4)", Result);
    if (FAILED(Result)) {
        return 1;
    }

    Check("SetCooperativeLevel(DDSCL_NORMAL)", IDirectDraw4_SetCooperativeLevel(DirectDraw, Window, DDSCL_NORMAL));
    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS;
    Desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    Check("CreateSurface(primary)", IDirectDraw4_CreateSurface(DirectDraw, &Desc, &Primary, NULL));
    if (Primary != NULL && SUCCEEDED(IDirectDraw4_CreateClipper(DirectDraw, 0, &Clipper, NULL))) {
        IDirectDrawClipper_SetHWnd(Clipper, 0, Window);
        IDirectDrawSurface4_SetClipper(Primary, Clipper);
    }

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    Desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | DDSCAPS_SYSTEMMEMORY;
    Desc.dwWidth = 256; Desc.dwHeight = 256;
    Check("CreateSurface(256x256, 3D device)", IDirectDraw4_CreateSurface(DirectDraw, &Desc, &Target, NULL));

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    Desc.ddsCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_SYSTEMMEMORY;
    Desc.dwWidth = 2; Desc.dwHeight = 2;
    Desc.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
    Desc.ddpfPixelFormat.dwFlags = DDPF_RGB | DDPF_ALPHAPIXELS;
    Desc.ddpfPixelFormat.dwRGBBitCount = 32;
    Desc.ddpfPixelFormat.dwRBitMask = 0x00ff0000;
    Desc.ddpfPixelFormat.dwGBitMask = 0x0000ff00;
    Desc.ddpfPixelFormat.dwBBitMask = 0x000000ff;
    Desc.ddpfPixelFormat.dwRGBAlphaBitMask = 0xff000000;
    Result = IDirectDraw4_CreateSurface(DirectDraw, &Desc, &Surface, NULL);
    Check("CreateSurface(texture 2 x 2, 32 bits)", Result);
    if (SUCCEEDED(Result)) {
        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        if (SUCCEEDED(IDirectDrawSurface4_Lock(Surface, NULL, &Desc, DDLOCK_WAIT, NULL))) {
            DWORD *Row0 = (DWORD *)Desc.lpSurface, *Row1 = (DWORD *)((BYTE *)Desc.lpSurface + Desc.lPitch);

            Row0[0] = 0xffff0000; Row0[1] = 0xff00ff00;
            Row1[0] = 0xff0000ff; Row1[1] = 0xffffffff;
            IDirectDrawSurface4_Unlock(Surface, NULL);
        }

        Check("QueryInterface(IID_IDirect3DTexture2)",
              IDirectDrawSurface4_QueryInterface(Surface, &IID_IDirect3DTexture2, (VOID **)&Texture));
    }

    Result = IDirectDraw4_QueryInterface(DirectDraw, &IID_IDirect3D3, (VOID **)&Direct3D);
    Check("QueryInterface(IID_IDirect3D3)", Result);
    if (FAILED(Result) || Target == NULL) {
        printf("%d call(s) failed\n", Failures);
        return 1;
    }

    Result = IDirect3D3_CreateDevice(Direct3D, &IID_IDirect3DHALDevice, Target, &Device, NULL);
    Check("CreateDevice(HAL, IDirect3DDevice3)", Result);
    if (SUCCEEDED(Result)) {
        Check("CreateViewport", IDirect3D3_CreateViewport(Direct3D, &View, NULL));
        if (View != NULL) {
            Check("AddViewport", IDirect3DDevice3_AddViewport(Device, View));
            ZeroMemory(&Viewport, sizeof(Viewport));
            Viewport.dwSize = sizeof(Viewport);
            Viewport.dwWidth = 256; Viewport.dwHeight = 256;
            Viewport.dvClipX = -1.0f; Viewport.dvClipY = 1.0f;
            Viewport.dvClipWidth = 2.0f; Viewport.dvClipHeight = 2.0f;
            Viewport.dvMinZ = 0.0f; Viewport.dvMaxZ = 1.0f;
            Check("SetViewport2", IDirect3DViewport3_SetViewport2(View, &Viewport));
            Check("SetCurrentViewport", IDirect3DDevice3_SetCurrentViewport(Device, View));
            Area.x1 = 0; Area.y1 = 0; Area.x2 = 256; Area.y2 = 256;
            Check("Viewport Clear2(blue)", IDirect3DViewport3_Clear2(View, 1, &Area, D3DCLEAR_TARGET, 0x000000ff, 1.0f, 0));
        }

        ZeroMemory(Vertex, sizeof(Vertex));
        Vertex[0].sx = 128.0f; Vertex[0].sy = 20.0f;  Vertex[0].color = 0xffff0000;
        Vertex[1].sx = 236.0f; Vertex[1].sy = 236.0f; Vertex[1].color = 0xff00ff00;
        Vertex[2].sx = 20.0f;  Vertex[2].sy = 236.0f; Vertex[2].color = 0xff0000ff;
        for (i = 0; i < 3; i++) {
            Vertex[i].sz = 0.5f; Vertex[i].rhw = 1.0f;
        }

        Check("BeginScene", IDirect3DDevice3_BeginScene(Device));
        IDirect3DDevice3_SetRenderState(Device, D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
        IDirect3DDevice3_SetRenderState(Device, D3DRENDERSTATE_ZENABLE, FALSE);
        Check("DrawPrimitive(triangle, D3DTLVERTEX)",
              IDirect3DDevice3_DrawPrimitive(Device, D3DPT_TRIANGLELIST, D3DFVF_TLVERTEX, Vertex, 3, 0));
        if (Texture != NULL) {
            Check("SetTexture", IDirect3DDevice3_SetTexture(Device, 0, Texture));
            Check("SetRenderState(TEXTUREMAPBLEND, decal)",
                  IDirect3DDevice3_SetRenderState(Device, D3DRENDERSTATE_TEXTUREMAPBLEND, D3DTBLEND_DECAL));
            IDirect3DDevice3_SetRenderState(Device, D3DRENDERSTATE_TEXTUREMAG, D3DFILTER_NEAREST);
            IDirect3DDevice3_SetRenderState(Device, D3DRENDERSTATE_TEXTUREMIN, D3DFILTER_NEAREST);
            for (i = 0; i < 4; i++) {
                Vertex[i].sx = 192.0f + ((i & 1) ? 52.0f : 0.0f);
                Vertex[i].sy = 12.0f + ((i & 2) ? 52.0f : 0.0f);
                Vertex[i].sz = 0.25f; Vertex[i].rhw = 1.0f;
                Vertex[i].color = 0xffffffff; Vertex[i].specular = 0;
                Vertex[i].tu = (i & 1) ? 1.0f : 0.0f;
                Vertex[i].tv = (i & 2) ? 1.0f : 0.0f;
            }

            Check("DrawPrimitive(textured square)",
                  IDirect3DDevice3_DrawPrimitive(Device, D3DPT_TRIANGLESTRIP, D3DFVF_TLVERTEX, Vertex, 4, 0));
        }

        Check("EndScene", IDirect3DDevice3_EndScene(Device));

        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        Result = IDirectDrawSurface4_Lock(Target, NULL, &Desc, DDLOCK_WAIT | DDLOCK_READONLY, NULL);
        Check("Lock(target)", Result);
        if (SUCCEEDED(Result)) {
            Expect7("the clear", &Desc, 4, 250, 0x0000ff);
            Expect7("the top of the triangle (red)", &Desc, 128, 36, 0xff0000);
            Expect7("texel red", &Desc, 203, 23, 0xff0000);
            Expect7("texel green", &Desc, 232, 23, 0x00ff00);
            Expect7("texel blue", &Desc, 203, 52, 0x0000ff);
            Expect7("texel white", &Desc, 232, 52, 0xffffff);
            IDirectDrawSurface4_Unlock(Target, NULL);
        }
    }

    if (Primary != NULL && Target != NULL) {
        GetClientRect(Window, &Dest);
        Origin.x = 0; Origin.y = 0;
        ClientToScreen(Window, &Origin);
        OffsetRect(&Dest, Origin.x, Origin.y);
        Check("Blt(target to primary)", IDirectDrawSurface4_Blt(Primary, &Dest, Target, NULL, DDBLT_WAIT, NULL));
        WindowExpect(Window, "window: the clear", 4, 250, 0x0000ff);
        WindowExpect(Window, "window: texel red", 203, 23, 0xff0000);
        WindowExpect(Window, "window: texel green", 232, 23, 0x00ff00);
        WindowExpect(Window, "window: texel white", 232, 52, 0xffffff);
    }

    printf("%d call(s) failed\n", Failures);
    fflush(stdout);
    End = GetTickCount() + Seconds * 1000;
    while ((LONG)(End - GetTickCount()) > 0) {
        while (PeekMessage(&Message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&Message);
            DispatchMessage(&Message);
        }

        Sleep(50);
    }

    if (Texture != NULL) IDirect3DTexture2_Release(Texture);
    if (View != NULL) IDirect3DViewport3_Release(View);
    if (Device != NULL) IDirect3DDevice3_Release(Device);
    if (Direct3D != NULL) IDirect3D3_Release(Direct3D);
    if (Surface != NULL) IDirectDrawSurface4_Release(Surface);
    if (Target != NULL) IDirectDrawSurface4_Release(Target);
    if (Clipper != NULL) IDirectDrawClipper_Release(Clipper);
    if (Primary != NULL) IDirectDrawSurface4_Release(Primary);
    IDirectDraw4_Release(DirectDraw);
    IDirectDraw_Release(DirectDraw1);
    return Failures != 0;
}

//
// A fault: where, and where the modules of Direct3D lie, so that the address can be looked up in a map.
//

static LONG WINAPI
Fault (
    EXCEPTION_POINTERS *Info
    )
{
#if defined(_M_RISCV64)
#define Lr Ra
#endif
    static const char *Modules[] = { "ddtest.exe", "pixpd3d8.dll", "pixpgl.dll", "d3dim.dll", "d3dim700.dll", "d3d8.dll", "ddraw.dll", "opengl32.dll" };
    int i;

    printf("FAULT %08lx at %p, address %08lx; pc %08lx lr %08lx sp %08lx\n", Info->ExceptionRecord->ExceptionCode,
           Info->ExceptionRecord->ExceptionAddress,
           Info->ExceptionRecord->NumberParameters >= 2 ? (unsigned long)Info->ExceptionRecord->ExceptionInformation[1] : 0,
           Info->ContextRecord->Pc, Info->ContextRecord->Lr, Info->ContextRecord->Sp);
    for (i = 0; i < sizeof(Modules) / sizeof(Modules[0]); i++) {
        HMODULE Module = GetModuleHandleA(Modules[i]);
        if (Module != NULL) {
            printf("  %s at %p\n", Modules[i], (void *)Module);
        }
    }

    for (i = 0; i < 24; i++) {
        printf("  stack %08lx\n", ((unsigned long *)Info->ContextRecord->Sp)[i]);
    }

    fflush(stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}

int __cdecl
main (
    int argc,
    char **argv
    )
{
    LPDIRECTDRAW7 DirectDraw = NULL;
    LPDIRECTDRAWSURFACE7 Primary = NULL;
    LPDIRECTDRAWSURFACE7 Picture = NULL;
    LPDIRECTDRAWSURFACE7 Sprite = NULL;
    LPDIRECTDRAWCLIPPER Clipper = NULL;
    DDSURFACEDESC2 Desc;
    DDCAPS DriverCaps, HelCaps;
    DDCOLORKEY Key;
    DDBLTFX Effects;
    WNDCLASS Class;
    HWND Window;
    RECT Client, Dest, Source;
    POINT Origin;
    HRESULT Result;
    DWORD Seconds = argc > 1 ? (DWORD)atoi(argv[1]) : 20;
    DWORD End;
    DWORD x, y, BytesPerPixel;
    MSG Message;

    SetUnhandledExceptionFilter(Fault);
    setvbuf(stdout, NULL, _IONBF, 0);
    ZeroMemory(&Class, sizeof(Class));
    Class.lpfnWndProc = WindowProc;
    Class.hInstance = GetModuleHandle(NULL);
    Class.hCursor = LoadCursor(NULL, IDC_ARROW);
    Class.hbrBackground = (HBRUSH)GetStockObject(GRAY_BRUSH);
    Class.lpszClassName = TEXT("PiXPDdTest");
    RegisterClass(&Class);
    Window = CreateWindow(TEXT("PiXPDdTest"), TEXT("DirectDraw test"), WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                          300, 200, 520, 420, NULL, NULL, Class.hInstance, NULL);
    if (Window == NULL) {
        printf("no window: %lu\n", GetLastError());
        return 2;
    }

    UpdateWindow(Window);

    if (argc > 1 && lstrcmpiA(argv[1], "full") == 0) {
        return FullScreenTest(Window);
    }

    if (argc > 1 && lstrcmpiA(argv[1], "d3d") == 0) {
        return Direct3DTest(Window, 25, FALSE);
    }

    if (argc > 1 && lstrcmpiA(argv[1], "d3d3hal") == 0) {
        return Direct3D3Test(Window, argc > 2 ? atoi(argv[2]) : 5);
    }

    if (argc > 1 && lstrcmpiA(argv[1], "d3dhal") == 0) {
        return Direct3DTest(Window, argc > 2 ? atoi(argv[2]) : 10, TRUE);
    }

    if (argc > 1 && lstrcmpiA(argv[1], "d3d8") == 0) {
        return Direct3D8Test(Window, 25, FALSE);
    }

    if (argc > 1 && lstrcmpiA(argv[1], "d3d8hal") == 0) {
        return Direct3D8Test(Window, argc > 2 ? atoi(argv[2]) : 10, TRUE);
    }

    Result = DirectDrawCreateEx(NULL, (VOID **)&DirectDraw, &IID_IDirectDraw7, NULL);
    Check("DirectDrawCreateEx", Result);
    if (FAILED(Result)) {
        return 1;
    }

    ZeroMemory(&DriverCaps, sizeof(DriverCaps)); DriverCaps.dwSize = sizeof(DriverCaps);
    ZeroMemory(&HelCaps, sizeof(HelCaps)); HelCaps.dwSize = sizeof(HelCaps);
    Result = IDirectDraw7_GetCaps(DirectDraw, &DriverCaps, &HelCaps);
    Check("GetCaps", Result);
    printf("  driver: caps %08lx caps2 %08lx ckey %08lx fx %08lx surfaces %08lx\n",
           DriverCaps.dwCaps, DriverCaps.dwCaps2, DriverCaps.dwCKeyCaps, DriverCaps.dwFXCaps, DriverCaps.ddsCaps.dwCaps);
    printf("  HEL:    caps %08lx caps2 %08lx ckey %08lx fx %08lx surfaces %08lx\n",
           HelCaps.dwCaps, HelCaps.dwCaps2, HelCaps.dwCKeyCaps, HelCaps.dwFXCaps, HelCaps.ddsCaps.dwCaps);

    Check("SetCooperativeLevel(DDSCL_NORMAL)", IDirectDraw7_SetCooperativeLevel(DirectDraw, Window, DDSCL_NORMAL));

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS;
    Desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    Result = IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Primary, NULL);
    Check("CreateSurface(primary)", Result);
    if (FAILED(Result)) {
        return 1;
    }

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Check("GetSurfaceDesc(primary)", IDirectDrawSurface7_GetSurfaceDesc(Primary, &Desc));
    printf("  primary: %lu x %lu, %lu bits, masks %08lx %08lx %08lx, pitch %ld\n", Desc.dwWidth, Desc.dwHeight,
           Desc.ddpfPixelFormat.dwRGBBitCount, Desc.ddpfPixelFormat.dwRBitMask, Desc.ddpfPixelFormat.dwGBitMask,
           Desc.ddpfPixelFormat.dwBBitMask, Desc.lPitch);

    Check("CreateClipper", IDirectDraw7_CreateClipper(DirectDraw, 0, &Clipper, NULL));
    if (Clipper != NULL) {
        Check("Clipper::SetHWnd", IDirectDrawClipper_SetHWnd(Clipper, 0, Window));
        Check("SetClipper(primary)", IDirectDrawSurface7_SetClipper(Primary, Clipper));
    }

    //
    // A picture of 256 x 256 in system memory, written through Lock.
    //

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    Desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
    Desc.dwWidth = 256; Desc.dwHeight = 256;
    Result = IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Picture, NULL);
    Check("CreateSurface(256x256 system memory)", Result);
    if (SUCCEEDED(Result)) {
        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        Result = IDirectDrawSurface7_Lock(Picture, NULL, &Desc, DDLOCK_WAIT, NULL);
        Check("Lock(picture)", Result);
        if (SUCCEEDED(Result)) {
            BytesPerPixel = Desc.ddpfPixelFormat.dwRGBBitCount / 8;
            printf("  picture: %lu bits, pitch %ld, memory %p\n", Desc.ddpfPixelFormat.dwRGBBitCount, Desc.lPitch, Desc.lpSurface);
            for (y = 0; y < 256; y += 1) {
                BYTE *Row = (BYTE *)Desc.lpSurface + y * Desc.lPitch;

                for (x = 0; x < 256; x += 1) {
                    PutPixel(Row, x, BytesPerPixel, PixelOf(&Desc.ddpfPixelFormat, x, y, 255 - x));
                }
            }

            Check("Unlock(picture)", IDirectDrawSurface7_Unlock(Picture, NULL));
        }
    }

    //
    // A sprite of 64 x 64: magenta, a green square inside, magenta the colour key.
    //

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    Desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
    Desc.dwWidth = 64; Desc.dwHeight = 64;
    Result = IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Sprite, NULL);
    Check("CreateSurface(64x64 system memory)", Result);
    if (SUCCEEDED(Result)) {
        DWORD Magenta, Green;

        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        IDirectDrawSurface7_GetSurfaceDesc(Sprite, &Desc);
        Magenta = PixelOf(&Desc.ddpfPixelFormat, 255, 0, 255);
        Green = PixelOf(&Desc.ddpfPixelFormat, 0, 200, 0);

        ZeroMemory(&Effects, sizeof(Effects)); Effects.dwSize = sizeof(Effects);
        Effects.dwFillColor = Magenta;
        Check("Blt(colour fill, whole sprite)", IDirectDrawSurface7_Blt(Sprite, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &Effects));
        Effects.dwFillColor = Green;
        SetRect(&Dest, 12, 12, 52, 52);
        Check("Blt(colour fill, rectangle)", IDirectDrawSurface7_Blt(Sprite, &Dest, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &Effects));
        Effects.dwFillColor = Magenta;
        SetRect(&Dest, 24, 24, 40, 40);
        Check("Blt(colour fill, hole)", IDirectDrawSurface7_Blt(Sprite, &Dest, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &Effects));
        Key.dwColorSpaceLowValue = Magenta;
        Key.dwColorSpaceHighValue = Magenta;
        Check("SetColorKey(DDCKEY_SRCBLT)", IDirectDrawSurface7_SetColorKey(Sprite, DDCKEY_SRCBLT, &Key));
    }

    //
    // To the screen: the picture stretched over the client area, the sprite on it with its
    // colour key, and a square written into the primary surface itself.
    //

    GetClientRect(Window, &Client);
    Origin.x = 0; Origin.y = 0;
    ClientToScreen(Window, &Origin);
    Dest = Client;
    OffsetRect(&Dest, Origin.x, Origin.y);
    if (Picture != NULL) {
        Check("Blt(picture to primary, stretched)", IDirectDrawSurface7_Blt(Primary, &Dest, Picture, NULL, DDBLT_WAIT, NULL));
    }

    if (Sprite != NULL) {
        SetRect(&Source, 0, 0, 64, 64);
        SetRect(&Dest, Origin.x + 20, Origin.y + 20, Origin.x + 20 + 128, Origin.y + 20 + 128);
        Check("Blt(sprite to primary, colour key, x2)", IDirectDrawSurface7_Blt(Primary, &Dest, Sprite, &Source, DDBLT_KEYSRC | DDBLT_WAIT, NULL));
    }

    SetRect(&Dest, Origin.x + Client.right - 90, Origin.y + Client.bottom - 90, Origin.x + Client.right - 20, Origin.y + Client.bottom - 20);
    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Result = IDirectDrawSurface7_Lock(Primary, &Dest, &Desc, DDLOCK_WAIT, NULL);
    Check("Lock(primary, rectangle)", Result);
    if (SUCCEEDED(Result)) {
        DWORD White = PixelOf(&Desc.ddpfPixelFormat, 255, 255, 255);
        DWORD Width = Dest.right - Dest.left;
        DWORD Height = Dest.bottom - Dest.top;

        BytesPerPixel = Desc.ddpfPixelFormat.dwRGBBitCount / 8;
        printf("  primary locked: memory %p, pitch %ld\n", Desc.lpSurface, Desc.lPitch);
        for (y = 0; y < Height; y += 1) {
            BYTE *Row = (BYTE *)Desc.lpSurface + y * Desc.lPitch;

            for (x = 0; x < Width; x += 1) {
                BOOL Frame = (x < 4 || y < 4 || x >= Width - 4 || y >= Height - 4);

                PutPixel(Row, x, BytesPerPixel, Frame ? 0 : White);
            }
        }

        Check("Unlock(primary)", IDirectDrawSurface7_Unlock(Primary, &Dest));
    }

    Check("GetBltStatus(primary)", IDirectDrawSurface7_GetBltStatus(Primary, DDGBS_CANBLT));
    printf("%d call(s) failed\n", Failures);
    fflush(stdout);

    End = GetTickCount() + Seconds * 1000;
    while ((LONG)(End - GetTickCount()) > 0) {
        while (PeekMessage(&Message, NULL, 0, 0, PM_REMOVE)) {
            if (Message.message == WM_QUIT) {
                End = GetTickCount();
            }

            TranslateMessage(&Message);
            DispatchMessage(&Message);
        }

        Sleep(50);
    }

    if (Sprite != NULL) IDirectDrawSurface7_Release(Sprite);
    if (Picture != NULL) IDirectDrawSurface7_Release(Picture);
    if (Clipper != NULL) IDirectDrawClipper_Release(Clipper);
    if (Primary != NULL) IDirectDrawSurface7_Release(Primary);
    IDirectDraw7_Release(DirectDraw);
    return Failures != 0;
}
