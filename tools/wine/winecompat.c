/*
 * winecompat.c: what a module of Wine takes of its own C run-time and that of the system here does
 * not have, linked into each (build/make-winelib.sh): the standard files by their number, which the
 * newer run-time gives through __acrt_iob_func and the older one as the array _iob.
 */

struct _wc_iobuf { char *p; int cnt; char *base; int flag; int file; int charbuf; int bufsiz; char *tmpfname; };

__declspec(dllimport) extern struct _wc_iobuf _iob[];

void *__cdecl __acrt_iob_func(unsigned index)
{
    return &_iob[index];
}

/*
 * The hook of a module that Wine builds as a Unix shared object too (dll_soinit.c): nothing in a
 * module that is a PE image alone.
 */

void __cdecl __wine_init_so_dll(void)
{
}

/*
 * FindStringOrdinal, of the kernel32 of Windows Vista and later, which the script engines of Wine
 * call: the place of a string in another, compared by the values of its characters (or of their
 * upper case, IGNORE). After the routine of Wine (dlls/kernelbase/locale.c, LGPL 2.1 or later).
 */

#define WC_FIND_STARTSWITH 0x00100000
#define WC_FIND_ENDSWITH   0x00200000
#define WC_FIND_FROMSTART  0x00400000
#define WC_FIND_FROMEND    0x00800000

__declspec(dllimport) unsigned short __stdcall RtlUpcaseUnicodeChar(unsigned short c);
__declspec(dllimport) void __stdcall SetLastError(unsigned long e);

static int wc_len(const unsigned short *s) { int n = 0; while (s[n]) n++; return n; }

static int wc_same(const unsigned short *a, const unsigned short *b, int n, int ignore)
{
    while (n-- > 0) {
        unsigned short x = *a++, y = *b++;
        if (x != y && (!ignore || RtlUpcaseUnicodeChar(x) != RtlUpcaseUnicodeChar(y))) return 0;
    }
    return 1;
}

int __stdcall FindStringOrdinal(unsigned long flag, const unsigned short *src, int src_size,
                                const unsigned short *val, int val_size, int ignore)
{
    int offset, inc, count;

    if (!src || !val) { SetLastError(87 /* ERROR_INVALID_PARAMETER */); return -1; }
    if (flag != WC_FIND_FROMSTART && flag != WC_FIND_FROMEND && flag != WC_FIND_STARTSWITH && flag != WC_FIND_ENDSWITH) {
        SetLastError(1004 /* ERROR_INVALID_FLAGS */); return -1;
    }
    if (src_size == -1) src_size = wc_len(src);
    if (val_size == -1) val_size = wc_len(val);
    SetLastError(0);
    src_size -= val_size;
    if (src_size < 0) return -1;
    count = flag & (WC_FIND_FROMSTART | WC_FIND_FROMEND) ? src_size + 1 : 1;
    offset = flag & (WC_FIND_FROMSTART | WC_FIND_STARTSWITH) ? 0 : src_size;
    inc = flag & (WC_FIND_FROMSTART | WC_FIND_STARTSWITH) ? 1 : -1;
    while (count--) {
        if (wc_same(src + offset, val, val_size, ignore)) return offset;
        offset += inc;
    }
    return -1;
}

/* (as the modules import it) */
void *__imp_FindStringOrdinal = (void *)FindStringOrdinal;

/*
 * InitializeCriticalSectionEx (Windows Vista): rsaenh makes the lock of its handle table with it,
 * for the flag that keeps its debug information. On Windows XP every critical section has that.
 */

__declspec(dllimport) int __stdcall InitializeCriticalSectionAndSpinCount(void *section, unsigned long spin);

int __stdcall InitializeCriticalSectionEx(void *section, unsigned long spin, unsigned long flags)
{
    return InitializeCriticalSectionAndSpinCount(section, spin);
}

void *__imp_InitializeCriticalSectionEx = (void *)InitializeCriticalSectionEx;

/*
 * Routines of the C run-time of today the script engines call, which the run-time of the system
 * (msvcrt.dll of 2001) does not have. The engines format numbers and dates in the C locale: a
 * locale made by _create_locale is that one, whichever it names.
 */

__declspec(dllimport) unsigned short *__cdecl _itow(int value, unsigned short *str, int radix);
__declspec(dllimport) unsigned short *__cdecl _ltow(long value, unsigned short *str, int radix);
__declspec(dllimport) int __cdecl _vsnwprintf(unsigned short *str, unsigned int len, const unsigned short *format, char *args);

void *__cdecl _create_locale(int category, const char *locale) { static int c_locale; return &c_locale; }
void __cdecl _free_locale(void *locale) { }

int __cdecl _ltow_s(long value, unsigned short *str, unsigned int size, int radix)
{
    unsigned short buf[40];
    unsigned int n;

    if (!str || !size) return 22 /* EINVAL */;
    if (radix < 2 || radix > 36) { str[0] = 0; return 22; }
    _ltow(value, buf, radix);
    for (n = 0; buf[n]; n++) ;
    if (n >= size) { str[0] = 0; return 34 /* ERANGE */; }
    for (n = 0; (str[n] = buf[n]) != 0; n++) ;
    return 0;
}

int __cdecl _itow_s(int value, unsigned short *str, unsigned int size, int radix)
{
    return _ltow_s(value, str, size, radix);
}

int __cdecl _swprintf_l(unsigned short *str, unsigned int len, const unsigned short *format, void *locale, ...)
{
    char *args = (char *)(&locale + 1);
    int r = _vsnwprintf(str, len, format, args);
    if (len && r < 0) str[len - 1] = 0;
    return r;
}

long __cdecl lround(double x)
{
    return (long)(x < 0 ? x - 0.5 : x + 0.5);
}
