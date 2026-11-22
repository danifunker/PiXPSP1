//
// sdtclb.h: the data tables of the Simple Tables v1 over the .clb files of COM+ (comcat\sdtclb of the
// COM+ tree, which no tree has): CLSID 07d26616-6136-11d1-8c9c-00c04fc3261d of clbcatq.dll, the
// read-only tables of the RegDB (the current R<version>.clb of %windir%\Registration, CoRegGetICR) and
// of an application export file (an 'a' locator: the file of the query's iST_COLUMN_FILE cell), read
// straight from the IComponentRecords of the storage engine (complib); the writable and marshallable
// tables are those of catsrvut.dll's class b890af56 (sdtclb4ui), which the dispenser here hands the
// call to. Written after the x86 XP SP1 clbcatq.dll, with the 2002 descendant (inetsrv\iis\config\src\
// stores\complibtable, Simple Tables v2) as the model for the names; the addresses are in the .cpp files.
//

#ifndef _SDTCLB_H_
#define _SDTCLB_H_

#include <windows.h>
#include <objbase.h>
#include <oledb.h>
#include "sdtread.h"
#include "complib.h"
#include "icmprecs.h"
#include "metaerrors.h"
#include "icmprecsts.h"

#ifndef ASSERT
#define ASSERT(x) ((void) 0)
#endif

#define MAX_QRYDEX_NAME     64

// The strings a table converted from the UTF-8 of the .clb (freed with the table)
struct CacheNode
{
	LPWSTR      pwsz;
	CacheNode*  pNext;
};
struct CacheHeader
{
	ULONG       ulReserved;
	CacheNode*  pHead;
};

class CSimpleTable : public ISimpleTableWrite
{
public:
	CSimpleTable(TABLEID i_tableid, IComponentRecords* i_pICR, DWORD i_fTable, ULONG i_fRegDB, const GUID* i_pdid, const GUID* i_ptid);
	~CSimpleTable();

	HRESULT AllocCacheHeader();
	HRESULT Initialize(STQueryCell* i_aQueryCell, ULONG i_nQueryCells);

// IUnknown
	STDMETHOD(QueryInterface)(REFIID riid, LPVOID* ppv);
	STDMETHOD_(ULONG, AddRef)();
	STDMETHOD_(ULONG, Release)();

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

private:
	HRESULT AllocWriteColumns();

	LONG                m_cRef;                 // +04
	CRCURSOR            m_curCacheTable;        // +08
	ULONG               m_cRows;                // +38
	ULONG               m_iRow;                 // +3c
	bool                m_bInitialized;         // +40
	bool                m_bPopulated;           // +41
	IComponentRecords*  m_pICR;                 // +44
	void*               m_pRecord;              // +48 the current row
	CacheHeader*        m_pCacheHeader;         // +4c
	TABLEID             m_tableid;              // +50
	DWORD               m_fTable;               // +54
	ULONG               m_fRegDB;               // +58 the RegDB's (CoRegReleaseICR), else an export file's
	QUERYHINT*          m_pQryHint;             // +5c
	char                m_szIndexName[MAX_QRYDEX_NAME]; // +60
	ULONG               m_cQryColumns;          // +a0
	ULONG*              m_rgiColumn;            // +a4
	DBCOMPAREOP*        m_rgfCompare;           // +a8
	void**              m_rgpbData;             // +ac
	ULONG*              m_rgcbData;             // +b0
	DBTYPE*             m_rgiType;              // +b4
	ULONG               m_cColumns;             // +b8
	SimpleColumnMeta*   m_pColumnMeta;          // +bc
	ULONG               m_cPKColumns;           // +c0
	QUERYHINT           m_PKQryHint;            // +c4
	ULONG*              m_idenColumns;          // +cc
	DBTYPE*             m_idenType;             // +d0
	DBCOMPAREOP*        m_idenCompare;          // +d4
	ULONG*              m_idencbData;           // +d8
	void**              m_idenpbData;           // +dc
	DBTYPE*             m_pDBType;              // +e0
	LPVOID*             m_pColumnData;          // +e4
	ULONG*              m_pColcb;               // +e8
	ULONG*              m_pColcbBuf;            // +ec
	HRESULT*            m_pColumnHr;            // +f0
	ULONG*              m_pColumnOrdinal;       // +f4
	ULONG               m_cWriteColumns;        // +fc
	GUID                m_tid;                  // +100
	GUID                m_did;                  // +110
	STQueryCell*        m_aQueryCell;           // +120
	ULONG               m_nQueryCells;          // +124
};

// The tables of an application export file opened (the export file's ICR is kept by the dispenser
// for them while any is open: g_cAppExpTables)
extern LONG    g_cAppExpTables;                 // 7703c02c
extern LPWSTR  g_wszAppExpFilename;             // 7703dd48

// The class object of CLSID_CLBDataTable (a static object, 7703db8c): CreateInstance gives the data
// table dispenser, another static object
typedef HRESULT (STDAPICALLTYPE *PFNCoCreateInstance)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
class CCLBDTDispenser : public IClassFactory
{
public:
// IUnknown
	STDMETHOD(QueryInterface)(REFIID riid, LPVOID* ppv);
	STDMETHOD_(ULONG, AddRef)();
	STDMETHOD_(ULONG, Release)();
// IClassFactory
	STDMETHOD(CreateInstance)(IUnknown* pUnkOuter, REFIID riid, LPVOID* ppv);
	STDMETHOD(LockServer)(BOOL fLock);
};

// The data table dispenser proper (7703d8a8: ISimpleDataTableDispenser)
class CCLBDataTableDispenser : public ISimpleDataTableDispenser
{
public:
	STDMETHOD(QueryInterface)(REFIID riid, LPVOID* ppv);
	STDMETHOD_(ULONG, AddRef)();
	STDMETHOD_(ULONG, Release)();
	STDMETHOD(GetTable)(GUID* i_did, GUID* i_tid, LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat,
				ULONG i_fTable, LPWSTR i_wszLocator, LPVOID* o_ppv);

	HMODULE                 m_hInstOLE32Dll;        // +04
	PFNCoCreateInstance     m_pfnCoCreateInstance;  // +08
	IComponentRecords*      m_pICR;                 // +0c the export file's, while tables of it are open
};

// 7700c38e: open an export file (one of the current schema as it is, an older one after its migration)
HRESULT OpenClb(LPCWSTR i_wszFileName, DWORD i_fTable, IComponentRecords** o_ppICR);

extern const CLSID CLSID_CLBDataTable;
HRESULT SdtClbGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv);
HRESULT SdtClbRegister();
HRESULT SdtClbUnregister();

// 7700c50e: is the application in the RegDB
HRESULT IsApplicationInRegDB(const GUID* i_pguidApplID, BOOL* o_pfFound);

#endif // _SDTCLB_H_
