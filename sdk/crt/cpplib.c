/*
 * What the C++ standard library of the compiler (libcpmt.lib, linked statically into a program)
 * asks of the C run-time and of Windows that the system does not have: the locale of the C
 * run-time as the Universal CRT hands it out, the locks of a stream and of the locales, and a few
 * functions of Windows Vista and later (and of XP SP2), given here over those XP SP1 has.
 *
 * The locale is the "C" locale throughout: msvcrt.dll keeps its locale to itself, so the classes
 * of <locale> see no other, whatever setlocale is told.
 */
#include "xpcrt.h"

typedef struct { void *debug; long lock, recursion; void *owner, *semaphore; unsigned long spin; } XP_CS;
__declspec(dllimport) void __stdcall InitializeCriticalSection(XP_CS *);
__declspec(dllimport) int __stdcall InitializeCriticalSectionAndSpinCount(XP_CS *, unsigned long);
__declspec(dllimport) void __stdcall EnterCriticalSection(XP_CS *);
__declspec(dllimport) void __stdcall LeaveCriticalSection(XP_CS *);
__declspec(dllimport) int __stdcall CompareStringW(unsigned long, unsigned long, const xwchar *, int, const xwchar *, int);
__declspec(dllimport) int __stdcall GetLocaleInfoW(unsigned long, unsigned long, xwchar *, int);
__declspec(dllimport) int __stdcall LCMapStringW(unsigned long, unsigned long, const xwchar *, int, xwchar *, int);

IMP size_t __cdecl strftime(char *, size_t, const char *, const struct xp_tm *);
IMP size_t __cdecl wcsftime(xwchar *, size_t, const xwchar *, const struct xp_tm *);
IMP double __cdecl strtod(const char *, char **);
__declspec(dllimport) extern unsigned short *_pctype;

/* the locks: of the locales, and of streams (one for all of them: msvcrt.dll exports none per stream) */
static XP_CS xp_locale_lock, xp_file_lock;

static int __cdecl xp_init_locks(void)
{
    InitializeCriticalSection(&xp_locale_lock);
    InitializeCriticalSection(&xp_file_lock);
    return 0;
}

#pragma section(".CRT$XIAB", long, read)
__declspec(allocate(".CRT$XIAB")) int (__cdecl *xp_init_locks_entry)(void) = xp_init_locks;

void __cdecl _lock_locales(void) { EnterCriticalSection(&xp_locale_lock); }
void __cdecl _unlock_locales(void) { LeaveCriticalSection(&xp_locale_lock); }
void __cdecl _lock_file(void *stream) { EnterCriticalSection(&xp_file_lock); }
void __cdecl _unlock_file(void *stream) { LeaveCriticalSection(&xp_file_lock); }

/* the buffer of a stream, which the file buffer of C++ reads and writes in directly */
void __cdecl _get_stream_buffer_pointers(void *stream, char ***base, char ***ptr, int **count)
{
    struct xp_iobuf *f = (struct xp_iobuf *)stream;

    if (base != NULL) *base = &f->base;
    if (ptr != NULL) *ptr = &f->ptr;
    if (count != NULL) *count = &f->cnt;
}

/* the "C" locale: no name for any category, the code page of none, single bytes */
static xwchar *xp_locale_names[6];

xwchar ** __cdecl ___lc_locale_name_func(void) { return xp_locale_names; }
unsigned __cdecl ___lc_codepage_func(void) { return 0; }
unsigned __cdecl ___lc_collate_cp_func(void) { return 0; }
int __cdecl ___mb_cur_max_func(void) { return 1; }
const unsigned short * __cdecl __pctype_func(void) { return _pctype; }

size_t __cdecl __strncnt(const char *string, size_t count)
{
    size_t n;

    for (n = 0; n < count && string[n]; n++) ;
    return n;
}

float __cdecl strtof(const char *text, char **end)
{
    return (float)strtod(text, end);
}

/* (whether an exception is on its way: msvcrt.dll does not tell; no destructor here asks while one is) */
int __cdecl __uncaught_exception(void) { return 0; }
int __cdecl __uncaught_exceptions(void) { return 0; }

/* the names of days and months as the time classes of <locale> take them, ":Sun:Sunday:Mon:..." */
static void *xp_dup(const void *data, size_t size)
{
    char *copy = (char *)malloc(size);
    size_t i;

    if (copy != NULL) { for (i = 0; i < size; i++) copy[i] = ((const char *)data)[i]; }
    return copy;
}

#define XP_DAYS ":Sun:Sunday:Mon:Monday:Tue:Tuesday:Wed:Wednesday:Thu:Thursday:Fri:Friday:Sat:Saturday"
#define XP_MONTHS ":Jan:January:Feb:February:Mar:March:Apr:April:May:May:Jun:June:Jul:July:Aug:August:Sep:September:Oct:October:Nov:November:Dec:December"
#define XP_WIDE2(text) L##text
#define XP_WIDE(text) XP_WIDE2(text)

