//
// debugflags.h: DebugFlags, the debugging switches of COM+ in HKLM\Software\Microsoft\COM3\Debug
// (util\debug.cpp of the COM+ tree, which no tree has; written after the x86 XP SP1 binaries and the
// symbols of the published util.lib). Read once, by the static instance, when the DLL loads; a
// switch that is missing is written with its default ("N", or the DWORD's value).
//

#ifndef _DEBUGFLAGS_H_
#define _DEBUGFLAGS_H_

#include <windows.h>

class DebugFlags
{
public:
    static BOOL AutoAddTraceToContext()     { return sm_fAutoAddTraceToContext; }
    static BOOL __stdcall DebugBreakOnFailFast();
    static BOOL DebugBreakOnInitComPlus()   { return sm_fDebugBreakOnInitComPlus; }
    static BOOL DebugBreakOnLoadComsvcs()   { return sm_fDebugBreakOnLoadComsvcs; }
    static BOOL TraceActivityModule()       { return sm_fTraceActivityModule; }
    static BOOL TraceContextCreation()      { return sm_fTraceContextCreation; }
    static BOOL TraceInfrastructureCalls()  { return sm_fTraceInfrastructureCalls; }
    static BOOL TraceSTAPool()              { return sm_fTraceSTAPool; }
    static BOOL TraceSecurity()             { return sm_fTraceSecurity; }
    static BOOL TraceSecurityPM()           { return sm_fTraceSecurityPM; }
    static DWORD EventDispatchTime()        { return sm_dwEventDispatchTime; }

    static BOOL sm_fAutoAddTraceToContext;
    static BOOL sm_fDebugBreakOnFailFast;
    static BOOL sm_fDebugBreakOnInitComPlus;
    static BOOL sm_fDebugBreakOnLoadComsvcs;
    static BOOL sm_fTraceActivityModule;
    static BOOL sm_fTraceContextCreation;
    static BOOL sm_fTraceInfrastructureCalls;
    static BOOL sm_fTraceSTAPool;
    static BOOL sm_fTraceSecurity;
    static BOOL sm_fTraceSecurityPM;
    static DWORD sm_dwEventDispatchTime;

private:
    DebugFlags();
    static void __stdcall InitBoolean(HKEY hKey, LPCWSTR pwszName, BOOL *pf);
    static void __stdcall InitDWORD(HKEY hKey, LPCWSTR pwszName, DWORD *pdw);
    static DebugFlags sm_singleton;
};

#endif
