//
// sdtfst.cpp: the fast cache of the Simple Tables v1 (comcat\sdtfst\sdtfst.cpp of the COM+ tree, which
// no tree has): CSimpleDataTableCache and CSimpleDataTableCursor (sdtfst.h). Written after the x86
// XP SP1 clbcatq.dll, 7701c13d-7701e8b4 (catsrvut.dll links the same code); the 2002 descendant in the
// XP tree (inetsrv\iis\config\src\core\fastcache\sdtfst.cpp, Simple Tables v2) gave the names. The
// address of each function in clbcatq.dll is at its definition; the asserts of the binary (a call of
// an empty function in its free build) are kept as ASSERT.
//
// What v1 does differently from the 2002 code: a cursor (read and write row) over a shared cache, the
// rows and the variable data in separate blocks (each grown by itself), no defaults, the column meta
// flags FIXEDLENGTH (set here for the types of a fixed size) and the internal UNKNOWNSIZE, VARIABLESIZE
// and NULLABLEFIXED, a row of the write cache with its action in the DWORD after its parts.
//

#include <windows.h>
#include <objbase.h>
#include <oledb.h>
#include "sdtread.h"
#include "sdtfst.h"

#ifndef ASSERT
#define ASSERT(x) ((void) 0)
#endif

#define cmaxROWGROWTH       2500        // the most rows (and errors) a cache grows by at a time
#define cbmaxVARDATAGROWTH  100000      // the most bytes the variable data grows by at a time

// =================================================================================================
// CSimpleDataTableCache
// =================================================================================================

// 7701c1c3
CSimpleDataTableCache::CSimpleDataTableCache()
{
	m_fTable = 0;
	m_cColumns = 0;
	m_cUnknownSizes = 0;
	m_cStatusParts = 0;
	m_cValueParts = 0;
	m_acolmetas = NULL;
	m_acoloffsets = NULL;
	m_fCache = 0;
	m_cRef = 1;
	m_cReadRows = 0;
	m_cmaxReadRows = 0;
	m_pvReadCache = NULL;
	m_cbReadVarData = 0;
	m_cbmaxReadVarData = 0;
	m_pvReadVarData = NULL;
	m_cWriteRows = 0;
	m_cmaxWriteRows = 0;
	m_pvWriteCache = NULL;
	m_cbWriteVarData = 0;
	m_cbmaxWriteVarData = 0;
	m_pvWriteVarData = NULL;
	m_cErrs = 0;
	m_cmaxErrs = 0;
	m_pvErrs = NULL;
}

// 7701ddd6
CSimpleDataTableCache::~CSimpleDataTableCache()
{
	CleanupCaches();
	if (NULL != m_acolmetas) { CoTaskMemFree(m_acolmetas); m_acolmetas = NULL; }
	if (NULL != m_acoloffsets) { CoTaskMemFree(m_acoloffsets); m_acoloffsets = NULL; }
}

// 7701d2f2
HRESULT CSimpleDataTableCache::SetupMeta(DWORD i_fTable, ULONG i_cColumns, SimpleColumnMeta* i_acolmetas)
{
	ULONG               iColumn;
	BOOL                fHasPrimaryKey;
	SimpleColumnMeta*   pcolmeta;
	ColumnDataOffsets*  pcoloffsets;
	ULONG               cbStatusParts;
	ULONG               cbValueParts;

	ASSERT(0 == m_fCache);
	if (0 != m_fCache)
		return E_ST_INVALIDCACHESTATE;
	ASSERT(i_cColumns < 32768);
	if (!(i_cColumns < 32768))
		return E_INVALIDARG;

// Initialize the table flags, column count, column meta, column offsets:
	m_fTable = i_fTable;
	m_cColumns = i_cColumns;

	ASSERT(NULL == m_acolmetas);
	m_acolmetas = (SimpleColumnMeta*) CoTaskMemAlloc(m_cColumns * sizeof(SimpleColumnMeta));
	if (NULL == m_acolmetas) return E_OUTOFMEMORY;
	memcpy(m_acolmetas, i_acolmetas, m_cColumns * sizeof(SimpleColumnMeta));
	ASSERT(NULL == m_acoloffsets);
	m_acoloffsets = (ColumnDataOffsets*) CoTaskMemAlloc(m_cColumns * sizeof(ColumnDataOffsets));
	if (NULL == m_acoloffsets) return E_OUTOFMEMORY;

// Setup extended meta information:
	pcolmeta = m_acolmetas;
	pcoloffsets = m_acoloffsets;
	m_cUnknownSizes = 0;
	cbValueParts = 0;
	fHasPrimaryKey = FALSE;
	for (iColumn = 0; iColumn < m_cColumns; iColumn++, pcolmeta = &m_acolmetas[iColumn], pcoloffsets = &m_acoloffsets[iColumn])
	{
	// Assert size specified is valid:
		switch (pcolmeta->dbType)
		{
			case DBTYPE_BYTES:
			case DBTYPE_WSTR:
				ASSERT(0 != pcolmeta->cbSize);
				if (0 == pcolmeta->cbSize)
					return E_ST_INVALIDMETA;
			break;
			case DBTYPE_DBTIMESTAMP:
				ASSERT(pcolmeta->cbSize == sizeof(DBTIMESTAMP));
				if (pcolmeta->cbSize != sizeof(DBTIMESTAMP))
					return E_ST_INVALIDMETA;
			break;
			case DBTYPE_GUID:
				ASSERT(pcolmeta->cbSize == sizeof(GUID));
				if (pcolmeta->cbSize != sizeof(GUID))
					return E_ST_INVALIDMETA;
			break;
			case DBTYPE_UI4:
				ASSERT(pcolmeta->cbSize == sizeof(ULONG));
				if (pcolmeta->cbSize != sizeof(ULONG))
					return E_ST_INVALIDMETA;
			break;
			default:
				ASSERT(0);
			break;
		}
		ASSERT(0 == (~fST_COLUMN_MASK & pcolmeta->fMeta));
		if (0 != (~fST_COLUMN_MASK & pcolmeta->fMeta))
			return E_ST_INVALIDMETA;

	// Fixed-length by-type columns: the caller does not say so, the cache does:
		if (DBTYPE_UI4 == pcolmeta->dbType || DBTYPE_GUID == pcolmeta->dbType || DBTYPE_DBTIMESTAMP == pcolmeta->dbType)
		{
			ASSERT(!(fST_COLUMN_FIXEDLENGTH & pcolmeta->fMeta));
			if (fST_COLUMN_FIXEDLENGTH & pcolmeta->fMeta)
				return E_ST_INVALIDMETA;
			pcolmeta->fMeta |= fST_COLUMN_FIXEDLENGTH;
		}
	// Variable-size columns:
		if ((DBTYPE_BYTES == pcolmeta->dbType || DBTYPE_WSTR == pcolmeta->dbType) && !(fST_COLUMN_FIXEDLENGTH & pcolmeta->fMeta))
			pcolmeta->fMeta |= fST_COLUMNI_VARIABLESIZE;
	// A primary key column is not nullable:
		if (fST_COLUMN_PRIMARYKEY & pcolmeta->fMeta)
		{
			pcolmeta->fMeta |= fST_COLUMN_NOTNULLABLE;
			fHasPrimaryKey = TRUE;
		}
	// A nullable fixed-length column has the size 0 when NULL:
		if ((fST_COLUMN_FIXEDLENGTH & pcolmeta->fMeta) && !(fST_COLUMN_NOTNULLABLE & pcolmeta->fMeta))
			pcolmeta->fMeta |= fST_COLUMNI_NULLABLEFIXED;
	// The bytes of a variable size are only known by passing their size:
		if (DBTYPE_BYTES == pcolmeta->dbType && !(fST_COLUMN_FIXEDLENGTH & pcolmeta->fMeta))
		{
			pcolmeta->fMeta |= fST_COLUMNI_UNKNOWNSIZE;
			m_cUnknownSizes++;
		}

	// Pre-compute column data offsets (must be done before accumulating data buffer byte count):
		pcoloffsets->obStatus = (WORD) iColumn;
		pcoloffsets->oulSize = (WORD) (fST_COLUMNI_UNKNOWNSIZE & pcolmeta->fMeta ? m_cUnknownSizes - 1 : ~0);
		pcoloffsets->opvValue = cbValueParts / sizeof(LPVOID);

	// Accumulate data buffer byte count of value:
		if (fST_COLUMNI_VARIABLESIZE & pcolmeta->fMeta)     // variable size data: the row holds a pointer to it
			cbValueParts += sizeof(LPVOID);
		else                                                // fixed size data: the row holds it
			cbValueParts += (pcolmeta->cbSize + 3) & ~3;
	}
	ASSERT(fHasPrimaryKey);
	if (!fHasPrimaryKey)
		return E_ST_INVALIDMETA;

// Determine the count of status and value parts in 32-bit units:
	cbStatusParts = (iColumn + 3) & ~3;
	ASSERT(0 == cbStatusParts % sizeof(DWORD));
	if (0 != cbStatusParts % sizeof(DWORD))
		return E_UNEXPECTED;
	m_cStatusParts = cbStatusParts / sizeof(DWORD);
	ASSERT(0 == cbValueParts % sizeof(LPVOID));
	if (0 != cbValueParts % sizeof(LPVOID))
		return E_UNEXPECTED;
	m_cValueParts = cbValueParts / sizeof(LPVOID);

// Adjust column data offsets (buffer contents ordered by statuses, then lengths, then values):
	for (iColumn = 0, pcoloffsets = m_acoloffsets; iColumn < m_cColumns; iColumn++, pcoloffsets = &m_acoloffsets[iColumn])
	{
		pcoloffsets->oulSize += (((WORD) ~0) == pcoloffsets->oulSize ? 0 : (WORD) m_cStatusParts);
		pcoloffsets->opvValue += (WORD) (m_cStatusParts + m_cUnknownSizes);
	}

// Flag the cache as meta initialized:
	m_fCache = fCACHE_METAINITIALIZED;
	return S_OK;
}

