/*++

Module Name:

    d3d8test.c

Abstract:

    ddtest d3d8: Direct3D 8 on the reference rasterizer (d3dref8.dll, which d3d8.dll loads for
    D3DDEVTYPE_REF). The adapter and its mode are printed; a windowed device with a lockable back
    buffer; a clear to blue and one triangle with a red, a green and a blue corner; the back buffer
    is read (a corner must be the clear's blue, the middle of the triangle not) and presented to
    the window.

    ddtest d3d8hal: the same on D3DDEVTYPE_HAL, which on this port is the device DLL pixpd3d8.dll
    (it draws with OpenGL; d3d8.dll gives it to who asks for the HAL), and more of it: a depth
    buffer, a square of vertices the run-time transforms with a 2 x 2 texture on it whose texels are
    looked for in the back buffer, a half transparent triangle over it, and then frames of a turning
    triangle for the seconds given, counted.

    A file of its own because the headers of Direct3D 8 and those of Direct3D 7 (ddtest.c) do not
    go into one.

--*/

#include <windows.h>
#include <stdio.h>
#include <math.h>
#include <d3d8.h>

typedef struct _TEST_VERTEX8 {
    float x, y, z, rhw;
    DWORD Colour;
} TEST_VERTEX8;

typedef struct _TEX_VERTEX8 {
    float x, y, z;
    float u, v;
} TEX_VERTEX8;

typedef struct _CUBE_VERTEX8 {
    float x, y, z;
    float u, v, w;
} CUBE_VERTEX8;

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

//
// A pixel of the back buffer as 0xRRGGBB
//

static DWORD
Pixel8 (
    const D3DLOCKED_RECT *Locked,
    D3DFORMAT Format,
    int x,
    int y
    )
{
    const BYTE *Row = (const BYTE *)Locked->pBits + y * Locked->Pitch;
    DWORD Value;

    if (Format == D3DFMT_R5G6B5) {
        Value = *(const WORD *)(Row + x * 2);
        return (((Value >> 11) & 31) * 255 / 31) << 16 | (((Value >> 5) & 63) * 255 / 63) << 8 | ((Value & 31) * 255 / 31);
    }

    if (Format == D3DFMT_X1R5G5B5) {
        Value = *(const WORD *)(Row + x * 2);
        return (((Value >> 10) & 31) * 255 / 31) << 16 | (((Value >> 5) & 31) * 255 / 31) << 8 | ((Value & 31) * 255 / 31);
    }

    return *(const DWORD *)(Row + x * 4) & 0x00ffffff;
}

static BOOL
Near8 (
    DWORD Pixel,
    DWORD Wanted
    )
{
    int i;

    for (i = 0; i < 24; i += 8) {
        int Difference = (int)((Pixel >> i) & 255) - (int)((Wanted >> i) & 255);
        if (Difference < -24 || Difference > 24) {
            return FALSE;
        }
    }

    return TRUE;
}

static int PixelShaders8;

static void
Expect8 (
    const char *What,
    const D3DLOCKED_RECT *Locked,
    D3DFORMAT Format,
    int x,
    int y,
    DWORD Wanted
    )
{
    DWORD Pixel = Pixel8(Locked, Format, x, y);
    BOOL Good = Near8(Pixel, Wanted);

    printf("  %-34s (%3d,%3d) %06lx, wanted %06lx  %s\n", What, x, y, Pixel, Wanted, Good ? "ok" : "WRONG");
    if (!Good) {
        Failures8 += 1;
    }
}

