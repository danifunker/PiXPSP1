//
// stdispenser.cpp: the Simple Tables v1 dispenser of COM+ (comcat\stdispenser\stdispenser.cpp of the
// COM+ tree, which no tree has): GetServerTable/GetClientTable, the wiring of a table (the hash tables
// over stwiring.cpp), the creation of the table implementations by their class, the catalog server of
// a query and the translation of a query for a COM+ 1.0 catalog server. Written after the x86 XP SP1
// clbcatq.dll; the address of each function is at its definition, the asserts of the binary (an empty
// function in its free build) are kept as ASSERT.
//
// How a table is made: the data table of its wiring (ISimpleDataTableDispenser of the class, given the
// locator of its store), then the logic tables of the wiring over it, then (written on the server side,
// for the tables of g_apTidsWithServerLogic) the logic of the catalog server. A client table
// (GetClientTable) is the client data table of a catalog server's table: the wiring and the column meta
// come from the catalog server of the computer of the query (ICatalogTableInfo::GetClientTableInfo),
// whose session version decides the translation of the query (a COM+ 1.0 server, version 3.0, has the
// COM+ 1.0 columns) and the logic that makes its tables look like those of COM+ 1.5.
//

#include "stdispenser.h"
#include "catsrv.h"

static const float flSESSIONVERSION_10 = 3.0f;     // 77033344: a COM+ 1.0 catalog server
static const float flSESSIONVERSION_15 = 4.0f;     // 770333e0: COM+ 1.5

// The classes the dispenser puts over a table (not in its wiring)
static const CLSID CLSID_Version1TableLogic = {0x1fce6123, 0xb675, 0x4790, {0xa6, 0x29, 0xf3, 0xe8, 0xac, 0x06, 0xf8, 0x39}};  // 76fdaf40
static const CLSID CLSID_CatalogServerLogic = {0x75c9378a, 0x7e89, 0x11d2, {0xb1, 0x16, 0x00, 0x80, 0x5f, 0xc7, 0x32, 0x04}};  // 76fdaf50 (catsrvut.dll)

static const WCHAR wszCLBCATQ[] = L"clbcatq.dll";

// The hash tables of the wiring (7703d270, 7703cc90, 7703d2bc, 7703d0b0)
TStaticHash<const DatabaseWiring, 8, cDATABASEWIRING>             g_hashDatabaseWiring;
TStaticHash<const TableWiring, 0x6b, cSERVERTABLEWIRING>          g_hashServerTableWiring;
TStaticHash<const ClientTableWiring, 5, cCLIENTTABLEWIRING>       g_hashClientTableWiring;
TStaticHash<ClassDll, 0x2b, cCLASSDLL>                            g_hashClassDll;

// 76fd4296: a static object whose construction puts the wiring into the hash tables (7703d2ec)
class CWiringInit
{
public:
	CWiringInit()
	{
		ULONG i;
		BOOL bRetVal;

		for (i = 0; i < cDATABASEWIRING; i++)
		{
			bRetVal = g_hashDatabaseWiring.Insert(g_aDatabaseWiring[i].pdid, &g_aDatabaseWiring[i]);
			ASSERT(bRetVal);
		}
		for (i = 0; i < cSERVERTABLEWIRING; i++)
		{
			bRetVal = g_hashServerTableWiring.Insert(g_aServerTableWiring[i].ptid, &g_aServerTableWiring[i]);
			ASSERT(bRetVal);
		}
		for (i = 0; i < cCLIENTTABLEWIRING; i++)
		{
			bRetVal = g_hashClientTableWiring.Insert(g_aClientTableWiring[i].ptid, &g_aClientTableWiring[i]);
			ASSERT(bRetVal);
		}
		for (i = 0; i < cCLASSDLL; i++)
		{
			bRetVal = g_hashClassDll.Insert(g_aClassDll[i].pclsid, &g_aClassDll[i]);
			ASSERT(bRetVal);
		}
	}
};
static CWiringInit g_WiringInit;

// ole32.dll, loaded for CoCreateInstance when the dispenser creates a class by its registration
static HMODULE g_hInstOLE32Dll;                         // 7703dd40
typedef HRESULT (STDAPICALLTYPE *PFNCoCreateInstance)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
static PFNCoCreateInstance g_pfnCoCreateInstance;       // 7703dd44

