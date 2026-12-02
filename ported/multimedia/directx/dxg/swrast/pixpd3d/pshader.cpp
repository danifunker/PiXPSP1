// pixpd3d8.dll: pixel shaders. The port's own.
//
// A pixel shader of Direct3D 8 (versions 1.0 to 1.4) is a list of tokens: one for each instruction,
// one for each of its registers. It is written out as the statements of a GLSL fragment shader, which
// state.cpp puts between its own start (the samplers, the texture coordinates) and its own end (the
// alpha test, the fog). The registers are variables of four components:
//      r0..r5      temporaries; r0 is the colour when the shader ends
//      v0, v1      the diffuse and the specular colour
//      c0..c7      the constants (SetPixelShaderConstant: the uniforms uC[]), or what `def` gave
//      t0..t5      up to 1.3: the texture coordinates of a stage until an instruction of the texture
//                  kind writes the register; 1.4: the texture coordinates, read only
// The run-time has checked the shader before the device sees it (d3d8\shval), so the translator
// trusts the form of what it reads and only keeps inside its buffer.
#include "pch.h"
#include "pixpd3d.h"
#include <stdio.h>
#include <stdarg.h>

static DWORD g_PsSerial;

void PsCreate(CTX *Ctx, DWORD Handle, const DWORD *Code, UINT Bytes)
{
    UINT Count = Bytes / sizeof(DWORD);
    PsDelete(Ctx, Handle);
    PSHADER *Ps = (PSHADER *)malloc(sizeof(PSHADER) + (Count + 1) * sizeof(DWORD));
    if (Ps == NULL) {
        return;
    }
    Ps->Handle = Handle;
    Ps->Serial = ++g_PsSerial;
    Ps->Count = Count;
    memcpy(Ps->Code, Code, Count * sizeof(DWORD));
    Ps->Code[Count] = D3DSIO_END;       // (whatever the size said, the walk ends)
    Ps->Next = Ctx->Shaders;
    Ctx->Shaders = Ps;
    Trace("pixpd3d8: pixel shader %lu, version %lu.%lu, %u tokens\n", Handle,
          Count > 0 ? (Code[0] >> 8) & 255 : 0, Count > 0 ? Code[0] & 255 : 0, Count);
}

void PsDelete(CTX *Ctx, DWORD Handle)
{
    for (PSHADER **Link = &Ctx->Shaders; *Link != NULL; Link = &(*Link)->Next) {
        PSHADER *Ps = *Link;
        if (Ps->Handle == Handle) {
            *Link = Ps->Next;
            if (Ctx->Ps == Ps) {
                Ctx->Ps = NULL;
            }
            StateForgetShader(Ps->Serial);
            free(Ps);
            return;
        }
    }
}

void PsSet(CTX *Ctx, DWORD Handle)
{
    Ctx->Ps = NULL;
    for (PSHADER *Ps = Ctx->Shaders; Ps != NULL && Handle != 0; Ps = Ps->Next) {
        if (Ps->Handle == Handle) {
            Ctx->Ps = Ps;
            return;
        }
    }
    if (Handle != 0) {
        Trace("pixpd3d8: pixel shader %lu is set and was never made\n", Handle);
    }
}

void PsFree(CTX *Ctx)
{
    while (Ctx->Shaders != NULL) {
        PsDelete(Ctx, Ctx->Shaders->Handle);
    }
}

//
// The translator
//
struct PSOUT {
    char   *s, *End;
    UINT    Version;            // 0x0101 .. 0x0104
    const BYTE *Flags;          // of each stage, as state.cpp has them: 1 a texture, 2 and 4 projected, 8 a cube
    UINT    Temp;               // the temporaries written so far: x0, x1, ...
    char    Pending[160];       // the assignment of the instruction before, held for one issued with it
    UINT    Pad;                // rows of a matrix taken so far (texm3x2pad, texm3x3pad)
};

static void Put(PSOUT *o, const char *Format, ...)
{
    va_list Args;
    if (o->End - o->s < 1000) {
        return;
    }
    va_start(Args, Format);
    o->s += _vsnprintf(o->s, 999, Format, Args);
    va_end(Args);
}

static void Flush(PSOUT *o)
{
    if (o->Pending[0] != 0) {
        Put(o, "%s", o->Pending);
        o->Pending[0] = 0;
    }
}

