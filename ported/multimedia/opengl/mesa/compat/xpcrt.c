/*++

Module Name:

    xpcrt.c

Abstract:

    What Mesa, compiled against the headers of today's compiler, calls of the C
    run-time that msvcrt.dll of Windows XP does not have: the C99 mathematics
    (rounding, minimum and maximum, base 2 logarithm and power, the
    classification the new math.h makes its macros of), the C99 printf family
    with its counting return, the long long conversions, and a few of the
    universal run-time's own entries. Each is a routine of its name and, for the
    objects that ask for an import, __imp_NAME. The port's own (MESA-PORT.md).

    No header of the run-time is included: the routines here are the ones its
    headers declare, and some of them the compiler would make instructions.
    Compiled without optimization for that (build/make-mesalib.sh).

    fma is the product and the sum, each rounded: not the fused operation. Mesa
    uses it to fold constants of shaders; a last-bit difference from hardware
    that fuses.

--*/

#ifdef _WIN64
typedef unsigned __int64 size_t_;
#else
typedef unsigned int size_t_;
#endif
typedef __int64 int64;
typedef unsigned __int64 uint64;
typedef char *va_list_;

//
// The arguments of a routine that takes "...": by the compiler's __va_start, as its <stdarg.h>
// (xpprintf.c says what taking them to follow the last named argument did on ARM64).
//

void __cdecl __va_start(va_list_ *, ...);
#define SLOT(Last) ((sizeof(Last) + sizeof(void *) - 1) & ~(sizeof(void *) - 1))
#define ARGUMENTS(List, Last) __va_start(&(List), &(Last), SLOT(Last), __alignof(Last), &(Last))

double __cdecl floor(double);
double __cdecl ceil(double);
double __cdecl pow(double, double);
double __cdecl log(double);
double __cdecl frexp(double, int *);
double __cdecl strtod(const char *, char **);
int64 __cdecl _strtoi64(const char *, char **, int);
uint64 __cdecl _strtoui64(const char *, char **, int);
int __cdecl _vsnprintf(char *, size_t_, const char *, va_list_);
int __cdecl _vscprintf(const char *, va_list_);
void __cdecl abort(void);
int __cdecl _access(const char *, int);
int __cdecl _fileno(void *);
int __cdecl _getpid(void);
int __cdecl _isatty(int);
char * __cdecl _strdup(const char *);
int __cdecl _stricmp(const char *, const char *);
int __cdecl _unlink(const char *);
int __cdecl _fstat64(int, void *);

#define IMPORT(name) void *__imp_##name = (void *)name;

//
// The bits of a double and of a float.
//

static uint64 Bits(double x) { union { double d; uint64 u; } v; v.d = x; return v.u; }
static double FromBits(uint64 u) { union { double d; uint64 u; } v; v.u = u; return v.d; }
static unsigned BitsF(float x) { union { float f; unsigned u; } v; v.f = x; return v.u; }
static float FromBitsF(unsigned u) { union { float f; unsigned u; } v; v.u = u; return v.f; }
static int IsNan(double x) { return (Bits(x) & 0x7FFFFFFFFFFFFFFFui64) > 0x7FF0000000000000ui64; }

//
// The classification of the new math.h: 2 a NaN, 1 an infinity, 0 a zero, -2 a denormal, -1 the rest.
//

short __cdecl _dclass(double x)
{
    uint64 u = Bits(x) & 0x7FFFFFFFFFFFFFFFui64;

    if (u == 0) return 0;
    if (u == 0x7FF0000000000000ui64) return 1;
    if (u > 0x7FF0000000000000ui64) return 2;
    return u < 0x0010000000000000ui64 ? -2 : -1;
}

short __cdecl _fdclass(float x)
{
    unsigned u = BitsF(x) & 0x7FFFFFFF;

    if (u == 0) return 0;
    if (u == 0x7F800000) return 1;
    if (u > 0x7F800000) return 2;
    return u < 0x00800000 ? -2 : -1;
}

short __cdecl _dtest(double *x) { return _dclass(*x); }
short __cdecl _fdtest(float *x) { return _fdclass(*x); }

double __cdecl copysign(double x, double y)
{
    return FromBits((Bits(x) & 0x7FFFFFFFFFFFFFFFui64) | (Bits(y) & 0x8000000000000000ui64));
}

