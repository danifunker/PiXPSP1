/*++

Module Name:

    ddtest.c

Abstract:

    ddtest [seconds]: exercises DirectDraw in a window and prints the result of each call.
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

static int Failures;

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
