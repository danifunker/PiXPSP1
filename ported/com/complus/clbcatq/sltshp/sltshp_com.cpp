//
// sltshp_com.cpp: the COM side of the shapeless table of the Simple Tables v1 of COM+ (comcat\sltshp\
// sltshp_com.cpp of the COM+ tree, which no tree has): the object's IUnknown and IClassFactory, its
// class object and the registration of CLSID_SLTShapeless. Written after the x86 XP SP1 clbcatq.dll;
// the address of each function is at its definition.
//

#include "sltshp.h"
#include "clbcatq.h"
#include "comrn.h"

// {31430c59-bed1-11d1-8de8-00c04fc2e0c7} (76fdae44)
const CLSID CLSID_SLTShapeless = {0x31430c59, 0xbed1, 0x11d1, {0x8d, 0xe8, 0x00, 0xc0, 0x4f, 0xc2, 0xe0, 0xc7}};

// 7700f45b
CSLTShapeless::CSLTShapeless()
{
	m_cRef = 0;
	m_fIsDataTable = FALSE;
	m_fTable = 0;
}

// 7700f028 (the cursor releases the cache)
CSLTShapeless::~CSLTShapeless()
{
}

// 7700eda7: the class object and logic table dispenser until GetTable, then the table (writable
// unless read-only)
STDMETHODIMP CSLTShapeless::QueryInterface(REFIID riid, LPVOID* ppv)
{
	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;
	if (!m_fIsDataTable)
	{
		if (riid == IID_IUnknown)
			*ppv = static_cast<IClassFactory*>(this);
		if (riid == IID_IClassFactory)
			*ppv = static_cast<IClassFactory*>(this);
		if (riid == IID_ISimpleLogicTableDispenser)
			*ppv = static_cast<ISimpleLogicTableDispenser*>(this);
	}
	else
	{
		if (riid == IID_IUnknown)
			*ppv = static_cast<ISimpleTableWrite*>(this);
		if (riid == IID_ISimpleTableRead)
			*ppv = static_cast<ISimpleTableWrite*>(this);
		if (riid == IID_ISimpleTableWrite && !(m_fTable & fST_TABLE_READONLY))
			*ppv = static_cast<ISimpleTableWrite*>(this);
		if (riid == IID_ISimpleTableControl)
			*ppv = static_cast<ISimpleTableControl*>(this);
		if (riid == IID_ISimpleTableMarshall)
			*ppv = static_cast<ISimpleTableMarshall*>(this);
	}
	if (NULL == *ppv)
		return E_NOINTERFACE;
	static_cast<ISimpleTableWrite*>(this)->AddRef();
	return S_OK;
}

// 7700ee8d
STDMETHODIMP_(ULONG) CSLTShapeless::AddRef()
{
	return InterlockedIncrement(&m_cRef);
}

// 7700ee9e
STDMETHODIMP_(ULONG) CSLTShapeless::Release()
{
	LONG cRef = InterlockedDecrement(&m_cRef);
	if (0 == cRef)
		delete this;
	return cRef;
}

// 7700eec8: the object itself, as its logic table dispenser
STDMETHODIMP CSLTShapeless::CreateInstance(IUnknown* pUnkOuter, REFIID riid, LPVOID* ppv)
{
	ASSERT(!m_fIsDataTable);
	if (m_fIsDataTable)
		return E_UNEXPECTED;
	if (NULL != pUnkOuter)
		return CLASS_E_NOAGGREGATION;
	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;
	if (riid == IID_IUnknown || riid == IID_ISimpleLogicTableDispenser)
		return static_cast<ISimpleTableWrite*>(this)->QueryInterface(riid, ppv);
	return E_NOINTERFACE;
}

// 7700ef50
STDMETHODIMP CSLTShapeless::LockServer(BOOL fLock)
{
	ASSERT(!m_fIsDataTable);
	return m_fIsDataTable ? E_UNEXPECTED : S_OK;
}

// 7700ef7f: a new object, with its cache, for each class object asked for
HRESULT SltShpGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
	CSLTShapeless*  pObject;
	HRESULT         hr;

	if (rclsid != CLSID_SLTShapeless)
		return CLASS_E_CLASSNOTAVAILABLE;
	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;
	pObject = new CSLTShapeless;
	if (NULL == pObject)
		return E_OUTOFMEMORY;
	hr = pObject->m_Cursor.InternalSimpleInitialize();
	if (S_OK == hr)
	{
		hr = static_cast<ISimpleTableWrite*>(pObject)->QueryInterface(riid, ppv);
		if (SUCCEEDED(hr))
			return S_OK;
		*ppv = NULL;
	}
	delete pObject;
	return hr;
}

static const WCHAR wszCLSIDKey[] = L"SOFTWARE\\Classes\\CLSID";                    // 7703d8b8
static const WCHAR wszSLTShapelessCLSID[] = L"{31430c59-bed1-11D1-8De8-00C04FC2E0C7}";

// 7700eabb: HKLM\SOFTWARE\Classes\CLSID\{31430c59-...}, made again: InprocServer32 = this module,
// ThreadingModel = Both
HRESULT SltShpRegister()
{
	IRegNodeDispenser*  pIRND = NULL;
	IRegNode*           pIRN = NULL;
	HRESULT             hr;

	hr = GetRegNodeDispenser(&pIRND);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRND->GetRegNodeFromRegistry(wszRN_LOCAL_MACHINE, HKEY_LOCAL_MACHINE, wszCLSIDKey, wszRN_UNNAMED_VALUE, KEY_ALL_ACCESS, &pIRN);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszSLTShapelessCLSID, wszRN_UNNAMED_VALUE);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToParentKeyOfKey();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->DeleteChildKeyAndDescendants(wszSLTShapelessCLSID);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszSLTShapelessCLSID, wszRN_UNNAMED_VALUE);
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

// 7700eca8
HRESULT SltShpUnregister()
{
	IRegNodeDispenser*  pIRND = NULL;
	IRegNode*           pIRN = NULL;
	HRESULT             hr;

	hr = GetRegNodeDispenser(&pIRND);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRND->GetRegNodeFromRegistry(wszRN_LOCAL_MACHINE, HKEY_LOCAL_MACHINE, wszCLSIDKey, wszRN_UNNAMED_VALUE, KEY_ALL_ACCESS, &pIRN);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToDescendantOrCreate(wszSLTShapelessCLSID, wszRN_UNNAMED_VALUE);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->MoveToParentKeyOfKey();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pIRN->DeleteChildKeyAndDescendants(wszSLTShapelessCLSID);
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
