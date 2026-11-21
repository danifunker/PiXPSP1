/*++

Module Name:

    pixpftp.c

Abstract:

    The setup of the FTP Publishing Service for the port, while iis.dll, the
    setup of Internet Information Services, is not built (sources). What it
    does is what iis.dll does of a new installation of the FTP service, by
    the same means:

        the DLLs of the core and of the common part that register themselves
        (register_iis_core_dlls and register_iis_common_dlls of iis.inf: the
        metabase, the extensions of the IIS Admin service, the admin base
        object, the logging objects);

        the account of the anonymous user, IUSR_computer, with a password
        made here, a member of Guests, with the rights to log on locally,
        from the network and as a batch job (CreateIUSRAccount, CreateUser
        of setup\osrc\setuser.cpp);

        the directory of the FTP root, Inetpub\ftproot of the system drive;

        the keys of the metabase a new installation gets, written through
        the admin base object as setup writes them (CORE_REG, FTP_REG and
        FTP_REG_WKS of iis.inf; AddVRootsToMD, WriteToMD_Capabilities,
        WriteToMD_AnonymousUserName_FTP, SetLogPlugInOrder of
        setup\osrc\mdentry.cpp), which starts the IIS Admin service, and the
        metabase saved;

        the FTP service started.

    The values of the registry that hold a path of the installation
    (InstallPath, PathWWWRoot) are written here too. The services
    themselves, their other parameters and their event sources are
    in the hives of the port (hivesys.inx, hivesft.inx): setup makes them of
    the sections Create_Service_IISADMIN, Create_Service_MSFTPSVC,
    register_iis_core_values and register_iis_ftp_values.

    Not done, of what setup does: the performance counters (lodctr), the
    templates of the Internet Services Manager (LM/MSFTPSVC/Info/Templates),
    the access control list of the metabase keys for administrators (the
    admin base object lets the administrators and the system in without
    one), the entries of the uninstall list.

    Every step is logged in pixpftp.log of the Windows directory. It can be
    run again: what is there is written over, and the account gets a new
    password, which goes to the metabase with it.

Environment:

    User mode, as the system or an administrator.

--*/

#define INITGUID

#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <windows.h>
#include <ole2.h>
#include <lm.h>
#include <ntsecapi.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <iadmw.h>
#include <iiscnfg.h>

//
// SystemFunction036 of advapi32: RtlGenRandom.
//

BOOLEAN
NTAPI
SystemFunction036 (
    OUT PVOID RandomBuffer,
    IN ULONG RandomBufferLength
    );

//
// The capabilities of the server on a workstation (IIS_CAP1_NTW of
// inetinfo.h: file logging, a limit of connections, of ten, SSL, compression,
// DAV, pooled applications), the logging object of the W3C extended format
// (EXTLOG_CLSID of ilogobj.hxx) and its fields (DEFAULT_EXTLOG_FIELDS of
// logconst.h: time, client address, method, URI stem, status).
//

#define FTP_CAPABILITIES        0x00013162

//
// The identifier of the capabilities, of the private part of iiscnfg.h.
//

#if !defined(MD_SERVER_CAPABILITIES)
#define MD_SERVER_CAPABILITIES  (IIS_MD_SERVER_BASE + 103)
#endif
#define FTP_EXTLOG_CLSID        L"{FF160663-DE82-11CF-BC0A-00AA006111E0}"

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

    printf("%s", Line);
}

static
VOID
WriteString (
    IN PCWSTR Key,
    IN PCWSTR Name,
    IN PCWSTR Value
    )
{
    HKEY Handle;
    LONG Error;

    Error = RegCreateKeyExW(HKEY_LOCAL_MACHINE, Key, 0, NULL, 0, KEY_SET_VALUE, NULL, &Handle, NULL);
    if (Error == ERROR_SUCCESS) {
        Error = RegSetValueExW(Handle, Name, 0, REG_SZ, (CONST BYTE *)Value, (wcslen(Value) + 1) * sizeof(WCHAR));
        RegCloseKey(Handle);
    }

    if (Error != ERROR_SUCCESS) {
        Log("%ls\\%ls: error %ld", Key, Name, Error);
    }
}

