/*++

Module Name:

    pixpsetup.c

Abstract:

    The end of GUI setup for a test disk of the port, run by winlogon as the
    setup command (HKLM\SYSTEM\Setup, CmdLine) of a boot in which setup is in
    progress. In that boot the LSA makes its policy database, with a new SID
    for the account domain, and SAM its accounts database, as on any first
    boot of GUI setup. This program then does what syssetup.dll does of the
    security of the installation, with the same calls, and marks setup done:

      - waits for SAM (WaitForSamService of syssetup.c);
      - installs the side by side assemblies of the installation source
        (SideBySidePopulateCopyQueue and SideBySideFinish of copy.c);
      - names the account domain after the computer (SetAccountsDomainSid of
        syssetup\security.c);
      - puts the computer in the workgroup WORKGROUP (the network setup's
        default, NetpSetLsaPrimaryDomain);
      - makes the directories of the user profiles (InitializeProfiles and
        CopySystemProfile of userenv.dll), saves the hive of the
        default user, and registers the DLLs syssetup.inf names
        (RegisterOleControls of ctls.c), and runs the commands of the
        source's $OEM$\CMDLINES.TXT (ExecutePreinstallCommands of preinst.c);
      - creates the user account named on its command line, with no password,
        a member of Users (CreateLocalUserAccount);
      - ends setup in the registry as GUI setup does when it finishes: setup
        no longer in progress, no setup command, the product type in the
        form the kernel checks, and the restart of setup out of the boot
        programs.

    winlogon restarts the system when it returns.

    What it does is logged in %SystemRoot%\pixpsetup.log.

--*/

#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <windows.h>
#include <ntlsa.h>
#include <lm.h>
#include <setupapi.h>
#include <sxsapi.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static HANDLE LogFile = INVALID_HANDLE_VALUE;

static
VOID
Log (
    IN PCSTR Format,
    ...
    )
{
    CHAR Line[512];
    DWORD Written;
    va_list Arguments;

    va_start(Arguments, Format);
    _vsnprintf(Line, sizeof(Line) - 3, Format, Arguments);
    va_end(Arguments);
    Line[sizeof(Line) - 3] = 0;
    strcat(Line, "\r\n");
    if (LogFile != INVALID_HANDLE_VALUE) {
        WriteFile(LogFile, Line, strlen(Line), &Written, NULL);
        FlushFileBuffers(LogFile);
    }

    DbgPrint("PIXPSETUP: %s", Line);
}

static
BOOL
WaitForSam (
    VOID
    )

/*++

Routine Description:

    This function waits for the SAM service to have started, by the event it
    sets (which whoever comes first creates), as syssetup and winlogon do.

--*/

{
    NTSTATUS Status;
    UNICODE_STRING EventName;
    OBJECT_ATTRIBUTES EventAttributes;
    HANDLE EventHandle;
    DWORD WaitStatus;

    RtlInitUnicodeString(&EventName, L"\\SAM_SERVICE_STARTED");
    InitializeObjectAttributes(&EventAttributes, &EventName, 0, 0, NULL);
    Status = NtOpenEvent(&EventHandle, SYNCHRONIZE | EVENT_MODIFY_STATE, &EventAttributes);
    if (!NT_SUCCESS(Status)) {
        if (Status == STATUS_OBJECT_NAME_NOT_FOUND) {
            Status = NtCreateEvent(&EventHandle,
                                   SYNCHRONIZE | EVENT_MODIFY_STATE,
                                   &EventAttributes,
                                   NotificationEvent,
                                   FALSE);

            if (Status == STATUS_OBJECT_NAME_EXISTS || Status == STATUS_OBJECT_NAME_COLLISION) {
                Status = NtOpenEvent(&EventHandle, SYNCHRONIZE | EVENT_MODIFY_STATE, &EventAttributes);
            }
        }

        if (!NT_SUCCESS(Status)) {
            Log("the event of the SAM service: status %08lx", Status);
            return FALSE;
        }
    }

    WaitStatus = WaitForSingleObject(EventHandle, 300 * 1000);
    NtClose(EventHandle);
    if (WaitStatus != WAIT_OBJECT_0) {
        Log("the SAM service did not start (wait %lu)", WaitStatus);
        return FALSE;
    }

    return TRUE;
}

