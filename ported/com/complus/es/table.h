//
// table.h: tier 3 of COM+ Events, the registry store of the event system (tier3\regdb of the original
// tree: table.cpp, row.cpp): a database (a registry key), its tables (EventClasses, Subscriptions,
// Publishers under it) and their rows (one subkey per object, one value per field, the "Active" value,
// property bags in subkeys).
//
// Reconstructed from es.dll of XP SP1 (76b99b84-76b9bf52; no tree has the source). The interfaces
// are es.dll's own, never marshaled (no proxy in the image): their ids are those its QueryInterface
// methods compare, their names are ours.
//

#ifndef _TABLE_H_
#define _TABLE_H_

#include <malloc.h>      // _alloca
#include "parser.h"     // the query engine (group A): the parser and the row-source interface

// A field of a table: its value name, its type and ES_FIELD_* flags (the query engine's column:
// the tables of fields are those the criteria of tier 2 name, eventsystem2.cpp)
typedef QUERY_COLUMN ES_FIELD;
#define ES_FIELD_FLAG1              0x1     // (set on the optional strings; nothing in tiers 2 and 3 reads it)
#define ES_FIELD_REQUIRED           0x4     // a row without it is incomplete (REGDB_E_ROWINCOMPLETE)

// The tables of a database (their subkeys, 76b7cc8c)
#define REGDB_TABLE_PUBLISHERS      0
#define REGDB_TABLE_EVENTCLASSES    1
#define REGDB_TABLE_SUBSCRIPTIONS   2
#define REGDB_TABLE_COUNT           3

// A row whose required field (ES_FIELD_REQUIRED) is missing from the registry: the row cannot be
// used (tier 2 then removes it). es.dll's own code, in no header of the SDK.
#define REGDB_E_ROWINCOMPLETE       ((HRESULT)0x8004F001L)

// the name of the value that says whether a row is active (committed)
#define REGDB_ACTIVE_VALUE          L"Active"

extern const IID IID_IRegDB;            // {bc5a3ec8-9f24-11d1-b7a3-00c04fb926af}
extern const IID IID_IRegTable;         // {bc5a3ec9-9f24-11d1-b7a3-00c04fb926af}
extern const IID IID_IRegRowEnum;       // {ffcaa233-9f25-11d1-b7a3-00c04fb926af}
extern const IID IID_IRegRow;           // {ffcaa232-9f25-11d1-b7a3-00c04fb926af}

struct IRegRow;

// The rows a query found (vtable 76b7cd14)
struct IRegRowEnum : public IUnknown
{
    // back to the first row; S_FALSE when there is none
    STDMETHOD(Reset)() = 0;
    // the number of rows
    STDMETHOD(GetCount)(ULONG* pcRows) = 0;
    // the next celt rows (AddRef'ed); S_FALSE when fewer were left
    STDMETHOD(Next)(ULONG celt, IRegRow** rgRows, ULONG* pcFetched) = 0;
};

// A table (vtable 76b7cd2c)
struct IRegTable : public IUnknown
{
    // the row of a key; HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) when there is none or it is deleted
    STDMETHOD(GetRow)(LPCWSTR pszKey, IRegRow** ppRow) = 0;
    // the row of a key, created (inactive) when there is none, in a volatile key if fVolatile;
    // S_FALSE when it existed already
    STDMETHOD(CreateRow)(LPCWSTR pszKey, BOOL fVolatile, IRegRow** ppRow) = 0;
    // the rows that match a criteria (the query language of the query engine), the inactive ones as
    // well when fIncludeInactive; *pErrorIndex is where the parser stopped when the criteria is bad
    STDMETHOD(Query)(LPCWSTR pszCriteria, BOOL fIncludeInactive, int* pErrorIndex,
                     IRegRowEnum** ppEnum) = 0;
};

// The database (vtable 76b7cc64)
struct IRegDB : public IUnknown
{
    // moves the database to a subkey of its key
    STDMETHOD(Open)(LPCWSTR pszSubKey) = 0;
    // moves the database to a subkey of its key, created (with psa) when missing; S_FALSE when it
    // existed. psa is kept for the keys of the tables and rows.
    STDMETHOD(Create)(LPCWSTR pszSubKey, LPSECURITY_ATTRIBUTES psa) = 0;
    // a table (REGDB_TABLE_*) whose rows have the cFields fields pFields
    STDMETHOD(GetTable)(int iTable, ULONG cFields, const ES_FIELD* pFields, IRegTable** ppTable) = 0;
};

