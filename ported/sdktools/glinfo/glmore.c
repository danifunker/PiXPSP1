/*++

    glmore.c: "glinfo more". More of OpenGL asked of the client driver, a step at a time: each
    step is announced before it is tried and the middle of what it drew read back, so a
    hardware driver that stops or draws wrong shows where, and the same run on Mesa's software
    renderer gives the figures to compare with. The port's own (MESA-PORT.md).

--*/

#include <windows.h>
#include <gl/gl.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>

#define WIDTH   332
#define HEIGHT  246

#define GL_GENERATE_MIPMAP_             0x8191
#define GL_FRAGMENT_SHADER_             0x8B30
#define GL_VERTEX_SHADER_               0x8B31
#define GL_COMPILE_STATUS_              0x8B81
#define GL_LINK_STATUS_                 0x8B82
#define GL_FRAMEBUFFER_                 0x8D40
#define GL_COLOR_ATTACHMENT0_           0x8CE0
#define GL_FRAMEBUFFER_COMPLETE_        0x8CD5
#define GL_ARRAY_BUFFER_                0x8892
#define GL_STATIC_DRAW_                 0x88E4

typedef unsigned int (WINAPI *CREATE_SHADER)(unsigned int);
typedef void (WINAPI *SHADER_SOURCE)(unsigned int, int, const char **, const int *);
typedef void (WINAPI *COMPILE_SHADER)(unsigned int);
typedef void (WINAPI *GET_SHADER_IV)(unsigned int, unsigned int, int *);
typedef void (WINAPI *GET_INFO_LOG)(unsigned int, int, int *, char *);
typedef unsigned int (WINAPI *CREATE_PROGRAM)(void);
typedef void (WINAPI *ATTACH_SHADER)(unsigned int, unsigned int);
typedef void (WINAPI *LINK_PROGRAM)(unsigned int);
typedef void (WINAPI *USE_PROGRAM)(unsigned int);
typedef int (WINAPI *GET_UNIFORM_LOCATION)(unsigned int, const char *);
typedef void (WINAPI *UNIFORM_4F)(int, float, float, float, float);
typedef void (WINAPI *GEN_OBJECTS)(int, unsigned int *);
typedef void (WINAPI *BIND_OBJECT)(unsigned int, unsigned int);
typedef void (WINAPI *FRAMEBUFFER_TEXTURE_2D)(unsigned int, unsigned int, unsigned int, unsigned int, int);
typedef unsigned int (WINAPI *CHECK_FRAMEBUFFER_STATUS)(unsigned int);
typedef void (WINAPI *BUFFER_DATA)(unsigned int, ptrdiff_t, const void *, unsigned int);

static void Announce(const char *Step)
{
    printf("%s...\n", Step);
    fflush(stdout);
}

static void Report(const char *Step, const char *Right)
{
    unsigned char Pixel[4];

    glFinish();
    memset(Pixel, 0xEE, sizeof(Pixel));
    glReadPixels(WIDTH / 2, HEIGHT / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, Pixel);
    printf("%s: the middle is %02x %02x %02x %02x (%s), glGetError %04x\n", Step, Pixel[0], Pixel[1], Pixel[2], Pixel[3],
           Right, glGetError());
    fflush(stdout);
}

static void Quad(float Size, float Depth, float Repeat)
{
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(-Size, -Size, Depth);
    glTexCoord2f(Repeat, 0.0f); glVertex3f(Size, -Size, Depth);
    glTexCoord2f(Repeat, Repeat); glVertex3f(Size, Size, Depth);
    glTexCoord2f(0.0f, Repeat); glVertex3f(-Size, Size, Depth);
    glEnd();
}

