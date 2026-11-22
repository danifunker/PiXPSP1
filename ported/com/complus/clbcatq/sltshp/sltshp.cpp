//
// sltshp.cpp: the shapeless table of the Simple Tables v1 of COM+ (comcat\sltshp\sltshp.cpp of the COM+
// tree, which no tree has): CSLTShapeless's logic table dispenser and table, the fast cache's cursor
// (sdtfst.h) behind each method. Written after the x86 XP SP1 clbcatq.dll; the address of each function
// is at its definition, the asserts of the binary (an empty function in its free build) are kept as
// ASSERT.
//

#include "sltshp.h"

// 7700f05a: the table of the object (a table of no query and no table under it)
STDMETHODIMP CSLTShapeless::GetTable(GUID* i_did, GUID* i_tid, LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat,
				ULONG i_fTable, LPVOID i_pv, LPVOID* o_ppv)
{
	ASSERT(!m_fIsDataTable);
	if (m_fIsDataTable)
		return E_UNEXPECTED;
	ASSERT(0 != o_ppv);
	if (0 == o_ppv)
		return E_INVALIDARG;
	*o_ppv = NULL;
	ASSERT(0 == i_QueryData);
	ASSERT(0 == i_QueryMeta);
	ASSERT(0 == i_pv);
	if (0 != i_QueryData || 0 != i_QueryMeta || 0 != i_pv)
		return E_INVALIDARG;
	m_fTable = i_fTable;
	*o_ppv = static_cast<ISimpleTableWrite*>(this);
	static_cast<ISimpleTableWrite*>(this)->AddRef();
	InterlockedIncrement(&m_fIsDataTable);
	return S_OK;
}

// -------------------------------------------------------------------------------------------------
// ISimpleTableRead
// -------------------------------------------------------------------------------------------------

// 7700f0ff: an empty cache (the table is filled by its user)
STDMETHODIMP CSLTShapeless::PopulateCache()
{
	m_Cursor.InternalPrePopulateCache(0);
	m_Cursor.InternalPostPopulateCache();
	return S_OK;
}

// 7700f11d
STDMETHODIMP CSLTShapeless::RestartRow()
{
	return m_Cursor.InternalRestartRow();
}

// 7700f12c
STDMETHODIMP CSLTShapeless::MoveToNextRow()
{
	return m_Cursor.InternalMoveToNextRow();
}

// 7701aabb
STDMETHODIMP CSLTShapeless::MoveToRowByIndex(ULONG i_iRow)
{
	return m_Cursor.InternalMoveToRowByIndex(i_iRow);
}

// 7701aace
STDMETHODIMP CSLTShapeless::MoveToRowByIdentity(ULONG* i_acb, LPVOID* i_apv)
{
	return m_Cursor.InternalMoveToRowByIdentity(i_acb, i_apv);
}

// 7701aae5
STDMETHODIMP CSLTShapeless::GetColumn(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, LPVOID* o_ppv)
{
	return m_Cursor.InternalGetColumn(i_iColumn, o_pdbType, o_pcbSize, o_ppv);
}

// 7700f13b: the identity, query and level of service of the table are not given (E_INVALIDARG when
// asked for)
STDMETHODIMP CSLTShapeless::GetTableMeta(GUID* o_pdid, GUID* o_ptid, LPVOID* o_pQueryData, LPVOID* o_pQueryMeta,
				ULONG* o_pfQueryFormat, ULONG* o_pfTable, ULONG* o_pcRows, ULONG* o_pcColumns)
{
	ASSERT(0 == o_pdid);
	ASSERT(0 == o_ptid);
	ASSERT(0 == o_pQueryData);
	ASSERT(0 == o_pQueryMeta);
	ASSERT(0 == o_pfQueryFormat);
	if (0 != o_pdid || 0 != o_ptid || 0 != o_pQueryData || 0 != o_pQueryMeta || 0 != o_pfQueryFormat)
		return E_INVALIDARG;
	return m_Cursor.InternalGetTableMeta(o_pcRows, o_pcColumns);
}

