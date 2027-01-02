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
      - makes the activation context of its manifest the default of the process
        (SideBySideCreateSyssetupContext of copy.c), for the DLLs it registers;
      - names the account domain after the computer (SetAccountsDomainSid of
        syssetup\security.c);
      - puts the computer in the workgroup WORKGROUP (the network setup's
        default, NetpSetLsaPrimaryDomain);
      - makes the directories of the user profiles (InitializeProfiles and
        CopySystemProfile of userenv.dll), saves the hive of the
        default user, and registers the DLLs syssetup.inf names
        (RegisterOleControls of ctls.c), installs the device setup
        classes (InstallPnpClassInstallers of syspnp.c) and the devices the
        Plug and Play service names (InstallPnpDevices), with the policy
        for unsigned files set to ignore, makes the Start menu (the groups
        and items of syssetup.inf, CreateStartMenuItems of strtmenu.c, and
        the ProfileItems of the INFs and optional components setup
        installs, for the programs that are on the disk), and runs the
        commands of the source's $OEM$\CMDLINES.TXT
        (ExecutePreinstallCommands of preinst.c);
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
#include <wincrypt.h>
#include <setupapi.h>
#include <regstr.h>
#include <sxsapi.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

//
// The directory of the platform in the installation source (I386 on a CD of
// XP for x86): arm on a card of the 32-bit port, arm64 of the 64-bit one, the
// name setupapi gives the source disks of ARM64 (DISTR_INF_SRCDISK_SUFFIX_ARM64).
//

#if defined(_ARM64_)
#define PLATFORM_DIRECTORY L"arm64"
#elif defined(_RISCV64_)
#define PLATFORM_DIRECTORY L"riscv64"
#else
#define PLATFORM_DIRECTORY L"arm"
#endif

static HANDLE LogFile = INVALID_HANDLE_VALUE;

static
VOID
Log (
    IN PCSTR Format,
    ...
    )
{
    static DWORD Start;
    static BOOL Started;
    CHAR Line[512];
    DWORD Written;
    ULONG Length;
    va_list Arguments;

    //
    // Each line with the seconds since the first one: where the time of the
    // pass goes.
    //

    if (!Started) {
        Start = GetTickCount();
        Started = TRUE;
    }

    Length = sprintf(Line, "[%4lu] ", (GetTickCount() - Start) / 1000);
    va_start(Arguments, Format);
    _vsnprintf(Line + Length, sizeof(Line) - 3 - Length, Format, Arguments);
    va_end(Arguments);
    Line[sizeof(Line) - 3] = 0;
    strcat(Line, "\r\n");
    if (LogFile != INVALID_HANDLE_VALUE) {
        WriteFile(LogFile, Line, strlen(Line), &Written, NULL);
        FlushFileBuffers(LogFile);
    }

    DbgPrint("PIXPSETUP: %s", Line);
}

//
// The window of the setup pass. The pass takes a quarter of an hour and
// more, and with nothing on the screen but the background of the desktop it
// looked as if it had stopped: a window says that setup is at work, names
// the step and what the step is busy with (the file it registers or copies,
// the device it installs) and has a bar for how far the pass has come. The
// bar is drawn here, not a control of the common controls: their assembly
// is one of the things the pass installs.
//

#define STATUS_WIDTH    470
#define STATUS_HEIGHT   132
#define STATUS_MARGIN   14

static HWND StatusWindow;
static CRITICAL_SECTION StatusLock;
static BOOL StatusStarted;
static WCHAR StatusStep[128];
static WCHAR StatusItem[MAX_PATH];
static ULONG StatusPercent;
static ULONG StatusBase;
static ULONG StatusSpan;
static ULONG StatusItems;
static ULONG StatusDone;