static const char *RegName(DWORD Token, char *Buffer)
{
    static const char Kind[8] = { 'r', 'v', 'c', 't', 'r', 'r', 'r', 'r' };
    sprintf(Buffer, "%c%lu", Kind[(Token & D3DSP_REGTYPE_MASK) >> D3DSP_REGTYPE_SHIFT], (Token & D3DSP_REGNUM_MASK) & 7);
    return Buffer;
}

// A source register with its selection of components and its modifier, as an expression of four
// components
static const char *Source(DWORD Token, char *Buffer)
{
    char Name[8], Sel[40], *p = Sel;
    DWORD Swizzle = (Token & D3DSP_SWIZZLE_MASK) >> D3DSP_SWIZZLE_SHIFT;
    DWORD Mod = Token & D3DSP_SRCMOD_MASK;

    p += sprintf(p, "%s", RegName(Token, Name));
    if (Swizzle != 0xE4) {
        *p++ = '.';
        for (UINT i = 0; i < 4; i++) {
            *p++ = "xyzw"[(Swizzle >> (2 * i)) & 3];
        }
        *p = 0;
    }
    switch (Mod) {
    case D3DSPSM_NEG:       sprintf(Buffer, "(-%s)", Sel); break;
    case D3DSPSM_BIAS:      sprintf(Buffer, "(%s - 0.5)", Sel); break;
    case D3DSPSM_BIASNEG:   sprintf(Buffer, "(0.5 - %s)", Sel); break;
    case D3DSPSM_SIGN:      sprintf(Buffer, "(%s * 2.0 - 1.0)", Sel); break;
    case D3DSPSM_SIGNNEG:   sprintf(Buffer, "(1.0 - %s * 2.0)", Sel); break;
    case D3DSPSM_COMP:      sprintf(Buffer, "(1.0 - %s)", Sel); break;
    case D3DSPSM_X2:        sprintf(Buffer, "(%s * 2.0)", Sel); break;
    case D3DSPSM_X2NEG:     sprintf(Buffer, "(%s * -2.0)", Sel); break;
    // (1.4, the coordinates of texld and texcrd: divided by the third or the fourth)
    case D3DSPSM_DZ:        sprintf(Buffer, "(%s / %s.z)", Sel, Name); break;
    case D3DSPSM_DW:        sprintf(Buffer, "(%s / %s.w)", Sel, Name); break;
    default:                sprintf(Buffer, "%s", Sel); break;
    }
    return Buffer;
}

// The texture of a stage looked up at coordinates (an expression of three components at least)
static const char *Lookup(const PSOUT *o, UINT Stage, const char *Coord, char *Buffer)
{
    BYTE Flags = Stage < MAX_STAGES ? o->Flags[Stage] : 0;
    if (!(Flags & 1)) {
        sprintf(Buffer, "vec4(0.0, 0.0, 0.0, 1.0)");       // (no texture: opaque black)
    } else if (Flags & 8) {
        sprintf(Buffer, "textureCube(uS%u, (%s).xyz)", Stage, Coord);
    } else {
        sprintf(Buffer, "texture2D(uS%u, (%s).xy)", Stage, Coord);
    }
    return Buffer;
}

// What an instruction made (the temporary x<n>) goes to its register: shifted, clamped, the
// components the instruction names. Held back until the next instruction is known not to be issued
// together with this one.
static void Assign(PSOUT *o, DWORD Dest, UINT n)
{
    char Name[8], Mask[8], *m = Mask, *p = o->Pending;
    DWORD Shift = (Dest & D3DSP_DSTSHIFT_MASK) >> D3DSP_DSTSHIFT_SHIFT;
    DWORD Write = (Dest & D3DSP_WRITEMASK_ALL) >> 16;

    switch (Shift) {
    case 1:  p += sprintf(p, "    x%u *= 2.0;\n", n); break;
    case 2:  p += sprintf(p, "    x%u *= 4.0;\n", n); break;
    case 3:  p += sprintf(p, "    x%u *= 8.0;\n", n); break;
    case 15: p += sprintf(p, "    x%u *= 0.5;\n", n); break;
    case 14: p += sprintf(p, "    x%u *= 0.25;\n", n); break;
    case 13: p += sprintf(p, "    x%u *= 0.125;\n", n); break;
    }
    if (Dest & D3DSPDM_SATURATE) {
        p += sprintf(p, "    x%u = clamp(x%u, 0.0, 1.0);\n", n, n);
    }
    if (Write == 0 || Write == 15) {
        sprintf(p, "    %s = x%u;\n", RegName(Dest, Name), n);
        return;
    }
    for (UINT i = 0; i < 4; i++) {
        if (Write & (1 << i)) {
            *m++ = "xyzw"[i];
        }
    }
    *m = 0;
    sprintf(p, "    %s.%s = x%u.%s;\n", RegName(Dest, Name), Mask, n, Mask);
}