// 7700f1be
STDMETHODIMP CSLTShapeless::GetColumnMeta(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, ULONG* o_pfMeta)
{
	return m_Cursor.InternalGetColumnMeta(i_iColumn, o_pdbType, o_pcbSize, o_pfMeta);
}

// 7700f497: a second table (cursor) on the cache. (The new table gets no level of service: the
// binary does not copy it.)
STDMETHODIMP CSLTShapeless::CloneCursor(ISimpleTableRead** o_ppISTRead)
{
	CSLTShapeless*  pClone;
	HRESULT         hr;

	if (m_fTable & fST_TABLE_SINGLECURSOR)
		return E_NOTIMPL;
	if (NULL == o_ppISTRead)
		return E_UNEXPECTED;
	*o_ppISTRead = NULL;
	pClone = new CSLTShapeless;
	if (NULL == pClone)
		return E_OUTOFMEMORY;
	hr = pClone->m_Cursor.InternalSimpleInitialize();
	if (SUCCEEDED(hr))
		hr = m_Cursor.InternalCloneCursor(&pClone->m_Cursor);
	if (FAILED(hr))
	{
		delete pClone;
		return hr;
	}
	pClone->m_cRef = 0;
	pClone->m_fIsDataTable = TRUE;
	hr = static_cast<IClassFactory*>(pClone)->QueryInterface(IID_ISimpleTableRead, (LPVOID*) o_ppISTRead);
	if (FAILED(hr))
	{
		delete pClone;
		return hr;
	}
	return S_OK;
}

// -------------------------------------------------------------------------------------------------
// ISimpleTableWrite
// -------------------------------------------------------------------------------------------------

// 7700f1dc: the writes are applied to the cache (and the write cache cleaned)
STDMETHODIMP CSLTShapeless::UpdateStore()
{
	HRESULT hr = m_Cursor.InternalPreUpdateStore();
	if (SUCCEEDED(hr))
		m_Cursor.InternalPostUpdateStore();
	return hr;
}

// 7700f200
STDMETHODIMP CSLTShapeless::RestartWriteRow()
{
	return m_Cursor.InternalRestartWriteRow();
}

// 7700f20f
STDMETHODIMP CSLTShapeless::MoveToNextWriteRow(ULONG* o_peAction)
{
	return m_Cursor.InternalMoveToNextWriteRow(o_peAction);
}

// 7701ab6c
STDMETHODIMP CSLTShapeless::AddRowForInsert()
{
	return m_Cursor.InternalAddRowForInsert();
}

// 7701ab7b
STDMETHODIMP CSLTShapeless::AddRowForUpdate()
{
	return m_Cursor.InternalAddRowForUpdate();
}

// 7701ab8a
STDMETHODIMP CSLTShapeless::AddRowForDelete()
{
	return m_Cursor.InternalAddRowForDelete();
}

// 7701ab99
STDMETHODIMP CSLTShapeless::SetRow()
{
	return m_Cursor.InternalSetRow();
}

// 7700f222
STDMETHODIMP CSLTShapeless::GetWriteColumn(ULONG i_iColumn, ULONG* o_pfStatus, ULONG* o_pdbType, ULONG* o_pcb, LPVOID* o_ppv)
{
	return m_Cursor.InternalGetWriteColumn(i_iColumn, o_pfStatus, o_pdbType, o_pcb, o_ppv);
}

// 7701aba8
STDMETHODIMP CSLTShapeless::SetWriteColumn(ULONG i_iColumn, ULONG i_cb, LPVOID i_pv)
{
	return m_Cursor.InternalSetWriteColumn(i_iColumn, i_cb, i_pv);
}

// -------------------------------------------------------------------------------------------------
// ISimpleTableControl
// -------------------------------------------------------------------------------------------------

// 7700f243: (the table's level of service, not the one given)
STDMETHODIMP CSLTShapeless::ShapeCache(DWORD i_fTable, ULONG i_cColumns, SimpleColumnMeta* i_acolmetas)
{
	return m_Cursor.InternalShapeCache(m_fTable, i_cColumns, i_acolmetas);
}

// 7700f25d (S_OK whatever the cache says)
STDMETHODIMP CSLTShapeless::PrePopulateCache(DWORD i_fControl)
{
	m_Cursor.InternalPrePopulateCache(i_fControl);
	return S_OK;
}

