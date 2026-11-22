//
// sdtfxd.cpp: the fixed tables of the Simple Tables v1 of COM+ (comcat\sdtfxdr\sdtfxd.cpp of the COM+
// tree, which no tree has): the data table dispenser and the read-only table over the data of
// sdtfxd_data.cpp (see sdtfxd.h). Written after the x86 XP SP1 clbcatq.dll; the address of each
// function is at its definition, the asserts of the binary (an empty function in its free build) are
// kept as ASSERT.
//

#include "sdtfxd.h"

// The tables of the column meta (the query's iST_COLUMN_TID cell names the table whose meta is given)
static const GUID tidCOLUMNMETA = {0x5c46995d, 0xd7e9, 0x11d1, {0x8e, 0x16, 0x00, 0xc0, 0x4f, 0xc2, 0xe0, 0xc7}};     // 76fdac64
static const GUID tidCOLUMNMETAREG = {0x5c46995e, 0xd7e9, 0x11d1, {0x8e, 0x16, 0x00, 0xc0, 0x4f, 0xc2, 0xe0, 0xc7}};  // 76fdac54

// 76fd3fa6: the table i_tid of the database i_did (for the column meta: the meta of the table of the
// query's TID cell); the object becomes the table
STDMETHODIMP CSDTFxd::GetTable(GUID* i_did, GUID* i_tid, LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat,
				ULONG i_fTable, LPWSTR i_wszLocator, LPVOID* o_ppv)
{
	STQueryCell*            pQueryCell = (STQueryCell*) i_QueryData;
	const DatabaseTables*   aDatabases;
	ULONG                   cDatabases;
	const GUID*             ptidKey;
	const TidToWire*        aTables;
	ULONG                   cTables;
	ULONG                   i;

	ASSERT(!m_fIsTable);
	if (m_fIsTable)
		return E_UNEXPECTED;

	if (*i_tid == tidCOLUMNMETA)
		m_fTable |= fFXD_COLUMNMETA;
	else if (*i_tid == tidCOLUMNMETAREG)
		m_fTable |= fFXD_COLUMNMETAREG;
	else
		m_fTable |= fFXD_TABLES;

	ASSERT(0 != o_ppv);
	if (0 == o_ppv)
		return E_INVALIDARG;
	*o_ppv = NULL;
	ASSERT(1L == i_eQueryFormat);
	if (eST_QUERYFORMAT_1 != i_eQueryFormat)
		return E_INVALIDARG;
	ASSERT((fST_TABLE_READONLY & i_fTable) && (fST_TABLE_NONMARSHALLABLE & i_fTable));
	if (!((fST_TABLE_READONLY & i_fTable) && (fST_TABLE_NONMARSHALLABLE & i_fTable)))
		return E_INVALIDARG;
	ASSERT(!((0x00000008L | 0x00010000L) & i_fTable));
	if ((0x00000008L | 0x00010000L) & i_fTable)
		return E_INVALIDARG;
	ASSERT(0 == i_wszLocator);
	if (0 != i_wszLocator)
		return E_INVALIDARG;

	if (m_fTable & (fFXD_COLUMNMETA | fFXD_COLUMNMETAREG))
	{
		ASSERT(1 == (ULONG_PTR) i_QueryMeta);
		if (1 != (ULONG_PTR) i_QueryMeta)
			return E_INVALIDARG;
		ASSERT(0xF0000006L == pQueryCell->iColumn && 0L == pQueryCell->eOperator);
		if (!(iST_COLUMN_TID == pQueryCell->iColumn && 0 == pQueryCell->eOperator))
			return E_INVALIDARG;
		ASSERT(DBTYPE_GUID == pQueryCell->dbType && sizeof (GUID) == pQueryCell->cbSize);
		if (!(DBTYPE_GUID == pQueryCell->dbType && sizeof(GUID) == pQueryCell->cbSize))
			return E_INVALIDARG;
		ASSERT(0 != pQueryCell->pData);
		if (0 == pQueryCell->pData)
			return E_INVALIDARG;
		aDatabases = g_aColumnMetaDatabases;
		cDatabases = g_cColumnMetaDatabases;
		ptidKey = (const GUID*) pQueryCell->pData;
	}
	else
	{
		ASSERT(0 == (ULONG_PTR) i_QueryMeta);
		if (0 != (ULONG_PTR) i_QueryMeta)
			return E_INVALIDARG;
		aDatabases = g_aTableDatabases;
		cDatabases = g_cTableDatabases;
		ptidKey = i_tid;
	}

// The database, then the table:
	for (i = 0; i < cDatabases; i++)
		if (*aDatabases[i].pdid == *i_did)
			break;
	if (i >= cDatabases)
		return E_INVALIDARG;
	aTables = aDatabases[i].aTables;
	cTables = aDatabases[i].cTables;
	if (NULL == aTables)
		return E_INVALIDARG;
	for (i = 0; i < cTables; i++)
		if (*aTables[i].ptid == *ptidKey)
			break;
	if (i >= cTables)
		return E_INVALIDARG;

	m_pmapTidToWire = &aTables[i];
	m_fTable |= i_fTable & fST_TABLE_SINGLECURSOR;
	*o_ppv = static_cast<ISimpleTableRead*>(this);
	static_cast<IClassFactory*>(this)->AddRef();
	InterlockedIncrement(&m_fIsTable);
	return S_OK;
}

