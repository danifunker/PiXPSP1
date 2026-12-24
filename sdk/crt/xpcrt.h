/*
 * xpcrt.lib: what a program compiled with the headers of Visual Studio 2017 and later (the
 * Universal CRT, the VC run-time) asks of the C run-time that msvcrt.dll of the system does not
 * export under that name, done with what it does export. See sdk/README.md.
 *
 * The files of this library include no header of the C run-time: the headers of the compiler
 * define their functions inline over the very names made here, and declare the functions of
 * msvcrt.dll otherwise than it has them (FILE, time_t, struct _stat). What is taken of msvcrt.dll
 * is declared below as it is there.
 */
#ifndef XPCRT_H
#define XPCRT_H

#include <stdarg.h>
#include <stddef.h>

typedef unsigned short xwchar;                  /* wchar_t, whether or not it is a native type */
#ifdef __cplusplus
extern "C" {
#endif

#include "imports.h"

/* the FILE of msvcrt.dll: 32 bytes, _iob an array of them */
struct xp_iobuf { char *ptr; int cnt; char *base; int flag; int file; int charbuf; int bufsiz; char *tmpfname; };
__declspec(dllimport) extern struct xp_iobuf _iob[];

#define IMP __declspec(dllimport)
IMP int __cdecl vfprintf(void *, const char *, va_list);
IMP int __cdecl vfwprintf(void *, const xwchar *, va_list);
IMP int __cdecl _vsnprintf(char *, size_t, const char *, va_list);
IMP int __cdecl _vsnwprintf(xwchar *, size_t, const xwchar *, va_list);
IMP int __cdecl fscanf(void *, const char *, ...);
IMP int __cdecl fwscanf(void *, const xwchar *, ...);
IMP int __cdecl sscanf(const char *, const char *, ...);
IMP int __cdecl swscanf(const xwchar *, const xwchar *, ...);
IMP void * __cdecl malloc(size_t);
IMP void * __cdecl realloc(void *, size_t);
IMP void __cdecl free(void *);
IMP void __cdecl abort(void);
IMP void * __cdecl fopen(const char *, const char *);
IMP void * __cdecl _wfopen(const xwchar *, const xwchar *);
IMP void * __cdecl freopen(const char *, const char *, void *);
IMP int __cdecl fflush(void *);
IMP int __cdecl _fileno(void *);
IMP __int64 __cdecl _lseeki64(int, __int64, int);
IMP char * __cdecl getenv(const char *);
IMP char * __cdecl strerror(int);
IMP char * __cdecl _itoa(int, char *, int);
IMP char * __cdecl _ltoa(long, char *, int);
IMP char * __cdecl _ultoa(unsigned long, char *, int);
IMP char * __cdecl _i64toa(__int64, char *, int);
IMP char * __cdecl _ui64toa(unsigned __int64, char *, int);
IMP void __cdecl _splitpath(const char *, char *, char *, char *, char *);
IMP void __cdecl _makepath(char *, const char *, const char *, const char *, const char *);

/* time, 32 bits wide in msvcrt.dll of a 32-bit system and 64 bits wide in that of a 64-bit one (xp_time_t) */
#ifdef _WIN64
typedef __int64 xp_time_t;
#else
typedef long xp_time_t;
#endif
struct xp_tm { int sec, min, hour, mday, mon, year, wday, yday, isdst; };
struct xp_timeb { xp_time_t time; unsigned short millitm; short timezone; short dstflag; };
IMP xp_time_t __cdecl time(xp_time_t *);
IMP struct xp_tm * __cdecl localtime(const xp_time_t *);
IMP struct xp_tm * __cdecl gmtime(const xp_time_t *);
IMP xp_time_t __cdecl mktime(struct xp_tm *);
IMP char * __cdecl ctime(const xp_time_t *);
IMP char * __cdecl asctime(const struct xp_tm *);
IMP void __cdecl _ftime(struct xp_timeb *);

/* struct _stat and struct _stati64 of msvcrt.dll */
struct xp_stat { unsigned dev; unsigned short ino, mode; short nlink, uid, gid; unsigned rdev; long size; xp_time_t atime, mtime, ctime; };
struct xp_stati64 { unsigned dev; unsigned short ino, mode; short nlink, uid, gid; unsigned rdev; __int64 size; xp_time_t atime, mtime, ctime; };
IMP int __cdecl _stat(const char *, struct xp_stat *);
IMP int __cdecl _wstat(const xwchar *, struct xp_stat *);
IMP int __cdecl _fstat(int, struct xp_stat *);
IMP int __cdecl _stati64(const char *, struct xp_stati64 *);
IMP int __cdecl _wstati64(const xwchar *, struct xp_stati64 *);
IMP int __cdecl _fstati64(int, struct xp_stati64 *);

IMP double __cdecl floor(double);
IMP double __cdecl ceil(double);
IMP double __cdecl log(double);
IMP double __cdecl pow(double, double);
IMP double __cdecl _copysign(double, double);

#define XP_EINVAL 22
#define XP_ERANGE 34
#define XP_ENOENT 2

#ifdef __cplusplus
}
#endif
#endif
