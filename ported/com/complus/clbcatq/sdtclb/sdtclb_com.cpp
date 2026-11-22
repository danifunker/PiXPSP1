//
// sdtclb_com.cpp: the COM side of the data tables of the Simple Tables v1 over the .clb files of COM+
// (comcat\sdtclb\sdtclb_com.cpp of the COM+ tree, which no tree has): the static class object of
// CLSID_CLBDataTable, which gives the static data table dispenser, and its registration. Written after
// the x86 XP SP1 clbcatq.dll; the address of each function is at its definition.
//

#include "sdtclb.h"
#include "clbcatq.h"
#include "comrn.h"

// {07d26616-6136-11d1-8c9c-00c04fc3261d} (76fdf2f8)
const CLSID CLSID_CLBDataTable = {0x07d26616, 0x6136, 0x11d1, {0x8c, 0x9c, 0x00, 0xc0, 0x4f, 0xc3, 0x26, 0x1d}};

extern CCLBDataTableDispenser g_CLBDataTableDispenser;

// The class object (7703db8c)
static CCLBDTDispenser g_CLBDTDispenser;

// 7700bf7f
STDMETHODIMP CCLBDTDispenser::QueryInterface(REFIID riid, LPVOID* ppv)
{
	if (riid == IID_IClassFactory || riid == IID_IUnknown)
	{
		*ppv = this;
		AddRef();
		return S_OK;
	}
	*ppv = NULL;
	return E_NOINTERFACE;
}

// 76fe6dd0 (a static object)
STDMETHODIMP_(ULONG) CCLBDTDispenser::AddRef()
{
	return 1;
}

// 76fe6dd0
STDMETHODIMP_(ULONG) CCLBDTDispenser::Release()
{
	return 1;
}

// 7700c367
STDMETHODIMP CCLBDTDispenser::CreateInstance(IUnknown* pUnkOuter, REFIID riid, LPVOID* ppv)
{
	*ppv = NULL;
	if (NULL != pUnkOuter)
		return CLASS_E_NOAGGREGATION;
	return g_CLBDataTableDispenser.QueryInterface(riid, ppv);
}

// 76ff380f
STDMETHODIMP CCLBDTDispenser::LockServer(BOOL fLock)
{
	return S_OK;
}

// 7700c018
HRESULT SdtClbGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
	*ppv = NULL;
	if (rclsid != CLSID_CLBDataTable)
		return CLASS_E_CLASSNOTAVAILABLE;
	return g_CLBDTDispenser.QueryInterface(riid, ppv);
}

static const WCHAR wszCLSIDKey[] = L"SOFTWARE\\Classes\\CLSID";                    // 7703d8b8
static const WCHAR wszCLBDataTableCLSID[] = L"{07D26616-6136-11D1-8C9C-00C04FC3261D}";

// 7700c04e: HKLM\SOFTWARE\Classes\CLSID\{07D26616-...}, made again: InprocServer32 = this module,
// ThreadingModel = Both
HRESULT SdtClbRegister()
{
	IRegNodeDispenser*  pIRND = NULL;
	IRegNode*           pIRN = NULL;
	HRESULT             hr;

	hr = GetRegNodeDispenser(&pIRND);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRND->GetRegNodeFromRegistry(wszRN_LOCAL_MACHINE, HKEY_LOCAL_MACHINE, wszCLSIDKey, wszRN_UNNAMED_VALUE, KEY_ALL_ACCESS, &pIRN);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszCLBDataTableCLSID, wszRN_UNNAMED_VALUE);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToParentKeyOfKey();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->DeleteChildKeyAndDescendants(wszCLBDataTableCLSID);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszCLBDataTableCLSID, wszRN_UNNAMED_VALUE);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(L"InprocServer32", wszRN_UNNAMED_VALUE);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->SetTypeSizeContent(REG_SZ, (lstrlenW(g_wszModuleFileName) + 1) * sizeof(WCHAR), (const BYTE*) g_wszModuleFileName);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszRN_CURRENT_KEY, L"ThreadingModel");
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->SetTypeSizeContent(REG_SZ, (ULONG) (wcslen(L"Both") + 1) * sizeof(WCHAR), (const BYTE*) L"Both");
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = S_OK;

Cleanup:
	if (NULL != pIRND)
	{
		pIRND->Release();
		pIRND = NULL;
	}
	if (NULL != pIRN)
		pIRN->Release();
	return hr;
}

// 7700c259
HRESULT SdtClbUnregister()
{
	IRegNodeDispenser*  pIRND = NULL;
	IRegNode*           pIRN = NULL;
	HRESULT             hr;

	hr = GetRegNodeDispenser(&pIRND);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRND->GetRegNodeFromRegistry(wszRN_LOCAL_MACHINE, HKEY_LOCAL_MACHINE, wszCLSIDKey, wszRN_UNNAMED_VALUE, KEY_ALL_ACCESS, &pIRN);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszCLBDataTableCLSID, wszRN_UNNAMED_VALUE);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToParentKeyOfKey();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->DeleteChildKeyAndDescendants(wszCLBDataTableCLSID);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = S_OK;

Cleanup:
	if (NULL != pIRND)
	{
		pIRND->Release();
		pIRND = NULL;
	}
	if (NULL != pIRN)
		pIRN->Release();
	return hr;
}