// 7700e541
STDMETHODIMP CSDTFxd::PopulateCache()
{
	RestartRow();
	return S_OK;
}

// 7700e550
STDMETHODIMP CSDTFxd::RestartRow()
{
	m_iRow = ~0;
	return S_OK;
}

// 7700e55d
STDMETHODIMP CSDTFxd::MoveToNextRow()
{
	ULONG iRow = m_iRow + 1;

	if (m_pmapTidToWire->cRows <= iRow)
		return E_ST_NOMORE;
	m_iRow = iRow;
	return S_OK;
}

// 7700e57c
STDMETHODIMP CSDTFxd::MoveToRowByIndex(ULONG i_iRow)
{
	if (m_pmapTidToWire->cRows <= i_iRow)
		return E_ST_NOMORE;
	m_iRow = i_iRow;
	return S_OK;
}

// 7700e59b: the column meta tables are indexed by the column (i_apv[0]: its index); the others are
// searched column by column of their primary key, each from the row the previous one matched (the
// binary does not check that a later match keeps the earlier columns'), the strings without case
STDMETHODIMP CSDTFxd::MoveToRowByIdentity(ULONG* i_acb, LPVOID* i_apv)
{
	const ColumnMetaI*  pcolmeta;
	LPVOID*             ppvValue = i_apv;
	ULONG               iColumn;
	ULONG               iRow = 0;
	ULONG_PTR           fFound = (ULONG_PTR) i_apv;     // (the binary keeps it in the slot of i_apv: with no
	                                                    // primary key column the table's first row is found)

	ASSERT(0 == i_cb);
	if (0 != i_acb)
		return E_INVALIDARG;
	if (0 == m_pmapTidToWire->cRows)
		return E_ST_NOMORE;

	if (m_fTable & (fFXD_COLUMNMETA | fFXD_COLUMNMETAREG))
		return MoveToRowByIndex(*(ULONG*) i_apv[0]);

	for (iColumn = 0; iColumn < m_pmapTidToWire->cColumns; iColumn++)
	{
		if (iRow >= m_pmapTidToWire->cRows)
			break;
		pcolmeta = &m_pmapTidToWire->acolmetai[iColumn];
		if (!(fST_COLUMN_PRIMARYKEY & pcolmeta->fMeta))
			continue;
		ASSERT(!(0x00000008 & (m_pmapTidToWire->acolmetai)[iColumn].fMeta));
		if (0x00000008 & pcolmeta->fMeta)
			return E_INVALIDARG;

		fFound = FALSE;
		switch (pcolmeta->dbType)
		{
			case DBTYPE_UI4:
				for (; iRow < m_pmapTidToWire->cRows; iRow++)
					if ((ULONG) (ULONG_PTR) m_pmapTidToWire->apvRows[iRow * m_pmapTidToWire->cColumns + iColumn] == *(ULONG*) *ppvValue)
					{
						fFound = TRUE;
						break;
					}
			break;
			case DBTYPE_GUID:
				for (; iRow < m_pmapTidToWire->cRows; iRow++)
					if (0 == memcmp(m_pmapTidToWire->apvRows[iRow * m_pmapTidToWire->cColumns + iColumn], *ppvValue, sizeof(GUID)))
					{
						fFound = TRUE;
						break;
					}
			break;
			case DBTYPE_WSTR:
				for (; iRow < m_pmapTidToWire->cRows; iRow++)
					if (0 == _wcsicmp((LPCWSTR) m_pmapTidToWire->apvRows[iRow * m_pmapTidToWire->cColumns + iColumn], (LPCWSTR) *ppvValue))
					{
						fFound = TRUE;
						break;
					}
			break;
			default:
				ASSERT(0);
			return E_UNEXPECTED;
		}
		ppvValue++;
		if (!fFound)
			return E_ST_NOMORE;
	}
	if (!fFound)
		return E_ST_NOMORE;
	m_iRow = iRow;
	return S_OK;
}