float __cdecl copysignf(float x, float y)
{
    return FromBitsF((BitsF(x) & 0x7FFFFFFF) | (BitsF(y) & 0x80000000));
}

double __cdecl trunc(double x) { return x < 0 ? ceil(x) : floor(x); }
float __cdecl truncf(float x) { return (float)trunc(x); }

//
// round: to the nearest, halves away from zero. rint: to the nearest, halves to even (the rounding mode the
// port runs in), by the addition that leaves no fraction bits.
//

double __cdecl round(double x)
{
    double a, r;

    if (IsNan(x) || _dclass(x) == 1) return x;
    a = x < 0 ? -x : x;
    r = floor(a);
    if (a - r >= 0.5) r += 1.0;
    return copysign(r, x);
}

float __cdecl roundf(float x) { return (float)round(x); }

double __cdecl rint(double x)
{
    volatile double t = 4503599627370496.0;     // 2^52
    volatile double r;
    double a = x < 0 ? -x : x;

    if (IsNan(x) || a >= t) return x;
    r = a + t;
    r = r - t;
    return copysign(r, x);
}

float __cdecl rintf(float x) { return (float)rint(x); }
long __cdecl lrint(double x) { return (long)rint(x); }
long __cdecl lrintf(float x) { return (long)rint(x); }
int64 __cdecl llrint(double x) { return (int64)rint(x); }
int64 __cdecl llrintf(float x) { return (int64)rint(x); }
long __cdecl lround(double x) { return (long)round(x); }
long __cdecl lroundf(float x) { return (long)round(x); }
int64 __cdecl llround(double x) { return (int64)round(x); }
int64 __cdecl llroundf(float x) { return (int64)round(x); }

double __cdecl fmax(double x, double y) { return IsNan(x) ? y : IsNan(y) ? x : x > y ? x : y; }
double __cdecl fmin(double x, double y) { return IsNan(x) ? y : IsNan(y) ? x : x < y ? x : y; }
float __cdecl fmaxf(float x, float y) { return (float)fmax(x, y); }
float __cdecl fminf(float x, float y) { return (float)fmin(x, y); }

double __cdecl fma(double x, double y, double z) { return x * y + z; }
float __cdecl fmaf(float x, float y, float z) { return (float)((double)x * (double)y + (double)z); }

double __cdecl log2(double x)
{
    int e;
    double m = frexp(x, &e);

    if (m == 0.5) return (double)(e - 1);       // a power of two: exactly
    return log(x) * 1.4426950408889634074;
}

float __cdecl log2f(float x) { return (float)log2(x); }
float __cdecl exp2f(float x) { return (float)pow(2.0, x); }

int64 __cdecl llabs(int64 x) { return x < 0 ? -x : x; }

//
// The C99 printf with a count: the length the whole text has, written or not; always terminated.
//

int __cdecl vsnprintf(char *Buffer, size_t_ Count, const char *Format, va_list_ Arguments)
{
    int n = -1;

    if (Count != 0) {
        n = _vsnprintf(Buffer, Count, Format, Arguments);
        if (n < 0 || (size_t_)n >= Count) {
            Buffer[Count - 1] = 0;
            n = -1;
        }
    }

    return n >= 0 ? n : _vscprintf(Format, Arguments);
}

int __cdecl snprintf(char *Buffer, size_t_ Count, const char *Format, ...)
{
    va_list_ Arguments;

    ARGUMENTS(Arguments, Format);
    return vsnprintf(Buffer, Count, Format, Arguments);
}

float __cdecl strtof(const char *Text, char **End) { return (float)strtod(Text, End); }
int64 __cdecl strtoll(const char *Text, char **End, int Base) { return _strtoi64(Text, End, Base); }
uint64 __cdecl strtoull(const char *Text, char **End, int Base) { return _strtoui64(Text, End, Base); }

size_t_ __cdecl strnlen(const char *Text, size_t_ Maximum)
{
    size_t_ n = 0;

    while (n < Maximum && Text[n] != 0) n += 1;
    return n;
}

char * __cdecl strtok_s(char *Text, const char *Delimiters, char **Context)
{
    const char *d;
    char *Token;

    if (Text == 0) Text = *Context;
    if (Text == 0) return 0;
    for (; *Text != 0; Text += 1) {
        for (d = Delimiters; *d != 0 && *d != *Text; d += 1) { }
        if (*d == 0) break;
    }

    if (*Text == 0) { *Context = 0; return 0; }
    Token = Text;
    for (; *Text != 0; Text += 1) {
        for (d = Delimiters; *d != 0 && *d != *Text; d += 1) { }
        if (*d != 0) { *Text = 0; *Context = Text + 1; return Token; }
    }

    *Context = 0;
    return Token;
}