char * __cdecl _Getdays(void) { return (char *)xp_dup(XP_DAYS, sizeof(XP_DAYS)); }
char * __cdecl _Getmonths(void) { return (char *)xp_dup(XP_MONTHS, sizeof(XP_MONTHS)); }
xwchar * __cdecl _W_Getdays(void) { return (xwchar *)xp_dup(XP_WIDE(XP_DAYS), sizeof(XP_WIDE(XP_DAYS))); }
xwchar * __cdecl _W_Getmonths(void) { return (xwchar *)xp_dup(XP_WIDE(XP_MONTHS), sizeof(XP_WIDE(XP_MONTHS))); }

/* (the time data of a locale, handed back to _Strftime: msvcrt.dll formats with its own) */
void * __cdecl _Gettnames(void) { return malloc(4); }
void * __cdecl _W_Gettnames(void) { return malloc(4); }

size_t __cdecl _Strftime(char *buffer, size_t size, const char *format, const struct xp_tm *tm, void *names)
{
    return strftime(buffer, size, format, tm);
}

size_t __cdecl _Wcsftime(xwchar *buffer, size_t size, const xwchar *format, const struct xp_tm *tm, void *names)
{
    return wcsftime(buffer, size, format, tm);
}

/*
 * Functions of Windows the library imports and XP SP1 does not export. Each is given here with
 * its import pointer (__imp_NAME), which is what the objects of the library refer to; the locale
 * by name becomes the locale of the user.
 */
#define XP_LOCALE_USER_DEFAULT 0x0400

static int __stdcall xp_CompareStringEx(const xwchar *locale, unsigned long flags, const xwchar *a, int an, const xwchar *b, int bn,
                                        void *version, void *reserved, long param)
{
    return CompareStringW(XP_LOCALE_USER_DEFAULT, flags, a, an, b, bn);
}

static int __stdcall xp_GetLocaleInfoEx(const xwchar *locale, unsigned long type, xwchar *buffer, int size)
{
    return GetLocaleInfoW(XP_LOCALE_USER_DEFAULT, type, buffer, size);
}

static int __stdcall xp_LCMapStringEx(const xwchar *locale, unsigned long flags, const xwchar *source, int sn, xwchar *dest, int dn,
                                      void *version, void *reserved, long sort)
{
    return LCMapStringW(XP_LOCALE_USER_DEFAULT, flags, source, sn, dest, dn);
}

static int __stdcall xp_InitializeCriticalSectionEx(XP_CS *section, unsigned long spin, unsigned long flags)
{
    return InitializeCriticalSectionAndSpinCount(section, spin);
}

/* (EncodePointer and DecodePointer, of XP SP2: the pointer as it is) */
static void * __stdcall xp_EncodePointer(void *pointer) { return pointer; }
static void * __stdcall xp_DecodePointer(void *pointer) { return pointer; }

void *__imp_CompareStringEx = (void *)xp_CompareStringEx;
void *__imp_GetLocaleInfoEx = (void *)xp_GetLocaleInfoEx;
void *__imp_LCMapStringEx = (void *)xp_LCMapStringEx;
void *__imp_InitializeCriticalSectionEx = (void *)xp_InitializeCriticalSectionEx;
void *__imp_EncodePointer = (void *)xp_EncodePointer;
void *__imp_DecodePointer = (void *)xp_DecodePointer;

/*
 * Control flow guard: the library is compiled with it and calls through this pointer before an
 * indirect call. The system has no such check: the function it points to does nothing.
 */
static void __cdecl xp_guard_check(void *target) { }
void *__guard_check_icall_fptr = (void *)xp_guard_check;
void *__guard_dispatch_icall_fptr = (void *)xp_guard_check;

/* the handler of a function with a stack cookie and C++ exception data: that of C++ (gs.c on the check) */
int __cdecl __CxxFrameHandler3(void *record, void *frame, void *context, void *dispatcher);

int __cdecl __GSHandlerCheck_EH(void *record, void *frame, void *context, void *dispatcher)
{
    return __CxxFrameHandler3(record, frame, context, dispatcher);
}

#ifdef _M_ARM64
/*
 * What the processor can do, as the newer run-time keeps it for the C++ standard library (its
 * vector algorithms choose their instructions by it): bit N is what IsProcessorFeaturePresent
 * says of feature N. The system knows the features of its time; the newer ones read as absent,
 * and the library then keeps to what every ARM64 processor has.
 */
__declspec(dllimport) int __stdcall IsProcessorFeaturePresent(unsigned long);

unsigned __int64 __processor_features_0_63;
unsigned __int64 __processor_features_64_127;

static int __cdecl xp_init_features(void)
{
    unsigned long feature;

    for (feature = 0; feature < 64; feature++) {
        if (IsProcessorFeaturePresent(feature)) {
            __processor_features_0_63 |= (unsigned __int64)1 << feature;
        }

        if (IsProcessorFeaturePresent(feature + 64)) {
            __processor_features_64_127 |= (unsigned __int64)1 << feature;
        }
    }

    return 0;
}

#pragma section(".CRT$XIAC", long, read)
__declspec(allocate(".CRT$XIAC")) int (__cdecl *xp_init_features_entry)(void) = xp_init_features;
#endif
