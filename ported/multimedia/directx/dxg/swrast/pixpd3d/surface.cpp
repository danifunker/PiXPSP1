// pixpd3d8.dll: surfaces. The run-time asks the device for the memory of the surfaces it calls video
// memory or driver managed (back buffers, depth buffers, textures of the default and managed pools,
// vertex and index buffers: CreateSurface), tells it of every surface and its handle (CreateSurfaceEx),
// and asks before it reads or writes one of the device's (Lock). The device keeps each in plain memory,
// which is what the run-time presents a back buffer from, and beside it an OpenGL texture that is
// brought up to date from the memory before it is drawn with, and read back after it was drawn to.
#include "pch.h"
#include "pixpd3d.h"

#define SURF_MAGIC 0x50495853   // 'PIXS'

struct SURFX : SURF {
    DWORD Magic;
};

static const PIXFMT g_Pixfmt[] = {
    { D3DFMT_X8R8G8B8, 4, GL_RGB8,              GL_BGRA,            GL_UNSIGNED_BYTE },
    { D3DFMT_A8R8G8B8, 4, GL_RGBA8,             GL_BGRA,            GL_UNSIGNED_BYTE },
    { D3DFMT_R5G6B5,   2, GL_RGB8,              GL_RGB,             GL_UNSIGNED_SHORT_5_6_5 },
    { D3DFMT_X1R5G5B5, 2, GL_RGB8,              GL_BGRA,            GL_UNSIGNED_SHORT_1_5_5_5_REV },
    { D3DFMT_A1R5G5B5, 2, GL_RGB5_A1,           GL_BGRA,            GL_UNSIGNED_SHORT_1_5_5_5_REV },
    { D3DFMT_A4R4G4B4, 2, GL_RGBA4,             GL_BGRA,            GL_UNSIGNED_SHORT_4_4_4_4_REV },
    { D3DFMT_R8G8B8,   3, GL_RGB8,              GL_BGR,             GL_UNSIGNED_BYTE },
    { D3DFMT_A8,       1, GL_ALPHA8,            GL_ALPHA,           GL_UNSIGNED_BYTE },
    { D3DFMT_L8,       1, GL_LUMINANCE8,        GL_LUMINANCE,       GL_UNSIGNED_BYTE },
    { D3DFMT_A8L8,     2, GL_LUMINANCE8_ALPHA8, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE },
    { D3DFMT_DXT1,     8, GL_RGBA8,             GL_BGRA,            GL_UNSIGNED_BYTE, 1 },
    { D3DFMT_DXT2,    16, GL_RGBA8,             GL_BGRA,            GL_UNSIGNED_BYTE, 3 },
    { D3DFMT_DXT3,    16, GL_RGBA8,             GL_BGRA,            GL_UNSIGNED_BYTE, 3 },
    { D3DFMT_DXT4,    16, GL_RGBA8,             GL_BGRA,            GL_UNSIGNED_BYTE, 5 },
    { D3DFMT_DXT5,    16, GL_RGBA8,             GL_BGRA,            GL_UNSIGNED_BYTE, 5 },
    { D3DFMT_D16,      2, 0, 0, 0 },
    { D3DFMT_D24S8,    4, 0, 0, 0 },
    { D3DFMT_D24X8,    4, 0, 0, 0 },
};

static const PIXFMT *FormatByCode(D3DFORMAT Format)
{
    for (UINT i = 0; i < sizeof(g_Pixfmt) / sizeof(g_Pixfmt[0]); i++) {
        if (g_Pixfmt[i].Format == Format) {
            return &g_Pixfmt[i];
        }
    }
    return NULL;
}

// The pixel format of a surface comes as DirectDraw's structure: the Direct3D 8 format in dwFourCC, or
// the masks of the formats DirectDraw always had.
const PIXFMT *FormatOf(const DDPIXELFORMAT *Pf)
{
    if (Pf->dwFlags & (DDPF_D3DFORMAT | DDPF_FOURCC)) {
        return FormatByCode((D3DFORMAT)Pf->dwFourCC);
    }
    if (Pf->dwFlags & DDPF_ZBUFFER) {
        if (Pf->dwZBufferBitDepth == 16) {
            return FormatByCode(D3DFMT_D16);
        }
        return FormatByCode((Pf->dwFlags & DDPF_STENCILBUFFER) ? D3DFMT_D24S8 : D3DFMT_D24X8);
    }
    if (Pf->dwFlags & DDPF_LUMINANCE) {
        return FormatByCode(Pf->dwLuminanceBitCount == 16 ? D3DFMT_A8L8 : D3DFMT_L8);
    }
    if (Pf->dwFlags & DDPF_ALPHA) {
        return FormatByCode(D3DFMT_A8);
    }
    if (Pf->dwFlags & DDPF_RGB) {
        BOOL Alpha = (Pf->dwFlags & DDPF_ALPHAPIXELS) && Pf->dwRGBAlphaBitMask != 0;
        switch (Pf->dwRGBBitCount) {
        case 32: return FormatByCode(Alpha ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8);
        case 24: return FormatByCode(D3DFMT_R8G8B8);
        case 16:
            if (Pf->dwGBitMask == 0x07E0) return FormatByCode(D3DFMT_R5G6B5);
            if (Pf->dwGBitMask == 0x03E0) return FormatByCode(Alpha ? D3DFMT_A1R5G5B5 : D3DFMT_X1R5G5B5);
            if (Pf->dwGBitMask == 0x00F0) return FormatByCode(D3DFMT_A4R4G4B4);
            break;
        }
    }
    return NULL;
}

//
// The handles of the run-time, of each DirectDraw object it made for the device
//
struct DDTAB {
    LPDDRAWI_DIRECTDRAW_LCL Dd;
    SURF  **Tab;
    DWORD   Size;
};
#define MAX_DD 8
static DDTAB g_Dd[MAX_DD];

