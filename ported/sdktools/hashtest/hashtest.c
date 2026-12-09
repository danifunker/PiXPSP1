//
// hashtest: are the hashes of the cryptographic provider right? Hashes "abc"
// and each file named on the command line with SHA-1 and MD5 through
// CryptoAPI and writes the digests to standard output and to C:\hashtest.txt.
// The digests of "abc" are compared with the known ones: "ok" or "WRONG".
//

#include <windows.h>
#include <wincrypt.h>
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

static int Digest(HCRYPTPROV Prov, ALG_ID Alg, const BYTE *Data, DWORD Length, const char *FileName, char *Hex)
{
    HCRYPTHASH Hash;
    BYTE Value[64];
    BYTE Buffer[4096];
    DWORD Size = sizeof(Value);
    DWORD Index;
    FILE *File;
    size_t Got;

    Hex[0] = 0;
    if (!CryptCreateHash(Prov, Alg, 0, 0, &Hash)) {
        sprintf(Hex, "CryptCreateHash: error %lu", GetLastError());
        return 0;
    }

    if (FileName != NULL) {
        File = fopen(FileName, "rb");
        if (File == NULL) {
            sprintf(Hex, "cannot open");
            CryptDestroyHash(Hash);
            return 0;
        }

        while ((Got = fread(Buffer, 1, sizeof(Buffer), File)) != 0) {
            CryptHashData(Hash, Buffer, (DWORD)Got, 0);
        }

        fclose(File);
    } else if (!CryptHashData(Hash, Data, Length, 0)) {
        sprintf(Hex, "CryptHashData: error %lu", GetLastError());
        CryptDestroyHash(Hash);
        return 0;
    }

    if (!CryptGetHashParam(Hash, HP_HASHVAL, Value, &Size, 0)) {
        sprintf(Hex, "CryptGetHashParam: error %lu", GetLastError());
        CryptDestroyHash(Hash);
        return 0;
    }

    for (Index = 0; Index < Size; Index += 1) {
        sprintf(Hex + 2 * Index, "%02x", Value[Index]);
    }

    CryptDestroyHash(Hash);
    return 1;
}

//
// When the provider cannot be acquired: each step CryptAcquireContext takes,
// by hand (the registered provider of type 1, its DLL, its entry), to say
// which of them fails.
//

typedef struct _PROBE_VTABLE {
    DWORD Version;
    FARPROC FuncVerifyImage;
    FARPROC FuncReturnhWnd;
    DWORD dwProvType;
    BYTE *pbContextInfo;
    DWORD cbContextInfo;
    LPSTR pszProvName;
} PROBE_VTABLE;

static BOOL WINAPI ProbeVerifyImage(LPCSTR Image, const BYTE *Signature)
{
    return TRUE;
}

static void WINAPI ProbeReturnhWnd(HWND *Window)
{
    *Window = NULL;
}