// 7701d693
void CSimpleDataTableCache::CleanupCaches()
{
	m_fCache &= ~fCACHE_READY;
	CleanupReadCache();
	CleanupWriteCache();
	CleanupErrorCache();
}

// 7701de04: grow (or shrink) one block to i_cbNewSize bytes. A block of a server-side cache that
// came from the marshalling is not the cache's: it is copied into a new one.
HRESULT CSimpleDataTableCache::ResizeCache(DWORD i_fCache, ULONG i_cbNewSize)
{
	LPVOID* ppv;
	LPVOID  pvOld;
	ULONG   cbOldSize;

	switch (i_fCache)
	{
		case fST_MCACHE_READ:
			cbOldSize = cDataTotalParts() * m_cReadRows * sizeof(LPVOID);
			ppv = &m_pvReadCache;
		break;
		case fST_MCACHE_WRITE:
			cbOldSize = (cDataTotalParts() + 1) * m_cWriteRows * sizeof(LPVOID);
			ppv = &m_pvWriteCache;
		break;
		case fST_MCACHE_ERRS:
			cbOldSize = m_cErrs * sizeof(STErr);
			ppv = &m_pvErrs;
		break;
		case fST_MCACHE_READVARDATA:
			cbOldSize = m_cbReadVarData;
			ppv = &m_pvReadVarData;
		break;
		case fST_MCACHE_WRITEVARDATA:
			cbOldSize = m_cbWriteVarData;
			ppv = &m_pvWriteVarData;
		break;
		default:
			ASSERT(0);
		return E_UNEXPECTED;
	}

	if ((m_fTable & fST_TABLE_CLIENTSIDE) || !(m_fCache & i_fCache))   // not marshalled or on the client: reallocation works
	{
		*ppv = CoTaskMemRealloc(*ppv, i_cbNewSize);
		if (NULL == *ppv) return E_OUTOFMEMORY;
	}
	else                                                                // marshalled and on the server: copy
	{
		ASSERT(cbOldSize <= i_cbNewSize);
		m_fCache &= ~i_fCache;
		pvOld = *ppv;
		*ppv = NULL;
		*ppv = CoTaskMemRealloc(NULL, i_cbNewSize);
		if (NULL == *ppv) return E_OUTOFMEMORY;
		memcpy(*ppv, pvOld, cbOldSize);
	}
	return S_OK;
}

// 7701c213
void CSimpleDataTableCache::CleanupReadCache()
{
// Free the read cache (always on the client or only on the server if not marshalled):
	if ((m_fTable & fST_TABLE_CLIENTSIDE) || !(m_fCache & fST_MCACHE_READ))
	{
		if (NULL != m_pvReadCache) { CoTaskMemFree(m_pvReadCache); m_pvReadCache = NULL; }
		m_fCache &= ~fST_MCACHE_READ;
	}
	if ((m_fTable & fST_TABLE_CLIENTSIDE) || !(m_fCache & fST_MCACHE_READVARDATA))
	{
		if (NULL != m_pvReadVarData) { CoTaskMemFree(m_pvReadVarData); m_pvReadVarData = NULL; }
		m_fCache &= ~fST_MCACHE_READVARDATA;
	}
// Clear the read cache:
	m_cReadRows = 0;
	m_cmaxReadRows = 0;
	m_cbReadVarData = 0;
	m_cbmaxReadVarData = 0;
	m_pvReadCache = NULL;
	m_pvReadVarData = NULL;
}

// 7701c273
void CSimpleDataTableCache::CleanupWriteCache()
{
	if ((m_fTable & fST_TABLE_CLIENTSIDE) || !(m_fCache & fST_MCACHE_WRITE))
	{
		if (NULL != m_pvWriteCache) { CoTaskMemFree(m_pvWriteCache); m_pvWriteCache = NULL; }
		m_fCache &= ~fST_MCACHE_WRITE;
	}
	if ((m_fTable & fST_TABLE_CLIENTSIDE) || !(m_fCache & fST_MCACHE_WRITEVARDATA))
	{
		if (NULL != m_pvWriteVarData) { CoTaskMemFree(m_pvWriteVarData); m_pvWriteVarData = NULL; }
		m_fCache &= ~fST_MCACHE_WRITEVARDATA;
	}
	m_cWriteRows = 0;
	m_cmaxWriteRows = 0;
	m_cbWriteVarData = 0;
	m_cbmaxWriteVarData = 0;
	m_pvWriteCache = NULL;
	m_pvWriteVarData = NULL;
}

// 7701c2d3
void CSimpleDataTableCache::CleanupErrorCache()
{
	if ((m_fTable & fST_TABLE_CLIENTSIDE) || !(m_fCache & fST_MCACHE_ERRS))
	{
		if (NULL != m_pvErrs) { CoTaskMemFree(m_pvErrs); m_pvErrs = NULL; }
		m_fCache &= ~fST_MCACHE_ERRS;
	}
	m_cErrs = 0;
	m_cmaxErrs = 0;
	m_pvErrs = NULL;
}

// 7701df0b: give back what the write cache has beyond its rows and its variable data
HRESULT CSimpleDataTableCache::ShrinkWriteCache()
{
	HRESULT hr = S_OK;

	if (m_cWriteRows < m_cmaxWriteRows)
	{
		hr = ResizeCache(fST_MCACHE_WRITE, m_cWriteRows * cbWriteRow());
		if (FAILED(hr)) { ASSERT(hr == S_OK); return hr; }
		m_cmaxWriteRows = m_cWriteRows;
	}
	if (m_cbWriteVarData < m_cbmaxWriteVarData)
	{
		hr = ResizeCache(fST_MCACHE_WRITEVARDATA, m_cbWriteVarData);
		if (FAILED(hr)) { ASSERT(hr == S_OK); return hr; }
		m_cbmaxWriteVarData = m_cbWriteVarData;
	}
	return hr;
}

// 7701df9f
HRESULT CSimpleDataTableCache::AddRowToWriteCache(ULONG* o_piRow, LPVOID* o_ppvRow)
{
	ULONG   cmaxRowsNow;
	ULONG   cRowTotalParts = (m_fCache & fCACHE_LOADING) ? cDataTotalParts() : cDataTotalParts() + 1;
	HRESULT hr = S_OK;

	if (m_cWriteRows == m_cmaxWriteRows)
	{
		cmaxRowsNow = (m_cmaxWriteRows * 2) + 1;
		// (the binary keeps the new maximum when the growth fails)
		m_cmaxWriteRows = (cmaxROWGROWTH < (cmaxRowsNow - m_cmaxWriteRows) ? m_cmaxWriteRows + cmaxROWGROWTH : cmaxRowsNow);
		hr = ResizeCache(fST_MCACHE_WRITE, m_cmaxWriteRows * cRowTotalParts * sizeof(LPVOID));
		if (FAILED(hr)) { ASSERT(hr == S_OK); return hr; }
	}

// Supply the index of and pointer to the added row, increment the count of rows and clear the row:
	*o_piRow = m_cWriteRows;
	*o_ppvRow = ((LPVOID*) m_pvWriteCache) + (cRowTotalParts * m_cWriteRows);
	m_cWriteRows++;
	memset(*o_ppvRow, 0, cRowTotalParts * sizeof(LPVOID));
	return hr;
}

