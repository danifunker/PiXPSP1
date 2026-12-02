// pixpd3d8.dll: the state of a context in OpenGL. The target is a frame buffer object on the texture
// of the target surface; the vertices are the transformed, lit vertices of Direct3D (screen position
// and 1/w, diffuse, specular, texture coordinates), put through one vertex shader that makes clip
// coordinates of them; the texture stage states become a fragment shader, written for each combination
// of them the program uses and kept.
//
// The rows: row y of Direct3D (0 at the top) is drawn to row y of OpenGL (0 at the bottom of its
// window coordinates, the first row of a texture and the first row glReadPixels returns). So memory
// and texture agree without turning anything over, a texture drawn to samples as any other, and the
// only consequence is the sense of rotation: clockwise on Direct3D's screen is counter-clockwise in
// OpenGL's.
#include "pch.h"
#include "pixpd3d.h"
#include <stdio.h>

enum { ATTR_POS, ATTR_DIFFUSE, ATTR_SPECULAR, ATTR_TEX0 };

struct STAGEKEY {
    BYTE ColorOp, ColorArg1, ColorArg2, ColorArg0;
    BYTE AlphaOp, AlphaArg1, AlphaArg2, AlphaArg0;
    BYTE Temp;          // the result goes to the temporary register
    BYTE Flags;         // 1: a texture is bound; 2: projected, by the third coordinate; 4: by the fourth;
                        // 8: it is a cube texture; 16: its alpha is a colour key, and the key is on;
                        // 32: and the key is off
};

struct KEY {
    STAGEKEY Stage[MAX_STAGES];
    BYTE Specular, Fog, AlphaFunc, Pad;
    DWORD Ps;           // the serial number of the pixel shader that takes the place of the stages
};

struct PROGRAM {
    KEY     Key;
    GLuint  Id;
    GLint   Vp, Factor, FogColor, FogParam, AlphaRef;
    GLint   Const[8], Bem[MAX_STAGES], Lum[MAX_STAGES];     // of a pixel shader
};

#define MAX_PROGRAMS 64
static PROGRAM g_Programs[MAX_PROGRAMS];
static UINT    g_ProgramCount;
static GLuint  g_VertexShader;
static GLuint  g_Fbo;
static SURF   *g_BoundRt, *g_BoundZb;
static BOOL    g_TargetDirty = TRUE, g_StateDirty = TRUE;
static CTX    *g_Applied;
static BOOL    g_SaidFvf;
static SURF   *g_Watch[MAX_STAGES];    // the textures bound whose memory DirectDraw may change

void StateInvalidate(void)
{
    g_TargetDirty = TRUE;
    g_StateDirty = TRUE;
    ZeroMemory(g_Watch, sizeof(g_Watch));
}

//
// The target
//
void StateTarget(CTX *Ctx)
{
    SURF *Rt = Ctx->Rt, *Zb = Ctx->Zb;

    BOOL Changed = Rt->MemDirty || (!Rt->Owned && SurfChanged(Rt));
    if (!g_TargetDirty && g_BoundRt == Rt && g_BoundZb == Zb && !Changed) {
        return;
    }
    if (g_Fbo == 0) {
        p_glGenFramebuffers(1, &g_Fbo);
    }
    if (Rt->Tex == 0 || !Rt->TexMade || Changed) {
        // (its memory first: what the program wrote into a locked target, or nothing yet)
        p_glActiveTexture(GL_TEXTURE0);
        SurfUpload(Rt);
        g_StateDirty = TRUE;
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, g_Fbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Rt->Tex, 0);
    if (Zb != NULL && Zb->Rb == 0) {
        p_glGenRenderbuffers(1, &Zb->Rb);
        p_glBindRenderbuffer(GL_RENDERBUFFER, Zb->Rb);
        p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, Zb->Width, Zb->Height);
    }
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, Zb != NULL ? Zb->Rb : 0);
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, Zb != NULL ? Zb->Rb : 0);
    if (g_BoundRt != Rt || g_BoundZb != Zb) {
        GLenum Status = p_glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (Status != GL_FRAMEBUFFER_COMPLETE) {
            Trace("pixpd3d8: the frame buffer of a %ux%u target (format %d) is not complete: %x\n",
                  Rt->Width, Rt->Height, Rt->Fmt->Format, Status);
        }
    }
    glViewport(0, 0, Rt->Width, Rt->Height);
    g_BoundRt = Rt;
    g_BoundZb = Zb;
    g_TargetDirty = FALSE;
}

//
// The shaders
//
static GLuint Compile(GLenum Type, const char *Source)
{
    GLuint Shader = p_glCreateShader(Type);
    GLint Ok = 0;
    p_glShaderSource(Shader, 1, &Source, NULL);
    p_glCompileShader(Shader);
    p_glGetShaderiv(Shader, GL_COMPILE_STATUS, &Ok);
    if (!Ok) {
        char Log[400];
        Log[0] = 0;
        p_glGetShaderInfoLog(Shader, sizeof(Log), NULL, Log);
        Trace("pixpd3d8: a shader does not compile: %s\n%s\n", Log, Source);
    }
    return Shader;
}