static
VOID
WritePaths (
    VOID
    )

/*++

Routine Description:

    This function writes the values of the registry that hold a path of
    this installation, which the hives cannot have: the metabase takes the
    directory of its file from InstallPath, and takes it of a REG_SZ alone
    (register_iis_core_values and register_iis_ftp_values of iis.inf, whose
    directory 32768 is inetsrv of the system directory and 32770 the root
    of the web site). The directory of the backups of the metabase is made
    with them.

--*/

{
    WCHAR Path[MAX_PATH];

    GetSystemDirectoryW(Path, MAX_PATH - 32);
    wcscat(Path, L"\\inetsrv");
    WriteString(L"SOFTWARE\\Microsoft\\InetStp", L"InstallPath", Path);
    WriteString(L"SYSTEM\\CurrentControlSet\\Services\\MSFTPSVC\\Parameters", L"InstallPath", Path);
    wcscat(Path, L"\\MetaBack");
    if (!CreateDirectoryW(Path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        Log("%ls: error %lu", Path, GetLastError());
    }

    GetWindowsDirectoryW(Path, MAX_PATH - 32);
    wcscpy(Path + 2, L"\\Inetpub\\wwwroot");
    WriteString(L"SOFTWARE\\Microsoft\\InetStp", L"PathWWWRoot", Path);
}

static
VOID
RegisterDll (
    IN PCWSTR Name
    )

/*++

Routine Description:

    This function has a DLL of the inetsrv directory register itself, as
    the RegisterDlls line of iis.inf has setup do.

--*/

{
    WCHAR Path[MAX_PATH];
    HMODULE Module;
    HRESULT (STDAPICALLTYPE *Register)(VOID);
    HRESULT Result;

    GetSystemDirectoryW(Path, MAX_PATH - 32);
    wcscat(Path, L"\\inetsrv\\");
    wcscat(Path, Name);
    Module = LoadLibraryExW(Path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (Module == NULL) {
        Log("%ls: not loaded, error %lu", Name, GetLastError());
        return;
    }

    Register = (HRESULT (STDAPICALLTYPE *)(VOID))GetProcAddress(Module, "DllRegisterServer");
    if (Register == NULL) {
        Log("%ls: no DllRegisterServer", Name);

    } else {
        Result = Register();
        Log("%ls: DllRegisterServer %08lx", Name, Result);
    }

    FreeLibrary(Module);
}

static
VOID
MakePassword (
    OUT PWSTR Password,
    IN ULONG Length
    )

/*++

Routine Description:

    This function makes a password of Length characters of the random
    numbers of the system: letters of both cases, digits and punctuation,
    one of each kind at least (the password of the account must do for a
    policy of complexity, as that of setup's CreatePassword does).

--*/

{
    static CONST WCHAR Upper[] = L"ABCDEFGHJKLMNPQRSTUVWXYZ";
    static CONST WCHAR Lower[] = L"abcdefghijkmnpqrstuvwxyz";
    static CONST WCHAR Digit[] = L"23456789";
    static CONST WCHAR Other[] = L"!#$%&*+-=?@";
    UCHAR Random[64];
    ULONG Index;
    PCWSTR Set;
    ULONG Count;

    if (Length > sizeof(Random)) {
        Length = sizeof(Random);
    }

    if (!SystemFunction036(Random, sizeof(Random))) {
        LARGE_INTEGER Counter;

        Log("no random numbers of the system: error %lu", GetLastError());
        for (Index = 0; Index < sizeof(Random); Index += 1) {
            QueryPerformanceCounter(&Counter);
            Random[Index] = (UCHAR)(Counter.LowPart ^ (Counter.LowPart >> 8) ^ GetTickCount() ^ (Index * 167));
            Sleep(1);
        }
    }

    for (Index = 0; Index < Length; Index += 1) {
        switch (Index < 4 ? Index : Random[Index] >> 6) {
        case 0:  Set = Upper; Count = sizeof(Upper) / sizeof(WCHAR) - 1; break;
        case 1:  Set = Lower; Count = sizeof(Lower) / sizeof(WCHAR) - 1; break;
        case 2:  Set = Digit; Count = sizeof(Digit) / sizeof(WCHAR) - 1; break;
        default: Set = Other; Count = sizeof(Other) / sizeof(WCHAR) - 1; break;
        }

        Password[Index] = Set[(Random[Index] & 0x3F) % Count];
    }

    Password[Length] = 0;
}

static
VOID
InitString (
    OUT PLSA_UNICODE_STRING String,
    IN PWSTR Text
    )
{
    String->Buffer = Text;
    String->Length = (USHORT)(wcslen(Text) * sizeof(WCHAR));
    String->MaximumLength = String->Length + sizeof(WCHAR);
}

static
BOOL
MakeAccount (
    OUT PWSTR Name,
    OUT PWSTR Password
    )

/*++

Routine Description:

    This function makes the account of the anonymous user: IUSR_ and the
    name of the computer (twenty characters at most, the length of a user
    name), with a new password, which never expires and which the user
    cannot change; if the account is there it gets the password. The
    account is put in the Guests group and given the rights to log on
    locally (the FTP service logs its users on so), from the network and
    as a batch job.

Return Value:

    TRUE if the account is there with the password returned.

--*/

{
    static PWSTR Rights[] = { L"SeInteractiveLogonRight", L"SeNetworkLogonRight", L"SeBatchLogonRight" };
    WCHAR Computer[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD Size = sizeof(Computer) / sizeof(WCHAR);
    USER_INFO_1 Info;
    USER_INFO_1003 PasswordInfo;
    USER_INFO_1011 FullNameInfo;
    NET_API_STATUS Status;
    DWORD ParameterError = 0;
    UCHAR SidBuffer[SECURITY_MAX_SID_SIZE];
    PSID Sid = (PSID)SidBuffer;
    DWORD SidSize = sizeof(SidBuffer);
    WCHAR Domain[DNLEN + 1];
    DWORD DomainSize = sizeof(Domain) / sizeof(WCHAR);
    SID_NAME_USE Use;
    SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;
    PSID GuestsSid;
    WCHAR Guests[GNLEN + 1];
    DWORD GuestsSize = sizeof(Guests) / sizeof(WCHAR);
    LOCALGROUP_MEMBERS_INFO_0 Member;
    LSA_OBJECT_ATTRIBUTES Attributes;
    LSA_HANDLE Policy;
    LSA_UNICODE_STRING Right;
    NTSTATUS NtStatus;
    ULONG Index;

    if (!GetComputerNameW(Computer, &Size)) {
        Log("the name of the computer: error %lu", GetLastError());
        return FALSE;
    }

    wcscpy(Name, L"IUSR_");
    wcsncat(Name, Computer, LM20_UNLEN - 5);
    Name[LM20_UNLEN] = 0;
    MakePassword(Password, LM20_PWLEN);

    RtlZeroMemory(&Info, sizeof(Info));
    Info.usri1_name = Name;
    Info.usri1_password = Password;
    Info.usri1_priv = USER_PRIV_USER;
    Info.usri1_comment = L"Built-in account for anonymous access to Internet Information Services";
    Info.usri1_flags = UF_SCRIPT | UF_NORMAL_ACCOUNT | UF_DONT_EXPIRE_PASSWD | UF_PASSWD_CANT_CHANGE;
    Status = NetUserAdd(NULL, 1, (LPBYTE)&Info, &ParameterError);
    if (Status == NERR_UserExists) {
        PasswordInfo.usri1003_password = Password;
        Status = NetUserSetInfo(NULL, Name, 1003, (LPBYTE)&PasswordInfo, &ParameterError);
        Log("the account %ls is there: its password set, status %lu", Name, Status);

    } else {
        Log("the account %ls: NetUserAdd %lu (parameter %lu)", Name, Status, ParameterError);
    }

    if (Status != NERR_Success) {
        return FALSE;
    }

    FullNameInfo.usri1011_full_name = L"Internet Guest Account";
    NetUserSetInfo(NULL, Name, 1011, (LPBYTE)&FullNameInfo, &ParameterError);

    if (!LookupAccountNameW(NULL, Name, Sid, &SidSize, Domain, &DomainSize, &Use)) {
        Log("the SID of %ls: error %lu", Name, GetLastError());
        return TRUE;
    }

    //
    // A member of Guests, by the name the group has here.
    //

    if (AllocateAndInitializeSid(&NtAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_GUESTS,
                                 0, 0, 0, 0, 0, 0, &GuestsSid)) {

        DomainSize = sizeof(Domain) / sizeof(WCHAR);
        if (LookupAccountSidW(NULL, GuestsSid, Guests, &GuestsSize, Domain, &DomainSize, &Use)) {
            Member.lgrmi0_sid = Sid;
            Status = NetLocalGroupAddMembers(NULL, Guests, 0, (LPBYTE)&Member, 1);
            if (Status != NERR_Success && Status != ERROR_MEMBER_IN_ALIAS) {
                Log("%ls into %ls: status %lu", Name, Guests, Status);
            }

        } else {
            Log("the name of the Guests group: error %lu", GetLastError());
        }

        FreeSid(GuestsSid);
    }

    //
    // The rights to log on.
    //

    RtlZeroMemory(&Attributes, sizeof(Attributes));
    NtStatus = LsaOpenPolicy(NULL, &Attributes, POLICY_CREATE_ACCOUNT | POLICY_LOOKUP_NAMES, &Policy);
    if (NtStatus < 0) {
        Log("LsaOpenPolicy: status %08lx", NtStatus);
        return TRUE;
    }

    for (Index = 0; Index < sizeof(Rights) / sizeof(Rights[0]); Index += 1) {
        InitString(&Right, Rights[Index]);
        NtStatus = LsaAddAccountRights(Policy, Sid, &Right, 1);
        if (NtStatus < 0) {
            Log("%ls for %ls: status %08lx", Rights[Index], Name, NtStatus);
        }
    }

    LsaClose(Policy);
    return TRUE;
}

//
// The metabase.
//

static IMSAdminBaseW *Admin;
static METADATA_HANDLE Root;
static ULONG MetabaseErrors;

static
VOID
AddKey (
    IN PCWSTR Path
    )
{
    HRESULT Result = Admin->lpVtbl->AddKey(Admin, Root, Path);

    if (FAILED(Result) && Result != HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) {
        Log("the key %ls: %08lx", Path, Result);
        MetabaseErrors += 1;
    }
}

static
VOID
SetData (
    IN PCWSTR Path,
    IN DWORD Identifier,
    IN DWORD Attributes,
    IN DWORD UserType,
    IN DWORD DataType,
    IN PVOID Data,
    IN DWORD Length
    )
{
    METADATA_RECORD Record;
    HRESULT Result;

    Record.dwMDIdentifier = Identifier;
    Record.dwMDAttributes = Attributes;
    Record.dwMDUserType = UserType;
    Record.dwMDDataType = DataType;
    Record.dwMDDataLen = Length;
    Record.pbMDData = (PBYTE)Data;
    Record.dwMDDataTag = 0;
    Result = Admin->lpVtbl->SetData(Admin, Root, Path, &Record);
    if (FAILED(Result)) {
        Log("%ls, %lu: %08lx", Path, Identifier, Result);
        MetabaseErrors += 1;
    }
}

static
VOID
SetString (
    IN PCWSTR Path,
    IN DWORD Identifier,
    IN DWORD Attributes,
    IN DWORD UserType,
    IN PCWSTR Text
    )
{
    SetData(Path, Identifier, Attributes, UserType, STRING_METADATA, (PVOID)Text,
            (DWORD)((wcslen(Text) + 1) * sizeof(WCHAR)));
}

static
VOID
SetDword (
    IN PCWSTR Path,
    IN DWORD Identifier,
    IN DWORD Attributes,
    IN DWORD UserType,
    IN DWORD Value
    )
{
    SetData(Path, Identifier, Attributes, UserType, DWORD_METADATA, &Value, sizeof(DWORD));
}

static
BOOL
FillMetabase (
    IN PCWSTR User,
    IN PCWSTR Password,
    IN PCWSTR FtpRoot
    )

/*++

Routine Description:

    This function writes the keys of the metabase of a new installation of
    the FTP service on a workstation. Creating the admin base object
    starts the IIS Admin service, in which it lives, and with it the
    metabase: empty, if it has no file yet.

Return Value:

    TRUE if every key was written and the metabase saved.

--*/

{
    //
    // ":21:" and the end of the list.
    //

    static CONST WCHAR Bindings[] = L":21:\0";
    HRESULT Result;
    ULONG Attempt;

    //
    // The service may be on its way up: the object is asked for a few times.
    //

    for (Attempt = 0; Attempt < 10; Attempt += 1) {
        Result = CoCreateInstance(&CLSID_MSAdminBase_W, NULL, CLSCTX_ALL, &IID_IMSAdminBase_W, (PVOID *)&Admin);
        if (SUCCEEDED(Result)) {
            break;
        }

        Sleep(3000);
    }

    if (FAILED(Result)) {
        Log("the admin base object: %08lx", Result);
        return FALSE;
    }

    Result = Admin->lpVtbl->OpenKey(Admin, METADATA_MASTER_ROOT_HANDLE, L"/",
                                    METADATA_PERMISSION_READ | METADATA_PERMISSION_WRITE, 30000, &Root);

    if (FAILED(Result)) {
        Log("the root of the metabase: %08lx", Result);
        Admin->lpVtbl->Release(Admin);
        return FALSE;
    }

    //
    // CORE_REG: the root and the computer.
    //

    SetString(L"", MD_KEY_TYPE, METADATA_NO_ATTRIBUTES, IIS_MD_UT_SERVER, L"IIS_ROOT");
    AddKey(L"LM");
    SetString(L"LM", MD_KEY_TYPE, METADATA_NO_ATTRIBUTES, IIS_MD_UT_SERVER, L"IIsComputer");

    //
    // FTP_REG and FTP_REG_WKS: the service, ten connections on a
    // workstation; the capabilities of the server; the anonymous user;
    // the log.
    //

    AddKey(L"LM/MSFTPSVC");
    SetString(L"LM/MSFTPSVC", MD_KEY_TYPE, METADATA_NO_ATTRIBUTES, IIS_MD_UT_SERVER, L"IIsFtpService");
    SetDword(L"LM/MSFTPSVC", MD_DOWNLEVEL_ADMIN_INSTANCE, METADATA_INHERIT, IIS_MD_UT_SERVER, 1);
    SetString(L"LM/MSFTPSVC", MD_LOGSQL_TABLE_NAME, METADATA_INHERIT, IIS_MD_UT_SERVER, L"FTPLog");
    SetDword(L"LM/MSFTPSVC", MD_MAX_CONNECTIONS, METADATA_INHERIT, IIS_MD_UT_SERVER, 10);
    AddKey(L"LM/MSFTPSVC/Info");
    SetString(L"LM/MSFTPSVC/Info", MD_KEY_TYPE, METADATA_NO_ATTRIBUTES, IIS_MD_UT_SERVER, L"IIsFtpInfo");
    SetDword(L"LM/MSFTPSVC/Info", MD_SERVER_CAPABILITIES, METADATA_INHERIT, IIS_MD_UT_SERVER, FTP_CAPABILITIES);

    SetString(L"LM/MSFTPSVC", MD_ANONYMOUS_USER_NAME, METADATA_INHERIT, IIS_MD_UT_FILE, User);
    SetString(L"LM/MSFTPSVC", MD_ANONYMOUS_PWD, METADATA_INHERIT | METADATA_SECURE, IIS_MD_UT_FILE, Password);

    //
    // (setup has the anonymous user logged on by subauthentication, iissuba.dll
    // of the MSV1_0 package, which keeps no password in step: that DLL is not
    // installed here, and the user is logged on with the password above)
    //

    SetDword(L"LM/MSFTPSVC", MD_ANONYMOUS_USE_SUBAUTH, METADATA_INHERIT, IIS_MD_UT_FILE, 0);

    SetDword(L"LM/MSFTPSVC", MD_LOG_TYPE, METADATA_INHERIT, IIS_MD_UT_SERVER, MD_LOG_TYPE_ENABLED);
    SetString(L"LM/MSFTPSVC", MD_LOG_PLUGIN_ORDER, METADATA_INHERIT, IIS_MD_UT_SERVER, FTP_EXTLOG_CLSID);
    SetDword(L"LM/MSFTPSVC", MD_LOGFILE_PERIOD, METADATA_INHERIT, IIS_MD_UT_SERVER, MD_LOGFILE_PERIOD_DAILY);
    SetDword(L"LM/MSFTPSVC", MD_LOGFILE_TRUNCATE_SIZE, METADATA_INHERIT, IIS_MD_UT_SERVER, 0x1400000);
    SetDword(L"LM/MSFTPSVC", MD_LOGEXT_FIELD_MASK, METADATA_INHERIT, IIS_MD_UT_SERVER, MD_DEFAULT_EXTLOG_FIELDS);

    //
    // The default FTP site and its root (AddVRootsToMD).
    //

    AddKey(L"LM/MSFTPSVC/1");
    SetString(L"LM/MSFTPSVC/1", MD_KEY_TYPE, METADATA_NO_ATTRIBUTES, IIS_MD_UT_SERVER, L"IIsFtpServer");
    SetData(L"LM/MSFTPSVC/1", MD_SERVER_BINDINGS, METADATA_NO_ATTRIBUTES, IIS_MD_UT_SERVER, MULTISZ_METADATA,
            (PVOID)Bindings, sizeof(Bindings));

    SetDword(L"LM/MSFTPSVC/1", MD_SERVER_SIZE, METADATA_INHERIT, IIS_MD_UT_SERVER, 1);
    SetString(L"LM/MSFTPSVC/1", MD_SERVER_COMMENT, METADATA_INHERIT, IIS_MD_UT_SERVER, L"Default FTP Site");
    AddKey(L"LM/MSFTPSVC/1/ROOT");
    SetString(L"LM/MSFTPSVC/1/ROOT", MD_KEY_TYPE, METADATA_NO_ATTRIBUTES, IIS_MD_UT_SERVER, L"IIsFtpVirtualDir");
    SetString(L"LM/MSFTPSVC/1/ROOT", MD_VR_PATH, METADATA_INHERIT, IIS_MD_UT_FILE, FtpRoot);
    SetDword(L"LM/MSFTPSVC/1/ROOT", MD_ACCESS_PERM, METADATA_INHERIT, IIS_MD_UT_FILE, MD_ACCESS_READ);

    Admin->lpVtbl->CloseKey(Admin, Root);
    Result = Admin->lpVtbl->SaveData(Admin);
    if (FAILED(Result)) {
        Log("saving the metabase: %08lx", Result);
        MetabaseErrors += 1;
    }

    Admin->lpVtbl->Release(Admin);
    Log("the metabase: %lu errors", MetabaseErrors);
    return (BOOL)(MetabaseErrors == 0);
}

static
VOID
ControlService2 (
    IN PCWSTR Name,
    IN BOOL Start
    )

/*++

Routine Description:

    This function starts or stops a service and waits for it, a minute at
    most.

--*/

{
    SC_HANDLE Manager;
    SC_HANDLE Service;
    SERVICE_STATUS Status;
    ULONG Waited;
    BOOL Done;

    Manager = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (Manager == NULL) {
        Log("the service control manager: error %lu", GetLastError());
        return;
    }

    Service = OpenServiceW(Manager, Name, SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS);
    if (Service == NULL) {
        Log("the service %ls: error %lu", Name, GetLastError());
        CloseServiceHandle(Manager);
        return;
    }

    Done = Start ? StartServiceW(Service, 0, NULL) : ControlService(Service, SERVICE_CONTROL_STOP, &Status);
    if (!Done && GetLastError() != ERROR_SERVICE_ALREADY_RUNNING && GetLastError() != ERROR_SERVICE_NOT_ACTIVE) {
        Log("%ls %ls: error %lu", Start ? L"starting" : L"stopping", Name, GetLastError());

    } else {
        for (Waited = 0; Waited < 60; Waited += 1) {
            if (!QueryServiceStatus(Service, &Status) ||
                Status.dwCurrentState == (DWORD)(Start ? SERVICE_RUNNING : SERVICE_STOPPED)) {

                break;
            }

            Sleep(1000);
        }

        Log("%ls: state %lu, exit code %lu", Name, Status.dwCurrentState, Status.dwWin32ExitCode);
    }

    CloseServiceHandle(Service);
    CloseServiceHandle(Manager);
}

int
__cdecl
wmain (
    int argc,
    wchar_t **argv
    )
{
    static CONST PCWSTR Dlls[] = { L"metadata.dll", L"svcext.dll", L"coadmin.dll", L"iscomlog.dll", L"iislog.dll" };
    WCHAR Path[MAX_PATH];
    WCHAR User[LM20_UNLEN + 1];
    WCHAR Password[LM20_PWLEN + 1];
    HRESULT Result;
    ULONG Index;
    BOOL Filled;

    GetWindowsDirectoryW(Path, MAX_PATH - 16);
    wcscat(Path, L"\\pixpftp.log");
    LogFile = CreateFileW(Path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (LogFile != INVALID_HANDLE_VALUE) {
        SetFilePointer(LogFile, 0, NULL, FILE_END);
    }

    if (argc > 1 && _wcsicmp(argv[1], L"/stop") == 0) {
        ControlService2(L"MSFTPSVC", FALSE);
        ControlService2(L"IISADMIN", FALSE);
        return 0;
    }

    Log("pixpftp: the setup of the FTP service");

    //
    // The paths of the installation, which the metabase needs, then the DLLs
    // that register themselves.
    //

    Result = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(Result)) {
        Log("CoInitializeEx: %08lx", Result);
        return 1;
    }

    WritePaths();
    for (Index = 0; Index < sizeof(Dlls) / sizeof(Dlls[0]); Index += 1) {
        RegisterDll(Dlls[Index]);
    }

    //
    // The account of the anonymous user. Without it the service runs, and
    // lets the users of the machine in by their own names.
    //

    if (!MakeAccount(User, Password)) {
        User[0] = 0;
        Password[0] = 0;
    }

    //
    // The root of the FTP site, and the directory of the logs.
    //

    GetWindowsDirectoryW(Path, MAX_PATH - 32);
    wcscpy(Path + 2, L"\\Inetpub");
    CreateDirectoryW(Path, NULL);
    wcscat(Path, L"\\ftproot");
    if (!CreateDirectoryW(Path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        Log("%ls: error %lu", Path, GetLastError());
    }

    //
    // The metabase, and the service.
    //

    Filled = FillMetabase(User, Password, Path);
    RtlZeroMemory(Password, sizeof(Password));
    CoUninitialize();
    if (Filled) {
        ControlService2(L"MSFTPSVC", TRUE);
    }

    Log("pixpftp: done");
    if (LogFile != INVALID_HANDLE_VALUE) {
        CloseHandle(LogFile);
    }

    return Filled ? 0 : 1;
}