static
LRESULT
CALLBACK
StatusWindowProc (
    HWND Window,
    UINT Message,
    WPARAM WParam,
    LPARAM LParam
    )
{
    static const WCHAR Head[] = L"Please wait while Setup finishes installing Windows XP. "
                                L"This can take 15 minutes or more; the computer restarts when it is done.";
    PAINTSTRUCT Paint;
    WCHAR Step[128];
    WCHAR Item[MAX_PATH];
    ULONG Percent;
    RECT Rect;
    RECT Fill;
    HDC Dc;

    switch (Message) {
    case WM_PAINT:
        EnterCriticalSection(&StatusLock);
        wcscpy(Step, StatusStep);
        wcscpy(Item, StatusItem);
        Percent = StatusPercent;
        LeaveCriticalSection(&StatusLock);
        Dc = BeginPaint(Window, &Paint);
        SelectObject(Dc, GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(Dc, TRANSPARENT);
        SetTextColor(Dc, GetSysColor(COLOR_BTNTEXT));
        SetRect(&Rect, STATUS_MARGIN, 12, STATUS_WIDTH - STATUS_MARGIN, 44);
        DrawTextW(Dc, Head, -1, &Rect, DT_WORDBREAK | DT_NOPREFIX);
        SetRect(&Rect, STATUS_MARGIN, 54, STATUS_WIDTH - STATUS_MARGIN, 70);
        DrawTextW(Dc, Step, -1, &Rect, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SetRect(&Rect, STATUS_MARGIN, 72, STATUS_WIDTH - STATUS_MARGIN, 88);
        DrawTextW(Dc, Item, -1, &Rect, DT_SINGLELINE | DT_PATH_ELLIPSIS | DT_NOPREFIX);
        SetRect(&Rect, STATUS_MARGIN, 98, STATUS_WIDTH - STATUS_MARGIN, 118);
        DrawEdge(Dc, &Rect, EDGE_SUNKEN, BF_RECT | BF_ADJUST);
        FillRect(Dc, &Rect, (HBRUSH)(COLOR_WINDOW + 1));
        Fill = Rect;
        Fill.right = Rect.left + (Rect.right - Rect.left) * (Percent > 100 ? 100 : Percent) / 100;
        FillRect(Dc, &Fill, (HBRUSH)(COLOR_HIGHLIGHT + 1));
        EndPaint(Window, &Paint);
        return 0;

    case WM_CLOSE:

        //
        // It closes with the pass, not before.
        //

        return 0;
    }

    return DefWindowProcW(Window, Message, WParam, LParam);
}

static
DWORD
WINAPI
StatusThread (
    PVOID Parameter
    )
{
    WNDCLASSW Class;
    MSG Message;
    RECT Rect;

    RtlZeroMemory(&Class, sizeof(Class));
    Class.lpfnWndProc = StatusWindowProc;
    Class.hInstance = GetModuleHandleW(NULL);
    Class.hCursor = LoadCursorW(NULL, (PCWSTR)IDC_APPSTARTING);
    Class.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    Class.lpszClassName = L"PixpSetupStatus";
    if (RegisterClassW(&Class) != 0) {
        SetRect(&Rect, 0, 0, STATUS_WIDTH, STATUS_HEIGHT);
        AdjustWindowRectEx(&Rect, WS_POPUP | WS_CAPTION, FALSE, WS_EX_DLGMODALFRAME);
        StatusWindow = CreateWindowExW(WS_EX_DLGMODALFRAME,
                                       Class.lpszClassName,
                                       L"Windows XP Professional Setup",
                                       WS_POPUP | WS_CAPTION,
                                       (GetSystemMetrics(SM_CXSCREEN) - (Rect.right - Rect.left)) / 2,
                                       (GetSystemMetrics(SM_CYSCREEN) - (Rect.bottom - Rect.top)) / 2,
                                       Rect.right - Rect.left,
                                       Rect.bottom - Rect.top,
                                       NULL,
                                       NULL,
                                       Class.hInstance,
                                       NULL);
    }

    if (StatusWindow != NULL) {
        ShowWindow(StatusWindow, SW_SHOW);
        UpdateWindow(StatusWindow);
    }

    SetEvent((HANDLE)Parameter);
    if (StatusWindow == NULL) {
        return GetLastError();
    }

    while (GetMessageW(&Message, NULL, 0, 0) > 0) {
        TranslateMessage(&Message);
        DispatchMessageW(&Message);
    }

    return 0;
}

static
VOID
StatusStart (
    VOID
    )

/*++

Routine Description:

    This function shows the window of the setup pass, on a thread of its
    own that answers its messages while the pass is at work.

--*/

{
    HANDLE Ready;
    HANDLE Thread;
    DWORD ThreadId;

    InitializeCriticalSection(&StatusLock);
    StatusStarted = TRUE;
    Ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    Thread = CreateThread(NULL, 0, StatusThread, Ready, 0, &ThreadId);
    if (Thread == NULL) {
        Log("the window of setup: no thread, error %lu", GetLastError());

    } else {
        WaitForSingleObject(Ready, 15000);
        CloseHandle(Thread);
        if (StatusWindow == NULL) {
            Log("the window of setup is not there");
        }
    }

    if (Ready != NULL) {
        CloseHandle(Ready);
    }
}

static
VOID
StatusRedraw (
    VOID
    )
{
    RECT Rect;

    if (StatusWindow != NULL) {
        SetRect(&Rect, 0, 50, STATUS_WIDTH, STATUS_HEIGHT);
        InvalidateRect(StatusWindow, &Rect, TRUE);
    }
}

static
VOID
StatusBegin (
    IN PCWSTR Step,
    IN ULONG Base,
    IN ULONG Span,
    IN ULONG Items
    )

/*++

Routine Description:

    This function begins a step of the pass: its name in the window, the
    bar at Base percent, and Span percent of the bar for the Items the step
    expects to do (StatusAdvance for each; none: the bar stays at Base).

--*/

{
    if (!StatusStarted) {
        return;
    }

    EnterCriticalSection(&StatusLock);
    wcsncpy(StatusStep, Step, 127);
    StatusStep[127] = 0;
    StatusItem[0] = 0;
    StatusBase = Base;
    StatusSpan = Span;
    StatusItems = Items;
    StatusDone = 0;
    StatusPercent = Base;
    LeaveCriticalSection(&StatusLock);
    StatusRedraw();
}

static
VOID
StatusName (
    IN PCWSTR Item
    )
{
    if (!StatusStarted) {
        return;
    }

    EnterCriticalSection(&StatusLock);
    wcsncpy(StatusItem, Item != NULL ? Item : L"", MAX_PATH - 1);
    StatusItem[MAX_PATH - 1] = 0;
    LeaveCriticalSection(&StatusLock);
    StatusRedraw();
}

static
VOID
StatusAdvance (
    VOID
    )
{
    if (!StatusStarted) {
        return;
    }

    EnterCriticalSection(&StatusLock);
    StatusDone += 1;
    if (StatusItems != 0) {
        StatusPercent = StatusBase + StatusSpan * (StatusDone > StatusItems ? StatusItems : StatusDone) / StatusItems;
    }

    LeaveCriticalSection(&StatusLock);
    StatusRedraw();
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

    wcscat(Root, L"\\" PLATFORM_DIRECTORY L"\\asms");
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

static
VOID
CreateSetupContext (
    VOID
    )

/*++

Routine Description:

    This function gives the process the activation context of its manifest
    as its default, once the assemblies are installed, as GUI setup does
    (SideBySideCreateSyssetupContext of syssetup\copy.c, from
    syssetup.manifest): the DLLs registered here in the process need GDI+
    (shimgvw.dll imports gdiplus.dll, which webvw.dll uses to make Bliss.bmp
    of the default wallpaper) and the common controls of version 6, and the
    context of the System Compatible assembly that gives every process GDI+
    is made for the processes that start after the assemblies are there.

--*/

{
    ACTCTXW Params;
    WCHAR Module[MAX_PATH];
    HANDLE Context;

    if (GetModuleFileNameW(NULL, Module, MAX_PATH) == 0) {
        Log("the context of setup: its file name, error %lu", GetLastError());
        return;
    }

    RtlZeroMemory(&Params, sizeof(Params));
    Params.cbSize = sizeof(Params);
    Params.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_SET_PROCESS_DEFAULT;
    Params.lpResourceName = SXS_MANIFEST_RESOURCE_ID;
    Params.lpSource = Module;

    //
    // A context set as the process default is not returned: the handle is
    // NULL on success, INVALID_HANDLE_VALUE on failure.
    //

    Context = CreateActCtxW(&Params);
    if (Context == INVALID_HANDLE_VALUE) {
        Log("the context of setup (common controls 6.0, GDI+): error %lu", GetLastError());
    } else {
        Log("the context of setup: common controls 6.0 and GDI+");
    }

    //
    // The search path the DLLs registered here are loaded by: gpedit.dll
    // needs framedyn.dll of System32\Wbem, which the Path of the system
    // (Session Manager\Environment) names.
    //

    if (GetEnvironmentVariableW(L"PATH", Module, MAX_PATH) != 0) {
        Log("PATH: %ls", Module);
    }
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

    if (Notification == SPFILENOTIFY_STARTREGISTRATION) {
        StatusName(Status->FileName);
    }

    if (Notification == SPFILENOTIFY_ENDREGISTRATION) {
        StatusAdvance();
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

//
// The sections of syssetup.inf registered, in GUI setup's order (syssetup.c):
// the first two early, RegistrationPhase2 once the INFs of [Infs.Always] are
// installed (webvw.dll there makes Bliss.bmp of the default.jpg that
// shl_img.inf, one of them, copies).
//

static CONST PCWSTR EarlyRegistration[] = { L"RegistrationPhase1", L"RegistrationCrypto" };
static CONST PCWSTR LateRegistration[] = { L"RegistrationPhase2" };

static
VOID
RegisterOleControls (
    IN CONST PCWSTR *Sections,
    IN ULONG Count
    )

/*++

Routine Description:

    This function registers the DLLs of the system as GUI setup does
    (RegisterOleControls of syssetup\ctls.c): the files the RegisterDlls
    lines of the given sections of syssetup.inf name, each loaded and its
    DllRegisterServer or DllInstall called by the setup API. A file the
    disk lacks or that does not register is no failure of setup, there as
    here; it is logged.

--*/

{
    HINF Inf;
    ULONG Index;

    Inf = SetupOpenInfFileW(L"syssetup.inf", NULL, INF_STYLE_WIN4, NULL);
    if (Inf == INVALID_HANDLE_VALUE) {
        Log("syssetup.inf: error %lu", GetLastError());
        return;
    }

    for (Index = 0; Index < Count; Index += 1) {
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

//
// The Start menu.
//

#define PIXP_CSIDL_PROGRAMS         0x0002
#define PIXP_CSIDL_COMMON_PROGRAMS  0x0017

typedef BOOL (WINAPI *PCREATE_GROUP_EX)(PCWSTR Group, BOOL Common, PCWSTR ResourceFile, UINT ResourceId);
typedef BOOL (WINAPI *PCREATE_LINK_FILE_EX)(INT Csidl, PCWSTR SubDirectory, PCWSTR Name, PCWSTR CommandLine,
                                            PCWSTR IconPath, INT IconIndex, PCWSTR WorkingDirectory, WORD HotKey,
                                            INT ShowCmd, PCWSTR Description, PCWSTR ResourceFile, UINT ResourceId);

static PCREATE_GROUP_EX CreateGroupEx;
static PCREATE_LINK_FILE_EX CreateLinkFileEx;
static ULONG MenuItemsMade;
static ULONG MenuItemsSkipped;

static
PCWSTR
InfField (
    IN PINFCONTEXT Context,
    IN DWORD Field,
    OUT PWSTR Buffer,
    IN DWORD Size
    )

/*++

Routine Description:

    This function returns a field of a line of an INF, or NULL when the
    line has no such field (pSetupGetField of the setup API, which is not
    exported to programs).

--*/

{
    if (!SetupGetStringFieldW(Context, Field, Buffer, Size, NULL)) {
        return NULL;
    }

    return Buffer;
}

static
VOID
AddItemsToGroup (
    IN HINF Inf,
    IN PCWSTR GroupDescription OPTIONAL,
    IN PCWSTR SectionName,
    IN BOOL CommonGroup
    )

/*++

Routine Description:

    This function makes the items of a group of the Start menu: the lines
    of a section of syssetup.inf,

        description = binary,commandline,iconfile,iconnum,infotip,resDLL,resID

    each a shortcut if the binary is found on the path (or none is named).
    It is AddItemsToGroup of syssetup\strtmenu.c.

--*/

{
    INFCONTEXT Context;
    LONG Count;
    LONG Index;
    WCHAR DescriptionBuffer[MAX_PATH];
    WCHAR BinaryBuffer[MAX_PATH];
    WCHAR CommandBuffer[1024];
    WCHAR IconBuffer[MAX_PATH];
    WCHAR NumberBuffer[32];
    WCHAR TipBuffer[MAX_PATH];
    WCHAR ResourceBuffer[MAX_PATH];
    PCWSTR Description;
    PCWSTR Binary;
    PCWSTR Command;
    PCWSTR Icon;
    PCWSTR Number;
    PCWSTR Tip;
    PCWSTR Resource;
    INT ResourceId;
    WCHAR Dummy;
    PWSTR FilePart;

    Count = SetupGetLineCountW(Inf, SectionName);
    for (Index = 0; Index < Count; Index += 1) {
        if (!SetupGetLineByIndexW(Inf, SectionName, (DWORD)Index, &Context)) {
            continue;
        }

        Description = InfField(&Context, 0, DescriptionBuffer, MAX_PATH);
        Binary = InfField(&Context, 1, BinaryBuffer, MAX_PATH);
        Command = InfField(&Context, 2, CommandBuffer, 1024);
        Icon = InfField(&Context, 3, IconBuffer, MAX_PATH);
        Number = InfField(&Context, 4, NumberBuffer, 32);
        Tip = InfField(&Context, 5, TipBuffer, MAX_PATH);
        Resource = InfField(&Context, 6, ResourceBuffer, MAX_PATH);
        ResourceId = 0;
        SetupGetIntField(&Context, 7, &ResourceId);
        if (Description == NULL || Command == NULL) {
            continue;
        }

        if (Icon == NULL) {
            Icon = L"";
        }

        if (Binary != NULL && *Binary != 0 && SearchPathW(NULL, Binary, NULL, 0, &Dummy, &FilePart) == 0) {
            Log("Start menu: no \"%ls\" (%ls is not there)", Description, Binary);
            MenuItemsSkipped += 1;
            continue;
        }

        if (CreateLinkFileEx(CommonGroup ? PIXP_CSIDL_COMMON_PROGRAMS : PIXP_CSIDL_PROGRAMS,
                             GroupDescription,
                             Description,
                             Command,
                             Icon,
                             (Number != NULL && *Number != 0) ? (INT)wcstoul(Number, NULL, 10) : 0,
                             NULL,
                             0,
                             SW_SHOWNORMAL,
                             Tip,
                             (Resource != NULL && Resource[0] != 0) ? Resource : NULL,
                             (Resource != NULL && Resource[0] != 0) ? (UINT)ResourceId : 0)) {

            MenuItemsMade += 1;

        } else {
            Log("Start menu: \"%ls\" was not made, error %lu", Description, GetLastError());
        }
    }

    return;
}

static
VOID
CreateStartMenuItems (
    IN HINF Inf
    )

/*++

Routine Description:

    This function makes the groups of the Start menu that syssetup.inf
    lists ([StartMenuGroups]: identifier = description,common,resDLL,resID)
    and the items of each (the section of its identifier), then the items
    of the menu itself ([StartMenuItems]). It is DoMenuGroupsAndItems of
    syssetup\strtmenu.c for a new installation. A group that is not common
    is made in the profile setup runs with, which becomes that of the
    default user.

--*/

{
    INFCONTEXT Context;
    WCHAR Id[MAX_PATH];
    WCHAR Description[MAX_PATH];
    WCHAR Attribute[32];
    WCHAR ResourceBuffer[MAX_PATH];
    PCWSTR Resource;
    INT ResourceId;
    BOOL Common;

    if (!SetupFindFirstLineW(Inf, L"StartMenuGroups", NULL, &Context)) {
        Log("syssetup.inf has no [StartMenuGroups]");
        return;
    }

    do {
        if (InfField(&Context, 0, Id, MAX_PATH) == NULL ||
            InfField(&Context, 1, Description, MAX_PATH) == NULL ||
            InfField(&Context, 2, Attribute, 32) == NULL) {

            continue;
        }

        Common = (_wtoi(Attribute) != 0);
        Resource = InfField(&Context, 3, ResourceBuffer, MAX_PATH);
        ResourceId = 0;
        SetupGetIntField(&Context, 4, &ResourceId);
        if (!CreateGroupEx(Description,
                           Common,
                           (Resource != NULL && Resource[0] != 0) ? Resource : NULL,
                           (Resource != NULL && Resource[0] != 0) ? (UINT)ResourceId : 0)) {

            Log("Start menu: the group \"%ls\" was not made, error %lu", Description, GetLastError());
        }

        AddItemsToGroup(Inf, Description, Id, Common);
    } while (SetupFindNextLine(&Context, &Context));

    AddItemsToGroup(Inf, NULL, L"StartMenuItems", FALSE);
    return;
}

static
BOOL
ProfileItemProgramIsThere (
    IN HINF Inf,
    IN PCWSTR Item,
    OUT PBOOL IsLink,
    OUT PWSTR Program
    )

/*++

Routine Description:

    This function tells whether the program a ProfileItems section of an
    INF makes a shortcut to is on the disk. Its CmdLine line is
    "dirid,subdirectory,file and arguments"; a section without one makes
    or deletes a group, or deletes an item.

Arguments:

    IsLink - Set to whether the section makes a shortcut.

    Program - Receives the path of the program looked for (MAX_PATH * 2).

Return Value:

    FALSE if the section makes a shortcut to a file that is not there.
    TRUE otherwise, and when the directory of the line is one this
    function does not know.

--*/

{
    INFCONTEXT Context;
    INT DirId;
    WCHAR SubDirectory[MAX_PATH];
    WCHAR File[MAX_PATH];
    WCHAR Path[MAX_PATH * 2];
    PWSTR Name;
    PWSTR End;
    typedef BOOL (WINAPI *PGET_SPECIAL_FOLDER_PATH)(HWND Owner, PWSTR Path, INT Folder, BOOL Create);
    PGET_SPECIAL_FOLDER_PATH GetSpecialFolderPath;
    HMODULE Shell;
    BOOL Found;

    *IsLink = FALSE;
    Program[0] = 0;
    if (!SetupFindFirstLineW(Inf, Item, L"CmdLine", &Context)) {
        return TRUE;
    }

    *IsLink = TRUE;
    if (!SetupGetIntField(&Context, 1, &DirId) ||
        InfField(&Context, 3, File, MAX_PATH) == NULL) {

        return TRUE;
    }

    if (InfField(&Context, 2, SubDirectory, MAX_PATH) == NULL) {
        SubDirectory[0] = 0;
    }

    switch (DirId) {
    case 10:
        GetWindowsDirectoryW(Path, MAX_PATH);
        break;

    case 11:
        GetSystemDirectoryW(Path, MAX_PATH);
        break;

    case 24:
        GetWindowsDirectoryW(Path, MAX_PATH);
        Path[2] = 0;
        break;

    default:

        //
        // (a folder of the shell: 16384 and its number there, Program
        // Files 16422, asked of the shell as the setup API asks it)
        //

        if (DirId < 16384) {
            return TRUE;
        }

        Shell = LoadLibraryW(L"shell32.dll");
        if (Shell == NULL) {
            return TRUE;
        }

        GetSpecialFolderPath = (PGET_SPECIAL_FOLDER_PATH)GetProcAddress(Shell, "SHGetSpecialFolderPathW");
        Path[0] = 0;
        Found = GetSpecialFolderPath != NULL && GetSpecialFolderPath(NULL, Path, DirId - 16384, FALSE) && Path[0] != 0;
        FreeLibrary(Shell);

        //
        // (a folder that is not there has no program in it: Program
        // Files, until something is installed there)
        //

        if (!Found) {
            swprintf(Program, L"the shell folder %d", DirId - 16384);
            return FALSE;
        }

        break;
    }

    //
    // The file is the first word of the field, or what its quotes hold.
    //

    Name = File;
    while (*Name == L' ') {
        Name += 1;
    }

    if (*Name == L'"') {
        Name += 1;
        End = wcschr(Name, L'"');

    } else {
        End = wcschr(Name, L' ');
    }

    if (End != NULL) {
        *End = 0;
    }

    if (SubDirectory[0] != 0) {
        wcscat(Path, L"\\");
        wcscat(Path, SubDirectory);
    }

    wcscat(Path, L"\\");
    wcscat(Path, Name);
    if (ExpandEnvironmentStringsW(Path, Program, MAX_PATH * 2) == 0) {
        wcscpy(Program, Path);
    }

    return GetFileAttributesW(Program) != INVALID_FILE_ATTRIBUTES;
}

static
UINT
CALLBACK
ComponentCopyCallback (
    IN PVOID Context,
    IN UINT Notification,
    IN UINT_PTR Param1,
    IN UINT_PTR Param2
    )

/*++

Routine Description:

    This function is the callback of the file queue of a component: the
    default one, without its dialogs. A file the source lacks, or one that
    cannot be copied, is skipped: the port does not build every file yet.

--*/

{
    PFILEPATHS_W Paths;
    PSOURCE_MEDIA_W Media;
    WCHAR SourceFile[MAX_PATH * 2];
    UINT Result;
    DWORD Error;

    if (Notification == SPFILENOTIFY_STARTCOPY) {
        StatusName(((PFILEPATHS_W)Param1)->Target);
    }

    switch (Notification) {
    case SPFILENOTIFY_NEEDMEDIA:

        //
        // (the queue asks for the medium of the first file it copies, and
        // of each file it does not find: the source is a directory of the
        // disk, so the file is there or it is not)
        //

        Media = (PSOURCE_MEDIA_W)Param1;
        if (Media->SourcePath != NULL && Media->SourceFile != NULL &&
            wcslen(Media->SourcePath) + wcslen(Media->SourceFile) + 2 < MAX_PATH * 2) {

            wcscpy(SourceFile, Media->SourcePath);
            wcscat(SourceFile, L"\\");
            wcscat(SourceFile, Media->SourceFile);
            if (GetFileAttributesW(SourceFile) != INVALID_FILE_ATTRIBUTES) {
                return FILEOP_DOIT;
            }
        }

        Log("component file %ls is not on the source", Media->SourceFile != NULL ? Media->SourceFile : L"?");
        return FILEOP_SKIP;

    case SPFILENOTIFY_COPYERROR:
    case SPFILENOTIFY_RENAMEERROR:
    case SPFILENOTIFY_DELETEERROR:
        Paths = (PFILEPATHS_W)Param1;
        Log("component file %ls: error %lu", Paths->Target != NULL ? Paths->Target : L"?", Paths->Win32Error);
        return FILEOP_SKIP;

    //
    // (the steps the default callback only shows progress of: every file
    // of the queue is to be done)
    //

    case SPFILENOTIFY_STARTQUEUE:
    case SPFILENOTIFY_STARTSUBQUEUE:
        return TRUE;

    case SPFILENOTIFY_STARTCOPY:
    case SPFILENOTIFY_STARTDELETE:
    case SPFILENOTIFY_STARTRENAME:
    case SPFILENOTIFY_STARTBACKUP:
        return FILEOP_DOIT;
    }

    //
    // (the default callback has no window to ask in: where it gives up on
    // a file, the file is skipped and the rest of the queue goes on)
    //

    Result = SetupDefaultQueueCallbackW(Context, Notification, Param1, Param2);
    if (Result == FILEOP_ABORT) {
        Error = GetLastError();
        switch (Notification) {
        case SPFILENOTIFY_STARTCOPY:
        case SPFILENOTIFY_STARTDELETE:
        case SPFILENOTIFY_STARTRENAME:
            Paths = (PFILEPATHS_W)Param1;
            Log("component file %ls: notification %x given up, error %lu", Paths->Target != NULL ? Paths->Target : L"?", Notification, Error);
            return FILEOP_SKIP;

        case SPFILENOTIFY_STARTQUEUE:
        case SPFILENOTIFY_STARTSUBQUEUE:
        case SPFILENOTIFY_TARGETEXISTS:
        case SPFILENOTIFY_TARGETNEWER:
        case SPFILENOTIFY_LANGMISMATCH:
        case SPFILENOTIFY_QUEUESCAN:
            Log("component files: notification %x given up, error %lu", Notification, Error);
            return TRUE;
        }
    }

    return Result;
}

//
// The device installation of GUI setup (syssetup\syspnp.c, InstallPnpDevices).
// In a boot in which setup is in progress the Plug and Play service installs
// no device itself: it waits for setup to make a named pipe, writes the
// instance of each device that needs installation into it, in batches each
// ended by an empty name, and goes on to the next batch, after it has
// enumerated the devices again, when setup signals that it has done one
// (umpnpmgr\revent.c, ThreadProc_GuiSetupDeviceInstall: two passes, as
// setup has two). Setup, a program with a window station, installs each
// device; the service, which has none, refuses whatever is not signed.
//

#define PNP_NEW_HW_PIPE             L"\\\\.\\pipe\\PNP_New_HW_Found"
#define PNP_CREATE_PIPE_EVENT       L"PNP_Create_Pipe_Event"
#define PNP_BATCH_PROCESSED_EVENT   L"PNP_Batch_Processed_Event"
#define PNP_PIPE_TIMEOUT            60000
#define PNP_CONNECT_TIMEOUT         (2 * 60 * 1000)
#define PNP_READ_TIMEOUT            (10 * 60 * 1000)
#define PNP_DEVICE_TIMEOUT          (5 * 60 * 1000)
#define PNP_DEVICE_ID_LENGTH        200

typedef VOID (WINAPI *PSETUP_GET_REAL_SYSTEM_TIME)(LPSYSTEMTIME);

typedef VOID (WINAPI *PSETUP_MODIFY_GLOBAL_FLAGS)(DWORD, DWORD);

#define PIXP_PSPGF_NO_VERIFY_INF 0x00000010

typedef DWORD (WINAPI *PSCE_SETUP_SYSTEM_BY_INF_NAME)(PWSTR, PCWSTR, DWORD, UINT, PVOID, PVOID);

static
VOID
InstallSecurity (
    VOID
    )

/*++

Routine Description:

    This function gives the installation its security, as setup does
    (pSetupInstallSecurity of syssetup\syssec.c): the security
    configuration client makes the security database
    (security\Database\secedit.sdb) of the template of a workstation,
    defltwk.inf, and applies its security of files and of registry keys.
    The database is what later calls refer to: the setup API asks the same
    client to set the security an INF gives a file it copies, and fails the
    whole INF where that cannot be done (shl_img.inf, for the picture of
    the guest account, after which its wallpapers were never copied).

--*/

{
    PSCE_SETUP_SYSTEM_BY_INF_NAME SceSystem;
    WCHAR LogPath[MAX_PATH];
    HMODULE Dll;
    DWORD Error;

    Dll = LoadLibraryW(L"scecli.dll");
    SceSystem = Dll != NULL ? (PSCE_SETUP_SYSTEM_BY_INF_NAME)GetProcAddress(Dll, "SceSetupSystemByInfName") : NULL;
    if (SceSystem == NULL) {
        Log("the security of the installation: scecli.dll, error %lu", GetLastError());
        return;
    }

    GetWindowsDirectoryW(LogPath, MAX_PATH - 32);
    wcscat(LogPath, L"\\security\\logs\\scesetup.log");

    //
    // (AREA_FILE_SECURITY | AREA_REGISTRY_SECURITY, SCESETUP_CONFIGURE_SECURITY)
    //

    Error = SceSystem(L"defltwk.inf", LogPath, 0x0040 | 0x0020, 0, NULL, NULL);
    Log("the security of the installation (defltwk.inf): status %lu", Error);
    FreeLibrary(Dll);
    return;
}

static
VOID
SetTimeCorrectionLimits (
    VOID
    )

/*++

Routine Description:

    This function lets the time service correct the clock by any amount,
    as it does on a member of a domain. The registration of w32time.dll
    gives a computer that stands alone a limit of 15 hours, which a machine
    with a clock that keeps the time while it is off stays within. The
    Raspberry Pi has no such clock: it starts at a time far from the right
    one, and the service would refuse every correction.

--*/

{
    DWORD Any = 0xFFFFFFFF;
    HKEY Key;
    LONG Error;

    Error = RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"System\\CurrentControlSet\\Services\\W32Time\\Config", 0, NULL, 0,
                            KEY_WRITE, NULL, &Key, NULL);

    if (Error == ERROR_SUCCESS) {
        RegSetValueExW(Key, L"MaxPosPhaseCorrection", 0, REG_DWORD, (PBYTE)&Any, sizeof(Any));
        Error = RegSetValueExW(Key, L"MaxNegPhaseCorrection", 0, REG_DWORD, (PBYTE)&Any, sizeof(Any));
        RegCloseKey(Key);
    }

    Log("the limits of the time service: status %ld", Error);
    return;
}

static
VOID
MakePnpSeed (
    VOID
    )

/*++

Routine Description:

    This function gives the installation its seed, as setup does (GetSeed
    of syssetup\crypto.c): a random number under System\WPA\PnP, with which
    the setup API tells the calls that set the signing policy from those
    that ask for it. The setup API reads the seed when it is loaded, and
    again when the flag that holds off the verification of INF files is
    taken away, which is how setup has it read the new one; so is it done
    here. Without a seed the number is zero, and any call whose stack
    happens to hold zeros sets the policy to what else lies there.

--*/

{
    PSETUP_MODIFY_GLOBAL_FLAGS ModifyGlobalFlags;
    HCRYPTPROV Provider;
    DWORD Seed = 0;
    DWORD Size;
    DWORD Type;
    HKEY Key;
    LONG Error;

    Error = RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"System\\WPA\\PnP", 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &Key, NULL);
    if (Error != ERROR_SUCCESS) {
        Log("the seed of the signing policy: error %ld", Error);
        return;
    }

    Size = sizeof(Seed);
    if (RegQueryValueExW(Key, L"seed", NULL, &Type, (PBYTE)&Seed, &Size) != ERROR_SUCCESS ||
        Type != REG_DWORD || Size != sizeof(Seed) || Seed == 0) {

        Seed = 0;
        if (CryptAcquireContextW(&Provider, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
            CryptGenRandom(Provider, sizeof(Seed), (PBYTE)&Seed);
            CryptReleaseContext(Provider, 0);
        }

        if (LOWORD(Seed) == 0 || HIWORD(Seed) == 0) {
            Seed ^= GetTickCount() | 0x00010001;
        }

        Error = RegSetValueExW(Key, L"seed", 0, REG_DWORD, (PBYTE)&Seed, sizeof(Seed));
        Log("the seed of the signing policy: made (status %ld)", Error);
    }

    RegCloseKey(Key);
    ModifyGlobalFlags = (PSETUP_MODIFY_GLOBAL_FLAGS)GetProcAddress(GetModuleHandleW(L"setupapi.dll"),
                                                                    "pSetupModifyGlobalFlags");

    if (ModifyGlobalFlags != NULL) {
        ModifyGlobalFlags(PIXP_PSPGF_NO_VERIFY_INF, PIXP_PSPGF_NO_VERIFY_INF);
        ModifyGlobalFlags(PIXP_PSPGF_NO_VERIFY_INF, 0);
    }

    return;
}


typedef struct _PNP_DEVICE_CONTEXT {
    HDEVINFO DeviceInfoSet;
    SP_DEVINFO_DATA DeviceInfoData;
    WCHAR DeviceId[PNP_DEVICE_ID_LENGTH];
} PNP_DEVICE_CONTEXT, *PPNP_DEVICE_CONTEXT;

static
VOID
SetCodeSigningPolicy (
    IN BOOL DriverSigning,
    IN BYTE NewPolicy
    )

/*++

Routine Description:

    This function sets the policy of the system for files that are not
    signed, of drivers or of the rest, as setup does for the DriverSigningPolicy
    and NonDriverSigningPolicy of an answer file (SetCodeSigningPolicy of
    syssetup\crypto.c): through the routine of the setup API that stores the
    value with its hash, given the seed of the installation. Where that
    routine could not store it (it needs a cryptographic provider for the
    hash), the value alone is written.

--*/

{
    PCWSTR KeyName = DriverSigning ? L"Software\\Microsoft\\Driver Signing" : L"Software\\Microsoft\\Non-Driver Signing";
    PSETUP_GET_REAL_SYSTEM_TIME GetRealSystemTime;
    SYSTEMTIME RealSystemTime;
    DWORD Seed = 0;
    DWORD Size;
    DWORD Type;
    DWORD Data = 0xFFFFFFFF;
    HKEY Key;
    LONG Error;

    Error = RegCreateKeyExW(HKEY_LOCAL_MACHINE, KeyName, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &Key, NULL);
    if (Error != ERROR_SUCCESS) {
        Log("the signing policy, %ls: error %ld", KeyName, Error);
        return;
    }

    RegCloseKey(Key);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"System\\WPA\\PnP", 0, KEY_READ, &Key) == ERROR_SUCCESS) {
        Size = sizeof(Seed);
        if (RegQueryValueExW(Key, L"seed", NULL, &Type, (PBYTE)&Seed, &Size) != ERROR_SUCCESS ||
            Type != REG_DWORD || Size != sizeof(Seed)) {

            Seed = 0;
        }

        RegCloseKey(Key);
    }

    GetRealSystemTime = (PSETUP_GET_REAL_SYSTEM_TIME)GetProcAddress(GetModuleHandleW(L"setupapi.dll"),
                                                                    "pSetupGetRealSystemTime");

    if (GetRealSystemTime != NULL) {
        ZeroMemory(&RealSystemTime, sizeof(RealSystemTime));
        RealSystemTime.wDayOfWeek = (WORD)(DriverSigning ? 4 : 0);
        RealSystemTime.wMinute = LOWORD(Seed);
        RealSystemTime.wYear = HIWORD(Seed);
        RealSystemTime.wMilliseconds = (WORD)(((WORD)NewPolicy) << 10);
        GetRealSystemTime(&RealSystemTime);
    }

    Error = RegOpenKeyExW(HKEY_LOCAL_MACHINE, KeyName, 0, KEY_READ | KEY_WRITE, &Key);
    if (Error == ERROR_SUCCESS) {
        Size = sizeof(Data);
        if (RegQueryValueExW(Key, L"Policy", NULL, &Type, (PBYTE)&Data, &Size) != ERROR_SUCCESS ||
            Type != REG_BINARY || Size < sizeof(BYTE) || *(PBYTE)&Data != NewPolicy) {

            Error = RegSetValueExW(Key, L"Policy", 0, REG_BINARY, &NewPolicy, sizeof(NewPolicy));
            Log("the signing policy, %ls: %u written (status %ld)", KeyName, NewPolicy, Error);

        } else {
            Log("the signing policy, %ls: %u", KeyName, NewPolicy);
        }

        RegCloseKey(Key);
    }

    return;
}

static
BOOL
ClassInstallerIsThere (
    IN CONST GUID *Class
    )

/*++

Routine Description:

    This function tells whether the installer of a device setup class, the
    DLL its Installer32 names, is among the files of the system. A class
    whose installer is not built (that of the network adapters, netcfgx.dll)
    has its devices left as they are: the setup API, asked to install one,
    stops at a box that says it could not load the installer.

--*/

{
    WCHAR Installer[MAX_PATH];
    WCHAR Path[MAX_PATH];
    PWSTR Comma;
    DWORD Size;
    DWORD Type;
    HKEY Key;
    LONG Error;

    Key = SetupDiOpenClassRegKey((LPGUID)Class, KEY_READ);
    if (Key == INVALID_HANDLE_VALUE) {
        return TRUE;
    }

    Size = sizeof(Installer) - sizeof(WCHAR);
    Error = RegQueryValueExW(Key, L"Installer32", NULL, &Type, (PBYTE)Installer, &Size);
    RegCloseKey(Key);
    if (Error != ERROR_SUCCESS || Type != REG_SZ) {
        return TRUE;
    }

    Installer[Size / sizeof(WCHAR)] = 0;
    Comma = wcschr(Installer, L',');
    if (Comma != NULL) {
        *Comma = 0;
    }

    return SearchPathW(NULL, Installer, L".dll", MAX_PATH, Path, NULL) != 0;
}

static
DWORD
WINAPI
InstallDeviceThread (
    IN PVOID Parameter
    )

/*++

Routine Description:

    This function installs one device the Plug and Play service named: the
    best of the drivers compatible with it, as setup installs a device it
    was told of (pInstallPnpEnumeratedDeviceThread of syspnp.c): the
    installers asked whether to, the files of the driver copied from the
    installation source (those it has), the co-installers registered, the
    interfaces and the device installed. A device no INF describes is left
    as it is.

--*/

{
    PPNP_DEVICE_CONTEXT Context = Parameter;
    HDEVINFO Set = Context->DeviceInfoSet;
    PSP_DEVINFO_DATA Device = &Context->DeviceInfoData;
    SP_DEVINSTALL_PARAMS_W Params;
    SP_DRVINFO_DATA_W Driver;
    HSPFILEQ Queue;
    PVOID QueueContext;
    SP_DRVINSTALL_PARAMS DriverParams;
    SP_DRVINFO_DETAIL_DATA_W Detail;
    WCHAR ClassName[LINE_LEN];
    GUID Class;
    GUID BestClass;
    DWORD BestRank;
    DWORD Index;
    DWORD Error;
    DWORD Scan = 0;

    Params.cbSize = sizeof(Params);
    if (!SetupDiGetDeviceInstallParamsW(Set, Device, &Params)) {
        Log("device %ls: its install parameters, error %lx", Context->DeviceId, GetLastError());
        return 1;
    }

    Params.Flags |= DI_QUIETINSTALL;
    SetupDiSetDeviceInstallParamsW(Set, Device, &Params);

    //
    // The class of the device: the one it has, or that of the best of the
    // drivers compatible with it. Its installer is called for every step
    // from here on: without it the device is left as it is.
    //

    Class = Device->ClassGuid;
    if (!SetupDiBuildDriverInfoList(Set, Device, SPDIT_COMPATDRIVER)) {
        Log("device %ls: the list of its drivers, error %lx", Context->DeviceId, GetLastError());
        return 1;
    }

    BestRank = 0xFFFFFFFF;
    Driver.cbSize = sizeof(Driver);
    for (Index = 0; SetupDiEnumDriverInfoW(Set, Device, SPDIT_COMPATDRIVER, Index, &Driver); Index += 1) {
        DriverParams.cbSize = sizeof(DriverParams);
        Detail.cbSize = sizeof(Detail);
        if (SetupDiGetDriverInstallParamsW(Set, Device, &Driver, &DriverParams) &&
            DriverParams.Rank < BestRank &&
            (SetupDiGetDriverInfoDetailW(Set, Device, &Driver, &Detail, sizeof(Detail), NULL) ||
             GetLastError() == ERROR_INSUFFICIENT_BUFFER) &&
            SetupDiGetINFClassW(Detail.InfFileName, &BestClass, ClassName, LINE_LEN, NULL)) {

            BestRank = DriverParams.Rank;
            Class = BestClass;
        }
    }

    if (!ClassInstallerIsThere(&Class)) {
        Log("device %ls: the installer of its class is not built, left as it is", Context->DeviceId);
        return 0;
    }

    if (!SetupDiCallClassInstaller(DIF_SELECTBESTCOMPATDRV, Set, Device)) {

        Error = GetLastError();
        if (Error != ERROR_NO_COMPAT_DRIVERS) {
            Log("device %ls: no driver chosen, error %lx", Context->DeviceId, Error);
            return 1;
        }

        //
        // A device no INF describes is left as it is. GUI setup gives it
        // the null driver (SyssetupInstallNullDriver), which takes the
        // service from a device that is not enumerated by the root; the
        // devices of the port have no INF, and the SD host, which the
        // system starts from, has its service from the critical device
        // database, which is consulted again only for a device whose
        // installation is marked failed, as it stays marked here.
        //

        Log("device %ls: no INF describes it, left as it is", Context->DeviceId);
        return 0;
    }

    Driver.cbSize = sizeof(Driver);
    if (!SetupDiGetSelectedDriverW(Set, Device, &Driver)) {
        Driver.Description[0] = 0;
    }

    if (!SetupDiCallClassInstaller(DIF_ALLOW_INSTALL, Set, Device) &&
        (Error = GetLastError()) != ERROR_DI_DO_DEFAULT) {

        Log("device %ls (%ls): its installers do not allow it, error %lx", Context->DeviceId, Driver.Description, Error);
        return 1;
    }

    //
    // The files of the driver: queued by the installers, copied here from
    // the source, without the dialogs of the default callback.
    //

    Queue = SetupOpenFileQueue();
    if (Queue != INVALID_HANDLE_VALUE) {
        Params.cbSize = sizeof(Params);
        if (SetupDiGetDeviceInstallParamsW(Set, Device, &Params)) {
            Params.Flags |= DI_NOVCP | DI_FORCECOPY;
            Params.FileQueue = Queue;
            SetupDiSetDeviceInstallParamsW(Set, Device, &Params);
            if (!SetupDiCallClassInstaller(DIF_INSTALLDEVICEFILES, Set, Device)) {
                Log("device %ls (%ls): its files, error %lx", Context->DeviceId, Driver.Description, GetLastError());

            } else if (SetupScanFileQueueW(Queue,
                                           SPQ_SCAN_FILE_PRESENCE | SPQ_SCAN_PRUNE_COPY_QUEUE,
                                           NULL,
                                           NULL,
                                           NULL,
                                           &Scan) &&
                       Scan == 1) {

                //
                // Every file of the driver is in its place (text setup put the
                // drivers of the system there): nothing is copied, as setup
                // prunes its queue, and nothing is verified. A queue that is
                // committed has its INF verified first, as a driver: unsigned,
                // with the policy that setupapi falls back on when it cannot
                // check the one in the registry (it wants an MD5 of the RSA
                // provider, which is not built), it is refused, in a box that
                // waits for an answer.
                //

            } else {
                QueueContext = SetupInitDefaultQueueCallbackEx(NULL, INVALID_HANDLE_VALUE, 0, 0, NULL);
                if (QueueContext != NULL) {
                    if (!SetupCommitFileQueueW(NULL, Queue, ComponentCopyCallback, QueueContext)) {
                        Log("device %ls (%ls): copying its files, error %lx", Context->DeviceId, Driver.Description, GetLastError());
                    }

                    SetupTermDefaultQueueCallback(QueueContext);
                }
            }

            Params.cbSize = sizeof(Params);
            if (SetupDiGetDeviceInstallParamsW(Set, Device, &Params)) {
                Params.Flags &= ~(DI_NOVCP | DI_FORCECOPY);
                Params.Flags |= DI_NOFILECOPY | DI_QUIETINSTALL;
                Params.FileQueue = NULL;
                SetupDiSetDeviceInstallParamsW(Set, Device, &Params);
            }
        }

        SetupCloseFileQueue(Queue);
    }

    if (!SetupDiCallClassInstaller(DIF_REGISTER_COINSTALLERS, Set, Device)) {
        Log("device %ls (%ls): its co-installers, error %lx", Context->DeviceId, Driver.Description, GetLastError());
    }

    if (!SetupDiCallClassInstaller(DIF_INSTALLINTERFACES, Set, Device)) {
        Log("device %ls (%ls): its interfaces, error %lx", Context->DeviceId, Driver.Description, GetLastError());
    }

    if (!SetupDiCallClassInstaller(DIF_INSTALLDEVICE, Set, Device)) {
        Log("device %ls (%ls): not installed, error %lx", Context->DeviceId, Driver.Description, GetLastError());
        return 1;
    }

    Log("device %ls: installed, %ls", Context->DeviceId, Driver.Description);
    return 0;
}

static
BOOL
WaitOverlapped (
    IN HANDLE File,
    IN LPOVERLAPPED Overlapped,
    IN BOOL Started,
    IN DWORD Timeout,
    OUT PDWORD Transferred
    )

/*++

Routine Description:

    This function ends an overlapped operation on the pipe: the operation
    done, or pending and waited for no longer than the timeout, after which
    it is cancelled.

--*/

{
    DWORD Error;

    *Transferred = 0;
    if (!Started) {
        Error = GetLastError();
        if (Error == ERROR_PIPE_CONNECTED) {
            return TRUE;
        }

        if (Error != ERROR_IO_PENDING) {
            return FALSE;
        }

        if (WaitForSingleObject(Overlapped->hEvent, Timeout) != WAIT_OBJECT_0) {
            CancelIo(File);
            WaitForSingleObject(Overlapped->hEvent, 5000);
            SetLastError(ERROR_TIMEOUT);
            return FALSE;
        }
    }

    return GetOverlappedResult(File, Overlapped, Transferred, FALSE);
}

static
VOID
LeaveDevicesAsStarted (
    VOID
    )

/*++

Routine Description:

    This function takes the mark "installation to be finished" off the
    devices that have no driver installed. The kernel gives it to a device
    it starts without an installation (by the critical device database, or
    a raw device: the SD host and its disk, the volume, the HAL, the
    keyboard), and the Plug and Play service then asks for the installation
    at every logon: "Found New Hardware", and for a user who is not an
    administrator a prompt for the name and password of one. Their
    installation is not done yet (InstallPnpDevices: the INFs of the port's
    devices are to be written first), so they are left as the devices the
    hive describes are, with configuration flags of zero: started by the
    service their key names, and not asked about.

--*/

{
    HDEVINFO Set;
    SP_DEVINFO_DATA Device;
    WCHAR DeviceId[PNP_DEVICE_ID_LENGTH];
    WCHAR Driver[MAX_PATH];
    DWORD Flags;
    DWORD Index;
    ULONG Changed = 0;

    Set = SetupDiGetClassDevsW(NULL, NULL, NULL, DIGCF_ALLCLASSES);
    if (Set == INVALID_HANDLE_VALUE) {
        Log("the devices without a driver: error %lx", GetLastError());
        return;
    }

    Device.cbSize = sizeof(Device);
    for (Index = 0; SetupDiEnumDeviceInfo(Set, Index, &Device); Index += 1) {
        if (SetupDiGetDeviceRegistryPropertyW(Set, &Device, SPDRP_DRIVER, NULL, (PBYTE)Driver, sizeof(Driver), NULL)) {
            continue;
        }

        Flags = 0;
        if (!SetupDiGetDeviceRegistryPropertyW(Set, &Device, SPDRP_CONFIGFLAGS, NULL, (PBYTE)&Flags, sizeof(Flags), NULL) ||
            (Flags & CONFIGFLAG_FINISH_INSTALL) == 0) {

            continue;
        }

        Flags &= ~CONFIGFLAG_FINISH_INSTALL;
        DeviceId[0] = 0;
        SetupDiGetDeviceInstanceIdW(Set, &Device, DeviceId, PNP_DEVICE_ID_LENGTH, NULL);
        if (SetupDiSetDeviceRegistryPropertyW(Set, &Device, SPDRP_CONFIGFLAGS, (PBYTE)&Flags, sizeof(Flags))) {
            Changed += 1;
            Log("device %ls: no driver installed, left as started", DeviceId);

        } else {
            Log("device %ls: its configuration flags, error %lx", DeviceId, GetLastError());
        }
    }

    SetupDiDestroyDeviceInfoList(Set);
    Log("%lu devices without a driver left as started", Changed);
    return;
}

static
VOID
InstallPnpDevices (
    VOID
    )

/*++

Routine Description:

    This function installs the devices the Plug and Play service found: it
    is setup's end of the pipe of that service, for the two passes the
    service makes. No wait is without an end: a service that does not come
    to the pipe (it is not in its setup mode) leaves the devices to be
    installed as on any later boot.

--*/

{
    HANDLE PipeEvent;
    HANDLE BatchEvent;
    HANDLE Pipe;
    HANDLE Thread;
    OVERLAPPED Overlapped;
    WCHAR DeviceId[PNP_DEVICE_ID_LENGTH + 1];
    PPNP_DEVICE_CONTEXT Context;
    DWORD Transferred;
    DWORD ThreadId;
    ULONG Pass;
    ULONG Devices = 0;
    BOOL Started;

    PipeEvent = CreateEventW(NULL, TRUE, FALSE, PNP_CREATE_PIPE_EVENT);
    BatchEvent = CreateEventW(NULL, TRUE, FALSE, PNP_BATCH_PROCESSED_EVENT);
    ZeroMemory(&Overlapped, sizeof(Overlapped));
    Overlapped.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (PipeEvent == NULL || BatchEvent == NULL || Overlapped.hEvent == NULL) {
        Log("the devices: the events of the Plug and Play service, error %lu", GetLastError());
        return;
    }

    for (Pass = 1; Pass <= 2; Pass += 1) {
        Pipe = CreateNamedPipeW(PNP_NEW_HW_PIPE,
                                PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED,
                                PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE,
                                1,
                                sizeof(DeviceId),
                                sizeof(DeviceId),
                                PNP_PIPE_TIMEOUT,
                                NULL);

        SetEvent(PipeEvent);
        if (Pipe == INVALID_HANDLE_VALUE) {
            Log("the devices: the pipe of the Plug and Play service, error %lu", GetLastError());
            break;
        }

        ResetEvent(Overlapped.hEvent);
        Started = ConnectNamedPipe(Pipe, &Overlapped);
        if (!WaitOverlapped(Pipe, &Overlapped, Started, PNP_CONNECT_TIMEOUT, &Transferred)) {
            Log("the devices, pass %lu: the Plug and Play service did not open the pipe, error %lu", Pass, GetLastError());
            CloseHandle(Pipe);
            break;
        }

        for (;;) {
            ResetEvent(Overlapped.hEvent);
            ZeroMemory(DeviceId, sizeof(DeviceId));
            Started = ReadFile(Pipe, DeviceId, sizeof(DeviceId) - sizeof(WCHAR), &Transferred, &Overlapped);
            if (!WaitOverlapped(Pipe, &Overlapped, Started, PNP_READ_TIMEOUT, &Transferred)) {

                //
                // (the service closes the pipe at the end of a pass)
                //

                if (GetLastError() != ERROR_BROKEN_PIPE) {
                    Log("the devices, pass %lu: reading the pipe, error %lu", Pass, GetLastError());
                }

                break;
            }

            if (DeviceId[0] == 0) {
                SetEvent(BatchEvent);
                continue;
            }

            Devices += 1;
            Context = LocalAlloc(LPTR, sizeof(PNP_DEVICE_CONTEXT));
            if (Context == NULL) {
                continue;
            }

            wcsncpy(Context->DeviceId, DeviceId, PNP_DEVICE_ID_LENGTH - 1);
            Context->DeviceInfoSet = SetupDiCreateDeviceInfoList(NULL, NULL);
            Context->DeviceInfoData.cbSize = sizeof(SP_DEVINFO_DATA);
            if (Context->DeviceInfoSet == INVALID_HANDLE_VALUE ||
                !SetupDiOpenDeviceInfoW(Context->DeviceInfoSet, DeviceId, NULL, 0, &Context->DeviceInfoData)) {

                Log("device %ls: not opened, error %lx", DeviceId, GetLastError());
                if (Context->DeviceInfoSet != INVALID_HANDLE_VALUE) {
                    SetupDiDestroyDeviceInfoList(Context->DeviceInfoSet);
                }

                LocalFree(Context);
                continue;
            }

            //
            // (on a thread, as setup has it: an installer that does not
            // return is left behind, with what it holds)
            //

            StatusName(DeviceId);
            StatusAdvance();
            Thread = CreateThread(NULL, 0, InstallDeviceThread, Context, 0, &ThreadId);
            if (Thread == NULL) {
                InstallDeviceThread(Context);

            } else if (WaitForSingleObject(Thread, PNP_DEVICE_TIMEOUT) != WAIT_OBJECT_0) {
                Log("device %ls: its installation does not end, left", DeviceId);
                CloseHandle(Thread);
                continue;

            } else {
                CloseHandle(Thread);
            }

            SetupDiDestroyDeviceInfoList(Context->DeviceInfoSet);
            LocalFree(Context);
        }

        DisconnectNamedPipe(Pipe);
        CloseHandle(Pipe);
        Log("the devices: pass %lu done", Pass);
    }

    //
    // (a service still waiting for a batch is let go)
    //

    SetEvent(BatchEvent);
    CloseHandle(Overlapped.hEvent);
    CloseHandle(BatchEvent);
    CloseHandle(PipeEvent);
    Log("the devices: %lu named by the Plug and Play service", Devices);
    return;
}

static
VOID
InstallPresentDevices (
    VOID
    )

/*++

Routine Description:

    This function installs the devices of the system that are there and not
    installed (no driver key, or marked to be installed again or as failed),
    as InstallPnpDevices installs those the Plug and Play service names in
    the boot of setup: "pixpsetup /devices", run by an administrator on a
    system that is set up, after a driver or an INF was added. The devices
    of the drivers that are not of Plug and Play (Root\LEGACY_...) are none
    of its business.

--*/

{
    HDEVINFO All;
    SP_DEVINFO_DATA Data;
    WCHAR DeviceId[PNP_DEVICE_ID_LENGTH + 1];
    WCHAR Driver[128];
    PPNP_DEVICE_CONTEXT Context;
    HANDLE Thread;
    DWORD ThreadId;
    DWORD Flags;
    DWORD Index;
    ULONG Devices = 0;

    All = SetupDiGetClassDevsW(NULL, NULL, NULL, DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (All == INVALID_HANDLE_VALUE) {
        Log("the devices: not listed, error %lx", GetLastError());
        return;
    }

    for (Index = 0; ; Index += 1) {
        Data.cbSize = sizeof(Data);
        if (!SetupDiEnumDeviceInfo(All, Index, &Data)) {
            break;
        }

        if (!SetupDiGetDeviceInstanceIdW(All, &Data, DeviceId, PNP_DEVICE_ID_LENGTH, NULL) ||
            _wcsnicmp(DeviceId, L"Root\\LEGACY_", 12) == 0) {
            continue;
        }

        Flags = 0;
        SetupDiGetDeviceRegistryPropertyW(All, &Data, SPDRP_CONFIGFLAGS, NULL, (PBYTE)&Flags, sizeof(Flags), NULL);
        if (SetupDiGetDeviceRegistryPropertyW(All, &Data, SPDRP_DRIVER, NULL, (PBYTE)Driver, sizeof(Driver), NULL) &&
            (Flags & (CONFIGFLAG_REINSTALL | CONFIGFLAG_FAILEDINSTALL)) == 0) {
            continue;
        }

        Devices += 1;
        Context = LocalAlloc(LPTR, sizeof(PNP_DEVICE_CONTEXT));
        if (Context == NULL) {
            continue;
        }

        wcsncpy(Context->DeviceId, DeviceId, PNP_DEVICE_ID_LENGTH - 1);
        Context->DeviceInfoSet = SetupDiCreateDeviceInfoList(NULL, NULL);
        Context->DeviceInfoData.cbSize = sizeof(SP_DEVINFO_DATA);
        if (Context->DeviceInfoSet == INVALID_HANDLE_VALUE ||
            !SetupDiOpenDeviceInfoW(Context->DeviceInfoSet, DeviceId, NULL, 0, &Context->DeviceInfoData)) {
            Log("device %ls: not opened, error %lx", DeviceId, GetLastError());
            if (Context->DeviceInfoSet != INVALID_HANDLE_VALUE) {
                SetupDiDestroyDeviceInfoList(Context->DeviceInfoSet);
            }

            LocalFree(Context);
            continue;
        }

        Thread = CreateThread(NULL, 0, InstallDeviceThread, Context, 0, &ThreadId);
        if (Thread == NULL) {
            InstallDeviceThread(Context);

        } else if (WaitForSingleObject(Thread, PNP_DEVICE_TIMEOUT) != WAIT_OBJECT_0) {
            Log("device %ls: its installation does not end, left", DeviceId);
            CloseHandle(Thread);
            continue;

        } else {
            CloseHandle(Thread);
        }

        SetupDiDestroyDeviceInfoList(Context->DeviceInfoSet);
        LocalFree(Context);
    }

    SetupDiDestroyDeviceInfoList(All);
    Log("the devices: %lu not installed were looked at", Devices);
    return;
}

static
VOID
SetProgramFilesDir (
    VOID
    )

/*++

Routine Description:

    The directory of the programs, as GUI setup sets it before anything is
    installed (syssetup, SetProgramFilesDirInRegistry): ProgramFilesDir and
    CommonFilesDir of Windows\CurrentVersion, "Program Files" and its
    "Common Files" on the drive of the system, and the environment variables
    of this process, which the INFs installed next expand. The shell
    resolves its folders of the programs, and of all the users that lie
    beside them, by these values: without them an INF that copies to one
    (shl_img.inf: the wallpapers, the sample pictures and music) failed as a
    whole. The directories are made here too.

--*/

{

    WCHAR ProgramFiles[MAX_PATH];
    WCHAR CommonFiles[MAX_PATH];
    HKEY Key;
    LONG Error;

    if (GetWindowsDirectoryW(ProgramFiles, MAX_PATH - 40) < 3) {
        Log("Program Files: no Windows directory");
        return;
    }

    ProgramFiles[3] = 0;
    wcscat(ProgramFiles, L"Program Files");
    wcscpy(CommonFiles, ProgramFiles);
    wcscat(CommonFiles, L"\\Common Files");
    Error = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                          L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion",
                          0,
                          KEY_SET_VALUE,
                          &Key);

    if (Error == NO_ERROR) {
        Error = RegSetValueExW(Key, L"ProgramFilesDir", 0, REG_SZ, (LPBYTE)ProgramFiles,
                               (wcslen(ProgramFiles) + 1) * sizeof(WCHAR));

        if (Error == NO_ERROR) {
            Error = RegSetValueExW(Key, L"CommonFilesDir", 0, REG_SZ, (LPBYTE)CommonFiles,
                                   (wcslen(CommonFiles) + 1) * sizeof(WCHAR));
        }

        RegCloseKey(Key);
    }

    SetEnvironmentVariableW(L"ProgramFiles", ProgramFiles);
    SetEnvironmentVariableW(L"CommonProgramFiles", CommonFiles);
    CreateDirectoryW(ProgramFiles, NULL);
    CreateDirectoryW(CommonFiles, NULL);
    Log("Program Files: %ls (%ld)", ProgramFiles, Error);
    return;
}

static
VOID
SetEnabledProcessorCount (
    VOID
    )

/*++

Routine Description:

    The processors the system may use, as GUI setup sets them (syssetup,
    SetEnabledProcessorCount): RegisteredProcessors and LicensedProcessors
    of the session manager, the number the SystemPrefix of the Setup key
    holds (bits 5 to 9, the complement of the number less one). The
    multiprocessor kernel starts RegisteredProcessors processors, and bug
    checks (SYSTEM_LICENSE_VIOLATION) when LicensedProcessors is not the
    number of the prefix.

--*/

{

    HKEY Key;
    LARGE_INTEGER Prefix;
    DWORD Type;
    DWORD Size;
    DWORD Number;
    LONG Error;

    Error = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"System\\Setup", 0, KEY_READ, &Key);
    if (Error != NO_ERROR) {
        Log("the processors: no Setup key (%ld)", Error);
        return;
    }

    Size = sizeof(Prefix);
    Error = RegQueryValueExW(Key, L"SystemPrefix", NULL, &Type, (LPBYTE)&Prefix, &Size);
    RegCloseKey(Key);
    if (Error != NO_ERROR) {
        Log("the processors: no SystemPrefix (%ld)", Error);
        return;
    }

    Number = ((~(Prefix.LowPart >> 5)) & 0x1f) + 1;
    Error = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                          L"System\\CurrentControlSet\\Control\\Session Manager",
                          0,
                          KEY_SET_VALUE,
                          &Key);

    if (Error == NO_ERROR) {
        Error = RegSetValueExW(Key, L"RegisteredProcessors", 0, REG_DWORD, (LPBYTE)&Number, sizeof(Number));
        if (Error == NO_ERROR) {
            Error = RegSetValueExW(Key, L"LicensedProcessors", 0, REG_DWORD, (LPBYTE)&Number, sizeof(Number));
        }

        RegCloseKey(Key);
    }

    Log("the processors: %lu registered and licensed (%ld)", Number, Error);
    return;
}

static
VOID
InstallWinsockCatalog (
    VOID
    )

/*++

Routine Description:

    This function makes the Winsock 2 catalog for TCP/IP, as the network
    configuration engine does when it installs a transport whose INF has a
    Winsock section (HrInstallWinsockDependancy of
    net\config\netcfg\engine\ncwins.cpp): the name space provider of the
    INF of TCP/IP is installed (its [Install.TcpipWinsock]: DNS, in
    mswsock.dll), and mswsock.dll is asked to bring the catalog in line
    with the transports of the registry (MigrateWinsockConfiguration: it
    asks the helper DLL of each, wshtcpip.dll, for its protocols and
    installs them). The engine, netcfgx.dll, is not built: the transport
    itself is in the hive (hivesys.inx of the port).

--*/

{
    typedef INT (WINAPI *PINSTALL_NAME_SPACE)(PWSTR Identifier, PWSTR Path, DWORD NameSpace, DWORD Version, GUID *ProviderId);
    typedef DWORD (WINAPI *PMIGRATE_WINSOCK)(PVOID Disposition, PVOID Callback, DWORD Context);
    static GUID TcpipNameSpace = { 0x22059d40, 0x7e9e, 0x11cf, { 0xae, 0x5a, 0x00, 0xaa, 0x00, 0xa7, 0x11, 0x2b } };
    HMODULE Winsock;
    HMODULE Mswsock;
    PINSTALL_NAME_SPACE InstallNameSpace;
    PMIGRATE_WINSOCK Migrate;
    ULONG Disposition = 0;
    DWORD Error;

    Winsock = LoadLibraryW(L"ws2_32.dll");
    Mswsock = LoadLibraryW(L"mswsock.dll");
    if (Winsock == NULL || Mswsock == NULL) {
        Log("the Winsock catalog: ws2_32.dll or mswsock.dll is not there, error %lu", GetLastError());
        return;
    }

    InstallNameSpace = (PINSTALL_NAME_SPACE)GetProcAddress(Winsock, "WSCInstallNameSpace");
    Migrate = (PMIGRATE_WINSOCK)GetProcAddress(Mswsock, "MigrateWinsockConfiguration");
    if (InstallNameSpace == NULL || Migrate == NULL) {
        Log("the Winsock catalog: a function is not exported, error %lu", GetLastError());
        return;
    }

    //
    // (NS_DNS is 12)
    //

    if (InstallNameSpace(L"Tcpip", L"%SystemRoot%\\System32\\mswsock.dll", 12, 0, &TcpipNameSpace) != 0) {
        Log("the Winsock catalog: the name space provider, error %lu", GetLastError());
    }

    Error = Migrate(&Disposition, NULL, 0);
    Log("the Winsock catalog: made, status %lu, disposition %lu", Error, Disposition);
    return;
}

static
VOID
InstallDeviceClasses (
    VOID
    )

/*++

Routine Description:

    This function installs the device setup classes of the system: the
    class of each INF of [DeviceInfsToInstall] of syssetup.inf, as GUI
    setup does (InstallPnpClassInstallers of syssetup\syspnp.c). A class
    has its name, icon and installer from this: without it the Device
    Manager shows the devices of the class as unknown. The files a class
    asks for are copied from the installation source, those it has.

--*/

{
    HINF Inf;
    INFCONTEXT Line;
    HSPFILEQ Queue;
    PVOID Context;
    WCHAR Name[MAX_PATH];
    ULONG Installed = 0;
    ULONG Failed = 0;

    Inf = SetupOpenInfFileW(L"syssetup.inf", NULL, INF_STYLE_WIN4, NULL);
    if (Inf == INVALID_HANDLE_VALUE) {
        Log("the device classes: syssetup.inf, error %lu", GetLastError());
        return;
    }

    Queue = SetupOpenFileQueue();
    if (Queue == INVALID_HANDLE_VALUE) {
        SetupCloseInfFile(Inf);
        return;
    }

    if (SetupFindFirstLineW(Inf, L"DeviceInfsToInstall", NULL, &Line)) {
        do {
            if (!SetupGetStringFieldW(&Line, 1, Name, MAX_PATH, NULL)) {
                continue;
            }

            if (SetupDiInstallClassW(NULL, Name, DI_NOVCP | DI_FORCECOPY, Queue)) {
                Installed += 1;

            } else {
                Failed += 1;
                Log("the device class of %ls: error %lx", Name, GetLastError());
            }

        } while (SetupFindNextLine(&Line, &Line));
    }

    Context = SetupInitDefaultQueueCallbackEx(NULL, INVALID_HANDLE_VALUE, 0, 0, NULL);
    if (Context != NULL) {
        if (!SetupCommitFileQueueW(NULL, Queue, ComponentCopyCallback, Context)) {
            Log("copying the files of the device classes: error %lu", GetLastError());
        }

        SetupTermDefaultQueueCallback(Context);
    }

    SetupCloseFileQueue(Queue);
    SetupCloseInfFile(Inf);
    Log("device classes: %lu installed, %lu not", Installed, Failed);
    return;
}

static
VOID
CopyComponentFiles (
    IN PCWSTR InfName,
    IN PCWSTR SectionName
    )

/*++

Routine Description:

    This function copies the files of an optional component from the
    installation source: the CopyFiles of its section, through a file queue
    of the setup API, as the generic component DLL of setup does
    (ocgen.dll, OC_QUEUE_FILE_OPS). Text setup leaves these files on the
    source (their copy option in txtsetup.sif).

--*/

{
    HINF Inf;
    HSPFILEQ Queue;
    PVOID Context;
    WCHAR Source[MAX_PATH];

    if (!GetSourcePath(Source, MAX_PATH)) {
        return;
    }

    Inf = SetupOpenInfFileW(InfName, NULL, INF_STYLE_WIN4, NULL);
    if (Inf == INVALID_HANDLE_VALUE) {
        return;
    }

    //
    // (the layout file the INF names, for where on the source its files are)
    //

    SetupOpenAppendInfFileW(NULL, Inf, NULL);
    Queue = SetupOpenFileQueue();
    if (Queue != INVALID_HANDLE_VALUE) {
        if (!SetupInstallFilesFromInfSectionW(Inf, NULL, Queue, SectionName, Source, 0)) {
            Log("the files of [%ls] of %ls: error %lu", SectionName, InfName, GetLastError());

        } else {
            Context = SetupInitDefaultQueueCallbackEx(NULL, INVALID_HANDLE_VALUE, 0, 0, NULL);
            if (Context != NULL) {
                if (!SetupCommitFileQueueW(NULL, Queue, ComponentCopyCallback, Context)) {
                    Log("copying the files of [%ls] of %ls: error %lu", SectionName, InfName, GetLastError());
                }

                SetupTermDefaultQueueCallback(Context);
            }
        }

        SetupCloseFileQueue(Queue);
    }

    SetupCloseInfFile(Inf);
    return;
}

static
ULONG
InstallProfileItems (
    IN PCWSTR InfName,
    IN PCWSTR SectionName
    )

/*++

Routine Description:

    This function makes the items of the Start menu that an install section
    of an INF names (its ProfileItems lines), by the setup API
    (SPINST_PROFILEITEMS), leaving out those whose program is not on the
    disk: the port does not build every program yet, and setup has
    copied only those it has. The others of the section are named in a
    section of a small INF of this function's, which the INF itself is
    appended to, and that section is installed. Nothing is made when no
    program of the section is there.

    XP's setup installs the whole section, files and registry too.

--*/

{
    HINF Inf;
    HINF Wrapper;
    INFCONTEXT Context;
    WCHAR Item[MAX_PATH];
    WCHAR Program[MAX_PATH * 2];
    WCHAR WrapperFile[MAX_PATH + 32];
    CHAR List[4096];
    CHAR Text[4096 + 128];
    HANDLE File;
    DWORD Field;
    DWORD Written;
    BOOL IsLink;
    ULONG Links = 0;

    Inf = SetupOpenInfFileW(InfName, NULL, INF_STYLE_WIN4, NULL);
    if (Inf == INVALID_HANDLE_VALUE) {
        return 0;
    }

    List[0] = 0;
    if (SetupFindFirstLineW(Inf, SectionName, L"ProfileItems", &Context)) {
        do {
            for (Field = 1; InfField(&Context, Field, Item, MAX_PATH) != NULL; Field += 1) {
                if (!ProfileItemProgramIsThere(Inf, Item, &IsLink, Program)) {
                    Log("Start menu: no item of [%ls] of %ls (%ls is not there)", Item, InfName, Program);
                    MenuItemsSkipped += 1;
                    continue;
                }

                if (strlen(List) + wcslen(Item) + 2 >= sizeof(List)) {
                    break;
                }

                if (IsLink) {
                    Links += 1;
                }

                sprintf(List + strlen(List), "%s%ls", List[0] != 0 ? "," : "", Item);
            }
        } while (SetupFindNextMatchLineW(&Context, L"ProfileItems", &Context));
    }

    SetupCloseInfFile(Inf);
    if (Links == 0) {
        return 0;
    }

    GetWindowsDirectoryW(WrapperFile, MAX_PATH);
    wcscat(WrapperFile, L"\\pixpitem.inf");
    File = CreateFileW(WrapperFile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (File == INVALID_HANDLE_VALUE) {
        Log("%ls: error %lu", WrapperFile, GetLastError());
        return 0;
    }

    sprintf(Text, "[Version]\r\nSignature=\"$Windows NT$\"\r\n\r\n[PixpItems]\r\nProfileItems=%s\r\n", List);
    WriteFile(File, Text, (DWORD)strlen(Text), &Written, NULL);
    CloseHandle(File);
    Wrapper = SetupOpenInfFileW(WrapperFile, NULL, INF_STYLE_WIN4, NULL);
    if (Wrapper != INVALID_HANDLE_VALUE) {
        if (!SetupOpenAppendInfFileW(InfName, Wrapper, NULL) ||
            !SetupInstallFromInfSectionW(NULL, Wrapper, L"PixpItems", SPINST_PROFILEITEMS, NULL, NULL, 0, NULL, NULL, NULL, NULL)) {

            Log("Start menu: the items of [%ls] of %ls: error %lu", SectionName, InfName, GetLastError());

        } else {
            MenuItemsMade += Links;
        }

        SetupCloseInfFile(Wrapper);
    }

    DeleteFileW(WrapperFile);
    return Links;
}

static
VOID
CreateStartMenu (
    IN HMODULE UserEnv
    )

/*++

Routine Description:

    This function makes the Start menu of a new installation, from the
    three places GUI setup makes it from:

      - the groups and items of syssetup.inf (CreateStartMenuItems of
        syssetup\strtmenu.c), by the routines of userenv.dll setup calls
        (CreateGroupEx and CreateLinkFileEx: ordinals 137 and 139);

      - the INFs syssetup.inf lists to install always ([Infs.Always]: an
        INF and its section), of which the files are copied and the
        ProfileItems done (not the registry or the DLL registrations);

      - the optional components of sysoc.inf that the generic component
        DLL installs (ocgen.dll: accessories, games, multimedia ...): each
        section the [Optional Components] of a component's INF names, if
        its Modes line has the typical installation (1): its files copied
        from the source, its ProfileItems, and its registry and .ini
        lines if any of its programs is there.

    An item is made only if its program is on the disk.

--*/

{
    HINF Inf;
    HINF Component;
    INFCONTEXT Context;
    INFCONTEXT Option;
    INFCONTEXT Modes;
    WCHAR Dll[MAX_PATH];
    WCHAR InfName[MAX_PATH];
    WCHAR Section[MAX_PATH];
    DWORD Field;
    INT Mode;
    BOOL Typical;

    CreateGroupEx = (PCREATE_GROUP_EX)GetProcAddress(UserEnv, (LPCSTR)137);
    CreateLinkFileEx = (PCREATE_LINK_FILE_EX)GetProcAddress(UserEnv, (LPCSTR)139);
    if (CreateGroupEx == NULL || CreateLinkFileEx == NULL) {
        Log("userenv.dll lacks CreateGroupEx or CreateLinkFileEx");
        return;
    }

    Inf = SetupOpenInfFileW(L"syssetup.inf", NULL, INF_STYLE_WIN4, NULL);
    if (Inf == INVALID_HANDLE_VALUE) {
        Log("syssetup.inf: error %lu", GetLastError());
        return;
    }

    StatusBegin(L"Making the Start menu", 28, 1, 0);
    CreateStartMenuItems(Inf);
    StatusBegin(L"Installing components", 29, 9, SetupGetLineCountW(Inf, L"Infs.Always"));
    if (SetupFindFirstLineW(Inf, L"Infs.Always", NULL, &Context)) {
        do {
            if (InfField(&Context, 1, InfName, MAX_PATH) != NULL &&
                InfField(&Context, 2, Section, MAX_PATH) != NULL &&
                _wcsicmp(InfName, L"syssetup.inf") != 0) {

                CopyComponentFiles(InfName, Section);
                InstallProfileItems(InfName, Section);
            }

            StatusAdvance();
        } while (SetupFindNextLine(&Context, &Context));
    }

    SetupCloseInfFile(Inf);
    StatusBegin(L"Registering components", 38, 46, 280);
    RegisterOleControls(LateRegistration, 1);
    StatusBegin(L"Installing the accessories and the other optional components", 84, 14, 60);
    Inf = SetupOpenInfFileW(L"sysoc.inf", NULL, INF_STYLE_WIN4, NULL);
    if (Inf == INVALID_HANDLE_VALUE) {
        Log("sysoc.inf: error %lu", GetLastError());

    } else {
        if (SetupFindFirstLineW(Inf, L"Components", NULL, &Context)) {
            do {
                if (InfField(&Context, 1, Dll, MAX_PATH) == NULL ||
                    _wcsicmp(Dll, L"ocgen.dll") != 0 ||
                    InfField(&Context, 3, InfName, MAX_PATH) == NULL) {

                    continue;
                }

                Component = SetupOpenInfFileW(InfName, NULL, INF_STYLE_WIN4, NULL);
                if (Component == INVALID_HANDLE_VALUE) {
                    continue;
                }

                if (SetupFindFirstLineW(Component, L"Optional Components", NULL, &Option)) {
                    do {
                        if (InfField(&Option, 1, Section, MAX_PATH) == NULL &&
                            InfField(&Option, 0, Section, MAX_PATH) == NULL) {

                            continue;
                        }

                        Typical = FALSE;
                        if (SetupFindFirstLineW(Component, Section, L"Modes", &Modes)) {
                            for (Field = 1; SetupGetIntField(&Modes, Field, &Mode); Field += 1) {
                                if (Mode == 1) {
                                    Typical = TRUE;
                                }
                            }
                        }

                        //
                        // The files of the component, then its items for the
                        // programs that are there, and with any of them its
                        // registry.
                        //

                        if (Typical) {
                            StatusAdvance();
                            CopyComponentFiles(InfName, Section);
                            if (InstallProfileItems(InfName, Section) != 0 &&
                                !SetupInstallFromInfSectionW(NULL, Component, Section, SPINST_REGISTRY | SPINST_INIFILES,
                                                             HKEY_LOCAL_MACHINE, NULL, 0, NULL, NULL, NULL, NULL)) {

                                Log("the registry of [%ls] of %ls: error %lu", Section, InfName, GetLastError());
                            }
                        }
                    } while (SetupFindNextLine(&Option, &Option));
                }

                SetupCloseInfFile(Component);
            } while (SetupFindNextLine(&Context, &Context));
        }

        SetupCloseInfFile(Inf);
    }

    Log("Start menu: %lu items made, %lu left out (no program)", MenuItemsMade, MenuItemsSkipped);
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

    wcscat(Directory, L"\\" PLATFORM_DIRECTORY L"\\$OEM$");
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

    //
    // The directory of the programs, before the profiles and the INFs.
    //

    SetProgramFilesDir();

    StatusBegin(L"Making the user profiles", 2, 1, 0);
    if (!InitializeProfiles(TRUE)) {
        Log("InitializeProfiles: error %lu", GetLastError());
        Result = FALSE;
    }

    //
    // The security database and the default security, before the INFs
    // (some set the security of files they copy).
    //

    StatusBegin(L"Applying the default security", 3, 5, 0);
    InstallSecurity();

    //
    // The DLLs of the system registered, with the profiles there (they
    // may ask for the folders of the shell).
    //

    StatusBegin(L"Registering components", 8, 6, 12);
    RegisterOleControls(EarlyRegistration, 2);
    SetTimeCorrectionLimits();

    //
    // The policy for files that are not signed: none are, the port having
    // no catalog of its files, so both are installed without a question,
    // as an answer file with DriverSigningPolicy=Ignore has it. First the
    // seed of the installation, and the setup API told to verify from here
    // on (which is when it reads the seed), as GUI setup does once the
    // cryptographic DLLs are registered.
    //

    MakePnpSeed();
    SetCodeSigningPolicy(TRUE, DRIVERSIGN_NONE);
    SetCodeSigningPolicy(FALSE, DRIVERSIGN_NONE);

    //
    // The device setup classes, their installers registered.
    //

    StatusBegin(L"Installing the device classes", 14, 1, 0);
    InstallDeviceClasses();

    //
    // The devices the Plug and Play service found: those of the Pi by the
    // INFs of the port (drivers\inf), the disk, the volume and the devices
    // of the root by those of the system.
    //

    StatusBegin(L"Installing devices", 15, 13, 30);
    InstallPnpDevices();

    LeaveDevicesAsStarted();

    //
    // The Winsock catalog of TCP/IP.
    //

    StatusBegin(L"Setting up the network", 28, 1, 0);
    InstallWinsockCatalog();

    //
    // The number of processors the system may use.
    //

    SetEnabledProcessorCount();

    //
    // The Start menu, with the DLLs of the shell registered (a shortcut is
    // made by one of its objects).
    //

    CreateStartMenu(UserEnv);

    //
    // The commands of the installation source, before the hive of the
    // default user is saved.
    //

    StatusBegin(L"Running the commands of the installation source", 98, 1, 0);
    ExecutePreinstallCommands();

    //
    // The registry of a new user: the hive of the default user as setup has
    // made it, saved in the profile of the default user (syssetup.c, "Save
    // off the userdef hive": SaveHive of HKEY_USERS\.DEFAULT to NTUSER.DAT,
    // in the standard format, the file hidden). A profile is made of it
    // at the first logon of an account.
    //

    StatusBegin(L"Saving the settings of new users", 99, 0, 0);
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
VOID
InitializeInternetCache (
    VOID
    )

/*++

Routine Description:

    This function has wininet.dll set up its cache as the system. The first
    call of its cache interface makes the configuration of the machine,
    HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Internet Settings\5.0\Cache
    with a key each for the content, the cookies and the history. With GUI
    setup the programs setup runs bring that about; here nothing calls the
    cache. An account that is no administrator cannot make the key: at the
    first logon of such a user wininet (in regsvr32, for the theme of the
    user, where shdocvw asks the history for an address) found no
    configuration it could open and fell back to a cache in the directory of
    temporary files.

--*/

{
    typedef BOOL (WINAPI *PGET_ENTRY_INFO)(PCSTR Url, PVOID Info, PDWORD Size);
    static const WCHAR CacheKey[] = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Internet Settings\\5.0\\Cache";
    HMODULE Wininet;
    PGET_ENTRY_INFO GetEntryInfo;
    BYTE Info[1024];
    DWORD Size = sizeof(Info);
    HKEY Key;
    LONG Error;

    Wininet = LoadLibraryW(L"wininet.dll");
    GetEntryInfo = Wininet == NULL ? NULL : (PGET_ENTRY_INFO)GetProcAddress(Wininet, "GetUrlCacheEntryInfoA");
    if (GetEntryInfo == NULL) {
        Log("the cache of wininet.dll: GetUrlCacheEntryInfoA is not there, error %lu", GetLastError());
        return;
    }

    //
    // An address that is in no cache: the answer is that it is not found,
    // and the cache is set up by then.
    //

    GetEntryInfo("pixpsetup:", Info, &Size);
    FreeLibrary(Wininet);
    Error = RegOpenKeyExW(HKEY_LOCAL_MACHINE, CacheKey, 0, KEY_READ, &Key);
    if (Error == ERROR_SUCCESS) {
        RegCloseKey(Key);
        Log("the cache of wininet.dll is set up for the machine");

    } else {
        Log("the cache of wininet.dll: %ws: error %ld", CacheKey, Error);
    }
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


    //
    // The USB host driver of the Pi, the keyboard and pointer port, starts
    // with the boot drivers (text setup gives a keyboard port the system
    // start): the Ethernet miniport imports it, and Plug and Play starts
    // that one before the drivers of the system start group. Loaded for the
    // import alone the host driver is not initialized, and its own start is
    // then refused: no keyboard, no mouse.
    //

    SetValue(L"SYSTEM\\CurrentControlSet\\Services\\bcmusb", L"Start", REG_DWORD, &Zero, sizeof(Zero));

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
        wcscat(LogName, wcsstr(CommandLineBuffer, L"/devices") != NULL ? L"\\pixpdev.log" : L"\\pixpsetup.log");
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

    //
    // "/devices" alone: the devices that are there and not installed, on a
    // system that is set up (its own log, pixpdev.log), and nothing else.
    //

    if (_wcsicmp(CommandLine, L"/devices") == 0) {
        SetCodeSigningPolicy(TRUE, DRIVERSIGN_NONE);
        SetCodeSigningPolicy(FALSE, DRIVERSIGN_NONE);
        InstallPresentDevices();
        return 0;
    }

    StatusStart();
    StatusBegin(L"Starting the security accounts", 0, 1, 0);
    if (!GetComputerNameW(ComputerName, &Length)) {
        Log("the name of the computer: error %lu", GetLastError());
        wcscpy(ComputerName, L"MACHINENAME");
    }

    Result = WaitForSam();
    Log("the SAM service has started");

    //
    // The event of the SAM is set before the LSA answers lookups over its
    // pipe. The cryptographic provider asks for the name of the user when a
    // context is acquired, and the side by side installer hashes the files of
    // an assembly through it: too early, the lookup is RPC_S_SERVER_UNAVAILABLE
    // and every assembly "does not match its manifest" (seen on ARM64, where
    // this point is reached sooner). So the name is asked for until it is given.
    //

    {
        WCHAR UserName[MAX_PATH];
        ULONG NameLength;
        ULONG Tries;

        for (Tries = 0; Tries < 120; Tries += 1) {
            NameLength = MAX_PATH;
            if (GetUserNameW(UserName, &NameLength)) {
                break;
            }

            Sleep(500);
        }

        if (Tries != 0) {
            Log("the LSA answered lookups after %lu ms%s", Tries * 500, Tries == 120 ? " (it did not: given up)" : "");
        }
    }
    StatusBegin(L"Installing the shared assemblies", 1, 1, 0);
    InstallAssemblies();
    CreateSetupContext();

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

    //
    // The cache of wininet.dll for the machine, with the profiles there.
    //

    StatusBegin(L"Setting up the Internet cache", 99, 0, 0);
    InitializeInternetCache();
    StatusBegin(L"Creating the user accounts", 99, 0, 0);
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
    StatusBegin(L"Setup is done. Windows restarts now.", 100, 0, 0);
    if (LogFile != INVALID_HANDLE_VALUE) {
        CloseHandle(LogFile);
    }

    return Result ? 0 : 1;
}