// (the HRESULT of the last Win32 error, as the binary computes it)
static HRESULT HrLastError()
{
	return (LONG) GetLastError() > 0 ? HRESULT_FROM_WIN32(GetLastError()) : (HRESULT) GetLastError();
}

// 7700bcb4: create a table implementation: by CoCreateInstance (fCREATE_COCREATEINSTANCE), or by the
// DllGetClassObject of its DLL (clbcatq.dll's own for fCREATE_INCLBCATQ*, else that of the class map,
// which keeps the DLL loaded)
HRESULT CreateTableObject(DWORD i_fCreate, REFCLSID i_rclsid, IUnknown* i_punkOuter, DWORD i_dwClsContext, REFIID i_riid, LPVOID* o_ppv)
{
	PFNDllGetClassObject    pfnDllGetClassObject = NULL;
	IClassFactory*          pCF = NULL;
	HMODULE                 hInstDll = NULL;
	LPCWSTR                 wszDll;
	ClassDll*               pClassDll = NULL;
	HRESULT                 hr;

	ASSERT(0 != o_ppv);
	if (0 == o_ppv)
		return E_INVALIDARG;
	*o_ppv = NULL;

	if (i_fCreate & fCREATE_COCREATEINSTANCE)
	{
		if (NULL == g_hInstOLE32Dll)
		{
			HMODULE hInstOLE32Dll = LoadLibraryExW(L"ole32.dll", NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
			ASSERT(0 != hInstOLE32Dll);
			if (NULL == hInstOLE32Dll)
				return HrLastError();
			if (NULL != InterlockedCompareExchangePointer((PVOID*) &g_hInstOLE32Dll, hInstOLE32Dll, NULL))
				FreeLibrary(hInstOLE32Dll);
		}
		if (NULL == g_pfnCoCreateInstance)
		{
			g_pfnCoCreateInstance = (PFNCoCreateInstance) GetProcAddress(g_hInstOLE32Dll, "CoCreateInstance");
			ASSERT(0 != g_pfnCoCreateInstance);
			if (NULL == g_pfnCoCreateInstance)
				return HrLastError();
		}
		return g_pfnCoCreateInstance(i_rclsid, i_punkOuter, i_dwClsContext, i_riid, o_ppv);
	}

	if (fCREATE_INCLBCATQ == i_fCreate || fCREATE_INCLBCATQ2 == i_fCreate)
	{
		wszDll = wszCLBCATQ;
	}
	else
	{
		pClassDll = g_hashClassDll.Lookup(i_rclsid);
		if (NULL == pClassDll)
		{
			hr = E_INVALIDARG;
			goto Cleanup;
		}
		hInstDll = pClassDll->hDll;
		wszDll = pClassDll->wszDll;
		pfnDllGetClassObject = pClassDll->pfnDllGetClassObject;
	}

	if (0 == wcscmp(wszDll, wszCLBCATQ))
	{
		hr = DllGetClassObject(i_rclsid, IID_IClassFactory, (LPVOID*) &pCF);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	}
	else
	{
	// (the binary tests the first DWORD of the module it kept, as well as the module)
		if (NULL == hInstDll || 0 == *(DWORD*) hInstDll || NULL == pfnDllGetClassObject)
		{
			hInstDll = LoadLibraryExW(wszDll, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
			ASSERT(0 != hInstDll);
			if (NULL == hInstDll)
			{
				hr = E_UNEXPECTED;
				goto Cleanup;
			}
			pfnDllGetClassObject = (PFNDllGetClassObject) GetProcAddress(hInstDll, "DllGetClassObject");
			if (NULL == pfnDllGetClassObject)
			{
				FreeLibrary(hInstDll);
				hr = E_UNEXPECTED;
				goto Cleanup;
			}
			if (0 == (i_fCreate & (fCREATE_INCLBCATQ | fCREATE_INCLBCATQ2)))
			{
				if (NULL == pClassDll)
				{
					pClassDll = g_hashClassDll.Lookup(i_rclsid);
					if (NULL == pClassDll)
					{
						hr = E_INVALIDARG;
						goto Cleanup;
					}
				}
				pClassDll->hDll = hInstDll;
				pClassDll->pfnDllGetClassObject = pfnDllGetClassObject;
			}
		}
		hr = pfnDllGetClassObject(i_rclsid, IID_IClassFactory, (LPVOID*) &pCF);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	}

	hr = pCF->CreateInstance(NULL, i_riid, o_ppv);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); }

Cleanup:
	if (NULL != pCF)
		pCF->Release();
	return hr;
}

