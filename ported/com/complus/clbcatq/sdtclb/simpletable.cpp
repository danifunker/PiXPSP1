//
// simpletable.cpp: the read-only data table of the Simple Tables v1 over a table of a .clb file
// (comcat\sdtclb\simpletable.cpp of the COM+ tree, which no tree has): CSimpleTable, a cursor over the
// rows an IComponentRecords query gives, its column meta from the fixed meta tables (sdtfxd's column
// meta of the table, 5c46995e-...), the strings converted from the UTF-8 of the file. Written after the
// x86 XP SP1 clbcatq.dll (7700ca69-7700e118); the 2002 descendant in the XP tree (inetsrv\iis\config\
// src\stores\complibtable\simpletable.cpp, Simple Tables v2) gave the names. The address of each
// function is at its definition; the asserts of the binary (an empty function in its free build) are
// kept as ASSERT.
//

#include "sdtclb.h"
#include "clbcatq.h"

// The column meta of a table, with its registry columns (sdtfxd)
static const GUID tidCOLUMNMETAREG = {0x5c46995e, 0xd7e9, 0x11d1, {0x8e, 0x16, 0x00, 0xc0, 0x4f, 0xc2, 0xe0, 0xc7}};  // 76fdac54

#define iINDEXHINT_PRIMARYKEY   0xF0000007L     // the index hint naming the table's primary key

// 7700e099
CSimpleTable::CSimpleTable(TABLEID i_tableid, IComponentRecords* i_pICR, DWORD i_fTable, ULONG i_fRegDB, const GUID* i_pdid, const GUID* i_ptid)
{
	m_cRef = 0;
	m_tableid = i_tableid;
	m_fTable = i_fTable;
	m_fRegDB = i_fRegDB;
	m_tid = *i_ptid;
	m_did = *i_pdid;

// 7700ccb1
	m_pICR = NULL;
	m_pRecord = NULL;
	m_pQryHint = NULL;
	m_cQryColumns = 0;
	m_rgiColumn = NULL;
	m_rgfCompare = NULL;
	m_rgpbData = NULL;
	m_rgcbData = NULL;
	m_rgiType = NULL;
	m_bInitialized = false;
	m_bPopulated = false;
	m_pColumnMeta = NULL;
	m_cPKColumns = 0;
	m_idenColumns = NULL;
	m_idenType = NULL;
	m_idenCompare = NULL;
	m_idencbData = NULL;
	m_idenpbData = NULL;
	m_pCacheHeader = NULL;
	m_cWriteColumns = 0;
	m_pDBType = NULL;
	m_pColumnData = NULL;
	m_pColcb = NULL;
	m_pColcbBuf = NULL;
	m_pColumnHr = NULL;
	m_pColumnOrdinal = NULL;

	ASSERT(pICR != 0);
	m_pICR = i_pICR;
	if (1 != m_fRegDB)
	{
	// (an export file's: the table holds a reference; one opened for the dispenser's cache counts)
		m_pICR->AddRef();
		if (!(m_fTable & 0x00100000))
			g_cAppExpTables++;
	}
}

