/*++

Module Name:

    a32setup.c

Abstract:

    a32setup /install | /remove: the x86 files of arm!32 of the port (ARM32.md).

    The x86 files of Windows (the DLLs and programs of the XP CD) are on the setup source in one
    cabinet, x86sys.cab, in the directory of the platform. Installing the component expands it
    into %SystemRoot%\SysX86, where arm32.dll takes the files of system32 from for an x86 process;
    removing it deletes that directory. An x86 program then no longer starts: its x86 ntdll.dll is
    not there. Nothing of this machine's own system needs the directory.

--*/

#include <windows.h>
#include <setupapi.h>
#include <stdio.h>
#include <string.h>

//
// (On the ARM64 port the x86 side is XP's own WOW64, whose directory of the x86 files is SysWOW64: wow64.dll
// leads an x86 process there for system32. The cabinet is then the one build/make-wow64x86.sh makes, with
// the x86 DLLs the tree builds for WOW64 in place of the CD's.)
//

#if defined(_WIN64)
#define X86_DIRECTORY L"SysWOW64"
#else
#define X86_DIRECTORY L"SysX86"
#endif
#define X86_CABINET   L"x86sys.cab"

static WCHAR Target[MAX_PATH];
static ULONG Files;
static FILE *LogFile;

static
VOID
Log (
    PCWSTR Format,
    ...
    )
{
    va_list Args;
    SYSTEMTIME Now;

    if (LogFile == NULL) {
        return;
    }

    GetLocalTime(&Now);
    fwprintf(LogFile, L"%04u-%02u-%02u %02u:%02u:%02u ", Now.wYear, Now.wMonth, Now.wDay, Now.wHour, Now.wMinute, Now.wSecond);
    va_start(Args, Format);
    vfwprintf(LogFile, Format, Args);
    va_end(Args);
    fwprintf(LogFile, L"\n");
    fflush(LogFile);
}

static
VOID
MakeDirectories (
    PCWSTR Path
    )

/*++

    The directories of Path below Target (the last part of Path is the file).

--*/

{
    WCHAR Directory[MAX_PATH];
    PWSTR p;
    size_t Skip = wcslen(Target);

    wcsncpy(Directory, Path, MAX_PATH - 1);
    Directory[MAX_PATH - 1] = 0;
    for (p = Directory + Skip + 1; (p = wcschr(p, L'\\')) != NULL; p += 1) {
        *p = 0;
        if (!CreateDirectoryW(Directory, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
            Log(L"%s cannot be made: error %lu", Directory, GetLastError());
        }
        *p = L'\\';
    }
}

static
UINT
CALLBACK
CabinetCallback (
    PVOID Context,
    UINT Notification,
    UINT_PTR Param1,
    UINT_PTR Param2
    )
{
    PFILE_IN_CABINET_INFO_W Info;
    PCWSTR Name;

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(Param2);

    switch (Notification) {
    case SPFILENOTIFY_FILEINCABINET:
        //
        // (with the directories its name has in the cabinet: the x86 files of SysWOW64\wbem, as XP x64 has them,
        // build/make-wow64x86.sh. Each directory is made as its first file comes.)
        //
        Info = (PFILE_IN_CABINET_INFO_W)Param1;
        Name = Info->NameInCabinet;
        while (*Name == L'\\') {
            Name += 1;
        }
        if (wcsstr(Name, L"..") != NULL) {
            Log(L"%s: not expanded (a name with \"..\")", Info->NameInCabinet);
            return FILEOP_SKIP;
        }
        _snwprintf(Info->FullTargetName, MAX_PATH - 1, L"%s\\%s", Target, Name);
        Info->FullTargetName[MAX_PATH - 1] = 0;
        MakeDirectories(Info->FullTargetName);
        Files += 1;
        return FILEOP_DOIT;

    case SPFILENOTIFY_FILEEXTRACTED:
        if (((PFILEPATHS_W)Param1)->Win32Error != NO_ERROR) {
            Log(L"%s: error %lu", ((PFILEPATHS_W)Param1)->Target, ((PFILEPATHS_W)Param1)->Win32Error);
        }
        return NO_ERROR;

    case SPFILENOTIFY_NEEDNEWCABINET:
        return ERROR_FILE_NOT_FOUND;
    }

    return NO_ERROR;
}

static
BOOL
FindCabinet (
    PWSTR Cabinet
    )

/*++

    The cabinet: in the directory of the platform of the setup source (SourcePath of the Setup
    key, where setup and Add or Remove Windows Components take their files from), or in the
    source directory itself.

--*/

{
    // (the directory of the platform: \arm on the 32-bit card, \arm64 on the ARM64 one. With \arm alone the
    // first ARM64 installation found no cabinet and left SysWOW64 empty.)
#if defined(_WIN64)
    static PCWSTR Places[] = { L"%s\\arm64\\" X86_CABINET, L"%s\\" X86_CABINET, L"%s" X86_CABINET };
#else
    static PCWSTR Places[] = { L"%s\\arm\\" X86_CABINET, L"%s\\" X86_CABINET, L"%s" X86_CABINET };
#endif
    WCHAR Source[MAX_PATH];
    DWORD Size = sizeof(Source);
    DWORD Type;
    HKEY Key;
    ULONG i;
    size_t Length;

    Source[0] = 0;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Setup", 0, KEY_READ, &Key) == ERROR_SUCCESS) {
        if (RegQueryValueExW(Key, L"SourcePath", NULL, &Type, (LPBYTE)Source, &Size) != ERROR_SUCCESS || Type != REG_SZ) {
            Source[0] = 0;
        }
        RegCloseKey(Key);
    }

    Length = wcslen(Source);
    while (Length > 0 && Source[Length - 1] == L'\\') {
        Source[--Length] = 0;
    }

    for (i = 0; i < 3; i += 1) {
        _snwprintf(Cabinet, MAX_PATH - 1, Places[i], Source);
        Cabinet[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(Cabinet) != INVALID_FILE_ATTRIBUTES) {
            return TRUE;
        }
    }

    Log(L"no " X86_CABINET L" in the setup source \"%s\"", Source);
    return FALSE;
}

