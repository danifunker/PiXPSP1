/* The entry point of a console program with main. */
#include "start.h"

int __cdecl main(int, char **, char **);

void __cdecl mainCRTStartup(void)
{
    int argc = 0, newmode = 0, result;
    char **argv = NULL, **envp = NULL;

    __set_app_type(XP_CONSOLE_APP);
    __getmainargs(&argc, &argv, &envp, 0, &newmode);
    result = xp_start_init();
    if (result != 0) {
        _exit(result);
    }

    exit(main(argc, argv, envp));
}
