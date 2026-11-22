//
// debug.cpp: DebugFlags, the debugging switches of COM+ (shared\util\debug.cpp of the COM+ tree,
// which no tree has). Written after the x86 XP SP1 binaries (the copy in colbact.dll) and the
// symbols and types of the published util.lib. The key is opened for all access, or else for
// reading; a switch is "Y" or "N" (REG_SZ), written as its default when missing.
//

#include <windows.h>
#include "debugflags.h"

BOOL DebugFlags::sm_fAutoAddTraceToContext;
BOOL DebugFlags::sm_fDebugBreakOnFailFast;
BOOL DebugFlags::sm_fDebugBreakOnInitComPlus;
BOOL DebugFlags::sm_fDebugBreakOnLoadComsvcs;
BOOL DebugFlags::sm_fTraceActivityModule;
BOOL DebugFlags::sm_fTraceContextCreation;
BOOL DebugFlags::sm_fTraceInfrastructureCalls;
BOOL DebugFlags::sm_fTraceSTAPool;
BOOL DebugFlags::sm_fTraceSecurity;
BOOL DebugFlags::sm_fTraceSecurityPM;
DWORD DebugFlags::sm_dwEventDispatchTime;

DebugFlags DebugFlags::sm_singleton;

BOOL __stdcall DebugFlags::DebugBreakOnFailFast()
{
    return sm_fDebugBreakOnFailFast;
}

void __stdcall DebugFlags::InitBoolean(HKEY hKey, LPCWSTR pwszName, BOOL *pf)
{
    WCHAR wsz[120];
    DWORD cb = sizeof(wsz) / 2;

    //
    // (The binary passes half the buffer as its size.)
    //

    if (RegQueryValueExW(hKey, pwszName, NULL, NULL, (BYTE *)wsz, &cb) == ERROR_SUCCESS) {
        WCHAR wch = wsz[0] & 0xffdf;

        if (wch == L'Y') {
            *pf = TRUE;
        }

        if (wch == L'N') {
            *pf = FALSE;
        }

    } else {
        wsz[0] = *pf ? L'Y' : L'N';
        wsz[1] = 0;
        RegSetValueExW(hKey, pwszName, 0, REG_SZ, (BYTE *)wsz, 2 * sizeof(WCHAR));
    }
}

void __stdcall DebugFlags::InitDWORD(HKEY hKey, LPCWSTR pwszName, DWORD *pdw)
{
    DWORD dwType = REG_DWORD;
    DWORD cb = sizeof(DWORD);

    if (RegQueryValueExW(hKey, pwszName, NULL, &dwType, (BYTE *)pdw, &cb) != ERROR_SUCCESS) {
        RegSetValueExW(hKey, pwszName, 0, REG_DWORD, (BYTE *)pdw, cb);
    }
}

DebugFlags::DebugFlags()
{
    HKEY hKey;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\COM3\\Debug", 0, KEY_ALL_ACCESS, &hKey) != ERROR_SUCCESS &&
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\COM3\\Debug", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {

        return;
    }

    InitBoolean(hKey, L"AutoAddTraceToContext", &sm_fAutoAddTraceToContext);
    InitBoolean(hKey, L"DebugBreakOnFailFast", &sm_fDebugBreakOnFailFast);
    InitBoolean(hKey, L"DebugBreakOnInitComPlus", &sm_fDebugBreakOnInitComPlus);
    InitBoolean(hKey, L"DebugBreakOnLoadComsvcs", &sm_fDebugBreakOnLoadComsvcs);
    InitBoolean(hKey, L"TraceActivityModule", &sm_fTraceActivityModule);
    InitBoolean(hKey, L"TraceContextCreation", &sm_fTraceContextCreation);
    InitBoolean(hKey, L"TraceInfrastructureCalls", &sm_fTraceInfrastructureCalls);
    InitBoolean(hKey, L"TraceSTAPool", &sm_fTraceSTAPool);
    InitBoolean(hKey, L"TraceSecurity", &sm_fTraceSecurity);
    InitBoolean(hKey, L"TraceSecurityPM", &sm_fTraceSecurityPM);

    //
    // (The value is named EventDispatchTtime in the binary.)
    //

    InitDWORD(hKey, L"EventDispatchTtime", &sm_dwEventDispatchTime);
    RegCloseKey(hKey);
}