// 7701e05a: copy i_cb bytes to the write variable data; *o_pib gets their index (offset)
HRESULT CSimpleDataTableCache::AddVarDataToWriteCache(ULONG i_cb, LPVOID i_pv, ULONG* o_pib)
{
	ULONG   cbPadded;
	ULONG   cbmaxVarDataNow;
	HRESULT hr = S_OK;

	cbPadded = (i_cb + 3) & ~3;
	if (m_cbWriteVarData + cbPadded > m_cbmaxWriteVarData)
	{
		cbmaxVarDataNow = (m_cbmaxWriteVarData < cbPadded ? cbPadded * 2 : m_cbmaxWriteVarData * 2);
		// (the binary keeps the new maximum when the growth fails)
		m_cbmaxWriteVarData = (cbmaxVARDATAGROWTH < (cbmaxVarDataNow - m_cbmaxWriteVarData) ? m_cbmaxWriteVarData + cbmaxVARDATAGROWTH : cbmaxVarDataNow);
		hr = ResizeCache(fST_MCACHE_WRITEVARDATA, m_cbmaxWriteVarData);
		if (FAILED(hr)) { ASSERT(hr == S_OK); return hr; }
	}

// Copy the data, supply its index, and increment the count of bytes filled:
	memcpy(((BYTE*) m_pvWriteVarData) + m_cbWriteVarData, i_pv, i_cb);
	*o_pib = m_cbWriteVarData;
	m_cbWriteVarData += cbPadded;
	return hr;
}

// 7701e0fd
HRESULT CSimpleDataTableCache::AddErrorToErrorCache(STErr* i_pSTErr)
{
	ULONG   cmaxErrsNow;
	HRESULT hr = S_OK;

	if (m_cErrs == m_cmaxErrs)
	{
		cmaxErrsNow = (m_cmaxErrs * 2) + 1;
		// (the binary keeps the new maximum when the growth fails)
		m_cmaxErrs = (cmaxROWGROWTH < (cmaxErrsNow - m_cmaxErrs) ? m_cmaxErrs + cmaxROWGROWTH : cmaxErrsNow);
		hr = ResizeCache(fST_MCACHE_ERRS, m_cmaxErrs * sizeof(STErr));
		if (FAILED(hr)) { ASSERT(hr == S_OK); return hr; }
	}

// Copy error into cache and increment error count:
	memcpy(((STErr*) m_pvErrs) + m_cErrs, i_pSTErr, sizeof(STErr));
	m_cErrs++;
	return hr;
}

// 7701d6ae
void CSimpleDataTableCache::BeginReadCacheLoading()
{
	ASSERT(fCACHE_METAINITIALIZED & m_fCache);
	if (!(fCACHE_METAINITIALIZED & m_fCache))
		return;
	ASSERT(!(fCACHE_LOADING & m_fCache));
	if (fCACHE_LOADING & m_fCache)
		return;

// Flag the cache as loading and clean the previous caches:
	m_fCache |= fCACHE_LOADING;
	CleanupCaches();
}

// 7701c308
void CSimpleDataTableCache::ContinueReadCacheLoading()
{
	ASSERT(fCACHE_METAINITIALIZED & m_fCache);
	if (!(fCACHE_METAINITIALIZED & m_fCache))
		return;
	ASSERT(!(fCACHE_LOADING & m_fCache));
	if (fCACHE_LOADING & m_fCache)
		return;

// Flag the cache as loading (and no longer ready):
	m_fCache &= ~fCACHE_READY;
	m_fCache |= (fCACHE_LOADING | fCACHE_CONTINUING);

// Clean only the write cache, which now impersonates the read cache:
	CleanupWriteCache();
	m_cWriteRows = m_cReadRows;
	m_cmaxWriteRows = m_cmaxReadRows;
	m_cbWriteVarData = m_cbReadVarData;
	m_cbmaxWriteVarData = m_cbmaxReadVarData;
	m_pvWriteCache = m_pvReadCache;
	m_pvWriteVarData = m_pvReadVarData;
}

// 7701c380
void CSimpleDataTableCache::EndReadCacheLoading()
{
	ASSERT(fCACHE_METAINITIALIZED & m_fCache);
	if (!(fCACHE_METAINITIALIZED & m_fCache))
		return;
	ASSERT(fCACHE_LOADING & m_fCache);
	if (!(fCACHE_LOADING & m_fCache))
		return;
	ASSERT(!(fCACHE_READY & m_fCache) || (fCACHE_CONTINUING & m_fCache));
	if (!(!(fCACHE_READY & m_fCache) || (fCACHE_CONTINUING & m_fCache)))
		return;

// Cache loading failed: flag the cache as unusable:
	if (fCACHE_INVALID & m_fCache)
	{
		m_fCache &= ~(fCACHE_LOADING | fCACHE_READY);
		ASSERT(0);
		return;
	}

// Transform the "populated" write cache into the "populated" read cache:
	m_cReadRows = m_cWriteRows;
	m_cmaxReadRows = m_cmaxWriteRows;
	m_cbReadVarData = m_cbWriteVarData;
	m_cbmaxReadVarData = m_cbmaxWriteVarData;
	m_pvReadCache = m_pvWriteCache;
	m_pvReadVarData = m_pvWriteVarData;

// Clear the write cache for consumer use:
	m_cWriteRows = 0;
	m_cmaxWriteRows = 0;
	m_cbWriteVarData = 0;
	m_cbmaxWriteVarData = 0;
	m_pvWriteCache = NULL;
	m_pvWriteVarData = NULL;

// Flag the cache as ready to use:
	m_fCache &= ~(fCACHE_LOADING | fCACHE_CONTINUING);
	m_fCache |= fCACHE_READY;
}

// 7701c44c
ULONG* CSimpleDataTableCache::pulDataSizePart(LPVOID i_pv, ULONG i_iColumn)
{
	WORD oulSize = m_acoloffsets[i_iColumn].oulSize;
	return ((WORD) ~0) == oulSize ? NULL : ((ULONG*) i_pv) + oulSize;
}

// 7701c471
LPVOID CSimpleDataTableCache::pvVarDataFromIndex(BYTE i_statusIndex, LPVOID i_pv, ULONG i_iColumn)
{
	BYTE* pbVarData = (BYTE*) ((fCOLUMNSTATUS_READINDEX & i_statusIndex) ? m_pvReadVarData : m_pvWriteVarData);
	return pbVarData + *((ULONG*) ppvDataValuePart(i_pv, i_iColumn));
}

// 7701c4f9: compare two values of a type (i_eMatch: eMATCH_EQUAL or eMATCH_COMPARE); NULL values are
// equal to each other only
BOOL CSimpleDataTableCache::InternalMatchValues(DWORD i_eMatch, DWORD i_dbType, ULONG i_cb1, ULONG i_cb2, LPVOID i_pv1, LPVOID i_pv2)
{
	switch (i_eMatch)
	{
		case eMATCH_EQUAL:
			if (NULL == i_pv1) return NULL == i_pv2;
			if (NULL == i_pv2) return FALSE;
			switch (i_dbType)
			{
				case DBTYPE_UI4:
					return *(ULONG*) i_pv1 == *(ULONG*) i_pv2;
				case DBTYPE_GUID:
				case DBTYPE_DBTIMESTAMP:
					return 0 == memcmp(i_pv1, i_pv2, 16);
				case DBTYPE_WSTR:
					return 0 == wcscmp((LPWSTR) i_pv1, (LPWSTR) i_pv2);
				case DBTYPE_BYTES:
					if (i_cb1 != i_cb2) return FALSE;
					return 0 == memcmp(i_pv1, i_pv2, i_cb1);
				default:
					ASSERT(0);
				return FALSE;
			}
		case eMATCH_COMPARE:
			if (NULL == i_pv1) return NULL != i_pv2;
			if (NULL == i_pv2) return TRUE;
			switch (i_dbType)
			{
				case DBTYPE_UI4:
					return *(ULONG*) i_pv1 != *(ULONG*) i_pv2;
				case DBTYPE_GUID:
				case DBTYPE_DBTIMESTAMP:
					return memcmp(i_pv1, i_pv2, 16);
				case DBTYPE_WSTR:
					return wcscmp((LPWSTR) i_pv1, (LPWSTR) i_pv2);
				case DBTYPE_BYTES:
					if (i_cb1 != i_cb2) return TRUE;
					return 0 != memcmp(i_pv1, i_pv2, i_cb1);
				default:
					ASSERT(0);
				return FALSE;
			}
		default:
			ASSERT(0);
		return FALSE;
	}
}

// =================================================================================================
// CSimpleDataTableCursor
// =================================================================================================

// 7701c497
CSimpleDataTableCursor::CSimpleDataTableCursor()
{
	m_pCSDTCache = NULL;
}

// 7701e7f8
CSimpleDataTableCursor::~CSimpleDataTableCursor()
{
	InitCursor();
	if (NULL != m_pCSDTCache && 0 == InterlockedDecrement(&m_pCSDTCache->m_cRef) && NULL != m_pCSDTCache)
	{
		delete m_pCSDTCache;
		m_pCSDTCache = NULL;
	}
}