static const char g_VertexSource[] =
    "#version 120\n"
    "attribute vec4 aPos;\n"
    "attribute vec4 aDif;\n"
    "attribute vec4 aSpc;\n"
    "attribute vec4 aT0, aT1, aT2, aT3;\n"
    "uniform vec4 uVp;\n"
    "varying vec4 vT0, vT1, vT2, vT3;\n"
    "varying float vFogZ;\n"
    "void main() {\n"
    "    float w = aPos.w > 0.0 ? 1.0 / aPos.w : 1.0;\n"
    "    vec3 n = vec3((aPos.x + 0.5) * uVp.x - 1.0, (aPos.y + 0.5) * uVp.y - 1.0, aPos.z * 2.0 - 1.0);\n"
    "    gl_Position = vec4(n * w, w);\n"
    "    gl_FrontColor = aDif.zyxw;\n"
    "    gl_BackColor = aDif.zyxw;\n"
    "    gl_FrontSecondaryColor = aSpc.zyxw;\n"
    "    gl_BackSecondaryColor = aSpc.zyxw;\n"
    "    vT0 = aT0; vT1 = aT1; vT2 = aT2; vT3 = aT3;\n"
    "    vFogZ = aPos.z;\n"
    "}\n";

static const char *ArgName(DWORD Arg, char *Buffer)
{
    const char *Name;
    switch (Arg & D3DTA_SELECTMASK) {
    case D3DTA_DIFFUSE:  Name = "dif"; break;
    case D3DTA_CURRENT:  Name = "cur"; break;
    case D3DTA_TEXTURE:  Name = "tex"; break;
    case D3DTA_TFACTOR:  Name = "uTF"; break;
    case D3DTA_SPECULAR: Name = "spc"; break;
    case D3DTA_TEMP:     Name = "tmp"; break;
    default:             Name = "cur"; break;
    }
    if (Arg & D3DTA_COMPLEMENT) {
        sprintf(Buffer, (Arg & D3DTA_ALPHAREPLICATE) ? "(1.0 - %s).aaaa" : "(1.0 - %s)", Name);
    } else {
        sprintf(Buffer, (Arg & D3DTA_ALPHAREPLICATE) ? "%s.aaaa" : "%s", Name);
    }
    return Buffer;
}

// What an operation makes of its arguments x1, x2 (and x0), as a vec4 expression
static const char *OpExpr(DWORD Op)
{
    switch (Op) {
    case D3DTOP_SELECTARG1:                 return "x1";
    case D3DTOP_SELECTARG2:                 return "x2";
    case D3DTOP_MODULATE:                   return "x1 * x2";
    case D3DTOP_MODULATE2X:                 return "x1 * x2 * 2.0";
    case D3DTOP_MODULATE4X:                 return "x1 * x2 * 4.0";
    case D3DTOP_ADD:                        return "x1 + x2";
    case D3DTOP_ADDSIGNED:                  return "x1 + x2 - 0.5";
    case D3DTOP_ADDSIGNED2X:                return "(x1 + x2 - 0.5) * 2.0";
    case D3DTOP_SUBTRACT:                   return "x1 - x2";
    case D3DTOP_ADDSMOOTH:                  return "x1 + x2 - x1 * x2";
    case D3DTOP_BLENDDIFFUSEALPHA:          return "mix(x2, x1, dif.a)";
    case D3DTOP_BLENDTEXTUREALPHA:          return "mix(x2, x1, tex.a)";
    case D3DTOP_BLENDFACTORALPHA:           return "mix(x2, x1, uTF.a)";
    case D3DTOP_BLENDTEXTUREALPHAPM:        return "x1 + x2 * (1.0 - tex.a)";
    case D3DTOP_BLENDCURRENTALPHA:          return "mix(x2, x1, cur.a)";
    case D3DTOP_MODULATEALPHA_ADDCOLOR:     return "vec4(x1.rgb + x1.a * x2.rgb, x1.a)";
    case D3DTOP_MODULATECOLOR_ADDALPHA:     return "vec4(x1.rgb * x2.rgb + x1.a, x1.a)";
    case D3DTOP_MODULATEINVALPHA_ADDCOLOR:  return "vec4((1.0 - x1.a) * x2.rgb + x1.rgb, x1.a)";
    case D3DTOP_MODULATEINVCOLOR_ADDALPHA:  return "vec4((1.0 - x1.rgb) * x2.rgb + x1.a, x1.a)";
    case D3DTOP_DOTPRODUCT3:                return "vec4(clamp(4.0 * dot(x1.rgb - 0.5, x2.rgb - 0.5), 0.0, 1.0))";
    case D3DTOP_MULTIPLYADD:                return "x0 + x1 * x2";
    case D3DTOP_LERP:                       return "mix(x2, x1, x0)";
    default:                                return "x1";
    }
}