static
BOOL
SetDomains (
    IN PWSTR ComputerName
    )

/*++

Routine Description:

    This function gives the account domain the name of the computer (its SID
    is the one the LSA made for this installation) and makes the primary
    domain the workgroup WORKGROUP.

--*/

{
    NTSTATUS Status;
    OBJECT_ATTRIBUTES ObjectAttributes;
    SECURITY_QUALITY_OF_SERVICE SecurityQualityOfService;
    LSA_HANDLE PolicyHandle;
    PPOLICY_ACCOUNT_DOMAIN_INFO AccountDomain;
    POLICY_PRIMARY_DOMAIN_INFO PrimaryDomain;

    SecurityQualityOfService.Length = sizeof(SECURITY_QUALITY_OF_SERVICE);
    SecurityQualityOfService.ImpersonationLevel = SecurityImpersonation;
    SecurityQualityOfService.ContextTrackingMode = SECURITY_DYNAMIC_TRACKING;
    SecurityQualityOfService.EffectiveOnly = FALSE;
    InitializeObjectAttributes(&ObjectAttributes, NULL, 0, NULL, NULL);
    ObjectAttributes.SecurityQualityOfService = &SecurityQualityOfService;

    Log("opening the policy of the LSA");
    Status = LsaOpenPolicy(NULL, &ObjectAttributes, MAXIMUM_ALLOWED, &PolicyHandle);
    Log("LsaOpenPolicy: status %08lx", Status);
    if (!NT_SUCCESS(Status)) {
        Log("LsaOpenPolicy: status %08lx", Status);
        return FALSE;
    }

    Status = LsaQueryInformationPolicy(PolicyHandle, PolicyAccountDomainInformation, &AccountDomain);
    if (NT_SUCCESS(Status)) {
        RtlInitUnicodeString(&AccountDomain->DomainName, ComputerName);
        Status = LsaSetInformationPolicy(PolicyHandle, PolicyAccountDomainInformation, AccountDomain);
        LsaFreeMemory(AccountDomain);
    }

    if (!NT_SUCCESS(Status)) {
        Log("the account domain: status %08lx", Status);
        LsaClose(PolicyHandle);
        return FALSE;
    }

    RtlInitUnicodeString(&PrimaryDomain.Name, L"WORKGROUP");
    PrimaryDomain.Sid = NULL;
    Status = LsaSetInformationPolicy(PolicyHandle, PolicyPrimaryDomainInformation, &PrimaryDomain);
    LsaClose(PolicyHandle);
    if (!NT_SUCCESS(Status)) {
        Log("the primary domain: status %08lx", Status);
        return FALSE;
    }

    Log("account domain %ws, workgroup WORKGROUP", ComputerName);
    return TRUE;
}

static
BOOL
CreateUser (
    IN PWSTR UserName
    )

/*++

Routine Description:

    This function creates a local user account with no password that does not
    expire, and makes it a member of the Users group (found by its SID: its
    name is that of the language of the system).

--*/

