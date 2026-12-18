// wcdsetup.cpp: wcdsetup.exe /install | /uninstall, run from the WinCDEmu directory of the card. It does what
// WinCDEmu's own installer does (its _distr/*.xic and uninstall.exe /UPDATE), whose installer stub and package
// builder are not part of its source:
//   - the device of the virtual CD bus, root\BazisVirtualCDBus, made and given its driver from
//     BazisVirtualCDBus.inf beside this program ("instroot" of drivers.xic);
//   - the Explorer extension and the autorun disabler registered (regsvr32 of arm64\WinCDEmuContextMenu.dll
//     and arm64\VirtualAutorunDisablerPS.dll, arm64\VirtualAutorunDisabler.exe /RegServer);
//   - the image types opened by vmnt64.exe (iso, cue, img, nrg, mds, ccd: main.xic).
// /uninstall undoes them. The exit code is 0, or the Win32 error of the step that failed.
#include <windows.h>
#include <setupapi.h>
#include <newdev.h>
#include <stdio.h>

static WCHAR g_Dir[MAX_PATH];
// (the names of the 64-bit build, as WinCDEmu's x64 build has them, and of the 32-bit one, as its x86 build has them;
// the directory of the COM servers and the driver is named after the machine)
#ifdef _WIN64
#define SUB L"arm64"
#define VMNT L"vmnt64.exe"
#else
#define SUB L"arm"
#define VMNT L"vmnt.exe"
#endif
static const WCHAR g_HwId[] = L"root\\BazisVirtualCDBus";
// (the class of the device, as the INF has it: SCSIAdapter)
static const GUID g_ClassGuid = {0x4d36e97b, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};

static DWORD Fail(const WCHAR *what, DWORD err)
{
    fwprintf(stderr, L"wcdsetup: %s: error %lu\n", what, err);
    return err ? err : 1;
}

// the devices whose hardware IDs name g_HwId: Remove each when remove, else report whether there is one
static bool FindDevices(bool remove)
{
    HDEVINFO h = SetupDiGetClassDevsW(NULL, NULL, NULL, DIGCF_ALLCLASSES);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    bool found = false;
    SP_DEVINFO_DATA d = {sizeof(d)};
    for (DWORD i = 0; SetupDiEnumDeviceInfo(h, i, &d); i++) {
        WCHAR ids[1024] = {0};
        if (!SetupDiGetDeviceRegistryPropertyW(h, &d, SPDRP_HARDWAREID, NULL, (BYTE *)ids, sizeof(ids) - 2 * sizeof(WCHAR), NULL))
            continue;
        for (WCHAR *p = ids; *p; p += wcslen(p) + 1)
            if (!_wcsicmp(p, g_HwId)) {
                found = true;
                if (remove)
                    SetupDiCallClassInstaller(DIF_REMOVE, h, &d);
                break;
            }
    }
    SetupDiDestroyDeviceInfoList(h);
    return found;
}

static DWORD InstallDevice()
{
    WCHAR inf[MAX_PATH];
    _snwprintf(inf, MAX_PATH, L"%s\\BazisVirtualCDBus.inf", g_Dir);
    if (!FindDevices(false)) {
        HDEVINFO h = SetupDiCreateDeviceInfoList(&g_ClassGuid, NULL);
        if (h == INVALID_HANDLE_VALUE)
            return Fail(L"SetupDiCreateDeviceInfoList", GetLastError());
        SP_DEVINFO_DATA d = {sizeof(d)};
        WCHAR ids[64] = {0};
        wcscpy(ids, g_HwId);
        DWORD err = 0;
        if (!SetupDiCreateDeviceInfoW(h, L"SCSIAdapter", &g_ClassGuid, NULL, NULL, DICD_GENERATE_ID, &d))
            err = Fail(L"SetupDiCreateDeviceInfo", GetLastError());
        else if (!SetupDiSetDeviceRegistryPropertyW(h, &d, SPDRP_HARDWAREID, (BYTE *)ids, (DWORD)((wcslen(ids) + 2) * sizeof(WCHAR))))
            err = Fail(L"SetupDiSetDeviceRegistryProperty", GetLastError());
        else if (!SetupDiCallClassInstaller(DIF_REGISTERDEVICE, h, &d))
            err = Fail(L"DIF_REGISTERDEVICE", GetLastError());
        SetupDiDestroyDeviceInfoList(h);
        if (err)
            return err;
    }
    BOOL reboot = FALSE;
    if (!UpdateDriverForPlugAndPlayDevicesW(NULL, g_HwId, inf, INSTALLFLAG_FORCE, &reboot))
        return Fail(L"UpdateDriverForPlugAndPlayDevices", GetLastError());
    if (reboot)
        wprintf(L"wcdsetup: the driver takes effect after a restart\n");
    return 0;
}

// DllRegisterServer or DllUnregisterServer of arm64\NAME
static DWORD RegisterDll(const WCHAR *name, bool reg)
{
    WCHAR path[MAX_PATH];
    _snwprintf(path, MAX_PATH, L"%s\\" SUB L"\\%s", g_Dir, name);
    HMODULE m = LoadLibraryW(path);
    if (!m)
        return Fail(path, GetLastError());
    typedef HRESULT (STDAPICALLTYPE *REGFN)(void);
    REGFN f = (REGFN)GetProcAddress(m, reg ? "DllRegisterServer" : "DllUnregisterServer");
    HRESULT hr = f ? f() : HRESULT_FROM_WIN32(GetLastError());
    FreeLibrary(m);
    return FAILED(hr) ? Fail(path, (DWORD)hr) : 0;
}