// A pixel shader goes: its number is never given again, and the programs made of it go too
void StateForgetShader(DWORD Serial)
{
    for (UINT i = 0; i < g_ProgramCount; ) {
        if (g_Programs[i].Key.Ps == Serial) {
            p_glUseProgram(0);
            p_glDeleteProgram(g_Programs[i].Id);
            g_Programs[i] = g_Programs[--g_ProgramCount];
        } else {
            i++;
        }
    }
    StateInvalidate();
}

static PROGRAM *ProgramFor(const KEY *Key, const PSHADER *Ps)
{
    for (UINT i = 0; i < g_ProgramCount; i++) {
        if (memcmp(&g_Programs[i].Key, Key, sizeof(KEY)) == 0) {
            return &g_Programs[i];
        }
    }

    char *Src = (char *)malloc(32768), *s = Src;
    char A1[32], A2[32], A0[32];
    if (Src == NULL) {
        return NULL;
    }
    s += sprintf(s,
        "#version 120\n"
        "uniform %s uS0;\nuniform %s uS1;\nuniform %s uS2;\nuniform %s uS3;\n"
        "uniform vec4 uTF, uFogC, uFogP;\n"
        "uniform vec4 uC[8], uBem0, uBem1, uBem2, uBem3, uLum0, uLum1, uLum2, uLum3;\n"
        "uniform float uARef;\n"
        "varying vec4 vT0, vT1, vT2, vT3;\n"
        "varying float vFogZ;\n"
        "void main() {\n"
        "    vec4 dif = gl_Color, spc = gl_SecondaryColor, cur = gl_Color, tmp = vec4(0.0), tex = vec4(1.0);\n",
        (Key->Stage[0].Flags & 8) ? "samplerCube" : "sampler2D", (Key->Stage[1].Flags & 8) ? "samplerCube" : "sampler2D",
        (Key->Stage[2].Flags & 8) ? "samplerCube" : "sampler2D", (Key->Stage[3].Flags & 8) ? "samplerCube" : "sampler2D");
    if (Ps != NULL) {
        // (a pixel shader: its statements, and what it leaves in r0 is the colour)
        BYTE Flags[MAX_STAGES];
        for (UINT i = 0; i < MAX_STAGES; i++) {
            Flags[i] = Key->Stage[i].Flags;
        }
        s = PsWrite(Ps, s, Src + 32768 - 2048, Flags);
        s += sprintf(s, "    cur = clamp(r0, 0.0, 1.0);\n");
    }
    for (UINT i = 0; i < MAX_STAGES && Ps == NULL; i++) {
        const STAGEKEY *St = &Key->Stage[i];
        if (St->ColorOp == 0 || St->ColorOp == D3DTOP_DISABLE) {
            break;
        }
        // (a stage with no texture set samples white: the default states draw the diffuse colour)
        if (St->Flags & 8) {
            s += sprintf(s, "    tex = textureCube(uS%u, vT%u.xyz);\n", i, i);
        } else if (St->Flags & 1) {
            if (St->Flags & 4) {
                s += sprintf(s, "    tex = texture2DProj(uS%u, vT%u);\n", i, i);
            } else if (St->Flags & 2) {
                s += sprintf(s, "    tex = texture2DProj(uS%u, vT%u.xyz);\n", i, i);
            } else {
                s += sprintf(s, "    tex = texture2D(uS%u, vT%u.xy);\n", i, i);
            }
        } else {
            s += sprintf(s, "    tex = vec4(1.0);\n");
        }
        if (St->Flags & 16) {
            s += sprintf(s, "    if (tex.a < 0.5) discard;\n    tex.a = 1.0;\n");
        } else if (St->Flags & 32) {
            s += sprintf(s, "    tex.a = 1.0;\n");
        }
        s += sprintf(s, "    {\n        vec4 x1 = %s, x2 = %s, x0 = %s;\n        vec3 c = vec4(%s).rgb;\n",
                     ArgName(St->ColorArg1, A1), ArgName(St->ColorArg2, A2), ArgName(St->ColorArg0, A0),
                     OpExpr(St->ColorOp));
        if (St->AlphaOp == 0 || St->AlphaOp == D3DTOP_DISABLE) {
            s += sprintf(s, "        float a = cur.a;\n");
        } else {
            s += sprintf(s, "        x1 = %s; x2 = %s; x0 = %s;\n        float a = vec4(%s).a;\n",
                         ArgName(St->AlphaArg1, A1), ArgName(St->AlphaArg2, A2), ArgName(St->AlphaArg0, A0),
                         OpExpr(St->AlphaOp));
        }
        s += sprintf(s, "        %s = clamp(vec4(c, a), 0.0, 1.0);\n    }\n", St->Temp ? "tmp" : "cur");
    }
    s += sprintf(s, "    vec4 c = cur;\n");
    if (Key->Specular) {
        s += sprintf(s, "    c.rgb += spc.rgb;\n");
    }
    switch (Key->AlphaFunc) {
    case D3DCMP_NEVER:        s += sprintf(s, "    discard;\n"); break;
    case D3DCMP_LESS:         s += sprintf(s, "    if (!(c.a < uARef)) discard;\n"); break;
    case D3DCMP_EQUAL:        s += sprintf(s, "    if (abs(c.a - uARef) > 0.002) discard;\n"); break;
    case D3DCMP_LESSEQUAL:    s += sprintf(s, "    if (!(c.a <= uARef)) discard;\n"); break;
    case D3DCMP_GREATER:      s += sprintf(s, "    if (!(c.a > uARef)) discard;\n"); break;
    case D3DCMP_NOTEQUAL:     s += sprintf(s, "    if (abs(c.a - uARef) <= 0.002) discard;\n"); break;
    case D3DCMP_GREATEREQUAL: s += sprintf(s, "    if (!(c.a >= uARef)) discard;\n"); break;
    }
    switch (Key->Fog) {
    case 1: s += sprintf(s, "    c.rgb = mix(uFogC.rgb, c.rgb, spc.a);\n"); break;
    case 2: s += sprintf(s, "    c.rgb = mix(uFogC.rgb, c.rgb, clamp(exp(-uFogP.z * vFogZ), 0.0, 1.0));\n"); break;
    case 3: s += sprintf(s, "    c.rgb = mix(uFogC.rgb, c.rgb, clamp(exp(-(uFogP.z * vFogZ) * (uFogP.z * vFogZ)), 0.0, 1.0));\n"); break;
    case 4: s += sprintf(s, "    c.rgb = mix(uFogC.rgb, c.rgb, clamp((uFogP.y - vFogZ) / (uFogP.y - uFogP.x), 0.0, 1.0));\n"); break;
    }
    s += sprintf(s, "    gl_FragColor = c;\n}\n");

    if (g_VertexShader == 0) {
        g_VertexShader = Compile(GL_VERTEX_SHADER, g_VertexSource);
    }
    GLuint Fragment = Compile(GL_FRAGMENT_SHADER, Src);
    GLuint Id = p_glCreateProgram();
    GLint Ok = 0;
    p_glAttachShader(Id, g_VertexShader);
    p_glAttachShader(Id, Fragment);
    p_glBindAttribLocation(Id, ATTR_POS, "aPos");
    p_glBindAttribLocation(Id, ATTR_DIFFUSE, "aDif");
    p_glBindAttribLocation(Id, ATTR_SPECULAR, "aSpc");
    p_glBindAttribLocation(Id, ATTR_TEX0 + 0, "aT0");
    p_glBindAttribLocation(Id, ATTR_TEX0 + 1, "aT1");
    p_glBindAttribLocation(Id, ATTR_TEX0 + 2, "aT2");
    p_glBindAttribLocation(Id, ATTR_TEX0 + 3, "aT3");
    p_glLinkProgram(Id);
    p_glGetProgramiv(Id, GL_LINK_STATUS, &Ok);
    if (!Ok) {
        char Log[400];
        Log[0] = 0;
        p_glGetProgramInfoLog(Id, sizeof(Log), NULL, Log);
        Trace("pixpd3d8: a program does not link: %s\n%s\n", Log, Src);
    }
    p_glDeleteShader(Fragment);
    free(Src);

    // (the table full: it starts again; the programs made stay in OpenGL, 64 combinations are rare)
    if (g_ProgramCount == MAX_PROGRAMS) {
        g_ProgramCount = 0;
    }
    PROGRAM *Program = &g_Programs[g_ProgramCount++];
    Program->Key = *Key;
    Program->Id = Id;
    p_glUseProgram(Id);
    Program->Vp = p_glGetUniformLocation(Id, "uVp");
    Program->Factor = p_glGetUniformLocation(Id, "uTF");
    Program->FogColor = p_glGetUniformLocation(Id, "uFogC");
    Program->FogParam = p_glGetUniformLocation(Id, "uFogP");
    Program->AlphaRef = p_glGetUniformLocation(Id, "uARef");
    for (UINT i = 0; i < 8; i++) {
        char Name[16];
        sprintf(Name, "uC[%u]", i);
        Program->Const[i] = p_glGetUniformLocation(Id, Name);
        if (i < MAX_STAGES) {
            sprintf(Name, "uBem%u", i);
            Program->Bem[i] = p_glGetUniformLocation(Id, Name);
            sprintf(Name, "uLum%u", i);
            Program->Lum[i] = p_glGetUniformLocation(Id, Name);
        }
    }
    static const char *Samplers[MAX_STAGES] = { "uS0", "uS1", "uS2", "uS3" };
    for (UINT i = 0; i < MAX_STAGES; i++) {
        GLint Location = p_glGetUniformLocation(Id, Samplers[i]);
        if (Location >= 0) {
            p_glUniform1i(Location, i);
        }
    }
    return Program;
}