// 7700ca69
CSimpleTable::~CSimpleTable()
{
	CacheNode* pNode;
	CacheNode* pNext;
	ULONG i;

	if (m_bPopulated)
		m_pICR->CloseCursor(&m_curCacheTable);
	if (NULL != m_pICR)
	{
		if (1 == m_fRegDB)
		{
			CoRegReleaseICR(&m_pICR);
		}
		else
		{
			m_pICR->Release();
			if (!(m_fTable & 0x00100000) && 0 == --g_cAppExpTables && NULL != g_wszAppExpFilename)
			{
				CoTaskMemFree(g_wszAppExpFilename);
				g_wszAppExpFilename = NULL;
			}
		}
	}
	// (the binary walks the header as the first node of the list: its first field is NULL)
	for (pNode = (CacheNode*) m_pCacheHeader; NULL != pNode; pNode = pNext)
	{
		pNext = pNode->pNext;
		if (NULL != pNode->pwsz)
		{
			CoTaskMemFree(pNode->pwsz);
			pNode->pwsz = NULL;
		}
		CoTaskMemFree(pNode);
	}
	if (NULL != m_pColumnMeta) { CoTaskMemFree(m_pColumnMeta); m_pColumnMeta = NULL; }
	if (NULL != m_rgfCompare) { CoTaskMemFree(m_rgfCompare); m_rgfCompare = NULL; }
	if (NULL != m_pQryHint) { CoTaskMemFree(m_pQryHint); m_pQryHint = NULL; }
	if (NULL != m_rgiColumn) { CoTaskMemFree(m_rgiColumn); m_rgiColumn = NULL; }
	if (NULL != m_rgcbData) { CoTaskMemFree(m_rgcbData); m_rgcbData = NULL; }
	if (NULL != m_rgiType) { CoTaskMemFree(m_rgiType); m_rgiType = NULL; }
	if (NULL != m_rgpbData)
	{
		for (i = 0; i < m_cQryColumns; i++)
			if (NULL != m_rgpbData[i])
				CoTaskMemFree(m_rgpbData[i]);
	}
	if (NULL != m_rgpbData) { CoTaskMemFree(m_rgpbData); m_rgpbData = NULL; }
	if (NULL != m_idenColumns) { CoTaskMemFree(m_idenColumns); m_idenColumns = NULL; }
	if (NULL != m_idenType) { CoTaskMemFree(m_idenType); m_idenType = NULL; }
	if (NULL != m_idenCompare) { CoTaskMemFree(m_idenCompare); m_idenCompare = NULL; }
	if (NULL != m_idencbData) { CoTaskMemFree(m_idencbData); m_idencbData = NULL; }
	if (NULL != m_idenpbData) { CoTaskMemFree(m_idenpbData); m_idenpbData = NULL; }
	if (NULL != m_pDBType) { CoTaskMemFree(m_pDBType); m_pDBType = NULL; }
	if (NULL != m_pColumnData) { CoTaskMemFree(m_pColumnData); m_pColumnData = NULL; }
	if (NULL != m_pColcb) { CoTaskMemFree(m_pColcb); m_pColcb = NULL; }
	if (NULL != m_pColcbBuf) { CoTaskMemFree(m_pColcbBuf); m_pColcbBuf = NULL; }
	if (NULL != m_pColumnHr) { CoTaskMemFree(m_pColumnHr); m_pColumnHr = NULL; }
	if (NULL != m_pColumnOrdinal) { CoTaskMemFree(m_pColumnOrdinal); m_pColumnOrdinal = NULL; }
}

// 7700cc70
HRESULT CSimpleTable::AllocCacheHeader()
{
	ASSERT(NULL == m_pCacheHeader);
	m_pCacheHeader = (CacheHeader*) CoTaskMemAlloc(sizeof(CacheHeader));
	if (NULL == m_pCacheHeader)
		return E_OUTOFMEMORY;
	m_pCacheHeader->ulReserved = 0;
	m_pCacheHeader->pHead = NULL;
	return S_OK;
}

// 7700cd3e
STDMETHODIMP CSimpleTable::QueryInterface(REFIID riid, LPVOID* ppv)
{
	if (riid == IID_IUnknown || riid == IID_ISimpleTableRead || riid == IID_ISimpleTableWrite)
	{
		*ppv = static_cast<ISimpleTableWrite*>(this);
		AddRef();
		return S_OK;
	}
	ASSERT(0);
	return E_NOINTERFACE;
}

// 76fd4738
STDMETHODIMP_(ULONG) CSimpleTable::AddRef()
{
	return InterlockedIncrement(&m_cRef);
}

// 7700e06a
STDMETHODIMP_(ULONG) CSimpleTable::Release()
{
	LONG cRef = InterlockedDecrement(&m_cRef);
	if (0 == cRef)
		delete this;
	return cRef;
}

// 7700cda7: the column meta of the table (from the fixed meta tables of its database), the query: the
// index of its iST_COLUMN_INDEXHINT cell, the columns of the others
HRESULT CSimpleTable::Initialize(STQueryCell* i_aQueryCell, ULONG i_nQueryCells)
{
	ISimpleTableDispenser*  pDispenser = NULL;
	ISimpleTableRead*       pMeta = NULL;
	STQueryCell             cellTid;
	ULONG*                  pul;
	ULONG                   iColumn;
	ULONG                   iCell;
	ULONG                   iQuery;
	ULONG                   cbData;
	HRESULT                 hr;

	m_aQueryCell = i_aQueryCell;
	m_nQueryCells = i_nQueryCells;

	hr = GetSimpleTableDispenser(IID_ISimpleTableDispenser, (LPVOID*) &pDispenser);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }

