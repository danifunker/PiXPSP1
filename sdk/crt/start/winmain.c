/* The entry point of a windowed program with WinMain. */
#include "start.h"

int __stdcall WinMain(void *, void *, char *, int);

void __cdecl WinMainCRTStartup(void)
{
    int argc = 0, newmode = 0, result;
    char **argv = NULL, **envp = NULL;
    struct xp_startupinfo info;
    char *line;

    __set_app_type(XP_GUI_APP);
    __getmainargs(&argc, &argv, &envp, 0, &newmode);
    result = xp_start_init();
    if (result != 0) {
        _exit(result);
    }

    /* (the command line after the name of the program, which may be in quotes) */
    line = GetCommandLineA();
    if (*line == '"') {
        for (line++; *line != 0 && *line != '"'; line++) ;
        if (*line == '"') {
            line++;
        }
    } else {
        for (; (unsigned char)*line > ' '; line++) ;
    }

    for (; *line != 0 && (unsigned char)*line <= ' '; line++) ;
    info.flags = 0;
    GetStartupInfoA(&info);
    exit(WinMain(GetModuleHandleA(NULL), NULL, line,
                 (info.flags & XP_STARTF_USESHOWWINDOW) ? info.show : XP_SW_SHOWDEFAULT));
}
