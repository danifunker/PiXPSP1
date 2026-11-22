//
// stdispenser.h: the Simple Tables v1 dispenser of COM+ (comcat\stdispenser of the COM+ tree, which no
// tree has): the dispenser object of clbcatq.dll (CLSID_STDispenser, GetSimpleTableDispenser), its
// wiring (which data table and which logic implement each database and table, stwiring.cpp) and the
// creation of the table implementations. Written after the x86 XP SP1 clbcatq.dll; the addresses are
// in the .cpp files.
//

#ifndef _STDISPENSER_H_
#define _STDISPENSER_H_

#include <windows.h>
#include <objbase.h>
#include "sdtread.h"

#ifndef ASSERT
#define ASSERT(x) ((void) 0)
#endif

// -------------------------------------------------------------------------------------------------
// The wiring (stwiring.cpp)
// -------------------------------------------------------------------------------------------------

// A database: its meta, its default data table on the client and on the server side
struct DatabaseWiring
{
	const GUID*     pdid;
	const GUID*     pclsidMeta;             // (sdtfxd: the fixed meta; not read by the dispenser)
	LPCWSTR         wszMetaLocator;
	DWORD           fFlags;
	const GUID*     pclsidClient;           // the data table of a table of no wiring of its own, client side
	const GUID*     pclsidServer;           // and server side
	LPCWSTR         wszClientLocator;
	LPCWSTR         wszServerLocator;
	DWORD           dwReserved;
};

// A table: its data table (NULL: the database's), the locator of its store, one logic table over it
// (what the dispenser's GetWiring gives, o_pWiring)
struct TableWiring
{
	const GUID*     ptid;
	const GUID*     pclsidDataTable;
	LPCWSTR         wszLocator;
	const GUID*     pclsidLogicTable;
	DWORD           fFlags;
};

// A table of the client side (one more field, not read)
struct ClientTableWiring
{
	const GUID*     ptid;
	const GUID*     pclsidDataTable;
	LPCWSTR         wszLocator;
	const GUID*     pclsidLogicTable;
	DWORD           fFlags;
	DWORD           dwReserved;
};

// The DLL of a class of a table implementation (the dispenser keeps the module and its
// DllGetClassObject once loaded)
typedef HRESULT (STDAPICALLTYPE *PFNDllGetClassObject)(REFCLSID, REFIID, LPVOID*);
struct ClassDll
{
	const GUID*             pclsid;
	LPCWSTR                 wszDll;
	HMODULE                 hDll;
	PFNDllGetClassObject    pfnDllGetClassObject;
};

// The flags of a table's wiring
#define fWIRING_NODATATABLE         0x00100000      // the table has no data table (a logic table only)
#define fWIRING_LOGICWHENREADONLY   0x10000000      // its logic is put over a read-only table as well

#define cDATABASEWIRING             5
#define cSERVERTABLEWIRING          0x4e
#define cCLIENTTABLEWIRING          3
#define cCLASSDLL                   0x22
#define cTIDSWITHSERVERLOGIC        10

extern const DatabaseWiring     g_aDatabaseWiring[cDATABASEWIRING];
extern const TableWiring        g_aServerTableWiring[cSERVERTABLEWIRING];
extern const ClientTableWiring  g_aClientTableWiring[cCLIENTTABLEWIRING];
extern ClassDll                 g_aClassDll[cCLASSDLL];
extern const GUID* const        g_apTidsWithServerLogic[cTIDSWITHSERVERLOGIC];

// (the identifiers of stwiring.cpp the dispenser names)
extern const GUID did_793017cd;
extern const GUID tid_6e38d3c5;
extern const GUID tid_6e38d3c8;
extern const GUID tidCOMReg_Application;
extern const GUID tidCOMReg_CustomActivator;
extern const GUID tidCOMReg_ClassesInternal;
extern const GUID tidCOMReg_ClassItfMethod;
extern const GUID tidCOMReg_ClassInterface;
extern const GUID tidCOMReg_ClassInterfaceDispID;
extern const GUID tidCOMReg_RoleSDCache;
extern const GUID tidCOMReg_RoleSet;
extern const GUID tid_d13b72c4;
extern const GUID tid_d13b72c6;
extern const GUID tid_61436562;
extern const GUID tid_5a84e822;
extern const GUID tid_5a84e823;
extern const GUID tid_5a84e824;
extern const GUID tid_5a84e825;
extern const GUID tid_0b202dfd;
extern const GUID tid_cd331d12;
extern const GUID tid_cd331d13;
extern const GUID tid_cd331d14;