// 7700f272 (S_OK whatever the cache says)
STDMETHODIMP CSLTShapeless::PostPopulateCache()
{
	m_Cursor.InternalPostPopulateCache();
	return S_OK;
}

// 7701ac4b
STDMETHODIMP CSLTShapeless::ChangeQuery(LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat, DWORD i_fTable)
{
	return E_NOTIMPL;
}

// 7700f283 (S_OK whatever the cache says)
STDMETHODIMP CSLTShapeless::DiscardPendingWrites()
{
	m_Cursor.InternalPostUpdateStore();
	return S_OK;
}

// 7700f294
STDMETHODIMP CSLTShapeless::SetWriteRowAction(DWORD i_eAction)
{
	return m_Cursor.InternalSetWriteRowAction(i_eAction);
}

// 7700f2a7
STDMETHODIMP CSLTShapeless::ChangeWriteColumnStatus(ULONG i_iColumn, DWORD i_fStatus)
{
	return m_Cursor.InternalChangeWriteColumnStatus(i_iColumn, i_fStatus);
}

// 7700f2be
STDMETHODIMP CSLTShapeless::ResumeAddingWriteRow()
{
	return m_Cursor.InternalResumeAddingWriteRow();
}

// 7700f2cd
STDMETHODIMP CSLTShapeless::GetDetailedErrorCount(ULONG* o_pcErrs)
{
	return m_Cursor.InternalGetDetailedErrorCount(o_pcErrs);
}

// 7700f2e0
STDMETHODIMP CSLTShapeless::GetDetailedError(ULONG i_iErr, STErr* o_pSTErr)
{
	return m_Cursor.InternalGetDetailedError(i_iErr, o_pSTErr);
}

// 7700f2f7
STDMETHODIMP CSLTShapeless::AddDetailedError(STErr* i_pSTErr)
{
	return m_Cursor.InternalAddDetailedError(i_pSTErr);
}

// 7700f30a: the table marshals itself (unless it is NONMARSHALLABLE)
STDMETHODIMP CSLTShapeless::GetMarshallingInterface(IID* o_piid, LPVOID* o_ppItf)
{
	ASSERT(0 != o_piid);
	if (0 == o_piid)
		return E_INVALIDARG;
	ASSERT(0 != o_ppItf);
	if (0 == o_ppItf)
		return E_INVALIDARG;
	if (m_fTable & fST_TABLE_NONMARSHALLABLE)
		return E_NOTIMPL;
	*o_piid = IID_ISimpleTableMarshall;
	*o_ppItf = static_cast<ISimpleTableMarshall*>(this);
	static_cast<ISimpleTableMarshall*>(this)->AddRef();
	return S_OK;
}

// -------------------------------------------------------------------------------------------------
// ISimpleTableMarshall
// -------------------------------------------------------------------------------------------------

// 7700f37d
STDMETHODIMP CSLTShapeless::SupplyMarshallable(DWORD i_fCaches, char** o_ppv1, ULONG* o_pcb1, char** o_ppv2, ULONG* o_pcb2,
				char** o_ppv3, ULONG* o_pcb3, char** o_ppv4, ULONG* o_pcb4, char** o_ppv5, ULONG* o_pcb5)
{
	return m_Cursor.InternalSupplyMarshallable(i_fCaches, o_ppv1, o_pcb1, o_ppv2, o_pcb2, o_ppv3, o_pcb3, o_ppv4, o_pcb4, o_ppv5, o_pcb5);
}

// 7700f3b0
STDMETHODIMP CSLTShapeless::ConsumeMarshallable(DWORD i_fCaches, char* i_pv1, ULONG i_cb1, char* i_pv2, ULONG i_cb2,
				char* i_pv3, ULONG i_cb3, char* i_pv4, ULONG i_cb4, char* i_pv5, ULONG i_cb5)
{
	return m_Cursor.InternalConsumeMarshallable(i_fCaches, i_pv1, i_cb1, i_pv2, i_cb2, i_pv3, i_cb3, i_pv4, i_cb4, i_pv5, i_cb5);
}