// 7700e788: a DBTYPE_UI4 value is in its cell (o_ppv points to the cell), the others are pointed to
// by it; the column meta tables of fFXD_COLUMNMETA have their first four columns
STDMETHODIMP CSDTFxd::GetColumn(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, LPVOID* o_ppv)
{
	const ColumnMetaI*  pcolmeta;
	const void* const*  ppvCell;

	ASSERT(0 != o_pv);
	if (0 == o_ppv)
		return E_INVALIDARG;
	*o_ppv = NULL;
	ASSERT(m_pmapTidToWire->cRows > m_iRow);
	if (!(m_pmapTidToWire->cRows > m_iRow))
		return E_UNEXPECTED;
	if (m_fTable & fFXD_COLUMNMETA)
	{
		if (i_iColumn >= 4)
			return E_ST_NOMORE;
	}
	else if (i_iColumn >= m_pmapTidToWire->cColumns)
	{
		return E_ST_NOMORE;
	}

	pcolmeta = &m_pmapTidToWire->acolmetai[i_iColumn];
	ppvCell = &m_pmapTidToWire->apvRows[m_iRow * m_pmapTidToWire->cColumns + i_iColumn];
	*o_ppv = (DBTYPE_UI4 == pcolmeta->dbType) ? (LPVOID) ppvCell : (LPVOID) *ppvCell;
	if (o_pdbType)
		*o_pdbType = pcolmeta->dbType;
	if (o_pcbSize)
	{
		if (DBTYPE_WSTR == pcolmeta->dbType)
			*o_pcbSize = (NULL != *o_ppv) ? (ULONG) (wcslen((LPCWSTR) *o_ppv) + 1) * sizeof(WCHAR) : 0;
		else
			*o_pcbSize = pcolmeta->cbSize;
	}
	return S_OK;
}

// 7700e882: the query and the identity of the table are not given (E_NOTIMPL when asked for)
STDMETHODIMP CSDTFxd::GetTableMeta(GUID* o_pdid, GUID* o_ptid, LPVOID* o_pQueryData, LPVOID* o_pQueryMeta,
				ULONG* o_pfQueryFormat, ULONG* o_pfTable, ULONG* o_pcRows, ULONG* o_pcColumns)
{
	ASSERT(0 == o_pdid);
	ASSERT(0 == o_ptid);
	ASSERT(0 == o_pQueryData);
	ASSERT(0 == o_pQueryMeta);
	ASSERT(0 == o_fQueryFormat);
	ASSERT(0 == o_fTable);
	if (0 != o_pdid || 0 != o_ptid || 0 != o_pQueryData || 0 != o_pQueryMeta || 0 != o_pfQueryFormat || 0 != o_pfTable)
		return E_NOTIMPL;
	if (o_pcRows)
		*o_pcRows = m_pmapTidToWire->cRows;
	if (o_pcColumns)
		*o_pcColumns = m_pmapTidToWire->cColumns;
	return S_OK;
}

// 7700e93e
STDMETHODIMP CSDTFxd::GetColumnMeta(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, ULONG* o_pfMeta)
{
	if (m_fTable & fFXD_COLUMNMETA)
	{
		if (i_iColumn >= 4)
			return E_ST_NOMORE;
	}
	else if (i_iColumn >= m_pmapTidToWire->cColumns)
	{
		return E_ST_NOMORE;
	}
	if (o_pdbType)
		*o_pdbType = m_pmapTidToWire->acolmetai[i_iColumn].dbType;
	if (o_pcbSize)
		*o_pcbSize = m_pmapTidToWire->acolmetai[i_iColumn].cbSize;
	if (o_pfMeta)
		*o_pfMeta = m_pmapTidToWire->acolmetai[i_iColumn].fMeta;
	return S_OK;
}

// 7700ea19: a second object on the same table. (The binary sets the table flag on this object, not on
// the new one, whose QueryInterface then refuses ISimpleTableRead: CloneCursor gives S_OK and no
// cursor, and the new object is not freed. The port does the same.)
STDMETHODIMP CSDTFxd::CloneCursor(ISimpleTableRead** o_ppISTRead)
{
	CSDTFxd* pClone;

	if (m_fTable & fST_TABLE_SINGLECURSOR)
		return E_NOTIMPL;
	ASSERT(0 != o_ppIST);
	if (NULL == o_ppISTRead)
		return E_INVALIDARG;
	*o_ppISTRead = NULL;
	pClone = new CSDTFxd;
	if (NULL == pClone)
		return E_OUTOFMEMORY;
	pClone->m_pmapTidToWire = m_pmapTidToWire;
	pClone->m_iRow = m_iRow;
	pClone->m_fTable = m_fTable;
	m_fIsTable = TRUE;
	static_cast<IClassFactory*>(pClone)->QueryInterface(IID_ISimpleTableRead, (LPVOID*) o_ppISTRead);
	return S_OK;
}