// A row (vtable 76b7cea0)
struct IRegRow : public IUnknown
{
    // the value of a field (VT_EMPTY and S_FALSE when it is not stored, REGDB_E_ROWINCOMPLETE when a
    // required field is not)
    STDMETHOD(GetValue)(ULONG iField, PROPVARIANT* pvar) = 0;
    STDMETHOD(SetValue)(ULONG iField, PROPVARIANT* pvar) = 0;
    // a property bag kept in a subkey: names (VT_VECTOR|VT_LPWSTR) and values (VT_VECTOR|VT_VARIANT)
    STDMETHOD(GetPropertyBag)(LPCWSTR pszSubKey, PROPVARIANT* pvarNames, PROPVARIANT* pvarValues) = 0;
    STDMETHOD(SetPropertyBag)(LPCWSTR pszSubKey, PROPVARIANT* pvarNames, PROPVARIANT* pvarValues) = 0;
    // S_OK when the row matches a criteria, S_FALSE when it does not
    STDMETHOD(Match)(LPCWSTR pszCriteria, int* pErrorIndex) = 0;
    // the key of the row (CoTaskMemAlloc)
    STDMETHOD(GetKey)(LPWSTR* ppszKey) = 0;
    // "Active" = 1 (the row is committed) / "Active" = 0
    STDMETHOD(Activate)() = 0;
    STDMETHOD(Deactivate)() = 0;
    // the key of the row is deleted when its last reference goes
    STDMETHOD(MarkDeleted)() = 0;
    STDMETHOD(LockRead)() = 0;
    STDMETHOD(UnlockRead)() = 0;
    STDMETHOD(LockWrite)() = 0;
    STDMETHOD(UnlockWrite)() = 0;
    // removes the values of the row (and its subkeys when fSubKeys) and deactivates it
    STDMETHOD(Clear)(BOOL fSubKeys) = 0;
    // TRUE unless the row was created by CreateRow and not activated since
    STDMETHOD_(BOOL, IsActivated)() = 0;
};

class CRow;
class CRegRowEnum;

// The rows of a query result are references: the list releases them (its DestructElements,
// 76b9a364)
template<> inline void DestructElements<IRegRow*>(IRegRow** pElements, INT_PTR nCount)
{
    for (; nCount--; pElements++)
        (*pElements)->Release();
}

// ---- the database (76b99b84-76b9a1d3) ---------------------------------------------------------
class CRegDB : public IRegDB
{
public:
    CRegDB(LPCWSTR pszUserSid, HRESULT* phr);                                       // 76b99fc6
    ~CRegDB();                                                              // 76b99f11

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b99b84
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b99bd7
    STDMETHOD_(ULONG, Release)();                                                    // 76b99f9a
    STDMETHOD(Open)(LPCWSTR pszSubKey);                                              // 76b99be8
    STDMETHOD(Create)(LPCWSTR pszSubKey, LPSECURITY_ATTRIBUTES psa);                 // 76b99c3e
    STDMETHOD(GetTable)(int iTable, ULONG cFields, const ES_FIELD* pFields,
                        IRegTable** ppTable);                                       // 76b99ccc

private:
    void InitKey(LPCWSTR pszUserSid, HRESULT* phr);

    HKEY m_hkey;                            // +04 the key of the database
    LPSECURITY_ATTRIBUTES m_psa;            // +08 of the keys it creates
    LPWSTR m_pszHive;                       // +0c the user hive it loaded (HKEY_USERS\<sid>)
    IRegTable* m_rgTables[REGDB_TABLE_COUNT]; // +10
    CSemExclusive m_lock;                   // +1c
    LONG m_cRef;                            // +38
};

// the database of the machine (pszUserSid NULL: HKLM\Software\Microsoft\EventSystem) or of a user
// (HKEY_USERS\<sid>\Software\Microsoft\EventSystem, the user's hive loaded when it is not)
HRESULT CreateRegDB(LPCWSTR pszUserSid, IRegDB** ppDB);                             // 76b9a178

// ---- the rows a query found (76b9a40a-76b9a75e) -----------------------------------------------
class CRegRowEnum : public IRegRowEnum
{
public:
    CRegRowEnum(class CTable* pTable);                                             // 76b9a40a
    ~CRegRowEnum();                                                         // 76b9a435

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b9a268
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b9a732
    STDMETHOD(Reset)();                                                              // 76b9a483
    STDMETHOD(GetCount)(ULONG* pcRows);                                              // 76b9a2b9
    STDMETHOD(Next)(ULONG celt, IRegRow** rgRows, ULONG* pcFetched);                 // 76b9a49d

