//
// mfcsubs.cpp: what MfcSubs.dll (COM+'s MFC subset) has of its own, beside the MFC 4.2 sources of
// this directory: its entry, HashKey of a GUID, the resource functions (MfcSubs.dll has no
// resources and does not link user32: they return 0) and CSyncObject (afxmt.h of MFC, mtcore.cpp
// without the name the debug build keeps). Written after the x86 MfcSubs.dll of XP SP1:
//   DllMain 6199111e (the C run-time's default one), HashKey(REFGUID) 61991775,
//   AfxLoadString 61991cb7, AfxExtractSubString 61991cbc, CString::LoadString 61991cc1,
//   CSyncObject 61993060 (constructor), 6199306f (destructor), 6199304b (Lock).
//

#include "stdafx.h"

// The entry (_DllMainCRTStartup's DllMain): no thread notifications
BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID /* lpReserved */)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(hInstance);
    return TRUE;
}

/////////////////////////////////////////////////////////////////////////////
// HashKey of a GUID (the maps of COM+ keyed by CLSID / IID): its first 32 bits

UINT AFXAPI HashKey(REFGUID key)
{
    return key.Data1;
}

/////////////////////////////////////////////////////////////////////////////
// Resources: none

int AFXAPI AfxLoadString(UINT /* nIDS */, LPTSTR /* lpszBuf */, UINT /* nMaxBuf */)
{
    return 0;
}

BOOL AFXAPI AfxExtractSubString(CString& /* rString */, LPCTSTR /* lpszFullString */,
    int /* iSubString */, TCHAR /* chSep */)
{
    return FALSE;
}

BOOL CString::LoadString(UINT /* nID */)
{
    return FALSE;
}

/////////////////////////////////////////////////////////////////////////////
// CSyncObject

CSyncObject::CSyncObject(LPCTSTR /* pstrName */)
{
    m_hObject = NULL;
}

CSyncObject::~CSyncObject()
{
    if (m_hObject != NULL)
    {
        ::CloseHandle(m_hObject);
        m_hObject = NULL;
    }
}

BOOL CSyncObject::Lock(DWORD dwTimeout)
{
    if (::WaitForSingleObject(m_hObject, dwTimeout) == WAIT_OBJECT_0)
        return TRUE;
    else
        return FALSE;
}