// 7700b75b: the tables of a COM+ 1.0 catalog server that the logic of CLSID_Version1TableLogic makes
// look like those of COM+ 1.5
static BOOL IsTableOfVersion1Server(REFGUID i_tid)
{
	return  i_tid == tidCOMReg_Application ||
			i_tid == tid_6e38d3c8 ||
			i_tid == tid_61436562 ||
			i_tid == tid_5a84e822 ||
			i_tid == tid_5a84e823 ||
			i_tid == tid_0b202dfd ||
			i_tid == tid_5a84e824 ||
			i_tid == tid_5a84e825 ||
			i_tid == tid_cd331d12 ||
			i_tid == tid_cd331d13 ||
			i_tid == tid_cd331d14 ||
			i_tid == tidCOMReg_ClassItfMethod ||
			i_tid == tid_d13b72c4 ||
			i_tid == tidCOMReg_ClassInterface ||
			i_tid == tid_d13b72c6 ||
			i_tid == tidCOMReg_ClassInterfaceDispID ||
			i_tid == tidCOMReg_CustomActivator;
}

// 7700b910: the query for a catalog server of the session version i_flVersion: for a COM+ 1.0 server
// the cells of the columns it has, with their COM+ 1.0 column numbers (NULL and 0 when none is
// left); else the query as it is
static HRESULT FilterQueryForVersion(REFGUID i_tid, float i_flVersion, STQueryCell* i_aQuery, ULONG i_cCells, STQueryCell** paNewQuery, ULONG* nNewQueryCells)
{
	ULONG   iCell;
	ULONG   iNewCell;
	ULONG   iColumn;

	ASSERT(paNewQuery != 0);
	ASSERT(nNewQueryCells != 0);
	*nNewQueryCells = 0;
	*paNewQuery = NULL;

	if (flSESSIONVERSION_10 != i_flVersion)
	{
		*paNewQuery = i_aQuery;
		*nNewQueryCells = i_cCells;
		return S_OK;
	}

	for (iCell = 0; iCell < i_cCells; iCell++)
		if (S_OK == MapColumnToVersion1(i_tid, i_aQuery[iCell].iColumn, &iColumn))
			(*nNewQueryCells)++;
	if (0 == *nNewQueryCells)
		return S_OK;

	*paNewQuery = (STQueryCell*) CoTaskMemAlloc(*nNewQueryCells * sizeof(STQueryCell));
	if (NULL == *paNewQuery)
		return E_OUTOFMEMORY;
	for (iCell = 0, iNewCell = 0; iCell < i_cCells; iCell++)
	{
		if (S_OK == MapColumnToVersion1(i_tid, i_aQuery[iCell].iColumn, &iColumn))
		{
			(*paNewQuery)[iNewCell] = i_aQuery[iCell];
			(*paNewQuery)[iNewCell].iColumn = iColumn;
			iNewCell++;
		}
	}
	return S_OK;
}

// 7700b88d: the data of the cells of a query, one after the other (each padded to a DWORD), for the
// marshalling of the query to the catalog server
static HRESULT PackQueryData(STQueryCell* i_aQuery, ULONG i_cCells, char** o_ppb, ULONG* o_pcb)
{
	ULONG   iCell;
	ULONG   cb = 0;
	char*   pb;

	for (iCell = 0; iCell < i_cCells; iCell++)
		cb += (i_aQuery[iCell].cbSize + 3) & ~3;
	*o_ppb = (char*) CoTaskMemAlloc(cb);
	if (NULL == *o_ppb)
		return E_OUTOFMEMORY;
	*o_pcb = cb;
	for (iCell = 0, pb = *o_ppb; iCell < i_cCells; iCell++)
	{
		if (NULL != i_aQuery[iCell].pData)
			memcpy(pb, i_aQuery[iCell].pData, i_aQuery[iCell].cbSize);
		pb += (i_aQuery[iCell].cbSize + 3) & ~3;
	}
	return S_OK;
}

