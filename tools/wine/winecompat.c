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

/*
 * Routines of Windows after XP, and of Wine's own DLLs, that oleaut32 calls.
 *
 * RegDeleteKeyExW: the key deleted in the view of the registry the access mask names. A 32-bit
 * system has one view: RegDeleteKeyW.
 */

__declspec(dllimport) long __stdcall RegDeleteKeyW(void *key, const unsigned short *subkey);

long __stdcall RegDeleteKeyExW(void *key, const unsigned short *subkey, unsigned long access, unsigned long reserved)
{
    return RegDeleteKeyW(key, subkey);
}
void *__imp_RegDeleteKeyExW = (void *)RegDeleteKeyExW;

/*
 * GetFinalPathNameByHandleW (Windows Vista): the path of an open file with its links followed.
 * Not available: no path is returned (0, ERROR_CALL_NOT_IMPLEMENTED) and the buffer is left as it
 * is. LoadTypeLibEx, its one caller, has the path it opened the file by in that buffer and goes on
 * with it: a type library reached through a link is then known by the name of the link.
 */

__declspec(dllimport) void __stdcall SetLastError(unsigned long error);

unsigned long __stdcall GetFinalPathNameByHandleW(void *file, unsigned short *path, unsigned long size, unsigned long flags)
{
    SetLastError(120 /* ERROR_CALL_NOT_IMPLEMENTED */);
    return 0;
}
void *__imp_GetFinalPathNameByHandleW = (void *)GetFinalPathNameByHandleW;

/*
 * GdiGetCharDimensions (an export of Wine's gdi32, GetCharDimensions of user32 on Windows): the
 * average width of a character of the font of a DC, as dialogs measure it (the extent of the 52
 * letters, halved and rounded, by 26), and the height of the font.
 */

typedef struct { long cx, cy; } WC_SIZE;
typedef struct { long tmHeight; long rest[14]; } WC_TEXTMETRIC;   /* larger than TEXTMETRICW */

__declspec(dllimport) int __stdcall GetTextMetricsW(void *dc, void *metrics);
__declspec(dllimport) int __stdcall GetTextExtentPointW(void *dc, const unsigned short *str, int count, WC_SIZE *size);

long __stdcall GdiGetCharDimensions(void *dc, void *metrics, long *height)
{
    static const unsigned short alphabet[] = {
        'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o','p','q','r','s','t','u','v','w','x','y','z',
        'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O','P','Q','R','S','T','U','V','W','X','Y','Z' };
    WC_TEXTMETRIC tm;
    WC_SIZE size;

    if (metrics != 0) {
        if (!GetTextMetricsW(dc, metrics)) return 0;
        tm.tmHeight = *(long *)metrics;
    } else if (!GetTextMetricsW(dc, &tm)) {
        return 0;
    }

    if (!GetTextExtentPointW(dc, alphabet, 52, &size)) return 0;
    if (height != 0) *height = tm.tmHeight;
    return (size.cx / 26 + 1) / 2;
}
void *__imp_GdiGetCharDimensions = (void *)GdiGetCharDimensions;

/*
 * The Windows Imaging Component (windowscodecs.dll, Windows Vista; an update for XP SP2), by which
 * Wine's oleaut32 decodes the pictures that are not bitmaps, icons or metafiles (GIF, JPEG, PNG).
 * It is not on the system: no factory, and OleLoadPicture of such a picture fails with this error
 * (E_NOTIMPL). GAPS.md.
 */

long __stdcall WICCreateImagingFactory_Proxy(unsigned int version, void **factory)
{
    if (factory != 0) *factory = 0;
    return 0x80004001L;
}

long __stdcall WICConvertBitmapSource(const void *format, void *source, void **converted)
{
    if (converted != 0) *converted = 0;
    return 0x80004001L;
}
