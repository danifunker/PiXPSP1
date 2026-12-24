/*
 * A test of a DLL built with the SDK (xpdll.dll, beside the program): loads it, calls its export,
 * unloads it, and checks that its static object was constructed and destroyed.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    HMODULE dll = LoadLibraryA("xpdll.dll");
    int (__cdecl *value)(void);
    char mark[8] = "";
    int failed = 0;

    if (dll == NULL) {
        printf("FAIL LoadLibrary: error %lu\n", GetLastError());
        return 1;
    }

    value = (int (__cdecl *)(void))GetProcAddress(dll, "xpdll_value");
    if (value == NULL || value() != 42) {
        printf("FAIL the static object of the DLL was not constructed\n");
        failed++;
    } else {
        printf("ok   static constructor of a DLL\n");
    }

    FreeLibrary(dll);
    GetEnvironmentVariableA("XPDLL_UNLOADED", mark, sizeof(mark));
    if (strcmp(mark, "yes") != 0) {
        printf("FAIL the static object of the DLL was not destroyed\n");
        failed++;
    } else {
        printf("ok   static destructor of a DLL\n");
    }

    printf("%d failed\n", failed);
    return failed != 0;
}
