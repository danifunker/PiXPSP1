//
// clbdtdisp.cpp: the data table dispenser of the Simple Tables v1 over the .clb files of COM+
// (comcat\sdtclb\clbdtdisp.cpp of the COM+ tree, which no tree has): the read-only tables of the RegDB
// (a locator of digits: the number of the table in the COMReg schema) and of an application export file
// (a locator 'a' and the table's number in the AppExp schema, the file in the query's iST_COLUMN_FILE
// cell); the other tables are those of catsrvut.dll's class b890af56. Written after the x86 XP SP1
// clbcatq.dll; the address of each function is at its definition, the asserts of the binary (an empty
// function in its free build) are kept as ASSERT.
//

#include "sdtclb.h"
#include "clbcatq.h"

// catsrvut.dll's data table of the .clb files, writable and marshallable (sdtclb4ui)
static const CLSID CLSID_CLBWriteDataTable = {0xb890af56, 0xac8c, 0x11d1, {0x8c, 0xb7, 0x00, 0xc0, 0x4f, 0xc3, 0x26, 0x1d}};  // 770334dc

// The versions of the AppExp schema that cannot be migrated (770334d8)
static const ULONG g_aulAppExpVersionsNotSupported[] = {3};

LONG    g_cAppExpTables;            // 7703c02c
LPWSTR  g_wszAppExpFilename;        // 7703dd48

// The data table dispenser (7703d8a8)
CCLBDataTableDispenser g_CLBDataTableDispenser;

// 7700c38e: an export file read (of the current AppExp schema; an older one is migrated first, unless
// its version is one that cannot be) or written (made when there is none)
HRESULT OpenClb(LPCWSTR i_wszFileName, DWORD i_fTable, IComponentRecords** o_ppICR)
{
	IComponentRecords*  pICR = NULL;
	COMPLIBSCHEMADESC   aSchemas[5];
	int                 cSchemas;
	int                 iSchema;
	ULONG               ulVersion;
	ULONG               i;
	HRESULT             hr;

	if (i_fTable & fST_TABLE_READONLY)
	{
		cSchemas = 0;
		hr = OpenComponentLibraryTS(i_wszFileName, DBPROP_TMODEF_READ, &pICR);
		if (FAILED(hr))
			goto Error;
		hr = pICR->SchemaGetList(5, &cSchemas, aSchemas);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Done; }
		for (iSchema = 0; iSchema < cSchemas; iSchema++)
			if (aSchemas[iSchema].sid == SCHEMA_AppExp)
				break;
		if (iSchema >= cSchemas)
		{
			hr = COMADMIN_E_MIG_SCHEMANOTFOUND;
			goto Error;
		}
		ulVersion = aSchemas[iSchema].Version;
		if (ulVersion < AppExpSchema.Version)
		{
			for (i = 0; i < sizeof(g_aulAppExpVersionsNotSupported) / sizeof(g_aulAppExpVersionsNotSupported[0]); i++)
				if (ulVersion == g_aulAppExpVersionsNotSupported[i])
				{
					hr = COMADMIN_E_MIG_VERSIONNOTSUPPORTED;
					goto Error;
				}
			if (NULL != pICR)
			{
				pICR->Release();
				pICR = NULL;
			}
			hr = MigrateAppExpClb(i_wszFileName, ulVersion);
			if (FAILED(hr))
				goto Error;
			hr = OpenComponentLibraryTS(i_wszFileName, DBPROP_TMODEF_READ, &pICR);
		}
	}
	else
	{
		hr = OpenComponentLibraryTS(i_wszFileName, DBPROP_TMODEF_READ | DBPROP_TMODEF_WRITE, &pICR);
		if (FAILED(hr) && HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) == hr)
			hr = CreateComponentLibraryTS(i_wszFileName, DBPROP_TMODEF_DFTWRITEMASK, &pICR);
	}
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Done; }
	hr = pICR->SchemaAdd(&AppExpSchemaBlob);

Done:
	if (SUCCEEDED(hr))
	{
		*o_ppICR = pICR;
		return hr;
	}
Error:
	if (NULL != pICR)
		pICR->Release();
	*o_ppICR = NULL;
	return hr;
}

