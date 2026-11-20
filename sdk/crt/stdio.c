/*
 * Standard input and output as the headers of the Universal CRT ask for it: the three standard
 * streams by number, and formatted output and input through the __stdio_common_v* functions
 * (stdio.inl), over the FILE and the printf and scanf of msvcrt.dll.
 */
#include "xpcrt.h"

void * __cdecl __acrt_iob_func(unsigned index)
{
    return &_iob[index];
}

#define CH char
#define N(name) name##_a
#define VFPRINTF vfprintf
#define VSNPRINTF _vsnprintf
#define FSCANF fscanf
#define SSCANF sscanf
#define P_VFPRINTF __stdio_common_vfprintf
#define P_VFPRINTF_S __stdio_common_vfprintf_s
#define P_VFPRINTF_P __stdio_common_vfprintf_p
#define P_VSPRINTF __stdio_common_vsprintf
#define P_VSPRINTF_S __stdio_common_vsprintf_s
#define P_VSNPRINTF_S __stdio_common_vsnprintf_s
#define P_VSPRINTF_P __stdio_common_vsprintf_p
#define P_VFSCANF __stdio_common_vfscanf
#define P_VSSCANF __stdio_common_vsscanf
#include "stdio.inl"
#undef CH
#undef N
#undef VFPRINTF
#undef VSNPRINTF
#undef FSCANF
#undef SSCANF
#undef P_VFPRINTF
#undef P_VFPRINTF_S
#undef P_VFPRINTF_P
#undef P_VSPRINTF
#undef P_VSPRINTF_S
#undef P_VSNPRINTF_S
#undef P_VSPRINTF_P
#undef P_VFSCANF
#undef P_VSSCANF

#define CH xwchar
#define N(name) name##_w
#define VFPRINTF vfwprintf
#define VSNPRINTF _vsnwprintf
#define FSCANF fwscanf
#define SSCANF swscanf
#define P_VFPRINTF __stdio_common_vfwprintf
#define P_VFPRINTF_S __stdio_common_vfwprintf_s
#define P_VFPRINTF_P __stdio_common_vfwprintf_p
#define P_VSPRINTF __stdio_common_vswprintf
#define P_VSPRINTF_S __stdio_common_vswprintf_s
#define P_VSNPRINTF_S __stdio_common_vsnwprintf_s
#define P_VSPRINTF_P __stdio_common_vswprintf_p
#define P_VFSCANF __stdio_common_vfwscanf
#define P_VSSCANF __stdio_common_vswscanf
#include "stdio.inl"

/* fopen_s and its kin: the secure names over the plain functions */
int __cdecl fopen_s(void **file, const char *name, const char *mode)
{
    if (file == NULL || name == NULL || mode == NULL) return XP_EINVAL;
    *file = fopen(name, mode);
    return *file != NULL ? 0 : *_errno();
}

int __cdecl _wfopen_s(void **file, const xwchar *name, const xwchar *mode)
{
    if (file == NULL || name == NULL || mode == NULL) return XP_EINVAL;
    *file = _wfopen(name, mode);
    return *file != NULL ? 0 : *_errno();
}

int __cdecl freopen_s(void **file, const char *name, const char *mode, void *stream)
{
    if (file == NULL || mode == NULL || stream == NULL) return XP_EINVAL;
    *file = freopen(name, mode, stream);
    return *file != NULL ? 0 : *_errno();
}

/* positions of 64 bits: the stream written out, then the position of its file */
int __cdecl _fseeki64(void *stream, __int64 offset, int origin)
{
    struct xp_iobuf *f = (struct xp_iobuf *)stream;

    /* (from the position the program sees: what is read ahead and not taken is before that of the file) */
    if (origin == 1 && (f->flag & 1) && f->cnt > 0) offset -= f->cnt;
    if (fflush(stream) != 0) return -1;

    /* (and the buffer forgotten, as fseek does: nothing read ahead, no end of file, a stream for
       update free to read or write next) */
    f->cnt = 0;
    f->ptr = f->base;
    f->flag &= ~0x10;                                /* _IOEOF */
    if (f->flag & 0x80) f->flag &= ~3;              /* _IORW: neither _IOREAD nor _IOWRT */
    return _lseeki64(_fileno(stream), offset, origin) == -1 ? -1 : 0;
}

__int64 __cdecl _ftelli64(void *stream)
{
    struct xp_iobuf *f = (struct xp_iobuf *)stream;
    __int64 at = _lseeki64(_fileno(stream), 0, 1);

    if (at == -1) return -1;

    /* (what is read ahead and not taken yet is before the position; what waits to be written, after) */
    if (f->flag & 1) return at - (f->cnt > 0 ? f->cnt : 0);          /* _IOREAD */
    if ((f->flag & 2) && f->base != NULL) return at + (f->ptr - f->base);   /* _IOWRT */
    return at;
}
