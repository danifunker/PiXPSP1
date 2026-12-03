/*++

Module Name:

    a32asms.c

Abstract:

    a32asms DIRECTORY: the side by side assemblies of DIRECTORY and the directories below it
    (each a manifest, its catalog and its files, as the asms tree of an XP CD has them) are handed
    to the side by side installer, sxs.dll, which puts them into WinSxS. For arm!32 of the port:
    the x86 assemblies of the XP CD.

--*/

#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <windows.h>
#include <sxsapi.h>
#include <stdio.h>

int
__cdecl
wmain (
    int argc,
    wchar_t **argv
    )
{
    WCHAR Root[MAX_PATH];
    HMODULE Sxs;
    PSXS_BEGIN_ASSEMBLY_INSTALL BeginInstall;
    PSXS_END_ASSEMBLY_INSTALL EndInstall;
    PSXS_INSTALL_W Install;
    SXS_INSTALLW InstallData;
    SXS_INSTALL_REFERENCEW Reference;
    PVOID Context = NULL;
    BOOL Success;
    DWORD Error;
    HKEY SetupKey;
    BOOL HaveKey;
    DWORD SetupWas, Size, One = 1;

    if (argc != 2 || GetFullPathNameW(argv[1], MAX_PATH, Root, NULL) == 0) {
        printf("usage: a32asms DIRECTORY\n");
        return 2;
    }

    Sxs = LoadLibraryW(SXS_DLL_NAME_W);
    if (Sxs == NULL) {
        printf("sxs.dll: error %lu\n", GetLastError());
        return 1;
    }

    BeginInstall = (PSXS_BEGIN_ASSEMBLY_INSTALL)GetProcAddress(Sxs, SXS_BEGIN_ASSEMBLY_INSTALL);
    EndInstall = (PSXS_END_ASSEMBLY_INSTALL)GetProcAddress(Sxs, SXS_END_ASSEMBLY_INSTALL);
    Install = (PSXS_INSTALL_W)GetProcAddress(Sxs, SXS_INSTALL_W);
    if (BeginInstall == NULL || EndInstall == NULL || Install == NULL) {
        printf("sxs.dll lacks the routines that install assemblies\n");
        return 1;
    }

    if (!BeginInstall(SXS_BEGIN_ASSEMBLY_INSTALL_FLAG_NOT_TRANSACTIONAL |
                          SXS_BEGIN_ASSEMBLY_INSTALL_FLAG_NO_VERIFY |
                          SXS_BEGIN_ASSEMBLY_INSTALL_FLAG_REPLACE_EXISTING,
                      NULL, NULL, NULL, NULL, &Context)) {
        printf("SxsBeginAssemblyInstall: error %lu\n", GetLastError());
        return 1;
    }

    RtlZeroMemory(&Reference, sizeof(Reference));
    Reference.cbSize = sizeof(Reference);
    Reference.guidScheme = SXS_INSTALL_REFERENCE_SCHEME_OSINSTALL;

    RtlZeroMemory(&InstallData, sizeof(InstallData));
    InstallData.cbSize = sizeof(InstallData);
    InstallData.dwFlags = SXS_INSTALL_FLAG_FROM_DIRECTORY |
                          SXS_INSTALL_FLAG_FROM_DIRECTORY_RECURSIVE |
                          SXS_INSTALL_FLAG_REFERENCE_VALID |
                          SXS_INSTALL_FLAG_REFRESH_PROMPT_VALID |
                          SXS_INSTALL_FLAG_INSTALL_COOKIE_VALID |
                          SXS_INSTALL_FLAG_INSTALLED_BY_OSSETUP |
                          SXS_INSTALL_FLAG_CODEBASE_URL_VALID;
    InstallData.lpReference = &Reference;
    InstallData.lpRefreshPrompt = L"Windows XP";
    InstallData.pvInstallCookie = Context;
    InstallData.lpCodebaseURL = Root;
    InstallData.lpManifestPath = Root;

    //
    // The installer checks each manifest against its catalog and the catalog's signer, except in
    // the setup of the system, where what comes off the installation source is taken as it is
    // (dllredir.cpp). These are the assemblies of that source, installed after the fact: for the
    // time of the call the system says it is being set up, as it did when the port's own
    // assemblies were installed (pixpsetup.c).
    //

    SetupWas = 0;
    Size = sizeof(SetupWas);
    HaveKey = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"System\\Setup", 0, KEY_READ | KEY_WRITE, &SetupKey) == ERROR_SUCCESS;
    if (HaveKey) {
        RegQueryValueExW(SetupKey, L"SystemSetupInProgress", NULL, NULL, (LPBYTE)&SetupWas, &Size);
        RegSetValueExW(SetupKey, L"SystemSetupInProgress", 0, REG_DWORD, (LPBYTE)&One, sizeof(One));
    }

    Success = Install(&InstallData);
    Error = GetLastError();

    if (HaveKey) {
        RegSetValueExW(SetupKey, L"SystemSetupInProgress", 0, REG_DWORD, (LPBYTE)&SetupWas, sizeof(SetupWas));
        RegCloseKey(SetupKey);
    }
    if (!Success) {
        printf("SxsInstallW of %ls: error %lu (0x%lx)\n", Root, Error, Error);
    }

    if (!EndInstall(Context,
                    Success ? SXS_END_ASSEMBLY_INSTALL_FLAG_COMMIT : SXS_END_ASSEMBLY_INSTALL_FLAG_ABORT,
                    NULL)) {
        printf("SxsEndAssemblyInstall: error %lu\n", GetLastError());
        Success = FALSE;
    }

    if (Success) {
        printf("the assemblies of %ls are installed\n", Root);
    }

    return Success ? 0 : 1;
}