// 7700c50e: is the application i_pguidApplID in the RegDB (its Application table, by the primary key)
HRESULT IsApplicationInRegDB(const GUID* i_pguidApplID, BOOL* o_pfFound)
{
	IComponentRecords*  pICR = NULL;
	TABLEID             tableid;
	QUERYHINT           qh;
	ULONG               iColumn = 1;
	const void*         pData = i_pguidApplID;
	ULONG               cbData = sizeof(GUID);
	DBTYPE              dbType = DBTYPE_GUID;
	void*               pRecord;
	int                 cFetched = 1;
	HRESULT             hr;

	qh.iType = QH_COLUMN;
	qh.columnid = 1;
	hr = CoRegGetICR(&pICR);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pICR->OpenTable(&COMRegSchema, 0, &tableid);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pICR->QueryByColumns(tableid, &qh, 1, &iColumn, NULL, &pData, &cbData, &dbType, &pRecord, 1, NULL, &cFetched);
	if (SUCCEEDED(hr))
	{
		*o_pfFound = TRUE;
	}
	else if (CLDB_E_RECORD_NOTFOUND == hr)
	{
		*o_pfFound = FALSE;
		hr = S_OK;
	}

Cleanup:
	// (the binary releases the RegDB's ICR by its IUnknown)
	if (NULL != pICR)
		pICR->Release();
	return hr;
}

// -------------------------------------------------------------------------------------------------
// CCLBDataTableDispenser
// -------------------------------------------------------------------------------------------------

// 7700bfc9
STDMETHODIMP CCLBDataTableDispenser::QueryInterface(REFIID riid, LPVOID* ppv)
{
	if (riid == IID_ISimpleDataTableDispenser || riid == IID_IUnknown)
	{
		*ppv = this;
		AddRef();
		return S_OK;
	}
	*ppv = NULL;
	return E_NOINTERFACE;
}

// 76fe6dd0 (a static object)
STDMETHODIMP_(ULONG) CCLBDataTableDispenser::AddRef()
{
	return 1;
}

// 76fe6dd0
STDMETHODIMP_(ULONG) CCLBDataTableDispenser::Release()
{
	return 1;
}

