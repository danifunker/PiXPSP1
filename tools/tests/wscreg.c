/*
 * wscreg.c: "wscreg FILE.wsc" calls scrobj.dll's DllInstall for a script component, as regsvr32 does, and
 * says what came back; what the script engine and scrobj.dll report goes to the console with it
 * (wscreg FILE.wsc > out.txt 2>&1). A test tool of the port; MIT licence.
 */
#include <windows.h>
#include <stdio.h>

int wmain(int argc, wchar_t **argv)
{
    HMODULE mod;
    HRESULT (WINAPI *install)(BOOL, const WCHAR *);
    HRESULT hr;

    if (argc < 2) { printf("usage: wscreg FILE.wsc\n"); return 2; }
    CoInitialize(NULL);
    mod = LoadLibraryW(L"scrobj.dll");
    if (!mod) { printf("scrobj.dll does not load: %lu\n", GetLastError()); return 3; }
    install = (void *)GetProcAddress(mod, "DllInstall");
    if (!install) { printf("no DllInstall\n"); return 3; }
    hr = install(TRUE, argv[1]);
    printf("DllInstall(%ls) = %08lx\n", argv[1], (unsigned long)hr);
    fflush(stdout);
    return FAILED(hr) ? 1 : 0;
}
