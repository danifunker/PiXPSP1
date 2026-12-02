/*++

Module Name:

    glinfo.c

Abstract:

    What OpenGL a window gets, step by step: the installable client driver the
    display driver names, the pixel formats and whose they are, and a context
    on one of them with its vendor, renderer and version and a triangle.
    "glinfo generic" takes a format of the generic implementation; "glinfo N"
    shows the triangle for N seconds (default 5). The port's own.

--*/

#include <windows.h>
#include <gl/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OPENGL_GETINFO_ESCAPE 4353

void MoreTests(HDC Dc);     // glmore.c

//
// A fault in the client driver, written out before the program goes: the address, the registers and
// what on the stack points into the driver, each also as an offset in pixpgl.dll for its map.
//

static LONG WINAPI Fault(EXCEPTION_POINTERS *Info)
{
    EXCEPTION_RECORD *Record = Info->ExceptionRecord;
    CONTEXT *Context = Info->ContextRecord;
    MEMORY_BASIC_INFORMATION Memory;
    ULONG_PTR Base = (ULONG_PTR)GetModuleHandleA("pixpgl.dll");
    ULONG_PTR Gl = (ULONG_PTR)GetModuleHandleA("opengl32.dll");
    ULONG_PTR End = Base;
    ULONG *Stack = (ULONG *)Context->Sp;
    ULONG *Registers = (ULONG *)&Context->R0;
    int i, n = 0;

    while (VirtualQuery((void *)End, &Memory, sizeof(Memory)) && (ULONG_PTR)Memory.AllocationBase == Base) {
        End += Memory.RegionSize;
    }

    printf("FAULT %08lx at %08lx", Record->ExceptionCode, (ULONG)(ULONG_PTR)Record->ExceptionAddress);
    if (Record->NumberParameters >= 2) {
        printf(", %s address %08lx", Record->ExceptionInformation[0] ? "writing" : "reading",
               (ULONG)Record->ExceptionInformation[1]);
    }

    printf("\npixpgl.dll %08lx to %08lx, opengl32.dll %08lx\n", (ULONG)Base, (ULONG)End, (ULONG)Gl);
    printf("pc %08lx lr %08lx sp %08lx psr %08lx\n", Context->Pc, Context->Lr, Context->Sp, Context->Cpsr);
    for (i = 0; i < 13; i += 1) {
        printf("r%d %08lx%s", i, Registers[i], i % 4 == 3 || i == 12 ? "\n" : "  ");
    }

    if ((ULONG_PTR)Context->Pc >= Base && (ULONG_PTR)Context->Pc < End) {
        printf("pc is pixpgl+%08lx\n", Context->Pc - (ULONG)Base);
    }

    if ((ULONG_PTR)Context->Lr >= Base && (ULONG_PTR)Context->Lr < End) {
        printf("lr is pixpgl+%08lx\n", Context->Lr - (ULONG)Base);
    }

    printf("on the stack, into pixpgl.dll:\n");
    for (i = 0; i < 2048 && n < 48; i += 1) {
        if (IsBadReadPtr(&Stack[i], sizeof(ULONG))) {
            break;
        }

        if (Stack[i] >= Base && Stack[i] < End) {
            printf("  sp+%04x pixpgl+%08lx\n", i * 4, Stack[i] - (ULONG)Base);
            n += 1;
        }
    }

    fflush(stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}

int __cdecl main(int argc, char **argv)
{
    struct { ULONG Version; ULONG DriverVersion; WCHAR Name[MAX_PATH + 1]; } DriverName;
    PIXELFORMATDESCRIPTOR Pfd;
    WNDCLASSA Class;
    HWND Window;
    HDC Dc;
    HGLRC Context;
    ULONG SubEscape = 0;
    BOOL WantGeneric = FALSE;
    BOOL More = FALSE;
    BOOL Single = FALSE;
    int Seconds = 5;
    int Count, Format, Chosen = 0, Generic = 0, Icd = 0, i;
    DWORD Start;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "generic")) {
            WantGeneric = TRUE;
        } else if (!strcmp(argv[i], "icd")) {
            i += 1;
        } else if (!strcmp(argv[i], "more")) {
            More = TRUE;
        } else if (!strcmp(argv[i], "single")) {
            Single = TRUE;      // a format without a back buffer: what is drawn goes to the window at glFlush
        } else {
            Seconds = atoi(argv[i]);
        }
    }

    memset(&Class, 0, sizeof(Class));
    Class.style = CS_OWNDC;
    Class.lpfnWndProc = DefWindowProcA;
    Class.hInstance = GetModuleHandleA(NULL);
    Class.lpszClassName = "glinfo";
    RegisterClassA(&Class);
    Window = CreateWindowA("glinfo", "glinfo", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                           40, 40, 340, 280, NULL, NULL, Class.hInstance, NULL);
    if (Window == NULL) {
        printf("CreateWindow failed: %lu\n", GetLastError());
        return 1;
    }

    Dc = GetDC(Window);

    memset(&DriverName, 0, sizeof(DriverName));
    i = ExtEscape(Dc, OPENGL_GETINFO_ESCAPE, sizeof(SubEscape), (LPCSTR)&SubEscape, sizeof(DriverName), (LPSTR)&DriverName);
    if (i > 0) {
        printf("display driver names the client driver \"%ls\", version %lu, driver version %lu\n",
               DriverName.Name, DriverName.Version, DriverName.DriverVersion);
    } else {
        printf("display driver names no client driver (escape returned %d)\n", i);
    }

    //
    // "glinfo icd NAME.dll": the client driver asked directly, past opengl32.dll.
    //

    for (i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "icd")) {
            typedef LONG (APIENTRY *DESCRIBE)(HDC, INT, ULONG, PIXELFORMATDESCRIPTOR *);
            typedef BOOL (APIENTRY *VALIDATE)(ULONG);
            HMODULE Module = LoadLibraryA(argv[i + 1]);
            DESCRIBE Describe;
            VALIDATE Validate;
            LONG Formats;

            if (Module == NULL) {
                printf("LoadLibrary(%s) failed: %lu\n", argv[i + 1], GetLastError());
                return 1;
            }

            Describe = (DESCRIBE)GetProcAddress(Module, "DrvDescribePixelFormat");
            Validate = (VALIDATE)GetProcAddress(Module, "DrvValidateVersion");
            printf("%s loaded at %p: DrvDescribePixelFormat %p, DrvValidateVersion %p\n", argv[i + 1], Module, Describe, Validate);
            if (Validate != NULL) {
                printf("DrvValidateVersion(%lu) = %d\n", DriverName.DriverVersion, Validate(DriverName.DriverVersion));
            }

            if (Describe != NULL) {
                SetLastError(0);
                Formats = Describe(Dc, 1, sizeof(Pfd), &Pfd);
                printf("DrvDescribePixelFormat = %ld formats (last error %lu)\n", Formats, GetLastError());
            }

            fflush(stdout);
            return 0;
        }
    }

    Count = DescribePixelFormat(Dc, 1, sizeof(Pfd), &Pfd);
    printf("%d pixel formats\n", Count);
    for (Format = 1; Format <= Count; Format++) {
        BOOL IsGeneric;

        if (!DescribePixelFormat(Dc, Format, sizeof(Pfd), &Pfd)) {
            continue;
        }

        IsGeneric = (Pfd.dwFlags & PFD_GENERIC_FORMAT) != 0;
        if (IsGeneric) Generic += 1; else Icd += 1;
        if (Chosen == 0 && IsGeneric == WantGeneric && (Pfd.dwFlags & PFD_DRAW_TO_WINDOW) &&
            (Pfd.dwFlags & PFD_SUPPORT_OPENGL) && ((Pfd.dwFlags & PFD_DOUBLEBUFFER) != 0) == !Single &&
            Pfd.iPixelType == PFD_TYPE_RGBA && Pfd.cDepthBits >= 16) {
            Chosen = Format;
        }
    }

    printf("%d of a client driver, %d generic\n", Icd, Generic);
    if (Chosen == 0) {
        printf("no %s double-buffered RGBA format with depth for a window\n", WantGeneric ? "generic" : "client driver");
        return 1;
    }

    DescribePixelFormat(Dc, Chosen, sizeof(Pfd), &Pfd);
    printf("format %d: %d colour bits, %d depth, %d stencil, flags %08lx\n", Chosen, Pfd.cColorBits, Pfd.cDepthBits,
           Pfd.cStencilBits, Pfd.dwFlags);
    if (!SetPixelFormat(Dc, Chosen, &Pfd)) {
        printf("SetPixelFormat failed: %lu\n", GetLastError());
        return 1;
    }

    Context = wglCreateContext(Dc);
    if (Context == NULL) {
        printf("wglCreateContext failed: %lu\n", GetLastError());
        return 1;
    }

    if (!wglMakeCurrent(Dc, Context)) {
        printf("wglMakeCurrent failed: %lu\n", GetLastError());
        return 1;
    }

    SetUnhandledExceptionFilter(Fault);
    printf("vendor:   %s\nrenderer: %s\nversion:  %s\n", (const char *)glGetString(GL_VENDOR),
           (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION));
    fflush(stdout);

    //
    // Step by step, each announced before it is tried, each read back: a hardware driver that stops
    // or draws wrong shows where.
    //

    {
        unsigned char Pixel[4];

        printf("clearing...\n"); fflush(stdout);
        glViewport(0, 0, 332, 246);
        glClearColor(0.1f, 0.2f, 0.4f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        printf("glClear returned; glFinish...\n"); fflush(stdout);
        glFinish();
        printf("glFinish returned; glReadPixels...\n"); fflush(stdout);
        memset(Pixel, 0xEE, sizeof(Pixel));
        glReadPixels(5, 5, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, Pixel);
        printf("cleared: the pixel at 5,5 is %02x %02x %02x %02x (1a 33 66 ff is right), glGetError %04x\n", Pixel[0], Pixel[1],
               Pixel[2], Pixel[3], glGetError());
        fflush(stdout);
        printf("a triangle...\n"); fflush(stdout);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glBegin(GL_TRIANGLES);
        glColor3f(1.0f, 0.0f, 0.0f); glVertex2f(0.0f, 0.8f);
        glColor3f(0.0f, 1.0f, 0.0f); glVertex2f(-0.7f, -0.6f);
        glColor3f(0.0f, 0.0f, 1.0f); glVertex2f(0.7f, -0.6f);
        glEnd();
        glFinish();
        memset(Pixel, 0xEE, sizeof(Pixel));
        glReadPixels(166, 123, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, Pixel);
        printf("drawn: the pixel in the middle is %02x %02x %02x %02x (a mix of the three colours, not 1a 33 66), glGetError %04x\n",
               Pixel[0], Pixel[1], Pixel[2], Pixel[3], glGetError());
        fflush(stdout);
        if (Single) {
            glFlush();
            Sleep(1500);
        } else {
            printf("the first SwapBuffers...\n"); fflush(stdout);
        SwapBuffers(Dc);
        printf("shown\n"); fflush(stdout);
        }

        {
            COLORREF Seen;

            GdiFlush();
            Sleep(500);
            Seen = GetPixel(Dc, 166, 245 - 123);
            printf("in the window, by GDI: the middle is %02x %02x %02x (the triangle; 1a 33 66 or anything else: it did not get there)\n",
                   GetRValue(Seen), GetGValue(Seen), GetBValue(Seen));
            fflush(stdout);
        }
    }

    Start = GetTickCount();
    i = 0;
    while (GetTickCount() - Start < (DWORD)Seconds * 1000) {
        MSG Message;

        while (PeekMessageA(&Message, NULL, 0, 0, PM_REMOVE)) {
            DispatchMessageA(&Message);
        }

        glViewport(0, 0, 332, 246);
        glClearColor(0.1f, 0.2f, 0.4f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glRotatef((float)(GetTickCount() - Start) * 0.05f, 0.0f, 0.0f, 1.0f);
        glBegin(GL_TRIANGLES);
        glColor3f(1.0f, 0.0f, 0.0f); glVertex2f(0.0f, 0.8f);
        glColor3f(0.0f, 1.0f, 0.0f); glVertex2f(-0.7f, -0.6f);
        glColor3f(0.0f, 0.0f, 1.0f); glVertex2f(0.7f, -0.6f);
        glEnd();
        SwapBuffers(Dc);
        i += 1;
    }

    printf("%d frames in %d seconds, glGetError %04x\n", i, Seconds, glGetError());
    fflush(stdout);
    if (More) {
        MoreTests(Dc);
    }

    wglMakeCurrent(NULL, NULL);
    wglDeleteContext(Context);
    ReleaseDC(Window, Dc);
    return 0;
}