static
int
Install (
    VOID
    )
{
    WCHAR Cabinet[MAX_PATH];

    if (!FindCabinet(Cabinet)) {
        return 1;
    }

    if (!CreateDirectoryW(Target, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        Log(L"%s cannot be made: error %lu", Target, GetLastError());
        return 1;
    }

    if (!SetupIterateCabinetW(Cabinet, 0, CabinetCallback, NULL)) {
        Log(L"%s: error %lu after %lu files", Cabinet, GetLastError(), Files);
        return 1;
    }

    Log(L"installed: %lu files of %s in %s", Files, Cabinet, Target);
    return 0;
}

static
ULONG
RemoveTree (
    PCWSTR Directory
    )

/*++

    Deletes the files of Directory and of its subdirectories (SysWOW64\wbem ...), then the directories
    themselves. Returns the number of files that could not be deleted.

--*/

{
    WCHAR Pattern[MAX_PATH], Name[MAX_PATH];
    WIN32_FIND_DATAW Find;
    HANDLE Handle;
    ULONG Failed = 0;

    _snwprintf(Pattern, MAX_PATH - 1, L"%s\\*", Directory);
    Pattern[MAX_PATH - 1] = 0;
    Handle = FindFirstFileW(Pattern, &Find);
    if (Handle != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(Find.cFileName, L".") == 0 || wcscmp(Find.cFileName, L"..") == 0) {
                continue;
            }
            _snwprintf(Name, MAX_PATH - 1, L"%s\\%s", Directory, Find.cFileName);
            Name[MAX_PATH - 1] = 0;
            if (Find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                Failed += RemoveTree(Name);
                continue;
            }
            SetFileAttributesW(Name, FILE_ATTRIBUTE_NORMAL);
            if (DeleteFileW(Name)) {
                Files += 1;
            } else {
                Failed += 1;
            }
        } while (FindNextFileW(Handle, &Find));
        FindClose(Handle);
    }

    RemoveDirectoryW(Directory);
    return Failed;
}

static
int
Remove (
    VOID
    )
{
    ULONG Failed = RemoveTree(Target);

    Log(L"removed: %lu files of %s (%lu could not be deleted: an x86 program is running)", Files, Target, Failed);
    return Failed ? 1 : 0;
}

int
WINAPI
wWinMain (
    HINSTANCE Instance,
    HINSTANCE Previous,
    PWSTR CommandLine,
    int Show
    )
{
    WCHAR LogName[MAX_PATH];
    int Result = 2;

    UNREFERENCED_PARAMETER(Instance);
    UNREFERENCED_PARAMETER(Previous);
    UNREFERENCED_PARAMETER(Show);

    GetWindowsDirectoryW(Target, MAX_PATH - 16);
    _snwprintf(LogName, MAX_PATH - 1, L"%s\\arm32setup.log", Target);
    LogName[MAX_PATH - 1] = 0;
    LogFile = _wfopen(LogName, L"a");
    wcscat(Target, L"\\" X86_DIRECTORY);

    if (wcsstr(CommandLine, L"/install") != NULL) {
        Result = Install();
    } else if (wcsstr(CommandLine, L"/remove") != NULL) {
        Result = Remove();
    } else {
        Log(L"usage: a32setup /install | /remove");
    }

    if (LogFile != NULL) {
        fclose(LogFile);
    }

    return Result;
}