// The column meta of the table:
	cellTid.pData = &m_tid;
	cellTid.eOperator = eST_OPERATOR_EQUAL;
	cellTid.iColumn = iST_COLUMN_TID;
	cellTid.dbType = DBTYPE_GUID;
	cellTid.cbSize = sizeof(GUID);
	hr = pDispenser->GetServerTable(m_did, tidCOLUMNMETAREG, &cellTid, (LPVOID) 1, eST_QUERYFORMAT_1,
				fST_TABLE_READONLY | fST_TABLE_NONMARSHALLABLE, (LPVOID*) &pMeta);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	hr = pMeta->GetTableMeta(NULL, NULL, NULL, NULL, NULL, NULL, &m_cColumns, NULL);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	m_pColumnMeta = (SimpleColumnMeta*) CoTaskMemAlloc(m_cColumns * sizeof(SimpleColumnMeta));
	if (NULL == m_pColumnMeta)
	{
		hr = E_OUTOFMEMORY;
		goto Cleanup;
	}
	hr = pMeta->RestartRow();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
	for (iColumn = 0, hr = pMeta->MoveToNextRow(); E_ST_NOMORE != hr; iColumn++, hr = pMeta->MoveToNextRow())
	{
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		hr = pMeta->GetColumn(1, NULL, NULL, (LPVOID*) &pul);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		m_pColumnMeta[iColumn].dbType = *pul;
		hr = pMeta->GetColumn(2, NULL, NULL, (LPVOID*) &pul);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		m_pColumnMeta[iColumn].cbSize = *pul;
		hr = pMeta->GetColumn(3, NULL, NULL, (LPVOID*) &pul);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
		m_pColumnMeta[iColumn].fMeta = *pul;
		if (fST_COLUMN_PRIMARYKEY & m_pColumnMeta[iColumn].fMeta)
			m_cPKColumns++;
	}
	ASSERT(m_cColumns == i);
	if (m_cColumns != iColumn)
	{
		hr = E_UNEXPECTED;
		goto Cleanup;
	}

// The query by the primary key:
	m_PKQryHint.iType = QH_COLUMN;
	if (1 == m_cPKColumns)
		m_PKQryHint.columnid = 1;
	else if (m_cPKColumns > 1)
		m_PKQryHint.columnid = QUERYHINT_PK_MULTICOLUMN;

// The reserved cells: the index hint
	for (iCell = 0; iCell < i_nQueryCells; iCell++)
	{
		if (i_aQueryCell[iCell].iColumn < iST_COLUMN_RESERVED)
			break;
		if (iST_COLUMN_INDEXHINT == i_aQueryCell[iCell].iColumn)
		{
			ASSERT(NULL == m_pQryHint);
			m_pQryHint = (QUERYHINT*) CoTaskMemAlloc(sizeof(QUERYHINT));
			if (NULL == m_pQryHint)
			{
				hr = E_OUTOFMEMORY;
				goto Cleanup;
			}
			if (iINDEXHINT_PRIMARYKEY == *(ULONG*) i_aQueryCell[iCell].pData)
			{
				m_pQryHint->iType = QH_COLUMN;
				m_pQryHint->columnid = m_PKQryHint.columnid;
			}
			else
			{
			// The index of a column, by its name in the COMReg schema. (The binary formats the name
			// with wsprintfA: the index names of COM+ 1.5's QUERYHINT are ANSI; the port's storage
			// engine is the 2002 one, whose QUERYHINT and index names are wide, so the name is wide.)
				wsprintfW((LPWSTR) m_szIndexName, L"COMReg.Dex_Col%x", *(ULONG*) i_aQueryCell[iCell].pData);
				m_pQryHint->iType = QH_INDEX;
				m_pQryHint->szIndex = (LPCWSTR) m_szIndexName;
			}
		}
	}