// -------------------------------------------------------------------------------------------------
// CSTDispenser
// -------------------------------------------------------------------------------------------------

// 7700bf2d
STDMETHODIMP CSTDispenser::GetServerTable(REFGUID did, REFGUID tid, LPVOID QueryData, LPVOID QueryMeta, ULONG eQueryFormat, ULONG fTable, LPVOID* ppv)
{
	return GetTable(FALSE, did, tid, QueryData, QueryMeta, eQueryFormat, fTable, ppv);
}

// 7700bf53
STDMETHODIMP CSTDispenser::GetClientTable(REFGUID did, REFGUID tid, LPVOID QueryData, LPVOID QueryMeta, ULONG eQueryFormat, ULONG fTable, LPVOID* ppv)
{
	return GetTable(TRUE, did, tid, QueryData, QueryMeta, eQueryFormat, fTable | fST_TABLE_CLIENTSIDE, ppv);
}

// 76fd38db
HRESULT CSTDispenser::GetTable(BOOL i_fClient, REFGUID i_did, REFGUID i_tid, LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat, DWORD i_fTable, LPVOID* o_ppIST)
{
	DWORD                       fCreate = (i_fTable & fST_TABLE_READONLY) ? 0 : fCREATE_COCREATEINSTANCE;
	TableWiring                 wiring = {0};
	CLSID                       clsidDataTable = GUID_NULL;
	LPWSTR                      wszLocator = NULL;
	ULONG                       cbLocator = 0;
	CLSID*                      paclsidLogicTable = NULL;
	ULONG                       cLogicTables = 0;
	SimpleColumnMeta*           paColumnMeta = NULL;
	ULONG                       cColumns = 0;
	IID                         iidPopulate;
	IUnknown*                   pItfPopulate = NULL;
	char*                       pReserved = NULL;
	ULONG                       cbReserved = 0;
	STQueryCell*                pQuery = (STQueryCell*) i_QueryData;
	ULONG                       cQuery = (ULONG) (ULONG_PTR) i_QueryMeta;
	char*                       pbQueryData = NULL;
	ULONG                       cbQueryData = 0;
	DWORD                       dwImpersonation = 0;
	DWORD                       dwAuthentication = 0;
	float                       flSessionVersion = 0.0f;
	BOOL                        f64BitQueryCells = FALSE;
	ICatalogTableInfo*          pTableInfo = NULL;
	ISimpleDataTableDispenser*  pDataTableDispenser = NULL;
	ISimpleLogicTableDispenser* pLogicTableDispenser = NULL;
	ISimpleTableControl*        pControl = NULL;
	ISimpleClientTableOptimizer* pOptimizer = NULL;
	ISessionInformation*        pSession = NULL;
	LPVOID                      pTable = NULL;
	LPVOID                      pNewTable = NULL;
	ULONG                       iLogic;
	ULONG                       i;
	HRESULT                     hr;

	ASSERT(o_ppIST);
	if (NULL == o_ppIST)
		return E_INVALIDARG;
	*o_ppIST = NULL;
	ASSERT(1L == i_QueryType);
	if (eST_QUERYFORMAT_1 != i_eQueryFormat)
		return E_INVALIDARG;

	if (i_fClient)
	{
	// The catalog server of the query's computer gives the wiring and the meta of its table:
		hr = GetCatalogServerForQuery(i_QueryData, i_QueryMeta, eST_QUERYFORMAT_1, IID_ICatalogTableInfo, (LPVOID*) &pTableInfo,
					&dwImpersonation, &dwAuthentication, &flSessionVersion, &f64BitQueryCells);
		if (FAILED(hr))
			goto CleanupClient;
		hr = FilterQueryForVersion(i_tid, flSessionVersion, (STQueryCell*) i_QueryData, (ULONG) (ULONG_PTR) i_QueryMeta, &pQuery, &cQuery);
		if (FAILED(hr))
			goto Cleanup;
		hr = PackQueryData(pQuery, cQuery, &pbQueryData, &cbQueryData);
		if (FAILED(hr))
			goto Cleanup;
		hr = pTableInfo->GetClientTableInfo(i_did, i_tid, i_fTable & ~fST_TABLE_CLIENTSIDE, (char*) pQuery, cQuery * sizeof(STQueryCell),
					pbQueryData, cbQueryData, eST_QUERYFORMAT_1, &clsidDataTable, (char**) &wszLocator, &cbLocator,
					&paclsidLogicTable, &cLogicTables, &paColumnMeta, &cColumns, &iidPopulate, (LPVOID*) &pItfPopulate,
					&pReserved, &cbReserved);
		ASSERT(SUCCEEDED(hr));
		pTableInfo->Release();
		pTableInfo = NULL;
		CoTaskMemFree(pbQueryData);
		if (FAILED(hr))
			goto Cleanup;
		hr = CoSetProxyBlanket(pItfPopulate, dwAuthentication, RPC_C_AUTHZ_NONE, COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_PKT_PRIVACY, dwImpersonation,
					COLE_DEFAULT_AUTHINFO, EOAC_DYNAMIC_CLOAKING);
		if (FAILED(hr))
			goto Cleanup;
		if (NULL != wszLocator)
			ASSERT((wcslen(wszLocator) + 1) * sizeof(WCHAR) == cbLocator);
		else
			ASSERT(0 == cbLocator);
	}
	else
	{
	// The wiring of the dispenser:
		hr = static_cast<ISimpleTableDispenserWiring*>(this)->GetWiring(FALSE, i_did, i_tid, i_fTable, &wiring);
		if (FAILED(hr))
		{
			ASSERT(hr == S_OK || hr == E_OUTOFMEMORY);
			goto CleanupInterfaces;
		}
		clsidDataTable = *wiring.pclsidDataTable;
		wszLocator = (LPWSTR) wiring.wszLocator;
		paclsidLogicTable = (CLSID*) wiring.pclsidLogicTable;
		cLogicTables = (NULL != wiring.pclsidLogicTable);
	}

// The data table:
	if (GUID_NULL != clsidDataTable)
	{
		hr = CreateTableObject(fCreate, clsidDataTable, NULL, CLSCTX_INPROC_SERVER, IID_ISimpleDataTableDispenser, (LPVOID*) &pDataTableDispenser);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		hr = pDataTableDispenser->GetTable((GUID*) &i_did, (GUID*) &i_tid, pQuery, (LPVOID) (ULONG_PTR) cQuery, eST_QUERYFORMAT_1, i_fTable, wszLocator, &pTable);
		if (FAILED(hr))
			goto Cleanup;

		if (i_fClient)
		{
		// The client table gets the meta of the server's, its session version, and the interface it
		// populates itself from:
			hr = ((IUnknown*) pTable)->QueryInterface(IID_ISimpleTableControl, (LPVOID*) &pControl);
			if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
			hr = pControl->ShapeCache(i_fTable, cColumns, paColumnMeta);
			ASSERT(SUCCEEDED(hr));
			pControl->Release();
			pControl = NULL;
			if (FAILED(hr))
				goto Cleanup;
			hr = ((IUnknown*) pTable)->QueryInterface(IID_ISessionInformation, (LPVOID*) &pSession);
			if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
			hr = pSession->SetSessionVersion(flSessionVersion);
			if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
			if (S_OK == ((IUnknown*) pTable)->QueryInterface(IID_ISimpleClientTableOptimizer, (LPVOID*) &pOptimizer))
			{
				hr = pOptimizer->SetMarshallingConnection(pItfPopulate);
				pOptimizer->Release();
				pOptimizer = NULL;
				if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
			}
			else
			{
				hr = S_OK;
			}
			CoTaskMemFree(paColumnMeta);
			paColumnMeta = NULL;
		}
		if (NULL != pDataTableDispenser)
		{
			pDataTableDispenser->Release();
			pDataTableDispenser = NULL;
		}
	}

// The table of a COM+ 1.0 catalog server looks like that of COM+ 1.5:
	if (i_fClient && flSESSIONVERSION_15 != flSessionVersion && IsTableOfVersion1Server(i_tid))
	{
		hr = CreateTableObject(fCreate, CLSID_Version1TableLogic, NULL, CLSCTX_INPROC_SERVER, IID_ISimpleLogicTableDispenser, (LPVOID*) &pLogicTableDispenser);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		hr = pLogicTableDispenser->GetTable((GUID*) &i_did, (GUID*) &i_tid, i_QueryData, i_QueryMeta, eST_QUERYFORMAT_1, i_fTable, pTable, &pNewTable);
		ASSERT(SUCCEEDED(hr));
		pLogicTableDispenser->Release();
		pLogicTableDispenser = NULL;
		if (FAILED(hr))
			goto Cleanup;
		pTable = pNewTable;
	}

// The logic tables of the wiring:
	for (iLogic = 0; iLogic < cLogicTables; iLogic++)
	{
		if (i_tid == tid_6e38d3c5)
			fCreate = fCREATE_INCLBCATQ2;
		hr = CreateTableObject(fCreate, paclsidLogicTable[iLogic], NULL, CLSCTX_INPROC_SERVER, IID_ISimpleLogicTableDispenser, (LPVOID*) &pLogicTableDispenser);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		hr = pLogicTableDispenser->GetTable((GUID*) &i_did, (GUID*) &i_tid, i_QueryData, i_QueryMeta, eST_QUERYFORMAT_1, i_fTable, pTable, &pNewTable);
		ASSERT(SUCCEEDED(hr));
		pLogicTableDispenser->Release();
		pLogicTableDispenser = NULL;
		if (FAILED(hr))
			goto Cleanup;
		pTable = pNewTable;
	}

// The logic of the catalog server over the tables it guards, written on the server side:
	if (0 == (i_fTable & (fST_TABLE_READONLY | 0x00020000 | fST_TABLE_CLIENTSIDE)))
	{
		for (i = 0; i < cTIDSWITHSERVERLOGIC; i++)
		{
			if (i_tid == *g_apTidsWithServerLogic[i])
			{
				hr = CreateTableObject(fCREATE_COCREATEINSTANCE, CLSID_CatalogServerLogic, NULL, CLSCTX_INPROC_SERVER, IID_ISimpleLogicTableDispenser, (LPVOID*) &pLogicTableDispenser);
				if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
				hr = pLogicTableDispenser->GetTable((GUID*) &i_did, (GUID*) &i_tid, i_QueryData, i_QueryMeta, eST_QUERYFORMAT_1, i_fTable, pTable, &pNewTable);
				ASSERT(SUCCEEDED(hr));
				pLogicTableDispenser->Release();
				pLogicTableDispenser = NULL;
				if (FAILED(hr))
					goto Cleanup;
				pTable = pNewTable;
				break;
			}
		}
	}

	*o_ppIST = pTable;

// (on a failure the binary releases neither the table made so far nor the interface the client table
// populates itself from)
Cleanup:
	if (pQuery != (STQueryCell*) i_QueryData)
		CoTaskMemFree(pQuery);
CleanupClient:
	if (i_fClient)
	{
		CoTaskMemFree(paclsidLogicTable);
		paclsidLogicTable = NULL;
		CoTaskMemFree(wszLocator);
		wszLocator = NULL;
	}
CleanupInterfaces:
	if (NULL != pDataTableDispenser)
	{
		pDataTableDispenser->Release();
		pDataTableDispenser = NULL;
	}
	if (NULL != pSession)
		pSession->Release();
	return hr;
}