// (inline in the binary: both rows before the first)
void CSimpleDataTableCursor::InitCursor()
{
	m_pvReadRow = NULL;
	m_pvWriteRow = NULL;
	m_iReadRow = ~0;
	m_iWriteRow = ~0;
	m_fCursor = fCURSOR_READ_BEFOREFIRST | fCURSOR_WRITE_BEFOREFIRST;
}

// 7701c49d: the write row takes over the read row (for a continued loading, where the write cache
// impersonates the read cache)
void CSimpleDataTableCursor::ContinueCursor()
{
	m_iWriteRow = m_iReadRow;
	m_pvWriteRow = m_pvReadRow;
	if (~0 == m_iReadRow)
		m_fCursor |= fCURSOR_WRITE_BEFOREFIRST;
	else
		m_fCursor &= ~fCURSOR_WRITE_BEFOREFIRST;
	m_iReadRow = ~0;
	m_pvReadRow = NULL;
	m_fCursor |= fCURSOR_READ_BEFOREFIRST;
}

// 7701c4c5
void CSimpleDataTableCursor::SetWriteRowActionPart(DWORD i_eAction)
{
	DWORD* pdwAction = (DWORD*) (((LPVOID*) m_pvWriteRow) + m_pCSDTCache->cDataTotalParts());
	ASSERT(0 != pdwAction);
	*pdwAction = i_eAction;
}

// 7701c60e
HRESULT CSimpleDataTableCursor::RestartEitherRow(DWORD i_eReadOrWrite)
{
	switch (i_eReadOrWrite)
	{
		case eCURSOR_READ:
			m_fCursor |= fCURSOR_READ_BEFOREFIRST;
			m_iReadRow = ~0;
			m_pvReadRow = NULL;
		break;
		case eCURSOR_WRITE:
			m_fCursor |= fCURSOR_WRITE_BEFOREFIRST;
			m_iWriteRow = ~0;
			m_pvWriteRow = NULL;
		break;
	}
	return S_OK;
}

// 7701c638: move the read or the write row to the row i_iRow (~0: the next row)
HRESULT CSimpleDataTableCursor::MoveToEitherRowByIndex(DWORD i_eReadOrWrite, ULONG i_iRow)
{
	LPVOID*  ppvRow;
	ULONG*   piRow;
	ULONG    cRows;
	ULONG    cRowParts;
	LPVOID   pvCache;
	BYTE     fBeforeFirst, fAtLast;
	HRESULT  hr;

	switch (i_eReadOrWrite)
	{
		case eCURSOR_READ:
			ppvRow = &m_pvReadRow;
			piRow = &m_iReadRow;
			cRows = m_pCSDTCache->m_cReadRows;
			cRowParts = m_pCSDTCache->cDataTotalParts();
			pvCache = m_pCSDTCache->m_pvReadCache;
			fAtLast = fCURSOR_READ_ATLAST;
			fBeforeFirst = fCURSOR_READ_BEFOREFIRST;
		break;
		case eCURSOR_WRITE:
			ppvRow = &m_pvWriteRow;
			piRow = &m_iWriteRow;
			cRows = m_pCSDTCache->m_cWriteRows;
			cRowParts = (m_pCSDTCache->m_fCache & fCACHE_LOADING) ? m_pCSDTCache->cDataTotalParts() : m_pCSDTCache->cDataTotalParts() + 1;
			pvCache = m_pCSDTCache->m_pvWriteCache;
			fAtLast = fCURSOR_WRITE_ATLAST;
			fBeforeFirst = fCURSOR_WRITE_BEFOREFIRST;
		break;
		default:
			// (the binary goes on with what it has in its registers; no caller passes anything else)
		return E_UNEXPECTED;
	}

	if (~0 == i_iRow)
		i_iRow = *piRow + 1;
	if (0 == cRows)
	{
		RestartEitherRow(i_eReadOrWrite);
		return E_ST_NOMORE;
	}
	if (i_iRow < cRows)
	{
		hr = S_OK;
	}
	else
	{
		i_iRow = cRows - 1;
		m_fCursor |= fAtLast;
		hr = E_ST_NOMORE;
	}
	*piRow = i_iRow;
	*ppvRow = ((LPVOID*) pvCache) + i_iRow * cRowParts;
	m_fCursor &= ~fBeforeFirst;
	return hr;
}

// 7701c704
HRESULT CSimpleDataTableCursor::GetEitherColumn(DWORD i_eReadOrWrite, ULONG i_iColumn, ULONG* o_pfStatus, ULONG* o_pdbType, ULONG* o_pcb, LPVOID* o_ppv)
{
	DWORD   fMeta;
	LPVOID  pvRow;
	LPVOID  pvValue;
	LPVOID  pv;
	BYTE    bStatus;
	BYTE    statusIndex;
	BYTE    fNonNull;

	ASSERT(0 != o_ppv);
	if (0 == o_ppv)
		return E_INVALIDARG;
	if (i_iColumn >= m_pCSDTCache->m_cColumns)
		return E_ST_NOMORE;

	switch (i_eReadOrWrite)
	{
		case eCURSOR_READ:
			ASSERT(!(m_fCursor & fCURSOR_READ_BEFOREFIRST));
			if (m_fCursor & fCURSOR_READ_BEFOREFIRST)
				return E_ST_INVALIDCACHESTATE;
			ASSERT(0 == o_pfStatus);
			if (0 != o_pfStatus)
				return E_ST_INVALIDCACHESTATE;
		break;
		case eCURSOR_WRITE:
			ASSERT(!(m_fCursor & fCURSOR_WRITE_BEFOREFIRST));
			if (m_fCursor & fCURSOR_WRITE_BEFOREFIRST)
				return E_ST_INVALIDCACHESTATE;
		break;
	}

	fMeta = m_pCSDTCache->m_acolmetas[i_iColumn].fMeta;
	if (eCURSOR_WRITE == i_eReadOrWrite)
	{
		pvRow = m_pvWriteRow;
		statusIndex = fCOLUMNSTATUS_WRITEINDEX;
	}
	else
	{
		pvRow = m_pvReadRow;
		statusIndex = fCOLUMNSTATUS_READINDEX;
	}
	bStatus = *m_pCSDTCache->pbDataStatusPart(pvRow, i_iColumn);
	pvValue = m_pCSDTCache->ppvDataValuePart(pvRow, i_iColumn);
	fNonNull = bStatus & fST_COLUMNSTATUS_NONNULL;

	if (fMeta & fST_COLUMNI_VARIABLESIZE)
	{
		if (fNonNull)
		{
			if (!(bStatus & (fCOLUMNSTATUS_READINDEX | fCOLUMNSTATUS_WRITEINDEX)))
				pv = *(LPVOID*) pvValue;
			else if (eCURSOR_WRITE == i_eReadOrWrite && (bStatus & fCOLUMNSTATUS_READINDEX) && !(m_pCSDTCache->m_fCache & fCACHE_LOADING))
				pv = m_pCSDTCache->pvVarDataFromIndex(fCOLUMNSTATUS_READINDEX, pvRow, i_iColumn);
			else
				pv = m_pCSDTCache->pvVarDataFromIndex(statusIndex, pvRow, i_iColumn);
		}
		else
		{
			pv = NULL;
		}
		*o_ppv = pv;
	}
	else
	{
		pv = fNonNull ? pvValue : NULL;
		*o_ppv = pv;
	}

	if (o_pfStatus)
		*o_pfStatus = bStatus & (fST_COLUMNSTATUS_NONNULL | fST_COLUMNSTATUS_CHANGED | fST_COLUMNSTATUS_DONTWRITE);
	if (o_pdbType)
		*o_pdbType = m_pCSDTCache->m_acolmetas[i_iColumn].dbType;
	if (o_pcb)
	{
		if (fMeta & fST_COLUMNI_VARIABLESIZE)
		{
			if (fMeta & fST_COLUMNI_UNKNOWNSIZE)
			{
				ULONG* pulSize = m_pCSDTCache->pulDataSizePart(pvRow, i_iColumn);
				ASSERT(m_pCSDTCache->pulDataSizePart(pvRow, i_iColumn) != 0);
				*o_pcb = pulSize ? *pulSize : 0;
			}
			else
			{
				ASSERT(DBTYPE_WSTR == m_pCSDTCache->m_acolmetas[i_iColumn].dbType);
				*o_pcb = fNonNull ? (ULONG) (wcslen((LPWSTR) pv) + 1) * sizeof(WCHAR) : 0;
			}
		}
		else if ((fMeta & fST_COLUMNI_NULLABLEFIXED) && !fNonNull)
		{
			*o_pcb = 0;
		}
		else
		{
			*o_pcb = m_pCSDTCache->m_acolmetas[i_iColumn].cbSize;
		}
	}
	return S_OK;
}

