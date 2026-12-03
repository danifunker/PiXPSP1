/*
 * arm!32 (ARM32.md): what Box86's CPU (third_party/box86) asks of a C library and of Linux, given by
 * ntdll.dll of the port and by ported/base/arm32/cpu/libc.c. arm32.dll may import ntdll.dll alone: it is
 * loaded into a process whose other DLLs are x86.
 */
#ifndef PIXP_LIBC_H
#define PIXP_LIBC_H
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

typedef long ssize_t;
typedef long off_t;
typedef long long off64_t;
typedef int pid_t;
typedef unsigned int uid_t, gid_t, mode_t;
typedef long time_t;
#ifndef NULL
#define NULL ((void*)0)
#endif

/* stdio: the log alone */
typedef struct pixp_file FILE;
extern FILE *stdout, *stderr;
int printf(const char *f, ...);
int fprintf(FILE *h, const char *f, ...);
int vfprintf(FILE *h, const char *f, va_list a);
int sprintf(char *b, const char *f, ...);
int snprintf(char *b, size_t n, const char *f, ...);
int vsnprintf(char *b, size_t n, const char *f, va_list a);
int fflush(FILE *h);
int puts(const char *s);

/* stdlib */
void *malloc(size_t n);
void *calloc(size_t n, size_t m);
void *realloc(void *p, size_t n);
void free(void *p);
void abort(void) __attribute__((noreturn));
void exit(int c) __attribute__((noreturn));
int abs(int v);
long strtol(const char *s, char **e, int b);
unsigned long strtoul(const char *s, char **e, int b);
int atoi(const char *s);
char *getenv(const char *n);
void qsort(void *b, size_t n, size_t s, int (__cdecl *c)(const void *, const void *));
int posix_memalign(void **p, size_t a, size_t n);

/* string */
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
char *strcpy(char *d, const char *s);
char *strncpy(char *d, const char *s, size_t n);
char *strcat(char *d, const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strstr(const char *a, const char *b);
char *strdup(const char *s);
int strcasecmp(const char *a, const char *b);

/* errno */
extern int pixp_errno;
#define errno pixp_errno
#define EINTR 4
#define EAGAIN 11
#define ENOMEM 12
#define EFAULT 14
#define EBUSY 16
#define EINVAL 22
#define ENOSYS 38
#define EDEADLK 35

/* assert */
#define assert(e) ((void)0)

/* pthread: critical sections of ntdll */
typedef struct { void *cs[6]; int init; } pthread_mutex_t;
typedef struct { int kind; } pthread_mutexattr_t;
typedef uintptr_t pthread_t;
typedef unsigned pthread_key_t;
typedef int pthread_once_t;
#define PTHREAD_MUTEX_INITIALIZER {{0}, 0}
#define PTHREAD_ONCE_INIT 0
#define PTHREAD_MUTEX_RECURSIVE 1
#define PTHREAD_MUTEX_ERRORCHECK 2
int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a);
int pthread_mutex_destroy(pthread_mutex_t *m);
int pthread_mutex_lock(pthread_mutex_t *m);
int pthread_mutex_trylock(pthread_mutex_t *m);
int pthread_mutex_unlock(pthread_mutex_t *m);
int pthread_mutexattr_init(pthread_mutexattr_t *a);
int pthread_mutexattr_settype(pthread_mutexattr_t *a, int k);
int pthread_mutexattr_destroy(pthread_mutexattr_t *a);
pthread_t pthread_self(void);
int sched_yield(void);

/* unistd, mman */
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define MAP_PRIVATE 2
#define MAP_FIXED 0x10
#define MAP_ANONYMOUS 0x20
#define MAP_32BIT 0x40
#define MAP_NORESERVE 0x4000
#define MAP_FAILED ((void*)-1)
void *mmap(void *a, size_t n, int prot, int flags, int fd, off_t o);
int munmap(void *a, size_t n);
int mprotect(void *a, size_t n, int prot);
int usleep(unsigned us);
int getpid(void);
void __clear_cache(void *b, void *e);

/* signal: numbers alone, for the places that raise one (cpu/trap.c turns them into exceptions) */
#define SIGILL 4
#define SIGTRAP 5
#define SIGBUS 7
#define SIGFPE 8
#define SIGSEGV 11
typedef struct { int si_signo, si_errno, si_code; void *si_addr; } siginfo_t;
typedef struct { unsigned long sig[2]; } sigset_t;

/* setjmp is not used by the port's run loop */
typedef int jmp_buf[32];
typedef jmp_buf sigjmp_buf;

/* fenv */
#define FE_TONEAREST 0
#define FE_UPWARD 0x400000
#define FE_DOWNWARD 0x800000
#define FE_TOWARDZERO 0xc00000
#define FE_INVALID 1
#define FE_DIVBYZERO 2
#define FE_OVERFLOW 4
#define FE_UNDERFLOW 8
#define FE_INEXACT 16
#define FE_ALL_EXCEPT 31
int fegetround(void);
int fesetround(int r);
int feclearexcept(int e);
int fetestexcept(int e);

