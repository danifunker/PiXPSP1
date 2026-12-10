//
// tlbtest: does the type library of each file named on the command line load
// and register? LoadTypeLibEx without registration, the attributes of the
// library, then RegisterTypeLib: each result to standard output and to
// C:\tlbtest.txt. Default: browseui.dll and shdocvw.dll of the system.
//

#define COBJMACROS
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <stdio.h>
#include <string.h>

static FILE *Out;

static void Say(const char *Text)
{
    printf("%s\n", Text);
    if (Out != NULL) {
        fprintf(Out, "%s\r\n", Text);
        fflush(Out);
    }
}

static void Try(const WCHAR *Path)
{
    char Line[700];
    ITypeLib *Library = NULL;
    TLIBATTR *Attributes = NULL;
    HRESULT Result;

    Result = LoadTypeLibEx(Path, REGKIND_NONE, &Library);
    sprintf(Line, "%ls: LoadTypeLibEx %08lx", Path, Result);
    Say(Line);
    if (FAILED(Result)) {
        return;
    }

    Result = ITypeLib_GetLibAttr(Library, &Attributes);
    if (SUCCEEDED(Result)) {
        sprintf(Line, "  version %u.%u, lcid %lx, syskind %d, flags %x, %u types", Attributes->wMajorVerNum, Attributes->wMinorVerNum,
                Attributes->lcid, (int)Attributes->syskind, Attributes->wLibFlags, ITypeLib_GetTypeInfoCount(Library));
        Say(Line);
        ITypeLib_ReleaseTLibAttr(Library, Attributes);
    } else {
        sprintf(Line, "  GetLibAttr %08lx", Result);
        Say(Line);
    }

    Result = RegisterTypeLib(Library, (WCHAR *)Path, NULL);
    sprintf(Line, "  RegisterTypeLib %08lx", Result);
    Say(Line);
    ITypeLib_Release(Library);
}

int __cdecl main(int argc, char **argv)
{
    WCHAR Path[MAX_PATH];
    char Line[200];
    HRESULT Result;
    int Index;

    Out = fopen("C:\\tlbtest.txt", "w");
    Result = OleInitialize(NULL);
    sprintf(Line, "OleInitialize %08lx", Result);
    Say(Line);
    if (argc > 1) {
        for (Index = 1; Index < argc; Index += 1) {
            MultiByteToWideChar(CP_ACP, 0, argv[Index], -1, Path, MAX_PATH);
            Try(Path);
        }
    } else {
        GetSystemDirectoryW(Path, MAX_PATH);
        wcscat(Path, L"\\browseui.dll");
        Try(Path);
        GetSystemDirectoryW(Path, MAX_PATH);
        wcscat(Path, L"\\shdocvw.dll");
        Try(Path);
        GetSystemDirectoryW(Path, MAX_PATH);
        wcscat(Path, L"\\stdole2.tlb");
        Try(Path);
    }

    if (Out != NULL) {
        fclose(Out);
    }

    return 0;
}
