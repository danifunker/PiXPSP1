/*++

    xpprintf.c: the printf family for Mesa on Windows XP.

    Mesa writes C99 formats: "%lld" and "%llu" for 64 bits, "%jd" for intmax_t (PRIiMAX is
    "lli" in the headers it is compiled with), "%zu" for sizes, "%td", "%hhu". msvcrt.dll of
    XP knows none of these length modifiers: "%lli" takes 32 bits of the 64 and every
    argument after it is read from the wrong place. That is how "#version 120" came out of
    Mesa's GLSL preprocessor as "#version 120(null)(null)" and no shader with a #version line
    compiled.

    The routines here stand in front of the ones of msvcrt.dll (an object of the link wins over
    the import library) and hand it the format rewritten: "ll" and "j" become "I64", "z", "t"
    and "hh" are dropped (the argument is 32 bits on this machine, or an int by promotion); on
    a 64-bit machine "z" and "t" become "I64" too.

    The arguments of the routines that take "..." are found with the compiler's own __va_start,
    as its <stdarg.h> does. Until 2026-12-25 they were taken to follow the last named argument
    in memory, which holds on x86 and happened to hold on 32-bit ARM. On ARM64 it does not:
    every format with an argument printed what was beside the format on the stack, the version
    string of the context came out as rubbish, and a "%s" faulted (glinfo, and the OpenGL screen
    savers ended at once).
    Other formats pass as they are, without a copy.

    No header of the run-time is included, as in xpcrt.c.

--*/

#ifdef _WIN64
typedef unsigned __int64 size_t_;
#else
typedef unsigned int size_t_;
#endif
typedef char *va_list_;

void * __stdcall GetModuleHandleA(const char *);
void * __stdcall GetProcAddress(void *, const char *);
void * __cdecl malloc(size_t_);
void __cdecl free(void *);
size_t_ __cdecl strlen(const char *);

void __cdecl __va_start(va_list_ *, ...);
#define SLOT(Last) ((sizeof(Last) + sizeof(void *) - 1) & ~(sizeof(void *) - 1))
#define ARGUMENTS(List, Last) __va_start(&(List), &(Last), SLOT(Last), __alignof(Last), &(Last))
#define IMPORT(name) void *__imp_##name = (void *)name;

typedef int (__cdecl *VSNPRINTF)(char *, size_t_, const char *, va_list_);
typedef int (__cdecl *VSCPRINTF)(const char *, va_list_);
typedef int (__cdecl *VSPRINTF)(char *, const char *, va_list_);
typedef int (__cdecl *VFPRINTF)(void *, const char *, va_list_);
typedef int (__cdecl *VPRINTF)(const char *, va_list_);

static void *
Real (
    const char *Name
    )
{
    return GetProcAddress(GetModuleHandleA("msvcrt.dll"), Name);
}

static int
Flag (
    char c
    )
{
    return c == '-' || c == '+' || c == ' ' || c == '#' || c == '0';
}

static const char *
Translate (
    const char *Format,
    char *Local,
    size_t_ LocalSize,
    char **Heap
    )

/*++

Routine Description:

    The format as msvcrt.dll of XP understands it: Format itself when it has none of the
    modifiers of C99, else a copy with them rewritten, in Local if it fits, else in memory
    of malloc that *Heap names for the caller to free.

--*/