// The query cells:
	m_cQryColumns = i_nQueryCells - iCell;
	if (0 != m_cQryColumns)
	{
		m_rgiColumn = (ULONG*) CoTaskMemAlloc(m_cQryColumns * sizeof(ULONG));
		m_rgcbData = (ULONG*) CoTaskMemAlloc(m_cQryColumns * sizeof(ULONG));
		m_rgiType = (DBTYPE*) CoTaskMemAlloc(m_cQryColumns * sizeof(DBTYPE));
		m_rgfCompare = (DBCOMPAREOP*) CoTaskMemAlloc(m_cQryColumns * sizeof(DBCOMPAREOP));
		if (NULL == m_rgiColumn || NULL == m_rgcbData || NULL == m_rgiType || NULL == m_rgfCompare)
		{
			hr = E_OUTOFMEMORY;
			goto Cleanup;
		}
		m_rgpbData = (void**) CoTaskMemAlloc(m_cQryColumns * sizeof(void*));
		if (NULL == m_rgpbData)
		{
			hr = E_OUTOFMEMORY;
			goto Cleanup;
		}
		memset(m_rgpbData, 0, m_cQryColumns * sizeof(void*));

		for (iQuery = 0; iCell < i_nQueryCells; iCell++)
		{
			if (i_aQueryCell[iCell].iColumn >= iST_COLUMN_RESERVED)
				continue;
			m_rgiColumn[iQuery] = i_aQueryCell[iCell].iColumn + 1;
			m_rgcbData[iQuery] = i_aQueryCell[iCell].cbSize;
			m_rgiType[iQuery] = (DBTYPE) i_aQueryCell[iCell].dbType;
			switch (i_aQueryCell[iCell].eOperator)
			{
				case eST_OPERATOR_EQUAL:
					m_rgfCompare[iQuery] = DBCOMPAREOPS_EQ;
				break;
				case eST_OPERATOR_NOTEQUAL:
					m_rgfCompare[iQuery] = DBCOMPAREOPS_NE;
				break;
				default:
					ASSERT(0);
					hr = E_INVALIDARG;
				goto Cleanup;
			}
			cbData = m_rgcbData[iQuery];
			if (0 < cbData && NULL != i_aQueryCell[iCell].pData)
			{
				m_rgpbData[iQuery] = CoTaskMemAlloc(cbData);
				if (NULL == m_rgpbData[iQuery])
				{
					hr = E_OUTOFMEMORY;
					goto Cleanup;
				}
				memcpy(m_rgpbData[iQuery], i_aQueryCell[iCell].pData, cbData);
			}
			else
			{
				m_rgiType[iQuery] = DBTYPE_NULL;
			}
			iQuery++;
		}
	}
	hr = S_OK;
	m_bInitialized = true;
	goto Done;

Cleanup:
	m_bInitialized = false;
	if (NULL != m_rgpbData)
	{
		for (iQuery = 0; iQuery < m_cQryColumns; iQuery++)
			if (NULL != m_rgpbData[iQuery])
			{
				CoTaskMemFree(m_rgpbData[iQuery]);
				m_rgpbData[iQuery] = NULL;
			}
	}
	if (NULL != m_pColumnMeta) { CoTaskMemFree(m_pColumnMeta); m_pColumnMeta = NULL; }
	if (NULL != m_rgiColumn) { CoTaskMemFree(m_rgiColumn); m_rgiColumn = NULL; }
	if (NULL != m_rgpbData) { CoTaskMemFree(m_rgpbData); m_rgpbData = NULL; }
	if (NULL != m_rgcbData) { CoTaskMemFree(m_rgcbData); m_rgcbData = NULL; }
	if (NULL != m_rgiType) { CoTaskMemFree(m_rgiType); m_rgiType = NULL; }
	if (NULL != m_rgfCompare) { CoTaskMemFree(m_rgfCompare); m_rgfCompare = NULL; }

Done:
	if (NULL != pMeta)
	{
		pMeta->Release();
		pMeta = NULL;
	}
	if (NULL != pDispenser)
		pDispenser->Release();
	return hr;
}