{
    USER_INFO_1 User;
    LOCALGROUP_MEMBERS_INFO_3 Member;
    SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;
    PSID UsersSid;
    WCHAR GroupName[256];
    WCHAR DomainName[256];
    DWORD GroupNameLength = 256;
    DWORD DomainNameLength = 256;
    SID_NAME_USE Use;
    NET_API_STATUS Error;
    DWORD ParameterError = 0;

    RtlZeroMemory(&User, sizeof(User));
    User.usri1_name = UserName;
    User.usri1_password = L"";
    User.usri1_priv = USER_PRIV_USER;
    User.usri1_flags = UF_SCRIPT | UF_NORMAL_ACCOUNT | UF_DONT_EXPIRE_PASSWD;
    Error = NetUserAdd(NULL, 1, (LPBYTE)&User, &ParameterError);
    if (Error != NERR_Success && Error != NERR_UserExists) {
        Log("NetUserAdd %ws: error %lu (parameter %lu)", UserName, Error, ParameterError);
        return FALSE;
    }

    if (!AllocateAndInitializeSid(&NtAuthority,
                                  2,
                                  SECURITY_BUILTIN_DOMAIN_RID,
                                  DOMAIN_ALIAS_RID_USERS,
                                  0, 0, 0, 0, 0, 0,
                                  &UsersSid)) {

        Log("the SID of Users: error %lu", GetLastError());
        return FALSE;
    }

    if (!LookupAccountSidW(NULL, UsersSid, GroupName, &GroupNameLength, DomainName, &DomainNameLength, &Use)) {
        Log("the name of the Users group: error %lu", GetLastError());
        FreeSid(UsersSid);
        return FALSE;
    }

    FreeSid(UsersSid);
    Member.lgrmi3_domainandname = UserName;
    Error = NetLocalGroupAddMembers(NULL, GroupName, 3, (LPBYTE)&Member, 1);
    if (Error != NERR_Success && Error != ERROR_MEMBER_IN_ALIAS) {
        Log("NetLocalGroupAddMembers %ws to %ws: error %lu", UserName, GroupName, Error);
        return FALSE;
    }

    Log("user %ws, member of %ws", UserName, GroupName);
    return TRUE;
}

static
BOOL
GetSourcePath (
    OUT PWSTR Path,
    IN ULONG PathChars
    )

/*++

Routine Description:

    This function returns the directory setup installs from, as text setup
    recorded it for GUI setup: "sourcepath" of [data] in $winnt$.inf of the
    system directory, the name of a device of NT
    (\device\harddisk0\partition1\). It is given as a path of Win32: by the
    drive letter of the volume the device is, as syssetup makes its
    SourcePath.

--*/

{
    WCHAR InfName[MAX_PATH + 16];
    WCHAR NtPath[MAX_PATH];
    WCHAR Target[MAX_PATH];
    WCHAR DriveTarget[MAX_PATH];
    WCHAR Drive[3];
    UNICODE_STRING Name;
    UNICODE_STRING Link;
    OBJECT_ATTRIBUTES ObjectAttributes;
    HANDLE Handle;
    NTSTATUS Status;
    PWSTR Rest;
    WCHAR Saved;
    ULONG Length;

    GetSystemDirectoryW(InfName, MAX_PATH);
    wcscat(InfName, L"\\$winnt$.inf");
    if (GetPrivateProfileStringW(L"data", L"sourcepath", L"", NtPath, MAX_PATH, InfName) == 0) {
        Log("no sourcepath in $winnt$.inf");
        return FALSE;
    }

    //
    // The device is the path as far as it names objects: one component is
    // taken off the end until what is left opens as a symbolic link
    // (\device\harddisk0\partition1) or nothing is left.
    //

    Length = wcslen(NtPath);
    while (Length > 1 && NtPath[Length - 1] == L'\\') {
        Length -= 1;
        NtPath[Length] = 0;
    }

    Rest = NtPath + Length;
    wcscpy(Target, NtPath);
    for (;;) {
        Saved = *Rest;
        *Rest = 0;
        RtlInitUnicodeString(&Name, NtPath);
        InitializeObjectAttributes(&ObjectAttributes, &Name, OBJ_CASE_INSENSITIVE, NULL, NULL);
        Status = NtOpenSymbolicLinkObject(&Handle, SYMBOLIC_LINK_QUERY, &ObjectAttributes);
        *Rest = Saved;
        if (NT_SUCCESS(Status)) {
            Link.Buffer = Target;
            Link.Length = 0;
            Link.MaximumLength = sizeof(Target) - sizeof(WCHAR);
            Status = NtQuerySymbolicLinkObject(Handle, &Link, NULL);
            NtClose(Handle);
            if (!NT_SUCCESS(Status)) {
                Log("the device of %ls: status %08lx", NtPath, Status);
                return FALSE;
            }

            Target[Link.Length / sizeof(WCHAR)] = 0;
            break;
        }

        while (Rest > NtPath && *--Rest != L'\\') {
        }

        if (Rest == NtPath) {

            //
            // No link in it: the device as it is named.
            //

            Rest = NtPath + wcslen(NtPath);
            break;
        }
    }

    //
    // The drive letter whose device this is.
    //

    Drive[1] = L':';
    Drive[2] = 0;
    for (Drive[0] = L'A'; Drive[0] <= L'Z'; Drive[0] += 1) {
        if (QueryDosDeviceW(Drive, DriveTarget, MAX_PATH) != 0 &&
            _wcsicmp(DriveTarget, Target) == 0) {

            if (wcslen(Rest) + 3 > PathChars) {
                return FALSE;
            }

            wcscpy(Path, Drive);
            wcscat(Path, Rest);
            return TRUE;
        }
    }

    Log("no drive letter for %ls (%ls)", NtPath, Target);
    return FALSE;
}

