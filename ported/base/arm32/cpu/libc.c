/*
 * arm!32: the C library and the pieces of Linux that Box86's processor asks for (compat/pixp_libc.h), on
 * ntdll.dll and on what arm32.dll gives (A32_HOST). What is not here and is declared there comes from
 * ntdll.dll itself: memcpy, strlen, sprintf, qsort, sin, sqrt and the like are among its exports.
 */
#include "pixp_libc.h"
#include "arm32cpu.h"

const A32_HOST *a32_host;
int pixp_errno;
struct pixp_file { int n; };
static struct pixp_file f_out, f_err;
FILE *stdout = &f_out, *stderr = &f_err, *ftrace = &f_err;

int _vsnprintf(char *b, size_t n, const char *f, va_list a);       /* ntdll.dll */
int _stricmp(const char *a, const char *b);

/* ---- the heap: a block has its size in front, for realloc ---- */
void *malloc(size_t n)
{
    size_t *p = a32_host->Alloc(n + 8);
    if(!p) return NULL;
    p[0] = n;
    return p + 2;
}
void *calloc(size_t n, size_t m) { return malloc(n * m); }          /* Alloc gives zeroes */
void free(void *p) { if(p) a32_host->Free((size_t *)p - 2); }
void *realloc(void *p, size_t n)
{
    void *q;
    size_t o;
    if(!p) return malloc(n);
    o = ((size_t *)p)[-2];
    if(n <= o) return p;
    q = malloc(n);
    if(q) { memcpy(q, p, o); free(p); }
    return q;
}
void *__libc_malloc(size_t n) { return malloc(n); }
void *__libc_calloc(size_t n, size_t m) { return calloc(n, m); }
void *__libc_realloc(void *p, size_t n) { return realloc(p, n); }
void __libc_free(void *p) { free(p); }
int posix_memalign(void **p, size_t a, size_t n) { (void)a; *p = malloc(n); return *p ? 0 : ENOMEM; }
char *strdup(const char *s) { size_t n = strlen(s) + 1; char *d = malloc(n); if(d) memcpy(d, s, n); return d; }
int strcasecmp(const char *a, const char *b) { return _stricmp(a, b); }
char *getenv(const char *n) { (void)n; return NULL; }

/* ---- the log ---- */
int vsnprintf(char *b, size_t n, const char *f, va_list a)
{
    int r;
    if(!n) return 0;
    r = _vsnprintf(b, n - 1, f, a);
    if(r < 0 || (size_t)r >= n) r = (int)n - 1;
    b[r] = 0;
    return r;
}
int snprintf(char *b, size_t n, const char *f, ...)
{
    va_list a; int r;
    va_start(a, f); r = vsnprintf(b, n, f, a); va_end(a);
    return r;
}
int vfprintf(FILE *h, const char *f, va_list a)
{
    char b[1024];
    int r = vsnprintf(b, sizeof(b), f, a);
    (void)h;
    if(a32_host && a32_host->Log) a32_host->Log(b);
    return r;
}
int fprintf(FILE *h, const char *f, ...)
{
    va_list a; int r;
    va_start(a, f); r = vfprintf(h, f, a); va_end(a);
    return r;
}
int printf(const char *f, ...)
{
    va_list a; int r;
    va_start(a, f); r = vfprintf(stdout, f, a); va_end(a);
    return r;
}
int puts(const char *s) { if(a32_host && a32_host->Log) { a32_host->Log(s); a32_host->Log("\n"); } return 0; }
int fflush(FILE *h) { (void)h; return 0; }
void abort(void) { if(a32_host && a32_host->Log) a32_host->Log("arm32: abort() in the x86 processor\n"); __builtin_trap(); }
void exit(int c) { (void)c; abort(); }

/* files: none (Box86 reads /proc for the name of the processor and for its maps) */
FILE *fopen(const char *n, const char *m) { (void)n; (void)m; return NULL; }
FILE *popen(const char *c, const char *m) { (void)c; (void)m; return NULL; }
int fclose(FILE *h) { (void)h; return 0; }
int pclose(FILE *h) { (void)h; return 0; }
size_t fread(void *b, size_t s, size_t n, FILE *h) { (void)b; (void)s; (void)n; (void)h; return 0; }
size_t fwrite(const void *b, size_t s, size_t n, FILE *h) { (void)b; (void)s; (void)h; return n; }
ssize_t getline(char **l, size_t *n, FILE *h) { (void)l; (void)n; (void)h; return -1; }
int fscanf(FILE *h, const char *f, ...) { (void)h; (void)f; return 0; }
int feof(FILE *h) { (void)h; return 1; }
char *fgets(char *b, int n, FILE *h) { (void)b; (void)n; (void)h; return NULL; }
int dladdr(const void *a, Dl_info *i) { (void)a; (void)i; return 0; }