//
// The fixed state
//
static GLenum BlendFactor(DWORD Blend, BOOL Source)
{
    switch (Blend) {
    case D3DBLEND_ZERO:             return GL_ZERO;
    case D3DBLEND_ONE:              return GL_ONE;
    case D3DBLEND_SRCCOLOR:         return GL_SRC_COLOR;
    case D3DBLEND_INVSRCCOLOR:      return GL_ONE_MINUS_SRC_COLOR;
    case D3DBLEND_SRCALPHA:         return GL_SRC_ALPHA;
    case D3DBLEND_INVSRCALPHA:      return GL_ONE_MINUS_SRC_ALPHA;
    case D3DBLEND_DESTALPHA:        return GL_DST_ALPHA;
    case D3DBLEND_INVDESTALPHA:     return GL_ONE_MINUS_DST_ALPHA;
    case D3DBLEND_DESTCOLOR:        return GL_DST_COLOR;
    case D3DBLEND_INVDESTCOLOR:     return GL_ONE_MINUS_DST_COLOR;
    case D3DBLEND_SRCALPHASAT:      return GL_SRC_ALPHA_SATURATE;
    case D3DBLEND_BOTHSRCALPHA:     return Source ? GL_SRC_ALPHA : GL_ONE_MINUS_SRC_ALPHA;
    case D3DBLEND_BOTHINVSRCALPHA:  return Source ? GL_ONE_MINUS_SRC_ALPHA : GL_SRC_ALPHA;
    }
    return Source ? GL_ONE : GL_ZERO;
}

