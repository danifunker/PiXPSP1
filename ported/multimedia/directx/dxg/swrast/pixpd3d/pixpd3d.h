// pixpd3d8.dll: the Direct3D 8 device of the port, drawing with OpenGL. The port's own.
// What the sources share: the OpenGL names beyond 1.1 of gl.h, the surfaces, the contexts.
#pragma once

#include <gl/gl.h>

//
// OpenGL beyond <gl/gl.h> (1.1): constants, and the functions taken from the context by name
//
#define GL_BGR                          0x80E0
#define GL_BGRA                         0x80E1
#define GL_UNSIGNED_SHORT_5_6_5         0x8363
#define GL_UNSIGNED_SHORT_4_4_4_4_REV   0x8365
#define GL_UNSIGNED_SHORT_1_5_5_5_REV   0x8366
#define GL_CLAMP_TO_EDGE                0x812F
#define GL_CLAMP_TO_BORDER              0x812D
#define GL_MIRRORED_REPEAT              0x8370
#define GL_TEXTURE_MAX_LEVEL            0x813D
#define GL_TEXTURE_LOD_BIAS             0x8501
#define GL_TEXTURE0                     0x84C0
#define GL_TEXTURE_CUBE_MAP             0x8513
#define GL_TEXTURE_CUBE_MAP_POSITIVE_X  0x8515
#define GL_FRAMEBUFFER                  0x8D40
#define GL_READ_FRAMEBUFFER             0x8CA8
#define GL_DRAW_FRAMEBUFFER             0x8CA9
#define GL_RENDERBUFFER                 0x8D41
#define GL_COLOR_ATTACHMENT0            0x8CE0
#define GL_DEPTH_ATTACHMENT             0x8D00
#define GL_STENCIL_ATTACHMENT           0x8D20
#define GL_DEPTH24_STENCIL8             0x88F0
#define GL_FRAMEBUFFER_COMPLETE         0x8CD5
#define GL_FRAGMENT_SHADER              0x8B30
#define GL_VERTEX_SHADER                0x8B31
#define GL_COMPILE_STATUS               0x8B81
#define GL_LINK_STATUS                  0x8B82
#define GL_FUNC_ADD                     0x8006
#define GL_MIN                          0x8007
#define GL_MAX                          0x8008
#define GL_FUNC_SUBTRACT                0x800A
#define GL_FUNC_REVERSE_SUBTRACT        0x800B
#define GL_INCR_WRAP                    0x8507
#define GL_DECR_WRAP                    0x8508
#define GL_PACK_ROW_LENGTH              0x0D02
#define GL_UNPACK_ROW_LENGTH            0x0CF2
#define GL_FIRST_VERTEX_CONVENTION      0x8E4D
#define GL_RGBA8                        0x8058
#define GL_RGB8                         0x8051
#define GL_RGB5_A1                      0x8057
#define GL_RGBA4                        0x8056
#define GL_ALPHA8                       0x803C
#define GL_LUMINANCE8                   0x8040
#define GL_LUMINANCE8_ALPHA8            0x8045

typedef char GLchar_;