//
// The standard streams of msvcrt.dll, whose FILE is 32 bytes (the new headers ask for them by a call).
//

__declspec(dllimport) extern char _iob[];
void * __cdecl __acrt_iob_func(unsigned Index) { return _iob + 32 * Index; }

//
// fstat with 64-bit times and a 32-bit size (the st of the new headers), from msvcrt's with a 64-bit size.
//

int __cdecl _fstat64i32(int File, void *Stat)
{
    struct { unsigned dev; unsigned short ino, mode; short nlink, uid, gid; unsigned rdev; int64 size, atime, mtime, ctime; } s;
    struct { unsigned dev; unsigned short ino, mode; short nlink, uid, gid; unsigned rdev; long size; int64 atime, mtime, ctime; } *o = Stat;
    int r = _fstat64(File, &s);

    if (r == 0) {
        o->dev = s.dev; o->ino = s.ino; o->mode = s.mode; o->nlink = s.nlink; o->uid = s.uid; o->gid = s.gid;
        o->rdev = s.rdev; o->size = (long)s.size; o->atime = s.atime; o->mtime = s.mtime; o->ctime = s.ctime;
    }

    return r;
}

void __cdecl _invoke_watson(const unsigned short *a, const unsigned short *b, const unsigned short *c, unsigned d, unsigned e)
{
    abort();
}

unsigned __cdecl _set_abort_behavior(unsigned Flags, unsigned Mask) { return 0; }

//
// The names without the underscore, which msvcrt.lib of the XP build does not carry.
//

int __cdecl access(const char *Path, int Mode) { return _access(Path, Mode); }
int __cdecl fileno(void *Stream) { return _fileno(Stream); }
int __cdecl getpid(void) { return _getpid(); }
int __cdecl isatty(int File) { return _isatty(File); }
//
// asprintf of GNU: the text formatted into memory of malloc.
//

void * __cdecl malloc(size_t_);

int __cdecl asprintf(char **Text, const char *Format, ...)
{
    va_list_ Arguments;
    int Length;

    ARGUMENTS(Arguments, Format);

    Length = _vscprintf(Format, Arguments);
    *Text = Length < 0 ? (char *)0 : malloc(Length + 1);
    if (*Text == (char *)0) {
        return -1;
    }

    Length = _vsnprintf(*Text, Length + 1, Format, Arguments);
    (*Text)[Length < 0 ? 0 : Length] = 0;
    return Length;
}

char * __cdecl strdup(const char *Text) { return _strdup(Text); }
int __cdecl stricmp(const char *a, const char *b) { return _stricmp(a, b); }
int __cdecl unlink(const char *Path) { return _unlink(Path); }

IMPORT(_dclass) IMPORT(_fdclass) IMPORT(_dtest) IMPORT(_fdtest) IMPORT(copysign) IMPORT(copysignf) IMPORT(trunc) IMPORT(truncf)
IMPORT(round) IMPORT(roundf) IMPORT(rint) IMPORT(rintf) IMPORT(lrint) IMPORT(lrintf) IMPORT(llrint) IMPORT(llrintf) IMPORT(lround)
IMPORT(lroundf) IMPORT(llround) IMPORT(llroundf) IMPORT(asprintf) IMPORT(fmax) IMPORT(fmin) IMPORT(fmaxf) IMPORT(fminf) IMPORT(fma) IMPORT(fmaf) IMPORT(log2)
IMPORT(log2f) IMPORT(exp2f) IMPORT(llabs) IMPORT(vsnprintf) IMPORT(snprintf) IMPORT(strtof) IMPORT(strtoll) IMPORT(strtoull)
IMPORT(strnlen) IMPORT(strtok_s) IMPORT(__acrt_iob_func) IMPORT(_fstat64i32) IMPORT(_invoke_watson) IMPORT(_set_abort_behavior)
IMPORT(access) IMPORT(fileno) IMPORT(getpid) IMPORT(isatty) IMPORT(strdup) IMPORT(stricmp) IMPORT(unlink)