// 7700c5f4
STDMETHODIMP CCLBDataTableDispenser::GetTable(GUID* i_did, GUID* i_tid, LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat,
				ULONG i_fTable, LPWSTR i_wszLocator, LPVOID* o_ppv)
{
	IComponentRecords*          pICR = NULL;
	ISimpleDataTableDispenser*  pDispenser = NULL;
	STQueryCell*                pQueryCell = (STQueryCell*) i_QueryData;
	LPWSTR                      wszTableIndex = i_wszLocator;
	LPWSTR                      wszFileName = NULL;
	ULONG                       fRegDB = 0;
	ULONG                       iTable;
	TABLEID                     tableid;
	CSimpleTable*               pTable;
	HRESULT                     hr = S_OK;

// A writable or marshallable table: catsrvut's
	if (!(i_fTable & fST_TABLE_NONMARSHALLABLE))
	{
		if (NULL == m_hInstOLE32Dll)
		{
			HMODULE hInstOLE32 = LoadLibraryExW(L"ole32.dll", NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
			if (NULL == hInstOLE32)
			{
				ASSERT(0 != hInstOLE32);
				hr = E_UNEXPECTED;
				goto Cleanup;
			}
			if (NULL != InterlockedCompareExchangePointer((PVOID*) &m_hInstOLE32Dll, hInstOLE32, NULL))
				FreeLibrary(hInstOLE32);
			ASSERT(0 != m_hInstOLE32Dll);
			if (NULL == m_hInstOLE32Dll)
			{
				hr = E_UNEXPECTED;
				goto Cleanup;
			}
		}
		if (NULL == m_pfnCoCreateInstance)
		{
			m_pfnCoCreateInstance = (PFNCoCreateInstance) GetProcAddress(m_hInstOLE32Dll, "CoCreateInstance");
			ASSERT(0 != m_pfnCoCreateInstance);
			if (NULL == m_pfnCoCreateInstance)
			{
				hr = E_UNEXPECTED;
				goto Cleanup;
			}
		}
		hr = m_pfnCoCreateInstance(CLSID_CLBWriteDataTable, NULL, CLSCTX_INPROC_SERVER, IID_ISimpleDataTableDispenser, (LPVOID*) &pDispenser);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		// (on its failure the binary does not release the dispenser)
		hr = pDispenser->GetTable(i_did, i_tid, i_QueryData, i_QueryMeta, i_eQueryFormat, i_fTable, i_wszLocator, o_ppv);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		if (NULL != pDispenser)
			pDispenser->Release();
		return S_OK;
	}

// The locator: the RegDB's table, or an export file's
	ASSERT(i_wszLocator);
	if (NULL == i_wszLocator)
		return E_INVALIDARG;
	if (L'0' <= i_wszLocator[0] && i_wszLocator[0] <= L'9')
	{
		fRegDB = 1;
	}
	else
	{
		ASSERT(i_wszLocator[0] == 'a');
		if (L'a' != i_wszLocator[0])
			return E_INVALIDARG;
		wszTableIndex = i_wszLocator + 1;
		ASSERT(wszTableIndex && i_QueryMeta && i_QueryData);
		if (NULL == wszTableIndex || NULL == i_QueryMeta || NULL == i_QueryData)
			return E_INVALIDARG;
		if (iST_COLUMN_FILE == pQueryCell[0].iColumn)
			wszFileName = (LPWSTR) pQueryCell[0].pData;
		ASSERT(wszFileName);
		if (NULL == wszFileName)
			return E_INVALIDARG;
		if (!(i_fTable & 0x00100000))
		{
		// (the file of the tables open: one at a time)
			if (NULL != g_wszAppExpFilename)
			{
				ASSERT(lstrcmpW( g_wszAppExpFilename, wszFileName ) == 0);
				if (0 != lstrcmpW(g_wszAppExpFilename, wszFileName))
					return E_INVALIDARG;
			}
			else
			{
				g_wszAppExpFilename = (LPWSTR) CoTaskMemAlloc((lstrlenW(wszFileName) + 1) * sizeof(WCHAR));
				if (NULL == g_wszAppExpFilename)
					return E_OUTOFMEMORY;
				ASSERT(lstrcpyW ( g_wszAppExpFilename, wszFileName ));
				if (NULL == lstrcpyW(g_wszAppExpFilename, wszFileName))
					return E_UNEXPECTED;
				g_cAppExpTables = 0;
			}
		}
	}

	iTable = wcstol(wszTableIndex, NULL, 10);
	if (1 == fRegDB)
	{
		ASSERT(0x00000001L & i_fTable);
		if (!(fST_TABLE_READONLY & i_fTable))
			return E_INVALIDARG;
		hr = CoRegGetICR(&pICR);
		if (FAILED(hr))
			return hr;
		hr = pICR->OpenTable(&COMRegSchema, iTable, &tableid);
	}
	else
	{
		if (i_fTable & 0x00100000)
		{
			hr = OpenClb(wszFileName, i_fTable, &pICR);
		}
		else if (0 == g_cAppExpTables)
		{
			hr = OpenClb(wszFileName, i_fTable, &pICR);
			if (FAILED(hr))
				goto Cleanup;
			m_pICR = pICR;
		}
		else
		{
			pICR = m_pICR;
			pICR->AddRef();
		}
		if (FAILED(hr))
			goto Cleanup;
		hr = pICR->OpenTable(&AppExpSchema, iTable, &tableid);
	}
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }

// The table (the binary does not free it when its initialization fails):
	pTable = new CSimpleTable(tableid, pICR, i_fTable, fRegDB, i_did, i_tid);
	if (NULL == pTable)
		return E_OUTOFMEMORY;
	hr = pTable->AllocCacheHeader();
	if (FAILED(hr))
		goto Cleanup;
	pTable->AddRef();
	hr = pTable->Initialize((STQueryCell*) i_QueryData, (ULONG) (ULONG_PTR) i_QueryMeta);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	*o_ppv = static_cast<ISimpleTableWrite*>(pTable);

Cleanup:
// (the RegDB's ICR is the table's from now on, and not released here, nor on a failure)
	if (1 == fRegDB)
		return hr;
	if (NULL != pICR)
	{
		pICR->Release();
		pICR = NULL;
	}
	if (FAILED(hr) && !(i_fTable & 0x00100000) && NULL != g_wszAppExpFilename)
	{
		CoTaskMemFree(g_wszAppExpFilename);
		g_wszAppExpFilename = NULL;
	}
	return hr;
}
