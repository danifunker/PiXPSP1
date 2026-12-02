/*
 * pixpcat.exe: the catalogs of the port on an installed system. The port's own.
 *
 *   pixpcat add FILE.cat ...     adds each catalog to the system's catalog database (CryptCATAdminAddCatalog,
 *                                what setup does with nt5.cat and an update with its own), under its own name
 *   pixpcat verify FILE ...      says of each file whether a catalog of the system holds its hash and whether
 *                                the driver policy of wintrust takes that catalog (what setupapi asks when it
 *                                installs a device)
 *   pixpcat list                 the catalogs of the database
 *
 * An update of the port that brings files a card did not have (a driver in a zip) brings a catalog of them,
 * signed with the port's key as the card's catalogs are, and adds it with this: the files then verify, and a
 * device that uses them installs without the Found New Hardware wizard (GAPS.md).
 */
#include <windows.h>
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <mscat.h>
#include <stdio.h>
#include <string.h>

static GUID DriverVerify = DRIVER_ACTION_VERIFY;

static int Add(HCATADMIN Admin, const char *Name)
{
    WCHAR Full[MAX_PATH], Path[MAX_PATH], *Base;
    HCATINFO Info;

    MultiByteToWideChar(CP_ACP, 0, Name, -1, Path, MAX_PATH);
    if (!GetFullPathNameW(Path, MAX_PATH, Full, &Base) || Base == NULL) {
        printf("%s: no such path (error %lu)\n", Name, GetLastError());
        return 1;
    }
    Info = CryptCATAdminAddCatalog(Admin, Full, Base, 0);
    if (Info == NULL) {
        printf("%s: not added, error 0x%08lx\n", Name, GetLastError());
        return 1;
    }
    CryptCATAdminReleaseCatalogContext(Admin, Info, 0);
    printf("%s: added\n", Name);
    return 0;
}

static int Verify(HCATADMIN Admin, const char *Name)
{
    HANDLE File;
    BYTE Hash[64];
    DWORD HashSize = sizeof(Hash), i;
    HCATINFO Info = NULL;
    CATALOG_INFO Cat;
    WCHAR Path[MAX_PATH], Tag[2 * sizeof(Hash) + 1];
    WINTRUST_DATA Data;
    WINTRUST_CATALOG_INFO Member;
    DRIVER_VER_INFO Version;
    LONG Result = TRUST_E_NOSIGNATURE;
    int Found = 0;

    File = CreateFileA(Name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (File == INVALID_HANDLE_VALUE) {
        printf("%s: cannot be opened (error %lu)\n", Name, GetLastError());
        return 1;
    }
    if (!CryptCATAdminCalcHashFromFileHandle(File, &HashSize, Hash, 0)) {
        printf("%s: no hash, error 0x%08lx\n", Name, GetLastError());
        CloseHandle(File);
        return 1;
    }
    for (i = 0; i < HashSize; i++) {
        wsprintfW(Tag + 2 * i, L"%02X", Hash[i]);
    }
    MultiByteToWideChar(CP_ACP, 0, Name, -1, Path, MAX_PATH);

    while ((Info = CryptCATAdminEnumCatalogFromHash(Admin, Hash, HashSize, 0, &Info)) != NULL) {
        Found++;
        ZeroMemory(&Cat, sizeof(Cat));
        Cat.cbStruct = sizeof(Cat);
        if (!CryptCATCatalogInfoFromContext(Info, &Cat, 0)) {
            continue;
        }
        ZeroMemory(&Member, sizeof(Member));
        Member.cbStruct = sizeof(Member);
        Member.pcwszCatalogFilePath = Cat.wszCatalogFile;
        Member.pcwszMemberTag = Tag;
        Member.pcwszMemberFilePath = Path;
        Member.hMemberFile = File;
        Member.pbCalculatedFileHash = Hash;
        Member.cbCalculatedFileHash = HashSize;
        ZeroMemory(&Version, sizeof(Version));
        Version.cbStruct = sizeof(Version);
        ZeroMemory(&Data, sizeof(Data));
        Data.cbStruct = sizeof(Data);
        Data.dwUIChoice = WTD_UI_NONE;
        Data.fdwRevocationChecks = WTD_REVOKE_NONE;
        Data.dwUnionChoice = WTD_CHOICE_CATALOG;
        Data.pCatalog = &Member;
        Data.dwStateAction = WTD_STATEACTION_AUTO_CACHE;
        Data.pPolicyCallbackData = &Version;
        Result = WinVerifyTrust(NULL, &DriverVerify, &Data);
        if (Version.pcSignerCertContext != NULL) {
            CertFreeCertificateContext(Version.pcSignerCertContext);
        }
        printf("%s: in %ls, driver policy 0x%08lx%s\n", Name, Cat.wszCatalogFile, Result,
               Result == 0 ? " (trusted)" : "");
        if (Result == 0) {
            CryptCATAdminReleaseCatalogContext(Admin, Info, 0);
            break;
        }
    }
    if (!Found) {
        printf("%s: in no catalog (error 0x%08lx)\n", Name, GetLastError());
    }
    CloseHandle(File);
    return Result == 0 ? 0 : 1;
}

static void List(void)
{
    char Dir[MAX_PATH], Mask[MAX_PATH];
    WIN32_FIND_DATAA Find;
    HANDLE Handle;
    int Count = 0;

    GetSystemDirectoryA(Dir, MAX_PATH);
    lstrcatA(Dir, "\\CatRoot\\{F750E6C3-38EE-11D1-85E5-00C04FC295EE}");
    wsprintfA(Mask, "%s\\*.cat", Dir);
    Handle = FindFirstFileA(Mask, &Find);
    if (Handle != INVALID_HANDLE_VALUE) {
        do {
            printf("%10lu  %s\n", Find.nFileSizeLow, Find.cFileName);
            Count++;
        } while (FindNextFileA(Handle, &Find));
        FindClose(Handle);
    }
    printf("%d catalogs in %s\n", Count, Dir);
}

int __cdecl main(int argc, char **argv)
{
    HCATADMIN Admin;
    int i, Bad = 0;

    if (argc >= 2 && lstrcmpiA(argv[1], "list") == 0) {
        List();
        return 0;
    }
    if (argc < 3 || (lstrcmpiA(argv[1], "add") != 0 && lstrcmpiA(argv[1], "verify") != 0)) {
        printf("usage: pixpcat add FILE.cat ... | pixpcat verify FILE ... | pixpcat list\n");
        return 2;
    }
    if (!CryptCATAdminAcquireContext(&Admin, &DriverVerify, 0)) {
        printf("the catalog database cannot be reached: error 0x%08lx\n", GetLastError());
        return 1;
    }
    for (i = 2; i < argc; i++) {
        Bad += lstrcmpiA(argv[1], "add") == 0 ? Add(Admin, argv[i]) : Verify(Admin, argv[i]);
    }
    CryptCATAdminReleaseContext(Admin, 0);
    return Bad ? 1 : 0;
}