// How many source registers follow the destination of an instruction
static UINT SourceCount(UINT Version, DWORD Op)
{
    switch (Op) {
    case D3DSIO_NOP: case D3DSIO_TEXKILL: case D3DSIO_TEXDEPTH:
        return 0;
    case D3DSIO_TEX: case D3DSIO_TEXCOORD:
        return Version >= 0x0104 ? 1 : 0;
    case D3DSIO_MOV: case D3DSIO_TEXBEM: case D3DSIO_TEXBEML: case D3DSIO_TEXREG2AR: case D3DSIO_TEXREG2GB:
    case D3DSIO_TEXREG2RGB: case D3DSIO_TEXM3x2PAD: case D3DSIO_TEXM3x2TEX: case D3DSIO_TEXM3x2DEPTH:
    case D3DSIO_TEXM3x3PAD: case D3DSIO_TEXM3x3TEX: case D3DSIO_TEXM3x3: case D3DSIO_TEXM3x3VSPEC:
    case D3DSIO_TEXDP3: case D3DSIO_TEXDP3TEX: case D3DSIO_TEXM3x3DIFF:
        return 1;
    case D3DSIO_ADD: case D3DSIO_SUB: case D3DSIO_MUL: case D3DSIO_DP3: case D3DSIO_DP4: case D3DSIO_TEXM3x3SPEC:
    case D3DSIO_BEM:
        return 2;
    case D3DSIO_MAD: case D3DSIO_LRP: case D3DSIO_CND: case D3DSIO_CMP:
        return 3;
    }
    return 0;
}