// 7701d6fe
HRESULT CSimpleDataTableCursor::InternalSimpleInitialize()
{
	ASSERT(NULL == m_pCSDTCache);
	m_pCSDTCache = new CSimpleDataTableCache;
	if (NULL == m_pCSDTCache)
		return E_OUTOFMEMORY;
	m_pCSDTCache->m_cRef = 1;
	InitCursor();
	return S_OK;
}

// -------------------------------------------------------------------------------------------------
// ISimpleTableRead
// -------------------------------------------------------------------------------------------------

// 7701c980
HRESULT CSimpleDataTableCursor::InternalRestartRow()
{
	ASSERT(fCACHE_READY & m_pCSDTCache->m_fCache);
	if (!(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	m_fCursor |= fCURSOR_READ_BEFOREFIRST;
	m_pvReadRow = NULL;
	m_iReadRow = ~0;
	return S_OK;
}

// 7701c9be
HRESULT CSimpleDataTableCursor::InternalMoveToNextRow()
{
	ASSERT(fCACHE_READY & m_pCSDTCache->m_fCache);
	if (!(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	return MoveToEitherRowByIndex(eCURSOR_READ, ~0);
}

// 7701c9f9
HRESULT CSimpleDataTableCursor::InternalMoveToRowByIndex(ULONG i_iRow)
{
	ASSERT(fCACHE_READY & m_pCSDTCache->m_fCache);
	if (!(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	return MoveToEitherRowByIndex(eCURSOR_READ, i_iRow);
}

// 7701d972: move to the next row whose primary key columns have the values i_apv (and, for the
// DBTYPE_BYTES ones, the sizes i_acb): from the first row, a linear search
HRESULT CSimpleDataTableCursor::InternalMoveToRowByIdentity(ULONG* i_acb, LPVOID* i_apv)
{
	ULONG       iColumn;
	ULONG       iPK;        // the index of the value of the next primary key column (in i_apv, i_acb)
	ULONG       dbType;
	ULONG       cb;
	LPVOID      pv;
	BOOL        fMatch;
	HRESULT     hr;

	ASSERT(fCACHE_READY & m_pCSDTCache->m_fCache);
	if (!(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	ASSERT(i_apv);
	if (NULL == i_apv)
		return E_INVALIDARG;

	hr = InternalRestartRow();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }

	for (hr = InternalMoveToNextRow(); E_ST_NOMORE != hr; hr = InternalMoveToNextRow())
	{
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }

		fMatch = TRUE;
		for (iColumn = 0, iPK = 0; iColumn < m_pCSDTCache->m_cColumns && fMatch; )
		{
			if (fST_COLUMN_PRIMARYKEY & m_pCSDTCache->m_acolmetas[iColumn].fMeta)
			{
				hr = InternalGetColumn(iColumn, NULL, &cb, &pv);
				if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }

				dbType = m_pCSDTCache->m_acolmetas[iColumn].dbType;
				if (DBTYPE_BYTES == dbType)
				{
					ASSERT(i_acb);
					if (NULL == i_acb)
						return E_INVALIDARG;
					fMatch = m_pCSDTCache->InternalMatchValues(eMATCH_EQUAL, dbType, cb, i_acb[iPK], pv, i_apv[iPK]);
				}
				else
				{
					fMatch = m_pCSDTCache->InternalMatchValues(eMATCH_EQUAL, dbType, 0, 0, pv, i_apv[iPK]);
				}
				iPK++;
			}
			if (fMatch)
				iColumn++;
		}
		if (iColumn == m_pCSDTCache->m_cColumns)
			return hr;
	}
	return hr;
}

// 7701ca38
HRESULT CSimpleDataTableCursor::InternalGetColumn(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, LPVOID* o_ppv)
{
	ASSERT(fCACHE_READY & m_pCSDTCache->m_fCache);
	if (!(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	return GetEitherColumn(eCURSOR_READ, i_iColumn, NULL, o_pdbType, o_pcbSize, o_ppv);
}

// 7701ca85: the part of GetTableMeta the cache knows
HRESULT CSimpleDataTableCursor::InternalGetTableMeta(ULONG* o_pcRows, ULONG* o_pcColumns)
{
	ASSERT(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache);
	if (fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache)
	{
		ASSERT(!(fCACHE_LOADING & m_pCSDTCache->m_fCache));
		if (!(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		{
			if (o_pcRows)
				*o_pcRows = m_pCSDTCache->m_cReadRows;
			if (o_pcColumns)
				*o_pcColumns = m_pCSDTCache->m_cColumns;
			return S_OK;
		}
	}
	return E_ST_INVALIDCACHESTATE;
}

// 7701caf5
HRESULT CSimpleDataTableCursor::InternalGetColumnMeta(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, ULONG* o_pfMeta)
{
	ASSERT(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache);
	if (!(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	if (i_iColumn >= m_pCSDTCache->m_cColumns)
		return E_ST_NOMORE;

	if (o_pdbType)
		*o_pdbType = m_pCSDTCache->m_acolmetas[i_iColumn].dbType;
	if (o_pcbSize)
		*o_pcbSize = m_pCSDTCache->m_acolmetas[i_iColumn].cbSize;
	if (o_pfMeta)
	{
	// (the caller's flags: the fixed length the cache gave the types of a fixed size is not shown)
		*o_pfMeta = m_pCSDTCache->m_acolmetas[i_iColumn].fMeta & fST_COLUMN_MASK;
		switch (m_pCSDTCache->m_acolmetas[i_iColumn].dbType)
		{
			case DBTYPE_UI4:
			case DBTYPE_GUID:
			case DBTYPE_DBTIMESTAMP:
				*o_pfMeta &= ~fST_COLUMN_FIXEDLENGTH;
			break;
		}
	}
	return S_OK;
}

// 7701e27e: make o_pCursor (a new table's cursor) a second cursor on this cache
HRESULT CSimpleDataTableCursor::InternalCloneCursor(CSimpleDataTableCursor* o_pCursor)
{
	if (m_pCSDTCache->m_fTable & fST_TABLE_SINGLECURSOR)
		return E_NOTIMPL;
	ASSERT(fCACHE_READY & m_pCSDTCache->m_fCache);
	if (!(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;

	if (NULL != o_pCursor->m_pCSDTCache && 0 == InterlockedDecrement(&o_pCursor->m_pCSDTCache->m_cRef) && NULL != o_pCursor->m_pCSDTCache)
	{
		delete o_pCursor->m_pCSDTCache;
		o_pCursor->m_pCSDTCache = NULL;
	}
	o_pCursor->m_pCSDTCache = m_pCSDTCache;
	InterlockedIncrement(&m_pCSDTCache->m_cRef);
	o_pCursor->m_fCursor = m_fCursor;
	o_pCursor->m_pvReadRow = m_pvReadRow;
	o_pCursor->m_iReadRow = m_iReadRow;
	o_pCursor->m_pvWriteRow = m_pvWriteRow;
	o_pCursor->m_iWriteRow = m_iWriteRow;
	return S_OK;
}

// -------------------------------------------------------------------------------------------------
// ISimpleTableWrite
// -------------------------------------------------------------------------------------------------

// 7701cb9e: what the cache checks before a table writes its write cache to its store
HRESULT CSimpleDataTableCursor::InternalPreUpdateStore()
{
	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && (fCACHE_READY & m_pCSDTCache->m_fCache));
	if (!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && (fCACHE_READY & m_pCSDTCache->m_fCache))
	{
		ASSERT(!(fCURSOR_ADDING & m_fCursor));
		return (fCURSOR_ADDING & m_fCursor) ? E_ST_INVALIDCACHESTATE : S_OK;
	}
	return E_NOTIMPL;
}

// 7701cbff: after the store is written (or the writes are discarded): the write cache and the
// errors are cleaned
HRESULT CSimpleDataTableCursor::InternalPostUpdateStore()
{
	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && (fCACHE_READY & m_pCSDTCache->m_fCache));
	if (!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && (fCACHE_READY & m_pCSDTCache->m_fCache))
	{
		ASSERT(!(fCURSOR_ADDING & m_fCursor));
		if (fCURSOR_ADDING & m_fCursor)
			return E_ST_INVALIDCACHESTATE;
		m_pCSDTCache->CleanupWriteCache();
		m_pCSDTCache->CleanupErrorCache();
		return S_OK;
	}
	return E_NOTIMPL;
}

// 7701cc6f
HRESULT CSimpleDataTableCursor::InternalRestartWriteRow()
{
	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || (fCACHE_LOADING & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && !(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;
	m_pvWriteRow = NULL;
	m_iWriteRow = ~0;
	m_fCursor |= fCURSOR_WRITE_BEFOREFIRST;
	return S_OK;
}

// 7701ccdf
HRESULT CSimpleDataTableCursor::InternalMoveToNextWriteRow(ULONG* o_peAction)
{
	HRESULT hr;

	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || (fCACHE_LOADING & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && !(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;

	if (o_peAction)
		*o_peAction = eST_ROW_IGNORE;
	hr = MoveToEitherRowByIndex(eCURSOR_WRITE, ~0);
	if (SUCCEEDED(hr) && o_peAction)
	{
	// (the action of a row: not while loading, when the rows have none)
		ASSERT(!(fCACHE_LOADING & m_pCSDTCache->m_fCache));
		if (fCACHE_LOADING & m_pCSDTCache->m_fCache)
			return E_ST_INVALIDCACHESTATE;
		*o_peAction = *(DWORD*) (((LPVOID*) m_pvWriteRow) + m_pCSDTCache->cDataTotalParts());
	}
	return hr;
}

// 7701e194: add a row to the write cache and make it the write row, in the adding state
HRESULT CSimpleDataTableCursor::AddWriteRow(DWORD i_eAction)
{
	HRESULT hr;

	m_fCursor &= ~fCURSOR_WRITE_BEFOREFIRST;
	m_fCursor |= fCURSOR_ADDING;
	hr = m_pCSDTCache->AddRowToWriteCache(&m_iWriteRow, &m_pvWriteRow);
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }
	if (fCACHE_READY & m_pCSDTCache->m_fCache)
		SetWriteRowActionPart(i_eAction);
	return hr;
}

// 7701d75d: the read row's values to the write row (for an update or a deletion), not changed
HRESULT CSimpleDataTableCursor::CopyWriteRowFromReadRow()
{
	ULONG   iColumn;
	ULONG   cb;
	LPVOID  pv;
	HRESULT hr;

	for (iColumn = 0; iColumn < m_pCSDTCache->m_cColumns; iColumn++)
	{
		hr = InternalGetColumn(iColumn, NULL, &cb, &pv);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }
		if (!(fST_COLUMNI_UNKNOWNSIZE & m_pCSDTCache->m_acolmetas[iColumn].fMeta))
			cb = 0;
		InternalSetWriteColumn(iColumn, cb, pv);
		*m_pCSDTCache->pbDataStatusPart(m_pvWriteRow, iColumn) &= ~fST_COLUMNSTATUS_CHANGED;
	}
	return S_OK;
}

// 7701e336
HRESULT CSimpleDataTableCursor::InternalAddRowForInsert()
{
	ULONG   iColumn;
	ULONG   dbType = 0;
	ULONG   fMeta = 0;
	HRESULT hr;

	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || (fCACHE_LOADING & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && !(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;

	hr = AddWriteRow(eST_ROW_INSERT);
	if (FAILED(hr))
		return hr;

// A not nullable DBTYPE_UI4 has a value (0) from the start:
	for (iColumn = 0; iColumn < m_pCSDTCache->m_cColumns; iColumn++)
	{
		hr = InternalGetColumnMeta(iColumn, &dbType, NULL, &fMeta);
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }
		if (DBTYPE_UI4 == dbType && (fST_COLUMN_NOTNULLABLE & fMeta))
			*m_pCSDTCache->pbDataStatusPart(m_pvWriteRow, iColumn) |= fST_COLUMNSTATUS_NONNULL;
	}
	return S_OK;
}

// 7701e416
HRESULT CSimpleDataTableCursor::InternalAddRowForUpdate()
{
	HRESULT hr = S_OK;

	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || (fCACHE_LOADING & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && !(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;

	if (fCACHE_LOADING & m_pCSDTCache->m_fCache)
	{
	// (while loading: the current write row is set again)
		m_fCursor &= ~fCURSOR_WRITE_BEFOREFIRST;
		m_fCursor |= fCURSOR_ADDING;
	}
	else
	{
		hr = AddWriteRow(eST_ROW_UPDATE);
		if (FAILED(hr))
			return hr;
		hr = CopyWriteRowFromReadRow();
	}
	return hr;
}

// 7701e835
HRESULT CSimpleDataTableCursor::InternalAddRowForDelete()
{
	HRESULT hr;

	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && (fCACHE_READY & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || !(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;

	hr = AddWriteRow(eST_ROW_DELETE);
	if (FAILED(hr))
		return hr;
	hr = CopyWriteRowFromReadRow();
	if (FAILED(hr))
		return hr;
	return InternalSetRow();
}

// 7701e4a4: end the adding of the write row: every not nullable column must have a value; the
// variable data the row points to is copied to the cache's variable data
HRESULT CSimpleDataTableCursor::InternalSetRow()
{
	ULONG   iColumn;
	BYTE    bStatus;
	BYTE*   pbStatus;
	DWORD   fMeta;
	LPVOID  pv;
	ULONG*  pulSize;
	ULONG   cb;
	HRESULT hr;

	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || (fCACHE_LOADING & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && !(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(fCURSOR_ADDING & m_fCursor);
	if (!(fCURSOR_ADDING & m_fCursor))
		return E_ST_INVALIDCACHESTATE;

// Not nullable columns:
	for (iColumn = 0; iColumn < m_pCSDTCache->m_cColumns; iColumn++)
	{
		if (fST_COLUMN_NOTNULLABLE & m_pCSDTCache->m_acolmetas[iColumn].fMeta)
		{
			bStatus = *m_pCSDTCache->pbDataStatusPart(m_pvWriteRow, iColumn) & fST_COLUMNSTATUS_NONNULL;
			ASSERT(0x000000001 & bStatus);
			if (!bStatus)
				return E_ST_NOTNULLABLE;
		}
	}

// Variable data:
	for (iColumn = 0; iColumn < m_pCSDTCache->m_cColumns; iColumn++)
	{
		fMeta = m_pCSDTCache->m_acolmetas[iColumn].fMeta;
		if (!(fST_COLUMNI_VARIABLESIZE & fMeta))
			continue;
		pbStatus = m_pCSDTCache->pbDataStatusPart(m_pvWriteRow, iColumn);
		if (!(*pbStatus & fST_COLUMNSTATUS_NONNULL))
			continue;
		if (!(*pbStatus & (fCOLUMNSTATUS_READINDEX | fCOLUMNSTATUS_WRITEINDEX)))
		{
			pv = *m_pCSDTCache->ppvDataValuePart(m_pvWriteRow, iColumn);
		}
		else if ((*pbStatus & fCOLUMNSTATUS_READINDEX) && !(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		{
			pv = m_pCSDTCache->pvVarDataFromIndex(fCOLUMNSTATUS_READINDEX, m_pvWriteRow, iColumn);
		}
		else
		{
			continue;   // already in the write variable data
		}

		if (fST_COLUMNI_UNKNOWNSIZE & fMeta)
		{
			pulSize = m_pCSDTCache->pulDataSizePart(m_pvWriteRow, iColumn);
			ASSERT(m_pCSDTCache->pulDataSizePart(m_pvWriteRow, iColumn) != 0);
			cb = pulSize ? *pulSize : 0;
		}
		else
		{
			cb = (ULONG) (wcslen((LPWSTR) pv) + 1) * sizeof(WCHAR);
		}

		hr = m_pCSDTCache->AddVarDataToWriteCache(cb, pv, (ULONG*) m_pCSDTCache->ppvDataValuePart(m_pvWriteRow, iColumn));
		if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }

	// The value is now an index into the write variable data (the read one while loading, where it
	// becomes the read cache):
		pbStatus = m_pCSDTCache->pbDataStatusPart(m_pvWriteRow, iColumn);
		*pbStatus &= ~fCOLUMNSTATUS_READINDEX;
		*pbStatus |= (fCACHE_LOADING & m_pCSDTCache->m_fCache) ? fCOLUMNSTATUS_READINDEX : fCOLUMNSTATUS_WRITEINDEX;
	}

	m_fCursor &= ~fCURSOR_ADDING;
	return S_OK;
}

// 7701cda2
HRESULT CSimpleDataTableCursor::InternalGetWriteColumn(ULONG i_iColumn, ULONG* o_pfStatus, ULONG* o_pdbType, ULONG* o_pcb, LPVOID* o_ppv)
{
	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || (fCACHE_LOADING & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && !(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	return GetEitherColumn(eCURSOR_WRITE, i_iColumn, o_pfStatus, o_pdbType, o_pcb, o_ppv);
}

// 7701cdfa: set a value of the write row (which must be in the adding state). A variable-size value
// is not copied: the row points to the caller's data until SetRow.
HRESULT CSimpleDataTableCursor::InternalSetWriteColumn(ULONG i_iColumn, ULONG i_cb, LPVOID i_pv)
{
	SimpleColumnMeta*   pcolmeta;
	DWORD               fColumn;
	DWORD               fUnknownSize;
	ULONG               cbData;
	LPVOID*             ppvValue;
	ULONG*              pulSize;
	BYTE*               pbStatus;

	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || (fCACHE_LOADING & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && !(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(fCURSOR_ADDING & m_fCursor);
	if (!(fCURSOR_ADDING & m_fCursor))
		return E_ST_INVALIDCACHESTATE;
	if (i_iColumn >= m_pCSDTCache->m_cColumns)
		return E_ST_NOMORE;

	pcolmeta = &m_pCSDTCache->m_acolmetas[i_iColumn];
	fColumn = pcolmeta->fMeta;
	if (0 != i_cb)
	{
	// A size is given only for a value whose size the cache cannot know, or the fixed size of bytes:
		ASSERT(0 != i_pv && ((fST_COLUMNI_UNKNOWNSIZE & fColumn) || (DBTYPE_BYTES == pcolmeta->dbType && i_cb == pcolmeta->cbSize)));
		fUnknownSize = fColumn & fST_COLUMNI_UNKNOWNSIZE;
		// (the binary answers E_ST_NOTNULLABLE to a size it does not take)
		if (NULL == i_pv || (!fUnknownSize && !(DBTYPE_BYTES == pcolmeta->dbType && i_cb == pcolmeta->cbSize)))
			return E_ST_NOTNULLABLE;
	}
	else
	{
		fUnknownSize = fColumn & fST_COLUMNI_UNKNOWNSIZE;
		ASSERT(!(fST_COLUMNI_UNKNOWNSIZE & fColumn) || 0 == i_pv);
		if (fUnknownSize && NULL != i_pv)
			return E_ST_NOTNULLABLE;
	}

	if (DBTYPE_WSTR == pcolmeta->dbType && NULL != i_pv)
	{
		cbData = (ULONG) (wcslen((LPWSTR) i_pv) + 1) * sizeof(WCHAR);
		if (~0 != pcolmeta->cbSize && cbData > pcolmeta->cbSize)
			return E_ST_LENGTHTOOBIG;
	}
	else
	{
		cbData = pcolmeta->cbSize;
	}

	ppvValue = m_pCSDTCache->ppvDataValuePart(m_pvWriteRow, i_iColumn);
	pulSize = m_pCSDTCache->pulDataSizePart(m_pvWriteRow, i_iColumn);
	pbStatus = m_pCSDTCache->pbDataStatusPart(m_pvWriteRow, i_iColumn);
	if (fST_COLUMNI_VARIABLESIZE & fColumn)
	{
		*ppvValue = i_pv;
		*pbStatus &= ~(fCOLUMNSTATUS_READINDEX | fCOLUMNSTATUS_WRITEINDEX);
	}
	else if (NULL != i_pv)
	{
		memcpy(ppvValue, i_pv, cbData);
	}
	if (fUnknownSize)
	{
		ASSERT(m_pCSDTCache->pulDataSizePart(m_pvWriteRow, i_iColumn) != 0);
		if (pulSize)
			*pulSize = i_cb;
	}
	if (NULL == i_pv)
		*pbStatus &= ~fST_COLUMNSTATUS_NONNULL;
	else
		*pbStatus |= fST_COLUMNSTATUS_NONNULL;
	*pbStatus |= fST_COLUMNSTATUS_CHANGED;
	return S_OK;
}

// -------------------------------------------------------------------------------------------------
// ISimpleTableControl
// -------------------------------------------------------------------------------------------------

// 7701d7eb
HRESULT CSimpleDataTableCursor::InternalShapeCache(DWORD i_fTable, ULONG i_cColumns, SimpleColumnMeta* i_acolmetas)
{
	ASSERT(!(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache));
	if (fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache)
		return E_ST_INVALIDCACHESTATE;
	ASSERT(0 < i_cColumns);
	ASSERT(0 != i_acolmetas);
	if (!(0 < i_cColumns) || 0 == i_acolmetas)
		return E_INVALIDARG;
	return m_pCSDTCache->SetupMeta(i_fTable, i_cColumns, i_acolmetas);
}

// 7701d85a
HRESULT CSimpleDataTableCursor::InternalPrePopulateCache(DWORD i_fControl)
{
	ASSERT(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache);
	if (!(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	// (0x10000: a table filled only by the unmarshalling of its contents)
	ASSERT(!(0x00010000L & m_pCSDTCache->m_fTable));
	if (0x00010000L & m_pCSDTCache->m_fTable)
		return E_UNEXPECTED;
	ASSERT(0 == (~0x0000003F & i_fControl));
	if (0 != (~0x0000003F & i_fControl))
		return E_INVALIDARG;
	if (!(fST_CONTROL_RETAINREAD & i_fControl))
	{
		ASSERT(!(fST_CONTROL_RETAINERRS & i_fControl));
		if (fST_CONTROL_RETAINERRS & i_fControl)
			return E_INVALIDARG;
	}
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;

	if (fST_CONTROL_RETAINREAD & i_fControl)
	{
		ContinueCursor();
		m_pCSDTCache->ContinueReadCacheLoading();
		if (!(fST_CONTROL_RETAINERRS & i_fControl))
			m_pCSDTCache->CleanupErrorCache();
	}
	else
	{
		InitCursor();
		m_pCSDTCache->BeginReadCacheLoading();
	}
	return S_OK;
}

// 7701e1eb
HRESULT CSimpleDataTableCursor::InternalPostPopulateCache()
{
	HRESULT hr;

	ASSERT(fCACHE_LOADING & m_pCSDTCache->m_fCache);
	if (!(fCACHE_LOADING & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;

	InitCursor();
	hr = m_pCSDTCache->ShrinkWriteCache();
	if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); return hr; }
	m_pCSDTCache->EndReadCacheLoading();
	return S_OK;
}

// 7701d01a
HRESULT CSimpleDataTableCursor::InternalSetWriteRowAction(DWORD i_eAction)
{
	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && (fCACHE_READY & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || !(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;
	ASSERT(eST_ROW_IGNORE == i_eAction || eST_ROW_INSERT == i_eAction || eST_ROW_UPDATE == i_eAction || eST_ROW_DELETE == i_eAction);
	if (!(eST_ROW_IGNORE == i_eAction || eST_ROW_INSERT == i_eAction || eST_ROW_UPDATE == i_eAction || eST_ROW_DELETE == i_eAction))
		return E_INVALIDARG;
	SetWriteRowActionPart(i_eAction);
	return S_OK;
}

// 7701d0c0: fStatus 0 clears CHANGED, CHANGED sets it, DONTWRITE sets DONTWRITE
HRESULT CSimpleDataTableCursor::InternalChangeWriteColumnStatus(ULONG i_iColumn, DWORD i_fStatus)
{
	BYTE* pbStatus;

	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && (fCACHE_READY & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || !(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	if (i_iColumn >= m_pCSDTCache->m_cColumns)
		return E_ST_NOMORE;

	pbStatus = m_pCSDTCache->pbDataStatusPart(m_pvWriteRow, i_iColumn);
	switch ((BYTE) i_fStatus)
	{
		case 0:
			*pbStatus &= ~fST_COLUMNSTATUS_CHANGED;
		break;
		case fST_COLUMNSTATUS_CHANGED:
			*pbStatus |= fST_COLUMNSTATUS_CHANGED;
		break;
		case fST_COLUMNSTATUS_DONTWRITE:
			*pbStatus |= fST_COLUMNSTATUS_DONTWRITE;
		break;
		default:
			ASSERT(0);
		return E_INVALIDARG;
	}
	return S_OK;
}

// 7701d151
HRESULT CSimpleDataTableCursor::InternalResumeAddingWriteRow()
{
	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_READONLY) && (fCACHE_READY & m_pCSDTCache->m_fCache));
	if ((m_pCSDTCache->m_fTable & fST_TABLE_READONLY) || !(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_NOTIMPL;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;
	ASSERT(!(m_fCursor & fCURSOR_WRITE_BEFOREFIRST));
	if (m_fCursor & fCURSOR_WRITE_BEFOREFIRST)
		return E_ST_INVALIDCACHESTATE;
	m_fCursor &= ~fCURSOR_WRITE_BEFOREFIRST;
	m_fCursor |= fCURSOR_ADDING;
	return S_OK;
}

// 7701d1d6
HRESULT CSimpleDataTableCursor::InternalGetDetailedErrorCount(ULONG* o_pcErrs)
{
	ASSERT(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache);
	if (!(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;
	ASSERT(0 != o_pcErrs);
	if (0 == o_pcErrs)
		return E_INVALIDARG;
	*o_pcErrs = m_pCSDTCache->m_cErrs;
	return S_OK;
}

// 7701d24f
HRESULT CSimpleDataTableCursor::InternalGetDetailedError(ULONG i_iErr, STErr* o_pSTErr)
{
	ASSERT(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache);
	if (!(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;
	ASSERT(0 != o_pSTErr);
	if (0 == o_pSTErr)
		return E_INVALIDARG;
	if (0 < m_pCSDTCache->m_cErrs && i_iErr < m_pCSDTCache->m_cErrs)
	{
		*o_pSTErr = ((STErr*) m_pCSDTCache->m_pvErrs)[i_iErr];
		return S_OK;
	}
	return E_ST_NOMORE;
}

// 7701e6bf: the errors are kept ordered by row (~0: the table), then by column (~0: the row)
HRESULT CSimpleDataTableCursor::InternalAddDetailedError(STErr* i_pSTErr)
{
	STErr*  pSTErr;
	ULONG   cErrs;

	ASSERT(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache);
	if (!(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	ASSERT(!(fCURSOR_ADDING & m_fCursor));
	if (fCURSOR_ADDING & m_fCursor)
		return E_ST_INVALIDCACHESTATE;
	ASSERT(0 != i_pSTErr);
	if (0 == i_pSTErr)
		return E_INVALIDARG;

	cErrs = m_pCSDTCache->m_cErrs;
	pSTErr = ((STErr*) m_pCSDTCache->m_pvErrs) + cErrs - 1;   // the last error
	if (~0 == i_pSTErr->iRow)
	{
	// An error of the table: only as the first one
		ASSERT(0 == cErrs);
		if (0 != cErrs)
			return E_INVALIDARG;
	}
	else if (~0 == i_pSTErr->iColumn)
	{
	// An error of a row: after the errors of the rows before it
		if (0 != cErrs)
		{
			ASSERT(~0 == pSTErr->iRow || pSTErr->iRow < i_pSTErr->iRow);
			if (!(~0 == pSTErr->iRow || pSTErr->iRow < i_pSTErr->iRow))
				return E_INVALIDARG;
		}
	}
	else
	{
	// An error of a column: after those of the rows before, and of the columns before in its row
		if (0 != cErrs)
		{
			ASSERT((~0 == pSTErr->iRow) || (pSTErr->iRow < i_pSTErr->iRow) || ((pSTErr->iRow == i_pSTErr->iRow) && ((pSTErr->iColumn < i_pSTErr->iColumn) || (~0 == pSTErr->iColumn))));
			if (!((~0 == pSTErr->iRow) || (pSTErr->iRow < i_pSTErr->iRow) || ((pSTErr->iRow == i_pSTErr->iRow) && ((pSTErr->iColumn < i_pSTErr->iColumn) || (~0 == pSTErr->iColumn)))))
				return E_INVALIDARG;
		}
	}
	return m_pCSDTCache->AddErrorToErrorCache(i_pSTErr);
}

// -------------------------------------------------------------------------------------------------
// ISimpleTableMarshall
// -------------------------------------------------------------------------------------------------

// 7701db14: the blocks of the cache for the marshalling: the read cache (rows, variable data) or the
// write cache in the first two, the errors in the third; they become the marshalling's (the cache
// does not free them on the server any more). The read and the write cache use the same two pairs:
// with both asked for, the write cache's are supplied.
HRESULT CSimpleDataTableCursor::InternalSupplyMarshallable(DWORD i_fCaches, char** o_ppv1, ULONG* o_pcb1, char** o_ppv2, ULONG* o_pcb2,
				char** o_ppv3, ULONG* o_pcb3, char** o_ppv4, ULONG* o_pcb4, char** o_ppv5, ULONG* o_pcb5)
{
	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_NONMARSHALLABLE));
	if (m_pCSDTCache->m_fTable & fST_TABLE_NONMARSHALLABLE)
		return E_NOTIMPL;
	ASSERT(fCACHE_READY & m_pCSDTCache->m_fCache);
	if (!(fCACHE_READY & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	ASSERT(0 == (~0x00070000 & i_fCaches));
	if (0 != (~0x00070000 & i_fCaches))
		return E_INVALIDARG;

	if (fST_MCACHE_READ & i_fCaches)
	{
		*o_ppv1 = (char*) m_pCSDTCache->m_pvReadCache;
		*o_pcb1 = m_pCSDTCache->cbDataTotalParts() * m_pCSDTCache->m_cReadRows;
		*o_ppv2 = (char*) m_pCSDTCache->m_pvReadVarData;
		*o_pcb2 = m_pCSDTCache->m_cbReadVarData;
		m_pCSDTCache->m_fCache |= (fST_MCACHE_READ | fST_MCACHE_READVARDATA);
	}
	if (fST_MCACHE_WRITE & i_fCaches)
	{
		*o_ppv1 = (char*) m_pCSDTCache->m_pvWriteCache;
		*o_pcb1 = (m_pCSDTCache->cDataTotalParts() + 1) * m_pCSDTCache->m_cWriteRows * sizeof(LPVOID);
		*o_ppv2 = (char*) m_pCSDTCache->m_pvWriteVarData;
		*o_pcb2 = m_pCSDTCache->m_cbWriteVarData;
		m_pCSDTCache->m_fCache |= (fST_MCACHE_WRITE | fST_MCACHE_WRITEVARDATA);
	}
	if (fST_MCACHE_ERRS & i_fCaches)
	{
		*o_ppv3 = (char*) m_pCSDTCache->m_pvErrs;
		*o_pcb3 = m_pCSDTCache->m_cErrs * sizeof(STErr);
		m_pCSDTCache->m_fCache |= fST_MCACHE_ERRS;
	}
	return S_OK;
}

// 7701dc49: the cache takes over the blocks the unmarshalling gives (as marshalled: on the server it
// does not free them) and is ready
HRESULT CSimpleDataTableCursor::InternalConsumeMarshallable(DWORD i_fCaches, char* i_pv1, ULONG i_cb1, char* i_pv2, ULONG i_cb2,
				char* i_pv3, ULONG i_cb3, char* i_pv4, ULONG i_cb4, char* i_pv5, ULONG i_cb5)
{
	ASSERT(!(m_pCSDTCache->m_fTable & fST_TABLE_NONMARSHALLABLE));
	if (m_pCSDTCache->m_fTable & fST_TABLE_NONMARSHALLABLE)
		return E_NOTIMPL;
	ASSERT(!(fCACHE_LOADING & m_pCSDTCache->m_fCache));
	ASSERT(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache);
	if ((fCACHE_LOADING & m_pCSDTCache->m_fCache) || !(fCACHE_METAINITIALIZED & m_pCSDTCache->m_fCache))
		return E_ST_INVALIDCACHESTATE;
	ASSERT(0 == (~0x00070000 & i_fCaches));
	if (0 != (~0x00070000 & i_fCaches))
		return E_INVALIDARG;

	if (fST_MCACHE_READ & i_fCaches)
	{
		m_pCSDTCache->CleanupReadCache();
		m_pCSDTCache->m_pvReadCache = i_pv1;
		m_pCSDTCache->m_cReadRows = i_cb1 / m_pCSDTCache->cbDataTotalParts();
		m_pCSDTCache->m_pvReadVarData = i_pv2;
		m_pCSDTCache->m_cbReadVarData = i_cb2;
		m_pCSDTCache->m_cmaxReadRows = m_pCSDTCache->m_cReadRows;
		m_pCSDTCache->m_cbmaxReadVarData = m_pCSDTCache->m_cbReadVarData;
		m_pCSDTCache->m_fCache |= (fST_MCACHE_READ | fST_MCACHE_READVARDATA);
	}
	if (fST_MCACHE_WRITE & i_fCaches)
	{
		m_pCSDTCache->CleanupWriteCache();
		m_pCSDTCache->m_pvWriteCache = i_pv1;
		m_pCSDTCache->m_cWriteRows = i_cb1 / ((m_pCSDTCache->cDataTotalParts() + 1) * sizeof(LPVOID));
		m_pCSDTCache->m_pvWriteVarData = i_pv2;
		m_pCSDTCache->m_cbWriteVarData = i_cb2;
		m_pCSDTCache->m_cmaxWriteRows = m_pCSDTCache->m_cWriteRows;
		m_pCSDTCache->m_cbmaxWriteVarData = m_pCSDTCache->m_cbWriteVarData;
		m_pCSDTCache->m_fCache |= (fST_MCACHE_WRITE | fST_MCACHE_WRITEVARDATA);
	}
	if (fST_MCACHE_ERRS & i_fCaches)
	{
		m_pCSDTCache->CleanupErrorCache();
		m_pCSDTCache->m_pvErrs = i_pv3;
		m_pCSDTCache->m_cErrs = i_cb3 / sizeof(STErr);
		m_pCSDTCache->m_cmaxErrs = m_pCSDTCache->m_cErrs;
		m_pCSDTCache->m_fCache |= fST_MCACHE_ERRS;
	}
	m_pCSDTCache->m_fCache |= fCACHE_READY;
	return S_OK;
}