{
    const char *p;
    char *Out;
    char *q;
    int Needed = 0;

    *Heap = (char *)0;
    for (p = Format; *p != 0; p += 1) {
        if (*p != '%') {
            continue;
        }

        p += 1;
        while (Flag(*p)) p += 1;
        while ((*p >= '0' && *p <= '9') || *p == '*') p += 1;
        if (*p == '.') {
            p += 1;
            while ((*p >= '0' && *p <= '9') || *p == '*') p += 1;
        }

        if ((p[0] == 'l' && p[1] == 'l') || (p[0] == 'h' && p[1] == 'h') || *p == 'j' || *p == 'z' || *p == 't') {
            Needed = 1;
            break;
        }

        if (*p == 0) {
            break;
        }
    }

    if (!Needed) {
        return Format;
    }

    Needed = (int)strlen(Format) * 3 + 1;
    Out = Local;
    if ((size_t_)Needed > LocalSize) {
        Out = *Heap = malloc(Needed);
        if (Out == (char *)0) {
            return Format;
        }
    }

    q = Out;
    for (p = Format; *p != 0; ) {
        if (*p != '%') {
            *q++ = *p++;
            continue;
        }

        *q++ = *p++;
        while (Flag(*p)) *q++ = *p++;
        while ((*p >= '0' && *p <= '9') || *p == '*') *q++ = *p++;
        if (*p == '.') {
            *q++ = *p++;
            while ((*p >= '0' && *p <= '9') || *p == '*') *q++ = *p++;
        }

        if (p[0] == 'l' && p[1] == 'l') {
            *q++ = 'I'; *q++ = '6'; *q++ = '4';
            p += 2;

        } else if (*p == 'j') {
            *q++ = 'I'; *q++ = '6'; *q++ = '4';
            p += 1;

        } else if (p[0] == 'h' && p[1] == 'h') {
            p += 2;

        } else if (*p == 'z' || *p == 't') {
#ifdef _WIN64
            *q++ = 'I'; *q++ = '6'; *q++ = '4';
#endif
            p += 1;
        }

        if (*p != 0) {
            *q++ = *p++;
        }
    }

    *q = 0;
    return Out;
}

int __cdecl _vsnprintf(char *Buffer, size_t_ Count, const char *Format, va_list_ Arguments)
{
    static VSNPRINTF Routine;
    char Local[256];
    char *Heap;
    int n;

    if (Routine == (VSNPRINTF)0) {
        Routine = (VSNPRINTF)Real("_vsnprintf");
    }

    n = Routine(Buffer, Count, Translate(Format, Local, sizeof(Local), &Heap), Arguments);
    free(Heap);
    return n;
}

int __cdecl _vscprintf(const char *Format, va_list_ Arguments)
{
    static VSCPRINTF Routine;
    char Local[256];
    char *Heap;
    int n;

    if (Routine == (VSCPRINTF)0) {
        Routine = (VSCPRINTF)Real("_vscprintf");
    }

    n = Routine(Translate(Format, Local, sizeof(Local), &Heap), Arguments);
    free(Heap);
    return n;
}

int __cdecl vsprintf(char *Buffer, const char *Format, va_list_ Arguments)
{
    static VSPRINTF Routine;
    char Local[256];
    char *Heap;
    int n;

    if (Routine == (VSPRINTF)0) {
        Routine = (VSPRINTF)Real("vsprintf");
    }

    n = Routine(Buffer, Translate(Format, Local, sizeof(Local), &Heap), Arguments);
    free(Heap);
    return n;
}

int __cdecl vfprintf(void *File, const char *Format, va_list_ Arguments)
{
    static VFPRINTF Routine;
    char Local[256];
    char *Heap;
    int n;

    if (Routine == (VFPRINTF)0) {
        Routine = (VFPRINTF)Real("vfprintf");
    }

    n = Routine(File, Translate(Format, Local, sizeof(Local), &Heap), Arguments);
    free(Heap);
    return n;
}

int __cdecl vprintf(const char *Format, va_list_ Arguments)
{
    static VPRINTF Routine;
    char Local[256];
    char *Heap;
    int n;

    if (Routine == (VPRINTF)0) {
        Routine = (VPRINTF)Real("vprintf");
    }

    n = Routine(Translate(Format, Local, sizeof(Local), &Heap), Arguments);
    free(Heap);
    return n;
}

int __cdecl _snprintf(char *Buffer, size_t_ Count, const char *Format, ...)
{
    va_list_ List;

    ARGUMENTS(List, Format);
    return _vsnprintf(Buffer, Count, Format, List);
}

int __cdecl sprintf(char *Buffer, const char *Format, ...)
{
    va_list_ List;

    ARGUMENTS(List, Format);
    return vsprintf(Buffer, Format, List);
}

int __cdecl fprintf(void *File, const char *Format, ...)
{
    va_list_ List;

    ARGUMENTS(List, Format);
    return vfprintf(File, Format, List);
}

int __cdecl printf(const char *Format, ...)
{
    va_list_ List;

    ARGUMENTS(List, Format);
    return vprintf(Format, List);
}

IMPORT(_vsnprintf) IMPORT(_vscprintf) IMPORT(vsprintf) IMPORT(vfprintf) IMPORT(vprintf) IMPORT(_snprintf) IMPORT(sprintf)
IMPORT(fprintf) IMPORT(printf)