static DDTAB *TabOf(LPDDRAWI_DIRECTDRAW_LCL Dd, BOOL Make)
{
    DDTAB *Free = NULL;
    for (UINT i = 0; i < MAX_DD; i++) {
        if (g_Dd[i].Dd == Dd) {
            return &g_Dd[i];
        }
        if (g_Dd[i].Dd == NULL && Free == NULL) {
            Free = &g_Dd[i];
        }
    }
    if (Make && Free != NULL) {
        Free->Dd = Dd;
    }
    return Make ? Free : NULL;
}

static BOOL HandleSet(LPDDRAWI_DIRECTDRAW_LCL Dd, DWORD Handle, SURF *Surf)
{
    DDTAB *Tab = TabOf(Dd, TRUE);
    if (Tab == NULL || Handle == 0) {
        return FALSE;
    }
    if (Handle >= Tab->Size) {
        DWORD Size = (Handle + 256) & ~255;
        SURF **New = (SURF **)realloc(Tab->Tab, Size * sizeof(SURF *));
        if (New == NULL) {
            return FALSE;
        }
        ZeroMemory(New + Tab->Size, (Size - Tab->Size) * sizeof(SURF *));
        Tab->Tab = New;
        Tab->Size = Size;
    }
    Tab->Tab[Handle] = Surf;
    return TRUE;
}

SURF *SurfFromHandle(LPDDRAWI_DIRECTDRAW_LCL Dd, DWORD Handle)
{
    DDTAB *Tab = TabOf(Dd, FALSE);
    if (Tab == NULL || Handle == 0 || Handle >= Tab->Size) {
        return NULL;
    }
    return Tab->Tab[Handle];
}

SURF *SurfFromLcl(LPDDRAWI_DDRAWSURFACE_LCL Lcl)
{
    if (Lcl == NULL || Lcl->lpGbl == NULL) {
        return NULL;
    }
    SURFX *Surf = (SURFX *)Lcl->lpGbl->dwReserved1;
    if (Surf == NULL || IsBadReadPtr(Surf, sizeof(*Surf)) || Surf->Magic != SURF_MAGIC) {
        return NULL;
    }
    return Surf;
}

static SURF *SurfNew(void)
{
    SURFX *Surf = (SURFX *)calloc(1, sizeof(SURFX));
    if (Surf != NULL) {
        Surf->Magic = SURF_MAGIC;
        Surf->Root = Surf;
        Surf->LevelCount = 1;
        Surf->Level[0] = Surf;
    }
    return Surf;
}

// A surface goes: out of the handle tables and the contexts, its OpenGL objects deleted.
void SurfForget(SURF *Surf)
{
    for (UINT i = 0; i < MAX_DD; i++) {
        for (DWORD h = 0; h < g_Dd[i].Size; h++) {
            if (g_Dd[i].Tab[h] == Surf) {
                g_Dd[i].Tab[h] = NULL;
            }
        }
    }
    for (CTX *Ctx = g_Contexts; Ctx != NULL; Ctx = Ctx->Next) {
        if (Ctx->Rt == Surf) Ctx->Rt = NULL;
        if (Ctx->Zb == Surf) Ctx->Zb = NULL;
        if (Ctx->Vb == Surf) Ctx->Vb = NULL;
        if (Ctx->Ib == Surf) Ctx->Ib = NULL;
    }
    if ((Surf->Tex != 0 || Surf->Rb != 0) && GlStart()) {
        if (Surf->Tex != 0) {
            glDeleteTextures(1, &Surf->Tex);
        }
        if (Surf->Rb != 0) {
            p_glDeleteRenderbuffers(1, &Surf->Rb);
        }
        StateInvalidate();
    }
    Surf->Tex = 0;
    Surf->Rb = 0;
    StateInvalidate();
    // (a cube and its faces forget each other)
    if (Surf->IsCube) {
        for (UINT f = 1; f < 6; f++) {
            if (Surf->Face[f] != NULL) {
                Surf->Face[f]->Cube = NULL;
            }
        }
    } else if (Surf->Cube != NULL) {
        for (UINT f = 0; f < 6; f++) {
            if (Surf->Cube->Face[f] == Surf) {
                Surf->Cube->Face[f] = NULL;
            }
        }
    }
    // (a level that goes before its chain does: the chain forgets it)
    if (Surf->Root != Surf && Surf->Root != NULL) {
        for (UINT i = 0; i < Surf->Root->LevelCount; i++) {
            if (Surf->Root->Level[i] == Surf) {
                Surf->Root->LevelCount = i;
                break;
            }
        }
    } else {
        for (UINT i = 1; i < Surf->LevelCount; i++) {
            if (Surf->Level[i] != NULL) {
                Surf->Level[i]->Root = Surf->Level[i];
            }
        }
    }
}

static void SurfFree(SURF *Surf)
{
    SurfForget(Surf);
    if (Surf->Owned && Surf->Bits != NULL) {
        VirtualFree(Surf->Bits, 0, MEM_RELEASE);
    }
    ((SURFX *)Surf)->Magic = 0;
    free(Surf);
}

// Is the memory of a level newer than the texture? One of the device's: it was locked for writing. One
// of DirectDraw's: DirectDraw counts the changes of a surface's contents (a lock, a blit, a device
// context) once the count is set going, and its memory may be another after a flip. One of the
// run-time's of Direct3D 8 in system memory: nobody says, so always.
static BOOL LevelStale(SURF *Level)
{
    if (Level->Owned) {
        return Level->MemDirty;
    }
    if (Level->Gbl == NULL) {
        return TRUE;
    }
    Level->Bits = (BYTE *)Level->Gbl->fpVidMem;
    Level->Pitch = Level->Gbl->lPitch;
    return Level->MemDirty || GET_LPDDRAWSURFACE_GBL_MORE(Level->Gbl)->dwContentsStamp != Level->Stamp;
}