// 7700d3d5: (again) the rows of the query
STDMETHODIMP CSimpleTable::PopulateCache()
{
	CacheNode*  pNode;
	CacheNode*  pNext;
	HRESULT     hr;

	ASSERT(m_pICR != 0);
	ASSERT(m_bInitialized == 1);
	if (m_bPopulated)
	{
		m_pICR->CloseCursor(&m_curCacheTable);
		pNode = m_pCacheHeader->pHead;
		m_pCacheHeader->pHead = NULL;
		for (; NULL != pNode; pNode = pNext)
		{
			pNext = pNode->pNext;
			if (NULL != pNode->pwsz)
			{
				CoTaskMemFree(pNode->pwsz);
				pNode->pwsz = NULL;
			}
			CoTaskMemFree(pNode);
		}
	}

// (0x8 of the level of service: the first population is skipped once)
	if (m_fTable & 0x00000008L)
	{
		m_fTable &= ~0x00000008L;
		hr = S_OK;
		m_cRows = 0;
	}
	else
	{
		hr = m_pICR->QueryByColumns(m_tableid, m_pQryHint, m_cQryColumns, m_rgiColumn, m_rgfCompare,
					(const void**) m_rgpbData, m_rgcbData, m_rgiType, NULL, 0, &m_curCacheTable, NULL);
		if (SUCCEEDED(hr) || CLDB_E_RECORD_NOTFOUND == hr)
			m_bPopulated = true;
		if (SUCCEEDED(hr))
			hr = m_pICR->GetCount(&m_curCacheTable, &m_cRows);
		if (CLDB_E_RECORD_NOTFOUND == hr)
		{
			hr = S_OK;
			m_cRows = 0;
		}
	}
	m_iRow = ~0;
	return hr;
}

// 7700d4f4
STDMETHODIMP CSimpleTable::RestartRow()
{
	m_iRow = ~0;
	return S_OK;
}

// 7700d501
STDMETHODIMP CSimpleTable::MoveToNextRow()
{
	ULONG       iRow = m_iRow + 1;
	int         cRecords;
	HRESULT     hr;

	if (m_cRows <= iRow)
		return E_ST_NOMORE;
	m_iRow = iRow;
	hr = m_pICR->MoveTo(&m_curCacheTable, iRow);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }
	cRecords = 1;
	return m_pICR->ReadCursor(&m_curCacheTable, &m_pRecord, &cRecords);
}

// 7700d56d
STDMETHODIMP CSimpleTable::MoveToRowByIndex(ULONG i_iRow)
{
	int         cRecords;
	HRESULT     hr;

	if (i_iRow >= m_cRows)
		return E_ST_NOMORE;
	m_iRow = i_iRow;
	hr = m_pICR->MoveTo(&m_curCacheTable, i_iRow);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }
	cRecords = 1;
	return m_pICR->ReadCursor(&m_curCacheTable, &m_pRecord, &cRecords);
}