// 7700b5d5: the catalog server of the computer the query names (its iST_COLUMN_CMPNAME cell, among the
// reserved cells it begins with; none: this computer), with the security of its session
HRESULT CSTDispenser::GetCatalogServerForQuery(LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat, REFIID i_riid, LPVOID* o_ppv,
				DWORD* pdwImpersonation, DWORD* pdwAuthentication, float* pfSessionVersion, BOOL* pf64BitQueryCells)
{
	STQueryCell*    aQuery = (STQueryCell*) i_QueryData;
	ULONG           cCells = (ULONG) (ULONG_PTR) i_QueryMeta;
	LPCWSTR         wszMachine = NULL;
	float           fSessionVersion = 0.0f;
	BOOL            f64BitQueryCells = FALSE;
	DWORD           dwImpersonation;
	DWORD           dwAuthentication;
	ULONG           iCell;
	HRESULT         hr;

	ASSERT(o_ppv != 0);
	ASSERT(pdwImpersonation != 0);
	ASSERT(pdwAuthentication != 0);
	ASSERT(pfSessionVersion != 0);
	if (NULL == o_ppv || NULL == pdwImpersonation || NULL == pdwAuthentication || NULL == pfSessionVersion)
		return E_INVALIDARG;
	ASSERT(pf64BitQueryCells != 0);
	if (NULL == pf64BitQueryCells)
		return E_INVALIDARG;
	*o_ppv = NULL;
	*pdwImpersonation = 0;
	*pdwAuthentication = 0;
	*pfSessionVersion = 0.0f;
	*pf64BitQueryCells = FALSE;
	ASSERT(1L == i_eQueryFormat);
	if (eST_QUERYFORMAT_1 != i_eQueryFormat)
		return E_INVALIDARG;
	ASSERT((0 == (ULONG_PTR)i_QueryMeta) || (0 != i_QueryData));
	if (0 != cCells && NULL == aQuery)
		return E_INVALIDARG;

	for (iCell = 0; iCell < cCells; iCell++)
	{
		if (iST_COLUMN_CMPNAME == aQuery[iCell].iColumn)
		{
			wszMachine = (LPCWSTR) aQuery[iCell].pData;
			break;
		}
		if (aQuery[iCell].iColumn < iST_COLUMN_RESERVED)
			break;
	}

	hr = ::GetCatalogServer(wszMachine, i_riid, &fSessionVersion, &f64BitQueryCells, &dwImpersonation, &dwAuthentication, o_ppv);
	if (FAILED(hr))
		return hr;
	ASSERT(fSessionVersion != 0.0L);
	*pfSessionVersion = fSessionVersion;
	*pdwImpersonation = dwImpersonation;
	*pdwAuthentication = dwAuthentication;
	*pf64BitQueryCells = f64BitQueryCells;
	return hr;
}

