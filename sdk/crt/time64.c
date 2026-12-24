/*
 * Time of 64 bits (time_t of the headers of today) over the 32 bits of msvcrt.dll, good until
 * 2038; and file status with those times (struct _stat64i32, struct _stat64).
 */
#include "xpcrt.h"

static int xp_time32(const __int64 *t, xp_time_t *out)
{
    if (t == NULL || *t < 0 || *t > 0x7fffffff) {
        *_errno() = XP_EINVAL;
        return 0;
    }

    *out = (xp_time_t)*t;
    return 1;
}

__int64 __cdecl _time64(__int64 *t)
{
    __int64 now = (__int64)(unsigned __int64)(unsigned long)time(NULL);

    if (t != NULL) *t = now;
    return now;
}

struct xp_tm * __cdecl _localtime64(const __int64 *t)
{
    xp_time_t t32;

    return xp_time32(t, &t32) ? localtime(&t32) : NULL;
}

struct xp_tm * __cdecl _gmtime64(const __int64 *t)
{
    xp_time_t t32;

    return xp_time32(t, &t32) ? gmtime(&t32) : NULL;
}

int __cdecl _localtime64_s(struct xp_tm *tm, const __int64 *t)
{
    struct xp_tm *r;

    if (tm == NULL) return XP_EINVAL;
    r = _localtime64(t);
    if (r == NULL) return XP_EINVAL;
    *tm = *r;
    return 0;
}

int __cdecl _gmtime64_s(struct xp_tm *tm, const __int64 *t)
{
    struct xp_tm *r;

    if (tm == NULL) return XP_EINVAL;
    r = _gmtime64(t);
    if (r == NULL) return XP_EINVAL;
    *tm = *r;
    return 0;
}

__int64 __cdecl _mktime64(struct xp_tm *tm)
{
    xp_time_t r = mktime(tm);

    return r == -1 ? -1 : (__int64)(unsigned long)r;
}

char * __cdecl _ctime64(const __int64 *t)
{
    xp_time_t t32;

    return xp_time32(t, &t32) ? ctime(&t32) : NULL;
}

static int xp_copy_text(char *buffer, size_t size, const char *text)
{
    size_t i;

    if (buffer == NULL || size == 0) return XP_EINVAL;
    if (text == NULL) { buffer[0] = 0; return XP_EINVAL; }
    for (i = 0; text[i]; i++) {
        if (i + 1 >= size) { buffer[0] = 0; return XP_ERANGE; }
        buffer[i] = text[i];
    }

    buffer[i] = 0;
    return 0;
}

int __cdecl _ctime64_s(char *buffer, size_t size, const __int64 *t)
{
    return xp_copy_text(buffer, size, _ctime64(t));
}

int __cdecl asctime_s(char *buffer, size_t size, const struct xp_tm *tm)
{
    return xp_copy_text(buffer, size, tm != NULL ? asctime(tm) : NULL);
}

double __cdecl _difftime64(__int64 a, __int64 b)
{
    return (double)(a - b);
}

struct xp_timeb64 { __int64 time; unsigned short millitm; short timezone; short dstflag; };

void __cdecl _ftime64(struct xp_timeb64 *tb)
{
    struct xp_timeb t;

    _ftime(&t);
    tb->time = (unsigned long)t.time;
    tb->millitm = t.millitm;
    tb->timezone = t.timezone;
    tb->dstflag = t.dstflag;
}

int __cdecl _ftime64_s(struct xp_timeb64 *tb)
{
    if (tb == NULL) return XP_EINVAL;
    _ftime64(tb);
    return 0;
}

/* (the names for a program built with _USE_32BIT_TIME_T) */
long __cdecl _time32(long *t) { long now = (long)time(NULL); if (t != NULL) *t = now; return now; }
struct xp_tm * __cdecl _localtime32(const long *t) { xp_time_t v = *t; return localtime(&v); }
struct xp_tm * __cdecl _gmtime32(const long *t) { xp_time_t v = *t; return gmtime(&v); }
long __cdecl _mktime32(struct xp_tm *tm) { return (long)mktime(tm); }
char * __cdecl _ctime32(const long *t) { xp_time_t v = *t; return ctime(&v); }
double __cdecl _difftime32(long a, long b) { return (double)a - (double)b; }

/* file status: struct _stat64i32 (stat, _stat, fstat of the headers) and struct _stat64 */
struct xp_stat64i32 { unsigned dev; unsigned short ino, mode; short nlink, uid, gid; unsigned rdev; long size; __int64 atime, mtime, ctime; };
struct xp_stat64 { unsigned dev; unsigned short ino, mode; short nlink, uid, gid; unsigned rdev; __int64 size; __int64 atime, mtime, ctime; };

static void xp_stat_out(const struct xp_stati64 *s, struct xp_stat64i32 *o32, struct xp_stat64 *o64)
{
    if (o32 != NULL) {
        o32->dev = s->dev; o32->ino = s->ino; o32->mode = s->mode; o32->nlink = s->nlink;
        o32->uid = s->uid; o32->gid = s->gid; o32->rdev = s->rdev; o32->size = (long)s->size;
        o32->atime = s->atime; o32->mtime = s->mtime; o32->ctime = s->ctime;
    }

    if (o64 != NULL) {
        o64->dev = s->dev; o64->ino = s->ino; o64->mode = s->mode; o64->nlink = s->nlink;
        o64->uid = s->uid; o64->gid = s->gid; o64->rdev = s->rdev; o64->size = s->size;
        o64->atime = s->atime; o64->mtime = s->mtime; o64->ctime = s->ctime;
    }
}

int __cdecl _stat64i32(const char *path, struct xp_stat64i32 *out)
{
    struct xp_stati64 s;

    if (_stati64(path, &s) != 0) return -1;
    xp_stat_out(&s, out, NULL);
    return 0;
}

int __cdecl _wstat64i32(const xwchar *path, struct xp_stat64i32 *out)
{
    struct xp_stati64 s;

    if (_wstati64(path, &s) != 0) return -1;
    xp_stat_out(&s, out, NULL);
    return 0;
}

int __cdecl _fstat64i32(int file, struct xp_stat64i32 *out)
{
    struct xp_stati64 s;

    if (_fstati64(file, &s) != 0) return -1;
    xp_stat_out(&s, out, NULL);
    return 0;
}

int __cdecl _stat64(const char *path, struct xp_stat64 *out)
{
    struct xp_stati64 s;

    if (_stati64(path, &s) != 0) return -1;
    xp_stat_out(&s, NULL, out);
    return 0;
}

int __cdecl _wstat64(const xwchar *path, struct xp_stat64 *out)
{
    struct xp_stati64 s;

    if (_wstati64(path, &s) != 0) return -1;
    xp_stat_out(&s, NULL, out);
    return 0;
}

int __cdecl _fstat64(int file, struct xp_stat64 *out)
{
    struct xp_stati64 s;

    if (_fstati64(file, &s) != 0) return -1;
    xp_stat_out(&s, NULL, out);
    return 0;
}