// The colour key of a texture of DirectDraw's (Direct3D 7 and before: with COLORKEYENABLE the texels
// of that colour are not drawn). Of the formats without alpha, where the texture's alpha is free to
// carry it: 0 where the key is, the shader does the rest (state.cpp).
static BOOL KeyOf(const SURF *Root, DWORD *Key)
{
    if (Root->Lcl == NULL || !(Root->Lcl->dwFlags & DDRAWISURF_HASCKEYSRCBLT) || Root->Fmt == NULL) {
        return FALSE;
    }
    switch (Root->Fmt->Format) {
    case D3DFMT_X8R8G8B8: *Key = Root->Lcl->ddckCKSrcBlt.dwColorSpaceLowValue & 0x00FFFFFF; return TRUE;
    case D3DFMT_R5G6B5:   *Key = Root->Lcl->ddckCKSrcBlt.dwColorSpaceLowValue & 0xFFFF; return TRUE;
    case D3DFMT_X1R5G5B5: *Key = Root->Lcl->ddckCKSrcBlt.dwColorSpaceLowValue & 0x7FFF; return TRUE;
    }
    return FALSE;
}

static void KeyConvert(const SURF *Level, DWORD Key, DWORD *Out)
{
    for (UINT y = 0; y < Level->Height; y++) {
        const BYTE *Row = Level->Bits + y * Level->Pitch;
        for (UINT x = 0; x < Level->Width; x++) {
            DWORD v, Colour;
            switch (Level->Fmt->Format) {
            case D3DFMT_R5G6B5:
                v = ((const WORD *)Row)[x];
                Colour = ((v >> 11) * 255 / 31) << 16 | (((v >> 5) & 63) * 255 / 63) << 8 | ((v & 31) * 255 / 31);
                break;
            case D3DFMT_X1R5G5B5:
                v = ((const WORD *)Row)[x] & 0x7FFF;
                Colour = ((v >> 10) * 255 / 31) << 16 | (((v >> 5) & 31) * 255 / 31) << 8 | ((v & 31) * 255 / 31);
                break;
            default:
                v = ((const DWORD *)Row)[x] & 0x00FFFFFF;
                Colour = v;
                break;
            }
            *Out++ = v == Key ? Colour : (0xFF000000 | Colour);     // (its colour stays, for when the key is off)
        }
    }
}

BOOL SurfChanged(SURF *Root)
{
    DWORD Key = 0;
    BOOL Keyed = KeyOf(Root, &Key);
    if (Keyed != Root->Keyed || (Keyed && Key != Root->Key)) {
        return TRUE;
    }
    for (UINT i = 0; i < Root->LevelCount; i++) {
        if (LevelStale(Root->Level[i])) {
            return TRUE;
        }
    }
    return FALSE;
}

// A level of a DXT format as pixels of A8R8G8B8. A block is 4 x 4 pixels: two colours of 5:6:5 and
// sixteen indices of two bits into them and the two between them (DXT1 with the first colour not above
// the second: one between, and a transparent one); before that, in DXT2 to 5, the alpha: sixteen values
// of four bits (2, 3), or two values and sixteen indices of three bits into them and those between (4, 5).
static void DecodeDxt(const SURF *Level, DWORD *Out)
{
    UINT Kind = Level->Fmt->Dxt, W = Level->Width, H = Level->Height;

    for (UINT by = 0; by < (H + 3) / 4; by++) {
        for (UINT bx = 0; bx < (W + 3) / 4; bx++) {
            const BYTE *Block = Level->Bits + by * Level->Pitch + bx * Level->Fmt->Bytes;
            const BYTE *Colour = Kind == 1 ? Block : Block + 8;
            UINT c0 = Colour[0] | Colour[1] << 8, c1 = Colour[2] | Colour[3] << 8;
            DWORD Bits = Colour[4] | Colour[5] << 8 | Colour[6] << 16 | (DWORD)Colour[7] << 24;
            UINT r[4], g[4], b[4], a[4] = { 255, 255, 255, 255 };
            BYTE Alpha[16];

            r[0] = (c0 >> 11) * 255 / 31; g[0] = ((c0 >> 5) & 63) * 255 / 63; b[0] = (c0 & 31) * 255 / 31;
            r[1] = (c1 >> 11) * 255 / 31; g[1] = ((c1 >> 5) & 63) * 255 / 63; b[1] = (c1 & 31) * 255 / 31;
            if (Kind != 1 || c0 > c1) {
                r[2] = (2 * r[0] + r[1]) / 3; g[2] = (2 * g[0] + g[1]) / 3; b[2] = (2 * b[0] + b[1]) / 3;
                r[3] = (r[0] + 2 * r[1]) / 3; g[3] = (g[0] + 2 * g[1]) / 3; b[3] = (b[0] + 2 * b[1]) / 3;
            } else {
                r[2] = (r[0] + r[1]) / 2; g[2] = (g[0] + g[1]) / 2; b[2] = (b[0] + b[1]) / 2;
                r[3] = g[3] = b[3] = 0; a[3] = 0;
            }
            if (Kind == 3) {
                for (UINT i = 0; i < 16; i++) {
                    Alpha[i] = (BYTE)(((Block[i / 2] >> ((i & 1) * 4)) & 15) * 17);
                }
            } else if (Kind == 5) {
                UINT Table[8];
                Table[0] = Block[0];
                Table[1] = Block[1];
                if (Table[0] > Table[1]) {
                    for (UINT i = 1; i < 7; i++) Table[i + 1] = ((7 - i) * Table[0] + i * Table[1]) / 7;
                } else {
                    for (UINT i = 1; i < 5; i++) Table[i + 1] = ((5 - i) * Table[0] + i * Table[1]) / 5;
                    Table[6] = 0;
                    Table[7] = 255;
                }
                for (UINT half = 0; half < 2; half++) {
                    const BYTE *p = Block + 2 + half * 3;
                    DWORD Index = p[0] | p[1] << 8 | p[2] << 16;
                    for (UINT i = 0; i < 8; i++) {
                        Alpha[half * 8 + i] = (BYTE)Table[(Index >> (i * 3)) & 7];
                    }
                }
            }
            for (UINT y = 0; y < 4 && by * 4 + y < H; y++) {
                for (UINT x = 0; x < 4 && bx * 4 + x < W; x++) {
                    UINT i = y * 4 + x, c = (Bits >> (i * 2)) & 3;
                    UINT Av = Kind == 1 ? a[c] : Alpha[i];
                    Out[(by * 4 + y) * W + bx * 4 + x] = Av << 24 | r[c] << 16 | g[c] << 8 | b[c];
                }
            }
        }
    }
}