/* ---- locks: critical sections of ntdll (the first six words), made on first use ---- */
static volatile int lock_init_spin;
static void lock_make(pthread_mutex_t *m)
{
    while(__sync_lock_test_and_set(&lock_init_spin, 1)) a32_host->Yield();
    if(!m->init) { a32_host->InitLock(m->cs); m->init = 1; }
    __sync_lock_release(&lock_init_spin);
}
int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a) { (void)a; m->init = 0; lock_make(m); return 0; }
int pthread_mutex_destroy(pthread_mutex_t *m) { (void)m; return 0; }
int pthread_mutex_lock(pthread_mutex_t *m) { if(!m->init) lock_make(m); a32_host->EnterLock(m->cs); return 0; }
int pthread_mutex_trylock(pthread_mutex_t *m) { if(!m->init) lock_make(m); return a32_host->TryLock(m->cs) ? 0 : EBUSY; }
int pthread_mutex_unlock(pthread_mutex_t *m) { a32_host->LeaveLock(m->cs); return 0; }
int pthread_mutexattr_init(pthread_mutexattr_t *a) { a->kind = 0; return 0; }
int pthread_mutexattr_settype(pthread_mutexattr_t *a, int k) { a->kind = k; return 0; }
int pthread_mutexattr_destroy(pthread_mutexattr_t *a) { (void)a; return 0; }
pthread_t pthread_self(void) { return a32_host->ThreadId(); }
int sched_yield(void) { a32_host->Yield(); return 0; }
int usleep(unsigned us) { (void)us; a32_host->Yield(); return 0; }
int getpid(void) { return 0; }
long syscall(long n, ...) { (void)n; return (long)a32_host->ThreadId(); }     /* SYS_gettid alone */
int GetTID(void) { return (int)a32_host->ThreadId(); }
/* the owner of a critical section: its fourth word (RTL_CRITICAL_SECTION.OwningThread) */
int pixp_lock_is_mine(pthread_mutex_t *m) { return m->init && (uintptr_t)m->cs[3] == a32_host->ThreadId(); }
int checkUnlockMutex(void *m)
{
    pthread_mutex_t *p = m;
    if(!pixp_lock_is_mine(p)) return 0;
    while(pixp_lock_is_mine(p)) a32_host->LeaveLock(p->cs);
    return 1;
}

/* ---- time, memory, the instruction cache ---- */
int clock_gettime(int c, struct timespec *t)
{
    unsigned long long n = a32_host->Ticks();
    (void)c;
    t->tv_sec = (time_t)(n / 10000000u);
    t->tv_nsec = (long)(n % 10000000u) * 100;
    return 0;
}
void *mmap(void *a, size_t n, int prot, int flags, int fd, off_t o)
{
    void *p;
    (void)a; (void)flags; (void)fd; (void)o;
    p = (prot & PROT_EXEC) ? a32_host->AllocCode(n) : a32_host->Alloc(n);
    return p ? p : MAP_FAILED;
}
int munmap(void *a, size_t n) { (void)a; (void)n; return 0; }               /* the processor lives as long as the process */
int mprotect(void *a, size_t n, int prot) { (void)a; (void)n; (void)prot; return 0; }
void __clear_cache(void *b, void *e) { a32_host->FlushCode(b, (unsigned)((char *)e - (char *)b)); }
int raise(int sig) { (void)sig; abort(); }

/* ---- what the compiler calls for 64-bit integers and doubles (Microsoft's names; ntdll.dll has the
 *      divisions, not these) ---- */
typedef union { double d; unsigned long long u; } dbits;
long long __dtoi64(double v)
{
    dbits b; int e; unsigned long long m; long long r;
    b.d = v;
    e = (int)((b.u >> 52) & 0x7ff) - 1023;
    if(e < 0) return 0;
    if(e >= 63) return (long long)0x8000000000000000ull;
    m = (b.u & 0xfffffffffffffull) | 0x10000000000000ull;
    r = (e >= 52) ? (long long)(m << (e - 52)) : (long long)(m >> (52 - e));
    return (b.u >> 63) ? -r : r;
}
unsigned long long __dtou64(double v)
{
    dbits b; int e; unsigned long long m;
    b.d = v;
    if(b.u >> 63) return 0;
    e = (int)((b.u >> 52) & 0x7ff) - 1023;
    if(e < 0) return 0;
    if(e >= 64) return ~0ull;
    m = (b.u & 0xfffffffffffffull) | 0x10000000000000ull;
    return (e >= 52) ? (m << (e - 52)) : (m >> (52 - e));
}
double __u64tod(unsigned long long v)
{
    dbits b; int n = 0; unsigned long long m = v, rest;
    if(!v) return 0.0;
    while(!(m >> 63)) { m <<= 1; n++; }
    rest = m & 0x7ff;                       /* the 11 bits that do not fit: round to nearest, ties to even */
    m >>= 11;
    if(rest > 0x400 || (rest == 0x400 && (m & 1))) m++;
    b.u = ((unsigned long long)(1023 + 63 - n) << 52) + (m - 0x10000000000000ull);
    return b.d;
}
double __i64tod(long long v) { return v < 0 ? -__u64tod(0ull - (unsigned long long)v) : __u64tod((unsigned long long)v); }
long long __stoi64(float v) { return __dtoi64((double)v); }
unsigned long long __stou64(float v) { return __dtou64((double)v); }
float __i64tos(long long v) { return (float)__i64tod(v); }
float __u64tos(unsigned long long v) { return (float)__u64tod(v); }
char *strerror(int e) { (void)e; return "error"; }
