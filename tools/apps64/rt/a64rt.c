/* a64rt.c: what Microsoft C for ARM64 (14.44) expects of its run-time that msvcrt.dll of XP has not; the kit
   links it to every image (a64rt.lib, env.sh). Each one only where a program needs it: a library member. */
#include <stdlib.h>

/* the end of a noexcept function an exception leaves (vcruntime140) */
void __cdecl __std_terminate(void) { abort(); }
