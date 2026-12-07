/*
 * winecompat.h: what the sources of Wine need of Microsoft C for ARM that its own headers leave to
 * GCC, included ahead of every source of a module of Wine (build/make-winelib.sh, -FI).
 *
 * The variable arguments of a function: Wine's vadefs.h has them for GCC and for i386 alone; these are
 * those of Microsoft C for ARM (its own vadefs.h): arguments in slots of 4 bytes, one of 8 bytes at an
 * address that is a multiple of 8, the first of them found by the compiler's __va_start.
 */

#ifndef _WINECOMPAT_H_
#define _WINECOMPAT_H_

#if defined(_MSC_VER) && defined(_M_ARM) && !defined(RC_INVOKED)

void __cdecl __va_start(char **, ...);

#define _WC_SLOTSIZEOF(t)   ((sizeof(t) + 3) & ~3)
#define _WC_APALIGN(t, ap)  (((char *)0 - (ap)) & (__alignof(t) - 1))

#define _crt_va_start(ap, v) ((void)(__va_start(&ap, &(v), _WC_SLOTSIZEOF(v), __alignof(v), &(v))))
#define _crt_va_arg(ap, t)   (*(t *)((ap += _WC_SLOTSIZEOF(t) + _WC_APALIGN(t, ap)) - _WC_SLOTSIZEOF(t)))
#define _crt_va_end(ap)      ((void)(ap = (char *)0))
#define _crt_va_copy(d, s)   ((void)((d) = (s)))

#if defined(_MSC_VER) && defined(_M_ARM64) && !defined(RC_INVOKED)

/* (the same for ARM64: slots of eight bytes, and an argument larger than sixteen bytes is passed
   by reference) */

void __cdecl __va_start(char **, ...);

#define _WC_SLOTSIZEOF(t)   ((sizeof(t) + 7) & ~7)
#define _WC_APALIGN(t, ap)  (((char *)0 - (ap)) & (__alignof(t) - 1))

#define _crt_va_start(ap, v) ((void)(__va_start(&ap, &(v), _WC_SLOTSIZEOF(v), __alignof(v), &(v))))
#define _crt_va_arg(ap, t)   ((sizeof(t) > (2 * sizeof(__int64))) \
                                  ? **(t **)((ap += sizeof(__int64)) - sizeof(__int64)) \
                                  : *(t *)((ap += _WC_SLOTSIZEOF(t) + _WC_APALIGN(t, ap)) - _WC_SLOTSIZEOF(t)))
#define _crt_va_end(ap)      ((void)(ap = (char *)0))
#define _crt_va_copy(d, s)   ((void)((d) = (s)))

#endif

#endif

#if defined(_MSC_VER) && defined(_M_ARM64) && !defined(RC_INVOKED)

/* (the same for ARM64: slots of eight bytes, and an argument larger than sixteen bytes is passed
   by reference) */

void __cdecl __va_start(char **, ...);

#define _WC_SLOTSIZEOF(t)   ((sizeof(t) + 7) & ~7)
#define _WC_APALIGN(t, ap)  (((char *)0 - (ap)) & (__alignof(t) - 1))

#define _crt_va_start(ap, v) ((void)(__va_start(&ap, &(v), _WC_SLOTSIZEOF(v), __alignof(v), &(v))))
#define _crt_va_arg(ap, t)   ((sizeof(t) > (2 * sizeof(__int64))) \
                                  ? **(t **)((ap += sizeof(__int64)) - sizeof(__int64)) \
                                  : *(t *)((ap += _WC_SLOTSIZEOF(t) + _WC_APALIGN(t, ap)) - _WC_SLOTSIZEOF(t)))
#define _crt_va_end(ap)      ((void)(ap = (char *)0))
#define _crt_va_copy(d, s)   ((void)((d) = (s)))

#endif

#endif