// arm64\VirtualAutorunDisabler.exe ARG, waited for
static DWORD RunServer(const WCHAR *arg)
{
    WCHAR cmd[2 * MAX_PATH];
    _snwprintf(cmd, 2 * MAX_PATH, L"\"%s\\" SUB L"\\VirtualAutorunDisabler.exe\" %s", g_Dir, arg);
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
        return Fail(L"VirtualAutorunDisabler.exe", GetLastError());
    WaitForSingleObject(pi.hProcess, 30000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code ? Fail(L"VirtualAutorunDisabler.exe", code) : 0;
}

static LONG SetValue(const WCHAR *key, const WCHAR *value)
{
    HKEY k;
    LONG e = RegCreateKeyExW(HKEY_CLASSES_ROOT, key, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL);
    if (e)
        return e;
    e = RegSetValueExW(k, NULL, 0, REG_SZ, (const BYTE *)value, (DWORD)((wcslen(value) + 1) * sizeof(WCHAR)));
    RegCloseKey(k);
    return e;
}

// (SHDeleteKey of shlwapi: a key and all beneath it)
static void DeleteTree(HKEY root, const WCHAR *key)
{
    HKEY k;
    if (RegOpenKeyExW(root, key, 0, KEY_ALL_ACCESS, &k) == 0) {
        WCHAR sub[256];
        while (RegEnumKeyW(k, 0, sub, 256) == 0) {
            WCHAR full[512];
            _snwprintf(full, 512, L"%s\\%s", key, sub);
            DeleteTree(root, full);
        }
        RegCloseKey(k);
    }
    RegDeleteKeyW(root, key);
}

static const struct { const WCHAR *ext, *cls, *desc; } g_Types[] = {
    {L"iso", L"BazisVirtualCD.Iso", L"ISO CD/DVD image"},
    {L"cue", L"BazisVirtualCD.Cue", L"CUE Sheet for CD/DVD image"},
    {L"img", L"BazisVirtualCD.Img", L"Raw CD/DVD image"},
    {L"nrg", L"BazisVirtualCD.Nrg", L"Nero CD/DVD image"},
    {L"mds", L"BazisVirtualCD.Mds", L"Alcohol CD/DVD image"},
    {L"ccd", L"BazisVirtualCD.Ccd", L"CloneCD CD/DVD image"},
};

static DWORD Associate(bool add)
{
    WCHAR open[2 * MAX_PATH], key[MAX_PATH];
    _snwprintf(open, 2 * MAX_PATH, L"\"%s\\" VMNT L"\" \"%%1\"", g_Dir);
    if (!add) {
        for (size_t i = 0; i < sizeof(g_Types) / sizeof(g_Types[0]); i++)
            DeleteTree(HKEY_CLASSES_ROOT, g_Types[i].cls);
        DeleteTree(HKEY_CLASSES_ROOT, L"Applications\\" VMNT);
        return 0;
    }
    LONG e = SetValue(L"Applications\\" VMNT L"\\shell\\open\\command", open);
    for (size_t i = 0; !e && i < sizeof(g_Types) / sizeof(g_Types[0]); i++) {
        _snwprintf(key, MAX_PATH, L".%s", g_Types[i].ext);
        e = SetValue(key, g_Types[i].cls);
        if (!e)
            e = SetValue(g_Types[i].cls, g_Types[i].desc);
        _snwprintf(key, MAX_PATH, L"%s\\DefaultIcon", g_Types[i].cls);
        if (!e)
            e = SetValue(key, L"%SystemRoot%\\System32\\shell32.dll,11");
        _snwprintf(key, MAX_PATH, L"%s\\shell\\open\\command", g_Types[i].cls);
        if (!e)
            e = SetValue(key, open);
    }
    return e ? Fail(L"the image types", (DWORD)e) : 0;
}

int wmain(int argc, WCHAR **argv)
{
    bool install = argc == 2 && !_wcsicmp(argv[1], L"/install");
    if (!install && !(argc == 2 && !_wcsicmp(argv[1], L"/uninstall"))) {
        fwprintf(stderr, L"usage: wcdsetup /install | /uninstall\n");
        return 2;
    }
    GetModuleFileNameW(NULL, g_Dir, MAX_PATH);
    WCHAR *p = wcsrchr(g_Dir, L'\\');
    if (p)
        *p = 0;
    CoInitialize(NULL);
    DWORD e;
    if (install) {
        e = InstallDevice();
        if (!e)
            e = RegisterDll(L"VirtualAutorunDisablerPS.dll", true);
        if (!e)
            e = RunServer(L"/RegServer");
        if (!e)
            e = RegisterDll(L"WinCDEmuContextMenu.dll", true);
        if (!e)
            e = Associate(true);
    } else {
        FindDevices(true);
        RegisterDll(L"WinCDEmuContextMenu.dll", false);
        RunServer(L"/UnregServer");
        RegisterDll(L"VirtualAutorunDisablerPS.dll", false);
        e = Associate(false);
    }
    CoUninitialize();
    return (int)e;
}