static
VOID
InstallAssemblies (
    VOID
    )

/*++

Routine Description:

    This function installs the side by side assemblies of the system: the
    "asms" directory of the installation source ([AssemblyDirectories] of
    syssetup.inf, under the directory of the platform) handed to the side by
    side installer, sxs.dll, which makes WinSxS of it. It is what GUI setup
    does (syssetup\copy.c, SideBySidePopulateCopyQueue and SideBySideFinish):
    the same three calls with the same flags, without a file queue (the
    installer copies the files itself) and without the prompt for a disk.

    A source without that directory is no failure: there are then no
    assemblies, and what needs one does not start.

--*/

{
    WCHAR Root[MAX_PATH + 32];
    HMODULE Sxs;
    PSXS_BEGIN_ASSEMBLY_INSTALL BeginInstall;
    PSXS_END_ASSEMBLY_INSTALL EndInstall;
    PSXS_INSTALL_W Install;
    SXS_INSTALLW InstallData;
    SXS_INSTALL_REFERENCEW Reference;
    PVOID Context;
    BOOL Success;
    DWORD Error;

    if (!GetSourcePath(Root, MAX_PATH)) {
        return;
    }

    wcscat(Root, L"\\arm\\asms");
    if (GetFileAttributesW(Root) == INVALID_FILE_ATTRIBUTES) {
        Log("no assemblies to install: no %ls", Root);
        return;
    }

    Sxs = LoadLibraryW(SXS_DLL_NAME_W);
    if (Sxs == NULL) {
        Log("sxs.dll: error %lu", GetLastError());
        return;
    }

    BeginInstall = (PSXS_BEGIN_ASSEMBLY_INSTALL)GetProcAddress(Sxs, SXS_BEGIN_ASSEMBLY_INSTALL);
    EndInstall = (PSXS_END_ASSEMBLY_INSTALL)GetProcAddress(Sxs, SXS_END_ASSEMBLY_INSTALL);
    Install = (PSXS_INSTALL_W)GetProcAddress(Sxs, SXS_INSTALL_W);
    if (BeginInstall == NULL || EndInstall == NULL || Install == NULL) {
        Log("sxs.dll lacks the routines that install assemblies");
        FreeLibrary(Sxs);
        return;
    }

    Context = NULL;
    if (!BeginInstall(SXS_BEGIN_ASSEMBLY_INSTALL_FLAG_NOT_TRANSACTIONAL |
                          SXS_BEGIN_ASSEMBLY_INSTALL_FLAG_NO_VERIFY |
                          SXS_BEGIN_ASSEMBLY_INSTALL_FLAG_REPLACE_EXISTING,
                      NULL,
                      NULL,
                      NULL,
                      NULL,
                      &Context)) {

        Log("SxsBeginAssemblyInstall: error %lu", GetLastError());
        FreeLibrary(Sxs);
        return;
    }

    //
    // All of them are assemblies the installation of the system put there.
    //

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

    Success = Install(&InstallData);
    Error = GetLastError();
    if (!Success) {
        Log("SxsInstallW of %ls: error %lu", Root, Error);
    }

    if (!EndInstall(Context,
                    Success ? SXS_END_ASSEMBLY_INSTALL_FLAG_COMMIT : SXS_END_ASSEMBLY_INSTALL_FLAG_ABORT,
                    NULL)) {

        Log("SxsEndAssemblyInstall: error %lu", GetLastError());
        Success = FALSE;
    }

    if (Success) {
        Log("the assemblies of %ls are installed", Root);
    }

    FreeLibrary(Sxs);
    return;
}