#define PIXP_GL_FUNCTIONS(F) \
    F(void,   glGenFramebuffers,        (GLsizei, GLuint *)) \
    F(void,   glDeleteFramebuffers,     (GLsizei, const GLuint *)) \
    F(void,   glBindFramebuffer,        (GLenum, GLuint)) \
    F(void,   glFramebufferTexture2D,   (GLenum, GLenum, GLenum, GLuint, GLint)) \
    F(void,   glFramebufferRenderbuffer,(GLenum, GLenum, GLenum, GLuint)) \
    F(GLenum, glCheckFramebufferStatus, (GLenum)) \
    F(void,   glGenRenderbuffers,       (GLsizei, GLuint *)) \
    F(void,   glDeleteRenderbuffers,    (GLsizei, const GLuint *)) \
    F(void,   glBindRenderbuffer,       (GLenum, GLuint)) \
    F(void,   glRenderbufferStorage,    (GLenum, GLenum, GLsizei, GLsizei)) \
    F(GLuint, glCreateShader,           (GLenum)) \
    F(void,   glShaderSource,           (GLuint, GLsizei, const GLchar_ **, const GLint *)) \
    F(void,   glCompileShader,          (GLuint)) \
    F(void,   glGetShaderiv,            (GLuint, GLenum, GLint *)) \
    F(void,   glGetShaderInfoLog,       (GLuint, GLsizei, GLsizei *, GLchar_ *)) \
    F(void,   glDeleteShader,           (GLuint)) \
    F(GLuint, glCreateProgram,          (void)) \
    F(void,   glAttachShader,           (GLuint, GLuint)) \
    F(void,   glBindAttribLocation,     (GLuint, GLuint, const GLchar_ *)) \
    F(void,   glLinkProgram,            (GLuint)) \
    F(void,   glGetProgramiv,           (GLuint, GLenum, GLint *)) \
    F(void,   glGetProgramInfoLog,      (GLuint, GLsizei, GLsizei *, GLchar_ *)) \
    F(void,   glUseProgram,             (GLuint)) \
    F(void,   glDeleteProgram,          (GLuint)) \
    F(GLint,  glGetUniformLocation,     (GLuint, const GLchar_ *)) \
    F(void,   glUniform1i,              (GLint, GLint)) \
    F(void,   glUniform1f,              (GLint, GLfloat)) \
    F(void,   glUniform4f,              (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    F(void,   glVertexAttribPointer,    (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    F(void,   glEnableVertexAttribArray,(GLuint)) \
    F(void,   glDisableVertexAttribArray,(GLuint)) \
    F(void,   glVertexAttrib4f,         (GLuint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    F(void,   glActiveTexture,          (GLenum)) \
    F(void,   glBlendEquation,          (GLenum))

#define PIXP_GL_DECLARE(r, n, a) typedef r (APIENTRY *PFN_##n) a; extern PFN_##n p_##n;
PIXP_GL_FUNCTIONS(PIXP_GL_DECLARE)
typedef void (APIENTRY *PFN_glProvokingVertex)(GLenum);
extern PFN_glProvokingVertex p_glProvokingVertex;       // optional (EXT_provoking_vertex)
typedef void (APIENTRY *PFN_glBlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
extern PFN_glBlitFramebuffer p_glBlitFramebuffer;       // optional (OpenGL 3.0): a frame is shown by it
extern BOOL g_ShowByGl;

BOOL GlStart(void);         // the context of the device, made at the first use, current in this thread after
void GlStop(void);
BOOL GlToWindow(HWND Window, HDC *Dc);  // the context current on a window of the program, to show a frame in it
void GlFromWindow(HWND Window, HDC Dc); // and back on the device's own
void Trace(const char *Format, ...);

//
// Surfaces
//
#define MAX_LEVELS 14

enum SURFKIND { SK_BUFFER, SK_COLOR, SK_DEPTH, SK_OTHER };

struct PIXFMT {
    D3DFORMAT   Format;
    UINT        Bytes;          // of a pixel in memory
    GLenum      Internal;       // of the texture
    GLenum      GlFormat;       // of the pixels in memory, for glTexImage2D and glReadPixels
    GLenum      GlType;
    UINT        Dxt;            // 1, 3 or 5: compressed, 4 x 4 pixels in a block of Bytes; the device decodes it
};

struct SURF {
    SURFKIND        Kind;
    BOOL            IsTexture;      // a texture (a level of one), not a plain target
    BOOL            Owned;          // the memory is the device's (CreateSurface); else the run-time's
    BYTE           *Bits;
    UINT            Width, Height, Pitch, Size;
    const PIXFMT   *Fmt;
    DWORD           Handle;         // of the run-time (dwSurfaceHandle), 0 before CreateSurfaceEx
    LPDDRAWI_DIRECTDRAW_LCL Owner;
    // a texture or a render target: the chain of its levels, held by the first
    SURF           *Root;           // the first level (itself for one)
    UINT            LevelCount;
    SURF           *Level[MAX_LEVELS];
    // a cube texture: six such chains, +x -x +y -y +z -z; the first of the first holds the texture
    BOOL            IsCube;         // (of that first one)
    SURF           *Cube;           // of the first level of a face: the cube it is a face of
    SURF           *Face[6];
    // OpenGL side, of the first level
    GLuint          Tex;            // the texture of the chain (also the colour of a frame buffer)
    BOOL            TexMade;        // its storage is defined
    BOOL            MemDirty;       // memory is newer than the texture (this level)
    BOOL            GlDirty;        // the texture is newer than memory (drawn to)
    GLuint          Rb;             // of a depth buffer: the render buffer
    DWORD           Sampler[6];     // what the texture object was last given (filters, addresses)
    // a surface of DirectDraw's own (Direct3D 7 and before): its global part, for where its memory is
    // now and for DirectDraw's stamp of its contents, the stamp the texture has, and who holds the record
    LPDDRAWI_DDRAWSURFACE_GBL Gbl;
    LPDDRAWI_DDRAWSURFACE_LCL Lcl;
    BOOL            Keyed;          // the texture was made with the surface's colour key: alpha 0 where the key is
    DWORD           Key;
    DWORD           Stamp;
    UINT            Refs;
    BOOL            SamplerSet;
};

const PIXFMT *FormatOf(const DDPIXELFORMAT *Pf);
SURF *SurfFromLcl(LPDDRAWI_DDRAWSURFACE_LCL Lcl);
SURF *SurfFromHandle(LPDDRAWI_DIRECTDRAW_LCL Dd, DWORD Handle);
void  SurfReadBack(SURF *Rt);       // the texture of a render target into its memory
void  SurfUpload(SURF *Root);       // memory into the texture, the levels that changed
void  SurfForget(SURF *Surf);       // a surface goes: no context may keep it
SURF *SurfAdopt(LPDDRAWI_DDRAWSURFACE_LCL Lcl);    // the record of a surface of DirectDraw's own, and its levels
void  SurfDisown(SURF *Surf);       // that record and those of its levels go
extern BOOL g_DirectDrawTells;      // ddraw.dll tells the device before the memory of a surface is read
void  DirectDrawRegister(BOOL On);
BOOL  SurfChanged(SURF *Root);      // memory of the chain is newer than its texture

DWORD APIENTRY PixpCreateSurface(LPDDHAL_CREATESURFACEDATA Data);
DWORD APIENTRY PixpCreateSurfaceEx(LPDDHAL_CREATESURFACEEXDATA Data);
DWORD APIENTRY PixpDestroySurface(LPDDHAL_DESTROYSURFACEDATA Data);
DWORD APIENTRY PixpLock(LPDDHAL_LOCKDATA Data);
DWORD APIENTRY PixpUnlock(LPDDHAL_UNLOCKDATA Data);

//
// Contexts
//
#define MAX_STAGES 4
#define MAX_TSS    33
#define MAX_RS     256

struct PROGRAM;

// A pixel shader as the run-time gave it (pshader.cpp)
struct PSHADER {
    PSHADER    *Next;
    DWORD       Handle;
    DWORD       Serial;         // one for each shader ever made: what a program made of it is known by
    UINT        Count;
    DWORD       Code[1];
};

struct CTX {
    CTX        *Next;
    LPDDRAWI_DIRECTDRAW_LCL Dd;
    DWORD       Rs[MAX_RS];
    DWORD       Tss[8][MAX_TSS];
    SURF       *Rt, *Zb;
    DWORD       Fvf;
    SURF       *Vb;             // stream 0: a buffer, or the memory of the call
    BOOL        VbUser;
    DWORD       VbStride;
    SURF       *Ib;
    DWORD       IbStride;
    D3DHAL_DP2VIEWPORTINFO Vp;
    BOOL        InScene;
    BOOL        Drawn;          // since the frame was last brought to memory
    BOOL        Legacy;         // a device of Direct3D 7 or before (dx7.cpp): vertices and their format come with each call
    PSHADER    *Shaders;        // the pixel shaders of the context
    PSHADER    *Ps;             // the one set, or none: the texture stages blend
    float       PsConst[8][4];
};

extern CTX *g_Contexts;

CTX *CtxNew(LPDDRAWI_DIRECTDRAW_LCL Dd, SURF *Rt, SURF *Zb);
CTX *CtxFromHandle(ULONG_PTR Handle);
void CtxClear(CTX *Ctx, DWORD Flags, DWORD Color, float Depth, DWORD Stencil, const RECT *Rects, UINT RectCount);
void FrameToMemory(CTX *Ctx);
DWORD APIENTRY PixpContextCreate(LPD3DHAL_CONTEXTCREATEDATA Data);
DWORD APIENTRY PixpContextDestroy(LPD3DHAL_CONTEXTDESTROYDATA Data);
DWORD APIENTRY PixpDrawPrimitives2(LPD3DHAL_DRAWPRIMITIVES2DATA Data);
DWORD APIENTRY PixpValidateTextureStageState(LPD3DHAL_VALIDATETEXTURESTAGESTATEDATA Data);
DWORD APIENTRY PixpGetDriverState(LPDDHAL_GETDRIVERSTATEDATA Data);

// state.cpp: the state of a context put into OpenGL before a draw
BOOL StateApply(CTX *Ctx, const BYTE *Vertices);
void StateInvalidate(void);
void StateTarget(CTX *Ctx);         // the frame buffer of the context bound, its target ready to draw to
void StateForgetShader(DWORD Serial); // a pixel shader goes: the programs made of it too

// pshader.cpp
void  PsCreate(CTX *Ctx, DWORD Handle, const DWORD *Code, UINT Bytes);
void  PsDelete(CTX *Ctx, DWORD Handle);
void  PsSet(CTX *Ctx, DWORD Handle);
void  PsFree(CTX *Ctx);
char *PsWrite(const PSHADER *Ps, char *s, char *End, const BYTE *StageFlags);
