//
// sdtfxd.h: the fixed tables of the Simple Tables v1 of COM+ (comcat\sdtfxdr of the COM+ tree, which no
// tree has): CLSID 819469d2-d0cf-11d1-8e0b-00c04fc2e0c7 of clbcatq.dll, the read-only, unmarshallable
// tables of the meta of the catalog that are compiled into the DLL (sdtfxd_data.cpp): the column meta
// of the tables of the catalog's databases (of the table the query's iST_COLUMN_TID cell names) and the
// tables of the meta database (the dispenser's wiring). Written after the x86 XP SP1 clbcatq.dll; the
// addresses are in sdtfxd.cpp and sdtfxd_com.cpp.
//
// One object (0x20 bytes on x86) is the class object, the data table dispenser and, once its GetTable
// has run, the table (m_fIsTable): the class factory's CreateInstance gives the object itself.
//

#ifndef _SDTFXD_H_
#define _SDTFXD_H_

#include <windows.h>
#include <objbase.h>
#include <oledb.h>
#include "sdtread.h"

#ifndef ASSERT
#define ASSERT(x) ((void) 0)
#endif

// The meta of a column of a fixed table (the binary's m_pmapTidToWire->acolmetai[i])
struct ColumnMetaI
{
	ULONG   iOrder;
	DWORD   dbType;
	ULONG   cbSize;
	DWORD   fMeta;
};

// A fixed table: its rows are cColumns cells of a pointer size each (a DBTYPE_UI4 value in the cell,
// else a pointer to the value)
struct TidToWire
{
	const GUID*         ptid;
	ULONG               cColumns;
	const ColumnMetaI*  acolmetai;
	ULONG               cRows;
	const void* const*  apvRows;
};

// The fixed tables of a database
struct DatabaseTables
{
	const GUID*         pdid;
	const TidToWire*    aTables;
	ULONG               cTables;
};

extern const DatabaseTables g_aColumnMetaDatabases[];   // 76fdf608
extern const ULONG          g_cColumnMetaDatabases;     // 76fdf62c
extern const DatabaseTables g_aTableDatabases[];        // 76fdf630
extern const ULONG          g_cTableDatabases;          // 76fdf63c

// The kind of a fixed table (the high byte of m_fTable)
#define fFXD_TABLES         0x20000000      // a table of the meta database
#define fFXD_COLUMNMETA     0x40000000      // the column meta of a table (5c46995d-...): its first four columns
#define fFXD_COLUMNMETAREG  0x80000000      // the column meta of a table with its registry columns (5c46995e-...)

extern const CLSID CLSID_STFixedTables;

class CSDTFxd :
	public IClassFactory,
	public ISimpleDataTableDispenser,
	public ISimpleTableRead
{
public:
	CSDTFxd();
	~CSDTFxd();

// IUnknown
	STDMETHOD(QueryInterface)(REFIID riid, LPVOID* ppv);
	STDMETHOD_(ULONG, AddRef)();
	STDMETHOD_(ULONG, Release)();

// IClassFactory
	STDMETHOD(CreateInstance)(IUnknown* pUnkOuter, REFIID riid, LPVOID* ppv);
	STDMETHOD(LockServer)(BOOL fLock);

// ISimpleDataTableDispenser
	STDMETHOD(GetTable)(GUID* i_did, GUID* i_tid, LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat,
				ULONG i_fTable, LPWSTR i_wszLocator, LPVOID* o_ppv);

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

	const TidToWire*    m_pmapTidToWire;    // +0c
	ULONG               m_iRow;             // +10
	DWORD               m_fTable;           // +14 the level of service (READONLY | NONMARSHALLABLE [| SINGLECURSOR]) | fFXD_*
	LONG                m_cRef;             // +18
	LONG                m_fIsTable;         // +1c
};

HRESULT SdtFxdGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv);
HRESULT SdtFxdRegister();
HRESULT SdtFxdUnregister();

#endif // _SDTFXD_H_
