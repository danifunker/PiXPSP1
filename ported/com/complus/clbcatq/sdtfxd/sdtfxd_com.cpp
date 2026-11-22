//
// sdtfxd_com.cpp: the COM side of the fixed tables of the Simple Tables v1 of COM+ (comcat\sdtfxdr\
// sdtfxd_com.cpp of the COM+ tree, which no tree has): the object's IUnknown and IClassFactory, its class
// object and the registration of CLSID_STFixedTables. Written after the x86 XP SP1 clbcatq.dll; the
// address of each function is at its definition.
//

#include "sdtfxd.h"
#include "clbcatq.h"

// {819469d2-d0cf-11d1-8e0b-00c04fc2e0c7} (76fe06bc)
const CLSID CLSID_STFixedTables = {0x819469d2, 0xd0cf, 0x11d1, {0x8e, 0x0b, 0x00, 0xc0, 0x4f, 0xc2, 0xe0, 0xc7}};

static const WCHAR wszCLSIDKey[] = L"SOFTWARE\\Classes\\CLSID";                    // 7703d8b8
static const WCHAR wszSTFixedTablesCLSID[] = L"{819469D2-D0CF-11d1-8E0B-00C04FC2E0C7}"; // 77033a70

// 7700e9ed
CSDTFxd::CSDTFxd()
{
	m_pmapTidToWire = NULL;
	m_iRow = 0;
	m_fTable = fST_TABLE_READONLY | fST_TABLE_NONMARSHALLABLE;
	m_cRef = 0;
	m_fIsTable = FALSE;
}

// 7700e52c
CSDTFxd::~CSDTFxd()
{
}

// 7700e3fa: the class object and data table dispenser until GetTable, then the table
STDMETHODIMP CSDTFxd::QueryInterface(REFIID riid, LPVOID* ppv)
{
	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;
	if (!m_fIsTable)
	{
		if (riid == IID_ISimpleDataTableDispenser)
			*ppv = static_cast<ISimpleDataTableDispenser*>(this);
		else if (riid == IID_IClassFactory)
			*ppv = static_cast<IClassFactory*>(this);
		else if (riid == IID_IUnknown)
			*ppv = static_cast<ISimpleDataTableDispenser*>(this);
	}
	else
	{
		if (riid == IID_ISimpleTableRead || riid == IID_IUnknown)
			*ppv = static_cast<ISimpleTableRead*>(this);
	}
	if (NULL == *ppv)
		return E_NOINTERFACE;
	static_cast<IClassFactory*>(this)->AddRef();
	return S_OK;
}

// 7700e3bf
STDMETHODIMP_(ULONG) CSDTFxd::AddRef()
{
	return InterlockedIncrement(&m_cRef);
}

// 7700e3d0
STDMETHODIMP_(ULONG) CSDTFxd::Release()
{
	LONG cRef = InterlockedDecrement(&m_cRef);
	if (0 == cRef)
		delete this;
	return cRef;
}

// 7700e320: the object itself
STDMETHODIMP CSDTFxd::CreateInstance(IUnknown* pUnkOuter, REFIID riid, LPVOID* ppv)
{
	ASSERT(!m_fIsTable);
	if (m_fIsTable)
		return E_UNEXPECTED;
	if (riid == IID_IClassFactory)
		return E_NOINTERFACE;
	if (NULL != pUnkOuter)
		return CLASS_E_NOAGGREGATION;
	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;
	return QueryInterface(riid, ppv);
}

// 7700e393
STDMETHODIMP CSDTFxd::LockServer(BOOL fLock)
{
	ASSERT(!m_fIsTable);
	return m_fIsTable ? E_UNEXPECTED : S_OK;
}

// 7700e495: a new object for each class object asked for
HRESULT SdtFxdGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
	CSDTFxd*    pObject;
	HRESULT     hr;

	if (NULL == ppv)
		return E_INVALIDARG;
	*ppv = NULL;
	if (rclsid != CLSID_STFixedTables)
		return CLASS_E_CLASSNOTAVAILABLE;
	pObject = new CSDTFxd;
	if (NULL == pObject)
		return E_OUTOFMEMORY;
	hr = static_cast<IClassFactory*>(pObject)->QueryInterface(riid, ppv);
	if (FAILED(hr))
	{
		delete pObject;
		*ppv = NULL;
		return hr;
	}
	return S_OK;
}

// 7700e1ca: HKLM\SOFTWARE\Classes\CLSID\{819469D2-...}, made again: InprocServer32 = this module,
// ThreadingModel = Both
HRESULT SdtFxdRegister()
{
	HKEY    hkeyCLSID = NULL;
	HKEY    hkeyClass = NULL;
	HKEY    hkeyInproc = NULL;
	LPWSTR  wszModule;
	LONG    lr;
	HRESULT hr;

	lr = RegOpenKeyExW(HKEY_LOCAL_MACHINE, wszCLSIDKey, 0, KEY_ALL_ACCESS, &hkeyCLSID);
	if (ERROR_SUCCESS != lr)
	{
		ASSERT(ERROR_SUCCESS == lr);
		return E_UNEXPECTED;
	}
	wszModule = g_wszModuleFileName;
	hr = RegDeleteKeyAndSubKeys(hkeyCLSID, wszSTFixedTablesCLSID);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	lr = RegCreateKeyExW(hkeyCLSID, wszSTFixedTablesCLSID, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hkeyClass, NULL);
	if (ERROR_SUCCESS == lr)
		lr = RegCreateKeyExW(hkeyClass, L"InprocServer32", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hkeyInproc, NULL);
	if (ERROR_SUCCESS == lr)
		lr = RegSetValueExW(hkeyInproc, NULL, 0, REG_SZ, (const BYTE*) wszModule, (DWORD) (wcslen(wszModule) + 1) * sizeof(WCHAR));
	if (ERROR_SUCCESS == lr)
		lr = RegSetValueExW(hkeyInproc, L"ThreadingModel", 0, REG_SZ, (const BYTE*) L"Both", (DWORD) (wcslen(L"Both") + 1) * sizeof(WCHAR));
	if (ERROR_SUCCESS != lr)
	{
		ASSERT(ERROR_SUCCESS == lr);
		hr = E_UNEXPECTED;
		goto Cleanup;
	}
	RegCloseKeyAndNull(&hkeyInproc);
	RegCloseKeyAndNull(&hkeyClass);
	hr = S_OK;

Cleanup:
	RegCloseKeyAndNull(&hkeyInproc);
	RegCloseKeyAndNull(&hkeyClass);
	RegCloseKeyAndNull(&hkeyCLSID);
	return hr;
}

// 7700e134
HRESULT SdtFxdUnregister()
{
	HKEY    hkeyCLSID = NULL;
	HKEY    hkeyClass = NULL;
	HKEY    hkeyInproc = NULL;
	LONG    lr;
	HRESULT hr;

	lr = RegOpenKeyExW(HKEY_LOCAL_MACHINE, wszCLSIDKey, 0, KEY_ALL_ACCESS, &hkeyCLSID);
	if (ERROR_SUCCESS != lr)
	{
		ASSERT(ERROR_SUCCESS == lr);
		return E_UNEXPECTED;
	}
	hr = RegDeleteKeyAndSubKeys(hkeyCLSID, wszSTFixedTablesCLSID);
	if (FAILED(hr))
		ASSERT(hr == S_OK || hr == E_OUTOFMEMORY);
	else
		hr = S_OK;
	RegCloseKeyAndNull(&hkeyInproc);
	RegCloseKeyAndNull(&hkeyClass);
	RegCloseKeyAndNull(&hkeyCLSID);
	return hr;
}
