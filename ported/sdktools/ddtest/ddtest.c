/*++

Module Name:

    ddtest.c

Abstract:

    ddtest [seconds | full | d3d | d3d8 | d3d8hal [seconds]]: exercises DirectDraw in a window (or full screen: see FullScreenTest) and prints the result of each call.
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

static int
Direct3DTest (
    HWND Window,
    DWORD Seconds
    )
{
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

    ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    Desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | DDSCAPS_SYSTEMMEMORY;
    Desc.dwWidth = 256; Desc.dwHeight = 256;
    Result = IDirectDraw7_CreateSurface(DirectDraw, &Desc, &Target, NULL);
    Check("CreateSurface(256x256, 3D device)", Result);

    Result = IDirectDraw7_QueryInterface(DirectDraw, &IID_IDirect3D7, (VOID **)&Direct3D);
    Check("QueryInterface(IID_IDirect3D7)", Result);
    if (FAILED(Result) || Target == NULL) {
        printf("%d call(s) failed\n", Failures);
        return 1;
    }

    Check("EnumDevices", IDirect3D7_EnumDevices(Direct3D, DeviceCallback, NULL));
    Result = IDirect3D7_CreateDevice(Direct3D, &IID_IDirect3DRGBDevice, Target, &Device);
    Check("CreateDevice(RGB)", Result);
    if (SUCCEEDED(Result)) {
        ZeroMemory(&Viewport, sizeof(Viewport));
        Viewport.dwWidth = 256; Viewport.dwHeight = 256;
        Viewport.dvMinZ = 0.0f; Viewport.dvMaxZ = 1.0f;
        Check("SetViewport", IDirect3DDevice7_SetViewport(Device, &Viewport));
        Check("Clear(blue)", IDirect3DDevice7_Clear(Device, 0, NULL, D3DCLEAR_TARGET, 0x000000ff, 1.0f, 0));

        Triangle[0].x = 128.0f; Triangle[0].y = 20.0f;  Triangle[0].Colour = 0x00ff0000;
        Triangle[1].x = 236.0f; Triangle[1].y = 236.0f; Triangle[1].Colour = 0x0000ff00;
        Triangle[2].x = 20.0f;  Triangle[2].y = 236.0f; Triangle[2].Colour = 0x000000ff;
        Triangle[0].z = Triangle[1].z = Triangle[2].z = 0.5f;
        Triangle[0].rhw = Triangle[1].rhw = Triangle[2].rhw = 1.0f;

        Check("BeginScene", IDirect3DDevice7_BeginScene(Device));
        Check("SetRenderState(shade mode, Gouraud)", IDirect3DDevice7_SetRenderState(Device, D3DRENDERSTATE_SHADEMODE, D3DSHADE_GOURAUD));
        Check("DrawPrimitive(one triangle)",
              IDirect3DDevice7_DrawPrimitive(Device, D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, Triangle, 3, 0));
        Check("EndScene", IDirect3DDevice7_EndScene(Device));

        ZeroMemory(&Desc, sizeof(Desc)); Desc.dwSize = sizeof(Desc);
        Result = IDirectDrawSurface7_Lock(Target, NULL, &Desc, DDLOCK_WAIT | DDLOCK_READONLY, NULL);
        Check("Lock(target)", Result);
        if (SUCCEEDED(Result)) {
            DWORD Bytes = Desc.ddpfPixelFormat.dwRGBBitCount / 8;
            DWORD Corner = 0, Middle = 0, Blue;

            CopyMemory(&Corner, (BYTE *)Desc.lpSurface + 4 * Desc.lPitch + 4 * Bytes, Bytes);
            CopyMemory(&Middle, (BYTE *)Desc.lpSurface + 160 * Desc.lPitch + 128 * Bytes, Bytes);
            IDirectDrawSurface7_Unlock(Target, NULL);
            Blue = PixelOf(&Desc.ddpfPixelFormat, 0, 0, 255);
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
        Check("Blt(target to primary)", IDirectDrawSurface7_Blt(Primary, &Dest, Target, NULL, DDBLT_WAIT, NULL));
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

    if (Device != NULL) IDirect3DDevice7_Release(Device);
    if (Direct3D != NULL) IDirect3D7_Release(Direct3D);
    if (Target != NULL) IDirectDrawSurface7_Release(Target);
    if (Clipper != NULL) IDirectDrawClipper_Release(Clipper);
    if (Primary != NULL) IDirectDrawSurface7_Release(Primary);
    IDirectDraw7_Release(DirectDraw);
    return Failures != 0;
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
        return Direct3DTest(Window, 25);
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