static ULONG ControlsRegistered;
static ULONG ControlsFailed;

static
UINT
CALLBACK
RegistrationCallback (
    IN PVOID Context,
    IN UINT Notification,
    IN UINT_PTR Param1,
    IN UINT_PTR Param2
    )

/*++

Routine Description:

    This function is called by the setup API before and after each file a
    RegisterDlls section names is registered (RegistrationQueueCallback of
    syssetup\ctls.c). A file that does not register is logged with the step
    that failed; the others are counted.

--*/

{
    PSP_REGISTER_CONTROL_STATUSW Status = (PSP_REGISTER_CONTROL_STATUSW)Param1;
    PCSTR Step;

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(Param2);

    if (Notification == SPFILENOTIFY_ENDREGISTRATION) {
        if (Status->FailureCode == SPREG_SUCCESS) {
            ControlsRegistered += 1;

        } else {
            switch (Status->FailureCode) {
            case SPREG_LOADLIBRARY: Step = "LoadLibrary"; break;
            case SPREG_GETPROCADDR: Step = "GetProcAddress"; break;
            case SPREG_REGSVR:      Step = "DllRegisterServer"; break;
            case SPREG_DLLINSTALL:  Step = "DllInstall"; break;
            case SPREG_TIMEOUT:     Step = "timed out"; break;
            default:                Step = "unknown"; break;
            }

            ControlsFailed += 1;
            Log("not registered: %ls (%s, error %lu)", Status->FileName, Step, Status->Win32Error);
        }
    }

    return FILEOP_DOIT;
}

static
VOID
RegisterOleControls (
    VOID
    )

/*++

Routine Description:

    This function registers the DLLs of the system as GUI setup does
    (RegisterOleControls of syssetup\ctls.c): the files the RegisterDlls
    lines of three sections of syssetup.inf name, each loaded and its
    DllRegisterServer or DllInstall called by the setup API. A file the
    disk lacks or that does not register is no failure of setup, there as
    here; it is logged.

--*/

{
    static CONST PCWSTR Sections[] = { L"RegistrationPhase1", L"RegistrationCrypto", L"RegistrationPhase2" };
    HINF Inf;
    ULONG Index;

    Inf = SetupOpenInfFileW(L"syssetup.inf", NULL, INF_STYLE_WIN4, NULL);
    if (Inf == INVALID_HANDLE_VALUE) {
        Log("syssetup.inf: error %lu", GetLastError());
        return;
    }

    for (Index = 0; Index < sizeof(Sections) / sizeof(Sections[0]); Index += 1) {
        if (!SetupInstallFromInfSectionW(NULL,
                                         Inf,
                                         Sections[Index],
                                         SPINST_REGSVR | SPINST_REGISTERCALLBACKAWARE,
                                         NULL,
                                         NULL,
                                         0,
                                         RegistrationCallback,
                                         NULL,
                                         NULL,
                                         NULL)) {

            Log("registering the files of %ls: error %lu", Sections[Index], GetLastError());
        }
    }

    SetupCloseInfFile(Inf);
    Log("%lu files registered, %lu not", ControlsRegistered, ControlsFailed);
    return;
}

static
VOID
ExecutePreinstallCommands (
    VOID
    )

/*++

Routine Description:

    This function runs the commands of the installation source's
    $OEM$\CMDLINES.TXT, the place of XP's setup for what the maker of a
    machine adds to an installation (ExecutePreinstallCommands of
    syssetup\preinst.c): each line of its [Commands] section is a command
    line in quotes, run in turn with $OEM$ the current directory and waited
    for. Setup runs them before it saves the hive of the default user, so
    that what they set for the user is every user's.

    The port's setup card has such a file when it carries programs to try
    (build/make-xpsetupcard.sh): its command installs the INF that makes
    their groups of the Start menu.

--*/

