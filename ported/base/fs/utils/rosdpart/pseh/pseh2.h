/* PiXP: stands in for ReactOS's <pseh/pseh2.h>: with Microsoft C its names are the compiler's own
   exception handling. */
#ifndef _SEH2_TRY
#define _SEH2_TRY      __try
#define _SEH2_FINALLY  __finally
#define _SEH2_EXCEPT(...) __except(__VA_ARGS__)
#define _SEH2_END
#define _SEH2_GetExceptionCode() GetExceptionCode()
#define _SEH2_GetExceptionInformation() GetExceptionInformation()
#define _SEH2_LEAVE    __leave
#define _SEH2_YIELD(x) x
#endif
