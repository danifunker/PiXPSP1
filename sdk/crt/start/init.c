/*
 * What the entry points share: the initializers of the image (the tables the compiler and the
 * run-time library fill, sections .CRT$XI* and .CRT$XC*), and the functions to run at exit.
 */
#include "start.h"

/*
 * The tables: the linker sorts the parts of section .CRT by the name after the $, so these four
 * are the ends of what lies between them. XI: initializers of C, which return an error code;
 * XC: those of C++ (the constructors of static objects).
 */
#pragma section(".CRT$XIA", long, read)
#pragma section(".CRT$XIZ", long, read)
#pragma section(".CRT$XCA", long, read)
#pragma section(".CRT$XCZ", long, read)
__declspec(allocate(".CRT$XIA")) XP_PIFV __xi_a[] = { NULL };
__declspec(allocate(".CRT$XIZ")) XP_PIFV __xi_z[] = { NULL };
__declspec(allocate(".CRT$XCA")) XP_PVFV __xc_a[] = { NULL };
__declspec(allocate(".CRT$XCZ")) XP_PVFV __xc_z[] = { NULL };
#pragma comment(linker, "/merge:.CRT=.rdata")

/* (the compiler names it in every object that uses floating point) */
int _fltused = 0x9875;

int xp_start_is_dll;

int __cdecl xp_start_init(void)
{
    XP_PIFV *ci;
    XP_PVFV *cpp;
    int result;

    for (ci = __xi_a; ci < __xi_z; ci++) {
        if (*ci != NULL) {
            result = (**ci)();
            if (result != 0) {
                return result;
            }
        }
    }

    for (cpp = __xc_a; cpp < __xc_z; cpp++) {
        if (*cpp != NULL) {
            (**cpp)();
        }
    }

    return 0;
}

/*
 * Functions to run at exit (atexit, _onexit; the destructors of static objects come this way).
 * Those of a program are msvcrt.dll's to keep: exit runs them. Those of a DLL are kept here and
 * run when the DLL is unloaded, the last one first.
 */
__declspec(dllimport) void * __cdecl xpi__onexit(void *);          /* (_onexit of msvcrt.dll: ../msvcrt.def) */
__declspec(dllimport) void * __cdecl malloc(size_t);
__declspec(dllimport) void __cdecl free(void *);

static XP_PVFV *xp_exit_list;
static size_t xp_exit_count, xp_exit_room;

void * __cdecl _onexit(void *function)
{
    XP_PVFV *list;
    size_t i;

    if (!xp_start_is_dll) {
        return xpi__onexit(function);
    }

    if (xp_exit_count == xp_exit_room) {
        list = (XP_PVFV *)malloc((xp_exit_room + 32) * sizeof(XP_PVFV));
        if (list == NULL) {
            return NULL;
        }

        for (i = 0; i < xp_exit_count; i++) {
            list[i] = xp_exit_list[i];
        }

        if (xp_exit_list != NULL) {
            free(xp_exit_list);
        }

        xp_exit_list = list;
        xp_exit_room += 32;
    }

    xp_exit_list[xp_exit_count++] = (XP_PVFV)function;
    return function;
}

int __cdecl atexit(XP_PVFV function)
{
    return _onexit((void *)function) != NULL ? 0 : -1;
}

void __cdecl xp_start_run_exit(void)
{
    while (xp_exit_count != 0) {
        (*xp_exit_list[--xp_exit_count])();
    }

    if (xp_exit_list != NULL) {
        free(xp_exit_list);
        xp_exit_list = NULL;
        xp_exit_room = 0;
    }
}
