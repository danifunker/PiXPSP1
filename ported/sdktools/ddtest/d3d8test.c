/*++

Module Name:

    d3d8test.c

Abstract:

    ddtest d3d8: Direct3D 8 on the reference rasterizer (d3dref8.dll, which d3d8.dll loads for
    D3DDEVTYPE_REF; there is no other device without a driver). The adapter and its mode are
    printed; a windowed device with a lockable back buffer; a clear to blue and one triangle with
    a red, a green and a blue corner; the back buffer is read (a corner must be the clear's blue,
    the middle of the triangle not) and presented to the window. A file of its own because the
    headers of Direct3D 8 and those of Direct3D 7 (ddtest.c) do not go into one.

--*/

#include <windows.h>
#include <stdio.h>
#include <d3d8.h>

typedef struct _TEST_VERTEX8 {
    float x, y, z, rhw;
    DWORD Colour;
} TEST_VERTEX8;

static int Failures8;

static void
Check8 (
    const char *What,
    HRESULT Result
    )
{
    printf("%-44s %s (0x%08lx)\n", What, SUCCEEDED(Result) ? "ok" : "FAILED", (unsigned long)Result);
    if (FAILED(Result)) {
        Failures8 += 1;
    }
}

int
Direct3D8Test (
    HWND Window,
    DWORD Seconds
    )
{
    IDirect3D8 *Direct3D;
    IDirect3DDevice8 *Device = NULL;
    IDirect3DSurface8 *Back = NULL;
    D3DADAPTER_IDENTIFIER8 Identifier;
    D3DDISPLAYMODE Mode;
    D3DPRESENT_PARAMETERS Present;
    D3DLOCKED_RECT Locked;
    TEST_VERTEX8 Triangle[3];
    HRESULT Result;
    DWORD End;
    MSG Message;

    Direct3D = Direct3DCreate8(D3D_SDK_VERSION);
    printf("%-44s %s\n", "Direct3DCreate8", Direct3D != NULL ? "ok" : "FAILED");
    if (Direct3D == NULL) {
        return 1;
    }

    printf("  adapters: %u\n", IDirect3D8_GetAdapterCount(Direct3D));
    ZeroMemory(&Identifier, sizeof(Identifier));
    if (SUCCEEDED(IDirect3D8_GetAdapterIdentifier(Direct3D, D3DADAPTER_DEFAULT, D3DENUM_NO_WHQL_LEVEL, &Identifier))) {
        printf("  adapter: %s (%s)\n", Identifier.Description, Identifier.Driver);
    }

    ZeroMemory(&Mode, sizeof(Mode));
    Result = IDirect3D8_GetAdapterDisplayMode(Direct3D, D3DADAPTER_DEFAULT, &Mode);
    Check8("GetAdapterDisplayMode", Result);
    printf("  mode: %u x %u, format %u\n", Mode.Width, Mode.Height, (unsigned)Mode.Format);

    ZeroMemory(&Present, sizeof(Present));
    Present.Windowed = TRUE;
    Present.SwapEffect = D3DSWAPEFFECT_COPY;
    Present.BackBufferFormat = Mode.Format;
    Present.BackBufferWidth = 256;
    Present.BackBufferHeight = 256;
    Present.BackBufferCount = 1;
    Present.hDeviceWindow = Window;
    Present.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
    Result = IDirect3D8_CreateDevice(Direct3D, D3DADAPTER_DEFAULT, D3DDEVTYPE_REF, Window,
                                     D3DCREATE_SOFTWARE_VERTEXPROCESSING, &Present, &Device);
    Check8("CreateDevice(D3DDEVTYPE_REF)", Result);
    if (SUCCEEDED(Result)) {
        Check8("Clear(blue)", IDirect3DDevice8_Clear(Device, 0, NULL, D3DCLEAR_TARGET, 0xff0000ff, 1.0f, 0));

        Triangle[0].x = 128.0f; Triangle[0].y = 20.0f;  Triangle[0].Colour = 0xffff0000;
        Triangle[1].x = 236.0f; Triangle[1].y = 236.0f; Triangle[1].Colour = 0xff00ff00;
        Triangle[2].x = 20.0f;  Triangle[2].y = 236.0f; Triangle[2].Colour = 0xff0000ff;
        Triangle[0].z = Triangle[1].z = Triangle[2].z = 0.5f;
        Triangle[0].rhw = Triangle[1].rhw = Triangle[2].rhw = 1.0f;

        Check8("BeginScene", IDirect3DDevice8_BeginScene(Device));
        Check8("SetVertexShader(XYZRHW | DIFFUSE)", IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZRHW | D3DFVF_DIFFUSE));
        Check8("DrawPrimitiveUP(one triangle)",
               IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLELIST, 1, Triangle, sizeof(TEST_VERTEX8)));
        Check8("EndScene", IDirect3DDevice8_EndScene(Device));

        Result = IDirect3DDevice8_GetBackBuffer(Device, 0, D3DBACKBUFFER_TYPE_MONO, &Back);
        Check8("GetBackBuffer", Result);
        if (SUCCEEDED(Result)) {
            Result = IDirect3DSurface8_LockRect(Back, &Locked, NULL, D3DLOCK_READONLY);
            Check8("LockRect(back buffer)", Result);
            if (SUCCEEDED(Result)) {
                DWORD Bytes = (Mode.Format == D3DFMT_R5G6B5 || Mode.Format == D3DFMT_X1R5G5B5) ? 2 : 4;
                DWORD Corner = 0, Middle = 0;

                CopyMemory(&Corner, (BYTE *)Locked.pBits + 4 * Locked.Pitch + 4 * Bytes, Bytes);
                CopyMemory(&Middle, (BYTE *)Locked.pBits + 160 * Locked.Pitch + 128 * Bytes, Bytes);
                IDirect3DSurface8_UnlockRect(Back);
                printf("  pixel at the corner %08lx, in the triangle %08lx\n", Corner, Middle);
                printf("%-44s %s\n", "the triangle was drawn", (Corner != Middle && Corner != 0) ? "ok" : "WRONG");
                if (Corner == Middle || Corner == 0) {
                    Failures8 += 1;
                }
            }

            IDirect3DSurface8_Release(Back);
        }

        Check8("Present", IDirect3DDevice8_Present(Device, NULL, NULL, NULL, NULL));
    }

    printf("%d call(s) failed\n", Failures8);
    fflush(stdout);
    End = GetTickCount() + Seconds * 1000;
    while ((LONG)(End - GetTickCount()) > 0) {
        while (PeekMessage(&Message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&Message);
            DispatchMessage(&Message);
        }

        if (Device != NULL) {
            IDirect3DDevice8_Present(Device, NULL, NULL, NULL, NULL);
        }

        Sleep(200);
    }

    if (Device != NULL) IDirect3DDevice8_Release(Device);
    IDirect3D8_Release(Direct3D);
    return Failures8 != 0;
}