// The statements of the shader. Before them stand the samplers uS<n>, the coordinates vT<n> and the
// uniforms uC[8], uBem<n> (the bump matrix of a stage: 00, 01, 10, 11) and uLum<n> (the scale and
// the offset of its luminance); after them the colour is r0.
char *PsWrite(const PSHADER *Ps, char *s, char *End, const BYTE *StageFlags)
{
    PSOUT Out, *o = &Out;
    const DWORD *p = Ps->Code, *Last = Ps->Code + Ps->Count;
    BOOL Defined[8];
    float Def[8][4];
    char A[64], B[64], C[64], L[700], Co[16];

    ZeroMemory(o, sizeof(*o));
    o->s = s;
    o->End = End;
    o->Flags = StageFlags;
    o->Version = Ps->Count > 0 ? (*p++ & 0xFFFF) : 0x0101;
    ZeroMemory(Defined, sizeof(Defined));

    // (the constants a shader defines itself come first, wherever they stand)
    for (const DWORD *q = p; q < Last && (*q & 0xFFFF) != D3DSIO_END; ) {
        DWORD Op = *q & 0xFFFF;
        if (Op == D3DSIO_COMMENT) {
            q += 1 + ((*q & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT);
        } else if (Op == D3DSIO_DEF) {
            UINT n = q[1] & 7;
            Defined[n] = TRUE;
            memcpy(Def[n], q + 2, sizeof(Def[n]));
            q += 6;
        } else if (Op == D3DSIO_PHASE) {
            q += 1;
        } else {
            q += 2 + SourceCount(o->Version, Op);
            if (Op == D3DSIO_NOP) {
                q -= 1;
            }
        }
    }
    Put(o, "    vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0), r3 = vec4(0.0), r4 = vec4(0.0), r5 = vec4(0.0);\n"
           "    vec4 v0 = gl_Color, v1 = gl_SecondaryColor;\n"
           "    vec4 t0 = vT0, t1 = vT1, t2 = vT2, t3 = vT3, t4 = vec4(0.0), t5 = vec4(0.0);\n"
           "    float pu = 0.0, pv = 0.0;\n");
    for (UINT i = 0; i < 8; i++) {
        if (Defined[i]) {
            Put(o, "    vec4 c%u = vec4(%f, %f, %f, %f);\n", i, Def[i][0], Def[i][1], Def[i][2], Def[i][3]);
        } else {
            Put(o, "    vec4 c%u = uC[%u];\n", i, i);
        }
    }

    while (p < Last && (*p & 0xFFFF) != D3DSIO_END) {
        const DWORD Token = *p++, Op = Token & 0xFFFF;
        if (Op == D3DSIO_COMMENT) {
            p += (Token & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT;
            continue;
        }
        if (Op == D3DSIO_DEF) {
            p += 5;
            continue;
        }
        if (Op == D3DSIO_NOP || Op == D3DSIO_PHASE) {
            continue;
        }
        const DWORD Dest = *p++;
        const UINT Sources = SourceCount(o->Version, Op);
        const DWORD S0 = Sources > 0 ? p[0] : 0, S1 = Sources > 1 ? p[1] : 0, S2 = Sources > 2 ? p[2] : 0;
        const UINT n = (Dest & D3DSP_REGNUM_MASK) & 7;      // of the destination: for a texture instruction, the stage
        const UINT Stage = n < MAX_STAGES ? n : 0;
        char Name[8];
        p += Sources;
        RegName(Dest, Name);
        if (Sources > 0) Source(S0, A);
        if (Sources > 1) Source(S1, B);
        if (Sources > 2) Source(S2, C);

        //
        // the instructions that compute
        //
        const char *Expr = NULL;
        char E[512];
        switch (Op) {
        case D3DSIO_MOV: sprintf(E, "%s", A); Expr = E; break;
        case D3DSIO_ADD: sprintf(E, "%s + %s", A, B); Expr = E; break;
        case D3DSIO_SUB: sprintf(E, "%s - %s", A, B); Expr = E; break;
        case D3DSIO_MUL: sprintf(E, "%s * %s", A, B); Expr = E; break;
        case D3DSIO_MAD: sprintf(E, "%s * %s + %s", A, B, C); Expr = E; break;
        case D3DSIO_LRP: sprintf(E, "mix(%s, %s, %s)", C, B, A); Expr = E; break;
        case D3DSIO_DP3: sprintf(E, "vec4(dot((%s).xyz, (%s).xyz))", A, B); Expr = E; break;
        case D3DSIO_DP4: sprintf(E, "vec4(dot(%s, %s))", A, B); Expr = E; break;
        case D3DSIO_CND:
            // (up to 1.3 the condition is the alpha of r0 alone; 1.4 compares each component)
            if (o->Version >= 0x0104) {
                sprintf(E, "mix(%s, %s, vec4(greaterThan(%s, vec4(0.5))))", C, B, A);
            } else {
                sprintf(E, "((%s).w > 0.5 ? %s : %s)", A, B, C);
            }
            Expr = E;
            break;
        case D3DSIO_CMP: sprintf(E, "mix(%s, %s, vec4(greaterThanEqual(%s, vec4(0.0))))", C, B, A); Expr = E; break;
        case D3DSIO_BEM:
            // (1.4: r.rg = s0.rg + the bump matrix of the stage times s1.rg)
            sprintf(E, "vec4((%s).x + uBem%u.x * (%s).x + uBem%u.z * (%s).y, (%s).y + uBem%u.y * (%s).x + uBem%u.w * (%s).y, 0.0, 0.0)",
                    A, Stage, B, Stage, B, A, Stage, B, Stage, B);
            Expr = E;
            break;
        }
        if (Expr != NULL) {
            const UINT x = o->Temp++;
            if (!(Token & D3DSI_COISSUE)) {
                Flush(o);
            }
            Put(o, "    vec4 x%u = vec4(%s);\n", x, Expr);
            Flush(o);       // (one issued with the instruction before has read what that one read)
            Assign(o, Dest, x);
            continue;
        }

        //
        // the instructions that look textures up
        //
        Flush(o);
        sprintf(Co, "vT%u", Stage);
        switch (Op) {
        case D3DSIO_TEX:
            if (o->Version >= 0x0104) {
                // (texld r<n>, coordinates: the texture of stage n)
                Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, A, L));
            } else if ((o->Flags[Stage] & (1 | 8)) == 1 && (o->Flags[Stage] & 4)) {
                Put(o, "    %s = texture2DProj(uS%u, vT%u);\n", Name, Stage, Stage);
            } else if ((o->Flags[Stage] & (1 | 8)) == 1 && (o->Flags[Stage] & 2)) {
                Put(o, "    %s = texture2DProj(uS%u, vT%u.xyz);\n", Name, Stage, Stage);
            } else {
                Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, Co, L));
            }
            break;
        case D3DSIO_TEXCOORD:
            if (o->Version >= 0x0104) {
                Put(o, "    %s = vec4((%s).xyz, 1.0);\n", Name, A);                 // texcrd
            } else {
                Put(o, "    %s = vec4(clamp(vT%u.xyz, 0.0, 1.0), 1.0);\n", Name, Stage);
            }
            break;
        case D3DSIO_TEXKILL:
            // (up to 1.3 a texture register that was not written holds its coordinates)
            Put(o, "    if (any(lessThan(%s.xyz, vec3(0.0)))) discard;\n", Name);
            break;
        case D3DSIO_TEXBEM:
        case D3DSIO_TEXBEML:
            sprintf(E, "vec3(vT%u.x + uBem%u.x * (%s).x + uBem%u.z * (%s).y, vT%u.y + uBem%u.y * (%s).x + uBem%u.w * (%s).y, 0.0)",
                    Stage, Stage, A, Stage, A, Stage, Stage, A, Stage, A);
            Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, E, L));
            if (Op == D3DSIO_TEXBEML) {
                Put(o, "    %s.xyz *= (%s).z * uLum%u.x + uLum%u.y;\n", Name, A, Stage, Stage);
            }
            break;
        case D3DSIO_TEXREG2AR:
            sprintf(E, "vec3((%s).w, (%s).x, 0.0)", A, A);
            Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, E, L));
            break;
        case D3DSIO_TEXREG2GB:
            sprintf(E, "vec3((%s).y, (%s).z, 0.0)", A, A);
            Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, E, L));
            break;
        case D3DSIO_TEXREG2RGB:
            Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, A, L));
            break;
        case D3DSIO_TEXM3x2PAD:
        case D3DSIO_TEXM3x3PAD:
            Put(o, "    %s = dot(vT%u.xyz, (%s).xyz);\n", o->Pad == 0 ? "pu" : "pv", Stage, A);
            o->Pad += 1;
            break;
        case D3DSIO_TEXM3x2TEX:
            sprintf(E, "vec3(pu, dot(vT%u.xyz, (%s).xyz), 0.0)", Stage, A);
            Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, E, L));
            o->Pad = 0;
            break;
        case D3DSIO_TEXM3x2DEPTH:
            Put(o, "    { float w = dot(vT%u.xyz, (%s).xyz); gl_FragDepth = w == 0.0 ? 1.0 : clamp(pu / w, 0.0, 1.0); }\n", Stage, A);
            o->Pad = 0;
            break;
        case D3DSIO_TEXM3x3TEX:
            sprintf(E, "vec3(pu, pv, dot(vT%u.xyz, (%s).xyz))", Stage, A);
            Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, E, L));
            o->Pad = 0;
            break;
        case D3DSIO_TEXM3x3:
        case D3DSIO_TEXM3x3DIFF:
            Put(o, "    %s = vec4(pu, pv, dot(vT%u.xyz, (%s).xyz), 1.0);\n", Name, Stage, A);
            o->Pad = 0;
            break;
        case D3DSIO_TEXM3x3SPEC:
        case D3DSIO_TEXM3x3VSPEC:
            // (the normal the three rows make, and the eye: a constant, or the fourth coordinates
            // of the three stages; looked up along the reflection)
            Put(o, "    {\n        vec3 N = vec3(pu, pv, dot(vT%u.xyz, (%s).xyz));\n", Stage, A);
            if (Op == D3DSIO_TEXM3x3SPEC) {
                Put(o, "        vec3 E = (%s).xyz;\n", B);
            } else {
                Put(o, "        vec3 E = vec3(vT%u.w, vT%u.w, vT%u.w);\n", Stage >= 2 ? Stage - 2 : 0, Stage >= 1 ? Stage - 1 : 0, Stage);
            }
            Put(o, "        vec3 R = 2.0 * dot(N, E) / max(dot(N, N), 0.000001) * N - E;\n");
            Put(o, "        %s = %s;\n    }\n", Name, Lookup(o, Stage, "R", L));
            o->Pad = 0;
            break;
        case D3DSIO_TEXDP3:
            Put(o, "    %s = vec4(dot(vT%u.xyz, (%s).xyz));\n", Name, Stage, A);
            break;
        case D3DSIO_TEXDP3TEX:
            sprintf(E, "vec3(dot(vT%u.xyz, (%s).xyz), 0.0, 0.0)", Stage, A);
            Put(o, "    %s = %s;\n", Name, Lookup(o, Stage, E, L));
            break;
        case D3DSIO_TEXDEPTH:
            // (1.4: the depth is r5.r / r5.g)
            Put(o, "    gl_FragDepth = %s.y == 0.0 ? 1.0 : clamp(%s.x / %s.y, 0.0, 1.0);\n", Name, Name, Name);
            break;
        default:
            Trace("pixpd3d8: pixel shader instruction %lu is not one the device knows\n", Op);
            break;
        }
    }
    Flush(o);
    *o->s = 0;
    return o->s;
}