{
    WCHAR Directory[MAX_PATH + 32];
    WCHAR FileName[MAX_PATH + 48];
    WCHAR OldDirectory[MAX_PATH];
    WCHAR Command[1024];
    HINF Inf;
    INFCONTEXT Context;
    LONG Count;
    LONG Index;
    STARTUPINFOW StartupInfo;
    PROCESS_INFORMATION Process;
    DWORD ExitCode;

    if (!GetSourcePath(Directory, MAX_PATH)) {
        return;
    }

    wcscat(Directory, L"\\arm\\$OEM$");
    wcscpy(FileName, Directory);
    wcscat(FileName, L"\\CMDLINES.TXT");
    if (GetFileAttributesW(FileName) == INVALID_FILE_ATTRIBUTES) {
        return;
    }

    Inf = SetupOpenInfFileW(FileName, NULL, INF_STYLE_OLDNT, NULL);
    if (Inf == INVALID_HANDLE_VALUE) {
        Log("%ls: error %lu", FileName, GetLastError());
        return;
    }

    if (GetCurrentDirectoryW(MAX_PATH, OldDirectory) == 0) {
        OldDirectory[0] = 0;
    }

    SetCurrentDirectoryW(Directory);
    Count = SetupGetLineCountW(Inf, L"Commands");
    for (Index = 0; Index < Count; Index += 1) {
        if (!SetupGetLineByIndexW(Inf, L"Commands", (DWORD)Index, &Context) ||
            !SetupGetStringFieldW(&Context, 1, Command, sizeof(Command) / sizeof(WCHAR), NULL)) {

            Log("%ls: line %ld of [Commands] is not a command", FileName, Index + 1);
            continue;
        }

        RtlZeroMemory(&StartupInfo, sizeof(StartupInfo));
        StartupInfo.cb = sizeof(StartupInfo);
        if (!CreateProcessW(NULL, Command, NULL, NULL, FALSE, 0, NULL, NULL, &StartupInfo, &Process)) {
            Log("command \"%ls\": error %lu", Command, GetLastError());
            continue;
        }

        //
        // (setup waits for as long as the command takes; here no longer
        // than five minutes, so that one that hangs does not hold the
        // installation for ever)
        //

        if (WaitForSingleObject(Process.hProcess, 5 * 60 * 1000) == WAIT_OBJECT_0 &&
            GetExitCodeProcess(Process.hProcess, &ExitCode)) {

            Log("command \"%ls\": exit code %lu", Command, ExitCode);

        } else {
            Log("command \"%ls\" has not ended after five minutes", Command);
        }

        CloseHandle(Process.hThread);
        CloseHandle(Process.hProcess);
    }

    SetupCloseInfFile(Inf);
    if (OldDirectory[0] != 0) {
        SetCurrentDirectoryW(OldDirectory);
    }

    return;
}

static
BOOL
InitializeUserProfiles (
    VOID
    )

/*++

Routine Description:

    This function makes the directories of the user profiles (Documents and
    Settings, All Users, Default User) and the registry hive of the default
    user, and moves the profile of the system there, by the internal routines of userenv.dll
    that GUI setup calls for it (syssetup.c: InitializeProfiles(TRUE) for a
    new installation, CopySystemProfile(TRUE) at its end). winlogon has set
    where the profiles go before it runs the setup command
    (DetermineProfilesLocation). They are exported by ordinal alone
    (userenv.def: 100 and 155).

--*/