int
Direct3D8Test (
    HWND Window,
    DWORD Seconds,
    BOOL Hal
    )
{
    IDirect3D8 *Direct3D;
    IDirect3DDevice8 *Device = NULL;
    IDirect3DSurface8 *Back = NULL;
    IDirect3DTexture8 *Texture = NULL;
    IDirect3DTexture8 *Compressed = NULL;
    IDirect3DCubeTexture8 *Cube = NULL;
    D3DADAPTER_IDENTIFIER8 Identifier;
    D3DDISPLAYMODE Mode;
    D3DPRESENT_PARAMETERS Present;
    D3DLOCKED_RECT Locked;
    D3DCAPS8 Caps;
    D3DMATRIX Identity;
    TEST_VERTEX8 Triangle[3];
    TEX_VERTEX8 Square[4];
    TEX_VERTEX8 Block[4];
    CUBE_VERTEX8 Side[4];
    int Face;
    HRESULT Result;
    DWORD End, Start, Frames;
    MSG Message;
    int i;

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

    if (Hal) {
        ZeroMemory(&Caps, sizeof(Caps));
        Result = IDirect3D8_GetDeviceCaps(Direct3D, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &Caps);
        Check8("GetDeviceCaps(D3DDEVTYPE_HAL)", Result);
        printf("  device type %u, DevCaps %08lx, %lu texture stages, textures to %lu x %lu\n", (unsigned)Caps.DeviceType,
               Caps.DevCaps, Caps.MaxTextureBlendStages, Caps.MaxTextureWidth, Caps.MaxTextureHeight);
        Check8("CheckDeviceType(HAL, windowed)",
               IDirect3D8_CheckDeviceType(Direct3D, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, Mode.Format, Mode.Format, TRUE));
        Check8("CheckDeviceFormat(texture A8R8G8B8)",
               IDirect3D8_CheckDeviceFormat(Direct3D, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, Mode.Format, 0,
                                            D3DRTYPE_TEXTURE, D3DFMT_A8R8G8B8));
        Check8("CheckDeviceFormat(depth D16)",
               IDirect3D8_CheckDeviceFormat(Direct3D, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, Mode.Format,
                                            D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, D3DFMT_D16));
    }

    ZeroMemory(&Present, sizeof(Present));
    Present.Windowed = TRUE;
    Present.SwapEffect = D3DSWAPEFFECT_COPY;
    Present.BackBufferFormat = Mode.Format;
    Present.BackBufferWidth = 256;
    Present.BackBufferHeight = 256;
    Present.BackBufferCount = 1;
    Present.hDeviceWindow = Window;
    Present.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
    if (Hal) {
        Present.EnableAutoDepthStencil = TRUE;
        Present.AutoDepthStencilFormat = D3DFMT_D16;
    }

    Result = IDirect3D8_CreateDevice(Direct3D, D3DADAPTER_DEFAULT, Hal ? D3DDEVTYPE_HAL : D3DDEVTYPE_REF, Window,
                                     D3DCREATE_SOFTWARE_VERTEXPROCESSING, &Present, &Device);
    Check8(Hal ? "CreateDevice(D3DDEVTYPE_HAL)" : "CreateDevice(D3DDEVTYPE_REF)", Result);
    if (SUCCEEDED(Result)) {
        Check8("Clear(blue)", IDirect3DDevice8_Clear(Device, 0, NULL, D3DCLEAR_TARGET | (Hal ? D3DCLEAR_ZBUFFER : 0),
                                                     0xff0000ff, 1.0f, 0));

        Triangle[0].x = 128.0f; Triangle[0].y = 20.0f;  Triangle[0].Colour = 0xffff0000;
        Triangle[1].x = 236.0f; Triangle[1].y = 236.0f; Triangle[1].Colour = 0xff00ff00;
        Triangle[2].x = 20.0f;  Triangle[2].y = 236.0f; Triangle[2].Colour = 0xff0000ff;
        Triangle[0].z = Triangle[1].z = Triangle[2].z = 0.5f;
        Triangle[0].rhw = Triangle[1].rhw = Triangle[2].rhw = 1.0f;

        Check8("BeginScene", IDirect3DDevice8_BeginScene(Device));
        Check8("SetVertexShader(XYZRHW | DIFFUSE)", IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZRHW | D3DFVF_DIFFUSE));
        Check8("DrawPrimitiveUP(one triangle)",
               IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLELIST, 1, Triangle, sizeof(TEST_VERTEX8)));

        if (Hal) {
            //
            // A square at the upper right, of vertices the run-time transforms (nothing but the
            // identity), with a texture of four texels: red and green above, blue and white below.
            //

            Result = IDirect3DDevice8_CreateTexture(Device, 2, 2, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &Texture);
            Check8("CreateTexture(2 x 2, A8R8G8B8, managed)", Result);
            if (SUCCEEDED(Result)) {
                Result = IDirect3DTexture8_LockRect(Texture, 0, &Locked, NULL, 0);
                Check8("LockRect(texture)", Result);
                if (SUCCEEDED(Result)) {
                    DWORD *Row0 = (DWORD *)Locked.pBits;
                    DWORD *Row1 = (DWORD *)((BYTE *)Locked.pBits + Locked.Pitch);

                    Row0[0] = 0xffff0000; Row0[1] = 0xff00ff00;
                    Row1[0] = 0xff0000ff; Row1[1] = 0xffffffff;
                    IDirect3DTexture8_UnlockRect(Texture, 0);
                }

                ZeroMemory(&Identity, sizeof(Identity));
                Identity.m[0][0] = Identity.m[1][1] = Identity.m[2][2] = Identity.m[3][3] = 1.0f;
                IDirect3DDevice8_SetTransform(Device, D3DTS_WORLD, &Identity);
                IDirect3DDevice8_SetTransform(Device, D3DTS_VIEW, &Identity);
                IDirect3DDevice8_SetTransform(Device, D3DTS_PROJECTION, &Identity);
                IDirect3DDevice8_SetRenderState(Device, D3DRS_LIGHTING, FALSE);
                IDirect3DDevice8_SetRenderState(Device, D3DRS_CULLMODE, D3DCULL_NONE);
                IDirect3DDevice8_SetRenderState(Device, D3DRS_ZENABLE, D3DZB_TRUE);
                Check8("SetTexture", IDirect3DDevice8_SetTexture(Device, 0, (IDirect3DBaseTexture8 *)Texture));
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_MINFILTER, D3DTEXF_POINT);

                Square[0].x = 0.5f; Square[0].y = 0.9f; Square[0].u = 0.0f; Square[0].v = 0.0f;
                Square[1].x = 0.9f; Square[1].y = 0.9f; Square[1].u = 1.0f; Square[1].v = 0.0f;
                Square[2].x = 0.5f; Square[2].y = 0.5f; Square[2].u = 0.0f; Square[2].v = 1.0f;
                Square[3].x = 0.9f; Square[3].y = 0.5f; Square[3].u = 1.0f; Square[3].v = 1.0f;
                Square[0].z = Square[1].z = Square[2].z = Square[3].z = 0.25f;
                Check8("SetVertexShader(XYZ | TEX1)", IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZ | D3DFVF_TEX1));
                Check8("DrawPrimitiveUP(textured square)",
                       IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLESTRIP, 2, Square, sizeof(TEX_VERTEX8)));

                //
                // Behind the square (the depth test must keep it out of the square) and half
                // transparent over the clear: a white triangle at the upper left and into the square.
                //

                IDirect3DDevice8_SetTexture(Device, 0, NULL);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
                IDirect3DDevice8_SetRenderState(Device, D3DRS_ALPHABLENDENABLE, TRUE);
                IDirect3DDevice8_SetRenderState(Device, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                IDirect3DDevice8_SetRenderState(Device, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
                Triangle[0].x = 8.0f;   Triangle[0].y = 8.0f;
                Triangle[1].x = 230.0f; Triangle[1].y = 8.0f;
                Triangle[2].x = 8.0f;   Triangle[2].y = 60.0f;
                Triangle[0].z = Triangle[1].z = Triangle[2].z = 0.75f;
                Triangle[0].Colour = Triangle[1].Colour = Triangle[2].Colour = 0x80ffffff;
                IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
                Check8("DrawPrimitiveUP(blended triangle)",
                       IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLELIST, 1, Triangle, sizeof(TEST_VERTEX8)));
                IDirect3DDevice8_SetRenderState(Device, D3DRS_ALPHABLENDENABLE, FALSE);

                //
                // A compressed texture (DXT1) of one block, red in its upper half and blue in its
                // lower, on a square at the lower left.
                //

                Check8("CheckDeviceFormat(texture DXT1)",
                       IDirect3D8_CheckDeviceFormat(Direct3D, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, Mode.Format, 0,
                                                    D3DRTYPE_TEXTURE, D3DFMT_DXT1));
                Result = IDirect3DDevice8_CreateTexture(Device, 4, 4, 1, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, &Compressed);
                Check8("CreateTexture(4 x 4, DXT1, managed)", Result);
                if (SUCCEEDED(Result)) {
                    Result = IDirect3DTexture8_LockRect(Compressed, 0, &Locked, NULL, 0);
                    Check8("LockRect(DXT1 texture)", Result);
                    if (SUCCEEDED(Result)) {
                        static const BYTE OneBlock[8] = { 0x00, 0xf8, 0x1f, 0x00, 0x00, 0x00, 0x55, 0x55 };

                        CopyMemory(Locked.pBits, OneBlock, sizeof(OneBlock));
                        IDirect3DTexture8_UnlockRect(Compressed, 0);
                    }

                    IDirect3DDevice8_SetTexture(Device, 0, (IDirect3DBaseTexture8 *)Compressed);
                    IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
                    IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
                    IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
                    Block[0].x = -0.9f; Block[0].y = -0.5f; Block[0].u = 0.0f; Block[0].v = 0.0f;
                    Block[1].x = -0.5f; Block[1].y = -0.5f; Block[1].u = 1.0f; Block[1].v = 0.0f;
                    Block[2].x = -0.9f; Block[2].y = -0.9f; Block[2].u = 0.0f; Block[2].v = 1.0f;
                    Block[3].x = -0.5f; Block[3].y = -0.9f; Block[3].u = 1.0f; Block[3].v = 1.0f;
                    Block[0].z = Block[1].z = Block[2].z = Block[3].z = 0.25f;
                    IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZ | D3DFVF_TEX1);
                    Check8("DrawPrimitiveUP(DXT1 square)",
                           IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLESTRIP, 2, Block, sizeof(TEX_VERTEX8)));
                    IDirect3DDevice8_SetTexture(Device, 0, NULL);
                }

                //
                // A cube texture of one texel a face, each face its colour; two squares at the lower
                // right whose vertices all look along +x (yellow) and along -y (cyan).
                //

                Result = IDirect3DDevice8_CreateCubeTexture(Device, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &Cube);
                Check8("CreateCubeTexture(1, A8R8G8B8, managed)", Result);
                if (SUCCEEDED(Result)) {
                    static const DWORD FaceColour[6] = { 0xffffff00, 0xffff00ff, 0xffffffff, 0xff00ffff, 0xff808080, 0xff000000 };

                    for (Face = 0; Face < 6; Face++) {
                        Result = IDirect3DCubeTexture8_LockRect(Cube, (D3DCUBEMAP_FACES)Face, 0, &Locked, NULL, 0);
                        if (SUCCEEDED(Result)) {
                            *(DWORD *)Locked.pBits = FaceColour[Face];
                            IDirect3DCubeTexture8_UnlockRect(Cube, (D3DCUBEMAP_FACES)Face, 0);
                        } else {
                            Check8("LockRect(cube face)", Result);
                        }
                    }

                    IDirect3DDevice8_SetTexture(Device, 0, (IDirect3DBaseTexture8 *)Cube);
                    IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
                    IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
                    IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
                    IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZ | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0));
                    for (Face = 0; Face < 2; Face++) {
                        float Left = Face == 0 ? 0.5f : 0.75f;

                        Side[0].x = Left;        Side[0].y = -0.7f;
                        Side[1].x = Left + 0.2f; Side[1].y = -0.7f;
                        Side[2].x = Left;        Side[2].y = -0.9f;
                        Side[3].x = Left + 0.2f; Side[3].y = -0.9f;
                        for (i = 0; i < 4; i++) {
                            Side[i].z = 0.25f;
                            Side[i].u = Face == 0 ? 1.0f : 0.0f;
                            Side[i].v = Face == 0 ? 0.0f : -1.0f;
                            Side[i].w = 0.0f;
                        }

                        Check8(Face == 0 ? "DrawPrimitiveUP(cube texture, +x)" : "DrawPrimitiveUP(cube texture, -y)",
                               IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLESTRIP, 2, Side, sizeof(CUBE_VERTEX8)));
                    }

                    IDirect3DDevice8_SetTexture(Device, 0, NULL);
                }
            }
        }

        if (Hal && Texture != NULL) {
            //
            // Pixel shaders, at the left edge. The first looks the texture of four texels up and
            // multiplies it by a constant the program sets (yellow: blue goes, white becomes
            // yellow). The second takes a constant it defines itself through a source modifier
            // (1 - r1) into the colour while an instruction issued with it writes the alpha.
            //
            //      ps.1.1                          ps.1.1
            //      tex t0                          def c1, 0.25, 0.5, 0.75, 1.0
            //      mul r0, t0, c0                  mov r1, c1
            //                                      mov r0.rgb, 1 - r1
            //                                    + mov r0.a, r1.b
            //

            static const DWORD ShaderA[] = {
                0xFFFF0101,
                D3DSIO_TEX, 0xB00F0000,
                D3DSIO_MUL, 0x800F0000, 0xB0E40000, 0xA0E40000,
                0x0000FFFF
            };
            static const DWORD ShaderB[] = {
                0xFFFF0101,
                D3DSIO_DEF, 0xA00F0001, 0x3E800000, 0x3F000000, 0x3F400000, 0x3F800000,
                D3DSIO_MOV, 0x800F0001, 0xA0E40001,
                D3DSIO_MOV, 0x80070000, 0x86E40001,
                D3DSIO_MOV | D3DSI_COISSUE, 0x80080000, 0x80AA0001,
                0x0000FFFF
            };
            static const float Yellow[4] = { 1.0f, 1.0f, 0.0f, 1.0f };
            DWORD ShaderHandle[2] = { 0, 0 };
            int Which;

            IDirect3DDevice8_SetTexture(Device, 0, (IDirect3DBaseTexture8 *)Texture);
            IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZ | D3DFVF_TEX1);
            for (Which = 0; Which < 2; Which++) {
                float Top = Which == 0 ? 0.22f : -0.09f;

                Result = IDirect3DDevice8_CreatePixelShader(Device, Which == 0 ? ShaderA : ShaderB, &ShaderHandle[Which]);
                Check8(Which == 0 ? "CreatePixelShader(tex t0; mul r0, t0, c0)" : "CreatePixelShader(def, 1 - r1, + mov)", Result);
                if (FAILED(Result)) {
                    continue;
                }

                Check8("SetPixelShader", IDirect3DDevice8_SetPixelShader(Device, ShaderHandle[Which]));
                Check8("SetPixelShaderConstant(c0, yellow)", IDirect3DDevice8_SetPixelShaderConstant(Device, 0, Yellow, 1));
                Square[0].x = -0.95f; Square[0].y = Top;         Square[0].u = 0.0f; Square[0].v = 0.0f;
                Square[1].x = -0.70f; Square[1].y = Top;         Square[1].u = 1.0f; Square[1].v = 0.0f;
                Square[2].x = -0.95f; Square[2].y = Top - 0.25f; Square[2].u = 0.0f; Square[2].v = 1.0f;
                Square[3].x = -0.70f; Square[3].y = Top - 0.25f; Square[3].u = 1.0f; Square[3].v = 1.0f;
                Square[0].z = Square[1].z = Square[2].z = Square[3].z = 0.25f;
                Check8("DrawPrimitiveUP(square, pixel shader)",
                       IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLESTRIP, 2, Square, sizeof(TEX_VERTEX8)));
                PixelShaders8 += 1;
            }

            IDirect3DDevice8_SetPixelShader(Device, 0);
            for (Which = 0; Which < 2; Which++) {
                if (ShaderHandle[Which] != 0) {
                    IDirect3DDevice8_DeletePixelShader(Device, ShaderHandle[Which]);
                }
            }

            IDirect3DDevice8_SetTexture(Device, 0, NULL);
        }

        Check8("EndScene", IDirect3DDevice8_EndScene(Device));

        Result = IDirect3DDevice8_GetBackBuffer(Device, 0, D3DBACKBUFFER_TYPE_MONO, &Back);
        Check8("GetBackBuffer", Result);
        if (SUCCEEDED(Result)) {
            Result = IDirect3DSurface8_LockRect(Back, &Locked, NULL, D3DLOCK_READONLY);
            Check8("LockRect(back buffer)", Result);
            if (SUCCEEDED(Result)) {
                DWORD Corner = Pixel8(&Locked, Mode.Format, 4, 250);
                DWORD Middle = Pixel8(&Locked, Mode.Format, 128, 160);

                printf("  pixel at the corner %06lx, in the triangle %06lx\n", Corner, Middle);
                printf("%-44s %s\n", "the triangle was drawn", (Corner != Middle && Corner != 0) ? "ok" : "WRONG");
                if (Corner == Middle || Corner == 0) {
                    Failures8 += 1;
                }

                if (Hal) {
                    Expect8("the clear", &Locked, Mode.Format, 4, 250, 0x0000ff);
                    Expect8("the top of the triangle (red)", &Locked, Mode.Format, 128, 36, 0xff0000);
                    Expect8("texel red", &Locked, Mode.Format, 203, 23, 0xff0000);
                    Expect8("texel green", &Locked, Mode.Format, 232, 23, 0x00ff00);
                    Expect8("texel blue", &Locked, Mode.Format, 203, 52, 0x0000ff);
                    Expect8("texel white", &Locked, Mode.Format, 232, 52, 0xffffff);
                    Expect8("white, half, over the clear", &Locked, Mode.Format, 30, 14, 0x8080ff);
                    Expect8("the square before the triangle", &Locked, Mode.Format, 200, 14, 0xff0000);
                    Expect8("DXT1, the upper half (red)", &Locked, Mode.Format, 38, 200, 0xff0000);
                    Expect8("DXT1, the lower half (blue)", &Locked, Mode.Format, 38, 235, 0x0000ff);
                    Expect8("cube texture, +x (yellow)", &Locked, Mode.Format, 205, 230, 0xffff00);
                    Expect8("cube texture, -y (cyan)", &Locked, Mode.Format, 237, 230, 0x00ffff);
                    if (PixelShaders8 == 2) {
                        Expect8("pixel shader: red by yellow", &Locked, Mode.Format, 14, 108, 0xff0000);
                        Expect8("pixel shader: green by yellow", &Locked, Mode.Format, 30, 108, 0x00ff00);
                        Expect8("pixel shader: blue by yellow", &Locked, Mode.Format, 14, 124, 0x000000);
                        Expect8("pixel shader: white by yellow", &Locked, Mode.Format, 30, 124, 0xffff00);
                        Expect8("pixel shader: 1 - (.25 .5 .75)", &Locked, Mode.Format, 22, 156, 0xbf8040);
                    }
                }

                IDirect3DSurface8_UnlockRect(Back);
            }

            IDirect3DSurface8_Release(Back);
        }

        Check8("Present", IDirect3DDevice8_Present(Device, NULL, NULL, NULL, NULL));

        //
        // What the window shows after the presentation (the device of the port shows the frame
        // itself, by OpenGL, without the memory of the back buffer): the same picture, stretched
        // to the window.
        //

        if (Hal) {
            static const struct { const char *What; int x, y; DWORD Wanted; } Shown[] = {
                { "window: the clear", 4, 250, 0x0000ff },
                { "window: texel red", 203, 23, 0xff0000 },
                { "window: texel green", 232, 23, 0x00ff00 },
                { "window: texel white", 232, 52, 0xffffff },
                { "window: DXT1, the lower half", 38, 235, 0x0000ff },
            };
            RECT Client;
            HDC Dc = GetDC(Window);
            int i;

            GdiFlush();
            GetClientRect(Window, &Client);
            for (i = 0; i < (int)(sizeof(Shown) / sizeof(Shown[0])); i++) {
                int x = Shown[i].x * Client.right / 256, y = Shown[i].y * Client.bottom / 256;
                COLORREF Color = GetPixel(Dc, x, y);
                DWORD Pixel = (GetRValue(Color) << 16) | (GetGValue(Color) << 8) | GetBValue(Color);
                BOOL Good = Color != CLR_INVALID && Near8(Pixel, Shown[i].Wanted);

                printf("  %-34s (%3d,%3d) %06lx, wanted %06lx  %s\n", Shown[i].What, x, y, Pixel, Shown[i].Wanted,
                       Good ? "ok" : "WRONG");
                if (!Good) {
                    Failures8 += 1;
                }
            }

            ReleaseDC(Window, Dc);
        }
    }

    printf("%d call(s) failed\n", Failures8);
    fflush(stdout);

    //
    // The seconds given: the picture kept on the window, or (the HAL) frames of a turning
    // triangle with the textured square, as many as there are.
    //

    Start = GetTickCount();
    End = Start + Seconds * 1000;
    Frames = 0;
    while ((LONG)(End - GetTickCount()) > 0) {
        while (PeekMessage(&Message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&Message);
            DispatchMessage(&Message);
        }

        if (Device != NULL && Hal) {
            float Angle = (GetTickCount() - Start) * 0.002f;

            IDirect3DDevice8_Clear(Device, 0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff203040, 1.0f, 0);
            IDirect3DDevice8_BeginScene(Device);
            for (i = 0; i < 3; i++) {
                Triangle[i].x = 128.0f + 100.0f * (float)cos(Angle + i * 2.0944f);
                Triangle[i].y = 128.0f + 100.0f * (float)sin(Angle + i * 2.0944f);
                Triangle[i].z = 0.5f;
                Triangle[i].Colour = i == 0 ? 0xffff0000 : i == 1 ? 0xff00ff00 : 0xff0000ff;
            }

            IDirect3DDevice8_SetTexture(Device, 0, NULL);
            IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
            IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
            IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLELIST, 1, Triangle, sizeof(TEST_VERTEX8));
            if (Texture != NULL) {
                IDirect3DDevice8_SetTexture(Device, 0, (IDirect3DBaseTexture8 *)Texture);
                IDirect3DDevice8_SetTextureStageState(Device, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
                IDirect3DDevice8_SetVertexShader(Device, D3DFVF_XYZ | D3DFVF_TEX1);
                IDirect3DDevice8_DrawPrimitiveUP(Device, D3DPT_TRIANGLESTRIP, 2, Square, sizeof(TEX_VERTEX8));
            }

            IDirect3DDevice8_EndScene(Device);
            IDirect3DDevice8_Present(Device, NULL, NULL, NULL, NULL);
            Frames += 1;
        } else {
            if (Device != NULL) {
                IDirect3DDevice8_Present(Device, NULL, NULL, NULL, NULL);
            }

            Sleep(200);
        }
    }

    if (Hal && Seconds != 0) {
        printf("%lu frames in %lu seconds\n", Frames, Seconds);
        fflush(stdout);
    }

    if (Cube != NULL) IDirect3DCubeTexture8_Release(Cube);
    if (Compressed != NULL) IDirect3DTexture8_Release(Compressed);
    if (Texture != NULL) IDirect3DTexture8_Release(Texture);
    if (Device != NULL) IDirect3DDevice8_Release(Device);
    IDirect3D8_Release(Direct3D);
    return Failures8 != 0;
}