static void Begin(void)
{
    glViewport(0, 0, WIDTH, HEIGHT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

void MoreTests(HDC Dc)
{
    static unsigned char Texels[256 * 256 * 4];
    static float Vertices[3000 * 3 * 2];
    CREATE_SHADER CreateShader = (CREATE_SHADER)wglGetProcAddress("glCreateShader");
    SHADER_SOURCE ShaderSource = (SHADER_SOURCE)wglGetProcAddress("glShaderSource");
    COMPILE_SHADER CompileShader = (COMPILE_SHADER)wglGetProcAddress("glCompileShader");
    GET_SHADER_IV GetShaderiv = (GET_SHADER_IV)wglGetProcAddress("glGetShaderiv");
    GET_SHADER_IV GetProgramiv = (GET_SHADER_IV)wglGetProcAddress("glGetProgramiv");
    GET_INFO_LOG GetShaderInfoLog = (GET_INFO_LOG)wglGetProcAddress("glGetShaderInfoLog");
    CREATE_PROGRAM CreateProgram = (CREATE_PROGRAM)wglGetProcAddress("glCreateProgram");
    ATTACH_SHADER AttachShader = (ATTACH_SHADER)wglGetProcAddress("glAttachShader");
    LINK_PROGRAM LinkProgram = (LINK_PROGRAM)wglGetProcAddress("glLinkProgram");
    USE_PROGRAM UseProgram = (USE_PROGRAM)wglGetProcAddress("glUseProgram");
    GET_UNIFORM_LOCATION GetUniformLocation = (GET_UNIFORM_LOCATION)wglGetProcAddress("glGetUniformLocation");
    UNIFORM_4F Uniform4f = (UNIFORM_4F)wglGetProcAddress("glUniform4f");
    GEN_OBJECTS GenFramebuffers = (GEN_OBJECTS)wglGetProcAddress("glGenFramebuffers");
    BIND_OBJECT BindFramebuffer = (BIND_OBJECT)wglGetProcAddress("glBindFramebuffer");
    FRAMEBUFFER_TEXTURE_2D FramebufferTexture2D = (FRAMEBUFFER_TEXTURE_2D)wglGetProcAddress("glFramebufferTexture2D");
    CHECK_FRAMEBUFFER_STATUS CheckFramebufferStatus = (CHECK_FRAMEBUFFER_STATUS)wglGetProcAddress("glCheckFramebufferStatus");
    GEN_OBJECTS GenBuffers = (GEN_OBJECTS)wglGetProcAddress("glGenBuffers");
    BIND_OBJECT BindBuffer = (BIND_OBJECT)wglGetProcAddress("glBindBuffer");
    BUFFER_DATA BufferData = (BUFFER_DATA)wglGetProcAddress("glBufferData");
    unsigned int Texture[3];
    unsigned int Framebuffer;
    unsigned int Buffer;
    unsigned int Program;
    unsigned int Shader[2];
    char Log[400];
    DWORD Start;
    int Status;
    int Frames;
    int i, x, y;

    printf("\nmore of OpenGL, a step at a time\n");
    Announce("depth test (a red square in front, a green one drawn after it behind)");
    Begin();
    glEnable(GL_DEPTH_TEST);
    glColor3f(1.0f, 0.0f, 0.0f); Quad(0.5f, -0.5f, 1.0f);
    glColor3f(0.0f, 1.0f, 0.0f); Quad(0.8f, 0.5f, 1.0f);
    Report("depth test", "ff 00 00 ff is right");
    glDisable(GL_DEPTH_TEST);
    SwapBuffers(Dc);

    Announce("blending (blue at half strength over red)");
    Begin();
    glColor3f(1.0f, 0.0f, 0.0f); Quad(0.8f, 0.0f, 1.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.0f, 0.0f, 1.0f, 0.5f); Quad(0.5f, 0.0f, 1.0f);
    glDisable(GL_BLEND);
    Report("blending", "about 80 00 80");
    SwapBuffers(Dc);

    Announce("a texture (64 by 64, yellow and blue squares, nearest)");
    for (y = 0; y < 64; y += 1) {
        for (x = 0; x < 64; x += 1) {
            i = (y * 64 + x) * 4;
            Texels[i + 0] = ((x / 8 + y / 8) & 1) ? 0xFF : 0x28;
            Texels[i + 1] = ((x / 8 + y / 8) & 1) ? 0xC8 : 0x50;
            Texels[i + 2] = ((x / 8 + y / 8) & 1) ? 0x28 : 0xC8;
            Texels[i + 3] = 0xFF;
        }
    }

    glGenTextures(3, Texture);
    glBindTexture(GL_TEXTURE_2D, Texture[0]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, Texels);
    Begin();
    glEnable(GL_TEXTURE_2D);
    Quad(0.9f, 0.0f, 1.0f);
    Report("texture", "28 50 c8 ff is right: the blue square at the middle");
    SwapBuffers(Dc);

    Announce("a texture with its smaller levels made by the driver (256 by 256, drawn small)");
    for (y = 0; y < 256; y += 1) {
        for (x = 0; x < 256; x += 1) {
            i = (y * 256 + x) * 4;
            Texels[i + 0] = (x & 1) ? 0xFF : 0x00;
            Texels[i + 1] = (y & 1) ? 0xFF : 0x00;
            Texels[i + 2] = 0x40;
            Texels[i + 3] = 0xFF;
        }
    }

    glBindTexture(GL_TEXTURE_2D, Texture[1]);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP_, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, Texels);
    Begin();
    Quad(0.1f, 0.0f, 1.0f);
    Report("mipmaps", "about 80 80 40: the stripes averaged");
    glDisable(GL_TEXTURE_2D);
    SwapBuffers(Dc);

    Announce("a shader program (GLSL 1.20, the colour a uniform)");
    if (CreateShader == NULL || ShaderSource == NULL || CompileShader == NULL || CreateProgram == NULL || AttachShader == NULL ||
        LinkProgram == NULL || UseProgram == NULL || GetUniformLocation == NULL || Uniform4f == NULL || GetShaderiv == NULL ||
        GetProgramiv == NULL || GetShaderInfoLog == NULL) {

        printf("shader program: the driver does not give the calls\n");

    } else {
        static const char *VertexText = "#version 120\nvoid main() { gl_Position = gl_Vertex; }\n";
        static const char *FragmentText = "#version 120\nuniform vec4 colour;\nvoid main() { gl_FragColor = colour * vec4(0.5, 1.0, 1.0, 1.0); }\n";

        Shader[0] = CreateShader(GL_VERTEX_SHADER_);
        ShaderSource(Shader[0], 1, &VertexText, NULL);
        CompileShader(Shader[0]);
        Shader[1] = CreateShader(GL_FRAGMENT_SHADER_);
        ShaderSource(Shader[1], 1, &FragmentText, NULL);
        CompileShader(Shader[1]);
        for (i = 0; i < 2; i += 1) {
            Status = 0;
            GetShaderiv(Shader[i], GL_COMPILE_STATUS_, &Status);
            if (!Status) {
                Log[0] = 0;
                GetShaderInfoLog(Shader[i], sizeof(Log), NULL, Log);
                printf("shader %d did not compile: %s\n", i, Log);
            }
        }

        Program = CreateProgram();
        AttachShader(Program, Shader[0]);
        AttachShader(Program, Shader[1]);
        LinkProgram(Program);
        Status = 0;
        GetProgramiv(Program, GL_LINK_STATUS_, &Status);
        printf("the program %s\n", Status ? "linked" : "did NOT link");
        fflush(stdout);
        Begin();
        UseProgram(Program);
        Uniform4f(GetUniformLocation(Program, "colour"), 1.0f, 0.5f, 0.25f, 1.0f);
        Quad(0.8f, 0.0f, 1.0f);
        Report("shader program", "about 80 80 40 ff");
        UseProgram(0);
        SwapBuffers(Dc);
    }

    Announce("drawing into a texture, then drawing with it (a framebuffer object)");
    if (GenFramebuffers == NULL || BindFramebuffer == NULL || FramebufferTexture2D == NULL || CheckFramebufferStatus == NULL) {
        printf("framebuffer object: the driver does not give the calls\n");

    } else {
        glBindTexture(GL_TEXTURE_2D, Texture[2]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 128, 128, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        GenFramebuffers(1, &Framebuffer);
        BindFramebuffer(GL_FRAMEBUFFER_, Framebuffer);
        FramebufferTexture2D(GL_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_TEXTURE_2D, Texture[2], 0);
        Status = (int)CheckFramebufferStatus(GL_FRAMEBUFFER_);
        printf("the framebuffer is %s (%04x)\n", Status == GL_FRAMEBUFFER_COMPLETE_ ? "complete" : "NOT complete", Status);
        fflush(stdout);
        glViewport(0, 0, 128, 128);
        glClearColor(0.0f, 0.5f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glColor3f(1.0f, 1.0f, 0.0f); Quad(0.5f, 0.0f, 1.0f);
        BindFramebuffer(GL_FRAMEBUFFER_, 0);
        Begin();
        glEnable(GL_TEXTURE_2D);
        Quad(0.9f, 0.0f, 1.0f);
        glDisable(GL_TEXTURE_2D);
        Report("framebuffer object", "ff ff 00 ff is right: the yellow square in the blue texture");
        SwapBuffers(Dc);
    }

    //
    // Mesa holds SwapBuffers to the refresh rate unless told otherwise (WGL_EXT_swap_control): told here,
    // so that the count is what the driver can do.
    //

    {
        typedef BOOL (WINAPI *SWAP_INTERVAL)(int);
        SWAP_INTERVAL SwapInterval = (SWAP_INTERVAL)wglGetProcAddress("wglSwapIntervalEXT");

        printf("swap interval: %s\n", SwapInterval == NULL ? "the driver has no wglSwapIntervalEXT" :
               SwapInterval(0) ? "set to 0, no waiting for the refresh" : "wglSwapIntervalEXT(0) failed");
    }

    Announce("3000 triangles a frame from a vertex buffer, 5 seconds");
    for (i = 0; i < 3000; i += 1) {
        float cx = (float)(i % 60) / 30.0f - 0.98f;
        float cy = (float)(i / 60) / 25.0f - 0.98f;

        Vertices[i * 6 + 0] = cx;          Vertices[i * 6 + 1] = cy;
        Vertices[i * 6 + 2] = cx + 0.03f;  Vertices[i * 6 + 3] = cy;
        Vertices[i * 6 + 4] = cx + 0.015f; Vertices[i * 6 + 5] = cy + 0.035f;
    }

    if (GenBuffers != NULL && BindBuffer != NULL && BufferData != NULL) {
        GenBuffers(1, &Buffer);
        BindBuffer(GL_ARRAY_BUFFER_, Buffer);
        BufferData(GL_ARRAY_BUFFER_, sizeof(Vertices), Vertices, GL_STATIC_DRAW_);
        glVertexPointer(2, GL_FLOAT, 0, NULL);

    } else {
        printf("no vertex buffer objects: from the program's memory\n");
        glVertexPointer(2, GL_FLOAT, 0, Vertices);
    }

    glEnableClientState(GL_VERTEX_ARRAY);
    Start = GetTickCount();
    Frames = 0;
    while (GetTickCount() - Start < 5000) {
        Begin();
        glRotatef((float)(GetTickCount() - Start) * 0.02f, 0.0f, 0.0f, 1.0f);
        glColor3f(1.0f, 0.8f, 0.2f);
        glDrawArrays(GL_TRIANGLES, 0, 9000);
        SwapBuffers(Dc);
        Frames += 1;
    }

    glDisableClientState(GL_VERTEX_ARRAY);
    printf("triangles: %d frames in 5 seconds, glGetError %04x\n", Frames, glGetError());
    printf("more of OpenGL: done\n");
    fflush(stdout);
}
