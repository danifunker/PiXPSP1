/*++

Module Name:

    mpgcompat.c

Abstract:

    Two functions FFmpeg's objects call (they are compiled against the headers of the compiler's universal
    run-time, build/make-ffmpeglib.sh) that XP's msvcrt.dll, which mpgcodec.ax links, does not export:

      - lrintf (C99): libavcodec/faandct.c, faanidct.c and libavutil/tx (where the compiler does not
        make it an instruction): a float rounded to the nearest long by the current rounding mode,
        as C99 has it (to even, by default): by the addition and subtraction of 1.5 x 2^52 in double,
        which leaves the float rounded to a whole number, exactly, for every float within a long's range;
      - __acrt_iob_func: what the universal run-time's stdin, stdout and stderr call (libavutil/log.c's
        default callback, which the decoders replace, mpglavc.c): msvcrt's own FILEs, its _iob array
        (32 bytes each on a 32-bit machine).

    Compiled with FFmpeg's sources by build/make-ffmpeglib.sh (into mpglavc.lib).

--*/

#include <stdio.h>
#include <math.h>

#pragma function(lrintf)               // (a function here, wherever the compiler may make it an instruction)

long __cdecl
lrintf(
    float x
    )
{
    volatile double r = (double)x + 6755399441055744.0;

    return (long)(r - 6755399441055744.0);
}

//
// msvcrt.dll's FILE: _ptr, _cnt, _base, _flag, _file, _charbuf, _bufsiz, _tmpfname
//

typedef struct {
    char *Ptr;
    int Cnt;
    char *Base;
    int Flag;
    int File;
    int CharBuf;
    int BufSiz;
    char *TmpFName;
} MSVCRT_FILE;

#undef _iob                       // (a macro of the headers of Wine, which clang compiles this against)
__declspec(dllimport) extern MSVCRT_FILE _iob[];

FILE * __cdecl
__acrt_iob_func(
    unsigned Index
    )
{
    return (FILE *)&_iob[Index];
}