static GLenum Compare(DWORD Func)
{
    return Func >= D3DCMP_NEVER && Func <= D3DCMP_ALWAYS ? GL_NEVER + (Func - D3DCMP_NEVER) : GL_ALWAYS;
}

static GLenum StencilOp(DWORD Op)
{
    switch (Op) {
    case D3DSTENCILOP_ZERO:     return GL_ZERO;
    case D3DSTENCILOP_REPLACE:  return GL_REPLACE;
    case D3DSTENCILOP_INCRSAT:  return GL_INCR;
    case D3DSTENCILOP_DECRSAT:  return GL_DECR;
    case D3DSTENCILOP_INVERT:   return GL_INVERT;
    case D3DSTENCILOP_INCR:     return GL_INCR_WRAP;
    case D3DSTENCILOP_DECR:     return GL_DECR_WRAP;
    }
    return GL_KEEP;
}

static GLenum Address(DWORD Mode)
{
    switch (Mode) {
    case D3DTADDRESS_MIRROR:    return GL_MIRRORED_REPEAT;
    case D3DTADDRESS_CLAMP:     return GL_CLAMP_TO_EDGE;
    case D3DTADDRESS_BORDER:    return GL_CLAMP_TO_BORDER;
    case D3DTADDRESS_MIRRORONCE:return GL_CLAMP_TO_EDGE;
    }
    return GL_REPEAT;
}

static void Flag(GLenum Cap, BOOL On)
{
    if (On) glEnable(Cap); else glDisable(Cap);
}

static float ColorPart(DWORD Color, UINT Shift)
{
    return ((Color >> Shift) & 255) / 255.0f;
}

