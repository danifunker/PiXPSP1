//
// sltshp.h: the shapeless table of the Simple Tables v1 of COM+ (comcat\sltshp of the COM+ tree, which
// no tree has): CLSID 31430c59-bed1-11d1-8de8-00c04fc2e0c7 of clbcatq.dll, a memory table that the
// dispenser makes as the only "logic" of a table of no store (its wiring has no data table): empty and
// of no columns until its user shapes it (ISimpleTableControl::ShapeCache), then a fast cache
// (sdtfst.h) that is read, written and marshalled. Written after the x86 XP SP1 clbcatq.dll; v2 calls
// it CSLTShapeless (inetsrv\iis\config\src\stores\memorytable\sltshp.h). The addresses are in the .cpp
// files.
//
// One object (0x38 bytes on x86) is the class object and the logic table dispenser and, once its
// GetTable has run, the table (m_fIsDataTable).
//

#ifndef _SLTSHP_H_
#define _SLTSHP_H_

#include <windows.h>
#include <objbase.h>
#include "sdtread.h"
#include "sdtfst.h"

#ifndef ASSERT
#define ASSERT(x) ((void) 0)
#endif

class CSLTShapeless :
	public IClassFactory,
	public ISimpleLogicTableDispenser,
	public ISimpleTableWrite,
	public ISimpleTableControl,
	public ISimpleTableMarshall
{
public:
	CSLTShapeless();
	~CSLTShapeless();

// IUnknown
	STDMETHOD(QueryInterface)(REFIID riid, LPVOID* ppv);
	STDMETHOD_(ULONG, AddRef)();
	STDMETHOD_(ULONG, Release)();

// IClassFactory
	STDMETHOD(CreateInstance)(IUnknown* pUnkOuter, REFIID riid, LPVOID* ppv);
	STDMETHOD(LockServer)(BOOL fLock);

// ISimpleLogicTableDispenser
	STDMETHOD(GetTable)(GUID* i_did, GUID* i_tid, LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat,
				ULONG i_fTable, LPVOID i_pv, LPVOID* o_ppv);

// ISimpleTableRead
	STDMETHOD(PopulateCache)();
	STDMETHOD(RestartRow)();
	STDMETHOD(MoveToNextRow)();
	STDMETHOD(MoveToRowByIndex)(ULONG i_iRow);
	STDMETHOD(MoveToRowByIdentity)(ULONG* i_acb, LPVOID* i_apv);
	STDMETHOD(GetColumn)(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, LPVOID* o_ppv);
	STDMETHOD(GetTableMeta)(GUID* o_pdid, GUID* o_ptid, LPVOID* o_pQueryData, LPVOID* o_pQueryMeta,
				ULONG* o_pfQueryFormat, ULONG* o_pfTable, ULONG* o_pcRows, ULONG* o_pcColumns);
	STDMETHOD(GetColumnMeta)(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, ULONG* o_pfMeta);
	STDMETHOD(CloneCursor)(ISimpleTableRead** o_ppISTRead);

// ISimpleTableWrite
	STDMETHOD(UpdateStore)();
	STDMETHOD(RestartWriteRow)();
	STDMETHOD(MoveToNextWriteRow)(ULONG* o_peAction);
	STDMETHOD(AddRowForInsert)();
	STDMETHOD(AddRowForUpdate)();
	STDMETHOD(AddRowForDelete)();
	STDMETHOD(SetRow)();
	STDMETHOD(GetWriteColumn)(ULONG i_iColumn, ULONG* o_pfStatus, ULONG* o_pdbType, ULONG* o_pcb, LPVOID* o_ppv);
	STDMETHOD(SetWriteColumn)(ULONG i_iColumn, ULONG i_cb, LPVOID i_pv);

// ISimpleTableControl
	STDMETHOD(ShapeCache)(DWORD i_fTable, ULONG i_cColumns, SimpleColumnMeta* i_acolmetas);
	STDMETHOD(PrePopulateCache)(DWORD i_fControl);
	STDMETHOD(PostPopulateCache)();
	STDMETHOD(ChangeQuery)(LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat, DWORD i_fTable);
	STDMETHOD(DiscardPendingWrites)();
	STDMETHOD(SetWriteRowAction)(DWORD i_eAction);
	STDMETHOD(ChangeWriteColumnStatus)(ULONG i_iColumn, DWORD i_fStatus);
	STDMETHOD(ResumeAddingWriteRow)();
	STDMETHOD(GetDetailedErrorCount)(ULONG* o_pcErrs);
	STDMETHOD(GetDetailedError)(ULONG i_iErr, STErr* o_pSTErr);
	STDMETHOD(AddDetailedError)(STErr* i_pSTErr);
	STDMETHOD(GetMarshallingInterface)(IID* o_piid, LPVOID* o_ppItf);

// ISimpleTableMarshall
	STDMETHOD(SupplyMarshallable)(DWORD i_fCaches, char** o_ppv1, ULONG* o_pcb1, char** o_ppv2, ULONG* o_pcb2,
				char** o_ppv3, ULONG* o_pcb3, char** o_ppv4, ULONG* o_pcb4, char** o_ppv5, ULONG* o_pcb5);
	STDMETHOD(ConsumeMarshallable)(DWORD i_fCaches, char* i_pv1, ULONG i_cb1, char* i_pv2, ULONG i_cb2,
				char* i_pv3, ULONG i_cb3, char* i_pv4, ULONG i_cb4, char* i_pv5, ULONG i_cb5);

	CSimpleDataTableCursor  m_Cursor;           // +14
	LONG                    m_cRef;             // +2c
	LONG                    m_fIsDataTable;     // +30
	DWORD                   m_fTable;           // +34
};

extern const CLSID CLSID_SLTShapeless;
HRESULT SltShpGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv);
HRESULT SltShpRegister();
HRESULT SltShpUnregister();

#endif // _SLTSHP_H_