// 7700d5d8: a query by the primary key's values (i_apv, i_acb) and the table's query, the first
// row found becomes the current one
STDMETHODIMP CSimpleTable::MoveToRowByIdentity(ULONG* i_acb, LPVOID* i_apv)
{
	ULONG       i;
	ULONG       cIdentity;
	int         cFetched = 0;
	HRESULT     hr;

	if (0 == m_cRows)
		return E_ST_NOMORE;

	if (NULL == m_idenColumns)
	{
	// The primary key's columns, then the table's query:
		cIdentity = m_cQryColumns + m_cPKColumns;
		m_idenColumns = (ULONG*) CoTaskMemAlloc(cIdentity * sizeof(ULONG));
		if (NULL == m_idenColumns) return E_OUTOFMEMORY;
		ASSERT(NULL == m_idenType);
		m_idenType = (DBTYPE*) CoTaskMemAlloc(cIdentity * sizeof(DBTYPE));
		if (NULL == m_idenType) return E_OUTOFMEMORY;
		ASSERT(NULL == m_idenCompare);
		m_idenCompare = (DBCOMPAREOP*) CoTaskMemAlloc(cIdentity * sizeof(DBCOMPAREOP));
		if (NULL == m_idenCompare) return E_OUTOFMEMORY;
		ASSERT(NULL == m_idencbData);
		m_idencbData = (ULONG*) CoTaskMemAlloc(cIdentity * sizeof(ULONG));
		if (NULL == m_idencbData) return E_OUTOFMEMORY;
		ASSERT(NULL == m_idenpbData);
		m_idenpbData = (void**) CoTaskMemAlloc(cIdentity * sizeof(void*));
		if (NULL == m_idenpbData) return E_OUTOFMEMORY;

		if (0 != m_cQryColumns)
		{
			memcpy(m_idenColumns + m_cPKColumns, m_rgiColumn, m_cQryColumns * sizeof(ULONG));
			memcpy(m_idenType + m_cPKColumns, m_rgiType, m_cQryColumns * sizeof(DBTYPE));
			memcpy(m_idenCompare + m_cPKColumns, m_rgfCompare, m_cQryColumns * sizeof(DBCOMPAREOP));
			memcpy(m_idencbData + m_cPKColumns, m_rgcbData, m_cQryColumns * sizeof(ULONG));
			memcpy(m_idenpbData + m_cPKColumns, m_rgpbData, m_cQryColumns * sizeof(void*));
		}
	// (the primary key is the first columns of the table)
		for (i = 0; i < m_cPKColumns; i++)
		{
			m_idenColumns[i] = i + 1;
			m_idenType[i] = (DBTYPE) m_pColumnMeta[i].dbType;
			m_idenCompare[i] = DBCOMPAREOPS_EQ;
			m_idencbData[i] = m_pColumnMeta[i].cbSize;
		}
	}

	for (i = 0; i < m_cPKColumns; i++)
	{
		m_idenpbData[i] = i_apv[i];
		if (NULL != i_acb && !(fST_COLUMN_FIXEDLENGTH & m_pColumnMeta[i].fMeta))
			m_idencbData[i] = i_acb[i];
	}

	hr = m_pICR->QueryByColumns(m_tableid, &m_PKQryHint, m_cQryColumns + m_cPKColumns, m_idenColumns, m_idenCompare,
				(const void**) m_idenpbData, m_idencbData, m_idenType, &m_pRecord, 1, NULL, &cFetched);
	if (CLDB_E_RECORD_NOTFOUND == hr)
		hr = E_ST_NOMORE;
	return hr;
}

// 7700dcf2: a value of the current row (a string: converted from the UTF-8 of the file, kept with the
// table)
STDMETHODIMP CSimpleTable::GetColumn(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, LPVOID* o_ppv)
{
	ULONG       iOrdinal = i_iColumn + 1;
	DBTYPE      dbType;
	ULONG       cbBuf;
	ULONG       cbData;
	LPVOID      pv;
	HRESULT     hrColumn;
	HRESULT     hr;
	int         cch;
	LPWSTR      wsz = NULL;
	CacheNode*  pNode;

	if (0 == iOrdinal)
		return E_INVALIDARG;
	if (iOrdinal > m_cColumns)
		return E_ST_NOMORE;
	if (NULL == m_pRecord)
		return E_UNEXPECTED;

	if (o_pcbSize)
		*o_pcbSize = m_pColumnMeta[i_iColumn].cbSize;
	if (o_pdbType)
		*o_pdbType = m_pColumnMeta[i_iColumn].dbType;
	dbType = (DBTYPE) m_pColumnMeta[i_iColumn].dbType;
	cbBuf = m_pColumnMeta[i_iColumn].cbSize;

	switch (m_pColumnMeta[i_iColumn].dbType)
	{
		case DBTYPE_UI4:
		case DBTYPE_GUID:
		case DBTYPE_BYTES:
		case DBTYPE_DBTIMESTAMP:
		case 0x12c:     // (a type of the storage engine's, by its value: an object id)
			dbType |= DBTYPE_BYREF;
			hr = m_pICR->GetColumns(m_tableid, m_pRecord, 0x80000001, &dbType, (const void**) o_ppv, &cbBuf, o_pcbSize, &hrColumn, &iOrdinal);
			if (DBSTATUS_S_ISNULL == hr)
			{
				if (o_ppv) *o_ppv = NULL;
				if (o_pcbSize) *o_pcbSize = 0;
				hr = S_OK;
			}
		return hr;

		case DBTYPE_WSTR:
			dbType |= DBTYPE_BYREF;
			hr = m_pICR->GetColumns(m_tableid, m_pRecord, 0x80000001, &dbType, (const void**) &pv, &cbBuf, &cbData, &hrColumn, &iOrdinal);
			if (S_OK != hr)
			{
				if (DBSTATUS_S_ISNULL == hr)
				{
					if (o_ppv) *o_ppv = NULL;
					if (o_pcbSize) *o_pcbSize = 0;
					hr = S_OK;
				}
				return hr;
			}
			if (0 == cbData)
			{
				if (o_ppv) *o_ppv = (LPVOID) L"";
				if (o_pcbSize) *o_pcbSize = sizeof(WCHAR);
				return hr;
			}
			cch = MultiByteToWideChar(CP_UTF8, 0, (LPCSTR) pv, -1, NULL, 0);
			if (0 != cch)
			{
				wsz = (LPWSTR) CoTaskMemAlloc(cch * sizeof(WCHAR));
				if (NULL == wsz)
					return E_OUTOFMEMORY;
				cch = MultiByteToWideChar(CP_UTF8, 0, (LPCSTR) pv, -1, wsz, cch);
			}
			if (0 == cch)
				return (LONG) GetLastError() > 0 ? HRESULT_FROM_WIN32(GetLastError()) : (HRESULT) GetLastError();
			if (o_ppv) *o_ppv = wsz;
			if (o_pcbSize) *o_pcbSize = cch * sizeof(WCHAR);
			pNode = (CacheNode*) CoTaskMemAlloc(sizeof(CacheNode));
			if (NULL == pNode)
				return E_OUTOFMEMORY;
			pNode->pwsz = wsz;
			pNode->pNext = m_pCacheHeader->pHead;
			m_pCacheHeader->pHead = pNode;
		return hr;

		default:
			ASSERT(0);
		return E_UNEXPECTED;
	}
}