// Everything of the context that is not the vertices. FALSE: nothing can be drawn.
static BOOL ApplyState(CTX *Ctx)
{
    const DWORD *Rs = Ctx->Rs;
    SURF *Rt = Ctx->Rt;
    BOOL Volatile = FALSE;
    KEY Key;

    ZeroMemory(g_Watch, sizeof(g_Watch));

    // the viewport, as a scissor: the vertices are in the coordinates of the target already
    LONG l = Ctx->Vp.dwX, t = Ctx->Vp.dwY, r = l + Ctx->Vp.dwWidth, b = t + Ctx->Vp.dwHeight;
    if (r > (LONG)Rt->Width) r = Rt->Width;
    if (b > (LONG)Rt->Height) b = Rt->Height;
    glEnable(GL_SCISSOR_TEST);
    glScissor(l, t, r > l ? r - l : 0, b > t ? b - t : 0);

    Flag(GL_DEPTH_TEST, Rs[D3DRS_ZENABLE] != D3DZB_FALSE && Ctx->Zb != NULL);
    glDepthFunc(Compare(Rs[D3DRS_ZFUNC]));
    glDepthMask(Rs[D3DRS_ZWRITEENABLE] ? GL_TRUE : GL_FALSE);
    glDepthRange(0.0, 1.0);

    // (clockwise on Direct3D's screen is counter-clockwise here: see the top of the file)
    glFrontFace(GL_CCW);
    Flag(GL_CULL_FACE, Rs[D3DRS_CULLMODE] == D3DCULL_CW || Rs[D3DRS_CULLMODE] == D3DCULL_CCW);
    glCullFace(Rs[D3DRS_CULLMODE] == D3DCULL_CW ? GL_FRONT : GL_BACK);
    glPolygonMode(GL_FRONT_AND_BACK, Rs[D3DRS_FILLMODE] == D3DFILL_POINT ? GL_POINT :
                                     Rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? GL_LINE : GL_FILL);
    glShadeModel(Rs[D3DRS_SHADEMODE] == D3DSHADE_FLAT ? GL_FLAT : GL_SMOOTH);
    Flag(GL_DITHER, Rs[D3DRS_DITHERENABLE]);
    Flag(GL_POLYGON_OFFSET_FILL, Rs[D3DRS_ZBIAS] != 0);
    glPolygonOffset(0.0f, -(float)Rs[D3DRS_ZBIAS]);

    Flag(GL_BLEND, Rs[D3DRS_ALPHABLENDENABLE]);
    glBlendFunc(BlendFactor(Rs[D3DRS_SRCBLEND], TRUE),
                BlendFactor(Rs[D3DRS_SRCBLEND] == D3DBLEND_BOTHSRCALPHA || Rs[D3DRS_SRCBLEND] == D3DBLEND_BOTHINVSRCALPHA
                            ? Rs[D3DRS_SRCBLEND] : Rs[D3DRS_DESTBLEND], FALSE));
    p_glBlendEquation(Rs[D3DRS_BLENDOP] == D3DBLENDOP_SUBTRACT ? GL_FUNC_SUBTRACT :
                      Rs[D3DRS_BLENDOP] == D3DBLENDOP_REVSUBTRACT ? GL_FUNC_REVERSE_SUBTRACT :
                      Rs[D3DRS_BLENDOP] == D3DBLENDOP_MIN ? GL_MIN :
                      Rs[D3DRS_BLENDOP] == D3DBLENDOP_MAX ? GL_MAX : GL_FUNC_ADD);
    DWORD Mask = Rs[D3DRS_COLORWRITEENABLE];
    glColorMask((Mask & D3DCOLORWRITEENABLE_RED) != 0, (Mask & D3DCOLORWRITEENABLE_GREEN) != 0,
                (Mask & D3DCOLORWRITEENABLE_BLUE) != 0, (Mask & D3DCOLORWRITEENABLE_ALPHA) != 0);

    Flag(GL_STENCIL_TEST, Rs[D3DRS_STENCILENABLE] && Ctx->Zb != NULL);
    glStencilFunc(Compare(Rs[D3DRS_STENCILFUNC]), Rs[D3DRS_STENCILREF], Rs[D3DRS_STENCILMASK]);
    glStencilOp(StencilOp(Rs[D3DRS_STENCILFAIL]), StencilOp(Rs[D3DRS_STENCILZFAIL]), StencilOp(Rs[D3DRS_STENCILPASS]));
    glStencilMask(Rs[D3DRS_STENCILWRITEMASK]);

    // the stages, their textures, and the program they make
    ZeroMemory(&Key, sizeof(Key));
    for (UINT i = 0; i < MAX_STAGES; i++) {
        const DWORD *Ts = Ctx->Tss[i];
        STAGEKEY *St = &Key.Stage[i];
        // (with a pixel shader the operations of the stages count for nothing, and every stage has
        // its texture)
        if (Ctx->Ps == NULL) {
            if (Ts[D3DTSS_COLOROP] == D3DTOP_DISABLE || Ts[D3DTSS_COLOROP] == 0) {
                break;
            }
            St->ColorOp = (BYTE)Ts[D3DTSS_COLOROP];
            St->ColorArg1 = (BYTE)Ts[D3DTSS_COLORARG1];
            St->ColorArg2 = (BYTE)Ts[D3DTSS_COLORARG2];
            St->ColorArg0 = (BYTE)Ts[D3DTSS_COLORARG0];
            St->AlphaOp = (BYTE)Ts[D3DTSS_ALPHAOP];
            St->AlphaArg1 = (BYTE)Ts[D3DTSS_ALPHAARG1];
            St->AlphaArg2 = (BYTE)Ts[D3DTSS_ALPHAARG2];
            St->AlphaArg0 = (BYTE)Ts[D3DTSS_ALPHAARG0];
            St->Temp = (Ts[D3DTSS_RESULTARG] & D3DTA_SELECTMASK) == D3DTA_TEMP;
        }

        SURF *Tex = SurfFromHandle(Ctx->Dd, Ts[D3DTSS_TEXTUREMAP]);
        if (Tex != NULL) {
            Tex = Tex->Root;
            if (Tex->Cube != NULL) {
                Tex = Tex->Cube;
            }
        }
        const GLenum Target = Tex != NULL && Tex->IsCube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
        if (Tex == NULL || Tex->Kind != SK_COLOR || Tex->Bits == NULL) {
            continue;
        }
        St->Flags = 1;
        if (Tex->IsCube) {
            St->Flags = 1 | 8;
        } else if (Ts[D3DTSS_TEXTURETRANSFORMFLAGS] & D3DTTFF_PROJECTED) {
            St->Flags |= (Ts[D3DTSS_TEXTURETRANSFORMFLAGS] & 0xFF) == D3DTTFF_COUNT3 ? 2 : 4;
        }
        p_glActiveTexture(GL_TEXTURE0 + i);
        if (Tex == Rt || (Tex->GlDirty && Tex->TexMade)) {
            glBindTexture(Target, Tex->Tex);     // drawn to: the texture is what is current
        } else {
            SurfUpload(Tex);
        }
        if (Tex->Keyed) {
            St->Flags |= Rs[D3DRENDERSTATE_COLORKEYENABLE] ? 16 : 32;
        }
        if (!Tex->Owned) {
            if (Tex->Gbl != NULL) {
                g_Watch[i] = Tex;       // looked at before each draw (StateApply)
            } else {
                Volatile = TRUE;
            }
        }
        // (Direct3D 7 counts the filters between levels from 1: none, point, linear)
        const DWORD MipFilter = Ctx->Legacy ? (Ts[D3DTSS_MIPFILTER] > 0 ? Ts[D3DTSS_MIPFILTER] - 1 : 0) : Ts[D3DTSS_MIPFILTER];
        BOOL Mips = Tex->LevelCount > 1 && MipFilter != D3DTEXF_NONE;
        BOOL MinLinear = Ts[D3DTSS_MINFILTER] >= D3DTEXF_LINEAR;
        DWORD Want[6];
        Want[0] = Ts[D3DTSS_MAGFILTER] >= D3DTEXF_LINEAR ? GL_LINEAR : GL_NEAREST;
        Want[1] = !Mips ? (MinLinear ? GL_LINEAR : GL_NEAREST) :
                  MipFilter >= D3DTEXF_LINEAR ? (MinLinear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR)
                                                         : (MinLinear ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST);
        Want[2] = Address(Ts[D3DTSS_ADDRESSU]);
        Want[3] = Address(Ts[D3DTSS_ADDRESSV]);
        Want[4] = Ts[D3DTSS_BORDERCOLOR];
        Want[5] = 0;
        if (!Tex->SamplerSet || memcmp(Want, Tex->Sampler, sizeof(Want)) != 0) {
            glTexParameteri(Target, GL_TEXTURE_MAG_FILTER, Want[0]);
            glTexParameteri(Target, GL_TEXTURE_MIN_FILTER, Want[1]);
            glTexParameteri(Target, GL_TEXTURE_WRAP_S, Want[2]);
            glTexParameteri(Target, GL_TEXTURE_WRAP_T, Want[3]);
            GLfloat Border[4] = { ColorPart(Want[4], 16), ColorPart(Want[4], 8), ColorPart(Want[4], 0), ColorPart(Want[4], 24) };
            glTexParameterfv(Target, GL_TEXTURE_BORDER_COLOR, Border);
            memcpy(Tex->Sampler, Want, sizeof(Want));
            Tex->SamplerSet = TRUE;
        }
    }
    p_glActiveTexture(GL_TEXTURE0);

    Key.Specular = Rs[D3DRS_SPECULARENABLE] != 0 && Ctx->Ps == NULL;
    Key.Ps = Ctx->Ps != NULL ? Ctx->Ps->Serial : 0;
    if (Rs[D3DRS_FOGENABLE]) {
        DWORD Table = Rs[D3DRS_FOGTABLEMODE];
        Key.Fog = Table == D3DFOG_EXP ? 2 : Table == D3DFOG_EXP2 ? 3 : Table == D3DFOG_LINEAR ? 4 : 1;
    }
    if (Rs[D3DRS_ALPHATESTENABLE] && Rs[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS) {
        Key.AlphaFunc = (BYTE)Rs[D3DRS_ALPHAFUNC];
    }
    PROGRAM *Program = ProgramFor(&Key, Ctx->Ps);
    if (Program == NULL) {
        return FALSE;
    }
    p_glUseProgram(Program->Id);
    p_glUniform4f(Program->Vp, 2.0f / Rt->Width, 2.0f / Rt->Height, 0.0f, 0.0f);
    DWORD Tf = Rs[D3DRS_TEXTUREFACTOR], Fc = Rs[D3DRS_FOGCOLOR];
    p_glUniform4f(Program->Factor, ColorPart(Tf, 16), ColorPart(Tf, 8), ColorPart(Tf, 0), ColorPart(Tf, 24));
    p_glUniform4f(Program->FogColor, ColorPart(Fc, 16), ColorPart(Fc, 8), ColorPart(Fc, 0), 1.0f);
    p_glUniform4f(Program->FogParam, *(const float *)&Rs[D3DRS_FOGSTART], *(const float *)&Rs[D3DRS_FOGEND],
                  *(const float *)&Rs[D3DRS_FOGDENSITY], 0.0f);
    p_glUniform1f(Program->AlphaRef, (Rs[D3DRS_ALPHAREF] & 255) / 255.0f);
    if (Ctx->Ps != NULL) {
        for (UINT i = 0; i < 8; i++) {
            if (Program->Const[i] >= 0) {
                const float *c = Ctx->PsConst[i];
                p_glUniform4f(Program->Const[i], c[0], c[1], c[2], c[3]);
            }
        }
        for (UINT i = 0; i < MAX_STAGES; i++) {
            const float *Ts = (const float *)Ctx->Tss[i];
            if (Program->Bem[i] >= 0) {
                p_glUniform4f(Program->Bem[i], Ts[D3DTSS_BUMPENVMAT00], Ts[D3DTSS_BUMPENVMAT01],
                              Ts[D3DTSS_BUMPENVMAT10], Ts[D3DTSS_BUMPENVMAT11]);
            }
            if (Program->Lum[i] >= 0) {
                p_glUniform4f(Program->Lum[i], Ts[D3DTSS_BUMPENVLSCALE], Ts[D3DTSS_BUMPENVLOFFSET], 0.0f, 0.0f);
            }
        }
    }

    g_Applied = Ctx;
    g_StateDirty = Volatile;    // (a texture in the run-time's memory is brought over at every draw)
    return TRUE;
}

// The state, and the vertices: where each part of a vertex of the context's format lies.
BOOL StateApply(CTX *Ctx, const BYTE *Vertices)
{
    DWORD Fvf = Ctx->Fvf;
    GLsizei Stride = Ctx->VbStride;
    UINT Offset;

    if ((Fvf & D3DFVF_POSITION_MASK) != D3DFVF_XYZRHW) {
        if (!g_SaidFvf) {
            Trace("pixpd3d8: vertices that are not transformed (format %lx): not drawn\n", Fvf);
            g_SaidFvf = TRUE;
        }
        return FALSE;
    }
    for (UINT i = 0; i < MAX_STAGES && !g_StateDirty; i++) {
        if (g_Watch[i] != NULL && SurfChanged(g_Watch[i])) {
            g_StateDirty = TRUE;
        }
    }
    if ((g_StateDirty || g_Applied != Ctx) && !ApplyState(Ctx)) {
        return FALSE;
    }

    p_glEnableVertexAttribArray(ATTR_POS);
    p_glVertexAttribPointer(ATTR_POS, 4, GL_FLOAT, GL_FALSE, Stride, Vertices);
    Offset = 16;
    if (Fvf & D3DFVF_PSIZE) {
        Offset += 4;
    }
    if (Fvf & D3DFVF_DIFFUSE) {
        p_glEnableVertexAttribArray(ATTR_DIFFUSE);
        p_glVertexAttribPointer(ATTR_DIFFUSE, 4, GL_UNSIGNED_BYTE, GL_TRUE, Stride, Vertices + Offset);
        Offset += 4;
    } else {
        p_glDisableVertexAttribArray(ATTR_DIFFUSE);
        p_glVertexAttrib4f(ATTR_DIFFUSE, 1.0f, 1.0f, 1.0f, 1.0f);
    }
    if (Fvf & D3DFVF_SPECULAR) {
        p_glEnableVertexAttribArray(ATTR_SPECULAR);
        p_glVertexAttribPointer(ATTR_SPECULAR, 4, GL_UNSIGNED_BYTE, GL_TRUE, Stride, Vertices + Offset);
        Offset += 4;
    } else {
        p_glDisableVertexAttribArray(ATTR_SPECULAR);
        p_glVertexAttrib4f(ATTR_SPECULAR, 0.0f, 0.0f, 0.0f, 1.0f);     // no specular; fog factor 1: no fog
    }
    UINT Sets = (Fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    UINT SetOffset[8], SetSize[8];
    for (UINT i = 0; i < Sets && i < 8; i++) {
        UINT Code = (Fvf >> (16 + i * 2)) & 3;
        SetSize[i] = Code == D3DFVF_TEXTUREFORMAT1 ? 1 : Code == D3DFVF_TEXTUREFORMAT3 ? 3 :
                     Code == D3DFVF_TEXTUREFORMAT4 ? 4 : 2;
        SetOffset[i] = Offset;
        Offset += SetSize[i] * 4;
    }
    for (UINT i = 0; i < MAX_STAGES; i++) {
        UINT Set = Ctx->Tss[i][D3DTSS_TEXCOORDINDEX] & 0xFFFF;
        if (Set < Sets && Set < 8) {
            p_glEnableVertexAttribArray(ATTR_TEX0 + i);
            p_glVertexAttribPointer(ATTR_TEX0 + i, SetSize[Set], GL_FLOAT, GL_FALSE, Stride, Vertices + SetOffset[Set]);
        } else {
            p_glDisableVertexAttribArray(ATTR_TEX0 + i);
            p_glVertexAttrib4f(ATTR_TEX0 + i, 0.0f, 0.0f, 0.0f, 1.0f);
        }
    }
    return TRUE;
}
