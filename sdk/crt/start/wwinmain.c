/* The entry point of a windowed program with wWinMain. */
#include "start.h"

int __stdcall wWinMain(void *, void *, xp_wchar *, int);

void __cdecl wWinMainCRTStartup(void)
{
    int argc = 0, newmode = 0, result;
    xp_wchar **argv = NULL, **envp = NULL;
    struct xp_startupinfo info;
    xp_wchar *line;

    __set_app_type(XP_GUI_APP);
    __wgetmainargs(&argc, &argv, &envp, 0, &newmode);
    result = xp_start_init();
    if (result != 0) {
        _exit(result);
    }

    line = GetCommandLineW();
    if (*line == '"') {
        for (line++; *line != 0 && *line != '"'; line++) ;
        if (*line == '"') {
            line++;
        }
    } else {
        for (; *line > ' '; line++) ;
    }

    for (; *line != 0 && *line <= ' '; line++) ;
    info.flags = 0;
    GetStartupInfoW(&info);
    exit(wWinMain(GetModuleHandleA(NULL), NULL, line,
                  (info.flags & XP_STARTF_USESHOWWINDOW) ? info.show : XP_SW_SHOWDEFAULT));
}