// 7700df33
STDMETHODIMP CSimpleTable::GetTableMeta(GUID* o_pdid, GUID* o_ptid, LPVOID* o_pQueryData, LPVOID* o_pQueryMeta,
				ULONG* o_pfQueryFormat, ULONG* o_pfTable, ULONG* o_pcRows, ULONG* o_pcColumns)
{
	if (o_pdid) *o_pdid = m_did;
	if (o_ptid) *o_ptid = m_tid;
	if (o_pQueryData) *o_pQueryData = m_aQueryCell;
	if (o_pQueryMeta) *o_pQueryMeta = (LPVOID) (ULONG_PTR) m_nQueryCells;
	if (o_pfQueryFormat) *o_pfQueryFormat = eST_QUERYFORMAT_1;
	if (o_pfTable) *o_pfTable = m_fTable;
	if (o_pcRows) *o_pcRows = m_cRows;
	if (o_pcColumns) *o_pcColumns = m_cColumns;
	return S_OK;
}

// 7700dfb7
STDMETHODIMP CSimpleTable::GetColumnMeta(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, ULONG* o_pfMeta)
{
	if (i_iColumn >= m_cColumns)
		return E_ST_NOMORE;
	if (o_pdbType) *o_pdbType = m_pColumnMeta[i_iColumn].dbType;
	if (o_pcbSize) *o_pcbSize = m_pColumnMeta[i_iColumn].cbSize;
	if (o_pfMeta) *o_pfMeta = m_pColumnMeta[i_iColumn].fMeta;
	return S_OK;
}

// 76fea3d3 (a function the binary shares among the slots of a few classes)
STDMETHODIMP CSimpleTable::CloneCursor(ISimpleTableRead** o_ppISTRead)
{
	return E_NOTIMPL;
}

// 7700d4d2: the file is saved
STDMETHODIMP CSimpleTable::UpdateStore()
{
	if (!m_bInitialized)
		return E_FAIL;
	return m_pICR->Save(NULL);
}

// 76ff60e6
STDMETHODIMP CSimpleTable::RestartWriteRow()
{
	return E_NOTIMPL;
}

// 76fea3d3
STDMETHODIMP CSimpleTable::MoveToNextWriteRow(ULONG* o_peAction)
{
	return E_NOTIMPL;
}