// How the rows of a surface lie in memory, for glTexImage2D and glReadPixels
static void RowLayout(const SURF *Surf, BOOL Pack)
{
    UINT Bytes = Surf->Fmt->Bytes;
    if (Surf->Pitch % Bytes == 0) {
        glPixelStorei(Pack ? GL_PACK_ALIGNMENT : GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(Pack ? GL_PACK_ROW_LENGTH : GL_UNPACK_ROW_LENGTH, Surf->Pitch / Bytes);
    } else {
        glPixelStorei(Pack ? GL_PACK_ALIGNMENT : GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(Pack ? GL_PACK_ROW_LENGTH : GL_UNPACK_ROW_LENGTH, 0);
    }
}

// Memory into the texture of a chain: every level that is new or was written since. A surface whose
// memory is the run-time's (system memory) is written without a word to the device, so it is brought
// over each time it is used.
void SurfUpload(SURF *Root)
{
    if (Root->Fmt == NULL || Root->Fmt->Internal == 0) {
        return;
    }
    const GLenum Target = Root->IsCube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
    const UINT Faces = Root->IsCube ? 6 : 1;
    DWORD Key = 0;
    BOOL Keyed = KeyOf(Root, &Key);
    if (Keyed != Root->Keyed || (Keyed && Key != Root->Key)) {
        Root->Keyed = Keyed;        // (the key came, went or changed: the whole texture again)
        Root->Key = Key;
        Root->TexMade = FALSE;
    }
    const GLenum Internal = Keyed ? GL_RGBA8 : Root->Fmt->Internal;
    const GLenum GlFormat = Keyed ? GL_BGRA : Root->Fmt->GlFormat;
    const GLenum GlType = Keyed ? GL_UNSIGNED_BYTE : Root->Fmt->GlType;
    BOOL Any = !Root->TexMade;
    for (UINT f = 0; f < Faces && !Any; f++) {
        const SURF *Chain = Root->IsCube ? Root->Face[f] : Root;
        for (UINT i = 0; Chain != NULL && i < Chain->LevelCount && !Any; i++) {
            Any = LevelStale(Chain->Level[i]);
        }
    }
    if (Root->Tex == 0) {
        glGenTextures(1, &Root->Tex);
        Root->SamplerSet = FALSE;
    }
    glBindTexture(Target, Root->Tex);
    if (!Any) {
        return;
    }
    for (UINT f = 0; f < Faces; f++) {
    SURF *Chain = Root->IsCube ? Root->Face[f] : Root;
    const GLenum Image = Root->IsCube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + f : GL_TEXTURE_2D;
    for (UINT i = 0; Chain != NULL && i < Chain->LevelCount; i++) {
        SURF *Level = Chain->Level[i];
        BOOL Stale = LevelStale(Level);
        if ((Root->TexMade && !Stale) || Level->Bits == NULL) {
            continue;
        }
        const void *Pixels = Level->Bits;
        DWORD *Decoded = NULL;
        if (Root->Fmt->Dxt != 0 || Keyed) {
            Decoded = (DWORD *)malloc(Level->Width * Level->Height * 4 + 4);
            if (Decoded == NULL) {
                continue;
            }
            if (Keyed) {
                KeyConvert(Level, Key, Decoded);
            } else {
                DecodeDxt(Level, Decoded);
            }
            Pixels = Decoded;
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        } else {
            RowLayout(Level, FALSE);
        }
        if (!Root->TexMade) {
            glTexImage2D(Image, i, Internal, Level->Width, Level->Height, 0, GlFormat, GlType, Pixels);
        } else {
            glTexSubImage2D(Image, 0 + i, 0, 0, Level->Width, Level->Height, GlFormat, GlType, Pixels);
        }
        free(Decoded);
        Level->MemDirty = FALSE;
        if (Level->Gbl != NULL) {
            Level->Stamp = GET_LPDDRAWSURFACE_GBL_MORE(Level->Gbl)->dwContentsStamp;
        }
    }
    }
    if (!Root->TexMade) {
        glTexParameteri(Target, GL_TEXTURE_MAX_LEVEL, Root->LevelCount - 1);
        Root->TexMade = TRUE;
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

// The texture of a render target into its memory: before the run-time or the program reads it (the
// end of a scene, for the presentation that follows; a lock). The device draws with the rows of
// Direct3D as the rows of OpenGL, so the first row read is the top one and nothing is turned over.
static GLuint g_ReadFbo;

void SurfReadBack(SURF *Rt)
{
    if (Rt != NULL && Rt->Gbl != NULL) {
        Rt->Bits = (BYTE *)Rt->Gbl->fpVidMem;
        Rt->Pitch = Rt->Gbl->lPitch;
    }
    if (Rt == NULL || !Rt->GlDirty || Rt->Tex == 0 || Rt->Bits == NULL || Rt->Fmt->Internal == 0 || Rt->Fmt->Dxt != 0) {
        return;
    }
    if (g_ReadFbo == 0) {
        p_glGenFramebuffers(1, &g_ReadFbo);
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, g_ReadFbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Rt->Tex, 0);
    RowLayout(Rt, TRUE);
    glReadPixels(0, 0, Rt->Width, Rt->Height, Rt->Fmt->GlFormat, Rt->Fmt->GlType, Rt->Bits);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    Rt->GlDirty = FALSE;
    StateInvalidate();
}

//
// The callbacks
//
static LPDDRAWI_DDRAWSURFACE_LCL Attached(LPDDRAWI_DDRAWSURFACE_LCL Lcl, DWORD Caps2)
{
    for (LPATTACHLIST List = Lcl->lpAttachList; List != NULL; List = List->lpLink) {
        if (Caps2 == 0 || (List->lpAttached->lpSurfMore->ddsCapsEx.dwCaps2 & Caps2)) {
            return List->lpAttached;
        }
    }
    return NULL;
}

DWORD APIENTRY PixpCreateSurface(LPDDHAL_CREATESURFACEDATA Data)
{
    Data->ddRVal = DD_OK;
    if (Data->dwSCnt < 1 || Data->lplpSList == NULL) {
        Data->ddRVal = DDERR_INVALIDPARAMS;
        return DDHAL_DRIVER_HANDLED;
    }
    DWORD Caps = Data->lplpSList[0]->ddsCaps.dwCaps;
    if (Caps & DDSCAPS_PRIMARYSURFACE) {
        Data->ddRVal = DDERR_UNSUPPORTED;
        return DDHAL_DRIVER_HANDLED;
    }
    BOOL Buffer = (Caps & DDSCAPS_EXECUTEBUFFER) != 0;
    BOOL Chain = !Buffer && (Caps & DDSCAPS_TEXTURE) != 0;      // the levels of one texture
    SURF *Root = NULL, *CubeRoot = NULL;
    // (a cube texture: six chains one after the other, each of the same number of levels)
    BOOL Cube = Chain && (Data->lplpSList[0]->lpSurfMore->ddsCapsEx.dwCaps2 & DDSCAPS2_CUBEMAP) && Data->dwSCnt % 6 == 0;
    DWORD PerChain = Cube ? Data->dwSCnt / 6 : Data->dwSCnt;

    for (DWORD i = 0; i < Data->dwSCnt; i++) {
        LPDDRAWI_DDRAWSURFACE_LCL Lcl = Data->lplpSList[i];
        LPDDRAWI_DDRAWSURFACE_GBL Gbl = Lcl->lpGbl;
        SURF *Surf = SurfNew();
        if (Surf == NULL) {
            Data->ddRVal = DDERR_OUTOFMEMORY;
            break;
        }
        Surf->Owned = TRUE;
        Surf->IsTexture = Chain;
        Surf->Owner = Lcl->lpSurfMore->lpDD_lcl;
        if (Buffer) {
            Surf->Kind = SK_BUFFER;
            Surf->Size = ((LPDDSURFACEDESC2)Data->lpDDSurfaceDesc)->dwWidth;
            Surf->Pitch = Surf->Size;
        } else {
            Surf->Fmt = FormatOf(&Gbl->ddpfSurface);
            if (Surf->Fmt == NULL) {
                Trace("pixpd3d8: CreateSurface: a format the device does not have (flags %lx, fourcc %lx, %lu bits)\n",
                      Gbl->ddpfSurface.dwFlags, Gbl->ddpfSurface.dwFourCC, Gbl->ddpfSurface.dwRGBBitCount);
                free(Surf);
                Data->ddRVal = DDERR_UNSUPPORTEDFORMAT;
                break;
            }
            Surf->Kind = Surf->Fmt->Internal != 0 ? SK_COLOR : SK_DEPTH;
            Surf->Width = Gbl->wWidth;
            Surf->Height = Gbl->wHeight;
            if (Surf->Fmt->Dxt != 0) {
                Surf->Pitch = ((Surf->Width + 3) / 4) * Surf->Fmt->Bytes;
                Surf->Size = Surf->Pitch * ((Surf->Height + 3) / 4);
            } else {
                Surf->Pitch = (Surf->Width * Surf->Fmt->Bytes + 3) & ~3;
                Surf->Size = Surf->Pitch * Surf->Height;
            }
        }
        Surf->Bits = (BYTE *)VirtualAlloc(NULL, Surf->Size ? Surf->Size : 4, MEM_COMMIT, PAGE_READWRITE);
        if (Surf->Bits == NULL) {
            free(Surf);
            Data->ddRVal = DDERR_OUTOFMEMORY;
            break;
        }
        if (Chain) {
            DWORD Level = i % PerChain;
            if (Level == 0) {
                Root = Surf;
                if (Cube) {
                    if (i == 0) {
                        CubeRoot = Surf;
                        Surf->IsCube = TRUE;
                    }
                    Surf->Cube = CubeRoot;
                    CubeRoot->Face[i / PerChain] = Surf;
                }
            } else if (Level < MAX_LEVELS) {
                Surf->Root = Root;
                Root->Level[Level] = Surf;
                Root->LevelCount = Level + 1;
            }
        }
        Gbl->fpVidMem = (FLATPTR)Surf->Bits;
        Gbl->lPitch = Surf->Pitch;
        Gbl->dwReserved1 = (ULONG_PTR)Surf;
    }
    if (Data->ddRVal != DD_OK) {
        for (DWORD i = 0; i < Data->dwSCnt; i++) {
            SURF *Surf = SurfFromLcl(Data->lplpSList[i]);
            if (Surf != NULL) {
                Data->lplpSList[i]->lpGbl->fpVidMem = 0;
                Data->lplpSList[i]->lpGbl->dwReserved1 = 0;
                SurfFree(Surf);
            }
        }
    }
    return DDHAL_DRIVER_HANDLED;
}

// One surface the run-time tells of: one of the device's gets its handle; of another (system memory)
// the device makes its record. No memory means the surface is going.
static SURF *Register(LPDDRAWI_DIRECTDRAW_LCL Dd, LPDDRAWI_DDRAWSURFACE_LCL Lcl)
{
    LPDDRAWI_DDRAWSURFACE_GBL Gbl = Lcl->lpGbl;
    DWORD Handle = Lcl->lpSurfMore->dwSurfaceHandle;
    SURF *Surf = SurfFromLcl(Lcl);

    if (Surf == NULL) {
        Surf = SurfFromHandle(Dd, Handle);
        if (Surf != NULL && Surf->Owned) {
            Surf = NULL;        // the handle was another surface's
        }
        if (Surf == NULL) {
            Surf = SurfNew();
            if (Surf == NULL) {
                return NULL;
            }
        }
        Surf->Owner = Dd;
        Surf->IsTexture = (Lcl->ddsCaps.dwCaps & DDSCAPS_TEXTURE) != 0;
        Surf->Bits = (BYTE *)Gbl->fpVidMem;
        Surf->Pitch = Gbl->lPitch;
        if (Lcl->ddsCaps.dwCaps & DDSCAPS_EXECUTEBUFFER) {
            Surf->Kind = SK_BUFFER;
        } else {
            Surf->Fmt = FormatOf(&Gbl->ddpfSurface);
            Surf->Width = Gbl->wWidth;
            Surf->Height = Gbl->wHeight;
            Surf->Kind = Surf->Fmt == NULL ? SK_OTHER : Surf->Fmt->Internal != 0 ? SK_COLOR : SK_DEPTH;
            Surf->MemDirty = TRUE;
        }
    }
    Surf->Handle = Handle;
    HandleSet(Dd, Handle, Surf);
    return Surf;
}

DWORD APIENTRY PixpCreateSurfaceEx(LPDDHAL_CREATESURFACEEXDATA Data)
{
    LPDDRAWI_DDRAWSURFACE_LCL Lcl = Data->lpDDSLcl;
    Data->ddRVal = DD_OK;
    if (Lcl == NULL || Data->lpDDLcl == NULL) {
        return DDHAL_DRIVER_HANDLED;
    }
    if (Lcl->lpGbl->fpVidMem == 0) {
        // (a surface of the run-time's memory that is going; one of the device's goes by DestroySurface)
        SURF *Surf = SurfFromHandle(Data->lpDDLcl, Lcl->lpSurfMore->dwSurfaceHandle);
        if (Surf != NULL && !Surf->Owned) {
            SurfFree(Surf);
        } else if (Surf != NULL) {
            HandleSet(Data->lpDDLcl, Lcl->lpSurfMore->dwSurfaceHandle, NULL);
        }
        return DDHAL_DRIVER_HANDLED;
    }
    SURF *Root = Register(Data->lpDDLcl, Lcl);
    if (Root == NULL) {
        Data->ddRVal = DDERR_OUTOFMEMORY;
        return DDHAL_DRIVER_HANDLED;
    }
    if (Lcl->ddsCaps.dwCaps & DDSCAPS_MIPMAP) {
        // the levels below it
        UINT Count = 1;
        LPDDRAWI_DDRAWSURFACE_LCL Sub = Attached(Lcl, DDSCAPS2_MIPMAPSUBLEVEL);
        while (Sub != NULL && Count < MAX_LEVELS && Sub->lpGbl->fpVidMem != 0) {
            SURF *Level = Register(Data->lpDDLcl, Sub);
            if (Level == NULL) {
                break;
            }
            if (!Root->Owned) {
                Level->Root = Root;
                Root->Level[Count] = Level;
            }
            Count++;
            Sub = Attached(Sub, DDSCAPS2_MIPMAPSUBLEVEL);
        }
        if (!Root->Owned) {
            if (Root->LevelCount != Count) {
                Root->TexMade = FALSE;
            }
            Root->LevelCount = Count;
        }
    } else if (Lcl->lpAttachList != NULL && !(Lcl->ddsCaps.dwCaps & (DDSCAPS_TEXTURE | DDSCAPS_EXECUTEBUFFER))) {
        // the other buffers of a chain of back buffers
        LPDDRAWI_DDRAWSURFACE_LCL Next = Lcl->lpAttachList->lpAttached;
        for (UINT i = 0; i < 16 && Next != NULL && Next != Lcl; i++) {
            if (Next->lpGbl->fpVidMem != 0) {
                Register(Data->lpDDLcl, Next);
            }
            Next = Next->lpAttachList != NULL ? Next->lpAttachList->lpAttached : NULL;
        }
    }
    return DDHAL_DRIVER_HANDLED;
}

// A surface of DirectDraw's own (Direct3D 7 and before; system memory): its record, by the handle
// DirectDraw gave it, and those of the levels attached to it.
static void Arm(SURF *Surf, LPDDRAWI_DDRAWSURFACE_LCL Lcl)
{
    Surf->Gbl = Lcl->lpGbl;
    Surf->Lcl = Lcl;
    if (GET_LPDDRAWSURFACE_GBL_MORE(Lcl->lpGbl)->dwContentsStamp == 0) {
        GET_LPDDRAWSURFACE_GBL_MORE(Lcl->lpGbl)->dwContentsStamp = 1;      // (DirectDraw counts from here on)
    }
}

SURF *SurfAdopt(LPDDRAWI_DDRAWSURFACE_LCL Lcl)
{
    LPDDRAWI_DIRECTDRAW_LCL Dd = Lcl->lpSurfMore->lpDD_lcl;
    SURF *Root = SurfFromHandle(Dd, Lcl->lpSurfMore->dwSurfaceHandle);

    if (Root != NULL && !Root->Owned && Root->Gbl == Lcl->lpGbl && Root->Width == Lcl->lpGbl->wWidth &&
        Root->Height == Lcl->lpGbl->wHeight && Root->Fmt == FormatOf(&Lcl->lpGbl->ddpfSurface)) {
        return Root;        // known, and still what it was
    }
    if (Root != NULL && !Root->Owned) {
        SurfDisown(Root);   // the handle is another surface's now
    }
    Root = Register(Dd, Lcl);
    if (Root == NULL || Root->Owned) {
        return NULL;
    }
    Arm(Root, Lcl);
    Root->TexMade = FALSE;
    Root->LevelCount = 1;
    if (Lcl->ddsCaps.dwCaps & DDSCAPS_MIPMAP) {
        LPDDRAWI_DDRAWSURFACE_LCL Sub = Attached(Lcl, DDSCAPS2_MIPMAPSUBLEVEL);
        while (Sub != NULL && Root->LevelCount < MAX_LEVELS && Sub->lpGbl->fpVidMem != 0) {
            SURF *Level = Register(Dd, Sub);
            if (Level == NULL || Level->Owned || Level == Root) {
                break;
            }
            Arm(Level, Sub);
            Level->Root = Root;
            Root->Level[Root->LevelCount++] = Level;
            Sub = Attached(Sub, DDSCAPS2_MIPMAPSUBLEVEL);
        }
    }
    return Root;
}

void SurfDisown(SURF *Surf)
{
    if (Surf == NULL || Surf->Owned) {
        return;
    }
    if (Surf->GlDirty && Surf->Tex != 0) {
        SurfReadBack(Surf);     // (what was drawn and never asked for: the record goes, the picture stays)
    }
    for (UINT i = Surf->LevelCount; i > 1; i--) {
        SURF *Level = Surf->Level[i - 1];
        if (Level != NULL && Level != Surf && !Level->Owned) {
            SurfFree(Level);
        }
    }
    SurfFree(Surf);
}

DWORD APIENTRY PixpDestroySurface(LPDDHAL_DESTROYSURFACEDATA Data)
{
    SURF *Surf = SurfFromLcl(Data->lpDDSurface);
    Data->ddRVal = DD_OK;
    if (Surf != NULL) {
        Data->lpDDSurface->lpGbl->dwReserved1 = 0;
        Data->lpDDSurface->lpGbl->fpVidMem = 0;
        SurfFree(Surf);
    }
    return DDHAL_DRIVER_HANDLED;
}

DWORD APIENTRY PixpLock(LPDDHAL_LOCKDATA Data)
{
    SURF *Surf = SurfFromLcl(Data->lpDDSurface);
    if (Surf == NULL) {
        Data->ddRVal = DDERR_INVALIDOBJECT;
        return DDHAL_DRIVER_HANDLED;
    }
    Data->ddRVal = DD_OK;
    if (Surf->Kind == SK_COLOR && Surf->Root == Surf && Surf->GlDirty && GlStart()) {
        SurfReadBack(Surf);
    }
    BYTE *Bits = Surf->Bits;
    if (Data->bHasRect) {
        if (Surf->Kind == SK_BUFFER) {
            Bits += Data->rArea.top;
        } else {
            if (Surf->Fmt->Dxt != 0) {
                Bits += (Data->rArea.top / 4) * Surf->Pitch + (Data->rArea.left / 4) * Surf->Fmt->Bytes;
            } else {
                Bits += Data->rArea.top * Surf->Pitch + Data->rArea.left * Surf->Fmt->Bytes;
            }
        }
    }
    Data->lpSurfData = Bits;
    if (!(Data->dwFlags & DDLOCK_READONLY)) {
        Surf->MemDirty = TRUE;
        StateInvalidate();
    }
    return DDHAL_DRIVER_HANDLED;
}

DWORD APIENTRY PixpUnlock(LPDDHAL_UNLOCKDATA Data)
{
    Data->ddRVal = DD_OK;
    return DDHAL_DRIVER_HANDLED;
}

//
// Showing a frame
//
// d3d8.dll asks before it copies a surface of the device to a window or to another surface through
// GDI (DdBlt of ddgdi32.c: the presentation, CopyRects). A whole back buffer that goes to the whole
// of a window is shown by OpenGL, from the texture it was drawn to: no reading back, and the copy to
// the screen is the one OpenGL's own frames take. Anything else, and a window OpenGL cannot have,
// is answered FALSE with the memory of the surface brought up to date, and GDI copies from that.
// A surface the device drew to goes to the whole of a window, by OpenGL
static BOOL Show(SURF *Surf, HWND Window, const RECT *Src, const RECT *Dst)
{
    RECT Client;
    if (Window == NULL || !g_ShowByGl || Src == NULL || Dst == NULL || Surf->Fmt == NULL ||
        Surf->Fmt->Internal == 0 || Surf->Fmt->Dxt != 0 || !GetClientRect(Window, &Client) ||
        Client.right <= 0 || Client.bottom <= 0 ||
        Dst->left > 0 || Dst->top > 0 || Dst->right < Client.right || Dst->bottom < Client.bottom) {
        return FALSE;
    }
    if (Surf->Tex == 0 || !Surf->TexMade || Surf->MemDirty || (!Surf->Owned && !Surf->GlDirty && SurfChanged(Surf))) {
        p_glActiveTexture(GL_TEXTURE0);
        SurfUpload(Surf);       // (what the program wrote into the locked buffer, or nothing yet)
        StateInvalidate();
    }
    HDC Dc;
    static UINT Said;
    LARGE_INTEGER T0, T1, T2, T3, Freq;
    QueryPerformanceCounter(&T0);
    if (Surf->Tex == 0 || !Surf->TexMade || !GlToWindow(Window, &Dc)) {
        return FALSE;
    }
    QueryPerformanceCounter(&T1);
    if (g_ReadFbo == 0) {
        p_glGenFramebuffers(1, &g_ReadFbo);
    }
    p_glBindFramebuffer(GL_READ_FRAMEBUFFER, g_ReadFbo);
    p_glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Surf->Tex, 0);
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    // (row y of the texture is row y of Direct3D; the window of OpenGL counts from the bottom)
    const BOOL Same = Src->right - Src->left == Dst->right - Dst->left && Src->bottom - Src->top == Dst->bottom - Dst->top;
    p_glBlitFramebuffer(Src->left, Src->top, Src->right, Src->bottom,
                        Dst->left, Client.bottom - Dst->top, Dst->right, Client.bottom - Dst->bottom,
                        GL_COLOR_BUFFER_BIT, Same ? GL_NEAREST : GL_LINEAR);
    QueryPerformanceCounter(&T2);
    SwapBuffers(Dc);
    QueryPerformanceCounter(&T3);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    GlFromWindow(Window, Dc);
    StateInvalidate();
    if (Said < 8) {
        // (the first frames: where the time of showing one goes)
        LARGE_INTEGER T4;
        QueryPerformanceCounter(&T4);
        QueryPerformanceFrequency(&Freq);
        Said += 1;
        Trace("pixpd3d8: frame shown, %ldx%ld to %ldx%ld: window %ld, copy %ld, swap %ld, back %ld (ms)\n",
              Src->right - Src->left, Src->bottom - Src->top, Dst->right - Dst->left, Dst->bottom - Dst->top,
              (long)((T1.QuadPart - T0.QuadPart) * 1000 / Freq.QuadPart), (long)((T2.QuadPart - T1.QuadPart) * 1000 / Freq.QuadPart),
              (long)((T3.QuadPart - T2.QuadPart) * 1000 / Freq.QuadPart), (long)((T4.QuadPart - T3.QuadPart) * 1000 / Freq.QuadPart));
    }
    return TRUE;
}

BOOL APIENTRY PixpPresent(LPDDRAWI_DDRAWSURFACE_LCL Lcl, HWND Window, const RECT *Src, const RECT *Dst)
{
    SURF *Surf = SurfFromLcl(Lcl);
    if (Surf == NULL || Surf->Kind != SK_COLOR || Surf->Root != Surf || Surf->IsCube || !GlStart()) {
        return FALSE;
    }
    if (Show(Surf, Window, Src, Dst)) {
        return TRUE;
    }
    if (Surf->GlDirty) {
        SurfReadBack(Surf);
    }
    return FALSE;
}

//
// Direct3D 7 and before: the surfaces are DirectDraw's own, and ddraw.dll of the port tells the device
// (DDPixpRegister, ddsacc.c) before the memory of a surface is given out, and before a surface is
// blitted to the primary surface. While it does, a frame stays in OpenGL at the end of a scene
// (FrameToMemory) as it does in Direct3D 8.
//
BOOL g_DirectDrawTells;

static SURF *SurfOfDirectDraw(LPDDRAWI_DDRAWSURFACE_LCL Lcl)
{
    if (Lcl == NULL || Lcl->lpGbl == NULL || Lcl->lpSurfMore == NULL || Lcl->lpSurfMore->lpDD_lcl == NULL) {
        return NULL;
    }
    SURF *Surf = SurfFromHandle(Lcl->lpSurfMore->lpDD_lcl, Lcl->lpSurfMore->dwSurfaceHandle);
    return Surf != NULL && !Surf->Owned && Surf->Gbl == Lcl->lpGbl && Surf->Kind == SK_COLOR && Surf->Root == Surf ? Surf : NULL;
}

static void APIENTRY DirectDrawLock(LPDDRAWI_DDRAWSURFACE_LCL Lcl)
{
    SURF *Surf = SurfOfDirectDraw(Lcl);
    if (Surf != NULL && Surf->GlDirty && GlStart()) {
        SurfReadBack(Surf);
    }
}

static BOOL APIENTRY DirectDrawBlt(LPDDRAWI_DDRAWSURFACE_LCL Lcl, HWND Window, const RECT *Src, const RECT *Dst)
{
    SURF *Surf = SurfOfDirectDraw(Lcl);
    // (only what the device drew, or once showed: any other surface is DirectDraw's business)
    return Surf != NULL && Surf->Tex != 0 && Surf->TexMade && GlStart() && Show(Surf, Window, Src, Dst);
}

void DirectDrawRegister(BOOL On)
{
    typedef void (APIENTRY *LOCKFN)(LPDDRAWI_DDRAWSURFACE_LCL);
    typedef BOOL (APIENTRY *BLTFN)(LPDDRAWI_DDRAWSURFACE_LCL, HWND, const RECT *, const RECT *);
    typedef void (WINAPI *REGISTERFN)(LOCKFN, BLTFN);
    if (On == g_DirectDrawTells) {
        return;
    }
    HMODULE DirectDraw = GetModuleHandleA("ddraw.dll");
    REGISTERFN Register = DirectDraw != NULL ? (REGISTERFN)GetProcAddress(DirectDraw, "DDPixpRegister") : NULL;
    if (Register == NULL) {
        Trace("pixpd3d8: ddraw.dll does not tell the device of locks and blits: every frame is read back\n");
        return;
    }
    Register(On ? DirectDrawLock : NULL, On ? DirectDrawBlt : NULL);
    g_DirectDrawTells = On;
}

// The memory of a surface of the device is about to be read (Written: or drawn on) by GDI.
void APIENTRY PixpSurfaceSync(LPDDRAWI_DDRAWSURFACE_LCL Lcl, BOOL Written)
{
    SURF *Surf = SurfFromLcl(Lcl);
    if (Surf == NULL || Surf->Kind != SK_COLOR) {
        return;
    }
    if (Surf->Root == Surf && Surf->GlDirty && GlStart()) {
        SurfReadBack(Surf);
    }
    if (Written) {
        Surf->MemDirty = TRUE;
        StateInvalidate();
    }
}