{
    typedef BOOL (WINAPI *PINITIALIZE_PROFILES)(BOOL GuiModeSetup);
    typedef BOOL (WINAPI *PCOPY_SYSTEM_PROFILE)(BOOL CleanInstall);
    typedef BOOL (WINAPI *PGET_DEFAULT_DIRECTORY)(PWSTR Directory, PDWORD Length);
    HMODULE UserEnv;
    PINITIALIZE_PROFILES InitializeProfiles;
    PCOPY_SYSTEM_PROFILE CopySystemProfile;
    PGET_DEFAULT_DIRECTORY GetDefaultDirectory;
    WCHAR HiveFile[MAX_PATH + 16];
    DWORD Length;
    BOOLEAN WasEnabled;
    HKEY DefaultKey;
    LONG Error;
    BOOL Result = TRUE;

    UserEnv = LoadLibraryW(L"userenv.dll");
    if (UserEnv == NULL) {
        Log("userenv.dll: error %lu", GetLastError());
        return FALSE;
    }

    InitializeProfiles = (PINITIALIZE_PROFILES)GetProcAddress(UserEnv, (LPCSTR)100);
    CopySystemProfile = (PCOPY_SYSTEM_PROFILE)GetProcAddress(UserEnv, (LPCSTR)155);
    if (InitializeProfiles == NULL || CopySystemProfile == NULL) {
        Log("userenv.dll lacks InitializeProfiles or CopySystemProfile");
        return FALSE;
    }

    if (!InitializeProfiles(TRUE)) {
        Log("InitializeProfiles: error %lu", GetLastError());
        Result = FALSE;
    }

    //
    // The DLLs of the system registered, with the profiles there (they
    // may ask for the folders of the shell).
    //

    RegisterOleControls();

    //
    // The commands of the installation source, before the hive of the
    // default user is saved.
    //

    ExecutePreinstallCommands();

    //
    // The registry of a new user: the hive of the default user as setup has
    // made it, saved in the profile of the default user (syssetup.c, "Save
    // off the userdef hive": SaveHive of HKEY_USERS\.DEFAULT to NTUSER.DAT,
    // in the standard format, the file hidden). A profile is made of it
    // at the first logon of an account.
    //

    GetDefaultDirectory = (PGET_DEFAULT_DIRECTORY)GetProcAddress(UserEnv, "GetDefaultUserProfileDirectoryW");
    Length = MAX_PATH;
    if (GetDefaultDirectory == NULL || !GetDefaultDirectory(HiveFile, &Length)) {
        Log("GetDefaultUserProfileDirectory: error %lu", GetLastError());
        Result = FALSE;

    } else {
        wcscat(HiveFile, L"\\NTUSER.DAT");
        RtlAdjustPrivilege(SE_BACKUP_PRIVILEGE, TRUE, FALSE, &WasEnabled);
        SetFileAttributesW(HiveFile, FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(HiveFile);
        Error = RegOpenKeyExW(HKEY_USERS, L".DEFAULT", 0, KEY_READ, &DefaultKey);
        if (Error == ERROR_SUCCESS) {
            Error = RegSaveKeyExW(DefaultKey, HiveFile, NULL, REG_STANDARD_FORMAT);
            RegCloseKey(DefaultKey);
        }

        if (Error != ERROR_SUCCESS) {
            Log("saving the hive of the default user in %ls: error %ld", HiveFile, Error);
            Result = FALSE;

        } else {
            SetFileAttributesW(HiveFile, FILE_ATTRIBUTE_HIDDEN);
        }
    }

    if (!CopySystemProfile(TRUE)) {
        Log("CopySystemProfile: error %lu", GetLastError());
        Result = FALSE;
    }

    if (Result) {
        Log("the user profiles are set up");
    }

    return Result;
}

static
BOOL
SetValue (
    IN PCWSTR KeyName,
    IN PCWSTR ValueName,
    IN DWORD Type,
    IN CONST VOID *Data,
    IN DWORD Length
    )
{
    HKEY Key;
    LONG Error;

    Error = RegOpenKeyExW(HKEY_LOCAL_MACHINE, KeyName, 0, KEY_SET_VALUE, &Key);
    if (Error == ERROR_SUCCESS) {
        Error = RegSetValueExW(Key, ValueName, 0, Type, (CONST BYTE *)Data, Length);
        RegCloseKey(Key);
    }

    if (Error != ERROR_SUCCESS) {
        Log("%ws, %ws: error %ld", KeyName, ValueName, Error);
        return FALSE;
    }

    return TRUE;
}

static
BOOL
EndSetup (
    VOID
    )

/*++

Routine Description:

    This function marks setup done in the SYSTEM hive: the values GUI setup
    writes when it ends.

--*/

{
    static const WCHAR BootExecute[] = L"autocheck autochk *\0";
    static const WCHAR ProductType[] = L"WinNT";
    DWORD Zero = 0;
    BOOL Result = TRUE;

    Result &= SetValue(L"SYSTEM\\CurrentControlSet\\Control\\ProductOptions", L"ProductType",
                       REG_SZ, ProductType, sizeof(ProductType));

    Result &= SetValue(L"SYSTEM\\CurrentControlSet\\Control\\Session Manager", L"BootExecute",
                       REG_MULTI_SZ, BootExecute, sizeof(BootExecute));

    Result &= SetValue(L"SYSTEM\\Setup", L"CmdLine", REG_SZ, L"", sizeof(WCHAR));
    Result &= SetValue(L"SYSTEM\\Setup", L"RestartSetup", REG_DWORD, &Zero, sizeof(Zero));
    Result &= SetValue(L"SYSTEM\\Setup", L"SetupType", REG_DWORD, &Zero, sizeof(Zero));
    Result &= SetValue(L"SYSTEM\\Setup", L"SystemSetupInProgress", REG_DWORD, &Zero, sizeof(Zero));
    if (Result) {
        Log("setup is done in the registry");
    }

    return Result;
}

int
WINAPI
WinMain (
    HINSTANCE Instance,
    HINSTANCE PreviousInstance,
    PSTR AnsiCommandLine,
    int Show
    )
{
    WCHAR CommandLineBuffer[256];
    PWSTR CommandLine = CommandLineBuffer;
    WCHAR LogName[MAX_PATH];
    WCHAR ComputerName[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD Length = MAX_COMPUTERNAME_LENGTH + 1;
    BOOL Result;

    UNREFERENCED_PARAMETER(Instance);
    UNREFERENCED_PARAMETER(PreviousInstance);
    UNREFERENCED_PARAMETER(Show);

    CommandLineBuffer[0] = 0;
    MultiByteToWideChar(CP_ACP, 0, AnsiCommandLine, -1, CommandLineBuffer, 256);
    CommandLineBuffer[255] = 0;

    if (GetWindowsDirectoryW(LogName, MAX_PATH - 16)) {
        wcscat(LogName, L"\\pixpsetup.log");
        LogFile = CreateFileW(LogName, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
    }

    Log("pixpsetup %ws", CommandLine);
    while (*CommandLine == L' ') {
        CommandLine += 1;
    }

    //
    // Its argument is the first word: as the prefix of the command of GUI
    // setup (SetupCmdlinePrepend of txtsetup.sif) it is followed by that
    // command, "setup -newsetup", which is left.
    //

    {
        PWSTR End = CommandLine;

        while (*End != 0 && *End != L' ') {
            End += 1;
        }

        *End = 0;
    }

    if (!GetComputerNameW(ComputerName, &Length)) {
        Log("the name of the computer: error %lu", GetLastError());
        wcscpy(ComputerName, L"MACHINENAME");
    }

    Result = WaitForSam();
    Log("the SAM service has started");
    InstallAssemblies();

    //
    // "/asms" alone: the assemblies of the installation source installed again
    // on a system that is set up (a boot with setup in progress and this the
    // setup command), and nothing else.
    //

    if (_wcsicmp(CommandLine, L"/asms") == 0) {
        EndSetup();
        Log("done");
        if (LogFile != INVALID_HANDLE_VALUE) {
            CloseHandle(LogFile);
        }

        return 0;
    }

    Result = InitializeUserProfiles() && Result;
    Result = Result && SetDomains(ComputerName);
    if (Result && *CommandLine != 0) {
        Result = CreateUser(CommandLine);
    }

    //
    // Setup ends whatever became of the accounts: a system that comes up
    // can be looked at, one that restarts setup for ever cannot.
    //

    EndSetup();
    Log(Result ? "done" : "done, with errors");
    if (LogFile != INVALID_HANDLE_VALUE) {
        CloseHandle(LogFile);
    }

    return Result ? 0 : 1;
}