/* math */
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
#define M_PI 3.14159265358979323846
#define M_LN2 0.693147180559945309417
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
#define isgreater(a,b) __builtin_isgreater(a,b)
#define isless(a,b) __builtin_isless(a,b)
#define isunordered(a,b) __builtin_isunordered(a,b)
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)
double sqrt(double), fabs(double), floor(double), ceil(double), trunc(double), rint(double), nearbyint(double), round(double);
double sin(double), cos(double), tan(double), atan(double), atan2(double, double), exp(double), exp2(double), log(double), log2(double), log10(double);
double pow(double, double), fmod(double, double), ldexp(double, int), frexp(double, int *), scalbn(double, int), log1p(double), expm1(double), remainder(double, double), copysign(double, double), modf(double, double *);
float sqrtf(float), fabsf(float), floorf(float), ceilf(float), truncf(float), rintf(float), nearbyintf(float), roundf(float), fmodf(float, float);
long lrint(double), lrintf(float);
long long llrint(double), llrintf(float);
long double fabsl(long double), sqrtl(long double), rintl(long double), truncl(long double), floorl(long double), ceill(long double), ldexpl(long double, int);

/* more of stdlib, stdio, time and the rest that single places ask for */
typedef struct { int quot, rem; } div_t;
typedef struct { long quot, rem; } ldiv_t;
typedef struct { long long quot, rem; } lldiv_t;
static inline div_t div(int a, int b) { div_t r = { a / b, a % b }; return r; }
static inline ldiv_t ldiv(long a, long b) { ldiv_t r = { a / b, a % b }; return r; }
static inline lldiv_t lldiv(long long a, long long b) { lldiv_t r = { a / b, a % b }; return r; }
static inline long long llabs(long long v) { return v < 0 ? -v : v; }
#define alloca(n) __builtin_alloca(n)
#define HUGE_VAL __builtin_huge_val()
#define isnanf(x) __builtin_isnan(x)
#define isinff(x) __builtin_isinf(x)
#define islessequal(a,b) __builtin_islessequal(a,b)
#define isgreaterequal(a,b) __builtin_isgreaterequal(a,b)
void sincos(double x, double *s, double *c);
typedef void (*__sighandler_t)(int);
typedef __sighandler_t sighandler_t;
typedef uint16_t __uint16_t;
typedef uint32_t __uint32_t;
typedef uint64_t __uint64_t;
int raise(int sig);
struct timespec { time_t tv_sec; long tv_nsec; };
struct timeval { time_t tv_sec; long tv_usec; };
#define CLOCK_MONOTONIC 1
#define CLOCK_MONOTONIC_COARSE 6
int clock_gettime(int c, struct timespec *t);
#define SYS_gettid 224
long syscall(long n, ...);
typedef struct { const char *dli_fname; void *dli_fbase; const char *dli_sname; void *dli_saddr; } Dl_info;
int dladdr(const void *a, Dl_info *i);
FILE *fopen(const char *n, const char *m);
FILE *popen(const char *c, const char *m);
int fclose(FILE *h);
int pclose(FILE *h);
size_t fread(void *b, size_t s, size_t n, FILE *h);
size_t fwrite(const void *b, size_t s, size_t n, FILE *h);
ssize_t getline(char **l, size_t *n, FILE *h);
int sscanf(const char *s, const char *f, ...);
int fscanf(FILE *h, const char *f, ...);
int feof(FILE *h);
char *strerror(int e);

char *fgets(char *b, int n, FILE *h);

/* setjmp: cpu/arm/setjmp.S, the registers a call keeps */
struct __jmp_buf_tag { uint32_t r[28]; };
int pixp_setjmp(struct __jmp_buf_tag *b) __attribute__((returns_twice));
void pixp_longjmp(struct __jmp_buf_tag *b, int v) __attribute__((noreturn));
#define sigsetjmp(b, s) pixp_setjmp((struct __jmp_buf_tag *)(b))
#define setjmp(b) pixp_setjmp((struct __jmp_buf_tag *)(b))
#define longjmp(b, v) pixp_longjmp((struct __jmp_buf_tag *)(b), v)
#define siglongjmp(b, v) pixp_longjmp((struct __jmp_buf_tag *)(b), v)

/* thread keys are not used: the emulator of a thread hangs on its TEB (cpu/thread.c) */
int pthread_key_create(pthread_key_t *k, void (*d)(void *));
void *pthread_getspecific(pthread_key_t k);
int pthread_setspecific(pthread_key_t k, const void *v);
int pthread_once(pthread_once_t *o, void (*f)(void));
#endif
