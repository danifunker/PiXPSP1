/*
 * The startup code of a program or DLL built with the SDK: what runs between the entry point the
 * system calls and main, WinMain or DllMain. It is the port's own, so that the SDK can be made
 * from its sources alone (sdk/README.md); the C run-time itself is msvcrt.dll of the system.
 *
 * Each entry point is an object of its own in xpcrt.lib (main.c, wmain.c, winmain.c, wwinmain.c,
 * dll.c), and the linker takes the one the program names (-entry); init.c is what they share.
 * No header of the C run-time is included: msvcrt.dll is declared as it is.
 */
#ifndef XP_START_H
#define XP_START_H

#include <stddef.h>

typedef unsigned short xp_wchar;

typedef void (__cdecl *XP_PVFV)(void);
typedef int (__cdecl *XP_PIFV)(void);

/* init.c */
extern int xp_start_is_dll;
int __cdecl xp_start_init(void);
void __cdecl xp_start_run_exit(void);

/* msvcrt.dll */
__declspec(dllimport) int __cdecl __getmainargs(int *, char ***, char ***, int, int *);
__declspec(dllimport) int __cdecl __wgetmainargs(int *, xp_wchar ***, xp_wchar ***, int, int *);
__declspec(dllimport) void __cdecl __set_app_type(int);
__declspec(dllimport) __declspec(noreturn) void __cdecl exit(int);
__declspec(dllimport) __declspec(noreturn) void __cdecl _exit(int);

#define XP_CONSOLE_APP 1
#define XP_GUI_APP 2

/* kernel32.dll: what a windowed program is started with */
struct xp_startupinfo {
    unsigned long cb;
    void *reserved, *desktop, *title;
    unsigned long x, y, xsize, ysize, xchars, ychars, fill, flags;
    unsigned short show, reserved2;
    void *reserved3, *input, *output, *error;
};

__declspec(dllimport) char * __stdcall GetCommandLineA(void);
__declspec(dllimport) xp_wchar * __stdcall GetCommandLineW(void);
__declspec(dllimport) void __stdcall GetStartupInfoA(struct xp_startupinfo *);
__declspec(dllimport) void __stdcall GetStartupInfoW(struct xp_startupinfo *);
__declspec(dllimport) void * __stdcall GetModuleHandleA(const char *);

#define XP_STARTF_USESHOWWINDOW 1
#define XP_SW_SHOWDEFAULT 10

#endif
