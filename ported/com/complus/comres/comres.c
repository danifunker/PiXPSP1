/*++

    comres.c: the code of COMRes.dll, the resource DLL of COM+ (XP SP1), written after the x86 image of
    the CD (no tree has its source). The DLL entry keeps the module handle, which COMResModuleInstance
    returns: comsvcs, the catalog and the setup of COM+ load their strings, dialogs and messages from
    it.

--*/

#include <windows.h>

static HINSTANCE ComResInstance;

BOOL
WINAPI
DllMain(
    HINSTANCE Instance,
    DWORD Reason,
    LPVOID Reserved
    )
{
    UNREFERENCED_PARAMETER(Reserved);

    switch (Reason) {
    case DLL_PROCESS_DETACH:
        return TRUE;

    case DLL_PROCESS_ATTACH:
        ComResInstance = Instance;
        DisableThreadLibraryCalls(Instance);
        return TRUE;

    default:

        //
        // (The thread notifications are disabled at the attach; the image
        // answers FALSE to them.)
        //

        return FALSE;
    }
}

HINSTANCE
WINAPI
COMResModuleInstance(
    VOID
    )
{
    return ComResInstance;
}
