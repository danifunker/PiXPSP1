/* cpltest FILE.cpl: the applet's answers to CPL_INIT, CPL_GETCOUNT, CPL_INQUIRE and CPL_NEWINQUIRE,
   as the shell asks them, and the strings LoadString finds for the IDs. */
#include <windows.h>
#include <cpl.h>
#include <stdio.h>

int __cdecl wmain(int argc, wchar_t **argv)
{
    HMODULE h;
    APPLET_PROC proc;
    LONG n, i;

    if (argc < 2) { printf("usage: cpltest FILE.cpl\n"); return 2; }
    h = LoadLibraryW(argv[1]);
    if (h == NULL) { printf("LoadLibrary: error %lu\n", GetLastError()); return 1; }
    proc = (APPLET_PROC)GetProcAddress(h, "CPlApplet");
    if (proc == NULL) { printf("no CPlApplet: error %lu\n", GetLastError()); return 1; }
    printf("module %p, CPlApplet %p\n", h, proc);
    printf("CPL_INIT: %ld\n", proc(NULL, CPL_INIT, 0, 0));
    n = proc(NULL, CPL_GETCOUNT, 0, 0);
    printf("CPL_GETCOUNT: %ld\n", n);
    for (i = 0; i < n; i++) {
        CPLINFO c;
        union { NEWCPLINFOA a; NEWCPLINFOW w; } nc;
        WCHAR name[64], info[192];
        int ln, li;
        DWORD e1, e2;

        memset(&c, 0, sizeof(c));
        proc(NULL, CPL_INQUIRE, i, (LPARAM)&c);
        printf("%ld: CPL_INQUIRE: icon %d, name %d, info %d, data %ld\n", i, c.idIcon, c.idName, c.idInfo, (long)c.lData);
        memset(&nc, 0, sizeof(nc));
        proc(NULL, CPL_NEWINQUIRE, i, (LPARAM)&nc);
        printf("%ld: CPL_NEWINQUIRE: size %lu (A %u, W %u)\n", i, nc.w.dwSize, (unsigned)sizeof(NEWCPLINFOA), (unsigned)sizeof(NEWCPLINFOW));
        name[0] = info[0] = 0;
        SetLastError(0); ln = LoadStringW(h, c.idName, name, 64); e1 = GetLastError();
        SetLastError(0); li = LoadStringW(h, c.idInfo, info, 192); e2 = GetLastError();
        printf("%ld: LoadString name: %d \"%ls\" (error %lu); info: %d \"%ls\" (error %lu)\n", i, ln, name, e1, li, info, e2);
        printf("%ld: icon: %p\n", i, LoadImageW(h, MAKEINTRESOURCEW(c.idIcon), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
    }
    proc(NULL, CPL_EXIT, 0, 0);
    return 0;
}
