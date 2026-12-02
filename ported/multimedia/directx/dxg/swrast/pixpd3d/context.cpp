// pixpd3d8.dll: contexts and the command stream. A context is a Direct3D device of a program; the
// run-time sends it everything in buffers of commands (DrawPrimitives2): render states, texture stage
// states, the viewport, the target, clears, the stream of vertices and the primitives to draw from it.
#include "pch.h"
#include "pixpd3d.h"

CTX *g_Contexts;

static CTX *CtxFromHandle(ULONG_PTR Handle)
{
    for (CTX *Ctx = g_Contexts; Ctx != NULL; Ctx = Ctx->Next) {
        if ((ULONG_PTR)Ctx == Handle) {
            return Ctx;
        }
    }
    return NULL;
}

DWORD APIENTRY PixpContextCreate(LPD3DHAL_CONTEXTCREATEDATA Data)
{
    if (!GlStart()) {
        Data->ddrval = D3DERR_NOTAVAILABLE;
        return DDHAL_DRIVER_HANDLED;
    }
    CTX *Ctx = (CTX *)calloc(1, sizeof(CTX));
    if (Ctx == NULL) {
        Data->ddrval = DDERR_OUTOFMEMORY;
        return DDHAL_DRIVER_HANDLED;
    }
    Ctx->Dd = Data->lpDDLcl;
    Ctx->Rt = SurfFromLcl(Data->lpDDSLcl);
    Ctx->Zb = SurfFromLcl(Data->lpDDSZLcl);
    if (Ctx->Rt == NULL || Ctx->Rt->Kind != SK_COLOR) {
        Trace("pixpd3d8: ContextCreate: the target is no surface of the device\n");
        free(Ctx);
        Data->ddrval = DDERR_INVALIDPARAMS;
        return DDHAL_DRIVER_HANDLED;
    }
    Ctx->Vp.dwWidth = Ctx->Rt->Width;
    Ctx->Vp.dwHeight = Ctx->Rt->Height;
    // (the states as Direct3D starts with them; the run-time sends them all once more)
    Ctx->Rs[D3DRS_ZENABLE] = Ctx->Zb != NULL;
    Ctx->Rs[D3DRS_FILLMODE] = D3DFILL_SOLID;
    Ctx->Rs[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
    Ctx->Rs[D3DRS_ZWRITEENABLE] = TRUE;
    Ctx->Rs[D3DRS_SRCBLEND] = D3DBLEND_ONE;
    Ctx->Rs[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
    Ctx->Rs[D3DRS_CULLMODE] = D3DCULL_CCW;
    Ctx->Rs[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
    Ctx->Rs[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
    Ctx->Rs[D3DRS_DITHERENABLE] = FALSE;
    Ctx->Rs[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    Ctx->Rs[D3DRS_STENCILFAIL] = Ctx->Rs[D3DRS_STENCILZFAIL] = Ctx->Rs[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
    Ctx->Rs[D3DRS_STENCILMASK] = Ctx->Rs[D3DRS_STENCILWRITEMASK] = 0xFFFFFFFF;
    Ctx->Rs[D3DRS_TEXTUREFACTOR] = 0xFFFFFFFF;
    Ctx->Rs[D3DRS_COLORWRITEENABLE] = 0xF;
    Ctx->Rs[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
    for (UINT i = 0; i < 8; i++) {
        Ctx->Tss[i][D3DTSS_COLOROP] = i == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
        Ctx->Tss[i][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
        Ctx->Tss[i][D3DTSS_COLORARG2] = D3DTA_CURRENT;
        Ctx->Tss[i][D3DTSS_ALPHAOP] = i == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
        Ctx->Tss[i][D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        Ctx->Tss[i][D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        Ctx->Tss[i][D3DTSS_TEXCOORDINDEX] = i;
        Ctx->Tss[i][D3DTSS_ADDRESSU] = Ctx->Tss[i][D3DTSS_ADDRESSV] = D3DTADDRESS_WRAP;
        Ctx->Tss[i][D3DTSS_MAGFILTER] = Ctx->Tss[i][D3DTSS_MINFILTER] = D3DTEXF_POINT;
        Ctx->Tss[i][D3DTSS_MIPFILTER] = D3DTEXF_NONE;
        Ctx->Tss[i][D3DTSS_COLORARG0] = Ctx->Tss[i][D3DTSS_ALPHAARG0] = D3DTA_CURRENT;
        Ctx->Tss[i][D3DTSS_RESULTARG] = D3DTA_CURRENT;
    }
    Ctx->Next = g_Contexts;
    g_Contexts = Ctx;
    StateInvalidate();
    Trace("pixpd3d8: context %p, target %ux%u format %d, depth %s\n", Ctx, Ctx->Rt->Width, Ctx->Rt->Height,
          Ctx->Rt->Fmt->Format, Ctx->Zb != NULL ? "yes" : "no");
    Data->dwhContext = (ULONG_PTR)Ctx;
    Data->ddrval = D3D_OK;
    return DDHAL_DRIVER_HANDLED;
}

DWORD APIENTRY PixpContextDestroy(LPD3DHAL_CONTEXTDESTROYDATA Data)
{
    CTX *Ctx = CtxFromHandle(Data->dwhContext);
    Data->ddrval = D3D_OK;
    if (Ctx != NULL) {
        for (CTX **Link = &g_Contexts; *Link != NULL; Link = &(*Link)->Next) {
            if (*Link == Ctx) {
                *Link = Ctx->Next;
                break;
            }
        }
        free(Ctx);
        StateInvalidate();
    }
    return DDHAL_DRIVER_HANDLED;
}

DWORD APIENTRY PixpValidateTextureStageState(LPD3DHAL_VALIDATETEXTURESTAGESTATEDATA Data)
{
    Data->dwNumPasses = 1;
    Data->ddrval = D3D_OK;
    return DDHAL_DRIVER_HANDLED;
}

DWORD APIENTRY PixpGetDriverState(LPDDHAL_GETDRIVERSTATEDATA Data)
{
    Data->ddRVal = S_FALSE;     // no state of the device's own to ask for
    return DDHAL_DRIVER_HANDLED;
}

//
// Drawing
//
static void Clear(CTX *Ctx, const D3DHAL_DP2CLEAR *Clr, UINT RectCount)
{
    GLbitfield Bits = 0;

    if (Ctx->Rt == NULL) {
        return;
    }
    StateTarget(Ctx);
    if (Clr->dwFlags & D3DCLEAR_TARGET) {
        DWORD c = Clr->dwFillColor;
        glClearColor(((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f, (c >> 24) / 255.0f);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        Bits |= GL_COLOR_BUFFER_BIT;
    }
    if (Ctx->Zb != NULL) {
        if (Clr->dwFlags & D3DCLEAR_ZBUFFER) {
            glClearDepth(Clr->dvFillDepth);
            glDepthMask(GL_TRUE);
            Bits |= GL_DEPTH_BUFFER_BIT;
        }
        if (Clr->dwFlags & D3DCLEAR_STENCIL) {
            glClearStencil(Clr->dwFillStencil);
            glStencilMask(0xFFFFFFFF);
            Bits |= GL_STENCIL_BUFFER_BIT;
        }
    }
    if (Bits == 0) {
        return;
    }
    glEnable(GL_SCISSOR_TEST);
    if (RectCount == 0) {
        glScissor(0, 0, Ctx->Rt->Width, Ctx->Rt->Height);
        glClear(Bits);
    }
    for (UINT i = 0; i < RectCount; i++) {
        LONG l = max(Clr->Rects[i].left, 0), t = max(Clr->Rects[i].top, 0);
        LONG r = min(Clr->Rects[i].right, (LONG)Ctx->Rt->Width), b = min(Clr->Rects[i].bottom, (LONG)Ctx->Rt->Height);
        if (r > l && b > t) {
            glScissor(l, t, r - l, b - t);      // (the rows of Direct3D are the rows of OpenGL here)
            glClear(Bits);
        }
    }
    Ctx->Rt->GlDirty = TRUE;
    Ctx->Drawn = TRUE;
    StateInvalidate();
}

static void Draw(CTX *Ctx, D3DPRIMITIVETYPE Type, UINT PrimCount, const BYTE *Vertices, const BYTE *Indices)
{
    GLenum Mode;
    UINT Count;

    switch (Type) {
    case D3DPT_POINTLIST:     Mode = GL_POINTS;         Count = PrimCount;      break;
    case D3DPT_LINELIST:      Mode = GL_LINES;          Count = PrimCount * 2;  break;
    case D3DPT_LINESTRIP:     Mode = GL_LINE_STRIP;     Count = PrimCount + 1;  break;
    case D3DPT_TRIANGLELIST:  Mode = GL_TRIANGLES;      Count = PrimCount * 3;  break;
    case D3DPT_TRIANGLESTRIP: Mode = GL_TRIANGLE_STRIP; Count = PrimCount + 2;  break;
    case D3DPT_TRIANGLEFAN:   Mode = GL_TRIANGLE_FAN;   Count = PrimCount + 2;  break;
    default: return;
    }
    if (PrimCount == 0 || Vertices == NULL || Ctx->Rt == NULL || Ctx->VbStride == 0) {
        return;
    }
    StateTarget(Ctx);
    if (!StateApply(Ctx, Vertices)) {
        return;
    }
    if (Indices != NULL) {
        glDrawElements(Mode, Count, Ctx->IbStride == 4 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, Indices);
    } else {
        glDrawArrays(Mode, 0, Count);
    }
    Ctx->Rt->GlDirty = TRUE;
    Ctx->Drawn = TRUE;
}

// The frame of the context into the memory of its target, where the run-time presents it from. At
// the end of a scene, and after commands outside of one that drew (a clear and nothing else).
static void FrameToMemory(CTX *Ctx)
{
    if (Ctx->Rt != NULL && Ctx->Rt->GlDirty && Ctx->Rt->LevelCount == 1 && !Ctx->Rt->IsTexture) {
        SurfReadBack(Ctx->Rt);
    }
    Ctx->Drawn = FALSE;
}

static void TexBlt(CTX *Ctx, const D3DHAL_DP2TEXBLT *Blt)
{
    SURF *Dst = SurfFromHandle(Ctx->Dd, Blt->dwDDDestSurface);
    SURF *Src = SurfFromHandle(Ctx->Dd, Blt->dwDDSrcSurface);
    if (Dst == NULL || Src == NULL || Dst->Fmt == NULL || Dst->Fmt != Src->Fmt) {
        return;
    }
    // (level by level, as far as both chains go)
    for (UINT i = 0; i < Dst->LevelCount && i < Src->LevelCount; i++) {
        SURF *d = Dst->Level[i], *s = Src->Level[i];
        if (d->Fmt->Dxt != 0) {
            // (blocks: a level of the same size whole, nothing else)
            if (d->Width == s->Width && d->Height == s->Height && d->Pitch == s->Pitch) {
                memcpy(d->Bits, s->Bits, d->Pitch * ((d->Height + 3) / 4));
                d->MemDirty = TRUE;
            }
            continue;
        }
        LONG l = Blt->rSrc.left >> i, t = Blt->rSrc.top >> i;
        LONG w = max((Blt->rSrc.right - Blt->rSrc.left) >> i, 1), h = max((Blt->rSrc.bottom - Blt->rSrc.top) >> i, 1);
        LONG dx = Blt->pDest.x >> i, dy = Blt->pDest.y >> i;
        if (l + w > (LONG)s->Width) w = s->Width - l;
        if (t + h > (LONG)s->Height) h = s->Height - t;
        if (dx + w > (LONG)d->Width) w = d->Width - dx;
        if (dy + h > (LONG)d->Height) h = d->Height - dy;
        for (LONG y = 0; y < h && w > 0; y++) {
            memcpy(d->Bits + (dy + y) * d->Pitch + dx * d->Fmt->Bytes,
                   s->Bits + (t + y) * s->Pitch + l * s->Fmt->Bytes, w * d->Fmt->Bytes);
        }
        d->MemDirty = TRUE;
    }
}

DWORD APIENTRY PixpDrawPrimitives2(LPD3DHAL_DRAWPRIMITIVES2DATA Data)
{
    CTX *Ctx = CtxFromHandle(Data->dwhContext);
    if (Ctx == NULL || Data->lpDDCommands == NULL || !GlStart()) {
        Data->ddrval = D3DHAL_CONTEXT_BAD;
        return DDHAL_DRIVER_HANDLED;
    }
    const BYTE *Start = (const BYTE *)Data->lpDDCommands->lpGbl->fpVidMem;
    const BYTE *p = Start + Data->dwCommandOffset;
    const BYTE *End = p + Data->dwCommandLength;
    const BYTE *User = (Data->dwFlags & D3DHALDP2_USERMEMVERTICES) && Data->lpVertices != NULL
                       ? (const BYTE *)Data->lpVertices + Data->dwVertexOffset : NULL;

    Data->ddrval = D3D_OK;
    while (p + sizeof(D3DHAL_DP2COMMAND) <= End) {
        const D3DHAL_DP2COMMAND *Cmd = (const D3DHAL_DP2COMMAND *)p;
        const BYTE *Arg = p + sizeof(D3DHAL_DP2COMMAND);
        UINT n = Cmd->wStateCount;
        const BYTE *Base = Ctx->VbUser ? User : Ctx->Vb != NULL ? Ctx->Vb->Bits : NULL;
        const BYTE *IBase = Ctx->Ib != NULL ? Ctx->Ib->Bits : NULL;

        switch (Cmd->bCommand) {
        case D3DDP2OP_RENDERSTATE: {
            const D3DHAL_DP2RENDERSTATE *Rs = (const D3DHAL_DP2RENDERSTATE *)Arg;
            for (UINT i = 0; i < n; i++) {
                if (Rs[i].RenderState == D3DRENDERSTATE_SCENECAPTURE) {
                    Ctx->InScene = Rs[i].dwState != 0;
                    if (!Ctx->InScene) {
                        FrameToMemory(Ctx);
                    }
                } else if ((DWORD)Rs[i].RenderState < MAX_RS) {
                    Ctx->Rs[Rs[i].RenderState] = Rs[i].dwState;
                    if (Data->lpdwRStates != NULL) {
                        Data->lpdwRStates[Rs[i].RenderState] = Rs[i].dwState;
                    }
                }
            }
            StateInvalidate();
            p = Arg + n * sizeof(D3DHAL_DP2RENDERSTATE);
            break;
        }
        case D3DDP2OP_TEXTURESTAGESTATE: {
            const D3DHAL_DP2TEXTURESTAGESTATE *Ts = (const D3DHAL_DP2TEXTURESTAGESTATE *)Arg;
            for (UINT i = 0; i < n; i++) {
                if (Ts[i].wStage < 8 && Ts[i].TSState < MAX_TSS) {
                    Ctx->Tss[Ts[i].wStage][Ts[i].TSState] = Ts[i].dwValue;
                }
            }
            StateInvalidate();
            p = Arg + n * sizeof(D3DHAL_DP2TEXTURESTAGESTATE);
            break;
        }
        case D3DDP2OP_VIEWPORTINFO:
            if (n > 0) {
                Ctx->Vp = ((const D3DHAL_DP2VIEWPORTINFO *)Arg)[n - 1];
            }
            StateInvalidate();
            p = Arg + n * sizeof(D3DHAL_DP2VIEWPORTINFO);
            break;
        case D3DDP2OP_WINFO:
            p = Arg + n * sizeof(D3DHAL_DP2WINFO);
            break;
        case D3DDP2OP_ZRANGE:
            p = Arg + n * sizeof(D3DHAL_DP2ZRANGE);
            break;
        case D3DDP2OP_SETRENDERTARGET: {
            const D3DHAL_DP2SETRENDERTARGET *Rt = (const D3DHAL_DP2SETRENDERTARGET *)Arg;
            if (n > 0) {
                if (Ctx->Drawn) {
                    FrameToMemory(Ctx);
                }
                SURF *Color = SurfFromHandle(Ctx->Dd, Rt[n - 1].hRenderTarget);
                SURF *Depth = SurfFromHandle(Ctx->Dd, Rt[n - 1].hZBuffer);
                if (Color != NULL && Color->Kind == SK_COLOR) {
                    Ctx->Rt = Color;
                    Ctx->Zb = Depth != NULL && Depth->Kind == SK_DEPTH ? Depth : NULL;
                } else {
                    Trace("pixpd3d8: SETRENDERTARGET: handle %lu is no colour surface\n", Rt[n - 1].hRenderTarget);
                }
            }
            StateInvalidate();
            p = Arg + n * sizeof(D3DHAL_DP2SETRENDERTARGET);
            break;
        }
        case D3DDP2OP_CLEAR:
            Clear(Ctx, (const D3DHAL_DP2CLEAR *)Arg, n);
            p = Arg + sizeof(D3DHAL_DP2CLEAR) - sizeof(RECT) + n * sizeof(RECT);
            break;
        case D3DDP2OP_SETVERTEXSHADER:
            if (n > 0) {
                Ctx->Fvf = ((const D3DHAL_DP2VERTEXSHADER *)Arg)[n - 1].dwHandle;
            }
            p = Arg + n * sizeof(D3DHAL_DP2VERTEXSHADER);
            break;
        case D3DDP2OP_SETSTREAMSOURCE: {
            const D3DHAL_DP2SETSTREAMSOURCE *Ss = (const D3DHAL_DP2SETSTREAMSOURCE *)Arg;
            for (UINT i = 0; i < n; i++) {
                if (Ss[i].dwStream == 0) {
                    Ctx->Vb = SurfFromHandle(Ctx->Dd, Ss[i].dwVBHandle);
                    Ctx->VbUser = FALSE;
                    Ctx->VbStride = Ss[i].dwStride;
                }
            }
            p = Arg + n * sizeof(D3DHAL_DP2SETSTREAMSOURCE);
            break;
        }
        case D3DDP2OP_SETSTREAMSOURCEUM: {
            const D3DHAL_DP2SETSTREAMSOURCEUM *Ss = (const D3DHAL_DP2SETSTREAMSOURCEUM *)Arg;
            for (UINT i = 0; i < n; i++) {
                if (Ss[i].dwStream == 0) {
                    Ctx->Vb = NULL;
                    Ctx->VbUser = TRUE;
                    Ctx->VbStride = Ss[i].dwStride;
                }
            }
            p = Arg + n * sizeof(D3DHAL_DP2SETSTREAMSOURCEUM);
            break;
        }
        case D3DDP2OP_SETINDICES: {
            const D3DHAL_DP2SETINDICES *Si = (const D3DHAL_DP2SETINDICES *)Arg;
            if (n > 0) {
                Ctx->Ib = SurfFromHandle(Ctx->Dd, Si[n - 1].dwVBHandle);
                Ctx->IbStride = Si[n - 1].dwStride;
            }
            p = Arg + n * sizeof(D3DHAL_DP2SETINDICES);
            break;
        }
        case D3DDP2OP_DRAWPRIMITIVE: {
            const D3DHAL_DP2DRAWPRIMITIVE *Dp = (const D3DHAL_DP2DRAWPRIMITIVE *)Arg;
            for (UINT i = 0; i < n && Base != NULL; i++) {
                Draw(Ctx, Dp[i].primType, Dp[i].PrimitiveCount, Base + Dp[i].VStart * Ctx->VbStride, NULL);
            }
            p = Arg + n * sizeof(D3DHAL_DP2DRAWPRIMITIVE);
            break;
        }
        case D3DDP2OP_DRAWINDEXEDPRIMITIVE: {
            const D3DHAL_DP2DRAWINDEXEDPRIMITIVE *Dp = (const D3DHAL_DP2DRAWINDEXEDPRIMITIVE *)Arg;
            for (UINT i = 0; i < n && Base != NULL && IBase != NULL; i++) {
                Draw(Ctx, Dp[i].primType, Dp[i].PrimitiveCount, Base + Dp[i].BaseVertexIndex * (INT)Ctx->VbStride,
                     IBase + Dp[i].StartIndex * Ctx->IbStride);
            }
            p = Arg + n * sizeof(D3DHAL_DP2DRAWINDEXEDPRIMITIVE);
            break;
        }
        case D3DDP2OP_DRAWPRIMITIVE2: {
            const D3DHAL_DP2DRAWPRIMITIVE2 *Dp = (const D3DHAL_DP2DRAWPRIMITIVE2 *)Arg;
            for (UINT i = 0; i < n && Base != NULL; i++) {
                Draw(Ctx, Dp[i].primType, Dp[i].PrimitiveCount, Base + Dp[i].FirstVertexOffset, NULL);
            }
            p = Arg + n * sizeof(D3DHAL_DP2DRAWPRIMITIVE2);
            break;
        }
        case D3DDP2OP_DRAWINDEXEDPRIMITIVE2: {
            const D3DHAL_DP2DRAWINDEXEDPRIMITIVE2 *Dp = (const D3DHAL_DP2DRAWINDEXEDPRIMITIVE2 *)Arg;
            for (UINT i = 0; i < n && Base != NULL && IBase != NULL; i++) {
                Draw(Ctx, Dp[i].primType, Dp[i].PrimitiveCount, Base + Dp[i].BaseVertexOffset,
                     IBase + Dp[i].StartIndexOffset);
            }
            p = Arg + n * sizeof(D3DHAL_DP2DRAWINDEXEDPRIMITIVE2);
            break;
        }
        case D3DDP2OP_CLIPPEDTRIANGLEFAN: {
            const D3DHAL_CLIPPEDTRIANGLEFAN *Dp = (const D3DHAL_CLIPPEDTRIANGLEFAN *)Arg;
            for (UINT i = 0; i < n && Base != NULL; i++) {
                Draw(Ctx, D3DPT_TRIANGLEFAN, Dp[i].PrimitiveCount, Base + Dp[i].FirstVertexOffset, NULL);
            }
            p = Arg + n * sizeof(D3DHAL_CLIPPEDTRIANGLEFAN);
            break;
        }
        case D3DDP2OP_TEXBLT: {
            const D3DHAL_DP2TEXBLT *Blt = (const D3DHAL_DP2TEXBLT *)Arg;
            for (UINT i = 0; i < n; i++) {
                TexBlt(Ctx, &Blt[i]);
            }
            p = Arg + n * sizeof(D3DHAL_DP2TEXBLT);
            break;
        }
        case D3DDP2OP_ADDDIRTYRECT: {
            const D3DHAL_DP2ADDDIRTYRECT *Dr = (const D3DHAL_DP2ADDDIRTYRECT *)Arg;
            for (UINT i = 0; i < n; i++) {
                SURF *Surf = SurfFromHandle(Ctx->Dd, Dr[i].dwSurface);
                for (UINT l = 0; Surf != NULL && l < Surf->LevelCount; l++) {
                    Surf->Level[l]->MemDirty = TRUE;
                }
            }
            p = Arg + n * sizeof(D3DHAL_DP2ADDDIRTYRECT);
            break;
        }
        // (what the device has nothing to do for)
        case D3DDP2OP_STATESET:         p = Arg + n * sizeof(D3DHAL_DP2STATESET); break;
        case D3DDP2OP_SETPRIORITY:      p = Arg + n * sizeof(D3DHAL_DP2SETPRIORITY); break;
        case D3DDP2OP_SETTEXLOD:        p = Arg + n * sizeof(D3DHAL_DP2SETTEXLOD); break;
        case D3DDP2OP_SETPALETTE:       p = Arg + n * sizeof(D3DHAL_DP2SETPALETTE); break;
        case D3DDP2OP_ADDDIRTYBOX:      p = Arg + n * sizeof(D3DHAL_DP2ADDDIRTYBOX); break;
        case D3DDP2OP_BUFFERBLT:        p = Arg + n * sizeof(D3DHAL_DP2BUFFERBLT); break;
        case D3DDP2OP_VOLUMEBLT:        p = Arg + n * sizeof(D3DHAL_DP2VOLUMEBLT); break;
        case D3DDP2OP_SETCLIPPLANE:     p = Arg + n * sizeof(D3DHAL_DP2SETCLIPPLANE); break;
        case D3DDP2OP_UPDATEPALETTE: {
            const D3DHAL_DP2UPDATEPALETTE *Up = (const D3DHAL_DP2UPDATEPALETTE *)Arg;
            p = Arg + sizeof(D3DHAL_DP2UPDATEPALETTE) + Up->wNumEntries * sizeof(DWORD);
            break;
        }
        default:
            Trace("pixpd3d8: command %u (count %u) is not one the device knows\n", Cmd->bCommand, n);
            Data->dwErrorOffset = (DWORD)(p - Start);
            Data->ddrval = D3DERR_COMMAND_UNPARSED;
            p = End;
            break;
        }
    }
    if (!Ctx->InScene && Ctx->Drawn) {
        FrameToMemory(Ctx);
    }
    return DDHAL_DRIVER_HANDLED;
}
