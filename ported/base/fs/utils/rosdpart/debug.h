/* PiXP: stands in for ReactOS's <debug.h> (debugger output of its own build): nothing is printed, unless
   the program is built with DPDEBUG=1 (build/make-diskpart.sh), when the messages go to the error output. */
#ifndef DPRINT1
#ifdef PIXPDP_DEBUG
#include <stdio.h>
#define DPRINT1(...) (fprintf(stderr, "(%s:%d) ", __FILE__, __LINE__), fprintf(stderr, __VA_ARGS__))
#else
#define DPRINT1(...) ((void)0)
#endif
#define DPRINT(...)  ((void)0)
#endif
#ifndef UNIMPLEMENTED
#define UNIMPLEMENTED ((void)0)
#endif