static void Probe(void)
{
    HKEY Key;
    char Name[260];
    char Path[260];
    char KeyName[400];
    char Line[700];
    DWORD Size;
    DWORD Type;
    LONG Error;
    HMODULE Module;
    FARPROC Acquire;
    PROBE_VTABLE Table;
    HCRYPTPROV Prov = 0;
    BOOL Result;

    //
    // Wine's provider asks for the name of the user first of all.
    //

    {
        char User[260];
        WCHAR UserW[260];
        char Domain[260];
        BYTE Info[256];
        HANDLE Token;
        SID_NAME_USE Use;
        DWORD DomainSize;

        Size = sizeof(User);
        User[0] = 0;
        SetLastError(0);
        Result = GetUserNameA(User, &Size);
        sprintf(Line, "probe: GetUserNameA returns %d, \"%s\", size %lu, error %lu", Result, User, Size, GetLastError());
        Say(Line);
        Size = 260;
        UserW[0] = 0;
        SetLastError(0);
        Result = GetUserNameW(UserW, &Size);
        sprintf(Line, "probe: GetUserNameW returns %d, \"%ls\", size %lu, error %lu", Result, UserW, Size, GetLastError());
        Say(Line);
        SetLastError(0);
        Result = OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &Token);
        sprintf(Line, "probe: OpenProcessToken returns %d, error %lu", Result, GetLastError());
        Say(Line);
        if (Result) {
            Size = sizeof(Info);
            SetLastError(0);
            Result = GetTokenInformation(Token, TokenUser, Info, sizeof(Info), &Size);
            sprintf(Line, "probe: GetTokenInformation returns %d, %lu bytes, error %lu", Result, Size, GetLastError());
            Say(Line);
            if (Result) {
                Size = sizeof(User);
                DomainSize = sizeof(Domain);
                User[0] = Domain[0] = 0;
                SetLastError(0);
                Result = LookupAccountSidA(NULL, ((TOKEN_USER *)Info)->User.Sid, User, &Size, Domain, &DomainSize, &Use);
                sprintf(Line, "probe: LookupAccountSid returns %d, \"%s\" of \"%s\", error %lu", Result, User, Domain, GetLastError());
                Say(Line);
            }

            CloseHandle(Token);
        }
    }

    Error = RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Cryptography\\Defaults\\Provider Types\\Type 001", 0, KEY_READ, &Key);
    sprintf(Line, "probe: the key of type 1: %ld", Error);
    Say(Line);
    if (Error != ERROR_SUCCESS) {
        return;
    }

    Size = sizeof(Name);
    Name[0] = 0;
    Error = RegQueryValueExA(Key, "Name", NULL, &Type, (BYTE *)Name, &Size);
    RegCloseKey(Key);
    sprintf(Line, "probe: its provider \"%s\": %ld", Name, Error);
    Say(Line);
    sprintf(KeyName, "SOFTWARE\\Microsoft\\Cryptography\\Defaults\\Provider\\%s", Name);
    Error = RegOpenKeyExA(HKEY_LOCAL_MACHINE, KeyName, 0, KEY_READ, &Key);
    sprintf(Line, "probe: the key of the provider: %ld", Error);
    Say(Line);
    if (Error != ERROR_SUCCESS) {
        return;
    }

    Size = sizeof(Path);
    Path[0] = 0;
    Error = RegQueryValueExA(Key, "Image Path", NULL, &Type, (BYTE *)Path, &Size);
    sprintf(Line, "probe: its image \"%s\": %ld", Path, Error);
    Say(Line);
    Size = 0;
    Error = RegQueryValueExA(Key, "Signature", NULL, &Type, NULL, &Size);
    sprintf(Line, "probe: its signature: %ld, %lu bytes", Error, Size);
    Say(Line);
    Size = sizeof(Type);
    Type = 0;
    Error = RegQueryValueExA(Key, "SigInFile", NULL, NULL, (BYTE *)&Type, &Size);
    sprintf(Line, "probe: SigInFile: %ld, value %lu", Error, Type);
    Say(Line);
    RegCloseKey(Key);
    SetLastError(0);
    Module = LoadLibraryA(Path);
    sprintf(Line, "probe: LoadLibrary: %p, error %lu", (void *)Module, GetLastError());
    Say(Line);
    if (Module == NULL) {
        return;
    }

    Acquire = GetProcAddress(Module, "CPAcquireContext");
    sprintf(Line, "probe: CPAcquireContext at %p", (void *)Acquire);
    Say(Line);
    if (Acquire == NULL) {
        return;
    }

    memset(&Table, 0, sizeof(Table));
    Table.Version = 3;
    Table.FuncVerifyImage = (FARPROC)ProbeVerifyImage;
    Table.FuncReturnhWnd = (FARPROC)ProbeReturnhWnd;
    Table.dwProvType = PROV_RSA_FULL;
    Table.pszProvName = Name;
    SetLastError(0);
    Result = ((BOOL (WINAPI *)(HCRYPTPROV *, CHAR *, DWORD, PROBE_VTABLE *))Acquire)(&Prov, NULL, CRYPT_VERIFYCONTEXT, &Table);
    sprintf(Line, "probe: CPAcquireContext returns %d, handle %p, error %lx", Result, (void *)Prov, GetLastError());
    Say(Line);
}

int __cdecl main(int argc, char **argv)
{
    HCRYPTPROV Prov;
    char Hex[160];
    char Line[512];
    int Index;

    Out = fopen("C:\\hashtest.txt", "w");
    //
    // As a setup command the test starts while the LSA may still be starting:
    // the name of the user is asked for until it is given, for two minutes.
    //

    {
        char User[260];
        DWORD Size;
        int Seconds;

        for (Seconds = 0; Seconds < 120; Seconds += 2) {
            Size = sizeof(User);
            if (GetUserNameA(User, &Size)) {
                break;
            }

            Sleep(2000);
        }

        sprintf(Line, "the name of the user after %d seconds: %s", Seconds, Seconds < 120 ? User : "(none)");
        Say(Line);
    }

    if (!CryptAcquireContextA(&Prov, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        sprintf(Line, "CryptAcquireContext: error %lx", GetLastError());
        Say(Line);
        Probe();
        return 1;
    }

    Digest(Prov, CALG_SHA1, (const BYTE *)"abc", 3, NULL, Hex);
    sprintf(Line, "SHA-1 of abc %s: %s", Hex, strcmp(Hex, "a9993e364706816aba3e25717850c26c9cd0d89d") == 0 ? "ok" : "WRONG");
    Say(Line);
    Digest(Prov, CALG_MD5, (const BYTE *)"abc", 3, NULL, Hex);
    sprintf(Line, "MD5 of abc %s: %s", Hex, strcmp(Hex, "900150983cd24fb0d6963f7d28e17f72") == 0 ? "ok" : "WRONG");
    Say(Line);
    for (Index = 1; Index < argc; Index += 1) {
        Digest(Prov, CALG_SHA1, NULL, 0, argv[Index], Hex);
        sprintf(Line, "SHA-1 of %s %s", argv[Index], Hex);
        Say(Line);
    }

    CryptReleaseContext(Prov, 0);
    if (Out != NULL) {
        fclose(Out);
    }

    return 0;
}
