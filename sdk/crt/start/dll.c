/*
 * The entry point of a DLL: its initializers run when it is loaded into a process, before DllMain,
 * and its functions for exit when it is unloaded, after DllMain.
 */
#include "start.h"

int __stdcall DllMain(void *, unsigned long, void *);

#define XP_DLL_PROCESS_DETACH 0
#define XP_DLL_PROCESS_ATTACH 1

int __stdcall _DllMainCRTStartup(void *module, unsigned long reason, void *reserved)
{
    int result;

    if (reason == XP_DLL_PROCESS_ATTACH) {
        xp_start_is_dll = 1;
        if (xp_start_init() != 0) {
            return 0;
        }
    }

    result = DllMain(module, reason, reserved);
    if (reason == XP_DLL_PROCESS_DETACH || (reason == XP_DLL_PROCESS_ATTACH && !result)) {
        xp_start_run_exit();
    }

    return result;
}