// 7700ba13
STDMETHODIMP CSTDispenser::GetCatalogServer(LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat, REFIID i_riid, LPVOID* o_ppv)
{
	DWORD   dwImpersonation;
	DWORD   dwAuthentication;
	float   fSessionVersion;
	BOOL    f64BitQueryCells;

	return GetCatalogServerForQuery(i_QueryData, i_QueryMeta, i_eQueryFormat, i_riid, o_ppv,
				&dwImpersonation, &dwAuthentication, &fSessionVersion, &f64BitQueryCells);
}

// 7700bb87: the wiring of a table (o_pWiring, a TableWiring): that of the table, of the client or the
// server side, else the data table of its database; a table of no data table has GUID_NULL; the logic
// is left out for NOLOGIC (0x20000) and, unless its wiring says otherwise, for a read-only table
STDMETHODIMP CSTDispenser::GetWiring(BOOL i_fClient, REFGUID i_did, REFGUID i_tid, DWORD i_fTable, LPVOID o_pWiring)
{
	TableWiring*            pWiring = (TableWiring*) o_pWiring;
	const DatabaseWiring*   pDatabase;
	const TableWiring*      pTable;

	if (NULL == pWiring)
		return E_POINTER;
	memset(pWiring, 0, sizeof(TableWiring));

	pDatabase = g_hashDatabaseWiring.Lookup(i_did);
	if (NULL == pDatabase)
	{
		ASSERT(!"Bad database");
		return HRESULT_FROM_WIN32(ERROR_BADDB);
	}

	if (i_did != did_793017cd)
	{
		pTable = i_fClient ? (const TableWiring*) g_hashClientTableWiring.Lookup(i_tid) : g_hashServerTableWiring.Lookup(i_tid);
		if (NULL != pTable)
		{
			*pWiring = *pTable;
			if (NULL == pWiring->pclsidDataTable)
			{
				pWiring->pclsidDataTable = i_fClient ? pDatabase->pclsidClient : pDatabase->pclsidServer;
				if (NULL == pWiring->pclsidDataTable)
					pWiring->pclsidDataTable = &GUID_NULL;
			}
			if (pWiring->fFlags & fWIRING_NODATATABLE)
			{
				pWiring->wszLocator = NULL;
				pWiring->pclsidDataTable = &GUID_NULL;
			}
			if (i_fTable & 0x00020000)
				pWiring->pclsidLogicTable = NULL;
			else if ((i_fTable & fST_TABLE_READONLY) && !(pWiring->fFlags & fWIRING_LOGICWHENREADONLY))
				pWiring->pclsidLogicTable = NULL;
			return S_OK;
		}
	}

// The database's data table:
	if (i_fClient)
	{
		pWiring->pclsidDataTable = pDatabase->pclsidClient;
		pWiring->wszLocator = pDatabase->wszClientLocator;
	}
	else
	{
		pWiring->pclsidDataTable = pDatabase->pclsidServer;
		pWiring->wszLocator = pDatabase->wszServerLocator;
	}
	pWiring->pclsidLogicTable = NULL;
	return S_OK;
}

