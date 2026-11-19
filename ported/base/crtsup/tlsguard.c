/*++

Module Name:

    tlsguard.c

Abstract:

    The compiler of today, before it reads a thread variable another source
    defines, tests __tls_guard and calls __dyn_tls_on_demand_init to run the
    dynamic initializers of the image's thread variables in a thread that
    began before the image was loaded. Its run-time has both; the run-time
    of XP's day has neither, and the compiler of that day refused a thread
    variable that needed code to initialize it (error C2482), so no source
    of the tree has one: there is nothing to run. The guard reads as done.

--*/

__declspec(thread) char __tls_guard = 1;

void
__cdecl
__dyn_tls_on_demand_init (
    void
    )
{
    __tls_guard = 1;
}
