/* The entry point of a console program with wmain. */
#include "start.h"

int __cdecl wmain(int, xp_wchar **, xp_wchar **);

void __cdecl wmainCRTStartup(void)
{
    int argc = 0, newmode = 0, result;
    xp_wchar **argv = NULL, **envp = NULL;

    __set_app_type(XP_CONSOLE_APP);
    __wgetmainargs(&argc, &argv, &envp, 0, &newmode);
    result = xp_start_init();
    if (result != 0) {
        _exit(result);
    }

    exit(wmain(argc, argv, envp));
}