// (the arrays of a row's values for SetRow; inline in AddRowForInsert and AddRowForUpdate)
HRESULT CSimpleTable::AllocWriteColumns()
{
	if (NULL == m_pDBType)
	{
		m_pDBType = (DBTYPE*) CoTaskMemAlloc(m_cColumns * sizeof(DBTYPE));
		if (NULL == m_pDBType) return E_OUTOFMEMORY;
		ASSERT(NULL == m_pColumnData);
		m_pColumnData = (LPVOID*) CoTaskMemAlloc(m_cColumns * sizeof(LPVOID));
		if (NULL == m_pColumnData) return E_OUTOFMEMORY;
		ASSERT(NULL == m_pColcb);
		m_pColcb = (ULONG*) CoTaskMemAlloc(m_cColumns * sizeof(ULONG));
		if (NULL == m_pColcb) return E_OUTOFMEMORY;
		ASSERT(NULL == m_pColcbBuf);
		m_pColcbBuf = (ULONG*) CoTaskMemAlloc(m_cColumns * sizeof(ULONG));
		if (NULL == m_pColcbBuf) return E_OUTOFMEMORY;
		ASSERT(NULL == m_pColumnHr);
		m_pColumnHr = (HRESULT*) CoTaskMemAlloc(m_cColumns * sizeof(HRESULT));
		if (NULL == m_pColumnHr) return E_OUTOFMEMORY;
		ASSERT(NULL == m_pColumnOrdinal);
		m_pColumnOrdinal = (ULONG*) CoTaskMemAlloc(m_cColumns * sizeof(ULONG));
		if (NULL == m_pColumnOrdinal) return E_OUTOFMEMORY;
	}
	memset(m_pColumnHr, 0, m_cColumns * sizeof(HRESULT));
	return S_OK;
}

// 7700d906: a new record in the file, the current row (the binary gives the result of NewRecord
// unless the arrays cannot be allocated)
STDMETHODIMP CSimpleTable::AddRowForInsert()
{
	HRESULT hrNew;
	HRESULT hr;

	hrNew = m_pICR->NewRecord(m_tableid, &m_pRecord, 0, 0, NULL);
	hr = AllocWriteColumns();
	if (FAILED(hr))
		return hr;
	return hrNew;
}

// 7700daa9: the current row is updated in place
STDMETHODIMP CSimpleTable::AddRowForUpdate()
{
	return AllocWriteColumns();
}

// 7700da76: the current row is deleted from the file (whatever the result)
STDMETHODIMP CSimpleTable::AddRowForDelete()
{
	ULONG rid;

	m_pICR->GetRIDForRow(m_tableid, m_pRecord, &rid);
	m_pICR->DeleteRowByRID(m_tableid, rid);
	return S_OK;
}

// 7700e01a: the values set since AddRowFor* to the current record
STDMETHODIMP CSimpleTable::SetRow()
{
	HRESULT hr;

	hr = m_pICR->SetColumns(m_tableid, m_pRecord, m_cWriteColumns | 0x80000000, m_pDBType, (const void**) m_pColumnData,
				m_pColcb, m_pColcbBuf, m_pColumnHr, m_pColumnOrdinal);
	m_cWriteColumns = 0;
	return hr;
}

// 76ff60ee
STDMETHODIMP CSimpleTable::GetWriteColumn(ULONG i_iColumn, ULONG* o_pfStatus, ULONG* o_pdbType, ULONG* o_pcb, LPVOID* o_ppv)
{
	return E_NOTIMPL;
}

// 7700dc00: one more value for SetRow (a NULL value: CLDB_S_NULL's status, 3)
STDMETHODIMP CSimpleTable::SetWriteColumn(ULONG i_iColumn, ULONG i_cb, LPVOID i_pv)
{
	ULONG iOrdinal = i_iColumn + 1;

	if (0 == iOrdinal)
		return E_INVALIDARG;
	if (iOrdinal > m_cColumns)
		return E_ST_NOMORE;
	if (NULL == m_pRecord)
		return E_UNEXPECTED;

	m_pColumnOrdinal[m_cWriteColumns] = iOrdinal;
	m_pDBType[m_cWriteColumns] = (DBTYPE) m_pColumnMeta[i_iColumn].dbType;
	if (DBTYPE_WSTR == m_pColumnMeta[i_iColumn].dbType)
		m_pColcb[m_cWriteColumns] = ~0;
	else if (0 != i_cb)
		m_pColcb[m_cWriteColumns] = i_cb;
	else
		m_pColcb[m_cWriteColumns] = m_pColumnMeta[i_iColumn].cbSize;
	if (NULL == i_pv)
		m_pColumnHr[m_cWriteColumns] = DBSTATUS_S_ISNULL;
	else
		m_pColumnData[m_cWriteColumns] = i_pv;
	m_cWriteColumns++;
	return S_OK;
}
