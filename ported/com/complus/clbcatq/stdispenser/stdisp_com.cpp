//
// stdisp_com.cpp: the COM side of the Simple Tables v1 dispenser of COM+ (comcat\stdispenser\
// stdisp_com.cpp of the COM+ tree, which no tree has): the static dispenser object, its IUnknown and
// IClassFactory, its class object and the registration of CLSID_STDispenser. Written after the x86
// XP SP1 clbcatq.dll; the address of each function is at its definition.
//

#include "stdispenser.h"
#include "clbcatq.h"
#include "comrn.h"

// {15b0bb4c-0f7d-11d1-b21f-00c04fb9473f} (770227dc)
const CLSID CLSID_STDispenser = {0x15b0bb4c, 0x0f7d, 0x11d1, {0xb2, 0x1f, 0x00, 0xc0, 0x4f, 0xb9, 0x47, 0x3f}};

// The dispenser (7703db80)
CSTDispenser g_STDispenser;

// 7700b464
STDMETHODIMP CSTDispenser::QueryInterface(REFIID riid, LPVOID* ppv)
{
	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;

	ASSERT(riid != IID_ISessionInformation);
	if (riid == IID_IUnknown)
		*ppv = static_cast<IClassFactory*>(this);
	if (riid == IID_IClassFactory)
		*ppv = static_cast<IClassFactory*>(this);
	if (riid == IID_ISimpleTableDispenser)
		*ppv = static_cast<ISimpleTableDispenser*>(this);
	if (riid == IID_ISimpleTableDispenserWiring)
		*ppv = static_cast<ISimpleTableDispenserWiring*>(this);
	if (NULL == *ppv)
		return E_NOINTERFACE;
	static_cast<ISimpleTableDispenser*>(this)->AddRef();
	return S_OK;
}

// 76fe6dca: (a static object)
STDMETHODIMP_(ULONG) CSTDispenser::AddRef()
{
	return 2;
}

// 76fe6dd0
STDMETHODIMP_(ULONG) CSTDispenser::Release()
{
	return 1;
}

// 7700b52e
STDMETHODIMP CSTDispenser::CreateInstance(IUnknown* pUnkOuter, REFIID riid, LPVOID* ppv)
{
	if (NULL != pUnkOuter)
		return CLASS_E_NOAGGREGATION;
	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;
	return QueryInterface(riid, ppv);
}

// 76ff380f (shared by the class objects of clbcatq.dll: the binary keeps no lock count)
STDMETHODIMP CSTDispenser::LockServer(BOOL fLock)
{
	return S_OK;
}

// 7700b562: the class object of CLSID_STDispenser (the dispenser itself)
HRESULT STDispenserGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
	if (rclsid != CLSID_STDispenser)
		return CLASS_E_CLASSNOTAVAILABLE;
	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;
	return g_STDispenser.QueryInterface(riid, ppv);
}

static const WCHAR wszCLSIDKey[] = L"SOFTWARE\\Classes\\CLSID";                    // 7703d8b8
static const WCHAR wszSTDispenserCLSID[] = L"{15b0bb4c-0f7d-11D1-b21f-00C04Fb9473f}";  // 77032f98

// 7700b178: HKLM\SOFTWARE\Classes\CLSID\{15b0bb4c-...}, made again: InprocServer32 = this module,
// ThreadingModel = Both
HRESULT STDispenserRegister()
{
	IRegNodeDispenser*  pIRND = NULL;
	IRegNode*           pIRN = NULL;
	HRESULT             hr;

	hr = GetRegNodeDispenser(&pIRND);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRND->GetRegNodeFromRegistry(wszRN_LOCAL_MACHINE, HKEY_LOCAL_MACHINE, wszCLSIDKey, wszRN_UNNAMED_VALUE, KEY_ALL_ACCESS, &pIRN);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszSTDispenserCLSID, wszRN_UNNAMED_VALUE);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToParentKeyOfKey();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->DeleteChildKeyAndDescendants(wszSTDispenserCLSID);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszSTDispenserCLSID, wszRN_UNNAMED_VALUE);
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

// 7700b365
HRESULT STDispenserUnregister()
{
	IRegNodeDispenser*  pIRND = NULL;
	IRegNode*           pIRN = NULL;
	HRESULT             hr;

	hr = GetRegNodeDispenser(&pIRND);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRND->GetRegNodeFromRegistry(wszRN_LOCAL_MACHINE, HKEY_LOCAL_MACHINE, wszCLSIDKey, wszRN_UNNAMED_VALUE, KEY_ALL_ACCESS, &pIRN);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszSTDispenserCLSID, wszRN_UNNAMED_VALUE);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToParentKeyOfKey();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->DeleteChildKeyAndDescendants(wszSTDispenserCLSID);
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