// -------------------------------------------------------------------------------------------------
// TStaticHash: a hash table of a fixed size over static entries whose first field points to their
// key GUID (the bucket is the key's Data1 modulo the count of buckets; an entry is put at the end of
// its bucket's chain)
// -------------------------------------------------------------------------------------------------
template <class T, ULONG cBuckets, ULONG cEntries> class TStaticHash
{
	struct Node
	{
		Node*   pNext;
		T*      pValue;
	};

	Node*   m_apBuckets[cBuckets];
	Node    m_aNodes[cEntries];
	ULONG   m_cNodes;

public:
	TStaticHash()
	{
		memset(m_apBuckets, 0, sizeof(m_apBuckets));
		memset(m_aNodes, 0, sizeof(m_aNodes));
		m_cNodes = 0;
	}

	BOOL Insert(const GUID* i_pKey, T* i_pValue)
	{
		ULONG ulBucket = i_pKey->Data1 % cBuckets;
		ULONG ulNumBuckets = cBuckets;
		Node* pNode;
		Node** ppNode;

		ASSERT(ulBucket < ulNumBuckets);
		if (cEntries == m_cNodes)
			return FALSE;
		pNode = &m_aNodes[m_cNodes];
		pNode->pValue = i_pValue;
		m_cNodes++;
		for (ppNode = &m_apBuckets[ulBucket]; NULL != *ppNode; ppNode = &(*ppNode)->pNext)
			;
		*ppNode = pNode;
		return TRUE;
	}

	T* Lookup(REFGUID i_key)
	{
		ULONG ulBucket = i_key.Data1 % cBuckets;
		ULONG ulNumBuckets = cBuckets;
		Node* pNode;

		ASSERT(ulBucket < ulNumBuckets);
		for (pNode = m_apBuckets[ulBucket]; NULL != pNode; pNode = pNode->pNext)
			if (0 == memcmp(*(const GUID* const*) pNode->pValue, &i_key, sizeof(GUID)))
				return pNode->pValue;
		return NULL;
	}
};

extern TStaticHash<const DatabaseWiring, 8, cDATABASEWIRING>             g_hashDatabaseWiring;     // 7703d270
extern TStaticHash<const TableWiring, 0x6b, cSERVERTABLEWIRING>          g_hashServerTableWiring;  // 7703cc90
extern TStaticHash<const ClientTableWiring, 5, cCLIENTTABLEWIRING>       g_hashClientTableWiring;  // 7703d2bc
extern TStaticHash<ClassDll, 0x2b, cCLASSDLL>                            g_hashClassDll;           // 7703d0b0

// -------------------------------------------------------------------------------------------------
// The dispenser (a static object, 7703db80: ISimpleTableDispenser, IClassFactory,
// ISimpleTableDispenserWiring; AddRef and Release do nothing)
// -------------------------------------------------------------------------------------------------

// The ways CreateTableObject creates a table implementation (i_fCreate)
#define fCREATE_INCLBCATQ           0x00000001      // clbcatq.dll's own class (the other flags of the
#define fCREATE_INCLBCATQ2          0x00000002      //   wiring: the class map is not consulted)
#define fCREATE_COCREATEINSTANCE    0x00000010      // CoCreateInstance (the registration of the class)

class CSTDispenser :
	public ISimpleTableDispenser,
	public IClassFactory,
	public ISimpleTableDispenserWiring
{
public:
// IUnknown
	STDMETHOD(QueryInterface)(REFIID riid, LPVOID* ppv);
	STDMETHOD_(ULONG, AddRef)();
	STDMETHOD_(ULONG, Release)();

// ISimpleTableDispenser
	STDMETHOD(GetServerTable)(REFGUID did, REFGUID tid, LPVOID QueryData, LPVOID QueryMeta, ULONG eQueryFormat, ULONG fTable, LPVOID* ppv);
	STDMETHOD(GetClientTable)(REFGUID did, REFGUID tid, LPVOID QueryData, LPVOID QueryMeta, ULONG eQueryFormat, ULONG fTable, LPVOID* ppv);

// IClassFactory
	STDMETHOD(CreateInstance)(IUnknown* pUnkOuter, REFIID riid, LPVOID* ppv);
	STDMETHOD(LockServer)(BOOL fLock);

// ISimpleTableDispenserWiring
	STDMETHOD(GetCatalogServer)(LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat, REFIID i_riid, LPVOID* o_ppv);
	STDMETHOD(GetWiring)(BOOL i_fClient, REFGUID i_did, REFGUID i_tid, DWORD i_fTable, LPVOID o_pWiring);

	HRESULT GetTable(BOOL i_fClient, REFGUID i_did, REFGUID i_tid, LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat, DWORD i_fTable, LPVOID* o_ppIST);
	HRESULT GetCatalogServerForQuery(LPVOID i_QueryData, LPVOID i_QueryMeta, ULONG i_eQueryFormat, REFIID i_riid, LPVOID* o_ppv,
				DWORD* pdwImpersonation, DWORD* pdwAuthentication, float* pfSessionVersion, BOOL* pf64BitQueryCells);
};

extern CSTDispenser g_STDispenser;

// Creating a table implementation
HRESULT CreateTableObject(DWORD i_fCreate, REFCLSID i_rclsid, IUnknown* i_punkOuter, DWORD i_dwClsContext, REFIID i_riid, LPVOID* o_ppv);

// stdisp_com.cpp: the class object and the registration of CLSID_STDispenser
extern const CLSID CLSID_STDispenser;
HRESULT STDispenserGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv);
HRESULT STDispenserRegister();
HRESULT STDispenserUnregister();

// remoteutil.cpp: the catalog server of a computer
HRESULT GetCatalogServer(LPCWSTR i_wszMachine, REFIID i_riid, float* o_pflSessionVersion, BOOL* o_pf64BitQueryCells,
				DWORD* o_pdwImpersonation, DWORD* o_pdwAuthentication, LPVOID* o_ppItf);
// the column of a table of COM+ 1.5 in the schema of a COM+ 1.0 catalog server
HRESULT MapColumnToVersion1(REFGUID i_tid, ULONG i_iColumn, ULONG* o_piColumn);

// (clbcatq.dll's DllGetClassObject, which the dispenser calls for the classes of clbcatq.dll)
STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv);

#endif // _STDISPENSER_H_
