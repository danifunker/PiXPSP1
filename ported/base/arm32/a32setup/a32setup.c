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

//
// (ARM64, 2026-12-20: the x86 files XP x64 has outside SysWOW64 come in the cabinet under @WINDIR\ and @PFX86\,
// build/make-wow64x86.sh: %SystemRoot%\msagent, ime (x86), srchasst\x86, and Program Files (x86)\Common Files\
// System\ado, msadc, Ole DB, Outlook Express, NetMeeting ... /remove deletes them by the cabinet again.)
//

static WCHAR WindowsDirectory[MAX_PATH];
static WCHAR ProgramFilesX86[MAX_PATH];
static BOOL Removing;
static ULONG Failures;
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
    PCWSTR Path,
    size_t Skip
    )

/*++

    The directories of Path (the last part of Path is the file), from the root of its drive: the place it
    goes below need not exist yet either (Program Files (x86) does not, while GUI setup runs this: on the
    user's Pi, card 34, 2026-12-20, the first file there failed, the cabinet's expansion stopped, and the x86
    files after it, user32.dll among them, were never there). Skip: unused, kept for the caller.

--*/

{
    WCHAR Directory[MAX_PATH];
    PWSTR p;

    UNREFERENCED_PARAMETER(Skip);
    wcsncpy(Directory, Path, MAX_PATH - 1);
    Directory[MAX_PATH - 1] = 0;
    p = wcschr(Directory, L'\\');
    for (p = p != NULL ? p + 1 : Directory; (p = wcschr(p, L'\\')) != NULL; p += 1) {
        *p = 0;
        if (!CreateDirectoryW(Directory, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
            Log(L"%s cannot be made: error %lu", Directory, GetLastError());
        }
        *p = L'\\';
    }
}

static
size_t
PlaceName (
    PCWSTR Name,
    PWSTR Path
    )

/*++

    The full path of the file Name of the cabinet: below %SystemRoot% for @WINDIR\, below Program Files (x86)
    for @PFX86\, below SysWOW64 otherwise. Returns the length of the directory it is placed in, which is not
    made or removed.

--*/

{
    PCWSTR Base = Target;

    if (_wcsnicmp(Name, L"@WINDIR\\", 8) == 0) {
        Base = WindowsDirectory;
        Name += 8;
    } else if (_wcsnicmp(Name, L"@PFX86\\", 7) == 0) {
        Base = ProgramFilesX86;
        Name += 7;
    }

    _snwprintf(Path, MAX_PATH - 1, L"%s\\%s", Base, Name);
    Path[MAX_PATH - 1] = 0;
    return wcslen(Base);
}

static
VOID
RemovePlaced (
    PCWSTR Path,
    size_t Skip
    )

/*++

    Deletes a file placed outside SysWOW64, then the directories below the place that it leaves empty.

--*/

{
    WCHAR Directory[MAX_PATH];
    PWSTR p;

    SetFileAttributesW(Path, FILE_ATTRIBUTE_NORMAL);
    if (DeleteFileW(Path)) {
        Files += 1;
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
        Failures += 1;
    }

    wcsncpy(Directory, Path, MAX_PATH - 1);
    Directory[MAX_PATH - 1] = 0;
    while ((p = wcsrchr(Directory, L'\\')) != NULL && (size_t)(p - Directory) > Skip) {
        *p = 0;
        if (!RemoveDirectoryW(Directory)) {
            break;
        }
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
    size_t Skip;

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
        Skip = PlaceName(Name, Info->FullTargetName);
        if (Removing) {
            if (Name[0] == L'@') {
                RemovePlaced(Info->FullTargetName, Skip);
            }
            return FILEOP_SKIP;
        }
        MakeDirectories(Info->FullTargetName, Skip);

        //
        // (a file whose directory could not be made is left out, and the cabinet goes on: a failed file
        // ends the whole expansion)
        //

        {
            WCHAR Directory[MAX_PATH];
            PWSTR Last;

            wcsncpy(Directory, Info->FullTargetName, MAX_PATH - 1);
            Directory[MAX_PATH - 1] = 0;
            Last = wcsrchr(Directory, L'\\');
            if (Last != NULL) {
                *Last = 0;
                if (!(GetFileAttributesW(Directory) != INVALID_FILE_ATTRIBUTES &&
                      (GetFileAttributesW(Directory) & FILE_ATTRIBUTE_DIRECTORY) != 0)) {
                    Log(L"%s: not expanded (no directory %s)", Info->NameInCabinet, Directory);
                    return FILEOP_SKIP;
                }
            }
        }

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
    WCHAR Cabinet[MAX_PATH];
    ULONG Failed;

    //
    // (first the files outside SysWOW64, by the names in the cabinet)
    //

    if (FindCabinet(Cabinet)) {
        Removing = TRUE;
        SetupIterateCabinetW(Cabinet, 0, CabinetCallback, NULL);
        Removing = FALSE;
    }

    Failed = RemoveTree(Target) + Failures;
    Log(L"removed: %lu files of %s and its other places (%lu could not be deleted: an x86 program is running)",
        Files, Target, Failed);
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
    wcscpy(WindowsDirectory, Target);
    _snwprintf(LogName, MAX_PATH - 1, L"%s\\arm32setup.log", Target);
    LogName[MAX_PATH - 1] = 0;
    LogFile = _wfopen(LogName, L"a");
    wcscat(Target, L"\\" X86_DIRECTORY);

    //
    // (Program Files (x86): as setup records it, ProgramFilesDir (x86); or beside Program Files)
    //

    {
        HKEY Key;
        DWORD Size = sizeof(ProgramFilesX86);
        DWORD Type;

        ProgramFilesX86[0] = 0;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion", 0, KEY_READ, &Key) == ERROR_SUCCESS) {
            if (RegQueryValueExW(Key, L"ProgramFilesDir (x86)", NULL, &Type, (LPBYTE)ProgramFilesX86, &Size) != ERROR_SUCCESS ||
                Type != REG_SZ) {
                Size = sizeof(ProgramFilesX86) - 16 * sizeof(WCHAR);
                if (RegQueryValueExW(Key, L"ProgramFilesDir", NULL, &Type, (LPBYTE)ProgramFilesX86, &Size) == ERROR_SUCCESS &&
                    Type == REG_SZ) {
                    wcscat(ProgramFilesX86, L" (x86)");
                } else {
                    ProgramFilesX86[0] = 0;
                }
            }
            RegCloseKey(Key);
        }
        if (ProgramFilesX86[0] == 0) {
            _snwprintf(ProgramFilesX86, MAX_PATH - 1, L"%.2s\\Program Files (x86)", WindowsDirectory);
        }
        ProgramFilesX86[MAX_PATH - 1] = 0;
    }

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