    void Add(IRegRow* pRow);                                                        // 76b9a711

private:
    HRESULT GetNext(IRegRow** ppRow);                                               // 76b9a44e

    LONG m_cRef;                            // +04
    CList<IRegRow*, IRegRow*> m_rows;       // +08 (their references)
    POSITION m_pos;                         // +24
    ULONG m_cLeft;                          // +28
    ULONG m_cRows;                          // +2c
};

// ---- a table (76b9a8d4-76b9af83) --------------------------------------------------------------
class CTable : public IRegTable
{
public:
    CTable(HKEY hkeyDB, int iTable, ULONG cFields, const ES_FIELD* pFields,
           LPSECURITY_ATTRIBUTES psa, HRESULT* phr);                                // 76b9a8d4
    ~CTable();                                                              // 76b9a966
    static HRESULT Create(HKEY hkeyDB, int iTable, ULONG cFields, const ES_FIELD* pFields,
                          LPSECURITY_ATTRIBUTES psa, CTable** ppTable);              // 76b9ac18

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b9a204
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b9a257
    STDMETHOD_(ULONG, Release)();                                                    // 76b9a9b2
    STDMETHOD(GetRow)(LPCWSTR pszKey, IRegRow** ppRow);                              // 76b9af60
    STDMETHOD(CreateRow)(LPCWSTR pszKey, BOOL fVolatile, IRegRow** ppRow);           // 76b9ac77
    STDMETHOD(Query)(LPCWSTR pszCriteria, BOOL fIncludeInactive, int* pErrorIndex,
                     IRegRowEnum** ppEnum);                                         // 76b9aaf2

    // for the rows and the cursor of a query
    CSemExclusive* GetLock() { return &m_lock; }                                    // 76b9a200
    HRESULT OpenRow(LPCWSTR pszKey, CRow** ppRow);                                  // 76b9ad30
    HRESULT RemoveRow(LPCWSTR pszKey, BOOL fDeleteKey);                             // 76b9a9de

    HKEY m_hkey;                            // +04 the key of the table
    int m_iTable;                           // +08 REGDB_TABLE_*
    ULONG m_cFields;                        // +0c
    const ES_FIELD* m_pFields;              // +10
    LPSECURITY_ATTRIBUTES m_psa;            // +14

private:
    HRESULT QueryLocked(IQuery* pQuery, IQueryRowSource* pSource, CRegRowEnum* pEnum,
                        IRegRowEnum** ppEnum);

    LONG m_cRef;                            // +18
    CMap<CString, LPCWSTR, CRow*, CRow*> m_rows; // +1c the rows in use, by key
    CSemExclusive m_lock;                   // +38
};

// ---- the cursor a query runs on (vtable 76b7ccf0, on the stack of CTable::Query) ---------------
// It enumerates the subkeys of the table, holds the current row read-locked and collects the rows
// the query accepts into the enumerator.
class CTableCursor : public IQueryRowSource
{
public:
    CTableCursor(CTable* pTable, CRegRowEnum* pEnum, BOOL fIncludeInactive)          // 76b9a6cd
        : m_pTable(pTable), m_pEnum(pEnum), m_fIncludeInactive((BYTE)fIncludeInactive),
          m_iKey(0), m_pCurrent(NULL) { }
    ~CTableCursor() { ReleaseCurrent(); }                                            // 76b9abe1

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b943d4
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b9af83
    STDMETHOD_(ULONG, Release)();                                                    // 76b9af83
    STDMETHOD(MoveNext)();                                                           // 76b9ade1
    STDMETHOD(Seek)(ULONG iField, PROPVARIANT* varKey);                             // 76b9aeb8
    STDMETHOD(Accept)();                                                             // 76b9a889
    STDMETHOD(Reject)();                                                             // 76b9a1f2
    STDMETHOD(Evaluate)(ULONG cTerms, QUERY_TERM* pTerms);                           // 76b9a8a6
    STDMETHOD(Unused)(void* pv1, void* pv2);                                         // 76b943d4

    void ReleaseCurrent();                                                          // 76b9a1d3

private:
    CTable* m_pTable;                       // +04
    CRegRowEnum* m_pEnum;                   // +08
    BYTE m_fIncludeInactive;                // +0c
    DWORD m_iKey;                           // +10 the index of the next subkey
    CRow* m_pCurrent;                       // +14 read-locked
};

#endif // _TABLE_H_
