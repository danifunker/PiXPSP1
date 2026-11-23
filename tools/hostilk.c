/*
 * hostilk.c: the interlocked routines an image of the port imports from kernel32, for its copy that runs
 * as a host tool on the ARM Wine of the build image (build/make-xplib.sh, HOSTIMG: mofcomp.exe of WMI with
 * mofd.dll and wbemcomn.dll). XP's headers declare InterlockedIncrement and the rest for _ARM_ as functions
 * of kernel32, which the port's kernel32.dll exports; Wine's ARM kernel32 has none of them (on Windows on
 * ARM they are compiler intrinsics), and the loader stops at the first call. Linked ahead of the libraries,
 * these import pointers stand in for kernel32's, so the host copy calls the intrinsics of the compiler
 * instead. The image of the system is linked without this object.
 * Built with no header at all (make-xplib's compiler has no include path): the intrinsics declared here.
 */
long _InterlockedIncrement(long volatile *);
long _InterlockedDecrement(long volatile *);
long _InterlockedExchange(long volatile *, long);
long _InterlockedExchangeAdd(long volatile *, long);
long _InterlockedCompareExchange(long volatile *, long, long);
#pragma intrinsic(_InterlockedIncrement, _InterlockedDecrement, _InterlockedExchange, _InterlockedExchangeAdd, _InterlockedCompareExchange)

static long pxInterlockedIncrement(long volatile *p) { return _InterlockedIncrement(p); }
static long pxInterlockedDecrement(long volatile *p) { return _InterlockedDecrement(p); }
static long pxInterlockedExchange(long volatile *p, long v) { return _InterlockedExchange(p, v); }
static long pxInterlockedExchangeAdd(long volatile *p, long v) { return _InterlockedExchangeAdd(p, v); }
static long pxInterlockedCompareExchange(long volatile *p, long x, long c) { return _InterlockedCompareExchange(p, x, c); }
static void *pxInterlockedCompareExchangePointer(void *volatile *p, void *x, void *c) { return (void *)_InterlockedCompareExchange((long volatile *)p, (long)x, (long)c); }
static void *pxInterlockedExchangePointer(void *volatile *p, void *v) { return (void *)_InterlockedExchange((long volatile *)p, (long)v); }

long (*__imp_InterlockedIncrement)(long volatile *) = pxInterlockedIncrement;
long (*__imp_InterlockedDecrement)(long volatile *) = pxInterlockedDecrement;
long (*__imp_InterlockedExchange)(long volatile *, long) = pxInterlockedExchange;
long (*__imp_InterlockedExchangeAdd)(long volatile *, long) = pxInterlockedExchangeAdd;
long (*__imp_InterlockedCompareExchange)(long volatile *, long, long) = pxInterlockedCompareExchange;
void *(*__imp_InterlockedCompareExchangePointer)(void *volatile *, void *, void *) = pxInterlockedCompareExchangePointer;
void *(*__imp_InterlockedExchangePointer)(void *volatile *, void *) = pxInterlockedExchangePointer;
