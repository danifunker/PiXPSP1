/*
 * PiXP: fenv.h of C99 for ARM64, which the C headers of the tree have not: the rounding modes and the
 * exception flags by their bits in FPCR and FPSR (as mingw-w64 has them), and the functions Box64 brings
 * itself (wine/common/crt.c).
 */
#ifndef _PIXP_FENV_H
#define _PIXP_FENV_H

#define FE_INVALID      0x01
#define FE_DIVBYZERO    0x02
#define FE_OVERFLOW     0x04
#define FE_UNDERFLOW    0x08
#define FE_INEXACT      0x10
#define FE_ALL_EXCEPT   (FE_INVALID | FE_DIVBYZERO | FE_OVERFLOW | FE_UNDERFLOW | FE_INEXACT)

#define FE_TONEAREST    0x00000000
#define FE_UPWARD       0x00400000
#define FE_DOWNWARD     0x00800000
#define FE_TOWARDZERO   0x00c00000

typedef struct { unsigned long long __fpcr, __fpsr; } fenv_t;
typedef unsigned long long fexcept_t;

int fegetround(void);
int fesetround(int);
int feclearexcept(int);
int feraiseexcept(int);
int fetestexcept(int);
int fegetenv(fenv_t *);
int fesetenv(const fenv_t *);

#endif