// 77021c7e: the column i_iColumn of a table of COM+ 1.5 in the COM+ 1.0 schema of the table (the
// columns COM+ 1.5 added are not there: E_INVALIDARG); the reserved cells and the other tables keep
// their numbers
HRESULT MapColumnToVersion1(REFGUID i_tid, ULONG i_iColumn, ULONG* o_piColumn)
{
	ULONG iColumn = i_iColumn;

	if (NULL == o_piColumn)
		return E_INVALIDARG;
	if (iColumn > iST_COLUMN_RESERVED)
	{
		*o_piColumn = iColumn;
		return S_OK;
	}

	if (i_tid == tidCOMReg_Application)
	{
		if (iColumn >= 0x23) return E_INVALIDARG;
	}
	else if (i_tid == tid_6e38d3c8)
	{
		if (6 == iColumn || 7 == iColumn || 0x34 == iColumn || 0x35 == iColumn || 0x36 == iColumn || 0x41 == iColumn ||
			8 == iColumn || 0x37 == iColumn || 0x38 == iColumn || iColumn > 0x45)
			return E_INVALIDARG;
		if (iColumn > 8 && iColumn <= 0x33)
			iColumn -= 3;
		else if (iColumn >= 0x39)
			iColumn -= 6;
	}
	else if (i_tid == tid_61436562)
	{
		if (0x1b == iColumn || 0x17 == iColumn || 0x18 == iColumn || 0x1e == iColumn || 0x1c == iColumn || 0x1d == iColumn)
			return E_INVALIDARG;
		if (iColumn > 0x18)
			iColumn -= 2;
	}
	else if (i_tid == tid_0b202dfd || i_tid == tid_5a84e823)
	{
		if (iColumn >= 0x11) return E_INVALIDARG;
	}
	else if (i_tid == tid_5a84e822)
	{
		if (iColumn >= 8) return E_INVALIDARG;
	}
	else if (i_tid == tid_5a84e824 || i_tid == tid_5a84e825)
	{
		if (1 == iColumn || 2 == iColumn || iColumn > 5)
			return E_INVALIDARG;
		if (iColumn > 2)
			iColumn -= 2;
	}
	else if (i_tid == tid_cd331d12)
	{
		if (1 == iColumn || 2 == iColumn || 3 == iColumn || iColumn > 5)
			return E_INVALIDARG;
		if (iColumn > 3)
			iColumn -= 3;
	}
	else if (i_tid == tid_cd331d13)
	{
		if (1 == iColumn || 2 == iColumn || 4 == iColumn || iColumn > 6)
			return E_INVALIDARG;
		if (iColumn > 4)
			iColumn -= 3;
		else if (iColumn > 2)
			iColumn -= 2;
	}
	else if (i_tid == tid_cd331d14)
	{
		if (1 == iColumn || 2 == iColumn || 5 == iColumn || iColumn > 9)
			return E_INVALIDARG;
		if (iColumn > 5)
			iColumn -= 3;
		else if (iColumn > 2)
			iColumn -= 2;
	}
	else if (i_tid == tidCOMReg_ClassItfMethod || i_tid == tid_d13b72c4)
	{
		if (1 == iColumn || 2 == iColumn || 5 == iColumn || iColumn > 0xd)
			return E_INVALIDARG;
		if (iColumn > 5)
			iColumn -= 3;
		else if (iColumn > 2)
			iColumn -= 2;
	}
	else if (i_tid == tidCOMReg_ClassInterface || i_tid == tid_d13b72c6)
	{
		if (1 == iColumn || 2 == iColumn || 4 == iColumn || iColumn > 0xc)
			return E_INVALIDARG;
		if (iColumn > 4)
			iColumn -= 3;
		else if (iColumn > 2)
			iColumn -= 2;
	}
	*o_piColumn = iColumn;
	return S_OK;
}
